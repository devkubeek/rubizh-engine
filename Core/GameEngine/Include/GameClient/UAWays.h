// UA build: where troops have been sent. One line for a squad, along the way it really drives, not one for every man.
// On the ground: the own troops that are selected, and all own ones while Alt is held. On the command tablet: always, the friends' orders too.
// Only a picture on this computer: it reads the orders of the match and changes nothing. Orders of enemies are never read.
#pragma once

#include <vector>
#include "Lib/BaseType.h"

struct UABorderLine;
class Player;

struct UAWay
{
	Int player;						///< index of the owner
	Bool attack;					///< goes there to fight
	Int count;						///< machines and men
	std::vector<Coord2D> at;		///< from the middle of the squad to the goal, corners cut
};

/// all orders of these players that are under way now; only those who were sent by hand
void UAWays_find( std::vector<UAWay>& out, Bool friends, Bool onlySelected );
/// the lines on the ground, for every picture
void UAWays_lines( std::vector<UABorderLine>& lines );
