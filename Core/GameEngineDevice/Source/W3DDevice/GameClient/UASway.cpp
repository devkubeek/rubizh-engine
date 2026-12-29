// UA build: rocking hulls, whipping aerials and doors for the men inside, see UASway.h.
// Aerials are cut out by tools/baselife/aerials.py: each is a chain of bones "ULAZ", height in tenths (4 digits), "_", number of the joint from below.
// Doors are cut out by tools/baselife/doors.py: bone "UD", side the hinge is on (L, R; D = a ramp that falls down), degrees (3 digits), "_", number.

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "WW3D2/hlod.h"
#include "WW3D2/htree.h"
#include "WW3D2/rendobj.h"
#include "W3DDevice/GameClient/UASway.h"

struct UASway
{
	struct Whip
	{
		std::vector<Int> joints;
		Int above;					///< the bone it stands on
		Matrix3D foot;			///< its place on that bone
		Real height;
		Vector3 tip, speed;	///< in the world
		Bool known;
		Bool rests;					///< upright and still: its bones are set, nothing to do
	};
	struct Door
	{
		Int bone;
		char hinge;
		Real open;					///< radians
	};
	std::string model;
	std::vector<Int> hull;		///< bones that rock; the tracks are not among them
	std::vector<Matrix3D> base;	///< their places in the model at rest
	Bool whole = FALSE;				///< parts of the hull hang on the root: the whole model rocks
	std::vector<Whip> whips;
	std::vector<Door> doors;
	Real ajar = 0.0f;					///< 0 = shut, 1 = wide open
	Bool stand = FALSE;				///< the aerials were set upright, too far away to move them
	Real pitch = 0.0f, roll = 0.0f, pitchRate = 0.0f, rollRate = 0.0f, heave = 0.0f, heaveRate = 0.0f;
};

namespace
{
	const Real SPRING = 70.0f, DAMPING = 5.0f;		///< the hull: 1.3 swings a second, gone after two
	const Real LEAN = 0.050f;											///< of the acceleration that reaches the springs
	const Real KICK = 0.50f;											///< radians a second from a big gun
	const Real MOST = 0.050f;											///< radians, about three degrees
	const Real LAG = 0.55f;												///< share of a jolt of the ground that the hull does not follow at once
	const Real MOST_HEAVE = 0.55f, MOST_SINK = 0.15f;		///< units; the second one where the wheels sink with it
	const Real WHIP = 150.0f, WHIP_LOSS = 2.4f, WHIP_AIR = 1.1f;		///< an aerial: two swings a second, slow to rest, bent back by the wind of the drive
	const Real STEP = 1.0f / 120.0f;

	Matrix3D times( const Matrix3D& a, const Matrix3D& b )
	{
		Matrix3D c;
		Matrix3D::Multiply(a, b, &c);
		return c;
	}

	Bool begins( const char *name, const char *with )
	{
		for (; *with; ++name, ++with)
			if (toupper((unsigned char)*name) != *with)
				return FALSE;
		return TRUE;
	}

	void find( UASway& sway, RenderObjClass *model, const char *name )
	{
		sway.model = name;
		sway.hull.clear();
		sway.base.clear();
		sway.whips.clear();
		sway.doors.clear();
		sway.whole = FALSE;
		sway.stand = FALSE;
		HTreeClass *tree = const_cast<HTreeClass *>(model->Get_HTree());
		if (!tree || tree->Num_Pivots() < 2)
		{
			sway.whole = TRUE;
			return;
		}
		for (Int i = 0; i < model->Get_Num_Sub_Objects(); ++i)
			if (RenderObjClass *part = model->Get_Sub_Object(i))
			{
				const char *full = part->Get_Name(), *dot = full ? strchr(full, '.') : nullptr;
				const char *own = dot ? dot + 1 : full;
				if (model->Get_Sub_Object_Bone_Index(part) <= 0 && own && !begins(own, "TREAD") && !begins(own, "UAWHIP"))
					sway.whole = TRUE;
				part->Release_Ref();		// the model keeps it
			}
		// the places as the model is made (UAMenSize.h): the tree makes the whole machine larger after all its bones
		const float size = tree->UA_Get_Size();
		tree->UA_Set_Size(1.0f);
		const Matrix3D stands = model->Get_Transform();
		model->Set_Transform(stands);
		const Matrix3D back = [&]{ Matrix3D m; model->Get_Transform().Get_Orthogonal_Inverse(m); return m; }();
		for (Int i = 1; i < tree->Num_Pivots(); ++i)
		{
			const char *bone = tree->Get_Bone_Name(i);
			if (!bone)
				continue;
			if (tree->Get_Parent_Index(i) == 0 && !begins(bone, "TREAD") && !sway.whole && !model->Is_Bone_Captured(i))
			{
				sway.hull.push_back(i);
				sway.base.push_back(times(back, model->Get_Bone_Transform(i)));
			}
			char hinge;
			Int degrees;
			if (sscanf(bone, "UD%c%3d_", &hinge, &degrees) == 2)
				sway.doors.push_back({ i, (char)toupper((unsigned char)hinge), degrees * 0.0174533f });
			Int height, joint;
			if (sscanf(bone, "ULAZ%4d_%2d", &height, &joint) != 2)
				continue;
			if (joint == 0)
			{
				UASway::Whip w;
				w.above = tree->Get_Parent_Index(i);
				Matrix3D up;
				model->Get_Bone_Transform(w.above).Get_Orthogonal_Inverse(up);
				w.foot = times(up, model->Get_Bone_Transform(i));
				w.height = height * 0.1f;
				w.known = w.rests = FALSE;
				w.tip = w.speed = Vector3(0, 0, 0);
				sway.whips.push_back(w);
			}
			if (!sway.whips.empty())
				sway.whips.back().joints.push_back(i);
		}
		tree->UA_Set_Size(size);
		model->Set_Transform(stands);			// counts them again
	}

	void hold( RenderObjClass *model, Int bone, const Matrix3D& turn )
	{
		if (!model->Is_Bone_Captured(bone))
		{
			model->Capture_Bone(bone);
			const_cast<HTreeClass *>(model->Get_HTree())->UA_Hold_Alone(bone);
		}
		model->Control_Bone(bone, turn);
	}

	void spring( Real& at, Real& rate, Real push, Real seconds, Real most = MOST )
	{
		rate += (push - SPRING * at - DAMPING * rate) * seconds;
		at += rate * seconds;
		if (at > most || at < -most)
		{
			at = at > 0.0f ? most : -most;
			rate = 0.0f;
		}
	}
}

void UASway_rock( UASway *&sway, RenderObjClass *model, Matrix3D& place, const Vector3& push, Real seconds )
{
	const char *name = model->Get_Name();
	if (!name)
		return;
	if (!sway)
		sway = new UASway;
	if (sway->model != name)
		find(*sway, model, name);
	seconds = seconds > 0.25f ? 0.25f : seconds;
	for (Real left = seconds; left > 0.0f; left -= STEP)
	{
		const Real s = left < STEP ? left : STEP;
		spring(sway->pitch, sway->pitchRate, -LEAN * push.X, s);		// braking: the nose goes down
		spring(sway->roll, sway->rollRate, LEAN * push.Y, s);
		spring(sway->heave, sway->heaveRate, 0.0f, s, MOST_HEAVE);
	}
	const Bool still = fabsf(sway->pitch) + fabsf(sway->roll) < 0.0002f && fabsf(sway->pitchRate) + fabsf(sway->rollRate) < 0.001f
		&& fabsf(sway->heave) < 0.003f && fabsf(sway->heaveRate) < 0.02f;
	Matrix3D lean(1);
	if (!still)
	{
		lean.Translate(0.0f, 0.0f, sway->whole && sway->heave < -MOST_SINK ? -MOST_SINK : sway->heave);
		lean.Rotate_Y(sway->pitch);
		lean.Rotate_X(sway->roll);
	}
	if (sway->whole)
	{
		if (!still)
			place = times(place, lean);
		return;
	}
	if (sway->hull.empty() || (still && !model->Is_Bone_Captured(sway->hull[0])))
		return;
	for (size_t i = 0; i < sway->hull.size(); ++i)
	{
		Matrix3D back;
		sway->base[i].Get_Orthogonal_Inverse(back);
		// on top of what the animation does with this bone, so it is not held alone
		if (!model->Is_Bone_Captured(sway->hull[i]))
			model->Capture_Bone(sway->hull[i]);
		model->Control_Bone(sway->hull[i], still ? Matrix3D(1) : times(times(back, lean), sway->base[i]));
	}
}

void UASway_jolt( UASway *sway, Real pitch, Real roll, Real rise )
{
	if (!sway)
		return;
	sway->pitchRate -= LAG * pitch;
	sway->rollRate -= LAG * roll;
	sway->heaveRate -= LAG * rise;
}

void UASway_shot( UASway *&sway, const Vector3& back, Real strength )
{
	if (!sway)
		return;		// not drawn yet
	sway->pitchRate -= back.X * KICK * strength;		// pushed back: the nose goes up
	sway->rollRate += back.Y * KICK * strength;
}

void UASway_whips( UASway *sway, RenderObjClass *model, Bool close, Real seconds )
{
	if (!sway || sway->whips.empty())
		return;
	if (!close)
	{
		if (!sway->stand)
			for (UASway::Whip& w : sway->whips)
			{
				w.known = w.rests = FALSE;
				for (Int j : w.joints)
					hold(model, j, Matrix3D(1));
			}
		sway->stand = TRUE;
		return;
	}
	sway->stand = FALSE;
	seconds = seconds > 0.1f ? 0.1f : seconds;
	std::vector<Matrix3D> feet;
	for (UASway::Whip& w : sway->whips)		// all places first: every bone that is turned makes the tree count again
		feet.push_back(times(model->Get_Bone_Transform(w.above), w.foot));
	for (size_t i = 0; i < sway->whips.size(); ++i)
	{
		UASway::Whip& w = sway->whips[i];
		const Matrix3D& foot = feet[i];
		Vector3 goal;
		Matrix3D::Transform_Vector(foot, Vector3(0, 0, w.height), &goal);
		if (!w.known || (w.tip - goal).Length2() > 4.0f * w.height * w.height)
		{
			w.tip = goal;
			w.speed = Vector3(0, 0, 0);
			w.known = TRUE;
		}
		for (Real left = seconds; left > 0.0f; left -= STEP)
		{
			const Real s = left < STEP ? left : STEP;
			w.speed += ((goal - w.tip) * WHIP - w.speed * (WHIP_LOSS + WHIP_AIR)) * s;
			w.tip += w.speed * s;
		}
		const Bool rests = (w.tip - goal).Length2() < 0.0004f && w.speed.Length2() < 0.01f;
		if (rests && w.rests)
			continue;		// every bone that is set makes the tree count again
		w.rests = rests;
		if (rests)
		{
			for (Int j : w.joints)
				hold(model, j, Matrix3D(1));
			continue;
		}
		Vector3 off;
		Matrix3D::Inverse_Rotate_Vector(foot, w.tip - goal, &off);
		const Real wide = sqrtf(off.X * off.X + off.Y * off.Y);
		const Int n = (Int)w.joints.size();
		// joints bend more and more towards the tip; parts = how far the tip goes for the first one's angle
		Real parts = 0.0f;
		for (Int j = 0; j < n; ++j)
			parts += (1.0f + 1.0f * j / n) * (1.0f - (Real)j / n);
		const Real most = 0.6f * w.height, by = wide > most ? most : wide;
		const Real angle = by / (parts * w.height);
		const Vector3 axis = wide > 0.0001f ? Vector3(-off.Y / wide, off.X / wide, 0.0f) : Vector3(1, 0, 0);
		for (Int j = 0; j < n; ++j)
			hold(model, w.joints[j], Matrix3D(axis, angle * (1.0f + 1.0f * j / n)));
	}
}

void UASway_doors( UASway *sway, RenderObjClass *model, Bool open, Real seconds )
{
	const Real OPENS = 0.75f, SHUTS = 0.8f, HITS = 0.72f, BOUNCE = 0.06f;		// of the way: it meets its stop there and springs back a little
	if (!sway || sway->doors.empty() || (!open && sway->ajar <= 0.0f))
		return;
	sway->ajar += open ? seconds / OPENS : -seconds / SHUTS;
	sway->ajar = sway->ajar > 1.0f ? 1.0f : sway->ajar < 0.0f ? 0.0f : sway->ajar;
	// also when they rest open: the drawing of a truck sets its bones anew for the wheels, and the doors were shut at once
	Real way = sway->ajar * sway->ajar * (3.0f - 2.0f * sway->ajar);
	if (open && sway->ajar < 1.0f)
	{
		const Real t = sway->ajar / HITS;
		way = t < 1.0f ? t * t * (2.0f - t) : 1.0f - BOUNCE * sinf(PI * (sway->ajar - HITS) / (1.0f - HITS));		// slow off its lock, then with all its weight
	}
	for (const UASway::Door& d : sway->doors)
	{
		Matrix3D turn(1);
		if (d.hinge == 'D')
			turn.Rotate_Y(-d.open * way);
		else if (d.hinge == 'U')		// a flap goes up
			turn.Rotate_Y(d.open * way);
		else if (d.hinge == 'P' || d.hinge == 'Q')		// a step at the right or left side falls outwards
			turn.Rotate_X(d.hinge == 'P' ? d.open * way : -d.open * way);
		else
			turn.Rotate_Z(d.hinge == 'L' ? -d.open * way : d.open * way);
		hold(model, d.bone, turn);
	}
}

void UASway_free( UASway *&sway )
{
	delete sway;
	sway = nullptr;
}
