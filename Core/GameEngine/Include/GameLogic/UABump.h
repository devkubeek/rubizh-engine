// UA build, Rubizh map: what the wheels and tracks of a machine feel although the ground of the game is flat there: the craters that
// explosions leave, and dug trenches. Only the picture asks for it: it never changes where a machine is or how fast it drives.
// All numbers: the top of UABump.cpp.
#pragma once

#include "Lib/BaseType.h"

void UABump_clear();														///< another map
/// a mark that burnt ground gets; type as in Scorches: shadows and blood are no holes
void UABump_scorch( Real x, Real y, Real radius, Int type );
/// a crater as it is drawn: radius of the hole, how long it is there (0 = always)
void UABump_hole( Real x, Real y, Real hole, Real seconds );
/// what is to be added to the height of the ground: below 0 in a hole, a little above it on its rim
Real UABump_height( Real x, Real y );
