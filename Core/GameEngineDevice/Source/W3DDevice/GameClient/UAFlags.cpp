// UA build, Rubizh map: flags on the trenches of the front, see UAFlags.h.
// A trench that stands flies the flag of its side from the start of the match. When it falls the cloth comes down and the pole leans.
// While infantry takes the place the new flag climbs with the work, and it is at the top when the trench rises.
// What an enemy does in the fog of war is not shown: the flag stays as it was seen last, but a trench that has risen is announced to
// both sides anyway, so that one is shown at once.
// Picture: Art/Textures/UA_Flags.dds (tools/flags), 1024 x 1024: West and East, each as seen from the front and from behind, so that the
// sign never stands mirrored (the mirrored half of our mark is the sign of the other side).
#include <math.h>

#include "W3DDevice/GameClient/UAFlags.h"
#include "Common/FileSystem.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/UAMood.h"
#include "GameClient/UAPlaces.h"
#include "GameClient/UAWeather.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/UATrench.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "WW3D2/assetmgr.h"
#include "WW3D2/camera.h"
#include "WW3D2/dx8indexbuffer.h"
#include "WW3D2/dx8vertexbuffer.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/shader.h"
#include "WW3D2/texture.h"
#include "WW3D2/vertmaterial.h"
#include "WW3D2/ww3d.h"

bool uaSunDirection( Vector3 *sun );		// W3DDisplay.cpp: toward the sun of the picture

namespace
{
	enum { TRENCHES = 18, MOST = TRENCHES + UAPLACES_MOST, ACROSS = 14, DOWN = 7, ROUND = 7, RINGS = 4 };
	enum { CLOTH = (ACROSS + 1) * (DOWN + 1), POLE = (ROUND + 1) * RINGS, ONE = CLOTH + POLE, CORNERS = (ACROSS * DOWN + ROUND * (RINGS - 1)) * 6 };
	enum { SHADE_DOWN = 3, SHADE_POLE = 8, SHADE = (ACROSS + 1) * (SHADE_DOWN + 1) + 2 * (SHADE_POLE + 1), SHADE_CORNERS = (ACROSS * SHADE_DOWN + SHADE_POLE) * 6 };
	const float WIDE = 27.0f, TALL = 18.0f, HIGH = 47.0f;		// a soldier is about 11 tall
	const float AT_X = 31.0f, AT_Y = 5.0f;									// beside the earthworks; free ground whichever way the trench looks
	const float LOWEST = TALL + 5.0f;												// where the upper edge hangs before it climbs
	const float LEAN = 0.42f;																// of a pole without a trench
	const float WIND_X = 0.894f, WIND_Y = 0.447f;						// as in the grass

	#define SC_FLAG ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_ENABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_ONE, \
		ShaderClass::DSTBLEND_ZERO, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
		ShaderClass::ALPHATEST_ENABLE, ShaderClass::CULL_MODE_DISABLE, ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )
	ShaderClass flagShader(SC_FLAG);
	#define SC_FLAG_SHADE ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_DISABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_SRC_ALPHA, \
		ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_DISABLE, \
		ShaderClass::ALPHATEST_DISABLE, ShaderClass::CULL_MODE_DISABLE, ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )
	ShaderClass shadeShader(SC_FLAG_SHADE);

	struct Flag
	{
		bool known;
		int side;							///< whose cloth, 0 = none
		float up;							///< 0 = below, 1 = at the top
		float lean;						///< 0 = the pole stands, 1 = it leans
	};
	Flag s_flags[MOST];
	unsigned int s_frame = 0;

	DX8VertexBufferClass *vertices = nullptr;
	DX8IndexBufferClass *indices = nullptr;
	TextureClass *texture = nullptr;
	VertexMaterialClass *material = nullptr;
	int state = 0;

	bool init()
	{
		if (!TheFileSystem->doesFileExist("Art/Textures/UA_Flags.dds"))
			return false;
		texture = WW3DAssetManager::Get_Instance()->Get_Texture("UA_Flags.tga", MIP_LEVELS_ALL);
		vertices = NEW_REF(DX8VertexBufferClass, (DX8_FVF_XYZDUV1, MOST * (ONE + SHADE), DX8VertexBufferClass::USAGE_DYNAMIC));
		indices = NEW_REF(DX8IndexBufferClass, (MOST * (CORNERS + SHADE_CORNERS)));
		material = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
		DX8IndexBufferClass::WriteLockClass lock(indices);
		unsigned short *ib = lock.Get_Index_Array();
		const auto net = [&ib]( int from, int across, int down )
		{
			for (int y = 0; y < down; ++y)
				for (int x = 0; x < across; ++x)
				{
					const unsigned short a = (unsigned short)(from + y * (across + 1) + x), b = (unsigned short)(a + across + 1);
					*ib++ = a; *ib++ = b; *ib++ = a + 1;
					*ib++ = a + 1; *ib++ = b; *ib++ = b + 1;
				}
		};
		for (int i = 0; i < MOST; ++i)
		{
			net(i * ONE, ACROSS, DOWN);
			net(i * ONE + CLOTH, ROUND, RINGS - 1);
		}
		for (int i = 0; i < MOST; ++i)
		{
			net(MOST * ONE + i * SHADE, ACROSS, SHADE_DOWN);
			net(MOST * ONE + i * SHADE + (ACROSS + 1) * (SHADE_DOWN + 1), SHADE_POLE, 1);
		}
		return texture != nullptr;
	}

	float limit( float v, float low, float high ) { return v < low ? low : v > high ? high : v; }
	float toward( float v, float to, float step ) { return v < to ? min(to, v + step) : max(to, v - step); }

	bool seen( const Coord3D &at )
	{
		const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		return me && ThePartitionManager->getShroudStatusForPlayer(me->getPlayerIndex(), &at) == CELLSHROUD_CLEAR;
	}

	/// up and down with the state of the trench; seconds since the last picture
	void live( Flag &f, const UATrenchPlace &p, float seconds )
	{
		if (!f.known)
		{
			f.known = true;
			f.side = p.holder;
			f.up = p.holder ? 1.0f : 0.0f;
			f.lean = p.holder ? 0.0f : 1.0f;
			return;
		}
		if (p.holder == 0 && !seen(p.at))
			return;
		int side = p.holder;
		float up = 1.0f;
		if (side == 0 && p.taker != 0)
		{
			side = p.taker;
			up = 0.92f * limit(p.done, 0.0f, 1.0f);
		}
		else if (side == 0)
			up = 0.0f;
		if (side == 0 || f.side == 0 || f.side == side)
		{
			if (f.side == 0 && side != 0)
				f.side = side;
			f.up = toward(f.up, up, seconds * (up < f.up ? 0.75f : p.holder ? 0.4f : 0.12f));
			if (side == 0 && f.up <= 0.0f)
				f.side = 0;
		}
		else		// first the old cloth comes down
		{
			f.up = toward(f.up, 0.0f, seconds * 1.1f);
			if (f.up <= 0.0f)
				f.side = side;
		}
		f.lean = toward(f.lean, side == 0 && f.up < 0.6f ? 1.0f : 0.0f, seconds * (side == 0 ? 1.6f : 0.9f));
	}

	/// a place that infantry captures: its pole always stands, bare while it is nobody's. While somebody works there the old cloth comes
	/// down in the first half of the time and the new one climbs in the second. What may be known is settled in UAPlaces.cpp
	void livePlace( Flag &f, const UAPlace &p, float seconds )
	{
		int side = p.holder;
		float up = p.holder ? 1.0f : 0.0f;
		if (p.taker != 0 && p.taker != p.holder)
		{
			const bool down = p.holder != 0 && p.done < 0.5f;
			side = down ? p.holder : p.taker;
			up = 0.92f * limit(down ? 1.0f - 2.0f * p.done : p.holder ? 2.0f * p.done - 1.0f : p.done, 0.0f, 1.0f);
		}
		if (!f.known)
		{
			f.known = true;
			f.side = side;
			f.up = up;
			f.lean = 0.0f;
			return;
		}
		if (f.side != side && f.side != 0)
		{
			f.up = toward(f.up, 0.0f, seconds * 1.1f);
			if (f.up <= 0.0f)
				f.side = side;
			return;
		}
		f.side = side;
		f.up = toward(f.up, up, seconds * (up < f.up ? 0.75f : 0.4f));
	}

	struct Light { float sky[3], sun[3]; Vector3 way; };

	unsigned int colour( const Light &l, const Vector3 &n, bool cloth, float lit )
	{
		const float d = Vector3::Dot_Product(n, l.way);
		// the sun shines through cloth, a little weaker
		const float sun = d > 0.0f ? d : cloth ? -0.85f * d : 0.0f, sky = 0.82f + 0.18f * n.Z;
		unsigned int c = 0xff;
		for (int i = 0; i < 3; ++i)
			c = c << 8 | (unsigned int)(255.0f * limit((l.sky[i] * sky + l.sun[i] * sun) * lit, 0.0f, 1.0f));
		return c;
	}

	void put( VertexFormatXYZDUV1 &v, const Vector3 &at, unsigned int diffuse, float tu, float tv )
	{
		v.x = at.X; v.y = at.Y; v.z = at.Z; v.diffuse = diffuse; v.u1 = tu; v.v1 = tv;
	}

	/// the place on the ground that this point keeps from the sun
	void onGround( VertexFormatXYZDUV1 &v, const Vector3 &p, const Vector3 &foot, const Vector3 &sun, unsigned int diffuse )
	{
		Vector3 q = p - sun * ((p.Z - foot.Z) / sun.Z);
		const float z = TheTerrainRenderObject->getHeightMapHeight(q.X, q.Y, nullptr);
		q -= sun * ((z - foot.Z) / sun.Z);						// on a slope it comes down sooner or later
		q.Z = TheTerrainRenderObject->getHeightMapHeight(q.X, q.Y, nullptr) + 0.35f;
		put(v, q, diffuse, 0.0f, 0.0f);
	}

	void build( VertexFormatXYZDUV1 *v, VertexFormatXYZDUV1 *shade, const Vector3 &sun, float dark, const Flag &f, const Vector3 &foot, const Vector3 &look, const Light &light, float lit, double seconds, float gust, int number )
	{
		// a pole that leans goes to the lee
		const float turn = LEAN * f.lean * f.lean * (3.0f - 2.0f * f.lean), c = cosf(turn), s = sinf(turn);
		const Vector3 up(WIND_X * s, WIND_Y * s, c);
		Vector3 along(WIND_X * c, WIND_Y * c, -s);
		Vector3 side;
		Vector3::Cross_Product(up, along, &side);
		// cloth
		const float top = LOWEST + (HIGH - 1.5f - LOWEST) * f.up;
		// a rope that is pulled: the cloth gathers while it lies below
		const float open = f.side == 0 ? 0.0f : limit(f.up * 9.0f, 0.0f, 1.0f);
		const bool front = Vector3::Dot_Product(side, look) > 0.0f;
		// from the front the pole is on the left
		const float left = front ? 0.0f : 0.5f, over = f.side == 2 ? 0.34375f : 0.0f;
		const double run = seconds * (3.6 + 1.6 * gust) + number * 1.7;
		const float beat = (float)fmod(run, 6.283185307179586), quick = (float)fmod(run * 2.0 + 0.9, 6.283185307179586), slow = (float)fmod(seconds * 0.9 + number, 6.283185307179586);
		const float deep = 2.0f + 1.1f * gust, hang = 3.4f - 2.2f * gust;
		Vector3 at[CLOTH];
		for (int y = 0; y <= DOWN; ++y)
			for (int x = 0; x <= ACROSS; ++x)
			{
				const float a = (float)x / ACROSS, b = (float)y / DOWN;
				const float wave = sinf(a * 7.6f - beat + b * 0.7f) * deep * powf(a, 0.7f) + sinf(a * 15.0f - quick - b * 1.4f) * 0.45f * a;
				const float fall = hang * a * a + sinf(a * 5.0f - slow) * 0.5f * a;
				at[y * (ACROSS + 1) + x] = foot + up * (top - b * TALL * open - fall * open) + along * ((0.5f + a * WIDE * 0.95f) * open) + side * (wave * open);
			}
		for (int y = 0; y <= DOWN; ++y)
			for (int x = 0; x <= ACROSS; ++x, ++v)
			{
				const int i = y * (ACROSS + 1) + x;
				const Vector3 across = at[x < ACROSS ? i + 1 : i] - at[x > 0 ? i - 1 : i], down = at[y < DOWN ? i + ACROSS + 1 : i] - at[y > 0 ? i - ACROSS - 1 : i];
				Vector3 n;
				Vector3::Cross_Product(across, down, &n);
				if (n.Length2() > 0.0001f)
					n.Normalize();
				else
					n = side;
				if (Vector3::Dot_Product(n, look) > 0.0f)
					n = -n;
				put(*v, at[i], colour(light, n, true, lit), left + (0.004f + 0.492f * x / ACROSS), over + (0.0035f + 0.3335f * y / DOWN));
			}
		// their shadow; one layer, so that it is even
		const unsigned int black = (unsigned int)(255.0f * dark) << 24;
		for (int y = 0; y <= SHADE_DOWN; ++y)
			for (int x = 0; x <= ACROSS; ++x, ++shade)
			{
				const float b = (float)y / SHADE_DOWN;
				onGround(*shade, at[x] * (1.0f - b) + at[DOWN * (ACROSS + 1) + x] * b, foot, sun, black);
			}
		Vector3 thick;
		Vector3::Cross_Product(sun, Vector3(0.0f, 0.0f, 1.0f), &thick);
		thick.Normalize();
		for (int y = 0; y < 2; ++y)
			for (int x = 0; x <= SHADE_POLE; ++x, ++shade)
				onGround(*shade, foot + up * (HIGH * x / SHADE_POLE) + thick * (y ? 0.55f : -0.55f), foot, sun, black);
		// pole, a small cap on it
		static const float RING[RINGS][2] = { { 0.62f, -4.0f }, { 0.42f, HIGH }, { 0.85f, HIGH + 0.2f }, { 0.0f, HIGH + 1.8f } };
		for (int r = 0; r < RINGS; ++r)
			for (int k = 0; k <= ROUND; ++k, ++v)
			{
				const float w = 6.2831853f * k / ROUND;
				const Vector3 n = along * cosf(w) + side * sinf(w);
				put(*v, foot + up * RING[r][1] + n * RING[r][0], colour(light, n, false, lit), 0.02f + 0.1f * k / ROUND, 0.72f + 0.25f * r / RINGS);
			}
	}
}

void UAFlags_draw( CameraClass &camera )
{
	const UATrenchPlace *places = nullptr;
	const UAPlace *others = nullptr;
	const bool ready = TheGameLogic && ThePartitionManager && TheTerrainRenderObject;
	const int count = ready ? min((int)TRENCHES, (int)UATrench_all(&places)) : 0, more = ready ? min((int)UAPLACES_MOST, (int)UAPlaces_all(&others)) : 0;
	if (count + more == 0)
	{
		memset(s_flags, 0, sizeof(s_flags));
		return;
	}
	if (state == 0)
		state = init() ? 1 : -1;
	if (state < 0)
		return;
	const unsigned int frame = TheGameLogic->getFrame(), now = WW3D::Get_Logic_Time_Milliseconds();
	if (frame < s_frame)
		memset(s_flags, 0, sizeof(s_flags));		// a new match
	// the work goes by the clock of the match: it stands in a pause and runs with a fast replay
	const float passed = frame > s_frame ? min(2.0f, (frame - s_frame) / (float)LOGICFRAMES_PER_SECOND) : 0.0f;
	s_frame = frame;

	UAMood mood;
	UAWeather_mood(&mood);
	const GlobalData::TerrainLighting &sun = TheGlobalData->m_terrainLighting[TheGlobalData->m_timeOfDay][0];
	Light light;
	const float sky[3] = { sun.ambient.red, sun.ambient.green, sun.ambient.blue }, shine[3] = { sun.diffuse.red, sun.diffuse.green, sun.diffuse.blue };
	// at night the lamp of the trench keeps the side readable
	static const float LAMP[3] = { 0.15f, 0.13f, 0.10f };
	for (int i = 0; i < 3; ++i)
	{
		light.sky[i] = 0.55f * sky[i] + 0.15f + LAMP[i] * mood.night;
		light.sun[i] = 0.44f * shine[i] * (1.0f - 0.45f * mood.cloudy);
	}
	if (!uaSunDirection(&light.way) || light.way.Z < 0.15f)
		light.way.Set(-0.55f, -0.62f, 0.56f);
	const float dark = 0.36f * (1.0f - 0.8f * mood.cloudy) * (1.0f - 0.55f * mood.night) * (1.0f - 0.7f * mood.fog);

	W3DShroud *const fog = TheTerrainRenderObject->getShroud();
	const FrustumClass &view = camera.Get_Frustum();
	const Vector3 look = -camera.Get_Transform().Get_Z_Vector();
	const double seconds = now * 0.001;
	int drawn = 0;
	{
		DX8VertexBufferClass::WriteLockClass lock(vertices, D3DLOCK_DISCARD);
		VertexFormatXYZDUV1 *v = (VertexFormatXYZDUV1 *)lock.Get_Vertex_Array(), *shade = v + MOST * ONE;
		for (int i = 0; i < MOST; ++i)
		{
			Vector3 foot;
			if (i < TRENCHES)
			{
				if (i >= count || places[i].first == 0 || (places[i].at.x == 0.0f && places[i].at.y == 0.0f))
					continue;
				const UATrenchPlace &p = places[i];
				live(s_flags[i], p, passed);
				const float c = cosf(p.angle), s = sinf(p.angle);
				foot.Set(p.at.x + AT_X * c - AT_Y * s, p.at.y + AT_X * s + AT_Y * c, 0.0f);
			}
			else
			{
				if (i - TRENCHES >= more)
					break;
				const UAPlace &p = others[i - TRENCHES];
				livePlace(s_flags[i], p, passed);
				// the camera never turns: before the right corner nothing of the building covers the cloth
				foot.Set(p.at.x + 0.75f * p.reach + 6.0f, p.at.y - 0.75f * p.reach - 6.0f, 0.0f);
			}
			foot.Z = TheTerrainRenderObject->getHeightMapHeight(foot.X, foot.Y, nullptr);
			bool out = false;
			for (int side = 1; side < 5 && !out; ++side)
				out = Vector3::Dot_Product(foot + Vector3(0.0f, 0.0f, 0.5f * HIGH), view.Planes[side].N) - view.Planes[side].D > HIGH * 1.6f;
			if (out)
				continue;
			const float lit = fog ? fog->getDrawnLevel(foot.X, foot.Y) / 255.0f : 1.0f;
			const float gust = limit(0.35f + 0.25f * sinf((float)fmod(seconds * 0.7 + foot.X * 0.004, 6.283185307179586)) + 0.45f * mood.cloudy, 0.0f, 1.0f) * (1.0f - 0.45f * mood.rain) * (1.0f - 0.7f * mood.fog);
			build(v, shade, light.way, dark * lit, s_flags[i], foot, look, light, lit, seconds, gust, i);
			v += ONE;
			shade += SHADE;
			++drawn;
		}
	}
	if (!drawn)
		return;
	ShaderClass::Invalidate();
	Renderer::Set_Transform(RenderTransform_World, Matrix3D(true));
	Renderer::Set_Material(material);
	Renderer::Set_Texture(0, nullptr);
	Renderer::Set_Texture(1, nullptr);
	Renderer::Set_Index_Buffer(indices, 0);
	Renderer::Set_Vertex_Buffer(vertices);
	Renderer::Set_Shader(shadeShader);
	Renderer::Draw_Triangles(MOST * CORNERS, drawn * SHADE_CORNERS / 3, MOST * ONE, drawn * SHADE);
	Renderer::Set_Shader(flagShader);
	Renderer::Set_Texture(0, texture);
	Renderer::Draw_Triangles(0, drawn * CORNERS / 3, 0, drawn * ONE);
	Renderer::Set_Texture(0, nullptr);
	ShaderClass::Invalidate();
}

void UAFlags_release()
{
	REF_PTR_RELEASE(vertices);
	REF_PTR_RELEASE(indices);
	REF_PTR_RELEASE(texture);
	REF_PTR_RELEASE(material);
	state = 0;
}
