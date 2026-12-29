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

#include <vector>

class DamageInfoInput;
class Object;

/// a solid thing seen from above; obj null = scenery that is only drawn, minor -1 = round
struct UACoverWall { const Object *obj; Coord3D at; Real major, minor, c, s, reach; Bool machine; Real height; Int stuff; };
/// what it is made of, for the bullets that end in it
enum { UASTUFF_STONE, UASTUFF_METAL, UASTUFF_WOOD, UASTUFF_STRAW };

const Bool UACOVER_ON = TRUE;					///< FALSE: infantry behaves as before, nothing else has to be changed
enum { UACOVER_LESS = 40 };						///< percent; smoke and trenches are better and do not add up with it

// ---- game logic
void UACover_newGame();											///< the map file is loaded: its cars, fences and rocks are only drawn, here they count
void UACover_logicUpdate();
void UACover_broken( const Coord3D& at, Int side );		///< a fence of the map is down: its half at +y (1), at -y (-1) or all of it (0), seen from the model; UABreak.h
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

// ---- for UAHide and UATactics
void UACover_scenery( const Coord3D& at, Real reach, std::vector<UACoverWall>& out );		///< of these only the things of the map itself: no objects
void UACover_walls( const Coord3D *at, Real reach, std::vector<UACoverWall>& out );		///< all that can hide a man near there; at null = on the whole map
/// sends him behind one of the walls, as near as possible to a place, away from a point where the enemy is; FALSE = there is none, he stays
Bool UACover_send( Object *man, const Coord3D& foe, const Coord3D& near_, Real reach, const std::vector<UACoverWall>& walls );
Bool UACover_isSent( const Object *man );							///< he is still on his way there
Bool UACover_hitLately( const Object *man, Int frames );		///< there was fire on him or beside him

// ---- drawing only
Bool UACover_kneels( const Object *obj );						///< he is at his place and there was fire not long ago
/// how he fights from his place. side: 1 = he comes out on his left, -1 = on his right, 0 = he rises and fires over the top.
/// in, out: how far along the wall (to his left) he is drawn while he hides and while he fires; x, y: the way to the enemy
struct UACoverPeek { Int side; Real in, out, x, y; };
Bool UACover_peek( const Object *obj, UACoverPeek *how );		///< FALSE = he has no edge there, or there was no fire for long
/// a bullet meant for the man there ends in what he stands behind, near the edge where he comes out. u, v: 0..1, where. FALSE = nobody there in cover
struct UACoverStop { Coord3D at; Real x, y; Int stuff; };		///< x, y: out of the face
Bool UACover_stop( const Coord3D& man, Real u, Real v, UACoverStop *out );

// ---- self-test
void UACover_test( Bool on );
void UACover_print();
