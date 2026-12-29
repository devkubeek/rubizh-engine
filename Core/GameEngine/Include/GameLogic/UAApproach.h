// UA build, Rubizh map: a strike from the air that was called for is there within seconds, wherever its place is on the map (UAApproach.cpp).
// Game logic, the same on every computer.
#pragma once

#include "Lib/BaseType.h"

class Object;

/// While one of these lives, the aircraft of a creation list (DeliverPayload) begin so many seconds before the point where they open,
/// not at the edge of the map. closer: they open so far from the place, 0 = as the rules say. health: the part of the health of the rules.
/// Both are there for the air defence at the place: it needs about two seconds to aim, so what opens 400 away can't be stopped by it.
class UAApproach
{
public:
	explicit UAApproach( Real seconds, Real closer = 0.0f, Real health = 1.0f );
	~UAApproach();
	UAApproach( const UAApproach& ) = delete;
	UAApproach& operator=( const UAApproach& ) = delete;
};

Real UAApproach_opens( Real rules );															///< how far from the place it opens
/// where such an aircraft begins: reach = it opens so far from the place, speed = units a frame. FALSE = as the rules say
Bool UAApproach_start( const Coord3D& place, Real reach, Real speed, Coord3D *start );
/// for aircraft on a path of their own: the part of the way that they have behind them when they appear
Real UAApproach_skip( Real way, Real speed, Real seconds );				///< speed = units a second
void UAApproach_appear( Object *flier );													///< it comes out of the haze. Only a picture
void UAApproach_weaken( Object *flier );													///< to the health of the UAApproach that lives
