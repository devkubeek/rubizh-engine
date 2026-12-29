// UA build: infantry gets into machines and trenches, see UABoard.h.

#include "PreRTS.h"

#include "Common/FramePacer.h"
#include "Common/GameUtility.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UABoard.h"
#include "GameLogic/UADig.h"
#include "GameLogic/UADoorway.h"
#include "GameLogic/UAMenSize.h"

namespace
{
	// ---- into a machine; places in the frame of the carrier, x to the front
	const Real HURRY = 0.95f;												///< units a frame round the hull
	const Real BESIDE_HULL = 7.5f, BEFORE_DOOR = 4.0f, LANE = 1.9f;
	const UnsignedInt APART = 14, MOST = 110, OPENS = 20;					///< frames between two men in the door; longest way there; the doors take so long
	const UnsignedInt STEP = 22, SEEN = 15, THROUGH = 11;	///< of _STU: length, until when he is drawn, his back is in
	const Real DEEP_IN = 11.0f;											///< who gets out starts so far before the door
	const Real INTO = 5.0f, STOOPS = 2.0f;														///< inside he goes down so far: men are taller than the hulls, he would stand out of the roof
	const Real SIDE_DOOR = 3.0f, HULL = 19.0f, ACROSS = 5.0f;		///< a door so far from the middle line is in the side; half a hull; who gets out there starts so far in
	const UnsignedInt CLEAR = 36;									///< frames from the door until a man who gets out is clear of the carrier
	const Real RNC_PACE = 68.0f / 104.0f;						///< units a frame of the clip _RNC

	// ---- trench
	const Real DEEP = 4.0f, HEAP = 3.6f, FOOT = 8.7f;			///< of his feet in it, of the earth beside it, how far that reaches
	const Real FLIGHT = 14.0f, HOP = 27.0f, UP = 2.2f;		///< frames in the air, of the whole clip _HOP; height of the jump
	const Real HOP_SHOWN = 19.0f, HOLD = 14.0f;						///< then he runs on out of his crouch; so long his feet stay where he landed
	const Real LEAP = 26.0f, LEAP_UP = 2.6f;
	const Real TO_WALL = 8.0f, WALL_AT = 2.8f, CLO = 54.0f, WALL = 8.2f;		///< frames to the wall, his place before it, _CLO: frames, height
	const Real DROP = 9.0f, DROP_CLIP = 14.0f, DROP_KEPT = 130.0f;						///< from the sill of a carrier

	struct Enter
	{
		ObjectID carrier;
		UnsignedInt since, door;											///< when he stands before the door
		Vector2 way[5];
		Int points;
		Real length, sill;
		Bool ramp;
		Vector2 in;														///< through the door
	};
	std::map<ObjectID, Enter> s_enters;
	struct Hold { UnsignedInt since, door; };
	std::map<ObjectID, Hold> s_holds;								///< carrier: the last man stands before its door then

	enum Mode { OUTSIDE, HOPS, LEAPS, IN_IT, CLIMBS };
	struct Step
	{
		Mode mode;
		Real since, last;															///< with the part of a frame
		Real height;																	///< at the begin of a jump
		Vector2 from, wall, out;											///< of the climb
		Vector2 land;																	///< where he came down
		Bool landed;
		Vector3 drawn;
		Real yaw;
		Real hop;																			///< when he jumped in
		Real told;																		///< when he was told to climb out
	};
	std::map<ObjectID, Step> s_steps;
	std::map<ObjectID, Real> s_drops;

	/// What the picture still lags behind the place that the code above asks for. A new way or a new order begins with a jump or a corner; the
	/// man goes on with the pace he had and is drawn onto the new line by a spring that does not swing.
	struct Soft
	{
		Real last, busy;															///< drawn at; when he last had something to do here
		Vector3 was, pace, rest, restPace;
		Real yaw, yawPace, turn, turnPace;
	};
	std::map<ObjectID, Soft> s_softs;
	const Real SPRING = 0.28f;											///< a frame: half a second until he is on the line
	const Real KINK = 0.18f, JUMP = 0.9f, TURN_KINK = 0.05f, TURN_JUMP = 0.30f;

	template <class T> void settle( T *rest, T *pace, Real past )
	{
		const Real fade = (Real)exp(-SPRING * past);
		const T pull = (*pace + *rest * SPRING) * past;
		*rest = (*rest + pull) * fade;
		*pace = (*pace - pull * SPRING) * fade;
	}

	Real moment() { return (Real)TheGameLogic->getFrame() + TheFramePacer->getLogicFramePhase(); }
	Real ease( Real x ) { x = max(0.0f, min(1.0f, x)); return x * x * x * (10.0f + x * (6.0f * x - 15.0f)); }

	// the way of the body in the clips, as in tools/boarding/moves.py
	void climbRoot( Real f, Real *x, Real *z ) { *x = 6.6f * ease((f - 14.0f) / 34.0f); *z = WALL * ease((f - 12.0f) / 28.0f); }
	void stepRoot( Real f, Real sill, Real *x, Real *z ) { *x = 12.6f * f / (STEP - 1.0f); *z = sill * ease((f - 3.0f) / 9.0f); }

	Vector2 local( const Matrix3D& m, Real x, Real y )
	{
		Vector3 v;
		Matrix3D::Inverse_Transform_Vector(m, Vector3(x, y, m.Get_Z_Translation()), &v);
		return Vector2(v.X, v.Y);
	}

	/// where the door is seen: the machines are drawn larger than the rules know
	Bool doorOf( const Object *carrier, Coord3D *bone )
	{
		if (!carrier->getSingleLogicalBonePosition("UADOOR", bone, nullptr))
			return FALSE;
		const Coord3D *at = carrier->getPosition();
		const Real more = UADrawn_size(carrier) - 1.0f;
		bone->x += (bone->x - at->x) * more;
		bone->y += (bone->y - at->y) * more;
		bone->z += (bone->z - at->z) * more;
		return TRUE;
	}

	void place( Matrix3D *mtx, const Vector3& at, Real yaw )
	{
		mtx->Make_Identity();
		mtx->Set_Translation(at);
		mtx->Rotate_Z(yaw);
	}
}

void UABoard_clear()
{
	s_enters.clear();
	s_holds.clear();
	s_steps.clear();
	s_drops.clear();
	s_softs.clear();
}

//-------------------------------------------------------------------------------------------------
void UABoard_enters( const Object *man, const Object *carrier )
{
	Coord3D bone;
	if (!man->isKindOf(KINDOF_INFANTRY) || !carrier->isKindOf(KINDOF_VEHICLE) || carrier->isKindOf(KINDOF_AIRCRAFT) || carrier->isEffectivelyDead()
		|| !doorOf(carrier, &bone))
		return;
	const PhysicsBehavior *physics = carrier->getPhysics();
	if (physics && physics->getVelocityMagnitude() > 0.2f)
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	const Matrix3D& m = *carrier->getTransformMatrix();
	const Vector2 door = local(m, bone.x, bone.y);
	Vector2 at = local(m, man->getPosition()->x, man->getPosition()->y);
	const Bool beside = fabsf(door.Y) > SIDE_DOOR;
	if ((door.X > -4.0f && !beside) || at.Length() > 60.0f)
		return;

	Hold& hold = s_holds[carrier->getID()];
	const Bool first = hold.door + THROUGH < frame;
	if (first)
		hold.since = frame;

	Enter e;
	e.carrier = carrier->getID();
	e.since = frame;
	e.sill = bone.z - m.Get_Z_Translation();
	e.ramp = e.sill > 2.0f;
	if (!e.ramp)
		e.sill = e.sill < -0.5f ? -e.sill : UABOARD_SILL;
	const Real side = at.Y >= 0.0f ? 1.0f : -1.0f, front = -door.X + 1.0f;
	e.points = 0;
	e.in.Set(1.0f, 0.0f);
	if (beside)
	{
		const Real wall = fabsf(door.Y);
		e.in.Set(0.0f, -side);
		if (fabsf(at.X) < HULL && fabsf(at.Y) < wall + 1.5f)
			at.Y = side * (wall + 1.5f);
		e.way[e.points++] = at;
		if (fabsf(at.X) >= HULL && fabsf(at.Y) < wall)
			e.way[e.points++] = Vector2(at.X > 0.0f ? HULL : -HULL, side * (wall + 2.0f));
		e.way[e.points++] = Vector2(door.X, side * (wall + BEFORE_DOOR));
	}
	else
	{
	if (at.X > door.X - 1.0f && at.X < front && fabsf(at.Y) < BESIDE_HULL)
		at.Y = side * BESIDE_HULL;										// the rules let him reach a little into the hull
	e.way[e.points++] = at;
	if (at.X >= front && fabsf(at.Y) < BESIDE_HULL)
		e.way[e.points++] = Vector2(front, side * BESIDE_HULL);
	if (at.X > door.X - 1.0f)
		e.way[e.points++] = Vector2(door.X - 1.5f, side * BESIDE_HULL);
	e.way[e.points++] = Vector2(door.X - BEFORE_DOOR, e.ramp ? 0.0f : side * LANE);
	}
	e.length = 0.0f;
	for (Int i = 1; i < e.points; ++i)
		e.length += (e.way[i] - e.way[i - 1]).Length();
	UnsignedInt needs = (UnsignedInt)REAL_TO_INT_CEIL(e.length / HURRY);
	if (!first && hold.door + APART > frame + needs)
		needs = hold.door + APART - frame;
	e.door = frame + max(first ? OPENS : 2u, min(MOST, needs));
	hold.door = max(first ? 0u : hold.door, e.door);
	s_enters[man->getID()] = e;
}

void UABoard_leaves( const Object *man, const Object *carrier )
{
	s_drops.erase(man->getID());							// of the last time
	Coord3D bone;
	const PhysicsBehavior *physics = carrier->getPhysics();
	if (!man->isKindOf(KINDOF_INFANTRY) || !carrier->isKindOf(KINDOF_VEHICLE) || carrier->isKindOf(KINDOF_AIRCRAFT)
		|| (physics && physics->getVelocityMagnitude() > 0.2f) || !doorOf(carrier, &bone))
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	Hold& hold = s_holds[carrier->getID()];
	if (hold.door + THROUGH < frame)
		hold.since = frame;
	hold.door = max(hold.door, frame + CLEAR - THROUGH);
}

UnsignedInt UABoard_between( const Object *carrier, UnsignedInt frames )
{
	Coord3D bone;
	return frames >= APART || carrier->isKindOf(KINDOF_AIRCRAFT) || !doorOf(carrier, &bone) ? frames : APART;
}

Real UABoard_speed( const Object *obj )
{
	if (s_holds.empty())
		return 1.0f;
	const std::map<ObjectID, Hold>::iterator it = s_holds.find(obj->getID());
	if (it == s_holds.end())
		return 1.0f;
	if (TheGameLogic->getFrame() > it->second.door + THROUGH)
	{
		s_holds.erase(it);
		return 1.0f;
	}
	return 0.02f;														// not 0: somewhere it is divided by the speed
}

Bool UABoard_open( const Object *carrier )
{
	if (s_holds.empty())
		return FALSE;
	const std::map<ObjectID, Hold>::const_iterator it = s_holds.find(carrier->getID());
	return it != s_holds.end() && TheGameLogic->getFrame() <= it->second.door + THROUGH;
}

//-------------------------------------------------------------------------------------------------
Bool UABoard_shows( const Object *man, Matrix3D *mtx )
{
	if (s_enters.empty() || !man)
		return FALSE;
	const std::map<ObjectID, Enter>::iterator it = s_enters.find(man->getID());
	if (it == s_enters.end())
		return FALSE;
	const Enter& e = it->second;
	const Object *carrier = man->getContainedBy();
	const Drawable *draw = carrier ? carrier->getDrawable() : nullptr;
	const Real now = moment(), step = now - (Real)e.door;
	if (!draw || carrier->getID() != e.carrier || carrier->isEffectivelyDead() || man->isEffectivelyDead() || step >= (Real)SEEN)
	{
		s_enters.erase(it);
		return FALSE;
	}
	if (const_cast<Drawable *>(draw)->getFullyObscuredByShroud())
		return FALSE;

	Vector2 at;
	Real height = 0.0f, yaw = 0.0f;
	if (step < 0.0f)
	{
		Real gone = e.length * max(0.0f, now - (Real)e.since) / (Real)(e.door - e.since);
		at = e.way[e.points - 1];
		for (Int i = 1; i < e.points; ++i)
		{
			const Vector2 leg = e.way[i] - e.way[i - 1];
			const Real l = max(0.01f, leg.Length());
			if (gone <= l || i == e.points - 1)
			{
				at = e.way[i - 1] + leg * min(1.0f, gone / l);
				yaw = WWMath::Atan2f(leg.Y, leg.X);
				// round the corner he turns, he does not jump round
				const Vector2 then = i + 1 < e.points ? e.way[i + 1] - e.way[i] : e.in;
				const Real soon = ease(1.0f - (l - gone) / 4.0f);
				yaw += 0.8f * soon * stdAngleDiff(WWMath::Atan2f(then.Y, then.X), yaw);
				break;
			}
			gone -= l;
		}
	}
	else
	{
		Real x;
		if (e.ramp)
		{
			x = 0.7f * step;
			height = e.sill * min(1.0f, x / BEFORE_DOOR);
		}
		else
			stepRoot(step, e.sill, &x, &height);
		height -= e.ramp ? INTO * ease((x - 2.6f) / 3.6f) : STOOPS * ease((x - 4.0f) / 4.0f);
		at = e.way[e.points - 1] + e.in * x;
		yaw = WWMath::Atan2f(e.in.Y, e.in.X);
	}
	Matrix3D own(true);
	own.Set_Translation(Vector3(at.X, at.Y, height));
	own.Rotate_Z(yaw);
	mtx->mul(*draw->getTransformMatrix(), own);
	if (step < 0.0f)
		mtx->Set_Z_Translation(TheTerrainLogic->getGroundHeight(mtx->Get_X_Translation(), mtx->Get_Y_Translation()));
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void UABoard_drops( const Object *man )
{
	s_drops[man->getID()] = moment();
}

Real UABoard_height( const Object *man, Real sill )
{
	const std::map<ObjectID, Real>::const_iterator it = s_drops.find(man->getID());
	if (it == s_drops.end())
		return sill;
	const Real part = (moment() - it->second) / DROP;
	return part >= 1.0f ? 0.0f : max(0.0f, sill * (1.0f - part * part) + 1.6f * part * (1.0f - part));
}

//-------------------------------------------------------------------------------------------------
void UABoard_trench( const Object *man, Matrix3D *mtx )
{
	if (!man || !man->isKindOf(KINDOF_INFANTRY) || man->getContainedBy())
		return;
	UADigEdge edge;
	const Vector3 at = mtx->Get_Translation();
	const Bool near_ = UADig_edge(man, at.X, at.Y, &edge);
	std::map<ObjectID, Step>::iterator it = s_steps.find(man->getID());
	if (!near_ && it == s_steps.end())
		return;
	const Real now = moment();
	const Bool fresh = it == s_steps.end() || now < it->second.last || now - it->second.last > 6.0f;
	if (fresh)
	{
		Step n;
		n.mode = near_ && edge.in > 0.0f ? IN_IT : OUTSIDE;
		n.since = n.last = now;
		n.height = n.yaw = 0.0f;
		n.hop = -1000.0f;
		n.told = -1.0f;
		n.from = n.wall = n.out = Vector2(0.0f, 0.0f);
		n.drawn = Vector3(0.0f, 0.0f, 0.0f);
		n.land = Vector2(0.0f, 0.0f);
		n.landed = FALSE;
		it = s_steps.insert(std::make_pair(man->getID(), n)).first;
		it->second = n;
	}
	Step& s = it->second;
	const Real past = now - s.last;
	s.last = now;

	Real unused;
	const Bool own = !man->isEffectivelyDead() && UABlast_pose(man, &unused) == UAPOSE_NONE;		// else his body is led by the explosion or by who drags him
	const PhysicsBehavior *physics = man->getPhysics();
	const Bool runs = physics && physics->getVelocityMagnitude() > 0.3f;
	const Mode before = s.mode;
	if (!own)
		s.mode = near_ && edge.in > 0.0f ? IN_IT : OUTSIDE;
	switch (s.mode)
	{
		case OUTSIDE:
			if (near_ && edge.in > 0.0f)
				s.mode = !own || edge.grown < 0.6f || !runs ? IN_IT : edge.his ? HOPS : LEAPS;
			break;
		case HOPS:
			if (now - s.since > FLIGHT)
				s.mode = near_ && edge.in > 0.0f ? IN_IT : OUTSIDE;
			break;
		case LEAPS:
			if (now - s.since > LEAP || !near_ || (now - s.since > 6.0f && edge.in <= 0.0f))
				s.mode = near_ && edge.in > 3.0f ? IN_IT : OUTSIDE;
			break;
		case IN_IT:
			if (!near_ || edge.in <= 0.0f)
				s.mode = OUTSIDE;
			else if (own && edge.climbing && edge.grown > 0.9f)
			{
				if (s.told < 0.0f)
					s.told = now + 2.0f * (Real)(man->getID() * 7 % 4);		// not all of them in step
				if (now >= s.told)
					s.mode = CLIMBS;
			}
			else
				s.told = -1.0f;
			break;
		case CLIMBS:
			if (now - s.since > TO_WALL + CLO - 1.0f)
				s.mode = near_ && edge.in > 0.0f && !runs ? IN_IT : OUTSIDE;
			else if (near_ && edge.his && !edge.climbing && now - s.since < 26.0f)		// another order: he stays
				s.mode = IN_IT;
			break;
	}

	if (s.mode != before)
	{
		s.since = now;
		s.told = -1.0f;
		s.height = s.drawn.Z - at.Z;
		if (fresh)
			s.height = near_ ? HEAP * edge.grown : 0.0f;
		if (s.mode == HOPS)
		{
			s.hop = now;
			s.landed = FALSE;
		}
		if (s.mode == CLIMBS)
		{
			s.out.Set(edge.out.x, edge.out.y);
			s.from.Set(s.drawn.X, s.drawn.Y);
			s.wall = Vector2(at.X, at.Y) + s.out * (WALL_AT - edge.off);
			s.yaw = mtx->Get_Z_Rotation();
		}
	}

	Vector3 to = at;
	Real yaw = mtx->Get_Z_Rotation();
	const Real t = now - s.since;
	switch (s.mode)
	{
		case OUTSIDE:
			if (near_)
				to.Z += HEAP * edge.grown * max(0.0f, min(1.0f, (edge.in + FOOT) / 7.0f));
			break;
		case HOPS:
		{
			const Real part = min(1.0f, t / FLIGHT);
			to.Z += s.height * (1.0f - part) - DEEP * part + 4.0f * UP * part * (1.0f - part);
			break;
		}
		case LEAPS:
		{
			const Real part = min(1.0f, t / LEAP);
			to.Z += HEAP * edge.grown + 4.0f * LEAP_UP * part * (1.0f - part);
			break;
		}
		case IN_IT:
			to.Z -= DEEP * edge.grown * max(0.0f, min(1.0f, edge.in / 4.0f));
			break;
		case CLIMBS:
		{
			Vector2 p;
			Real up = -DEEP;
			if (t < TO_WALL)
				p = s.from + (s.wall - s.from) * (t / TO_WALL);
			else
			{
				Real x, z;
				climbRoot(t - TO_WALL, &x, &z);
				p = s.wall + s.out * x;
				up += z;
			}
			to.Set(p.X, p.Y, TheTerrainLogic->getGroundHeight(p.X, p.Y) + up);
			yaw = s.yaw + stdAngleDiff(WWMath::Atan2f(s.out.Y, s.out.X), s.yaw) * ease(t / TO_WALL);
			break;
		}
	}
	if (s.mode == IN_IT && now - s.hop < FLIGHT + HOLD)
	{
		if (!s.landed)
			s.land.Set(to.X, to.Y);
		s.landed = TRUE;
		const Real part = max(0.0f, min(1.0f, (now - s.hop - FLIGHT) / HOLD)), on = part * part * (3.0f - 2.0f * part);
		to.X = s.land.X + (to.X - s.land.X) * on;
		to.Y = s.land.Y + (to.Y - s.land.Y) * on;
	}
	s.drawn = to;
	if (s.mode == CLIMBS)
		place(mtx, to, yaw);
	else
		mtx->Set_Translation(to);
	if (!near_ && s.mode == OUTSIDE && t > HOP)
		s_steps.erase(it);
}

void UABoard_soften( const Object *man, Matrix3D *mtx, Bool hidden )
{
	if (!man || !man->isKindOf(KINDOF_INFANTRY))
		return;
	const ObjectID id = man->getID();
	std::map<ObjectID, Soft>::iterator it = s_softs.find(id);
	const Real now = moment();
	const Bool busy = s_enters.count(id) || s_steps.count(id) || (s_drops.count(id) && now - s_drops[id] < DROP_CLIP) || UADoorway_bent(man);
	if (it == s_softs.end() && !busy)
		return;
	Real unused;
	const UAPose thrown = UABlast_pose(man, &unused);
	if (hidden || man->isEffectivelyDead() || thrown != UAPOSE_NONE)
	{
		if (it != s_softs.end())
			s_softs.erase(it);
		return;
	}
	const Real yaw = mtx->Get_Z_Rotation();
	const Vector3 at = mtx->Get_Translation(), none(0.0f, 0.0f, 0.0f);
	if (it == s_softs.end() || now < it->second.last || now - it->second.last > 6.0f)
	{
		Soft n;
		n.last = n.busy = now;
		n.was = at;
		n.pace = n.rest = n.restPace = none;
		const PhysicsBehavior *physics = man->getPhysics();
		if (physics)
			n.pace.Set(physics->getVelocity()->x, physics->getVelocity()->y, 0.0f);
		n.yaw = yaw;
		n.yawPace = n.turn = n.turnPace = 0.0f;
		s_softs[id] = n;
		return;
	}
	Soft& s = it->second;
	const Real past = now - s.last;
	if (past > 0.001f)
	{
		const Vector3 step = at - s.was, off = step - s.pace * past;
		if (off.Length() > JUMP * past + 0.2f)
		{
			s.rest -= off;
			// the pace he had is over: kept, it would push him on in every frame, through the floor after a steep landing
			const PhysicsBehavior *physics = man->getPhysics();
			s.pace = physics ? Vector3(physics->getVelocity()->x, physics->getVelocity()->y, 0.0f) : none;
		}
		else
		{
			Vector3 more = off * (1.0f / past);
			more.Z = 0.0f;											// he may stop hard on the ground
			if (more.Length() > KINK)
			{
				s.rest -= more * past;
				s.restPace -= more;
			}
			s.pace = step * (1.0f / past);
		}
		const Real round = stdAngleDiff(yaw, s.yaw), over = round - s.yawPace * past;
		if (fabsf(over) > TURN_JUMP * past + 0.05f)
			s.turn -= over;
		else
		{
			if (fabsf(over) > TURN_KINK * past)
			{
				s.turn -= over;
				s.turnPace -= over / past;
			}
			s.yawPace = round / past;
		}
		settle(&s.rest, &s.restPace, past);
		settle(&s.turn, &s.turnPace, past);
		if (s.rest.Length() > 16.0f)
			s.rest = s.restPace = none;				// put somewhere else
		s.was = at;
		s.yaw = yaw;
		s.last = now;
		if (busy)
			s.busy = now;
	}
	if (getenv("UA_BOARD_LOG"))
		fprintf(stderr, "[SOFT] %d %.2f raw %.2f %.2f %.2f %.3f shown %.2f %.2f %.2f %.3f\n", id, now, at.X, at.Y, at.Z, yaw, at.X + s.rest.X, at.Y + s.rest.Y, at.Z + s.rest.Z, yaw + s.turn);
	Matrix3D turned(true);
	turned.Rotate_Z(s.turn);
	Matrix3D flat = *mtx, out;
	flat.Set_Translation(none);
	out.mul(turned, flat);
	out.Set_Translation(at + s.rest);
	*mtx = out;
	if (now - s.busy > 40.0f)
		s_softs.erase(it);
}

void UABoard_place( const Object *carrier, UnsignedInt left, Coord3D *from, Coord3D *at )
{
	Coord3D door;
	if (!carrier->isKindOf(KINDOF_VEHICLE) || carrier->isKindOf(KINDOF_AIRCRAFT) || !doorOf(carrier, &door))
		return;
	// who comes out first goes furthest, so nobody has to pass through a man who stands already
	const Coord3D *way = carrier->getUnitDirectionVector2D();
	const Vector2 local_ = local(*carrier->getTransformMatrix(), door.x, door.y);
	if (fabsf(local_.Y) > SIDE_DOOR)
	{
		// by turns to both sides
		const Real side = left % 2 ? 1.0f : -1.0f, wall = fabsf(local_.Y), out = wall + 14.0f + 9.0f * (left / 4), along = local_.X + (left / 2 % 2 ? 6.0f : -6.0f);
		const Coord3D *middle = carrier->getPosition();
		from->x = middle->x + way->x * local_.X - way->y * side * (wall - ACROSS);
		from->y = middle->y + way->y * local_.X + way->x * side * (wall - ACROSS);
		at->x = middle->x + way->x * along - way->y * side * out;
		at->y = middle->y + way->y * along + way->x * side * out;
		at->z = TheTerrainLogic->getGroundHeight(at->x, at->y);
		return;
	}
	const Int column = left % 3 == 0 ? 0 : left % 3 == 1 ? 1 : -1;
	const Real lane = left % 2 ? LANE : -LANE;
	from->x = door.x + way->x * DEEP_IN - way->y * lane;		// not seen in there; the doors swing open meanwhile
	from->y = door.y + way->y * DEEP_IN + way->x * lane;
	const Real back = 15.0f + 10.0f * (left / 3) - (column ? 2.0f : 0.0f), aside = 10.0f * column;
	at->x = door.x - way->x * back - way->y * aside;
	at->y = door.y - way->y * back + way->x * aside;
	at->z = TheTerrainLogic->getGroundHeight(at->x, at->y);
}

//-------------------------------------------------------------------------------------------------
UAPose UABoard_pose( const Object *man, Real *rate )
{
	*rate = 1.0f;
	if (!man || man->isEffectivelyDead())
		return UAPOSE_NONE;
	const Real now = moment();
	if (!s_enters.empty())
	{
		const std::map<ObjectID, Enter>::const_iterator it = s_enters.find(man->getID());
		if (it != s_enters.end() && man->getContainedBy())
		{
			const Enter& e = it->second;
			if (!e.ramp && now >= (Real)e.door)
				return UAPOSE_STEPS_UP;
			*rate = max(0.45f, min(1.6f, e.length / (Real)(e.door - e.since) / RNC_PACE));
			return UAPOSE_HURRIES;
		}
	}
	if (!s_drops.empty())
	{
		const std::map<ObjectID, Real>::iterator it = s_drops.find(man->getID());
		if (it != s_drops.end())
		{
			if (now >= it->second && now - it->second < DROP_CLIP)
				return UAPOSE_DROPS;
			// he stays in the list while he stands near the door: he has landed, UABoard_height
			if (now < it->second || now - it->second > DROP_KEPT)
				s_drops.erase(it);
		}
	}
	if (!s_steps.empty())
	{
		const std::map<ObjectID, Step>::const_iterator it = s_steps.find(man->getID());
		if (it != s_steps.end())
		{
			const Step& s = it->second;
			const Real t = now - s.since;
			if (s.mode != CLIMBS && s.mode != LEAPS && now - s.hop < HOP_SHOWN)
				return UAPOSE_HOPS;
			if (s.mode == LEAPS)
			{
				*rate = FLIGHT / LEAP;
				return UAPOSE_LEAPS;
			}
			if (s.mode == CLIMBS)
				return t < TO_WALL ? UAPOSE_HURRIES : UAPOSE_CLIMBS;
		}
	}
	return UAPOSE_NONE;
}
