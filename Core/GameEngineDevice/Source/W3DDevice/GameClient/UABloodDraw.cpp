// UA build: marks of blood on the ground, see UABloodDraw.h. They only darken the ground (multiplied), so light, shadow and wetness stay right.
#include "W3DDevice/GameClient/UABloodDraw.h"

#include "Common/FramePacer.h"
#include "GameClient/UABlood.h"
#include "GameLogic/GameLogic.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/Renderer.h"

#include <algorithm>
#include <math.h>
#include <vector>

namespace
{
	enum { TILE = 128, ACROSS = 4, WIDE = ACROSS * TILE, HIGH = 2 * TILE };			///< eight pictures, UABloodMark::picture
	static_assert(UABLOOD_PICTURES <= 2 * ACROSS, "no room for the pictures of blood");
	struct Vertex { float x, y, z; DWORD colour; float u, v; };
	IDirect3DTexture8 *s_picture = nullptr;
	bool s_refused = false;

	float clamp01( float v ) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
	float ease( float a, float b, float v ) { v = clamp01((v - a) / (b - a)); return v * v * (3.0f - 2.0f * v); }

	float dice( unsigned int a, unsigned int b )
	{
		unsigned int h = (a * 374761393u + b * 668265263u) ^ 0x5bd1e995u;
		h = (h ^ (h >> 13)) * 1274126177u;
		return ((h ^ (h >> 16)) & 0xffff) / 65535.0f;
	}

	/// soft lumps, period 256
	float lumps( float x, float y )
	{
		const int ix = (int)floorf(x), iy = (int)floorf(y);
		const float fx = ease(0, 1, x - ix), fy = ease(0, 1, y - iy);
		const float a = dice(ix & 255, iy & 255), b = dice((ix + 1) & 255, iy & 255), c = dice(ix & 255, (iy + 1) & 255), d = dice((ix + 1) & 255, (iy + 1) & 255);
		return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
	}

	float drop( float x, float y, float cx, float cy, float r ) { return ease(r, r * 0.6f, sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy))); }

	/// how thick the blood lies, x and y from -1 to 1 (y is the way a wounded man is dragged)
	float thickness( int picture, float x, float y )
	{
		const int kind = std::min<int>(picture, UABLOOD_TRAIL);
		const float r = sqrtf(x * x + y * y), wobble = lumps(x * 3.1f + 40.0f, y * 3.1f + 40.0f) * 0.7f + lumps(x * 8.0f + 90.0f, y * 8.0f + 90.0f) * 0.3f;
		float most = 0.0f;
		if (kind == UABLOOD_TRAIL)
		{
			// rubbed into the ground: no edge, streaks along the way, holes, thin at both ends
			const float own = 17.0f * (picture - UABLOOD_TRAIL), soft = lumps(x * 2.2f + own + 30.0f, y * 2.2f + own + 70.0f), fine = lumps(x * 6.0f + own + 10.0f, y * 5.0f + own + 150.0f);
			const float streak = lumps(x * 7.0f + own + 60.0f, y * 1.6f + own + 60.0f), bend = 0.5f * (lumps(own + 5.0f, y * 1.5f + own + 20.0f) - 0.5f);
			const float side = ease(0.80f, 0.05f, fabsf(x - bend) + 0.55f * (soft - 0.5f)), ends = ease(0.95f, 0.15f, fabsf(y) + 0.45f * (fine - 0.5f));
			float smear = 0.95f * side * ends * ease(0.30f, 0.66f, 0.40f * streak + 0.35f * soft + 0.25f * fine);
			for (unsigned int i = 0; i < 5; ++i)
			{
				const unsigned int seed = 700u + picture * 20u + i;
				smear = std::max(smear, 0.6f * drop(x, y * 1.5f, dice(seed, 1) * 1.5f - 0.75f, dice(seed, 2) * 2.2f - 1.1f, 0.03f + 0.06f * dice(seed, 3)));
			}
			return smear * ease(1.0f, 0.88f, std::max(fabsf(x), fabsf(y)));
		}
		if (kind == UABLOOD_POOL)
			most = ease(0.80f, 0.55f, r + 0.75f * (wobble - 0.5f)) * (0.75f + 0.25f * ease(0.6f, 0.1f, r));
		if (kind == UABLOOD_SPLASH)
			most = ease(0.45f, 0.25f, r + 0.5f * (wobble - 0.5f)) * 0.8f;
		const int count = kind == UABLOOD_DROPS ? 22 : kind == UABLOOD_SPLASH ? 46 : 9;
		for (int i = 0; i < count; ++i)
		{
			const unsigned int seed = kind * 100u + i;
			const float turn = dice(seed, 1) * 6.2832f, away = (kind == UABLOOD_DROPS ? 0.1f : kind == UABLOOD_SPLASH ? 0.3f : 0.6f) + dice(seed, 2) * 0.45f;
			const float size = 0.015f + 0.05f * dice(seed, 3) * dice(seed, 4) * (kind == UABLOOD_DROPS ? 1.6f : 1.2f);
			// drops of a splash are long, away from the middle
			const float c = cosf(turn), s = sinf(turn), along = x * c + y * s - away, across = -x * s + y * c;
			most = std::max(most, 0.85f * drop(along * (kind == UABLOOD_SPLASH ? 0.45f : 0.8f), across, 0.0f, 0.0f, size));
		}
		return most * ease(1.0f, 0.9f, r);
	}

	bool ready( LPDIRECT3DDEVICE8 dev )
	{
		if (s_picture || s_refused)
			return s_picture != nullptr;
		if (FAILED(dev->CreateTexture(WIDE, HIGH, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &s_picture)) || !s_picture)
		{
			s_picture = nullptr;
			s_refused = true;
			return false;
		}
		std::vector<float> p(WIDE * HIGH);
		for (int y = 0; y < HIGH; ++y)
			for (int x = 0; x < WIDE; ++x)
				p[y * WIDE + x] = thickness((y / TILE) * ACROSS + x / TILE, ((x % TILE) + 0.5f) / TILE * 2.0f - 1.0f, ((y % TILE) + 0.5f) / TILE * 2.0f - 1.0f);
		int wide = WIDE, high = HIGH;
		for (unsigned int level = 0; level < s_picture->GetLevelCount(); ++level)
		{
			D3DLOCKED_RECT r;
			if (FAILED(s_picture->LockRect(level, &r, nullptr, 0)))
				break;
			for (int y = 0; y < high; ++y)
				for (int x = 0; x < wide; ++x)
				{
					// what is left of the light of the ground: a thin film is redder, thick blood is dark
					const float a = p[y * wide + x];
					((DWORD *)((char *)r.pBits + y * r.Pitch))[x] = D3DCOLOR_COLORVALUE(1.0f - 0.52f * a, 1.0f - 0.92f * a, 1.0f - 0.90f * a, 1.0f);
				}
			s_picture->UnlockRect(level);
			const int halfWide = std::max(1, wide / 2), halfHigh = std::max(1, high / 2), right = wide > 1 ? 1 : 0, below = high > 1 ? wide : 0;
			for (int y = 0; y < halfHigh; ++y)
				for (int x = 0; x < halfWide; ++x)
				{
					const float *from = &p[(high > 1 ? y * 2 : 0) * wide + (wide > 1 ? x * 2 : 0)];
					p[y * halfWide + x] = 0.25f * (from[0] + from[right] + from[below] + from[below + right]);
				}
			wide = halfWide;
			high = halfHigh;
		}
		return true;
	}
}

void UABloodDraw_draw()
{
	const std::deque<UABloodMark>& marks = UABlood_marks();
	LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
	if (marks.empty() || !dev || !ready(dev))
		return;
	const float frame = (float)TheGameLogic->getFrame() + TheFramePacer->getLogicFramePhase();
	static std::vector<Vertex> s_out;
	s_out.clear();
	for (const UABloodMark& m : marks)
	{
		const float strong = UABlood_strength(m, frame);
		if (strong <= 0.0f)
			continue;
		const DWORD colour = (DWORD)(strong * 255.0f) << 24 | 0xffffff;
		// a pool is small at first
		const float zoom = m.kind == UABLOOD_POOL ? 1.0f / (0.45f + 0.55f * strong) : 1.0f, left = (m.picture % ACROSS) * (1.0f / ACROSS), top = (m.picture / ACROSS) * 0.5f;
		Vertex v[UABLOOD_GRID * UABLOOD_GRID];
		for (int j = 0; j < UABLOOD_GRID; ++j)
			for (int i = 0; i < UABLOOD_GRID; ++i)
			{
				const int k = j * UABLOOD_GRID + i;
				const float a = clamp01(((float)i / (UABLOOD_GRID - 1) - 0.5f) * zoom + 0.5f), b = clamp01(((float)j / (UABLOOD_GRID - 1) - 0.5f) * zoom + 0.5f);
				v[k].x = m.x[k];
				v[k].y = m.y[k];
				v[k].z = m.z[k] + (m.kind == UABLOOD_TRAIL ? 0.25f + 0.65f * strong : 0.25f);		// on the blades of short grass, else the grass hides it
				v[k].colour = colour;
				v[k].u = left + (0.02f + a * 0.96f) / ACROSS;
				v[k].v = top + (0.02f + b * 0.96f) * 0.5f;
			}
		for (int j = 0; j + 1 < UABLOOD_GRID; ++j)
			for (int i = 0; i + 1 < UABLOOD_GRID; ++i)
			{
				const int k = j * UABLOOD_GRID + i;
				const int six[6] = { k, k + 1, k + UABLOOD_GRID, k + UABLOOD_GRID, k + 1, k + UABLOOD_GRID + 1 };
				for (int n : six)
					s_out.push_back(v[n]);
			}
	}
	if (s_out.empty())
		return;
	D3DMATRIX world;
	dev->GetTransform(D3DTS_WORLD, &world);
	const float one[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
	dev->SetTransform(D3DTS_WORLD, (const D3DMATRIX *)one);
	static const DWORD STAGE[][2] = {
		{ D3DTSS_COLOROP, D3DTOP_BLENDDIFFUSEALPHA }, { D3DTSS_COLORARG1, D3DTA_TEXTURE }, { D3DTSS_COLORARG2, D3DTA_TFACTOR },
		{ D3DTSS_ALPHAOP, D3DTOP_SELECTARG1 }, { D3DTSS_ALPHAARG1, D3DTA_DIFFUSE },
		{ D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP }, { D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP },
		{ D3DTSS_MINFILTER, D3DTEXF_LINEAR }, { D3DTSS_MAGFILTER, D3DTEXF_LINEAR }, { D3DTSS_MIPFILTER, D3DTEXF_LINEAR },
		{ D3DTSS_TEXCOORDINDEX, 0 }, { D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE },
	};
	static const DWORD STATES[][2] = {
		{ D3DRS_LIGHTING, FALSE }, { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_FOGENABLE, FALSE }, { D3DRS_SPECULARENABLE, FALSE },
		{ D3DRS_ZENABLE, TRUE }, { D3DRS_ZFUNC, D3DCMP_LESSEQUAL }, { D3DRS_ZWRITEENABLE, FALSE }, { D3DRS_ZBIAS, 8 },
		{ D3DRS_ALPHATESTENABLE, FALSE }, { D3DRS_ALPHABLENDENABLE, TRUE }, { D3DRS_SRCBLEND, D3DBLEND_ZERO }, { D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR },
		{ D3DRS_TEXTUREFACTOR, 0xffffffff }, { D3DRS_COLORWRITEENABLE, 0x7 },
	};
	dev->SetPixelShader(0);
	dev->SetVertexShader(D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1);
	dev->SetTexture(0, s_picture);
	dev->SetTexture(1, nullptr);
	for (const DWORD *s : STAGE)
		dev->SetTextureStageState(0, (D3DTEXTURESTAGESTATETYPE)s[0], s[1]);
	dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
	for (const DWORD *s : STATES)
		dev->SetRenderState((D3DRENDERSTATETYPE)s[0], s[1]);
	dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, (UINT)(s_out.size() / 3), &s_out[0], sizeof(Vertex));
	dev->SetTexture(0, nullptr);
	dev->SetRenderState(D3DRS_ZBIAS, 0);
	dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
	dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
	dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
	dev->SetTransform(D3DTS_WORLD, &world);
	dev->SetVertexShader(0);
	ShaderClass::Invalidate();
	Renderer::Invalidate_Cached_Render_States();
}

void UABloodDraw_release()
{
	if (s_picture)
		s_picture->Release();
	s_picture = nullptr;
	s_refused = false;
}
