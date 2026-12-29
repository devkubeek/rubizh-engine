// UA build: what is seen of the search for a match (UAFind.h): the panel on the page "Battle", the question "a match was found"
// and the picture on the way into it. Only drawn and pressed here, the search itself does not know it.
#pragma once

#include "Lib/BaseType.h"
#include "GameClient/GameWindow.h"

void UAFindPage_update();							///< every picture of the menu, open or not
void UAFindPage_draw();								///< right of the list of the page: three scenes for the modes, side, army, bots, the golden button
Bool UAFindPage_press();							///< the left button went up. TRUE: it was for this part

/// The one golden button for "find a match", the same on the main screen and on the page "Battle": it starts the search, ends it,
/// and while a newer version waits it updates the game instead. Over it stands what belongs to it: the time and the modes of the
/// search, or why there is none. How many people search is never shown
void UAFindButton_draw( Real over );				///< over: units between the button and that line, for the modes of the main screen
Bool UAFindButton_press();							///< TRUE: it was for the button

/// The search goes on while he walks through the menu. The same box, with a cross that ends it, stands at the lower right of the
/// other pages; where a page has its own golden button there, it is a strip in the bar. A press beside the cross leads to the page
/// "Battle". Nothing is drawn while nobody searches. The question "a match was found" is a window of its own over any page
void UAFindStrip_draw( Bool below );
Bool UAFindStrip_mouse( GameWindowMessage msg, Bool below );		///< TRUE: it was for the strip
