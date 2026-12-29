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

// W3DParticleSys.cpp
// W3D Particle System implementation
// Author: Michael S. Booth, November 2001

#include "Common/GlobalData.h"
#include "GameClient/GameClient.h"
#include "GameClient/Color.h"
#include "GameClient/UAWeather.h"
#include "GameLogic/Object.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/TerrainLogic.h"
#include "Common/FramePacer.h"
#include "W3DDevice/GameClient/UABillows.h"
#include "W3DDevice/GameClient/UAEarth.h"
#include <cstring>
#include <unordered_map>
#include <vector>
#include "W3DDevice/GameClient/W3DParticleSys.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/W3DSmudge.h"
#include "W3DDevice/GameClient/W3DSnow.h"
#include "W3DDevice/GameClient/W3DTerrainParticles.h"
#include "WW3D2/camera.h"
#include "WW3D2/textureatlas.h"


//------------------------------------------------------------------------------ Performance Timers
//#include "Common/PerfMetrics.h"
//#include "Common/PerfTimer.h"

//-------------------------------------------------------------------------------------------------

static Bool canUseTextureAtlas(const ParticleSystem& system)
{
	return system.isUsingParticles() && system.getParticleAlignment() != ParticleSystemInfo::PARTICLE_ALIGNMENT_CONFORMING;
}

static Bool usesSharedBlendMode(ParticleSystemInfo::ParticleShaderType shaderType, Bool useTextureAtlas)
{
	return useTextureAtlas && (shaderType == ParticleSystemInfo::ALPHA || shaderType == ParticleSystemInfo::ADDITIVE);
}

static ShaderClass getParticleShader(ParticleSystemInfo::ParticleShaderType shaderType, Bool sharedBlend)
{
	if (sharedBlend)
	{
		ShaderClass shader = ShaderClass::_PresetAlphaSpriteShader;
		shader.Set_Src_Blend_Func(ShaderClass::SRCBLEND_ONE);
		return shader;
	}

	switch (shaderType)
	{
		case ParticleSystemInfo::ADDITIVE:
			return ShaderClass::_PresetAdditiveSpriteShader;
		case ParticleSystemInfo::ALPHA:
			return ShaderClass::_PresetAlphaSpriteShader;
		case ParticleSystemInfo::ALPHA_TEST:
			return ShaderClass::_PresetATestSpriteShader;
		case ParticleSystemInfo::MULTIPLY:
			return ShaderClass::_PresetMultiplicativeSpriteShader;
		default:
			return ShaderClass();
	}
}

/// UA build: smoke, steam and dust have no light of their own. The original draws them as bright at night as by day, and near-white ones passed for the heart of a flame,
/// which no shader darkens. Lamps light them afterwards, like the walls beside them.
/// 0: no such thing, 1: smoke, 2: dust
static Int uaTakesLight( const ParticleSystemTemplate *kind )
{
	static std::unordered_map<const ParticleSystemTemplate *, Int> s_known;
	if (!kind)
		return 0;
	const auto found = s_known.find(kind);
	if (found != s_known.end())
		return found->second;
	AsciiString name = kind->getName();
	name.toLower();
	const char *n = name.str();
	const Bool dull = (strstr(n, "smoke") || strstr(n, "steam") || strstr(n, "dust") || strstr(n, "vapor") || strstr(n, "vapour") || strstr(n, "exhaust") || strstr(n, "smol") || strstr(n, "dirt"))
		&& !strstr(n, "fire") && !strstr(n, "flame") && !strstr(n, "flash") && !strstr(n, "explo") && !strstr(n, "blast") && !strstr(n, "muzzle") && !strstr(n, "spark") && !strstr(n, "glow") && !strstr(n, "jet");
	const Int is = !dull ? 0 : strstr(n, "dust") || strstr(n, "dirt") || strstr(n, "dozersmoke") ? 2 : 1;	// (tracks raise "DozerSmoke" and "TrackDebrisDirt")
	s_known.emplace(kind, is);
	return is;
}

/// UA build: the ball of an explosion. Its many layers add up to a white disc for a second; the real thing is white for a blink, then orange, torn and dark
static Bool uaIsFireball( const ParticleSystemTemplate *kind )
{
	static std::unordered_map<const ParticleSystemTemplate *, Bool> s_known;
	if (!kind)
		return FALSE;
	const auto found = s_known.find(kind);
	if (found != s_known.end())
		return found->second;
	AsciiString name = kind->getName();
	name.toLower();
	const char *n = name.str();
	const Bool is = (strstr(n, "explo") || strstr(n, "blast") || strstr(n, "lenz") || strstr(n, "detonat")) && !strstr(n, "debris") && !strstr(n, "nuke") && !strstr(n, "neutron") && !strstr(n, "toxin") && !strstr(n, "emp") && !strstr(n, "snow");
	s_known.emplace(kind, is);
	return is;
}

/// UA build: what a hit on a hull raised in the original. 1: its sparks, round like a dandelion, UAShot_hit throws lines instead;
/// 3: the flame of a gun, a round ball far ahead of the muzzle, UAShot_gun draws a short one;
/// 2: its smoke, so many bullets hit a machine under fire that a white cloud hid it
static Int uaIsStruck( const ParticleSystemTemplate *kind )
{
	static std::unordered_map<const ParticleSystemTemplate *, Int> s_known;
	if (!kind)
		return 0;
	const auto found = s_known.find(kind);
	if (found != s_known.end())
		return found->second;
	AsciiString name = kind->getName();
	name.toLower();
	const char *n = name.str();
	const Int is = strstr(n, "muzzle") && (strstr(n, "flame") || strstr(n, "flare") || strstr(n, "smoke")) ? 3 : !strstr(n, "struck") ? 0 : strstr(n, "spark") ? 1 : strstr(n, "smoke") ? 2 : 0;
	s_known.emplace(kind, is);
	return is;
}

/// how much of its red, green and blue is left, by its age in steps of the match
static RGBColor uaCooled( Real age, Bool adds )
{
	const Real k = clamp(0.0f, (age - 1.0f) / 7.0f, 1.0f), cold = clamp(0.0f, (age - 12.0f) / 26.0f, 1.0f);
	const RGBColor warm = adds ? RGBColor{ 0.36f, 0.22f, 0.10f } : RGBColor{ 0.80f, 0.42f, 0.20f }, dark = adds ? RGBColor{ 0.11f, 0.060f, 0.030f } : RGBColor{ 0.40f, 0.33f, 0.28f };
	const RGBColor then = { warm.red + (dark.red - warm.red) * cold, warm.green + (dark.green - warm.green) * cold, warm.blue + (dark.blue - warm.blue) * cold };
	return { 1.0f + (then.red - 1.0f) * k, 1.0f + (then.green - 1.0f) * k, 1.0f + (then.blue - 1.0f) * k };
}

const Real UASMOKES_BRIGHT = 0.72f;
const Real UABILLOWS_BRIGHT = 1.10f;		// the heaps shade themselves, the old blot was almost white
Real uaMatchSeconds();	// W3DDisplay.cpp
void uaEarthFlies( const Coord3D &pos, Real radius, Int kind );
bool uaSunDirection( Vector3 *sun );	// W3DDisplay.cpp

/// UA build: what flies left a flat white ribbon with corners behind it. It leaves smoke now: small puffs that widen, tear, drift with the wind and thin out.
/// Only drawn, nothing of it is known to the match.
namespace
{
	struct UATrailKind { Real step, size, grows, life, thick; };	///< units between puffs, units wide, units a second at first, seconds, 0..1
	const UATrailKind UA_ROCKET = { 1.9f, 2.9f, 5.6f, 3.4f, 0.66f };
	const UATrailKind UA_VAPOUR = { 4.0f, 3.0f, 2.2f, 3.6f, 0.34f };

	struct UATrail { ParticleSystemID id; const UATrailKind *kind; Vector3 last; Real left; UnsignedInt seen; };
	struct UAPuff { Vector3 at, drift, colour; UnsignedInt born; Real life, size, grows, thick; uint8 angle, shade; Bool own; };	///< own: a colour of its own, does not glow at first and is slowed by the air
	enum { UA_PUFFS = 3000 };

	UnsignedInt s_newestBall = 0;		// systems are numbered as they begin

	std::vector<UATrail> s_trails;
	std::vector<UAPuff> s_puffs;
	size_t s_nextPuff = 0;
	UnsignedInt s_dice = 7u;

	/// Milliseconds of the match: the smoke stands still in a pause, like all other particles
	UnsignedInt uaMatchTime()
	{
		return TheGameLogic ? TheGameLogic->getFrame() * 100u / 3u : 0u;
	}

	Real chance()	///< 0..1, not the dice of the match
	{
		s_dice = s_dice * 1664525u + 1013904223u;
		return (Real)(s_dice >> 16) / 65535.0f;
	}

	const UATrailKind *trailOf( const ParticleSystemTemplate *kind )
	{
		static std::unordered_map<const ParticleSystemTemplate *, const UATrailKind *> s_known;
		const auto found = s_known.find(kind);
		if (found != s_known.end())
			return found->second;
		AsciiString name = kind->getName();
		name.toLower();
		const char *n = name.str();
		const UATrailKind *is = nullptr;
		if (strstr(n, "contrail"))
			is = &UA_VAPOUR;
		else if (strstr(n, "exhaust") || strstr(n, "trail") || strstr(n, "jetsmoke"))
			is = &UA_ROCKET;
		if (strstr(n, "toxin") || strstr(n, "chem_") || strstr(n, "spray") || strstr(n, "laser"))
			is = nullptr;
		s_known.emplace(kind, is);
		return is;
	}

	void keepPuff( const UAPuff &p )
	{
		if (s_puffs.size() < UA_PUFFS)
			s_puffs.push_back(p);
		else
		{
			s_puffs[s_nextPuff] = p;
			s_nextPuff = (s_nextPuff + 1) % UA_PUFFS;
		}
	}

	void puff( const UATrailKind &k, const Vector3 &at, UnsignedInt now )
	{
		UAPuff p;
		p.at.Set(at.X + (chance() - 0.5f) * k.size * 0.35f, at.Y + (chance() - 0.5f) * k.size * 0.35f, at.Z + (chance() - 0.5f) * k.size * 0.35f);
		p.drift.Set(4.0f + (chance() - 0.5f) * 3.4f, 2.0f + (chance() - 0.5f) * 3.4f, 1.2f + (chance() - 0.5f) * 2.6f);
		p.born = now;
		p.life = k.life * (0.55f + 0.75f * chance());	// it tears: some of it is gone long before the rest
		p.size = k.size * (0.9f + 0.2f * chance());
		p.grows = k.grows * (0.7f + 0.6f * chance());
		p.thick = k.thick * (0.80f + 0.20f * chance());
		p.angle = (uint8)(chance() * 255.0f);
		p.shade = (uint8)(chance() * 255.0f);
		p.own = FALSE;
		keepPuff(p);
	}

	/// The newest particle of the old ribbon says where the missile is
	void follow( ParticleSystem *sys, const UATrailKind &k, UnsignedInt now )
	{
		Particle *newest = sys->getFirstParticle();
		while (newest->m_systemNext)
			newest = newest->m_systemNext;
		const Coord3D *pos = newest->getPosition();
		const Vector3 at(pos->x, pos->y, pos->z);
		UATrail *trail = nullptr;
		for (UATrail &t : s_trails)
			if (t.id == sys->getSystemID())
				trail = &t;
		if (!trail)
		{
			const Coord3D *first = sys->getFirstParticle()->getPosition();
			s_trails.push_back({ sys->getSystemID(), &k, Vector3(first->x, first->y, first->z), 0.0f, now });
			trail = &s_trails.back();
			// it leaves its tube or rail: a flash, smoke that shoots out behind, dust swept off the ground
			const Vector3 went = at - trail->last;
			const Real far_ = went.Length();
			if (&k == &UA_ROCKET && far_ > 1.0f && UALook_on(UALOOK_BLASTS) && TheTerrainLogic)
			{
				const float from[3] = { first->x, first->y, first->z }, along[3] = { went.X / far_, went.Y / far_, went.Z / far_ };
				const Real ground = TheTerrainLogic->getGroundHeight(first->x, first->y);
				if (first->z - ground < 40.0f)
					UAShot_launch(from, along, ground, uaMatchSeconds());
			}
		}
		trail->seen = now;
		const Vector3 way = at - trail->last;
		const Real length = way.Length();
		if (length < 0.01f)
			return;
		if (length < 160.0f)	// longer: it was out of the picture meanwhile
		{
			Real gone = trail->left;
			for (; gone < length; gone += k.step)
				puff(k, trail->last + way * (gone / length), now + (FramePacer::UA_Smooth ? (UnsignedInt)(gone / length * 1000.0f / 30.0f) : 0));		// the missile is drawn on its way, not before it is there
			trail->left = gone - length;
		}
		trail->last = at;
	}
}

/// UA build: smoke in heaps instead of the one soft blot of the old game: the last row of UABillows (behind rockets) and those of UASmokes.
/// Its colours are multiplied by the thickness already. Empty: this machine could not make it, the old picture stays
static RefCountPtr<TextureClass> s_billows;
static Bool s_noBillows = FALSE;

static const RefCountPtr<TextureClass>& uaBillows()
{
	if (s_billows == nullptr && !s_noBillows)
	{
		const std::vector<unsigned int> *picture = UASmoke_picture();
		if (!picture)
			return s_billows;
		int w = UABillows::KINDS * UABillows::CELL, h = UABillows::ROWS * UABillows::CELL;
		s_noBillows = TRUE;
		RefCountPtr<TextureClass> made = RefCountPtr<TextureClass>::Create_No_Add_Ref(NEW_REF(TextureClass, (w, h, WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_ALL, TextureClass::POOL_MANAGED, false, false)));
		IDirect3DTexture8 *to = made != nullptr ? made->Peek_D3D_Texture() : nullptr;
		if (!to)
			return s_billows;
		std::vector<unsigned int> points(*picture);
		for (UINT level = 0; level < to->GetLevelCount(); ++level)
		{
			D3DLOCKED_RECT r;
			if (FAILED(to->LockRect(level, &r, nullptr, 0)))
				return s_billows;
			for (int y = 0; y < h; ++y)
				memcpy((char *)r.pBits + y * r.Pitch, &points[(size_t)y * w], w * 4);
			to->UnlockRect(level);
			UABillows::halve(points, &w, &h);
		}
		s_billows = made;
		s_noBillows = FALSE;
	}
	return s_billows;
}

/// one of the four; row 3: some are mirrored. The later ones have their lit side at the upper left and stay as they are
static RectClass uaBillowPart( UnsignedInt dice, Int row )
{
	const Real left = (dice & 3) * 0.25f + 0.002f, right = left + 0.246f, top = row * 0.125f + 0.0005f, bottom = top + 0.124f;
	return row == 3 && (dice & 4) ? RectClass(right, top, left, bottom) : RectClass(left, top, right, bottom);
}

/// how torn a heap of the old particle systems is: most are full, some let the ground through
static Int uaBillowRow( UnsignedInt dice )
{
	const UnsignedInt n = dice >> 7 & 15;
	return n < 6 ? 4 : n < 12 ? 5 : 6;
}

/// one puff of an explosion, see UAEarth.h
void UAPuff_add( const float at[3], const float drift[3], const float colour[3], float life, float size, float grows, float thick, float delay )
{
	UAPuff p;
	p.at.Set(at[0], at[1], at[2]);
	p.drift.Set(drift[0], drift[1], drift[2]);
	p.colour.Set(colour[0], colour[1], colour[2]);
	p.born = uaMatchTime() + (UnsignedInt)(delay * 1000.0f);
	p.life = life; p.size = size; p.grows = grows; p.thick = thick;
	p.angle = (uint8)(chance() * 255.0f);
	p.shade = (uint8)(chance() * 255.0f);
	p.own = TRUE;
	keepPuff(p);
}

static Vector4 getVertexColor(const RGBColor& color, Real alpha, ParticleSystemInfo::ParticleShaderType shaderType, Bool sharedBlendMode)
{
	if (sharedBlendMode)
	{
		if (shaderType == ParticleSystemInfo::ADDITIVE)
		{
			return Vector4(color.red, color.green, color.blue, 0.0f);
		}
		if (shaderType == ParticleSystemInfo::ALPHA)
		{
			alpha = clamp(0.0f, alpha, 1.0f);
			return Vector4(clamp(0.0f, color.red, 1.0f) * alpha, clamp(0.0f, color.green, 1.0f) * alpha, clamp(0.0f, color.blue, 1.0f) * alpha, alpha);
		}
	}

	return Vector4(color.red, color.green, color.blue, alpha);
}

W3DParticleSystemManager::W3DParticleSystemManager()
{
	m_batchParticleAlignment = ParticleSystemInfo::PARTICLE_ALIGNMENT_BILLBOARD;

	m_pointGroup = nullptr;
	m_streakLine = nullptr;
	m_terrainParticles = nullptr;
	m_posBuffer = nullptr;
	m_RGBABuffer = nullptr;
	m_sizeBuffer = nullptr;
	m_angleBuffer = nullptr;
	m_readyToRender = false;

	m_onScreenParticleCount = 0;

	m_pointGroup = NEW PointGroupClass();
	//m_streakLine = nullptr;
	m_streakLine = NEW StreakLineClass();
	m_terrainParticles = NEW W3DTerrainParticles();
	m_textureAtlas = NEW TextureAtlasClass();

	m_posBuffer = NEW_REF( ShareBufferClass<Vector3>, (MAX_POINTS_PER_GROUP, "W3DParticleSystemManager::m_posBuffer") );
	m_RGBABuffer = NEW_REF( ShareBufferClass<Vector4>, (MAX_POINTS_PER_GROUP, "W3DParticleSystemManager::m_RGBABuffer") );
	m_sizeBuffer = NEW_REF( ShareBufferClass<float>, (MAX_POINTS_PER_GROUP, "W3DParticleSystemManager::m_sizeBuffer") );
	m_angleBuffer = NEW_REF( ShareBufferClass<uint8>, (MAX_POINTS_PER_GROUP, "W3DParticleSystemManager::m_angleBuffer") );
}

W3DParticleSystemManager::~W3DParticleSystemManager()
{
	delete m_pointGroup;

//	W3DDisplay::m_3DScene->Remove_Render_Object( m_streakLine );

	if (m_streakLine)
	{
		REF_PTR_RELEASE(m_streakLine);
	}

	delete m_terrainParticles;
	m_terrainParticles = nullptr;
	delete m_textureAtlas;
	m_textureAtlas = nullptr;

	REF_PTR_RELEASE(m_posBuffer);
	REF_PTR_RELEASE(m_RGBABuffer);
	REF_PTR_RELEASE(m_sizeBuffer);
	REF_PTR_RELEASE(m_angleBuffer);
}

// GeneralsX @bugfix fbraz 26/11/2026 Release cached particle textures during reset before W3DDisplay/DX8Wrapper shuts down.
void W3DParticleSystemManager::reset()
{
	ParticleSystemManager::reset();
	if (m_textureAtlas)
	{
		m_textureAtlas->Reset();
	}
	s_billows.Clear();
	s_trails.clear();
	s_puffs.clear();
	s_nextPuff = 0;
	s_newestBall = 0;
	m_batchTexture.Clear();
	if (m_pointGroup)
	{
		m_pointGroup->Set_Texture(nullptr);
	}
	if (m_streakLine)
	{
		m_streakLine->Set_Texture(nullptr);
	}
	if (m_terrainParticles)
	{
		m_terrainParticles->setTexture(nullptr);
	}
}

/**
 * Hack because DoParticles is called from Flush(), which is called
 * multiple times per frame.  We only want to render once.
 * @todo Clean up the flag/Flush hack.
 */
void W3DParticleSystemManager::queueParticleRender()
{
	m_readyToRender = true;
}

/**
 * Nasty hack to render particles last. Called directly by WW3D::Flush()
 */
void DoParticles( RenderInfoClass &rinfo )
{
	if (TheParticleSystemManager)
		TheParticleSystemManager->doParticles(rinfo);
}

void W3DParticleSystemManager::uaDrawAgain(RenderInfoClass &rinfo)
{
	const Bool ready = m_readyToRender;
	m_readyToRender = true;
	m_uaAgain = TRUE;
	doParticles(rinfo);
	m_uaAgain = FALSE;
	m_readyToRender = ready;
}

void W3DParticleSystemManager::doParticles(RenderInfoClass &rinfo)
{

	if (m_readyToRender == false)
		return;

	// external mechanism must tell us when it's OK to render again...
	m_readyToRender = false;

	//reset each frame
	/// @todo lorenzen sez: this should be debug only:
	m_onScreenParticleCount = 0;

 	const FrustumClass & frustum = rinfo.Camera.Get_Frustum();
	AABoxClass bbox;

	//Get a bounding box around our visible universe.  Bounded by terrain and the sky
	//so much tighter fitting volume than what's actually visible.  This will cull
	//particles falling under the ground.

 	TheTerrainRenderObject->getMaximumVisibleBox(frustum, &bbox, TRUE);
	m_currentBoundingBox = bbox;

	//@todo lorenzen sez: put these in registers for sure
	Real bcX = bbox.Center.X;
	Real bcY = bbox.Center.Y;
	Real bcZ = bbox.Center.Z;
	Real beX = bbox.Extent.X;
	Real beY = bbox.Extent.Y;
	Real beZ = bbox.Extent.Z;

	unsigned int personalities[MAX_POINTS_PER_GROUP];

	Real uaNight = 0.0f, uaRain = 0.0f;
	const Bool uaLight = UAWeather_active() && UALook_on(UALOOK_SUN) && TheGlobalData->m_enablePostProcessing;
	if (uaLight)
		UAWeather_look(&uaNight, &uaRain);
	const RGBColor uaDim = { 0.88f - 0.53f * uaNight, 0.88f - 0.48f * uaNight, 0.88f - 0.39f * uaNight };


	const Bool uaVolume = uaLight && UALook_on(UALOOK_SMOKE) && uaSunDirection(&m_uaToSun);
	const Real uaSunShare = uaVolume ? (1.0f - 0.6f * uaRain) * (1.0f - 0.55f * uaNight) * UAWeather_twilight() : 0.0f;
	const UnsignedInt uaNow = uaMatchTime();

	m_fieldParticleCount = 0;

	const Bool drawSmudge = !m_uaAgain && TheSmudgeManager && TheSmudgeManager->getHardwareSupport() && TheGlobalData->m_useHeatEffects;

	if (drawSmudge)
	{
		TheSmudgeManager->resetDraw();
	}

	// Number of particles/points being rendered.
	UnsignedInt pointCount = 0;

	ParticleSystemManager::ParticleSystemList &particleSysList = TheParticleSystemManager->getAllParticleSystems();
	for( ParticleSystemManager::ParticleSystemListIt it = particleSysList.begin(); it != particleSysList.end(); ++it)
	{
		ParticleSystem *sys = (*it);
		if (!sys) {
			continue;
		}

		// only look at particle/point style systems
		if (sys->isUsingDrawables())
			continue;

		// UA build: the new flames are drawn instead
		if (UAFlames_replace(sys->getTemplate()))
			continue;

		// TheSuperHackers @performance Mauller 16/08/2026 Skip processing particle system if no particles are in view.
		UnsignedInt particleCount = 0;
		for (Particle* vp = sys->getFirstParticle(); vp; vp = vp->m_systemNext)
		{
			const Coord3D* pos = vp->getPosition();
			const Real psize = vp->getSize();

			//Test if particle is at the screen or terrain edges.
			if (WWMath::Fabsf_Legacy(pos->x - bcX) > (beX + psize) ||
				WWMath::Fabsf_Legacy(pos->y - bcY) > (beY + psize) ||
				WWMath::Fabsf_Legacy(pos->z - bcZ) > (beZ + psize))
			{
				vp->setIsCulled(true);
				continue;
			}

			vp->setIsCulled(false);
			particleCount++;
		}

		// Particle system has no particles on screen
		if (particleCount == 0)
			continue;

		static const Bool s_tell = getenv("UA_BLASTS") != nullptr;		// which systems are drawn, for looking at them
		if (s_tell && sys->getTemplate())
		{
			static std::unordered_map<const ParticleSystemTemplate *, Bool> s_told;
			if (s_told.emplace(sys->getTemplate(), TRUE).second)
				fprintf(stderr, "[UA] smoke or fire %s: %s, light %d, ball %d\n", sys->getTemplate()->getName().str(), sys->getParticleTypeName().str(), uaTakesLight(sys->getTemplate()), uaIsFireball(sys->getTemplate()));
		}
		const Int uaStruck = uaLight && UALook_on(UALOOK_BLASTS) ? uaIsStruck(sys->getTemplate()) : 0;
		if (uaStruck == 1)
			continue;
		if (uaStruck == 3)
		{
			const Coord3D *born = sys->getFirstParticle()->getPosition();
			const float at[3] = { born->x, born->y, born->z };
			if (UAShot_gunHere(at, uaMatchSeconds()))
				continue;
		}
		// UA build: the old ball is round, flat and lasts a second. Rags of fire take its place: thrown by the mark an explosion burns into the
		// ground, or from here where it leaves none (a hit on a hull, in the air)
		if (uaLight && UALook_on(UALOOK_BLASTS) && uaIsFireball(sys->getTemplate()))
		{
			const Coord3D *born = sys->getFirstParticle()->getPosition();
			const float at[3] = { born->x, born->y, born->z };
			const Real now = uaMatchSeconds();
			const Bool old = TheGameClient->getFrame() - sys->getStartFrame() > LOGICFRAMES_PER_SECOND / 3;		// it comes from a saved match, or was out of sight
			if (sys->getSystemID() > s_newestBall || s_newestBall - sys->getSystemID() > 100000u)
			{
				s_newestBall = sys->getSystemID();
				if (!old && !UAEarth_covers(at, now))
				{
					const Real psize = sys->getFirstParticle()->getSize();
					uaEarthFlies(*born, 17.0f * powf(clamp(0.45f, psize / 26.0f, 1.5f), 1.6f), UABLAST_ROCKET);
				}
			}
			if (old || UAEarth_covers(at, now))
				continue;
		}

		if (uaVolume && sys->isUsingStreak())
			if (const UATrailKind *kind = trailOf(sys->getTemplate()))
			{
				if (!m_uaAgain)
					follow(sys, *kind, uaNow);
				continue;
			}

		// Handle smudge type particles
		if (sys->isUsingSmudge())
		{
			if (!drawSmudge)
				continue;

			for (Particle *p = sys->getFirstParticle(); p; p = p->m_systemNext)
			{
				if (p->isCulled())
					continue;

				if (Smudge *smudge = TheSmudgeManager->findSmudge(p))
				{
					// The particle is in view. Draw the smudge!
					smudge->m_draw = true;
				}
			}
			continue;
		}

		// TheSuperHackers @performance Ronin/Mauller 09/08/2026 Implement batched rendering for similar particles.
		// Particles with the same properties will now be batched onto a single texture surface before being drawn.
		// If a different particle type appears before the batch is filled, the previous batch will be drawn first.
		RefCountPtr<TextureClass> texture;
		texture.Assign_No_Add_Ref(W3DDisplay::m_assetManager->Get_Texture(sys->getParticleTypeName().str()));

		// TheSuperHackers @performance stephanmeesters 21/11/2026 Find or insert the texture into a common texture atlas
		// so that particles with different textures can join the same batch. Secondly, a shared blend mode is used such that
		// both additive and alpha particles can join the same batch. To this end, alpha particles must use a premultiplied alpha texture.
		const ParticleSystemInfo::ParticleShaderType shaderType = sys->getShaderType();
		RectClass uvRect(0.0f, 0.0f, 1.0f, 1.0f);
		Bool useTextureAtlas = FALSE;
		const Bool uaHeaped = uaLight && UALook_on(UALOOK_BLASTS) && shaderType == ParticleSystemInfo::ALPHA && sys->getParticleAlignment() == ParticleSystemInfo::PARTICLE_ALIGNMENT_BILLBOARD
			&& strncmp(sys->getParticleTypeName().str(), "EXCloud", 7) == 0 && uaTakesLight(sys->getTemplate()) != 0 && uaBillows() != nullptr;
		if (uaHeaped)
		{
			texture = uaBillows();
			useTextureAtlas = TRUE;		// (blended the same way)
		}
		else if (canUseTextureAtlas(*sys) && texture.Peek() != nullptr)
		{
			const TextureAtlasClass::TextureLocation location = m_textureAtlas->Find_Or_Insert(*texture.Peek(), shaderType == ParticleSystemInfo::ALPHA);
			if (location.page != nullptr)
			{
				texture = location.page;
				uvRect = location.uvRect;
				useTextureAtlas = TRUE;
			}
		}

		const Bool useSharedBlendMode = usesSharedBlendMode(shaderType, useTextureAtlas);
		const ShaderClass shader = getParticleShader(shaderType, useSharedBlendMode);

		const Bool canBatch = sys->isUsingParticles();
		const Bool batchDone = finishedBatch(*sys, texture, shader);
		if (!canBatch || batchDone)
		{
			flushParticleBatch(rinfo, pointCount);
		}

		// setup a new particle batch texture if prior batch was flushed.
		if (canBatch && m_batchTexture == nullptr)
		{
			initializeBatch(*sys, texture, shader);
		}

		UnsignedInt startCount = pointCount;
		const Bool uaDull = uaLight && (shaderType == ParticleSystemInfo::ALPHA || shaderType == ParticleSystemInfo::ADDITIVE) && uaTakesLight(sys->getTemplate()) != 0;
		const Bool uaBall = uaLight && UALook_on(UALOOK_BLASTS) && (shaderType == ParticleSystemInfo::ALPHA || shaderType == ParticleSystemInfo::ADDITIVE) && uaIsFireball(sys->getTemplate());
		// wet ground gives hardly any dust; at night the lamps of the machines turned it into a yellow wall
		const Real uaThin = !uaDull || !uaVolume ? 1.0f : uaTakesLight(sys->getTemplate()) == 2 ? (1.0f - 0.72f * uaNight) * (1.0f - 0.80f * uaRain) : (1.0f - 0.35f * uaNight) * (uaStruck == 2 ? 0.42f : 1.0f);

		// Rubizh: a glow born at the ground faces the camera, so its lower half stood under the ground and was cut off in a
		// straight line. It is drawn nearer to the camera and smaller by the same share: the same picture, free of the ground.
		// (as far as it is wide: with 60 the flash of a bridge or a large building was still cut)
		// Smoke and dust only a little, or they would show through the machines in front of them. Flat rings lay exactly in the
		// ground and flickered in stripes with it: a few units are enough for them.
		Real uaNearer = 0.0f;
		if (UAWeather_active() && canBatch && sys->getParticleAlignment() != ParticleSystemInfo::PARTICLE_ALIGNMENT_CONFORMING)
			uaNearer = sys->getParticleAlignment() != ParticleSystemInfo::PARTICLE_ALIGNMENT_BILLBOARD ? 5.0f : shaderType == ParticleSystemInfo::ADDITIVE ? 170.0f : uaHeaped ? 26.0f : 12.0f;
		const Vector3 uaEye = rinfo.Camera.Get_Position();

		// build W3D particle buffer
		Vector3 *posArray = m_posBuffer->Get_Array();
		Real *sizeArray = m_sizeBuffer->Get_Array();
		Vector4 *RGBAArray = m_RGBABuffer->Get_Array();
		uint8 *angleArray = m_angleBuffer->Get_Array();
		const Coord3D *pos;
		Real psize;



		const Bool uaFew = uaHeaped;
		Vector3 uaHeart(0.0f, 0.0f, 0.0f), uaSunny(-0.5f, 0.4f, 0.75f);
		Real uaBulk = 16.0f;
		if (uaHeaped)
		{
			Int many = 0;
			for (Particle *p = sys->getFirstParticle(); p; p = p->m_systemNext, ++many)
				uaHeart += Vector3(p->getPosition()->x, p->getPosition()->y, p->getPosition()->z);
			uaHeart *= 1.0f / max(1, many);
			for (Particle *p = sys->getFirstParticle(); p; p = p->m_systemNext)
				uaBulk = max(uaBulk, 0.8f * WWMath::Fabs(p->getPosition()->z - uaHeart.Z) + 0.35f * p->getSize());
			uaSunDirection(&uaSunny);
		}
		// UA build: what a machine or a rocket gives off is born where it is for the match, but it is drawn on its way there
		Vector3 uaRides(0.0f, 0.0f, 0.0f);
		if (FramePacer::UA_Smooth && (sys->getAttachedObject() != INVALID_ID || sys->getAttachedDrawable() != INVALID_DRAWABLE_ID))
		{
			const Object *of = sys->getAttachedObject() != INVALID_ID ? TheGameLogic->findObjectByID(sys->getAttachedObject()) : nullptr;
			const Drawable *seen = of ? of->getDrawable() : TheGameClient->findDrawableByID(sys->getAttachedDrawable());
			if (seen)
			{
				const Coord3D shift = seen->uaShift();
				uaRides.Set(shift.x, shift.y, shift.z);
			}
		}
		//set-up all the per-particle
		for (Particle *p = sys->getFirstParticle(); p; p = p->m_systemNext)
		{
			if (p->isCulled())
				continue;

			pos = p->getPosition();
			psize = p->getSize();

			m_fieldParticleCount += ( sys->getPriority() == AREA_EFFECT && sys->isFieldParticle() );

			//@todo lorenzen sez: use pointer arithmetic for these arrays
			personalities[pointCount] = p->getPersonality();

			posArray[pointCount].X = pos->x;
			posArray[pointCount].Y = pos->y;
			posArray[pointCount].Z = pos->z;
			if (p->getElapsedFrames() == 0)
				posArray[pointCount] += uaRides;

			sizeArray[pointCount] = psize;

			if (uaNearer > 0.0f)
			{
				const Vector3 away = posArray[pointCount] - uaEye;
				const Real distance = away.Length();
				const Real pull = MIN(MIN(psize, uaNearer), distance * 0.3f);
				if (distance > 1.0f)
				{
					const Real share = 1.0f - pull / distance;
					posArray[pointCount] = uaEye + away * share;
					sizeArray[pointCount] = psize * share;
				}
			}

			if (uaBall)
			{
				RGBColor colour = *p->getColor();
				const RGBColor left = uaCooled((Real)p->getElapsedFrames(), shaderType == ParticleSystemInfo::ADDITIVE);
				colour.red *= left.red; colour.green *= left.green; colour.blue *= left.blue;
				RGBAArray[pointCount] = getVertexColor(colour, p->getAlpha(), shaderType, useSharedBlendMode);
			}
			else if (uaDull)
			{
				RGBColor colour = *p->getColor();
				if (shaderType == ParticleSystemInfo::ADDITIVE)
					colour.red *= uaThin, colour.green *= uaThin, colour.blue *= uaThin;
				colour.red *= uaDim.red; colour.green *= uaDim.green; colour.blue *= uaDim.blue;
				if (uaHeaped)		// (what is brighter than two thirds counts as fire in the light of the scene)
					colour.red *= UASMOKES_BRIGHT, colour.green *= UASMOKES_BRIGHT, colour.blue *= UASMOKES_BRIGHT;
				RGBAArray[pointCount] = getVertexColor(colour, (uaFew ? 1.0f - powf(1.0f - clamp(0.0f, p->getAlpha(), 1.0f), 1.0f + 0.9f * clamp(0.0f, (psize - 11.0f) / 20.0f, 1.0f)) : p->getAlpha()) * uaThin, shaderType, useSharedBlendMode);
			}
			else
				RGBAArray[pointCount] = getVertexColor(*p->getColor(), p->getAlpha(), shaderType, useSharedBlendMode);

			Real angle = p->getAngle();
			m_uvRects[pointCount] = uaHeaped ? uaBillowPart(p->getPersonality(), uaBillowRow(p->getPersonality() * 2654435761u >> 9)) : uvRect;
			if (uaHeaped)
			{
				sizeArray[pointCount] *= 1.30f;
				// the light is in the picture, so it may only sway; it goes on turning slowly
				const UnsignedInt dice = (p->getPersonality() * 2654435761u) >> 8;
				const Real seconds = p->getElapsedFrames() / 30.0f;
				angle = ((dice & 255) / 255.0f - 0.5f) * 1.1f + ((dice >> 8 & 255) / 255.0f - 0.5f) * 0.7f * seconds / (1.0f + 0.2f * seconds);
			}
			// each grew as wide as the whole cloud, all of them together were an even fog: smaller and thicker heaps spread over the same place
			if (uaFew && psize > 11.0f)
			{
				const UnsignedInt dice = (p->getPersonality() * 2654435761u) >> 8;
				const Real part = min(1.0f, (11.0f + 0.40f * (psize - 11.0f)) / psize) * (0.70f + 0.60f * (dice >> 3 & 31) / 31.0f), out = sqrtf((dice >> 10 & 1023) / 1023.0f);
				const Real away = psize * max(0.0f, 1.0f - part) * out * 0.72f, turn = (dice & 1023) * 0.0061359f, high = (dice >> 5 & 63) / 63.0f, seconds = p->getElapsedFrames() / 30.0f;
				posArray[pointCount] += Vector3(cosf(turn) * away, sinf(turn) * away, away * 0.42f * high);
				posArray[pointCount] += Vector3(3.6f, 1.8f, 0.0f) * (seconds * high * high);		// low ones creep over the ground, the wind has the high ones
				sizeArray[pointCount] *= part;
				// the whole cloud has a lit and a dark side as well
				const Vector3 out3 = posArray[pointCount] - uaHeart;
				const Real lit = 0.92f + 0.30f * clamp(-1.0f, (out3 * uaSunny) / uaBulk, 1.0f);
				RGBAArray[pointCount].X = min(1.0f, RGBAArray[pointCount].X * lit); RGBAArray[pointCount].Y = min(1.0f, RGBAArray[pointCount].Y * lit); RGBAArray[pointCount].Z = min(1.0f, RGBAArray[pointCount].Z * lit);
			}
			m_uaSunShares[pointCount] = uaDull ? uaSunShare : 0.0f;
			angleArray[pointCount] = (uint8)(Int)(angle * 255.0f / (2.0f * PI));

			if (++pointCount == MAX_POINTS_PER_GROUP)
			{
				if (!canBatch)
				{
					break;
				}

				// TheSuperHackers @info The Buffer is full mid-system so draw what we have and carry on with the SAME system.
				// This prevents particles being dropped. Bank the stats first as the flush resets count to 0.
				m_onScreenParticleCount += (pointCount - startCount);
				flushParticleBatch(rinfo, pointCount);
				initializeBatch(*sys, texture, shader);
				startCount = 0;
			}
		}

		if (pointCount == startCount)
		{
			continue;	//this system has no particles to render
		}

		const UnsignedInt volumeParticleDepth = sys->getVolumeParticleDepth();

		// Handle drawing streak type particles.
		if ( sys->isUsingStreak() && (pointCount >= 2) )
		{
			m_streakLine->Reset_Line();

			m_streakLine->Set_Texture( texture.Peek() );
			m_streakLine->Set_Shader(shader);

			//UPDATE THE STREAK'S ARRAYS
			m_streakLine->Set_LocsWidthsColors(
				pointCount,
				m_posBuffer->Get_Array(),
				m_sizeBuffer->Get_Array(),
				m_RGBABuffer->Get_Array(),
				&personalities[0]
				);

			//WWASSERT( m_streakLine->Get_Num_Points() == pointCount );

			// This is the happy place for this!
			RGBAArray[0].X = 0;//eliminates the scissor edge on the trailing edge of the streak
			RGBAArray[0].Y = 0;
			RGBAArray[0].Z = 0;
			RGBAArray[0].W = 0;


			//RENDER STREAK!
			m_streakLine->Render( rinfo );
			m_onScreenParticleCount += (pointCount - startCount);
			pointCount = startCount;
		}
		// Handle lone streak type particles by drawing them as regular particles.
		else if (sys->isUsingStreak() && (pointCount == 1))
		{
			m_onScreenParticleCount += (pointCount - startCount);
			initializeBatch(*sys, texture, shader);
			flushParticleBatch(rinfo, pointCount);
			startCount = 0;
		}
		// Handle volumetric type particle systems.
		else if( sys->isUsingVolumeParticles() && volumeParticleDepth > DEFAULT_VOLUME_PARTICLE_DEPTH )
		{
			m_pointGroup->Set_Texture( texture.Peek() );
			m_pointGroup->Set_Flag( PointGroupClass::TRANSFORM, true );	// transform to screen space
			m_pointGroup->Set_Shader(shader);

			/// @todo Use both QUADS and TRIS for particles
			m_pointGroup->Set_Point_Mode( PointGroupClass::QUADS );
			m_pointGroup->Set_Arrays( m_posBuffer, m_RGBABuffer, nullptr, m_sizeBuffer, m_angleBuffer, nullptr, pointCount );
			m_pointGroup->Set_Billboard(sys->getParticleAlignment() == ParticleSystemInfo::PARTICLE_ALIGNMENT_BILLBOARD);

			/// @todo Support animated texture particles
			/// @todo lorenzen sez: unimplemented code wastes cpu cycles
			m_pointGroup->Set_Point_Frame( 0 );

			m_pointGroup->RenderVolumeParticle( rinfo, volumeParticleDepth);
			m_onScreenParticleCount += (pointCount - startCount);
			pointCount = startCount;
		}


		/// @todo lorenzen sez: this should be debug only:
		//add particle count to total
		m_onScreenParticleCount += (pointCount - startCount);

	/*
		// draw the wind vector for this particle system on the screen
		UnsignedInt width = TheDisplay->getWidth();
		UnsignedInt height = TheDisplay->getHeight();
		Coord3D worldStart, worldEnd;
		ICoord2D pixelStart, pixelEnd;
		sys->getPosition( &worldStart );
		worldEnd.x = Cos( sys->getWindAngle() ) * 50.0f + worldStart.x;
		worldEnd.y = Sin( sys->getWindAngle() ) * 50.0f + worldStart.y;
		worldEnd.z = worldStart.z;
		TheTacticalView->worldToScreen( &worldStart, &pixelStart );
		TheTacticalView->worldToScreen( &worldEnd, &pixelEnd );
		Color colorStart = GameMakeColor( 255, 255, 255, 255 );
		Color colorEnd = GameMakeColor( 255, 128, 128, 255 );
		TheDisplay->drawLine( pixelStart.x, pixelStart.y, pixelEnd.x, pixelEnd.y, 1.0f, colorStart, colorEnd );
	*/


	}

	// TheSuperHackers @info Flush the last batch if one is pending.
	flushParticleBatch(rinfo, pointCount);

	if (uaVolume)
		drawTrails(rinfo, uaDim, uaSunShare);

		/// @todo lorenzen sez: this should be debug only:
	TheParticleSystemManager->setOnScreenParticleCount(m_onScreenParticleCount);

	if (m_uaAgain)
		return;

	//Draw any particles belonging to weather effects
	if (TheSnowManager)
		((W3DSnowManager *)TheSnowManager)->render(rinfo);

	//Now process screen smudges which are particles that distort the background behind them.
	if(TheSmudgeManager)
	{
		((W3DSmudgeManager *)TheSmudgeManager)->render(rinfo);
	}
}

void W3DParticleSystemManager::drawTrails(RenderInfoClass& rinfo, const RGBColor& dim, Real sunShare)
{
	const UnsignedInt now = uaMatchTime();
	const Real phase = TheFramePacer->getLogicFramePhase() / 30.0f;		// between two steps of the match
	for (size_t i = 0; i < s_trails.size();)
		if (now < s_trails[i].seen || now - s_trails[i].seen > 2000u)
		{
			s_trails[i] = s_trails.back();
			s_trails.pop_back();
		}
		else
			++i;
	if (s_puffs.empty())
		return;

	RefCountPtr<TextureClass> texture;
	texture.Assign_No_Add_Ref(W3DDisplay::m_assetManager->Get_Texture("EXCloud02.tga"));
	if (texture.Peek() == nullptr)
		return;
	const Bool heaped = UALook_on(UALOOK_BLASTS) && uaBillows() != nullptr;
	if (heaped)
		texture = uaBillows();
	const ShaderClass blend = getParticleShader(ParticleSystemInfo::ALPHA, heaped);
	m_batchTexture = texture;
	m_batchShader = blend;
	m_batchParticleAlignment = ParticleSystemInfo::PARTICLE_ALIGNMENT_BILLBOARD;

	const Vector3 middle = m_currentBoundingBox.Center, reach = m_currentBoundingBox.Extent;
	UnsignedInt count = 0;
	Bool any = FALSE;
	for (const UAPuff &p : s_puffs)
	{
		const Real ahead = now < p.born && p.born - now < 1000u ? (p.born - now) * 0.001f : 0.0f;
		if (ahead > 0.0f && (p.own || ahead > phase))
		{
			any = TRUE;		// not yet
			continue;
		}
		const Real age = ahead > 0.0f ? phase - ahead : now >= p.born ? (now - p.born) * 0.001f + phase : p.life;	// (another match begins at 0 again)
		if (age >= p.life)
			continue;
		any = TRUE;
		Vector3 at = p.at + p.drift * (p.own ? (1.0f - expf(-1.5f * age)) / 1.5f : age);
		if (p.own)
			at += Vector3(4.0f, 2.0f, 0.4f) * age;		// then the wind has it
		const Real size = p.size + p.grows * age / (1.0f + 0.35f * age);
		if (WWMath::Fabs(at.X - middle.X) > reach.X + size || WWMath::Fabs(at.Y - middle.Y) > reach.Y + size || WWMath::Fabs(at.Z - middle.Z) > reach.Z + size)
			continue;
		const Real thin = 1.0f - age / p.life, hot = p.own ? 0.0f : max(0.0f, 1.0f - age * 9.0f);	// the first moment behind the engine still glows
		const Real grey = 0.90f + 0.08f * p.shade / 255.0f;
		m_posBuffer->Get_Array()[count] = at;
		m_sizeBuffer->Get_Array()[count] = size;
		m_angleBuffer->Get_Array()[count] = (uint8)(p.angle + (Int)(age * (p.shade - 128) * 0.14f));
		m_RGBABuffer->Get_Array()[count] = Vector4(grey * dim.red + hot * (1.0f - grey * dim.red), grey * 0.97f * dim.green + hot * (0.74f - grey * dim.green),
			grey * 0.92f * dim.blue + hot * (0.42f - grey * dim.blue), p.thick * thin * (0.55f + 0.45f * thin) * min(1.0f, 0.5f + age * 6.0f));
		if (p.own)
			m_RGBABuffer->Get_Array()[count] = Vector4(p.colour.X * dim.red, p.colour.Y * dim.green, p.colour.Z * dim.blue, p.thick * thin * (0.35f + 0.65f * thin) * min(1.0f, age * 7.0f));
		m_uvRects[count] = heaped ? uaBillowPart(p.shade, p.own ? 5 + (p.shade >> 5 & 1) : 3) : RectClass(0.0f, 0.0f, 1.0f, 1.0f);
		if (heaped)
		{
			const Vector4 c = m_RGBABuffer->Get_Array()[count];
			const Real bright = p.own ? 0.80f : UABILLOWS_BRIGHT + (1.0f - UABILLOWS_BRIGHT) * hot;
			m_RGBABuffer->Get_Array()[count] = getVertexColor(RGBColor{ c.X * bright, c.Y * bright, c.Z * bright }, c.W, ParticleSystemInfo::ALPHA, TRUE);
			m_sizeBuffer->Get_Array()[count] = size * (p.own ? 1.32f : 1.18f);
			if (p.own)		// its light is in the picture: it may only sway
				m_angleBuffer->Get_Array()[count] = (uint8)((p.angle >> 3) - 16 + (Int)(age * (p.shade - 128) * 0.05f));
		}
		m_uaSunShares[count] = 0.45f * sunShare * (1.0f - hot);
		if (++count == MAX_POINTS_PER_GROUP)
		{
			m_onScreenParticleCount += count;
			flushParticleBatch(rinfo, count);
			m_batchTexture = texture;
			m_batchShader = blend;
		}
	}
	m_onScreenParticleCount += count;
	flushParticleBatch(rinfo, count);
	if (!any)
	{
		s_puffs.clear();
		s_nextPuff = 0;
	}
}

Bool W3DParticleSystemManager::finishedBatch(const ParticleSystem& system, const RefCountPtr<TextureClass>& texture, const ShaderClass& shader)
{
	return texture.Peek() != m_batchTexture.Peek() ||
		shader.Get_Bits() != m_batchShader.Get_Bits() ||
		system.getParticleAlignment() != m_batchParticleAlignment;
}

void W3DParticleSystemManager::initializeBatch(const ParticleSystem& system, const RefCountPtr<TextureClass>& texture, const ShaderClass& shader)
{
	m_batchTexture = texture;
	m_batchShader = shader;
	m_batchParticleAlignment = system.getParticleAlignment();
}

void W3DParticleSystemManager::flushParticleBatch(RenderInfoClass& rinfo, UnsignedInt& pointCount)
{
	if (pointCount > 0)
	{
		if (m_batchParticleAlignment == ParticleSystemInfo::PARTICLE_ALIGNMENT_CONFORMING)
		{
			m_terrainParticles->setTexture(m_batchTexture.Peek());
			m_terrainParticles->setShader( m_batchShader );
			m_terrainParticles->setArrays( m_posBuffer, m_RGBABuffer, m_sizeBuffer, m_angleBuffer, pointCount );
			m_terrainParticles->setBoundingBox( m_currentBoundingBox );
			m_terrainParticles->render();
		}
		else // draw regular point group
		{
			m_pointGroup->Set_Texture(m_batchTexture.Peek());
			m_pointGroup->Set_Shader(m_batchShader);
			m_pointGroup->Set_Flag(PointGroupClass::TRANSFORM, true);
			m_pointGroup->Set_Point_Mode(PointGroupClass::QUADS);
			m_pointGroup->Set_Arrays(m_posBuffer, m_RGBABuffer, nullptr, m_sizeBuffer, m_angleBuffer, nullptr, pointCount);
			m_pointGroup->Set_Billboard(m_batchParticleAlignment == ParticleSystemInfo::PARTICLE_ALIGNMENT_BILLBOARD);
			m_pointGroup->Set_Point_Frame(0);
			m_pointGroup->Set_Texture_UV_Rects(m_uvRects);
			m_pointGroup->Set_Sunny_Side(m_uaSunShares, m_uaToSun);
			m_pointGroup->Render(rinfo);
			m_pointGroup->Set_Sunny_Side(nullptr, m_uaToSun);
		}

		pointCount = 0;
	}

	m_batchTexture.Clear();
	m_batchParticleAlignment = ParticleSystemInfo::PARTICLE_ALIGNMENT_BILLBOARD;
	m_batchShader = ShaderClass();
}
