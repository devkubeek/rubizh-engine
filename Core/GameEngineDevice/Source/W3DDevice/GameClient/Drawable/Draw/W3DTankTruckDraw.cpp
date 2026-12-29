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

// FILE: W3DTankTruckDraw.cpp
// Draw TankTrucks.  Actually, this draws quad cannon which has both treads and wheels.
// Author: Mark Wilczynski, August 2002

#include <stdlib.h>
#include <math.h>

#include "Common/Thing.h"
#include "Common/ThingFactory.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/UAMud.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameClient/Drawable.h"
#include "GameClient/ParticleSys.h"
#include "W3DDevice/GameClient/W3DGameClient.h"
#include "W3DDevice/GameClient/Module/W3DTankTruckDraw.h"
#include "WW3D2/matinfo.h"

// TheSuperHackers @info Is disabled by default and therefore compatible with the Retail INI setups.
#define SHOW_DEFAULT_TANK_DEBRIS (0)

//-------------------------------------------------------------------------------------------------
W3DTankTruckDrawModuleData::W3DTankTruckDrawModuleData()
	: m_treadAnimationRate(0.0f)
	, m_treadPivotSpeedFraction(0.6f)
	, m_treadDriveSpeedFraction(0.3f)
{
	if constexpr (SHOW_DEFAULT_TANK_DEBRIS)
	{
		m_treadDebrisNameLeft = "TrackDebrisDirtLeft"; // TheSuperHackers @todo Remove data particle names from code
		m_treadDebrisNameRight = "TrackDebrisDirtRight";
	}
}

//-------------------------------------------------------------------------------------------------
W3DTankTruckDrawModuleData::~W3DTankTruckDrawModuleData()
{
}

//-------------------------------------------------------------------------------------------------
void W3DTankTruckDrawModuleData::buildFieldParse(MultiIniFieldParse& p)
{
  W3DModelDrawModuleData::buildFieldParse(p);

	static const FieldParse dataFieldParse[] =
	{
		{ "Dust", INI::parseAsciiString, nullptr, offsetof(W3DTankTruckDrawModuleData, m_dustEffectName) },
		{ "DirtSpray", INI::parseAsciiString, nullptr, offsetof(W3DTankTruckDrawModuleData, m_dirtEffectName) },
		{ "PowerslideSpray", INI::parseAsciiString, nullptr, offsetof(W3DTankTruckDrawModuleData, m_powerslideEffectName) },
		{ "LeftFrontTireBone", INI::parseAsciiString, nullptr, offsetof(W3DTankTruckDrawModuleData, m_frontLeftTireBoneName) },
		{ "RightFrontTireBone", INI::parseAsciiString, nullptr, offsetof(W3DTankTruckDrawModuleData, m_frontRightTireBoneName) },
		{ "LeftRearTireBone", INI::parseAsciiString, nullptr, offsetof(W3DTankTruckDrawModuleData, m_rearLeftTireBoneName) },
		{ "RightRearTireBone", INI::parseAsciiString, nullptr, offsetof(W3DTankTruckDrawModuleData, m_rearRightTireBoneName) },
		{ "MidLeftFrontTireBone", INI::parseAsciiString, nullptr, offsetof(W3DTankTruckDrawModuleData, m_midFrontLeftTireBoneName) },
		{ "MidRightFrontTireBone", INI::parseAsciiString, nullptr, offsetof(W3DTankTruckDrawModuleData, m_midFrontRightTireBoneName) },
		{ "MidLeftRearTireBone", INI::parseAsciiString, nullptr, offsetof(W3DTankTruckDrawModuleData, m_midRearLeftTireBoneName) },
		{ "MidRightRearTireBone", INI::parseAsciiString, nullptr, offsetof(W3DTankTruckDrawModuleData, m_midRearRightTireBoneName) },
		{ "TireRotationMultiplier", INI::parseReal, nullptr, offsetof(W3DTankTruckDrawModuleData, m_rotationSpeedMultiplier) },
		{ "PowerslideRotationAddition", INI::parseReal, nullptr, offsetof(W3DTankTruckDrawModuleData, m_powerslideRotationAddition) },
		{ "TreadDebrisLeft", INI::parseAsciiString, nullptr, offsetof(W3DTankTruckDrawModuleData, m_treadDebrisNameLeft) },
		{ "TreadDebrisRight", INI::parseAsciiString, nullptr, offsetof(W3DTankTruckDrawModuleData, m_treadDebrisNameRight) },
		{ "TreadAnimationRate", INI::parseVelocityReal, nullptr, offsetof(W3DTankTruckDrawModuleData, m_treadAnimationRate) },
		{ "TreadPivotSpeedFraction", INI::parseReal, nullptr, offsetof(W3DTankTruckDrawModuleData, m_treadPivotSpeedFraction) },
		{ "TreadDriveSpeedFraction", INI::parseReal, nullptr, offsetof(W3DTankTruckDrawModuleData, m_treadDriveSpeedFraction) },
		{ nullptr, nullptr, nullptr, 0 }
	};
  p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DTankTruckDraw::W3DTankTruckDraw( Thing *thing, const ModuleData* moduleData ) : W3DModelDraw( thing, moduleData ),
m_effectsInitialized(false), m_wasAirborne(false), m_isPowersliding(false), m_wheelRadius(0), m_frontWheelRotation(0), m_rearWheelRotation(0),
m_frontRightTireBone(0), m_frontLeftTireBone(0), m_rearLeftTireBone(0),m_rearRightTireBone(0),
m_prevRenderObj(nullptr)
{
	//Truck Data
	std::fill(m_truckEffectIDs, m_truckEffectIDs + ARRAY_SIZE(m_truckEffectIDs), INVALID_PARTICLE_SYSTEM_ID);

	m_landingSound = *(thing->getTemplate()->getPerUnitSound("TruckLandingSound"));
	m_powerslideSound = *(thing->getTemplate()->getPerUnitSound("TruckPowerslideSound"));

	//Tank data
	std::fill(m_treadDebrisIDs, m_treadDebrisIDs + ARRAY_SIZE(m_treadDebrisIDs), INVALID_PARTICLE_SYSTEM_ID);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DTankTruckDraw::~W3DTankTruckDraw()
{
	tossWheelEmitters();
	tossTreadEmitters();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DTankTruckDraw::stopMoveDebris()
{
	for (size_t i = 0; i < ARRAY_SIZE(m_treadDebrisIDs); ++i)
	{
		if (ParticleSystem *particleSys = TheParticleSystemManager->findParticleSystem(m_treadDebrisIDs[i]))
		{
			particleSys->stop();
		}
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DTankTruckDraw::tossWheelEmitters()
{
	for (size_t i = 0; i < ARRAY_SIZE(m_truckEffectIDs); ++i)
	{
		if (ParticleSystem *particleSys = TheParticleSystemManager->findParticleSystem(m_truckEffectIDs[i]))
		{
			particleSys->attachToObject(nullptr);
			particleSys->destroy();
		}
		m_truckEffectIDs[i] = INVALID_PARTICLE_SYSTEM_ID;
	}
}

//-------------------------------------------------------------------------------------------------
void W3DTankTruckDraw::setFullyObscuredByShroud(Bool fullyObscured)
{
	if (fullyObscured != getFullyObscuredByShroud())
	{
		if (fullyObscured)
		{
			tossWheelEmitters();
			stopMoveDebris();
		}
		else
		{
			createWheelEmitters();
		}
	}
	W3DModelDraw::setFullyObscuredByShroud(fullyObscured);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
static ParticleSystemID createParticleSystem( const AsciiString &name, const Drawable *drawable )
{
	const ParticleSystemTemplate *sysTemplate = TheParticleSystemManager->findTemplate(name);
	ParticleSystem *particleSys = TheParticleSystemManager->createParticleSystem( sysTemplate );
	if (!particleSys)
		return INVALID_PARTICLE_SYSTEM_ID;

	particleSys->attachToDrawable(drawable);
	// important: mark it as do-not-save, since we'll just re-create it when we reload.
	particleSys->setSaveable(FALSE);
	// they come into being stopped.
	particleSys->stop();

	return particleSys->getSystemID();
}

void W3DTankTruckDraw::createTreadEmitters()
{
	if (getW3DTankTruckDrawModuleData())
	{
		static_assert(ARRAY_SIZE(m_treadDebrisIDs) == 2, "m_treadDebrisIDs array size is expected to be 2");

		if (m_treadDebrisIDs[0] == INVALID_PARTICLE_SYSTEM_ID)
		{
			m_treadDebrisIDs[0] = createParticleSystem(getW3DTankTruckDrawModuleData()->m_treadDebrisNameLeft, getDrawable());
		}
		if (m_treadDebrisIDs[1] == INVALID_PARTICLE_SYSTEM_ID)
		{
			m_treadDebrisIDs[1] = createParticleSystem(getW3DTankTruckDrawModuleData()->m_treadDebrisNameRight, getDrawable());
		}
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DTankTruckDraw::tossTreadEmitters()
{
	for (size_t i = 0; i < ARRAY_SIZE(m_treadDebrisIDs); ++i)
	{
		if (ParticleSystem *particleSys = TheParticleSystemManager->findParticleSystem(m_treadDebrisIDs[i]))
		{
			particleSys->attachToObject(nullptr);
			particleSys->destroy();
		}
		m_treadDebrisIDs[i] = INVALID_PARTICLE_SYSTEM_ID;
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DTankTruckDraw::createWheelEmitters()
{
	if (getDrawable()->isDrawableEffectivelyHidden())
		return;
	if (getW3DTankTruckDrawModuleData())
	{
		const AsciiString *effectNames[3];
		static_assert(ARRAY_SIZE(effectNames) == ARRAY_SIZE(m_truckEffectIDs), "Array size must match");
		effectNames[0] = &getW3DTankTruckDrawModuleData()->m_dustEffectName;
		effectNames[1] = &getW3DTankTruckDrawModuleData()->m_dirtEffectName;
		effectNames[2] = &getW3DTankTruckDrawModuleData()->m_powerslideEffectName;

		for (size_t i = 0; i < ARRAY_SIZE(m_truckEffectIDs); ++i)
		{
			if (m_truckEffectIDs[i] == INVALID_PARTICLE_SYSTEM_ID)
			{
				const ParticleSystemTemplate *sysTemplate = TheParticleSystemManager->findTemplate(*effectNames[i]);
				ParticleSystem *particleSys = TheParticleSystemManager->createParticleSystem( sysTemplate );
				if (particleSys)
				{
					particleSys->attachToObject(getDrawable()->getObject());
					// important: mark it as do-not-save, since we'll just re-create it when we reload.
					particleSys->setSaveable(FALSE);
					m_truckEffectIDs[i] = particleSys->getSystemID();
				}
				else
				{
					if (!effectNames[i]->isEmpty()) {
						DEBUG_LOG(("*** ERROR - Missing particle system '%s' in thing '%s'",
							effectNames[i]->str(), getDrawable()->getObject()->getTemplate()->getName().str()));
					}
				}
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DTankTruckDraw::enableWheelEmitters( Bool enable )
{
	// don't check... if we are hidden the first time thru, then we'll never create the emitters.
	// eg, if we are loading a game and the unit is in a tunnel, he'll never get emitteres even when he exits.
	//if (!m_effectsInitialized)
	{
		createWheelEmitters();
		m_effectsInitialized=true;
	}

	if (ParticleSystem *particleSys = TheParticleSystemManager->findParticleSystem(m_truckEffectIDs[DustEffect]))
	{
		if (enable)
			particleSys->start();
		else
			particleSys->stop();
	}

	if (ParticleSystem *particleSys = TheParticleSystemManager->findParticleSystem(m_truckEffectIDs[DirtEffect]))
	{
		if (enable)
			particleSys->start();
		else
			particleSys->stop();
	}

	if (ParticleSystem *particleSys = TheParticleSystemManager->findParticleSystem(m_truckEffectIDs[PowerslideEffect]))
	{
		if (!enable)
			particleSys->stop();
	}
}
//-------------------------------------------------------------------------------------------------
void W3DTankTruckDraw::updateBones() {
	if( getW3DTankTruckDrawModuleData() )
	{
		//Front tires
		if( !getW3DTankTruckDrawModuleData()->m_frontLeftTireBoneName.isEmpty() )
		{
			m_frontLeftTireBone = getRenderObject()->Get_Bone_Index(getW3DTankTruckDrawModuleData()->m_frontLeftTireBoneName.str());
			DEBUG_ASSERTCRASH(m_frontLeftTireBone, ("Missing front-left tire bone %s in model %s", getW3DTankTruckDrawModuleData()->m_frontLeftTireBoneName.str(), getRenderObject()->Get_Name()));

			m_frontRightTireBone = getRenderObject()->Get_Bone_Index(getW3DTankTruckDrawModuleData()->m_frontRightTireBoneName.str());
			DEBUG_ASSERTCRASH(m_frontRightTireBone, ("Missing front-right tire bone %s in model %s", getW3DTankTruckDrawModuleData()->m_frontRightTireBoneName.str(), getRenderObject()->Get_Name()));

			if (!m_frontRightTireBone )
			{
				m_frontLeftTireBone = 0;
			}
		}
		//Rear tires
		if( !getW3DTankTruckDrawModuleData()->m_rearLeftTireBoneName.isEmpty() )
		{
			m_rearLeftTireBone = getRenderObject()->Get_Bone_Index(getW3DTankTruckDrawModuleData()->m_rearLeftTireBoneName.str());
			DEBUG_ASSERTCRASH(m_rearLeftTireBone, ("Missing rear-left tire bone %s in model %s", getW3DTankTruckDrawModuleData()->m_rearLeftTireBoneName.str(), getRenderObject()->Get_Name()));

			m_rearRightTireBone = getRenderObject()->Get_Bone_Index(getW3DTankTruckDrawModuleData()->m_rearRightTireBoneName.str());
			DEBUG_ASSERTCRASH(m_rearRightTireBone, ("Missing rear-left tire bone %s in model %s", getW3DTankTruckDrawModuleData()->m_rearRightTireBoneName.str(), getRenderObject()->Get_Name()));

			if (!m_rearRightTireBone)
			{
				m_rearLeftTireBone = 0;
			}
		}

		//midFront tires
		if( !getW3DTankTruckDrawModuleData()->m_midFrontLeftTireBoneName.isEmpty() )
		{
			m_midFrontLeftTireBone = getRenderObject()->Get_Bone_Index(getW3DTankTruckDrawModuleData()->m_midFrontLeftTireBoneName.str());
			DEBUG_ASSERTCRASH(m_midFrontLeftTireBone, ("Missing mid-front-left tire bone %s in model %s", getW3DTankTruckDrawModuleData()->m_midFrontLeftTireBoneName.str(), getRenderObject()->Get_Name()));

			m_midFrontRightTireBone = getRenderObject()->Get_Bone_Index(getW3DTankTruckDrawModuleData()->m_midFrontRightTireBoneName.str());
			DEBUG_ASSERTCRASH(m_midFrontRightTireBone, ("Missing mid-front-right tire bone %s in model %s", getW3DTankTruckDrawModuleData()->m_midFrontRightTireBoneName.str(), getRenderObject()->Get_Name()));

			if (!m_midFrontRightTireBone )
			{
				m_midFrontLeftTireBone = 0;
			}
		}

		//midRear tires
		if( !getW3DTankTruckDrawModuleData()->m_midRearLeftTireBoneName.isEmpty() )
		{
			m_midRearLeftTireBone = getRenderObject()->Get_Bone_Index(getW3DTankTruckDrawModuleData()->m_midRearLeftTireBoneName.str());
			DEBUG_ASSERTCRASH(m_midRearLeftTireBone, ("Missing mid-rear-left tire bone %s in model %s", getW3DTankTruckDrawModuleData()->m_midRearLeftTireBoneName.str(), getRenderObject()->Get_Name()));

			m_midRearRightTireBone = getRenderObject()->Get_Bone_Index(getW3DTankTruckDrawModuleData()->m_midRearRightTireBoneName.str());
			DEBUG_ASSERTCRASH(m_midRearRightTireBone, ("Missing mid-rear-right tire bone %s in model %s", getW3DTankTruckDrawModuleData()->m_midRearRightTireBoneName.str(), getRenderObject()->Get_Name()));

			if (!m_midRearRightTireBone)
			{
				m_midRearLeftTireBone = 0;
			}
		}
	}

	m_prevRenderObj = getRenderObject();
}

//-------------------------------------------------------------------------------------------------
void W3DTankTruckDraw::setHidden(Bool h)
{
	W3DModelDraw::setHidden(h);
	if (h)
	{
		enableWheelEmitters(false);
		stopMoveDebris();
	}
}

//-------------------------------------------------------------------------------------------------
void W3DTankTruckDraw::onRenderObjRecreated()
{
	m_prevRenderObj = nullptr;
	m_frontLeftTireBone = 0;
	m_frontRightTireBone = 0;
	m_rearLeftTireBone = 0;
	m_rearRightTireBone = 0;
	m_midFrontLeftTireBone = 0;
	m_midFrontRightTireBone = 0;
	m_midRearLeftTireBone = 0;
	m_midRearRightTireBone = 0;
	updateBones();
	// UA build: with a rate of 0 in the rules the tracks stand still.
	m_prevRenderObj = getRenderObject();
	m_tracks.collect(getW3DTankTruckDrawModuleData()->m_treadAnimationRate ? m_prevRenderObj : nullptr);
	m_wheelRadius = UAGear_wheelRadius(m_prevRenderObj, m_rearLeftTireBone ? m_rearLeftTireBone : m_frontLeftTireBone);
}

/// UA build: the bones of wheels, cab and trailer and the tracks, for every picture
void W3DTankTruckDraw::uaShowGear()
{
	m_tracks.show();
	if (!m_uaGear.known())
		return;
	const UAGearPose p = m_uaGear.shown();
	if (m_frontLeftTireBone || m_rearLeftTireBone)
	{
		Matrix3D wheelXfrm(1);
		if (m_frontLeftTireBone)
		{
			wheelXfrm.Adjust_Z_Translation(p.frontLeft);
			wheelXfrm.Rotate_Z(p.steer);
			wheelXfrm.Rotate_Y(p.turn);
			getRenderObject()->Capture_Bone( m_frontLeftTireBone );
			getRenderObject()->Control_Bone( m_frontLeftTireBone, wheelXfrm );

			wheelXfrm.Make_Identity();
			wheelXfrm.Adjust_Z_Translation(p.frontRight);
			wheelXfrm.Rotate_Z(p.steer);
			wheelXfrm.Rotate_Y(p.turn);
			getRenderObject()->Capture_Bone( m_frontRightTireBone );
			getRenderObject()->Control_Bone( m_frontRightTireBone, wheelXfrm );
		}
		if (m_rearLeftTireBone)
		{
			wheelXfrm.Make_Identity();
			wheelXfrm.Rotate_Y(p.turn);
			wheelXfrm.Adjust_Z_Translation(p.rearLeft);
			getRenderObject()->Capture_Bone( m_rearLeftTireBone );
			getRenderObject()->Control_Bone( m_rearLeftTireBone, wheelXfrm );

			wheelXfrm.Make_Identity();
			wheelXfrm.Rotate_Y(p.turn);
			wheelXfrm.Adjust_Z_Translation(p.rearRight);
			getRenderObject()->Capture_Bone( m_rearRightTireBone );
			getRenderObject()->Control_Bone( m_rearRightTireBone, wheelXfrm );
		}
		if (m_midFrontLeftTireBone)
		{
			wheelXfrm.Make_Identity();
			wheelXfrm.Adjust_Z_Translation(p.frontLeft);
			wheelXfrm.Rotate_Z(p.steer);
			wheelXfrm.Rotate_Y(p.turn);
			getRenderObject()->Capture_Bone( m_midFrontLeftTireBone );
			getRenderObject()->Control_Bone( m_midFrontLeftTireBone, wheelXfrm );

			wheelXfrm.Make_Identity();
			wheelXfrm.Adjust_Z_Translation(p.frontRight);
			wheelXfrm.Rotate_Z(p.steer);
			wheelXfrm.Rotate_Y(p.turn);
			getRenderObject()->Capture_Bone( m_midFrontRightTireBone );
			getRenderObject()->Control_Bone( m_midFrontRightTireBone, wheelXfrm );
		}
		if (m_midRearLeftTireBone)
		{
			wheelXfrm.Make_Identity();
			wheelXfrm.Rotate_Y(p.turn);
			wheelXfrm.Adjust_Z_Translation(p.rearLeft);
			getRenderObject()->Capture_Bone( m_midRearLeftTireBone );
			getRenderObject()->Control_Bone( m_midRearLeftTireBone, wheelXfrm );

			wheelXfrm.Make_Identity();
			wheelXfrm.Rotate_Y(p.turn);
			wheelXfrm.Adjust_Z_Translation(p.rearRight);
			getRenderObject()->Capture_Bone( m_midRearRightTireBone );
			getRenderObject()->Control_Bone( m_midRearRightTireBone, wheelXfrm );
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** Map behavior states into W3D animations. */
//-------------------------------------------------------------------------------------------------
void W3DTankTruckDraw::doDrawModule(const Matrix3D* transformMtx)
{

	W3DModelDraw::doDrawModule(transformMtx);

	if (!TheGlobalData->m_showClientPhysics)
		return;

	// TheSuperHackers @tweak Update the draw on every WW Sync only.
	// All calculations are originally catered to a 30 fps logic step.
	if (WW3D::Get_Sync_Frame_Time() == 0)
	{
		if (getRenderObject() != nullptr && getRenderObject() == m_prevRenderObj)
			uaShowGear();		// UA build: between two of them everything turns on
		return;
	}

	const Real ACCEL_THRESHOLD = 0.01f;
	const Real SIZE_CAP = 2.0f;
	// get object from logic
	Object *obj = getDrawable()->getObject();
	if (obj == nullptr)
		return;

	if (getRenderObject()==nullptr) return;
	if (getRenderObject() != m_prevRenderObj) {
		onRenderObjRecreated();
	}

	// get object physics state
	PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
		return;

	const Coord3D *vel = physics->getVelocity();
	Real speed = physics->getVelocityMagnitude();

	const TWheelInfo *wheelInfo = getDrawable()->getWheelInfo();	// note, can return null!
	if (wheelInfo && (m_frontLeftTireBone || m_rearLeftTireBone))
	{
		// UA build: turned by the way driven and the radius of the wheel. The multiplier of the rules is only
		// used where the model has no wheel of its own on the bone.
		const Real way = UAGear_way(obj);
		const Real step = m_wheelRadius > 0.0f ? UAGear_wheelStep(way, m_wheelRadius, UAMud_spins(obj))
			: getW3DTankTruckDrawModuleData()->m_rotationSpeedMultiplier * way;
		m_frontWheelRotation += step;
		m_rearWheelRotation += step;
		m_frontWheelRotation = WWMath::Normalize_Angle(m_frontWheelRotation);
		m_rearWheelRotation = WWMath::Normalize_Angle(m_rearWheelRotation);
		m_midFrontWheelRotation = m_frontWheelRotation;
		m_midRearWheelRotation = m_rearWheelRotation;
	}
	if (wheelInfo)
	{
		UAGearPose pose;
		pose.turn = m_rearWheelRotation;
		pose.steer = wheelInfo->m_wheelAngle;
		pose.frontLeft = wheelInfo->m_frontLeftHeightOffset;
		pose.frontRight = wheelInfo->m_frontRightHeightOffset;
		pose.rearLeft = wheelInfo->m_rearLeftHeightOffset;
		pose.rearRight = wheelInfo->m_rearRightHeightOffset;
		m_uaGear.step(pose);
	}
	m_tracks.drive(obj);
	uaShowGear();

	Bool wasPowersliding = m_isPowersliding;
	m_isPowersliding = false;
	if (physics->isMotive() && !obj->isSignificantlyAboveTerrain()) {
		enableWheelEmitters(true);
		Coord3D accel = *physics->getAcceleration();
		accel.z = 0; // ignore gravitational force.
		Bool accelerating = accel.length()>ACCEL_THRESHOLD;
		//DEBUG_LOG(("Accel %f, speed %f", accel.length(), speed));
		if (accelerating)	{
			Real dot = accel.x*vel->x + accel.y*vel->y;
			if (dot<0) {
				accelerating = false;  // decelerating, actually.
			}
		}
		if (ParticleSystem *particleSys = TheParticleSystemManager->findParticleSystem(m_truckEffectIDs[DustEffect])) {
			// Need more dust the faster we go.
			if (speed>SIZE_CAP) {
				speed = SIZE_CAP;
			}
			if (wheelInfo && wheelInfo->m_framesAirborne>3) {
				Real factor = 1 + wheelInfo->m_framesAirborne/16;
				if (factor>2.0) factor = 2.0;
				particleSys->setSizeMultiplier(factor*SIZE_CAP);
				particleSys->trigger();
				m_landingSound.setPosition(obj->getPosition());
				TheAudio->addAudioEvent(&m_landingSound);
			} else {
				particleSys->setSizeMultiplier(speed);
			}
		}
		if (ParticleSystem *particleSys = TheParticleSystemManager->findParticleSystem(m_truckEffectIDs[PowerslideEffect])) {
			if (physics->getTurning() == TURN_NONE) {
				particleSys->stop();
			}	else {
				m_isPowersliding = true;
				particleSys->start();
			}
		}
		if (ParticleSystem *particleSys = TheParticleSystemManager->findParticleSystem(m_truckEffectIDs[DirtEffect])) {
			if (!accelerating) {
				particleSys->stop();
			}
		}
	}
	else
		enableWheelEmitters(false);

	m_wasAirborne = obj->isSignificantlyAboveTerrain();

	if(!wasPowersliding && m_isPowersliding) {
		// start sound
		m_powerslideSound.setObjectID(obj->getID());
		m_powerslideSound.setPlayingHandle(TheAudio->addAudioEvent(&m_powerslideSound));
	}	else if (wasPowersliding && !m_isPowersliding) {
		TheAudio->removeAudioEvent(m_powerslideSound.getPlayingHandle());
	}

	//Tank update
	const Real DEBRIS_THRESHOLD = 0.00001f;

		// if tank is moving, kick up dust and debris
	Real velMag = vel->x*vel->x + vel->y*vel->y;		// only care about moving on the ground

	const Bool doStartMoveDebris = velMag > DEBRIS_THRESHOLD && !getDrawable()->isDrawableEffectivelyHidden() && !getFullyObscuredByShroud();

	// kick debris higher the faster we move
	Coord3D velMult;
	velMag = (Real)sqrt( velMag );

	velMult.x = 0.5f * velMag + 0.1f;
	if (velMult.x > 1.0f)
		velMult.x = 1.0f;

	velMult.y = velMult.x;

	velMult.z = velMag + 0.1f;
	if (velMult.z > 1.0f)
		velMult.z = 1.0f;

	// TheSuperHackers @bugfix stephanmeesters 18/04/2026 Delay emitter creation until draw, to ensure that the particle
	// systems are not created before ParticleManager has xfer-loaded.
	createTreadEmitters();

	for (size_t i = 0; i < ARRAY_SIZE(m_treadDebrisIDs); ++i)
	{
		if (ParticleSystem *particleSys = TheParticleSystemManager->findParticleSystem(m_treadDebrisIDs[i]))
		{
			if (doStartMoveDebris)
				particleSys->start();
			else
				particleSys->stop();

			particleSys->setVelocityMultiplier( &velMult );
			particleSys->setBurstCountMultiplier( velMult.z );
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void W3DTankTruckDraw::crc( Xfer *xfer )
{

	// extend base class
	W3DModelDraw::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void W3DTankTruckDraw::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	W3DModelDraw::xfer( xfer );

	// John A and Mark W say there is no data to save here

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void W3DTankTruckDraw::loadPostProcess()
{

	// extend base class
	W3DModelDraw::loadPostProcess();

	// toss any existing wheel emitters (no need to re-create; we'll do that on demand)
	tossWheelEmitters();

}
