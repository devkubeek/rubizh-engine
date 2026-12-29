// UA build, Rubizh map: infantry under fire looks for cover, see UACover.h.
// Game logic: runs the same way on every computer, no random numbers.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <map>
#include <vector>

#include "Common/MapObject.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "GameClient/UAHud.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UABlast.h"
#include "GameLogic/UACover.h"
#include "GameLogic/UACrew.h"
#include "GameLogic/UADig.h"
#include "GameLogic/UAField.h"
#include "GameLogic/UAHitFrom.h"
#include "GameLogic/UARescue.h"
#include "GameLogic/UASight.h"
#include "GameLogic/UASpecOps.h"
#include "GameLogic/UATactics.h"
#include "GameLogic/UATrench.h"
#include "GameLogic/Weapon.h"
#include "WWMath/wwmath.h"

namespace
{
	const Int SECOND = LOGICFRAMES_PER_SECOND, EVERY = 5;				///< frames from look to look
	const Real REACH = 70.0f;																		///< farther he does not run
	const Real HOME = 90.0f;																		///< from where he stood when it began
	const Real TOGETHER = 40.0f;																///< a hit alarms the men of the same player as near as this
	const Real BEHIND = 6.0f, APART = 9.0f, AT = 7.0f;					///< from the wall, from man to man, so near he counts as there
	const Real LOW = 6.0f, NARROW = 4.0f, TREE = 5.0f;					///< lower and narrower things hide nobody; from the trunk
	const Real SHOULDER = 9.5f;																	///< what is not higher he fires over; a man is 12.5 tall
	const Real FRONT = 0.5f;																		///< cosine: 60 degrees to each side are covered
	const Real UPHILL = 14.0f, FASTER = 1.25f, NEARER = 20.0f;	///< difference of height; closer to the shooter he does not go
	const Real TREE_COSTS = 10.0f, MACHINE_COSTS = 6.0f;				///< a wall is better: worth so much more way
	const Int WALK = 5 * SECOND, REST = 6 * SECOND, NOTHING = 3 * SECOND;		///< at most on the way; until the next run; after a vain look
	const Int CALM = 8 * SECOND, LOW_FOR = 20 * SECOND, BOT_STAYS = 8 * SECOND, BOT_REST = 20 * SECOND;
	const size_t TRIES = 14, MEN = 16;													///< the dear questions for one man; men a look

	enum Kind { TREE_, THING, SCENE };
	typedef UACoverWall Solid;
	struct Man
	{
		Kind kind;
		ObjectID behind;																					///< only for a THING
		Coord3D spot, home;
		Real x, y;																								///< from him to the shooter
		UnsignedInt since, hit;																		///< when he set out; the last hit near him
		Bool in, goesOn;
		Real k = 0.0f, half = 0.0f, height = 0.0f;				///< of the wall: his place to the left of its middle, half its width, how high; half 0 = none
		Solid wall;																								///< the wall itself, as it was when he went there
		Coord3D goal;																							///< of the attack of a bot that goes on afterwards
	};
	std::map<ObjectID, Man> s_men;
	std::map<ObjectID, UnsignedInt> s_rest;											///< not before this frame
	Bool s_on = FALSE, s_wanted = UACOVER_ON;
	Int s_runs = 0, s_arrived = 0, s_vain = 0, s_lost = 0;			///< self-test

	struct Hit { Int player; Coord3D at; const Object *from; };
	struct Place { Real cost; Coord3D at; Kind kind; ObjectID behind; Real k = 0.0f, half = 0.0f, height = 0.0f; Solid wall; };

	/// scenery that the logic of the stock game does not know: half lengths of the models, seen from above, and how high
	struct Scenery { const char *name; Real major, minor, height; Int stuff; };
	const Scenery SCENERY[] = { { "UA_TwCarA", 9.1f, 4.4f, 7.4f, UASTUFF_METAL }, { "UA_TwCarB", 9.1f, 4.4f, 7.4f, UASTUFF_METAL }, { "UA_TwCarC", 9.1f, 4.4f, 8.7f, UASTUFF_METAL }, { "UA_TwVan", 9.9f, 4.8f, 11.5f, UASTUFF_METAL }, { "UA_TwWreck", 8.7f, 3.7f, 6.9f, UASTUFF_METAL },
		{ "UA_TwBus", 3.7f, 9.0f, 9.2f, UASTUFF_METAL }, { "UA_TwHeap", 11.0f, 8.0f, 5.5f, UASTUFF_STONE }, { "UA_TwFence", 0.8f, 20.0f, 6.7f, UASTUFF_WOOD }, { "UA_TwFenceB", 0.8f, 20.3f, 7.6f, UASTUFF_WOOD }, { "UA_TwFenceG", 0.8f, 20.4f, 7.6f, UASTUFF_WOOD },
		{ "UA_TwRocks1", 9.0f, 11.0f, 8.4f, UASTUFF_STONE }, { "UA_TwRocks2", 9.0f, 10.0f, 11.5f, UASTUFF_STONE }, { "UA_TwRocks3", 11.0f, 10.0f, 10.0f, UASTUFF_STONE }, { "UA_TwRocks4", 11.0f, 9.0f, 7.1f, UASTUFF_STONE }, { "UA_TwRocks5", 9.0f, 12.0f, 8.5f, UASTUFF_STONE } };
	std::vector<Solid> s_scenery;

	Real flat2( const Coord3D& a, const Coord3D& b ) { return sqr(a.x - b.x) + sqr(a.y - b.y); }

	void walk( Object *man, const Coord3D& to )			// exactly there, see UADig.cpp
	{
		std::vector<Coord3D> way(1, to);
		man->getAIUpdateInterface()->aiFollowExitProductionPath(&way, nullptr, CMD_FROM_AI);
	}

	Bool isBot( const Object *obj ) { return obj->getControllingPlayer()->getPlayerType() == PLAYER_COMPUTER; }

	Bool fits( const Object *obj )
	{
		if (!UADig_fits(obj) || !obj->getControllingPlayer() || obj->getLayer() != LAYER_GROUND || obj->testStatus(OBJECT_STATUS_IS_USING_ABILITY))
			return FALSE;
		const char *name = obj->getTemplate()->getName().str();
		return !UASpecOps_isPrecious(obj) && !strstr(name, "Mortar") && !strstr(name, "Fpv") && !UADig_has(obj) && !UACrew_busy(obj->getID()) && !UAHitFrom_busy(obj->getID())
			&& !UABlast_stops(obj) && !UARescue_busy(obj->getID());
	}

	/// nobody has told him to do what he does now
	Bool isFree( const Object *obj )
	{
		const AIUpdateInterface *ai = obj->getAIUpdateInterface();
		switch (ai->getAIStateType())
		{
			case AI_IDLE: case AI_GUARD_RETALIATE: return TRUE;
			case AI_ATTACK_OBJECT: return ai->getLastCommandSource() == CMD_FROM_AI;
			case AI_ATTACK_MOVE_TO: return isBot(obj) && ai->isAttacking();
			default: return FALSE;
		}
	}

	/// what may stand between two: nobody has to own it, but the living machines and walls of the enemy are no shelter
	Bool isSolid( const Object *obj, Solid *out )
	{
		if (obj->isDestroyed() || obj->isContained() || obj->isKindOf(KINDOF_NO_COLLIDE) || obj->isKindOf(KINDOF_PROJECTILE) || obj->isKindOf(KINDOF_MINE) || obj->isKindOf(KINDOF_BRIDGE)
			|| obj->isKindOf(KINDOF_BRIDGE_TOWER) || obj->isKindOf(KINDOF_AIRCRAFT) || obj->isKindOf(KINDOF_DRONE) || obj->isKindOf(KINDOF_INFANTRY) || UASight_flies(obj))
			return FALSE;
		const Bool machine = obj->isKindOf(KINDOF_VEHICLE);
		if (!machine && !obj->isKindOf(KINDOF_STRUCTURE) && !obj->isKindOf(KINDOF_IMMOBILE) && !obj->isKindOf(KINDOF_HULK))
			return FALSE;
		const AIUpdateInterface *ai = obj->getAIUpdateInterface();
		if (machine && ai && ai->isMoving())
			return FALSE;
		const GeometryInfo& g = obj->getGeometryInfo();
		out->major = g.getMajorRadius();
		out->minor = g.getGeomType() == GEOMETRY_BOX ? g.getMinorRadius() : -1.0f;		// -1: round
		if (g.getMaxHeightAbovePosition() < LOW || out->major < NARROW)
			return FALSE;
		out->obj = obj;
		out->at = *obj->getPosition();
		out->c = WWMath::Cosf(obj->getOrientation());
		out->s = WWMath::Sinf(obj->getOrientation());
		out->reach = g.getBoundingCircleRadius();
		out->machine = machine;
		out->height = g.getMaxHeightAbovePosition();
		out->stuff = UASTUFF_STONE;
		return TRUE;
	}

	/// half the width of the thing as the shooter sees it (x, y: the way to him)
	Real width( const Solid& o, Real x, Real y )
	{
		return o.minor < 0.0f ? o.major : fabsf(o.major * (o.s * x - o.c * y)) + fabsf(o.minor * (o.c * x + o.s * y));
	}

	/// how far behind its middle the thing ends, k to the side
	Real back( const Solid& o, Real x, Real y, Real k )
	{
		if (o.minor < 0.0f)
			return WWMath::Sqrtf(max(0.0f, sqr(o.major) - sqr(k)));
		// the line in the axes of the box: a point and a direction, away from the shooter
		const Real px = -y * k, py = x * k;
		const Real p[2] = { px * o.c + py * o.s, py * o.c - px * o.s }, d[2] = { -(x * o.c + y * o.s), -(y * o.c - x * o.s) }, half[2] = { o.major, o.minor };
		Real out = 1e6f;
		for (Int i = 0; i < 2; ++i)
			if (fabsf(d[i]) > 0.0001f)
				out = min(out, ((d[i] > 0.0f ? half[i] : -half[i]) - p[i]) / d[i]);
		return out;
	}

	/// it is dry level ground that he can reach in a straight line
	Bool open( const Object *man, const Coord3D& to )
	{
		const Coord3D& from = *man->getPosition();
		const LocomotorSet& legs = man->getAIUpdateInterface()->getLocomotorSet();
		Region3D map;
		TheTerrainLogic->getExtent(&map);
		Coord3D probe = to;
		return to.x > map.lo.x + 30.0f && to.y > map.lo.y + 30.0f && to.x < map.hi.x - 30.0f && to.y < map.hi.y - 30.0f && fabsf(to.z - from.z) < UPHILL
			&& TheTerrainLogic->getHighestLayerForDestination(&probe) == LAYER_GROUND && !TheTerrainLogic->isUnderwater(to.x, to.y) && !TheTerrainLogic->isCliffCell(to.x, to.y)
			&& TheAI->pathfinder()->validMovementPosition(FALSE, LAYER_GROUND, legs, &to)
			&& (flat2(from, to) < sqr(AT) || TheAI->pathfinder()->isLinePassable(man, legs.getValidSurfaces(), LAYER_GROUND, from, to, FALSE, TRUE));
	}

	/// who takes a trench of the map stays near it
	Bool leavesTrench( const Coord3D& from, const Coord3D& to )
	{
		const UATrenchPlace *places = nullptr;
		const Int n = UATrench_places(&places);
		for (Int i = 0; i < n; ++i)
			if (flat2(places[i].at, from) < sqr(UATRENCH_REACH) && flat2(places[i].at, to) > sqr(UATRENCH_REACH - 5.0f))
				return TRUE;
		return FALSE;
	}

	/// what he is behind still stands there, and he is at his place
	Bool stands( const Object *obj, const Man& m )
	{
		if (!m.in || flat2(*obj->getPosition(), m.spot) > sqr(AT + 3.0f))
			return FALSE;
		if (m.kind == SCENE)
			return TRUE;
		if (m.kind == TREE_)
			return UASight_treesNear(m.spot, TREE + 4.0f) > 0;
		const Object *thing = TheGameLogic->findObjectByID(m.behind);
		return thing && !thing->isDestroyed() && flat2(*thing->getPosition(), m.spot) < sqr(thing->getGeometryInfo().getBoundingCircleRadius() + BEHIND + AT);
	}

	Bool find( const Object *man, const Object *from, const std::vector<Solid>& solids, const Coord3D& home, Bool shoots, Place *found, Real *x, Real *y )
	{
		const Coord3D here = *man->getPosition(), foe = *from->getPosition();
		const CanAttackResult can = man->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, from, CMD_FROM_AI);
		const Bool fights = shoots && (can == ATTACKRESULT_POSSIBLE || can == ATTACKRESULT_POSSIBLE_AFTER_MOVING);
		const Weapon *gun = man->getCurrentWeapon();
		std::vector<Place> all;
		auto offer = [&]( Real px, Real py, Real more, Kind kind, ObjectID behind, Real k, Real half, Real height, const Solid *wall )
		{
			Place p;
			p.at.set(px, py, 0.0f);
			const Real way2 = flat2(here, p.at);
			if (way2 > sqr(REACH) || flat2(home, p.at) > sqr(HOME) || leavesTrench(here, p.at))
				return;
			for (const auto& other : s_men)
				if (other.first != man->getID() && flat2(other.second.spot, p.at) < sqr(APART))
					return;
			const Real gone = WWMath::Sqrtf(flat2(here, foe)) - WWMath::Sqrtf(flat2(p.at, foe));
			if (gone > NEARER)
				return;
			p.at.z = TheTerrainLogic->getGroundHeight(px, py);
			p.cost = WWMath::Sqrtf(way2) + more + max(0.0f, gone);
			p.kind = kind;
			p.behind = behind;
			p.k = k;
			p.half = half;
			p.height = height;
			if (wall)
				p.wall = *wall;
			all.push_back(p);
		};
		for (const Solid& o : solids)
		{
			if (flat2(o.at, here) > sqr(REACH + o.reach + BEHIND) || (o.obj && (o.obj == from || (UAHud_sideOfObject(o.obj) == UAHud_sideOfObject(from) && !o.obj->isEffectivelyDead()))))
				continue;
			const Real dx = foe.x - o.at.x, dy = foe.y - o.at.y, d = WWMath::Sqrtf(dx * dx + dy * dy);
			if (d < o.reach + BEHIND)
				continue;
			const Real fx = dx / d, fy = dy / d, half = width(o, fx, fy);
			if (half < NARROW)
				continue;
			const Real mine = max(-half, min(half, (here.y - o.at.y) * fx - (here.x - o.at.x) * fy));
			const Real sides[] = { mine, mine - APART - 1.0f, mine + APART + 1.0f, -half - 1.5f, half + 1.5f };
			for (Real k : sides)
			{
				if (fabsf(k) > half + 2.0f)
					continue;
				const Real t = back(o, fx, fy, max(0.5f - half, min(half - 0.5f, k))) + BEHIND;
				offer(o.at.x - fx * t - fy * k, o.at.y - fy * t + fx * k, o.machine ? MACHINE_COSTS : 0.0f, o.obj ? THING : SCENE, o.obj ? o.obj->getID() : INVALID_ID, k, half, o.height, &o);
			}
		}
		std::vector<Coord3D> trees;
		UASight_trees(here, REACH, trees);
		for (const Coord3D& t : trees)
		{
			const Real dx = foe.x - t.x, dy = foe.y - t.y, d = WWMath::Sqrtf(dx * dx + dy * dy);
			if (d > 2.0f * TREE)
				offer(t.x - dx / d * TREE, t.y - dy / d * TREE, TREE_COSTS, TREE_, INVALID_ID, 0.0f, 0.0f, 0.0f, nullptr);
		}
		std::stable_sort(all.begin(), all.end(), []( const Place& a, const Place& b ) { return a.cost < b.cost; });
		size_t tries = 0;
		for (const Place& p : all)
		{
			if (++tries > TRIES)
				break;
			if (!open(man, p.at))
				continue;
			// he has to reach the enemy with his gun from there, else he would come out again at once
			if (fights && gun && (!gun->isSourceObjectWithGoalPositionWithinAttackRange(man, &p.at, from, &foe) || TheAI->pathfinder()->isAttackViewBlockedByObstacle(man, p.at, from, foe)))
				continue;
			const Real dx = foe.x - p.at.x, dy = foe.y - p.at.y, d = max(1.0f, WWMath::Sqrtf(dx * dx + dy * dy));
			*x = dx / d;
			*y = dy / d;
			*found = p;
			return TRUE;
		}
		return FALSE;
	}

	/// one look at a man who has a place or is on his way; FALSE = forget him
	Bool live( Object *obj, Man& m, UnsignedInt frame )
	{
		AIUpdateInterface *ai = obj->getAIUpdateInterface();
		const AIStateType state = ai->getAIStateType();
		if (!m.in)
		{
			if (flat2(*obj->getPosition(), m.spot) < sqr(AT) && ai->isIdle())
			{
				m.in = TRUE;
				++s_arrived;
				return TRUE;
			}
			if (state == AI_FOLLOW_EXITPRODUCTION_PATH && ai->getLastCommandSource() == CMD_FROM_AI && frame - m.since < (UnsignedInt)WALK)
				return TRUE;
			if (state == AI_FOLLOW_EXITPRODUCTION_PATH && ai->getLastCommandSource() == CMD_FROM_AI)
				ai->aiIdle(CMD_FROM_AI);			// something stands in his way: he fights where he is
			++s_lost;
			if (m.goesOn && ai->isIdle())
				ai->aiAttackMoveToPosition(&m.goal, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			return FALSE;
		}
		if (m.goesOn && frame - m.since > (UnsignedInt)BOT_STAYS && (ai->isIdle() || state == AI_ATTACK_OBJECT))
		{
			s_rest[obj->getID()] = frame + BOT_REST;
			ai->aiAttackMoveToPosition(&m.goal, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			return FALSE;
		}
		if (!ai->isIdle() && !isFree(obj))
			return FALSE;											// an order
		// his target goes away: he lets it go and does not run after it into the fire
		if (state == AI_ATTACK_OBJECT && ai->isMoving() && frame - m.hit < (UnsignedInt)CALM && stands(obj, m))
			ai->aiIdle(CMD_FROM_AI);
		return stands(obj, m);
	}

	void look( UnsignedInt frame )
	{
		std::vector<Hit> hits;
		std::vector<Object *> men;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!obj->isKindOf(KINDOF_INFANTRY) || obj->isDestroyed() || !obj->getControllingPlayer() || UAHud_side(obj->getControllingPlayer()) == 0)
				continue;
			const BodyModuleInterface *body = obj->getBodyModule();
			const DamageInfo *last = body ? body->getLastDamageInfo() : nullptr;
			if (last && last->in.m_sourceID != INVALID_ID && body->getLastDamageTimestamp() && frame - *body->getLastDamageTimestamp() <= (UnsignedInt)EVERY && UADig_stops(last->in))
			{
				const Object *from = TheGameLogic->findObjectByID(last->in.m_sourceID);
				while (from && from->getContainedBy())
					from = from->getContainedBy();
				if (from && !from->isEffectivelyDead() && from != obj && from->getRelationship(obj) == ENEMIES && !UASight_flies(from))
					hits.push_back(Hit{ obj->getControllingPlayer()->getPlayerIndex(), *obj->getPosition(), from });
			}
			if (!obj->isEffectivelyDead())
				men.push_back(obj);
		}
		for (auto it = s_men.begin(); it != s_men.end(); )
		{
			Object *obj = TheGameLogic->findObjectByID(it->first);
			if (!obj || !fits(obj) || !live(obj, it->second, frame))
				it = s_men.erase(it);
			else
				++it;
		}
		if (hits.empty())
			return;

		std::vector<Solid> solids;
		auto isNear = [&]( const Solid& o )
		{
			for (const Hit& h : hits)
				if (flat2(h.at, o.at) < sqr(REACH + TOGETHER + o.reach + BEHIND))
					return true;
			return false;
		};
		for (const Solid& o : s_scenery)
			if (isNear(o))
				solids.push_back(o);
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			Solid o;
			if (isSolid(obj, &o) && isNear(o))
				solids.push_back(o);
		}
		size_t asked = 0;
		for (Object *obj : men)
		{
			const Hit *near_ = nullptr;
			for (const Hit& h : hits)
				if (h.player == obj->getControllingPlayer()->getPlayerIndex() && flat2(h.at, *obj->getPosition()) < sqr(TOGETHER) && (!near_ || flat2(h.at, *obj->getPosition()) < flat2(near_->at, *obj->getPosition())))
					near_ = &h;
			if (!near_ || !fits(obj))
				continue;
			const ObjectID id = obj->getID();
			const auto old = s_men.find(id);
			if (old != s_men.end())
			{
				old->second.hit = frame;
				const Real dx = near_->from->getPosition()->x - obj->getPosition()->x, dy = near_->from->getPosition()->y - obj->getPosition()->y;
				if (!old->second.in || dx * old->second.x + dy * old->second.y > FRONT * WWMath::Sqrtf(dx * dx + dy * dy))
					continue;										// on his way, or covered from there
			}
			const auto rest = s_rest.find(id);
			if ((rest != s_rest.end() && rest->second > frame) || !isFree(obj))
				continue;
			if (++asked > MEN)
				break;
			AIUpdateInterface *ai = obj->getAIUpdateInterface();
			const Bool attacks = ai->getAIStateType() == AI_ATTACK_MOVE_TO;
			if (!attacks && UADig_shelter(obj, REACH))		// a free place in a trench of his own is the best
			{
				s_rest[id] = frame + REST;
				if (old != s_men.end())
					s_men.erase(old);
				continue;
			}
			Man m;
			m.home = old != s_men.end() ? old->second.home : *obj->getPosition();
			m.goesOn = attacks || (old != s_men.end() && old->second.goesOn);
			m.goal.zero();
			if (attacks)
				m.goal = *ai->getGoalPosition();
			else if (m.goesOn)
				m.goal = old->second.goal;
			Place place;
			if (!find(obj, near_->from, solids, m.home, TRUE, &place, &m.x, &m.y))
			{
				s_rest[id] = frame + NOTHING;
				++s_vain;
				continue;
			}
			m.spot = place.at;
			m.kind = place.kind;
			m.behind = place.behind;
			m.k = place.k;
			m.half = place.half;
			m.height = place.height;
			m.wall = place.wall;
			m.since = m.hit = frame;
			m.in = FALSE;
			s_men[id] = m;
			s_rest[id] = frame + REST;
			++s_runs;
			walk(obj, m.spot);
			if (UASelfTest_on())
			{
				const Object *thing = TheGameLogic->findObjectByID(m.behind);
				fprintf(stderr, "[COVER] frame %u %s %d of player %d runs %.0f behind %s\n", frame, obj->getTemplate()->getName().str(), (Int)id, obj->getControllingPlayer()->getPlayerIndex(),
					WWMath::Sqrtf(flat2(*obj->getPosition(), m.spot)), thing ? thing->getTemplate()->getName().str() : m.kind == SCENE ? "scenery" : "a tree");
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void UACover_newGame()
{
	s_scenery.clear();
	for (MapObject *o = MapObject::getFirstMapObject(); o; o = o->getNext())
		for (const Scenery& kind : SCENERY)
			if (o->getThingTemplate() && o->getThingTemplate()->getName() == kind.name)
			{
				Solid s;
				s.obj = nullptr;
				s.at = *o->getLocation();
				s.major = kind.major;
				s.minor = kind.minor;
				s.c = WWMath::Cosf(o->getAngle());
				s.s = WWMath::Sinf(o->getAngle());
				s.reach = WWMath::Sqrtf(sqr(s.major) + sqr(s.minor));
				s.machine = FALSE;
				s.height = kind.height;
				s.stuff = kind.stuff;
				s_scenery.push_back(s);
				break;
			}
}

void UACover_broken( const Coord3D& at, Int side )
{
	for (size_t i = 0; i < s_scenery.size(); ++i)
	{
		Solid& o = s_scenery[i];
		if (o.stuff != UASTUFF_WOOD || flat2(o.at, at) > sqr(1.0f))
			continue;
		const Coord3D middle = o.at;
		const Real c = o.c, s = o.s, half = o.minor;
		// who was behind what is gone looks for another place at the next hit
		for (auto it = s_men.begin(); it != s_men.end(); )
		{
			const Real dx = it->second.spot.x - middle.x, dy = it->second.spot.y - middle.y, y = -s * dx + c * dy;
			const Bool his = it->second.kind == SCENE && fabsf(c * dx + s * dy) < BEHIND + 8.0f && fabsf(y) < half + 3.0f && (side == 0 || y * side > -2.0f);
			it = his ? s_men.erase(it) : std::next(it);
		}
		if (side == 0)
			s_scenery.erase(s_scenery.begin() + i);
		else
		{
			o.minor = 0.5f * half - 0.5f;
			o.at.x = middle.x + s * side * 0.5f * half;			// the middle of the half that stands: -side along its y axis (-s, c)
			o.at.y = middle.y - c * side * 0.5f * half;
			o.reach = WWMath::Sqrtf(sqr(o.major) + sqr(o.minor));
		}
		return;
	}
}

void UACover_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	if (frame != s_last + 1 || frame < 5)			// another match or a loaded one
	{
		s_men.clear();
		s_rest.clear();
		s_on = FALSE;
		s_runs = s_arrived = s_vain = s_lost = 0;
	}
	s_last = frame;
	if (!s_wanted || frame % EVERY != 1)
		return;
	if (!s_on)
		s_on = TheScriptEngine && TheScriptEngine->getCounter("RzA6Clock") != nullptr;
	if (!s_on)
		return;
	look(frame);
	if (frame % (60 * SECOND) == 1)
		for (auto it = s_rest.begin(); it != s_rest.end(); )
			it = it->second < frame ? s_rest.erase(it) : std::next(it);
}

Real UACover_damage( const Object *victim, const DamageInfoInput& in, Real amount )
{
	if (amount <= 0.0f || s_men.empty() || !victim->isKindOf(KINDOF_INFANTRY) || !UADig_stops(in) || UADig_holds(victim) || UAField_framesLeft(victim))
		return amount;
	const auto it = s_men.find(victim->getID());
	const Object *from = TheGameLogic->findObjectByID(in.m_sourceID);
	if (it == s_men.end() || !from || !stands(victim, it->second))
		return amount;
	const Real dx = from->getPosition()->x - victim->getPosition()->x, dy = from->getPosition()->y - victim->getPosition()->y;
	return dx * it->second.x + dy * it->second.y > FRONT * WWMath::Sqrtf(dx * dx + dy * dy) ? amount * (1.0f - (Real)UACOVER_LESS / 100.0f) : amount;
}

Real UACover_speed( const Object *obj )
{
	if (s_men.empty())
		return 1.0f;
	const auto it = s_men.find(obj->getID());
	return it != s_men.end() && !it->second.in && obj->getAIUpdateInterface()->getAIStateType() == AI_FOLLOW_EXITPRODUCTION_PATH ? FASTER : 1.0f;
}

Real UACover_reach( const Object *obj, Real range )
{
	if (s_men.empty())
		return range;
	const auto it = s_men.find(obj->getID());
	const Weapon *gun = obj->getCurrentWeapon();
	return it != s_men.end() && it->second.in && gun && TheGameLogic->getFrame() - it->second.hit < (UnsignedInt)CALM ? min(range, gun->getAttackRange(obj)) : range;
}

Bool UACover_holds( const Object *obj )
{
	if (s_men.empty())
		return FALSE;
	const auto it = s_men.find(obj->getID());
	return it != s_men.end() && stands(obj, it->second);
}

//-------------------------------------------------------------------------------------------------
Bool UACover_free( const Object *obj ) { return fits(obj) && isFree(obj); }
Bool UACover_open( const Object *man, const Coord3D& to ) { return open(man, to); }
void UACover_forget( ObjectID unit ) { s_men.erase(unit); }

Bool UACover_attackGoal( const Object *obj, Coord3D *goal )
{
	const AIUpdateInterface *ai = obj->getAIUpdateInterface();
	const auto it = s_men.find(obj->getID());
	if (it != s_men.end() && it->second.goesOn)
		*goal = it->second.goal;
	else if (ai && isBot(obj) && ai->getAIStateType() == AI_ATTACK_MOVE_TO && ai->getGoalPosition())
		*goal = *ai->getGoalPosition();
	else
		return FALSE;
	return TRUE;
}

Bool UACover_place( const Object *man, const Object *from, Coord3D *to )
{
	std::vector<Solid> solids;
	const Coord3D& here = *man->getPosition();
	for (const Solid& o : s_scenery)
		if (flat2(here, o.at) < sqr(REACH + o.reach + BEHIND))
			solids.push_back(o);
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		Solid o;
		if (isSolid(obj, &o) && flat2(here, o.at) < sqr(REACH + o.reach + BEHIND))
			solids.push_back(o);
	}
	Place place;
	Real x, y;
	if (!find(man, from, solids, here, FALSE, &place, &x, &y))
		return FALSE;
	*to = place.at;
	return TRUE;
}

void UACover_scenery( const Coord3D& at, Real reach, std::vector<UACoverWall>& out )
{
	for (const Solid& o : s_scenery)
		if (flat2(at, o.at) < sqr(reach + o.reach))
			out.push_back(o);
}

void UACover_walls( const Coord3D *at, Real reach, std::vector<UACoverWall>& out )
{
	if (at)
		UACover_scenery(*at, reach, out);
	else
		out.insert(out.end(), s_scenery.begin(), s_scenery.end());
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		Solid o;
		if (isSolid(obj, &o) && (!at || flat2(*at, o.at) < sqr(reach + o.reach)))
			out.push_back(o);
	}
}

Bool UACover_send( Object *man, const Coord3D& foe, const Coord3D& near_, Real reach, const std::vector<UACoverWall>& walls )
{
	if (!fits(man) || !s_wanted)
		return FALSE;
	std::vector<Place> all;
	const Int side = UAHud_sideOfObject(man);
	for (const Solid& o : walls)
	{
		if (flat2(o.at, near_) > sqr(reach + o.reach + BEHIND) || (o.obj && (o.obj->isDestroyed() || (UAHud_sideOfObject(o.obj) == 3 - side && !o.obj->isEffectivelyDead()))))
			continue;
		const Real dx = foe.x - o.at.x, dy = foe.y - o.at.y, d = WWMath::Sqrtf(dx * dx + dy * dy);
		if (d < o.reach + BEHIND)
			continue;
		const Real fx = dx / d, fy = dy / d, half = width(o, fx, fy);
		if (half < NARROW)
			continue;
		const Int places = max(1, min(6, (Int)(2.0f * half / APART)));			// side by side, as many as fit behind it
		for (Int i = 0; i < places; ++i)
		{
			const Real k = (i - 0.5f * (places - 1)) * (APART + 0.5f), t = back(o, fx, fy, max(0.5f - half, min(half - 0.5f, k))) + BEHIND;
			Place p;
			p.at.set(o.at.x - fx * t - fy * k, o.at.y - fy * t + fx * k, 0.0f);
			p.at.z = TheTerrainLogic->getGroundHeight(p.at.x, p.at.y);
			p.cost = WWMath::Sqrtf(flat2(near_, p.at)) + (o.machine ? 2.0f * MACHINE_COSTS : 0.0f);
			p.kind = o.obj ? THING : SCENE;
			p.behind = o.obj ? o.obj->getID() : INVALID_ID;
			p.k = k;
			p.half = half;
			p.height = o.height;
			p.wall = o;
			Bool free = p.cost < reach;
			for (const auto& other : s_men)
				free = free && (other.first == man->getID() || flat2(other.second.spot, p.at) >= sqr(APART - 1.0f));
			if (free)
				all.push_back(p);
		}
	}
	std::stable_sort(all.begin(), all.end(), []( const Place& a, const Place& b ) { return a.cost < b.cost; });
	const UnsignedInt frame = TheGameLogic->getFrame();
	for (size_t i = 0; i < all.size() && i < TRIES; ++i)
	{
		const Place& p = all[i];
		if (!open(man, p.at))
			continue;
		const Real dx = foe.x - p.at.x, dy = foe.y - p.at.y, d = max(1.0f, WWMath::Sqrtf(dx * dx + dy * dy));
		Man m;
		m.kind = p.kind;
		m.behind = p.behind;
		m.k = p.k;
		m.half = p.half;
		m.height = p.height;
		m.wall = p.wall;
		m.spot = m.home = p.at;
		m.x = dx / d;
		m.y = dy / d;
		m.since = frame;
		m.hit = frame;
		m.in = m.goesOn = FALSE;
		m.goal.zero();
		s_men[man->getID()] = m;
		walk(man, p.at);
		return TRUE;
	}
	return FALSE;
}

Bool UACover_isSent( const Object *man )
{
	const auto it = s_men.find(man->getID());
	return it != s_men.end() && !it->second.in;
}

Bool UACover_hitLately( const Object *man, Int frames )
{
	const BodyModuleInterface *body = man->getBodyModule();
	const DamageInfo *last = body ? body->getLastDamageInfo() : nullptr;
	return last && last->in.m_sourceID != INVALID_ID && last->in.m_damageType != DAMAGE_HEALING && body->getLastDamageTimestamp() && TheGameLogic->getFrame() - *body->getLastDamageTimestamp() <= (UnsignedInt)frames;
}

Bool UACover_kneels( const Object *obj )
{
	if (s_men.empty())
		return FALSE;
	const auto it = s_men.find(obj->getID());
	return it != s_men.end() && flat2(*obj->getPosition(), it->second.spot) < sqr(AT) && TheGameLogic->getFrame() - it->second.hit < (UnsignedInt)LOW_FOR;
}

Bool UACover_peek( const Object *obj, UACoverPeek *how )
{
	const Real REACHES = 5.5f;			// so far along the wall he may be drawn away from his place
	if (!UACover_kneels(obj))
		return FALSE;
	const Man& m = s_men.find(obj->getID())->second;
	how->side = 0;
	how->in = how->out = 0.0f;
	how->x = m.x;
	how->y = m.y;
	if (m.kind == TREE_)						// a trunk is narrow: each man has his side of it
	{
		how->side = obj->getID() % 2 ? 1 : -1;
		how->out = 2.6f * how->side;
		return TRUE;
	}
	if (m.half <= 0.0f)
		return FALSE;
	if (m.height <= SHOULDER)
		return TRUE;
	const Real edge = m.k < 0.0f ? -m.half : m.half;
	how->side = m.k < 0.0f ? -1 : 1;
	how->out = edge + 1.2f * how->side - m.k;
	how->in = edge - 2.6f * how->side - m.k;
	if (fabsf(how->out) > REACHES)
		return FALSE;									// the middle of a house: there is no corner here
	return TRUE;
}

Bool UACover_stop( const Coord3D& man, Real u, Real v, UACoverStop *out )
{
	const Man *m = nullptr;
	for (const auto& other : s_men)
		if (other.second.in && flat2(other.second.spot, man) < sqr(AT))
		{
			m = &other.second;
			break;
		}
	if (!m)
		return FALSE;
	const Real ground = TheTerrainLogic->getGroundHeight(m->spot.x, m->spot.y);
	out->x = m->x;
	out->y = m->y;
	if (m->kind == TREE_)
	{
		out->stuff = UASTUFF_WOOD;
		out->at.set(m->spot.x + m->x * (TREE - 1.0f) - m->y * (u - 0.5f) * 1.4f, m->spot.y + m->y * (TREE - 1.0f) + m->x * (u - 0.5f) * 1.4f, ground + 2.0f + 8.0f * v);
		return TRUE;
	}
	const Solid& o = m->wall;
	if (m->half <= 0.0f)
		return FALSE;
	// near the edge where he comes out, or along the top
	const Real edge = m->k < 0.0f ? -m->half : m->half, side = m->k < 0.0f ? -1.0f : 1.0f;
	Real k = m->height > SHOULDER && fabsf(edge - m->k) < 7.0f ? edge - side * (0.3f + 5.0f * u * u) : m->k + 7.0f * (u - 0.5f);
	k = max(0.4f - m->half, min(m->half - 0.4f, k));
	const Real front = back(o, -m->x, -m->y, -k);
	const Real top = m->height - 0.4f;
	out->at.set(o.at.x + m->x * front - m->y * k, o.at.y + m->y * front + m->x * k, 0.0f);
	out->at.z = TheTerrainLogic->getGroundHeight(out->at.x, out->at.y) + (m->height > SHOULDER ? 3.0f + 8.0f * v : top * (0.45f + 0.55f * v));
	if (out->at.z > ground + top + 2.0f)
		out->at.z = ground + top;
	if (o.minor > 0.0f)			// the face of the box that looks there
	{
		const Real a = m->x * o.c + m->y * o.s, b = m->y * o.c - m->x * o.s, px = out->at.x - o.at.x, py = out->at.y - o.at.y;
		const Real la = fabsf(px * o.c + py * o.s) - o.major, lb = fabsf(py * o.c - px * o.s) - o.minor;
		const Bool first = la > lb;
		const Real sign = (first ? a : b) < 0.0f ? -1.0f : 1.0f;
		out->x = sign * (first ? o.c : -o.s);
		out->y = sign * (first ? o.s : o.c);
	}
	out->stuff = o.stuff;
	if (m->kind == THING)
	{
		const Object *thing = TheGameLogic->findObjectByID(m->behind);
		const char *name = thing ? thing->getTemplate()->getName().str() : "";
		out->stuff = !strcmp(name, "UA_Lane7") || !strcmp(name, "UA_Lane8") ? UASTUFF_STRAW
			: !strcmp(name, "UA_Lane1") || !strcmp(name, "UA_Lane2") || (thing && (thing->isKindOf(KINDOF_VEHICLE) || thing->isKindOf(KINDOF_HULK))) ? UASTUFF_METAL : UASTUFF_STONE;
	}
	return TRUE;
}

Bool UACover_busy( ObjectID unit )
{
	const auto it = s_men.find(unit);
	return UATactics_busy(unit) || UARescue_busy(unit) || (it != s_men.end() && TheGameLogic->getFrame() - it->second.since < (UnsignedInt)BOT_STAYS);
}

void UACover_test( Bool on )
{
	s_wanted = on;
	s_men.clear();
	s_rest.clear();
}

void UACover_print()
{
	Int in = 0;
	for (const auto& m : s_men)
		in += m.second.in ? 1 : 0;
	fprintf(stderr, "[COVER] frame %u %s: %d runs, %d arrived, %d gave up, %d looks in vain; now %d in cover, %d on the way\n", TheGameLogic->getFrame(), s_on && s_wanted ? "on" : "off",
		s_runs, s_arrived, s_lost, s_vain, in, (Int)s_men.size() - in);
}
