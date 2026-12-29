// UA build, Rubizh map: money for what is destroyed (Kubeek, 28 December 2026: "comeback system"). Whoever destroys something of an enemy
// gets a part of its price: 10 %, more for a good crew, a high level of the army and everything bought for the victim, 25 % at most.
// The side that is behind (worth of its troops and what is left of its line) gets up to 60 % more, the side ahead up to 30 % less: who
// loses fights two to one still earns a little more than the other one. The troops of the lanes are worth next to nothing, own troops nothing.
// The shooter gets it all; a friend who did a fifth of the damage gets a third on top. If a trench or a gate fired the last
// shot, the player who had done most of the damage is paid.
// What was paid before (quarters of gate towers, trenches, help with nets and repair: UAGate, UATrench, UAHelp) stays as it was.
// Game logic, the same on every computer; whole numbers only. All amounts stand in UABounty.cpp and nowhere else.
#pragma once

#include "Lib/BaseType.h"

class Object;
class Player;

void UABounty_logicUpdate();
void UABounty_hit( const Object *victim, const Object *source, Real amount );		///< it has just lost so much, armour and shields are counted
void UABounty_killed( Object *killer, const Object *victim, UnsignedInt helped );	///< helped: players whom UAHelp has paid for this kill, a bit for each
Bool UABounty_on();									///< it pays in this match
Int UABounty_percent( const Object *victim );		///< of its price, before the share of the side
Int UABounty_share( Int side );							///< percent: 100 = both sides are even, more = this side is behind
