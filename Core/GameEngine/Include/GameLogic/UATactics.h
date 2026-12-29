// UA build, Rubizh map: how a squad of infantry fights. The player chooses one of three ways, the squad does the rest:
//   HOLD      they take cover in an arc against the enemy, wait and open fire together, and never run after anybody
//   CAREFUL   the usual one. An advance (attack on the move) under the eyes of the enemy goes by bounds: one half fires, the other runs to the
//             next cover, then they change. Without an enemy they go on in a wedge
//   ASSAULT   with a target: one half is the base of fire, the other goes round it and strikes from the flank or from behind. Two groups of the
//             player selected at once: the nearer one fires, the other one goes round. The side with more cover is taken, or the one he drags to
// It gives no bonus to damage, health or speed: it only chooses places. Any order of the player ends it for that man at once.
// Bots use the same: an assault on a tank near a strong group, HOLD for men who stand idle before an enemy.
// Game logic, the same on every computer: orders come as MSG_UA_SHOP, no random numbers. Not saved: after loading everybody is CAREFUL.
#pragma once

#include "Lib/BaseType.h"
#include "Common/GameType.h"

#include <vector>

class AIGroup;
class Object;
class Player;
class Xfer;

enum UATactic { UATACTIC_NONE = -1, UATACTIC_HOLD, UATACTIC_CAREFUL, UATACTIC_ASSAULT, UATACTIC_KINDS };
enum { UATACTIC_ORDER = 1080 };											///< number of the good in MSG_UA_SHOP, plus the kind, see UAShop.h

// ---- game logic
void UATactics_logicUpdate();
void UATactics_xfer( Xfer *xfer );
/// at = the place, target may be INVALID_ID; side: 0 = the squad chooses, 1 = round the left, -1 = round the right as seen from the squad
void UATactics_order( Player *player, AIGroup *group, Int kind, ObjectID target, const Coord3D& at, Int side );
Real UATactics_reach( const Object *obj, Real range );		///< how far he looks for a target by himself
Real UATactics_speed( const Object *obj );								///< keeps the wedge together on the way

// ---- questions, they change nothing
Bool UATactics_on();
Bool UATactics_fits( const Object *obj );								///< infantry that can be led like this
Int UATactics_of( const Object *obj );										///< UATactic; NONE = not for him
Bool UATactics_busy( ObjectID unit );										///< a bot gives him no other order now
/// the two ways round a target from here, for the picture; the points include the start
void UATactics_ways( const Coord3D& from, const Coord3D& target, Int side, std::vector<Coord3D>& way );
Int UATactics_bestSide( const Coord3D& from, const Coord3D& target );

// ---- self-test
void UATactics_print();
