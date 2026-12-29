// UA build: what the player sees of the sandbox (GameLogic/UASandbox.h): the bar at the lower edge, the panel of troops at the
// right while they are placed, the count of both sides at the top.
#pragma once

#include "Lib/BaseType.h"
#include "GameLogic/UAMapGen.h"

struct ICoord2D;
struct IRegion2D;

/// what a sandbox begins with: chosen on its page of the menu (UASandboxPage.cpp), all but the map can be changed in it too
struct UASandboxSetup
{
	Bool newMap = FALSE;					///< a map made from a number, else the Rubizh
	UAMapChoice map;
	Int sky = 0, hour = 1;				///< clear, clouds, rain, fog; morning, day, evening, night
	Int army[3] = { 0, 0, 5 };		///< of West (1) and East (2), numbers of UAArmory_name
	Int force = 1;							///< who stands there at once: 0 nobody, 1 a squad, 2 many
};
UASandboxSetup& UASandbox_setup();
void UASandbox_open();											///< from the menu: a sandbox starts at once, as the setup says
void UASandbox_drawGround( const IRegion2D& where );		///< the plan of the map in the setup, in pixels
Bool UASandbox_typeNumber( UnsignedByte key, Bool down, Bool& typing );		///< digits write the number of the map. TRUE = used

// the page of the menu, drawn beside the list of the page "Play" (UAMenu.cpp)
void UASandboxPage_draw();
Bool UASandboxPage_press();									///< TRUE: the golden button, the sandbox begins
Bool UASandboxPage_key( UnsignedByte key, Bool down );
void UASandboxPage_test( const char *key, Int value );		///< "ground 0|1", "sky", "hour", "west", "east", "force"
Bool UASandbox_shown();										///< its bar stands in place of the control bar
Int UASandbox_framesDue( Real seconds );					///< steps of the game for this picture, "seconds" after the last one
void UASandbox_drawFront();
Bool UASandbox_mouse( Int gwm, const ICoord2D& mouse );	///< TRUE = used
Bool UASandbox_key( UnsignedByte key, UnsignedByte state, Bool held );
void UASandbox_forgetView();								///< a match ends: weather, speed and hidden interface as they were

/// self-test: "place template side count x y degrees", "start", "pause", "again", "clear", "speed n", "lead 0|1|2", "weather 0..3", "time 0..3",
/// "army n", "kind n", "take n", "count n", "side 1|2", "hide", "leave", "state",
/// "map [number size river forest town hills [look]]", "troops"
void UASandbox_test( const char *line );
