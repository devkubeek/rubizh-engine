// UA build, Rubizh map: the pontoon bridge of the shop. A side lays it wherever both banks of the river let vehicles up, in twenty
// seconds. It stands until somebody shoots it to pieces, and then everybody on it goes down with it. Whoever comes first
// drives over it, the enemy too, but a side that has never seen it does not know the way.
// Buying and price go through UAShop.h. Game logic, the same on every computer.
#pragma once

#include "Common/GameCommon.h"
#include "Lib/BaseType.h"

class Object;
class Player;

/// a crossing that fits: both ends lie on ground vehicles can use, West first
struct UAPontoonLine
{
	Real wx, wy, ex, ey;
	Int size;							///< which of the objects of the mod, 0 = the shortest
};
const UnsignedInt UAPONTOON_LAYING = 20 * LOGICFRAMES_PER_SECOND;		///< from the click until one can drive over it
enum UAPontoonResult { UAPONTOON_DONE, UAPONTOON_FAR, UAPONTOON_BANK, UAPONTOON_TAKEN, UAPONTOON_SECOND };

void UAPontoon_logicUpdate();
UAPontoonResult UAPontoon_lay( Player *player, const Coord3D& where );	///< UAPONTOON_DONE = it is on its way and must be paid
UnsignedInt UAPontoon_readyAt();																				///< frame: none in the first minutes of a match

Bool UAPontoon_has( Int side );																					///< one is there or on its way, a side has one at a time
Bool UAPontoon_is( const Object *obj );
Int UAPontoon_left( const Object *obj );																///< frames until one can drive over it, 0 = ready or no pontoon
Real UAPontoon_speed( const Object *obj );															///< 1 = this one is not on a pontoon

/// the shortest crossing at this point of the river or a little beside it; UAPONTOON_DONE = it fits. FAR: no river here, BANK: too steep or too wide, TAKEN: a bridge is in the way
UAPontoonResult UAPontoon_find( const Coord3D& where, UAPontoonLine& line );
/// does one fit across the river at this height of the map? middle: of the river, x = 0 without one
Bool UAPontoon_row( Real y, Coord3D& middle );
