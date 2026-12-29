// UA build, Rubizh map: the pontoon bridge, see UAPontoon.h. The engine makes its bridges when the map is loaded; this one
// gets a layer of the path finder during the match and gives the river back when it sinks.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <string>
#include <vector>

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UASound.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UAPontoon.h"

namespace
{
	const UnsignedInt SECOND = LOGICFRAMES_PER_SECOND;
	const UnsignedInt OPENS = 10 * 60 * SECOND;
	const Real DECK = 5.5f, WIDTH = 40.0f;							///< the water stands at 2.5
	const Real SLOW = 0.5f;
	const Real WATER = 2.5f;
	const char *const KIND = "UA_Pontoon";							///< and a number: 1 is SHORTEST long, each one more STEP longer (tools/pontoon/model.py)
	const Real SHORTEST = 200.0f, STEP = 20.0f;
	const UnsignedInt SECTION = UAPONTOON_LAYING / 8;			///< from one section to the next, for the ears only
	const Int SIZES = 8;
	const Real LONGEST = SHORTEST + STEP * (SIZES - 1);
	const Real HIGHEST = 24.0f;													///< no bank above this
	const Real RISE = 11.0f;														///< in three steps of a walk, 12 units: about as steep as any ground vehicles use
	const Real BESIDE = 9.0f;														///< the bank may stand this much above the lane at the edges of the deck, more is a rock it would cut into
	const Int BANK = 90;																///< the end lies at most this far behind the edge of the water
	const Int COUNTRY = 5000;														///< cells: a smaller patch leads nowhere

	struct Pontoon
	{
		ObjectID id;												///< INVALID_ID = nothing lies here
		Int side;
		UnsignedInt ready;									///< it is being laid until this frame, 0 = one can drive over it
		Bool seen[3];												///< by side
		UAPontoonLine line;
		Bridge *deck;												///< of the last one too, until the next one opens
	};
	Pontoon s_pontoons[2] = {};						///< a side has one at a time
	Bool s_onLayer[LAYER_LAST + 1] = {};

	Bool alive( const Object *obj ) { return obj && !obj->isEffectivelyDead() && !obj->isDestroyed(); }

	/// the ground of this map as vehicles see it, once for a match
	struct Ground
	{
		Int w = 0, h = 0;
		std::vector<UnsignedByte> open;			///< by cell: vehicles can use it and it belongs to the wide country

		Bool at( Real x, Real y ) const
		{
			const Int i = REAL_TO_INT_FLOOR(x / PATHFIND_CELL_SIZE_F), j = REAL_TO_INT_FLOOR(y / PATHFIND_CELL_SIZE_F);
			return i >= 0 && j >= 0 && i < w && j < h && open[j * w + i];
		}
	};
	Ground s_ground;

	void show();

	void survey()
	{
		Region3D all;
		TheTerrainLogic->getExtent(&all);
		Ground& g = s_ground;
		g.w = REAL_TO_INT_FLOOR(all.hi.x / PATHFIND_CELL_SIZE_F);
		g.h = REAL_TO_INT_FLOOR(all.hi.y / PATHFIND_CELL_SIZE_F);
		std::vector<Real> tall((g.w + 1) * (g.h + 1));
		for (Int j = 0; j <= g.h; ++j)
			for (Int i = 0; i <= g.w; ++i)
				tall[j * (g.w + 1) + i] = TheTerrainLogic->getGroundHeight(i * PATHFIND_CELL_SIZE_F, j * PATHFIND_CELL_SIZE_F);
		// neither cliff nor water, and its neighbours neither
		std::vector<UnsignedByte> dry(g.w * g.h, 0);
		for (Int j = 0; j < g.h; ++j)
			for (Int i = 0; i < g.w; ++i)
			{
				const Real *a = &tall[j * (g.w + 1) + i], *b = a + g.w + 1;
				const Real low = min(min(a[0], a[1]), min(b[0], b[1])), high = max(max(a[0], a[1]), max(b[0], b[1]));
				dry[j * g.w + i] = low >= WATER && high - low <= 9.8f;
			}
		std::vector<Int> patch(g.w * g.h, 0);		// 0 = shut, -1 = not visited, else its number
		for (Int j = 1; j < g.h - 1; ++j)
			for (Int i = 1; i < g.w - 1; ++i)
			{
				Bool free = TRUE;
				for (Int k = 0; k < 9 && free; ++k)
					free = dry[(j + k / 3 - 1) * g.w + i + k % 3 - 1];
				patch[j * g.w + i] = free ? -1 : 0;
			}
		g.open.assign(g.w * g.h, 0);
		std::vector<Int> found;
		for (Int start = 0; start < g.w * g.h; ++start)
		{
			if (patch[start] != -1)
				continue;
			found.assign(1, start);
			patch[start] = 1;
			for (size_t k = 0; k < found.size(); ++k)		// the outermost cells are shut, so a neighbour is always on the map
				for (const Int next : { found[k] - 1, found[k] + 1, found[k] - g.w, found[k] + g.w })
					if (patch[next] == -1)
					{
						patch[next] = 1;
						found.push_back(next);
					}
			if ((Int)found.size() > COUNTRY)
				for (const Int cell : found)
					g.open[cell] = 1;
		}
		if (UASelfTest_on())
			show();
	}

	Real heightAt( Real x, Real y ) { return TheTerrainLogic->getGroundHeight(x, y); }

	/// a building, a rock or a fence stands there
	Bool blocked( Real x, Real y )
	{
		PathfindCell *cell = TheAI->pathfinder()->getCell(LAYER_GROUND, REAL_TO_INT_FLOOR(x / PATHFIND_CELL_SIZE_F), REAL_TO_INT_FLOOR(y / PATHFIND_CELL_SIZE_F));
		return !cell || cell->getType() == PathfindCell::CELL_OBSTACLE;
	}

	/// from the water in the direction d to the first ground vehicles can use over the whole width; -1 = none
	Int toBank( Real x, Real y, const Coord2D& d )
	{
		Int shore = -1;
		Real top = 0.0f, past[3] = { 0.0f, 0.0f, 0.0f };
		for (Int t = 0, n = 0; t <= (Int)LONGEST; t += 4, ++n)
		{
			const Real px = x + d.x * t, py = y + d.y * t, tall = heightAt(px, py);
			if (tall > HIGHEST || (n >= 3 && tall - past[n % 3] > RISE))
				return -1;
			past[n % 3] = tall;
			if (tall < WATER)
			{
				if (shore >= 0 && top > DECK)
					return -1;							// an island that would stand through the deck
				shore = -1;
				top = 0.0f;
				continue;
			}
			if (shore < 0)
				shore = t;
			top = max(top, tall);
			if (t - shore > BANK || blocked(px, py))
				return -1;
			for (Int aside = -18; aside <= 18; aside += 36)
			{
				const Real qx = px - d.y * aside, qy = py + d.x * aside;
				if (heightAt(qx, qy) > max(tall, DECK) + BESIDE || blocked(qx, qy))
					return -1;
			}
			if (tall < WATER + 1.0f || heightAt(px - d.y * 18.0f, py + d.x * 18.0f) < WATER + 0.5f || heightAt(px + d.y * 18.0f, py - d.x * 18.0f) < WATER + 0.5f)
				continue;
			Bool door = TRUE;
			for (Int ahead = 4; ahead <= 20 && door; ahead += 8)
				for (Int aside = -10; aside <= 10 && door; aside += 10)
				{
					const Real qx = px + d.x * ahead - d.y * aside, qy = py + d.y * ahead + d.x * aside;
					door = s_ground.at(qx, qy) && !blocked(qx, qy);
				}
			if (door)
				return t;
		}
		return -1;
	}

	/// the shortest crossing through this point of the water
	Bool across( Real x, Real y, UAPontoonLine& line )
	{
		Int best = 0;
		for (Int lean = -10; lean <= 10; ++lean)
		{
			Coord2D d, back;
			d.x = 10.0f;
			d.y = (Real)lean;
			const Real length = WWMath::Sqrt(d.x * d.x + d.y * d.y);
			d.x /= length;
			d.y /= length;
			back.x = -d.x;
			back.y = -d.y;
			const Int west = toBank(x, y, back);
			const Int east = west < 0 ? -1 : toBank(x, y, d);
			const Int both = west + east;
			if (east < 0 || both > (Int)LONGEST || both < (Int)SHORTEST - 20 || (best && both >= best))
				continue;
			best = both;
			line.size = max(0, (both - (Int)SHORTEST + (Int)STEP - 1) / (Int)STEP);
			const Real more = 0.5f * (SHORTEST + STEP * line.size - both);			// both ends reach a little farther
			line.wx = x - d.x * (west + more);
			line.wy = y - d.y * (west + more);
			line.ex = x + d.x * (east + more);
			line.ey = y + d.y * (east + more);
		}
		return best != 0;
	}

	Real gap( Real x, Real y, Real ax, Real ay, Real bx, Real by )
	{
		const Real dx = bx - ax, dy = by - ay, t = min(1.0f, max(0.0f, ((x - ax) * dx + (y - ay) * dy) / max(1.0f, dx * dx + dy * dy)));
		return WWMath::Sqrt(sqr(x - ax - dx * t) + sqr(y - ay - dy * t));
	}

	Bool crosses( const UAPontoonLine& l, Real ax, Real ay, Real bx, Real by, Real room )
	{
		for (Int k = 0; k <= 32; ++k)
			if (gap(l.wx + (l.ex - l.wx) * k / 32, l.wy + (l.ey - l.wy) * k / 32, ax, ay, bx, by) < room)
				return TRUE;
		return FALSE;
	}

	/// bridges and other pontoons need their room
	Bool taken( const UAPontoonLine& l )
	{
		for (Bridge *b = TheTerrainLogic->getFirstBridge(); b; b = b->getNext())
		{
			const BridgeInfo *i = b->peekBridgeInfo();
			if (crosses(l, i->from.x, i->from.y, i->to.x, i->to.y, 0.5f * i->bridgeWidth + 60.0f))
				return TRUE;
		}
		for (const Pontoon& p : s_pontoons)
			if (p.id != INVALID_ID && crosses(l, p.line.wx, p.line.wy, p.line.ex, p.line.ey, 90.0f))
				return TRUE;
		return FALSE;
	}

	/// the middle of the river at this height of the map, beside x or under it
	Bool river( Real x, Real y, Real& middle )
	{
		for (Int off = 0; off <= 160; off += 10)
			for (Int way = 1; way >= -1; way -= 2)
			{
				const Real at = x + way * off;
				if (heightAt(at, y) >= WATER)
					continue;
				Int west = 0, east = 0;
				while (west < 400 && heightAt(at - west, y) < WATER)
					west += 10;
				while (east < 400 && heightAt(at + east, y) < WATER)
					east += 10;
				if (west + east < 80 || west + east > 600)		// a pond, or the sea
					continue;
				middle = at + 0.5f * (east - west);
				return TRUE;
			}
		return FALSE;
	}

	/// for the self-test: the river from South to North, # = a pontoon fits
	void show()
	{
		std::string rows;
		for (Real y = 20.0f; y < s_ground.h * PATHFIND_CELL_SIZE_F - 20.0f; y += 20.0f)
		{
			Coord3D middle;
			const Bool fits = UAPontoon_row(y, middle);
			rows += fits ? '#' : middle.x > 0.0f ? '.' : ' ';
		}
		fprintf(stderr, "[PONTOON] river |%s|\n", rows.c_str());
	}

	void say( Int side, Bool good, const WideChar *text )
	{
		const Player *me = ThePlayerList->getLocalPlayer();
		if (side != 0 && UAHud_side(me) == side)
			UAFeed_say(good ? UAFEED_GOOD : UAFEED_BAD, TRUE, UnicodeString(text));
	}

	void open( Int place )
	{
		Pontoon& p = s_pontoons[place];
		Object *obj = TheGameLogic->findObjectByID(p.id);
		Pathfinder *finder = TheAI->pathfinder();
		p.ready = 0;
		obj->clearModelConditionState(MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED);
		if (p.deck)
		{
			finder->uaDropPontoon(p.deck->getLayer());
			TheTerrainLogic->uaForget(p.deck);
		}
		Coord3D from, to;
		from.set(p.line.wx, p.line.wy, DECK);
		to.set(p.line.ex, p.line.ey, DECK);
		p.deck = newInstance(Bridge)(obj, from, to, WIDTH);
		TheTerrainLogic->uaPontoon(p.deck, TRUE);			// the terrain owns it from here on
		p.deck->setLayer(finder->uaAddPontoon(p.deck));
		const PathfindLayerEnum layer = p.deck->getLayer();
		if (layer == LAYER_GROUND)
		{
			TheTerrainLogic->uaPontoon(p.deck, FALSE);
			return;
		}
		s_onLayer[layer] = TRUE;
		for (Int side = 1; side <= 2; ++side)
			finder->uaPontoonSeen(layer, side, p.seen[side]);
		UASound_at("UA_PontoonReady", *obj->getPosition());
		say(p.side, TRUE, UA_T(L"\u041f\u043e\u043d\u0442\u043e\u043d\u043d\u0430 \u043f\u0435\u0440\u0435\u043f\u0440\u0430\u0432\u0430 \u0433\u043e\u0442\u043e\u0432\u0430", L"The pontoon bridge is ready"));
		if (UASelfTest_on())
			fprintf(stderr, "[PONTOON] that of side %d is open on layer %d, frame %u\n", place + 1, (Int)layer, TheGameLogic->getFrame());
	}

	/// whoever drives over it sinks, whoever is on the way to it looks for another one
	void sink( Int place )
	{
		Pontoon& p = s_pontoons[place];
		const Bool open = p.ready == 0;
		p.id = INVALID_ID;
		Coord3D middle;
		middle.set(0.5f * (p.line.wx + p.line.ex), 0.5f * (p.line.wy + p.line.ey), DECK);
		UASound_at("UA_PontoonSinks", middle, "BuildingCollapse1");
		say(p.side, FALSE, UA_T(L"\u041f\u043e\u043d\u0442\u043e\u043d\u043d\u0443 \u043f\u0435\u0440\u0435\u043f\u0440\u0430\u0432\u0443 \u0437\u043d\u0438\u0449\u0435\u043d\u043e", L"The pontoon bridge is destroyed"));
		if (!open || !p.deck || !s_onLayer[p.deck->getLayer()])
			return;
		const PathfindLayerEnum layer = p.deck->getLayer();
		std::vector<Object *> on;
		Int turned = 0;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			AIUpdateInterface *ai = obj->getAIUpdateInterface();
			if (obj->getLayer() == layer && !obj->isEffectivelyDead())
				on.push_back(obj);
			if (!ai)
				continue;
			if (obj->getDestinationLayer() == layer)
			{
				TheAI->pathfinder()->removeGoal(obj);
				obj->setDestinationLayer(LAYER_GROUND);
			}
			for (const PathNode *n = ai->getPath() ? ai->getPath()->getFirstNode() : nullptr; n; n = n->getNext())
				if (n->getLayer() == layer)
				{
					ai->destroyPath();			// the order stays, the way to it is looked for anew
					++turned;
					break;
				}
		}
		for (Object *obj : on)
		{
			DamageInfo fall;
			fall.in.m_damageType = DAMAGE_FALLING;
			fall.in.m_deathType = DEATH_SPLATTED;
			fall.in.m_sourceID = obj->getID();
			fall.in.m_amount = HUGE_DAMAGE_AMOUNT;
			obj->attemptDamage(&fall);
		}
		TheAI->pathfinder()->changeBridgeState(layer, FALSE);
		TheTerrainLogic->uaPontoon(p.deck, FALSE);
		s_onLayer[layer] = FALSE;
		if (UASelfTest_on())
			fprintf(stderr, "[PONTOON] that of side %d sinks with %d, %d look for another way, frame %u\n", place + 1, (Int)on.size(), turned, TheGameLogic->getFrame());
	}

	/// while it is laid: one section after the other goes into the water, from the bank of its side to the other one
	void clank( const Pontoon& p )
	{
		const UnsignedInt done = UAPONTOON_LAYING - min((UnsignedInt)UAPONTOON_LAYING, p.ready - TheGameLogic->getFrame());
		if (done % SECTION != SECTION / 3 || done + SECTION > UAPONTOON_LAYING)
			return;
		const Real way = (Real)done / UAPONTOON_LAYING, part = p.side == 2 ? 1.0f - way : way;
		Coord3D at;
		at.set(p.line.wx + (p.line.ex - p.line.wx) * part, p.line.wy + (p.line.ey - p.line.wy) * part, DECK);
		UASound_at("UA_PontoonSection", at);
	}

	/// a side knows a pontoon from the moment one of its players has seen it
	void look( Int place )
	{
		Pontoon& p = s_pontoons[place];
		Object *obj = TheGameLogic->findObjectByID(p.id);
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			const Int side = UAHud_side(ThePlayerList->getNthPlayer(i));
			if (side == 0 || p.seen[side] || obj->getShroudedStatus(i) > OBJECTSHROUD_PARTIAL_CLEAR)
				continue;
			p.seen[side] = TRUE;
			if (p.ready == 0 && p.deck && p.deck->getLayer() != LAYER_GROUND)
				TheAI->pathfinder()->uaPontoonSeen(p.deck->getLayer(), side, TRUE);
			if (UASelfTest_on())
				fprintf(stderr, "[PONTOON] side %d sees that of side %d, frame %u\n", side, place + 1, TheGameLogic->getFrame());
		}
	}

	/// another match, or a loaded one: the pontoons are in it, their decks are not
	void begin()
	{
		memset(s_pontoons, 0, sizeof(s_pontoons));
		memset(s_onLayer, 0, sizeof(s_onLayer));
		s_ground = Ground();
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!UAPontoon_is(obj) || !alive(obj))
				continue;
			const Int side = UAHud_side(obj->getControllingPlayer()), size = atoi(obj->getTemplate()->getName().str() + strlen(KIND)) - 1;
			if (side < 1 || side > 2 || size < 0 || size >= SIZES)
				continue;
			Pontoon& p = s_pontoons[side - 1];
			p.id = obj->getID();
			p.side = side;
			p.seen[side] = TRUE;
			p.ready = TheGameLogic->getFrame() + 1;
			Coord3D d;
			obj->getUnitDirectionVector2D(d);
			const Real half = 0.5f * (SHORTEST + STEP * size);
			if (side == 2)						// the model begins at the bank of its side, the line in the West
			{
				d.x = -d.x;
				d.y = -d.y;
			}
			const Coord3D *at = obj->getPosition();
			p.line = { at->x - d.x * half, at->y - d.y * half, at->x + d.x * half, at->y + d.y * half, size };
		}
	}
}

//-------------------------------------------------------------------------------------------------
void UAPontoon_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	if (frame != s_last + 1)
		begin();
	s_last = frame;
	for (Int i = 0; i < 2; ++i)
	{
		Pontoon& p = s_pontoons[i];
		if (p.id == INVALID_ID)
			continue;
		if (!alive(TheGameLogic->findObjectByID(p.id)))
		{
			sink(i);
			continue;
		}
		if (frame % 10 == 4)
			look(i);
		if (p.ready > frame)
			clank(p);
		if (p.ready != 0 && frame >= p.ready)
			open(i);
	}
}

UAPontoonResult UAPontoon_lay( Player *player, const Coord3D& where )
{
	const Int side = UAHud_side(player);
	if (side < 1 || side > 2)
		return UAPONTOON_FAR;
	if (UAPontoon_has(side))
		return UAPONTOON_SECOND;
	UAPontoonLine line;
	const UAPontoonResult fits = UAPontoon_find(where, line);
	if (fits != UAPONTOON_DONE)
		return fits;
	AsciiString name;
	name.format("%s%d", KIND, line.size + 1);
	const ThingTemplate *kind = TheThingFactory->findTemplate(name, FALSE);
	Object *obj = kind ? TheThingFactory->newObject(kind, player->getDefaultTeam()) : nullptr;
	if (!obj)
		return UAPONTOON_FAR;
	Coord3D at;
	at.set(0.5f * (line.wx + line.ex), 0.5f * (line.wy + line.ey), 0.0f);		// the model and the box are made from here up
	Coord2D along;
	along.x = side == 2 ? line.wx - line.ex : line.ex - line.wx;		// the sections come from the bank of the buyer
	along.y = side == 2 ? line.wy - line.ey : line.ey - line.wy;
	obj->setPosition(&at);
	obj->setOrientation(along.toAngle());
	obj->setModelConditionState(MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED);
	Pontoon& p = s_pontoons[side - 1];
	p.id = obj->getID();
	p.side = side;
	p.line = line;
	p.ready = TheGameLogic->getFrame() + UAPONTOON_LAYING;
	memset(p.seen, 0, sizeof(p.seen));
	p.seen[side] = TRUE;
	if (UASelfTest_on())
		fprintf(stderr, "[PONTOON] player %d of side %d lays size %d from %.0f %.0f to %.0f %.0f, frame %u\n", player->getPlayerIndex(), side, line.size + 1, line.wx, line.wy, line.ex, line.ey, TheGameLogic->getFrame());
	return UAPONTOON_DONE;
}

UnsignedInt UAPontoon_readyAt() { return UASelfTest_on() ? 0 : OPENS; }

//-------------------------------------------------------------------------------------------------
Bool UAPontoon_has( Int side )
{
	for (const Pontoon& p : s_pontoons)
		if (p.id != INVALID_ID && p.side == side)
			return TRUE;
	return FALSE;
}

Bool UAPontoon_is( const Object *obj )
{
	return obj && strncmp(obj->getTemplate()->getName().str(), KIND, strlen(KIND)) == 0;
}

Int UAPontoon_left( const Object *obj )
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	for (const Pontoon& p : s_pontoons)
		if (obj && p.id == obj->getID() && p.id != INVALID_ID && p.ready > frame)
			return (Int)(p.ready - frame);
	return 0;
}

Real UAPontoon_speed( const Object *obj )
{
	return s_onLayer[obj->getLayer()] ? SLOW : 1.0f;
}

//-------------------------------------------------------------------------------------------------
UAPontoonResult UAPontoon_find( const Coord3D& where, UAPontoonLine& line )
{
	if (s_ground.open.empty())
		survey();
	UAPontoonResult why = UAPONTOON_FAR;
	Real least = 1.0e6f;							// a short one a little beside the point is better than a long one across the bend
	for (Int off = 0; off <= 80 && 2.0f * off + SHORTEST < least; off += 10)
		for (Int way = 1; way >= (off ? -1 : 1); way -= 2)
		{
			const Real y = where.y + way * off;
			Real x;
			UAPontoonLine fits;
			if (!river(where.x, y, x))
				continue;
			if (why == UAPONTOON_FAR)
				why = UAPONTOON_BANK;
			if (!across(x, y, fits))
				continue;
			const Real cost = SHORTEST + STEP * fits.size + 2.0f * off;
			if (cost >= least)
				continue;
			if (taken(fits))
			{
				if (why == UAPONTOON_BANK)
					why = UAPONTOON_TAKEN;
				continue;
			}
			least = cost;
			line = fits;
			why = UAPONTOON_DONE;
		}
	return why;
}

Bool UAPontoon_row( Real y, Coord3D& middle )
{
	if (s_ground.open.empty())
		survey();
	middle.zero();
	for (Real x = 150.0f; x < s_ground.w * PATHFIND_CELL_SIZE_F; x += 320.0f)
		if (river(x, y, middle.x))
		{
			UAPontoonLine line;
			middle.y = y;
			return across(middle.x, y, line) && !taken(line);
		}
	return FALSE;
}
