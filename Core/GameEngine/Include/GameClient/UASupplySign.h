// UA build: how a dock with supplies looks to the player at the first glance: a plate with the money that is left and who carries from
// there, a grey yard when it is empty, the word beside the pointer and the answer to an order that cannot be carried out.
// Drawing only, and only from what this player has seen: a dock in the fog keeps the crates that were seen there last.
#pragma once

#include "Common/GameType.h"
#include "Common/UnicodeString.h"
#include "Lib/BaseType.h"

#include <vector>

class Object;

struct UASupplyMark
{
	Coord3D at;
	Bool empty;
};

void UASupplySign_draw();					///< over the battle, once a picture
void UASupplySign_under( const Object *obj );	///< what the pointer is on, nullptr = the ground
void UASupplySign_reset();					///< a match ended
const std::vector<UASupplyMark>& UASupplySign_marks();		///< for the minimap

/// for the hint under the pointer: what is left and who carries from there now
UnicodeString UASupplySign_tip( const Object *dock );
Bool UASupplySign_isEmpty( const Object *dock );
/// The word beside the pointer over a dock, nullptr: nothing special. Never stored, the language may change
const wchar_t *UASupplySign_word();
/// TRUE: the chosen carriers can take nothing there and the player can know it, so the order is refused instead of a drive for nothing
Bool UASupplySign_refuses( const Object *dock );
/// The answer to such an order: a line in the feed, a red edge of the plate, and the nearest dock with crates blinks on the minimap
void UASupplySign_refuse( const Object *dock );
