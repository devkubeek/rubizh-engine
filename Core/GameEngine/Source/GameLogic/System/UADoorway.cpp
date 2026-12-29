// UA build: men at the rear doors of a troop carrier, see UADoorway.h.

#include "PreRTS.h"

#include "Common/GameUtility.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/UABoard.h"
#include "GameLogic/UADoorway.h"
#include "GameLogic/UAMenSize.h"

namespace
{
	const Real OUTSIDE = 0.8f;							///< so far behind the opening he is seen
	const Real SILL = 0.8f, GROUND = 5.2f;			///< to here he stands on the sill, then he comes down the ramp
	const Real UPRIGHT = 10.0f;						///< from here on he runs as always
	const Real ASIDE = 14.0f;							///< from the middle line of the carrier; further off he does not use the doors
	const Real OPENING = 0.4f;							///< so near to the middle of the opening everybody is drawn when he comes into sight
	const Real NEAR_HULL = 9.0f;						///< who gets in bends so far before it
	const UnsignedInt LONGEST = 4 * LOGICFRAMES_PER_SECOND;

	struct Way { ObjectID carrier; UnsignedInt since; Bool bent, dropped; };		///< dropped: he has jumped down, once
	std::map<ObjectID, Way> s_ways;				///< few: only who gets in or out now

	/// the opening in the frame of the carrier, and the man too
	Bool places( const Object *carrier, const Matrix3D& man, Coord3D *door, Vector3 *at )
	{
		const Drawable *draw = carrier->getDrawable();
		if (!draw || carrier->isEffectivelyDead() || draw->getPristineBonePositions("UADOOR", 0, door, nullptr, 1) != 1)
			return FALSE;
		door->scale(UADrawn_size(carrier));		// where it is seen
		Matrix3D::Inverse_Transform_Vector(*draw->getTransformMatrix(), man.Get_Translation(), at);
		return TRUE;
	}
}

void UADoorway_clear()
{
	s_ways.clear();
}

void UADoorway_left( const Object *man, const Object *carrier )
{
	UABoard_leaves(man, carrier);
	if (man->isKindOf(KINDOF_INFANTRY) && carrier->isKindOf(KINDOF_VEHICLE) && !carrier->isKindOf(KINDOF_AIRCRAFT))
	{
		const Way w = { carrier->getID(), TheGameLogic->getFrame(), TRUE, FALSE };
		s_ways[man->getID()] = w;
	}
}

Bool UADoorway_draw( const Object *man, Matrix3D *mtx )
{
	if (!man || !man->isKindOf(KINDOF_INFANTRY) || man->isEffectivelyDead())
		return FALSE;
	Coord3D door;
	Vector3 at;
	const std::map<ObjectID, Way>::iterator it = s_ways.find(man->getID());
	if (it != s_ways.end() && it->second.since != 0)
	{
		const Object *carrier = TheGameLogic->findObjectByID(it->second.carrier);
		if (carrier && TheGameLogic->getFrame() - it->second.since < LONGEST && places(carrier, *mtx, &door, &at) && (fabsf(at.Y) < ASIDE || fabsf(door.y) > 3.0f))
		{
			const Bool beside = fabsf(door.y) > 3.0f;									// a door in the side
			const Real out = beside ? fabsf(at.Y) - fabsf(door.y) : door.x - at.X, off = beside ? at.X - door.x : at.Y;
			if (out < UPRIGHT)
			{
				if (door.z > 2.0f)					// a ramp
				{
					const Real on = out < SILL ? 1.0f : max(0.0f, (GROUND - out) / (GROUND - SILL));
					mtx->Adjust_Z_Translation(door.z * on);
				}
				else
				{
					if (out >= SILL && !it->second.dropped)
					{
						UABoard_drops(man);
						it->second.dropped = TRUE;
					}
					mtx->Adjust_Z_Translation(UABoard_height(man, door.z < -0.5f ? -0.6f * door.z : UABOARD_OUT));
				}
				const Real least = OPENING + 0.6f * max(0.0f, out - OUTSIDE);		// the way is searched in large squares, it may cut the corner of the hull
				if (fabsf(off) > least)
				{
					const Matrix3D *hull = carrier->getDrawable()->getTransformMatrix();
					const Vector3 aside = (beside ? hull->Get_X_Vector() : hull->Get_Y_Vector()) * ((off > 0.0f ? least : -least) - off);
					mtx->Set_Translation(mtx->Get_Translation() + aside);
				}
				return out < OUTSIDE;
			}
		}
		s_ways.erase(it);
		return FALSE;
	}

	// who gets in: bent before the hull, and never seen in it
	AIUpdateInterface *ai = const_cast<Object *>(man)->getAI();		// only asked
	const Object *carrier = ai ? ai->getEnterTarget() : nullptr;
	Bool bent = FALSE, inside = FALSE;
	if (carrier && !man->getContainedBy() && carrier->isKindOf(KINDOF_VEHICLE) && places(carrier, *mtx, &door, &at))
	{
		const Real beside = fabsf(at.Y) - 5.0f, before = fabsf(at.X) - (fabsf(door.y) > 3.0f ? 17.0f : -door.x);		// door.x < 0; the hull is as long to both sides
		bent = beside < NEAR_HULL && before < NEAR_HULL;
		inside = beside < 0.0f && before < 0.0f;
	}
	if (bent)
	{
		const Way w = { carrier->getID(), 0, TRUE, FALSE };
		s_ways[man->getID()] = w;
	}
	else if (it != s_ways.end())
		s_ways.erase(it);
	return inside;
}

Bool UADoorway_bent( const Object *man )
{
	return man && !s_ways.empty() && s_ways.count(man->getID()) != 0;
}
