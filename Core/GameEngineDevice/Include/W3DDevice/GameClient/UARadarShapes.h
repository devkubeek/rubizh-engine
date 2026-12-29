// UA build: the shapes of the troops on the small map (UARadarSigns.cpp). Plain numbers without the engine, so that
// tools/radar/look.cpp can paint them into a file.
#pragma once
#include <math.h>
#include <vector>

namespace uaradar
{
	/// the order is that of UATroop in UABars.h
	enum { INFANTRY, TANK, VEHICLE, ARTILLERY, DRONE, AIRCRAFT, TROOPS,
		// what infantry captures, in the order of UAPlaceKind in UAPlaces.h, and the two plates under them: round = ours or nobody's, on its point = the enemy's
		OIL = TROOPS, RADAR, GUN, WORKSHOP, BUILDING, ROUND, POINTED,
		// finer than UATroop: several soldiers at one place, who works and does not fight, who shoots at aircraft, who hovers
		SQUAD, TRUCK, AIRDEFENCE, HELICOPTER, SHAPES };

	inline bool inside( const float (*p)[2], int n, float x, float y )
	{
		bool in = false;
		for (int i = 0, j = n - 1; i < n; j = i++)
			if ((p[i][1] > y) != (p[j][1] > y) && x < (p[j][0] - p[i][0]) * (y - p[i][1]) / (p[j][1] - p[i][1]) + p[i][0])
				in = !in;
		return in;
	}
	inline bool disc( float x, float y, float cx, float cy, float r ) { return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r; }
	inline bool bar( float x, float y, float ax, float ay, float bx, float by, float half )
	{
		const float dx = bx - ax, dy = by - ay;
		float t = ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy);
		t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
		return disc(x, y, ax + t * dx, ay + t * dy, half);
	}

	/// head and shoulders; r is that of the head
	inline bool man( float x, float y, float cx, float cy, float r )
	{
		const float top = cy + 1.30f * r, dx = fabsf(x - cx) / (1.75f * r), dy = (top + 1.1f * r - y) / (1.1f * r);
		return disc(x, y, cx, cy, r) || (y >= cy && y <= cy + .3f * r && fabsf(x - cx) <= 1.22f * r) || (y >= top && dx <= 1.f && (dy <= 0.f ? y <= top + 1.6f * r : dx * dx + dy * dy <= 1.f));
	}

	/// is this point of the unit square (y down) part of the shape
	inline bool solid( int shape, float x, float y )
	{
		switch (shape)
		{
			case INFANTRY:		// head in a helmet and shoulders: a whole man has no room for a face, a gun or a second one
				return man(x, y, .5f, .30f, .245f);
			case SQUAD:			// one in front, two behind him
				return man(x, y, .5f, .36f, .20f) || ((man(x, y, .19f, .24f, .165f) || man(x, y, .81f, .24f, .165f)) && y < .74f && !man(x, y, .5f, .36f, .285f));
			case TANK:			// from the side: tracks, turret, gun
			{
				static const float HULL[][2] = { { .0f, .62f }, { .08f, .52f }, { .86f, .52f }, { .95f, .62f }, { .82f, .88f }, { .14f, .88f } };
				static const float TURRET[][2] = { { .14f, .54f }, { .22f, .16f }, { .52f, .16f }, { .62f, .54f } };
				return inside(HULL, 6, x, y) || inside(TURRET, 4, x, y) || (x >= .5f && x <= 1.f && y >= .20f && y <= .32f);
			}
			case VEHICLE:		// a car: low, a cab in the middle, large wheels, no barrel
			{
				static const float BODY[][2] = { { .0f, .48f }, { .22f, .44f }, { .34f, .20f }, { .68f, .20f }, { .80f, .44f }, { 1.f, .52f }, { 1.f, .72f }, { .0f, .72f } };
				return inside(BODY, 8, x, y) || disc(x, y, .23f, .74f, .165f) || disc(x, y, .77f, .74f, .165f);
			}
			case TRUCK:			// a truck: load, cab, two wheels
			{
				static const float CAB[][2] = { { .64f, .36f }, { .82f, .36f }, { .98f, .54f }, { .98f, .70f }, { .64f, .70f } };
				return (x >= .02f && x <= .58f && y >= .22f && y <= .70f) || (x >= .02f && x <= .9f && y >= .60f && y <= .70f) || inside(CAB, 5, x, y)
					|| disc(x, y, .24f, .74f, .14f) || disc(x, y, .76f, .74f, .14f);
			}
			case ARTILLERY:		// a long barrel that points up, a wheel, the trail
				return bar(x, y, .30f, .62f, .92f, .12f, .075f) || disc(x, y, .36f, .68f, .20f) || bar(x, y, .36f, .72f, .04f, .86f, .06f) || bar(x, y, .36f, .84f, .74f, .84f, .05f);
			case DRONE:			// four rotors on a cross
				return bar(x, y, .2f, .2f, .8f, .8f, .06f) || bar(x, y, .2f, .8f, .8f, .2f, .06f) || disc(x, y, .5f, .5f, .15f)
					|| disc(x, y, .18f, .18f, .17f) || disc(x, y, .82f, .18f, .17f) || disc(x, y, .18f, .82f, .17f) || disc(x, y, .82f, .82f, .17f);
			case AIRCRAFT:		// from above
			{
				static const float HALF[][2] = { { .5f, .0f }, { .58f, .14f }, { .59f, .34f }, { 1.f, .62f }, { 1.f, .72f }, { .59f, .64f }, { .57f, .80f }, { .74f, .92f }, { .74f, 1.f }, { .5f, .95f } };
				return inside(HALF, 10, x < .5f ? 1.f - x : x, y);
			}
			case AIRDEFENCE:	// two missiles that point up on a low carriage
				return bar(x, y, .20f, .60f, .46f, .08f, .085f) || bar(x, y, .52f, .60f, .78f, .08f, .085f) || (x >= .04f && x <= .90f && y >= .66f && y <= .90f);
			case HELICOPTER:	// from the side: rotor, body, tail
				return bar(x, y, .12f, .14f, .96f, .14f, .075f) || (x >= .55f && x <= .70f && y >= .14f && y <= .40f) || ((x - .63f) * (x - .63f) / .125f + (y - .58f) * (y - .58f) / .075f <= 1.f)
					|| bar(x, y, .08f, .50f, .50f, .52f, .09f) || bar(x, y, .07f, .36f, .07f, .60f, .075f);
			case OIL:			// a drop
			{
				static const float TOP[][2] = { { .5f, .0f }, { .80f, .50f }, { .20f, .50f } };
				return inside(TOP, 3, x, y) || disc(x, y, .5f, .65f, .335f);
			}
			case RADAR:			// a mast that sends waves to both sides (a dish alone looked like the moon)
			{
				const float dx = fabsf(x - .5f), dy = y - .34f, r = sqrtf(dx * dx + dy * dy);
				return disc(x, y, .5f, .34f, .13f) || bar(x, y, .5f, .36f, .5f, .92f, .07f) || bar(x, y, .30f, .94f, .70f, .94f, .06f) || (dx > .9f * fabsf(dy) && ((r > .24f && r < .335f) || (r > .43f && r < .53f)));
			}
			case GUN:
				return solid(ARTILLERY, x, y);
			case WORKSHOP:		// a spanner
				return bar(x, y, .30f, .70f, .62f, .38f, .11f) || (disc(x, y, .72f, .28f, .27f) && !bar(x, y, .76f, .24f, 1.1f, -.1f, .12f)) || (disc(x, y, .24f, .76f, .22f) && !disc(x, y, .20f, .80f, .09f));
			case BUILDING:
				return (x >= .14f && x <= .86f && y >= .42f && y <= .96f && !(x >= .42f && x <= .58f && y >= .66f)) || bar(x, y, .08f, .42f, .5f, .10f, .07f) || bar(x, y, .92f, .42f, .5f, .10f, .07f);
			case ROUND:
				return disc(x, y, .5f, .5f, .5f);
			case POINTED:
				return fabsf(x - .5f) + fabsf(y - .5f) <= .58f && fabsf(x - .5f) <= .5f && fabsf(y - .5f) <= .5f;
		}
		return false;
	}

	/// how much of each pixel the shape fills, grown by so many pixels all round, 0..255; the shape is size pixels wide with edge pixels round it
	inline std::vector<unsigned char> paint( int shape, int size, int edge, float grown )
	{
		enum { FINE = 6 };
		const int side = size + 2 * edge, fine = side * FINE, reach = (int)(grown * FINE + 0.999f);
		std::vector<unsigned char> dots(fine * fine), wide(fine * fine), out(side * side);
		for (int y = 0; y < fine; ++y)
			for (int x = 0; x < fine; ++x)
				dots[y * fine + x] = solid(shape, ((x + .5f) / FINE - edge) / size, ((y + .5f) / FINE - edge) / size);
		for (int y = 0; y < fine; ++y)
			for (int x = 0; x < fine; ++x)
				if (dots[y * fine + x])
					for (int j = -reach; j <= reach; ++j)
						for (int i = -reach; i <= reach; ++i)
							if (i * i + j * j <= grown * grown * FINE * FINE && x + i >= 0 && y + j >= 0 && x + i < fine && y + j < fine)
								wide[(y + j) * fine + x + i] = 1;
		for (int y = 0; y < fine; ++y)
			for (int x = 0; x < fine; ++x)
				wide[y * fine + x] |= dots[y * fine + x];
		for (int y = 0; y < side; ++y)
			for (int x = 0; x < side; ++x)
			{
				int n = 0;
				for (int j = 0; j < FINE; ++j)
					for (int i = 0; i < FINE; ++i)
						n += wide[(y * FINE + j) * fine + x * FINE + i];
				out[y * side + x] = (unsigned char)(n * 255 / (FINE * FINE));
			}
		return out;
	}
}
