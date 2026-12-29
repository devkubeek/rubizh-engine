// UA build, Rubizh map: tactics of the infantry, see UATactics.h.
// Game logic: runs the same way on every computer, no random numbers.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <map>
#include <set>
#include <vector>

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/UAHud.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UAAmbush.h"
#include "GameLogic/UABlast.h"
#include "GameLogic/UACover.h"
#include "GameLogic/UACrew.h"
#include "GameLogic/UADig.h"
#include "GameLogic/UADigLine.h"
#include "GameLogic/UAHide.h"
#include "GameLogic/UAHitFrom.h"
#include "GameLogic/UARescue.h"
#include "GameLogic/UASight.h"
#include "GameLogic/UASpecOps.h"
#include "GameLogic/UASave.h"
#include "GameLogic/UATactics.h"
#include "GameLogic/UATrench.h"
#include "GameLogic/Weapon.h"
#include "WWMath/wwmath.h"

namespace
{
	const Int SECOND = LOGICFRAMES_PER_SECOND, EVERY = 6;
	const Real TOGETHER = 160.0f;									///< men of one order as near as this to each other are one squad
	const Real SEES = 330.0f;											///< an enemy as near as this makes them go by bounds
	const Real BOUND = 62.0f, COVER = 48.0f;				///< one run; how far from its end they look for a cover
	const Real STEP = 13.0f;												///< from man to man in a wedge or an arc
	const Real THERE = 45.0f;
	const Int BOUND_LEAST = SECOND, BOUND_MOST = 5 * SECOND;
	const Int QUIET = 5 * SECOND;									///< without an enemy so long they march on
	const Int ASSAULT_MOST = 75 * SECOND, HOLD_WAIT = 4 * SECOND;
	const Int BOT_EVERY = 3 * SECOND, BOT_REST = 25 * SECOND;
	const Real BOT_SEES = 270.0f;
	const size_t BOT_LEAST = 3;
	enum { WHY_SMALL, WHY_TRENCH, WHY_NO_TANK, WHY_MEN, WHYS };

	enum State { MARCH, BOUNDS, WAITS, FIRES };
	struct Party
	{
		Int kind, state, player;
		std::vector<ObjectID> half[2];									///< 0 = base of fire, 1 = goes round; with bounds they change their work
		Int mover, side, leg;
		ObjectID target;
		Coord3D at;																			///< goal of the advance, last place of the target, or where the squad holds
		std::vector<Coord3D> way;
		UnsignedInt begun, since, enemy;								///< first frame, begin of this state or bound, last look at an enemy
	};
	std::vector<Party> s_parties;
	std::map<ObjectID, UnsignedInt> s_hold;						///< men who hold their place now: until this frame they wait for the common fire, 0 = they fire
	std::set<ObjectID> s_keep;												///< whose way is HOLD: after another order they hold again where it has brought them
	std::map<ObjectID, UnsignedInt> s_rest;						///< bots: no new tactic before this frame
	Bool s_loaded = FALSE;														///< the lists come from a saved match
	Bool s_on = FALSE;
	Int s_count[UATACTIC_KINDS] = {}, s_bounds = 0, s_struck = 0, s_byBots = 0, s_why[WHYS] = {};		///< self-test

	Real flat2( const Coord3D& a, const Coord3D& b ) { return sqr(a.x - b.x) + sqr(a.y - b.y); }
	Real flat( const Coord3D& a, const Coord3D& b ) { return WWMath::Sqrtf(flat2(a, b)); }

	Bool isBot( const Object *obj ) { return obj->getControllingPlayer()->getPlayerType() == PLAYER_COMPUTER; }

	Bool ready( const Object *obj )						/// nothing else has him in its hands
	{
		return UATactics_fits(obj) && !obj->testStatus(OBJECT_STATUS_IS_USING_ABILITY) && !UACrew_busy(obj->getID()) && !UAHitFrom_busy(obj->getID()) && !UABlast_stops(obj) && !UARescue_busy(obj->getID());
	}

	Real reachOf( const Object *obj )
	{
		const Weapon *w = obj->getCurrentWeapon();
		return w ? w->getAttackRange(obj) : 0.0f;
	}

	/// he carries something against armour
	Bool isRocketMan( const Object *obj )
	{
		const Weapon *w = obj->getWeaponInWeaponSlot(PRIMARY_WEAPON);
		const DamageType kind = w ? w->getDamageType() : DAMAGE_SMALL_ARMS;
		return kind == DAMAGE_INFANTRY_MISSILE || kind == DAMAGE_ARMOR_PIERCING || kind == DAMAGE_JET_MISSILES;
	}

	Coord3D point( Real x, Real y )
	{
		Coord3D p;
		p.set(x, y, TheTerrainLogic->getGroundHeight(x, y));
		return p;
	}

	Coord3D middle( const std::vector<Object *>& men )
	{
		Real x = 0.0f, y = 0.0f;
		for (const Object *m : men)
		{
			x += m->getPosition()->x;
			y += m->getPosition()->y;
		}
		return point(x / max((size_t)1, men.size()), y / max((size_t)1, men.size()));
	}

	/// the nearest enemy on the ground that this player sees
	Object *enemyNear( Int player, Int side, const Coord3D& at, Real reach, Bool tanksOnly )
	{
		Object *best = nullptr;
		Real least = sqr(reach);
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (UAHud_sideOfObject(obj) != 3 - side || obj->isDestroyed() || obj->isEffectivelyDead() || !(obj->isKindOf(KINDOF_VEHICLE) || obj->isKindOf(KINDOF_INFANTRY) || obj->isKindOf(KINDOF_STRUCTURE))
				|| !obj->isKindOf(KINDOF_CAN_ATTACK) || UASight_flies(obj) || obj->isKindOf(KINDOF_UNATTACKABLE) || (tanksOnly && !UAHide_isTank(obj)))
				continue;
			const Real d2 = flat2(*obj->getPosition(), at);
			if (d2 >= least || obj->getShroudedStatus(player) > OBJECTSHROUD_PARTIAL_CLEAR || (obj->testStatus(OBJECT_STATUS_STEALTHED) && !obj->testStatus(OBJECT_STATUS_DETECTED)))
				continue;
			least = d2;
			best = obj;
		}
		return best;
	}

	/// a man can stand there
	Bool standable( const Coord3D& p )
	{
		Region3D map;
		TheTerrainLogic->getExtent(&map);
		Coord3D probe = p;
		return p.x > map.lo.x + 40.0f && p.y > map.lo.y + 40.0f && p.x < map.hi.x - 40.0f && p.y < map.hi.y - 40.0f && !TheTerrainLogic->isUnderwater(p.x, p.y) && !TheTerrainLogic->isCliffCell(p.x, p.y)
			&& TheTerrainLogic->getHighestLayerForDestination(&probe) == LAYER_GROUND;
	}

	/// place number i of a wedge with its point at 'tip' and looking along (dx, dy)
	Coord3D inWedge( const Coord3D& tip, Real dx, Real dy, size_t i )
	{
		const Real row = (Real)((i + 1) / 2), side = i % 2 ? 1.0f : -1.0f;
		return point(tip.x - dx * STEP * row - dy * STEP * row * side, tip.y - dy * STEP * row + dx * STEP * row * side);
	}

	void go( Object *man, const Coord3D& to )
	{
		UACover_forget(man->getID());
		man->getAIUpdateInterface()->aiMoveToPosition(&to, CMD_FROM_AI);
	}

	void stop( Object *man ) { man->getAIUpdateInterface()->aiIdle(CMD_FROM_AI); }

	void release( ObjectID id )
	{
		for (Party& p : s_parties)
			for (std::vector<ObjectID>& half : p.half)
				half.erase(std::remove(half.begin(), half.end(), id), half.end());
		s_hold.erase(id);
	}

	std::vector<Object *> menOf( const std::vector<ObjectID>& ids )
	{
		std::vector<Object *> men;
		for (ObjectID id : ids)
			if (Object *obj = TheGameLogic->findObjectByID(id))
				men.push_back(obj);
		return men;
	}

	/// the best first for the flank: rockets, then the rest; every second man goes
	void divide( std::vector<Object *> men, Party& p )
	{
		std::sort(men.begin(), men.end(), []( const Object *a, const Object *b )
		{
			const Bool ra = isRocketMan(a), rb = isRocketMan(b);
			return ra != rb ? ra : a->getID() < b->getID();
		});
		for (size_t i = 0; i < men.size(); ++i)
			p.half[1 - i % 2].push_back(men[i]->getID());
	}

	/// one squad for an assault: against a tank most rockets go round, three to its side for one that keeps its front busy
	void divideFor( const Object *foe, const std::vector<Object *>& men, std::vector<Object *>& base, std::vector<Object *>& flank )
	{
		Bool rockets = FALSE;
		if (foe && UAHide_isTank(foe))
			for (Object *man : men)
				rockets = rockets || isRocketMan(man);
		if (rockets)
		{
			Int r = 0, n = 0;
			for (Object *man : men)
				(isRocketMan(man) ? (r++ % 4 == 1 ? base : flank) : (n++ % 4 == 3 ? flank : base)).push_back(man);
			return;
		}
		Party p;
		divide(men, p);
		base = menOf(p.half[0]);
		flank = menOf(p.half[1]);
	}

	/// runs a half of the squad to covers round a place, or into a wedge there
	void run( const std::vector<Object *>& men, const Coord3D& to, const Coord3D& foe, Real reach )
	{
		std::vector<UACoverWall> walls;
		UACover_walls(&to, reach + 30.0f, walls);
		const Real d = max(1.0f, flat(to, foe)), dx = (foe.x - to.x) / d, dy = (foe.y - to.y) / d;
		size_t open = 0;
		for (Object *man : men)
		{
			if (UACover_send(man, foe, to, reach, walls))
				continue;
			Coord3D place = inWedge(to, dx, dy, open++);
			if (!standable(place))
				place = to;
			go(man, place);
		}
	}

	Bool arrived( const std::vector<Object *>& men )
	{
		size_t there = 0;
		for (const Object *man : men)
			there += !man->getAIUpdateInterface()->isMoving() ? 1 : 0;
		return there >= men.size();
	}

	void begin( Party& p, Int player, Int kind )
	{
		p.kind = kind;
		p.player = player;
		p.state = MARCH;
		p.mover = p.side = p.leg = 0;
		p.target = INVALID_ID;
		p.begun = p.since = p.enemy = TheGameLogic->getFrame();
		++s_count[kind];
	}

	//---------------------------------------------------------------------------------------------
	void hold( Player *player, const std::vector<Object *>& men )
	{
		Party p;
		begin(p, player->getPlayerIndex(), UATACTIC_HOLD);
		p.state = WAITS;
		const Coord3D here = middle(men);
		p.at = here;
		Coord2D from;
		from.x = here.x;
		from.y = here.y;
		const Coord2D front = UADigLine_front(player, from);
		const Coord3D foe = point(here.x + front.x * 250.0f, here.y + front.y * 250.0f);
		std::vector<UACoverWall> walls;
		UACover_walls(&here, 110.0f, walls);
		std::vector<Object *> open;
		for (Object *man : men)
		{
			const ObjectID id = man->getID();
			p.half[0].push_back(id);
			s_hold[id] = TheGameLogic->getFrame() + 60 * SECOND;
			if (UADig_busy(man))
				continue;													// a trench is better than anything else
			stop(man);
			if (!UACover_send(man, foe, here, 85.0f, walls))
				open.push_back(man);
		}
		// the others lie down in an arc, the middle a little ahead
		for (size_t i = 0; i < open.size(); ++i)
		{
			const Real k = i - 0.5f * (open.size() - 1), across = k * STEP, ahead = 26.0f - 0.022f * across * across;
			const Coord3D to = point(here.x + front.x * ahead - front.y * across, here.y + front.y * ahead + front.x * across);
			go(open[i], standable(to) ? to : *open[i]->getPosition());
		}
		s_parties.push_back(p);
	}

	void advance( const std::vector<Object *>& men, const Coord3D& goal )
	{
		Party p;
		begin(p, men[0]->getControllingPlayer()->getPlayerIndex(), UATACTIC_CAREFUL);
		p.at = goal;
		divide(men, p);
		for (Object *man : men)
			stop(man);
		p.since = 0;														// the first look sends them on
		s_parties.push_back(p);
	}

	void assault( const std::vector<Object *>& base, const std::vector<Object *>& flank, Int player, Object *target, const Coord3D& at, Int side )
	{
		Party p;
		begin(p, player, UATACTIC_ASSAULT);
		for (const Object *man : base)
			p.half[0].push_back(man->getID());
		for (const Object *man : flank)
			p.half[1].push_back(man->getID());
		p.target = target ? target->getID() : INVALID_ID;
		p.at = target ? *target->getPosition() : at;
		const Coord3D from = middle(flank.empty() ? base : flank);
		p.side = side ? side : UATactics_bestSide(from, p.at);
		UATactics_ways(from, p.at, p.side, p.way);
		p.leg = 1;
		// the base: as near as its guns need it, behind something
		const Coord3D here = middle(base);
		Real reach = 1000.0f;
		Bool rockets = FALSE;								// against a tank they stay where only the rockets reach, the rifles wait for the flank
		if (target && UAHide_isTank(target))
			for (const Object *man : base)
				rockets = rockets || isRocketMan(man);
		for (const Object *man : base)
			if (!rockets || isRocketMan(man))
				reach = min(reach, max(80.0f, reachOf(man)));
		const Real d = max(1.0f, flat(here, p.at)), away = min(d, reach * (rockets ? 0.95f : 0.85f));
		const Coord3D post = point(p.at.x + (here.x - p.at.x) / d * away, p.at.y + (here.y - p.at.y) / d * away);
		for (Object *man : base)
			stop(man);
		for (Object *man : flank)
			stop(man);
		run(base, post, p.at, 40.0f);
		p.state = WAITS;							// the base keeps quiet until the flank is in its place, or somebody has found them
		for (const Object *man : base)
			s_hold[man->getID()] = p.begun + ASSAULT_MOST;
		size_t i = 0;
		const Real far_ = max(1.0f, flat(from, p.way[1]));
		for (Object *man : flank)
			go(man, inWedge(p.way[1], (p.way[1].x - from.x) / far_, (p.way[1].y - from.y) / far_, i++));
		s_parties.push_back(p);
	}

	//---------------------------------------------------------------------------------------------
	void liveHold( Party& p, std::vector<Object *>& men, UnsignedInt frame )
	{
		if (p.state == WAITS)
		{
			// together: as soon as one of them can hit an enemy and the squad is in its places, or somebody has found them
			Bool open = FALSE;
			const Bool settled = arrived(men) || frame - p.begun > (UnsignedInt)HOLD_WAIT;
			const Int side = UAHud_sideOfObject(men[0]);
			const Object *foe = enemyNear(p.player, side, middle(men), 300.0f, FALSE);
			for (const Object *man : men)
				open = open || UACover_hitLately(man, SECOND) || (foe && settled && flat(*man->getPosition(), *foe->getPosition()) - foe->getGeometryInfo().getBoundingCircleRadius() < 0.8f * reachOf(man));
			if (open)
			{
				p.state = FIRES;
				p.enemy = frame;
				for (const Object *man : men)
					s_hold[man->getID()] = 0;
			}
			return;
		}
		if (frame % (5 * EVERY) == 2 && enemyNear(p.player, UAHud_sideOfObject(men[0]), middle(men), 300.0f, FALSE))
			p.enemy = frame;
		if (frame - p.enemy > (UnsignedInt)(2 * QUIET))
		{
			p.state = WAITS;
			for (const Object *man : men)
				s_hold[man->getID()] = frame;
		}
	}

	/// FALSE = they are there
	Bool liveAdvance( Party& p, std::vector<Object *>& men, UnsignedInt frame )
	{
		const Int side = UAHud_sideOfObject(men[0]);
		const Coord3D here = middle(men);
		const Real d = max(1.0f, flat(here, p.at)), dx = (p.at.x - here.x) / d, dy = (p.at.y - here.y) / d;
		const Object *foe = enemyNear(p.player, side, here, SEES, FALSE);
		if (foe)
			p.enemy = frame;
		if (p.state == MARCH)
		{
			if (foe && d > THERE)
			{
				p.state = BOUNDS;
				p.since = 0;
				for (Object *man : men)
					stop(man);
			}
			else if (p.since == 0)
			{
				size_t i = 0;
				for (Object *man : men)
				{
					Coord3D to = inWedge(p.at, dx, dy, i++);
					if (!standable(to))
						to = p.at;
					UACover_forget(man->getID());
					man->getAIUpdateInterface()->aiAttackMoveToPosition(&to, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
				}
				p.since = frame;
			}
			else
			{
				Bool idle = TRUE;
				for (const Object *man : men)
					idle = idle && man->getAIUpdateInterface()->isIdle();
				if (idle || d < 12.0f)
					return FALSE;
			}
			return TRUE;
		}
		if (d < THERE)
			return FALSE;
		if (!foe && frame - p.enemy > (UnsignedInt)QUIET)
		{
			p.state = MARCH;
			p.since = 0;
			return TRUE;
		}
		std::vector<Object *> movers = menOf(p.half[p.mover]);
		const Bool there = arrived(movers);
		if (p.since != 0 && frame - p.since < (UnsignedInt)(there ? BOUND_LEAST : BOUND_MOST))
			return TRUE;
		p.mover = p.half[1 - p.mover].empty() ? p.mover : 1 - p.mover;
		movers = menOf(p.half[p.mover]);
		if (movers.empty())
			return TRUE;
		p.since = frame;
		const Coord3D from = middle(movers), foeAt = foe ? *foe->getPosition() : point(p.at.x + dx * 150.0f, p.at.y + dy * 150.0f);
		if (foe)
		{
			// near enough for all guns: they stay and fight, a run into the tracks helps nobody
			Real reach = 1000.0f;
			for (const Object *man : men)
				reach = min(reach, max(60.0f, reachOf(man)));
			if (flat(from, foeAt) - foe->getGeometryInfo().getBoundingCircleRadius() < 0.8f * reach)
				return TRUE;
		}
		++s_bounds;
		const Real step = min(d, BOUND);
		run(movers, point(from.x + dx * step, from.y + dy * step), foeAt, COVER);
		return TRUE;
	}

	/// out of the way of a tank that comes at him; TRUE = he runs
	Bool dodge( Object *man, const std::vector<Object *>& tanks )
	{
		const Coord3D& here = *man->getPosition();
		for (const Object *tank : tanks)
		{
			const Coord3D *v = tank->getPhysics() ? tank->getPhysics()->getVelocity() : nullptr;
			const Real fast = v ? WWMath::Sqrtf(v->x * v->x + v->y * v->y) : 0.0f;
			if (fast < 0.15f)
				continue;
			const Real dx = here.x - tank->getPosition()->x, dy = here.y - tank->getPosition()->y, ux = v->x / fast, uy = v->y / fast;
			const Real ahead = dx * ux + dy * uy, across = dy * ux - dx * uy, wide = tank->getGeometryInfo().getMinorRadius() + 7.0f;
			if (ahead < -4.0f || ahead > 55.0f || fabsf(across) > wide)
				continue;
			const Real s = across < 0.0f ? -1.0f : 1.0f, away = wide + 9.0f - fabsf(across);
			for (const Real k : { s, -s })
			{
				const Real far_ = k == s ? away : away + 2.0f * fabsf(across);
				const Coord3D to = point(here.x - uy * k * far_, here.y + ux * k * far_);
				if (standable(to))
				{
					go(man, to);
					return TRUE;
				}
			}
		}
		return FALSE;
	}

	void tanksNear( const Coord3D& at, Int side, Real reach, std::vector<Object *>& out )
	{
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (UAHide_isTank(obj) && UAHud_sideOfObject(obj) == 3 - side && !obj->isEffectivelyDead() && flat2(*obj->getPosition(), at) < sqr(reach))
				out.push_back(obj);
	}

	Bool liveAssault( Party& p, UnsignedInt frame )
	{
		std::vector<Object *> base = menOf(p.half[0]), flank = menOf(p.half[1]);
		const Object *any = !flank.empty() ? flank[0] : base[0];
		const Int side = UAHud_sideOfObject(any);
		Object *target = p.target != INVALID_ID ? TheGameLogic->findObjectByID(p.target) : nullptr;
		if (target && (target->isDestroyed() || target->isEffectivelyDead() || UAHud_sideOfObject(target) != 3 - side || target->isContained()))
			target = nullptr;
		if (!target)
		{
			target = enemyNear(p.player, side, p.at, 170.0f, FALSE);
			p.target = target ? target->getID() : INVALID_ID;
		}
		if (target)
		{
			p.enemy = frame;
			p.at = *target->getPosition();
		}
		if (p.state == WAITS)
		{
			Bool open = !target || flank.empty() || p.leg >= (Int)p.way.size();
			for (const Object *man : base)
				open = open || UACover_hitLately(man, SECOND);
			for (const Object *man : flank)
				open = open || UACover_hitLately(man, SECOND);
			if (open)
			{
				p.state = FIRES;
				for (ObjectID id : p.half[0])
					s_hold.erase(id);
			}
		}
		if (frame - p.begun > (UnsignedInt)ASSAULT_MOST || (!target && p.leg >= (Int)p.way.size() && frame - p.enemy > (UnsignedInt)QUIET))
			return FALSE;
		if (p.state == FIRES)
		{
			std::vector<Object *> tanks;
			tanksNear(p.at, side, 260.0f, tanks);
			if (!tanks.empty())
			{
				for (Object *man : base)
					dodge(man, tanks);
				if (p.leg >= (Int)p.way.size())
					for (Object *man : flank)
						dodge(man, tanks);
			}
		}
		// the base fires: a man who has his place takes the target of the squad
		if (target && p.state == FIRES)
			for (Object *man : base)
			{
				AIUpdateInterface *ai = man->getAIUpdateInterface();
				const Bool near_ = flat(*man->getPosition(), p.at) - target->getGeometryInfo().getBoundingCircleRadius() < reachOf(man);
				if (!ai->isIdle() || UACover_isSent(man) || !(near_ || p.leg >= (Int)p.way.size()))
					continue;
				const CanAttackResult can = man->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, target, CMD_FROM_AI);
				if (can == ATTACKRESULT_POSSIBLE || (!near_ && can == ATTACKRESULT_POSSIBLE_AFTER_MOVING))
					ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			}
		if (flank.empty())
			return target != nullptr || frame - p.enemy <= (UnsignedInt)QUIET;
		const Coord3D here = middle(flank);
		if (p.leg < (Int)p.way.size())
		{
			// the target may drive away: the rest of the way follows it
			const Bool last = p.leg + 1 == (Int)p.way.size();
			Real reach = 1000.0f;
			for (const Object *man : flank)
				if (isRocketMan(man) || reach > 999.0f)
					reach = min(reach, max(60.0f, reachOf(man)));
			const Bool open = target && UAHide_isTank(target) ? UAHide_aspect(target, here) < 0.3f : last;
			const Bool near_ = target && flat(here, p.at) - target->getGeometryInfo().getBoundingCircleRadius() < 0.85f * reach;
			if (near_ && open)
				p.leg = (Int)p.way.size();					// its flank lies open already
			else if (flat(here, p.way[p.leg]) < THERE || arrived(flank))
			{
				if (++p.leg < (Int)p.way.size())
				{
					std::vector<Coord3D> fresh;
					UATactics_ways(p.way[0], p.at, p.side, fresh);
					if (fresh.size() == p.way.size())
						p.way = fresh;
					const Coord3D& to = p.way[p.leg];
					const Real d = max(1.0f, flat(here, to));
					size_t i = 0;
					for (Object *man : flank)
						go(man, inWedge(to, (to.x - here.x) / d, (to.y - here.y) / d, i++));
				}
			}
			if (p.leg == (Int)p.way.size())
			{
				++s_struck;
				p.since = frame;
				if (UASelfTest_on())
					fprintf(stderr, "[TACTIC] frame %u player %d strikes from the flank, aspect %.2f, distance %.0f\n", frame, p.player, target ? UAHide_aspect(target, here) : 9.0f, flat(here, p.at));
				for (Object *man : flank)
					stop(man);
			}
			else
				return TRUE;
		}
		for (Object *man : flank)
		{
			AIUpdateInterface *ai = man->getAIUpdateInterface();
			if (!ai->isIdle())
				continue;
			const CanAttackResult can = target ? man->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, target, CMD_FROM_AI) : ATTACKRESULT_NOT_POSSIBLE;
			if (can == ATTACKRESULT_POSSIBLE || can == ATTACKRESULT_POSSIBLE_AFTER_MOVING)
				ai->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			else if (flat(*man->getPosition(), p.at) > 60.0f)
				ai->aiAttackMoveToPosition(&p.at, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		}
		return TRUE;
	}

	/// who is still in it; FALSE = the squad is over
	Bool muster( Party& p, std::vector<Object *>& men )
	{
		for (std::vector<ObjectID>& half : p.half)
			for (size_t i = 0; i < half.size(); )
			{
				Object *man = TheGameLogic->findObjectByID(half[i]);
				Bool stays = man && UATactics_fits(man) && man->getControllingPlayer()->getPlayerIndex() == p.player;
				// an order of the player; while a comrade is tended the squad waits for him
				if (stays && man->getAIUpdateInterface()->getLastCommandSource() == CMD_FROM_PLAYER && !(p.kind == UATACTIC_HOLD && UADig_busy(man)))
					stays = FALSE;
				if (stays && p.kind != UATACTIC_HOLD && UADig_busy(man))
					stays = FALSE;
				if (!stays)
				{
					s_hold.erase(half[i]);
					half.erase(half.begin() + i);
					continue;
				}
				if (ready(man))
					men.push_back(man);
				++i;
			}
		return !p.half[0].empty() || !p.half[1].empty();
	}

	//---------------------------------------------------------------------------------------------
	/// splits men who stand far from each other
	template <class F> void clusters( std::vector<Object *> men, Real reach, const F& each )
	{
		std::sort(men.begin(), men.end(), []( const Object *a, const Object *b ) { return a->getID() < b->getID(); });
		while (!men.empty())
		{
			std::vector<Object *> squad(1, men[0]), rest;
			for (size_t i = 1; i < men.size(); ++i)
				(flat2(*men[0]->getPosition(), *men[i]->getPosition()) < sqr(reach) ? squad : rest).push_back(men[i]);
			each(squad);
			men.swap(rest);
		}
	}

	/// people: an advance under the eyes of the enemy
	void watchAdvances()
	{
		std::vector<Object *> all;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->isKindOf(KINDOF_INFANTRY) && ready(obj) && !isBot(obj) && UAHud_sideOfObject(obj) != 0 && !UADig_busy(obj) && UATactics_of(obj) == UATACTIC_CAREFUL
				&& obj->getAIUpdateInterface()->getAIStateType() == AI_ATTACK_MOVE_TO && obj->getAIUpdateInterface()->getLastCommandSource() == CMD_FROM_PLAYER && obj->getAIUpdateInterface()->getGoalPosition())
				all.push_back(obj);
		for (Int i = 0; i < ThePlayerList->getPlayerCount() && !all.empty(); ++i)
		{
			std::vector<Object *> men;
			for (Object *obj : all)
				if (obj->getControllingPlayer()->getPlayerIndex() == i)
					men.push_back(obj);
			clusters(men, TOGETHER, [&]( const std::vector<Object *>& squad )
			{
				if (squad.size() < 3)
					return;
				const Coord3D goal = *squad[0]->getAIUpdateInterface()->getGoalPosition();
				for (const Object *man : squad)
					if (flat2(*man->getAIUpdateInterface()->getGoalPosition(), goal) > sqr(200.0f))
						return;
				if (enemyNear(i, UAHud_sideOfObject(squad[0]), middle(squad), SEES, FALSE))
					advance(squad, goal);
			});
		}
	}

	/// those who hold and were sent somewhere else: there they hold again
	void holdAgain()
	{
		std::map<Int, std::vector<Object *>> all;
		for (auto it = s_keep.begin(); it != s_keep.end(); )
		{
			Object *man = TheGameLogic->findObjectByID(*it);
			if (!man || !man->getControllingPlayer() || man->isEffectivelyDead())
			{
				it = s_keep.erase(it);
				continue;
			}
			if (!UATactics_busy(*it) && ready(man) && man->getAIUpdateInterface()->isIdle())
				all[man->getControllingPlayer()->getPlayerIndex()].push_back(man);
			++it;
		}
		for (auto& of : all)
			clusters(of.second, TOGETHER, [&]( const std::vector<Object *>& squad ) { hold(ThePlayerList->getNthPlayer(of.first), squad); });
	}

	void bots( UnsignedInt frame )
	{
		std::map<Int, std::vector<Object *>> all;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!obj->isKindOf(KINDOF_INFANTRY) || !ready(obj) || !isBot(obj) || UAHud_sideOfObject(obj) == 0 || UADig_busy(obj) || UATactics_busy(obj->getID()))
				continue;
			const auto rest = s_rest.find(obj->getID());
			const AIStateType state = obj->getAIUpdateInterface()->getAIStateType();
			if ((rest == s_rest.end() || rest->second < frame) && (state == AI_IDLE || state == AI_ATTACK_MOVE_TO || state == AI_ATTACK_OBJECT || state == AI_GUARD_RETALIATE || state == AI_MOVE_TO))
				all[obj->getControllingPlayer()->getPlayerIndex()].push_back(obj);
		}
		const UATrenchPlace *trenches = nullptr;
		const Int n = UATrench_places(&trenches);
		for (auto& of : all)
			clusters(of.second, 130.0f, [&]( const std::vector<Object *>& squad )
			{
				size_t rockets = 0;
				for (const Object *man : squad)
					rockets += isRocketMan(man) ? 1 : 0;
				s_why[WHY_MEN] += (Int)squad.size();
				if (squad.size() < BOT_LEAST || rockets == 0)
				{
					++s_why[WHY_SMALL];
					return;
				}
				const Coord3D here = middle(squad);
				for (Int i = 0; i < n; ++i)
					if (flat2(trenches[i].at, here) < sqr(UATRENCH_REACH))
					{
						++s_why[WHY_TRENCH];
						return;																// who takes or holds a trench stays there
					}
				Object *tank = enemyNear(of.first, UAHud_sideOfObject(squad[0]), here, BOT_SEES, TRUE);
				if (!tank)
				{
					++s_why[WHY_NO_TANK];
					return;
				}
				std::vector<Object *> base, flank;
				divideFor(tank, squad, base, flank);
				assault(base, flank, of.first, tank, *tank->getPosition(), 0);
				++s_byBots;
				for (const Object *man : squad)
					s_rest[man->getID()] = frame + BOT_REST;
			});
	}
}

void UATactics_xfer( Xfer *xfer )
{
	Int count = (Int)s_parties.size();
	xfer->xferInt(&count);
	if (xfer->getXferMode() == XFER_LOAD)
		s_parties.assign((size_t)count, Party());
	for (Party& p : s_parties)
	{
		xfer->xferInt(&p.kind);
		xfer->xferInt(&p.state);
		xfer->xferInt(&p.player);
		UASave_list(xfer, p.half[0]);
		UASave_list(xfer, p.half[1]);
		xfer->xferInt(&p.mover);
		xfer->xferInt(&p.side);
		xfer->xferInt(&p.leg);
		xfer->xferObjectID(&p.target);
		xfer->xferCoord3D(&p.at);
		UASave_list(xfer, p.way);
		xfer->xferUnsignedInt(&p.begun);
		xfer->xferUnsignedInt(&p.since);
		xfer->xferUnsignedInt(&p.enemy);
	}
	UASave_map(xfer, s_hold);
	UASave_set(xfer, s_keep);
	UASave_map(xfer, s_rest);
	s_loaded = xfer->getXferMode() == XFER_LOAD;
}

//-------------------------------------------------------------------------------------------------
void UATactics_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	if (frame != s_last + 1 || frame < 5)			// another match or a loaded one
	{
		if (!s_loaded)
		{
			s_parties.clear();
			s_hold.clear();
			s_rest.clear();
			s_keep.clear();
		}
		s_on = FALSE;
		s_bounds = s_struck = s_byBots = 0;
		memset(s_count, 0, sizeof(s_count));
		memset(s_why, 0, sizeof(s_why));
	}
	s_loaded = FALSE;
	s_last = frame;
	if (frame % EVERY != 2)
		return;
	if (!s_on)
		s_on = TheScriptEngine && TheScriptEngine->getCounter("RzA6Clock") != nullptr;
	if (!s_on)
		return;
	for (size_t i = 0; i < s_parties.size(); )
	{
		std::vector<Object *> men;
		Bool goes = muster(s_parties[i], men);
		if (goes && !men.empty())
			switch (s_parties[i].kind)
			{
				case UATACTIC_HOLD:			liveHold(s_parties[i], men, frame); break;
				case UATACTIC_CAREFUL:	goes = liveAdvance(s_parties[i], men, frame); break;
				default:								goes = liveAssault(s_parties[i], frame); break;
			}
		if (goes)
			++i;
		else
			s_parties.erase(s_parties.begin() + i);
	}
	if (frame % (5 * EVERY) == 2)
	{
		watchAdvances();
		holdAgain();
	}
	if (frame % BOT_EVERY == 2)
	{
		bots(frame);
		if (frame % (60 * SECOND) == 2)
			for (auto it = s_rest.begin(); it != s_rest.end(); )
				it = it->second < frame ? s_rest.erase(it) : std::next(it);
	}
}

void UATactics_order( Player *player, AIGroup *group, Int kind, ObjectID target, const Coord3D& at, Int side )
{
	if (!s_on || !player || !group || UAHud_side(player) == 0 || kind < 0 || kind >= UATACTIC_KINDS)
		return;
	std::vector<Object *> men;
	const VecObjectID ids = group->getAllIDs();
	for (ObjectID id : ids)
	{
		Object *obj = TheGameLogic->findObjectByID(id);
		if (obj && obj->getControllingPlayer() == player && ready(obj))
			men.push_back(obj);
	}
	if (kind != UATACTIC_ASSAULT)						// tanks in the group: HOLD = ambush
		UAAmbush_order(player, ids, kind == UATACTIC_HOLD, men.empty());
	if (men.empty())
		return;
	std::vector<Coord3D> goals;							// where they were going
	std::vector<Object *> going;
	for (Object *man : men)
	{
		const AIUpdateInterface *ai = man->getAIUpdateInterface();
		const AIStateType state = ai->getAIStateType();
		if (kind == UATACTIC_CAREFUL && (state == AI_MOVE_TO || state == AI_ATTACK_MOVE_TO) && ai->getGoalPosition())
		{
			going.push_back(man);
			goals.push_back(*ai->getGoalPosition());
		}
		release(man->getID());
		if (kind == UATACTIC_HOLD)
			s_keep.insert(man->getID());
		else if (kind == UATACTIC_CAREFUL)
			s_keep.erase(man->getID());
	}
	if (kind == UATACTIC_HOLD)
	{
		clusters(men, TOGETHER, [&]( const std::vector<Object *>& squad ) { hold(player, squad); });
		return;
	}
	if (kind == UATACTIC_CAREFUL)
	{
		clusters(going, TOGETHER, [&]( const std::vector<Object *>& squad )
		{
			for (size_t i = 0; i < going.size(); ++i)
				if (going[i] == squad[0])
				{
					advance(squad, goals[i]);
					break;
				}
		});
		return;
	}
	Object *foe = target != INVALID_ID ? TheGameLogic->findObjectByID(target) : nullptr;
	if (foe && (UAHud_sideOfObject(foe) != 3 - UAHud_side(player) || foe->isEffectivelyDead() || foe->getShroudedStatus(player->getPlayerIndex()) > OBJECTSHROUD_PARTIAL_CLEAR))
		foe = nullptr;
	const Coord3D where = foe ? *foe->getPosition() : at;
	// two groups of the player: the nearer one fires, the others go round
	std::map<Int, std::vector<Object *>> squads;
	for (Object *man : men)
		squads[player->getSquadNumberForObject(man)].push_back(man);
	std::vector<Object *> base, flank;
	if (squads.size() > 1)
	{
		Int nearest = squads.begin()->first;
		for (const auto& s : squads)
			if (flat2(middle(s.second), where) < flat2(middle(squads[nearest]), where))
				nearest = s.first;
		for (const auto& s : squads)
			(s.first == nearest ? base : flank).insert((s.first == nearest ? base : flank).end(), s.second.begin(), s.second.end());
	}
	else
	{
		divideFor(foe, men, base, flank);
	}
	assault(base, flank, player->getPlayerIndex(), foe, where, side);
}

Real UATactics_reach( const Object *obj, Real range )
{
	if (obj->isKindOf(KINDOF_VEHICLE))
		return UAAmbush_reach(obj, range);
	if (s_hold.empty())
		return range;
	const auto it = s_hold.find(obj->getID());
	if (it == s_hold.end())
		return range;
	return it->second != 0 ? 0.0f : min(range, reachOf(obj));		// he waits for the others, or does not go after anybody
}

Real UATactics_speed( const Object *obj )
{
	if (obj->isKindOf(KINDOF_VEHICLE))
		return UAAmbush_speed(obj);
	for (const Party& p : s_parties)
	{
		if (p.kind != UATACTIC_CAREFUL || p.state != MARCH)
			continue;
		Bool mine = FALSE;
		Real sum = 0.0f;
		Int n = 0;
		for (const std::vector<ObjectID>& half : p.half)
			for (ObjectID id : half)
				if (const Object *man = TheGameLogic->findObjectByID(id))
				{
					mine = mine || id == obj->getID();
					sum += flat(*man->getPosition(), p.at);
					++n;
				}
		if (!mine)
			continue;
		const Real ahead = sum / max(1, n) - flat(*obj->getPosition(), p.at);			// before the middle of the squad
		return ahead > 25.0f ? 0.8f : 1.0f;
	}
	return 1.0f;
}

//-------------------------------------------------------------------------------------------------
Bool UATactics_on() { return s_on && TheGameLogic && TheGameLogic->getFrame() > 0; }

Bool UATactics_fits( const Object *obj )
{
	if (!UADig_fits(obj) || !obj->getControllingPlayer() || obj->getLayer() != LAYER_GROUND || UASpecOps_isPrecious(obj))
		return FALSE;
	const char *name = obj->getTemplate()->getName().str();
	return !strstr(name, "Mortar") && !strstr(name, "Fpv");
}

Int UATactics_of( const Object *obj )
{
	if (obj->isKindOf(KINDOF_VEHICLE))
		return UAAmbush_holds(obj) ? UATACTIC_HOLD : UATACTIC_NONE;
	if (!UATactics_fits(obj))
		return UATACTIC_NONE;
	const ObjectID id = obj->getID();
	for (const Party& p : s_parties)
		if (p.kind == UATACTIC_ASSAULT)
			for (const std::vector<ObjectID>& half : p.half)
				if (std::find(half.begin(), half.end(), id) != half.end())
					return UATACTIC_ASSAULT;
	return s_keep.count(id) ? UATACTIC_HOLD : UATACTIC_CAREFUL;
}

Bool UATactics_busy( ObjectID unit )
{
	for (const Party& p : s_parties)
		for (const std::vector<ObjectID>& half : p.half)
			if (std::find(half.begin(), half.end(), unit) != half.end())
				return TRUE;
	return FALSE;
}

void UATactics_ways( const Coord3D& from, const Coord3D& target, Int side, std::vector<Coord3D>& way )
{
	const Real d = max(1.0f, flat(from, target)), dx = (target.x - from.x) / d, dy = (target.y - from.y) / d, s = side < 0 ? -1.0f : 1.0f;
	// half way out to the side, then level with the target, then a little behind it. Near is dangerous, far takes too long
	static const Real PLACES[3][2] = { { -60.0f, 150.0f }, { 20.0f, 150.0f }, { 70.0f, 115.0f } };
	way.assign(1, from);
	for (const auto& p : PLACES)
	{
		Coord3D to = point(target.x + dx * p[0] - dy * p[1] * s, target.y + dy * p[0] + dx * p[1] * s);
		for (Real k = 0.8f; !standable(to) && k > 0.3f; k -= 0.25f)
			to = point(target.x + dx * p[0] - dy * p[1] * s * k, target.y + dy * p[0] + dx * p[1] * s * k);
		if (standable(to) && (p[0] > 0.0f || d > 160.0f))
			way.push_back(to);
	}
	if (way.size() == 1)
		way.push_back(target);
}

Int UATactics_bestSide( const Coord3D& from, const Coord3D& target )
{
	Real worth[2];
	for (Int i = 0; i < 2; ++i)
	{
		std::vector<Coord3D> way;
		UATactics_ways(from, target, i ? -1 : 1, way);
		std::vector<UACoverWall> walls;
		worth[i] = 2.0f * way.size();
		for (size_t k = 1; k < way.size(); ++k)
		{
			walls.clear();
			UACover_walls(&way[k], 70.0f, walls);
			for (const UACoverWall& w : walls)
				worth[i] += w.machine ? 0.0f : 1.0f;
			worth[i] += 0.3f * min(6, UASight_treesNear(way[k], 60.0f));
		}
	}
	return worth[1] > worth[0] ? -1 : 1;
}

void UATactics_print()
{
	fprintf(stderr, "[TACTIC] frame %u: %d squads led now, %d men hold; given: hold %d, careful %d, assault %d (%d by bots); %d bounds, %d strikes from the flank; bots: %d men looked at, squads too small %d, at a trench %d, no tank %d\n", TheGameLogic->getFrame(),
		(Int)s_parties.size(), (Int)s_hold.size(), s_count[UATACTIC_HOLD], s_count[UATACTIC_CAREFUL], s_count[UATACTIC_ASSAULT], s_byBots, s_bounds, s_struck, s_why[WHY_MEN], s_why[WHY_SMALL], s_why[WHY_TRENCH], s_why[WHY_NO_TANK]);
}
