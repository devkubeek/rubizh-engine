// UA build, Rubizh map: the glyph «Тримати рубіж!» covers the whole base, and everybody is warned of a superweapon (UABaseHold.cpp).
// The map script hears the button and holds the forts of the lanes; from here on all that stands in the base is held too.
#pragma once

#include <vector>
#include "Lib/BaseType.h"

class DamageInfoInput;
class Object;
class SpecialPowerTemplate;

/// a superweapon on its way. The same on every computer.
struct UAStrike
{
	Coord3D at;
	Real radius;
	UnsignedInt launched, hits, ends;		///< frames; hits = the first blow
	Int side;								///< who fired: 1 West, 2 East
	Int base;								///< whose base it goes to, 0 = none
	ObjectID aircraft = INVALID_ID;			///< no superweapon but a strike from the air: the blow is off once this one is shot down
	Bool heavy = FALSE;							///< missiles or a beam: breaks a bridge. Not drones, not a strike from the air
	Int card = -1;									///< a card of the levels (UALevels.h) or a good of UAStrong.h, no superweapon
};

const UnsignedInt UABASEHOLD_FRAMES = 8 * LOGICFRAMES_PER_SECOND;		///< as long as the steel screens stand (tools/glyph/shields.py) and the auras live

void UABaseHold_logicUpdate();														///< once per logic frame
Real UABaseHold_share( const Object *victim, const DamageInfoInput& in );			///< the part of a hit that comes through: 1 = all of it
void UABaseHold_launched( const Object *from, const SpecialPowerTemplate *power, const Coord3D *at );	///< a power was used
void UABaseHold_warn( const Object *from, const Coord3D& at, Real radius, ObjectID aircraft, UnsignedInt frames, Int card = -1 );	///< circle and countdown for a strike from the air
void UABaseHold_callOff( ObjectID aircraft );
UnsignedInt UABaseHold_beamWait( const Object *from );								///< frames that the beam from orbit waits, so that there is time to answer
const std::vector<UAStrike>& UABaseHold_strikes();
Int UABaseHold_holds( const Object *obj );											///< frames that the screens still cover this building, 0 = they do not
Int UABaseHold_framesLeft( Int side );												///< how long the screens of this side still stand
