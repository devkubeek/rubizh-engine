// UA build, Rubizh map: how infantry fights machines, and when it is not seen.
//  1. Soldiers who stand still behind something solid (a wreck, a wall, a haystack) are hidden from the other side while all who look come from
//     the far side of it. They are seen from the flank, from as near as UAHIDE_CLOSE, from the air and from towers, and for UAHIDE_SHOT after
//     a shot. In the woods the rule of UASight stays.
//  2. Tanks are strong in front: rockets of infantry do UAHIDE_FRONT percent there, and a single one takes
//     at most UAHIDE_FRONT_MOST percent of its health, else the heaviest ones won head-on without a loss; all of it from the side, UAHIDE_REAR from behind.
//  3. The first shot of a man who was hidden does UAHIDE_AMBUSH percent.
//  4. The fire of tanks on soldiers does UAHIDE_TANKS percent; cover (UACOVER_LESS) and trenches (UADIG_LESS) take their part of that.
//  5. Tracks cost a soldier UAHIDE_CRUSH percent of his health for each half a second under them, not his life at once. Measured in trial
//     battles: tanks drive at infantry on purpose, and before this rule every single man of 24 died that way, none by fire.
// Game logic, the same on every computer, no random numbers. Not saved: it is found again within a second.
#pragma once

#include "Lib/BaseType.h"
#include "Common/GameType.h"

class DamageInfoInput;
class Object;

enum { UAHIDE_FRONT = 20, UAHIDE_FRONT_MOST = 10, UAHIDE_REAR = 150, UAHIDE_AMBUSH = 150, UAHIDE_TANKS = 200, UAHIDE_CRUSH = 40 };		///< percent
const Real UAHIDE_CLOSE = 60.0f;
const Int UAHIDE_SHOT = 4 * LOGICFRAMES_PER_SECOND;

// ---- game logic
void UAHide_logicUpdate();
Real UAHide_damage( const Object *victim, const DamageInfoInput& in, Real amount );		///< the outermost but for the marks of the scouts
void UAHide_struck( const Object *victim, const DamageInfoInput& in );									///< such a hit was done: an ambush counts once

// ---- questions, they change nothing
Bool UAHide_from( const Object *man, Int player );							///< this player does not see him now: he is behind something
Bool UAHide_hidden( const Object *man );												///< nobody of the other side sees him there
Bool UAHide_isTank( const Object *obj );												///< a heavy machine: thick in front, dangerous for men in the open
Real UAHide_aspect( const Object *tank, const Coord3D& from );	///< cosine: 1 = right before its bow, -1 = behind it

// ---- self-test
void UAHide_test( Bool on );
void UAHide_print();
