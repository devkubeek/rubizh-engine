// UA build: the table of the players in a match (UABoard.cpp), opened with Tab: the West above, the East below, the front line with its
// trenches between them. Only the look. Of an enemy it tells what everybody can count and what the own side has seen: never his money,
// level or cards.
#pragma once

#include "Lib/BaseType.h"

Bool UABoard_show( Bool open );		///< FALSE to open(TRUE): not here (a mission, the old interface), the stock window has to do
Bool UABoard_isShown();
Int UABoard_left();								///< its edges in pixels; closed: the right edge of the screen and 0
Int UABoard_bottom();
void UABoard_update();						///< once a picture, closed too: remembers which machines of the enemies were seen
void UABoard_reset();							///< a match ended
