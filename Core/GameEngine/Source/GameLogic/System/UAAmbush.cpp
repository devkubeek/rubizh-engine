// UA build, Rubizh map: machines in ambush, see UAAmbush.h.
// Game logic: runs the same way on every computer, no random numbers.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <map>
#include <vector>

#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "GameClient/UAHud.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UAAmbush.h"
#include "GameLogic/UACover.h"
#include "GameLogic/UASave.h"
#include "GameLogic/UASight.h"
#include "GameLogic/Weapon.h"
#include "WWMath/wwmath.h"

namespace
{
	const Int SECOND = LOGICFRAMES_PER_SECOND, EVERY = 10;
	const Int GROWTH = 3;																///< a bush counts 2, a tree 1
	const Real AROUND = 45.0f;													///< from the middle of the hull
	const Real AMONG = 28.0f;														///< growth so close stands before the hull itself: it looks hidden too
	const Real STEP = 13.0f, APART = 34.0f;							///< search for a thicket; from machine to machine
	const Real LONG_ARM = 300.0f;												///< artillery does not lie in ambush
	const Real OPENS = 0.85f, OPENS_MEN = 80.0f;				///< part of the range for machines; world units for soldiers
	const Int TRIES = 3;
	const Real SLOW = 0.6f, DRIFT = 20.0f;
	const Int SETTLED = 2 * SECOND, FIRST_FLIES = 4 * SECOND, FIRST_LASTS = SECOND;	///< hidden so long before; the first shot on its way; a burst counts as one shot

	struct Post
	{
		Bool ordered, going, hidden, lane, open, slow;
		UnsignedInt still, since;													///< it stands from this frame on; hidden from this one on, 0 = no
		UnsignedInt fight, shot;													///< first and last shot of this fight, 0 = none
		UnsignedInt first, struck;												///< the first shot counts until this frame; it has hit in this one
		Coord3D at;
		Int tries;																				///< thickets it has driven to for this order
		Real nearest;																			///< square distance to the nearest enemy machine in range at the last look, 0 = none
	};
	std::map<ObjectID, Post> s_posts;
	Bool s_loaded = FALSE;														///< the posts come from a saved match
	Bool s_on = FALSE;
	Int s_orders = 0, s_drives = 0, s_firsts = 0, s_found = 0, s_flashes = 0, s_stopped = 0, s_nowhere = 0;		///< self-test

	Real flat2( const Coord3D& a, const Coord3D& b ) { return sqr(a.x - b.x) + sqr(a.y - b.y); }
	Bool isBot( const Object *obj ) { return obj->getControllingPlayer()->getPlayerType() == PLAYER_COMPUTER; }

	Real reachOf( const Object *obj )
	{
		const Weapon *w = obj->getCurrentWeapon();
		return w ? w->getAttackRange(obj) : 0.0f;
	}

	UnsignedInt lastShot( const Object *obj )
	{
		UnsignedInt last = 0;
		for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
			if (const Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)i))
				last = max(last, w->getLastShotFrame());
		return last;
	}

	Post fresh( Bool ordered )
	{
		Post p = {};
		p.ordered = ordered;
		return p;
	}

	/// the nearest thicket where nobody of ours stands or goes
	Bool thicketNear( const Object *unit, const std::vector<Coord3D>& taken, Real around, Int growth, Coord3D *best )
	{
		const Coord3D here = *unit->getPosition();
		Region3D map;
		TheTerrainLogic->getExtent(&map);
		Real least = sqr(UAAMBUSH_LOOK);
		Bool found = FALSE;
		const Int n = REAL_TO_INT(UAAMBUSH_LOOK / STEP);
		for (Int y = -n; y <= n; ++y)
			for (Int x = -n; x <= n; ++x)
			{
				Coord3D p;
				p.set(here.x + x * STEP, here.y + y * STEP, 0.0f);
				const Real d2 = flat2(p, here);
				if (d2 >= least || p.x < map.lo.x + 40.0f || p.y < map.lo.y + 40.0f || p.x > map.hi.x - 40.0f || p.y > map.hi.y - 40.0f
					|| TheTerrainLogic->isUnderwater(p.x, p.y) || TheTerrainLogic->isCliffCell(p.x, p.y) || UASight_growth(p, around) < growth)
					continue;
				Bool free_ = TRUE;
				for (const Coord3D& t : taken)
					free_ = free_ && flat2(t, p) >= sqr(APART);
				p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
				if (!free_ || TheTerrainLogic->getHighestLayerForDestination(&p) != LAYER_GROUND || !unit->getAIUpdateInterface()->isPathAvailable(&p))
					continue;
				least = d2;
				*best = p;
				found = TRUE;
			}
		return found;
	}

	/// sends it into a thicket; first where the branches touch the hull, then thick ones, because a tree or two fall on the way in
	Bool send( Object *obj, Post& p, std::vector<Coord3D>& taken )
	{
		Coord3D to;
		if (!thicketNear(obj, taken, AMONG, GROWTH + 1, &to) && (UASight_growth(*obj->getPosition(), AROUND) >= GROWTH
			|| (!thicketNear(obj, taken, AROUND, GROWTH + 2, &to) && !thicketNear(obj, taken, AROUND, GROWTH, &to))))
			return FALSE;
		p.going = TRUE;
		p.at = to;
		p.still = 0;
		++p.tries;
		++s_drives;
		taken.push_back(to);
		obj->getAIUpdateInterface()->aiMoveToPosition(&to, CMD_FROM_AI);
		return TRUE;
	}

	/// places of the others
	void placesOf( const std::vector<Object *>& without, std::vector<Coord3D>& taken )
	{
		for (const auto& of : s_posts)
			if (const Object *other = TheGameLogic->findObjectByID(of.first))
				if (std::find(without.begin(), without.end(), other) == without.end())
					taken.push_back(of.second.going ? of.second.at : *other->getPosition());
	}

	struct Viewer { Coord3D at; Real range2; Int side; };
	struct Prey { const Object *obj; Int side; Bool machine; };

	void look( UnsignedInt frame )
	{
		std::vector<Viewer> viewers;
		std::vector<Prey> prey;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->isDestroyed() || obj->isEffectivelyDead())
				continue;
			const Int side = UAHud_sideOfObject(obj);
			if (side == 0)
				continue;
			const Real range = obj->getShroudClearingRange();
			if (range > 0.0f && !obj->isContained())
			{
				const Bool over = !UASight_isBlocked(obj) || strstr(obj->getTemplate()->getName().str(), "WatchTower");
				viewers.push_back(Viewer{ *obj->getPosition(), sqr(over ? range : min(range, obj->isKindOf(KINDOF_INFANTRY) ? UAAMBUSH_CLOSE_MEN : UAAMBUSH_CLOSE)), side });
			}
			if (obj->isContained() || UASight_flies(obj) || !(obj->isKindOf(KINDOF_VEHICLE) || obj->isKindOf(KINDOF_INFANTRY)))
				continue;
			prey.push_back(Prey{ obj, side, obj->isKindOf(KINDOF_VEHICLE) });
			// a machine of a bot that stands in the growth without work
			if (obj->isKindOf(KINDOF_VEHICLE) && !s_posts.count(obj->getID()) && UAAmbush_fits(obj) && isBot(obj) && obj->getAIUpdateInterface()->isIdle() && UASight_growth(*obj->getPosition(), AROUND) >= GROWTH)
				s_posts[obj->getID()] = fresh(FALSE);
		}
		for (auto it = s_posts.begin(); it != s_posts.end(); )
		{
			Object *obj = TheGameLogic->findObjectByID(it->first);
			Post& p = it->second;
			if (!obj || obj->isDestroyed() || obj->isEffectivelyDead() || !UAAmbush_fits(obj) || (!p.ordered && (!isBot(obj) || obj->getAIUpdateInterface()->isMoving())))
			{
				const Bool lane = p.lane;
				it = s_posts.erase(it);
				if (lane && obj && !obj->isDestroyed())
					obj->handlePartitionCellMaintenance();
				continue;
			}
			++it;
			AIUpdateInterface *ai = obj->getAIUpdateInterface();
			const Coord3D at = *obj->getPosition();
			const Int side = UAHud_sideOfObject(obj);
			const Bool moves = ai->isMoving();
			// it never runs after a target or after somebody who has hit it; an order of the player is another matter
			if (p.ordered && !p.going && p.still != 0 && moves && ai->getLastCommandSource() == CMD_FROM_AI && !isBot(obj))
			{
				ai->aiIdle(CMD_FROM_AI);
				++s_stopped;
			}
			const Int growth = UASight_growth(at, AROUND);
			p.slow = moves && p.ordered && growth > 0;
			if (moves)
			{
				if (flat2(at, p.at) > sqr(DRIFT) || p.going)
					p.still = 0;
			}
			else
			{
				// it has arrived, but its own tracks have broken the cover: once more
				if (p.going && growth < GROWTH && p.tries < TRIES)
				{
					std::vector<Coord3D> taken(1, at);
					placesOf(std::vector<Object *>(1, obj), taken);
					if (send(obj, p, taken))
						continue;
				}
				p.going = FALSE;
				if (p.still == 0)
				{
					p.still = frame;
					p.at = at;
				}
			}
			const Bool covered = p.still != 0 && frame - p.still >= (UnsignedInt)SECOND && growth >= GROWTH;
			// the fight: from its first shot until it has been quiet for long enough
			const UnsignedInt shot = lastShot(obj);
			if (p.fight != 0 && frame - p.shot >= (UnsignedInt)UAAMBUSH_QUIET && frame - shot >= (UnsignedInt)UAAMBUSH_QUIET)
				p.fight = 0;
			if (shot != 0 && shot > p.shot && frame - shot < (UnsignedInt)UAAMBUSH_QUIET)
			{
				if (p.fight == 0)
				{
					p.fight = shot;
					p.struck = 0;
					p.first = p.since != 0 && shot - p.since >= (UnsignedInt)SETTLED ? shot + FIRST_FLIES : 0;
				}
				p.shot = shot;
			}
			Bool seen = FALSE;
			for (const Viewer& v : viewers)
				if (v.side != side && flat2(v.at, at) < v.range2)
				{
					seen = TRUE;
					break;
				}
			const Bool flashes = p.fight != 0 && frame - p.fight >= (UnsignedInt)UAAMBUSH_BURST;
			const Bool hidden = covered && !seen && !flashes;
			if (p.hidden && !hidden && covered)
				++(seen ? s_found : s_flashes);
			if (UASelfTest_on() && hidden != p.hidden)
				fprintf(stderr, "[AMBUSH] frame %u %s at %.0f %.0f %s (growth %d%s%s%s)\n", frame, obj->getTemplate()->getName().str(), at.x, at.y, hidden ? "hidden" : "not hidden", growth, seen ? ", seen" : "", flashes ? ", flashes" : "", moves ? ", moves" : "");
			p.hidden = hidden;
			p.since = !hidden ? 0 : p.since != 0 ? p.since : frame;
			// when to open fire
			const Real range = reachOf(obj);
			const Int player = obj->getControllingPlayer()->getPlayerIndex();
			p.open = !covered || p.fight != 0 || UACover_hitLately(obj, 3 * SECOND);
			Real nearest = 0.0f;
			for (size_t i = 0; i < prey.size() && !p.open; ++i)
			{
				const Prey& e = prey[i];
				if (e.side != 3 - side)
					continue;
				const Real d2 = flat2(*e.obj->getPosition(), at), wide = e.obj->getGeometryInfo().getBoundingCircleRadius();
				if (d2 >= sqr(range + wide) || e.obj->getShroudedStatus(player) > OBJECTSHROUD_PARTIAL_CLEAR)
					continue;
				p.open = d2 < sqr((e.machine ? OPENS * range : min(range, OPENS_MEN)) + wide);
				if (e.machine && (nearest == 0.0f || d2 < nearest))
					nearest = d2;
			}
			// who drives past farther off does not get away: fire as soon as he comes no closer
			p.open = p.open || (nearest != 0.0f && p.nearest != 0.0f && nearest >= p.nearest);
			p.nearest = nearest;
			if (covered != p.lane)
			{
				p.lane = covered;
				obj->handlePartitionCellMaintenance();						// it looks around again, now through the branches
			}
		}
	}

	const Post *postOf( const Object *obj )
	{
		if (s_posts.empty() || !obj)
			return nullptr;
		const auto it = s_posts.find(obj->getID());
		return it == s_posts.end() ? nullptr : &it->second;
	}

	Bool firstCounts( const Post& p, UnsignedInt frame )
	{
		if (p.struck != 0)
			return frame - p.struck <= (UnsignedInt)FIRST_LASTS;
		// the shot may hit before the next look has noticed it
		return p.first >= frame || (p.fight == 0 && p.since != 0 && frame - p.since >= (UnsignedInt)SETTLED);
	}
}

void UAAmbush_xfer( Xfer *xfer )
{
	UASave_map(xfer, s_posts);
	s_loaded = xfer->getXferMode() == XFER_LOAD;
}

//-------------------------------------------------------------------------------------------------
void UAAmbush_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	if (frame != s_last + 1 || frame < 5)			// another match or a loaded one
	{
		if (!s_loaded)
			s_posts.clear();
		s_on = FALSE;
		s_orders = s_drives = s_firsts = s_found = s_flashes = s_stopped = s_nowhere = 0;
	}
	s_loaded = FALSE;
	s_last = frame;
	if (frame % EVERY != 6)
		return;
	if (!s_on)
		s_on = UASight_on() && TheScriptEngine && TheScriptEngine->getCounter("RzA6Clock") != nullptr;
	if (s_on)
		look(frame);
}

void UAAmbush_order( Player *player, const std::vector<ObjectID>& units, Bool hold, Bool turns )
{
	if (!s_on || !player)
		return;
	std::vector<Object *> all;
	Bool every = TRUE;
	for (ObjectID id : units)
	{
		Object *obj = TheGameLogic->findObjectByID(id);
		if (!obj || obj->getControllingPlayer() != player || !UAAmbush_fits(obj))
			continue;
		all.push_back(obj);
		every = every && UAAmbush_holds(obj);
	}
	if (all.empty())
		return;
	if (!hold || (turns && every))
	{
		for (const Object *obj : all)
			if (Post *p = const_cast<Post *>(postOf(obj)))
				p->ordered = FALSE;													// the next look lets it go
		return;
	}
	++s_orders;
	std::vector<Coord3D> taken;
	placesOf(all, taken);
	std::vector<Object *> look_;
	for (Object *obj : all)														// who stands well stays
	{
		if (!UAAmbush_holds(obj))
			s_posts[obj->getID()] = fresh(TRUE);
		if (UASight_growth(*obj->getPosition(), AMONG) >= GROWTH)
		{
			obj->getAIUpdateInterface()->aiIdle(CMD_FROM_AI);
			taken.push_back(*obj->getPosition());
		}
		else
			look_.push_back(obj);
	}
	for (Object *obj : look_)
	{
		Post& p = s_posts[obj->getID()];
		p.tries = 0;
		if (!send(obj, p, taken))
		{
			obj->getAIUpdateInterface()->aiIdle(CMD_FROM_AI);
			if (UASight_growth(*obj->getPosition(), AROUND) < GROWTH)
				++s_nowhere;
		}
	}
}

Real UAAmbush_reach( const Object *obj, Real range )
{
	const Post *p = postOf(obj);
	if (!p || p->still == 0)
		return range;
	return p->open ? min(range, reachOf(obj)) : 0.0f;
}

Real UAAmbush_speed( const Object *obj )
{
	const Post *p = postOf(obj);
	return p && p->slow ? SLOW : 1.0f;
}

Real UAAmbush_treeReach( const Object *obj, Real reach )
{
	return UAAmbush_holds(obj) ? 0.45f * reach : reach;
}

Real UAAmbush_damage( const Object *source, const Object *victim, Real amount )
{
	const Post *p = postOf(source);
	if (!p || !victim->isKindOf(KINDOF_VEHICLE) || UAHud_sideOfObject(victim) != 3 - UAHud_sideOfObject(source) || !firstCounts(*p, TheGameLogic->getFrame()))
		return amount;
	return amount * (UAAMBUSH_FIRST / 100.0f);
}

/// the hit was real, not only reckoned
void UAAmbush_struck( const Object *source, const Object *victim )
{
	Post *p = const_cast<Post *>(postOf(source));
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (!p || p->struck != 0 || !victim->isKindOf(KINDOF_VEHICLE) || !firstCounts(*p, frame))
		return;
	if (p->fight == 0)																	// before the look has noticed the shot
		p->fight = p->shot = max(1u, lastShot(source));
	p->struck = frame;
	++s_firsts;
	if (UASelfTest_on())
		fprintf(stderr, "[AMBUSH] frame %u first hit by %s on %s\n", frame, source->getTemplate()->getName().str(), victim->getTemplate()->getName().str());
}

//-------------------------------------------------------------------------------------------------
Bool UAAmbush_fits( const Object *obj )
{
	if (!obj->isKindOf(KINDOF_VEHICLE) || obj->isKindOf(KINDOF_AIRCRAFT) || obj->isKindOf(KINDOF_DRONE) || obj->isKindOf(KINDOF_DOZER) || obj->isKindOf(KINDOF_HARVESTER) || obj->isKindOf(KINDOF_IMMOBILE)
		|| !obj->isKindOf(KINDOF_CAN_ATTACK) || !obj->getControllingPlayer() || UAHud_sideOfObject(obj) == 0 || !obj->getAIUpdateInterface() || obj->isContained() || UASight_flies(obj)
		|| obj->getLayer() != LAYER_GROUND || obj->isDisabledByType(DISABLED_UNMANNED))
		return FALSE;
	const Real range = reachOf(obj);
	return range > 20.0f && range < LONG_ARM;
}

Bool UAAmbush_holds( const Object *obj )
{
	const Post *p = postOf(obj);
	return p && p->ordered;
}

UAAmbushState UAAmbush_state( const Object *obj )
{
	const Post *p = postOf(obj);
	return !p || !p->ordered ? UAAMBUSH_NONE : p->hidden ? UAAMBUSH_HIDDEN : p->still == 0 ? UAAMBUSH_GOES : p->lane ? UAAMBUSH_SEEN : UAAMBUSH_OPEN;
}

Bool UAAmbush_hidden( const Object *obj )
{
	const Post *p = postOf(obj);
	return p && p->hidden;
}

Int UAAmbush_lane( const Object *viewer )
{
	const Post *p = postOf(viewer);
	return p && p->lane ? UAAMBUSH_LANE : 0;
}

Bool UAAmbush_picks( const Object *obj )
{
	const Post *p = postOf(obj);
	return p && p->lane;
}

void UAAmbush_print()
{
	Int ordered = 0, hidden = 0;
	for (const auto& of : s_posts)
	{
		ordered += of.second.ordered ? 1 : 0;
		hidden += of.second.hidden ? 1 : 0;
	}
	fprintf(stderr, "[AMBUSH] frame %u %s: %d machines, %d by order, %d hidden; orders %d, drove to a thicket %d, found none %d, kept from running %d; first hits %d, found %d, given away by flashes %d\n", TheGameLogic->getFrame(), s_on ? "on" : "off",
		(Int)s_posts.size(), ordered, hidden, s_orders, s_drives, s_nowhere, s_stopped, s_firsts, s_found, s_flashes);
}
