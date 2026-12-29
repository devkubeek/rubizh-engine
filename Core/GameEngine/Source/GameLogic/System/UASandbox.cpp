// UA build: the sandbox, see UASandbox.h. One computer only, so nothing here goes over the network.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/MapObject.h"
#include "Common/PlayerTemplate.h"
#include "Common/Radar.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Team.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAHud.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/View.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/JetAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/UASandbox.h"

#include <algorithm>

namespace
{
	enum { CLEAN_FRAME = 3, LOOK_FRAMES = 45, LOAD_FRAMES = 240, MOST_OF_A_SIDE = 150 };

	struct Man { const ThingTemplate *what; Int side; Coord3D at; Real angle; };

	Bool s_wanted = FALSE, s_on = FALSE, s_left = FALSE;
	Bool s_fights = FALSE, s_startAsked = FALSE, s_clean = FALSE, s_peaceKnown = FALSE;
	Int s_lead = UASANDBOX_WATCH, s_stood[3] = { 0, 0, 0 };
	std::vector<Man> s_toCome;						///< made by the next logic frame: a thing made outside of it has its guns in the wrong place
	std::vector<Man> s_layout;						///< who stood where at the last start

	Bool s_made = FALSE;							///< the map comes from a number
	UAMapChoice s_choice, s_bytesOf;
	std::vector<char> s_bytes;						///< of the made map: it is read several times while a match loads

	Coord3D s_middle;								///< open, flat ground

	UnsignedInt now() { return TheGameLogic->getFrame(); }

	Bool isFighter( const Object *o )
	{
		return !o->isEffectivelyDead() && !o->isDestroyed() && (o->isKindOf(KINDOF_INFANTRY) || o->isKindOf(KINDOF_VEHICLE) || o->isKindOf(KINDOF_AIRCRAFT) || o->isKindOf(KINDOF_STRUCTURE))
			&& !o->isKindOf(KINDOF_PROJECTILE) && !o->isKindOf(KINDOF_MINE);
	}

	/// all that belongs to a side goes: bases, trenches and gates of the map at first, the troops later
	void removeSides()
	{
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (UAHud_sideOfObject(o) != 0 || o->isKindOf(KINDOF_HULK))
				TheGameLogic->destroyObject(o);
	}

	/// the sides have no quarrel before the start
	void setPeace( Bool peace )
	{
		Player *west = UASandbox_player(1), *east = UASandbox_player(2);
		if (!west || !east)
			return;
		west->setPlayerRelationship(east, peace ? NEUTRAL : ENEMIES);
		east->setPlayerRelationship(west, peace ? NEUTRAL : ENEMIES);
	}

	Object *make( const Man& m )
	{
		Player *owner = UASandbox_player(m.side);
		Object *o = owner ? TheThingFactory->newObject(m.what, owner->getDefaultTeam()) : nullptr;
		if (!o)
			return nullptr;
		Coord3D at = m.at;
		at.z = TheTerrainLogic->getGroundHeight(at.x, at.y) + 100.0f;		// on a bridge, not in the river below it
		const PathfindLayerEnum layer = TheTerrainLogic->getHighestLayerForDestination(&at);
		at.z = TheTerrainLogic->getLayerHeight(at.x, at.y, layer);
		o->setLayer(layer);
		o->setOrientation(m.angle);
		o->setPosition(&at);
		return o;
	}

	/// jets have no airfield here: they begin in the air and get new ammunition there
	Bool isJet( const Object *o )
	{
		const JetAIUpdate *jet = o->getAIUpdateInterface() ? o->getAIUpdateInterface()->getJetAIUpdate() : nullptr;
		return jet && jet->friend_needsRunway();
	}

	void launchJets()
	{
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (!isJet(o) || UAHud_side(o->getControllingPlayer()) == 0)
				continue;
			o->getAIUpdateInterface()->getJetAIUpdate()->friend_setAllowAirLoco(TRUE);
			Coord3D at = *o->getPosition();
			at.z += 90.0f;
			o->setPosition(&at);
		}
	}

	void loadJets()
	{
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (isJet(o) && o->isOutOfAmmo() && UAHud_side(o->getControllingPlayer()) != 0)
				o->reloadAllAmmo(TRUE);
	}

	/// the camera begins over open, flat ground near the middle of the map, where a battle can be seen
	void lookAtOpenGround()
	{
		Region3D map;
		TheTerrainLogic->getExtent(&map);
		const Real wide = map.hi.x - map.lo.x, deep = map.hi.y - map.lo.y;
		Coord3D best;
		Real least = 1.0e12f;
		for (Real part = 0.2f; part <= 0.8f; part += 0.04f)
			for (Real up = 0.2f; up <= 0.8f; up += 0.04f)
			{
				const Real x = map.lo.x + wide * part, y = map.lo.y + deep * up;
				Real worth = 40.0f * (fabsf(part - 0.5f) + fabsf(up - 0.5f));
				for (Int i = -6; i <= 6; ++i)
					for (Int j = -4; j <= 4; ++j)
						if (TheTerrainLogic->isUnderwater(x + i * 60.0f, y + j * 60.0f) || TheTerrainLogic->isCliffCell(x + i * 60.0f, y + j * 60.0f))
							worth += 6.0f;
				for (MapObject *m = MapObject::getFirstMapObject(); m; m = m->getNext())
					if (fabsf(m->getLocation()->x - x) < 360.0f && fabsf(m->getLocation()->y - y) < 240.0f)
						worth += 1.0f;
				if (worth < least)
				{
					least = worth;
					best.set(x, y, 0.0f);
				}
			}
		s_middle = best;
		best.x += 60.0f;						// the panel covers the right side of the picture
		TheTacticalView->lookAt(&best);
		if (UASelfTest_on())
			fprintf(stderr, "[SELFTEST] [SANDBOX] open ground at %.0f %.0f, %.0f in the way, map %.0f x %.0f\n", best.x, best.y, least, wide, deep);
	}

	/// no water, slope or house under a thing of this size
	Bool isOpen( Real x, Real y, Real size )
	{
		for (Int j = -1; j <= 1; ++j)
			for (Int i = -1; i <= 1; ++i)
			{
				const Real px = x + i * size, py = y + j * size;
				if (TheTerrainLogic->isUnderwater(px, py) || TheTerrainLogic->isCliffCell(px, py))
					return FALSE;
				PathfindCell *cell = TheAI->pathfinder()->getCell(LAYER_GROUND, REAL_TO_INT_FLOOR(px / PATHFIND_CELL_SIZE_F), REAL_TO_INT_FLOOR(py / PATHFIND_CELL_SIZE_F));
				if (!cell || cell->getType() == PathfindCell::CELL_OBSTACLE || cell->getType() == PathfindCell::CELL_IMPASSABLE)
					return FALSE;
			}
		return TRUE;
	}

	const Object *nearestEnemy( const Object *o, Int side )
	{
		const Object *best = nullptr;
		Real most = 1.0e12f;
		for (const Object *e = TheGameLogic->getFirstObject(); e; e = e->getNextObject())
		{
			if (UAHud_side(e->getControllingPlayer()) != 3 - side || !isFighter(e))
				continue;
			const Real d = sqr(e->getPosition()->x - o->getPosition()->x) + sqr(e->getPosition()->y - o->getPosition()->y);
			if (d < most)
			{
				most = d;
				best = e;
			}
		}
		return best;
	}

	/// a side without a leader goes for the nearest enemy, whoever has nothing to do
	void drive( Int side )
	{
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			AIUpdateInterface *ai = o->getAIUpdateInterface();
			if (!ai || UAHud_side(o->getControllingPlayer()) != side || !isFighter(o) || o->isKindOf(KINDOF_IMMOBILE) || o->isContained() || !ai->isIdle())
				continue;
			const Object *enemy = nearestEnemy(o, side);
			if (!enemy)
				return;
			if (o->isKindOf(KINDOF_AIRCRAFT) || o->isKindOf(KINDOF_DRONE))
				ai->aiAttackObject(const_cast<Object *>(enemy), NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			else
				ai->aiAttackMoveToPosition(enemy->getPosition(), NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		}
	}

	void remember()
	{
		s_layout.clear();
		s_stood[1] = s_stood[2] = 0;
		for (const Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			const Int side = UAHud_side(o->getControllingPlayer());
			if (side == 0 || !isFighter(o) || o->isContained())
				continue;
			s_layout.push_back({ o->getTemplate(), side, *o->getPosition(), o->getOrientation() });
			++s_stood[side];
		}
		std::reverse(s_layout.begin(), s_layout.end());			// the newest things are the first of the list
	}
}

//-------------------------------------------------------------------------------------------------
Bool UASandbox_on() { return s_on; }
void UASandbox_want() { s_wanted = TRUE; }
Bool UASandbox_wanted() { return s_wanted; }

void UASandbox_begins()
{
	s_on = s_wanted;
	s_wanted = s_left = s_fights = s_startAsked = s_clean = s_peaceKnown = FALSE;
	s_lead = UASANDBOX_WATCH;
	s_stood[1] = s_stood[2] = 0;
	s_toCome.clear();
	s_layout.clear();
}

void UASandbox_ended()
{
	s_left = s_on;
	s_on = FALSE;
	std::vector<char>().swap(s_bytes);
	s_toCome.clear();
	s_layout.clear();
}

Bool UASandbox_mapMade() { return s_made; }
const UAMapChoice& UASandbox_map() { return s_choice; }

void UASandbox_setMap( Bool made, const UAMapChoice& choice )
{
	s_made = made;
	s_choice = choice;
}

void UASandbox_replaceMap( const AsciiString& path, char *&bytes, Int& size )
{
	if (!s_on || !s_made || !bytes || size < 8)
		return;
	AsciiString name = path;
	name.toLower();
	if (!strstr(name.str(), "ua rubizh 2.map"))
		return;
	if (s_bytes.empty() || !(s_bytesOf == s_choice))
	{
		const UnsignedInt start = timeGetTime();
		s_bytesOf = s_choice;
		if (!UAMapGen_make(bytes, size, s_choice, s_bytes))
			s_bytes.clear();
		if (UASelfTest_on())
			fprintf(stderr, "[SELFTEST] [SANDBOX] map %u made in %u ms, %d bytes\n", s_choice.number, timeGetTime() - start, (Int)s_bytes.size());
	}
	if (s_bytes.empty())
		return;									// better the usual map than none
	delete[] bytes;
	size = (Int)s_bytes.size();
	bytes = NEW char[size];
	memcpy(bytes, s_bytes.data(), size);
}

Bool UASandbox_takeLeft()
{
	const Bool was = s_left;
	s_left = FALSE;
	return was;
}

Bool UASandbox_scriptsRun() { return !s_on || now() < CLEAN_FRAME; }

Player *UASandbox_player( Int side )
{
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (p && p->getPlayerTemplate() && p->getPlayerTemplate()->isPlayableSide() && UAHud_side(p) == side)
			return p;
	}
	return nullptr;
}

void UASandbox_logicUpdate()
{
	if (!s_on || !TheGameLogic->isInGame() || now() < CLEAN_FRAME)
		return;
	if (!s_clean)
	{
		s_clean = TRUE;
		removeSides();
		lookAtOpenGround();
		for (Int side = 1; side <= 2; ++side)
			if (const Player *p = UASandbox_player(side))
			{
				ThePartitionManager->revealMapForPlayerPermanently(p->getPlayerIndex());
				TheRadar->forceOn(p->getPlayerIndex(), TRUE);			// without a headquarters
			}
	}
	if (!s_peaceKnown)
	{
		s_peaceKnown = TRUE;
		setPeace(!s_fights);
	}
	for (const Man& m : s_toCome)
		make(m);
	s_toCome.clear();
	if (s_startAsked)					// after the last ones have come
	{
		s_startAsked = FALSE;
		remember();
		launchJets();
		s_fights = TRUE;
		setPeace(FALSE);
	}
	if (s_fights && now() % LOAD_FRAMES == 0)
		loadJets();
	if (s_fights && now() % LOOK_FRAMES == 0)
		for (Int side = 1; side <= 2; ++side)
			if (side != s_lead)
				drive(side);
}

Bool UASandbox_ready() { return s_on && s_clean && now() > CLEAN_FRAME + 2; }		// what was taken away is gone from the ways too
const Coord3D& UASandbox_middle() { return s_middle; }
Bool UASandbox_fighting() { return s_fights || s_startAsked; }

void UASandbox_start()
{
	if (s_on && !UASandbox_fighting())
		s_startAsked = TRUE;
}

void UASandbox_clear()
{
	if (!s_on)
		return;
	if (TheInGameUI)
		TheInGameUI->deselectAllDrawables();
	removeSides();
	s_toCome.clear();
	s_fights = s_startAsked = s_peaceKnown = FALSE;
	s_stood[1] = s_stood[2] = 0;
}

void UASandbox_again()
{
	const std::vector<Man> all = s_layout;
	if (all.empty())
		return;
	UASandbox_clear();
	s_toCome = all;
}

Int UASandbox_lead() { return s_lead; }

void UASandbox_setLead( Int lead )
{
	s_lead = lead;
	Player *p = UASandbox_player(lead == UASANDBOX_EAST ? 2 : 1);
	if (!p || p == ThePlayerList->getLocalPlayer())
		return;
	TheInGameUI->deselectAllDrawables();
	ThePlayerList->setLocalPlayer(p);
}

Int UASandbox_alive( Int side )
{
	Int n = 0;
	for (const Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		n += UAHud_side(o->getControllingPlayer()) == side && isFighter(o) && !o->isContained() ? 1 : 0;
	return n;
}

Int UASandbox_stood( Int side ) { return s_stood[side]; }

//-------------------------------------------------------------------------------------------------
void UASandbox_formation( const ThingTemplate *what, Int count, const Coord3D& at, Real angle, std::vector<UASandboxSpot>& out )
{
	out.clear();
	const GeometryInfo& shape = what->getTemplateGeometryInfo();
	const Real wide = max(what->isKindOf(KINDOF_INFANTRY) ? 14.0f : 26.0f, shape.getMajorRadius() * (what->isKindOf(KINDOF_INFANTRY) ? 2.2f : 2.6f));
	const Int across = max(1, (Int)ceilf(sqrtf(count * 2.0f))), rows = (count + across - 1) / across;		// twice as wide as deep
	const Real c = cosf(angle), s = sinf(angle);
	const Bool flies = what->isKindOf(KINDOF_AIRCRAFT);
	Region3D map;
	TheTerrainLogic->getExtent(&map);
	for (Int i = 0; i < count; ++i)
	{
		const Int row = i / across, inRow = min(across, count - row * across);
		const Real back = -(row - (rows - 1) * 0.5f) * wide, side = (i % across - (inRow - 1) * 0.5f) * wide;
		UASandboxSpot spot;
		spot.at.set(at.x + c * back - s * side, at.y + s * back + c * side, 0.0f);
		spot.good = spot.at.x > map.lo.x && spot.at.y > map.lo.y && spot.at.x < map.hi.x && spot.at.y < map.hi.y;
		if (spot.good)
		{
			spot.at.z = TheTerrainLogic->getGroundHeight(spot.at.x, spot.at.y);
			Coord3D high = spot.at;
			high.z += 100.0f;
			const Bool bridge = TheTerrainLogic->getHighestLayerForDestination(&high) != LAYER_GROUND;
			spot.good = flies || bridge || isOpen(spot.at.x, spot.at.y, shape.getMajorRadius() * 0.7f);
		}
		out.push_back(spot);
	}
}

void UASandbox_put( const ThingTemplate *what, Int side, Int count, const Coord3D& at, Real angle )
{
	if (!s_on || !what)
		return;
	Int there = UASandbox_alive(side) + (Int)std::count_if(s_toCome.begin(), s_toCome.end(), [side]( const Man& m ) { return m.side == side; });
	std::vector<UASandboxSpot> spots;
	UASandbox_formation(what, count, at, angle, spots);
	for (const UASandboxSpot& spot : spots)
		if (spot.good && there++ < MOST_OF_A_SIDE)
			s_toCome.push_back({ what, side, spot.at, angle });
}

void UASandbox_rub( const Coord3D& at, Real radius )
{
	if (!s_on)
		return;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if ((UAHud_side(o->getControllingPlayer()) != 0 || o->isKindOf(KINDOF_HULK)) && sqr(o->getPosition()->x - at.x) + sqr(o->getPosition()->y - at.y) < sqr(radius + o->getGeometryInfo().getMajorRadius()))
			TheGameLogic->destroyObject(o);
}
