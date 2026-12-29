// UA build: maps of the sandbox made from a number (UAMapGen.cpp). The same number and choices always give the same ground.
// The new map is written in the format of a .map file over the Rubizh map: its players, scripts, light and list of ground textures
// stay, ground, water, roads and all objects are new. So every rule of map.ini and every check of the map's name goes on working.
// Knows nothing of the engine: tools/sandbox/mapgen_test.cpp builds it alone and draws a plan.
#pragma once

#include <vector>

struct UAMapChoice
{
	unsigned number = 1;		///< 1 to 9999
	int size = 1;				///< 0 small, 1 middle, 2 large
	int river = 1;				///< 0 none, 1 yes
	int forest = 1;				///< 0 little, 1 some, 2 much
	int town = 1;				///< 0 none, 1 small, 2 large
	int hills = 1;				///< 0 flat, 1 some, 2 high

	bool operator==( const UAMapChoice& o ) const
	{
		return number == o.number && size == o.size && river == o.river && forest == o.forest && town == o.town && hills == o.hills;
	}
};

int UAMapGen_cells( int size );		///< side of the played square, 10 units each

void UAMapGen_plan( const UAMapChoice& choice, int side, std::vector<unsigned>& colours );	///< side x side colours 0xAARRGGBB seen from above, south first

/// "from" is the whole Rubizh map, not packed. FALSE = it could not be read
bool UAMapGen_make( const char *from, size_t length, const UAMapChoice& choice, std::vector<char>& out );
