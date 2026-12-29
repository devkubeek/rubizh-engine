// UA build, Rubizh map: things beside the roads that hide infantry (UAHide.h): burnt machines, concrete, walls, hay. 11 places on each half
// of the map, mirrored, two things in each. They are ordinary objects of the rules, UA_Lane1 to UA_Lane8 (tools/tactics/tactics.py), made in the
// first second of a match; a mod without them has none. The engine moves each place to the nearest ground that is level, dry and free
// on both halves, never on a road.
// Game logic, the same on every computer, no random numbers. A saved game brings them along.
#pragma once

#include "Lib/BaseType.h"

#include <vector>

void UALaneCover_logicUpdate();
void UALaneCover_places( std::vector<Coord3D>& out );		///< the middles, for the map and the tests
void UALaneCover_print();
