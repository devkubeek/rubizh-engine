// UA build, Rubizh map: how infantry gets into machines and in and out of the trench it dug. A man counts as inside from the moment the rules take
// him in, as always; the picture shows him run round the hull to the door and climb in, and the carrier waits for that. Into a trench he jumps from
// the parapet, out of it he climbs over the edge in the time the rules give him for it, and who only crosses a trench leaps over it.
// Game logic: UABoard_enters, UABoard_speed. All else is drawing. The clips _HOP _CLO _STU and the way of the body in them: tools/boarding/moves.py,
// the numbers there and at the top of UABoard.cpp belong together.
#pragma once

#include "Common/GameType.h"
#include "GameLogic/UABlast.h"
#include "Lib/BaseType.h"

class Matrix3D;
class Object;

void UABoard_clear();																				///< another map

// ---- game logic
void UABoard_enters( const Object *man, const Object *carrier );			///< he is taken in now and still stands outside
void UABoard_leaves( const Object *man, const Object *carrier );			///< he gets out now: the carrier stands until he is clear of it
UnsignedInt UABoard_between( const Object *carrier, UnsignedInt frames );	///< frames between two men who get out; a carrier with a door needs more, else they stand in each other
Real UABoard_speed( const Object *obj );										///< share of the normal speed: a carrier waits until everybody is in

void UABoard_place( const Object *carrier, UnsignedInt left, Coord3D *from, Coord3D *at );	///< from where and to where he goes who gets out while so many are still inside

// ---- drawing only
void UABoard_soften( const Object *man, Matrix3D *mtx, Bool hidden );	///< last of all: no jump and no corner in his way
Bool UABoard_shows( const Object *man, Matrix3D *mtx );			///< he is inside for the rules, but still on his way to the door: there he is drawn
Bool UABoard_open( const Object *carrier );									///< its doors stay open; the logic asks too: such a carrier does not make way for others
void UABoard_drops( const Object *man );										///< he jumps down from the sill now
Real UABoard_height( const Object *man, Real sill );				///< of the man who jumps down; 0 = he has landed
void UABoard_trench( const Object *man, Matrix3D *mtx );		///< in, out and across a dug trench
UAPose UABoard_pose( const Object *man, Real *rate );

const Real UABOARD_OUT = 1.2f;															///< height he jumps down from; more would lift his head over the roof
const Real UABOARD_SILL = 2.6f;															///< of a carrier with doors that swing to the sides, whatever its bone says; a ramp has its own height
