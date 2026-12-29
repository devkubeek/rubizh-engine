// UA build, Rubizh map: how a dug trench looks, see UADigDraw.h.

#include "Lib/BaseType.h"

#include <math.h>
#include <stdlib.h>

#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/UADig.h"
#include "W3DDevice/GameClient/UADigDraw.h"
#include "W3DDevice/GameClient/UARuts.h"
#include "WW3D2/htree.h"
#include "WW3D2/rendobj.h"

namespace
{
	const float UNDER = -60.0f;						///< here waits what is not to be seen
	const float THROWS = 42.0f;						///< picture of the clip _DIG in which the earth leaves the spade
	const float ASIDE = 1.13f;						///< and it goes so far to the left of where he looks

	unsigned int scatter( unsigned int a, unsigned int b )
	{
		unsigned int h = a * 2654435761u ^ (b + 0x9e3779b9u) * 2246822519u;
		h ^= h >> 15;
		h *= 2654435761u;
		return h ^ (h >> 13);
	}
}

void UADigDraw_shape( const Object *trench, RenderObjClass *model )
{
	Matrix3D ring[UADIG_RINGS];
	UADigShape shape;
	shape.ring = ring;
	const HTreeClass *tree = model ? model->Get_HTree() : nullptr;
	if (!tree || !UADig_shape(trench, &shape))
		return;
	Matrix3D back;
	model->Get_Transform().Get_Orthogonal_Inverse(back);
	const Int bones = model->Get_Num_Bones();
	for (Int i = 1; i < bones; ++i)
	{
		const char *name = model->Get_Bone_Name(i);
		if (!name || !name[0])
			continue;
		Int at = 0;
		Bool hidden = FALSE;
		if (name[0] == 'C')
		{
			const Int end = name[1] == 'B' ? 1 : 0;
			at = end ? UADIG_RINGS - 1 : 0;
			hidden = !shape.open[end];
		}
		else
		{
			at = max(0, min(UADIG_RINGS - 1, atoi(name + 1)));
			// the things of the men: some of them are missing, none stands there before the wall is up
			hidden = name[0] == 'P' && (scatter((unsigned int)shape.number, (unsigned int)i) % 100 < 38 || shape.grown[at] < 0.85f);
		}
		Matrix3D wanted, change;
		Matrix3D::Multiply(back, ring[at], &wanted);
		if (hidden)
			wanted.Adjust_Z_Translation(UNDER);
		// a change is laid upon the place that the bone has in the model: a step along Y
		float rest = 0.0f;
		if (name[0] == 'C')
			rest = name[1] == 'B' ? 30.0f : -30.0f;
		else
			rest = (at - (UADIG_RINGS - 1) / 2) * 3.75f;
		Matrix3D off(1);
		off.Set_Translation(Vector3(0.0f, -rest, 0.0f));
		Matrix3D::Multiply(off, wanted, &change);
		if (!model->Is_Bone_Captured(i))
			model->Capture_Bone(i);
		model->Control_Bone(i, change);
	}
}

void UADigDraw_throw( const Object *man, float before, float frame )
{
	if (!man || !(before < THROWS && frame >= THROWS) || UADig_left(man) <= 0)
		return;
	const Coord3D *at = man->getPosition();
	const float turn = man->getOrientation(), c = cosf(turn + ASIDE), s = sinf(turn + ASIDE);
	const unsigned int seed = (unsigned int)man->getID() * 131u + TheGameLogic->getFrame();
	const float from[3] = { at->x + c * 4.5f, at->y + s * 4.5f, at->z + 5.0f };
	for (unsigned int i = 0; i < 26; ++i)
	{
		const unsigned int h = scatter(seed, i), g = scatter(h, i + 77);
		const float wide = ((h & 255) / 255.0f - 0.5f) * 0.9f, fast = 13.0f + 15.0f * (h >> 8 & 255) / 255.0f, up = 17.0f + 13.0f * (h >> 16 & 255) / 255.0f;
		const float cw = c - s * wide, sw = s + c * wide;
		const float place[3] = { from[0] + ((g & 15) - 7.5f) * 0.12f, from[1] + ((g >> 4 & 15) - 7.5f) * 0.12f, from[2] + (g >> 8 & 15) * 0.12f };
		const float speed[3] = { cw * fast, sw * fast, up };
		UARuts_throw(place, speed, 0.34f + 0.95f * powf((g >> 12 & 255) / 255.0f, 3.0f), g);
	}
}
