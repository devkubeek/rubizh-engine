// UA build: a building that goes up in stages, see UAStages.h.
// The animation of the model has 401 pictures for the whole work, so it knows only a few steps a second. Between two of them the pieces are carried on here,
// and the animation tells the crane merely WHERE the next piece belongs: it swings there in its own time, gathers speed, brakes, and stands a moment over the place.

#include <math.h>
#include <string.h>

#include "WW3D2/hanim.h"
#include "WW3D2/htree.h"
#include "WW3D2/rendobj.h"
#include "W3DDevice/GameClient/UAStages.h"

namespace
{
	const Real FOLLOW = 0.15f;						///< seconds the picture stays behind the rules
	const Real JUMP = 5.0f;								///< percent: more at once is no work, the picture goes there directly
	const Real TURN_SPEED = 0.90f;				///< radians a second in the middle of a swing, 50 degrees
	const Real REACH_SPEED = 65.0f;				///< the same of the trolley
	const Real SHORTEST = 1.4f;						///< seconds of a small move
	const Real AHEAD = 2.0f;							///< seconds: the crane sets out for what comes then, else it is always late
	const Real REST = 0.8f;								///< seconds over the place, the hook does its work
	const Real SMALL_TURN = 0.14f, SMALL_REACH = 7.0f;		///< nearer places are served without a move
	const Real SALE_FOLLOW = 0.05f;				///< as FOLLOW, but the whole sale takes only three seconds
	const Real SINK = 0.20f;							///< share of the sale that one piece needs to go down
	const Real UNDER = -400.0f;						///< here a piece waits that is not to be seen
	const Real SLAB = 0.09f;							///< what comes in this first part of the work is the ground of the plot
	const Real PEAK = 1.875f;							///< highest speed of the curve below, for a way of 1 in the time 1

	/// from 0 to 1 without a jerk: speed and acceleration are nothing at both ends
	Real glide( Real x )
	{
		return x <= 0.0f ? 0.0f : x >= 1.0f ? 1.0f : x * x * x * (10.0f + x * (6.0f * x - 15.0f));
	}

	Real aroundZ( const Quaternion& q )
	{
		return 2.0f * atan2f(q[2], q[3]);
	}

	/// the shorter way round
	Real nearest( Real turn )
	{
		return remainderf(turn, 6.2831853f);
	}

	void moveCrane( UAStages& s, Real turn, Real reach, Real seconds )
	{
		if (s.takes > 0.0f)
		{
			s.done += seconds;
			const Real k = glide(s.done / s.takes);
			s.turn = s.turnFrom + s.turnBy * k;
			s.reach = s.reachFrom + s.reachBy * k;
			if (s.done < s.takes)
				return;
			s.takes = 0.0f;
			s.rest = REST;
			return;
		}
		s.rest -= seconds;
		if (s.rest > 0.0f)
			return;
		const Real by = nearest(turn - s.turn), out = reach - s.reach;
		if (fabsf(by) < SMALL_TURN && fabsf(out) < SMALL_REACH)
			return;
		s.turnFrom = s.turn;
		s.reachFrom = s.reach;
		s.turnBy = by;
		s.reachBy = out;
		s.done = 0.0f;
		s.takes = max(SHORTEST, PEAK * max(fabsf(by) / TURN_SPEED, fabsf(out) / REACH_SPEED));
	}

	/// on top of what the animation does to the bone: that puts it up and takes it down
	void add( RenderObjClass *model, Int bone, const Matrix3D& change )
	{
		if (!model->Is_Bone_Captured(bone))
			model->Capture_Bone(bone);
		model->Control_Bone(bone, change);
	}
}

void UAStages_sell( UAStages& s, RenderObjClass *model, HAnimClass *work, Real percent, Real height, UnsignedInt now )
{
	const Int bones = min(model->Get_Num_Bones(), work->Get_Num_Pivots()), frames = work->Get_Num_Frames();
	if (s.model != model || s.sale.empty())
	{
		// what comes last in the work goes first
		s.model = model;
		s.percent = percent;
		s.at = now;
		s.sale.clear();
		for (Int i = 1; i < bones; ++i)
		{
			const char *name = model->Get_Bone_Name(i);
			UAStages::Piece p = { i, UAStages::STAYS, 0.0f };
			if (!name || strncmp(name, "CRANE", 5) == 0 || strncmp(name, "SC", 2) == 0 || strcmp(name, "JIB") == 0 || strcmp(name, "HOOK") == 0)
				p.kind = UAStages::GONE;
			else if (strcmp(name, "PILE") == 0)
				p.kind = UAStages::GOODS;
			else
			{
				Int comes = 0;
				for (Vector3 at; comes < frames - 1; ++comes)
				{
					work->Get_Translation(at, i, (Real)comes);
					if (at.Z > 0.75f * UNDER)
						break;
				}
				const Real share = (Real)comes / (Real)(frames - 1);
				if (share > SLAB)
				{
					p.kind = UAStages::SINKS;
					p.when = (1.0f - share) / (1.0f - SLAB) * (0.97f - SINK);
				}
			}
			s.sale.push_back(p);
		}
	}
	else if (now > s.at)
	{
		s.percent += (percent - s.percent) * (1.0f - expf((Real)(now - s.at) * -0.001f / SALE_FOLLOW));
		s.at = now;
	}

	const Real done = 1.0f - s.percent / 100.0f;
	HTreeClass *tree = const_cast<HTreeClass *>(model->Get_HTree());
	for (const UAStages::Piece& p : s.sale)
	{
		Real z = 0.0f;
		if (p.kind == UAStages::GONE)
			z = UNDER;
		else if (p.kind == UAStages::GOODS)
			z = -8.0f * (1.0f - glide((done - 0.30f) / 0.25f));
		else if (p.kind == UAStages::SINKS)
		{
			const Real k = (done - p.when) / SINK;
			z = k <= 0.0f ? 0.0f : k >= 1.0f ? UNDER : -(height + 15.0f) * k * k * (1.6f - 0.6f * k);
		}
		Matrix3D at(1);
		at.Translate_Z(z);
		if (!model->Is_Bone_Captured(p.bone))
			model->Capture_Bone(p.bone);
		tree->UA_Hold_Alone(p.bone);
		model->Control_Bone(p.bone, at);
	}
	model->Set_Animation(work, (Real)(frames - 1), RenderObjClass::ANIM_MODE_MANUAL);
}

void UAStages_show( UAStages& s, RenderObjClass *model, HAnimClass *work, Real percent, UnsignedInt now )
{
	const Bool fresh = s.model != model;
	const Real seconds = fresh || now <= s.at ? 0.0f : min((now - s.at) * 0.001f, 1.0f);
	s.at = now;
	if (fresh || fabsf(percent - s.percent) > JUMP)
		s.percent = percent;
	else if (seconds > 0.0f)
	{
		const Real step = (percent - s.percent) * (1.0f - expf(-seconds / FOLLOW));
		s.percent += step;
		s.pace += (step / seconds - s.pace) * (1.0f - expf(-seconds / 0.5f));
	}

	const Real frame = s.percent / 100.0f * (work->Get_Num_Frames() - 1);
	model->Set_Animation(work, frame, RenderObjClass::ANIM_MODE_MANUAL);

	const Int jib = model->Get_Bone_Index("JIB"), hook = model->Get_Bone_Index("HOOK");
	if (jib <= 0 || hook <= 0 || jib >= work->Get_Num_Pivots() || hook >= work->Get_Num_Pivots())
	{
		s.model = model;
		return;
	}
	Quaternion way;
	Vector3 place;
	work->Get_Orientation(way, jib, frame);
	work->Get_Translation(place, hook, frame);
	const Real turn = aroundZ(way), reach = place.X;
	if (fresh && s.model == nullptr)		// else the crane goes on where the model before it had it
	{
		s.turn = turn;
		s.reach = reach;
	}
	s.model = model;
	const Real last = (Real)(work->Get_Num_Frames() - 1);
	const Real next = max(0.0f, min(last, frame + s.pace * AHEAD / 100.0f * last));
	work->Get_Orientation(way, jib, next);
	work->Get_Translation(place, hook, next);
	moveCrane(s, aroundZ(way), place.X, seconds);

	Matrix3D change(1);
	change.Rotate_Z(nearest(s.turn - turn));
	add(model, jib, change);
	change.Make_Identity();
	change.Translate_X(s.reach - reach);
	add(model, hook, change);
}
