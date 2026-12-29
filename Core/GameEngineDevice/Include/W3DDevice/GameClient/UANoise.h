// UA build: the minimap without a radar (UANoise.cpp): interference as on a lost screen, the cause and what to do about it.
#pragma once

#include "Lib/BaseType.h"

class Image;

/// after the map, or in its place; ul and lr are the corners of the map on the screen, terrain is its ground without troops
void UANoise_draw( const Image *terrain, const ICoord2D& ul, const ICoord2D& lr, Bool hasRadar );
