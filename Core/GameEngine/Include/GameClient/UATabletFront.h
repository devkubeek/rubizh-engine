// UA build, Rubizh map: the front on the command tablet (UATabletFront.cpp): whose ground is where, the grey zone between, what changed hands
// just now, and every enemy building that the own side has seen. A picture on this computer only: it reads the match, the match never reads it,
// and it knows nothing that the own side has not seen. The colours are those of the minimap: West blue, East red.
#pragma once

#include "Lib/BaseType.h"

enum UATabletColour { UATABLET_WEST = 0x5b9bff, UATABLET_EAST = 0xff5a45 };

/// also while the tablet is closed: what is seen now is remembered
void UATabletFront_update();
/// the ground, over the picture of the map; unit = pixels of a 1920 x 1080 screen
void UATabletFront_draw( const IRegion2D& map, const Region3D& world, Real unit );
/// for the small map: a breath of colour and a thin line on both sides of the front
void UATabletFront_drawThin( const IRegion2D& map );
/// trenches and buildings, under the troops
void UATabletFront_drawPlaces( const IRegion2D& map, const Region3D& world, Real unit );
/// what the colours and signs mean, over this place
void UATabletFront_drawLegend( const IRegion2D& r, Real unit );
Int UATabletFront_side();		///< the side for which the tablet is drawn; who only watches sees it as the West
void UATabletFront_reset();
