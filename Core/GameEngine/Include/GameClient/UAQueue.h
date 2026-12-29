// UA build: orders for soldiers and machines that are on their way to the others in a match over the network. Until every
// computer carries the order out, the panel shows it in grey in the queue and counts its price, so a press is always seen.
#pragma once

#include "Common/GameCommon.h"

class Object;
class ThingTemplate;
enum ProductionID CPP_11(: Int);

void UAQueue_ask( const Object *factory, const ThingTemplate *what, ProductionID id );	///< the player pressed the button, the order has left
Int UAQueue_waiting( const Object *factory );												///< orders that this building has not got yet
const ThingTemplate *UAQueue_get( const Object *factory, Int index );						///< the kind that waits at this place
Int UAQueue_cost();																			///< money that all waiting orders will take
UnsignedInt UAQueue_look( const Object *factory );											///< changes with everything that the queue shows
