// UA build, Rubizh map: the superweapons that are ideas of our own, see UASuper.h.
// Game logic: runs the same way on every computer; Sin and Cos of the engine only, no random numbers.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <vector>

#include "Common/Player.h"
#include "Common/RandomValue.h"
#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UALang.h"
#include "GameClient/UAHud.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UASound.h"
#include "GameClient/UAWatch.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UASuper.h"
#include "GameLogic/UABridgeHoles.h"
#include "GameLogic/Weapon.h"

namespace
{
	const UnsignedInt SECOND = LOGICFRAMES_PER_SECOND;

	/// drones that leave a site one by one and share out what they find in the circle
	struct Swarm
	{
		const char *power, *drone;
		Int count;
		UnsignedInt first, every, life;
		Real circle, hit;																	///< the damage of one drone, as in its weapon
	};
	enum { ATLAS, SWARMS };
	const Swarm SWARM[SWARMS] = {
		{ "CN_SuperweaponAtlas", "CN_AtlasDrone", 48, 2 * SECOND, 5, 75 * SECOND, 250.0f, 250.0f },
	};
	const Int TUBES = 8;
	const Real DIVE_SLOPE = 0.75f, DIVE_STEP = 8.0f;						///< they circle out of the reach of rifles and come down steeply
	// Iran, the inflatable launchers
	const char *DECOY = "IN_Decoy", *DECOY_OF = "IN_ShahedTruck";
	const Real DECOY_KNOWN = 120.0f, DECOY_AHEAD = 260.0f;		///< an enemy drone or scout this near sees through it; bots put them this far before the factory
	// Iran
	const char *KHORRAMSHAHR = "IN_SuperweaponKhorramshahr", *CARRIER = "IN_KhorramshahrMissile", *BOMBLET = "IN_Bomblet", *BOMBLET_HIT = "IN_BombletHit", *BOMBLET_FX = "FX_IN_BombletHit", *OPENS = "FX_IN_KhorramshahrOpens";
	const Int BOMBLETS = 64;
	const Real BOMBLET_CIRCLE = 130.0f, CARRIER_MISS = 480.0f;			///< each blast reaches 190 further, as those of the old salvo did
	// Russia
	const char *ORESHNIK = "RF_SuperweaponOreshnik", *ROD = "RF_OreshnikRod", *ROD_HIT = "RF_OreshnikHit", *ROD_FX = "FX_RF_OreshnikHit";
	const UnsignedInt ORESHNIK_FIRST = 9 * SECOND, ORESHNIK_EVERY = SECOND / 2, ROD_FALLS = 11;
	const Int BLOWS = 6, RODS = 6;
	const Real BLOW_STEP = 42.0f, ROD_FROM = 900.0f;
	const Real MISS_ALL = 40.0f, MISS_BLOW = 50.0f, MISS_ROD = 14.0f;				///< no weapon of precision: how far the whole volley, one blow and one rod may go astray

	/// drones on their way out and in the air
	struct Site { const Swarm *kind; ObjectID from; Coord3D at; UnsignedInt next; Int left; };
	struct Drone { const Swarm *kind; ObjectID id, victim; Coord3D at; UnsignedInt until; Bool arrived; };
	/// a missile that opens in the air
	struct Carrier { ObjectID from, missile; Coord3D at, last; UnsignedInt until; Player *owner; };
	/// something that falls along a line and strikes at its end
	struct Falling { ObjectID id; Coord3D a, b; UnsignedInt starts, lands; const char *hit, *fx; };
	/// blows that are still to come
	struct Volley { Coord3D at; Real cosine, sine; UnsignedInt next; Int done; Player *owner; };

	// nothing of this is saved: a match that is loaded has lost what was in the air
	std::vector<Site> s_sites;
	std::vector<Drone> s_drones;
	std::vector<Carrier> s_carriers;
	std::vector<Falling> s_falling;
	std::vector<Volley> s_volleys;

	Bool alive( const Object *obj )
	{
		return obj && !obj->isEffectivelyDead() && !obj->isDestroyed();
	}

	Real flat( const Coord3D& a, const Coord3D& b ) { return sqrtf(sqr(a.x - b.x) + sqr(a.y - b.y)); }

	/// the i-th of n places spread evenly over a circle (sunflower): x, y between -1 and 1
	void spread( Int i, Int n, Real *x, Real *y )
	{
		const Real r = sqrtf((i + 0.5f) / n), a = 2.3999632f * i;
		*x = r * Cos(a);
		*y = r * Sin(a);
	}

	Object *make( const char *name, Player *owner, const Coord3D& at )
	{
		const ThingTemplate *kind = TheThingFactory->findTemplate(name, FALSE);
		Object *obj = kind && owner ? TheThingFactory->newObject(kind, owner->getDefaultTeam()) : nullptr;
		if (obj)
			obj->setPosition(&at);
		return obj;
	}

	void fall( const char *name, const char *hit, const char *fx, Player *owner, const Coord3D& a, const Coord3D& b, UnsignedInt starts, UnsignedInt lasts )
	{
		Object *obj = make(name, owner, a);
		if (!obj)
			return;
		Coord2D toward;
		toward.x = b.x - a.x;
		toward.y = b.y - a.y;
		obj->setOrientation(toward.x == 0.0f && toward.y == 0.0f ? 0.0f : toward.toAngle());
		s_falling.push_back(Falling{ obj->getID(), a, b, starts, starts + lasts, hit, fx });
	}

	//------------------------------------------------------------------------------------------- China
	void launchDrones()
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		for (size_t i = 0; i < s_sites.size(); )
		{
			Site& s = s_sites[i];
			Object *from = TheGameLogic->findObjectByID(s.from);
			if (!alive(from) || s.left <= 0)			// who destroys the site in time saves the rest
			{
				s_sites.erase(s_sites.begin() + i);
				continue;
			}
			++i;
			if (frame < s.next)
				continue;
			s.next = frame + s.kind->every;
			const Int n = s.kind->count - s.left--;
			Coord3D tubes[TUBES], at = *from->getPosition(), to = s.at;
			const Int found = from->getMultiLogicalBonePosition("WeaponA", TUBES, tubes, nullptr);
			if (found > 0)
				at = tubes[n % found];
			else
				at.z += from->getGeometryInfo().getMaxHeightAbovePosition();
			at.z += 6.0f;
			Object *drone = make(s.kind->drone, from->getControllingPlayer(), at);
			if (!drone)
				continue;
			Real x, y;
			spread(n, s.kind->count, &x, &y);
			to.x += x * 0.8f * s.kind->circle;
			to.y += y * 0.8f * s.kind->circle;
			to.z = UABridge_top(to.x, to.y);
			Coord2D toward;
			toward.x = to.x - at.x;
			toward.y = to.y - at.y;
			drone->setOrientation(toward.toAngle());
			drone->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNSELECTABLE));
			UASound_at("UA_SwarmStart", at);
			if (AIUpdateInterface *ai = drone->getAIUpdateInterface())
				ai->aiMoveToPosition(&to, CMD_FROM_AI);
			UAWatch_join(drone, s.at);
			s_drones.push_back(Drone{ s.kind, drone->getID(), INVALID_ID, s.at, frame + s.kind->life, FALSE });
		}
	}

	Bool onTheGround( const Object *obj ) { return obj->isKindOf(KINDOF_AIRCRAFT) && !obj->isSignificantlyAboveTerrain(); }

	/// how many drones are enough for this one, 0 = they leave it alone. Of low rank first
	Int enough( const Swarm& kind, const Object *obj, Int *rank )
	{
		const Bool house = obj->isKindOf(KINDOF_STRUCTURE), man = obj->isKindOf(KINDOF_INFANTRY);
		*rank = man ? 1 : house ? (obj->isKindOf(KINDOF_FS_BASE_DEFENSE) ? 0 : 2) : 0;
		return man ? 1 : min(house ? 10 : 6, 1 + REAL_TO_INT(obj->getBodyModule()->getHealth() / kind.hit));
	}

	/// what a drone may dive at, wherever it stands
	Bool isPrey( const Object *obj )
	{
		return (obj->isKindOf(KINDOF_VEHICLE) || obj->isKindOf(KINDOF_INFANTRY) || obj->isKindOf(KINDOF_STRUCTURE)) && alive(obj) && !obj->isContained()
			&& !obj->isKindOf(KINDOF_PROJECTILE) && !obj->isKindOf(KINDOF_UNATTACKABLE) && obj->getBodyModule() && !obj->getBodyModule()->isIndestructible()
			&& UAHud_sideOfObject(obj) != 0 && (!obj->isKindOf(KINDOF_AIRCRAFT) || onTheGround(obj));
	}

	/// down on the victim, or back up to the height of its locomotor
	void steer( Object *drone, const Object *victim )
	{
		Locomotor *way = drone->getAIUpdateInterface() ? drone->getAIUpdateInterface()->getCurLocomotor() : nullptr;
		if (!way)
			return;
		way->restorePreferredHeightFromTemplate();
		if (!alive(victim))
			return;
		Coord3D at = *drone->getPosition();
		const Real height = 6.0f + DIVE_SLOPE * flat(at, *victim->getPosition()), above = at.z - victim->getPosition()->z;
		if (height >= way->getPreferredHeight())
			return;
		way->setPreferredHeight(height);
		if (above > height)
		{
			at.z -= min(DIVE_STEP, above - height);
			drone->setPosition(&at);
		}
	}

	void huntDrones()
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		for (size_t i = 0; i < s_drones.size(); )
		{
			Object *drone = TheGameLogic->findObjectByID(s_drones[i].id);
			if (alive(drone) && frame < s_drones[i].until)
			{
				steer(drone, TheGameLogic->findObjectByID(s_drones[i].victim));
				++i;
				continue;
			}
			if (alive(drone))
				drone->kill();
			s_drones.erase(s_drones.begin() + i);
		}
		if (s_drones.empty() || frame % 5 != 3)
			return;

		struct Prey { Object *obj; Int rank[SWARMS], room[SWARMS]; };
		std::vector<Prey> prey;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!isPrey(obj))
				continue;
			Prey p = { obj, {}, {} };
			for (Int k = 0; k < SWARMS; ++k)
			{
				p.room[k] = enough(SWARM[k], obj, &p.rank[k]);
				if (p.room[k] <= 0)
					p.rank[k] = -1;
			}
			for (const Drone& d : s_drones)
				p.room[d.kind - SWARM] -= d.victim == obj->getID();
			prey.push_back(p);
		}
		for (Drone& d : s_drones)
		{
			Object *drone = TheGameLogic->findObjectByID(d.id);
			AIUpdateInterface *ai = drone->getAIUpdateInterface();
			if (!ai || alive(TheGameLogic->findObjectByID(d.victim)))
				continue;
			d.victim = INVALID_ID;
			d.arrived = d.arrived || flat(*drone->getPosition(), d.at) < d.kind->circle || ai->isIdle();
			if (!d.arrived)
				continue;
			const Int side = UAHud_sideOfObject(drone), k = d.kind - SWARM;
			Prey *best = nullptr;
			Real least = 0.0f;
			for (Int full = 0; full < 2 && !best; ++full)			// first those that still need one, then whatever stands
				for (Prey& p : prey)
				{
					if (UAHud_sideOfObject(p.obj) == side || p.rank[k] < 0 || (!full && p.room[k] <= 0) || flat(*p.obj->getPosition(), d.at) > d.kind->circle)
						continue;
					const Real cost = p.rank[k] * 1000.0f + flat(*p.obj->getPosition(), *drone->getPosition());
					if (!best || cost < least)
					{
						best = &p;
						least = cost;
					}
				}
			if (!best)
			{
				d.until = min(d.until, frame + 8 * SECOND);			// an empty place: they wait a little and fall
				continue;
			}
			--best->room[k];
			d.victim = best->obj->getID();
			d.until = max(d.until, frame + 10 * SECOND);
			ai->aiAttackObject(best->obj, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			if (UASelfTest_on())
				fprintf(stderr, "[SUPER] drone %u dives at %s %u, frame %u\n", drone->getID(), best->obj->getTemplate()->getName().str(), best->obj->getID(), frame);
		}
	}

	Bool sending( const Object *from )
	{
		return std::any_of(s_sites.begin(), s_sites.end(), [from]( const Site& o ) { return o.from == from->getID(); });
	}

	void send( const Swarm& kind, const Object *from, const Coord3D& at )
	{
		if (!sending(from))
			s_sites.push_back(Site{ &kind, from->getID(), at, TheGameLogic->getFrame() + kind.first, kind.count });
	}

	//------------------------------------------------------------------------------------------- Iran
	struct Decoy { ObjectID id; Coord3D at; Bool known, placed; };
	std::vector<Decoy> s_decoys;

	/// his own side always reads what it is; the enemy once a scout or a drone has come near, or when it bursts
	void watchDecoys()
	{
		const WideChar *word = UA_T(L"\u043e\u0431\u043c\u0430\u043d\u043a\u0430", L"decoy");
		static const NameKeyType detector = NAMEKEY("StealthDetectorUpdate");
		std::vector<Object *> eyes;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!alive(obj))
				continue;
			if (obj->getTemplate()->getName() == DECOY
				&& std::none_of(s_decoys.begin(), s_decoys.end(), [obj]( const Decoy& o ) { return o.id == obj->getID(); }))
				s_decoys.push_back(Decoy{ obj->getID(), *obj->getPosition(), FALSE, FALSE });
			if (!s_decoys.empty() && (obj->isKindOf(KINDOF_DRONE) || (obj->isKindOf(KINDOF_AIRCRAFT) && obj->isSignificantlyAboveTerrain()) || obj->findUpdateModule(detector) != nullptr))
				eyes.push_back(obj);
		}
		for (size_t i = 0; i < s_decoys.size(); )
		{
			Decoy& d = s_decoys[i];
			Object *obj = TheGameLogic->findObjectByID(d.id);
			if (!alive(obj))
			{
				TheInGameUI->addFloatingText(UnicodeString(word), &d.at, GameMakeColor(242, 181, 58, 255));
				s_decoys.erase(s_decoys.begin() + i);
				continue;
			}
			++i;
			d.at = *obj->getPosition();
			const Int side = UAHud_sideOfObject(obj);
			for (const Object *eye : eyes)
				d.known = d.known || (UAHud_sideOfObject(eye) != side && UAHud_sideOfObject(eye) != 0 && flat(*eye->getPosition(), d.at) < DECOY_KNOWN);
			if (Drawable *draw = obj->getDrawable())
				if (d.known || UAHud_side(ThePlayerList->getLocalPlayer()) == side)
					draw->setCaptionText(UnicodeString(word));
			AIUpdateInterface *ai = obj->getAIUpdateInterface();
			if (d.placed || !ai || !ai->isIdle() || obj->getControllingPlayer()->getPlayerType() != PLAYER_COMPUTER)
				continue;
			d.placed = TRUE;
			Coord3D to = d.at;											// towards the middle of the map, a little beside the last one
			Region3D map;
			TheTerrainLogic->getExtent(&map);
			const Real dx = 0.5f * (map.lo.x + map.hi.x) - to.x, dy = 0.5f * (map.lo.y + map.hi.y) - to.y, way = max(1.0f, sqrtf(dx * dx + dy * dy)), beside = 40.0f * ((Int)(d.id % 5) - 2);
			to.x += (dx * DECOY_AHEAD - dy * beside) / way;
			to.y += (dy * DECOY_AHEAD + dx * beside) / way;
			to.z = UABridge_top(to.x, to.y);
			ai->aiMoveToPosition(&to, CMD_FROM_AI);
		}
	}

	void openCarriers()
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		for (size_t i = 0; i < s_carriers.size(); )
		{
			Carrier& c = s_carriers[i];
			Object *missile = TheGameLogic->findObjectByID(c.missile);
			if (c.missile == INVALID_ID)
			{
				for (Object *obj = TheGameLogic->getFirstObject(); obj && !missile; obj = obj->getNextObject())
					if (obj->getProducerID() == c.from && !obj->isDestroyed() && obj->getTemplate()->getName() == CARRIER
						&& std::none_of(s_carriers.begin(), s_carriers.end(), [obj]( const Carrier& o ) { return o.missile == obj->getID(); }))
						missile = obj;
				if (missile)
					c.missile = missile->getID();
			}
			const Bool gone = c.missile != INVALID_ID && !alive(missile);
			if (missile && !gone)
				c.last = *missile->getPosition();
			if (!gone && frame < c.until)
			{
				++i;
				continue;
			}
			if (gone && flat(c.last, c.at) < CARRIER_MISS)
			{
				if (const FXList *fx = TheFXListStore->findFXList(OPENS))
					FXList::doFXPos(fx, &c.last);
				UASound_at("UA_ClusterOpens", c.at);
				for (Int b = 0; b < BOMBLETS; ++b)
				{
					Real x, y;
					spread(b, BOMBLETS, &x, &y);
					Coord3D to = c.at, from = c.last;
					to.x += x * BOMBLET_CIRCLE;
					to.y += y * BOMBLET_CIRCLE;
					to.z = UABridge_top(to.x, to.y);
					from.x += x * 12.0f;
					from.y += y * 12.0f;
					fall(BOMBLET, BOMBLET_HIT, BOMBLET_FX, c.owner, from, to, frame, 40 + (b * 37) % 45);		// a rattle of a second and a half
				}
				if (UASelfTest_on())
					fprintf(stderr, "[SUPER] opened at %.0f %.0f %.0f, frame %u\n", c.last.x, c.last.y, c.last.z, frame);
			}
			s_carriers.erase(s_carriers.begin() + i);
		}
	}

	//------------------------------------------------------------------------------------------- Russia
	/// somewhere in a circle round it; the random numbers of the game logic, so it is the same for everybody
	Coord3D astray( Coord3D at, Real most )
	{
		const Real angle = GameLogicRandomValueReal(0.0f, 2.0f * PI);
		const Real r = most * sqrtf(GameLogicRandomValueReal(0.0f, 1.0f));
		at.x += r * Cos(angle);
		at.y += r * Sin(angle);
		return at;
	}

	void dropRods()
	{
		static const Real AROUND[RODS][2] = { { 0.0f, 0.0f }, { 13.0f, 9.0f }, { -11.0f, 14.0f }, { 4.0f, -17.0f }, { -16.0f, -6.0f }, { 18.0f, -8.0f } };
		const UnsignedInt frame = TheGameLogic->getFrame();
		for (size_t i = 0; i < s_volleys.size(); )
		{
			Volley& v = s_volleys[i];
			if (frame >= v.next)
			{
				const Real along = (v.done - 0.5f * (BLOWS - 1)) * BLOW_STEP;
				const Coord3D blow = astray(v.at, MISS_BLOW);
				for (Int r = 0; r < RODS; ++r)
				{
					Coord3D to = astray(blow, MISS_ROD), from;
					to.x += v.cosine * along + AROUND[r][0];
					to.y += v.sine * along + AROUND[r][1];
					to.z = UABridge_top(to.x, to.y);
					from = to;
					from.z += ROD_FROM;
					fall(ROD, ROD_HIT, ROD_FX, v.owner, from, to, frame + r, ROD_FALLS);
				}
				Coord3D ground = blow;
				ground.x += v.cosine * along;
				ground.y += v.sine * along;
				UASound_at("UA_RodBlow", ground);					// the blow is ROD_FALLS frames into it
				v.next = frame + ORESHNIK_EVERY;
				++v.done;
			}
			if (v.done >= BLOWS)
				s_volleys.erase(s_volleys.begin() + i);
			else
				++i;
		}
	}

	//------------------------------------------------------------------------------------------- what falls
	void moveFalling()
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		for (size_t i = 0; i < s_falling.size(); )
		{
			const Falling f = s_falling[i];
			Object *obj = TheGameLogic->findObjectByID(f.id);
			if (alive(obj) && frame < f.lands)
			{
				if (frame > f.starts)
				{
					const Real t = (Real)(frame - f.starts) / (f.lands - f.starts);
					Coord3D at;
					at.set(f.a.x + (f.b.x - f.a.x) * t, f.a.y + (f.b.y - f.a.y) * t, f.a.z + (f.b.z - f.a.z) * t);
					obj->setPosition(&at);
				}
				++i;
				continue;
			}
			s_falling.erase(s_falling.begin() + i);
			if (!alive(obj))
				continue;
			obj->setPosition(&f.b);
			if (const WeaponTemplate *hit = TheWeaponStore->findWeaponTemplate(f.hit))
				TheWeaponStore->createAndFireTempWeapon(hit, obj, &f.b);
			if (const FXList *fx = TheFXListStore->findFXList(f.fx))			// a weapon without a gun shows none of its own
				FXList::doFXPos(fx, &f.b);
			TheGameLogic->destroyObject(obj);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void UASuper_launched( const Object *from, const SpecialPowerTemplate *power, const Coord3D *at )
{
	if (!from || !power || !at)
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	const AsciiString& name = power->getName();
	for (const Swarm& kind : SWARM)
		if (name == kind.power)
			send(kind, from, *at);
	if (name == KHORRAMSHAHR)
		s_carriers.push_back(Carrier{ from->getID(), INVALID_ID, *at, *at, frame + 60 * SECOND, from->getControllingPlayer() });
	else if (name == ORESHNIK)
	{
		const Real dx = at->x - from->getPosition()->x, dy = at->y - from->getPosition()->y, way = sqrtf(dx * dx + dy * dy);
		s_volleys.push_back(Volley{ astray(*at, MISS_ALL), way > 1.0f ? dx / way : 1.0f, way > 1.0f ? dy / way : 0.0f, frame + ORESHNIK_FIRST, 0, from->getControllingPlayer() });
	}
}

void UASuper_fall( const char *name, const char *hit, const char *fx, Player *owner, const Coord3D& a, const Coord3D& b, UnsignedInt starts, UnsignedInt lasts )
{
	fall(name, hit, fx, owner, a, b, starts, max(lasts, (UnsignedInt)1));
}

void UASuper_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	if (frame != s_last + 1)										// another match or a loaded one
	{
		s_sites.clear();
		s_drones.clear();
		s_carriers.clear();
		s_falling.clear();
		s_volleys.clear();
		s_decoys.clear();
	}
	s_last = frame;
	launchDrones();
	if (!s_drones.empty())
		huntDrones();
	if (frame % 15 == 7)
		watchDecoys();
	if (!s_carriers.empty())
		openCarriers();
	if (!s_volleys.empty())
		dropRods();
	if (!s_falling.empty())
		moveFalling();
}

Int UASuper_priceSeen( const Object *obj )
{
	const ThingTemplate *kind = obj->getTemplate();
	if (kind->getName() == DECOY && std::none_of(s_decoys.begin(), s_decoys.end(), [obj]( const Decoy& d ) { return d.id == obj->getID() && d.known; }))
		if (const ThingTemplate *real = TheThingFactory->findTemplate(DECOY_OF, FALSE))
			kind = real;
	return kind->calcCostToBuild(obj->getControllingPlayer());
}

Bool UASuper_huntsTroops( const SpecialPowerTemplate *power )
{
	return power && (power->getName() == SWARM[ATLAS].power || power->getName() == KHORRAMSHAHR);
}
