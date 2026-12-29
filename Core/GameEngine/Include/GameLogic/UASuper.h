// UA build, Rubizh map: the superweapons that are ideas of our own (UASuper.cpp, tools/super/README.md).
//   China   Atlas            48 small drones leave the site one by one, each takes a target of its own in the circle. Air defence, nets and jammers stop them.
//   Iran    Khorramshahr     one missile opens high above the place, 64 bomblets fall over a wide circle, thickest in the centre.
//   Russia  Oreshnik         six blows of six rods, one after another along the line from the launcher through the place.
//   USA     Dark Eagle       two hypersonic missiles on one point. Rules only, nothing here.
// And two ideas that belong to one army each (tools/super/traits.py):
//   Iran     decoys          inflatable launchers of 150 dollars; the enemy reads the word above them once an aircraft, drone or scout has come near.
#pragma once

#include "Lib/BaseType.h"

class Object;
class Player;
class SpecialPowerTemplate;

void UASuper_launched( const Object *from, const SpecialPowerTemplate *power, const Coord3D *at );	///< a power was used
/// something that falls or flies in a straight line and strikes at its end (Object, Weapon and FXList of the rules)
void UASuper_fall( const char *name, const char *hit, const char *fx, Player *owner, const Coord3D& a, const Coord3D& b, UnsignedInt starts, UnsignedInt lasts );
void UASuper_logicUpdate();																			///< once per logic frame
Bool UASuper_huntsTroops( const SpecialPowerTemplate *power );										///< bots: aim at a crowd, not at a house
Int UASuper_priceSeen( const Object *obj );																///< bots: what it seems to cost, a decoy that nobody has found out costs as much as the real thing
