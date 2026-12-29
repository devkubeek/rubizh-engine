// UA build, Rubizh map: the places that infantry captures (oil derrick, old radar, old gun, workshop) as the player knows them:
// whose they are, who is capturing them now, how much of it is done (UAPlaces.cpp). It only reads the match, nothing here changes it.
// The fog is respected: an owner that nobody of his side has seen stays unknown, only who loses a place knows it at once. The map
// itself tells everybody about the radar, the gun and the workshop, so those are known at once too.
// Shown by UAFlags (cloth on a pole), UARadarSigns (small map), UABars (plate with the time), UATip (words under the pointer).
#pragma once

#include "Common/GameType.h"
#include "Common/UnicodeString.h"

class Object;
class Player;

enum UAPlaceKind { UAPLACE_OIL, UAPLACE_RADAR, UAPLACE_GUN, UAPLACE_SHOP, UAPLACE_OTHER, UAPLACE_KINDS, UAPLACE_NONE = -1 };
Int UAPlaces_kind( const Object *obj );

/// a place as the player at the screen knows it. Sides: 1 West, 2 East, 0 nobody
struct UAPlace
{
	ObjectID id;
	Int kind;
	Coord3D at;
	Real angle, reach;						///< where it looks, half of its width
	const Player *owner;					///< nullptr = nobody
	Int holder, taker;						///< sides
	Real done;										///< of the capture, 0..1
	Bool own;											///< his alone, not only of his side
};
enum { UAPLACES_MOST = 16 };
Int UAPlaces_all( const UAPlace **out );				///< always in the same order, a new one comes last
const Object *UAPlaces_inFog( const Coord3D& ground );	///< the place there that he has seen before and does not see now, or nullptr
const Player *UAPlaces_owner( const Object *place );	///< as he knows it, nullptr = nobody

/// a capture that he may see, also of an ordinary building
struct UACapture { Coord3D at; Int holder, taker, left; Real done; };	// left: seconds
Int UAPlaces_captures( const UACapture **out );
UnicodeString UAPlaces_words( const UACapture& c );

// from the game logic, on every computer alike
void UAPlaces_capturing( const Object *target, const Object *man, UnsignedInt left, UnsignedInt total );	///< every frame of the work
void UAPlaces_captured( const Object *obj, const Player *from, const Player *to );
void UAPlaces_logicUpdate();
Bool UAPlaces_warns( const Object *obj );		///< the warning about it has words of its own
void UAPlaces_dump();											///< self-test
