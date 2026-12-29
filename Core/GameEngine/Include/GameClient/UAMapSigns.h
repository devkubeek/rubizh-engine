// UA build: the signs of the small map for other maps too, the command tablet above all. Painted and drawn by UARadarSigns.cpp.
#pragma once

#include "Common/GameType.h"

class Object;
struct UAPlace;

enum { UAMAPSIGNS_MOST = 24 };			///< there are fewer
/// finer than UATroop: lorries, air defence and helicopters have signs of their own. 0 .. UAMAPSIGNS_MOST - 1; troop as UABars_troopOf() gives it
Int UAMapSigns_of( const Object *obj, Int troop );
Int UAMapSigns_group( Int sign, Int count );		///< several soldiers have another sign than one
/// (x, y) is the middle, size in pixels
void UAMapSigns_draw( Int sign, Int x, Int y, Int size, Color color );
/// what infantry captures: a blue plate for the West, a red one for the East, a grey one while it is nobody's
void UAMapSigns_place( const UAPlace& place, Int x, Int y, Int size );

/// the names of the places on the Rubizh map; captured: it has a sign of its own (UAPlaces.h)
/// brief: for the small map, a second word goes below; there it stands at sx, sy (0: at x, y), align -1: they begin at sx
struct UAPlaceName { Real x, y; const WideChar *name, *brief; Bool captured; Real sx, sy; Int align; };
Int UATabletFront_names( const UAPlaceName **out );
