// UA build: the command table of the main screen. It is a large lit screen with the map of a battle; the hangar round it is a place of UAHall.h
// (pictures UA_Table*, tools/menu/table). Here is what lives on it, and the things a player has put beside it.
#pragma once

#include "Lib/BaseType.h"
#include "WWMath/vector3.h"

struct UAHallView;

/// a place in the room of the table, in metres: x to the right, y away from the viewer, z up, 0 = the floor under the middle of the table
Vector3 uaTableAt( Real x, Real y, Real z );
Real uaTableMetre();
Real uaTableTurn();						///< how the table stands in the hangar, radians
const Real UATABLE_WIDE = 2.44f, UATABLE_DEEP = 1.78f, UATABLE_HIGH = 0.955f;

/// the lit map with everything that moves on it. It also marks the table in the depth: legs behind it are not seen
Bool uaTablePlain();
void uaTableMap( const UAHallView& view, Real seconds );
/// what stands about, drawn from pictures: before = in front of the soldiers (on the table), else behind them
void uaTableThings( const UAHallView& view, Int weather, Real cover, Int things, Bool before, Real seconds );
void uaTableRelease();
