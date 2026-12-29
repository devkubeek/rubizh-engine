// UA build, Rubizh map: the way of an aircraft to its strike, see UAApproach.h.
// Until 28 Dec 2026 bombers came from the far edge of the map (20 to 45 s) and others all the way from the base, so nothing that moves was ever hit.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/UAApproach.h"

namespace
{
	const UnsignedInt HAZE = LOGICFRAMES_PER_SECOND;			///< frames until it is seen clearly
	Real s_seconds = 0.0f;															///< 0 = the rules decide. Only set while one order is carried out
	Real s_closer = 0.0f, s_health = 1.0f;
}

UAApproach::UAApproach( Real seconds, Real closer, Real health ) { s_seconds = seconds; s_closer = closer; s_health = health; }
UAApproach::~UAApproach() { s_seconds = s_closer = 0.0f; s_health = 1.0f; }

Real UAApproach_opens( Real rules ) { return s_closer > 0.0f ? s_closer : rules; }

Bool UAApproach_start( const Coord3D& place, Real reach, Real speed, Coord3D *start )
{
	if (s_seconds <= 0.0f || speed <= 0.0f)
		return FALSE;
	// The camera looks north from the south of what it shows: from there an aircraft enters the picture from below and is never seen to appear.
	start->x = place.x;
	start->y = place.y - reach - speed * s_seconds * LOGICFRAMES_PER_SECOND;
	return TRUE;
}

Real UAApproach_skip( Real way, Real speed, Real seconds ) { return max(0.0f, way - speed * seconds); }

void UAApproach_appear( Object *flier )
{
	if (Drawable *draw = flier ? flier->getDrawable() : nullptr)
		draw->fadeIn(HAZE);
}

void UAApproach_weaken( Object *flier )
{
	BodyModuleInterface *body = flier ? flier->getBodyModule() : nullptr;
	if (body && s_health < 1.0f)
		body->setMaxHealth(body->getMaxHealth() * s_health, FULLY_HEAL);
}
