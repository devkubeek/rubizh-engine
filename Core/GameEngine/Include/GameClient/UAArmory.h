#pragma once

// UA build: the screen "Armies" of the menu. A player looks at the eight armies and everything they can send into the field: the
// strength of the army in one sentence and one figure, and each machine alive on a small field in any weather (UADiorama.h).
// Names, prices, health, range and descriptions come from the rules of the game itself, so they never grow old here.
// What an army has and how it is called strong stands in the tables of UAArmory.cpp; its figure is made by tools/armory/strength.py.

#include "Lib/BaseType.h"
#include "GameClient/UAFront.h"

#include <vector>

void UAArmory_open();
Bool UAArmory_key( UnsignedByte key );		///< Escape. TRUE = used
Bool UAArmory_isOpen();

// the machine that the player has put into the hall of the main screen; until then the tank of the army he plays most.
// Kept on this computer, in UA_Home.txt
/// the machine of a friend: machine and look go in, the name of the machine comes out; empty = it is not known here
/// code: his soldier and the paint, see UAProfile_code(); company: he is in the group, his soldier stands at the table; fresh: he has just come
struct UAArmoryFriend { AsciiString machine; Int look = 0; UnicodeString name; Int code = -1; Bool company = FALSE, fresh = FALSE; };
enum { UAARMORY_FRIENDS = 2 };
struct UAArmoryHome { AsciiString faction, machine; Int look = 0; UnicodeString name; UAArmoryFriend friends[UAARMORY_FRIENDS]; };
Bool UAArmory_hasTable();																///< there are pictures of the hangar with the command table: the new main screen
Bool UAArmory_drawHome( UAArmoryHome& home );		///< over the whole display. FALSE: there is no hall, nothing is drawn
Int UAArmory_homeArmy();												///< the army the player plays most
void UAArmory_openHome();												///< the page, at that machine
void UAArmory_leaveHome();											///< gives the pictures back

// the same lists for the sandbox (UASandboxBar.cpp); no Base there, only what shoots of it
struct UAArmoryThing { const class ThingTemplate *thing; const class Image *icon; UnicodeString name; };
Int UAArmory_armies();
AsciiString UAArmory_faction( Int army );
UnicodeString UAArmory_name( Int army );
UAArmoryThing UAArmory_homeMachine();										///< what stands in the hangar now
Int UAArmory_soldierGear( Int army, Int worn );					///< UAWEAR_GLASSES and so on: what there is for the rifleman of an army while he wears that
void UAArmory_things( Int army, Int kind, std::vector<UAArmoryThing>& out );	///< kind 0..4: men, land, air, drones, defence

/// self-test: army 0..7, kind 0..4, place in the row, weather 0..4, turn in degrees; prints what the rules do not have
void UAArmory_test( Int army, Int kind, Int place, Int weather, Real turn, Real zoom = 1.0f );
