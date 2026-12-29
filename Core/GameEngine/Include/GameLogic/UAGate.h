// UA build, Rubizh map: a gate tower pays in quarters. Each quarter of its health that is taken for the first time gives 200 $ to every
// attacker, the last one when it falls. A repaired quarter does not pay again. In all it is the 800 $ that the map gave for the fall.
#pragma once

#include "Lib/BaseType.h"

class Object;

void UAGate_logicUpdate();										///< game logic, the same on every computer
const UnsignedInt UAGATE_HQ_SAFE = 12 * 60 * LOGICFRAMES_PER_SECOND;	///< before this frame no headquarters can be hurt, so nobody wins by a rush
Real UAGate_damage( const Object *victim, Real amount );	///< one open gate lets the enemy to the headquarters, but it takes half the damage until a second one is open
Real UAGate_share( const Object *obj );				///< the part of a hit that a headquarters takes behind its gates, 1 = all of it or no headquarters
Bool UAGate_ownFire( const Object *victim, const Object *shooter );		///< a trench, gate or headquarters hit by its own side: that does no harm
Bool UAGate_isTower( const Object *obj );			///< its health bar shows four parts
