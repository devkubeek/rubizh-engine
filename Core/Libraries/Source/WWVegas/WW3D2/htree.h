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

/* $Header: /Commando/Code/ww3d2/htree.h 6     10/01/01 5:55p Patrick $ */
/***********************************************************************************************
 ***                            Confidential - Westwood Studios                              ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Commando / G 3D Library                                      *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/htree.h                                $*
 *                                                                                             *
 *                       Author:: Greg_h                                                       *
 *                                                                                             *
 *                     $Modtime:: 9/28/01 3:05p                                               $*
 *                                                                                             *
 *                    $Revision:: 6                                                           $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include "pivot.h"
#include "WWMath/quat.h"
#include "WWMath/matrix3d.h"
#include "WWMath/vector3.h"
#include "WW3D2/w3d_file.h"
#include "WWDebug/wwdebug.h"

class HAnimClass;
class HAnimComboClass;
class MeshClass;
class ChunkLoadClass;
class ChunkSaveClass;
class HRawAnimClass;

/*

	HTreeClass

	A hierarchy of coordinate systems in an initial
	configuration.  All motion data is applied to one
	of these objects.  Motion is stored as deltas from
	the hierarchy tree's initial configuration.

	Normally, the user will probably not deal with
	HTreeClasses; they are used internally
	by the HierarchyModelClass.

*/
class HTreeClass
{
	W3DMPO_CODE(HTreeClass)
public:

	enum
	{
		OK,
		LOAD_ERROR
	};

	HTreeClass();
	HTreeClass(const HTreeClass & src);
	~HTreeClass();

	int					Load_W3D(ChunkLoadClass & cload);
	void					Init_Default();

	WWINLINE const char *		Get_Name()								const { return Name; }
	WWINLINE int					Num_Pivots()							const { return NumPivots; }
	int					Get_Bone_Index(const char * name)	const;
	const char *		Get_Bone_Name(int boneid)				const;
	int					Get_Parent_Index(int bone_indx)		const;

	void					Base_Update(const Matrix3D & root);

	void					Anim_Update(		const Matrix3D &		root,
													HAnimClass *			motion,
													float						frame,
													bool						ua_played = false);	///< UA build: true = this goes into the picture, see UA_Flow
	void					Anim_Update_Without_Interpolation(const Matrix3D & root,HRawAnimClass * motion,float frame);

	void					Blend_Update(		const Matrix3D &		root,
													HAnimClass *			motion0,
													float						frame0,
													HAnimClass *			motion1,
													float						frame1,
													float						percentage);

	void					Combo_Update(		const Matrix3D &		root,
													HAnimComboClass *		anim);

	WWINLINE const Matrix3D	&	Get_Transform(int pivot) const;
	WWINLINE bool					Get_Visibility(int pivot) const;
	Matrix3D				UA_Rest(int pivot) const;		// UA build: where this pivot is without an animation, seen from the root

	WWINLINE const Matrix3D &	Get_Root_Transform() const;

	// User control over a bone.  While a bone is captured, you can over-ride the
	// animation transform used by the bone.
	void					Capture_Bone(int boneindex);
	void					Release_Bone(int boneindex);
	bool					Is_Bone_Captured(int boneindex) const;
	void					Control_Bone(int boneindex,const Matrix3D & relative_tm,bool world_space_translation = false);
	void					Get_Bone_Control(int boneindex, Matrix3D & relative_tm) const;
	void					UA_Hold_Alone(int boneindex) { Pivot[boneindex].UAAlone = true; }		// UA build: Control_Bone instead of the animation, not on top of it
	/// UA build: from now on this tree remembers the pose it shows, so that a change of the animation can flow out of it
	void					UA_Remember_Pose();
	/// The next pictures lead from the pose shown last to the new animation within so many milliseconds; nothing happens when that pose is old (he was out of the picture).
	/// steps: a man comes to rest, his feet are set down one after the other
	/// turned: the whole man was turned round by half a turn in this moment, the pose shown last stays where it is
	void					UA_Flow(unsigned int milliseconds,bool steps,bool turned = false);
	/// The upper body of a man does something else than his legs: arms, head and weapon of this animation, share 0 = not at all, 1 = only it. The weapon keeps its place at the chest.
	void					UA_Layer(HAnimClass * motion,float frame,float share);
	/// His feet stand on the ground: upright = his place without any lean (null = he does not stand), slope = how much the ground rises for one unit to x and y
	void					UA_Ground(const Matrix3D * upright,const Vector2 & slope);
	/// His upper body with the weapon leans aside, radians, more than 0 = to his left; the legs and the pose remembered know nothing of it
	void					UA_Sway(float roll) { UASwayRoll = roll; }
	/// This pose instead of the animation (turn and shift of a pivot as an animation gives them), until UA_Give_None; a flow leads into it and out of it
	void					UA_Give(int boneindex,const Quaternion & turn,const Vector3 & shift);
	void					UA_Give_None() { UAGives = false; }
	/// All bones and what hangs on them so many times larger, from the root. It comes last, after every movement: the root itself keeps its length 1
	void					UA_Set_Size(float size) { UASize = size; }
	float					UA_Get_Size() const { return UASize; }
	bool					UA_Is_Alone(int boneindex) const { return Pivot[boneindex].UAAlone && Pivot[boneindex].Is_Captured(); }



	//
	//	Simple pivot evaluation methods for when the caller doesn't want
	// to update the whole animation, but needs to know the transform of
	// a pivot at a given frame.
	//
	bool					Simple_Evaluate_Pivot (HAnimClass *motion, int pivot_index, float frame, const Matrix3D &obj_tm, Matrix3D *end_tm) const;
	bool					Simple_Evaluate_Pivot (int pivot_index, const Matrix3D &obj_tm, Matrix3D *end_tm) const;

	// Scale this HTree by a constant factor:
	void					Scale(float factor);

	// Morph the bones on the HTree based on the scale passed in
	static HTreeClass *	Alter_Avatar_HTree( const HTreeClass *tree, Vector3 &scale );

	// Morph the bones on the HTree using weights from a number of other HTrees
	static HTreeClass *	Create_Morphed( int num_morph_sources,
													 const float morph_weights[],
													 const HTreeClass *tree_array[] );

	// Create an HTree by Interpolating between others
	static HTreeClass	*	Create_Interpolated( const HTreeClass * tree_a0_b0,
														   const HTreeClass * tree_a0_b1,
														   const HTreeClass * tree_a1_b0,
														   const HTreeClass * tree_a1_b1,
														   float lerp_a, float lerp_b );

	// Create an HTree by Interpolating between others
	static HTreeClass	*	Create_Interpolated( const HTreeClass * tree_base,
														   const HTreeClass * tree_a,
														   const HTreeClass * tree_b,
														   float a_scale, float b_scale );

private:

	char					Name[W3D_NAME_LEN];
	int					NumPivots;
	PivotClass *		Pivot;
	float					ScaleFactor;

	struct UAPose			// turn and shift of a pivot as the animation gives them, before the base pose
	{
		Quaternion			q;
		Vector3				t;
	};
	UAPose *				UAShown = nullptr;		///< per pivot: shown in the last picture
	UAPose *				UAFrom = nullptr;		///< per pivot: where the flow began
	UAPose *				UAGiven = nullptr;		///< per pivot, see UA_Give
	bool						UAGives = false;
	float						UASize = 1.0f;
	void						UA_Enlarge(const Matrix3D & root);
	unsigned int			UAShownAt = 0;
	unsigned int			UAFlowStart = 0;
	unsigned int			UAFlowLength = 0;

	/// The feet of a man stand elsewhere in the new animation: he lifts them there one after the other, they don't slide
	struct UALeg
	{
		int					pivot[3] = { 0, 0, 0 };	///< thigh, shin, foot
		float					lift = 0.0f;			///< most turn of the thigh in this flow, radians
	};
	UALeg						UALegs[2];
	bool						UAStepsDue = false;
	void						UA_Plan_Steps(HAnimClass * motion,float frame);
	Vector3					UA_Foot(int leg,HAnimClass * motion,float frame) const;

	float *					UAUpper = nullptr;		///< per pivot: how much of a layer it takes
	int						UAChest = 0, UAWeapon = 0;
	HAnimClass *			UALayerAnim = nullptr;
	float						UALayerFrame = 0.0f;
	float						UALayerShare = 0.0f;
	Matrix3D				UAUpright;
	Vector2					UASlope;
	bool						UAGrounded = false;
	bool						UASettles = false;		///< this flow brings him to rest
	float						UASwayRoll = 0.0f;
	void						UA_Lean_Out(const Matrix3D & root);
	void						UA_Come_Down(const Matrix3D & root);
	void						UA_Bend_Legs();

	void					Free();
	bool					read_pivots(ChunkLoadClass & cload,bool pre30);

	friend class MeshClass;



};

WWINLINE const Matrix3D &	HTreeClass::Get_Root_Transform() const
{
	return Pivot[0].Transform;
}

WWINLINE bool HTreeClass::Get_Visibility(int pivot) const
{
	WWASSERT(pivot >= 0);
	WWASSERT(pivot < NumPivots);
	return Pivot[pivot].IsVisible;
}

WWINLINE const Matrix3D & HTreeClass::Get_Transform(int pivot) const
{
	assert(pivot >= 0);
	assert(pivot < NumPivots);

	return Pivot[pivot].Transform;
}
