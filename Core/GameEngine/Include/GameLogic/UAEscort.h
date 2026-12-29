// UA build, Rubizh map: small drones that fly with a machine, sold in the shop for every vehicle on the ground.
// A machine has UAESCORT_SLOTS places, a different drone in each. A drone that is shot down leaves its place empty, and all of them
// fall with their machine. SlavedUpdate flies them. What a machine has is read from the world, nothing of it is saved.
// A player has drones on UAESCORT_MACHINES machines at most, a bot too: the sky must stay readable and an army must not double for little money.
// Orders come as MSG_UA_SHOP: UAESCORT_ONE + kind for the machine itself, UAESCORT_ALL + kind for all of its owner's machines of the same type.
#pragma once

#include "Common/UnicodeString.h"

class Object;
class Player;
class ThingTemplate;

enum { UAESCORT_SCOUT, UAESCORT_GUARD, UAESCORT_ROCKET, UAESCORT_KINDS, UAESCORT_SLOTS = 2, UAESCORT_MACHINES = 6 };
enum { UAESCORT_ONE = 1030, UAESCORT_ALL = 1040 };		///< goods of UAShop.h, plus the kind

inline Bool UAEscort_is( Int good ) { return (good >= UAESCORT_ONE && good < UAESCORT_ONE + UAESCORT_KINDS) || (good >= UAESCORT_ALL && good < UAESCORT_ALL + UAESCORT_KINDS); }
inline Int UAEscort_kind( Int good ) { return good - (good >= UAESCORT_ALL ? UAESCORT_ALL : UAESCORT_ONE); }

// ---- game logic, the same on every computer
void UAEscort_order( Player *player, Int good, Object *machine );
void UAEscort_logicUpdate();									///< bots with money to spare buy some too
Int UAEscort_giveAll();												///< self-test: every machine of both sides gets its two drones for nothing; how many

// ---- questions, they change nothing
Bool UAEscort_fits( const Object *obj );			///< a machine that has places for them
Int UAEscort_has( const Object *machine );			///< a bit for each kind that flies with it
Bool UAEscort_takes( Int has, Int kind );			///< with these bits there is room for one more of this kind
Int UAEscort_same( const Player *player, const Object *machine, Int kind, Int *without );		///< his machines of this type, and how many of them can take the drone now
Int UAEscort_room( const Player *player );		///< how many more of his machines may get their first drone
Int UAEscort_price( Int kind );
const ThingTemplate *UAEscort_drone( const Player *player, Int kind );
UnicodeString UAEscort_name( Int kind );
UnicodeString UAEscort_words( Int kind );
