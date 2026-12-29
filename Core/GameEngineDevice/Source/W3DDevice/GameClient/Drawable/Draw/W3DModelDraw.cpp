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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: W3DModelDraw.cpp ///////////////////////////////////////////////////////////////////////
// Author: Colin Day, November 2001
// Desc:   Default w3d draw module
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////

#define DEFINE_W3DANIMMODE_NAMES
#define DEFINE_WEAPONSLOTTYPE_NAMES

#define NO_DEBUG_CRC

#include <windows.h>

#include "Common/UASpike.h"
#include "Common/crc.h"
#include "Common/CRCDebug.h"
#include "Common/GameState.h"
#include "Common/FramePacer.h"
#include "Common/GlobalData.h"
#include "Common/PerfTimer.h"
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/GameLOD.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameClient/Shadow.h"
#include "GameLogic/UAMenSize.h"
#include "GameLogic/UABlast.h"
#include "GameClient/UAWeather.h"
#include "GameLogic/UACover.h"
#if __has_include("GameLogic/UADig.h")
#include "GameLogic/UADig.h"		// trenches the infantry digs
#include "GameLogic/UABoard.h"
#include "GameLogic/UADoorway.h"
#define UA_HAS_DIG
#endif
#include "GameLogic/GameLogic.h"		// for real-time frame
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"		// UA build: volley launcher
#include "GameLogic/WeaponSet.h"
#include "GameLogic/FPUControl.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "GameClient/UASkin.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "W3DDevice/GameClient/UAAfterimage.h"
#include "W3DDevice/GameClient/UALimbs.h"
#include "W3DDevice/GameClient/UADigDraw.h"
#include "W3DDevice/GameClient/UARotors.h"
#include "W3DDevice/GameClient/UADroneGunDraw.h"
#include "W3DDevice/GameClient/UATourniquetDraw.h"
#include "W3DDevice/GameClient/UABaseLife.h"
#include "W3DDevice/GameClient/UASway.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DDynamicLight.h"
#include "W3DDevice/GameClient/W3DShadow.h"
#include "W3DDevice/GameClient/W3DTerrainTracks.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include <algorithm>
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/hanim.h"
#include "WW3D2/hlod.h"
#include "WW3D2/rendobj.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "Common/BitFlagsIO.h"


//-------------------------------------------------------------------------------------------------
static inline Bool isValidTimeToCalcLogicStuff()
{
	return (TheGameLogic && TheGameLogic->isInGameLogicUpdate()) ||
		(TheGameState && TheGameState->isInLoadGame());
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

#if defined(DEBUG_CRC) && defined(RTS_DEBUG)
#include <cstdarg>
#include <map>
class LogClass
{
public:
	LogClass(const char *fname);
	~LogClass();
	void log(const char *fmt, ...);
	void dumpMatrix3D(const Matrix3D *m, AsciiString name, AsciiString fname, Int line);
	void dumpReal(Real r, AsciiString name, AsciiString fname, Int line);

protected:
	FILE *m_fp;
};

LogClass::LogClass(const char *fname)
{
	char buffer[ _MAX_PATH ];
	GetModuleFileName( nullptr, buffer, sizeof( buffer ) );
	if (char *pEnd = getLastPathSeparator(buffer))
	{
		*pEnd = 0;
	}
	// TheSuperHackers @fix Caball009 03/06/2025 Don't use AsciiString here anymore because its memory allocator may not have been initialized yet.
	const std::string fullPath = std::string(buffer) + "\\" + fname;
	m_fp = fopen(fullPath.c_str(), "wt");
}

LogClass::~LogClass()
{
	if (m_fp)
	{
		fclose(m_fp);
	}
}

void LogClass::log(const char *fmt, ...)
{
	DEBUG_ASSERTCRASH(isValidTimeToCalcLogicStuff(), ("Calc'ing logic bone pos in client!!!"));
	if (!m_fp /*|| !isValidTimeToCalcLogicStuff()*/)
		return;
	static char buf[1024];
	static Int lastFrame = 0;
	static Int lastIndex = 0;
	if (lastFrame != TheGameLogic->getFrame())
	{
		lastFrame = TheGameLogic->getFrame();
		lastIndex = 0;
	}

	va_list va;
	va_start( va, fmt );
	vsnprintf(buf, 1024, fmt, va );
	va_end( va );

	char *tmp = buf;
	while (tmp && *tmp)
	{
		if (*tmp == '\r' || *tmp == '\n')
		{
			*tmp = ' ';
		}
		++tmp;
	}

	fprintf(m_fp, "%d:%d %s\n", lastFrame, lastIndex++, buf);
	fflush(m_fp);
}

void LogClass::dumpMatrix3D(const Matrix3D *m, AsciiString name, AsciiString fname, Int line)
{
	fname.toLower();
	fname = getFileName(fname.str());
	const Real *matrix = (const Real *)m;
	log("dumpMatrix3D() %s:%d %s",
		fname.str(), line, name.str());
	for (Int i=0; i<3; ++i)
		log("      0x%08X 0x%08X 0x%08X 0x%08X",
			AS_INT(matrix[(i<<2)+0]), AS_INT(matrix[(i<<2)+1]), AS_INT(matrix[(i<<2)+2]), AS_INT(matrix[(i<<2)+3]));
}

void LogClass::dumpReal(Real r, AsciiString name, AsciiString fname, Int line)
{
	if (!m_fp || !isValidTimeToCalcLogicStuff())
		return;
	fname.toLower();
	fname = getFileName(fname.str());
	log("dumpReal() %s:%d %s %8.8X (%f)",
		fname.str(), line, name.str(), AS_INT(r), r);
}

LogClass BonePosLog("bonePositions.txt");

#define BONEPOS_LOG(x) BonePosLog.log x
#define BONEPOS_DUMPMATRIX3D(x) BONEPOS_DUMPMATRIX3DNAMED(x, #x)
#define BONEPOS_DUMPMATRIX3DNAMED(x, y) BonePosLog.dumpMatrix3D(x, y, __FILE__, __LINE__)
#define BONEPOS_DUMPREAL(x) BONEPOS_DUMPREALNAMED(x, #x)
#define BONEPOS_DUMPREALNAMED(x, y) BonePosLog.dumpReal(x, y, __FILE__, __LINE__)

#else // DEBUG_CRC

#define BONEPOS_LOG(x)
#define BONEPOS_DUMPMATRIX3D(x)
#define BONEPOS_DUMPMATRIX3DNAMED(x, y)
#define BONEPOS_DUMPREAL(x)
#define BONEPOS_DUMPREALNAMED(x, y)

#endif // DEBUG_CRC

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

#if defined(RTS_DEBUG) || defined(DEBUG_CRASHING)
extern AsciiString TheThingTemplateBeingParsedName;
#endif

#if defined(RTS_DEBUG)
extern Real TheSkateDistOverride;
#endif

// flags that aren't read directly from INI, but set in response to various other situations
enum INIReadFlagsType CPP_11(: Int)
{
	ANIMS_COPIED_FROM_DEFAULT_STATE = 0,
	GOT_NONIDLE_ANIMS,
	GOT_IDLE_ANIMS,
};

enum ACBits CPP_11(: Int)
{
	RANDOMIZE_START_FRAME = 0,
	START_FRAME_FIRST,
	START_FRAME_LAST,
	ADJUST_HEIGHT_BY_CONSTRUCTION_PERCENT,
	PRISTINE_BONE_POS_IN_FINAL_FRAME,
	MAINTAIN_FRAME_ACROSS_STATES,
	RESTART_ANIM_WHEN_COMPLETE,
	MAINTAIN_FRAME_ACROSS_STATES2,
	MAINTAIN_FRAME_ACROSS_STATES3,
	MAINTAIN_FRAME_ACROSS_STATES4,

	AC_BITS_COUNT
};

static const char *const ACBitsNames[] =
{
	"RANDOMSTART",
	"START_FRAME_FIRST",
	"START_FRAME_LAST",
	"ADJUST_HEIGHT_BY_CONSTRUCTION_PERCENT",
	"PRISTINE_BONE_POS_IN_FINAL_FRAME",
	"MAINTAIN_FRAME_ACROSS_STATES",
	"RESTART_ANIM_WHEN_COMPLETE",
	"MAINTAIN_FRAME_ACROSS_STATES2",
	"MAINTAIN_FRAME_ACROSS_STATES3",
	"MAINTAIN_FRAME_ACROSS_STATES4",

	nullptr
};
static_assert(ARRAY_SIZE(ACBitsNames) == AC_BITS_COUNT + 1, "Incorrect array size");

static const Int ALL_MAINTAIN_FRAME_FLAGS =
	(1<<MAINTAIN_FRAME_ACROSS_STATES) |
	(1<<MAINTAIN_FRAME_ACROSS_STATES2) |
	(1<<MAINTAIN_FRAME_ACROSS_STATES3) |
	(1<<MAINTAIN_FRAME_ACROSS_STATES4);

inline Bool isAnyMaintainFrameFlagSet(Int flags)
{
	return (flags & ALL_MAINTAIN_FRAME_FLAGS) != 0;
}

inline Bool isCommonMaintainFrameFlagSet(Int a, Int b)
{
	a &= ALL_MAINTAIN_FRAME_FLAGS;
	b &= ALL_MAINTAIN_FRAME_FLAGS;
	return (a & b) != 0;
}


/** @todo: Move this to some kind of INI file*/
//
// Note: these values are saved in save files, so you MUST NOT REMOVE OR CHANGE
// existing values!
//
static const char *TerrainDecalTextureName[]=
{
#ifdef ALLOW_DEMORALIZE
	"DM_RING",//demoralized
#else
	"TERRAIN_DECAL_DEMORALIZED_OBSOLETE",
#endif
	"EXHorde",//enthusiastic
	"EXHorde_UP", //enthusiastic with nationalism
	"EXHordeB",//enthusiastic vehicle
	"EXHordeB_UP", //enthusiastic vehicle with nationalism
	"EXJunkCrate",//Marks a crate as special
#if RTS_GENERALS && RETAIL_COMPATIBLE_XFER_SAVE
	"", //dummy entry for TERRAIN_DECAL_NONE
	"EXHordeC_UP", //enthusiastic with fanaticism
	"EXChemSuit", //Marks a unit as having chemical suit on
#else
	"EXHordeC_UP", //enthusiastic with fanaticism
	"EXChemSuit", //Marks a unit as having chemical suit on
	"", //dummy entry for TERRAIN_DECAL_NONE
#endif
	"" //dummy entry for TERRAIN_DECAL_SHADOW_TEXTURE
};
static_assert(ARRAY_SIZE(TerrainDecalTextureName) == TERRAIN_DECAL_MAX, "Incorrect array size");

const UnsignedInt NO_NEXT_DURATION = 0xffffffff;

//-------------------------------------------------------------------------------------------------
W3DAnimationInfo::W3DAnimationInfo(const AsciiString& name, Bool isIdle, Real distanceCovered) :
#ifdef RETAIN_ANIM_HANDLES
	m_handle(nullptr),
	m_naturalDurationInMsec(0),
#else
	m_naturalDurationInMsec(-1),
#endif
	m_name(name),
	m_isIdleAnim(isIdle),
	m_distanceCovered(distanceCovered)
{
}

//-------------------------------------------------------------------------------------------------
W3DAnimationInfo::W3DAnimationInfo( const W3DAnimationInfo &r ) :
	m_name(r.m_name),
#ifdef RETAIN_ANIM_HANDLES
	m_handle(r.m_handle),
#endif
	m_distanceCovered(r.m_distanceCovered),
	m_isIdleAnim(r.m_isIdleAnim),
	m_naturalDurationInMsec(r.m_naturalDurationInMsec)
{
#ifdef RETAIN_ANIM_HANDLES
	if (m_handle)
		m_handle->Add_Ref();
#endif
}

//-------------------------------------------------------------------------------------------------
W3DAnimationInfo& W3DAnimationInfo::operator=(const W3DAnimationInfo &r)
{
	m_name = r.m_name;
	m_distanceCovered = r.m_distanceCovered;
	m_naturalDurationInMsec = r.m_naturalDurationInMsec;
	m_isIdleAnim = r.m_isIdleAnim;

#ifdef RETAIN_ANIM_HANDLES
	REF_PTR_RELEASE(m_handle);
	m_handle = r.m_handle;
	if (m_handle)
		m_handle->Add_Ref();
#endif

	return (*this);
}


//-------------------------------------------------------------------------------------------------
// note that this now returns an ADDREFED handle, which must be released by the caller!
HAnimClass* W3DAnimationInfo::getAnimHandle() const
{
#ifdef RETAIN_ANIM_HANDLES
	if (m_handle == nullptr)
	{
		// Get_HAnim addrefs it, so we'll have to release it in our dtor.
		m_handle = W3DDisplay::m_assetManager->Get_HAnim(m_name.str());
		DEBUG_ASSERTCRASH(m_handle, ("*** ASSET ERROR: animation %s not found",m_name.str()));
		if (m_handle)
		{
			m_naturalDurationInMsec = m_handle->Get_Num_Frames() * 1000.0f / m_handle->Get_Frame_Rate();
		}
	}
	// since we have it locally, must addref.
	if (m_handle)
		m_handle->Add_Ref();
	return m_handle;
#else
	HAnimClass* handle = W3DDisplay::m_assetManager->Get_HAnim(m_name.str());
	DEBUG_ASSERTCRASH(handle, ("*** ASSET ERROR: animation %s not found",m_name.str()));
	if (handle != nullptr && m_naturalDurationInMsec < 0)
	{
		m_naturalDurationInMsec = handle->Get_Num_Frames() * 1000.0f / handle->Get_Frame_Rate();
	}
	// since Get_HAnim() returns an addrefed handle, we must NOT addref here.
	//if (handle)
	//	handle->Add_Ref();
	return handle;
#endif
}

//-------------------------------------------------------------------------------------------------
W3DAnimationInfo::~W3DAnimationInfo()
{
#ifdef RETAIN_ANIM_HANDLES
	REF_PTR_RELEASE(m_handle);
	m_handle = nullptr;
#endif
}

//-------------------------------------------------------------------------------------------------
void ModelConditionInfo::preloadAssets( TimeOfDay timeOfDay, Real scale )
{
	// load this asset
	if( m_modelName.isEmpty() == FALSE )
	{
		TheDisplay->preloadModelAssets( m_modelName );
	}

	// this can be called from the client, which is problematic
//	validateStuff(nullptr, getDrawable()->getScale());
	//validateCachedBones(nullptr, scale);
	//validateTurretInfo();
	//validateWeaponBarrelInfo();
}

//-------------------------------------------------------------------------------------------------
void ModelConditionInfo::addPublicBone(const AsciiString& boneName) const
{
	if (boneName.isEmpty() || boneName.isNone())
		return;

	AsciiString tmp = boneName;
	tmp.toLower();
	if (std::find(m_publicBones.begin(), m_publicBones.end(), tmp) == m_publicBones.end())
	{
		m_publicBones.push_back(tmp);
	}
}

//-------------------------------------------------------------------------------------------------
Bool ModelConditionInfo::matchesMode(Bool night, Bool snowy) const
{
	for (std::vector<ModelConditionFlags>::const_iterator it = m_conditionsYesVec.begin();
				it != m_conditionsYesVec.end();
				++it)
	{
		if (it->test(MODELCONDITION_NIGHT) == (night) &&
				it->test(MODELCONDITION_SNOW) == (snowy))
		{
			return true;
		}
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
inline Bool testFlagBit(Int flags, Int bit)
{
	return (flags & (1<<bit)) != 0;
}

//-------------------------------------------------------------------------------------------------
static Bool findSingleBone(RenderObjClass* robj, const AsciiString& boneName, Matrix3D& mtx, Int& boneIndex)
{
	if (boneName.isNone() || boneName.isEmpty())
		return false;

	boneIndex = robj->Get_Bone_Index(boneName.str());
	if (boneIndex != 0)
	{
		mtx = robj->Get_Bone_Transform(boneIndex);
		return true;
	}
	else
	{
		return false;
	}
}

//-------------------------------------------------------------------------------------------------
static Bool findSingleSubObj(RenderObjClass* robj, const AsciiString& boneName, Matrix3D& mtx, Int& boneIndex)
{
	if (boneName.isNone() || boneName.isEmpty())
		return false;

	RenderObjClass* childObject = robj->Get_Sub_Object_By_Name(boneName.str());
	if (childObject)
	{
		mtx = childObject->Get_Transform();

		// you'd think this would work, but, it does not. do it the hard way.
		// boneIndex = childObject->Get_Sub_Object_Bone_Index(childObject);

		for (Int subObj = 0; subObj < robj->Get_Num_Sub_Objects(); subObj++)
		{
			RenderObjClass* test = robj->Get_Sub_Object(subObj);
			if (test == childObject)
			{
				boneIndex = robj->Get_Sub_Object_Bone_Index(0, subObj);
#if defined(RTS_DEBUG)
				test->Release_Ref();
				test = robj->Get_Sub_Object_On_Bone(0, boneIndex);
				DEBUG_ASSERTCRASH(test != nullptr && test == childObject, ("*** ASSET ERROR: Hmm, bone problem"));
#endif
			}
			if (test) test->Release_Ref();
		}

		childObject->Release_Ref();

		return true;
	}
	else
	{
		return false;
	}
}

//-------------------------------------------------------------------------------------------------
static Bool doSingleBoneName(RenderObjClass* robj, const AsciiString& boneName, PristineBoneInfoMap& map)
{
	Bool foundAsBone = false;
	Bool foundAsSubObj = false;

	PristineBoneInfo info;
	AsciiString tmp;

	AsciiString boneNameTmp = boneName;
	boneNameTmp.toLower();	// convert to all-lowercase to avoid case sens issues later

	setFPMode();

	if (findSingleBone(robj, boneNameTmp, info.mtx, info.boneIndex))
	{
//DEBUG_LOG(("added bone %s",boneNameTmp.str()));
		BONEPOS_LOG(("Caching bone %s (index %d)", boneNameTmp.str(), info.boneIndex));
		BONEPOS_DUMPMATRIX3D(&(info.mtx));

		map[NAMEKEY(boneNameTmp)] = info;
		foundAsBone = true;
	}

	for (Int i = 1; i <= 99; ++i)
	{
		tmp.format("%s%02d", boneNameTmp.str(), i);
		if (findSingleBone(robj, tmp, info.mtx, info.boneIndex))
		{
//DEBUG_LOG(("added bone %s",tmp.str()));
			BONEPOS_LOG(("Caching bone %s (index %d)", tmp.str(), info.boneIndex));
			BONEPOS_DUMPMATRIX3D(&(info.mtx));
			map[NAMEKEY(tmp)] = info;
			foundAsBone = true;
		}
		else
		{
			break;
		}
	}

	if (!foundAsBone)
	{
		if (findSingleSubObj(robj, boneNameTmp, info.mtx, info.boneIndex))
		{
//DEBUG_LOG(("added subobj %s",boneNameTmp.str()));
			BONEPOS_LOG(("Caching bone from subobject %s (index %d)", boneNameTmp.str(), info.boneIndex));
			BONEPOS_DUMPMATRIX3D(&(info.mtx));
			map[NAMEKEY(boneNameTmp)] = info;
			foundAsSubObj = true;
		}

		for (Int i = 1; i <= 99; ++i)
		{
			tmp.format("%s%02d", boneNameTmp.str(), i);
			if (findSingleSubObj(robj, tmp, info.mtx, info.boneIndex))
			{
//DEBUG_LOG(("added subobj %s",tmp.str()));
				BONEPOS_LOG(("Caching bone from subobject %s (index %d)", tmp.str(), info.boneIndex));
				BONEPOS_DUMPMATRIX3D(&(info.mtx));
				map[NAMEKEY(tmp)] = info;
				foundAsSubObj = true;
			}
			else
			{
				break;
			}
		}
	}

	return foundAsBone || foundAsSubObj;
}

//-------------------------------------------------------------------------------------------------
void ModelConditionInfo::validateStuff(RenderObjClass* robj, Real scale, const std::vector<AsciiString>& extraPublicBones) const
{
// srj sez: hm, this doesn't make sense; I think we really do need to validate transition states.
//	if (m_transition != NO_TRANSITION)
//		return;

	loadAnimations();
	if (!(m_validStuff & PUBLIC_BONES_VALID) && isValidTimeToCalcLogicStuff())
	{
		for (std::vector<AsciiString>::const_iterator bone_it = extraPublicBones.begin(); bone_it != extraPublicBones.end(); ++bone_it)
		{
			addPublicBone(*bone_it);
		}
		m_validStuff |= PUBLIC_BONES_VALID;
	}
	validateCachedBones(robj, scale);
	validateTurretInfo();
	validateWeaponBarrelInfo();
}

//-------------------------------------------------------------------------------------------------
void ModelConditionInfo::validateCachedBones(RenderObjClass* robj, Real scale) const
{
	//DEBUG_ASSERTCRASH(isValidTimeToCalcLogicStuff(), ("calling validateCachedBones() from in GameClient!"));
	if (m_validStuff & PRISTINE_BONES_VALID)
		return;

	if (!isValidTimeToCalcLogicStuff())
	{
		m_pristineBones.clear();
		m_validStuff &= ~PRISTINE_BONES_VALID;
		return;
	}

	setFPMode();

	BONEPOS_LOG(("Validating bones for %s: %s", m_modelName.str(), getDescription().str()));
	//BONEPOS_LOG(("Passing in valid render obj: %d", (robj != 0)));
	BONEPOS_DUMPREAL(scale);

	m_pristineBones.clear();

	// go ahead and set this here, in case we return early.
	m_validStuff |= PRISTINE_BONES_VALID;

	Bool tossRobj = false;
	if (robj == nullptr)
	{
		if (m_modelName.isEmpty())
		{
			//BONEPOS_LOG(("Bailing: model name is empty"));
			return;
		}

		robj = W3DDisplay::m_assetManager->Create_Render_Obj(m_modelName.str(), scale, 0);
		DEBUG_ASSERTCRASH(robj, ("*** ASSET ERROR: Model %s not found!",m_modelName.str()));
		if (!robj)
		{
			//BONEPOS_LOG(("Bailing: could not load render object"));
			return;
		}
		tossRobj = true;
	}

	Matrix3D			originalTransform = robj->Get_Transform();	// save the transform
	HLodClass*		hlod = nullptr;
	HAnimClass*		curAnim = nullptr;
	int						numFrames = 0;
	float					frame = 0.0f;
	int						mode = 0;
	float					mult = 1.0f;

	if (robj->Class_ID() == RenderObjClass::CLASSID_HLOD)
	{
		hlod = (HLodClass*)robj;
		curAnim = hlod->Peek_Animation_And_Info(frame, numFrames, mode, mult);
	}

	// if we have any animations in this state, always choose the first, since the animations
	// vary on a per-client basis.
	HAnimClass* animToUse;
	if (!m_animations.empty())
	{
		animToUse = m_animations.front().getAnimHandle();	// return an AddRef'ed handle
	}
	else
	{
		animToUse = curAnim;	// Peek_Animation_And_Info does not addref, so we must do so here
		if (animToUse)
			animToUse->Add_Ref();
	}
	if (animToUse != nullptr)
	{
		// make sure we're in frame zero.
		Int whichFrame = testFlagBit(m_flags, PRISTINE_BONE_POS_IN_FINAL_FRAME) ? animToUse->Get_Num_Frames()-1 : 0;
		robj->Set_Animation(animToUse, whichFrame, RenderObjClass::ANIM_MODE_MANUAL);
		// must balance the addref, above
		REF_PTR_RELEASE(animToUse);
		animToUse = nullptr;
	}

	// UA build: these places are for the rules of the match, so they are those of the model as it is made, whoever asks first (UAMenSize.h)
	HTreeClass *uaTree = const_cast<HTreeClass *>(robj->Get_HTree());
	const Real uaSize = uaTree ? uaTree->UA_Get_Size() : 1.0f;
	if (uaTree)
		uaTree->UA_Set_Size(1.0f);

	Matrix3D tmp(true);
	tmp.Scale(scale);
	robj->Set_Transform(tmp);					// set to identity transform

	if (TheGlobalData)
	{
		for (std::vector<AsciiString>::const_iterator it = TheGlobalData->m_standardPublicBones.begin(); it != TheGlobalData->m_standardPublicBones.end(); ++it)
		{
			if (!doSingleBoneName(robj, *it, m_pristineBones))
			{
				// don't crash here, since these are catch-all global bones and won't be present in most models.
				//DEBUG_CRASH(("public bone %s (and variations thereof) not found in model %s!",it->str(),m_modelName.str()));
			}
			//else
			//{
			//	DEBUG_LOG(("global bone %s (or variations thereof) found in model %s",it->str(),m_modelName.str()));
			//}
		}
	}
	doSingleBoneName(robj, "UADOOR", m_pristineBones);		// UA build: rear opening of a carrier, see UADoorway.h
	for (std::vector<AsciiString>::const_iterator it = m_publicBones.begin(); it != m_publicBones.end(); ++it)
	{
		if (!doSingleBoneName(robj, *it, m_pristineBones))
		{
			// DO crash here, since we specifically requested this bone for this model
			DEBUG_CRASH(("*** ASSET ERROR: public bone '%s' (and variations thereof) not found in model %s!",it->str(),m_modelName.str()));
		}
		//else
		//{
		//	DEBUG_LOG(("extra bone %s (or variations thereof) found in model %s",it->str(),m_modelName.str()));
		//}
	}

	if (uaTree)
		uaTree->UA_Set_Size(uaSize);
	robj->Set_Transform(originalTransform);			// restore previous transform
	if (curAnim != nullptr)
	{
		robj->Set_Animation(curAnim, frame, mode);
		hlod->Set_Animation_Frame_Rate_Multiplier(mult);
	}

	if (tossRobj)
	{
		REF_PTR_RELEASE(robj);
	}
}

//-------------------------------------------------------------------------------------------------
void ModelConditionInfo::validateWeaponBarrelInfo() const
{
	//DEBUG_ASSERTCRASH(isValidTimeToCalcLogicStuff(), ("calling validateWeaponBarrelInfo() from in GameClient!"));
	if (m_validStuff & BARRELS_VALID)
		return;

	if (!isValidTimeToCalcLogicStuff())
	{
		return;
	}

	setFPMode();

	for (int wslot = 0; wslot < WEAPONSLOT_COUNT; ++wslot)
	{
		m_weaponBarrelInfoVec[wslot].clear();
		m_hasRecoilBonesOrMuzzleFlashes[wslot] = false;

		const AsciiString& fxBoneName = m_weaponFireFXBoneName[wslot];
		const AsciiString& recoilBoneName = m_weaponRecoilBoneName[wslot];
		const AsciiString& mfName = m_weaponMuzzleFlashName[wslot];
		const AsciiString& plbName = m_weaponProjectileLaunchBoneName[wslot];

// a useful tool for finding missing INI entries in the weapon-bone block
// since this class has no idea which object it refers to, it must assume that the projectilelaunchbonename
// is required if the fxBoneName is specified
// this is not always true, since some weapons have no launched projectiles, hence the caveat in the assert message
//#if defined(RTS_DEBUG)
//    if (
//          ( m_modelName.startsWith("UV") || m_modelName.startsWith("NV") || m_modelName.startsWith("AV") ||
//            m_modelName.startsWith("uv") || m_modelName.startsWith("nv") || m_modelName.startsWith("av")
//          )
//
//          && fxBoneName.isNotEmpty()
//
//      )
//    DEBUG_ASSERTCRASH( plbName.isNotEmpty(), ("You appear to have a missing projectilelaunchbonename. \n Promptly ignore this assert if this model is used by a non-projectile-weapon-bearing unit\nModel name = %s.", m_modelName.str()) );
//#endif

		if (fxBoneName.isNotEmpty() || recoilBoneName.isNotEmpty() || mfName.isNotEmpty() || plbName.isNotEmpty())
		{
			Int prevFxBone = 0;
			char buffer[256];
			for (Int i = 1; i <= 99; ++i)
			{
				WeaponBarrelInfo info;
				info.m_projectileOffsetMtx.Make_Identity();

				if (!recoilBoneName.isEmpty())
				{
					snprintf(buffer, ARRAY_SIZE(buffer), "%s%02d", recoilBoneName.str(), i);
					findPristineBone(NAMEKEY(buffer), &info.m_recoilBone);
				}
				if (!mfName.isEmpty())
				{
					snprintf(buffer, ARRAY_SIZE(buffer), "%s%02d", mfName.str(), i);
					findPristineBone(NAMEKEY(buffer), &info.m_muzzleFlashBone);
#if defined(RTS_DEBUG) || defined(DEBUG_CRASHING)
					if (info.m_muzzleFlashBone)
						info.m_muzzleFlashBoneName = buffer;
#endif
				}
				if (!fxBoneName.isEmpty())
				{
					snprintf(buffer, ARRAY_SIZE(buffer), "%s%02d", fxBoneName.str(), i);
					findPristineBone(NAMEKEY(buffer), &info.m_fxBone);
					// special case: if we have multiple muzzleflashes, but only one fxbone, use that fxbone for everything.
					if (info.m_fxBone == 0 && info.m_muzzleFlashBone != 0)
						info.m_fxBone = prevFxBone;
				}

				Int plbBoneIndex = 0;
				if (!plbName.isEmpty())
				{
					snprintf(buffer, ARRAY_SIZE(buffer), "%s%02d", plbName.str(), i);
					const Matrix3D* mtx = findPristineBone(NAMEKEY(buffer), &plbBoneIndex);
					if (mtx != nullptr)
						info.m_projectileOffsetMtx = *mtx;
				}

				if (info.m_fxBone == 0 && info.m_recoilBone == 0 && info.m_muzzleFlashBone == 0 && plbBoneIndex == 0)
					break;

				CRCDEBUG_LOG(("validateWeaponBarrelInfo() - model name %s wslot %d", m_modelName.str(), wslot));
				DUMPMATRIX3D(&(info.m_projectileOffsetMtx));
				BONEPOS_LOG(("validateWeaponBarrelInfo() - model name %s wslot %d", m_modelName.str(), wslot));
				BONEPOS_DUMPMATRIX3D(&(info.m_projectileOffsetMtx));
				m_weaponBarrelInfoVec[wslot].push_back(info);

				if (info.m_recoilBone != 0 || info.m_muzzleFlashBone != 0)
					m_hasRecoilBonesOrMuzzleFlashes[wslot] = true;

				prevFxBone = info.m_fxBone;
			}

			if (m_weaponBarrelInfoVec[wslot].empty())
			{
				// try the unadorned names
				WeaponBarrelInfo info;
				if (!recoilBoneName.isEmpty())
					findPristineBone(NAMEKEY(recoilBoneName), &info.m_recoilBone);

				if (!mfName.isEmpty())
					findPristineBone(NAMEKEY(mfName), &info.m_muzzleFlashBone);

#if defined(RTS_DEBUG) || defined(DEBUG_CRASHING)
				if (info.m_muzzleFlashBone)
					info.m_muzzleFlashBoneName = mfName;
#endif

				const Matrix3D* plbMtx = plbName.isEmpty() ? nullptr : findPristineBone(NAMEKEY(plbName), nullptr);
				if (plbMtx != nullptr)
					info.m_projectileOffsetMtx = *plbMtx;
				else
					info.m_projectileOffsetMtx.Make_Identity();

				if (!fxBoneName.isEmpty())
					findPristineBone(NAMEKEY(fxBoneName), &info.m_fxBone);

				if (info.m_fxBone != 0 || info.m_recoilBone != 0 || info.m_muzzleFlashBone != 0 || plbMtx != nullptr)
				{
					CRCDEBUG_LOG(("validateWeaponBarrelInfo() - model name %s (unadorned) wslot %d", m_modelName.str(), wslot));
					DUMPMATRIX3D(&(info.m_projectileOffsetMtx));
					BONEPOS_LOG(("validateWeaponBarrelInfo() - model name %s (unadorned) wslot %d", m_modelName.str(), wslot));
					BONEPOS_DUMPMATRIX3D(&(info.m_projectileOffsetMtx));
					m_weaponBarrelInfoVec[wslot].push_back(info);
					if (info.m_recoilBone != 0 || info.m_muzzleFlashBone != 0)
						m_hasRecoilBonesOrMuzzleFlashes[wslot] = true;
				}
				else
				{
					CRCDEBUG_LOG(("validateWeaponBarrelInfo() - model name %s (unadorned) found nothing", m_modelName.str()));
					BONEPOS_LOG(("validateWeaponBarrelInfo() - model name %s (unadorned) found nothing", m_modelName.str()));
				}
			}

			DEBUG_ASSERTCRASH(!(m_modelName.isNotEmpty() && m_weaponBarrelInfoVec[wslot].empty()), ("*** ASSET ERROR: No fx bone named '%s' found in model %s!",fxBoneName.str(),m_modelName.str()));
		}
	}
	m_validStuff |= BARRELS_VALID;
}

//-------------------------------------------------------------------------------------------------
void ModelConditionInfo::validateTurretInfo() const
{
	//DEBUG_ASSERTCRASH(isValidTimeToCalcLogicStuff(), ("calling validateTurretInfo() from in GameClient!"));
	if (m_validStuff & TURRETS_VALID)
		return;

	setFPMode();

	for (int tslot = 0; tslot < MAX_TURRETS; ++tslot)
	{
		TurretInfo& tur = m_turrets[tslot];
		if (!isValidTimeToCalcLogicStuff() || m_modelName.isEmpty())
		{
			tur.m_turretAngleBone = 0;
			tur.m_turretPitchBone = 0;
			continue;
		}

		if (tur.m_turretAngleNameKey != NAMEKEY_INVALID)
		{
			if (findPristineBone(tur.m_turretAngleNameKey, &tur.m_turretAngleBone) == nullptr)
			{
				DEBUG_CRASH(("*** ASSET ERROR: TurretBone %s not found! (%s)",KEYNAME(tur.m_turretAngleNameKey).str(),m_modelName.str()));
				tur.m_turretAngleBone = 0;
			}
		}
		else
		{
			tur.m_turretAngleBone = 0;
		}

		if (tur.m_turretPitchNameKey != NAMEKEY_INVALID)
		{
			if (findPristineBone(tur.m_turretPitchNameKey, &tur.m_turretPitchBone) == nullptr)
			{
				DEBUG_CRASH(("*** ASSET ERROR: TurretBone %s not found! (%s)",KEYNAME(tur.m_turretPitchNameKey).str(),m_modelName.str()));
				tur.m_turretPitchBone = 0;
			}
		}
		else
		{
			tur.m_turretPitchBone = 0;
		}
	}

	if (isValidTimeToCalcLogicStuff())
	{
		m_validStuff |= TURRETS_VALID;
	}
}

//-------------------------------------------------------------------------------------------------
const Matrix3D* ModelConditionInfo::findPristineBone(NameKeyType boneName, Int* boneIndex) const
{
	DEBUG_ASSERTCRASH((m_validStuff & PRISTINE_BONES_VALID), ("*** ASSET ERROR: bones are not valid"));
	if (!(m_validStuff & PRISTINE_BONES_VALID))
	{
		// set it to zero, some callers rely on this
		if (boneIndex)
			*boneIndex = 0;
		return nullptr;
	}

	if (boneName == NAMEKEY_INVALID)
	{
		// set it to zero, some callers rely on this
		if (boneIndex)
			*boneIndex = 0;
		return nullptr;
	}

	PristineBoneInfoMap::const_iterator it = m_pristineBones.find(boneName);
	if (it != m_pristineBones.end())
	{
		if (boneIndex)
			*boneIndex = it->second.boneIndex;
		return &it->second.mtx;
	}
	else
	{
		// set it to zero -- some callers rely on this!
		if (boneIndex)
			*boneIndex = 0;
		return nullptr;
	}
}

//-------------------------------------------------------------------------------------------------
Bool ModelConditionInfo::findPristineBonePos(NameKeyType boneName, Coord3D& pos) const
{
	const Matrix3D* mtx = findPristineBone(boneName, nullptr);
	if (mtx)
	{
		Vector3 v = mtx->Get_Translation();
		pos.x = v.X;
		pos.y = v.Y;
		pos.z = v.Z;
		return true;
	}
	else
	{
		pos.zero();
		return false;
	}
}

//-------------------------------------------------------------------------------------------------
void ModelConditionInfo::loadAnimations() const
{
#ifdef RETAIN_ANIM_HANDLES
	for (W3DAnimationVector::const_iterator it2 = m_animations.begin(); it2 != m_animations.end(); ++it2)
	{
		HAnimClass* h = it2->getAnimHandle();	// just force it to get loaded
		REF_PTR_RELEASE(h);
		h = nullptr;
	}
#else
	// srj sez: I think there is no real reason to preload these all anymore. things that need the anims
	// (for bones) will force an implicit load anyway, but there's no point in forcibly loading the anims
	// that don't contain interesting logical bones.
#endif
}

//-------------------------------------------------------------------------------------------------
void ModelConditionInfo::clear()
{
	int i;
#if defined(RTS_DEBUG)
	m_description.clear();
#endif
	m_conditionsYesVec.clear();
	m_modelName.clear();
	for (i = 0; i < MAX_TURRETS; ++i)
	{
		m_turrets[i].clear();
	}
	m_hideShowVec.clear();
	for (i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		m_weaponFireFXBoneName[i].clear();
		m_weaponRecoilBoneName[i].clear();
		m_weaponMuzzleFlashName[i].clear();
		m_weaponProjectileLaunchBoneName[i].clear();
		m_weaponBarrelInfoVec[i].clear();
		m_hasRecoilBonesOrMuzzleFlashes[i] = false;
	}
	m_particleSysBones.clear();
	m_animations.clear();
	m_flags = 0;
	m_transitionKey = NAMEKEY_INVALID;
	m_allowToFinishKey = NAMEKEY_INVALID;
	m_iniReadFlags = 0;
	m_mode = RenderObjClass::ANIM_MODE_ONCE;
	m_transitionSig = NO_TRANSITION;
	m_animMinSpeedFactor = 1.0f;
	m_animMaxSpeedFactor = 1.0f;
	m_pristineBones.clear();
	m_validStuff = 0;
}

//-------------------------------------------------------------------------------------------------
W3DModelDrawModuleData::W3DModelDrawModuleData() :
	m_validated(0),
	m_okToChangeModelColor(false),
  m_particlesAttachedToAnimatedBones(false),
	m_animationsRequirePower(true),
#ifdef CACHE_ATTACH_BONE
	m_attachToDrawableBoneOffsetValid(false),
#endif
	m_minLODRequired(STATIC_GAME_LOD_LOW),
	m_defaultState(-1)
{
	const Real MAX_SHIFT = 3.0f;
	const Real INITIAL_RECOIL_RATE = 2.0f;
	const Real RECOIL_DAMPING = 0.4f;
	const Real SETTLE_RATE = 0.065f;

	m_projectileBoneFeedbackEnabledSlots = 0;
	m_initialRecoil.setFixedValue(INITIAL_RECOIL_RATE);
	m_maxRecoil = MAX_SHIFT;
	m_recoilDamping = RECOIL_DAMPING;
	m_recoilSettle.setFixedValue(SETTLE_RATE);


  m_receivesDynamicLights = TRUE;

	// m_ignoreConditionStates defaults to all zero, which is what we want
}

//-------------------------------------------------------------------------------------------------
void W3DModelDrawModuleData::validateStuffForTimeAndWeather(const Drawable* draw, Bool night, Bool snowy) const
{
	if (!isValidTimeToCalcLogicStuff())
		return;

	enum
	{
		NORMAL			= 0x0001,
		NIGHT				= 0x0002,
		SNOWY				= 0x0004,
		NIGHT_SNOWY	= 0x0008
	};

	Int mode;
	if (night)
	{
		mode = (snowy) ? NIGHT_SNOWY : NIGHT;
	}
	else
	{
		mode = (snowy) ? SNOWY : NORMAL;
	}

	if (m_validated & mode)
		return;

	m_validated |= mode;
	UASpike spike("late: animations and bones of a new thing", 4.0);

	ModelConditionVector::iterator c_it = m_conditionStates.begin();
	for (; c_it != m_conditionStates.end(); ++c_it)
	{
		if (!c_it->matchesMode(false, false) && !c_it->matchesMode(night, snowy))
			continue;

		c_it->validateStuff(nullptr, draw->getScale(), m_extraPublicBones);
	}

	for (TransitionMap::iterator t_it = m_transitionMap.begin(); t_it != m_transitionMap.end(); ++t_it)
	{
		// here's the tricky part: only want to load the anims for this one if there is at least one
		// source AND at least one dest state that matches the current mode
		NameKeyType src = recoverSrcState(t_it->first);
		NameKeyType dst = recoverDstState(t_it->first);

		Bool a = false;
		Bool b = false;
		for (c_it = m_conditionStates.begin(); c_it != m_conditionStates.end(); ++c_it)
		{

			if (!a && c_it->m_transitionKey == src && c_it->matchesMode(night, snowy))
				a = true;

			if (!b && c_it->m_transitionKey == dst && c_it->matchesMode(night, snowy))
				b = true;

		}
		if (a && b)
		{
			t_it->second.loadAnimations();
			// nope -- transition states don't get public bones.
			//it->addPublicBone(m_extraPublicBones);

		// srj sez: hm, this doesn't make sense; I think we really do need to validate transition states.
			t_it->second.validateStuff(nullptr, draw->getScale(), m_extraPublicBones);
		}
	}
}

//-------------------------------------------------------------------------------------------------
W3DModelDrawModuleData::~W3DModelDrawModuleData()
{
	m_conditionStateMap.clear();
}

//-------------------------------------------------------------------------------------------------
void W3DModelDrawModuleData::preloadAssets( TimeOfDay timeOfDay, Real scale ) const
{

	for( ModelConditionVector::iterator it = m_conditionStates.begin();
			 it != m_conditionStates.end();
			 ++it )
	{

		it->preloadAssets( timeOfDay, scale );

	}

}

//-------------------------------------------------------------------------------------------------
AsciiString W3DModelDrawModuleData::getBestModelNameForWB(const ModelConditionFlags& c) const
{
	const ModelConditionInfo* info = findBestInfo(c);
	if (info)
		return info->m_modelName;
	return AsciiString::TheEmptyString;
}

#ifdef CACHE_ATTACH_BONE
//-------------------------------------------------------------------------------------------------
const Vector3* W3DModelDrawModuleData::getAttachToDrawableBoneOffset(const Drawable* draw) const
{
	if (m_attachToDrawableBone.isEmpty())
	{
		return nullptr;
	}
	else
	{
		if (!m_attachToDrawableBoneOffsetValid)
		{
		// must use pristine bone here since the result is used by logic
			Matrix3D boneMtx;
			if (draw->getPristineBonePositions(m_attachToDrawableBone.str(), 0, nullptr, &boneMtx, 1) == 1)
			{
				m_attachToDrawableBoneOffset = boneMtx.Get_Translation();
			}
			else
			{
				m_attachToDrawableBoneOffset.X = 0;
				m_attachToDrawableBoneOffset.Y = 0;
				m_attachToDrawableBoneOffset.Z = 0;
			}
			m_attachToDrawableBoneOffsetValid = true;
		}
		return &m_attachToDrawableBoneOffset;
	}
}
#endif

//-------------------------------------------------------------------------------------------------
enum ParseCondStateType CPP_11(: Int)
{
	PARSE_NORMAL,
	PARSE_DEFAULT,
	PARSE_TRANSITION,
	PARSE_ALIAS
};

//-------------------------------------------------------------------------------------------------
static void parseAsciiStringLC( INI* ini, void * /*instance*/, void *store, const void* /*userData*/ )
{
	AsciiString* asciiString = (AsciiString *)store;
	*asciiString = ini->getNextAsciiString();
	asciiString->toLower();
}

//-------------------------------------------------------------------------------------------------
void W3DModelDrawModuleData::buildFieldParse(MultiIniFieldParse& p)
{
  ModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "InitialRecoilSpeed",	INI::parseVelocityReal, nullptr, offsetof(W3DModelDrawModuleData, m_initialRecoil) },
		{ "MaxRecoilDistance",	INI::parseReal, nullptr, offsetof(W3DModelDrawModuleData, m_maxRecoil) },
		{ "RecoilDamping",	INI::parseReal, nullptr, offsetof(W3DModelDrawModuleData, m_recoilDamping) },
		{ "RecoilSettleSpeed",	INI::parseVelocityReal, nullptr, offsetof(W3DModelDrawModuleData, m_recoilSettle) },
		{ "OkToChangeModelColor",	INI::parseBool, nullptr, offsetof(W3DModelDrawModuleData, m_okToChangeModelColor) },
		{ "AnimationsRequirePower",	INI::parseBool, nullptr, offsetof(W3DModelDrawModuleData, m_animationsRequirePower) },
		{ "ParticlesAttachedToAnimatedBones",	INI::parseBool, nullptr, offsetof(W3DModelDrawModuleData, m_particlesAttachedToAnimatedBones) },
		{ "MinLODRequired",		INI::parseStaticGameLODLevel,	nullptr,	offsetof(W3DModelDrawModuleData, m_minLODRequired) },
		{ "ProjectileBoneFeedbackEnabledSlots", INI::parseBitString32, TheWeaponSlotTypeNames, offsetof(W3DModelDrawModuleData, m_projectileBoneFeedbackEnabledSlots) },
		{ "VolleyLauncher", INI::parseBool, nullptr, offsetof(W3DModelDrawModuleData, m_uaVolleyLauncher) },	// UA build
		{ "VolleyReloadPitch", INI::parseAngleReal, nullptr, offsetof(W3DModelDrawModuleData, m_uaReloadPitch) },
		{ "DefaultConditionState", W3DModelDrawModuleData::parseConditionState, (void*)PARSE_DEFAULT, 0 },
		{ "ConditionState", W3DModelDrawModuleData::parseConditionState, (void*)PARSE_NORMAL, 0 },
		{ "AliasConditionState", W3DModelDrawModuleData::parseConditionState, (void*)PARSE_ALIAS, 0 },
		{ "TransitionState", W3DModelDrawModuleData::parseConditionState, (void*)PARSE_TRANSITION, 0 },
		{ "TrackMarks", parseAsciiStringLC, nullptr, offsetof(W3DModelDrawModuleData, m_trackFile) },
		{ "ExtraPublicBone", INI::parseAsciiStringVectorAppend, nullptr, offsetof(W3DModelDrawModuleData, m_extraPublicBones) },
		{ "AttachToBoneInAnotherModule", parseAsciiStringLC, nullptr, offsetof(W3DModelDrawModuleData, m_attachToDrawableBone) },
		{ "IgnoreConditionStates", ModelConditionFlags::parseFromINI, nullptr, offsetof(W3DModelDrawModuleData, m_ignoreConditionStates) },
		{ "ReceivesDynamicLights", INI::parseBool, nullptr, offsetof(W3DModelDrawModuleData, m_receivesDynamicLights) },
		{ nullptr, nullptr, nullptr, 0 }
	};
  p.add(dataFieldParse);

}

//-------------------------------------------------------------------------------------------------
enum AnimParseType CPP_11(: Int)
{
	ANIM_NORMAL,
	ANIM_IDLE
};

//-------------------------------------------------------------------------------------------------
static void parseAnimation(INI* ini, void *instance, void * /*store*/, const void* userData)
{
	AnimParseType animType = (AnimParseType)(uintptr_t)userData;

	AsciiString animName = ini->getNextAsciiString();
	animName.toLower();

	const char* distanceCoveredToken = ini->getNextTokenOrNull();
	Real distanceCovered = distanceCoveredToken ? INI::scanReal(distanceCoveredToken) : 0;
	DEBUG_ASSERTCRASH(!(animType == ANIM_IDLE && distanceCovered != 0), ("You should not specify nonzero DistanceCovered values for Idle Anims"));

	const char* timesToRepeatToken = ini->getNextTokenOrNull();
	Int timesToRepeat = timesToRepeatToken ? INI::scanInt(timesToRepeatToken) : 1;
	if (timesToRepeat < 1) timesToRepeat = 1;

	W3DAnimationInfo animInfo(animName, (animType == ANIM_IDLE), distanceCovered);

	ModelConditionInfo* self = (ModelConditionInfo*)instance;
	if (self->m_iniReadFlags & (1<<ANIMS_COPIED_FROM_DEFAULT_STATE))
	{
		self->m_iniReadFlags &= ~((1<<ANIMS_COPIED_FROM_DEFAULT_STATE)|(1<<GOT_IDLE_ANIMS)|(1<<GOT_NONIDLE_ANIMS));
		self->m_animations.clear();
	}

	if (animInfo.isIdleAnim())
		self->m_iniReadFlags |= (1<<GOT_IDLE_ANIMS);
	else
		self->m_iniReadFlags |= (1<<GOT_NONIDLE_ANIMS);

	if (!animName.isEmpty() && !animName.isNone())
	{
		while (timesToRepeat--)
			self->m_animations.push_back(animInfo);
	}
}

//-------------------------------------------------------------------------------------------------
static void parseShowHideSubObject(INI* ini, void *instance, void *store, const void* userData)
{
	std::vector<ModelConditionInfo::HideShowSubObjInfo>* vec = (std::vector<ModelConditionInfo::HideShowSubObjInfo>*)store;
	AsciiString subObjName = ini->getNextAsciiString();
	subObjName.toLower();

	// handle "None"
	if (subObjName.isNone())
	{
		vec->clear();
		return;
	}

	while (subObjName.isNotEmpty())
	{
		Bool found = false;
		for (std::vector<ModelConditionInfo::HideShowSubObjInfo>::iterator it = vec->begin(); it != vec->end(); ++it)
		{
			if (stricmp(it->subObjName.str(), subObjName.str()) == 0)
			{
				it->hide = (userData != nullptr);
				found = true;
			}
		}

		if (!found)
		{
			ModelConditionInfo::HideShowSubObjInfo info;
			info.subObjName = subObjName;
			info.hide = (userData != nullptr);
			vec->push_back(info);
		}
		subObjName = ini->getNextAsciiString();
		subObjName.toLower();
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::showSubObject( const AsciiString& name, Bool show )
{
	if( name.isNotEmpty() )
	{
		Bool found = false;
		for( std::vector<ModelConditionInfo::HideShowSubObjInfo>::iterator it = m_subObjectVec.begin(); it != m_subObjectVec.end(); ++it )
		{
			if( stricmp( it->subObjName.str(), name.str() ) == 0 )
			{
				it->hide = !show;
				found = true;
			}
		}

		if( !found )
		{
			ModelConditionInfo::HideShowSubObjInfo info;
			info.subObjName = name;
			info.hide = !show;
			m_subObjectVec.push_back( info );
		}
	}
}



//-------------------------------------------------------------------------------------------------
static void parseWeaponBoneName(INI* ini, void *instance, void * store, const void* /*userData*/)
{
	ModelConditionInfo* self = (ModelConditionInfo*)instance;
	AsciiString* arr = (AsciiString*)store;

	WeaponSlotType wslot = (WeaponSlotType)INI::scanIndexList(ini->getNextToken(), TheWeaponSlotTypeNames);
	arr[wslot] = ini->getNextAsciiString();
	arr[wslot].toLower();
	if (arr[wslot].isNone())
		arr[wslot].clear();

	if (self)
		self->addPublicBone(arr[wslot]);
}

//-------------------------------------------------------------------------------------------------
static void parseParticleSysBone(INI* ini, void *instance, void * store, const void * /*userData*/)
{
	ParticleSysBoneInfo info;
	info.boneName = ini->getNextAsciiString();
	info.boneName.toLower();
	ini->parseParticleSystemTemplate(ini, instance, &(info.particleSystemTemplate), nullptr);
	ModelConditionInfo *self = (ModelConditionInfo *)instance;
	self->m_particleSysBones.push_back(info);
}

//-------------------------------------------------------------------------------------------------
static void parseRealRange( INI *ini, void *instance, void *store, const void* /*userData*/ )
{
	ModelConditionInfo *self = (ModelConditionInfo *)instance;

	const char *token = ini->getNextToken();
	self->m_animMinSpeedFactor = ini->scanReal( token );
	token = ini->getNextToken();
	self->m_animMaxSpeedFactor = ini->scanReal( token );
}

//-------------------------------------------------------------------------------------------------
static void parseLowercaseNameKey(INI* ini, void *instance, void * store, const void * /*userData*/)
{
	NameKeyType* key = (NameKeyType*)store;

	AsciiString tmp = ini->getNextToken();
	tmp.toLower();

	*key = NAMEKEY(tmp.str());
}

//-------------------------------------------------------------------------------------------------
static void parseBoneNameKey(INI* ini, void *instance, void * store, const void * /*userData*/)
{
	ModelConditionInfo* self = (ModelConditionInfo*)instance;
	NameKeyType* key = (NameKeyType*)store;

	AsciiString tmp = ini->getNextToken();
	tmp.toLower();

	if (self)
		self->addPublicBone(tmp);

	if (tmp.isEmpty() || tmp.isNone())
		*key = NAMEKEY_INVALID;
	else
		*key = NAMEKEY(tmp.str());
}

//-------------------------------------------------------------------------------------------------
static Bool doesStateExist(const ModelConditionVector& v, const ModelConditionFlags& f)
{
	for (ModelConditionVector::const_iterator it = v.begin(); it != v.end(); ++it)
	{
		for (Int i = it->getConditionsYesCount()-1; i >= 0; --i)
		{
			if (f == it->getNthConditionsYes(i))
				return true;
		}
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
void W3DModelDrawModuleData::parseConditionState(INI* ini, void *instance, void * /*store*/, const void* userData)
{
	static const FieldParse myFieldParse[] =
	{
		{ "Model",	parseAsciiStringLC, nullptr, offsetof(ModelConditionInfo, m_modelName) },
		{ "Turret",	parseBoneNameKey, nullptr, offsetof(ModelConditionInfo, m_turrets[0].m_turretAngleNameKey) },
		{ "TurretArtAngle", INI::parseAngleReal, nullptr, offsetof(ModelConditionInfo, m_turrets[0].m_turretArtAngle) },
		{ "TurretPitch",	parseBoneNameKey, nullptr, offsetof(ModelConditionInfo, m_turrets[0].m_turretPitchNameKey) },
		{ "TurretArtPitch", INI::parseAngleReal, nullptr, offsetof(ModelConditionInfo, m_turrets[0].m_turretArtPitch) },
		{ "AltTurret",	parseBoneNameKey, nullptr, offsetof(ModelConditionInfo, m_turrets[1].m_turretAngleNameKey) },
		{ "AltTurretArtAngle", INI::parseAngleReal, nullptr, offsetof(ModelConditionInfo, m_turrets[1].m_turretArtAngle) },
		{ "AltTurretPitch",	parseBoneNameKey, nullptr, offsetof(ModelConditionInfo, m_turrets[1].m_turretPitchNameKey) },
		{ "AltTurretArtPitch", INI::parseAngleReal, nullptr, offsetof(ModelConditionInfo, m_turrets[1].m_turretArtPitch) },
		{ "ShowSubObject", parseShowHideSubObject, (void*)nullptr, offsetof(ModelConditionInfo, m_hideShowVec) },
		{ "HideSubObject", parseShowHideSubObject, (void*)1, offsetof(ModelConditionInfo, m_hideShowVec) },
		{ "WeaponFireFXBone", parseWeaponBoneName, nullptr, offsetof(ModelConditionInfo, m_weaponFireFXBoneName[0]) },
		{ "WeaponRecoilBone", parseWeaponBoneName, nullptr, offsetof(ModelConditionInfo, m_weaponRecoilBoneName[0]) },
		{ "WeaponMuzzleFlash", parseWeaponBoneName, nullptr, offsetof(ModelConditionInfo, m_weaponMuzzleFlashName[0]) },
		{ "WeaponLaunchBone", parseWeaponBoneName, nullptr, offsetof(ModelConditionInfo, m_weaponProjectileLaunchBoneName[0]) },
		{ "WeaponHideShowBone", parseWeaponBoneName, nullptr, offsetof(ModelConditionInfo, m_weaponProjectileHideShowName[0]) },
		{ "Animation", parseAnimation, (void*)ANIM_NORMAL, offsetof(ModelConditionInfo, m_animations) },
		{ "IdleAnimation", parseAnimation, (void*)ANIM_IDLE, offsetof(ModelConditionInfo, m_animations) },
		{ "AnimationMode", INI::parseIndexList, TheAnimModeNames, offsetof(ModelConditionInfo, m_mode) },
		{ "TransitionKey", parseLowercaseNameKey, nullptr, offsetof(ModelConditionInfo, m_transitionKey) },
		{ "WaitForStateToFinishIfPossible", parseLowercaseNameKey, nullptr, offsetof(ModelConditionInfo, m_allowToFinishKey) },
		{ "Flags", INI::parseBitString32, ACBitsNames, offsetof(ModelConditionInfo, m_flags) },
		{ "ParticleSysBone", parseParticleSysBone, nullptr, 0 },
		{ "AnimationSpeedFactorRange", parseRealRange, nullptr, 0 },
		{ nullptr, nullptr, nullptr, 0 }
	};

	ModelConditionInfo info;
	W3DModelDrawModuleData* self = (W3DModelDrawModuleData*)instance;
	ParseCondStateType cst = (ParseCondStateType)(uintptr_t)userData;
	switch (cst)
	{
		case PARSE_DEFAULT:
		{
			if (self->m_defaultState >= 0)
			{
				DEBUG_CRASH(("*** ASSET ERROR: you may have only one default state!"));
				throw INI_INVALID_DATA;
			}
			else if (ini->getNextTokenOrNull())
			{
				DEBUG_CRASH(("*** ASSET ERROR: unknown keyword"));
				throw INI_INVALID_DATA;
			}
			else
			{
				if (!self->m_conditionStates.empty())
				{
					DEBUG_CRASH(("*** ASSET ERROR: when using DefaultConditionState, it must be the first state listed (%s)",TheThingTemplateBeingParsedName.str()));
					throw INI_INVALID_DATA;
				}

				// note, this is size(), not size()-1, since we haven't actually modified the list yet
				self->m_defaultState = self->m_conditionStates.size();
				//DEBUG_LOG(("set default state to %d",self->m_defaultState));

				// add an empty conditionstateflag set
				ModelConditionFlags blankConditions;
				info.m_conditionsYesVec.clear();
				info.m_conditionsYesVec.push_back(blankConditions);

	#if defined(RTS_DEBUG)
				info.m_description.clear();
				info.m_description.concat(TheThingTemplateBeingParsedName);
				info.m_description.concat(" DEFAULT");
	#endif
			}
		}
		break;

		case PARSE_TRANSITION:
		{
			AsciiString firstNm = ini->getNextToken();
			AsciiString secondNm = ini->getNextToken();
			firstNm.toLower();
			secondNm.toLower();
			NameKeyType firstKey = NAMEKEY(firstNm);
			NameKeyType secondKey = NAMEKEY(secondNm);

			if (firstKey == secondKey)
			{
				DEBUG_CRASH(("*** ASSET ERROR: You may not declare a transition between two identical states"));
				throw INI_INVALID_DATA;
			}

			if (self->m_defaultState >= 0)
			{
				info = self->m_conditionStates.at(self->m_defaultState);
				info.m_iniReadFlags |= (1<<ANIMS_COPIED_FROM_DEFAULT_STATE);
				info.m_transitionKey = NAMEKEY_INVALID;
				info.m_allowToFinishKey = NAMEKEY_INVALID;
			}

			info.m_transitionSig = buildTransitionSig(firstKey, secondKey);
	#if defined(RTS_DEBUG)
			info.m_description.clear();
			info.m_description.concat(TheThingTemplateBeingParsedName);
			info.m_description.concat(" TRANSITION: ");
			info.m_description.concat(firstNm);
			info.m_description.concat(" ");
			info.m_description.concat(secondNm);
	#endif

		}
		break;

		case PARSE_ALIAS:
		{
			if (self->m_conditionStates.empty())
			{
				DEBUG_CRASH(("*** ASSET ERROR: AliasConditionState must refer to the previous state!"));
				throw INI_INVALID_DATA;
			}

			ModelConditionInfo& prevState = self->m_conditionStates.at(self->m_conditionStates.size()-1);

			ModelConditionFlags conditionsYes;

	#if defined(RTS_DEBUG)
			AsciiString description;
			conditionsYes.parse(ini, &description);

			prevState.m_description.concat("\nAKA: ");
			prevState.m_description.concat(description);
	#else
			conditionsYes.parse(ini, nullptr);
	#endif

			if (conditionsYes.anyIntersectionWith(self->m_ignoreConditionStates))
			{
				DEBUG_CRASH(("You should not specify bits in a state once they are used in IgnoreConditionStates (%s)", TheThingTemplateBeingParsedName.str()));
				throw INI_INVALID_DATA;
			}

			if (doesStateExist(self->m_conditionStates, conditionsYes))
			{
				DEBUG_CRASH(("*** ASSET ERROR: duplicate condition states are not currently allowed"));
				throw INI_INVALID_DATA;
			}


			if (!conditionsYes.any() && self->m_defaultState >= 0)
			{
				DEBUG_CRASH(("*** ASSET ERROR: you may not specify both a Default state and a Conditions=None state"));
				throw INI_INVALID_DATA;
			}

			prevState.m_conditionsYesVec.push_back(conditionsYes);

			// yes, return, NOT break!
			return;
		}

		case PARSE_NORMAL:
		{
			if (self->m_defaultState >= 0 && cst != PARSE_ALIAS)
			{
				info = self->m_conditionStates.at(self->m_defaultState);
				info.m_iniReadFlags |= (1<<ANIMS_COPIED_FROM_DEFAULT_STATE);
				info.m_conditionsYesVec.clear();
			}
	// no, we do not currently require a default state, cuz it would break the exiting INI
	// files too badly. maybe someday.
	//	else
	//	{
	//		DEBUG_CRASH(("*** ASSET ERROR: you must specify a default state"));
	//		throw INI_INVALID_DATA;
	//	}

			ModelConditionFlags conditionsYes;
	#if defined(RTS_DEBUG) || defined(DEBUG_CRASHING)
			AsciiString description;
			conditionsYes.parse(ini, &description);

			info.m_description.clear();
			info.m_description.concat(TheThingTemplateBeingParsedName);
			info.m_description.concat("\n         ");
			info.m_description.concat(description);
	#else
			conditionsYes.parse(ini, nullptr);
	#endif

			if (conditionsYes.anyIntersectionWith(self->m_ignoreConditionStates))
			{
				DEBUG_CRASH(("You should not specify bits in a state once they are used in IgnoreConditionStates (%s)", TheThingTemplateBeingParsedName.str()));
				throw INI_INVALID_DATA;
			}

			if (self->m_defaultState < 0 && self->m_conditionStates.empty() && conditionsYes.any())
			{
				// it doesn't actually NEED to be first, but it does need to be present, and this is the simplest way to enforce...
				DEBUG_CRASH(("*** ASSET ERROR: when not using DefaultConditionState, the first ConditionState must be for NONE (%s)",TheThingTemplateBeingParsedName.str()));
				throw INI_INVALID_DATA;
			}

			if (!conditionsYes.any() && self->m_defaultState >= 0)
			{
				DEBUG_CRASH(("*** ASSET ERROR: you may not specify both a Default state and a Conditions=None state"));
				throw INI_INVALID_DATA;
			}

			if (doesStateExist(self->m_conditionStates, conditionsYes))
			{
				DEBUG_CRASH(("*** ASSET ERROR: duplicate condition states are not currently allowed (%s)",info.m_description.str()));
				throw INI_INVALID_DATA;
			}

			DEBUG_ASSERTCRASH(info.m_conditionsYesVec.empty(), ("*** ASSET ERROR: nonempty m_conditionsYesVec.size(), see srj"));
			info.m_conditionsYesVec.clear();
			info.m_conditionsYesVec.push_back(conditionsYes);
		}
		break;
	}

	ini->initFromINI(&info, myFieldParse);

	if (info.m_modelName.isEmpty())
	{
		DEBUG_CRASH(("*** ASSET ERROR: you must specify a model name"));
		throw INI_INVALID_DATA;
	}
	else if (info.m_modelName.isNone())
	{
		info.m_modelName.clear();
	}

	if ((info.m_iniReadFlags & (1<<GOT_IDLE_ANIMS)) && (info.m_iniReadFlags & (1<<GOT_NONIDLE_ANIMS)))
	{
		DEBUG_CRASH(("*** ASSET ERROR: you should not specify both Animations and IdleAnimations for the same state"));
		throw INI_INVALID_DATA;
	}

	if ((info.m_iniReadFlags & (1<<GOT_IDLE_ANIMS)) && (info.m_mode != RenderObjClass::ANIM_MODE_ONCE && info.m_mode != RenderObjClass::ANIM_MODE_ONCE_BACKWARDS))
	{
		DEBUG_CRASH(("*** ASSET ERROR: Idle Anims should always use ONCE or ONCE_BACKWARDS (%s)",TheThingTemplateBeingParsedName.str()));
		throw INI_INVALID_DATA;
	}

	info.m_validStuff &= ~ModelConditionInfo::HAS_PROJECTILE_BONES;
	for (int wslot = 0; wslot < WEAPONSLOT_COUNT; ++wslot)
	{
		if (info.m_weaponProjectileLaunchBoneName[wslot].isNotEmpty())
		{
			info.m_validStuff |= ModelConditionInfo::HAS_PROJECTILE_BONES;
			break;
		}
	}

	if (cst == PARSE_TRANSITION)
	{
		if (info.m_iniReadFlags & (1<<GOT_IDLE_ANIMS))
		{
			DEBUG_CRASH(("*** ASSET ERROR: Transition States should not specify Idle anims"));
			throw INI_INVALID_DATA;
		}

		if (info.m_mode != RenderObjClass::ANIM_MODE_ONCE && info.m_mode != RenderObjClass::ANIM_MODE_ONCE_BACKWARDS)
		{
			DEBUG_CRASH(("*** ASSET ERROR: Transition States should always use ONCE or ONCE_BACKWARDS"));
			throw INI_INVALID_DATA;
		}

		if (info.m_transitionKey != NAMEKEY_INVALID || info.m_allowToFinishKey != NAMEKEY_INVALID)
		{
			DEBUG_CRASH(("*** ASSET ERROR: Transition States must not have transition keys or m_allowToFinishKey"));
			throw INI_INVALID_DATA;
		}

		self->m_transitionMap[info.m_transitionSig] = info;
	}
	else
	{
		self->m_conditionStates.push_back(info);
	}
}

//-------------------------------------------------------------------------------------------------
const ModelConditionInfo* W3DModelDrawModuleData::findBestInfo(const ModelConditionFlags& c) const
{
	ModelConditionFlags bits = c;
	bits.clear(m_ignoreConditionStates);
	return m_conditionStateMap.findBestInfo(m_conditionStates, bits);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DModelDraw::W3DModelDraw(Thing *thing, const ModuleData* moduleData) : DrawModule(thing, moduleData)
{
	int i;
	m_animationMode = RenderObjClass::ANIM_MODE_LOOP;
	m_hideHeadlights = true;
	m_hasHeadlights = false;
	m_headlightDynamicLight = nullptr;
	m_pauseAnimation = false;
	m_curState = nullptr;
	m_hexColor = 0;
	m_renderObject = nullptr;
	m_shadow = nullptr;
	m_shadowEnabled = TRUE;
	m_hasModelShadow = FALSE;
	m_terrainDecal = nullptr;
	m_airGroundIndicator = nullptr;
	m_trackRenderObject = nullptr;
	m_whichAnimInCurState = -1;
	m_nextState = nullptr;
	m_nextStateAnimLoopDuration = NO_NEXT_DURATION;
	for (i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		m_weaponRecoilInfoVec[i].clear();
	}
	m_needRecalcBoneParticleSystems = false;
	m_fullyObscuredByShroud = false;

	// only validate the current time-of-day and weather conditions by default.
	getW3DModelDrawModuleData()->validateStuffForTimeAndWeather(getDrawable(),
											TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT,
											TheGlobalData->m_weather == WEATHER_SNOWY);

	ModelConditionFlags emptyFlags;
	const ModelConditionInfo* info = findBestInfo(emptyFlags);
	if (!info)
	{
		DEBUG_CRASH(("*** ASSET ERROR: all draw modules must have an IDLE state"));
		throw INI_INVALID_DATA;
	}

	Drawable* draw = getDrawable();

  if ( draw )
  {
	  Object* obj = draw->getObject();
	  if (obj)
	  {
		  if (TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT)
			  m_hexColor = obj->getNightIndicatorColor();
		  else
			  m_hexColor = obj->getIndicatorColor();
		  m_hexColor = UASkin_color(m_hexColor, UASkin_of(obj));	// UA build: the look of the army
	  }

    // THE VAST MAJORITY OF THESE SHOULD BE TRUE
    if ( ! getW3DModelDrawModuleData()->m_receivesDynamicLights)
    {
      draw->setReceivesDynamicLights( FALSE );
		  DEBUG_LOG(("setReceivesDynamicLights = FALSE: %s", draw->getTemplate()->getName().str()));
    }
  }

	setModelState(info);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DModelDraw::onDrawableBoundToObject()
{
	getW3DModelDrawModuleData()->validateStuffForTimeAndWeather(getDrawable(),
											TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT,
											TheGlobalData->m_weather == WEATHER_SNOWY);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DModelDraw::~W3DModelDraw()
{
	if (m_trackRenderObject && TheTerrainTracksRenderObjClassSystem)
	{
		TheTerrainTracksRenderObjClassSystem->unbindTrack(m_trackRenderObject);
		m_trackRenderObject = nullptr;
	}

	uaDropCage();
	uaDropJammer();
	if (m_uaSpade && W3DDisplay::m_3DScene)
		W3DDisplay::m_3DScene->Remove_Render_Object(m_uaSpade);
	REF_PTR_RELEASE(m_uaSpade);
	UARotors_free(m_uaRotors);
	UABaseLife_free(m_uaBaseLife);
	UASway_free(m_uaSway);
	nukeCurrentRender(nullptr);
}

/// UA build: a building with an animation of its own work (AnimationMode = MANUAL) shows the stage it has reached, first picture = nothing done, last = ready
void W3DModelDraw::uaUpdateStages()
{
	if (!m_renderObject || m_curState == nullptr || m_curState->m_mode != RenderObjClass::ANIM_MODE_MANUAL || !(m_curState->m_flags & (1<<ADJUST_HEIGHT_BY_CONSTRUCTION_PERCENT)))
		return;
	HAnimClass *work = m_renderObject->Peek_Animation();
	const Object *obj = getDrawable()->getObject();
	if (!work || !obj)
		return;
	const Real percent = obj->getConstructionPercent();
	if (obj->getStatusBits().test(OBJECT_STATUS_SOLD))
	{
		const GeometryInfo &size = obj->getGeometryInfo();
		if (m_uaStages.sale.empty() || percent > 99.0f)
			m_uaSaleDust = TRUE;
		else if (m_uaSaleDust)
		{
			// it goes down in dust along its walls; no fire and no bang, nobody shall take it for destroyed
			m_uaSaleDust = FALSE;
			const ParticleSystemTemplate *dust = TheParticleSystemManager->findTemplate("UA_BuildingDustSmall");
			const Real a = size.getMajorRadius() * 0.9f, b = (size.getGeomType() == GEOMETRY_BOX ? size.getMinorRadius() : size.getMajorRadius()) * 0.9f;
			const Real c = Cos(obj->getOrientation()), n = Sin(obj->getOrientation());
			const Int count = min(12, max(5, REAL_TO_INT((a + b) / 14.0f)));
			for (Int i = 0; dust && i < count; ++i)
				if (ParticleSystem *cloud = TheParticleSystemManager->createParticleSystem(dust))
				{
					const Real way = 2.0f * PI * i / count, x = a * Cos(way), y = b * Sin(way);
					Coord3D at = *obj->getPosition();
					at.x += x * c - y * n;
					at.y += x * n + y * c;
					at.z += 3.0f;
					cloud->setPosition(&at);
				}
		}
		UAStages_sell(m_uaStages, m_renderObject, work, max(0.0f, min(percent, 100.0f)), size.getMaxHeightAbovePosition(), WW3D::Get_Logic_Time_Milliseconds());
		return;
	}
	UAStages_show(m_uaStages, m_renderObject, work, percent < 0.0f ? 100.0f : min(percent, 100.0f), WW3D::Get_Logic_Time_Milliseconds());
}

/// UA build: rotors of helicopters and propellers of aircraft: full speed in the air, slow down after a while on the ground
void W3DModelDraw::uaUpdateRotors()
{
	if (!m_renderObject || !getDrawable()->isKindOf(KINDOF_AIRCRAFT))
		return;
	const UnsignedInt now = WW3D::Get_Logic_Time_Milliseconds();
	const Real seconds = m_uaRotorsAt && now > m_uaRotorsAt ? (now - m_uaRotorsAt) * 0.001f : 0.0f;
	if (!m_uaRotorsAt)
		m_uaRotorsIdle = 99.0f;		// fresh from the factory: it stands and has to start first
	m_uaRotorsAt = now;
	Real run = 1.0f;
	if (const Object *obj = getDrawable()->getObject())
	{
		const PhysicsBehavior *physics = obj->getPhysics();
		const Bool lies = (getDrawable()->getModelConditionFlags().test(MODELCONDITION_DEPLOYED) && obj->getHeightAboveTerrain() < 10.0f)
			|| (obj->getHeightAboveTerrain() < 2.0f && !(physics && physics->getVelocityMagnitude() > 0.1f));
		if (obj->isEffectivelyDead())
			run = 0.45f;		// it falls out of the sky with what is left of the turn
		else if (lies)
		{
			m_uaRotorsIdle += seconds;
			if (m_uaRotorsIdle > 2.0f)
				run = 0.0f;
		}
		else
			m_uaRotorsIdle = 0.0f;
	}
	UARotors_turn(m_uaRotors, m_renderObject, run, seconds);
}

/// UA build: a vehicle rocks on its springs when it starts, brakes, turns or fires; what hangs on a bone of another module goes with that one
void W3DModelDraw::uaRock( Matrix3D& place )
{
	const Object *obj = getDrawable()->getObject();
	if (!obj || !getDrawable()->isKindOf(KINDOF_VEHICLE) || getDrawable()->isKindOf(KINDOF_AIRCRAFT) || getW3DModelDrawModuleData()->m_attachToDrawableBone.isNotEmpty())
		return;
	const PhysicsBehavior *physics = obj->getPhysics();
	if (!physics)
		return;
	const UnsignedInt now = WW3D::Get_Logic_Time_Milliseconds(), frame = TheGameLogic->getFrame();
	m_uaSwaySeconds = m_uaSwayAt && now > m_uaSwayAt ? (now - m_uaSwayAt) * 0.001f : 0.0f;
	m_uaSwayAt = now;
	if (frame != m_uaSwayFrame)
	{
		// how the speed changed since the last look, smoothed: the logic changes it in jerks
		const Coord3D *v = physics->getVelocity();
		const Vector3 speed(v->x, v->y, 0.0f);
		const UnsignedInt gone = frame - m_uaSwayFrame;
		Vector3 push(0, 0, 0);
		if (gone < LOGICFRAMES_PER_SECOND && obj->getHeightAboveTerrain() < 6.0f && !obj->isEffectivelyDead())
			push = (speed - m_uaSwaySpeed) * ((Real)LOGICFRAMES_PER_SECOND * LOGICFRAMES_PER_SECOND / gone);
		// a kink of the slope, a crater, the end of a jump: the tracks follow the ground, the hull comes after
		Vector3 ground(0, 0, 0), goes(0, 0, 0);
		if (getDrawable()->uaGround(&ground.X, &ground.Y, &ground.Z) && gone <= 4 && !obj->isEffectivelyDead())
		{
			goes = (ground - m_uaSwayGround) * ((Real)LOGICFRAMES_PER_SECOND / gone);
			if (goes.Length2() < sqr(80.0f))		// more: it was put somewhere else
				UASway_jolt(m_uaSway, goes.X - m_uaSwayGoes.X, m_uaSwayGoes.Y - goes.Y, goes.Z - m_uaSwayGoes.Z);
			else
				goes.Set(0, 0, 0);
		}
		m_uaSwayGround = ground;
		m_uaSwayGoes = goes;
		m_uaSwaySpeed = speed;
		m_uaSwayFrame = frame;
		const Coord3D *ahead = getDrawable()->getUnitDirectionVector2D();
		m_uaSwayPush = m_uaSwayPush * 0.6f + Vector3(push.X * ahead->x + push.Y * ahead->y, -push.X * ahead->y + push.Y * ahead->x, 0.0f) * 0.4f;
	}
	UASway_rock(m_uaSway, m_renderObject, place, m_uaSwayPush, m_uaSwaySeconds);
	// somebody got in or out: the doors open for a moment
	if (const ContainModuleInterface *inside = obj->getContain())
	{
		const Int riders = inside->getContainCount();
		if (m_uaRiders >= 0 && riders != m_uaRiders)
			m_uaDoorsShut = now + 1600;
		m_uaRiders = riders;
		UASway_doors(m_uaSway, m_renderObject, (now < m_uaDoorsShut || UABoard_open(obj)) && !obj->isEffectivelyDead(), m_uaSwaySeconds);
	}
}

/// UA build: the aerials, after hull and turret have their place; from far away nobody sees them
void W3DModelDraw::uaUpdateWhips()
{
	if (!m_uaSway || !m_renderObject)
		return;
	const Real SEEN = 500.0f;
	const Coord3D eye = TheTacticalView->get3DCameraPosition();
	const Vector3 at = m_renderObject->Get_Position();
	UASway_whips(m_uaSway, m_renderObject, sqr(eye.x - at.X) + sqr(eye.y - at.Y) + sqr(eye.z - at.Z) < SEEN * SEEN, m_uaSwaySeconds);
}

/// UA build: a gun that slides back in its mount pushes the whole vehicle; the quick shots of a small one hardly do
void W3DModelDraw::uaShotRocks( Int fxBone )
{
	if (!m_uaSway || !m_renderObject)
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	const Real rest = min(1.0f, (frame - m_uaSwayShot) / (1.5f * LOGICFRAMES_PER_SECOND));
	m_uaSwayShot = frame;
	Vector3 back;
	Matrix3D::Inverse_Rotate_Vector(m_renderObject->Get_Transform(), -m_renderObject->Get_Bone_Transform(fxBone).Get_X_Vector(), &back);
	UASway_shot(m_uaSway, back, 0.08f + 0.92f * rest * rest);
}

/// UA build: cranes, vents and nets of a base: at work while the building is whole and has power. Called only for what is in the picture
void W3DModelDraw::uaUpdateBaseLife()
{
	if (!m_renderObject || !getDrawable()->isKindOf(KINDOF_STRUCTURE))
		return;
	Bool works = TRUE;
	const Object *obj = getDrawable()->getObject();
	if (obj)
	{
		if (obj->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->getStatusBits().test(OBJECT_STATUS_SOLD))
			return;		// UAStages has the model
		const BodyModuleInterface *body = obj->getBodyModule();
		const Player *owner = obj->getControllingPlayer();
		works = !obj->isEffectivelyDead() && !obj->isDisabled() && (!body || body->getDamageState() == BODY_PRISTINE)
			&& (obj->isKindOf(KINDOF_FS_POWER) || !owner || owner->getEnergy()->hasSufficientPower());		// the power plant goes on, the others starve
	}
	const UnsignedInt now = WW3D::Get_Logic_Time_Milliseconds();
	const Real seconds = m_uaBaseLifeAt && now > m_uaBaseLifeAt ? (now - m_uaBaseLifeAt) * 0.001f : 0.0f;
	m_uaBaseLifeAt = now;
	UABaseLife_move(m_uaBaseLife, m_renderObject, works, seconds, obj ? (UnsignedInt)obj->getID() : 0);
}

// UA build: the cage against drones from the shop (UACage.cpp) sits on the turret and turns with it --------------------------------
void W3DModelDraw::uaDropCage()
{
	if (!m_uaCage)
		return;
	if (W3DDisplay::m_3DScene)
		W3DDisplay::m_3DScene->Remove_Render_Object(m_uaCage);
	REF_PTR_RELEASE(m_uaCage);
}

// Every machine has a cage of its own shape (tools/vehicles/cagefit.py): UC_<model> hangs on its turret, UH_<model> stands on its hull.
// Without either the old one, UA_TankCage, is stretched over the turret.
enum UACageKind { UACAGE_NONE, UACAGE_OLD, UACAGE_TURRET, UACAGE_HULL };

static UACageKind uaCageOf(const AsciiString& model)
{
	static std::map<AsciiString, UACageKind> known;		// asked once a model: a file that is missing is looked for on the disk every time
	const std::map<AsciiString, UACageKind>::const_iterator it = known.find(model);
	if (it != known.end())
		return it->second;
	UACageKind kind = UACAGE_OLD;
	for (Int i = 0; i < 2 && kind == UACAGE_OLD; ++i)
	{
		AsciiString name;
		name.format("%s_%s", i == 0 ? "UC" : "UH", model.str());
		RenderObjClass *cage = W3DDisplay::m_assetManager->Create_Render_Obj(name.str(), 1.0f, 0);
		if (cage)
			kind = i == 0 ? UACAGE_TURRET : UACAGE_HULL;
		REF_PTR_RELEASE(cage);
	}
	known[model] = kind;
	return kind;
}

Int W3DModelDraw::uaTurretBone()
{
	if (m_uaTurretOf == m_renderObject && m_uaTurretIn == m_curState)
		return m_uaTurret;
	m_uaTurretOf = m_renderObject;
	m_uaTurretIn = m_curState;
	Int bone = 0;
	const NameKeyType key = m_curState->m_turrets[0].m_turretAngleNameKey;
	if (key != NAMEKEY_INVALID)
		bone = m_renderObject->Get_Bone_Index(KEYNAME(key).str());
	if (bone == 0)
		bone = m_renderObject->Get_Bone_Index("TURRET");
	if (bone == 0)
		bone = m_renderObject->Get_Bone_Index("TURRET01");
	if (m_renderObject->Get_Bone_Index("POST01") != 0)	// a pickup: its turret is a man at a gun, a roof would go through him
		bone = 0;
	m_uaTurret = bone;
	return bone;
}

void W3DModelDraw::uaUpdateCage()
{
	const Object *obj = getDrawable()->getObject();
	if (!m_renderObject || !m_curState || !obj || !obj->uaHasCage() || obj->isEffectivelyDead())
	{
		uaDropCage();
		return;
	}
	const AsciiString& model = m_curState->m_modelName;
	UACageKind kind = uaCageOf(model);
	const Int bone = uaTurretBone();
	if (bone == 0 && kind != UACAGE_HULL)
		kind = UACAGE_NONE;
	if (kind == UACAGE_NONE)
	{
		uaDropCage();
		return;
	}
	if (m_uaCageOn != m_renderObject || m_uaCageIn != m_curState || !m_uaCage)
	{
		// an upgrade can change the model: then its cage changes too
		AsciiString name("UA_TankCage");
		if (kind == UACAGE_TURRET || kind == UACAGE_HULL)
			name.format("%s_%s", kind == UACAGE_TURRET ? "UC" : "UH", model.str());
		const char *have = m_uaCage ? m_uaCage->Get_Name() : "";
		if (strrchr(have, '#'))		// a scaled one is called #colour!scale!#name
			have = strrchr(have, '#') + 1;
		if (m_uaCage && name.compareNoCase(have) != 0)
			uaDropCage();
		if (!m_uaCage)
		{
			const Real size = kind == UACAGE_OLD ? max(0.7f, obj->getGeometryInfo().getMajorRadius() / 15.0f) : getDrawable()->getScale();
			m_uaCage = W3DDisplay::m_assetManager->Create_Render_Obj(name.str(), size, 0);
			if (!m_uaCage)
				return;
			m_uaCage->Set_Collision_Type(0);
			if (W3DDisplay::m_3DScene)
				W3DDisplay::m_3DScene->Add_Render_Object(m_uaCage);
			m_uaCage->Set_User_Data(getDrawable()->getDrawableInfo());
		}
		m_uaCageOn = m_renderObject;
		m_uaCageIn = m_curState;
	}
	const Matrix3D& body = m_renderObject->Get_Transform();
	Matrix3D at = kind == UACAGE_HULL ? body : m_renderObject->Get_Bone_Transform(bone);
	if (kind == UACAGE_HULL)
		at.Scale(UADrawn_size(getDrawable()));		// a bone has that already
	if (kind == UACAGE_OLD)
	{
		// over the turret, as high as the machine is
		const Vector3 up = body.Get_Z_Vector();
		const Real high = Vector3::Dot_Product(at.Get_Translation() - body.Get_Translation(), up);
		const Real top = max(obj->getGeometryInfo().getMaxHeightAbovePosition() * 1.12f, high + 4.0f);
		at.Set_Translation(at.Get_Translation() + up * (top - high));
	}
	m_uaCage->Set_Transform(at);
	m_uaCage->Set_Hidden(getDrawable()->isDrawableEffectivelyHidden() || m_fullyObscuredByShroud);
}

// UA build: the jammer from the shop (UAJammer.cpp) stands at the back of the turret, or of the hull without one -------------------
void W3DModelDraw::uaDropJammer()
{
	if (!m_uaJammer)
		return;
	if (W3DDisplay::m_3DScene)
		W3DDisplay::m_3DScene->Remove_Render_Object(m_uaJammer);
	REF_PTR_RELEASE(m_uaJammer);
}

/// UA build: a man who digs holds a spade. The clip carries it on the pivot MUZZLE01, which holds nothing else then.
void W3DModelDraw::uaUpdateSpade()
{
	const Bool digs = m_uaPost == 1 && m_renderObject && m_curState && m_whichAnimInCurState != -1 &&
		m_curState->m_animations[m_whichAnimInCurState].isIdleAnim();
	if (!digs)
	{
		if (m_uaSpade)
			m_uaSpade->Set_Hidden(true);
		return;
	}
	if (!m_uaSpade)
	{
		m_uaSpade = W3DDisplay::m_assetManager->Create_Render_Obj("UA_Spade");
		if (!m_uaSpade)
			return;
		m_uaSpade->Set_Collision_Type(0);
		if (W3DDisplay::m_3DScene)
			W3DDisplay::m_3DScene->Add_Render_Object(m_uaSpade);
		m_uaSpade->Set_User_Data(getDrawable()->getDrawableInfo());
	}
	if (m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD && !m_fullyObscuredByShroud)
	{
		float frame = 0.0f, faster;
		int frames, mode;
		((HLodClass*)m_renderObject)->Peek_Animation_And_Info(frame, frames, mode, faster);
		UADigDraw_throw(getDrawable()->getObject(), m_uaSpadeAt, frame);
		m_uaSpadeAt = frame;
	}
	const Int bone = m_renderObject->Get_Bone_Index("MUZZLE01");
	if (bone != 0)
		m_uaSpade->Set_Transform(m_renderObject->Get_Bone_Transform(bone));
	m_uaSpade->Set_Hidden(bone == 0 || getDrawable()->isDrawableEffectivelyHidden() || m_fullyObscuredByShroud);
}

void W3DModelDraw::uaUpdateJammer()
{
	const Object *obj = getDrawable()->getObject();
	if (!m_renderObject || !m_curState || !obj || !obj->uaHasJammer() || obj->isEffectivelyDead())
	{
		uaDropJammer();
		return;
	}
	const Real radius = obj->getGeometryInfo().getMajorRadius();
	if (!m_uaJammer)
	{
		const Real size = min(1.2f, max(0.7f, radius / 15.0f));
		// painted like the machines of its army: UA_J_<side> (tools/jammer/jammer.py), else the plain olive one
		char name[16];
		snprintf(name, sizeof(name), "UA_J_%s", obj->getTemplate()->getDefaultOwningSide().str());
		m_uaJammer = W3DDisplay::m_assetManager->Create_Render_Obj(name, size, 0);
		if (!m_uaJammer)
			m_uaJammer = W3DDisplay::m_assetManager->Create_Render_Obj("UA_TankJammer", size, 0);
		if (!m_uaJammer)
			return;
		m_uaJammer->Set_Collision_Type(0);
		if (W3DDisplay::m_3DScene)
			W3DDisplay::m_3DScene->Add_Render_Object(m_uaJammer);
		m_uaJammer->Set_User_Data(getDrawable()->getDrawableInfo());
		m_uaJammerUnder = nullptr;
	}
	const Int bone = uaTurretBone();
	const Matrix3D& body = m_renderObject->Get_Transform();
	const Matrix3D& on = bone != 0 ? m_renderObject->Get_Bone_Transform(bone) : body;
	const Vector3 up = body.Get_Z_Vector();
	const Vector3 place = on.Get_Translation() - on.Get_X_Vector() * (radius * 0.3f);
	// how high the roof is at that place: looked up in the triangles once, again when the model or the cage changes.
	// On a machine with a bought cage it stands on top of the cage (its slats have gaps, so no triangles there: the box of it).
	if (m_uaJammerUnder != m_renderObject || m_uaJammerCage != (m_uaCage != nullptr))
	{
		m_uaJammerUnder = m_renderObject;
		m_uaJammerCage = m_uaCage != nullptr;
		m_uaJammerUp = uaRoofAt(place - body.Get_Translation(), radius * 0.18f, obj->getGeometryInfo().getMaxHeightAbovePosition());
		if (m_uaCage)
		{
			const AABoxClass box = m_uaCage->Get_Bounding_Box();
			m_uaJammerUp = max(m_uaJammerUp, box.Center.Z + box.Extent.Z - body.Get_Translation().Z);
		}
	}
	const Real have = Vector3::Dot_Product(place - body.Get_Translation(), up);
	Matrix3D at = on;
	at.Set_Translation(place + up * (m_uaJammerUp - have));
	m_uaJammer->Set_Transform(at);
	m_uaJammer->Set_Hidden(getDrawable()->isDrawableEffectivelyHidden() || m_fullyObscuredByShroud);
}

/// height above the origin of the machine of the surface around this place (offset in the world from that origin). Meshes are
/// walked by hand: Cast_Ray passes through models without collision bits, and ours have none.
Real W3DModelDraw::uaRoofAt( const Vector3& offset, Real spread, Real otherwise ) const
{
	const Matrix3D& body = m_renderObject->Get_Transform();
	const Vector3 bx = body.Get_X_Vector(), by = body.Get_Y_Vector(), bz = body.Get_Z_Vector(), origin = body.Get_Translation();
	const Real cx = Vector3::Dot_Product(offset, bx), cy = Vector3::Dot_Product(offset, by);
	const Real px[5] = { cx, cx + spread, cx - spread, cx, cx }, py[5] = { cy, cy, cy, cy + spread, cy - spread };
	Real high[5] = { -1.0f, -1.0f, -1.0f, -1.0f, -1.0f };
	RenderObjClass *root = m_renderObject;
	{
		const Int parts = root->Get_Num_Sub_Objects();
		for (Int k = 0; k < max(parts, 1); ++k)
		{
			RenderObjClass *part = parts > 0 ? root->Get_Sub_Object(k) : root;
			if (!part)
				continue;
			if (part->Class_ID() == RenderObjClass::CLASSID_MESH && part->Is_Not_Hidden_At_All())
			{
				MeshClass *mesh = static_cast<MeshClass *>(part);
				MeshModelClass *model = mesh->Peek_Model();
				const Vector3 *verts = model->Get_Vertex_Array();
				const TriIndex *tris = model->Get_Polygon_Array();
				const Matrix3D& world = mesh->Get_Transform();
				for (Int t = 0; t < model->Get_Polygon_Count(); ++t)
				{
					Vector3 v[3];
					for (Int c = 0; c < 3; ++c)
					{
						Vector3 w;
						Matrix3D::Transform_Vector(world, verts[tris[t][c]], &w);
						w -= origin;
						v[c].Set(Vector3::Dot_Product(w, bx), Vector3::Dot_Product(w, by), Vector3::Dot_Product(w, bz));
					}
					const Real area = (v[1].X - v[0].X) * (v[2].Y - v[0].Y) - (v[2].X - v[0].X) * (v[1].Y - v[0].Y);
					if (fabs(area) < 0.001f)
						continue;
					for (Int n = 0; n < 5; ++n)
					{
						const Real a = ((v[1].X - px[n]) * (v[2].Y - py[n]) - (v[2].X - px[n]) * (v[1].Y - py[n])) / area;
						const Real b = ((v[2].X - px[n]) * (v[0].Y - py[n]) - (v[0].X - px[n]) * (v[2].Y - py[n])) / area;
						const Real c = 1.0f - a - b;
						if (a >= 0.0f && b >= 0.0f && c >= 0.0f)
							high[n] = max(high[n], a * v[0].Z + b * v[1].Z + c * v[2].Z);
					}
				}
			}
			if (parts > 0)
				part->Release_Ref();
		}
	}
	// the second highest of the five: one point on an aerial or a hatch does not lift the box into the air
	std::sort(high, high + 5);
	return high[3] > 0.0f ? high[3] : high[4] > 0.0f ? high[4] : otherwise;
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::doStartOrStopParticleSys()
{
	Bool hidden = getDrawable()->isDrawableEffectivelyHidden() || m_fullyObscuredByShroud;

	for (std::vector<ParticleSysTrackerType>::const_iterator it = m_particleSystemIDs.begin(); it != m_particleSystemIDs.end(); ++it)
	//for (std::vector<ParticleSystemID>::const_iterator it = m_particleSystemIDs.begin(); it != m_particleSystemIDs.end(); ++it)
	{
		ParticleSystem *sys = TheParticleSystemManager->findParticleSystem((*it).id);
		if (sys != nullptr) {
			// this can be null
			if (hidden) {
				sys->stop();
			} else {
				sys->start();
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::setHidden(Bool hidden)
{
	if (m_renderObject)
		m_renderObject->Set_Hidden(hidden);
	if (m_uaCage)
		m_uaCage->Set_Hidden(hidden);
	if (m_uaJammer)
		m_uaJammer->Set_Hidden(hidden);
	if (m_uaSpade)
		m_uaSpade->Set_Hidden(hidden || m_uaPost != 1);

	if (m_shadow)
		m_shadow->enableShadowRender(!hidden);

	m_shadowEnabled = hidden;

	if (m_terrainDecal)
		m_terrainDecal->enableShadowRender(!hidden);

	if (m_airGroundIndicator)
		m_airGroundIndicator->enableShadowRender(!hidden);

	if (m_trackRenderObject && hidden)
	{	const Coord3D* pos = getDrawable()->getPosition();
		m_trackRenderObject->addCapEdgeToTrack(pos->x,pos->y);
	}

	doStartOrStopParticleSys();
}

/**Free all data used by this model's shadow.  This is used to dynamically enable/disable shadows by the options screen*/
void W3DModelDraw::releaseShadows()	///< frees all shadow resources used by this module - used by Options screen.
{
	unregisterModelShadow();
	if (m_shadow)
		m_shadow->release();
	m_shadow = nullptr;
	if (m_airGroundIndicator)
		m_airGroundIndicator->release();
	m_airGroundIndicator = nullptr;
}

// GeneralsX @feature Olcay Seygan / Ilyas Akin 08/10/2026 Skinned mesh shadow promotion and projectile decal shadows
/** Does this model contain any skinned (bone-deformed) geometry? Infantry and other animated
characters do; vehicles and structures are built from rigid sub-meshes. Only LOD 0 is checked - that
is the LOD the shadow system fetches its live meshes from. */
static Bool hasSkinnedGeometry(RenderObjClass *robj)
{
	if (robj == nullptr || robj->Class_ID() != RenderObjClass::CLASSID_HLOD)
		return FALSE;

	HLodClass *hlod = (HLodClass *)robj;

	for (Int i = 0; i < hlod->Get_Lod_Model_Count(0); i++)
	{
		RenderObjClass *lodModel = hlod->Peek_Lod_Model(0, i);

		if (lodModel && lodModel->Class_ID() == RenderObjClass::CLASSID_MESH &&
				((MeshClass *)lodModel)->Peek_Model()->Get_Flag(MeshGeometryClass::SKIN))
			return TRUE;
	}

	return FALSE;
}

/** Infantry ship with a flat blob decal because the old shadow system refused to build a volume out
of a skinned mesh. It can now, so give them a real cast shadow that follows the pose. Returns TRUE
when the type was changed, so the caller can fall back if no volume geometry could be built. */
static Bool promoteSkinShadowToVolume(RenderObjClass *robj, Shadow::ShadowTypeInfo *shadowInfo)
{
	if (shadowInfo->m_type != SHADOW_DECAL ||
			!TheGlobalData || !TheGlobalData->m_useShadowVolumes || !TheGlobalData->isUseShadowVolumesForSkins() ||
			!hasSkinnedGeometry(robj))
		return FALSE;

	shadowInfo->m_type = SHADOW_VOLUME;
	// m_sizeX is the decal's width for a decal but the sun's elevation angle for a volume -
	// feeding the decal size through would clamp the shadow to a nonsense length.
	shadowInfo->m_sizeX = 0.0f;
	shadowInfo->m_sizeY = 0.0f;
	return TRUE;
}

/** Fill in the shadow this template asks for. A template that asks for nothing still gets one if it
is a projectile: a missile or a bomb with no shadow slides over the ground with nothing tying it to
the terrain. There can be dozens in the air at once, so it is always the cheap projected blob and
never a volume; a zero decal size makes addShadow take the size from the model's own bounding box.
Returns FALSE when this drawable gets no shadow at all. */
// GeneralsX @feature Olcay Seygan / Ilyas Akin 08/10/2026 Object-tree model shadow casting via W3DTreeBuffer
/** Maps place trees in two ways: the map's own terrain data puts thousands of them into the tree
	buffer, batched together and drawn in one go.  A map designer who wanted one tree somewhere by
	itself dropped an object there instead: a palm in the desert, an oak in a town, a shrub in a yard.
	Those are full game objects, and Golden Oasis has 278 palms placed that way.  The code that lays a
	tree's triangles on the ground has nothing of theirs to lay, and all they ever had was the round
	decal their template asks for.  The tree buffer takes their meshes over instead.

	The test is the template's own words: shrubbery, fixed in place, asking for a decal. */
static Bool wantsModelShadow(const ThingTemplate *tmplate)
{
	return tmplate->getShadowType() == SHADOW_DECAL &&
			TheGlobalData &&
			TheGlobalData->isShadowsForProps() &&
			(TheGlobalData->m_useShadowDecals || TheGlobalData->m_useShadowVolumes) &&
			tmplate->isKindOf(KINDOF_SHRUBBERY) &&
			tmplate->isKindOf(KINDOF_IMMOBILE);
}

/** Hand this model's shadow to the tree buffer, and say whether it took it. */
Bool W3DModelDraw::registerModelShadow(void)
{
	unregisterModelShadow();

	Drawable *draw = getDrawable();
	if (draw == nullptr || m_renderObject == nullptr || TheTerrainRenderObject == nullptr)
		return FALSE;

	const ThingTemplate *tmplate = draw->getTemplate();
	if (tmplate == nullptr || !wantsModelShadow(tmplate))
		return FALSE;

	m_hasModelShadow = TheTerrainRenderObject->addModelShadow(draw->getID(), m_renderObject);
	return m_hasModelShadow;
}

/** Take it back: the model is changing, or the drawable is going away. */
void W3DModelDraw::unregisterModelShadow(void)
{
	if (!m_hasModelShadow)
		return;
	m_hasModelShadow = FALSE;
	Drawable *draw = getDrawable();
	if (draw && TheTerrainRenderObject)
		TheTerrainRenderObject->removeModelShadow(draw->getID());
}

/** Fill in the shadow this template asks for. A template that asks for nothing still gets one if it
is a projectile: a missile or a bomb with no shadow slides over the ground with nothing tying it to
the terrain. There can be dozens in the air at once, so it is always the cheap projected blob and
never a volume; a zero decal size makes addShadow take the size from the model's own bounding box.
Props with no shadows (fences, rubbish, shrubbery) get volume shadows (or decal fallback).
Returns FALSE when this drawable gets no shadow at all. */
static Bool fillShadowInfoFromTemplate(const ThingTemplate *tmplate, Shadow::ShadowTypeInfo *shadowInfo, Bool allowPropVolume = TRUE)
{
	if (tmplate->getShadowType() == SHADOW_NONE)
	{
		const Bool prop = TheGlobalData && TheGlobalData->m_shadowsForProps && tmplate->isKindOf(KINDOF_IMMOBILE) &&
							!tmplate->isKindOf(KINDOF_PROJECTILE);

		if (prop && allowPropVolume && TheGlobalData->m_useShadowVolumes)
		{
			shadowInfo->m_ShadowName[0] = 0;
			shadowInfo->allowUpdates = FALSE;
			shadowInfo->allowWorldAlign = TRUE;
			shadowInfo->m_type = SHADOW_VOLUME;
			shadowInfo->m_sizeX = 0.0f;
			shadowInfo->m_sizeY = 0.0f;
			shadowInfo->m_offsetX = 0.0f;
			shadowInfo->m_offsetY = 0.0f;
			return TRUE;
		}

		if (!prop && (!TheGlobalData || !TheGlobalData->isShadowsForProjectiles() || !tmplate->isKindOf(KINDOF_PROJECTILE)))
			return FALSE;

		// Most of these name no texture of their own, so ask for the round blob a sphere gets
		strlcpy(shadowInfo->m_ShadowName, tmplate->getShadowTextureName().isEmpty() ? "shadow" : tmplate->getShadowTextureName().str(), ARRAY_SIZE(shadowInfo->m_ShadowName));
		shadowInfo->allowUpdates = FALSE;
		shadowInfo->allowWorldAlign = TRUE;
		shadowInfo->m_type = SHADOW_DECAL;
		shadowInfo->m_sizeX = 0.0f;
		shadowInfo->m_sizeY = 0.0f;
		shadowInfo->m_offsetX = 0.0f;
		shadowInfo->m_offsetY = 0.0f;
		return TRUE;
	}

	strlcpy(shadowInfo->m_ShadowName, tmplate->getShadowTextureName().str(), ARRAY_SIZE(shadowInfo->m_ShadowName));
	DEBUG_ASSERTCRASH(shadowInfo->m_ShadowName[0] != '\0', ("this should be validated in ThingTemplate now"));
	shadowInfo->allowUpdates = FALSE;
	shadowInfo->allowWorldAlign = TRUE;
	shadowInfo->m_type = (ShadowType)tmplate->getShadowType();
	shadowInfo->m_sizeX = tmplate->getShadowSizeX();
	shadowInfo->m_sizeY = tmplate->getShadowSizeY();
	shadowInfo->m_offsetX = tmplate->getShadowOffsetX();
	shadowInfo->m_offsetY = tmplate->getShadowOffsetY();
	return TRUE;
}

/** Create shadow resources if not already present. This is used to dynamically enable/disable shadows by the options screen*/
void W3DModelDraw::allocateShadows()
{
	Drawable *draw = getDrawable();
	const ThingTemplate *tmplate = draw ? draw->getTemplate() : nullptr;
	if (!tmplate)
		return;

	// Check if we don't already have a shadow but need one for this type of model.
	// A tree the buffer casts for us wants no decal of its own under it.
	Shadow::ShadowTypeInfo shadowInfo;
	if (!registerModelShadow() &&
			m_shadow == nullptr && m_renderObject && TheW3DShadowManager && fillShadowInfoFromTemplate(tmplate, &shadowInfo))
	{
		// a projectile's decal is ours rather than the template's - never trade it for a volume
		Bool promotedToVolume = tmplate->getShadowType() != SHADOW_NONE &&
								promoteSkinShadowToVolume(m_renderObject, &shadowInfo);
		// a prop we handed a volume the template never asked for falls back the same way
		if (tmplate->getShadowType() == SHADOW_NONE && shadowInfo.m_type == SHADOW_VOLUME)
			promotedToVolume = TRUE;

		m_shadow = TheW3DShadowManager->addShadow(m_renderObject, &shadowInfo, draw);

		if (m_shadow == nullptr && promotedToVolume)
		{	// no usable shadow geometry in this model - fall back to the decal the template asked for
			fillShadowInfoFromTemplate(tmplate, &shadowInfo, FALSE);
			m_shadow = TheW3DShadowManager->addShadow(m_renderObject, &shadowInfo, draw);
		}

		if (m_shadow)
		{	m_shadow->enableShadowInvisible(m_fullyObscuredByShroud);
			if (m_renderObject->Is_Hidden() || !m_shadowEnabled)
				m_shadow->enableShadowRender(FALSE);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::setShadowsEnabled(Bool enable)
{
	if (m_shadow)
		m_shadow->enableShadowRender(enable);
	m_shadowEnabled = enable;
}

/**collect some stats about the rendering cost of this draw module */
#if defined(RTS_DEBUG)
void W3DModelDraw::getRenderCost(RenderCost & rc) const
{
	getRenderCostRecursive(rc,m_renderObject);
	if (m_shadow)
		m_shadow->getRenderCost(rc);
}
#endif //RTS_DEBUG


/**recurse through sub-objs to collect stats about the rendering cost of this draw module */
#if defined(RTS_DEBUG)
void W3DModelDraw::getRenderCostRecursive(RenderCost & rc,RenderObjClass * robj) const
{
	if (robj == nullptr) return;

	// recurse through sub-objects
	for (int i=0; i<robj->Get_Num_Sub_Objects(); i++) {
		RenderObjClass * sub_obj = robj->Get_Sub_Object(i);
		getRenderCostRecursive(rc,sub_obj);
		REF_PTR_RELEASE(sub_obj);
	}

	// Only consider visible sub-objects.  Some vehicles have hidden headlight cones for example
	// that are not normally rendered.
	if (robj->Is_Not_Hidden_At_All()) {

		// collect stats from meshes
		if (robj->Class_ID() == RenderObjClass::CLASSID_MESH) {
			MeshClass * mesh = (MeshClass*)robj;
			MeshModelClass * model = mesh->Peek_Model();
			if (model != nullptr)
			{	if (model->Get_Flag(MeshGeometryClass::SORT))
					rc.addSortedMeshes(1);
				if (model->Get_Flag(MeshGeometryClass::SKIN))
					rc.addSkinMeshes(1);
			}

			rc.addDrawCalls(mesh->Get_Draw_Call_Count());
		}

		// collect bone stats.
		const HTreeClass * htree = robj->Get_HTree();
		if (htree != nullptr) {
			rc.addBones(htree->Num_Pivots());
		}
	}
}
#endif //RTS_DEBUG

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::setFullyObscuredByShroud(Bool fullyObscured)
{
	if (m_fullyObscuredByShroud != fullyObscured)
	{
		m_fullyObscuredByShroud = fullyObscured;

		if (m_shadow)
			m_shadow->enableShadowInvisible(m_fullyObscuredByShroud);
		if (m_terrainDecal)
			m_terrainDecal->enableShadowInvisible(m_fullyObscuredByShroud);
		if (m_airGroundIndicator)
			m_airGroundIndicator->enableShadowInvisible(m_fullyObscuredByShroud);

		doStartOrStopParticleSys();
	}
}

//-------------------------------------------------------------------------------------------------
static Bool isAnimationComplete(RenderObjClass* r)
{
	if (r && r->Class_ID() == RenderObjClass::CLASSID_HLOD)
	{
		HLodClass *hlod = (HLodClass*)r;
		return hlod->Is_Animation_Complete();
	}

	return true;
}

static UnsignedInt uaScatter(UnsignedInt a, UnsignedInt b)
{
	UnsignedInt h = a * 2654435761u ^ (b + 0x9e3779b9u) * 2246822519u;
	h ^= h >> 15;
	h *= 2654435761u;
	return h ^ (h >> 13);
}

/// UA build: men and machines are drawn larger than they are made, see UAMenSize.h
static void uaEnlarge(RenderObjClass *model, Real size)
{
	HTreeClass *tree = size != 1.0f && model ? const_cast<HTreeClass *>(model->Get_HTree()) : nullptr;
	if (!tree)
		return;
	tree->UA_Set_Size(size);
	model->Set_ObjectScale(size);						// for its sphere, and for the light on the parts
	for (Int i = 0; i < model->Get_Num_Sub_Objects(); ++i)
		if (RenderObjClass *part = model->Get_Sub_Object(i))
		{
			part->Set_ObjectScale(size);
			part->Release_Ref();
		}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::adjustAnimSpeedToMovementSpeed()
{
	if (m_uaPose % 1000 != UAPOSE_NONE)		// UA build: this clip has its own speed
		return;

	// if the cur animation has a "distance covered" number, try to throttle
	// the animation rate to match our actual speed.
	Real dist = getCurAnimDistanceCovered() * m_uaRounds;
	if (m_uaRounds > 1.0f)			// his own tempo, up to 4 % quicker or slower than the next man: a squad falls out of step by itself
		dist *= 0.96f + 0.08f * (Real)(uaScatter((UnsignedInt)getDrawable()->getID(), 11) % 1000) / 999.0f;
	if (dist > 0.0f)
	{
		const Object *obj = getDrawable()->getObject();
		if (obj)
		{
			const PhysicsBehavior* physics = obj->getPhysics();
			if (physics)
			{
				Real speed = physics->getVelocityMagnitude();	// in dist/frame
				if (speed > 0.0f)
				{
					// if distance-covered is specified for this anim, adjust the frame rate
					// so it appears to sync with our unit speed
					Real desiredDurationInMsec = dist / speed * MSEC_PER_LOGICFRAME_REAL;
					setCurAnimDurationInMsec(desiredDurationInMsec);
				}
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::adjustTransformMtx(Matrix3D& mtx) const
{
	const W3DModelDrawModuleData* d = getW3DModelDrawModuleData();

#ifdef CACHE_ATTACH_BONE
	const Vector3* offset = d->getAttachToDrawableBoneOffset(getDrawable());
	if (offset)
	{
		Vector3 tmp = mtx.Rotate_Vector(*offset) * UADrawn_size(getDrawable());
		mtx.Adjust_X_Translation(tmp.X);
		mtx.Adjust_Y_Translation(tmp.Y);
		mtx.Adjust_Z_Translation(tmp.Z);
	}
#else
	if (d->m_attachToDrawableBone.isNotEmpty())
	{
		// override the mtx in this case. yes, call drawable, since the bone in question is
		// likely to be in another module!
		Matrix3D boneMtx;
		if (getDrawable()->getCurrentWorldspaceClientBonePositions(d->m_attachToDrawableBone.str(), boneMtx))
		{
			mtx = boneMtx;
		}
		else
		{
			DEBUG_LOG(("m_attachToDrawableBone %s not found",getW3DModelDrawModuleData()->m_attachToDrawableBone.str()));
		}
	}
#endif

	if (m_curState->m_flags & (1<<ADJUST_HEIGHT_BY_CONSTRUCTION_PERCENT))
	{
		const Object *obj = getDrawable()->getObject();
		if (obj)
		{
			Real pct = obj->getConstructionPercent();
			// UA: a building with an animation of its own work stays in its place, see uaUpdateStages()
			const Bool inStages = m_curState->m_mode == RenderObjClass::ANIM_MODE_MANUAL && m_renderObject && m_renderObject->Peek_Animation();
			if (!inStages && pct >= 0.0f)
			{
				Real height = obj->getGeometryInfo().getMaxHeightAbovePosition();
				mtx.Translate_Z(-height + (height * pct / 100.0f));
			}
		}
	}
}

static Int uaPostOf(const Object* obj);		// UA build: below, beside adjustAnimation
static Int uaPoseOf(const Drawable* draw, Real* rate);
static Int uaGaitOf(const Object* obj);

/// UA build: at the edge of his cover he comes out to fire and goes back until the next shot
/// (RISES and DUCKS: on the way there, with clips recorded from people, tools/tactics/peek.py; a soldier without them flows from pose to pose)
enum { UAPEEK_STANDS = 2000, UAPEEK_RISES = 2500, UAPEEK_KNEELS = 3000, UAPEEK_HIDES = 4000, UAPEEK_DUCKS = 4500, UAPEEK_END = 5000 };
static const UnsignedInt UAPEEK_RISE = 13, UAPEEK_DUCK = 14;		// frames of these clips
static inline Bool uaIsUpright(Int pose) { return pose == 0 || pose == UAPEEK_STANDS; }
static inline Bool uaIsPeek(Int pose) { return pose >= UAPEEK_STANDS && pose < UAPEEK_END; }
static inline Bool uaIsHidden(Int pose) { return pose >= UAPEEK_HIDES && pose < UAPEEK_END; }

//-------------------------------------------------------------------------------------------------
// UA build: a man has weight. A second point follows his speed on a spring; as long as it is behind he leans into the start and into the
// turn, when he stops it overtakes him and he leans back and comes to rest. Drawing only.
//-------------------------------------------------------------------------------------------------
void W3DModelDraw::uaLean(Matrix3D& mtx)
{
	const Object* obj = getDrawable()->getObject();
	if (obj == nullptr || !getDrawable()->isKindOf(KINDOF_INFANTRY) || obj->getPhysics() == nullptr || TheGameLogic == nullptr)
		return;

	const Real PULL = 0.055f, BRAKE = 0.25f;		// of the spring, for one logic frame
	const Real MOST = 0.20f;										// radians
	const Real now = (Real)TheGameLogic->getFrame() + TheFramePacer->getLogicFramePhase();
	const Real past = now - m_uaLeanAt;
	m_uaLeanAt = now;
	const Coord3D* v = obj->getPhysics()->getVelocity();
	const Bool own = uaIsUpright(m_uaPose) && !obj->isEffectivelyDead();		// thrown, wounded and kneeling men have movements of their own
	if (past < 0.0f || past > 15.0f || !own)
	{
		m_uaLeanV.Set(v->x, v->y);
		m_uaLeanA.Set(0.0f, 0.0f);
		return;
	}
	const Int steps = 1 + (Int)(past * 2.0f);
	const Real dt = past / steps;
	for (Int i = 0; i < steps; ++i)
	{
		m_uaLeanA.X += (PULL * (v->x - m_uaLeanV.X) - BRAKE * m_uaLeanA.X) * dt;
		m_uaLeanA.Y += (PULL * (v->y - m_uaLeanV.Y) - BRAKE * m_uaLeanA.Y) * dt;
		m_uaLeanV.X += m_uaLeanA.X * dt;
		m_uaLeanV.Y += m_uaLeanA.Y * dt;
	}
	const Real x = v->x - m_uaLeanV.X, y = v->y - m_uaLeanV.Y, size = WWMath::Sqrtf(x * x + y * y);
	const Real USUAL = 0.7f;										// speed of a man on foot, units a frame
	const Real push = MOST * min(1.0f, size / USUAL) / max(size, 0.001f);
	// up a slope he bends into it, down he holds back
	const Real speed = WWMath::Sqrtf(v->x * v->x + v->y * v->y);
	const Real climb = speed > 0.05f ? 0.4f * WWMath::Atan((m_uaSlope.X * v->x + m_uaSlope.Y * v->y) / speed) / speed : 0.0f;
	const Real ax = push * x + climb * v->x, ay = push * y + climb * v->y;
	const Real lean = min(0.32f, WWMath::Sqrtf(ax * ax + ay * ay));
	if (lean < 0.004f)
		return;
	const Real way = WWMath::Atan2f(ay, ax) - mtx.Get_Z_Rotation();
	mtx.Rotate_Z(way);
	mtx.Rotate_Y(lean);
	mtx.Rotate_Z(-way);
}

static HAnimClass* uaClipOf(const AsciiString& name, const char* tail);

/// UA build: in the match a man turns round within two or three frames, in the picture he needs a third of a second for it
void W3DModelDraw::uaTurn(Matrix3D& mtx)
{
	const Object* obj = getDrawable()->getObject();
	if (obj == nullptr || !getDrawable()->isKindOf(KINDOF_INFANTRY))
		return;
	const Real now = (Real)TheGameLogic->getFrame() + TheFramePacer->getLogicFramePhase();
	const Real past = now - m_uaYawAt, yaw = mtx.Get_Z_Rotation();
	m_uaYawAt = now;
	if (past < 0.0f || past > 15.0f || !uaIsUpright(m_uaPose) || obj->isEffectivelyDead())
	{
		m_uaYaw = yaw;
		return;
	}
	const Real MOST = 0.27f;			// radians in a frame of the logic
	const Real left = stdAngleDiff(yaw, m_uaYaw);
	const Real step = left * (1.0f - (Real)pow(0.72, past));
	m_uaYaw = normalizeAngle(m_uaYaw + max(-MOST * past, min(MOST * past, step)));
	mtx.Rotate_Z(stdAngleDiff(m_uaYaw, yaw));
}

/// UA build: has this soldier the recorded clips for coming out of cover?
Bool W3DModelDraw::uaPeekClips() const
{
	if (m_curState == nullptr || m_whichAnimInCurState < 0 || m_whichAnimInCurState >= (Int)m_curState->m_animations.size())
		return FALSE;
	HAnimClass* clip = uaClipOf(m_curState->m_animations[m_whichAnimInCurState].getName(), "PKU");
	const Bool has = clip != nullptr;
	REF_PTR_RELEASE(clip);
	return has;
}

/// UA build: the step out of his cover and back, and the lean to that side
void W3DModelDraw::uaPeek(Matrix3D& mtx)
{
	const Object* obj = getDrawable()->getObject();
	if (obj == nullptr || m_renderObject == nullptr || m_renderObject->Class_ID() != RenderObjClass::CLASSID_HLOD || !getDrawable()->isKindOf(KINDOF_INFANTRY))
		return;
	const Real now = (Real)TheGameLogic->getFrame() + TheFramePacer->getLogicFramePhase();
	const Real past = now - m_uaPeekAt;
	m_uaPeekAt = now;
	Real shift = 0.0f, lean = 0.0f;
	UACoverPeek how;
	if (uaIsPeek(m_uaPose) && UACover_peek(obj, &how))
	{
		const Real STEPS = 1.5f;		// so far his own step in the clip takes him
		const Bool clips = uaPeekClips();
		shift = uaIsHidden(m_uaPose) ? how.in : how.out - (clips && m_uaPose < UAPEEK_KNEELS ? STEPS * how.side : 0.0f);
		lean = m_uaPose == UAPEEK_STANDS && !clips ? 1.0f * how.side : m_uaPose == UAPEEK_KNEELS ? 0.7f * how.side : 0.0f;
		m_uaPeekLeft.Set(-how.y, how.x);
	}
	if (past < 0.0f || past > 15.0f)
	{
		m_uaPeekShift = shift;
		m_uaPeekLean = lean;
	}
	else
	{
		m_uaPeekShift += (shift - m_uaPeekShift) * (1.0f - (Real)pow(0.76, past));
		m_uaPeekLean += (lean - m_uaPeekLean) * (1.0f - (Real)pow(0.72, past));
	}
	if (fabs(m_uaPeekShift) < 0.02f && fabs(m_uaPeekLean) < 0.02f)
	{
		m_uaPeekShift = m_uaPeekLean = 0.0f;
		((HLodClass*)m_renderObject)->UA_Sway(0.0f);
		return;
	}
	const Real SWAY = 0.26f;			// radians of the upper body
	((HLodClass*)m_renderObject)->UA_Sway(SWAY * m_uaPeekLean);
	const Vector3 from = mtx.Get_Translation();
	const Vector3 to(from.X + m_uaPeekLeft.X * m_uaPeekShift, from.Y + m_uaPeekLeft.Y * m_uaPeekShift, from.Z);
	const Real rise = TheTerrainLogic->getGroundHeight(to.X, to.Y) - TheTerrainLogic->getGroundHeight(from.X, from.Y);
	mtx.Set_Translation(Vector3(to.X, to.Y, from.Z + max(-2.0f, min(2.0f, rise))));
}

//-------------------------------------------------------------------------------------------------
// UA build: legs and arms of a man are two things. The feet stand on the ground, on a slope and under a leaning body too; on the way to
// his target he runs with the weapon raised, and after a fight he changes the magazine while he runs. Only looks at the match.
//-------------------------------------------------------------------------------------------------
void W3DModelDraw::uaBody(const Matrix3D& at, Bool limbs)
{
	const Object* obj = getDrawable()->getObject();
	if (obj == nullptr || m_renderObject == nullptr || m_renderObject->Class_ID() != RenderObjClass::CLASSID_HLOD || !getDrawable()->isKindOf(KINDOF_INFANTRY))
		return;
	HLodClass* model = (HLodClass*)m_renderObject;

	const Real now = (Real)TheGameLogic->getFrame() + TheFramePacer->getLogicFramePhase();
	const Real past = now - m_uaBodyAt;
	const Bool fresh = past < 0.0f || past > 15.0f;
	m_uaBodyAt = now;

	const Bool own = !limbs && uaIsUpright(m_uaPose) && m_uaPost == 0 && !obj->isEffectivelyDead() && obj->getContainedBy() == nullptr;
	const Vector3 place = at.Get_Translation();
	Coord3D normal;
	const Real ground = own ? TheTerrainLogic->getGroundHeight(place.X, place.Y, &normal) : 0.0f;
	if (own && fabs(place.Z - ground) < 3.0f && normal.z > 0.4f)
	{
		const Vector2 rise(-normal.x / normal.z, -normal.y / normal.z);
		const Real part = fresh ? 1.0f : min(1.0f, past * 0.15f);
		m_uaSlope += (rise - m_uaSlope) * part;
		Matrix3D upright(true);
		upright.Rotate_Z(at.Get_Z_Rotation());
		upright.Set_Translation(place);
		model->UA_Ground(&upright, m_uaSlope);
	}
	else
	{
		m_uaSlope.Set(0.0f, 0.0f);
		model->UA_Ground(nullptr, m_uaSlope);
	}

	const Bool runs = own && getDrawable()->getModelConditionFlags().test(MODELCONDITION_MOVING) && m_curState != nullptr && m_whichAnimInCurState != -1;
	Int wish = 0;
	if (runs)
	{
		const AIUpdateInterface* ai = obj->getAI();
		const Object* victim = ai ? ai->getCurrentVictim() : nullptr;
		const Weapon* weapon = obj->getCurrentWeapon();
		if (victim != nullptr && weapon != nullptr)
		{
			const Real dx = victim->getPosition()->x - place.X, dy = victim->getPosition()->y - place.Y, near_ = 1.12f * weapon->getAttackRange(obj);
			const Vector3 front = at.Get_X_Vector();
			if (dx * dx + dy * dy < near_ * near_ && dx * front.X + dy * front.Y > 0.8f * WWMath::Sqrtf(dx * dx + dy * dy))
				wish = 1;
		}
		const UnsignedInt shot = obj->getLastShotFiredFrame(), frame = TheGameLogic->getFrame();
		if (wish == 0 && shot != 0 && shot != m_uaLoadedFor && frame > shot + 20 && frame < shot + 240)
			wish = 2;
	}
	const Real LOADING = 66.0f;			// frames of the clip
	const Bool loading = m_uaArms == 2 && runs && now - m_uaArmsSince < LOADING - 8.0f;
	if (fresh)
		m_uaArmsShare = 0.0f;
	if (m_uaArmsShare <= 0.0f && wish != m_uaArms && !loading)
	{
		m_uaArms = wish;
		m_uaArmsSince = now;
		if (wish == 2)
			m_uaLoadedFor = obj->getLastShotFiredFrame();
	}
	const Bool shown = m_uaArms != 0 && (loading || m_uaArms == wish);
	m_uaArmsShare = max(0.0f, min(1.0f, m_uaArmsShare + (fresh ? 0.0f : past) * (shown ? 0.11f : -0.09f)));
	HAnimClass* clip = nullptr;
	if (m_uaArmsShare > 0.0f && m_curState != nullptr && m_whichAnimInCurState != -1)
		clip = uaClipOf(m_curState->m_animations[m_whichAnimInCurState].getName(), m_uaArms == 2 ? "RLD" : "AIM");
	if (clip == nullptr)
	{
		m_uaArmsShare = 0.0f;
		model->UA_Layer(nullptr, 0.0f, 0.0f);
		return;
	}
	const Int last = max(1, clip->Get_Num_Frames() - 1);
	const Real frame = m_uaArms == 2 ? min((Real)last, now - m_uaArmsSince) : (Real)fmod(now - m_uaArmsSince, (Real)last);
	const Real k = m_uaArmsShare;
	model->UA_Layer(clip, frame, k * k * (3.0f - 2.0f * k));
	REF_PTR_RELEASE(clip);
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::doDrawModule(const Matrix3D* transformMtx)
{
	// update whether or not we should be animating.
	setPauseAnimation( !getDrawable()->getShouldAnimate(getW3DModelDrawModuleData()->m_animationsRequirePower) );

	Matrix3D scaledTransform;
	if (getDrawable()->getInstanceScale() != 1.0f)
	{
		// do custom scaling of the W3D model.
		scaledTransform = *transformMtx;
		scaledTransform.Scale(getDrawable()->getInstanceScale());
		transformMtx = &scaledTransform;
		if (m_renderObject)
			m_renderObject->Set_ObjectScale(getDrawable()->getInstanceScale());
	}

	if (isAnimationComplete(m_renderObject))
	{
		if (m_curState != nullptr && m_nextState != nullptr)
		{
			//DEBUG_LOG(("transition %s is complete",m_curState->m_description.str()));
			const ModelConditionInfo* nextState = m_nextState;
			UnsignedInt nextDuration = m_nextStateAnimLoopDuration;
			m_nextState = nullptr;
			m_nextStateAnimLoopDuration = NO_NEXT_DURATION;
			setModelState(nextState);
			if (nextDuration != NO_NEXT_DURATION)
			{
				//DEBUG_LOG(("restoring pending duration of %d frames",nextDuration));
				setAnimationLoopDuration(nextDuration);
			}
		}

		if (m_renderObject &&
					m_curState != nullptr &&
					m_whichAnimInCurState != -1)
		{
			if (m_curState->m_animations[m_whichAnimInCurState].isIdleAnim())
			{
				//DEBUG_LOG(("randomly switching to new idle state!"));

				// state hasn't changed, if it's been awhile, switch the idle anim
				// (yes, that's right: pass curState for prevState)
				adjustAnimation(m_curState, -1.0);
			}
			else if (testFlagBit(m_curState->m_flags, RESTART_ANIM_WHEN_COMPLETE))
			{
				adjustAnimation(m_curState, -1.0);
			}
		}
	}

	// UA build: he begins to dig or his trench is ready, that does not wait for the end of the clip
	if (m_renderObject && m_curState != nullptr && m_whichAnimInCurState != -1 &&
			m_curState->m_animations[m_whichAnimInCurState].isIdleAnim() && getDrawable()->isKindOf(KINDOF_INFANTRY) &&
			uaPostOf(getDrawable()->getObject()) != m_uaPost)
	{
		adjustAnimation(m_curState, -1.0);
	}
	// nor does an explosion, a wounded comrade or the kneeling behind cover
	Real uaRate;
	if (m_renderObject && m_curState != nullptr && uaPoseNow(&uaRate) != m_uaPose)
	{
		adjustAnimation(m_curState, -1.0);
	}
	else if (m_renderObject && (m_uaPose == UAPOSE_DRAGS || m_uaPose == UAPOSE_DRAGGED) && m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD)
		((HLodClass*)m_renderObject)->Set_Animation_Frame_Rate_Multiplier(uaRate);		// their steps follow the way

	// nor does the fire he comes under or leaves while he runs
	else if (m_renderObject && m_curState != nullptr && m_whichAnimInCurState != -1 && m_uaPose == 0 &&
			m_curState->m_animations[m_whichAnimInCurState].getDistanceCovered() > 0.0f && getDrawable()->isKindOf(KINDOF_INFANTRY) &&
			uaGaitOf(getDrawable()->getObject()) != m_uaGait)
	{
		adjustAnimation(m_curState, -1.0);
	}

	adjustAnimSpeedToMovementSpeed();
	uaUpdateStages();

	// set our position in the render object to our position of the drawable
	if (m_renderObject)
	{
		Matrix3D mtx = *transformMtx;
		adjustTransformMtx(mtx);
		// UA build: men thrown by an explosion have a body of points; all others stand, turn and lean
		Bool limbs = FALSE;
		if (getDrawable()->isKindOf(KINDOF_INFANTRY) && getDrawable()->getObject() != nullptr)
		{
			UABlastThrow thrown;
			limbs = UALimbs_show(getDrawable()->getObject(), m_renderObject, mtx);
			if (!limbs && UABlast_limbs(getDrawable()->getObject(), &thrown))
				UABlast_arc(getDrawable()->getObject(), &mtx);
		}
		if (!limbs)
			uaTurn(mtx);
		uaPeek(mtx);
		const Matrix3D upright = mtx;
		if (!limbs)
			uaLean(mtx);
		uaBody(upright, limbs);
		uaRock(mtx);
		m_renderObject->Set_Transform(mtx);
	}

	handleClientTurretPositioning();
	recalcBonesForClientParticleSystems();

  const W3DModelDrawModuleData *modData = getW3DModelDrawModuleData();
  if ( modData->m_particlesAttachedToAnimatedBones )
    updateBonesForClientParticleSystems();// LORENZEN ADDED THIS
                                          // IT REPOSITIONS PARTICLESYSTEMS TO TSTAY IN SYNC WITH ANIMATED BONES

  handleClientRecoil();

  updateHeadlightDynamicLight();
  updateAirGroundIndicator();
  uaUpdateCage();
  uaUpdateRotors();
  uaUpdateBaseLife();
  uaUpdateWhips();
  uaUpdateJammer();
  uaUpdateSpade();
  if (m_renderObject && getDrawable()->isKindOf(KINDOF_INFANTRY))
  {
    UATourniquetDraw_show(getDrawable()->getObject(), m_renderObject, getDrawable()->getScale());
    UADroneGunDraw_show(getDrawable()->getObject(), m_renderObject, getDrawable()->getScale());
  }
  if (m_renderObject && !m_fullyObscuredByShroud && getDrawable()->getObject() && getDrawable()->isKindOf(KINDOF_IMMOBILE))
    UADigDraw_shape(getDrawable()->getObject(), m_renderObject);

}

//-------------------------------------------------------------------------------------------------
const ModelConditionInfo* W3DModelDraw::findTransitionForSig(TransitionSig sig) const
{
	const TransitionMap& transitionMap = getW3DModelDrawModuleData()->m_transitionMap;
	TransitionMap::const_iterator it = transitionMap.find(sig);
	if (it != transitionMap.end())
	{
		return &(*it).second;
	}
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
Real W3DModelDraw::getCurrentAnimFraction() const
{
	if (m_curState != nullptr &&
			isAnyMaintainFrameFlagSet(m_curState->m_flags) &&
			m_renderObject != nullptr &&
			m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD)
	{
		float framenum, dummy;
		int mode, numFrames;

		HLodClass* hlod = (HLodClass*)m_renderObject;
		/*HAnimClass* anim =*/ hlod->Peek_Animation_And_Info(framenum, numFrames, mode, dummy);
		if (framenum < 0.0)
			return 0.0;
		else if (framenum >= numFrames)
			return 1.0;
		else
			return (Real)framenum / ((Real)numFrames - 1);
	}
	else
	{
		return -1.0;
	}
}

//-------------------------------------------------------------------------------------------------
// UA build: soldiers move smoothly and not all alike. This is drawing only: it uses no random numbers of the game
// and nothing of the match asks which clip somebody shows.
//-------------------------------------------------------------------------------------------------
/// How many clips this movement has: "UASN_SKL.UASN_RUN" itself, then UASN_RUN2, UASN_RUN3 if the package holds them.
static Int uaVariants(const AsciiString& name)
{
	static std::map<AsciiString, Int> known;
	std::map<AsciiString, Int>::const_iterator it = known.find(name);
	if (it != known.end())
		return it->second;

	const Int most = 4;
	Int count = 1;
	while (count < most)
	{
		AsciiString next;
		next.format("%s%d", name.str(), count + 1);
		HAnimClass* handle = W3DDisplay::m_assetManager->Get_HAnim(next.str());
		if (handle == nullptr)
			break;
		REF_PTR_RELEASE(handle);
		++count;
	}
	known[name] = count;
	return count;
}

/// What the ground asks of a man without another task: 0 = nothing, 1 = he digs, 2 = he stands in his trench.
static Int uaPostOf(const Object* obj)
{
#ifdef UA_HAS_DIG
	if (obj)
	{
		if (UADig_left(obj) > 0)
			return 1;
		if (UADig_holds(obj))
			return 2;
	}
#endif
	return 0;
}

/// Clip of a post for the army of this man, from the name of his idle clip: "UASN_SKL.UASN_STA" gives "UASN_SKL.UASN_TRN".
static HAnimClass* uaPostClip(const AsciiString& idle, Int post)
{
	const char* tail = post ? strrchr(idle.str(), '_') : nullptr;
	if (tail == nullptr)
		return nullptr;
	AsciiString name;
	name.format("%.*s_%s", (Int)(tail - idle.str()), idle.str(), post == 1 ? "DIG" : "TRN");
	return W3DDisplay::m_assetManager->Get_HAnim(name.str());
}

/// Behind cover he kneels: "UASN_SKL.UASN_ATA" gives "UASN_SKL.UASN_KATA", every idle clip "UASN_SKL.UASN_KSTA" (tools/cover/kneel.py). Null: no such clip, he stands.
static HAnimClass* uaKneelClip(const AsciiString& name, Bool idle)
{
	const char* tail = strrchr(name.str(), '_');
	if (tail == nullptr)
		return nullptr;
	AsciiString low;
	low.format("%.*s_K%s", (Int)(tail - name.str()), name.str(), idle ? "STA" : tail + 1);
	static std::map<AsciiString, Bool> known;		// a missing clip is looked for once
	std::map<AsciiString, Bool>::const_iterator it = known.find(low);
	if (it != known.end() && !it->second)
		return nullptr;
	HAnimClass* handle = W3DDisplay::m_assetManager->Get_HAnim(low.str());
	known[low] = handle != nullptr;
	return handle;
}

/// What an explosion, a wound or cover asks of him: UAPose, and 1000 more if he kneels
static Int uaPoseOf(const Drawable* draw, Real* rate)
{
	*rate = 1.0f;
	const Object* obj = draw->getObject();
	if (obj == nullptr || !draw->isKindOf(KINDOF_INFANTRY))
		return 0;
	const UAPose pose = UABlast_pose(obj, rate);
	if (pose != UAPOSE_NONE)
		return pose;
	const UAPose way = UABoard_pose(obj, rate);
	if (way != UAPOSE_NONE)
		return way;
	return (UACover_kneels(obj) || UABlast_kneels(obj)) && !draw->getModelConditionFlags().test(MODELCONDITION_MOVING) && !draw->getModelConditionFlags().test(MODELCONDITION_DYING) ? 1000 : 0;
}

/// The same with the play at the edge of his cover: out for the shots, back for the pause between them. Only looks at the match, his place and
/// his protection there stay what they are.
Int W3DModelDraw::uaPoseNow(Real* rate)
{
	const Int pose = uaPoseOf(getDrawable(), rate);
	UACoverPeek how;
	const Object* obj = getDrawable()->getObject();
	if (pose != 1000 || !UACover_peek(obj, &how))
		return pose;

	const Bool clips = uaPeekClips();
	const UnsignedInt COMES = clips ? UAPEEK_RISE - 1 : 7, STAYS = 4;			// frames before a shot and after it
	const UnsignedInt LONG_PAUSE = clips ? 50 : 45, PAUSE = clips ? 28 : 24;	// in a long one he always hides, in a short one every second time
	const UnsignedInt LEAST = 10;								// out for less would be a twitch
	const UnsignedInt now = TheGameLogic->getFrame(), last = obj->getLastShotFiredFrame(), id = (UnsignedInt)obj->getID();
	const AIUpdateInterface* ai = obj->getAI();
	const Weapon* weapon = obj->getCurrentWeapon();
	Bool out;
	if (ai != nullptr && ai->getCurrentVictim() != nullptr && weapon != nullptr)
	{
		const UnsignedInt next = weapon->getPossibleNextShotFrame(), pause = next > last ? next - last : 0;
		if (pause >= PAUSE && last != m_uaPeekShot)
		{
			m_uaPeekShot = last;
			++m_uaPeekPauses;
		}
		out = pause < PAUSE || pause < LONG_PAUSE && (m_uaPeekPauses + id) % 2 != 0 || now + COMES >= next || now < last + STAYS;
	}
	else	// nobody to fire at: he looks out for a moment now and then
		out = (now + uaScatter(id, 5) % 150) % 150 < 40;
	const Bool wasOut = uaIsPeek(m_uaPose) && !uaIsHidden(m_uaPose);
	if (!out && wasOut && now >= m_uaPeekOut && now < m_uaPeekOut + LEAST)
		out = TRUE;
	const Bool low = how.side != 0 && uaScatter(id, 9) % 3 == 0;		// this one leans out on his knee
	if (!out)
	{
		if (wasOut)
			m_uaPeekIn = now;
		return clips && !low && (wasOut || m_uaPose == UAPEEK_DUCKS) && now < m_uaPeekIn + UAPEEK_DUCK ? UAPEEK_DUCKS : UAPEEK_HIDES;
	}
	if (!wasOut)
		m_uaPeekOut = now;
	if (low)
		return UAPEEK_KNEELS;
	return clips && (uaIsHidden(m_uaPose) || m_uaPose == 1000 || m_uaPose == UAPEEK_RISES) && now < m_uaPeekOut + UAPEEK_RISE ? UAPEEK_RISES : UAPEEK_STANDS;
}

/// How he runs: 0 upright, 1 bent, under fire, 2 badly wounded, one hand on the wound
static Int uaGaitOf(const Object* obj)
{
	const BodyModuleInterface* body = obj ? obj->getBodyModule() : nullptr;
	if (body && body->getHealth() < 0.4f * body->getMaxHealth())
		return 2;
	return UABlast_ducks(obj) || UADoorway_bent(obj) ? 1 : 0;
}

/// The clips of UAPose: the one of its own and, for soldiers who do not have it, an older one. First frame, rounds (or once), backwards.
struct UAPoseClip { const char* name; Int from; Bool rounds; const char* older; Int olderFrom; Bool olderBack; Real olderRate; };
static const UAPoseClip UA_POSE_CLIPS[UAPOSE_COUNT] =
{
	{ nullptr, 0, FALSE, nullptr, 0, FALSE, 1.0f },
	{ "BLB", 0, FALSE, "DTA", 0, FALSE, 1.6f }, { "BLF", 0, FALSE, "DTB", 0, FALSE, 1.6f },			// knocked off his feet
	{ "FLY", 0, TRUE, nullptr, 0, FALSE, 1.0f },
	{ "BLB", 10, FALSE, "DTA", 32, FALSE, 1.6f }, { "BLF", 10, FALSE, "DTB", 48, FALSE, 1.6f },		// down again
	{ "WLB", 0, TRUE, "LIE", 0, FALSE, 1.0f }, { "WLF", 0, TRUE, "DTB", 59, FALSE, 1.0f },
	{ "GUB", 0, FALSE, "DTA", 59, TRUE, 1.5f }, { "GUF", 0, FALSE, "DTB", 59, TRUE, 1.5f },
	{ "DTA", 0, FALSE, nullptr, 0, FALSE, 1.0f }, { "DRD", 0, TRUE, "LIE", 0, FALSE, 1.0f }, { "DRG", 0, TRUE, "RUN", 0, FALSE, 0.5f }, { "AID", 0, TRUE, "WRK", 0, FALSE, 1.0f },
	{ "LIE", 0, FALSE, nullptr, 0, FALSE, 1.0f }, { "DTB", 59, FALSE, nullptr, 0, FALSE, 1.0f },
	{ "DTB", 0, FALSE, nullptr, 0, FALSE, 1.0f }, { "CRW", 0, TRUE, "DTB", 59, FALSE, 1.0f },
	{ "TKE", 0, FALSE, "AID", 0, FALSE, 1.0f }, { "LFT", 0, FALSE, "LIE", 0, FALSE, 1.0f }, { "LET", 0, FALSE, "AID", 0, FALSE, 1.0f }, { "SET", 0, FALSE, "LIE", 0, FALSE, 1.0f },
	{ "RSE", 0, FALSE, nullptr, 0, FALSE, 1.0f }, { "TRT", 0, TRUE, "WLB", 0, FALSE, 1.0f }, { "SHO", 0, TRUE, "WLB", 0, FALSE, 1.0f },
	{ "RNC", 0, TRUE, "RUN", 0, FALSE, 0.5f }, { "STU", 0, FALSE, "RNC", 0, FALSE, 1.0f }, { "HOP", 5, FALSE, "RNC", 0, FALSE, 1.0f }, { "HOP", 0, FALSE, "RNC", 0, FALSE, 1.0f }, { "HOP", 0, FALSE, "RUN", 0, FALSE, 1.0f }, { "CLO", 0, FALSE, "RNC", 0, FALSE, 1.0f }
};

/// The way out of cover and back: a clip from recordings of people, played once
static Bool uaShowPeek(RenderObjClass* model, const AsciiString& anyClip, Int pose, Int side)
{
	if (pose != UAPEEK_RISES && pose != UAPEEK_DUCKS)
		return FALSE;
	HAnimClass* handle = uaClipOf(anyClip, pose == UAPEEK_DUCKS ? "DUK" : side > 0 ? "PKL" : side < 0 ? "PKR" : "PKU");
	if (handle == nullptr)
		return FALSE;
	const Bool lod = model->Class_ID() == RenderObjClass::CLASSID_HLOD;
	if (lod)
		((HLodClass*)model)->UA_Flow(pose == UAPEEK_DUCKS ? 260 : 160, FALSE);
	model->Set_Animation(handle, 0, RenderObjClass::ANIM_MODE_ONCE);
	REF_PTR_RELEASE(handle);
	if (lod)
		((HLodClass*)model)->Set_Animation_Frame_Rate_Multiplier(1.0f);
	return TRUE;
}

/// Leaning out to his left or right: "UASN_SKL.UASN_ATA" gives "UASN_SKL.UASN_LATA", every idle clip "UASN_SKL.UASN_LSTA"
static HAnimClass* uaOutClip(const AsciiString& name, Bool idle, Int side)
{
	const char* tail = strrchr(name.str(), '_');
	if (tail == nullptr || side == 0)
		return nullptr;
	AsciiString out;
	out.format("%s%s", side > 0 ? "L" : "R", idle ? "STA" : tail + 1);
	return uaClipOf(name, out.str());
}

static HAnimClass* uaClipOf(const AsciiString& name, const char* tail)
{
	const char* end = strrchr(name.str(), '_');
	if (end == nullptr || tail == nullptr)
		return nullptr;
	AsciiString full;
	full.format("%.*s_%s", (Int)(end - name.str()), name.str(), tail);
	static std::map<AsciiString, Bool> missing;		// is looked for once
	if (missing.count(full))
		return nullptr;
	HAnimClass* handle = W3DDisplay::m_assetManager->Get_HAnim(full.str());
	if (handle == nullptr)
		missing[full] = TRUE;
	return handle;
}

/// TRUE = he shows the clip of this pose, whatever the state of his model says
static Bool uaShowPose(RenderObjClass* model, const AsciiString& anyClip, Int pose, Int before, Real rate)
{
	if (pose <= UAPOSE_NONE || pose >= UAPOSE_COUNT)
		return FALSE;
	const UAPoseClip& p = UA_POSE_CLIPS[pose];
	HAnimClass* handle = uaClipOf(anyClip, p.name);
	const Bool own = handle != nullptr;
	if (!own)
		handle = uaClipOf(anyClip, p.older);
	if (handle == nullptr)
		return FALSE;
	const Bool back = !own && p.olderBack;
	const Int from = min(own ? p.from : p.olderFrom, handle->Get_Num_Frames() - 1);
	if (model->Class_ID() == RenderObjClass::CLASSID_HLOD)
	{
		// out of the somersault he comes with the turned body, there is nothing to flow from
		const Bool lands = before == UAPOSE_AIR;
		const Bool leaves = (before == UAPOSE_HITS_BACK || before == UAPOSE_HITS_FRONT) && pose >= UAPOSE_LIES_BACK && pose <= UAPOSE_RISES_FRONT;	// his limbs lie anyhow
		const Bool crawls = pose == UAPOSE_CRAWLS || before == UAPOSE_CRAWLS;
		const Bool over = (pose == UAPOSE_LIES_BACK || pose == UAPOSE_SHOOTS) && (before == UAPOSE_LIES_FRONT || before == UAPOSE_CRAWLS) || pose == UAPOSE_LIES_FRONT && (before == UAPOSE_LIES_BACK || before == UAPOSE_SHOOTS);		// UARescue turned him round, so he only rolls
		((HLodClass*)model)->UA_Flow(lands ? 0 : pose == UAPOSE_AIR || pose == UAPOSE_KNOCKED_BACK || pose == UAPOSE_KNOCKED_FRONT ? 90 : leaves || crawls && !over || !over && (pose == UAPOSE_SHOOTS || before == UAPOSE_SHOOTS) ? 420 : over ? 600 : pose == UAPOSE_TAKES || pose == UAPOSE_LIFTED ? 330 : 200, FALSE, over);
	}
	model->Set_Animation(handle, from, p.rounds ? RenderObjClass::ANIM_MODE_LOOP : back ? RenderObjClass::ANIM_MODE_ONCE_BACKWARDS : RenderObjClass::ANIM_MODE_ONCE);
	REF_PTR_RELEASE(handle);
	if (model->Class_ID() == RenderObjClass::CLASSID_HLOD)
		((HLodClass*)model)->Set_Animation_Frame_Rate_Multiplier(own ? rate : rate * p.olderRate);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::adjustAnimation(const ModelConditionInfo* prevState, Real prevAnimFraction)
{
	if (!m_curState)
		return;

	// if the current state has m_animations associated, do the right thing
	Int numAnims = m_curState->m_animations.size();
	if (numAnims > 0)
	{
		if (numAnims == 1)
		{
			m_whichAnimInCurState = 0;
		}
		else if (prevState == m_curState)
		{
			// select an idle anim different than the currently playing one
			Int animToAvoid = m_whichAnimInCurState;
			while (m_whichAnimInCurState == animToAvoid)
				m_whichAnimInCurState = GameClientRandomValue(0, numAnims-1);
		}
		else
		{
			m_whichAnimInCurState = GameClientRandomValue(0, numAnims-1);
		}

		const W3DAnimationInfo& animInfo = m_curState->m_animations[m_whichAnimInCurState];

		Real uaRate;
		const Int uaPose = uaPoseNow(&uaRate), uaBefore = m_uaPose;
		if (getenv("UA_PEEK") && uaPose != uaBefore && getDrawable()->getObject() && getDrawable()->isKindOf(KINDOF_INFANTRY))
		{
			const Weapon* w = getDrawable()->getObject()->getCurrentWeapon();
			fprintf(stderr, "[PEEK] frame %u man %d pose %d to %d, shot %u, next %u, victim %d, shift %.1f, clip %s\n", TheGameLogic->getFrame(), (Int)getDrawable()->getObject()->getID(), uaBefore, uaPose, getDrawable()->getObject()->getLastShotFiredFrame(), w ? w->getPossibleNextShotFrame() : 0, getDrawable()->getObject()->getAI() && getDrawable()->getObject()->getAI()->getCurrentVictim() ? 1 : 0, m_uaPeekShift, animInfo.getName().str());
		}
		m_uaPose = uaPose;
		// a new state of the model does not begin his fall again
		if (m_renderObject && uaPose != 0 && uaPose == uaBefore && uaPose < 1000 && m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD && ((HLodClass*)m_renderObject)->Peek_Animation() != nullptr)
			return;
		if (m_renderObject && uaShowPose(m_renderObject, animInfo.getName(), uaPose, uaBefore, uaRate))
			return;
		UACoverPeek uaEdge;
		uaEdge.side = 0;
		if (uaIsPeek(uaPose))
			UACover_peek(getDrawable()->getObject(), &uaEdge);
		if (m_renderObject && (uaPose == UAPEEK_RISES || uaPose == UAPEEK_DUCKS) && (uaPose == uaBefore || uaShowPeek(m_renderObject, animInfo.getName(), uaPose, uaEdge.side)))
			return;

		if (m_renderObject)
		{
			HAnimClass* animHandle = animInfo.getAnimHandle();	// note that this now returns an ADDREFED handle, which must be released by the caller!

			const Bool uaMan = getDrawable()->isKindOf(KINDOF_INFANTRY) && m_curState->m_mode != RenderObjClass::ANIM_MODE_MANUAL;
			const UnsignedInt uaId = (UnsignedInt)getDrawable()->getID();
			Bool uaPosted = false;		// he digs, stands in his trench or kneels behind cover
			Bool uaFresh = prevState != m_curState;		// he did something else until now
			const Bool uaRan = m_uaRounds > 1.0f;
			if (uaMan && animHandle)
			{
				HAnimClass* other = nullptr;
				if (animInfo.isIdleAnim())
				{
					const Int before = m_uaPost;
					m_uaPost = uaPostOf(getDrawable()->getObject());
					uaFresh = uaFresh || before != m_uaPost;
					other = uaPostClip(animInfo.getName(), m_uaPost);
					uaPosted = other != nullptr;
				}
				if (!uaPosted && (uaPose == 1000 || uaPose == UAPEEK_KNEELS || uaIsHidden(uaPose)))
				{
					other = uaKneelClip(animInfo.getName(), animInfo.isIdleAnim() || uaIsHidden(uaPose));
					uaPosted = other != nullptr;
				}
				if (!uaPosted && uaPose == UAPEEK_STANDS)
				{
					other = uaOutClip(animInfo.getName(), animInfo.isIdleAnim(), uaEdge.side);
					uaPosted = other != nullptr;
				}
				// a run: the long clip, four rounds of ground in which he looks about, "UASN_RUNL" for "UASN_RUN"; bent under fire
				AsciiString uaName = animInfo.getName();
				const Int uaRound = animHandle->Get_Num_Frames();
				const Bool uaRuns = !uaPosted && animInfo.getDistanceCovered() > 0.0f;
				m_uaRounds = 1.0f;
				if (uaRuns)
				{
					m_uaGait = uaGaitOf(getDrawable()->getObject());
					HAnimClass* longer = m_uaGait == 2 ? uaClipOf(uaName, "RNW") : nullptr;
					if (longer == nullptr && m_uaGait != 0)
						longer = uaClipOf(uaName, "RNC");
					uaPosted = longer != nullptr;
					if (longer == nullptr)
					{
						const char* tail = strrchr(uaName.str(), '_');
						AsciiString l;
						l.format("%sL", tail ? tail + 1 : "");
						longer = uaClipOf(uaName, l.str());
						if (longer)
							uaName.concat("L");
					}
					if (longer)
						other = longer;
				}
				const Int variants = uaPosted ? 1 : uaVariants(uaName);
				if (variants > 1)
				{
					// how a man stands and runs is his own and stays, or his feet would wander; how he falls is new every time
					const UnsignedInt what = animInfo.isIdleAnim() || animInfo.getDistanceCovered() > 0.0f ? 0 : ++m_uaClip;
					const Int which = uaScatter(uaId, what) % variants;
					if (which > 0)
					{
						AsciiString name;
						name.format("%s%d", uaName.str(), which + 1);
						REF_PTR_RELEASE(other);
						other = W3DDisplay::m_assetManager->Get_HAnim(name.str());
					}
				}
				if (other)
				{
					REF_PTR_RELEASE(animHandle);
					animHandle = other;
					if (uaRuns && uaRound > 0)
						m_uaRounds = max(1.0f, (Real)REAL_TO_INT(0.5f + (Real)animHandle->Get_Num_Frames() / uaRound));
				}
			}

			if (animHandle)
			{
				Int startFrame = 0;
				if (m_curState->m_mode == RenderObjClass::ANIM_MODE_ONCE_BACKWARDS ||
						m_curState->m_mode == RenderObjClass::ANIM_MODE_LOOP_BACKWARDS)
				{
					startFrame = animHandle->Get_Num_Frames()-1;
				}

				if (testFlagBit(m_curState->m_flags, RANDOMIZE_START_FRAME))
				{
					startFrame = GameClientRandomValue(0, animHandle->Get_Num_Frames()-1);
				}
				else if (testFlagBit(m_curState->m_flags, START_FRAME_FIRST))
				{
					startFrame = 0;
				}
				else if (testFlagBit(m_curState->m_flags, START_FRAME_LAST))
				{
					startFrame = animHandle->Get_Num_Frames()-1;
				}
				// order is important here: MAINTAIN_FRAME_ACROSS_STATES is overridden by the other bits, above.
				else if (isAnyMaintainFrameFlagSet(m_curState->m_flags) &&
						prevState &&
						prevState != m_curState &&
						isAnyMaintainFrameFlagSet(prevState->m_flags) &&
						isCommonMaintainFrameFlagSet(m_curState->m_flags, prevState->m_flags) &&
						prevAnimFraction >= 0.0)
				{
					startFrame = REAL_TO_INT(prevAnimFraction * animHandle->Get_Num_Frames()-1);
				}

				if (uaMan)
				{
					// somebody who comes to rest begins somewhere in the clip, so that a squad does not breathe in time
					if (animInfo.isIdleAnim() && uaFresh && m_curState->m_mode == RenderObjClass::ANIM_MODE_ONCE)
						startFrame = uaScatter(uaId, 7) % max(1, animHandle->Get_Num_Frames() * 3 / 4);
					// nor does it run in step; who already runs goes on with the step he is in
					if (animInfo.getDistanceCovered() > 0.0f && m_curState->m_mode == RenderObjClass::ANIM_MODE_LOOP)
					{
						const Int frames = max(1, animHandle->Get_Num_Frames());
						// anywhere in the clip, so that no two men who start together set their feet down together; the flow leads him in
						startFrame = (Int)(uaScatter(uaId, TheGameLogic->getFrame()) % frames);
						if (uaRan && m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD)
						{
							float at, speed;
							int mode, many;
							HAnimClass* shown = ((HLodClass*)m_renderObject)->Peek_Animation_And_Info(at, many, mode, speed);
							if (shown != nullptr && many == frames)
								startFrame = (Int)at % frames;
						}
					}

					if (m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD)
					{
						const ModelConditionFlags& now = getDrawable()->getModelConditionFlags();
						const UnsignedInt fall = 100, shoot = 110, change = 180, settle = 340;
						const Bool fights = now.test(MODELCONDITION_FIRING_A) || now.test(MODELCONDITION_PREATTACK_A) || now.test(MODELCONDITION_USING_WEAPON_A);
						const Bool peeks = uaPose != uaBefore && (uaIsPeek(uaPose) || uaIsPeek(uaBefore));
						((HLodClass*)m_renderObject)->UA_Flow(now.test(MODELCONDITION_DYING) ? fall : peeks ? 260 : fights ? shoot : animInfo.isIdleAnim() ? settle : change, fights || animInfo.isIdleAnim());
					}
				}

				m_renderObject->Set_Animation(animHandle, startFrame, m_curState->m_mode);
				REF_PTR_RELEASE(animHandle);
				animHandle = nullptr;

				if (m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD)
				{
					HLodClass *hlod = (HLodClass*)m_renderObject;
					Real factor = GameClientRandomValueReal( m_curState->m_animMinSpeedFactor, m_curState->m_animMaxSpeedFactor );
					if (uaMan && (animInfo.isIdleAnim() || getDrawable()->getModelConditionFlags().test(MODELCONDITION_DYING)))
						factor *= 0.93f + 0.14f * (Real)(uaScatter(uaId, 3) % 1000) / 999.0f;
					hlod->Set_Animation_Frame_Rate_Multiplier( factor );
				}
			}
		}
	}
	else
	{
		m_whichAnimInCurState = -1;
	}

}

//-------------------------------------------------------------------------------------------------
Bool W3DModelDraw::setCurAnimDurationInMsec(Real desiredDurationInMsec)
{
	if (m_renderObject && m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD)
	{
		HLodClass* hlod = (HLodClass*)m_renderObject;
		HAnimClass* anim = hlod->Peek_Animation();
		if (anim)
		{
			Real naturalDurationInMsec = anim->Get_Num_Frames() * 1000.0f / anim->Get_Frame_Rate();
			if (naturalDurationInMsec > 0.0f && desiredDurationInMsec > 0.0f)
			{
				Real multiplier = naturalDurationInMsec / desiredDurationInMsec;
				hlod->Set_Animation_Frame_Rate_Multiplier(multiplier);
				return true;
			}
		}
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
Real W3DModelDraw::getCurAnimDistanceCovered() const
{
	if (m_curState != nullptr && m_whichAnimInCurState >= 0)
	{
		const W3DAnimationInfo& animInfo = m_curState->m_animations[m_whichAnimInCurState];
	#if defined(RTS_DEBUG)
		if (TheSkateDistOverride != 0.0f)
			return TheSkateDistOverride;
	#endif
		return animInfo.getDistanceCovered() * UADrawn_size(getDrawable());		// UA build: longer legs, longer steps
	}
	return 0.0f;
}

//-------------------------------------------------------------------------------------------------
/**
	Utility function to make it easier to recursively hide all objects connected to a certain bone.
	We will hide all objects connected to bones which are children of boneIdx
*/
static void doHideShowBoneSubObjs(Bool state, Int numSubObjects, Int boneIdx, RenderObjClass *fullObject, const HTreeClass *htree)
{
#if 1	//(gth) fixed and tested this version
	// UA build: what was hung on a bone later (a tourniquet) is counted among the parts, but has no place in the list asked below
	if (fullObject->Class_ID() == RenderObjClass::CLASSID_HLOD)
		numSubObjects = min(numSubObjects, (Int)((HLodClass *)fullObject)->Get_Lod_Model_Count(0));
	for (Int i=0; i < numSubObjects; i++)
	{
		bool is_child = false;
		Int parentBoneIndex = fullObject->Get_Sub_Object_Bone_Index(0, i);

		while (parentBoneIndex != 0)
		{
			parentBoneIndex = htree->Get_Parent_Index(parentBoneIndex);

			if (parentBoneIndex == boneIdx)
			{
				is_child = true;
				break;
			}
		}

		if (is_child)
		{
			RenderObjClass* childObject = fullObject->Get_Sub_Object(i);
			childObject->Set_Hidden(state);
			childObject->Release_Ref();
		}
	}
#endif
#if 0	//old slow version

  for (Int i=0; i < numSubObjects; i++)
  {
  	Int childBoneIndex = fullObject->Get_Sub_Object_Bone_Index(0, i);
  	Int parentIndex = htree->Get_Parent_Index(childBoneIndex);
  	if (childBoneIndex == parentIndex)
  		continue;

  	if (parentIndex == boneIdx)	// this object has our subobject as parent so copy hide state
  	{
  		RenderObjClass* childObject = fullObject->Get_Sub_Object(i);
  		// recurse down the hierarchy to hide all sub-children
  		doHideShowBoneSubObjs(state, numSubObjects, childBoneIndex, fullObject, htree);
		childObject->Set_Hidden(state);
  		childObject->Release_Ref();
  	}
  }
#endif
}

//-------------------------------------------------------------------------------------------------
void ModelConditionInfo::WeaponBarrelInfo::setMuzzleFlashHidden(RenderObjClass *fullObject, Bool hide) const
{
	if (fullObject)
	{
		RenderObjClass* childObject = fullObject->Get_Sub_Object_On_Bone(0, m_muzzleFlashBone);
		if (childObject)
		{
			childObject->Set_Hidden(hide);
			childObject->Release_Ref();
		}
		else
		{
			DEBUG_CRASH(("*** ASSET ERROR: childObject %s not found in setMuzzleFlashHidden()",m_muzzleFlashBoneName.str()));
		}
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::doHideShowSubObjs(const std::vector<ModelConditionInfo::HideShowSubObjInfo>* vec)
{
	if (!m_renderObject)
		return;

	if (!vec->empty())
	{
		for (std::vector<ModelConditionInfo::HideShowSubObjInfo>::const_iterator it = vec->begin(); it != vec->end(); ++it)
		{
			Int objIndex;
			RenderObjClass* subObj;

			if ((subObj = m_renderObject->Get_Sub_Object_By_Name(it->subObjName.str(), &objIndex)) != nullptr)
			{
				subObj->Set_Hidden(it->hide);

				const HTreeClass *htree = m_renderObject->Get_HTree();
				if (htree)
				{
					//get the bone of this subobject so we can hide all other child objects that use this bone
					//as a parent.
					Int boneIdx = m_renderObject->Get_Sub_Object_Bone_Index(0, objIndex);
// UA build: below the root and the chassis hangs everything. The rockets of the Apache sit on its chassis: hidden, they took the rotors along
					const char *boneName = m_renderObject->Get_Bone_Name(boneIdx);
					if (boneIdx != 0 && !(boneName && stricmp(boneName, "CHASSIS") == 0))
						doHideShowBoneSubObjs(it->hide, m_renderObject->Get_Num_Sub_Objects(), boneIdx, m_renderObject, htree);
				}
				subObj->Release_Ref();
			}
			else
			{
				DEBUG_CRASH(("*** ASSET ERROR: SubObject %s not found (%s)!",it->subObjName.str(),getDrawable()->getTemplate()->getName().str()));
			}
		}
	}

	//Kris (added Aug 2002)
	//This is really important as it allows a person to override modelcondition show/hide objects. Used by the A10 strike
	//September 2002 -- now used by the UpgradeSubObject system.
	if( !m_subObjectVec.empty() )
	{
		updateSubObjects();
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::stopClientParticleSystems()
{
	for (std::vector<ParticleSysTrackerType>::const_iterator it = m_particleSystemIDs.begin(); it != m_particleSystemIDs.end(); ++it)
	//for (std::vector<ParticleSystemID>::const_iterator it = m_particleSystemIDs.begin(); it != m_particleSystemIDs.end(); ++it)
	{
		ParticleSystem *sys = TheParticleSystemManager->findParticleSystem((*it).id);
		if (sys != nullptr)
		{
			// this can be null
			sys->destroy();
		}
	}
	m_particleSystemIDs.clear();
}

//-------------------------------------------------------------------------------------------------
// UA build: picture of a volley launcher, whose tubes serve all weapons with ProjectileBoneFeedbackEnabledSlots.
// Shows as many covers as the emptiest of them has rockets (new ones come one by one during the reload) and returns
// how far the launcher lies in its reload position, 0..1. Reads the game logic, never changes it.
static Real uaSmooth( Real lo, Real hi, Real x )
{
	const Real t = min(1.0f, max(0.0f, (x - lo) / (hi - lo)));
	return t * t * (3.0f - 2.0f * t);
}

Real W3DModelDraw::uaUpdateVolley()
{
	const Object *obj = getDrawable()->getObject();
	if (!obj || !m_renderObject)
		return 0.0f;

	Real lying = 0.0f;
	Int tubes = 0;
	Int left = 0;
	WeaponSlotType shownSlot = PRIMARY_WEAPON;
	for (Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot)
	{
		if ((getW3DModelDrawModuleData()->m_projectileBoneFeedbackEnabledSlots & (1 << slot)) == 0)
			continue;
		const Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)slot);
		if (!w || w->getClipSize() <= 0)
			continue;

		Int here = w->getRemainingAmmo();
		if (w->getStatus() == RELOADING_CLIP)
		{
			const Real done = w->getPercentReadyToFire();
			here = REAL_TO_INT_FLOOR(max(0.0f, done - 0.25f) / 0.6f * w->getClipSize());
			lying = max(lying, uaSmooth(0.08f, 0.25f, done) * (1.0f - uaSmooth(0.84f, 1.0f, done)));
		}
		here = min(here, w->getClipSize());
		if (tubes == 0 || here < left)
		{
			tubes = w->getClipSize();
			left = here;
			shownSlot = (WeaponSlotType)slot;
		}
	}
	if (tubes > 0 && tubes * 100 + left != m_uaTubesShown)		// more tubes after an upgrade
	{
		m_uaTubesShown = tubes * 100 + left;
		doHideShowProjectileObjects(left, tubes, shownSlot);
	}
	return lying;
}

//-------------------------------------------------------------------------------------------------
/*
	DANGER WARNING READ ME
	DANGER WARNING READ ME
	DANGER WARNING READ ME

	This function must not EVER do ANYTHING which can in any way, shape, or form
	affect GameLogic in any way; if it does, net desyncs will occur and we
	will all lose our jobs. This must remain pure-client-only, and ensure
	that nothing it does can be detected, even in read-only form, by GameLogic!

	DANGER WARNING READ ME
	DANGER WARNING READ ME
	DANGER WARNING READ ME
*/
/// UA build: in the match a turret turns in thirty steps a second, at full speed from the first to the last. In the picture it goes between
/// the steps, gathers speed and comes to rest. Drawing only: the match aims with its own angle.
void W3DModelDraw::uaSoftTurret(Int which, Real* angle, Real* pitch)
{
	if (!FramePacer::UA_Smooth || !UAWeather_active())
		return;
	const Real STIFF = 0.9f;			// of the spring without overshoot, for one frame of the logic
	const Real BEHIND = 0.10f;		// radians: never further from where the gun of the match points
	UATurretSeen& t = m_uaAimed[which];
	const Real is[2] = { *angle, *pitch };
	const UnsignedInt frame = TheGameLogic->getFrame();
	const Bool fresh = frame - t.frame > 2;		// out of the picture until now
	const Real phase = TheFramePacer->getLogicFramePhase(), now = (Real)frame + phase;
	const Real past = fresh ? 0.0f : max(0.0f, now - t.at);
	const Real e = expf(-STIFF * past);
	for (Int i = 0; i < 2; ++i)
	{
		if (fresh)
		{
			t.from[i] = t.shown[i] = is[i];
			t.rate[i] = 0.0f;
		}
		else if (frame != t.frame)
			t.from[i] = t.to[i];
		t.to[i] = is[i];
		const Real aim = t.from[i] + stdAngleDiff(t.to[i], t.from[i]) * phase;
		const Real off = stdAngleDiff(t.shown[i], aim), push = (t.rate[i] + STIFF * off) * past;
		t.rate[i] = (t.rate[i] - STIFF * push) * e;
		t.shown[i] = normalizeAngle(aim + max(-BEHIND, min(BEHIND, (off + push) * e)));
	}
	t.frame = frame;
	t.at = now;
	*angle = t.shown[0];
	*pitch = t.shown[1];
}

void W3DModelDraw::handleClientTurretPositioning()
{
	if (!m_curState || !(m_curState->m_validStuff & ModelConditionInfo::TURRETS_VALID))
		return;

	for (int tslot = 0; tslot < MAX_TURRETS; ++tslot)
	{
		const ModelConditionInfo::TurretInfo& tur = m_curState->m_turrets[tslot];
		Real turretAngle = 0;
		Real turretPitch = 0;
		if (tur.m_turretAngleBone || tur.m_turretPitchBone)
		{
			const Object *obj = getDrawable()->getObject();
			if (obj)
			{
				const AIUpdateInterface* ai = obj->getAIUpdateInterface();
				if (ai)
					ai->getTurretRotAndPitch((WhichTurretType)tslot, &turretAngle, &turretPitch);
				uaSoftTurret(tslot, &turretAngle, &turretPitch);
			}
			if (getW3DModelDrawModuleData()->m_uaVolleyLauncher)		// UA build
			{
				turretPitch += (getW3DModelDrawModuleData()->m_uaReloadPitch - turretPitch) * uaUpdateVolley();
			}

			// do turret, if any
			if (tur.m_turretAngleBone != 0)
			{
				if (m_curState)
					turretAngle += tur.m_turretArtAngle;
				Matrix3D turretXfrm(1);
				turretXfrm.Rotate_Z(turretAngle);
				if (m_renderObject)
				{
					m_renderObject->Capture_Bone( tur.m_turretAngleBone );
					m_renderObject->Control_Bone( tur.m_turretAngleBone, turretXfrm );
				}
			}

			// do turret pitch, if any
			if (tur.m_turretPitchBone != 0)
			{
				if (m_curState)
					turretPitch += tur.m_turretArtPitch;
				Matrix3D turretPitchXfrm(1);
				turretPitchXfrm.Rotate_Y(-turretPitch);
				if (m_renderObject)
				{
					m_renderObject->Capture_Bone( tur.m_turretPitchBone );
					m_renderObject->Control_Bone( tur.m_turretPitchBone, turretPitchXfrm );
				}
			}
		}
	}
}


//void W3DModelDraw::handleClientFlagPositioning()
//{
//	const ModelConditionInfo::TurretInfo& tur = m_curState->m_turrets[tslot];
//	Real turretAngle = TheGlobalData->m_downwindAngle;
//	if (tur.m_flagAngleBone )
//	{
//		Matrix3D turretXfrm(1);
//		turretXfrm.Rotate_Z(turretAngle);
//		if (m_renderObject)
//		{
//			m_renderObject->Capture_Bone( tur.m_turretAngleBone );
//			m_renderObject->Control_Bone( tur.m_turretAngleBone, turretXfrm );
//		}
//	}
//}

//-------------------------------------------------------------------------------------------------
/*
	Note that, strictly speaking this code is WRONG, since it assumes it will get called every frame,
	but in fact, will only get called every frame that it is visible. In practice, this isn't a big problem,
	but...

	@todo fix me someday (srj)
*/
void W3DModelDraw::handleClientRecoil()
{
	if (!m_curState || !(m_curState->m_validStuff & ModelConditionInfo::BARRELS_VALID))
	{
		return;
	}

	const W3DModelDrawModuleData* d = getW3DModelDrawModuleData();

	// UA build: the old game moved the barrel once a picture, so at 120 pictures a second it was back in no time and the
	// flash was gone after two of them. The numbers of the rules are steps of its 30 pictures; steps = how many of them passed
	const UnsignedInt now = WW3D::Get_Logic_Time_Milliseconds();
	const Real steps = m_uaRecoilAt && now > m_uaRecoilAt ? min(6.0f, (now - m_uaRecoilAt) * 0.03f) : 0.0f;
	m_uaRecoilAt = now;

	// do recoil, if any
	for (int wslot = 0; wslot < WEAPONSLOT_COUNT; ++wslot)
	{
		if (!m_curState->m_hasRecoilBonesOrMuzzleFlashes[wslot])
			continue;

		const ModelConditionInfo::WeaponBarrelInfoVec& barrels = m_curState->m_weaponBarrelInfoVec[wslot];
		WeaponRecoilInfoVec& recoils = m_weaponRecoilInfoVec[wslot];
		// GeneralsX @bugfix Moortu 02/11/2026 Synchronize recoil list if barrels were validated late (#379)
		if (recoils.size() < barrels.size())
		{
			WeaponRecoilInfo tmp;
			recoils.resize(barrels.size(), tmp);
		}
		Int count = barrels.size();
		Int recoilCount = recoils.size();
		DEBUG_ASSERTCRASH(count == recoilCount, ("Barrel count != recoil count!"));
		count = (count>recoilCount)?recoilCount:count;
		for (Int i = 0; i < count; ++i)
		{
			if (barrels[i].m_muzzleFlashBone != 0)
			{
				Bool hidden = recoils[i].m_state != WeaponRecoilInfo::RECOIL_START;
				barrels[i].setMuzzleFlashHidden(m_renderObject, hidden);
			}

			const Real TINY_RECOIL = 0.01f;
			if (barrels[i].m_recoilBone != 0)
			{
				switch (recoils[i].m_state )
				{
					case WeaponRecoilInfo::IDLE:
						// nothing
						break;

					case WeaponRecoilInfo::RECOIL_START:
					case WeaponRecoilInfo::RECOIL:
					{
						const Real damping = d->m_recoilDamping, slower = powf(damping, steps);
						recoils[i].m_shift += recoils[i].m_recoilRate * (damping < 0.999f ? (1.0f - slower) / (1.0f - damping) : steps);
						recoils[i].m_recoilRate *= slower;			// recoil decelerates
						if (recoils[i].m_shift >= d->m_maxRecoil)
						{
							recoils[i].m_shift = d->m_maxRecoil;
							recoils[i].m_state = WeaponRecoilInfo::SETTLE;
						}
						else if (fabs(recoils[i].m_recoilRate) < TINY_RECOIL)
						{
							recoils[i].m_state = WeaponRecoilInfo::SETTLE;
						}
						break;
					}

					case WeaponRecoilInfo::SETTLE:
						// the spring brings it back, the oil brakes the end; a gun that fires on before it is home goes back quicker
						recoils[i].m_shift -= d->m_recoilSettle * steps * (0.4f + 1.2f * min(1.0f, recoils[i].m_shift / max(0.01f, d->m_maxRecoil))) * (recoils[i].m_quick ? 4.0f : 1.0f);
						if (recoils[i].m_shift <= 0.0f)
						{
							recoils[i].m_shift = 0.0f;
							recoils[i].m_state = WeaponRecoilInfo::IDLE;
						}
						break;
				}

				Matrix3D gunXfrm;
				gunXfrm.Make_Identity();
				gunXfrm.Translate_X( -recoils[i].m_shift );
				//DEBUG_ASSERTLOG(recoils[i].m_shift==0.0f,("adjust bone %d by %f",recoils[i].m_recoilBone,recoils[i].m_shift));

				if (m_renderObject)
				{
					m_renderObject->Capture_Bone( barrels[i].m_recoilBone );
					m_renderObject->Control_Bone( barrels[i].m_recoilBone, gunXfrm );
				}
			}
			else
			{
				recoils[i].m_state = WeaponRecoilInfo::IDLE;
				//DEBUG_LOG(("reset Draw %08lx state %08lx",this,m_curState));
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
/*
	DANGER WARNING READ ME
	DANGER WARNING READ ME
	DANGER WARNING READ ME

	This function must not EVER do ANYTHING which can in any way, shape, or form
	affect GameLogic in any way; if it does, net desyncs will occur and we
	will all lose our jobs. This must remain pure-client-only, and ensure
	that nothing it does can be detected, even in read-only form, by GameLogic!

	DANGER WARNING READ ME
	DANGER WARNING READ ME
	DANGER WARNING READ ME
*/
void W3DModelDraw::recalcBonesForClientParticleSystems()
{
	if (m_needRecalcBoneParticleSystems)
	{
		const Drawable* drawable = getDrawable();
		if (drawable != nullptr )
		{

			// UA: a building shown in its stages of construction has no steam yet (the state takes it over from the default one)
			const Bool inStages = m_curState != nullptr && m_curState->m_mode == RenderObjClass::ANIM_MODE_MANUAL && (m_curState->m_flags & (1<<ADJUST_HEIGHT_BY_CONSTRUCTION_PERCENT));
			if( m_curState != nullptr && !inStages && drawable->testDrawableStatus( DRAWABLE_STATUS_NO_STATE_PARTICLES ) == FALSE )
			{
				for (std::vector<ParticleSysBoneInfo>::const_iterator it = m_curState->m_particleSysBones.begin(); it != m_curState->m_particleSysBones.end(); ++it)
				{
					ParticleSystem *sys = TheParticleSystemManager->createParticleSystem(it->particleSystemTemplate);
					if (sys != nullptr)
					{
						Coord3D pos;
						pos.zero();
						Real rotation = 0.0f;

						Int boneIndex = m_renderObject ? m_renderObject->Get_Bone_Index(it->boneName.str()) : 0;
						if (boneIndex != 0)
						{
							// ugh... kill the mtx so we get it in modelspace, not world space
							Matrix3D originalTransform = m_renderObject->Get_Transform();	// save the transform
							Matrix3D tmp(true);
							tmp.Scale(getDrawable()->getScale());
							m_renderObject->Set_Transform(tmp);					// set to identity transform

							const Matrix3D& boneTransform = m_renderObject->Get_Bone_Transform(boneIndex);
							Vector3 vpos = boneTransform.Get_Translation();
							rotation = boneTransform.Get_Z_Rotation();

							m_renderObject->Set_Transform(originalTransform);					// restore it

							pos.x = vpos.X;
							pos.y = vpos.Y;
							pos.z = vpos.Z;
						}

						// got the bone position...
						sys->setPosition(&pos);

						// and the direction, so that the system is oriented like the bone is
						sys->rotateLocalTransformZ(rotation);

						// Attach it to the object...
						sys->attachToDrawable(drawable);

						// important: mark it as do-not-save, since we'll just re-create it when we reload.
						sys->setSaveable(FALSE);

						if (drawable->isDrawableEffectivelyHidden() || m_fullyObscuredByShroud)
						{
							sys->stop(); // don't start the systems for drawables that are hidden.
						}

						// store the particle system id so we can kill it later.

						ParticleSysTrackerType tracker;
						tracker.id = sys->getSystemID();
						tracker.boneIndex = boneIndex;

						m_particleSystemIDs.push_back( tracker );
					}
				}
			}
		}
		m_needRecalcBoneParticleSystems = false;
	}
}



//-------------------------------------------------------------------------------------------------
/*
	DANGER WARNING READ ME
	DANGER WARNING READ ME
	DANGER WARNING READ ME

	This function must not EVER do ANYTHING which can in any way, shape, or form
	affect GameLogic in any way; if it does, net desyncs will occur and we
	will all lose our jobs. This must remain pure-client-only, and ensure
	that nothing it does can be detected, even in read-only form, by GameLogic!

	DANGER WARNING READ ME
	DANGER WARNING READ ME
	DANGER WARNING READ ME
*/
Bool W3DModelDraw::updateBonesForClientParticleSystems()
{
	const Drawable* drawable = getDrawable();
	if (drawable != nullptr && m_curState != nullptr && m_renderObject != nullptr )
	{
		for (std::vector<ParticleSysTrackerType>::const_iterator it = m_particleSystemIDs.begin(); it != m_particleSystemIDs.end(); ++it)
		{
			ParticleSystem *sys = TheParticleSystemManager->findParticleSystem((*it).id);
			Int boneIndex = (*it).boneIndex;
			if ( (sys != nullptr) && (boneIndex != 0)  )
			{
    		const Matrix3D& boneTransform = m_renderObject->Get_Bone_Transform(boneIndex);// just a little worried about state changes

        Vector3 vpos = boneTransform.Get_Translation();

        Coord3D pos;
				pos.x = vpos.X;
				pos.y = vpos.Y;
				pos.z = vpos.Z;

				sys->setPosition(&pos);

        Real orientation = boneTransform.Get_Z_Rotation();
				sys->rotateLocalTransformZ(orientation);

        sys->setLocalTransform(&boneTransform);
        sys->setSkipParentXfrm(true);

			}
		}

	}

	return TRUE;

}




//-------------------------------------------------------------------------------------------------
void W3DModelDraw::setTerrainDecal(TerrainDecalType type)
{
	if (m_terrainDecal)
		m_terrainDecal->release();

	m_terrainDecal = nullptr;

	if (type == TERRAIN_DECAL_NONE || type >= TERRAIN_DECAL_MAX)
		//turning off decals on this object. (or bad value.)
		return;

	const ThingTemplate *tmplate=getDrawable()->getTemplate();

	//create a new terrain decal
	Shadow::ShadowTypeInfo decalInfo;
	decalInfo.allowUpdates = FALSE;	//shadow image will never update
	decalInfo.allowWorldAlign = TRUE;	//shadow image will wrap around world objects
	decalInfo.m_type = SHADOW_ALPHA_DECAL;

	//decalInfo.m_type = SHADOW_ADDITIVE_DECAL;//temporary kluge to test graphics

	if (type == TERRAIN_DECAL_SHADOW_TEXTURE)
		strlcpy(decalInfo.m_ShadowName, tmplate->getShadowTextureName().str(), ARRAY_SIZE(decalInfo.m_ShadowName));
	else
		strlcpy(decalInfo.m_ShadowName, TerrainDecalTextureName[type], ARRAY_SIZE(decalInfo.m_ShadowName));
	decalInfo.m_sizeX = tmplate->getShadowSizeX();
	decalInfo.m_sizeY = tmplate->getShadowSizeY();
	decalInfo.m_offsetX = tmplate->getShadowOffsetX();
	decalInfo.m_offsetY = tmplate->getShadowOffsetY();
	if (TheProjectedShadowManager)
		m_terrainDecal = TheProjectedShadowManager->addDecal(m_renderObject,&decalInfo);
	if (m_terrainDecal)
	{	m_terrainDecal->enableShadowInvisible(m_fullyObscuredByShroud);
		m_terrainDecal->enableShadowRender(m_shadowEnabled);
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::setTerrainDecalSize(Real x, Real y)
{
	if (m_terrainDecal)
	{
		m_terrainDecal->setSize(x,y);
	}
}
//-------------------------------------------------------------------------------------------------
void W3DModelDraw::setTerrainDecalOpacity(Real o)
{
	if (m_terrainDecal)
	{
		m_terrainDecal->setOpacity((Int)(255.0f * o));
	}
}


//-------------------------------------------------------------------------------------------------
/// UA build: what the player sees goes softly: a house or a vehicle fades into its damaged look, a wreck or a body fades from the ground
static void uaKeepAfterimage(Drawable *draw, RenderObjClass *model, Bool replaced)
{
	if (!TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() || TheGameLogic->isClearingGameData())
		return;
	if (!model->Is_Really_Visible() || draw->isDrawableEffectivelyHidden() || draw->getEffectiveOpacity() != 1.0f)
		return;

	// aircraft and drones burst in the air, their rotors turn: nothing stays hanging there
	const Bool house = draw->isKindOf(KINDOF_STRUCTURE);
	const Bool vehicle = draw->isKindOf(KINDOF_VEHICLE) && !draw->isKindOf(KINDOF_AIRCRAFT);
	const Bool troop = draw->isKindOf(KINDOF_INFANTRY);
	const Bool rest = draw->isKindOf(KINDOF_HULK) || draw->isKindOf(KINDOF_CRATE);
	if (!house && !vehicle && (replaced || !(troop || rest)))
		return;
	const Coord3D *at = draw->getPosition();
	if (!replaced && !house && TheTerrainLogic && at->z > TheTerrainLogic->getLayerHeight(at->x, at->y, TheTerrainLogic->getHighestLayerForDestination(at)) + 10.0f)
		return;

	// the slab of a sold house melts away until the money comes
	const Bool sold = house && draw->getObject() && draw->getObject()->getStatusBits().test(OBJECT_STATUS_SOLD) && draw->getObject()->getConstructionPercent() <= 0.0f;
	const UnsignedInt milliseconds = sold ? 1300 : replaced ? 250 : (troop || rest) ? 900 : house ? 500 : 250;
	UAAfterimage_keep(model, replaced ? draw->getID() : INVALID_DRAWABLE_ID, *draw->getTransformMatrix(), troop ? UA_IMAGE_TROOP : vehicle ? UA_IMAGE_VEHICLE : UA_IMAGE_THING, milliseconds);
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::nukeCurrentRender(Matrix3D* xform)
{
	// this needs to be "dirtied" so that the new pausing of the animation will be triggered.
	m_pauseAnimation = false;

	// changing geometry, so we need to remove shadow if present
	unregisterModelShadow();
	if (m_shadow)
		m_shadow->release();
	m_shadow = nullptr;

	if(m_terrainDecal)
		m_terrainDecal->release();
	m_terrainDecal = nullptr;

	if (m_airGroundIndicator)
		m_airGroundIndicator->release();
	m_airGroundIndicator = nullptr;

	if (m_headlightDynamicLight)
	{
		m_headlightDynamicLight->setEnabled(false);
		m_headlightDynamicLight = nullptr;
	}

	// remove existing render object from the scene
	if (m_renderObject)
	{
		// save the transform for the new model
		if (xform)
			*xform = m_renderObject->Get_Transform();
		if (W3DDisplay::m_3DScene != nullptr)
			W3DDisplay::m_3DScene->Remove_Render_Object(m_renderObject);
		uaKeepAfterimage(getDrawable(), m_renderObject, xform != nullptr);
		REF_PTR_RELEASE(m_renderObject);
		m_renderObject = nullptr;
		m_uaTubesShown = -1;	// UA build
	}
	else
	{
		if (xform)
		{
			*xform = *getDrawable()->getTransformMatrix();
		}
	}
}

//-------------------------------------------------------------------------------------------------
#if defined(RTS_DEBUG)	//art wants to see buildings without flags as a test.
void W3DModelDraw::hideGarrisonFlags(Bool hide)
{
	if (!m_renderObject)
		return;

	Int objIndex;
	RenderObjClass* subObj;

	if ((subObj = m_renderObject->Get_Sub_Object_By_Name("POLE", &objIndex)) != nullptr)
	{
		subObj->Set_Hidden(hide);

		const HTreeClass *htree = m_renderObject->Get_HTree();
		if (htree)
		{
			//get the bone of this subobject so we can hide all other child objects that use this bone
			//as a parent.
			Int boneIdx = m_renderObject->Get_Sub_Object_Bone_Index(0, objIndex);
			doHideShowBoneSubObjs(hide, m_renderObject->Get_Num_Sub_Objects(), boneIdx, m_renderObject, htree);
		}
		subObj->Release_Ref();
	}
}
#endif

//-------------------------------------------------------------------------------------------------
/** Hides all subobjects which are headlights.  Used to disable lights on models during the day.*/
// GeneralsX @feature fbraz3 08/10/2026 Vehicle headlight dynamic light support
void W3DModelDraw::hideAllHeadlights(Bool hide)
{
	m_hasHeadlights = false;
	if (m_renderObject)
	{
		for (Int subObj = 0; subObj < m_renderObject->Get_Num_Sub_Objects(); subObj++)
		{
			RenderObjClass* test = m_renderObject->Get_Sub_Object(subObj);
			if (strstr(test->Get_Name(),"HEADLIGHT"))
			{
				test->Set_Hidden(hide);
				m_hasHeadlights = true;
			}
			test->Release_Ref();
		}
	}
	if (hide && m_headlightDynamicLight)
	{
		m_headlightDynamicLight->setEnabled(false);
		m_headlightDynamicLight = nullptr;
	}
}

//-------------------------------------------------------------------------------------------------
/** Where this model's headlights shine from and which way, out of its visible HEADLIGHT beam meshes:
 * the beam starts at the mesh's pivot and runs along whichever of its own axes reaches furthest
 * from it, +Y on 84 of the 95 beams in W3DZH.big and +X on the Avenger and the train. The origin
 * is the middle of the mesh across that axis, so a mesh holding both lamps puts one light between
 * them. Several meshes are averaged into one light. FALSE when no beam is showing. */
Bool W3DModelDraw::headlightBeam(Vector3& origin, Vector3& direction, Real& reach) const
{
	origin.Set(0.0f, 0.0f, 0.0f);
	direction.Set(0.0f, 0.0f, 0.0f);
	reach = 0.0f;
	if (m_renderObject == nullptr)
		return false;

	Int beams = 0;
	for (Int subObj = 0; subObj < m_renderObject->Get_Num_Sub_Objects(); subObj++)
	{
		RenderObjClass* test = m_renderObject->Get_Sub_Object(subObj);
		if (!test->Is_Hidden() && strstr(test->Get_Name(), "HEADLIGHT"))
		{
			AABoxClass box;
			test->Get_Obj_Space_Bounding_Box(box);
			const Vector3 lo = box.Center - box.Extent;
			const Vector3 hi = box.Center + box.Extent;
			Int axis = 0;
			Real length = 0.0f;
			Real sign = 1.0f;
			for (Int a = 0; a < 3; ++a)
			{
				if (hi[a] > length) { length = hi[a]; axis = a; sign = 1.0f; }
				if (-lo[a] > length) { length = -lo[a]; axis = a; sign = -1.0f; }
			}
			// a lamp lens a unit long lights nothing
			if (length > 5.0f)
			{
				Vector3 start = box.Center;
				start[axis] = (sign > 0.0f) ? lo[axis] : hi[axis];
				Vector3 local(0.0f, 0.0f, 0.0f);
				local[axis] = sign;
				const Matrix3D& tm = test->Get_Transform();
				Vector3 worldStart, worldWay;
				Matrix3D::Transform_Vector(tm, start, &worldStart);
				Matrix3D::Rotate_Vector(tm, local, &worldWay);
				origin += worldStart;
				direction += worldWay;
				if (length > reach)
					reach = length;
				++beams;
			}
		}
		test->Release_Ref();
	}
	if (beams == 0 || direction.Length2() < 1e-6f)
		return false;

	origin /= (Real)beams;
	direction.Normalize();
	return true;
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::updateHeadlightDynamicLight()
{
	if (m_hideHeadlights || !m_hasHeadlights || getDrawable() == nullptr || m_renderObject == nullptr ||
		(TheGlobalData && !TheGlobalData->isVehicleHeadlights()))
	{
		if (m_headlightDynamicLight)
		{
			m_headlightDynamicLight->setEnabled(false);
			m_headlightDynamicLight = nullptr;
		}
		return;
	}

	if (getDrawable()->isDrawableEffectivelyHidden() || m_fullyObscuredByShroud)
	{
		if (m_headlightDynamicLight)
		{
			m_headlightDynamicLight->setEnabled(false);
			m_headlightDynamicLight = nullptr;
		}
		return;
	}

	Vector3 origin, direction;
	Real reach = 0.0f;
	if (!headlightBeam(origin, direction, reach))
	{
		if (m_headlightDynamicLight)
		{
			m_headlightDynamicLight->setEnabled(false);
			m_headlightDynamicLight = nullptr;
		}
		return;
	}

	direction.Z = 0.0f;
	if (direction.Length2() < 1e-4f)
	{
		if (m_headlightDynamicLight)
		{
			m_headlightDynamicLight->setEnabled(false);
			m_headlightDynamicLight = nullptr;
		}
		return;
	}
	direction.Normalize();
	direction.Z = -0.2f; // tilt down 11 degrees towards ground
	direction.Normalize();

	Real clampedReach = WWMath::Clamp(reach * 2.5f, 60.0f, 180.0f);
	Vector3 lightPos = origin + direction * (clampedReach * 0.45f);
	lightPos.Z += 6.0f;

	if (m_headlightDynamicLight == nullptr && W3DDisplay::m_3DScene != nullptr)
	{
		m_headlightDynamicLight = W3DDisplay::m_3DScene->getADynamicLight();
	}

	if (m_headlightDynamicLight)
	{
		m_headlightDynamicLight->setEnabled(true);
		m_headlightDynamicLight->Set_Ambient(Vector3(0.35f, 0.33f, 0.28f));
		m_headlightDynamicLight->Set_Diffuse(Vector3(0.95f, 0.90f, 0.75f));
		m_headlightDynamicLight->Set_Far_Attenuation_Range(clampedReach * 0.2f, clampedReach);
		m_headlightDynamicLight->Set_Position(lightPos);
		m_headlightDynamicLight->Set_Flag(LightClass::FAR_ATTENUATION, true);
	}
}

//-------------------------------------------------------------------------------------------------
// GeneralsX @feature felipebraz 17/10/2026 Unified sizing calculation for tactical ground indicator and picking
Real W3DModelDraw::calculateAirGroundIndicatorSize(const ThingTemplate *tmplate)
{
	Real size = tmplate ? tmplate->getShadowSizeX() : 0.0f;
	if (size <= 0.0f && tmplate)
	{
		size = tmplate->getShadowSizeY();
	}
	if (size <= 0.0f)
	{
		size = DEFAULT_AIR_GROUND_INDICATOR_SIZE;
	}
	// GeneralsX @tweak felipebraz 16/10/2026 Reduce indicator size by 20% for cleaner visual footprint
	size *= 0.80f;
	if (size < 20.0f)
	{
		size = 20.0f;
	}
	return size;
}

//-------------------------------------------------------------------------------------------------
// GeneralsX @feature Mr. Meeseeks 16/10/2026 Tactical ground indicator for airborne units (C&C3 style ground ring)
void W3DModelDraw::updateAirGroundIndicator()
{
	Drawable *draw = getDrawable();
	if (draw == nullptr || m_renderObject == nullptr || !draw->isKindOf(KINDOF_AIRCRAFT) ||
		(TheGlobalData && !TheGlobalData->isAirUnitGroundIndicator()))
	{
		if (m_airGroundIndicator)
		{
			m_airGroundIndicator->release();
			m_airGroundIndicator = nullptr;
		}
		return;
	}

	// Tactical ground indicator is exclusive to the local human player's airborne units
	const Object *obj = draw->getObject();
	if (obj && obj->isEffectivelyDead())
	{
		if (m_airGroundIndicator)
		{
			m_airGroundIndicator->release();
			m_airGroundIndicator = nullptr;
		}
		return;
	}

	// GeneralsX @feature felipebraz 16/10/2026 Restrict tactical ground indicator to aircraft controlled by the local player
	if (ThePlayerList && ThePlayerList->getLocalPlayer())
	{
		if (obj == nullptr || obj->getControllingPlayer() != ThePlayerList->getLocalPlayer())
		{
			if (m_airGroundIndicator)
			{
				m_airGroundIndicator->release();
				m_airGroundIndicator = nullptr;
			}
			return;
		}
	}

	// GeneralsX @tweak felipebraz 16/10/2026 Restrict indicator to controllable combat/utility aircraft,
	// excluding automated support planes (e.g. supply cargo planes, carpet bombers, airstrikes)
	if (!draw->isSelectable() || !draw->isKindOf(KINDOF_SELECTABLE) || draw->isKindOf(KINDOF_IGNORED_IN_GUI))
	{
		if (m_airGroundIndicator)
		{
			m_airGroundIndicator->release();
			m_airGroundIndicator = nullptr;
		}
		return;
	}

	// GeneralsX @bugfix Mr. Meeseeks 08/11/2026 Allow ground indicator for friendly stealthed aircraft; only suppress if fully invisible or hidden
	if (draw->getStealthLook() == STEALTHLOOK_INVISIBLE || draw->isDrawableEffectivelyHidden() || m_fullyObscuredByShroud || m_renderObject->Is_Hidden())
	{
		if (m_airGroundIndicator)
			m_airGroundIndicator->enableShadowRender(FALSE);
		return;
	}

	Real heightAboveGround = draw->getHeightAboveTerrain();
	if (!WWMath::Is_Valid_Float(heightAboveGround) || heightAboveGround < MIN_AIR_GROUND_INDICATOR_HEIGHT)
	{
		if (m_airGroundIndicator)
			m_airGroundIndicator->enableShadowRender(FALSE);
		return;
	}

	if (m_airGroundIndicator == nullptr && TheProjectedShadowManager != nullptr)
	{
		Shadow::ShadowTypeInfo indicatorInfo;
		indicatorInfo.allowUpdates = FALSE;
		indicatorInfo.allowWorldAlign = TRUE;
		indicatorInfo.m_type = SHADOW_ALPHA_DECAL;
		strlcpy(indicatorInfo.m_ShadowName, "extargeteralpha", ARRAY_SIZE(indicatorInfo.m_ShadowName));

		Real size = calculateAirGroundIndicatorSize(draw->getTemplate());

		indicatorInfo.m_sizeX = size;
		indicatorInfo.m_sizeY = size;
		indicatorInfo.m_offsetX = 0.0f;
		indicatorInfo.m_offsetY = 0.0f;

		m_airGroundIndicator = TheProjectedShadowManager->addDecal(m_renderObject, &indicatorInfo);
	}

	if (m_airGroundIndicator)
	{
		m_airGroundIndicator->enableShadowRender(TRUE);
		m_airGroundIndicator->enableShadowInvisible(m_fullyObscuredByShroud);

		Real rawLift = (heightAboveGround - MIN_AIR_GROUND_INDICATOR_HEIGHT) / BLEND_AIR_GROUND_INDICATOR_HEIGHT;
		Real liftFactor = WWMath::Is_Valid_Float(rawLift) ? WWMath::Clamp(rawLift, 0.0f, 1.0f) : 0.0f;

		Bool isSelected = draw->isSelected();
		Real baseOpacity = isSelected ? 180.0f : 75.0f; // ~70% when selected, ~30% subtle in normal flight
		Real rawOpacity = baseOpacity * liftFactor;
		Int opacity = WWMath::Is_Valid_Float(rawOpacity) ? (Int)WWMath::Clamp(rawOpacity, 0.0f, 255.0f) : 0;

		Color playerColor = 0x00FFFFFF;
		if (obj)
		{
			Color c = obj->getIndicatorColor();
			if ((c & 0x00FFFFFF) != 0)
				playerColor = c;
		}

		m_airGroundIndicator->setColor(playerColor);
		m_airGroundIndicator->setOpacity(opacity);
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::hideAllMuzzleFlashes(const ModelConditionInfo* state, RenderObjClass* renderObject)
{
	if (!state || !renderObject)
		return;

	if (!(state->m_validStuff & ModelConditionInfo::BARRELS_VALID))
	{
		return;
	}

	for (int wslot = 0; wslot < WEAPONSLOT_COUNT; ++wslot)
	{
		if (!state->m_hasRecoilBonesOrMuzzleFlashes[wslot])
			continue;

		const ModelConditionInfo::WeaponBarrelInfoVec& barrels = state->m_weaponBarrelInfoVec[wslot];
		for (ModelConditionInfo::WeaponBarrelInfoVec::const_iterator it = barrels.begin(); it != barrels.end(); ++it)
		{
			if (it->m_muzzleFlashBone != 0)
			{
				it->setMuzzleFlashHidden(renderObject, true);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
static Bool turretNamesDiffer(const ModelConditionInfo* a, const ModelConditionInfo* b)
{
	if (!(a->m_validStuff & ModelConditionInfo::TURRETS_VALID) || !(b->m_validStuff & ModelConditionInfo::TURRETS_VALID))
	{
		return true;
	}
	for (int i = 0; i < MAX_TURRETS; ++i)
		if (a->m_turrets[i].m_turretAngleNameKey != b->m_turrets[i].m_turretAngleNameKey ||
				a->m_turrets[i].m_turretPitchNameKey != b->m_turrets[i].m_turretPitchNameKey)
			return true;

	return false;
}

//-------------------------------------------------------------------------------------------------
/** Change the model for this drawable. If color is non-zero, it will also apply team color to the
	model */
//-------------------------------------------------------------------------------------------------
void W3DModelDraw::setModelState(const ModelConditionInfo* newState)
{
	DEBUG_ASSERTCRASH(newState, ("invalid state in W3DModelDraw::setModelState"));

#ifdef DEBUG_OBJECT_ID_EXISTS
	if (getDrawable() && getDrawable()->getObject() && getDrawable()->getObject()->getID() == TheObjectIDToDebug)
	{
		DEBUG_LOG(("REQUEST switching to state %s for obj %s %d",newState->m_description.str(),getDrawable()->getObject()->getTemplate()->getName().str(),getDrawable()->getObject()->getID()));
	}
#endif
	const ModelConditionInfo* nextState = nullptr;
	if (m_curState != nullptr && newState != nullptr)
	{
		// if the requested state is the current state (and nothing is pending),
		// or if the requested state is pending, just punt.
		//
		// note that if the requested state matches the current state AND
		// we also have a pending state, then we nuke both of 'em. This sounds
		// weird, but is deliberate: nextState and newState will always be "real" states (or null),
		// leaving us these possibilities:
		//
		// -- curState is a transition state
		//		--in this case, new state should take precedence (unless there's a wait-to-finish marking,
		//		which would be handled by the else clause)
		//
		// -- curState is a real state, nextState is a real state with a wait-to-finish clause
		//		-- if curState == newState, presume that we should restart curState, thus punting thepending nextState
		//		-- if curState != newState, presume we should switch to it, thus punting curState and nextState
		//
		// -- curState is a real state, nextState is a real state without a wait-to-finish clause
		//		-- should be impossible!

		if ((m_curState == newState && m_nextState == nullptr) ||
				(m_curState != nullptr && m_nextState == newState))
		{
#ifdef DEBUG_OBJECT_ID_EXISTS
			if (getDrawable() && getDrawable()->getObject() && getDrawable()->getObject()->getID() == TheObjectIDToDebug)
			{
				DEBUG_LOG(("IGNORE duplicate state %s for obj %s %d",newState->m_description.str(),getDrawable()->getObject()->getTemplate()->getName().str(),getDrawable()->getObject()->getID()));
			}
#endif
			// I don't think he'll be interested...
			// he's already got one, you see
			return;
		}
		// check for allow-to-finish implicit transitions
		else if (newState != m_curState &&
							newState->m_allowToFinishKey != NAMEKEY_INVALID &&
							newState->m_allowToFinishKey == m_curState->m_transitionKey &&
							m_renderObject &&
							!isAnimationComplete(m_renderObject))
		{
#ifdef DEBUG_OBJECT_ID_EXISTS
			if (getDrawable() && getDrawable()->getObject() && getDrawable()->getObject()->getID() == TheObjectIDToDebug)
			{
				DEBUG_LOG(("ALLOW_TO_FINISH state %s for obj %s %d",newState->m_description.str(),getDrawable()->getObject()->getTemplate()->getName().str(),getDrawable()->getObject()->getID()));
			}
#endif
			m_nextState = newState;
			m_nextStateAnimLoopDuration = NO_NEXT_DURATION;
			return;
		}
		// check for a normal->normal state transition
		else if (newState != m_curState &&
					m_curState->m_transitionKey != NAMEKEY_INVALID &&
					newState->m_transitionKey != NAMEKEY_INVALID)
		{
			TransitionSig sig = buildTransitionSig(m_curState->m_transitionKey, newState->m_transitionKey);
			const ModelConditionInfo* transState = findTransitionForSig(sig);
			if (transState != nullptr)
			{
#ifdef DEBUG_OBJECT_ID_EXISTS
				if (getDrawable() && getDrawable()->getObject() && getDrawable()->getObject()->getID() == TheObjectIDToDebug)
				{
					DEBUG_LOG(("using TRANSITION state %s before requested state %s for obj %s %d",transState->m_description.str(),newState->m_description.str(),getDrawable()->getObject()->getTemplate()->getName().str(),getDrawable()->getObject()->getID()));
				}
#endif
				nextState = newState;
				newState = transState;
			}
		}
	}

	// get this here, before we change anything... we'll need it to pass to adjustAnimation (srj)
	Real prevAnimFraction = getCurrentAnimFraction();

	//
	// Set up any particle effects for the new model.  Also stop the old ones, note that we
	// will never allow the placement of new ones if the status bit is set that tells us
	// we should not automatically create particle systems for the model condition states
	//
	if( getDrawable()->testDrawableStatus( DRAWABLE_STATUS_NO_STATE_PARTICLES ) == FALSE )
		m_needRecalcBoneParticleSystems = true;

	// always stop particle systems now
	stopClientParticleSystems();

	// and always hide muzzle flashes, in case modelstate and model have crossed at the same time
	hideAllMuzzleFlashes(newState, m_renderObject);

	// note that different states might use the same model; for these, don't go thru the
	// expense of creating a new render-object. (exception: if color is changing, or subobjs are changing,
	// or a few other things...)
	if (m_curState == nullptr ||
			newState->m_modelName != m_curState->m_modelName ||
			turretNamesDiffer(newState, m_curState)
			// srj sez: I'm not sure why we want to do the "hard stuff" if we have projectile bones; I think
			// it is a holdover from days gone by when bones were handled quite differently, rather than being cached.
			// but doing this hard stuff is a lot more work, and I think it's unnecessary, so let's remove this.
			//|| (newState->m_validStuff & ModelConditionInfo::HAS_PROJECTILE_BONES)
		)
	{
		Matrix3D transform;
		const RenderObjClass *uaOld = m_renderObject;
		nukeCurrentRender(&transform);
		Drawable* draw = getDrawable();

		// create a new render object and set into drawable
		if (newState->m_modelName.isEmpty())
		{
			m_renderObject = nullptr;
		}
		else
		{
			m_uaTubesShown = -1;	// UA build
			// UA build: scouts come in twos and are two different men; every second one has the other body on the same skeleton (drawing only)
			if (m_uaSecondMan < 0 && draw->getObject() && newState->m_modelName.compareNoCase("UAS_Recon") == 0)
			{
				static Int turn = 0;
				m_uaSecondMan = turn++ & 1;
			}
			m_renderObject = m_uaSecondMan == 1 && newState->m_modelName.compareNoCase("UAS_Recon") == 0 ? W3DDisplay::m_assetManager->Create_Render_Obj("UAS_Recon2", draw->getScale(), m_hexColor) : nullptr;
			if (m_renderObject == nullptr)
				m_renderObject = W3DDisplay::m_assetManager->Create_Render_Obj(newState->m_modelName.str(), draw->getScale(), m_hexColor);
			DEBUG_ASSERTCRASH(m_renderObject, ("*** ASSET ERROR: Model %s not found!",newState->m_modelName.str()));
			uaEnlarge(m_renderObject, UADrawn_size(draw));
		}

		//BONEPOS_LOG(("validateStuff() from within W3DModelDraw::setModelState()"));
		//BONEPOS_DUMPREAL(draw->getScale());

		newState->validateStuff(m_renderObject, draw->getScale(), getW3DModelDrawModuleData()->m_extraPublicBones);
		// ensure that any muzzle flashes from the *new* state, start out hidden...
//		hideAllMuzzleFlashes(newState, m_renderObject);//moved to above
		rebuildWeaponRecoilInfo(newState);
		doHideShowSubObjs(&newState->m_hideShowVec);

#if defined(RTS_DEBUG)	//art wants to see buildings without flags as a test.
		if (TheGlobalData->m_hideGarrisonFlags && draw->isKindOf(KINDOF_STRUCTURE))
			hideGarrisonFlags(TRUE);
#endif

		const ThingTemplate *tmplate = draw->getTemplate();

		// set up tracks, if not already set.
		if (m_renderObject &&
				TheGlobalData->m_makeTrackMarks &&
				!m_trackRenderObject &&
				TheTerrainTracksRenderObjClassSystem != nullptr &&
				!getW3DModelDrawModuleData()->m_trackFile.isEmpty())
		{
			m_trackRenderObject = TheTerrainTracksRenderObjClassSystem->bindTrack(m_renderObject, 1.0f*MAP_XY_FACTOR, getW3DModelDrawModuleData()->m_trackFile.str());
			if (draw && m_trackRenderObject)
				m_trackRenderObject->setOwnerDrawable(draw);
		}

		// set up shadows
		Shadow::ShadowTypeInfo shadowInfo;
		// a tree the buffer casts for us wants no decal of its own under it
		if (!registerModelShadow() &&
				m_renderObject && TheW3DShadowManager && fillShadowInfoFromTemplate(tmplate, &shadowInfo))
		{
			// a projectile's decal is ours rather than the template's - never trade it for a volume
			Bool promotedToVolume = tmplate->getShadowType() != SHADOW_NONE &&
									promoteSkinShadowToVolume(m_renderObject, &shadowInfo);
			// a prop we handed a volume the template never asked for falls back the same way
			if (tmplate->getShadowType() == SHADOW_NONE && shadowInfo.m_type == SHADOW_VOLUME)
				promotedToVolume = TRUE;

			DEBUG_ASSERTCRASH(m_shadow == nullptr, ("m_shadow is not null"));
			m_shadow = TheW3DShadowManager->addShadow(m_renderObject, &shadowInfo, draw);

			if (m_shadow == nullptr && promotedToVolume)
			{	// no usable shadow geometry in this model - fall back to the decal the template asked for
				fillShadowInfoFromTemplate(tmplate, &shadowInfo, FALSE);
				m_shadow = TheW3DShadowManager->addShadow(m_renderObject, &shadowInfo, draw);
			}

			if (m_shadow)
			{	m_shadow->enableShadowInvisible(m_fullyObscuredByShroud);
				m_shadow->enableShadowRender(m_shadowEnabled);
			}
		}

		if( m_renderObject )
		{
			// set collision type for render object.  Used by WW3D2 collision code.
			// @fix Accumulate pick types instead of replacing sequentially,
			// so that objects with multiple KindOf flags (e.g. SELECTABLE + FORCEATTACKABLE)
			// are pickable by any matching pick type query.
			{
				int collType = 0;
				if (tmplate->isKindOf(KINDOF_SELECTABLE))
					collType |= PICK_TYPE_SELECTABLE;
				if (tmplate->isKindOf(KINDOF_SHRUBBERY))
					collType |= PICK_TYPE_SHRUBBERY;
				if (tmplate->isKindOf(KINDOF_MINE))
					collType |= PICK_TYPE_MINES;
				if (tmplate->isKindOf(KINDOF_FORCEATTACKABLE))
					collType |= PICK_TYPE_FORCEATTACKABLE;
				if (tmplate->isKindOf(KINDOF_CLICK_THROUGH))
					collType = 0;
				m_renderObject->Set_Collision_Type( collType );
			}

			Object *obj = draw->getObject();
 			if( obj )
   		{

				// for non bridge objects we adjust some collision types
				if( obj->isKindOf( KINDOF_BRIDGE ) == FALSE &&
						obj->isKindOf( KINDOF_BRIDGE_TOWER ) == FALSE )
				{

					if( obj->isKindOf( KINDOF_STRUCTURE ) && draw->getModelConditionFlags().test( MODELCONDITION_RUBBLE ) )
					{
	 					//A dead building, -- don't allow the user to click on rubble! Treat it as a location instead.
	   				m_renderObject->Set_Collision_Type( 0 );
					}
					else if( obj->isEffectivelyDead() )
					{
 						//A dead object, -- don't allow the user to click on rubble/hulks! Treat it as a location instead.
	   				m_renderObject->Set_Collision_Type( 0 );
					}
				}
   		}

			// add render object to our scene
			if (W3DDisplay::m_3DScene != nullptr)
				W3DDisplay::m_3DScene->Add_Render_Object(m_renderObject);

			UAAfterimage_replacedBy(uaOld, m_renderObject, draw->getID());

			// tie in our drawable as the user data pointer in the render object
			m_renderObject->Set_User_Data(draw->getDrawableInfo());

			//We created a new render object so we need to preserve the visibility state
			//of the previous render object.
			if (draw->isDrawableEffectivelyHidden())
			{
				m_renderObject->Set_Hidden(TRUE);
				if (m_shadow)
					m_shadow->enableShadowRender(FALSE);
				m_shadowEnabled = FALSE;
			}

			//
			// set the transform for the new model to that we saved before, we do this so that the
			// model transition is smooth and will immediately appear at the same orientation and location
			// as the previous one
			//
			m_renderObject->Set_Transform(transform);
			onRenderObjRecreated();
		}
	}
	else
	{

		//BONEPOS_LOG(("validateStuff() from within W3DModelDraw::setModelState()"));
		//BONEPOS_DUMPREAL(getDrawable()->getScale());

		newState->validateStuff(m_renderObject, getDrawable()->getScale(), getW3DModelDrawModuleData()->m_extraPublicBones);
		rebuildWeaponRecoilInfo(newState);

		// ensure that any muzzle flashes from the *previous* state, are hidden...
//		hideAllMuzzleFlashes(m_curState, m_renderObject);// moved to above

		doHideShowSubObjs(&newState->m_hideShowVec);
	}
	hideAllHeadlights(m_hideHeadlights);

	const ModelConditionInfo* prevState = m_curState;	// save, to pass to adjustAnimation (could be null)
	m_curState = newState;
	m_nextState = nextState;
	m_nextStateAnimLoopDuration = NO_NEXT_DURATION;
	adjustAnimation(prevState, prevAnimFraction);
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::replaceModelConditionState(const ModelConditionFlags& c)
{
	m_hideHeadlights = c.test(MODELCONDITION_NIGHT) ? false : true;

	const ModelConditionInfo* info = findBestInfo(c);
	if (info)
		setModelState(info);

	hideAllHeadlights(m_hideHeadlights);
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::setSelectable(Bool selectable)
{
	// set collision type for render object.  Used by WW3D2 collision code.
	if( m_renderObject )
	{
		int current = m_renderObject->Get_Collision_Type();
		if (selectable) {
			current |= PICK_TYPE_SELECTABLE;
		} else {
			current &= ~PICK_TYPE_SELECTABLE;
		}
		m_renderObject->Set_Collision_Type(current);
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::replaceIndicatorColor(Color color)
{
	const Int uaLook = getDrawable() ? UASkin_of(getDrawable()->getObject()) : 0;	// UA build: a paint also covers the parts that keep their colour
	if (!getW3DModelDrawModuleData()->m_okToChangeModelColor)
	{
		if (UASkin_inColor(m_hexColor) == uaLook)
			return;
		color = m_hexColor;
	}

	if (getRenderObject())
	{
		Int newColor = (color == 0) ? 0 : UASkin_color(color | 0xFF000000, uaLook);
		if (newColor != m_hexColor)
		{
			m_hexColor = newColor;

			// set these to nullptr to force a regen of everything in setModelState.
			const ModelConditionInfo* tmp = m_curState;
			m_curState = nullptr;
			m_nextState = nullptr;
			m_nextStateAnimLoopDuration = NO_NEXT_DURATION;
			setModelState(tmp);
		}
	}
}

//-------------------------------------------------------------------------------------------------
// this method must ONLY be called from the client, NEVER From the logic, not even indirectly.
Bool W3DModelDraw::clientOnly_getRenderObjInfo(Coord3D* pos, Real* boundingSphereRadius, Matrix3D* transform) const
{
	if (!m_renderObject)
		return false;

	Vector3 objPos = m_renderObject->Get_Position();	//get position of object
	pos->x = objPos.X;
	pos->y = objPos.Y;
	pos->z = objPos.Z;

	*transform = m_renderObject->Get_Transform();
	*boundingSphereRadius = m_renderObject->Get_Bounding_Sphere().Radius;

	return true;
}

//-------------------------------------------------------------------------------------------------
Bool W3DModelDraw::getProjectileLaunchOffset(
	const ModelConditionFlags& condition,
	WeaponSlotType wslot,
	Int specificBarrelToUse,
	Matrix3D* launchPos,
	WhichTurretType tur,
	Coord3D* turretRotPos,
	Coord3D* turretPitchPos
) const
{
	/*
		Note, this recalcs the state every time, rather than using m_curState,
		because m_curState could be a transition state, and we really need
		to get the pristine bone(s) for the state that logic believes to be current,
		not the one the client might currently be using...
	*/
	const ModelConditionInfo* stateToUse = findBestInfo(condition);
	if (!stateToUse)
	{
		CRCDEBUG_LOG(("can't find best info"));
		//BONEPOS_LOG(("can't find best info"));
		return false;
	}
#if defined(RTS_DEBUG)
	CRCDEBUG_LOG(("W3DModelDraw::getProjectileLaunchOffset() for %s",
		stateToUse->getDescription().str()));
#endif

#ifdef INTENSE_DEBUG
	AsciiString flags;
	for (Int i=0; i<condition.size(); ++i)
	{
		if (condition.test(i))
		{
			if (flags.isNotEmpty())
				flags.concat(',');
			flags.concat(condition.getNameFromSingleBit(i));
		}
	}
#endif // INTENSE_DEBUG

	const W3DModelDrawModuleData* d = getW3DModelDrawModuleData();
	//CRCDEBUG_LOG(("validateStuffs() from within W3DModelDraw::getProjectileLaunchOffset()"));
	//DUMPREAL(getDrawable()->getScale());
	//BONEPOS_LOG(("validateStuffs() from within W3DModelDraw::getProjectileLaunchOffset()"));
	//BONEPOS_DUMPREAL(getDrawable()->getScale());
	stateToUse->validateStuff(nullptr, getDrawable()->getScale(), d->m_extraPublicBones);

	DEBUG_ASSERTCRASH(stateToUse->m_transitionSig == NO_TRANSITION,
		("It is never legal to getProjectileLaunchOffset from a Transition state (they vary on a per-client basis)... however, we can fix this (see srj)\n"));

	DEBUG_ASSERTCRASH(specificBarrelToUse >= 0, ("specificBarrelToUse should now always be explicit"));

#ifdef CACHE_ATTACH_BONE
#else
	Coord3D techOffset;
	techOffset.zero();
	// must use pristine bone here since the result is used by logic
	Matrix3D pivot;
	if (d->m_attachToDrawableBone.isNotEmpty() &&
			getDrawable()->getPristineBonePositions( d->m_attachToDrawableBone.str(), 0, nullptr, &pivot, 1 ) == 1)
	{
		pivot.Pre_Rotate_Z(getDrawable()->getOrientation());
		techOffset.x = pivot.Get_X_Translation();
		techOffset.y = pivot.Get_Y_Translation();
		techOffset.z = pivot.Get_Z_Translation();
	}
#endif

	CRCDEBUG_LOG(("wslot = %d", wslot));
	const ModelConditionInfo::WeaponBarrelInfoVec& wbvec = stateToUse->m_weaponBarrelInfoVec[wslot];
	if( wbvec.empty() )
	{
		// Can't find the launch pos, but they might still want the other info they asked for
		CRCDEBUG_LOG(("empty wbvec"));
		//BONEPOS_LOG(("empty wbvec"));
		launchPos = nullptr;
	}
	else
	{
		if (specificBarrelToUse < 0 || specificBarrelToUse >= wbvec.size())
			specificBarrelToUse = 0;

		if (launchPos)
		{
			CRCDEBUG_LOG(("specificBarrelToUse = %d", specificBarrelToUse));
			*launchPos = wbvec[specificBarrelToUse].m_projectileOffsetMtx;

			if (tur != TURRET_INVALID)
			{
				launchPos->Pre_Rotate_Z(stateToUse->m_turrets[tur].m_turretArtAngle);
				launchPos->Pre_Rotate_Y(-stateToUse->m_turrets[tur].m_turretArtPitch);
			}
#ifdef CACHE_ATTACH_BONE
#else
			launchPos->Adjust_Translation( Vector3( techOffset.x, techOffset.y, techOffset.z ) );
#endif

			if (UADrawn_size(getDrawable()) != 1.0f)		// UA build: a rocket leaves the tube where it is seen; the same on every computer
				launchPos->Set_Translation(launchPos->Get_Translation() * UADrawn_size(getDrawable()));

			DUMPMATRIX3D(launchPos);
		}
	}

	if (turretRotPos)
		turretRotPos->zero();
	if (turretPitchPos)
		turretPitchPos->zero();

	if (tur != TURRET_INVALID)
	{
#ifdef CACHE_ATTACH_BONE
		const Vector3* offset = d->getAttachToDrawableBoneOffset(getDrawable());
#endif
		const ModelConditionInfo::TurretInfo& turInfo = stateToUse->m_turrets[tur];
		if (turretRotPos)
		{
			if (turInfo.m_turretAngleNameKey != NAMEKEY_INVALID &&
					!stateToUse->findPristineBonePos(turInfo.m_turretAngleNameKey, *turretRotPos))
			{
				DEBUG_CRASH(("*** ASSET ERROR: TurretBone %s not found!",KEYNAME(turInfo.m_turretAngleNameKey).str()));
			}
#ifdef CACHE_ATTACH_BONE
			if (offset)
			{
				turretRotPos->x += offset->X;
				turretRotPos->y += offset->Y;
				turretRotPos->z += offset->Z;
			}
#endif
		}
		if (turretPitchPos)
		{
			if (turInfo.m_turretPitchNameKey != NAMEKEY_INVALID &&
					!stateToUse->findPristineBonePos(turInfo.m_turretPitchNameKey, *turretPitchPos))
			{
				DEBUG_CRASH(("*** ASSET ERROR: TurretBone %s not found!",KEYNAME(turInfo.m_turretPitchNameKey).str()));
			}
#ifdef CACHE_ATTACH_BONE
			if (offset)
			{
				turretPitchPos->x += offset->X;
				turretPitchPos->y += offset->Y;
				turretPitchPos->z += offset->Z;
			}
#endif
		}
	}
	return launchPos != nullptr;// return if LaunchPos is valid or not
}

//-------------------------------------------------------------------------------------------------
Int W3DModelDraw::getPristineBonePositionsForConditionState(
	const ModelConditionFlags& condition,
	const char* boneNamePrefix,
	Int startIndex,
	Coord3D* positions,
	Matrix3D* transforms,
	Int maxBones
) const
{
	/*
		Note, this recalcs the state every time, rather than using m_curState,
		because m_curState could be a transition state, and we really need
		to get the pristine bone(s) for the state that logic believes to be current,
		not the one the client might currently be using...
	*/
	const ModelConditionInfo* stateToUse = findBestInfo(condition);
	if (!stateToUse)
		return 0;

//	if (isValidTimeToCalcLogicStuff())
//	{
//		CRCDEBUG_LOG(("W3DModelDraw::getPristineBonePositionsForConditionState() - state = '%s'",
//			stateToUse->getDescription().str()));
//		//CRCDEBUG_LOG(("renderObject == nullptr: %d", (stateToUse==m_curState)?(m_renderObject == nullptr):1));
//	}

	//BONEPOS_LOG(("validateStuff() from within W3DModelDraw::getPristineBonePositionsForConditionState()"));
	//BONEPOS_DUMPREAL(getDrawable()->getScale());
	// we must call this every time we set m_nextState, to ensure cached bones are happy
	stateToUse->validateStuff(
		// if the state is the current state, pass in the current render object
		// so that we don't have to re-create it!
		stateToUse == m_curState ? m_renderObject : nullptr,
		getDrawable()->getScale(),
		getW3DModelDrawModuleData()->m_extraPublicBones);

	const int MAX_BONE_GET = 64;
	Matrix3D tmpMtx[MAX_BONE_GET];

	if (maxBones > MAX_BONE_GET)
		maxBones = MAX_BONE_GET;

	if (transforms == nullptr)
		transforms = tmpMtx;

	Int posCount = 0;
	Int endIndex = (startIndex == 0) ? 0 : 99;
	char buffer[256];
	Int i = startIndex;
	for (; i <= endIndex; ++i)
	{
		if (i == 0)
			strlcpy(buffer, boneNamePrefix, ARRAY_SIZE(buffer));
		else
			snprintf(buffer, ARRAY_SIZE(buffer), "%s%02d", boneNamePrefix, i);

		for (char *c = buffer; c && *c; ++c)
		{
			// convert to all-lowercase since that's how we filled in the map
			*c = tolower(*c);
		}

		const Matrix3D* mtx = stateToUse->findPristineBone(NAMEKEY(buffer), nullptr);
		if (mtx)
		{
			transforms[posCount] = *mtx;
//			if (isValidTimeToCalcLogicStuff())
//			{
//				DUMPMATRIX3D(mtx);
//			}
		}
		else
		{
			//DEBUG_CRASH(("*** ASSET ERROR: Bone %s not found!",buffer));
			const Object *obj = getDrawable()->getObject();
			if (obj)
				transforms[posCount] = *obj->getTransformMatrix();
			else
				transforms[posCount].Make_Identity();
			break;
		}

		++posCount;
		if (posCount >= maxBones)
			break;
	}

	if (positions && transforms)
	{
		for (i = 0; i < posCount; ++i)
		{
			Vector3 pos = transforms[i].Get_Translation();
			positions[i].x = pos.X;
			positions[i].y = pos.Y;
			positions[i].z = pos.Z;
//			if (isValidTimeToCalcLogicStuff())
//			{
//				DUMPCOORD3D(&(positions[i]));
//			}
		}
	}

//	if (isValidTimeToCalcLogicStuff())
//	{
//		CRCDEBUG_LOG(("end of W3DModelDraw::getPristineBonePositionsForConditionState()"));
//	}

	return posCount;
}


//-------------------------------------------------------------------------------------------------
// (gth) C&C3 Added this accessor for the bounding box of a render object in a W3DModelDraw module
// this method must ONLY be called from the client, NEVER From the logic, not even indirectly.
Bool W3DModelDraw::clientOnly_getRenderObjBoundBox(OBBoxClass * boundbox) const
{
	if (!m_renderObject)
		return false;

	AABoxClass aabox;
	m_renderObject->Get_Obj_Space_Bounding_Box(aabox);

	const Matrix3D& tm = m_renderObject->Get_Transform();

	// build an OBB for this AAB,transform
	OBBoxClass box0(aabox.Center,aabox.Extent);
	OBBoxClass::Transform(tm,box0,boundbox);

	return true;
}


//-------------------------------------------------------------------------------------------------
// (gth) C&C3 Added this accessor for a bone transform in the render object
// this method must ONLY be called from the client, NEVER From the logic, not even indirectly.
Bool W3DModelDraw::clientOnly_getRenderObjBoneTransform(const AsciiString & boneName,Matrix3D * set_tm) const
{
	if (!m_renderObject) {
		return false;
	}

	int idx = m_renderObject->Get_Bone_Index(boneName.str());
	if (idx == 0) {
		set_tm->Make_Identity();
		return false;
	} else {
		*set_tm = m_renderObject->Get_Bone_Transform(idx);
		return true;
	}
}


//-------------------------------------------------------------------------------------------------
Bool W3DModelDraw::getCurrentWorldspaceClientBonePositions(const char* boneName, Matrix3D& transform) const
{
	if (!m_renderObject)
		return false;

	Int boneIndex = m_renderObject->Get_Bone_Index(boneName);
	if (boneIndex == 0)
		return false;

	transform = m_renderObject->Get_Bone_Transform(boneIndex);
	return true;
}

//-------------------------------------------------------------------------------------------------
Int W3DModelDraw::getCurrentBonePositions(
	const char* boneNamePrefix,
	Int startIndex,
	Coord3D* positions,
	Matrix3D* transforms,
	Int maxBones
) const
{
	const int MAX_BONE_GET = 64;
	Matrix3D tmpMtx[MAX_BONE_GET];

	if (maxBones > MAX_BONE_GET)
		maxBones = MAX_BONE_GET;

	if (transforms == nullptr)
		transforms = tmpMtx;

	if( !m_renderObject )
		return 0;

	// ugh... kill the mtx so we get it in modelspace, not world space
	Matrix3D originalTransform = m_renderObject->Get_Transform();	// save the transform
// which is faster: slamming the xform (and invalidating the objects xforms)
// or inverting it ourself? gotta profile to see. (srj)
#define DO_INV
#ifdef DO_INV
	Matrix3D inverse;
	originalTransform.Get_Orthogonal_Inverse(inverse);
	inverse.Scale(getDrawable()->getScale());
#else
	Matrix3D tmp(true);
	tmp.Scale(getDrawable()->getScale());
	m_renderObject->Set_Transform(tmp);					// set to identity transform
#endif

	Int posCount = 0;
	Int endIndex = (startIndex == 0) ? 0 : 99;
	char buffer[256];
	Int i = startIndex;
	for (; i <= endIndex; ++i)
	{
		if (i == 0)
			strlcpy(buffer, boneNamePrefix, ARRAY_SIZE(buffer));
		else
			snprintf(buffer, ARRAY_SIZE(buffer), "%s%02d", boneNamePrefix, i);

		Int boneIndex = m_renderObject->Get_Bone_Index(buffer);
		if (boneIndex == 0)
			break;

		transforms[posCount] = m_renderObject->Get_Bone_Transform(boneIndex);
#ifdef DO_INV
		transforms[posCount].preMul(inverse);
#endif
		//DEBUG_ASSERTCRASH(!m_renderObject->Is_Bone_Captured(boneIndex), ("bone is captured!"));

		++posCount;
		if (posCount >= maxBones)
			break;
	}

	if (positions && transforms)
	{
		for (i = 0; i < posCount; ++i)
		{
			Vector3 pos = transforms[i].Get_Translation();
			positions[i].x = pos.X;
			positions[i].y = pos.Y;
			positions[i].z = pos.Z;
		}
	}

#ifdef DO_INV
#else
	m_renderObject->Set_Transform(originalTransform);					// restore it
#endif

	return posCount;
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::reactToTransformChange( const Matrix3D* oldMtx,
																					 const Coord3D* oldPos,
																					 Real oldAngle )
{

	// set the position of our render object
	if( m_renderObject )
	{
		Matrix3D mtx = *getDrawable()->getTransformMatrix();
		adjustTransformMtx(mtx);
		m_renderObject->Set_Transform(mtx);
	}

	if (m_trackRenderObject)
	{
		Object *obj = getDrawable()->getObject();
		const Coord3D* pos = getDrawable()->getPosition();

		if ( m_fullyObscuredByShroud || obj->testStatus( OBJECT_STATUS_STEALTHED ) == TRUE )
		{
				m_trackRenderObject->addCapEdgeToTrack(pos->x, pos->y);
		}
		else
		{
			if (obj && obj->isSignificantlyAboveTerrain())
			{
				m_trackRenderObject->setAirborne();
			}
			m_trackRenderObject->addEdgeToTrack(pos->x, pos->y);
		}
	}
}

//-------------------------------------------------------------------------------------------------
const ModelConditionInfo* W3DModelDraw::findBestInfo(const ModelConditionFlags& c) const
{
	return getW3DModelDrawModuleData()->findBestInfo(c);
}

//-------------------------------------------------------------------------------------------------
Int W3DModelDraw::getBarrelCount(WeaponSlotType wslot) const
{
	return (m_curState && (m_curState->m_validStuff & ModelConditionInfo::BARRELS_VALID)) ?
		m_curState->m_weaponBarrelInfoVec[wslot].size() : 0;
}

//-------------------------------------------------------------------------------------------------
Bool W3DModelDraw::handleWeaponFireFX(WeaponSlotType wslot, Int specificBarrelToUse, const FXList* fxl, Real weaponSpeed, const Coord3D* victimPos, Real damageRadius)
{
	DEBUG_ASSERTCRASH(specificBarrelToUse >= 0, ("specificBarrelToUse should now always be explicit"));

	if (!m_curState || !(m_curState->m_validStuff & ModelConditionInfo::BARRELS_VALID))
		return false;

	const ModelConditionInfo::WeaponBarrelInfoVec& wbvec = m_curState->m_weaponBarrelInfoVec[wslot];
	if (wbvec.empty())
	{
		// don't do this... some other module of our drawable may have handled it.
		// just return false and let the caller sort it out.
		// FXList::doFXPos(fxl, getDrawable()->getPosition(), getDrawable()->getTransformMatrix(), weaponSpeed, victimPos);
		return false;
	}

	Bool handled = false;

	// GeneralsX @bugfix Moortu 02/11/2026 Reject barrel indices equal to the barrel count (#379)
	if (specificBarrelToUse < 0 || specificBarrelToUse >= (Int)wbvec.size())
		specificBarrelToUse = 0;

	const ModelConditionInfo::WeaponBarrelInfo& info = wbvec[specificBarrelToUse];

	if (fxl)
	{
		if (info.m_fxBone && m_renderObject)
		{
			const Object *logicObject = getDrawable()->getObject();// This is slow, so store it
			if( ! m_renderObject->Is_Hidden() || (logicObject == nullptr) )
			{
				// I can ask the drawable's bone position if I am not hidden (if I have no object I have no choice)
				const Matrix3D& mtx = m_renderObject->Get_Bone_Transform(info.m_fxBone);
				Coord3D pos;
				pos.x = mtx.Get_X_Translation();
				pos.y = mtx.Get_Y_Translation();
				pos.z = mtx.Get_Z_Translation();
				FXList::doFXPos(fxl, &pos, &mtx, weaponSpeed, victimPos, damageRadius);
			}
			else
			{
				// Else, I should just use my logic position for the effect placement.
				// Things in transports regularly fire from inside (hidden), so this is not weird.
				const Matrix3D *mtx;
				Coord3D pos;
				mtx = logicObject->getTransformMatrix();
				pos = *(logicObject->getPosition());
				/** @todo Once Firepoint bones are actually implemented, this matrix will become correct.
				// Unless of course they decide to not have the tracers come out of the windows, but rather go towards the target.
				// In that case, tracers will have to be rewritten to be "point towards secondary" instead of
				// "point straight ahead" which assumes we are facing the target.
				*/
				FXList::doFXPos(fxl, &pos, mtx, weaponSpeed, victimPos, damageRadius);
			}

			handled = true;
		}
		else
		{
			DEBUG_LOG(("*** no FXBone found for a non-null FXL"));
		}
	}

	if (info.m_recoilBone && info.m_fxBone)
		uaShotRocks(info.m_fxBone);

	if (info.m_recoilBone || info.m_muzzleFlashBone)
	{
		//DEBUG_LOG(("START muzzleflash %08lx for Draw %08lx state %s at frame %d",info.m_muzzleFlashBone,this,m_curState->m_description.str(),TheGameLogic->getFrame()));
		// GeneralsX @bugfix Moortu 02/11/2026 Guard recoil info indexing and resize when barrels validated late (#379)
		// The recoil list is sized when the model state is set. If that happened before the shared
		// barrel info of the state was validated (it is only built during a logic update), the list
		// is still empty here. Size all slots to their barrel list now, instead of indexing past its end.
		for (int s = 0; s < WEAPONSLOT_COUNT; ++s)
		{
			const ModelConditionInfo::WeaponBarrelInfoVec& bvec = m_curState->m_weaponBarrelInfoVec[s];
			WeaponRecoilInfoVec& rvec = m_weaponRecoilInfoVec[s];
			if (rvec.size() < bvec.size())
			{
				WeaponRecoilInfo tmp;
				rvec.resize(bvec.size(), tmp);
			}
		}
		WeaponRecoilInfo& recoil = m_weaponRecoilInfoVec[wslot][specificBarrelToUse];
		recoil.m_quick = recoil.m_state != WeaponRecoilInfo::IDLE;
		recoil.m_state = WeaponRecoilInfo::RECOIL_START;
		recoil.m_recoilRate = getW3DModelDrawModuleData()->m_initialRecoil;
		if (info.m_muzzleFlashBone != 0)
			info.setMuzzleFlashHidden(m_renderObject, false);
	}

	return handled;
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::setAnimationLoopDuration(UnsignedInt numFrames)
{
// this is never defined -- srj
#ifdef NO_DURATIONS_ON_TRANSITIONS
	if (m_curState != nullptr && m_curState->m_transition != NO_TRANSITION &&
			m_nextState != nullptr && m_nextState->m_transition == NO_TRANSITION)
	{
		DEBUG_LOG(("deferring pending duration of %d frames",numFrames));
		m_nextStateAnimLoopDuration = numFrames;
		return;
	}

	m_nextStateAnimLoopDuration = NO_NEXT_DURATION;
	DEBUG_ASSERTCRASH(m_curState != nullptr && m_curState->m_transition == NO_TRANSITION, ("Hmm, setAnimationLoopDuration on a transition state is probably not right... see srj"));
#else
	m_nextStateAnimLoopDuration = NO_NEXT_DURATION;
#endif
	Real desiredDurationInMsec = ceilf(numFrames * MSEC_PER_LOGICFRAME_REAL);
	setCurAnimDurationInMsec(desiredDurationInMsec);
}

//-------------------------------------------------------------------------------------------------
/**
	similar to the above, but assumes that the current state is a "ONCE",
	and is smart about transition states... if there is a transition state
	"in between", it is included in the completion time.
*/
void W3DModelDraw::setAnimationCompletionTime(UnsignedInt numFrames)
{
	if (m_curState != nullptr && m_curState->m_transitionSig != NO_TRANSITION && m_curState->m_animations.size() > 0 &&
			m_nextState != nullptr && m_nextState->m_transitionSig == NO_TRANSITION && m_nextState->m_animations.size() > 0)
	{
		// we have a transition; split up the time suitably.
		// note that this is just a guess, and assumes that the states
		// have only one anim each (or, if multiple, that they are
		// all pretty close in natural duration)
		const Real t1 = m_curState->m_animations.front().getNaturalDurationInMsec();
		const Real t2 = m_nextState->m_animations.front().getNaturalDurationInMsec();
		UnsignedInt transTime = REAL_TO_INT_FLOOR((numFrames * t1) / (t1 + t2));
		setAnimationLoopDuration(transTime);
		m_nextStateAnimLoopDuration = numFrames - transTime;
	}
	else
	{
		setAnimationLoopDuration(numFrames);
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::setAnimationFrame( int frame )
{
	if( m_renderObject && m_whichAnimInCurState >= 0 )
	{
		const W3DAnimationInfo& animInfo = m_curState->m_animations[ m_whichAnimInCurState ];
		HAnimClass* animHandle = animInfo.getAnimHandle();	// note that this now returns an ADDREFED handle, which must be released by the caller!
		m_renderObject->Set_Animation( animHandle, frame );
		REF_PTR_RELEASE(animHandle);
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::setPauseAnimation(Bool pauseAnim)
{
	if (m_pauseAnimation == pauseAnim)
	{
		return;
	}

	m_pauseAnimation = pauseAnim;

	if (m_renderObject && m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD)
	{
		float framenum, dummy;
		int mode, numFrames;

		HLodClass* hlod = (HLodClass*)m_renderObject;
		HAnimClass* anim = hlod->Peek_Animation_And_Info(framenum, numFrames, mode, dummy);
		if (anim)
		{
			if (m_pauseAnimation)
			{
				m_animationMode = mode;
				hlod->Set_Animation(anim, framenum, RenderObjClass::ANIM_MODE_MANUAL);
			}
			else
			{
				hlod->Set_Animation(anim, framenum, m_animationMode);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
#ifdef ALLOW_ANIM_INQUIRIES
// srj sez: not sure if this is a good idea, for net sync reasons...
Real W3DModelDraw::getAnimationScrubScalar() const
{
	return getCurAnimDistanceCovered();
}
#endif

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::rebuildWeaponRecoilInfo(const ModelConditionInfo* state)
{
	Int wslot;

	if (state == nullptr)
	{
		for (wslot = 0; wslot < WEAPONSLOT_COUNT; ++wslot)
		{
			m_weaponRecoilInfoVec[wslot].clear();
		}
	}
	else
	{
		for (wslot = 0; wslot < WEAPONSLOT_COUNT; ++wslot)
		{
			Int ncount = state->m_weaponBarrelInfoVec[wslot].size();
			if (m_weaponRecoilInfoVec[wslot].size() != ncount)
			{
				WeaponRecoilInfo tmp;
				m_weaponRecoilInfoVec[wslot].resize(ncount, tmp);
			}

			for (WeaponRecoilInfoVec::iterator it = m_weaponRecoilInfoVec[wslot].begin(); it != m_weaponRecoilInfoVec[wslot].end(); ++it)
			{
				it->clear();
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** Preload any assets for the time of day requested */
//-------------------------------------------------------------------------------------------------
void W3DModelDraw::preloadAssets( TimeOfDay timeOfDay )
{
	const W3DModelDrawModuleData *modData = getW3DModelDrawModuleData();

	if( modData )
		modData->preloadAssets( timeOfDay, getDrawable()->getScale() );
}

//-------------------------------------------------------------------------------------------------
Bool W3DModelDraw::isVisible() const
{
	return (m_renderObject && m_renderObject->Is_Really_Visible());
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::updateProjectileClipStatus( UnsignedInt shotsRemaining, UnsignedInt maxShots, WeaponSlotType slot )
{
	if ((getW3DModelDrawModuleData()->m_projectileBoneFeedbackEnabledSlots & (1 << slot)) == 0)
		return; // Only if specified.

	if (getW3DModelDrawModuleData()->m_uaVolleyLauncher)
		return;	// UA build: uaUpdateVolley() does it, also while nothing is attacked

	doHideShowProjectileObjects( shotsRemaining, maxShots, slot );// Means effectively, show m of n.
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::updateDrawModuleSupplyStatus( Int , Int currentSupply )
{
	// This level only cares if you have anything or not
	if( currentSupply > 0 )
	{
		getDrawable()->setModelConditionState( MODELCONDITION_CARRYING );
	}
	else
	{
		getDrawable()->clearModelConditionState( MODELCONDITION_CARRYING );
	}
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::doHideShowProjectileObjects( UnsignedInt showCount, UnsignedInt maxCount, WeaponSlotType slot )
{
	// Loop through the projectile bones, and start hiding off the front.  That is, 8,9 means to hide the first only.
	if (maxCount < showCount)
	{
		DEBUG_CRASH(("Someone is trying to show more projectiles than they have.") );
		return;
	}
	Int hideCount = maxCount - showCount;

	std::vector<ModelConditionInfo::HideShowSubObjInfo> showHideVector;
	ModelConditionInfo::HideShowSubObjInfo oneEntry;
	if (m_curState->m_weaponProjectileHideShowName[slot].isEmpty())
	{
		for( UnsignedInt projectileIndex = 0; projectileIndex < maxCount; projectileIndex++ )
		{
			oneEntry.subObjName.format("%s%02d", m_curState->m_weaponProjectileLaunchBoneName[slot].str(), (projectileIndex + 1));
			oneEntry.hide = (projectileIndex < hideCount);
			showHideVector.push_back( oneEntry );
		}
	}
	else
	{
		oneEntry.subObjName = m_curState->m_weaponProjectileHideShowName[slot];
		oneEntry.hide = (0 < hideCount);
		showHideVector.push_back( oneEntry );
	}

	// Rather than duplicate recursive utility stuff, I will build a vector like those used by the main ShowHide setting
	doHideShowSubObjs(&showHideVector);
}

//-------------------------------------------------------------------------------------------------
void W3DModelDraw::updateSubObjects()
{
	if (!m_renderObject)
		return;

	if (!m_subObjectVec.empty())
	{
		for (std::vector<ModelConditionInfo::HideShowSubObjInfo>::const_iterator it = m_subObjectVec.begin(); it != m_subObjectVec.end(); ++it)
		{
			Int objIndex;
			RenderObjClass* subObj;

			if ((subObj = m_renderObject->Get_Sub_Object_By_Name(it->subObjName.str(), &objIndex)) != nullptr)
			{
				subObj->Set_Hidden(it->hide);

				const HTreeClass *htree = m_renderObject->Get_HTree();
				if (htree)
				{
					//get the bone of this subobject so we can hide all other child objects that use this bone
					//as a parent.
					Int boneIdx = m_renderObject->Get_Sub_Object_Bone_Index(0, objIndex);
					doHideShowBoneSubObjs( it->hide, m_renderObject->Get_Num_Sub_Objects(), boneIdx, m_renderObject, htree);
				}
				subObj->Release_Ref();
			}
			else
			{
				DEBUG_CRASH(("*** ASSET ERROR: SubObject %s not found (%s)!",it->subObjName.str(),getDrawable()->getTemplate()->getName().str()));
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void W3DModelDraw::crc( Xfer *xfer )
{

	// extend base class
	DrawModule::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version
	* 2: Added animation frame (CBD)
	*/
// ------------------------------------------------------------------------------------------------
void W3DModelDraw::xfer( Xfer *xfer )
{

	// version
	const XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	DrawModule::xfer( xfer );

	// weapon recoil info vectors
	UnsignedByte recoilInfoCount;
	WeaponRecoilInfo weaponRecoilInfo;
	for( Int i = 0; i < WEAPONSLOT_COUNT; ++i )
	{

		// count of data here
		recoilInfoCount = m_weaponRecoilInfoVec[ i ].size();
		xfer->xferUnsignedByte( &recoilInfoCount );
		if( xfer->getXferMode() == XFER_SAVE )
		{

			WeaponRecoilInfoVec::const_iterator it;
			for( it = m_weaponRecoilInfoVec[ i ].begin(); it != m_weaponRecoilInfoVec[ i ].end(); ++it )
			{

				// state
				weaponRecoilInfo.m_state = (*it).m_state;
				xfer->xferUser( &weaponRecoilInfo.m_state, sizeof( WeaponRecoilInfo::RecoilState ) );

				// shift
				weaponRecoilInfo.m_shift = (*it).m_shift;
				xfer->xferReal( &weaponRecoilInfo.m_shift );

				// recoil rate
				weaponRecoilInfo.m_recoilRate = (*it).m_recoilRate;
				xfer->xferReal( &weaponRecoilInfo.m_recoilRate );

			}

		}
		else
		{

			// clear this list before loading
			m_weaponRecoilInfoVec[ i ].clear();

			// read each data item
			for( Int j = 0; j < recoilInfoCount; ++j )
			{

				// read state
				xfer->xferUser( &weaponRecoilInfo.m_state, sizeof( WeaponRecoilInfo::RecoilState ) );

				// read shift
				xfer->xferReal( &weaponRecoilInfo.m_shift );

				// read recoil rate
				xfer->xferReal( &weaponRecoilInfo.m_recoilRate );

				// stuff it in the vector
				m_weaponRecoilInfoVec[ i ].push_back( weaponRecoilInfo );

			}

		}

	}

	// sub object vector
	UnsignedByte subObjectCount = m_subObjectVec.size();
	xfer->xferUnsignedByte( &subObjectCount );
	ModelConditionInfo::HideShowSubObjInfo hideShowSubObjInfo;
	if( xfer->getXferMode() == XFER_SAVE )
	{

		std::vector<ModelConditionInfo::HideShowSubObjInfo>::const_iterator it;
		for( it = m_subObjectVec.begin(); it != m_subObjectVec.end(); ++it )
		{

			// sub object name
			hideShowSubObjInfo.subObjName = (*it).subObjName;
			xfer->xferAsciiString( &hideShowSubObjInfo.subObjName );

			// hide
			hideShowSubObjInfo.hide = (*it).hide;
			xfer->xferBool( &hideShowSubObjInfo.hide );

		}

	}
	else
	{

		// the vector must be empty
		m_subObjectVec.clear();

		// read each data item
		for( UnsignedByte i = 0; i < subObjectCount; ++i )
		{

			// name
			xfer->xferAsciiString( &hideShowSubObjInfo.subObjName );

			// hide
			xfer->xferBool( &hideShowSubObjInfo.hide );

			// stuff in vector
			m_subObjectVec.push_back( hideShowSubObjInfo );

		}

	}

	// animation
	if( version >= 2 )
	{

		if( xfer->getXferMode() == XFER_SAVE )
		{
				// srj sez: don't save info for transition states, since we can't really
				// restore them effectively.
			if ( m_renderObject &&
					m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD &&
					m_curState &&
					m_curState->m_transitionSig == NO_TRANSITION )
			{

				// cast to HLod
				HLodClass *hlod = (HLodClass*)m_renderObject;

				// get animation info
				Int mode, numFrames;
				Real frame, dummy;
				HAnimClass *anim = hlod->Peek_Animation_And_Info( frame, numFrames, mode, dummy );

				// animation data is present
				Bool present = anim ? TRUE : FALSE;
				xfer->xferBool( &present );

				// if animation data is present
				if( anim )
				{

					// xfer mode
					xfer->xferInt( &mode );

					//
					// xfer frame as a fraction (this will allow the animations to change
					// in future patches but will still be mostly correct)
					//
					Real percent = frame / INT_TO_REAL( anim->Get_Num_Frames()-1 );
					xfer->xferReal( &percent );

				}

			}
			else
			{

				// animation data is *NOT* present
				Bool present = FALSE;
				xfer->xferBool( &present );

			}

		}
		else
		{

			// read animation present flag
			Bool present;
			xfer->xferBool( &present );

			if( present )
			{

				{
					// read mode
					Int mode;
					xfer->xferInt( &mode );		// note, this will be ignored
				}

				// read percent
				Real percent;
				xfer->xferReal( &percent );

				//
				// cast render object to HLod, if this is no longer possible we have read the
				// data already and can just ignore it
				//
				if( m_renderObject && m_renderObject->Class_ID() == RenderObjClass::CLASSID_HLOD )
				{
					HLodClass *hlod = (HLodClass *)m_renderObject;

					// get anim
					HAnimClass *anim = hlod->Peek_Animation();

					// set animation data
					if( anim )
					{

						// figure out frame number given percent written in file and total frames on anim
						Real frame = percent * INT_TO_REAL( anim->Get_Num_Frames()-1 );

						float dummy1, dummy2;
						int curMode, dummy3;
						hlod->Peek_Animation_And_Info(dummy1, dummy3, curMode, dummy2);

						// srj sez: do not change the animation mode. it's too risky, since if you change (say) a non-looping
						// to a looping, something might break since it could rely on that anim terminating.

						// set animation data
						hlod->Set_Animation( anim, frame, curMode );

					}

				}

			}

		}

	}

	// when loading, update the sub objects if we have any
	if( xfer->getXferMode() == XFER_LOAD && m_subObjectVec.empty() == FALSE )
		updateSubObjects();

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void W3DModelDraw::loadPostProcess()
{

	// extend base class
	DrawModule::loadPostProcess();

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------

// ------------------------------------------------------------------------------------------------
void W3DModelDrawModuleData::crc( Xfer *x )
{
	xfer(x);
}

// ------------------------------------------------------------------------------------------------
void W3DModelDrawModuleData::xfer( Xfer *x )
{

	// version
	const XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	x->xferVersion( &version, currentVersion );

	for (ModelConditionVector::iterator it = m_conditionStates.begin(); it != m_conditionStates.end(); ++it)
	{
		ModelConditionInfo *info = &(*it);
		x->xferByte(&(info->m_validStuff));
#if defined(RTS_DEBUG)
		x->xferAsciiString(&(info->m_description));
#endif
		if (info->m_validStuff)
		{
			for (PristineBoneInfoMap::iterator bit = info->m_pristineBones.begin(); bit != info->m_pristineBones.end(); ++bit)
			{
				PristineBoneInfo *bone = &(bit->second);
				x->xferInt(&(bone->boneIndex));
				x->xferUser(&(bone->mtx), sizeof(Matrix3D));
			}
			Int i=0;
			for (; i<MAX_TURRETS; ++i)
			{
				x->xferInt(&(info->m_turrets[i].m_turretAngleBone));
				x->xferInt(&(info->m_turrets[i].m_turretPitchBone));
			}
			for (i=0; i<WEAPONSLOT_COUNT; ++i)
			{
				for (ModelConditionInfo::WeaponBarrelInfoVec::iterator wit = info->m_weaponBarrelInfoVec[i].begin(); wit != info->m_weaponBarrelInfoVec[i].end(); ++wit)
				{
					x->xferUser(&(wit->m_projectileOffsetMtx), sizeof(Matrix3D));
				}
			}
		}
	}
}

// ------------------------------------------------------------------------------------------------
void W3DModelDrawModuleData::loadPostProcess()
{
}

