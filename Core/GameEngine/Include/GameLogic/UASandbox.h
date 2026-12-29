// UA build: the sandbox, a battle without bases, money and victory on the Rubizh map, for one player only (UASandbox.cpp).
// Troops of any army are put on either side; until "Start" both sides leave each other alone, then they fight.
// The bar, the panel of troops and the mouse are in UASandboxBar.cpp.
#pragma once

#include "Lib/BaseType.h"
#include "GameLogic/UAMapGen.h"

#include <vector>

class Player;
class ThingTemplate;

Bool UASandbox_on();							///< this match is a sandbox
void UASandbox_want();							///< the next match from the lobby becomes one
Bool UASandbox_wanted();
void UASandbox_begins();						///< a match is about to be made: does the wish count for it
void UASandbox_ended();
Bool UASandbox_mapMade();						///< this and the next sandboxes stand on a map made from a number, not on the Rubizh
const UAMapChoice& UASandbox_map();
void UASandbox_setMap( Bool made, const UAMapChoice& choice );		///< for the next one
/// a file of a map was read: in a sandbox on a made map its bytes become those of the made one
void UASandbox_replaceMap( const AsciiString& path, char *&bytes, Int& size );
Bool UASandbox_takeLeft();						///< one was left a moment ago: no score of it

void UASandbox_logicUpdate();					///< once per logic frame
Bool UASandbox_scriptsRun();					///< the scripts of the map work only until their counters are there

enum UASandboxLead { UASANDBOX_WATCH = 0, UASANDBOX_WEST = 1, UASANDBOX_EAST = 2 };		///< whom the player leads; the other side fights by itself
Bool UASandbox_ready();							///< the field is empty and open, troops can come
const Coord3D& UASandbox_middle();				///< open, flat ground near the middle of the map, where the camera begins
Bool UASandbox_fighting();
void UASandbox_start();
void UASandbox_again();							///< the troops stand as they did at the last start
void UASandbox_clear();							///< the field is empty
void UASandbox_setLead( Int lead );
Int UASandbox_lead();
Player *UASandbox_player( Int side );			///< 1 West, 2 East
Int UASandbox_alive( Int side );
Int UASandbox_stood( Int side );				///< how many there were at the start

struct UASandboxSpot { Coord3D at; Bool good; };
/// the places of so many of them round this point, their rows look into this direction
void UASandbox_formation( const ThingTemplate *what, Int count, const Coord3D& at, Real angle, std::vector<UASandboxSpot>& out );
void UASandbox_put( const ThingTemplate *what, Int side, Int count, const Coord3D& at, Real angle );
void UASandbox_rub( const Coord3D& at, Real radius );
