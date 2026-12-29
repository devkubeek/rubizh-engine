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

// FILE: W3DParticleSys.h /////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameClient/ParticleSys.h"
#include "WW3D2/pointgr.h"
#include "WW3D2/streak.h"
#include "WW3D2/rinfo.h"
#include "WWLib/bittype.h"

class W3DTerrainParticles;
class TextureAtlasClass;

//=============================================================================
/** W3D implementation of the game display which is responsible for creating
  * all interaction with the screen and updating the display
	*/
class W3DParticleSystemManager : public ParticleSystemManager
{

public:
	W3DParticleSystemManager();
	virtual ~W3DParticleSystemManager() override;

	virtual void reset() override;
	virtual void doParticles(RenderInfoClass &rinfo) override;
	virtual void queueParticleRender() override;
	void uaDrawAgain(RenderInfoClass &rinfo);	///< UA build: smoke, fire and sparks once more, for a second view of the world
	///< returns the number of particles shown on screen per frame
	virtual Int getOnScreenParticleCount() override { return m_onScreenParticleCount; }

private:
	Bool finishedBatch(const ParticleSystem& system, const RefCountPtr<TextureClass>& texture, const ShaderClass& shader);
	void initializeBatch(const ParticleSystem& system, const RefCountPtr<TextureClass>& texture, const ShaderClass& shader);
	void flushParticleBatch(RenderInfoClass& rinfo, UnsignedInt& pointCount);

	void drawTrails(RenderInfoClass& rinfo, const RGBColor& dim, Real sunShare);	///< UA build: smoke behind missiles and aircraft

	enum { MAX_POINTS_PER_GROUP = 512 };

	RefCountPtr<TextureClass> m_batchTexture;		///< the texture used as the drawing surface for batched particle draws
	PointGroupClass *m_pointGroup;							///< the point group that contains all of the particles
	StreakLineClass *m_streakLine;							///< the streak class that contains all of the streaks
	W3DTerrainParticles *m_terrainParticles;			///< the terrain-conforming particles renderer
	ShareBufferClass<Vector3> *m_posBuffer;			///< array of particle positions
	ShareBufferClass<Vector4> *m_RGBABuffer;		///< array of particle color and alpha
	ShareBufferClass<float> *m_sizeBuffer;			///< array of particle sizes
	ShareBufferClass<uint8> *m_angleBuffer;			///< array of particle orientations
	TextureAtlasClass *m_textureAtlas;						///< the texture atlas that contains textures of particles
	RectClass m_uvRects[MAX_POINTS_PER_GROUP];		///< array of particle UV texture coordinates
	Real m_uaSunShares[MAX_POINTS_PER_GROUP];			///< UA build: how much lighter each particle is on the side of the sun
	Vector3 m_uaToSun;
	AABoxClass m_currentBoundingBox;

	ShaderClass m_batchShader;									///< the shader used for batched particle draws
	Bool m_uaAgain = FALSE;
	Bool m_readyToRender;											///< if true, it is OK to render
	ParticleSystemInfo::ParticleAlignmentType m_batchParticleAlignment;
};
