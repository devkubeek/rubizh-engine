// UA build: rotors and propellers, see UARotors.h.
// The animation of the model no longer turns them (its loop jumped, its speed was that of a clock); the engine holds their bones itself and turns each round its own axis.
// Slow, the blades are seen. At speed they melt into the disc and stay as a faint shimmer over it; the hub ("Hub.." cut out by tools/vehicles/rotorfix.py) stays solid.
// tools/vehicles/rotors.py checks that the axis of every bone is the axle of its blades.


#include <math.h>
#include <map>
#include <string>
#include <vector>

#include "WW3D2/hanim.h"
#include "WW3D2/hlod.h"
#include "WW3D2/htree.h"
#include "WW3D2/mesh.h"
#include "W3DDevice/GameClient/UARotors.h"

struct UARotors
{
	struct Rotor
	{
		Int bone;
		Int above;				///< a bone that only carries this one and was turned by the old animation, or 0
		Int axis;
		Real way;					///< 1 or -1
		Real rounds;			///< a second, at full speed
		Real turn;				///< now, part of a round
		std::vector<Int> blades, discs;		///< numbers of the parts
	};
	std::string model;
	std::vector<Rotor> list;
	Real run = -1.0f;		///< -1 = not seen yet
};

namespace
{
	const Real START = 2.4f, STOP = 7.0f;		///< seconds from nothing to full speed and back
	const Real GHOST = 0.38f;								///< what is left of the blades at full speed
	const Real HAZE_NEAR = 0.6f;						///< the disc there: against the sky it needs less
	const Real GHOST_NEAR = 0.40f;					///< the same in the menu, where they are looked at from near

	std::string upper( const char *text )
	{
		std::string s = text ? text : "";
		for (char& c : s)
			c = (char)toupper((unsigned char)c);
		return s;
	}

	Bool has( const std::string& name, std::initializer_list<const char *> words )
	{
		for (const char *w : words)
			if (name.find(w) != std::string::npos)
				return TRUE;
		return FALSE;
	}

	/// 1 or -1 if the present animation turns this bone, else 0
	Int wayOf( RenderObjClass *model, Int bone, Int axis )
	{
		HAnimClass *anim = model->Class_ID() == RenderObjClass::CLASSID_HLOD ? ((HLodClass *)model)->Peek_Animation() : nullptr;
		if (!anim || bone >= anim->Get_Num_Pivots() || anim->Get_Num_Frames() < 2)
			return 0;
		Quaternion a, b;
		anim->Get_Orientation(a, bone, 0.0f);
		anim->Get_Orientation(b, bone, 1.0f);
		const Quaternion step = Inverse(a) * b;
		const Real along = step[axis] * (step.W < 0.0f ? -1.0f : 1.0f);
		return along > 0.01f ? 1 : along < -0.01f ? -1 : 0;
	}

	void find( UARotors& rotors, RenderObjClass *model )
	{
		rotors.model = model->Get_Name() ? model->Get_Name() : "";
		rotors.list.clear();
		const HTreeClass *tree = model->Get_HTree();
		if (!tree)
			return;
		std::map<Int, UARotors::Rotor> found;
		std::map<Int, Vector3> wide;
		std::map<Int, Int> parts;
		for (Int i = 0; i < model->Get_Num_Sub_Objects(); ++i)
			if (RenderObjClass *part = model->Get_Sub_Object(i))
			{
				const Int bone = model->Get_Sub_Object_Bone_Index(part);
				if (bone > 0 && part->Class_ID() == RenderObjClass::CLASSID_MESH)
				{
					const std::string full = upper(part->Get_Name());
					const size_t dot = full.find('.');
					const std::string name = dot == std::string::npos ? full : full.substr(dot + 1);
					++parts[bone];
					if (has(name + " " + upper(tree->Get_Bone_Name(bone)), { "PROP", "ROTOR", "BLADE", "FAN", "BLUR" }))
					{
						UARotors::Rotor& r = found[bone];
						if (has(name, { "BLUR", "PROPS0", "PROPS1" }))
							r.discs.push_back(i);
						else if (name.find("HUB") == std::string::npos)
							r.blades.push_back(i);
						AABoxClass box;
						part->Get_Obj_Space_Bounding_Box(box);
						if (!wide.count(bone) || box.Extent.Length2() > wide[bone].Length2())
							wide[bone] = box.Extent;
					}
				}
				part->Release_Ref();		// the model keeps it
			}
		Int n = 0;
		for (auto& f : found)
		{
			UARotors::Rotor& r = f.second;
			const Vector3& e = wide[f.first];
			r.bone = f.first;
			r.axis = e.X <= e.Y && e.X <= e.Z ? 0 : e.Y <= e.Z ? 1 : 2;
			r.above = tree->Get_Parent_Index(r.bone);
			if (r.above <= 0 || parts.count(r.above) || !has(upper(tree->Get_Bone_Name(r.above)), { "PROP", "ROTOR" }))
				r.above = 0;
			Int way = wayOf(model, r.bone, r.axis);
			if (!way && r.above)
				way = wayOf(model, r.above, r.axis);
			r.way = way ? (Real)way : n % 2 ? 1.0f : -1.0f;		// neighbours turn against each other
			r.rounds = e.Length() > 12.0f ? 4.3f : 7.1f;
			r.turn = 0.0f;
			rotors.list.push_back(r);
			++n;
		}
	}

	void hold( RenderObjClass *model, Int bone, const Matrix3D& turn )
	{
		if (!model->Is_Bone_Captured(bone))
			model->Capture_Bone(bone);
		const_cast<HTreeClass *>(model->Get_HTree())->UA_Hold_Alone(bone);
		model->Control_Bone(bone, turn);
	}

	Real soft( Real from, Real to, Real x )
	{
		x = (x - from) / (to - from);
		x = x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x;
		return x * x * (3.0f - 2.0f * x);
	}

	void pose( const UARotors& rotors, RenderObjClass *model, Real run, Real ghost, Real haze )
	{
		const Real disc = soft(0.30f, 0.80f, run);
		for (const UARotors::Rotor& r : rotors.list)
		{
			Matrix3D turn(1);
			const Real angle = r.way * 6.2831853f * r.turn;
			if (r.axis == 0)
				turn.Rotate_X(angle);
			else if (r.axis == 1)
				turn.Rotate_Y(angle);
			else
				turn.Rotate_Z(angle);
			hold(model, r.bone, turn);
			if (r.above)
				hold(model, r.above, Matrix3D(1));
			if (r.discs.empty() || r.blades.empty())
				continue;
			Bool gone = TRUE;		// shot off: the rules hide the blades, and the disc goes with them
			for (Int i : r.blades)
				if (RenderObjClass *part = model->Get_Sub_Object(i))
				{
					gone = gone && part->Is_Hidden();
					((MeshClass *)part)->UA_Fade = 1.0f - (1.0f - ghost) * disc;
					part->Release_Ref();
				}
			for (Int i : r.discs)
				if (RenderObjClass *part = model->Get_Sub_Object(i))
				{
					const Bool hide = gone || disc < 0.02f;
					if ((Bool)(part->Is_Hidden() != 0) != hide)
						part->Set_Hidden(hide);
					((MeshClass *)part)->UA_Fade = disc * haze;
					part->Release_Ref();
				}
		}
	}
}

void UARotors_turn( UARotors *&rotors, RenderObjClass *model, Real run, Real seconds )
{
	if (!rotors)
		rotors = new UARotors;
	if (rotors->model != (model->Get_Name() ? model->Get_Name() : ""))
		find(*rotors, model);
	if (rotors->list.empty())
		return;
	if (rotors->run < 0.0f)
		rotors->run = run;		// it was there before the first look at it
	const Real most = seconds / (run > rotors->run ? START : STOP), gap = run - rotors->run;
	rotors->run += gap > most ? most : gap < -most ? -most : gap;
	const Real pace = rotors->run * (0.35f + 0.65f * rotors->run);		// heavy blades: slow to begin with, and long to run out
	for (UARotors::Rotor& r : rotors->list)
		r.turn = fmodf(r.turn + pace * r.rounds * (seconds > 1.0f ? 1.0f : seconds), 1.0f);
	pose(*rotors, model, rotors->run, GHOST, 1.0f);
}

void UARotors_free( UARotors *&rotors )
{
	delete rotors;
	rotors = nullptr;
}

void UARotors_show( RenderObjClass *model, Real seconds )
{
	static std::map<std::string, UARotors> s_known;
	const char *name = model->Get_Name();
	if (!name)
		return;
	auto at = s_known.find(name);
	if (at == s_known.end())
	{
		at = s_known.emplace(name, UARotors()).first;
		find(at->second, model);
	}
	for (UARotors::Rotor& r : at->second.list)
		r.turn = fmodf(seconds * r.rounds, 1.0f);
	pose(at->second, model, 1.0f, GHOST_NEAR, HAZE_NEAR);
}

void UARotors_copy( const RenderObjClass *from, RenderObjClass *to )
{
	const HTreeClass *a = from->Get_HTree();
	HTreeClass *b = const_cast<HTreeClass *>(to->Get_HTree());
	if (!a || !b)
		return;
	Bool any = FALSE;
	for (Int i = 1; i < a->Num_Pivots() && i < b->Num_Pivots(); ++i)
		if (a->UA_Is_Alone(i) && b->Is_Bone_Captured(i))
		{
			b->UA_Hold_Alone(i);
			any = TRUE;
		}
	for (Int i = 0; any && i < from->Get_Num_Sub_Objects() && i < to->Get_Num_Sub_Objects(); ++i)
	{
		RenderObjClass *x = from->Get_Sub_Object(i), *y = to->Get_Sub_Object(i);
		if (x && y && x->Class_ID() == RenderObjClass::CLASSID_MESH && y->Class_ID() == RenderObjClass::CLASSID_MESH)
			((MeshClass *)y)->UA_Fade = ((MeshClass *)x)->UA_Fade;
		REF_PTR_RELEASE(x);
		REF_PTR_RELEASE(y);
	}
}
