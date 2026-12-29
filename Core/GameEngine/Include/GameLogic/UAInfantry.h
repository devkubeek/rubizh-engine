// UA build, Rubizh map: a match has to end, so from UATRENCH_LAST_MINUTE on the infantry of both sides grows a little every
// minute: health, damage, and most of all damage to trenches, gates, posts and the headquarters, whose guns hurt them less and
// less. Soldiers of the waves too.
// Game logic, the same on every computer. All amounts stand in UAInfantry.cpp and nowhere else.
#pragma once

#include "Lib/BaseType.h"
#include "GameLogic/Damage.h"

class Object;

void UAInfantry_logicUpdate();		///< once per logic frame
Real UAInfantry_damage( const Object *victim, const DamageInfoInput& hit, Real amount );		///< what a hit of a soldier is worth by now
void UAInfantry_note( const Object *victim, const Object *source, Real amount );		///< self-test: counts who hurts the defences
Real UAInfantry_hitShare( const Object *obj );		///< how much harder this one hits now, 1 = as ever; for the numbers on the screen
Real UAInfantry_fortShare();		///< the same against trenches, gates, posts and headquarters
