// UA build, Rubizh map: the player draws a trench. From the button "Dig in" on the trench that a click would give lies at the pointer, green or red.
// The left mouse button is held and a line is drawn on the ground: green =
// this will be dug, red = not here, and it ends where the men run out. Letting go gives the order. A click gives the usual small trench at that place,
// the button once more digs where the men stand, the right button leaves it. Only a picture and an order on this computer; the rules are in UADigLine.cpp.
#pragma once

#include <vector>
#include "Lib/BaseType.h"

struct UABorderLine;
class UnicodeString;

void UADigAim_press( const ICoord2D& mouse );
Bool UADigAim_release( const ICoord2D& mouse );				///< TRUE = the order is given; FALSE = it cannot be dug there, he may try again
void UADigAim_drop();
void UADigAim_lines( std::vector<UABorderLine>& lines );		///< for every picture: the drawn line, and the places the men are going to
Bool UADigAim_words( UnicodeString *words );						///< for the plate at the pointer; TRUE = it cannot be dug
Int UADigAim_men();																			///< of the selection, who can dig
void UADigAim_order( const std::vector<Coord3D>& corners );
