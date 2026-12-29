// UA build: the game tests itself without a window (UASelfTest.cpp). Only with the variable UA_SELFTEST.
#pragma once

#include "Lib/BaseType.h"

Bool UASelfTest_on();
void UASelfTest_update();			///< once per drawn frame
void UASelfTest_drawn();
void UASelfTest_logic();			///< once per frame of the match, inside its update
void UASelfTest_busy();								///< waits as long as a slower computer would draw
extern Int UASelfTest_shot;		///< above 0: the display saves the frame it is drawing as test<number>.png
extern Bool UASelfTest_filming;	///< a row of pictures is being taken ("clip", "film")
extern Int UASelfTest_series;		///< so many pictures more, test80.png and on: also while a match loads
extern Bool UASelfTest_empty;		///< the hall of "Armies" without a machine, for tools/armory/tiles.py
extern Int UASelfTest_every;		///< one picture of a series in so many drawn frames, 5 at the start
extern Bool UASelfTest_hudHidden;	///< pictures without panels and labels (command "hud 0")
extern Int UASelfTest_sameStates;		///< network match: how often the states of all players were compared and equal
