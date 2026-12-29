// UA build: "an update is ready" in the main menu, for the separate game RUBIZH.
// The program that starts the game (starter/ on branch claude/project-thread-7vi0mq of the launcher part) sets
// GENERALSUA_USER_DIR and keeps looking at the update server while the game runs. The two talk through small files there:
//   update.txt      written by the starter: lines "state=available|none", "version=", "mb="
//   update.request  written by the game when the player presses the button; the game then closes, the starter does the rest
//   menu.now        written every two seconds while the main menu is open: now the starter may load in the background
// GENERALSUA_BUILD holds the version, "1.9.0-alpha.60": the main menu and the settings show it, "alpha" as a word of the language.
// Without the variable GENERALSUA_STARTER (old launcher, self-test) nothing of this happens.
#pragma once

#include "Common/UnicodeString.h"
#include "Lib/BaseType.h"

Bool UAUpdate_available();					///< a newer version is waiting: no network match until it is installed
void UAUpdate_draw();						///< the panel at the top right of the old main menu; the new one has it on the golden button (UAFindPage.h)
Bool UAUpdate_isOver();						///< the pointer is over the button "update"
UnicodeString UAUpdate_why();				///< one short line for what is shut until then
UnicodeString UAUpdate_line();				///< the version and its size, or that it did not begin
void UAUpdate_go();							///< the button "update": closes the game, the starter does the rest (MainMenu.cpp)
void UAUpdate_remind();						///< the player wanted a network match: the panel says why not
Bool UAUpdate_request();					///< TRUE: the wish is written, the game can close
void UAUpdate_shutdown();					///< gives the texts back before the game closes
UnicodeString UAUpdate_build();				///< "1.9.0 alpha 60", empty without the starter
void UAUpdate_drawBuild();					///< the version, small, at the bottom left of the main menu
