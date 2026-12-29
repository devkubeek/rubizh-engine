// UA build: the body of a man in the air and on the ground after an explosion. Points held together by lengths, pulled down and stopped by the ground,
// so that arms and legs trail behind the trunk, fold when he hits the ground and end differently each time. Picture only: where he lands is decided by
// UABlast.cpp, the points are led there. Units of the game, a step is half a frame of the logic. Tried without the game by tools/cover/doll.cpp.
#pragma once

#include <math.h>
#include "WWMath/vector3.h"

struct UADoll
{
	enum Point { HIPS, WAIST, NECK, HEAD, ARM_L, ELBOW_L, HAND_L, ARM_R, ELBOW_R, HAND_R, THIGH_L, KNEE_L, FOOT_L, THIGH_R, KNEE_R, FOOT_R, POINTS, STOCK = POINTS, BARREL, ALL };

	/// what the rules decided about his flight
	struct Throw
	{
		Vector3 middle;							///< of the explosion
		float wayX, wayY;						///< from start to end
		float air, top;							///< frames in the air, height
		float over;									///< how often he turns over, 1 = once
		bool lives, back;						///< who lives comes to rest as his getting up begins: head behind (back) or ahead of the place, flat
	};

	Vector3 at[ALL], was[ALL];
	float steps = 0.0f;
	bool landed = false, hit = false;			///< hit: the trunk has just struck the ground, for the dust
	bool asleep = false;

	typedef float (*Ground)(float x, float y);

	static float length(const Vector3& v) { return sqrtf(v.X * v.X + v.Y * v.Y + v.Z * v.Z); }
	static float dot(const Vector3& a, const Vector3& b) { return a.X * b.X + a.Y * b.Y + a.Z * b.Z; }
	static Vector3 cross(const Vector3& a, const Vector3& b) { return Vector3(a.Y * b.Z - a.Z * b.Y, a.Z * b.X - a.X * b.Z, a.X * b.Y - a.Y * b.X); }

	/// at[] holds the pose that he has now; chance: ten numbers from 0 to 1
	void launch(const Throw& t, const float* chance)
	{
		m_throw = t;
		for (int i = 0; i < (int)(sizeof(LINKS) / sizeof(LINKS[0])); ++i)
			m_length[i] = LINKS[i].kind != ATMOST ? length(at[LINKS[i].b] - at[LINKS[i].a])
				: length(at[LINKS[i].a + 1] - at[LINKS[i].a]) + length(at[LINKS[i].b] - at[LINKS[i].a + 1]);		// of the straight limb
		static const float SHARE[ALL] = { 1.0f, 1.0f, 1.0f, 0.75f, 0.9f, 0.45f, 0.2f, 0.9f, 0.45f, 0.2f, 0.95f, 0.6f, 0.3f, 0.95f, 0.6f, 0.3f, 0.75f, 0.75f };	// the trunk takes the push, the limbs follow
		const float far_ = sqrtf(t.wayX * t.wayX + t.wayY * t.wayY), x = far_ > 0.1f ? t.wayX / far_ : 1.0f, y = far_ > 0.1f ? t.wayY / far_ : 0.0f;
		const Vector3 push(t.wayX / t.air * 1.35f, t.wayY / t.air * 1.35f, GRAVITY * t.air * 0.5f);
		// he turns over about an axis across his way that leans to a side, and about himself
		Vector3 axis(-y + (chance[0] - 0.5f) * 1.1f * x, x + (chance[0] - 0.5f) * 1.1f * y, (chance[1] - 0.5f) * 1.5f);
		axis *= 1.0f / length(axis);
		const float spin = 6.2832f * t.over / t.air;
		const Vector3 middle = (at[HIPS] + at[NECK]) * 0.5f;
		for (int i = 0; i < ALL; ++i)
		{
			const Vector3 off = at[i] - middle;
			Vector3 v = push * SHARE[i] + cross(axis, off) * (spin * (i < POINTS ? 1.0f : 0.5f));
			const float wild = i < POINTS ? 0.10f : 0.22f;
			v += Vector3(chance[(i * 3 + 2) % 10] - 0.5f, chance[(i * 7 + 3) % 10] - 0.5f, (chance[(i * 5 + 4) % 10] - 0.5f)) * wild;
			was[i] = at[i] - v * 0.5f;
		}
		m_start = (at[HIPS] + at[NECK]) * 0.5f;
		steps = 0.0f;
		landed = hit = asleep = false;
	}

	/// lead: where the rules have him now, on the ground; faceX, faceY: his heading
	void step(const Vector3& lead, float faceX, float faceY, Ground ground)
	{
		steps += 1.0f;
		hit = false;
		const float t = steps * 0.5f;
		const bool inAir = t < m_throw.air;
		Vector3 moved(0, 0, 0);
		for (int i = 0; i < ALL; ++i)
		{
			const Vector3 v = (at[i] - was[i]) * 0.996f;
			was[i] = at[i];
			at[i] += v;
			at[i].Z -= GRAVITY * 0.25f;
			if (landed)												// the ground takes the turning
				was[i] = at[i] - (at[i] - was[i]) * 0.86f;
			moved += v;
		}
		// the whole body is led along the way of the rules, without giving it speed
		const Vector3 now = (at[HIPS] + at[NECK]) * 0.5f;
		Vector3 lack = lead - now;
		lack.Z = 0.0f;
		if (inAir)
		{
			const float part = t / m_throw.air;
			lack.Z = lead.Z + (m_start.Z - lead.Z) * (1.0f - part) + 1.2f * part + 4.0f * m_throw.top * part * (1.0f - part) - now.Z;
		}
		shift(lack * (inAir ? 0.12f : 0.05f), 0, POINTS);
		if (inAir && t > m_throw.air * 0.4f)
			level(0.07f);
		for (int i = STOCK; i < ALL; ++i)			// the rifle lands near him
		{
			Vector3 l = lead - at[i];
			l.Z = 0.0f;
			const float d = length(l);
			if (d > 9.0f)
				shift(l * (0.06f * (d - 9.0f) / d), i, i + 1);
		}
		if (m_throw.lives && t > m_throw.air * 0.45f)
			settle(lead, faceX, faceY, inAir ? 0.07f : 0.09f);
		for (int round = 0; round < 10; ++round)
		{
			hold();
			bend();
			for (int i = 0; i < ALL; ++i)
			{
				const float low = ground(at[i].X, at[i].Y) + THICK[i];
				if (at[i].Z < low)
					at[i].Z = low;
			}
		}
		// what lies on the ground loses its speed: a small bounce, then it slides
		for (int i = 0; i < ALL; ++i)
		{
			const float low = ground(at[i].X, at[i].Y) + THICK[i];
			if (at[i].Z > low + 0.02f)
				continue;
			Vector3 v = at[i] - was[i];
			const float down = m_down[i];
			if (down < -0.20f && i < POINTS)
			{
				v.Z = -down * 0.28f;
				if (!landed && t > m_throw.air * 0.5f && (i == HIPS || i == WAIST || i == NECK || i == ARM_L || i == ARM_R || i == HEAD))
					landed = hit = true;
			}
			else
				v.Z = v.Z > 0.0f ? v.Z * 0.5f : 0.0f;
			const float slip = i >= STOCK ? 0.86f : i == HIPS || i == WAIST || i == NECK ? 0.84f : 0.70f;
			v.X *= slip;
			v.Y *= slip;
			was[i] = at[i] - v;
		}
		for (int i = 0; i < ALL; ++i)
			m_down[i] = at[i].Z - was[i].Z;
		if (!landed && t > m_throw.air + 2.0f)
			landed = hit = true;
		if (t > m_throw.air + 75.0f || (t > m_throw.air + 25.0f && length(moved) < 0.02f))
			asleep = true;
	}

private:
	static constexpr float GRAVITY = 0.13f;			///< a frame a frame, as in UABlast.cpp
	enum Kind { ROD, ATLEAST, ATMOST };
	struct Link { int a, b; Kind kind; float share; };
	static constexpr Link LINKS[] =
	{
		{ HIPS, THIGH_L, ROD, 1 }, { HIPS, THIGH_R, ROD, 1 }, { THIGH_L, THIGH_R, ROD, 1 }, { HIPS, WAIST, ROD, 1 }, { WAIST, THIGH_L, ROD, 1 }, { WAIST, THIGH_R, ROD, 1 },
		{ WAIST, NECK, ROD, 1 }, { NECK, ARM_L, ROD, 1 }, { NECK, ARM_R, ROD, 1 }, { ARM_L, ARM_R, ROD, 1 }, { WAIST, ARM_L, ROD, 1 }, { WAIST, ARM_R, ROD, 1 },
		{ HIPS, NECK, ATLEAST, 0.86f }, { ARM_L, THIGH_L, ATLEAST, 0.80f }, { ARM_R, THIGH_R, ATLEAST, 0.80f }, { ARM_L, THIGH_R, ATLEAST, 0.84f }, { ARM_R, THIGH_L, ATLEAST, 0.84f },
		{ NECK, HEAD, ROD, 1 }, { HEAD, ARM_L, ATLEAST, 0.80f }, { HEAD, ARM_R, ATLEAST, 0.80f }, { HEAD, WAIST, ATLEAST, 0.86f },
		{ ARM_L, ELBOW_L, ROD, 1 }, { ELBOW_L, HAND_L, ROD, 1 }, { ARM_R, ELBOW_R, ROD, 1 }, { ELBOW_R, HAND_R, ROD, 1 },
		{ THIGH_L, KNEE_L, ROD, 1 }, { KNEE_L, FOOT_L, ROD, 1 }, { THIGH_R, KNEE_R, ROD, 1 }, { KNEE_R, FOOT_R, ROD, 1 },
		{ ARM_L, HAND_L, ATMOST, 0.93f }, { ARM_R, HAND_R, ATMOST, 0.93f }, { THIGH_L, FOOT_L, ATMOST, 0.985f }, { THIGH_R, FOOT_R, ATMOST, 0.985f },
		{ STOCK, BARREL, ROD, 1 }
	};
	struct Room { int a, b; float least; };					///< the parts of his body do not go through each other
	static constexpr Room ROOMS[] =
	{
		{ HAND_L, WAIST, 1.7f }, { HAND_R, WAIST, 1.7f }, { HAND_L, HIPS, 1.6f }, { HAND_R, HIPS, 1.6f }, { ELBOW_L, WAIST, 1.6f }, { ELBOW_R, WAIST, 1.6f }, { HAND_L, HEAD, 1.6f }, { HAND_R, HEAD, 1.6f },
		{ KNEE_L, KNEE_R, 1.2f }, { FOOT_L, FOOT_R, 1.1f }, { KNEE_L, FOOT_R, 1.1f }, { KNEE_R, FOOT_L, 1.1f }, { HAND_L, HAND_R, 0.9f },
		{ KNEE_L, WAIST, 2.6f }, { KNEE_R, WAIST, 2.6f }, { FOOT_L, HIPS, 2.8f }, { FOOT_R, HIPS, 2.8f }, { HAND_L, ARM_L, 1.6f }, { HAND_R, ARM_R, 1.6f }
	};
	static constexpr float THICK[ALL] = { 0.95f, 1.0f, 1.0f, 0.95f, 0.75f, 0.5f, 0.4f, 0.75f, 0.5f, 0.4f, 0.9f, 0.6f, 0.45f, 0.9f, 0.6f, 0.45f, 0.35f, 0.3f };

	Throw m_throw;
	Vector3 m_start;
	float m_length[sizeof(LINKS) / sizeof(LINKS[0])];
	float m_down[ALL] = {};

	void shift(const Vector3& by, int from, int to)
	{
		for (int i = from; i < to; ++i)
		{
			at[i] += by;
			was[i] += by;
		}
	}

	/// nobody comes down on his head or on his feet
	void level(float share)
	{
		static const int LONG[] = { HEAD, NECK, WAIST, HIPS, KNEE_L, KNEE_R, FOOT_L, FOOT_R };
		float middle = 0.0f;
		for (int i : LONG)
			middle += at[i].Z / 8.0f;
		for (int i : LONG)
		{
			const float lack = (middle - at[i].Z) * share;
			at[i].Z += lack;
			was[i].Z += lack * 0.8f;								// the rest turns him that way
		}
	}

	/// hands do not spread into a cross
	void reach(float most)
	{
		if (length(at[HAND_R] - at[HAND_L]) > most)
			apart(HAND_L, HAND_R, most);
	}

	void apart(int a, int b, float want)
	{
		const Vector3 way = at[b] - at[a];
		const float d = length(way);
		if (d < 0.001f)
			return;
		const Vector3 half = way * (0.5f * (d - want) / d);
		at[a] += half;
		at[b] -= half;
	}

	void hold()
	{
		for (int i = 0; i < (int)(sizeof(LINKS) / sizeof(LINKS[0])); ++i)
		{
			const Link& l = LINKS[i];
			const float want = m_length[i] * l.share;
			if (l.kind == ROD || (l.kind == ATLEAST) == (length(at[l.b] - at[l.a]) < want))
				apart(l.a, l.b, want);
		}
		reach(6.5f);
		for (const Room& r : ROOMS)
			if (length(at[r.b] - at[r.a]) < r.least)
				apart(r.a, r.b, r.least);
	}

	/// knees fold backwards, elbows forwards, and no thigh goes far behind him
	void bend()
	{
		const Vector3 ahead = unit(cross(at[THIGH_L] - at[THIGH_R], at[WAIST] - at[HIPS])), chest = unit(cross(at[ARM_L] - at[ARM_R], at[NECK] - at[WAIST]));
		for (int side = 0; side < 2; ++side)
		{
			const int thigh = side ? THIGH_R : THIGH_L, knee = thigh + 1, foot = thigh + 2, arm = side ? ARM_R : ARM_L, elbow = arm + 1, hand = arm + 2;
			joint(thigh, knee, foot, ahead, 0.0f);
			joint(arm, elbow, hand, chest * -1.0f, 0.0f);
			const float behind = -dot(at[knee] - at[thigh], ahead) - 1.0f;
			if (behind > 0.0f)
			{
				at[knee] += ahead * (behind * 0.5f);
				at[thigh] -= ahead * (behind * 0.25f);
				at[HIPS] -= ahead * (behind * 0.25f);
			}
			const float back = -dot(at[elbow] - at[arm], chest) - 1.1f;
			if (back > 0.0f)
				at[elbow] += chest * back * 0.6f;
		}
	}

	void joint(int a, int b, int c, const Vector3& to, float least)
	{
		const float bow = least - dot(at[b] - (at[a] + at[c]) * 0.5f, to);
		if (bow <= 0.0f)
			return;
		at[b] += to * (bow * 0.5f);
		at[a] -= to * (bow * 0.25f);
		at[c] -= to * (bow * 0.25f);
	}

	/// somebody who gets up again is led into the place where his getting up begins
	void settle(const Vector3& lead, float x, float y, float share)
	{
		const float to = m_throw.back ? -1.0f : 1.0f;
		static const struct { int point; float along, left; } PLACES[] = { { HEAD, 5.6f, 0.0f }, { NECK, 4.0f, 0.0f }, { HIPS, 0.0f, 0.0f }, { ARM_L, 3.6f, 1.45f }, { ARM_R, 3.6f, -1.45f }, { FOOT_L, -6.0f, 1.0f }, { FOOT_R, -6.0f, -1.0f } };
		for (const auto& p : PLACES)
		{
			const float along = p.along * to;
			Vector3 lack(lead.X + x * along - y * p.left - at[p.point].X, lead.Y + y * along + x * p.left - at[p.point].Y, 0.0f);
			shift(lack * share, p.point, p.point + 1);
		}
	}

	static Vector3 unit(const Vector3& v) { const float l = length(v); return l > 0.0001f ? v * (1.0f / l) : Vector3(1, 0, 0); }
};
