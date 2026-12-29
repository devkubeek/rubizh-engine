// UA build, Rubizh map: four soldiers of the Ukrainian barracks with work of their own. The numbers of their guns stand in the rules
// (tools/infantry4), what they can do besides stands here.
//   UA_Sniper  hidden while she stands still in a wood or on a height; seen for a while after each shot
//   UA_Recon   two scouts, hidden until they shoot; standing still they mark one target for artillery, mortars and small drones
//   UA_SSO     hidden until he shoots, takes trenches of the map twice as fast (buildings: the rules)
//   UA_Sapper  lays mines against vehicles, clears those of the enemy, blows up a crossing
// Who comes close, and every drone of the enemy over them, finds the hidden ones.
// Not saved: after loading a sapper has his mines ready and the marks are set again within a second.
#pragma once

#include "Lib/BaseType.h"

#include <vector>

class AIGroup;
class DamageInfoInput;
class Object;
class Player;

enum { UASPEC_MINE = 1070, UASPEC_CHARGE = 1071 };									///< numbers of the goods in MSG_UA_SHOP, see UAShop.h
enum { UASPEC_MINES = 6, UASPEC_MINES_ALL = 18, UASPEC_PRICE = 1000, UASPEC_FUSE = 10, UASPEC_MORE = 20 };	///< mines of one sapper and of one player; charge: dollars, seconds; percent for the marked one
const UnsignedInt UASPEC_MINE_EVERY = 20 * LOGICFRAMES_PER_SECOND, UASPEC_CHARGE_EVERY = 240 * LOGICFRAMES_PER_SECOND;

// ---- game logic, the same on every computer
void UASpecOps_logicUpdate();
void UASpecOps_order( Player *player, AIGroup *group, Int what );
Real UASpecOps_damage( const Object *victim, const DamageInfoInput& in, Real amount );		///< more for a target of the scouts
Bool UASpecOps_passesMine( const Object *mine, const Object *who );			///< it does not go off under him

// ---- questions, they change nothing
Bool UASpecOps_on();
Bool UASpecOps_isSSO( const Object *obj );
Bool UASpecOps_isPrecious( const Object *obj );													///< one of the four: not for the seat of an empty machine when a bot chooses
Bool UASpecOps_covered( const Object *sniper );													///< the place hides her
struct UASpecMark { ObjectID target, scout; Int side; UnsignedInt until; };
const std::vector<UASpecMark>& UASpecOps_marks();												///< what the scouts of both sides have marked
Int UASpecOps_markedBy( const Object *obj );														///< side whose scouts have marked it, 0 = none
Int UASpecOps_minesReady( const Object *sapper, Int *left );						///< 1 = he can lay one now; left: frames until then, or mines he still may lay
Bool UASpecOps_atCrossing( const Object *sapper );											///< he stands beside a bridge or pontoon that can be blown up
Int UASpecOps_chargeWait( const Player *player );												///< frames until he may blow up a crossing again
