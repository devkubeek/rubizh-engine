// UA build, Rubizh map: machines in ambush. The order HOLD (key R, the same as for infantry, see UATactics.h) given to tanks and other fighting
// machines on the ground. It lasts until R is pressed again, also over later orders: wherever the machine stops, it waits in ambush again.
//  1. PLACE. It needs growth around the hull: bushes, reed, trees (UASight_growth). Without it the machine drives to the nearest thicket within
//     UAAMBUSH_LOOK. On the way it goes slowly between the trees and breaks only those under the hull, so its cover stays.
//  2. HIDDEN. Once it has stood for a second the other side sees neither the machine nor a target for its guns, while it itself looks out
//     through UAAMBUSH_LANE of growth.
//  3. FIRE. It holds its fire until a machine comes well within its range, soldiers only from near; after a hit it answers at once. Machines are
//     its first choice. It never runs after anybody. The first hit on a machine does UAAMBUSH_FIRST percent.
//  4. THE ANSWER of the enemy: the victims see the direction (UAHitFrom); a machine finds it from UAAMBUSH_CLOSE, soldiers from
//     UAAMBUSH_CLOSE_MEN, drones, aircraft and watch towers from as far as they see; and after UAAMBUSH_BURST of fire its flashes give it away until
//     it has kept quiet for UAAMBUSH_QUIET or has moved to another thicket.
// Machines of bots that stand idle in the growth do the same without an order.
// Game logic, the same on every computer, no random numbers. Not saved: after loading the order has to be given again.
#pragma once

#include "Lib/BaseType.h"
#include "Common/GameType.h"

#include <vector>

class Object;
class Player;
class Xfer;

enum { UAAMBUSH_FIRST = 150, UAAMBUSH_LANE = 70 };							///< percent; world units
const Real UAAMBUSH_LOOK = 160.0f, UAAMBUSH_CLOSE = 60.0f, UAAMBUSH_CLOSE_MEN = 90.0f;
const Int UAAMBUSH_BURST = 6 * LOGICFRAMES_PER_SECOND, UAAMBUSH_QUIET = 6 * LOGICFRAMES_PER_SECOND;

enum UAAmbushState { UAAMBUSH_NONE, UAAMBUSH_OPEN, UAAMBUSH_GOES, UAAMBUSH_SEEN, UAAMBUSH_HIDDEN };	///< OPEN: it stands without growth around it

// ---- game logic
void UAAmbush_logicUpdate();
void UAAmbush_xfer( Xfer *xfer );
void UAAmbush_order( Player *player, const std::vector<ObjectID>& units, Bool hold, Bool turns );	///< turns = a second HOLD ends it
Real UAAmbush_reach( const Object *obj, Real range );				///< how far it looks for a target by itself
Real UAAmbush_speed( const Object *obj );										///< slowly between the trees
Real UAAmbush_treeReach( const Object *obj, Real reach );		///< which trees fall under it; the picture (W3DTreeBuffer) asks the same
Real UAAmbush_damage( const Object *source, const Object *victim, Real amount );
void UAAmbush_struck( const Object *source, const Object *victim );

// ---- questions, they change nothing
Bool UAAmbush_fits( const Object *obj );
Bool UAAmbush_holds( const Object *obj );										///< it has the order
UAAmbushState UAAmbush_state( const Object *obj );
Bool UAAmbush_hidden( const Object *obj );
Int UAAmbush_lane( const Object *viewer );									///< so much growth around it does not close its view
Bool UAAmbush_picks( const Object *obj );										///< it chooses machines before soldiers

// ---- self-test
void UAAmbush_print();
