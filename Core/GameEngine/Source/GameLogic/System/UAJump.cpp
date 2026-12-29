// UA build, Rubizh map: machines fly off the ground, see UAJump.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/UAHud.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UAJump.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"

#include <map>
#include <string>

namespace
{
	// ---- the numbers of the rule
	const Real FAST = 58.0f;				///< world units a second: slower machines stay on the ground. An L200 drives 90, a Humvee 60, tanks 25 to 40
											///< and with all cards about 55, supply trucks 57: they would hop at the same edge on every trip
	const Real CLEAR = 9.0f;				///< the flight has to be at least that high over the ground, else it is only a bump of the road. Kubeek, 27 Dec: mostly they drive, jumps only on large hills (a pickup is 14 high; with 6 a match of bots had 108 jumps)
	const Real CLEAR_OVER = 2.0f;			///< the same where it flies across a thing it could not drive over
	const Real THROW_MOST = 34.0f;			///< world units a second upwards: 9 units above the edge at most (about two thirds of a pickup), however steep the ramp
	const Real SHORTEST = 0.27f;			///< seconds in the air
	const Real SAFE_FALL = 10.0f;			///< falls up to that height are free (a pickup is about 14 high)
	const Real HARM = 0.02f;				///< share of the full health for every unit of height above that
	const Real HARM_MOST = 0.35f;
	const Real HARM_LEAVES = 0.10f;			///< a jump alone never takes the last tenth of the health
	const Real KEEPS = 0.88f;				///< share of its speed after a hard landing

	const Real RAMP = 12.0f;				///< the slope that throws it is measured over that length behind it
	const Real SAMPLE = 6.0f;				///< the ground under the flight is looked at in steps of that length
	const Real OVER = 1.5f;					///< that much air over a thing it flies across
	const Real STRAIGHT = 0.97f;			///< cosine: it has to drive towards its goal
	const Real OFF_WAY = 25.0f;				///< that far from its way it may land
	enum { FRAMES_MOST = 150 };

	const Real RUN_UP = 90.0f;				///< before an obstacle: enough to be at full speed
	const Real LONGEST_CUT = 700.0f;
	const Real SAVES = 60.0f;				///< a shorter way has to save at least that much
	enum { BENDS = 8 };

	struct Tally { Int jumps = 0, hurt = 0, cuts = 0; Real highest = 0.0f, fall = 0.0f, harm = 0.0f; };
	std::map<std::string, Tally> s_tally;	///< only to print, no rule reads it

	/// the wheels throw up earth where it lands; only where this player sees it
	void dust( const Object *obj )
	{
		const ParticleSystemTemplate *puff = TheParticleSystemManager ? TheParticleSystemManager->findTemplate(AsciiString("TreeBounceDust")) : nullptr;
		if (!puff || !ThePlayerList->getLocalPlayer() || obj->getShroudedStatus(ThePlayerList->getLocalPlayer()->getPlayerIndex()) > OBJECTSHROUD_PARTIAL_CLEAR)
			return;
		if (ParticleSystem *system = TheParticleSystemManager->createParticleSystem(puff))
		{
			system->setPosition(obj->getPosition());
			system->setSizeMultiplier(0.5f);			// the puff was made for a falling tree
			system->setBurstCountMultiplier(0.3f);
			Coord3D slower;
			slower.set(0.35f, 0.35f, 0.35f);
			system->setVelocityMultiplier(&slower);
		}
	}

	Real ground( Real x, Real y ) { return TheTerrainLogic->getGroundHeight(x, y); }

	PathfindCell *cellAt( Real x, Real y )
	{
		return TheAI->pathfinder()->getCell(LAYER_GROUND, REAL_TO_INT_FLOOR(x / PATHFIND_CELL_SIZE_F), REAL_TO_INT_FLOOR(y / PATHFIND_CELL_SIZE_F));
	}

	Bool drivable( Real x, Real y )
	{
		const PathfindCell *cell = cellAt(x, y);
		return cell && (cell->getType() == PathfindCell::CELL_CLEAR || cell->getType() == PathfindCell::CELL_RUBBLE);
	}

	/// is there room for the whole machine
	Bool drivableWide( Real x, Real y, Real dx, Real dy, Real half )
	{
		return drivable(x, y) && drivable(x - dy * half, y + dx * half) && drivable(x + dy * half, y - dx * half);
	}

	/// may it fly over this place at the height z
	Bool passes( Real x, Real y, Real z )
	{
		const PathfindCell *cell = cellAt(x, y);
		if (!cell)
			return FALSE;
		switch (cell->getType())
		{
			case PathfindCell::CELL_CLEAR:
			case PathfindCell::CELL_RUBBLE:
			case PathfindCell::CELL_CLIFF:
				break;
			case PathfindCell::CELL_OBSTACLE:
			{
				const Object *thing = TheGameLogic->findObjectByID(cell->getObstacleID());
				if (!thing || cell->isObstacleFence() || thing->isKindOf(KINDOF_DEFENSIVE_WALL)
					|| thing->getPosition()->z + thing->getGeometryInfo().getMaxHeightAbovePosition() + OVER > z)
					return FALSE;
				break;
			}
			default:						// water, bridges, places that the map closes
				return FALSE;
		}
		Coord3D at;
		at.set(x, y, z);
		return TheTerrainLogic->getLayerForDestination(&at) == LAYER_GROUND;
	}

	struct Flight { Real up, length, x, y, clear, fall; Bool over; };

	/// The height of the fall. On a slope that goes down with the machine it lands softly, as from less
	Real fallOf( Real speedDown, Real x, Real y, Real vx, Real vy )
	{
		if (speedDown >= 0.0f)
			return 0.0f;
		const Real hit = max(0.0f, (ground(x + vx, y + vy) - ground(x - vx, y - vy)) * 0.5f - speedDown);
		const Real least = min(hit, -speedDown);	// a slope against it makes the fall no higher
		return least * least / (-2.0f * TheGlobalData->m_gravity);
	}

	/// From this place on the ground with the speed v (per frame) along dx, dy: does it fly, and where to
	Bool fly( Real x, Real y, Real dx, Real dy, Real v, Real half, Flight *out )
	{
		const Real gravity = TheGlobalData->m_gravity, start = ground(x, y), vx = dx * v, vy = dy * v;
		const Real up = min((start - ground(x - dx * RAMP, y - dy * RAMP)) / RAMP * v, THROW_MOST / LOGICFRAMES_PER_SECOND);
		Real vz = up + gravity, z = start + vz, px = x + vx, py = y + vy;
		if (z <= ground(px, py) + 0.01f)
			return FALSE;					// the usual case, and all that most frames cost
		Real clear = 0.0f, looked = 0.0f;
		Bool over = FALSE;
		for (Int frame = 1; frame < FRAMES_MOST; ++frame)
		{
			const Real low = ground(px, py);
			if (z <= low)
			{
				if (clear < (over ? CLEAR_OVER : CLEAR) || frame < SHORTEST * LOGICFRAMES_PER_SECOND || !drivableWide(px, py, dx, dy, half)
					|| !drivable(px + dx * RAMP, py + dy * RAMP))
					return FALSE;
				out->up = up;
				out->length = v * frame;
				out->x = px;
				out->y = py;
				out->clear = clear;
				out->fall = fallOf(vz, px, py, vx, vy);
				out->over = over;
				return TRUE;
			}
			clear = max(clear, z - low);
			looked += v;
			if (looked >= SAMPLE)
			{
				looked = 0.0f;
				if (!passes(px, py, z) || !passes(px - dy * half, py + dx * half, z) || !passes(px + dy * half, py - dx * half, z))
					return FALSE;
				over = over || !drivable(px, py);
			}
			vz += gravity;
			z += vz;
			px += vx;
			py += vy;
		}
		return FALSE;
	}

	Bool onRubizh( const Object *obj )
	{
		const Player *owner = obj->getControllingPlayer();
		return owner && UAHud_side(owner) != 0;
	}

	/// the way from here on leads past the place of the landing
	Bool nearWay( Path *path, Real x, Real y )
	{
		for (PathNode *a = path->getFirstNode(); a; a = a->getNextOptimized())
		{
			const PathNode *b = a->getNextOptimized();
			if (!b)
				break;
			const Coord3D *p = a->getPosition(), *q = b->getPosition();
			const Real ex = q->x - p->x, ey = q->y - p->y, length = ex * ex + ey * ey;
			Real t = length > 0.0f ? ((x - p->x) * ex + (y - p->y) * ey) / length : 0.0f;
			t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
			const Real ox = p->x + ex * t - x, oy = p->y + ey * t - y;
			if (ox * ox + oy * oy <= OFF_WAY * OFF_WAY)
				return TRUE;
		}
		return FALSE;
	}

	/// Drives in thought from a straight to b. TRUE: every obstacle on the line is cleared by a jump that does no harm
	Bool leadsOver( const Coord3D *a, const Coord3D *b, Real v, Real half, Real late )
	{
		Real dx = b->x - a->x, dy = b->y - a->y;
		const Real length = WWMath::Sqrtf(dx * dx + dy * dy);
		if (length < RUN_UP * 1.5f)
			return FALSE;
		dx /= length;
		dy /= length;
		Bool cleared = FALSE;
		for (Real way = late; way < length; way += v)
		{
			const Real x = a->x + dx * way, y = a->y + dy * way;
			if (!drivableWide(x, y, dx, dy, half))
				return FALSE;
			Flight f;
			if (way < RUN_UP || !fly(x, y, dx, dy, v, half, &f))
				continue;
			if (f.over && f.fall > SAFE_FALL)
				return FALSE;
			cleared = cleared || f.over;
			way += f.length;
			if (way + RAMP > length)
				return FALSE;
		}
		return cleared;
	}
}

Bool UAJump_drives( Int appearance )
{
	return appearance == LOCO_WHEELS_FOUR || appearance == LOCO_TREADS || appearance == LOCO_MOTORCYCLE;
}

Bool UAJump_leaps( Object *obj, PhysicsBehavior *physics, const Coord3D& goal, Real wayLeft )
{
	const Coord3D *vel = physics->getVelocity();
	const Real speed = vel->x * vel->x + vel->y * vel->y, least = FAST / LOGICFRAMES_PER_SECOND;
	if (speed < least * least || obj->getLayer() != LAYER_GROUND || !obj->isKindOf(KINDOF_VEHICLE) || !onRubizh(obj))
		return FALSE;
	const Coord3D *pos = obj->getPosition(), *dir = obj->getUnitDirectionVector2D();
	const Real v = WWMath::Sqrtf(speed);
	if (vel->x * dir->x + vel->y * dir->y < STRAIGHT * v || pos->z > ground(pos->x, pos->y) + 0.5f)
		return FALSE;						// it slides or drives backwards, or the ground has left it already
	Flight f;
	if (!fly(pos->x, pos->y, vel->x / v, vel->y / v, v, obj->getGeometryInfo().getMinorRadius(), &f) || f.length + RAMP > wayLeft)
		return FALSE;
	const Real gx = goal.x - pos->x, gy = goal.y - pos->y, away = WWMath::Sqrtf(gx * gx + gy * gy);
	if (gx * vel->x + gy * vel->y < STRAIGHT * v * away)
		return FALSE;
	// the computer's drivers take the foot off where the fall would hurt: nobody watches over their machines
	const Player *owner = obj->getControllingPlayer();
	if (f.fall > SAFE_FALL && owner && owner->getPlayerType() == PLAYER_COMPUTER)
		return FALSE;
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (ai && ai->getPath() && !nearWay(ai->getPath(), f.x, f.y))
		return FALSE;
	physics->uaTakeOff(f.up);
	Tally &t = s_tally[obj->getTemplate()->getName().str()];
	++t.jumps;
	t.highest = max(t.highest, f.clear);
	static const Bool told = getenv("UA_JUMPLOG") || getenv("UA_SELFTEST");
	if (told)
		fprintf(stderr, "[JUMP] frame %u %s %d at %.0f %.0f %.1f speed %.0f up %.0f, %.0f long, %.1f high, lands at %.0f %.0f, fall %.1f%s\n", TheGameLogic->getFrame(), obj->getTemplate()->getName().str(),
			(Int)obj->getID(), pos->x, pos->y, pos->z, v * LOGICFRAMES_PER_SECOND, f.up * LOGICFRAMES_PER_SECOND, f.length, f.clear, f.x, f.y, f.fall, f.over ? ", over something" : "");
	return TRUE;
}

void UAJump_lands( Object *obj, PhysicsBehavior *physics, Real fallSpeed )
{
	const Coord3D *pos = obj->getPosition(), *vel = physics->getVelocity();
	const Real fall = fallOf(fallSpeed, pos->x, pos->y, vel->x, vel->y);
	Tally &t = s_tally[obj->getTemplate()->getName().str()];
	t.fall = max(t.fall, fall);
	dust(obj);
	BodyModuleInterface *body = obj->getBodyModule();
	if (fall <= SAFE_FALL || !body || obj->isEffectivelyDead())
		return;
	physics->scrubVelocity2D(WWMath::Sqrtf(vel->x * vel->x + vel->y * vel->y) * KEEPS);
	const Real full = body->getMaxHealth();
	const Real harm = min(min((fall - SAFE_FALL) * HARM, HARM_MOST) * full, body->getHealth() - HARM_LEAVES * full);
	if (harm <= 0.0f)
		return;
	++t.hurt;
	t.harm += harm;
	DamageInfo damage;
	damage.in.m_damageType = DAMAGE_UNRESISTABLE;	// the armour does not count, the height alone does
	damage.in.m_damageFXOverride = DAMAGE_STATUS;	// no flash of a hit
	damage.in.m_deathType = DEATH_NORMAL;
	damage.in.m_sourceID = obj->getID();
	damage.in.m_amount = harm;
	obj->attemptDamage(&damage);
}

void UAJump_shorten( Object *obj, Path *path, Real topSpeed )
{
	const Player *owner = obj->getControllingPlayer();
	const Real v = topSpeed / LOGICFRAMES_PER_SECOND;
	if (!path || topSpeed < FAST || !obj->isKindOf(KINDOF_VEHICLE) || !onRubizh(obj) || owner->getPlayerType() != PLAYER_HUMAN || obj->getLayer() != LAYER_GROUND)
		return;
	const Real half = obj->getGeometryInfo().getMinorRadius();
	Int bends = 0;
	for (PathNode *a = path->getFirstNode(); a && bends < BENDS; a = a->getNextOptimized(), ++bends)
	{
		PathNode *best = nullptr;
		Real way = 0.0f;
		Int steps = 0;
		for (PathNode *n = a; n->getNextOptimized() && steps < BENDS; ++steps)
		{
			Real part;
			PathNode *b = n->getNextOptimized(nullptr, &part);
			if (n->getLayer() != LAYER_GROUND || b->getLayer() != LAYER_GROUND)
				break;
			way += part;
			n = b;
			if (steps == 0)
				continue;
			const Real dx = b->getPosition()->x - a->getPosition()->x, dy = b->getPosition()->y - a->getPosition()->y;
			const Real straight = WWMath::Sqrtf(dx * dx + dy * dy);
			// three tries that begin a third of a step apart and one that is slower: it has to work wherever the wheels happen to be
			if (straight < LONGEST_CUT && way - straight > SAVES
				&& leadsOver(a->getPosition(), b->getPosition(), v, half, 0.0f) && leadsOver(a->getPosition(), b->getPosition(), v, half, v / 3.0f)
				&& leadsOver(a->getPosition(), b->getPosition(), v, half, v * 2.0f / 3.0f) && leadsOver(a->getPosition(), b->getPosition(), v * 0.93f, half, 0.0f))
				best = b;
		}
		if (best)
		{
			a->setNextOptimized(best);
			++s_tally[obj->getTemplate()->getName().str()].cuts;
		}
	}
}

void UAJump_newGame()
{
	s_tally.clear();
}

void UAJump_print()
{
	for (const auto &t : s_tally)
		fprintf(stderr, "[JUMP] %s: %d jumps, highest %.1f, worst fall %.1f, %d hurt, %.0f health lost, %d shorter ways\n", t.first.c_str(),
			t.second.jumps, t.second.highest, t.second.fall, t.second.hurt, t.second.harm, t.second.cuts);
}
