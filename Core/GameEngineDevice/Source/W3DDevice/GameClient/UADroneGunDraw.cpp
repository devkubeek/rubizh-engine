// UA build: the gun against drones of a soldier, see UADroneGunDraw.h. The models come from tools/dronegun/export.py, one for the men of all armies.

#include <set>

#include "Common/GameType.h"
#include "GameLogic/Object.h"
#include "GameLogic/UADroneShot.h"
#include "W3DDevice/GameClient/UADroneGunDraw.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "WW3D2/hlod.h"
#include "WW3D2/htree.h"

namespace
{
	struct Place { const char *model, *bone; Int gun; Bool inHands; };
	const Place PLACES[] =
	{
		{ "UADroneGunB", "spine.003", UADRONESHOT_GUN, FALSE }, { "UADroneGun", "hand.R", UADRONESHOT_GUN, TRUE },
		{ "UAJamGunB", "spine.003", UADRONESHOT_JAMGUN, FALSE }, { "UAJamGun", "hand.R", UADRONESHOT_JAMGUN, TRUE },
	};
	std::set<ObjectID> s_seen;								///< who has it on his model

	RenderObjClass *wornOn( RenderObjClass *model, Int bone, const char *name )
	{
		for (Int i = 0; i < model->Get_Num_Sub_Objects_On_Bone(bone); ++i)
			if (RenderObjClass *part = model->Get_Sub_Object_On_Bone(i, bone))
			{
				if (part->Get_Name() && stricmp(part->Get_Name(), name) == 0)
					return part;
				part->Release_Ref();
			}
		return nullptr;
	}

	/// his own rifle is a part of his body and hangs on the bone GUN alone: with the bone shrunk to a point it is gone, in his fist
	void hideRifle( RenderObjClass *model, Bool hide )
	{
		const Int bone = model->Get_Bone_Index("GUN");
		if (bone <= 0 || hide == (Bool)model->Is_Bone_Captured(bone))
			return;
		if (!hide)
		{
			model->Release_Bone(bone);
			return;
		}
		model->Capture_Bone(bone);
		model->Control_Bone(bone, Matrix3D(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f));
	}
}

void UADroneGunDraw_show( const Object *man, RenderObjClass *model, Real size )
{
	if (!man || !model || model->Class_ID() != RenderObjClass::CLASSID_HLOD)
		return;
	const Int carries = man->isEffectivelyDead() ? 0 : UADroneShot_gun(man->getID());
	const Bool has = carries != 0;
	if (!has && (s_seen.empty() || !s_seen.count(man->getID())))
		return;
	const Bool inHands = has && UADroneShot_aims(man->getID());
	hideRifle(model, inHands);
	for (Int i = 0; i < (Int)ARRAY_SIZE(PLACES); ++i)
	{
		const Int bone = model->Get_Bone_Index(PLACES[i].bone);
		if (bone <= 0)
			continue;
		RenderObjClass *gun = wornOn(model, bone, PLACES[i].model);
		const Bool here = carries == PLACES[i].gun && inHands == PLACES[i].inHands;
		if (gun && !here)
			model->Remove_Sub_Object(gun);
		else if (!gun && here)
		{
			gun = W3DDisplay::m_assetManager->Create_Render_Obj(PLACES[i].model, size, 0);
			if (gun)
			{
				gun->Set_Collision_Type(0);
				model->Add_Sub_Object_To_Bone(gun, bone);
			}
		}
		if (gun)
			gun->Release_Ref();
	}
	if (has)
		s_seen.insert(man->getID());
	else
		s_seen.erase(man->getID());
}
