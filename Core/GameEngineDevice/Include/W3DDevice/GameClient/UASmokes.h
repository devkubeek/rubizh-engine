// UA build: the picture of drifting smoke, worked out at the start instead of a file. Each cloud is a small block of air with real thickness in
// it: turned round a few whirls, lit from the upper left through its own body, looked at from the front. Four clouds beside each other, four ages
// below each other: a dense heart, loosening, torn, tatters. Colours are already multiplied by their thickness, like those of UABillows.h.
#pragma once

#include "UABillows.h"

namespace UASmokes
{
	enum { KINDS = UABillows::KINDS, AGES = 4, CELL = UABillows::CELL, N = 96, DEEP = 56 };

	inline float corner( int x, int y, int z, int seed )
	{
		unsigned int h = (unsigned int)x * 374761393u + (unsigned int)y * 668265263u + (unsigned int)z * 2147483647u + (unsigned int)seed * 0x9e3779b9u;
		h = (h ^ (h >> 13)) * 1274126177u;
		return ((h ^ (h >> 16)) & 0xffff) / 65535.0f - 0.5f;
	}
	/// -0.5 .. 0.5
	inline float noise( float x, float y, float z, int seed )
	{
		const int ix = (int)floorf(x), iy = (int)floorf(y), iz = (int)floorf(z);
		float f[3] = { x - ix, y - iy, z - iz };
		for (float &v : f)
			v = v * v * (3.0f - 2.0f * v);
		float layer[2];
		for (int k = 0; k < 2; ++k)
		{
			const float a = corner(ix, iy, iz + k, seed), b = corner(ix + 1, iy, iz + k, seed), c = corner(ix, iy + 1, iz + k, seed), d = corner(ix + 1, iy + 1, iz + k, seed);
			layer[k] = a + (b - a) * f[0] + (c - a) * f[1] + (a - b - c + d) * f[0] * f[1];
		}
		return layer[0] + (layer[1] - layer[0]) * f[2];
	}

	/// one of the four clouds in all its ages. out: the whole picture, KINDS * CELL points wide; top: its row where the first age begins
	inline void paint( unsigned int *out, int top, int kind )
	{
		const auto step = []( float a, float b, float v ) { v = std::min(1.0f, std::max(0.0f, (v - a) / (b - a))); return v * v * (3.0f - 2.0f * v); };
		unsigned int dice = 4177u + 911u * kind;
		const auto between = [&]( float a, float b ) { dice = dice * 1664525u + 1013904223u; return a + (b - a) * (float)(dice >> 16) / 65535.0f; };
		struct Whirl { float x, y, z, r, turn; } whirl[9];
		for (int i = 0; i < 9; ++i)
		{
			const float a = between(0.0f, 6.2832f), d = between(0.22f, 0.62f);
			whirl[i] = { cosf(a) * d, sinf(a) * d, between(-0.25f, 0.35f), between(0.20f, 0.42f), between(0.9f, 2.0f) * (i & 1 ? 1.0f : -1.0f) };
		}
		// how much smoke there is before anything is taken away; the ages only take away
		std::vector<float> body((size_t)N * N * DEEP), air(body.size());
		std::vector<float> light(body.size());
		const auto place = []( int x, int y, int z ) { return ((size_t)z * N + y) * N + x; };
		for (int z = 0; z < DEEP; ++z)
			for (int y = 0; y < N; ++y)
				for (int x = 0; x < N; ++x)
				{
					float px = (x + 0.5f) / N * 2.0f - 1.0f, py = (y + 0.5f) / N * 2.0f - 1.0f;
					const float pz = ((z + 0.5f) / DEEP * 2.0f - 1.0f) * DEEP / N, r = sqrtf(px * px + py * py + 1.6f * pz * pz);
					float &b = body[place(x, y, z)];
					b = -1.0f;
					if (r > 0.99f)
						continue;
					for (const Whirl &w : whirl)
					{
						const float dx = px - w.x, dy = py - w.y, dz = pz - w.z, d = (dx * dx + dy * dy + dz * dz) / (w.r * w.r);
						if (d > 5.0f)
							continue;
						const float a = w.turn * expf(-1.4f * d), c = cosf(a), s = sinf(a);
						px = w.x + dx * c - dy * s; py = w.y + dx * s + dy * c;
					}
					const int seed = 100 * kind;
					const float big = noise(px * 2.3f + 5.0f, py * 2.3f, pz * 2.3f, seed + 1), mid = noise(px * 5.1f, py * 5.1f, pz * 5.1f, seed + 2);
					const float low = noise(px * 11.0f, py * 11.0f, pz * 11.0f, seed + 3), tiny = noise(px * 23.0f, py * 23.0f, pz * 23.0f, seed + 4);
					b = 1.0f - 1.12f * r + 0.80f * big + 0.60f * mid + 0.34f * low + 0.15f * tiny;
					b -= 0.8f * step(0.76f, 0.99f, r);
				}
		static const float LESS[AGES] = { 0.10f, 0.25f, 0.42f, 0.60f }, SOFT[AGES] = { 0.55f, 0.62f, 0.62f, 0.55f }, THICK[AGES] = { 9.0f, 6.0f, 4.2f, 3.2f };
		std::vector<float> seen((size_t)N * N * 4);
		for (int age = 0; age < AGES; ++age)
		{
			for (size_t i = 0; i < body.size(); ++i)
			{
				const float d = std::min(1.0f, std::max(0.0f, (body[i] - LESS[age]) / SOFT[age]));
				air[i] = d * d * (1.6f - 0.6f * d);
			}
			const float each = 2.0f / N;
			// a step against the light at a time, from the lit side on: what a point lets through reaches the next
			const float L[3] = { -0.52f, -0.62f, 0.58f };
			for (int z = 0; z < DEEP; ++z)
				for (int y = 0; y < N; ++y)
					for (int x = 0; x < N; ++x)
					{
						const size_t i = place(x, y, z);
						if (air[i] <= 0.001f)
							continue;
						float before = 0.0f, reach = 1.5f, far_ = 0.0f;
						for (int s = 0; s < 9; ++s)
						{
							far_ += reach;
							const int a = (int)(x + 0.5f + L[0] * far_), b = (int)(y + 0.5f + L[1] * far_), c = (int)(z + 0.5f + L[2] * far_);
							if (a < 0 || b < 0 || c < 0 || a >= N || b >= N || c >= DEEP)
								break;
							before += air[place(a, b, c)] * reach;
							reach *= 1.32f;
						}
						light[i] = before * each;
					}
			for (int y = 0; y < N; ++y)
				for (int x = 0; x < N; ++x)
				{
					float left = 1.0f, sum[3] = {};
					for (int z = DEEP - 1; z >= 0 && left > 0.01f; --z)
					{
						const size_t i = place(x, y, z);
						if (air[i] <= 0.001f)
							continue;
						const float stops = 1.0f - expf(-air[i] * THICK[age] * each * 1.9f), share = left * stops;
						// the sun straight, a little of it scattered deep inside, the sky from above
						const float direct = 0.80f * expf(-light[i] * 7.5f) + 0.20f * expf(-light[i] * 1.9f), sky = 0.65f - 0.35f * ((y + 0.5f) / N * 2.0f - 1.0f);
						sum[0] += share * (0.98f * direct + 0.105f * sky + 0.02f);
						sum[1] += share * (0.90f * direct + 0.120f * sky + 0.03f);
						sum[2] += share * (0.79f * direct + 0.150f * sky + 0.04f);
						left *= 1.0f - stops;
					}
					float *p = &seen[((size_t)y * N + x) * 4];
					p[0] = sum[0]; p[1] = sum[1]; p[2] = sum[2]; p[3] = 1.0f - left;
				}
			// enlarged along a fine unrest, which gives threads the block is too coarse for
			for (int y = 0; y < CELL; ++y)
				for (int x = 0; x < CELL; ++x)
				{
					const int s = 100 * kind + 7 * age;
					const float wx = 3.4f * UABillows::noise(x * 0.055f, y * 0.055f, s + 5) + 1.5f * UABillows::noise(x * 0.15f, y * 0.15f, s + 6);
					const float wy = 3.4f * UABillows::noise(x * 0.055f, y * 0.055f, s + 15) + 1.5f * UABillows::noise(x * 0.15f, y * 0.15f, s + 16);
					const float px = std::min(N - 1.01f, std::max(0.0f, (x + 0.5f) * N / CELL - 0.5f + wx)), py = std::min(N - 1.01f, std::max(0.0f, (y + 0.5f) * N / CELL - 0.5f + wy));
					const int ix = (int)px, iy = (int)py;
					const float fx = px - ix, fy = py - iy;
					const float edge = 1.0f - step(0.93f, 0.99f, std::max(fabsf((x + 0.5f) / CELL * 2.0f - 1.0f), fabsf((y + 0.5f) / CELL * 2.0f - 1.0f)));
					unsigned int colour = 0;
					for (int j = 0; j < 4; ++j)
					{
						const float *p = &seen[((size_t)iy * N + ix) * 4 + j];
						const float v = (p[0] * (1.0f - fx) + p[4] * fx) * (1.0f - fy) + (p[N * 4] * (1.0f - fx) + p[N * 4 + 4] * fx) * fy;
						colour |= (unsigned int)(std::min(1.0f, v * edge) * 255.0f + 0.5f) << (j == 3 ? 24 : 16 - 8 * j);
					}
					out[(size_t)(top + age * CELL + y) * KINDS * CELL + kind * CELL + x] = colour;
				}
		}
	}
}
