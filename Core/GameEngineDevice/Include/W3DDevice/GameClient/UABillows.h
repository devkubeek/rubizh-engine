// UA build: the picture of fire and smoke of explosions (UAEarth.cpp), worked out at the start instead of a file: heaped round lumps like a
// cauliflower. Four different clouds beside each other, and four ages below each other: burning, orange with dark lumps, smoke that
// still glows in its cracks, cold smoke. Colours are already multiplied by their thickness, so two ages mix by simply adding them.
#pragma once

#include <algorithm>
#include <math.h>
#include <vector>

namespace UABillows
{
	enum { KINDS = 4, AGES = 4, ROWS = 8, CELL = 256 };	///< ROWS: with those of UASmokes.h below

	inline float lattice( int x, int y, int seed )
	{
		unsigned int h = (unsigned int)x * 374761393u + (unsigned int)y * 668265263u + (unsigned int)seed * 0x9e3779b9u;
		h = (h ^ (h >> 13)) * 1274126177u;
		return ((h ^ (h >> 16)) & 0xffff) / 65535.0f - 0.5f;
	}
	/// -0.5 .. 0.5
	inline float noise( float x, float y, int seed )
	{
		const int ix = (int)floorf(x), iy = (int)floorf(y);
		float fx = x - ix, fy = y - iy;
		fx = fx * fx * (3.0f - 2.0f * fx); fy = fy * fy * (3.0f - 2.0f * fy);
		const float a = lattice(ix, iy, seed), b = lattice(ix + 1, iy, seed), c = lattice(ix, iy + 1, seed), d = lattice(ix + 1, iy + 1, seed);
		return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
	}

	/// the next smaller size of a picture
	inline void halve( std::vector<unsigned int> &points, int *w, int *h )
	{
		const int nw = std::max(1, *w / 2), nh = std::max(1, *h / 2), right = *w > 1 ? 1 : 0, down = *h > 1 ? *w : 0;
		for (int y = 0; y < nh; ++y)
			for (int x = 0; x < nw; ++x)
			{
				const unsigned int *p = &points[(size_t)y * (down ? 2 : 1) * *w + x * (right ? 2 : 1)];
				unsigned int c = 0;
				for (int shift = 0; shift < 32; shift += 8)
					c |= (((p[0] >> shift & 255) + (p[right] >> shift & 255) + (p[down] >> shift & 255) + (p[down + right] >> shift & 255) + 2) / 4) << shift;
				points[(size_t)y * nw + x] = c;
			}
		*w = nw; *h = nh;
	}

	/// out: KINDS * CELL points wide, AGES * CELL high, 0xAARRGGBB
	inline void paint( std::vector<unsigned int> &out )
	{
		struct Lump { float x, y, z, r; };
		unsigned int dice = 77u;
		const auto between = [&]( float a, float b ) { dice = dice * 1664525u + 1013904223u; return a + (b - a) * (float)(dice >> 16) / 65535.0f; };
		out.assign((size_t)KINDS * CELL * AGES * CELL, 0u);
		std::vector<float> high((size_t)CELL * CELL), fine((size_t)CELL * CELL);
		const auto mix = []( float a, float b, float t ) { return a + (b - a) * t; };
		const auto step = []( float a, float b, float v ) { v = std::min(1.0f, std::max(0.0f, (v - a) / (b - a))); return v * v * (3.0f - 2.0f * v); };
		for (int k = 0; k < KINDS; ++k)
		{
			// large lumps in a loose heap, smaller ones on their skins, small ones on those
			std::vector<Lump> lumps;
			for (int i = 0; i < 9; ++i)
			{
				const float a = between(0.0f, 6.2832f), d = i ? between(0.20f, 0.62f) : 0.0f;
				lumps.push_back({ cosf(a) * d, sinf(a) * d, between(-0.10f, 0.12f), i ? between(0.19f, 0.34f) : 0.44f });
			}
			for (int level = 0, first = 0; level < 2; ++level)
			{
				const int last = (int)lumps.size();
				for (int i = first; i < last; ++i)
					for (int j = 0; j < (level ? 5 : 9); ++j)
					{
						const Lump o = lumps[i];
						const float a = between(0.0f, 6.2832f), up = between(0.05f, 1.0f), flat = sqrtf(1.0f - up * up);
						lumps.push_back({ o.x + cosf(a) * flat * o.r * 0.92f, o.y + sinf(a) * flat * o.r * 0.92f, o.z + up * o.r * 0.85f, o.r * between(0.30f, 0.52f) });
					}
				first = last;
			}
			std::fill(high.begin(), high.end(), -1.0f);
			for (const Lump &l : lumps)
			{
				const int x0 = std::max(0, (int)((l.x - l.r + 1.0f) * 0.5f * CELL)), x1 = std::min(CELL - 1, (int)((l.x + l.r + 1.0f) * 0.5f * CELL) + 1);
				const int y0 = std::max(0, (int)((l.y - l.r + 1.0f) * 0.5f * CELL)), y1 = std::min(CELL - 1, (int)((l.y + l.r + 1.0f) * 0.5f * CELL) + 1);
				for (int y = y0; y <= y1; ++y)
					for (int x = x0; x <= x1; ++x)
					{
						const float dx = (x + 0.5f) / CELL * 2.0f - 1.0f - l.x, dy = (y + 0.5f) / CELL * 2.0f - 1.0f - l.y, d = l.r * l.r - dx * dx - dy * dy;
						if (d > 0.0f)
							high[(size_t)y * CELL + x] = std::max(high[(size_t)y * CELL + x], l.z + sqrtf(d));
					}
			}
			// no soap bubbles: the outlines are pushed about, the skins are rough
			fine = high;
			for (int y = 0; y < CELL; ++y)
				for (int x = 0; x < CELL; ++x)
				{
					const float px = x + 24.0f * noise(x * 0.030f, y * 0.030f, 3 + k) + 8.0f * noise(x * 0.085f, y * 0.085f, 13 + k) + 2.6f * noise(x * 0.23f, y * 0.23f, 23 + k);
					const float py = y + 24.0f * noise(x * 0.030f, y * 0.030f, 33 + k) + 8.0f * noise(x * 0.085f, y * 0.085f, 43 + k) + 2.6f * noise(x * 0.23f, y * 0.23f, 53 + k);
					const float h = fine[(size_t)std::min(CELL - 1, std::max(0, (int)py)) * CELL + std::min(CELL - 1, std::max(0, (int)px))];
					high[(size_t)y * CELL + x] = h < -0.5f ? h : h + 0.024f * noise(x * 0.10f, y * 0.10f, 63 + k) + 0.010f * noise(x * 0.24f, y * 0.24f, 73 + k);
				}
			// soft copies: what lies below the first is a crack; smoke takes its light from the second; the third is its edge
			const auto soften = [&]( std::vector<float> &all, int reach )
			{
				std::vector<float> from;
				for (int pass = 0; pass < 4; ++pass)
				{
					const bool down = pass & 1;
					from = all;
					for (int y = 0; y < CELL; ++y)
					{
						const auto at = [&]( int i ) { i = std::min(CELL - 1, std::max(0, i)); return down ? from[(size_t)i * CELL + y] : from[(size_t)y * CELL + i]; };
						float sum = 0.0f;
						for (int i = -reach; i <= reach; ++i)
							sum += at(i);
						for (int x = 0; x < CELL; ++x)
						{
							(down ? all[(size_t)x * CELL + y] : all[(size_t)y * CELL + x]) = sum / (2 * reach + 1);
							sum += at(x + reach + 1) - at(x - reach);
						}
					}
				}
			};
			std::vector<float> gentle(high.size()), edge(high.size());
			for (size_t i = 0; i < high.size(); ++i)
			{
				edge[i] = high[i] > 0.02f ? 1.0f : 0.0f;
				fine[i] = std::max(-0.15f, high[i]);
				gentle[i] = std::max(-0.02f, high[i]);
			}
			soften(fine, 9); soften(gentle, 6); soften(edge, 13);
			const auto height = [&]( int x, int y ) { return std::max(-0.05f, high[(size_t)std::min(CELL - 1, std::max(0, y)) * CELL + std::min(CELL - 1, std::max(0, x))]); };
			for (int y = 0; y < CELL; ++y)
				for (int x = 0; x < CELL; ++x)
				{
					// a little soft at the edge: neighbours count too
					float cover = 0.0f;
					for (int j = -6; j <= 6; j += 2)
						for (int i = -6; i <= 6; i += 2)
						{
							const int px = x + i, py = y + j;
							cover += px >= 0 && py >= 0 && px < CELL && py < CELL && high[(size_t)py * CELL + px] > 0.02f ? 1.0f / 49.0f : 0.0f;
						}
					const float u = (x + 0.5f) / CELL * 2.0f - 1.0f, v = (y + 0.5f) / CELL * 2.0f - 1.0f, far_ = sqrtf(u * u + v * v);
					cover = step(0.12f, 0.92f, cover);
					cover *= 1.0f - step(0.80f, 0.97f, far_);
					const float veil = step(0.22f, 1.0f, edge[(size_t)y * CELL + x]) * (1.0f - step(0.74f, 0.96f, far_));
					if (cover <= 0.0f && veil <= 0.0f)
						continue;
					const float h = height(x, y), crack = step(-0.05f, 0.05f, fine[(size_t)y * CELL + x] - h), lump = 1.0f - crack;
					const auto turned = [&]( const std::vector<float> &all, float steep, float *n )
					{
						const auto at = [&]( int i, int j ) { return std::max(-0.05f, all[(size_t)std::min(CELL - 1, std::max(0, j)) * CELL + std::min(CELL - 1, std::max(0, i))]); };
						n[0] = (at(x - 1, y) - at(x + 1, y)) * CELL * steep; n[1] = (at(x, y - 1) - at(x, y + 1)) * CELL * steep;
						const float l = sqrtf(n[0] * n[0] + n[1] * n[1] + 1.0f);
						n[0] /= l; n[1] /= l; n[2] = 1.0f / l;
					};
					float n[3], g[3];
					turned(high, 0.17f, n); turned(gentle, 0.24f, g);
					// the light comes from the upper left; the sky fills what looks up
					const float sun = std::max(0.0f, -0.42f * g[0] - 0.60f * g[1] + 0.52f * g[2] + 0.10f), sky = 0.5f - 0.5f * g[1];
					const float deep = (0.90f + 0.10f * lump) * (0.78f + 0.22f * step(0.0f, 0.45f, h));
					const float smoke[3] = { std::min(1.0f, (0.56f * sun + 0.24f * sky + 0.19f) * deep), std::min(1.0f, (0.52f * sun + 0.25f * sky + 0.20f) * deep), std::min(1.0f, (0.46f * sun + 0.28f * sky + 0.22f) * deep) };
					// how hot it is at every age: first everything but the crests, at last only the cracks
					static const float HOT[AGES] = { 1.12f, 0.92f, 0.36f, 0.0f };
					for (int age = 0; age < AGES; ++age)
					{
						// hottest inside; towards the edge it thins out and has cooled already
						const float crest = step(0.05f, 0.62f, h), rim = std::max(1.0f - step(0.35f, 0.95f, edge[(size_t)y * CELL + x]), 0.8f * step(0.30f, 0.80f, far_));
						const float heat = HOT[age] <= 0.0f ? 0.0f : std::min(1.0f, std::max(0.0f, HOT[age] * ((age == 2 ? 0.72f : 0.86f) + (age == 2 ? 0.70f : 0.34f) * crack) * (1.0f - (age ? 0.42f : 0.55f) * rim) - (0.52f - 0.10f * age) * crest * (age ? 1.0f : 0.30f) - 0.22f * (1.0f - n[2]) * age));
						const float fire[3] = { std::min(1.0f, heat * 2.3f), std::min(1.0f, powf(heat, 1.45f) * 1.08f), heat * heat * heat * 0.60f };
						const float burnt = age == 3 ? 1.0f : 0.26f, glows = step(0.0f, 0.35f, heat);
						const float a = age == 3 ? veil * (0.66f + 0.26f * step(0.0f, 0.4f, h)) : age == 2 ? 0.5f * (veil + cover) * 0.96f : (age == 1 ? cover : 0.35f * cover + 0.65f * veil) * 0.97f;
						unsigned int c = (unsigned int)(a * 255.0f + 0.5f) << 24;
						for (int j = 0; j < 3; ++j)
						{
							const float body = mix(smoke[j] * burnt, fire[j], glows);
							c |= (unsigned int)(std::min(1.0f, body) * a * 255.0f + 0.5f) << (16 - 8 * j);
						}
						out[(size_t)(age * CELL + y) * KINDS * CELL + k * CELL + x] = c;
					}
				}
		}
	}
}
