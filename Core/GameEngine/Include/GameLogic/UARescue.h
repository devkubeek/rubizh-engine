// UA build, Rubizh map: a soldier who is hit to death by a bullet or a shell sometimes only falls, if a comrade of the same player is near and
// free. The comrade runs to him, drags him behind the nearest cover and dresses the wound; he gets up with a part of his health. Nobody aims at
// him while he lies there. If nobody comes in time, or the helper falls or gets another order and nobody else is near, he dies as ever, and the
// shooter gets what he earns for it.
// So that fights do not grow longer: once in the life of a soldier, few at a time for a player and not one after the other (top of UARescue.cpp).
// Game logic, the same on every computer: no random numbers. Not saved: after loading those who lie there get up.
// The one switch: UARESCUE_ON.
#pragma once

#include "Lib/BaseType.h"
#include "Common/GameType.h"
#include "GameLogic/UABlast.h"

class DamageInfoInput;
class Object;

const Bool UARESCUE_ON = TRUE;

// ---- game logic
void UARescue_logicUpdate();
/// a tourniquet from outside (the shop): share of his whole health, evenly in so many frames (UATourniquet.h). Who lies wounded gets up at once
/// with a little health, his helper is free again. FALSE = nothing to heal, or he is still falling
Bool UARescue_heal( Object *man, Real share, UnsignedInt frames );
Bool UARescue_falls( Object *victim, const DamageInfoInput& in, Real *amount );		///< this hit would kill him: TRUE = he falls instead, amount = what he loses
Real UARescue_damage( const Object *victim, const DamageInfoInput& in, Real amount );	///< bullets do not reach one who lies there
Real UARescue_speed( const Object *obj );							///< share of the normal speed: dragging is slow
Real UARescue_pace( const Object *obj );				///< units a frame at which he drags or is dragged

// ---- questions, they change nothing
Bool UARescue_busy( ObjectID unit );									///< he lies there, or he helps
Bool UARescue_lies( ObjectID unit );
Bool UARescue_still( ObjectID unit );									///< he lies there or dresses a wound: he does nothing by himself, an order counts at once
Bool UARescue_dragged( ObjectID unit );								///< dragged or dressed: nothing throws him now
Bool UARescue_any();
Bool UARescue_treatable( ObjectID unit );							///< he lies still, so a tourniquet can reach him
void UARescue_thrown( ObjectID unit, Bool back );		///< the explosion that wounded him throws him too

// ---- drawing only
UAPose UARescue_pose( const Object *obj );
/// the wounded man whom he drags or dresses, else nullptr. Both are one scene on one plane: share says how far he follows the slope under the other
const Object *UARescue_tends( const Object *helper, Real *share );
Bool UARescue_tightens( ObjectID unit, Real *tight, Real *turn );		///< the tourniquet while it is put on him: 0 loose to 1 tight, rounds of the stick

// ---- self-test
void UARescue_test( Bool on );
void UARescue_print();
