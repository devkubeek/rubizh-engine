// UA build: the strap on the thigh of a soldier, see UATourniquetDraw.h. The model comes from tools/cover/tourniquet.py, one for the men of all armies.

#include <set>

#include "Common/GameType.h"
#include "GameLogic/Object.h"
#include "GameLogic/UARescue.h"
#include "GameLogic/UATourniquet.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/UATourniquetDraw.h"
#include "WW3D2/hlod.h"
#include "WW3D2/htree.h"

namespace
{
	const char *const MODEL = "UATourniq";
	const Real LOOSE = 1.32f;									///< so much wider before it is tightened
	enum { STRAP = 1, STICK = 2 };						///< bones of the model
	std::set<ObjectID> s_seen;								///< who has the strap on his model

	RenderObjClass *wornOn( RenderObjClass *model, Int bone )
	{
		for (Int i = 0; i < model->Get_Num_Sub_Objects_On_Bone(bone); ++i)
			if (RenderObjClass *part = model->Get_Sub_Object_On_Bone(i, bone))
			{
				if (part->Get_Name() && stricmp(part->Get_Name(), MODEL) == 0)
					return part;
				part->Release_Ref();
			}
		return nullptr;
	}

	void hold( RenderObjClass *strap, Int bone, const Matrix3D& how )
	{
		if (!strap->Is_Bone_Captured(bone))
			strap->Capture_Bone(bone);
		strap->Control_Bone(bone, how);
	}
}

void UATourniquetDraw_show( const Object *man, RenderObjClass *model, Real size )
{
	if (!man || !model || !UATourniquet_any() && !UARescue_any() && s_seen.empty())
		return;
	UATourniquetLook look;
	const Bool worn = !man->isEffectivelyDead() && UATourniquet_look(man, &look);
	if (!worn && !s_seen.count(man->getID()))
		return;
	const Int bone = model->Class_ID() == RenderObjClass::CLASSID_HLOD ? model->Get_Bone_Index("thigh.R") : 0;
	if (bone <= 0)
		return;
	RenderObjClass *strap = wornOn(model, bone);
	if (!worn)
	{
		if (strap)
		{
			model->Remove_Sub_Object(strap);
			strap->Release_Ref();
		}
		s_seen.erase(man->getID());
		return;
	}
	if (!strap)
	{
		strap = W3DDisplay::m_assetManager->Create_Render_Obj(MODEL, size, 0);
		if (!strap)
			return;
		strap->Set_Collision_Type(0);
		model->Add_Sub_Object_To_Bone(strap, bone);
		s_seen.insert(man->getID());
	}
	const Real wide = LOOSE + (1.0f - LOOSE) * look.tight * look.tight * (3.0f - 2.0f * look.tight);
	Matrix3D ring(TRUE), stick(TRUE);
	const Real there = max(0.05f, min(1.0f, 5.0f * look.tight));		// it does not jump into the picture: it unfolds under his hands, and folds up at the end
	ring.Scale(wide, wide, there);
	stick.Translate((wide - 1.0f) * 1.2f * size, 0.0f, 0.0f);
	stick.Rotate_X(-2.0f * PI * look.turn);
	stick.Scale(there, there, there);
	hold(strap, STRAP, ring);
	hold(strap, STICK, stick);
	strap->Release_Ref();
}
