// UA build, Rubizh map: the trait of Ukraine, a tractor tows a knocked out vehicle of the enemy home, and there it is ours (UATrophy.cpp, tools/super/trophy.py).
#pragma once

#include "Lib/BaseType.h"

class Object;
class SpecialPowerTemplate;

void UATrophy_launched( Object *from, const SpecialPowerTemplate *power, const Coord3D *at );		///< a power was used
Int UATrophy_price( const SpecialPowerTemplate *power );						///< 0 = not this one
void UATrophy_killed( const Object *victim );								///< a vehicle was destroyed: its wreck may be a trophy
Bool UATrophy_holds( const Object *wreck );									///< this wreck does not sink into the ground yet
Real UATrophy_speed( const Object *obj );										///< share of the normal speed: slower with a load
Bool UATrophy_finds( const Player *player, const SpecialPowerTemplate *power, const Coord3D& where );	///< for the panel: FALSE = he sees that nothing to tow lies there
void UATrophy_logicUpdate();																///< once per logic frame
