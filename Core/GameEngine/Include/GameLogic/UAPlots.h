// UA build, Rubizh map: the base of a side is shared out among its seats, nobody builds on the plot of a friend (UAPlots.cpp).
// Only for building; troops go everywhere. Game logic, the same on every computer.
#pragma once

#include <vector>
#include "Lib/BaseType.h"

class Player;
class ThingTemplate;

/// the seat (0 to 5) whose plot this place is, -1 = nobody's: out on the map, or a side with one player
Int UAPlots_seat( Real x, Real y );
Player *UAPlots_owner( Real x, Real y );
/// this place in the own base is the plot of a friend
Bool UAPlots_foreign( const Player *who, const Coord3D& at );
/// this building would stand on the plot of a friend, whole or in part; the roads between two plots belong to both
Bool UAPlots_taken( const Player *who, const ThingTemplate *plan, const Coord3D& at, Real angle, Player **whose = nullptr );
/// the borders between the plots in the base of this player, for the picture at the pointer: rows of corners
void UAPlots_borders( const Player *who, std::vector<std::vector<Coord2D> >& rows );
