// UA build: small motions of the buildings of a base, see UABaseLife.h.
// The model says what moves: tools/baselife cuts the parts out and names their bones "UL", kind, axis, amount in tenths (4 digits), "_", phase in hundredths of a round.
//  S spins, radians a second	 W cloth in the wind, units	 Y windsock, degrees	 C crane trolley, units	 H hook under it, units
//  K rope of the hook, amount = extra length in thousandths of its own	 L lift of a fork truck, units

#include <math.h>
#include <string>
#include <vector>

#include "WW3D2/htree.h"
#include "WW3D2/rendobj.h"
#include "W3DDevice/GameClient/UABaseLife.h"

struct UABaseLife
{
	struct Part
	{
		Int bone;
		char kind;
		Int axis;
		Real amount;
		Real phase;				///< 0..1
		Real turn;				///< of what spins, radians
	};
	std::string model;
	std::vector<Part> list;
	Real run = 0.0f;		///< 0 stands, 1 at work
	Real work = 0.0f;		///< seconds at work
	Real wind = 0.0f;		///< seconds of wind
};

namespace
{
	const Real TURN = 6.2831853f;
	const Real START = 2.0f, STOP = 3.5f;		///< seconds to full speed and back
	const Real CRANE = 30.0f, LIFT = 13.0f;		///< seconds of one round of work; the last ones are a rest, so every round begins with the parts where the model has them

	/// a machine that starts and stops without a jerk: 0 before, 1 after
	Real glide( Real from, Real to, Real t )
	{
		const Real x = (t - from) / (to - from);
		return x <= 0.0f ? 0.0f : x >= 1.0f ? 1.0f : x * x * x * (10.0f + x * (6.0f * x - 15.0f));
	}

	Real trolleyAt( Real t ) { return glide(0.0f, 3.5f, t) - 2.0f * glide(11.0f, 17.0f, t) + glide(24.0f, 27.0f, t); }
	Real hookAt( Real t ) { return glide(3.8f, 6.2f, t) - glide(7.6f, 10.4f, t) + glide(17.3f, 19.7f, t) - glide(21.0f, 23.7f, t); }
	Real liftAt( Real t ) { return glide(0.0f, 3.2f, t) - glide(5.5f, 8.2f, t); }

	void find( UABaseLife& life, RenderObjClass *model, const char *name )
	{
		life.model = name;
		life.list.clear();
		life.run = 0.0f;
		const HTreeClass *tree = model->Get_HTree();
		for (Int i = 1; tree && i < tree->Num_Pivots(); ++i)
		{
			const char *b = tree->Get_Bone_Name(i);
			char kind, axis;
			Int amount, phase;
			if (b && b[0] == 'U' && b[1] == 'L' && sscanf(b + 2, "%c%c%4d_%2d", &kind, &axis, &amount, &phase) == 4 && axis >= 'X' && axis <= 'Z')
				life.list.push_back({ i, kind, axis - 'X', amount * 0.1f, phase * 0.01f, 0.0f });
		}
	}

	Matrix3D along( Int axis, Real way )
	{
		return Matrix3D(Vector3(axis == 0 ? way : 0.0f, axis == 1 ? way : 0.0f, axis == 2 ? way : 0.0f));
	}

	Matrix3D round( Int axis, Real angle )
	{
		Matrix3D m(1);
		if (axis == 0)
			m.Rotate_X(angle);
		else if (axis == 1)
			m.Rotate_Y(angle);
		else
			m.Rotate_Z(angle);
		return m;
	}

	/// strength of the wind, about 0.4 to 1: gusts that never repeat in step
	Real gust( Real t ) { return 0.7f + 0.2f * sinf(t * 0.37f) + 0.1f * sinf(t * 0.91f + 1.3f); }

	Matrix3D pose( UABaseLife::Part& p, const UABaseLife& life, Real seconds )
	{
		const Real t = life.wind, calm = life.run * gust(t);
		switch (p.kind)
		{
			case 'S':
				p.turn = fmodf(p.turn + p.amount * life.run * seconds, TURN);
				return round(p.axis, p.turn);
			case 'W':
			{
				const Real a = t * 2.1f - p.phase * TURN;
				Matrix3D m = along(p.axis, p.amount * calm * (0.75f * sinf(a) + 0.25f * sinf(a * 2.3f + p.phase * 9.0f)));
				m.Rotate_X(0.05f * calm * cosf(a));		// the light runs over the cloth with the wave
				m.Rotate_Y(0.05f * calm * cosf(a + 0.9f));
				return m;
			}
			case 'Y':
			{
				const Real most = p.amount * calm * TURN / 360.0f;
				Matrix3D m = round(2, most * (0.7f * sinf(t * 0.63f) + 0.3f * sinf(t * 1.9f)));
				m.Rotate_Y(0.16f * (1.0f - calm) + 0.05f * calm * sinf(t * 4.7f));		// hangs when the wind drops
				return m;
			}
			case 'C':
				return along(p.axis, p.amount * trolleyAt(fmodf(life.work, CRANE)));
			case 'H':
				return along(p.axis, -p.amount * hookAt(fmodf(life.work, CRANE)));
			case 'K':
			{
				Matrix3D m(1);
				const Real longer = 1.0f + p.amount * 0.01f * hookAt(fmodf(life.work, CRANE));
				for (Int row = 0; row < 3; ++row)
					m[row][p.axis] *= longer;
				return m;
			}
			case 'L':
				return along(p.axis, p.amount * liftAt(fmodf(life.work, LIFT)));
		}
		return Matrix3D(1);
	}
}

void UABaseLife_move( UABaseLife *&life, RenderObjClass *model, Bool works, Real seconds, UnsignedInt seed )
{
	const char *name = model->Get_Name();
	if (!name)
		return;
	if (!life)
	{
		life = new UABaseLife;
		life->wind = (Real)(seed % 97) * 1.7f;
		life->work = (Real)(seed % 7) * -0.4f;
	}
	if (life->model != name)
		find(*life, model, name);
	if (life->list.empty())
		return;
	seconds = seconds > 0.25f ? 0.25f : seconds;		// it was out of the picture: it goes on where it was
	if (works)
		life->run = life->run + seconds / START > 1.0f ? 1.0f : life->run + seconds / START;
	else
		life->run = life->run - seconds / STOP < 0.0f ? 0.0f : life->run - seconds / STOP;
	life->wind += seconds;
	life->work += seconds * life->run;
	if (life->run <= 0.0f && !model->Is_Bone_Captured(life->list[0].bone))
		return;		// never moved yet
	HTreeClass *tree = const_cast<HTreeClass *>(model->Get_HTree());
	for (UABaseLife::Part& p : life->list)
	{
		if (!model->Is_Bone_Captured(p.bone))
		{
			model->Capture_Bone(p.bone);
			tree->UA_Hold_Alone(p.bone);
		}
		model->Control_Bone(p.bone, pose(p, *life, seconds));
	}
}

void UABaseLife_free( UABaseLife *&life )
{
	delete life;
	life = nullptr;
}
