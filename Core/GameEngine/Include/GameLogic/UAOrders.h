// UA build, Rubizh map: the order of an army, one of its own for five of the eight: a tractor for trophies, glide bombs, missiles from a cargo
// plane, rubbish balloons, a wall of drones. It is given in the shop, not at a building: buildings show only what concerns themselves
// (Kubeek, 27 Dec 2026). The power stays a module of a building in the rules (tools/super/sorties.py), which counts the time until the next order;
// price and flight are in UASorties.cpp and UATrophy.cpp. Bots use the module directly.
#pragma once

#include "Lib/BaseType.h"

class Player;
class SpecialPowerTemplate;
class UnicodeString;
enum UAShopState : int;

enum { UAORDER_FIRST = 1050, UAORDER_KINDS = 5 };				///< numbers of goods, see UAShop.h

inline Bool UAOrder_is( Int good ) { return good >= UAORDER_FIRST && good < UAORDER_FIRST + UAORDER_KINDS; }

Int UAOrder_of( const Player *player );									///< the good of his army, -1 = it has none
UAShopState UAOrder_state( const Player *player, Int good, Int *framesLeft );
void UAOrder_give( Player *player, Int good, const Coord3D& where );
Int UAOrder_price( Int good );
Real UAOrder_radius( Int good );
const SpecialPowerTemplate *UAOrder_power( Int good );
const char *UAOrder_picture( Int good );
const char *UAOrder_building( Int good );								///< it must stand
UnicodeString UAOrder_name( Int good );
UnicodeString UAOrder_words( Int good );
