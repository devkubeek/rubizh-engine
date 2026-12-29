// UA build, Rubizh map: what helps and what hurts the selected machine or group at this moment, a row of signs above the bar.
// Green = helps, red = hurts; the words and the real numbers stand under the mouse. Drawing only: everything is asked, nothing is changed.
#pragma once

#include "Lib/BaseType.h"

struct IRegion2D;
class Object;
class Weapon;

/// once a picture, from the left end of the row. TRUE = something was drawn, all of it lies in out
Bool UAEffects_draw( const IRegion2D& row, IRegion2D *out );

/// what passing effects do to the numbers beside the portrait
struct UAShotChange { Int normal, more, rate; };		///< damage of one shot without them, what they add or take (all of it: cannot fire), rate of fire in percent
UAShotChange UAEffects_shot( const Object *obj, const Weapon *gun );
Real UAEffects_taken( const Object *obj );				///< share of a hit that they let through, 1 = no change

/// self-test: the signs of the selection in words
void UAEffects_print();
