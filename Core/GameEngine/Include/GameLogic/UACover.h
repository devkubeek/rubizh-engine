// UA build, Rubizh map: infantry under fire looks for cover by itself. A soldier who is hit, or whose neighbour is hit, runs to the nearest
// place where something solid stands between him and the shooter (a house, a wall, a parked or burnt machine, a tree, a free place in his
// small trench) and fires from there. In cover he takes UACOVER_LESS percent less from bullets, shells and rockets of that direction.
// An order of the player always comes first: only men who stand idle or have chosen their target themselves go, never farther than HOME from
// where the player left them, never out of a trench that they are taking. Bots do the same, also in the middle of an attack, and then go on.
// Game logic, the same on every computer: follows from the hits, no random numbers. Not saved: after loading they look again at the next hit.
// The one switch: UACOVER_ON. All other numbers: the top of UACover.cpp.
#pragma once

#include "Lib/BaseType.h"
#include "Common/GameType.h"

class DamageInfoInput;
class Object;

const Bool UACOVER_ON = TRUE;					///< FALSE: infantry behaves as before, nothing else has to be changed
enum { UACOVER_LESS = 20 };						///< percent; smoke and trenches are better and do not add up with it

// ---- game logic
void UACover_newGame();											///< the map file is loaded: its cars, fences and rocks are only drawn, here they count
void UACover_logicUpdate();
Real UACover_damage( const Object *victim, const DamageInfoInput& in, Real amount );	///< what comes through; the outermost but for the trench and the smoke
Real UACover_speed( const Object *obj );							///< share of the normal speed: he runs faster on the way to cover
Real UACover_reach( const Object *obj, Real range );	///< how far he looks for a target by himself: from cover only as far as he can shoot

// ---- questions, they change nothing
Bool UACover_holds( const Object *obj );							///< he is behind something now
Bool UACover_busy( ObjectID unit );										///< a bot leaves him alone for these seconds

// ---- for UARescue and UABlast
Bool UACover_free( const Object *obj );							///< nobody has told him to do what he does now
Bool UACover_open( const Object *man, const Coord3D& to );		///< dry level ground that he can reach in a straight line
Bool UACover_attackGoal( const Object *obj, Coord3D *goal );	///< a bot in the middle of an attack: where it goes
Bool UACover_place( const Object *man, const Object *from, Coord3D *to );		///< the nearest place that hides him from there
void UACover_forget( ObjectID unit );								///< he has something else to do

// ---- drawing only
Bool UACover_kneels( const Object *obj );						///< he is at his place and there was fire not long ago

// ---- self-test
void UACover_test( Bool on );
void UACover_print();
