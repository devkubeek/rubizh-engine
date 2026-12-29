// UA build: men at the rear doors of a troop carrier. Only drawing: inside the hull nobody is seen, in the opening he stands bent on its sill,
// on the ground he straightens up. Carriers with a bone UADOOR in the middle of the opening, on its sill (tools/baselife/doors.py).
#pragma once

#include "Lib/BaseType.h"

class Matrix3D;
class Object;

void UADoorway_clear();															///< another map
void UADoorway_left( const Object *man, const Object *carrier );	///< he has just got out
/// lifts him to the sill; TRUE = he is still inside and must not be drawn
Bool UADoorway_draw( const Object *man, Matrix3D *mtx );
Bool UADoorway_bent( const Object *man );									///< as UADoorway_draw found him last
