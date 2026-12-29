// UA build, Rubizh map: while a building that shoots is being placed, rings on the ground show how far it will reach from there,
// before the click (UAPlaceReach.cpp). Everything comes from its weapons, so new numbers need no change here.
// Only a picture on this computer.
#pragma once

#include "Lib/BaseType.h"

class ThingTemplate;

struct UAPlaceRing
{
	enum What { GROUND, AIR, BOTH, DEAD };		///< who is hit inside the ring; DEAD: too close, nobody on the ground is hit
	What what;
	Real radius;
	Bool dashed;								///< only with men inside, and it is built empty
};

/// rings of the building at the pointer, the widest first. 0 = nothing is being placed or it does not shoot
enum { UAPLACE_RINGS = 3 };
Int UAPlaceReach_rings( UAPlaceRing out[UAPLACE_RINGS], Coord3D *at );
void UAPlaceReach_drawWords();					///< what each ring means, at the ring
