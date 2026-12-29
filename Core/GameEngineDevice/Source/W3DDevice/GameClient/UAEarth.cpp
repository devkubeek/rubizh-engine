// UA build: what an explosion throws up, see UAEarth.h.
// Nothing is simulated from picture to picture: every piece knows where it started and how fast, the rest is worked out from the time.
#include "W3DDevice/GameClient/UAEarth.h"
#include "W3DDevice/GameClient/UABillows.h"
#include "W3DDevice/GameClient/UASmokes.h"
#include "GameLogic/UABump.h"

#include <chrono>
#include <future>
#include "W3DDevice/GameClient/UARings.h"
#include "WW3D2/dx8wrapper.h"

#include <algorithm>
#include <math.h>
#include <vector>

namespace
{
	enum { BLASTS = 120, JETS = 16, CLODS = 1100, SPARKS = 700, MARKS = 420, TRACERS = 260, FLASHES = 80, SPLASHES = 70, WEDGES = 18, CLOUDS = 900 };
	const float FALL = 58.0f, JET_LIFE = 1.05f, STAYS = 38.0f, GOES = 7.0f, SPLASH_STAYS = 75.0f, SPLASH_GOES = 15.0f, SMOKE_SHADE = 5.5f;

	struct Jet { float way[3], reach, wide, delay; };
	struct Blast { float at[3], size, born, life; bool water; float pushes; int jets; Jet jet[JETS]; bool ball = false; };	///< ball: its fire hides the earth
	/// a piece of fire that cools to smoke. hot: seconds until it is only smoke; begins: 0 burning .. 3 cold; drag: how soon the air stops it
	struct Cloud { float from[3], speed[3], born, life, hot, begins, size, grows, drag, rises, thick, tint[3], roll, turns; int kind; bool other; float heart[3], reach; bool plain; float young; };	///< heart, reach: of the whole cloud, for its lit and its dark side; plain: old smoke of rockets; young: how dark it still is at first, 1 = as it stays
	struct Glare { float at[3], born, size, core; };	///< core: so long the middle of the fire stays blinding
	struct Clod { float from[3], speed[3], born, lands, rest, big, turn, axis, shade; int kind; float thin = 1.0f; };	///< kind: 0 earth, 1 stone, 2 wood, 3 straw; thin: its thickness against its length
	struct Spark { float from[3], speed[3], born, life; };
	struct Splash { float middle[3], born, pit; struct { float in[3], left[3], right[3], tip[3]; float strong; } wedge[WEDGES]; };

	struct Mark { float at[3], normal[3], born, stays, big; unsigned int on; int kind; };
	struct Tracer { float from[3], way[3], length, born, flight, colour[3]; };
	struct Light { float at[3], born, life, reach, power; };
	struct Flash { float at[3], way[3], born, big, roll, life; };

	std::vector<Mark> s_marks;
	std::vector<Tracer> s_tracers;
	std::vector<Flash> s_flashes;
	std::vector<Light> s_lights;
	size_t s_nextLight = 0;
	size_t s_nextMark = 0, s_nextTracer = 0, s_nextFlash = 0, s_nextBlast = 0;
	UARingsLook s_last = {};
	UAShotPlace s_place = nullptr;
	UAEarthGround s_ground = nullptr;
	std::vector<Blast> s_blasts;
	std::vector<Clod> s_clods;
	std::vector<Spark> s_sparks;
	std::vector<Splash> s_splashes;
	std::vector<Cloud> s_clouds;
	std::vector<Glare> s_glares;
	struct Went { float at[3], born, size; int kind; };
	std::vector<Went> s_guns;
	std::vector<Went> s_went;			// every explosion of the last seconds
	float s_time = 0.0f;
	size_t s_nextClod = 0, s_nextSpark = 0, s_nextCloud = 0;
	std::vector<UARingsVertex> s_soft, s_solid, s_flat;
	size_t s_glareEnd = 0;		// so many corners of s_soft belong to the flash and the heart of the fire, the rest are thin things
	struct Vertex { float x, y, z; DWORD colour; float u, v; };
	std::vector<Vertex> s_jets, s_behind, s_burn;		// jets before the fire and behind it
	enum { KINDS = 4, WIDE = 64, HIGH = 256 };		// of the picture of thrown earth: so many beside each other, points each
	IDirect3DTexture8 *s_texture = nullptr, *s_billows = nullptr;
	unsigned int s_dice = 11u;

	float chance() { s_dice = s_dice * 1664525u + 1013904223u; return (float)(s_dice >> 16) / 65535.0f; }	// not the dice of the match
	float between( float a, float b ) { return a + (b - a) * chance(); }

	template <class T> void keep( std::vector<T> &all, size_t &next, size_t most, const T &one )
	{
		if (all.size() < most)
			all.push_back(one);
		else
		{
			all[next] = one;
			next = (next + 1) % most;
		}
	}

	float lattice( int x, int y, int seed )
	{
		unsigned int h = (unsigned int)x * 374761393u + (unsigned int)y * 668265263u + (unsigned int)seed * 0x9e3779b9u;
		h = (h ^ (h >> 13)) * 1274126177u;
		return ((h ^ (h >> 16)) & 0xffff) / 65535.0f;
	}
	float noise( float x, float y, int seed )
	{
		const int ix = (int)floorf(x), iy = (int)floorf(y);
		float fx = x - ix, fy = y - iy;
		fx = fx * fx * (3.0f - 2.0f * fx); fy = fy * fy * (3.0f - 2.0f * fy);
		const float a = lattice(ix, iy, seed), b = lattice(ix + 1, iy, seed), c = lattice(ix, iy + 1, seed), d = lattice(ix + 1, iy + 1, seed);
		return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
	}

	/// a jet of earth from the ground (top row) to its tip: dense and torn along its way, single crumbs at the tip and beside it
	bool makeTexture()
	{
		if (s_texture)
			return true;
		LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
		if (!dev || FAILED(dev->CreateTexture(WIDE * KINDS, HIGH, 0, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &s_texture)) || !s_texture)
		{
			s_texture = nullptr;
			return false;
		}
		std::vector<float> light(WIDE * KINDS * HIGH), thick(WIDE * KINDS * HIGH);
		for (int k = 0; k < KINDS; ++k)
			for (int y = 0; y < HIGH; ++y)
				for (int x = 0; x < WIDE; ++x)
				{
					const float v = (y + 0.5f) / HIGH, bend = (noise(v * 3.0f, 0.5f, 91 + k) - 0.5f) * 0.5f * v;
					const float u = ((x + 0.5f) / WIDE * 2.0f - 1.0f) * 1.12f - bend;
					const float half = 0.20f + 0.62f * powf(v, 0.8f);
					const float body = 1.0f - fabsf(u) / half;
					const float strands = noise(x * 0.22f, y * 0.035f, 7 + k) * 0.55f + noise(x * 0.42f, y * 0.10f, 17 + k) * 0.45f;
					const float crumbs = noise(x * 0.36f, y * 0.33f, 27 + k);
					float a = body * 1.25f + (strands - 0.5f) * 1.5f - 0.15f - 1.25f * std::max(0.0f, v - 0.45f);
					a = std::max(a, (crumbs - 0.70f) * 5.0f * std::min(1.0f, (body + 0.25f) * 3.0f));
					a = std::min(1.0f, std::max(0.0f, a * 1.7f)) * std::min(1.0f, (1.0f - v) * 9.0f) * std::min(1.0f, (1.0f - fabsf((x + 0.5f) / WIDE * 2.0f - 1.0f)) * 5.0f);
					const size_t at = (size_t)y * WIDE * KINDS + k * WIDE + x;
					thick[at] = a;
					light[at] = 0.55f + 0.70f * noise(x * 0.30f, y * 0.16f, 37 + k) * (0.6f + 0.4f * strands) + 0.10f * v;
				}
		int w = WIDE * KINDS, h = HIGH;
		for (UINT level = 0; level < s_texture->GetLevelCount(); ++level)
		{
			D3DLOCKED_RECT r;
			if (FAILED(s_texture->LockRect(level, &r, nullptr, 0)))
				break;
			for (int y = 0; y < h; ++y)
				for (int x = 0; x < w; ++x)
				{
					const DWORD l = (DWORD)(std::min(1.0f, light[(size_t)y * w + x]) * 255.0f + 0.5f), a = (DWORD)(thick[(size_t)y * w + x] * 255.0f + 0.5f);
					((DWORD *)((char *)r.pBits + y * r.Pitch))[x] = a << 24 | l << 16 | l << 8 | l;
				}
			s_texture->UnlockRect(level);
			const int nw = std::max(1, w / 2), nh = std::max(1, h / 2), sx = w > 1 ? 1 : 0, sy = h > 1 ? 1 : 0;
			for (int y = 0; y < nh; ++y)
				for (int x = 0; x < nw; ++x)
					for (std::vector<float> *p : { &light, &thick })
					{
						const size_t a = (size_t)(y * (1 + sy)) * w + x * (1 + sx);
						(*p)[(size_t)y * nw + x] = ((*p)[a] + (*p)[a + sx] + (*p)[a + (size_t)sy * w] + (*p)[a + (size_t)sy * w + sx]) * 0.25f;
					}
			w = nw; h = nh;
		}
		return true;
	}

	unsigned int paint( const float c[3], float light, float alpha )
	{
		unsigned int v = (unsigned int)(std::min(1.0f, std::max(0.0f, alpha)) * 255.0f + 0.5f) << 24;
		for (int j = 0; j < 3; ++j)
			v |= (unsigned int)(std::min(1.0f, c[j] * light) * 255.0f + 0.5f) << (16 - 8 * j);
		return v;
	}

	/// towards: so far towards this place, seen from there it stays where it is
	void corner( std::vector<UARingsVertex> &out, const float *p, unsigned int colour, const float *towards = nullptr, float pull = 0.0f )
	{
		UARingsVertex v = { p[0], p[1], p[2], colour };
		if (towards)
		{
			const float d[3] = { towards[0] - p[0], towards[1] - p[1], towards[2] - p[2] };
			const float k = pull / std::max(pull, sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]));
			v.x += d[0] * k; v.y += d[1] * k; v.z += d[2] * k;
		}
		out.push_back(v);
	}

	bool inPicture( const UARingsLook &k, const float *at, float border )
	{
		float v[3];
		for (int j = 0; j < 3; ++j)
			v[j] = at[0] * k.view[j] + at[1] * k.view[4 + j] + at[2] * k.view[8 + j] + k.view[12 + j];
		const float w = v[2] * k.projection[11] + k.projection[15];
		const float sx = v[0] * k.projection[0] + v[2] * k.projection[8], sy = v[1] * k.projection[5] + v[2] * k.projection[9];
		return w > 5.0f && fabsf(sx) < w * border && fabsf(sy) < w * border;
	}

	/// a ribbon that faces the camera, dense in its middle and without an edge
	void ribbon( const UARingsLook &k, const float *a, const float *b, float wa, float wb, unsigned int ca, unsigned int cb )
	{
		const float along[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, to[3] = { k.eye[0] - a[0], k.eye[1] - a[1], k.eye[2] - a[2] };
		float side[3] = { along[1] * to[2] - along[2] * to[1], along[2] * to[0] - along[0] * to[2], along[0] * to[1] - along[1] * to[0] };
		const float l = sqrtf(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]);
		if (l < 0.0001f)
			return;
		for (float &s : side) s /= l;
		for (int half = -1; half <= 1; half += 2)
		{
			const float ea[3] = { a[0] + side[0] * wa * half, a[1] + side[1] * wa * half, a[2] + side[2] * wa * half };
			const float eb[3] = { b[0] + side[0] * wb * half, b[1] + side[1] * wb * half, b[2] + side[2] * wb * half };
			corner(s_soft, a, ca); corner(s_soft, ea, ca & 0xffffffu); corner(s_soft, b, cb);
			corner(s_soft, b, cb); corner(s_soft, ea, ca & 0xffffffu); corner(s_soft, eb, cb & 0xffffffu);
		}
	}

	void jets( const UARingsLook &k, const Blast &b, float age, float night )
	{
		static const float EARTH[3] = { 0.176f, 0.151f, 0.128f }, FOAM[3] = { 0.50f, 0.56f, 0.60f };
		const float glow = std::max(0.0f, 1.0f - age * 5.5f), HOT[3] = { EARTH[0] + 0.55f * glow, EARTH[1] + 0.24f * glow, EARTH[2] + 0.05f * glow };
		for (int i = 0; i < b.jets; ++i)
		{
			const Jet &j = b.jet[i];
			const float t = (age - j.delay) / b.life;
			if (t <= 0.0f || t >= 1.0f)
				continue;
			enum { PARTS = 6 };
			const float out = 1.0f - expf(-4.6f * t * JET_LIFE), seconds = t * b.life;
			Vertex before[2] = {};
			const int kind = (i * 7 + (int)(b.born * 13.0f)) & (KINDS - 1);
			for (int p = 0; p <= PARTS; ++p)
			{
				const float u = (float)p / PARTS;		// 0 = what left the ground last and slowest
				const float r = j.reach * u * out;
				const float at[3] = { b.at[0] + j.way[0] * r, b.at[1] + j.way[1] * r,
				                      std::max(b.at[2] + 0.3f, b.at[2] + j.way[2] * r - 0.5f * FALL * seconds * seconds * (0.30f + 0.40f * u)) };
				// it tears off the ground from below and thins out
				const float gone = std::min(1.0f, std::max(0.0f, (u + 0.40f - t * 1.15f) * 3.2f));
				const float alpha = std::min(1.0f, (1.0f - t) * 2.0f) * gone;
				const float wide = j.wide * (0.60f + 0.75f * t) * (0.55f + 0.45f * u);
				const DWORD colour = paint(b.water ? FOAM : b.size > 0.2f ? HOT : EARTH, (0.72f + 0.55f * u + 0.09f * (i % 5)) * (1.0f - 0.45f * night), b.water ? alpha * 0.55f : alpha);
				// across the way as the camera sees it
				const float to[3] = { k.eye[0] - at[0], k.eye[1] - at[1], k.eye[2] - at[2] };
				const float along[3] = { p ? at[0] - b.at[0] : j.way[0], p ? at[1] - b.at[1] : j.way[1], p ? at[2] - b.at[2] + 0.001f : j.way[2] };
				float side[3] = { along[1] * to[2] - along[2] * to[1], along[2] * to[0] - along[0] * to[2], along[0] * to[1] - along[1] * to[0] };
				const float l = std::max(0.0001f, sqrtf(side[0] * side[0] + side[1] * side[1] + side[2] * side[2]));
				Vertex now[2];
				for (int e = 0; e < 2; ++e)
				{
					const float w = (e ? wide : -wide) / l;
					now[e] = { at[0] + side[0] * w, at[1] + side[1] * w, at[2] + side[2] * w, colour, (kind + (e ? 0.98f : 0.02f)) / KINDS, 0.01f + 0.98f * u };
				}
				if (p)
				{
					std::vector<Vertex> &all = b.ball || b.size > 0.2f && (j.way[0] * k.view[2] + j.way[1] * k.view[6]) * (k.projection[11] < 0.0f ? -1.0f : 1.0f) > -0.12f ? s_behind : s_jets;
					all.push_back(before[0]); all.push_back(before[1]); all.push_back(now[0]);
					all.push_back(now[0]); all.push_back(before[1]); all.push_back(now[1]);
				}
				before[0] = now[0]; before[1] = now[1];
			}
		}
	}

	bool makeBillows()
	{
		if (s_billows)
			return true;
		const std::vector<unsigned int> *made = UASmoke_picture();
		if (!made)
			return false;
		int w = UABillows::KINDS * UABillows::CELL, h = UABillows::ROWS * UABillows::CELL;
		LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
		if (!dev || FAILED(dev->CreateTexture(w, h, 6, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &s_billows)) || !s_billows)
		{
			s_billows = nullptr;
			return false;
		}
		std::vector<unsigned int> points(*made);
		for (UINT level = 0; level < s_billows->GetLevelCount(); ++level)
		{
			D3DLOCKED_RECT r;
			if (FAILED(s_billows->LockRect(level, &r, nullptr, 0)))
				break;
			for (int y = 0; y < h; ++y)
				std::copy(points.begin() + (size_t)y * w, points.begin() + (size_t)(y + 1) * w, (unsigned int *)((char *)r.pBits + y * r.Pitch));
			s_billows->UnlockRect(level);
			UABillows::halve(points, &w, &h);
		}
		return true;
	}

	/// fire and smoke, the farthest first
	void clouds( const UARingsLook &k, float now, float dim, float night, const float sun[3] )
	{
		struct Shown { float far_; const Cloud *c; };
		static std::vector<Shown> s_shown;
		s_shown.clear();
		for (const Cloud &c : s_clouds)
		{
			const float age = now - c.born;
			if (age < 0.0f || age >= c.life || !inPicture(k, c.from, 1.7f))
				continue;
			const float d[3] = { c.from[0] - k.eye[0], c.from[1] - k.eye[1], c.from[2] - k.eye[2] };
			const float slowed = (1.0f - expf(-c.drag * age)) / c.drag;
			// the way of the piece counts too, or those in front change places with those behind
			const float l = std::max(1.0f, sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]));
			s_shown.push_back({ l + (c.speed[0] * d[0] + c.speed[1] * d[1] + c.speed[2] * d[2]) / l * slowed, &c });
		}
		std::sort(s_shown.begin(), s_shown.end(), []( const Shown &a, const Shown &b ) { return a.far_ != b.far_ ? a.far_ > b.far_ : a.c < b.c; });
		const float right[3] = { k.view[0], k.view[4], k.view[8] }, up[3] = { k.view[1], k.view[5], k.view[9] };
		for (const Shown &s : s_shown)
		{
			const Cloud &c = *s.c;
			const float age = now - c.born, slowed = (1.0f - expf(-c.drag * age)) / c.drag, t = age / c.life;
			float at[3];
			for (int j = 0; j < 3; ++j)
				at[j] = c.from[j] + c.speed[j] * slowed;
			const float drift = std::max(0.0f, age - 0.25f);		// then the wind has it
			at[2] += c.rises * age / (1.0f + 0.25f * age);
			// what is high goes faster: the cloud leans over and is drawn out
			const float wind = c.plain ? 1.0f : c.reach > 0.0f ? std::min(2.6f, std::max(0.45f, 0.9f + 0.9f * (at[2] - c.heart[2]) / c.reach)) : 1.35f;
			at[0] += 4.2f * drift * wind; at[1] += 2.1f * drift * wind;
			const float size = c.size * std::min(1.0f, 0.45f + age * 9.0f) + c.grows * age / (1.0f + 0.55f * age);
			const float cooled = c.hot > 0.0f ? std::min(3.0f, c.begins + (3.0f - c.begins) * age / c.hot) : 3.0f;
			const float fades = std::min(1.0f, (1.0f - t) * (c.plain ? 1.55f : 2.4f)), alpha = c.thick * fades * (c.plain ? fades : 1.0f) * std::min(1.0f, 0.4f + age * 14.0f);
			if (alpha < 0.01f)
				continue;
			// towards the camera by half its size, or the ground and the hull cut it in a straight line
			const float d[3] = { k.eye[0] - at[0], k.eye[1] - at[1], k.eye[2] - at[2] }, l = std::max(1.0f, sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]));
			const float pull = std::min(size * 0.75f, l * 0.3f) / l;
			for (int j = 0; j < 3; ++j)
				at[j] += d[j] * pull;
			const float wide = size * (1.0f - pull), a = c.roll + c.turns * slowed, ca = cosf(a) * wide, sa = sinf(a) * wide;
			// fire, then smoke that loosens and tears; it goes in shreds, not all of it paler and paler
			const float torn = std::max(0.0f, age - c.hot) / std::max(0.1f, c.life - c.hot), stage = cooled < 3.0f ? cooled : 3.0f + 2.999f * powf(torn, 1.15f);
			const int row = c.plain ? std::min(2, (int)cooled) : (int)stage;
			const float part = c.plain ? cooled - row : stage - row;
			// the side of the whole cloud that looks at the sun, and the one in its own shadow
			float lit = 1.0f;
			if (c.reach > 0.0f && !c.plain)
				lit += 0.42f * std::min(1.0f, std::max(-1.0f, ((at[0] - c.heart[0]) * sun[0] + (at[1] - c.heart[1]) * sun[1] + (at[2] - c.heart[2]) * std::max(0.5f, sun[2])) / c.reach));
			const float pale = std::min(1.0f, std::max(0.0f, (age - 1.1f) / 2.6f)), dark = c.young + (1.0f - c.young) * pale * pale * (3.0f - 2.0f * pale), grey = c.young < 1.0f ? 0.85f - 0.55f * pale : 0.0f;
			for (int two = 0; two < 2; ++two)
			{
				const float share = (two ? part : 1.0f - part) * alpha;
				if (share < 0.004f)
					continue;
				const int r = row + two;
				const int seen = r >= 3 && !c.plain ? r + 1 : r;		// (the old cold smoke lies between the fire and the new)
				const bool smoke = r >= 3;
				// smoke has the light of the day, fire its own
				float tone[3] = { 1.0f, 1.0f, 1.0f };
				if (smoke)
					for (int j = 0; j < 3; ++j)
						tone[j] = (c.tint[j] + (0.92f * c.tint[1] - c.tint[j]) * grey) * (c.plain ? 1.0f : 0.74f * dark) * dim * lit * (j == 2 ? 1.0f : 1.0f - 0.06f * night);
				const float full = seen > 3 ? 1.12f : 1.0f;		// (these fill less of their square)
				Vertex q[4];
				for (int e = 0; e < 4; ++e)
				{
					const float x = e == 1 || e == 2 ? 1.0f : -1.0f, y = e >= 2 ? 1.0f : -1.0f, u = (x * ca - y * sa) * full, v = (x * sa + y * ca) * full;
					q[e].x = at[0] + right[0] * u + up[0] * v; q[e].y = at[1] + right[1] * u + up[1] * v; q[e].z = at[2] + right[2] * u + up[2] * v;
					// brighter towards the sun within one heap too
					const float turned = seen > 3 ? 1.0f + 0.26f * ((right[0] * u + up[0] * v) * sun[0] + (right[1] * u + up[1] * v) * sun[1] + (right[2] * u + up[2] * v) * sun[2]) / std::max(0.1f, wide) : 1.0f;
					q[e].colour = (DWORD)(share * 255.0f + 0.5f) << 24;
					for (int j = 0; j < 3; ++j)
						q[e].colour |= (DWORD)(std::min(1.0f, tone[j] * turned * share) * 255.0f + 0.5f) << (16 - 8 * j);
					q[e].u = (c.kind + 0.5f + (c.other && seen < 4 ? -0.492f : 0.492f) * x) / UABillows::KINDS;
					q[e].v = (seen + 0.5f - 0.492f * y) / UABillows::ROWS;
				}
				s_burn.push_back(q[0]); s_burn.push_back(q[1]); s_burn.push_back(q[2]);
				s_burn.push_back(q[0]); s_burn.push_back(q[2]); s_burn.push_back(q[3]);
			}
		}
	}

	DWORD s_shader = 0;			// while soft edges are drawn
	float s_part[4], s_deep = 1.0f;

	/// ready: the colours are already multiplied by their thickness
	void drawTextured( const UARingsLook &k, const std::vector<Vertex> &all, IDirect3DTexture8 *texture, bool ready, bool clean = false )
	{
		LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
		D3DMATRIX world, view, projection;
		dev->GetTransform(D3DTS_WORLD, &world);
		dev->GetTransform(D3DTS_VIEW, &view);
		dev->GetTransform(D3DTS_PROJECTION, &projection);
		const float one[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
		dev->SetTransform(D3DTS_WORLD, (const D3DMATRIX *)one);
		dev->SetTransform(D3DTS_VIEW, (const D3DMATRIX *)k.view);
		dev->SetTransform(D3DTS_PROJECTION, (const D3DMATRIX *)k.projection);
		dev->SetPixelShader(0);
		dev->SetVertexShader(D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1);
		dev->SetTexture(0, texture);
		if (!s_shader)
			dev->SetTexture(1, nullptr);
		static const DWORD STAGE[][2] = {
			{ D3DTSS_COLOROP, D3DTOP_MODULATE }, { D3DTSS_COLORARG1, D3DTA_TEXTURE }, { D3DTSS_COLORARG2, D3DTA_DIFFUSE },
			{ D3DTSS_ALPHAOP, D3DTOP_MODULATE }, { D3DTSS_ALPHAARG1, D3DTA_TEXTURE }, { D3DTSS_ALPHAARG2, D3DTA_DIFFUSE },
			{ D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP }, { D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP },
			{ D3DTSS_MINFILTER, D3DTEXF_LINEAR }, { D3DTSS_MAGFILTER, D3DTEXF_LINEAR }, { D3DTSS_MIPFILTER, D3DTEXF_LINEAR },
			{ D3DTSS_TEXCOORDINDEX, 0 }, { D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE },
		};
		for (const DWORD *s : STAGE)
			dev->SetTextureStageState(0, (D3DTEXTURESTAGESTATETYPE)s[0], s[1]);
		dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
		dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
		static const DWORD STATES[][2] = {
			{ D3DRS_LIGHTING, FALSE }, { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_FOGENABLE, FALSE }, { D3DRS_SPECULARENABLE, FALSE },
			{ D3DRS_ZENABLE, TRUE }, { D3DRS_ZFUNC, D3DCMP_LESSEQUAL }, { D3DRS_ZWRITEENABLE, FALSE }, { D3DRS_STENCILENABLE, FALSE },
			{ D3DRS_ALPHATESTENABLE, FALSE }, { D3DRS_ALPHABLENDENABLE, TRUE }, { D3DRS_SRCBLEND, D3DBLEND_SRCALPHA }, { D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA },
			{ D3DRS_FILLMODE, D3DFILL_SOLID }, { D3DRS_COLORWRITEENABLE, 0x7 },
		};
		for (const DWORD *s : STATES)
			dev->SetRenderState((D3DRENDERSTATETYPE)s[0], s[1]);
		if (ready)
		{
			// how thick the smoke is stays in the alpha of the picture: the shadows on the ground behind it are not laid over it (shaders.py, lit)
			dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
			dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
		}
		if (clean)
		{
			dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0x8);
			dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
			dev->SetRenderState(D3DRS_ZENABLE, FALSE);
			dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
			dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
			dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
			dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
		}
		if (s_shader)
		{
			// no depth buffer here: the shader reads it and lets fire and smoke fade towards what they meet
			struct Corner { float x, y, z; DWORD colour; float u, v, across, down, away, sharp; };
			static std::vector<Corner> s_corners;
			s_corners.resize(all.size());
			const float *w = k.view, *p = k.projection, side = p[11] < 0.0f ? -1.0f : 1.0f;
			for (size_t i = 0; i < all.size(); ++i)
			{
				const Vertex &a = all[i];
				const float x = a.x * w[0] + a.y * w[4] + a.z * w[8] + w[12], y = a.x * w[1] + a.y * w[5] + a.z * w[9] + w[13], z = a.x * w[2] + a.y * w[6] + a.z * w[10] + w[14];
				const float away = z * side, right = x * p[0] + z * p[8], up = y * p[5] + z * p[9];
				float deep = s_deep;
				if (ready)
				{
					// a square: by its size. It was pulled towards the eye by three quarters of that, so on open ground it stays full
					const Vertex &from = all[i - i % 6], &to = all[i - i % 6 + 2];
					const float d[3] = { to.x - from.x, to.y - from.y, to.z - from.z };
					deep = std::min(6.0f, std::max(0.8f, 0.09f * sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2])));
				}
				s_corners[i] = { a.x, a.y, a.z, a.colour, a.u, a.v, s_part[0] * away + (right + away) * 0.5f * s_part[2], s_part[1] * away + (away - up) * 0.5f * s_part[3], away, 1.0f / deep };
			}
			const float c1[4] = { ready ? 1.0f : 0.0f, texture ? 0.0f : 1.0f, 0.0f, 0.0f };
			dev->SetPixelShaderConstant(1, c1, 1);
			dev->SetPixelShader(s_shader);
			dev->SetVertexShader(D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX3);
			dev->SetRenderState(D3DRS_ZENABLE, FALSE);
			for (size_t i = 0; i < all.size(); i += 30000)
				dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, (UINT)(std::min<size_t>(30000, all.size() - i) / 3), &s_corners[i], sizeof(Corner));
			dev->SetPixelShader(0);
		}
		else
			dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, (UINT)(all.size() / 3), &all[0], sizeof(Vertex));
		dev->SetRenderState(D3DRS_ZENABLE, TRUE);
		dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
		dev->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
		dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
		dev->SetTexture(0, nullptr);
		dev->SetTransform(D3DTS_WORLD, &world);
		dev->SetTransform(D3DTS_VIEW, &view);
		dev->SetTransform(D3DTS_PROJECTION, &projection);
	}
}

bool UAEarth_covers( const float at[3], float now )
{
	for (const Went &w : s_went)
		if (now >= w.born - 0.1f && now < w.born + 3.0f && fabsf(at[0] - w.at[0]) + fabsf(at[1] - w.at[1]) < 26.0f + 26.0f * w.size && fabsf(at[2] - w.at[2]) < 45.0f + 25.0f * w.size)
			return true;
	return false;
}

void UAEarth_glow( const float at[3], float reach, float power, float life, float seconds )
{
	const Light light = { { at[0], at[1], at[2] }, seconds, std::min(1.2f, life), reach, power };
	keep(s_lights, s_nextLight, 40, light);
}

bool UAEarth_waves( float now )
{
	for (size_t i = 0; i < s_went.size();)
		if (now < s_went[i].born - 1.0f || now > s_went[i].born + 3.0f)
			s_went.erase(s_went.begin() + i);
		else
			++i;
	s_time = now;
	return !s_went.empty();
}

void UAEarth_push( float x, float y, float *dx, float *dy )
{
	*dx = *dy = 0.0f;
	for (const Went &w : s_went)
	{
		const float age = s_time - w.born, reach = 62.0f * sqrtf(w.size), way[2] = { x - w.at[0], y - w.at[1] };
		if (age < 0.0f || age > 1.6f || fabsf(way[0]) > reach || fabsf(way[1]) > reach)
			continue;
		const float r = sqrtf(way[0] * way[0] + way[1] * way[1]) + 0.01f, since = age - r / 210.0f;		// the wave has to get here
		if (r > reach || since < 0.0f)
			continue;
		// flat at once, then it springs back beyond its place and trembles out
		const float push = 5.5f * std::min(1.0f, since * 22.0f) * expf(-3.6f * since) * cosf(8.0f * since) * (1.0f - r / reach);
		*dx += way[0] / r * push; *dy += way[1] / r * push;
	}
}

void UAEarth_add( int kind, float x, float y, float z, float size, bool earth, float seconds, UAEarthGround ground, float fire )
{
	const float whole = std::min(3.6f, std::max(0.35f, size));
	for (const Went &w : s_went)		// several effects of one hit
		if (fabsf(w.at[0] - x) + fabsf(w.at[1] - y) < 7.0f && fabsf(seconds - w.born) < 0.12f && (w.kind == kind || kind < UABLAST_MACHINE))
			return;
	const Went went = { { x, y, z }, seconds, whole, kind };
	if (s_went.size() >= 60)
		s_went.erase(s_went.begin());
	s_went.push_back(went);

	struct Way
	{
		float size, light;
		int fires; float hot, spread, up;					// pieces of fire, seconds until they are smoke, how fast they go aside and up
		int smokes; float dark, stays, rises;				// smoke: how dark its colour, seconds, units a second
		int jets; float tall, tip;							// jets of earth: the steepest of them, how far
		int streams, clods; float sparks, dust;
	};
	static const Way WAYS[] = {
		{ 0.62f, 0.75f,  8, 0.14f,  95.0f, 40.0f,  6, 0.62f, 1.7f, 2.5f, 13, 1.15f, 1.00f,  3, 10, 1.5f, 0.7f },		// grenade: a blink, thin jets all round
		{ 1.00f, 0.80f,  8, 0.18f,  50.0f, 85.0f, 16, 0.46f, 3.2f, 4.0f, 16, 1.50f, 1.45f,  5, 30, 0.7f, 1.3f },		// mine: a steep column of earth
		{ 1.00f, 1.00f, 18, 0.36f, 100.0f, 70.0f, 13, 0.42f, 3.4f, 4.5f, 16, 1.36f, 1.20f,  6, 24, 1.0f, 1.1f },		// shell: a wide cone
		{ 0.90f, 1.10f, 22, 0.46f, 112.0f, 72.0f, 11, 0.38f, 3.2f, 5.5f, 10, 1.10f, 1.00f,  7, 14, 1.8f, 0.9f },		// rocket: fire first
		{ 1.15f, 1.15f, 28, 0.70f,  85.0f, 95.0f, 15, 0.20f, 5.0f, 9.0f,  8, 1.00f, 0.95f,  9, 10, 2.0f, 0.9f },		// machine: a ball that rolls up into black smoke
		{ 1.75f, 1.60f, 44, 1.00f, 150.0f, 125.0f, 14, 0.34f, 5.5f, 7.0f, 16, 1.45f, 1.45f, 11, 34, 1.8f, 1.5f },		// bomb
		{ 1.00f, 1.20f, 20, 0.36f,  95.0f, 85.0f, 17, 0.42f, 4.2f, 5.5f, 18, 1.50f, 1.85f,  7, 32, 1.3f, 1.3f },		// rocket of a launcher: a tall column of earth
	};
	Way way = WAYS[std::min((int)UABLAST_SALVO, std::max(0, kind))];
	way.fires = std::max(6, (int)(way.fires * fire)); way.hot *= std::min(1.0f, 0.72f + 0.28f * fire); way.light *= 0.5f + 0.5f * fire;
	size = whole * way.size;
	const float wide = sqrtf(size), turn = between(0.0f, 6.2832f);
	const Light light = { { x, y, z + 13.0f * wide }, seconds, 0.13f + 0.24f * way.hot, 44.0f + 48.0f * wide, std::min(1.0f, (0.45f + 0.30f * size) * way.light) };
	keep(s_lights, s_nextLight, 40, light);
	const Glare glare = { { x, y, z + 5.0f * wide }, seconds, (7.0f + 9.0f * way.light) * wide, 0.75f * way.hot };
	s_glares.push_back(glare);

	// a shell and a bomb burn dark; it pales as it spreads. What a bomb and a machine burn is one ball, not a ring of rags
	const float young = kind == UABLAST_BOMB ? 0.54f : kind == UABLAST_SHELL || kind == UABLAST_SALVO ? 0.62f : kind == UABLAST_ROCKET ? 0.70f : 1.0f;
	const bool ball = kind == UABLAST_BOMB || kind == UABLAST_MACHINE;
	const auto cloud = [&]( const float at[3], const float speed[3], float born, float life, float hot, float begins, float big, float grows, float drag, float rises, float thick, const float tint[3] )
	{
		const Cloud c = { { at[0], at[1], at[2] }, { speed[0], speed[1], speed[2] }, born, life, hot, begins, big, grows, drag, rises, thick, { tint[0], tint[1], tint[2] },
			between(-0.5f, 0.5f), between(-0.9f, 0.9f), (int)(chance() * 3.99f), chance() < 0.5f, { x, y, z + 11.0f * wide }, 20.0f * wide, false, young };
		keep(s_clouds, s_nextCloud, CLOUDS, c);
	};
	// earth makes brown smoke, burning fuel black
	const float brown = kind == UABLAST_MACHINE || !earth ? 0.0f : 1.0f;
	const auto tone = [&]( float dark, float *t ) { t[0] = dark * (1.0f + 0.06f * brown); t[1] = dark * (1.0f - 0.03f * brown); t[2] = dark * (1.0f - 0.12f * brown); };

	// fire: in rags of different size and speed, each cools in its own time and stays as smoke
	const int fires = std::max(3, (int)(way.fires * std::min(1.35f, 0.65f + 0.35f * size)));
	for (int i = 0; i < fires; ++i)
	{
		const float a = turn + 2.3999f * i, part = (float)i / fires, out = sqrtf(part) * (ball ? between(0.72f, 0.98f) : between(0.75f, 1.2f)), lift = between(0.35f, 1.0f) * (1.15f - 0.75f * part);
		const float at[3] = { x + cosf(a) * out * 3.0f * wide, y + sinf(a) * out * 3.0f * wide, z + (2.0f + 4.0f * lift) * wide };
		const float speed[3] = { cosf(a) * out * way.spread * wide, sinf(a) * out * way.spread * wide, lift * way.up * wide };
		float tint[3];
		tone(way.dark * between(0.8f, 1.35f), tint);
		const float hot = way.hot * (ball ? between(0.85f, 1.10f) * (1.10f - 0.62f * part) : between(0.45f, 1.25f));		// the ball goes out from its edge inwards
		cloud(at, speed, seconds + between(0.0f, 0.045f), hot + between(0.4f, 0.75f) * way.stays * (0.75f - 0.45f * part), hot, between(0.0f, 0.7f), between(3.4f, 10.5f) * wide * (1.25f - 0.75f * part), between(4.5f, 9.5f) * wide,
			between(4.0f, 6.0f), way.rises * between(0.4f, 1.0f), 1.0f, tint);
	}
	// smoke: heaped in the middle, it rises and leans with the wind
	for (int i = 0, n = std::max(2, (int)(way.smokes * std::min(1.4f, 0.6f + 0.4f * size))); i < n; ++i)
	{
		const float a = between(0.0f, 6.2832f), part = (float)i / n, out = between(0.0f, 1.0f) * (1.0f - 0.4f * part);
		const float at[3] = { x + cosf(a) * out * 6.0f * wide, y + sinf(a) * out * 6.0f * wide, z + (2.0f + 7.0f * part) * wide };
		const float speed[3] = { cosf(a) * out * 30.0f * wide, sinf(a) * out * 30.0f * wide, (10.0f + 62.0f * part) * wide * (way.tall > 1.4f ? 1.35f : 1.0f) };
		float tint[3];
		tone(way.dark * between(0.75f, 1.5f), tint);
		cloud(at, speed, seconds + 0.06f + 0.10f * part, way.stays * between(0.6f, 1.15f), way.hot * (ball ? between(0.75f, 1.0f) : 0.7f), ball ? between(0.2f, 0.7f) : 1.7f, between(3.4f, 7.0f) * wide, between(4.0f, 8.0f) * wide,
			between(2.4f, 3.6f), way.rises * between(0.6f, 1.2f), between(0.85f, 1.0f), tint);
	}
	// pieces that fly off and draw a tail of smoke
	for (int i = 0, n = (int)(way.streams * std::min(1.3f, 0.5f + 0.5f * size)); i < n; ++i)
	{
		const float a = turn + 6.2832f * (i + between(-0.3f, 0.3f)) / n, tall = between(0.45f, 1.25f), v = between(58.0f, 98.0f) * wide;
		const float go[3] = { cosf(a) * cosf(tall) * v, sinf(a) * cosf(tall) * v, sinf(tall) * v };
		enum { TAIL = 11 };
		for (int p = 0; p < TAIL; ++p)
		{
			const float t = 0.03f + 0.060f * p, slowed = (1.0f - expf(-1.6f * t)) / 1.6f, thin = 1.0f - 0.6f * p / TAIL;
			const float at[3] = { x + go[0] * slowed, y + go[1] * slowed, z + 3.0f + go[2] * slowed - 0.5f * FALL * t * t };
			if (ground && at[2] < ground(at[0], at[1]))
				break;
			const float speed[3] = { go[0] * 0.05f, go[1] * 0.05f, go[2] * 0.03f };
			float tint[3];
			tone(way.dark * between(1.0f, 1.6f), tint);
			cloud(at, speed, seconds + t, between(0.7f, 1.3f) * (0.6f + 0.4f * thin), 0.16f, 0.5f + 1.6f * p / TAIL, between(1.5f, 2.3f) * thin * wide, between(1.6f, 2.8f) * wide, 3.0f, 1.0f, 0.85f * thin, tint);
		}
	}

	for (int i = 0, n = (int)((12 + 9 * size) * way.sparks); i < n; ++i)
	{
		const float a = between(0.0f, 6.2832f), up = between(0.25f, 1.0f), v = between(55.0f, 150.0f) * wide;
		const Spark s = { { x, y, z + 2.0f }, { cosf(a) * v * (1.05f - up * 0.6f), sinf(a) * v * (1.05f - up * 0.6f), v * up * 0.8f }, seconds, between(0.22f, 0.65f) };
		keep(s_sparks, s_nextSpark, SPARKS, s);
	}
	if (kind == UABLAST_MACHINE && size > 0.7f)		// what it carried goes off a moment later
	{
		const float a = between(0.0f, 6.2832f);
		UAEarth_add(UABLAST_ROCKET, x + cosf(a) * 6.0f * wide, y + sinf(a) * 6.0f * wide, z + 3.0f, whole * between(0.40f, 0.62f), false, seconds + between(0.9f, 1.5f), ground);
	}
	if (!earth)
		return;
	s_ground = ground;

	Blast b;
	b.at[0] = x; b.at[1] = y; b.at[2] = z; b.size = size; b.born = seconds; b.ball = ball;
	b.jets = std::min((int)JETS, std::max(5, (int)(way.jets * std::min(1.2f, 0.7f + 0.3f * size))));
	for (int i = 0; i < b.jets; ++i)
	{
		// all round, some steep and high, some flat and wide
		const float a = turn + 6.2832f * (i + between(-0.35f, 0.35f)) / b.jets, tall = i % 3 == 0 || way.tall > 1.4f && i % 3 == 1 ? between(way.tall - 0.22f, way.tall + 0.05f) : between(0.45f, way.tall - 0.2f);
		Jet &j = b.jet[i];
		j.way[0] = cosf(a) * cosf(tall); j.way[1] = sinf(a) * cosf(tall); j.way[2] = sinf(tall);
		j.reach = between(26.0f, 52.0f) * wide * (0.75f + 0.45f * j.way[2]) * way.tip;
		j.wide = between(4.6f, 8.6f) * wide * (kind == UABLAST_GRENADE ? 0.6f : 1.0f);
		j.delay = between(0.0f, 0.07f);
	}
	b.life = kind == UABLAST_GRENADE ? 0.75f : kind == UABLAST_MINE || kind == UABLAST_BOMB || kind == UABLAST_SALVO ? 1.35f : JET_LIFE; b.water = false;
	keep(s_blasts, s_nextBlast, BLASTS, b);

	for (int i = 0, n = (int)(way.clods * (0.6f + 0.4f * size)); i < n; ++i)
	{
		// a few heavy lumps that come down near by, many small crumbs that fly farther
		const float heavy = chance() < 0.15f ? 1.0f : 0.0f, a = between(0.0f, 6.2832f), v = between(14.0f, 44.0f) * wide * (1.0f - 0.35f * heavy);
		Clod c;
		c.from[0] = x + cosf(a) * 2.0f; c.from[1] = y + sinf(a) * 2.0f; c.from[2] = z + 1.0f;
		c.speed[0] = cosf(a) * v * 0.62f; c.speed[1] = sinf(a) * v * 0.62f; c.speed[2] = between(30.0f, 66.0f) * wide * (way.tall > 1.4f ? 1.15f : 1.0f);
		c.born = seconds + between(0.0f, 0.05f);
		c.lands = 2.0f * c.speed[2] / FALL;
		for (int again = 0; again < 3; ++again)		// where the ground is higher or lower than here
		{
			const float d = ground(c.from[0] + c.speed[0] * c.lands, c.from[1] + c.speed[1] * c.lands) - c.from[2];
			c.lands = (c.speed[2] + sqrtf(std::max(0.0f, c.speed[2] * c.speed[2] - 2.0f * FALL * d))) / FALL;
		}
		c.rest = ground(c.from[0] + c.speed[0] * c.lands, c.from[1] + c.speed[1] * c.lands);
		c.big = (heavy > 0.0f ? between(0.60f, 1.05f) : between(0.20f, 0.50f)) * wide;
		c.turn = between(-14.0f, 14.0f) * (1.0f - 0.5f * heavy);
		c.axis = between(0.0f, 6.2832f);
		c.shade = between(0.75f, 1.25f);
		c.kind = 0;
		keep(s_clods, s_nextClod, CLODS, c);
	}

	// dark earth thrown over the grass, in pointed pieces away from the middle
	Splash s;
	s.middle[0] = x; s.middle[1] = y; s.middle[2] = z;
	s.born = seconds;
	s.pit = (kind == UABLAST_GRENADE ? 2.6f : kind == UABLAST_MACHINE ? 0.0f : kind == UABLAST_ROCKET ? 4.0f : 5.2f) * wide;
	UABump_hole(x, y, s.pit, SPLASH_STAYS + SPLASH_GOES);
	for (int i = 0; i < WEDGES; ++i)
	{
		const float a = turn + 6.2832f * (i + between(-0.4f, 0.4f)) / WEDGES, broad = between(0.05f, 0.15f);
		const float begins = between(1.0f, 3.5f) * wide, middle = between(5.5f, 9.0f) * wide, ends = middle + between(3.0f, 11.0f) * wide;
		auto &w = s.wedge[i];
		const auto put = [&]( float *p, float angle, float r )
		{
			p[0] = x + cosf(angle) * r; p[1] = y + sinf(angle) * r;
			p[2] = ground(p[0], p[1]) + 0.35f;
		};
		put(w.in, a, begins); put(w.left, a - broad, middle); put(w.right, a + broad, middle); put(w.tip, a, ends);
		w.strong = between(0.45f, 0.85f);
	}
	if (s_splashes.size() >= SPLASHES)
		s_splashes.erase(s_splashes.begin());
	s_splashes.push_back(s);

	// dust: a skirt that rolls outwards over the ground and is carried off
	for (int i = 0, n = (int)((7 + 4 * size) * way.dust); i < n; ++i)
	{
		const float a = turn + 6.2832f * (i + between(-0.3f, 0.3f)) / n, v = between(9.0f, 20.0f) * wide;
		const float at[3] = { x + cosf(a) * 4.0f * wide, y + sinf(a) * 4.0f * wide, z + 1.6f };
		const float drift[3] = { cosf(a) * v, sinf(a) * v, between(0.3f, 1.4f) }, colour[3] = { 0.71f, 0.665f, 0.61f };
		UAPuff_add(at, drift, colour, between(2.4f, 5.2f), between(4.0f, 7.0f) * wide, between(5.0f, 8.5f) * wide, between(0.36f, 0.58f), 0.05f);
	}
}

int UAEarth_lights( UAEarthLight *out, int most, float now )
{
	int n = 0;
	for (const Light &l : s_lights)
	{
		const float age = now - l.born;
		if (age < 0.0f || age >= l.life || !UAShot_seen(l.at))
			continue;
		// up at once, down in a curve, a little restless
		const float t = age / l.life, power = l.power * std::min(1.0f, 0.55f + age * 18.0f) * (1.0f - t) * (1.0f - 0.45f * t);
		int place = n < most ? n++ : -1;
		if (place < 0)
			for (int i = 0; i < most; ++i)
				if (out[i].power < power && (place < 0 || out[i].power < out[place].power))
					place = i;
		if (place < 0)
			continue;
		out[place] = { { l.at[0], l.at[1], l.at[2] }, l.reach, power, t };
	}
	return n;
}

void UAShot_places( UAShotPlace place ) { s_place = place; }

bool UAShot_seen( const float at[3] ) { return s_last.height > 0 && inPicture(s_last, at, 1.1f); }

void UAShot_fly( const float from[3], const float to[3], const float colour[3], bool shown, float seconds, float flight )
{
	const float way[3] = { to[0] - from[0], to[1] - from[1], to[2] - from[2] }, whole = std::max(0.01f, sqrtf(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]));
	if (shown)
	{
		const Tracer t = { { from[0], from[1], from[2] }, { way[0], way[1], way[2] }, between(24.0f, 38.0f), seconds, flight, { colour[0], colour[1], colour[2] } };
		keep(s_tracers, s_nextTracer, TRACERS, t);
	}
	const Flash f = { { from[0], from[1], from[2] }, { way[0] / whole, way[1] / whole, way[2] / whole }, seconds, between(3.2f, 5.6f), between(0.0f, 6.2832f), 0.055f };
	keep(s_flashes, s_nextFlash, FLASHES, f);
	if (chance() < 0.6f)
	{
		const Light light = { { from[0] + f.way[0] * 4.0f, from[1] + f.way[1] * 4.0f, from[2] + 1.0f }, seconds, 0.055f, 34.0f, 0.55f };
		keep(s_lights, s_nextLight, 40, light);
	}
	if (chance() < 0.40f)
	{
		const float drift[3] = { f.way[0] * 9.0f, f.way[1] * 9.0f, 1.5f }, grey[3] = { 0.74f, 0.73f, 0.71f };
		UAPuff_add(from, drift, grey, between(0.5f, 1.0f), 0.8f, between(1.8f, 3.0f), 0.26f, 0.03f);
	}
}

bool UAShot_gunHere( const float at[3], float seconds )
{
	for (const Went &g : s_guns)
	{
		const float d[3] = { at[0] - g.at[0], at[1] - g.at[1], at[2] - g.at[2] };
		if (seconds >= g.born && seconds - g.born < 1.5f && d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < 55.0f * 55.0f)
			return true;
	}
	return false;
}

void UAShot_gun( const float from[3], const float along[3], float ground, float seconds )
{
	const Light light = { { from[0] + along[0] * 5.0f, from[1] + along[1] * 5.0f, from[2] + 3.0f }, seconds, 0.11f, 85.0f, 0.62f };
	keep(s_lights, s_nextLight, 40, light);
	while (!s_guns.empty() && (seconds - s_guns.front().born > 1.5f || seconds < s_guns.front().born))
		s_guns.erase(s_guns.begin());
	s_guns.push_back({ { from[0], from[1], from[2] }, seconds, 1.0f, 0 });
	// a short flame at the muzzle itself, one to each side out of the brake, all of it smoke after a blink
	const Flash tongue = { { from[0], from[1], from[2] }, { along[0], along[1], along[2] }, seconds, between(11.0f, 14.0f), between(0.0f, 6.2832f), 0.075f };
	keep(s_flashes, s_nextFlash, FLASHES, tongue);
	const float across = std::max(0.05f, sqrtf(along[0] * along[0] + along[1] * along[1])), side[2] = { -along[1] / across, along[0] / across };
	for (int i = 0; i < 12; ++i)
	{
		const float aside = i < 6 ? between(-0.10f, 0.10f) : (i & 1 ? 1.0f : -1.0f) * between(0.7f, 1.0f), ahead = i < 6 ? 1.0f : 0.25f, v = i < 6 ? between(25.0f, 105.0f) : between(25.0f, 62.0f), grey = between(0.46f, 0.66f);
		const Cloud c = { { from[0], from[1], from[2] }, { (along[0] * ahead + side[0] * aside) * v, (along[1] * ahead + side[1] * aside) * v, along[2] * ahead * v + between(-2.0f, 6.0f) }, seconds + between(0.0f, 0.02f),
			between(0.55f, 1.25f), between(0.07f, 0.15f), 0.2f, between(1.4f, 2.5f), between(5.0f, 8.0f), between(8.0f, 11.0f), between(1.0f, 3.0f), between(0.50f, 0.75f),
			{ grey, grey * 0.97f, grey * 0.92f }, between(-0.5f, 0.5f), between(-0.8f, 0.8f), (int)(chance() * 3.99f), chance() < 0.5f, { from[0], from[1], from[2] }, 0.0f, false, 1.0f };
		keep(s_clouds, s_nextCloud, CLOUDS, c);
	}
	// the smoke shoots ahead in a ball and stops at once
	for (int i = 0; i < 6; ++i)
	{
		const float v = between(12.0f, 92.0f), grey = between(0.50f, 0.72f);
		const float drift[3] = { along[0] * v + between(-5.0f, 5.0f), along[1] * v + between(-5.0f, 5.0f), along[2] * v + between(-1.0f, 5.0f) }, colour[3] = { grey, grey * 0.97f, grey * 0.92f };
		UAPuff_add(from, drift, colour, between(0.6f, 1.7f), between(1.2f, 2.4f), between(3.2f, 5.6f), between(0.30f, 0.55f), 0.03f);
	}
	// and its blast sweeps the dust off the ground below the barrel
	if (from[2] - ground < 22.0f)
		for (int i = 0; i < 7; ++i)
		{
			const float a = 6.2832f * i / 7.0f + between(-0.3f, 0.3f), v = between(9.0f, 17.0f), at[3] = { from[0] + cosf(a) * 3.0f, from[1] + sinf(a) * 3.0f, ground + 1.2f };
			const float drift[3] = { cosf(a) * v + along[0] * 9.0f, sinf(a) * v + along[1] * 9.0f, between(0.3f, 1.4f) }, colour[3] = { 0.78f, 0.72f, 0.63f };
			UAPuff_add(at, drift, colour, between(0.9f, 1.8f), between(2.4f, 3.8f), between(4.5f, 7.0f), between(0.28f, 0.44f), 0.02f);
		}
}

const std::vector<unsigned int> *UASmoke_picture()
{
	static std::vector<unsigned int> s_picture;
	static bool s_done = false;
	static std::future<void> s_work;
	if (s_done)
		return &s_picture;
	if (!s_work.valid())
		s_work = std::async(std::launch::async, []()
		{
			UABillows::paint(s_picture);
			s_picture.resize((size_t)UABillows::KINDS * UABillows::CELL * UABillows::ROWS * UABillows::CELL, 0u);
			for (int kind = 0; kind < UABillows::KINDS; ++kind)
				UASmokes::paint(s_picture.data(), UABillows::AGES * UABillows::CELL, kind);
		});
	if (s_work.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
		return nullptr;
	s_done = true;
	return &s_picture;
}

void UAEarth_smokes( const float at[3], float size, float strength, float seconds )
{
	const float grey = between(0.10f, 0.19f), wide = std::min(1.6f, std::max(0.6f, size));
	const Cloud c = { { at[0] + between(-2.5f, 2.5f) * wide, at[1] + between(-2.5f, 2.5f) * wide, at[2] + 6.0f * wide }, { between(-1.5f, 1.5f), between(-1.5f, 1.5f), between(7.0f, 11.0f) },
		seconds + between(0.0f, 0.2f), between(4.0f, 6.2f), 0.0f, 3.0f, between(2.6f, 4.0f) * wide, between(2.6f, 3.8f) * wide, 0.35f, between(5.0f, 7.0f), strength * between(0.70f, 0.95f),
		{ grey, grey * 0.95f, grey * 0.90f }, between(-0.6f, 0.6f), between(-0.3f, 0.3f), (int)(chance() * 3.99f), chance() < 0.5f, { at[0], at[1], at[2] }, 0.0f, false, 1.0f };
	if (UAShot_seen(at))
		keep(s_clouds, s_nextCloud, CLOUDS, c);
}

void UAShot_launch( const float from[3], const float along[3], float ground, float seconds )
{
	const Light light = { { from[0] - along[0] * 3.0f, from[1] - along[1] * 3.0f, from[2] + 2.0f }, seconds, 0.10f, 44.0f, 0.55f };
	keep(s_lights, s_nextLight, 40, light);
	const Glare glare = { { from[0], from[1], from[2] }, seconds, 6.0f, 0.0f };
	s_glares.push_back(glare);
	const auto puff = [&]( const float at[3], const float speed[3], float life, float hot, float size, float grows, float drag, float thick, float grey, float warm )
	{
		const Cloud c = { { at[0], at[1], at[2] }, { speed[0], speed[1], speed[2] }, seconds + between(0.0f, 0.07f), life, hot, hot > 0.0f ? 0.6f : 3.0f, size, grows, drag, 1.6f, thick,
			{ grey, grey * (1.0f - 0.06f * warm), grey * (1.0f - 0.18f * warm) }, between(-0.5f, 0.5f), between(-0.8f, 0.8f), (int)(chance() * 3.99f), chance() < 0.5f, { at[0], at[1], at[2] }, 0.0f, true, 1.0f };
		keep(s_clouds, s_nextCloud, CLOUDS, c);
	};
	for (int i = 0; i < 11; ++i)		// out of the tail
	{
		const float v = between(15.0f, 95.0f);
		const float speed[3] = { -along[0] * v + between(-8.0f, 8.0f), -along[1] * v + between(-8.0f, 8.0f), std::max(-along[2] * v, -(from[2] - ground)) + between(0.0f, 7.0f) };
		puff(from, speed, between(1.2f, 2.8f), i < 5 ? between(0.10f, 0.20f) : 0.0f, between(1.6f, 3.0f), between(3.5f, 6.5f), between(3.0f, 5.0f), between(0.45f, 0.75f), between(0.85f, 1.05f), 0.3f);
	}
	for (int i = 0; i < 9 && from[2] - ground < 25.0f; ++i)		// off the ground
	{
		const float a = 6.2832f * i / 9.0f + between(-0.3f, 0.3f), v = between(16.0f, 34.0f);
		const float at[3] = { from[0] - along[0] * 5.0f + cosf(a) * 2.0f, from[1] - along[1] * 5.0f + sinf(a) * 2.0f, ground + 1.0f };
		const float speed[3] = { cosf(a) * v - along[0] * 14.0f, sinf(a) * v - along[1] * 14.0f, between(0.5f, 2.5f) };
		puff(at, speed, between(1.4f, 3.0f), 0.0f, between(1.8f, 3.0f), between(3.5f, 6.0f), 2.8f, between(0.35f, 0.60f), 0.92f, 1.0f);
	}
}

void UAShot_hit( int kind, const float at[3], const float n[3], float seconds, unsigned int on, const float local[3], const float localNormal[3] )
{
	const bool marked = (kind & UAHIT_NO_MARK) == 0;
	kind &= ~UAHIT_NO_MARK;
	if (kind == UAHIT_ARMOUR)
		for (int i = 0, many = 3 + (int)(4 * chance()); i < many; ++i)
		{
			const float v = between(35.0f, 110.0f);
			const Spark s = { { at[0], at[1], at[2] }, { (n[0] + between(-0.9f, 0.9f)) * v, (n[1] + between(-0.9f, 0.9f)) * v, (n[2] + between(-0.2f, 1.0f)) * v }, seconds, between(0.12f, 0.38f) };
			keep(s_sparks, s_nextSpark, SPARKS, s);
		}
	const bool wood = kind == UAHIT_WOOD, straw = kind == UAHIT_STRAW;
	if (kind == UAHIT_WALL || wood || straw)
		for (int i = 0, many = straw ? 6 : 5; i < many; ++i)
		{
			const float v = straw ? between(5.0f, 16.0f) : between(8.0f, 26.0f);
			Clod c;
			for (int j = 0; j < 3; ++j)
			{
				c.from[j] = at[j];
				c.speed[j] = (n[j] + between(-0.6f, 0.6f)) * v;
			}
			c.speed[2] += 7.0f;
			const float down = std::max(0.0f, at[2] - (local ? local[2] : at[2]));		// a wall gives the height of the ground there
			c.born = seconds;
			c.lands = (c.speed[2] + sqrtf(c.speed[2] * c.speed[2] + 2.0f * FALL * down)) / FALL;
			c.lands = std::max(0.05f, c.lands);
			c.rest = at[2] - down;
			c.big = between(0.20f, 0.42f); c.turn = between(-14.0f, 14.0f); c.axis = between(0.0f, 6.2832f); c.shade = between(0.7f, 1.2f); c.kind = wood ? 2 : straw ? 3 : 1;
			if (wood || straw)
			{
				c.big = straw ? between(0.35f, 0.65f) : between(0.30f, 0.75f);
				c.thin = straw ? 0.10f : 0.22f;
			}
			keep(s_clods, s_nextClod, CLODS, c);
		}
	if (kind == UAHIT_EARTH || kind == UAHIT_WATER)
	{
		Blast b;
		b.at[0] = at[0]; b.at[1] = at[1]; b.at[2] = at[2]; b.size = 0.15f; b.born = seconds;
		b.life = between(0.38f, 0.60f);
		b.water = kind == UAHIT_WATER;
		b.jets = 2;
		for (int i = 0; i < b.jets; ++i)
		{
			const float a = between(0.0f, 6.2832f), tall = between(1.15f, 1.52f);
			Jet &j = b.jet[i];
			j.way[0] = cosf(a) * cosf(tall); j.way[1] = sinf(a) * cosf(tall); j.way[2] = sinf(tall);
			j.reach = between(6.0f, 12.0f);
			j.wide = between(0.9f, 1.6f);
			j.delay = 0.0f;
		}
		keep(s_blasts, s_nextBlast, BLASTS, b);
	}
	if (kind != UAHIT_WATER && kind != UAHIT_ARMOUR && (kind == UAHIT_WALL || wood || straw || chance() < 0.75f))
	{
		const float drift[3] = { n[0] * 7.0f, n[1] * 7.0f, n[2] * 5.0f + 1.0f };
		static const float DUST[3] = { 0.73f, 0.67f, 0.58f }, PLASTER[3] = { 0.98f, 0.95f, 0.90f }, WOOD[3] = { 0.62f, 0.54f, 0.44f }, CHAFF[3] = { 0.98f, 0.87f, 0.60f };
		const bool solid = kind == UAHIT_WALL || wood || straw;
		UAPuff_add(at, drift, wood ? WOOD : straw ? CHAFF : kind == UAHIT_WALL ? PLASTER : DUST, solid ? between(0.8f, 1.5f) : between(0.6f, 1.3f), solid ? 2.6f : 1.1f, solid ? between(6.0f, 9.0f) : between(2.6f, 4.6f), wood ? between(0.45f, 0.65f) : solid ? between(0.70f, 0.95f) : between(0.32f, 0.50f), 0.0f);
	}
	if (kind == UAHIT_WATER)
	{
		static const float SPRAY[3] = { 0.80f, 0.84f, 0.87f };
		const float up[3] = { 0.0f, 0.0f, between(5.0f, 9.0f) };
		UAPuff_add(at, up, SPRAY, between(0.5f, 0.9f), 1.0f, between(2.0f, 3.2f), between(0.30f, 0.45f), 0.0f);
	}
	if (kind == UAHIT_WATER || kind == UAHIT_FLESH || straw || !marked)
		return;
	Mark m;
	for (int j = 0; j < 3; ++j)
	{
		m.at[j] = on ? local[j] : at[j];
		m.normal[j] = on ? localNormal[j] : n[j];
	}
	m.on = on;
	m.born = seconds;
	m.kind = kind == UAHIT_ARMOUR ? 1 : kind == UAHIT_WALL || wood ? 2 : 0;
	m.stays = m.kind == 1 ? between(7.0f, 11.0f) : between(22.0f, 34.0f);
	m.big = m.kind == 1 ? between(0.30f, 0.46f) : m.kind == 2 ? between(0.55f, 0.95f) : between(0.7f, 1.2f);
	keep(s_marks, s_nextMark, MARKS, m);
}

void UAEarth_burst( bool straw, const float at[3], float angle, const float half[2], float height, const float blast[3], float seconds, UAEarthGround ground )
{
	const float ca = cosf(angle), sa = sinf(angle);
	const float area = half[0] * half[1], length = std::max(half[0], half[1]);
	const int pieces = straw ? 170 : 34 + (int)(3.0f * length);
	for (int i = 0; i < pieces; ++i)
	{
		const float u = between(-1.0f, 1.0f) * half[0], v = between(-1.0f, 1.0f) * half[1];
		Clod c;
		c.from[0] = at[0] + ca * u - sa * v;
		c.from[1] = at[1] + sa * u + ca * v;
		c.from[2] = at[2] + between(0.15f, 1.0f) * height;
		float away[2] = { c.from[0] - blast[0], c.from[1] - blast[1] };
		const float far_ = std::max(4.0f, sqrtf(away[0] * away[0] + away[1] * away[1]));
		const float push = (straw ? between(14.0f, 70.0f) : between(24.0f, 92.0f)) * std::min(1.0f, 16.0f / far_ + 0.25f);
		c.speed[0] = away[0] / far_ * push + between(-9.0f, 9.0f);
		c.speed[1] = away[1] / far_ * push + between(-9.0f, 9.0f);
		c.speed[2] = straw ? between(16.0f, 62.0f) : between(20.0f, 68.0f);
		c.born = seconds + between(0.0f, 0.05f);
		float flies = 2.0f * c.speed[2] / FALL;
		for (int j = 0; j < 2; ++j)			// where it comes down the ground may be higher or lower
		{
			c.rest = ground(c.from[0] + c.speed[0] * flies, c.from[1] + c.speed[1] * flies);
			flies = (c.speed[2] + sqrtf(std::max(0.0f, c.speed[2] * c.speed[2] + 2.0f * FALL * (c.from[2] - c.rest)))) / FALL;
		}
		c.lands = std::max(0.05f, flies);
		const bool plank = !straw && i % 3 == 0;
		c.big = straw ? between(0.6f, 1.6f) : plank ? between(1.8f, 3.6f) : between(0.5f, 1.4f);
		c.thin = straw ? between(0.12f, 0.26f) : plank ? 0.16f : 0.24f;
		c.turn = between(-13.0f, 13.0f); c.axis = between(0.0f, 6.2832f); c.shade = between(0.65f, 1.25f); c.kind = straw ? 3 : 2;
		keep(s_clods, s_nextClod, CLODS, c);
	}
	static const float CHAFF[3] = { 0.78f, 0.67f, 0.43f }, DUST[3] = { 0.62f, 0.56f, 0.48f };
	for (int i = 0, n = straw ? 9 + (int)(area / 30.0f) : 3 + (int)(length / 4.0f); i < n; ++i)
	{
		const float u = between(-1.0f, 1.0f) * half[0], v = between(-1.0f, 1.0f) * half[1];
		const float from[3] = { at[0] + ca * u - sa * v, at[1] + sa * u + ca * v, at[2] + between(0.2f, 0.9f) * height };
		const float drift[3] = { between(-9.0f, 9.0f), between(-9.0f, 9.0f), between(3.0f, 12.0f) };
		UAPuff_add(from, drift, straw ? CHAFF : DUST, straw ? between(1.4f, 3.2f) : between(0.9f, 1.8f), between(2.0f, 3.6f), straw ? between(5.0f, 9.0f) : between(4.0f, 7.0f), straw ? between(0.38f, 0.60f) : between(0.24f, 0.38f), 0.0f);
	}
}

void UAEarth_draw( const UARingsLook &k, float now, const float sun[3], float night, float rain )
{
	s_soft.clear(); s_solid.clear(); s_flat.clear(); s_jets.clear(); s_behind.clear(); s_burn.clear();
	const float dim = 1.0f - 0.45f * night;
	s_last = k;
	s_time = now;

	static const float SOIL[3] = { 0.107f, 0.092f, 0.078f };
	for (size_t i = 0; i < s_splashes.size();)
	{
		const Splash &s = s_splashes[i];
		const float age = now - s.born, left = std::min(1.0f, (SPLASH_STAYS + SPLASH_GOES - age) / SPLASH_GOES);
		if (age < -0.5f || left <= 0.0f)
		{
			s_splashes.erase(s_splashes.begin() + i);
			continue;
		}
		++i;
		if (!inPicture(k, s.middle, 1.2f))
			continue;
		const float come = std::min(1.0f, std::max(0.0f, (age - 0.15f) / 0.5f)) * left;
		for (const auto &w : s.wedge)
		{
			const unsigned int full = paint(SOIL, 1.0f, w.strong * come), none = full & 0xffffffu, edge = paint(SOIL, 1.0f, w.strong * come * 0.55f);
			// a little towards the eye, or grass and bumps cut it
			corner(s_flat, w.in, none, k.eye, 3.0f); corner(s_flat, w.left, edge, k.eye, 3.0f); corner(s_flat, w.right, full, k.eye, 3.0f);
			corner(s_flat, w.left, edge, k.eye, 3.0f); corner(s_flat, w.tip, none, k.eye, 3.0f); corner(s_flat, w.right, full, k.eye, 3.0f);
		}
		// the pit: its wall towards the sun lies in the shade, the wall across and the outside of the rim towards the sun are lit
		if (s.pit > 0.0f && s_ground)
		{
			enum { SIDES = 14, RINGS = 4 };
			static const float FAR_[RINGS] = { 0.45f, 0.85f, 1.12f, 1.60f }, FULL[RINGS] = { 0.95f, 0.92f, 0.85f, 0.0f };
			const float flat = std::max(0.05f, sqrtf(sun[0] * sun[0] + sun[1] * sun[1])), up = 1.0f - night;
			float before[RINGS][3] = {}, middle[3] = { s.middle[0], s.middle[1], s_ground(s.middle[0], s.middle[1]) + 0.35f };
			unsigned int was[RINGS] = {};
			const unsigned int heart = paint(SOIL, 0.55f, 0.95f * come);
			for (int i = 0; i <= SIDES; ++i)
			{
				const float a = 6.2832f * (i % SIDES) / SIDES, c = cosf(a), v = sinf(a), towards = (c * sun[0] + v * sun[1]) / flat * up;
				const float torn = 0.80f + 0.40f * lattice(i % SIDES, (int)(s.born * 41.0f), 9);
				const float lit[RINGS] = { 0.62f - 0.10f * towards, 1.05f - 0.62f * towards, (1.55f + 0.55f * towards) * (1.0f - 0.55f * night), 1.4f - 0.75f * night };
				float p[RINGS][3];
				unsigned int colour[RINGS];
				for (int r = 0; r < RINGS; ++r)
				{
					p[r][0] = s.middle[0] + c * s.pit * FAR_[r] * torn; p[r][1] = s.middle[1] + v * s.pit * FAR_[r] * torn;
					p[r][2] = s_ground(p[r][0], p[r][1]) + 0.35f;
					colour[r] = paint(SOIL, lit[r], FULL[r] * come);
				}
				if (i)
				{
					corner(s_flat, middle, heart, k.eye, 3.0f); corner(s_flat, before[0], was[0], k.eye, 3.0f); corner(s_flat, p[0], colour[0], k.eye, 3.0f);
					for (int r = 0; r + 1 < RINGS; ++r)
					{
						corner(s_flat, before[r], was[r], k.eye, 3.0f); corner(s_flat, before[r + 1], was[r + 1], k.eye, 3.0f); corner(s_flat, p[r], colour[r], k.eye, 3.0f);
						corner(s_flat, p[r], colour[r], k.eye, 3.0f); corner(s_flat, before[r + 1], was[r + 1], k.eye, 3.0f); corner(s_flat, p[r + 1], colour[r + 1], k.eye, 3.0f);
					}
				}
				std::copy(&p[0][0], &p[0][0] + RINGS * 3, &before[0][0]);
				std::copy(colour, colour + RINGS, was);
			}
		}
	}

	// earth and smoke stand in the sun too: soft shadows of the jets and of the column, thrown over the ground
	const float sunny = std::min(1.0f, std::max(0.0f, (sun[2] - 0.08f) * 6.0f)) * (1.0f - night) * (1.0f - 0.75f * rain);
	if (sunny > 0.02f)
	{
		static const float COLD[3] = { 0.030f, 0.040f, 0.065f };
		const float sx = -sun[0] / std::max(0.22f, sun[2]), sy = -sun[1] / std::max(0.22f, sun[2]);
		for (const Blast &b : s_blasts)
		{
			const float age = now - b.born;
			if (b.size < 0.2f || age <= 0.02f || age > SMOKE_SHADE || !inPicture(k, b.at, 1.5f))
				continue;
			const float wide = sqrtf(b.size);
			const auto lay = [&]( float x, float y, float *p ) { p[0] = x; p[1] = y; p[2] = (s_ground ? s_ground(x, y) : b.at[2]) + 0.3f; };
			for (int i = 0; i < b.jets; ++i)
			{
				const Jet &j = b.jet[i];
				const float t = (age - j.delay) / b.life;
				if (t <= 0.0f || t >= 1.0f)
					continue;
				const float out = 1.0f - expf(-4.6f * t * JET_LIFE), seconds = t * b.life;
				float before[3][3] = {};
				enum { PARTS = 4 };
				for (int p = 0; p <= PARTS; ++p)
				{
					const float u = (float)p / PARTS, r = j.reach * u * out;
					const float high = std::max(0.0f, j.way[2] * r - 0.5f * FALL * seconds * seconds * (0.30f + 0.40f * u));
					const float x = b.at[0] + j.way[0] * r + sx * high, y = b.at[1] + j.way[1] * r + sy * high;
					const float dx = j.way[0] + sx * j.way[2], dy = j.way[1] + sy * j.way[2], l = std::max(0.05f, sqrtf(dx * dx + dy * dy));
					const float w = j.wide * (0.60f + 0.75f * t) * (0.55f + 0.45f * u) * 0.9f;
					float now3[3][3];
					lay(x, y, now3[0]); lay(x - dy / l * w, y + dx / l * w, now3[1]); lay(x + dy / l * w, y - dx / l * w, now3[2]);
					if (p)
					{
						const float strong = 0.62f * sunny * std::min(1.0f, (1.0f - t) * 1.6f);
						const unsigned int a = paint(COLD, 1.0f, strong * (1.0f - 0.75f * (u - 1.0f / PARTS))), c = paint(COLD, 1.0f, strong * (1.0f - 0.75f * u));
						for (int e = 1; e < 3; ++e)
						{
							corner(s_flat, before[0], a, k.eye, 2.0f); corner(s_flat, before[e], a & 0xffffffu, k.eye, 2.0f); corner(s_flat, now3[0], c, k.eye, 2.0f);
							corner(s_flat, now3[0], c, k.eye, 2.0f); corner(s_flat, before[e], a & 0xffffffu, k.eye, 2.0f); corner(s_flat, now3[e], c & 0xffffffu, k.eye, 2.0f);
						}
					}
					for (int e = 0; e < 3; ++e)
						for (int d = 0; d < 3; ++d)
							before[e][d] = now3[e][d];
				}
			}
			// the column: three round clouds one above the other
			const float come = std::min(1.0f, age / 0.45f), go = std::min(1.0f, (SMOKE_SHADE - age) / (SMOKE_SHADE * 0.6f));
			for (int part = 0; part < 3; ++part)
			{
				const float high = (6.0f + 13.0f * part + age * (2.5f + 3.0f * part)) * wide, size = (10.0f + 3.5f * part + age * 3.6f) * wide;
				const float x = b.at[0] + sx * high + age, y = b.at[1] + sy * high + age * 0.5f, strong = 0.60f * sunny * come * go;
				const unsigned int full = paint(COLD, 1.0f, strong), half = paint(COLD, 1.0f, strong * 0.62f), none = full & 0xffffffu;
				float middle[3], last[2][3] = {};
				lay(x, y, middle);
				for (int i = 0; i <= 12; ++i)
				{
					const float a = 6.2832f * (i % 12) / 12.0f, torn = 0.80f + 0.40f * lattice(i % 12, part, (int)(b.born * 31.0f));
					float in[3], rim[3];
					lay(x + cosf(a) * size * 0.5f * torn, y + sinf(a) * size * 0.5f * torn, in);
					lay(x + cosf(a) * size * torn, y + sinf(a) * size * torn, rim);
					if (i)
					{
						corner(s_flat, middle, full, k.eye, 2.0f); corner(s_flat, last[0], half, k.eye, 2.0f); corner(s_flat, in, half, k.eye, 2.0f);
						corner(s_flat, last[0], half, k.eye, 2.0f); corner(s_flat, last[1], none, k.eye, 2.0f); corner(s_flat, in, half, k.eye, 2.0f);
						corner(s_flat, in, half, k.eye, 2.0f); corner(s_flat, last[1], none, k.eye, 2.0f); corner(s_flat, rim, none, k.eye, 2.0f);
					}
					for (int d = 0; d < 3; ++d) { last[0][d] = in[d]; last[1][d] = rim[d]; }
				}
			}
		}
	}

	static const float CLOD[4][3] = { { 0.160f, 0.138f, 0.117f }, { 0.46f, 0.44f, 0.41f }, { 0.36f, 0.27f, 0.19f }, { 0.56f, 0.44f, 0.20f } };
	for (const Clod &c : s_clods)
	{
		const float age = now - c.born;
		if (age < 0.0f || age > STAYS + GOES)
			continue;
		const float t = std::min(age, c.lands), rests = age > c.lands ? 1.0f : 0.0f;
		const float size = c.big * std::min(1.0f, (STAYS + GOES - age) / GOES);		// it sinks into the grass
		const float at[3] = { c.from[0] + c.speed[0] * t, c.from[1] + c.speed[1] * t, rests ? c.rest + size * 0.3f : c.from[2] + c.speed[2] * t - 0.5f * FALL * t * t };
		if (!inPicture(k, at, 1.05f))
			continue;
		// a crooked lump with eight sides, turned round one axis on the ground
		const float a = c.turn * t + c.axis, ca = cosf(a), sa = sinf(a), cx = cosf(c.axis), sx = sinf(c.axis), odd = 0.75f + 0.25f * c.shade;
		const float pitch = rests ? 0.05f : 0.8f * sinf(0.6f * a);		// a long piece tumbles over its ends, on the ground it lies flat
		static const float SHAPE[6][3] = { { 0.95f, 0.12f, -0.10f }, { 0.15f, 0.80f, 0.12f }, { -0.80f, 0.10f, 0.05f }, { -0.10f, -0.72f, -0.12f }, { 0.12f, -0.08f, 0.66f }, { -0.05f, 0.14f, -0.58f } };
		static const int FACE[8][3] = { { 0, 1, 4 }, { 1, 2, 4 }, { 2, 3, 4 }, { 3, 0, 4 }, { 1, 0, 5 }, { 2, 1, 5 }, { 3, 2, 5 }, { 0, 3, 5 } };
		float p[6][3];
		for (int i = 0; i < 6; ++i)
		{
			const float u = SHAPE[i][0] * odd, v = (SHAPE[i][1] * ca - SHAPE[i][2] * sa) * c.thin, w = (SHAPE[i][1] * sa + SHAPE[i][2] * ca) * c.thin + (c.thin < 1.0f ? u * pitch : 0.0f);
			p[i][0] = at[0] + (u * cx - v * sx) * size; p[i][1] = at[1] + (u * sx + v * cx) * size; p[i][2] = at[2] + w * size;
		}
		for (const int *f : FACE)
		{
			const float e[3] = { p[f[1]][0] - p[f[0]][0], p[f[1]][1] - p[f[0]][1], p[f[1]][2] - p[f[0]][2] }, g[3] = { p[f[2]][0] - p[f[0]][0], p[f[2]][1] - p[f[0]][1], p[f[2]][2] - p[f[0]][2] };
			const float n[3] = { e[1] * g[2] - e[2] * g[1], e[2] * g[0] - e[0] * g[2], e[0] * g[1] - e[1] * g[0] };
			const float l = std::max(0.00001f, sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]));
			const float light = 0.62f + 0.22f * std::max(0.0f, n[2] / l) + 0.95f * std::max(0.0f, (n[0] * sun[0] + n[1] * sun[1] + n[2] * sun[2]) / l);
			const unsigned int colour = paint(CLOD[c.kind], c.shade * light * dim, 1.0f);
			for (int i = 0; i < 3; ++i)
				corner(s_solid, p[f[i]], colour);
		}
	}

	for (const Blast &b : s_blasts)
	{
		const float age = now - b.born;
		if (age > 0.0f && age < b.life + 0.1f && inPicture(k, b.at, 1.4f))
			jets(k, b, age, night);
	}

	clouds(k, now, dim * (1.0f - 0.25f * rain), night, sun);

	// the flash itself: white, gone after two or three pictures
	for (size_t i = 0; i < s_glares.size();)
	{
		const Glare &g = s_glares[i];
		const float age = now - g.born;
		if (age < -3.0f || age > std::max(0.075f, g.core))
		{
			s_glares.erase(s_glares.begin() + i);
			continue;
		}
		++i;
		if (age < 0.0f || !inPicture(k, g.at, 1.3f))
			continue;
		static const float WHITE[3] = { 1.0f, 0.97f, 0.86f }, WARM[3] = { 1.0f, 0.72f, 0.34f };
		const float left = 1.0f - 0.65f * age / 0.075f;
		const float right[3] = { k.view[0], k.view[4], k.view[8] }, up[3] = { k.view[1], k.view[5], k.view[9] };
		if (age > 0.02f && age < g.core)
		{
			// the heart of the fire rises with it and shrinks
			const float t = age / g.core, big = g.size * (0.62f + 0.55f * sqrtf(t)), strong = 0.80f * (1.0f - t) * (1.0f - t);
			static const float GOLD[3] = { 1.0f, 0.80f, 0.42f };
			const float middle[3] = { g.at[0], g.at[1], g.at[2] + g.size * 0.55f * t };
			const unsigned int full = paint(WHITE, 1.0f, strong), half = paint(GOLD, 1.0f, strong * 0.42f), none = paint(WARM, 1.0f, 0.0f);
			float last[2][3] = {};
			for (int e = 0; e <= 16; ++e)
			{
				const float a = 6.2832f * e / 16.0f;
				float p[2][3];
				for (int r = 0; r < 2; ++r)
					for (int j = 0; j < 3; ++j)
						p[r][j] = middle[j] + (right[j] * cosf(a) + up[j] * sinf(a)) * big * (r ? 1.0f : 0.45f);
				if (e)
				{
					const float pull = g.size * 1.2f;
					corner(s_soft, middle, full, k.eye, pull); corner(s_soft, last[0], half, k.eye, pull); corner(s_soft, p[0], half, k.eye, pull);
					corner(s_soft, last[0], half, k.eye, pull); corner(s_soft, last[1], none, k.eye, pull); corner(s_soft, p[0], half, k.eye, pull);
					corner(s_soft, p[0], half, k.eye, pull); corner(s_soft, last[1], none, k.eye, pull); corner(s_soft, p[1], none, k.eye, pull);
				}
				std::copy(&p[0][0], &p[0][0] + 6, &last[0][0]);
			}
		}
		if (age > 0.075f)
			continue;
		float before[3][3] = {};
		for (int e = 0; e <= 14; ++e)
		{
			const float a = 6.2832f * e / 14.0f, torn = e % 14 & 1 ? 0.62f : 0.95f + 0.5f * lattice(e % 14, (int)(g.born * 53.0f), 3);
			float p[3][3];
			for (int r = 0; r < 3; ++r)
			{
				const float far_ = g.size * (r == 0 ? 0.32f : r == 1 ? 0.55f * torn : 1.25f * torn);
				for (int j = 0; j < 3; ++j)
					p[r][j] = g.at[j] + (right[j] * cosf(a) + up[j] * sinf(a)) * far_;
			}
			if (e)
			{
				const unsigned int w = paint(WHITE, 1.0f, left), m = paint(WARM, 1.0f, 0.55f * left), n = paint(WARM, 1.0f, 0.0f);
				const float pull = g.size;
				corner(s_soft, g.at, w, k.eye, pull); corner(s_soft, before[0], w, k.eye, pull); corner(s_soft, p[0], w, k.eye, pull);
				for (int r = 0; r < 2; ++r)
				{
					const unsigned int in = r ? m : w, out = r ? n : m;
					corner(s_soft, before[r], in, k.eye, pull); corner(s_soft, before[r + 1], out, k.eye, pull); corner(s_soft, p[r], in, k.eye, pull);
					corner(s_soft, p[r], in, k.eye, pull); corner(s_soft, before[r + 1], out, k.eye, pull); corner(s_soft, p[r + 1], out, k.eye, pull);
				}
			}
			std::copy(&p[0][0], &p[0][0] + 9, &before[0][0]);
		}
	}

	s_glareEnd = s_soft.size();
	for (const Spark &s : s_sparks)
	{
		const float age = now - s.born;
		if (age <= 0.0f || age >= s.life)
			continue;
		float p[2][3];
		for (int e = 0; e < 2; ++e)
		{
			const float t = std::max(0.0f, age - e * 0.045f), slowed = (1.0f - expf(-2.2f * t)) / 2.2f;
			for (int j = 0; j < 3; ++j)
				p[e][j] = s.from[j] + s.speed[j] * slowed;
			p[e][2] -= 0.5f * FALL * t * t;
		}
		const float left = 1.0f - age / s.life, hot[3] = { 1.0f, 0.55f + 0.40f * left, 0.12f + 0.50f * left * left };
		ribbon(k, p[1], p[0], 0.05f, 0.24f, paint(hot, 1.0f, 0.0f), paint(hot, 1.0f, std::min(1.0f, left * 2.0f) * (1.0f - 0.3f * rain)));
	}

	for (Mark &m : s_marks)
	{
		const float age = now - m.born;
		if (age <= 0.0f || age >= m.stays)
			continue;
		float at[3] = { m.at[0], m.at[1], m.at[2] }, n[3] = { m.normal[0], m.normal[1], m.normal[2] };
		if (m.on)
		{
			const float *r = s_place ? s_place(m.on) : nullptr;
			if (!r)
			{
				m.stays = 0.0f;
				continue;
			}
			for (int i = 0; i < 3; ++i)
			{
				at[i] = r[i * 4] * m.at[0] + r[i * 4 + 1] * m.at[1] + r[i * 4 + 2] * m.at[2] + r[i * 4 + 3];
				n[i] = r[i * 4] * m.normal[0] + r[i * 4 + 1] * m.normal[1] + r[i * 4 + 2] * m.normal[2];
			}
		}
		if (!inPicture(k, at, 1.02f))
			continue;
		const float base[3] = { fabsf(n[2]) < 0.8f ? 0.0f : 1.0f, 0.0f, fabsf(n[2]) < 0.8f ? 1.0f : 0.0f };
		float a[3] = { n[1] * base[2] - n[2] * base[1], n[2] * base[0] - n[0] * base[2], n[0] * base[1] - n[1] * base[0] };
		const float l = std::max(0.001f, sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]));
		for (float &v : a) v /= l;
		const float b[3] = { n[1] * a[2] - n[2] * a[1], n[2] * a[0] - n[0] * a[2], n[0] * a[1] - n[1] * a[0] };
		// a dark hole, round it bare metal, chipped plaster or loose earth
		static const float RIM[3][3] = { { 0.158f, 0.134f, 0.114f }, { 0.52f, 0.50f, 0.47f }, { 0.66f, 0.63f, 0.58f } };
		static const float HOLE[3] = { 0.035f, 0.033f, 0.032f };
		const float hot = m.kind == 1 ? std::max(0.0f, 1.0f - age * 1.6f) : 0.0f, shown = std::min(1.0f, (m.stays - age) / (0.3f * m.stays));
		const float heart[3] = { HOLE[0] + hot * 0.95f, HOLE[1] + hot * 0.45f, HOLE[2] + hot * 0.10f };
		const unsigned int inner = paint(heart, 1.0f, 0.92f * shown), edge = paint(m.kind == 0 ? RIM[0] : heart, 1.0f, 0.80f * shown), outer = paint(RIM[m.kind], 1.0f, 0.62f * shown), none = outer & 0xffffffu;
		enum { SIDES = 7 };
		float p[3][SIDES][3];
		for (int i = 0; i < SIDES; ++i)
		{
			const float w = 6.2832f * i / SIDES, c = cosf(w), s = sinf(w), torn = 0.75f + 0.5f * lattice(i, (int)(m.born * 97.0f), 5);
			for (int j = 0; j < 3; ++j)
			{
				const float way = a[j] * c + b[j] * s, high = at[j] + n[j] * 0.12f;
				p[0][i][j] = high + way * m.big * 0.38f;
				p[1][i][j] = high + way * m.big * 0.62f * torn;
				p[2][i][j] = high + way * m.big * torn;
			}
		}
		const float middle[3] = { at[0] + n[0] * 0.12f, at[1] + n[1] * 0.12f, at[2] + n[2] * 0.12f };
		for (int i = 0; i < SIDES; ++i)
		{
			const int j = (i + 1) % SIDES;
			const float pull = 0.6f;
			corner(s_flat, middle, inner, k.eye, pull); corner(s_flat, p[0][i], edge, k.eye, pull); corner(s_flat, p[0][j], edge, k.eye, pull);
			for (int r = 0; r < 2; ++r)
			{
				const unsigned int ca = r ? outer : edge, cb = r ? none : outer;
				corner(s_flat, p[r][i], ca, k.eye, pull); corner(s_flat, p[r + 1][i], cb, k.eye, pull); corner(s_flat, p[r][j], ca, k.eye, pull);
				corner(s_flat, p[r][j], ca, k.eye, pull); corner(s_flat, p[r + 1][i], cb, k.eye, pull); corner(s_flat, p[r + 1][j], cb, k.eye, pull);
			}
		}
	}

	const float point = 2.0f / (k.projection[5] * k.height);		// world units of a pixel at distance 1
	for (const Tracer &t : s_tracers)
	{
		const float age = now - t.born;
		if (age < 0.0f || age > t.flight + 0.02f)
			continue;
		const float whole = sqrtf(t.way[0] * t.way[0] + t.way[1] * t.way[1] + t.way[2] * t.way[2]);
		const float head = std::min(1.0f, age / t.flight), tail = std::max(0.0f, head - t.length / whole);
		const float a[3] = { t.from[0] + t.way[0] * tail, t.from[1] + t.way[1] * tail, t.from[2] + t.way[2] * tail };
		const float b[3] = { t.from[0] + t.way[0] * head, t.from[1] + t.way[1] * head, t.from[2] + t.way[2] * head };
		const float d[3] = { b[0] - k.eye[0], b[1] - k.eye[1], b[2] - k.eye[2] };
		const float wide = std::max(0.05f, 0.62f * point * sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]));
		static const float WHITE[3] = { 1.0f, 0.98f, 0.80f };
		const float HALO[3] = { t.colour[0], t.colour[1] * 0.62f, t.colour[2] * 0.30f };
		ribbon(k, a, b, wide * 1.2f, wide * 3.2f, paint(t.colour, 1.0f, 0.0f), paint(HALO, 1.0f, 0.62f));
		ribbon(k, a, b, wide * 0.3f, wide, paint(t.colour, 1.0f, 0.0f), paint(WHITE, 1.0f, 1.0f));
	}
	for (const Flash &f : s_flashes)
	{
		const float age = now - f.born;
		if (age < 0.0f || age > f.life)
			continue;
		// a tongue ahead and three short ones aside
		const float fade = 1.0f - 0.55f * age / f.life;
		static const float HEART[3] = { 1.0f, 0.96f, 0.78f }, TONGUE[3] = { 1.0f, 0.62f, 0.20f };
		const float base[3] = { 0.0f, 0.0f, 1.0f };
		float a[3] = { f.way[1] * base[2] - f.way[2] * base[1], f.way[2] * base[0] - f.way[0] * base[2], 0.0f };
		const float l = std::max(0.001f, sqrtf(a[0] * a[0] + a[1] * a[1]));
		a[0] /= l; a[1] /= l;
		const float b[3] = { f.way[1] * a[2] - f.way[2] * a[1], f.way[2] * a[0] - f.way[0] * a[2], f.way[0] * a[1] - f.way[1] * a[0] };
		for (int i = 0; i < 4; ++i)
		{
			const float w = f.roll + 2.0944f * i, side = i ? 0.42f : 0.0f, ahead = i ? 0.30f : 1.0f;
			float tip[3];
			for (int j = 0; j < 3; ++j)
				tip[j] = f.at[j] + (f.way[j] * ahead + (a[j] * cosf(w) + b[j] * sinf(w)) * side) * f.big * fade;
			ribbon(k, f.at, tip, f.big * 0.20f, f.big * 0.03f, paint(TONGUE, 1.0f, 0.95f * fade), paint(TONGUE, 1.0f, 0.0f));
			ribbon(k, f.at, tip, f.big * 0.10f, f.big * 0.01f, paint(HEART, 1.0f, fade), paint(HEART, 1.0f, 0.1f));
		}
	}

	UARings_triangles(k, s_flat);
	UARings_triangles(k, s_solid, true);
}

void UASmoke_cleanCover()
{
	LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
	if (!dev)
		return;
	UARingsLook flat = {};
	for (int i = 0; i < 4; ++i)
		flat.view[i * 5] = flat.projection[i * 5] = 1.0f;
	static const std::vector<Vertex> ALL = { { -1, -1, 0.5f, 0, 0, 0 }, { -1, 1, 0.5f, 0, 0, 0 }, { 1, 1, 0.5f, 0, 0, 0 }, { -1, -1, 0.5f, 0, 0, 0 }, { 1, 1, 0.5f, 0, 0, 0 }, { 1, -1, 0.5f, 0, 0, 0 } };
	drawTextured(flat, ALL, nullptr, true, true);
}

const float *UAEarth_projection()
{
	return s_last.projection;
}

bool UAEarth_flies()
{
	return s_last.height > 0 && !(s_behind.empty() && s_burn.empty() && s_jets.empty() && s_soft.empty());
}

void UAEarth_drawFlying( unsigned int shader, const float *part )
{
	if (s_last.height <= 0)
		return;
	s_shader = part ? shader : 0;
	if (s_shader)
		std::copy(part, part + 4, s_part);
	s_deep = 2.5f;
	if (!s_behind.empty() && makeTexture())
		drawTextured(s_last, s_behind, s_texture, false);
	if (!s_burn.empty() && makeBillows())
		drawTextured(s_last, s_burn, s_billows, true);
	if (!s_jets.empty() && makeTexture())
		drawTextured(s_last, s_jets, s_texture, false);
	if (!s_shader)
	{
		UARings_triangles(s_last, s_soft);
		return;
	}
	static std::vector<Vertex> s_plain;
	const size_t parts[3] = { 0, std::min(s_glareEnd, s_soft.size()), s_soft.size() };
	for (int i = 0; i < 2; ++i)
	{
		s_plain.clear();
		for (size_t j = parts[i]; j < parts[i + 1]; ++j)
			s_plain.push_back({ s_soft[j].x, s_soft[j].y, s_soft[j].z, s_soft[j].colour, 0.0f, 0.0f });
		s_deep = i ? 0.5f : 7.0f;
		if (!s_plain.empty())
			drawTextured(s_last, s_plain, nullptr, false);
	}
	s_shader = 0;
}

void UAEarth_release()
{
	if (s_texture)
		s_texture->Release();
	s_texture = nullptr;
	if (s_billows)
		s_billows->Release();
	s_billows = nullptr;
}

void UAEarth_clear()
{
	s_blasts.clear(); s_clods.clear(); s_sparks.clear(); s_splashes.clear();
	s_lights.clear();
	s_soft.clear(); s_jets.clear(); s_behind.clear(); s_burn.clear(); s_clouds.clear(); s_glares.clear(); s_went.clear(); s_guns.clear();
	s_nextCloud = 0;
	s_marks.clear(); s_tracers.clear(); s_flashes.clear();
	s_nextClod = s_nextSpark = s_nextMark = s_nextTracer = s_nextFlash = s_nextBlast = 0;
}
