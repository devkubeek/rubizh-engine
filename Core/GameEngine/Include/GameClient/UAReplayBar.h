// UA build: a replay as in a video player: pause, speed, line of time with marks, jumps in both directions, whose eyes (UAReplayBar.cpp).
//
// A replay is only the list of the orders, so any moment has to be computed from the start of the battle. A jump forward computes
// without sound and with a picture ten times a second; a jump back starts the battle anew and computes up to the wished moment.
// Saved states of the match are no shortcut: our own rules keep much that a saved game does not hold, the battle would go another way.
#pragma once

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"

struct ICoord2D;

Bool UAReplay_on();												///< a replay is being watched
Bool UAReplay_jumping();										///< it computes up to a moment: no sounds, no announcements

// for the engine
void UAReplay_begins();											///< before the replay is opened: the sight of every player has to be kept
void UAReplay_ended();
void UAReplay_tick();											///< once a picture, before anything else: a jump back starts here
Int UAReplay_framesDue( Real seconds );					///< steps of the game for this picture, "seconds" after the last one
Bool UAReplay_enough( UnsignedInt started );			///< the picture has waited long enough, the other steps come later

// for the interface
void UAReplay_drawBack();
void UAReplay_drawFront();
Bool UAReplay_mouse( Int gwm, const ICoord2D& mouse );	///< TRUE = used
Bool UAReplay_key( UnsignedByte key, UnsignedByte state, Bool held );

// what happened and when, also written during the match and kept beside its replay
enum UAReplayMark { UAMARK_TRENCH, UAMARK_GATE, UAMARK_HOUSE, UAMARK_STRIKE, UAMARK_KINDS };
void UAReplay_matchBegins();									///< forgets the marks of the last match
void UAReplay_mark( UAReplayMark kind, Int side, Int road = -1 );	///< side: 1 West, 2 East, whose thing fell or who fired; road: 0 upper, 1 middle, 2 lower
void UAReplay_saveMarks( const AsciiString& replay );	///< path of the replay file
void UAReplay_forgetMarks( const AsciiString& replay );

/// self-test: "pause", "speed n", "jump seconds", "eye -1|-2|-3|player", "state"
void UAReplay_test( const char *what, Real value );
