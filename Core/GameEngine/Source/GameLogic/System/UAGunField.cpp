// UA build, Rubizh map: guns out on the map, see UAGunField.h.
// Game logic: runs the same way on every computer. Nothing is saved: after loading the guns are found again by looking.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <map>
#include <vector>

#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/UAHud.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UABase.h"
#include "GameLogic/UAGunField.h"
#include "GameLogic/UATrench.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"

namespace
{
	const Real ROUND_TRENCH = 340.0f, ROUND_GATE = 260.0f, ROUND_CORNER = 220.0f;
	const Real FROM_TRENCH = 300.0f, FROM_GATE = 420.0f;	///< of the enemy, at least; a gun that reaches farther stands farther away
	const Real SPARE = 40.0f;
	const Real BESIDE_ROAD = 34.0f;							///< from the middle of the road of the waves to the edge of a gun
	const UnsignedInt LOOK = 10;
	const char *const CORNERS[] = { "RzCrRW", "RzCrPW", "RzCrRE", "RzCrPE", "RzFdSW", "RzFdSE" };

	struct Gun { Int owner; Bool begun; };			///< begun: still being built
	std::map<ObjectID, Gun> s_guns;
	UnsignedInt s_next[MAX_PLAYER_COUNT] = {};	///< from this frame on the next one may be begun
	UnsignedInt s_looked = 0;

	std::vector<std::vector<Coord2D> > s_roads;	///< of the waves
	const Waypoint *s_roadsOf = nullptr;
	UnsignedInt s_roadsFrame = 0;

	Real away2( const Coord3D& a, const Coord3D& b ) { return sqr(a.x - b.x) + sqr(a.y - b.y); }

	Bool ourMap() { return TheScriptEngine && TheScriptEngine->getCounter("RzA6Clock") != nullptr; }

	Bool stands( const Object *obj ) { return obj && !obj->isEffectivelyDead() && !obj->isDestroyed() && !obj->testStatus(OBJECT_STATUS_SOLD); }

	/// tunnels are ways, not guns: they go on standing where they like
	Bool isTunnel( const AsciiString& name ) { return name == "DF_Tunnel" || name == "NorthKorea_TurretBunker"; }

	void readRoads()
	{
		const Waypoint *first = TheTerrainLogic->getFirstWaypoint();
		const UnsignedInt frame = TheGameLogic->getFrame();
		const Bool same = first == s_roadsOf && frame >= s_roadsFrame && !s_roads.empty();
		s_roadsFrame = frame;
		if (same)
			return;
		s_roadsOf = first;
		s_roads.clear();
		for (Int side = 0; side < 2; ++side)
			for (Int lane = 0; lane < 3; ++lane)
			{
				AsciiString label;
				label.format("Lane%c%d", side == 0 ? 'W' : 'E', lane);
				std::map<Int, Coord2D> all;				// by number: the order of the road
				for (const Waypoint *w = first; w; w = w->getNext())
					if (w->getPathLabel1() == label)
						all[(Int)w->getID()] = Coord2D{ w->getLocation()->x, w->getLocation()->y };
				std::vector<Coord2D> road;
				for (const auto& p : all)
					road.push_back(p.second);
				if (road.size() > 1)
					s_roads.push_back(road);
			}
	}

	/// is a piece of a road nearer than this
	Bool onRoad( const Coord3D& at, Real close )
	{
		readRoads();
		for (const std::vector<Coord2D>& road : s_roads)
			for (size_t i = 0; i + 1 < road.size(); ++i)
			{
				const Real dx = road[i + 1].x - road[i].x, dy = road[i + 1].y - road[i].y, px = at.x - road[i].x, py = at.y - road[i].y;
				const Real length2 = dx * dx + dy * dy, t = length2 > 0.0f ? max(0.0f, min(1.0f, (px * dx + py * dy) / length2)) : 0.0f;
				if (sqr(px - dx * t) + sqr(py - dy * t) < sqr(close))
					return TRUE;
			}
		return FALSE;
	}

	/// a gate tower of a side, 0..5, while it stands
	const Object *tower( Int side, Int i )
	{
		AsciiString name;
		name.format("Rz%cG%d%d", side == 1 ? 'W' : 'E', i / 2, i % 2);
		const Object *obj = TheScriptEngine->getUnitNamed(name);
		return stands(obj) ? obj : nullptr;
	}
}

Bool UAGunField_rules( const ThingTemplate *plan )
{
	return plan && (plan->isKindOf(KINDOF_FS_BASE_DEFENSE) || plan->getName() == "UA_Okop") && !isTunnel(plan->getName()) && ourMap();
}

Bool UAGunField_home( Real x, Real y, Int side )
{
	return UABase::inside(x, y, side == 2) || UABase::yard(x, y, side == 2);
}

Bool UAGunField_outside( const Object *obj )
{
	if (!obj || !obj->isKindOf(KINDOF_STRUCTURE) || !obj->getControllingPlayer() || !UAGunField_rules(obj->getTemplate()))
		return FALSE;
	const Int side = UAHud_side(obj->getControllingPlayer());
	return side != 0 && !UAGunField_home(obj->getPosition()->x, obj->getPosition()->y, side);
}

Real UAGunField_reach( const ThingTemplate *plan )
{
	const Real MAP_WIDE = 3000.0f, WITH_MEN = 240.0f;			///< the men in a trench or a bunker shoot, it has no weapon of its own
	WeaponSetFlags plain;
	plain.clear();
	const WeaponTemplateSet *set = plan->findWeaponTemplateSet(plain);
	WeaponBonus none;
	Real most = 0.0f;
	for (Int slot = 0; set && slot < WEAPONSLOT_COUNT; ++slot)
	{
		const WeaponTemplate *w = set->getNth((WeaponSlotType)slot);
		if (w && !w->isContactWeapon() && (w->getAntiMask() & WEAPON_ANTI_GROUND) && w->getAttackRange(none) < MAP_WIDE)
			most = max(most, w->getAttackRange(none));
	}
	return (most > 0.0f ? most : WITH_MEN) + plan->getTemplateGeometryInfo().getBoundingSphereRadius();
}

Int UAGunField_places( Int side, UAGunPlace out[], Int most )
{
	Int n = 0;
	if (side == 0 || !ourMap())
		return 0;
	const UATrenchPlace *all = nullptr;
	const Int trenches = UATrench_all(&all);
	for (Int i = 0; i < trenches && n < most; ++i)
		if (all[i].holder == side)
			out[n++] = UAGunPlace{ all[i].at, ROUND_TRENCH };
	for (Int i = 0; i < 6 && n < most; ++i)
		if (const Object *obj = tower(side, i))
			out[n++] = UAGunPlace{ *obj->getPosition(), ROUND_GATE };
	for (const char *name : CORNERS)
	{
		const Object *obj = n < most ? TheScriptEngine->getUnitNamed(AsciiString(name)) : nullptr;
		if (stands(obj) && obj->getControllingPlayer() && UAHud_side(obj->getControllingPlayer()) == side)
			out[n++] = UAGunPlace{ *obj->getPosition(), ROUND_CORNER };
	}
	return n;
}

Int UAGunField_most( const Player *player ) { return player->getPlayerType() == PLAYER_COMPUTER ? UAGUN_MOST_BOT : UAGUN_MOST; }

Int UAGunField_count( const Player *player )
{
	Int n = 0;
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (obj->isKindOf(KINDOF_STRUCTURE) && obj->getControllingPlayer() == player && stands(obj) && UAGunField_outside(obj))
			++n;
	return n;
}

Int UAGunField_wait( const Player *player )
{
	const UnsignedInt frame = TheGameLogic->getFrame(), next = player ? s_next[player->getPlayerIndex()] : 0;
	return next > frame ? (Int)((next - frame + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND) : 0;
}

void UAGunField_rule( const ThingTemplate *plan, Int side, UAGunRule *out )
{
	out->side = side;
	out->road = plan->getTemplateGeometryInfo().getBoundingCircleRadius() + BESIDE_ROAD;
	out->opens = UAGunField_places(side, out->open, UAGunRule::MOST);
	out->shuts = 0;
	const Real reach = UAGunField_reach(plan) + SPARE;
	const UATrenchPlace *all = nullptr;
	const Int trenches = UATrench_all(&all);
	for (Int i = 0; i < trenches && out->shuts < UAGunRule::MOST; ++i)
		if (all[i].holder == 3 - side)
			out->shut[out->shuts++] = UAGunPlace{ all[i].at, max(FROM_TRENCH, reach) };
	for (Int i = 0; i < 6 && out->shuts < UAGunRule::MOST; ++i)
		if (const Object *obj = tower(3 - side, i))
			out->shut[out->shuts++] = UAGunPlace{ *obj->getPosition(), max(FROM_GATE, reach) };
}

UAGunWhy UAGunRule::at( const Coord3D& at ) const
{
	if (UAGunField_home(at.x, at.y, 3 - side))
		return UAGUN_ENEMY;
	Bool on = FALSE;
	for (Int i = 0; i < opens && !on; ++i)
		on = away2(at, open[i].at) < sqr(open[i].reach);
	if (!on)
		return UAGUN_FAR;
	for (Int i = 0; i < shuts; ++i)
		if (away2(at, shut[i].at) < sqr(shut[i].reach))
			return UAGUN_ENEMY;
	return onRoad(at, road) ? UAGUN_ROAD : UAGUN_FREE;
}

UAGunWhy UAGunField_check( const ThingTemplate *plan, const Coord3D& at, const Player *player )
{
	const Int side = player ? UAHud_side(player) : 0;
	if (side == 0 || !UAGunField_rules(plan) || UAGunField_home(at.x, at.y, side))
		return UAGUN_FREE;
	if (UAGunField_count(player) >= UAGunField_most(player))
		return UAGUN_FULL;
	if (UAGunField_wait(player) > 0)
		return UAGUN_SOON;
	UAGunRule rule;
	UAGunField_rule(plan, side, &rule);
	return rule.at(at);
}

void UAGunField_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame % LOOK != 3)
		return;
	if (frame != s_looked + LOOK)							// a new match or a loaded one
	{
		s_guns.clear();
		for (UnsignedInt& next : s_next)
			next = 0;
	}
	s_looked = frame;
	if (!ourMap())
		return;
	std::map<ObjectID, Gun> now;
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (obj->isKindOf(KINDOF_STRUCTURE) && !obj->isEffectivelyDead() && !obj->isDestroyed() && UAGunField_outside(obj))
			now[obj->getID()] = Gun{ obj->getControllingPlayer()->getPlayerIndex(), obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) };
	for (const auto& g : s_guns)
		if (now.find(g.first) == now.end() && !g.second.begun)		// one that was called off while it was built costs no time
		{
			s_next[g.second.owner] = frame + UAGUN_WAIT;
			if (UASelfTest_on())
				fprintf(stderr, "[GUNS] player %d lost gun %d on the map, frame %u\n", g.second.owner, (Int)g.first, frame);
		}
	s_guns.swap(now);
}
