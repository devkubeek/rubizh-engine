/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

/* $Header: /Commando/Code/ww3d2/htree.cpp 14    10/01/01 6:07p Patrick $ */
/***********************************************************************************************
 ***                            Confidential - Westwood Studios                              ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Commando / G 3D Library                                      *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/htree.cpp                              $*
 *                                                                                             *
 *                       Author:: Greg_h                                                       *
 *                                                                                             *
 *                     $Modtime:: 10/01/01 6:06p                                              $*
 *                                                                                             *
 *                    $Revision:: 14                                                          $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */


#include "htree.h"
#include "hanim.h"
#include "hcanim.h"
#include <assert.h>
#include "WWMath/wwmath.h"
#include "WWLib/chunkio.h"
#include "w3d_file.h"
#include "WWDebug/wwmemlog.h"
#include "hrawanim.h"
#include "motchan.h"
#include "ww3d.h"

HTreeClass::HTreeClass() :
	NumPivots(0),
	Pivot(nullptr),
	ScaleFactor(1.0f)
{
}

void HTreeClass::Init_Default()
{
	Free ();

	NumPivots = 1;
	Pivot = MSGW3DNEWARRAY("HTreeClass::Pivot") PivotClass[NumPivots];

	Pivot[0].Index = 0;
	Pivot[0].Parent = nullptr;
	Pivot[0].BaseTransform.Make_Identity();
	Pivot[0].Transform.Make_Identity();
	Pivot[0].IsVisible = true;
	strcpy(Pivot[0].Name,"RootTransform");
	//::strcpy (Name, "Default");
	Name[0] = 0;



}

HTreeClass::~HTreeClass()
{
	Free();



}


HTreeClass::HTreeClass(const HTreeClass & src) :
	NumPivots(0),
	Pivot(nullptr),
	ScaleFactor(1.0f)
{
	memcpy(&Name,&src.Name,sizeof(Name));

	NumPivots = src.NumPivots;
	if (NumPivots > 0) {
		Pivot = MSGW3DNEWARRAY("HTreeClass::Pivot") PivotClass[NumPivots];
	}

	for (int pi = 0; pi < NumPivots; pi++) {
		Pivot[pi] = src.Pivot[pi];

		if (src.Pivot[pi].Parent != nullptr) {
			Pivot[pi].Parent = &(Pivot[src.Pivot[pi].Parent->Index]);
		} else {
			Pivot[pi].Parent = nullptr;
		}
	}

	ScaleFactor = src.ScaleFactor;
	UASize = src.UASize;
}

int HTreeClass::Load_W3D(ChunkLoadClass & cload)
{
	Free();

	/*
	**	Read the first chunk, it should be the hierarchy header
	*/
	if (!cload.Open_Chunk()) return LOAD_ERROR;

	if (cload.Cur_Chunk_ID() != W3D_CHUNK_HIERARCHY_HEADER) {
		// ERROR: Expected Hierarchy Header
		return LOAD_ERROR;
	}

	W3dHierarchyStruct header;
	if (cload.Read(&header,sizeof(W3dHierarchyStruct)) != sizeof(W3dHierarchyStruct)) {
		return LOAD_ERROR;
	}

	cload.Close_Chunk();

	/*
	** Check the version, if < 3.0 add a root node for everything
	** to attach to.  The load_pivots function will also have to be
	** notified of this.
	*/
	bool pre30 = false;
	if (header.Version < W3D_MAKE_VERSION(3,0)) {
		header.NumPivots ++;
		pre30 = true;
	}

	/*
	** Allocate the array of pivots
	*/
	memcpy(Name,header.Name,W3D_NAME_LEN);
	NumPivots = header.NumPivots;
	if (NumPivots < 1) {
		return LOAD_ERROR;
	}
	Pivot = MSGW3DNEWARRAY("HTreeClass::Pivot") PivotClass[NumPivots];

	/*
	** Now, read in all of the other chunks for this hierarchy.
	*/

	while (cload.Open_Chunk()) {

		switch (cload.Cur_Chunk_ID()) {

			case W3D_CHUNK_PIVOTS:
				if (!read_pivots(cload,pre30)) {
					goto Error;
				}
				break;

			default:
				// ERROR: expected W3D_CHUNK_PIVOTS!
				break;
		}
		cload.Close_Chunk();
	}

	return OK;

Error:

	Free();
	return LOAD_ERROR;
}


bool HTreeClass::read_pivots(ChunkLoadClass & cload,bool pre30)
{
	W3dPivotStruct piv;
	Matrix3D mtx;

	int first_piv = 0;

	/*
	** At (w3d file format) version 3.0, I added a node for the root.  Pre-3.0 htrees didn't have
	** this so we just put one in.
	*/
	if (pre30) {
		Pivot[0].Index = 0;
		Pivot[0].Parent = nullptr;
		Pivot[0].BaseTransform.Make_Identity();
		Pivot[0].Transform.Make_Identity();
		Pivot[0].IsVisible = true;
		strcpy(Pivot[0].Name,"RootTransform");
		first_piv++;
	}

	for (int pidx=first_piv; pidx < NumPivots; pidx++) {

		if (cload.Read(&piv,sizeof(W3dPivotStruct)) != sizeof(W3dPivotStruct)) {
			return false;
		}

		memcpy(Pivot[pidx].Name,piv.Name,W3D_NAME_LEN);
		Pivot[pidx].Index = pidx;

		Pivot[pidx].BaseTransform.Make_Identity();
		Pivot[pidx].BaseTransform.Translate(Vector3(piv.Translation.X,piv.Translation.Y,piv.Translation.Z));

#ifdef ALLOW_TEMPORARIES
		Pivot[pidx].BaseTransform =
			Pivot[pidx].BaseTransform *
			Build_Matrix3D(
				Quaternion(
							piv.Rotation.Q[0],
							piv.Rotation.Q[1],
							piv.Rotation.Q[2],
							piv.Rotation.Q[3]
				),
				mtx
			);
#else
		Pivot[pidx].BaseTransform.postMul(
			Build_Matrix3D(
				Quaternion(
							piv.Rotation.Q[0],
							piv.Rotation.Q[1],
							piv.Rotation.Q[2],
							piv.Rotation.Q[3]
				),
				mtx
			)
		);
#endif

		/*
		** At version 3.0 a root node was added, this "fixes up" pre-3.0 files
		** to have that root node
		*/
		if (pre30) {
			piv.ParentIdx += 1;
		}

		/*
		** Set the parent pointer.  The first pivot will have a parent index
		** of -1 (in post-3.0 files) so set its parent to nullptr.
		*/
		if (piv.ParentIdx == -1) {
			Pivot[pidx].Parent = nullptr;
			assert(pidx == 0);
		} else {
			Pivot[pidx].Parent = &(Pivot[piv.ParentIdx]);
		}

	}

	Pivot[0].Transform.Make_Identity();
	Pivot[0].IsVisible = true;

	return true;
}


void HTreeClass::Free()
{
	delete[] Pivot;
	Pivot = nullptr;
	NumPivots = 0;

	delete[] UAShown;
	delete[] UAFrom;
	delete[] UAUpper;
	UAUpper = nullptr;
	REF_PTR_RELEASE(UALayerAnim);
	UALayerShare = 0.0f;
	UAGrounded = false;
	delete[] UAGiven;
	UAShown = UAFrom = UAGiven = nullptr;
	UAGives = false;
	UAFlowLength = 0;

	// Also clean up other members:
	ScaleFactor = 1.0f;
}


bool HTreeClass::Simple_Evaluate_Pivot
(
	HAnimClass *		motion,
	int					pivot_index,
	float					frame,
	const Matrix3D &	obj_tm,
	Matrix3D *			end_tm
) const
{
	bool retval = false;
	end_tm->Make_Identity ();

	if (	motion != nullptr &&
			end_tm != nullptr &&
			pivot_index >= 0 &&
			pivot_index < NumPivots)
	{
		//
		//	Loop over the hierarchy of pivots that this pivot is
		// attached to and transform each.
		//
		for (	PivotClass *pivot = &Pivot[pivot_index];
				pivot != nullptr && pivot->Parent != nullptr;
				pivot = pivot->Parent)
		{
			//
			//	Build a matrix that represents the animation for this pivot
			//

			Matrix3D anim_tm;
			motion->Get_Transform(anim_tm, pivot->Index, frame);

//			Quaternion q;
//			motion->Get_Orientation (q, pivot->Index, frame);
//			Matrix3D anim_tm = ::Build_Matrix3D(q);

			Vector3 trans;
			anim_tm.Get_Translation(&trans);
			anim_tm.Set_Translation(trans * ScaleFactor);

			//
			//	Transform the animation transform by the 'relative-to-parent' transform.
			//
			Matrix3D curr_tm;
			Matrix3D::Multiply(pivot->BaseTransform, anim_tm, &curr_tm);

			//
			//	Transform the return value by this transform
			//
#ifdef ALLOW_TEMPORARIES
			Matrix3D::Multiply (curr_tm, *end_tm, end_tm);
#else
			end_tm->preMul(curr_tm);
#endif
		}

		//
		//	Transform the return value by the object's transform
		//
#ifdef ALLOW_TEMPORARIES
		Matrix3D::Multiply (obj_tm, *end_tm, end_tm);
#else
			end_tm->preMul(obj_tm);
#endif

		// Success!
		retval = true;
	}

	return retval;
}



bool HTreeClass::Simple_Evaluate_Pivot
(
	int					pivot_index,
	const Matrix3D &	obj_tm,
	Matrix3D *			end_tm
) const
{
	bool retval = false;
	end_tm->Make_Identity ();

	if (	end_tm != nullptr &&
			pivot_index >= 0 &&
			pivot_index < NumPivots)
	{
		//
		//	Loop over the hierarchy of pivots that this pivot is
		// attached to and transform each.
		//
		for (	PivotClass *pivot = &Pivot[pivot_index];
				pivot != nullptr && pivot->Parent != nullptr;
				pivot = pivot->Parent)
		{
			//
			//	Build a matrix that represents the animation for this pivot
			//
			Matrix3D anim_tm (1);

			//
			//	Transform the animation transform by the 'relative-to-parent' transform.
			//
			Matrix3D curr_tm;
			Matrix3D::Multiply (pivot->BaseTransform, anim_tm, &curr_tm);

			//
			//	Transform the return value by this transform
			//
			Matrix3D::Multiply (curr_tm, *end_tm, end_tm);
		}

		//
		//	Transform the return value by the object's transform
		//
		Matrix3D::Multiply (obj_tm, *end_tm, end_tm);
		retval = true;
	}

	return retval;
}


// Computes the base pose transform for each pivot.
void HTreeClass::Base_Update(const Matrix3D & root)
{
	PivotClass *pivot;

	Pivot[0].Transform = root;
	Pivot[0].IsVisible = true;

	for (int piv_idx=1; piv_idx < NumPivots; piv_idx++) {

		pivot = &Pivot[piv_idx];

		assert(pivot->Parent != nullptr);
		Matrix3D::Multiply(pivot->Parent->Transform, pivot->BaseTransform, &(pivot->Transform));
		pivot->IsVisible = 1;

		if (pivot->Is_Captured()) pivot->Capture_Update();
	}
	UA_Enlarge(root);
}

void HTreeClass::UA_Enlarge(const Matrix3D & root)
{
	if (UASize == 1.0f)
		return;
	const Vector3 from = root.Get_Translation();
	for (int i = 0; i < NumPivots; i++)
	{
		Matrix3D & tm = Pivot[i].Transform;
		const Vector3 at = from + (tm.Get_Translation() - from) * UASize;
		tm.Scale(UASize);
		tm.Set_Translation(at);
	}
}

void HTreeClass::UA_Remember_Pose()
{
	if (UAShown == nullptr && NumPivots > 0)
	{
		UAShown = W3DNEWARRAY UAPose[NumPivots];
		UAFrom = W3DNEWARRAY UAPose[NumPivots];

		static const char * const NAMES[2][3] = { { "thigh.L", "shin.L", "foot.L" }, { "thigh.R", "shin.R", "foot.R" } };
		for (int leg = 0; leg < 2; leg++)
			for (int part = 0; part < 3; part++)
				UALegs[leg].pivot[part] = Get_Bone_Index(NAMES[leg][part]);

		// the upper body begins softly in the spine; a child takes at least as much as its parent
		UAUpper = W3DNEWARRAY float[NumPivots];
		UAUpper[0] = 0.0f;
		const int low = Get_Bone_Index("spine.002");
		UAChest = Get_Bone_Index("spine.003");
		UAWeapon = Get_Bone_Index("GUN");
		for (int i = 1; i < NumPivots; i++)
			UAUpper[i] = UAChest == 0 || UAWeapon <= UAChest ? 0.0f : i == low ? 0.6f : i == UAChest ? 1.0f : i == UAWeapon ? 0.0f : UAUpper[Pivot[i].Parent->Index] >= 1.0f ? 1.0f : 0.0f;
		// the head stays with the run, which looks where he goes, and gives only a glance to what the arms do
		for (const char * name : { "neck", "head" })
			if (const int bone = Get_Bone_Index(name))
				UAUpper[bone] = min(UAUpper[bone], 0.35f);
	}
}

void HTreeClass::UA_Layer(HAnimClass * motion,float frame,float share)
{
	if (motion != nullptr)
		motion->Add_Ref();
	REF_PTR_RELEASE(UALayerAnim);
	UALayerAnim = motion;
	UALayerFrame = frame;
	UALayerShare = motion != nullptr && UAUpper != nullptr && UAChest != 0 && UAWeapon > UAChest && motion->Get_Num_Pivots() >= NumPivots ? share : 0.0f;
}

void HTreeClass::UA_Ground(const Matrix3D * upright,const Vector2 & slope)
{
	UAGrounded = upright != nullptr;
	if (upright != nullptr)
		UAUpright = *upright;
	UASlope = slope;
}

// Everything above the hips turns as one piece about the line to the front through the lower spine
void HTreeClass::UA_Lean_Out(const Matrix3D & root)
{
	const int low = Pivot[UAChest].Parent != nullptr ? Pivot[UAChest].Parent->Index : 0;
	if (low == 0 || UAWeapon <= UAChest || UAUpper == nullptr)
		return;
	const Vector3 about = Pivot[low].Transform.Get_Translation();
	const Matrix3D by(root.Get_X_Vector(),-UASwayRoll);
	for (int i = low; i < NumPivots; i++)
	{
		int up = i;
		while (up > low && up != UAWeapon)
			up = Pivot[up].Parent->Index;
		if (up != low && up != UAWeapon)
			continue;
		const Vector3 at = Pivot[i].Transform.Get_Translation() - about;
		Matrix3D old = Pivot[i].Transform;
		old.Set_Translation(Vector3(0,0,0));
		Matrix3D::Multiply(by,old,&Pivot[i].Transform);
		Pivot[i].Transform.Set_Translation(about + by.Rotate_Vector(at));
	}
}

// Who stops in the middle of a stride has both feet in the air for a moment, but nothing carries him any more: he comes down on the lower one
void HTreeClass::UA_Come_Down(const Matrix3D & root)
{
	const int left = UALegs[0].pivot[2], right = UALegs[1].pivot[2];
	if (left == 0 || right == 0)
		return;
	const float stands = 0.5f * (UA_Rest(left).Get_Z_Translation() + UA_Rest(right).Get_Z_Translation());
	const float low = MIN(Pivot[left].Transform.Get_Z_Translation(),Pivot[right].Transform.Get_Z_Translation()) - root.Get_Z_Translation();
	if (low <= stands)
		return;
	for (int i = 1; i < NumPivots; i++)
		if (!Pivot[i].Is_Captured())
			Pivot[i].Transform.Adjust_Z_Translation(stands - low);
}

// Turns of a bone so that it points along b instead of a
static void ua_point(Matrix3D & tm,const Vector3 & a,const Vector3 & b,const Vector3 & place)
{
	Vector3 axis;
	Vector3::Cross_Product(a,b,&axis);
	const float s = axis.Length(), c = Vector3::Dot_Product(a,b);
	Matrix3D old = tm;
	old.Set_Translation(Vector3(0,0,0));
	if (s > 1.0e-6f)
	{
		axis *= 1.0f / s;
		const Matrix3D by(axis,WWMath::Atan2(s,c));
		Matrix3D::Multiply(by,old,&tm);
	}
	tm.Set_Translation(place);
}

// The body leans and the ground may be a slope, but his feet are where they would be if he stood upright on level ground, plus the rise of
// the ground there. Hip and foot are given then, the knee follows.
void HTreeClass::UA_Bend_Legs()
{
	Matrix3D back;
	Pivot[0].Transform.Get_Orthogonal_Inverse(back);
	const Vector3 middle = UAUpright.Get_Translation();
	const float most = 3.5f;				// units; more is a wall, not a slope
	for (int leg = 0; leg < 2; leg++)
	{
		const int * part = UALegs[leg].pivot;
		if (part[0] == 0 || part[1] == 0 || part[2] == 0)
			continue;
		Matrix3D & thigh = Pivot[part[0]].Transform;
		Matrix3D & shin = Pivot[part[1]].Transform;
		Matrix3D & foot = Pivot[part[2]].Transform;
		const Vector3 hip = thigh.Get_Translation(), knee = shin.Get_Translation(), old = foot.Get_Translation();

		Matrix3D inside, wanted;
		Matrix3D::Multiply(back,foot,&inside);
		Matrix3D::Multiply(UAUpright,inside,&wanted);
		Vector3 to = wanted.Get_Translation();
		to.Z += WWMath::Clamp((to.X - middle.X) * UASlope.X + (to.Y - middle.Y) * UASlope.Y,-most,most);

		const float upper = (knee - hip).Length(), lower = (old - knee).Length();
		Vector3 way = to - hip;
		float far_ = way.Length();
		if (upper < 0.01f || lower < 0.01f || far_ < 0.01f)
			continue;
		way *= 1.0f / far_;
		const float reach = (upper + lower) * 0.999f;
		if (far_ > reach)
			far_ = reach;
		if (far_ < WWMath::Fabs(upper - lower) * 1.01f)
			far_ = WWMath::Fabs(upper - lower) * 1.01f;
		to = hip + way * far_;

		// the knee stays on the side where it was
		Vector3 out = knee - hip;
		out -= way * Vector3::Dot_Product(out,way);
		if (out.Length() < 0.01f)
		{
			out = foot.Get_X_Vector();		// a straight leg: to the front
			out -= way * Vector3::Dot_Product(out,way);
			if (out.Length() < 0.01f)
				continue;
		}
		out.Normalize();
		const float along = (upper * upper - lower * lower + far_ * far_) / (2.0f * far_);
		const float aside = WWMath::Sqrt(MAX(0.0f,upper * upper - along * along));
		const Vector3 bent = hip + way * along + out * aside;

		ua_point(thigh,(knee - hip) * (1.0f / upper),(bent - hip) * (1.0f / upper),hip);
		ua_point(shin,(old - knee) * (1.0f / lower),(to - bent) * (1.0f / lower),bent);

		// the sole lies on the slope
		const Matrix3D before = foot;
		foot = wanted;
		const float steep = UASlope.Length();
		if (steep > 0.02f)
			ua_point(foot,Vector3(0,0,1),Vector3(-UASlope.X,-UASlope.Y,1.0f) * (1.0f / WWMath::Sqrt(1.0f + steep * steep)),to);
		foot.Set_Translation(to);
		Matrix3D undo, moved;
		before.Get_Orthogonal_Inverse(undo);
		Matrix3D::Multiply(foot,undo,&moved);
		for (int i = part[2] + 1; i < NumPivots; i++)
			if (Pivot[i].Parent == &Pivot[part[2]])
			{
				const Matrix3D toe = Pivot[i].Transform;
				Matrix3D::Multiply(moved,toe,&Pivot[i].Transform);
			}
	}
}

// Where the foot is, seen from the root: with motion in that animation, without it where the flow began
Vector3 HTreeClass::UA_Foot(int leg,HAnimClass * motion,float frame) const
{
	Vector3 at(0,0,0);
	for (int i = UALegs[leg].pivot[2]; i > 0; i = Pivot[i].Parent->Index)
	{
		Vector3 trans = UAFrom[i].t;
		Quaternion q = UAFrom[i].q;
		if (motion != nullptr)
		{
			motion->Get_Translation(trans,i,frame);
			motion->Get_Orientation(q,i,frame);
		}
		const Vector3 inside = trans + q.Rotate_Vector(at);
		Matrix3D::Transform_Vector(Pivot[i].BaseTransform,inside,&at);
	}
	return at;
}

void HTreeClass::UA_Plan_Steps(HAnimClass * motion,float frame)
{
	UAStepsDue = false;
	for (int leg = 0; leg < 2; leg++)
	{
		UALegs[leg].lift = 0.0f;
		if (UALegs[leg].pivot[0] == 0 || UALegs[leg].pivot[1] == 0 || UALegs[leg].pivot[2] == 0 || UALegs[leg].pivot[2] >= motion->Get_Num_Pivots())
			continue;
		const Vector3 way = UA_Foot(leg,motion,frame) - UA_Foot(leg,nullptr,0.0f);
		const float length = WWMath::Sqrt(way.X * way.X + way.Y * way.Y);
		const float least = 0.3f, full = 3.0f, most = 0.62f;		// shorter than this is a shift of the weight; units of the game; radians
		if (length > least)
			UALegs[leg].lift = most * WWMath::Sqrt(MIN(length / full,1.0f));
	}
}

void HTreeClass::UA_Give(int boneindex,const Quaternion & turn,const Vector3 & shift)
{
	if (boneindex <= 0 || boneindex >= NumPivots)
		return;
	if (!UAGives)
	{
		if (UAGiven == nullptr)
			UAGiven = W3DNEWARRAY UAPose[NumPivots];
		for (int i = 0; i < NumPivots; i++)
		{
			UAGiven[i].q = Quaternion(true);
			UAGiven[i].t = Vector3(0,0,0);
		}
		UAGives = true;
	}
	UAGiven[boneindex].q = turn;
	UAGiven[boneindex].t = shift;
}

void HTreeClass::UA_Flow(unsigned int milliseconds,bool steps,bool turned)
{
	const unsigned int oldest = 250;
	const unsigned int now = WW3D::Get_Logic_Time_Milliseconds();

	UAFlowLength = 0;
	if (UAShown == nullptr || UAShownAt == 0 || now - UAShownAt > oldest)
		return;
	for (int piv_idx = 1; piv_idx < NumPivots; piv_idx++)
		UAFrom[piv_idx] = UAShown[piv_idx];
	if (turned)
		for (int piv_idx = 1; piv_idx < NumPivots; piv_idx++)
			if (Pivot[piv_idx].Parent == &Pivot[0])
			{
				// the shift and turn of a pivot come after its place at rest
				Matrix3D rest = Pivot[piv_idx].BaseTransform, undo, round(true), shown(true), out;
				rest.Get_Orthogonal_Inverse(undo);
				round.Rotate_Z(WWMATH_PI);
				shown = Matrix3D(UAFrom[piv_idx].q,UAFrom[piv_idx].t);
				Matrix3D::Multiply(rest,shown,&out);
				Matrix3D::Multiply(round,out,&shown);
				Matrix3D::Multiply(undo,shown,&out);
				UAFrom[piv_idx].q = Build_Quaternion(out);
				UAFrom[piv_idx].t = out.Get_Translation();
			}
	UAFlowStart = now;
	UAFlowLength = milliseconds;
	UAStepsDue = steps;
	UASettles = steps;
	UALegs[0].lift = UALegs[1].lift = 0.0f;
}

void HTreeClass::Anim_Update(const Matrix3D & root,HAnimClass * motion,float frame,bool ua_played)
{
	PivotClass *pivot;
	Matrix3D mtx;

	// UA build: how much of the new animation is in the picture already, 1 = all of it
	const bool ua_remember = ua_played && UAShown != nullptr;
	float ua_share = 1.0f;
	float ua_k = 1.0f;
	float ua_bend[2] = { 0.0f, 0.0f };		// of the legs that step now
	if (ua_remember)
	{
		const unsigned int now = WW3D::Get_Logic_Time_Milliseconds();
		if (UAFlowLength != 0)
		{
			if (now - UAFlowStart < UAFlowLength)
			{
				const float k = float(now - UAFlowStart) / float(UAFlowLength);
				ua_k = k;
				ua_share = k * k * (3.0f - 2.0f * k);
				if (UAStepsDue)
					UA_Plan_Steps(motion,frame);
				for (int leg = 0; leg < 2; leg++)
				{
					const float own = (k - 0.3f * leg) / 0.7f;
					if (own > 0.0f && own < 1.0f)
						ua_bend[leg] = UALegs[leg].lift * WWMath::Sin(own * WWMATH_PI);
				}
			}
			else
				UAFlowLength = 0;
		}
		UAShownAt = now;
	}

	Pivot[0].Transform = root;
	Pivot[0].IsVisible = true;

	int num_anim_pivots = motion->Get_Num_Pivots ();

	// UA build: with a layer the weapon hangs at the chest, so its place there is mixed and not its place in the world
	const bool ua_layered = ua_remember && !UAGives && UALayerShare > 0.0f && UALayerAnim != nullptr && num_anim_pivots >= NumPivots;
	Quaternion ua_hold_q;
	Vector3 ua_hold_t;
	if (ua_layered)
	{
		Quaternion q[2];
		Vector3 t[2];
		const Matrix3D none(true);
		for (int i = 0; i < 2; i++)
		{
			Matrix3D chest, weapon, undo, held;
			HAnimClass * from = i == 0 ? motion : UALayerAnim;
			const float at = i == 0 ? frame : UALayerFrame;
			Simple_Evaluate_Pivot(from,UAChest,at,none,&chest);
			Simple_Evaluate_Pivot(from,UAWeapon,at,none,&weapon);
			chest.Get_Orthogonal_Inverse(undo);
			Matrix3D::Multiply(undo,weapon,&held);
			q[i] = Build_Quaternion(held);
			t[i] = held.Get_Translation();
		}
		Fast_Slerp(ua_hold_q,q[0],q[1],UALayerShare);
		ua_hold_t = t[0] + (t[1] - t[0]) * UALayerShare;
	}

	for (int piv_idx=1; piv_idx < NumPivots; piv_idx++) {
		pivot = &Pivot[piv_idx];

		// base pose
		assert(pivot->Parent != nullptr);
		Matrix3D::Multiply(pivot->Parent->Transform, pivot->BaseTransform, &(pivot->Transform));

		// Don't update this pivot if the HTree doesn't have animation data for it...
		if (piv_idx < num_anim_pivots) {

			// animation
			Vector3 trans;
			motion->Get_Translation(trans,piv_idx,frame);
			Quaternion q;
			motion->Get_Orientation(q,piv_idx,frame);
			if (UAGives)
			{
				q = UAGiven[piv_idx].q;
				trans = UAGiven[piv_idx].t;
			}

			if (ua_layered)
			{
				if (piv_idx == UAWeapon)
				{
					Matrix3D held, undo, at;
					::Build_Matrix3D(ua_hold_q,held);
					held.Set_Translation(ua_hold_t);
					pivot->Transform.Get_Orthogonal_Inverse(undo);
					Matrix3D::Multiply(undo,Pivot[UAChest].Transform,&at);
					Matrix3D::Multiply(at,held,&mtx);
					q = Build_Quaternion(mtx);
					trans = mtx.Get_Translation() * (1.0f / ScaleFactor);
				}
				else if (UAUpper[piv_idx] > 0.0f)
				{
					const float share = UALayerShare * UAUpper[piv_idx];
					Vector3 other;
					UALayerAnim->Get_Translation(other,piv_idx,UALayerFrame);
					Quaternion to, own = q;
					UALayerAnim->Get_Orientation(to,piv_idx,UALayerFrame);
					Fast_Slerp(q,own,to,share);
					trans += (other - trans) * share;
				}
			}

			if (ua_remember)
			{
				if (ua_share < 1.0f)
				{
					const UAPose & from = UAFrom[piv_idx];
					const Quaternion to = q;
					bool stepped = false;
					trans = from.t + (trans - from.t) * ua_share;
					for (int leg = 0; leg < 2; leg++)
					{
						const UALeg & l = UALegs[leg];
						if (l.lift > 0.0f && (piv_idx == l.pivot[0] || piv_idx == l.pivot[1] || piv_idx == l.pivot[2]))
						{
							// the first foot goes in the first part of the flow, the other one after it; the knee comes forward
							float own = (ua_k - 0.3f * leg) / 0.7f;
							own = own <= 0.0f ? 0.0f : own >= 1.0f ? 1.0f : own * own * (3.0f - 2.0f * own);
							Fast_Slerp(q,from.q,to,own);
							const float turn = piv_idx == l.pivot[1] ? 2.0f * ua_bend[leg] : -ua_bend[leg];
							q = q * Axis_To_Quat(Vector3(0,1,0),turn);
							stepped = true;
						}
					}
					if (!stepped)
						Fast_Slerp(q,from.q,to,ua_share);
				}
				UAShown[piv_idx].q = q;
				UAShown[piv_idx].t = trans;
			}

			pivot->Transform.Translate(trans * ScaleFactor);
			::Build_Matrix3D(q,mtx);

#ifdef ALLOW_TEMPORARIES
			pivot->Transform = pivot->Transform * mtx;
#else
			pivot->Transform.postMul(mtx);
#endif

			// visibility
			pivot->IsVisible = motion->Get_Visibility(piv_idx,frame);
		}

		if (pivot->Is_Captured())
		{
			pivot->Capture_Update();
			pivot->IsVisible = true;
		}
	}

	if (ua_remember && UASwayRoll != 0.0f && !UAGives)
		UA_Lean_Out(root);
	if (ua_remember && UAGrounded && !UAGives)
	{
		if (UASettles && UAFlowLength != 0)
			UA_Come_Down(root);
		UA_Bend_Legs();
	}
	UA_Enlarge(root);
}

/*Customized version of the above which excludes interpolation and assumes HRawAnimClass
For use by 'Generals' -MW*/
void HTreeClass::Anim_Update_Without_Interpolation(const Matrix3D & root,HRawAnimClass * motion,float frame)
{
	if (WW3D::Get_Sync_Frame_Time() == 0 && (int)motion->Get_Frame_Rate() == WWSyncPerSecond)
	{
		// TheSuperHackers @tweak Keep the animation frame step in sync with the ww3d frame step if they can align.
		// @todo This needs improving if the WWSyncPerSecond is changed or the animation frame rates can be larger.
		static_assert(WWSyncPerSecond == 30, "This is currently catered to a 30 fps sync");
		return;
	}

	PivotClass *pivot,*endpivot,*lastAnimPivot;

	Pivot[0].Transform = root;
	Pivot[0].IsVisible = true;

	int num_anim_pivots = motion->Get_Num_Pivots ();

	//Get integer frame
	int iframe=WWMath::Float_To_Long(frame);
	if (iframe >= motion->Get_Num_Frames())
		iframe = 0;

	Vector3 trans;
	Quaternion q;
	Matrix3D mtx;

	struct NodeMotionStruct * nodeMotion = ((HRawAnimClass*)motion)->Get_Node_Motion_Array();
	nodeMotion += 1;	//skip the root node

	pivot = &Pivot[1];
	endpivot=pivot+(NumPivots-1);
	lastAnimPivot = &Pivot[num_anim_pivots];

	for (; pivot < endpivot; pivot++,nodeMotion++) {

		// base pose
		assert(pivot->Parent != nullptr);
		Matrix3D::Multiply(pivot->Parent->Transform, pivot->BaseTransform, &(pivot->Transform));

		// Don't update this pivot if the HTree doesn't have animation data for it...
		if (pivot < lastAnimPivot)
		{

			// animation
			trans.Set(0.0f,0.0f,0.0f);
			Matrix3D *xform=&pivot->Transform;

			if (nodeMotion->X != nullptr)
				nodeMotion->X->Get_Vector(iframe,&(trans[0]));
			if (nodeMotion->Y != nullptr)
				nodeMotion->Y->Get_Vector(iframe,&(trans[1]));
			if (nodeMotion->Z != nullptr)
				nodeMotion->Z->Get_Vector(iframe,&(trans[2]));

			if (ScaleFactor == 1.0f)
				xform->Translate(trans);
			else
				xform->Translate(trans*ScaleFactor);

			if (nodeMotion->Q != nullptr)
			{	nodeMotion->Q->Get_Vector_As_Quat(iframe, q);
#ifdef ALLOW_TEMPORARIES
				*xform = *xform * ::Build_Matrix3D(q,mtx);
#else
				xform->postMul(::Build_Matrix3D(q,mtx));
#endif
			}

			// visibility
			if (nodeMotion->Vis != nullptr)
				pivot->IsVisible=(nodeMotion->Vis->Get_Bit(iframe) == 1);
			else
				pivot->IsVisible=1;
		}

		if (pivot->Is_Captured())
		{
			pivot->Capture_Update();
			pivot->IsVisible = true;
		}
	}
	UA_Enlarge(root);
}


void HTreeClass::Blend_Update
(
	const Matrix3D &					root,
	HAnimClass *						motion0,
	float									frame0,
	HAnimClass *						motion1,
	float									frame1,
	float									percentage		// 0.0 = motion0.  1.0 = motion1
)
{
	PivotClass *pivot;
	Matrix3D mtx;

	Pivot[0].Transform = root;
	Pivot[0].IsVisible = true;

	int num_anim_pivots = MIN( motion0->Get_Num_Pivots (), motion1->Get_Num_Pivots () );

	for (int piv_idx=1; piv_idx < NumPivots; piv_idx++) {

		pivot = &Pivot[piv_idx];

		assert(pivot->Parent != nullptr);
		Matrix3D::Multiply(pivot->Parent->Transform,pivot->BaseTransform,&(pivot->Transform));

		if (piv_idx < num_anim_pivots) {
			// interpolated translation
			Vector3 trans0;
			motion0->Get_Translation(trans0,piv_idx,frame0);
			Vector3 trans1;
			motion1->Get_Translation(trans1,piv_idx,frame1);
			Vector3 lerped = (1.0 - percentage) * trans0 + (percentage) * trans1;
			pivot->Transform.Translate(lerped * ScaleFactor);

			// interpolated rotation
			Quaternion q0;
			motion0->Get_Orientation(q0,piv_idx,frame0);
			Quaternion q1;
			motion1->Get_Orientation(q1,piv_idx,frame1);
			Quaternion q;
			Fast_Slerp(q,q0,q1,percentage);
#ifdef ALLOW_TEMPORARIES
			pivot->Transform = pivot->Transform * Build_Matrix3D(q);
#else
			pivot->Transform.postMul(Build_Matrix3D(q,mtx));
#endif

			pivot->IsVisible = (motion0->Get_Visibility(piv_idx,frame0) || motion1->Get_Visibility(piv_idx,frame1));
		}

		if (pivot->Is_Captured())
		{
			pivot->Capture_Update();
			pivot->IsVisible = true;
		}
	}
	UA_Enlarge(root);
}



void HTreeClass::Combo_Update
(
	const Matrix3D & root,
	HAnimComboClass *anim
)
{
	PivotClass *pivot;
	Matrix3D mtx;

	Pivot[0].Transform = root;
	Pivot[0].IsVisible = true;

	int num_anim_pivots = 100000;
	for ( int anim_num = 0; anim_num < anim->Get_Num_Anims(); anim_num++ ) {
		num_anim_pivots = MIN( num_anim_pivots, anim->Peek_Motion( anim_num )->Get_Num_Pivots() );
	}
	if ( num_anim_pivots == 100000 ) {
		num_anim_pivots = 0;
	}

	for (int piv_idx=1; piv_idx < NumPivots; piv_idx++) {

		pivot = &Pivot[piv_idx];
		assert(pivot->Parent != nullptr);
		Matrix3D::Multiply(pivot->Parent->Transform,pivot->BaseTransform,&(pivot->Transform));

		if (piv_idx < num_anim_pivots) {

#define	ASSUME_NORMALIZED_ANIM_COMBO_WEIGHTS

			Vector3 trans(0,0,0);
			Quaternion q0;
			Quaternion q1;
#ifndef ASSUME_NORMALIZED_ANIM_COMBO_WEIGHTS
			float	last_weight = 0;
#endif
			float	weight_total = 0;
			int wcount = 0;

			int anim_num = 0;
			for ( ; anim_num < anim->Get_Num_Anims(); anim_num++ ) {

				HAnimClass *motion = anim->Get_Motion( anim_num );

				if ( motion != nullptr ) {

					float frame_num = anim->Get_Frame( anim_num );

					PivotMapClass * pivot_map = anim->Get_Pivot_Weight_Map( anim_num );

					//float	*pivot_map = anim->Get_Pivot_Weight_Map( anim_num );

					float	weight = anim->Get_Weight( anim_num );

					if ( pivot_map != nullptr ) {
						weight *= (*pivot_map)[piv_idx];
						// GREG - Pivot maps are ref counted so shouldn't we
						// release the rivot map here?
						pivot_map->Release_Ref();
					}

					if ( weight != 0.0 ) {

						wcount++;
						Vector3 temp_trans;
						motion->Get_Translation( temp_trans, piv_idx, frame_num );
						trans += weight * ScaleFactor * temp_trans;
						weight_total += weight;

#ifdef ASSUME_NORMALIZED_ANIM_COMBO_WEIGHTS
						motion->Get_Orientation(q1,piv_idx, frame_num );
						if ( wcount == 1 ) {
							q0 = q1;
						} else {
							Fast_Slerp(q0, q0, q1, weight / weight_total );
						}
#else
						q0 = q1;
						motion->Get_Orientation(q1, piv_idx, frame_num );
						last_weight = weight;
#endif
					}

					motion->Release_Ref();

				}
			}

#ifdef ASSUME_NORMALIZED_ANIM_COMBO_WEIGHTS

			if (weight_total != 0.0f ) {
				// SKB: Removed assert because I have a case where I don't want normalization.
				// 	  One anim moves X, the other moves Y.  Assert was just in to warn programmers.
//				WWASSERT(WWMath::Fabsf( weight_total - 1.0 ) < WWMATH_EPSILON);

				pivot->Transform.Translate(trans);
#ifdef ALLOW_TEMPORARIES
				pivot->Transform = pivot->Transform * Build_Matrix3D(q0);
#else
				pivot->Transform.postMul(Build_Matrix3D(q0,mtx));
#endif
			}
#else
			if (( weight_total != 0.0f ) && (wcount >= 2)) {

				pivot->Transform.Translate( trans / weight_total );
				Quaternion q = Slerp_( q0, q1, last_weight / weight_total );
				pivot->Transform = pivot->Transform * Build_Matrix3D(q);

			} else if (weight_total != 0.0f) {

				pivot->Transform.Translate( trans / weight_total );
				pivot->Transform = pivot->Transform * Build_Matrix3D(q1);
			}
#endif

			pivot->IsVisible = false;

			for ( anim_num = 0; (anim_num < anim->Get_Num_Anims()) && (!pivot->IsVisible); anim_num++ ) {
				HAnimClass *motion = anim->Get_Motion( anim_num );
				if ( motion != nullptr ) {
					float frame_num = anim->Get_Frame( anim_num );

					pivot->IsVisible |= motion->Get_Visibility(piv_idx,frame_num);

					motion->Release_Ref();
				}
			}
		}

		if (pivot->Is_Captured())
		{
			pivot->Capture_Update();
			pivot->IsVisible = true;
		}
	}
	UA_Enlarge(root);
}


int HTreeClass::Get_Bone_Index(const char * name) const
{
	for (int i=0; i < NumPivots; i++) {
		if (stricmp(Pivot[i].Name,name) == 0) {
			return i;
		}
	}
	return 0;
}


const char * HTreeClass::Get_Bone_Name(int boneidx) const
{
	assert(boneidx >= 0);
	assert(boneidx < NumPivots);

	return Pivot[boneidx].Name;
}


int HTreeClass::Get_Parent_Index(int boneidx) const
{
	assert(boneidx >= 0);
	assert(boneidx < NumPivots);

	if (Pivot[boneidx].Parent != nullptr) {
		return Pivot[boneidx].Parent->Index;
	} else {
		return 0;
	}
}


// Scale this HTree by a constant factor:
void HTreeClass::Scale(float factor)
{
	if (factor == 1.0f) return;

	// Scale pivot translations
	for (int i = 0; i < NumPivots; i++) {
		Matrix3D &pivot_transform = Pivot[i].BaseTransform;
		Vector3 pivot_translation;
		pivot_transform.Get_Translation(&pivot_translation);
		pivot_translation *= factor;
		pivot_transform.Set_Translation(pivot_translation);
	}

	// Set state used later to scale animations:
	ScaleFactor *= factor;
}



void HTreeClass::Capture_Bone(int boneindex)
{
	assert(boneindex >= 0);
	assert(boneindex < NumPivots);
#ifdef LAZY_CAP_MTX_ALLOC
	if (Pivot[boneindex].CapTransformPtr == nullptr)
	{
		Pivot[boneindex].CapTransformPtr = MSGW3DNEW("PivotClassCaptureBoneMtx") DynamicMatrix3D;
		Pivot[boneindex].CapTransformPtr->Mat.Make_Identity();
	}
#else
	Pivot[boneindex].IsCaptured = true;
#endif
}

void HTreeClass::Release_Bone(int boneindex)
{
	assert(boneindex >= 0);
	assert(boneindex < NumPivots);
#ifdef LAZY_CAP_MTX_ALLOC
	delete Pivot[boneindex].CapTransformPtr;
	Pivot[boneindex].CapTransformPtr = nullptr;
#else
	Pivot[boneindex].IsCaptured = false;
#endif
}

bool HTreeClass::Is_Bone_Captured(int boneindex) const
{
	assert(boneindex >= 0);
	assert(boneindex < NumPivots);
	return Pivot[boneindex].Is_Captured();
}

void HTreeClass::Control_Bone(int boneindex,const Matrix3D & relative_tm,bool world_space_translation)
{
	assert(boneindex >= 0);
	assert(boneindex < NumPivots);
	assert(Pivot[boneindex].Is_Captured());

#ifdef LAZY_CAP_MTX_ALLOC
	if (Pivot[boneindex].CapTransformPtr == nullptr)
		return;
	Pivot[boneindex].WorldSpaceTranslation = world_space_translation;
	Pivot[boneindex].CapTransformPtr->Mat = relative_tm;
#else
	Pivot[boneindex].WorldSpaceTranslation = world_space_translation;
	Pivot[boneindex].CapTransform = relative_tm;
#endif
}

void HTreeClass::Get_Bone_Control(int boneindex, Matrix3D & relative_tm) const
{
	assert(boneindex >= 0);
	assert(boneindex < NumPivots);

	//
	//	Return the bone's control transform to the caller
	//
	if (Pivot[boneindex].IsCaptured) {
		relative_tm = Pivot[boneindex].CapTransform;
	} else {
		relative_tm.Make_Identity ();
	}
}

HTreeClass * HTreeClass::Alter_Avatar_HTree( const HTreeClass *tree, Vector3 &scale)
{
	// This is a specific list of pivot names used in the avatar meshes that we need to special case for scaling
	// The reason is due to the fact that we want to scale the avatar's bone structure with differing amount for
	// each axis, and with the T-pos of the avatar skeleton, undesirable results are caused due to the arms and hands
	// being stretched out on the Y-axis instead of the Z-axis like the rest of the bodies. Hence, the list of pivots
	// below are ones that I will special case and scale them based on the Z-axis scaling factor instead of the Y-axis
	// scaling factor.
	const char * flip_list[] = {
		" RIGHTFOREARM",
		" RIGHTHAND",
		" LEFTFOREARM",
		" LEFTHAND",
		"RIGHTINDEX",
		"RIGHTFINGERS",
		"RIGHTTHUMB",
		"LEFTINDEX",
		"LEFTFINGERS",
		"LEFTTHUMB",
		nullptr
	};

	// Clone the new tree with the tree that is passed in
	HTreeClass * new_tree = new HTreeClass( *tree );

	// Go through each of the pivots and calculate and transform the pivots to match the desired scaling factor
	for(int pi = 0; pi < new_tree->NumPivots; ++pi) {
		PivotClass piv = tree->Pivot[pi];
		Vector3 adjusted_scale = scale;

		// If there is no parent, skip
		if(!piv.Parent) continue;

		// If the pivot is on the flip list, use the Z scale to scale both the Z & Y axis
		int index = 0;
		while(true) {
			if(!flip_list[index]) {
				break;
			} else if(strcmp(piv.Name, flip_list[index]) == 0) {
				adjusted_scale.Y = scale.Z;
				break;
			}
			++index;
		}

		// Get the positions of the pivot and the pivot's parent in worldspace & apply the altering scale to it
		Vector3 pivot_pos = piv.Transform.Get_Translation();
		Vector3 pivot_parent_pos = piv.Parent->Transform.Get_Translation();
		pivot_pos.Scale(adjusted_scale);
		pivot_parent_pos.Scale(adjusted_scale);

		// Get the pivot's parent's inverse transform
		Matrix3D parent_inverse_transform;
		piv.Parent->Transform.Get_Inverse(parent_inverse_transform);

		// Get the new desired vector in worldspace
		Vector3 new_relative_vector = pivot_pos - pivot_parent_pos;

		// Rotate the new vector by the pivot's parent's inverse transform to put it in local space
		new_relative_vector = parent_inverse_transform.Rotate_Vector(new_relative_vector);

		// Store the final result in the new HTree
		new_tree->Pivot[pi].BaseTransform.Set_Translation( new_relative_vector );
	}

	return new_tree;
}

// Morph the bones on the HTree using weights from a number of other HTrees
HTreeClass * HTreeClass::Create_Morphed(	int num_morph_sources,
														const float morph_weights[],
														const HTreeClass *tree_array[] )
{
	int i;
	assert(num_morph_sources>0);
	for(i=0;i<num_morph_sources;i++) {
		assert( tree_array[i] );
		assert( morph_weights[i]>=0.0f && morph_weights[i]<=1.0f );
	}
	for(i=0;i<num_morph_sources-1;i++) {
		assert( tree_array[i]->NumPivots == tree_array[i+1]->NumPivots );
	}

	// Clone the first one,
	HTreeClass * new_tree = W3DNEWARRAY HTreeClass( *tree_array[0] );

	// Then interpolate all the pivots translations
	for (int pi = 0; pi < new_tree->NumPivots; pi++) {

		Vector3 pos(0.0f,0.0f,0.0f);
		for(int nm = 0; nm < num_morph_sources; nm++) {
			pos.X += tree_array[nm]->Pivot[pi].BaseTransform.Get_Translation().X*morph_weights[nm];
			pos.Y += tree_array[nm]->Pivot[pi].BaseTransform.Get_Translation().Y*morph_weights[nm];
			pos.Z += tree_array[nm]->Pivot[pi].BaseTransform.Get_Translation().Z*morph_weights[nm];
		}

		new_tree->Pivot[pi].BaseTransform.Set_Translation( pos );
	}

	return new_tree;
}

// Create an HTree by Interpolating between others
HTreeClass * HTreeClass::Create_Interpolated(	const HTreeClass * tree_a0_b0,
																const HTreeClass * tree_a0_b1,
																const HTreeClass * tree_a1_b0,
																const HTreeClass * tree_a1_b1,
																float lerp_a, float lerp_b )
{
	assert( tree_a0_b0->NumPivots == tree_a0_b1->NumPivots );
	assert( tree_a0_b0->NumPivots == tree_a1_b0->NumPivots );
	assert( tree_a0_b0->NumPivots == tree_a1_b1->NumPivots );

	// Clone the first one,
	HTreeClass * new_tree = W3DNEW HTreeClass( *tree_a0_b0 );

	// Then interpolate all the pivots translations
	Vector3 pos_a0, pos_a1, pos;
	for (int pi = 0; pi < new_tree->NumPivots; pi++) {

		Vector3::Lerp( tree_a0_b0->Pivot[pi].BaseTransform.Get_Translation(),
							  		  tree_a0_b1->Pivot[pi].BaseTransform.Get_Translation(),
									  lerp_b, &pos_a0 );
		Vector3::Lerp( tree_a1_b0->Pivot[pi].BaseTransform.Get_Translation(),
									  tree_a1_b1->Pivot[pi].BaseTransform.Get_Translation(),
									  lerp_b, &pos_a1 );
		Vector3::Lerp( pos_a0, pos_a1, lerp_a, &pos );

		new_tree->Pivot[pi].BaseTransform.Set_Translation( pos );
	}

	return new_tree;
}

// Create an HTree by Interpolating between others
HTreeClass * HTreeClass::Create_Interpolated(const HTreeClass * tree_base,
														   const HTreeClass * tree_a,
														   const HTreeClass * tree_b,
														   float a_scale, float b_scale )
{
	WWMEMLOG(MEM_ANIMATION);
	assert( tree_base->NumPivots == tree_a->NumPivots );
	assert( tree_base->NumPivots == tree_b->NumPivots );

	// Clone the first one,
	HTreeClass * new_tree = W3DNEW HTreeClass( *tree_base );

	float	a_scale_abs = WWMath::Fabsf_Legacy( a_scale );
	float	b_scale_abs = WWMath::Fabsf_Legacy( b_scale );

	if ( a_scale_abs + b_scale_abs > 0 ) {

		// Then interpolate all the pivots translations
		Vector3 pos_a, pos_b, pos;
		for (int pi = 0; pi < new_tree->NumPivots; pi++) {

			Vector3::Lerp( tree_base->Pivot[pi].BaseTransform.Get_Translation(),
							  			 tree_a->Pivot[pi].BaseTransform.Get_Translation(),
										 a_scale, &pos_a );
			Vector3::Lerp( tree_base->Pivot[pi].BaseTransform.Get_Translation(),
										 tree_b->Pivot[pi].BaseTransform.Get_Translation(),
										 b_scale, &pos_b );

			pos   = (pos_a * a_scale_abs + pos_b * b_scale_abs ) / ( a_scale_abs + b_scale_abs );

			new_tree->Pivot[pi].BaseTransform.Set_Translation( pos );
		}
	}

	return new_tree;
}

// UA build: where this pivot is without an animation, seen from the root
Matrix3D HTreeClass::UA_Rest(int pivot) const
{
	Matrix3D rest = Pivot[pivot].BaseTransform;
	for (const PivotClass * up = Pivot[pivot].Parent; up != nullptr; up = up->Parent)
	{
		if (up->Parent == nullptr)
			break;			// the root takes the place of the object
		Matrix3D whole;
		Matrix3D::Multiply(up->BaseTransform, rest, &whole);
		rest = whole;
	}
	return rest;
}
