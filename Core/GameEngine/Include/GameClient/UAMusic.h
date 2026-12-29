// UA build: music on the Rubizh map that follows the match: calm, tension, battle, victory, defeat (UAMusic.cpp).
#pragma once

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"

void UAMusic_update();								///< every picture; only what this player hears, the game knows nothing of it
void UAMusic_reset();								///< a match begins or ends
Bool UAMusic_leads();								///< on our map with our tracks: nobody else changes the music
Bool UAMusic_staysAfterLoad();						///< the music of the load screen is the theme of the army and goes on into the match
Bool UAMusic_finale( const AsciiString& speech );	///< the winner is announced: his music, or that of the one who lost. FALSE = there is none
void UAMusic_hush();								///< the finale begins: the music goes away, the building is heard alone
void UAMusic_word( Bool won );						///< the word stands there: the music of the victory or of the defeat
const char *UAMusic_summary();						///< the quiet track for the summary after such a finale, "" = none
void UAMusic_streak();								///< a very long streak: a few seconds of the arkan
void UAMusic_force( Int mood );						///< self-test: 0 calm, 1 tension, 2 battle, -1 = as in the game
