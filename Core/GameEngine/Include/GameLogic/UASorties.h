// UA build, Rubizh map: strikes from the air that can be stopped before they fall (UASorties.cpp, tools/super/README.md).
//   Russia        glide bombs      a Su-34 starts from the airfield, lets three bombs go well before the place and turns back.
//   USA           Rapid Dragon     a C-17 lets six cruise missiles go far from the front, each looks for a target of its own.
//   North Korea   rubbish balloons eight balloons drift from the headquarters to buildings of the enemy; where one comes down, work stands still for a while.
//   NATO          drone wall       eight interceptors hang in a row for a minute and a half, each leaps at one drone of the enemy that comes near.
//   Israel        Iron Beam        a lorry with a laser burns drones one after another for nothing, but in the rain it is blind.
// Whoever shoots down the aircraft or the balloon in time has stopped it. Each start is paid for.
#pragma once

#include "Lib/BaseType.h"

class Object;
class SpecialPowerTemplate;

void UASorties_launched( Object *from, const SpecialPowerTemplate *power, const Coord3D *at );		///< a power was used
Int UASorties_price( const SpecialPowerTemplate *power );					///< 0 = none of ours
Bool UASorties_finds( const Player *player, const SpecialPowerTemplate *power, const Coord3D& where );	///< for the panel: FALSE = he sees that it has no target there
void UASorties_logicUpdate();																			///< once per logic frame
