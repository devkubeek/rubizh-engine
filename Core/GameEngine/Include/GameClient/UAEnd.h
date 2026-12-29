// UA build: the way out of a match. It writes its steps to the log, also outside the self-test, and it may not last for ever:
// whoever wants to leave gets out, with or without the answer of the other computers. See UAEnd.cpp.
#pragma once

#include "Lib/BaseType.h"

void UAEnd_step( const char *format, ... );		///< "[END] 12345 ms, frame 6789: ..." in the log, and remembered as the last step
void UAEnd_begins();		///< the finale begins: the milliseconds count from here, and a second thread looks whether the game still moves
void UAEnd_leaves();		///< the player has asked to go: from now on the time is limited
void UAEnd_tick();			///< once in every round of the engine, on the thread of the game
void UAEnd_over();			///< the match is cleared, the summary is there
