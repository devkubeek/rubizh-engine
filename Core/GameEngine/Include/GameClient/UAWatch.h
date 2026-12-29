// UA build, Rubizh map: what the player has called in, on its way: a raid of drones, an aircraft, missiles, a scout (UAWatch.cpp).
// A line beside the tiles says how many are flying, when they are there, and what came of it; a click brings the camera to them.
// Only a picture on this computer, and only of the player's own things: the game logic tells what happens and never asks anything.
#pragma once

#include <vector>
#include "Lib/BaseType.h"
#include "GameLogic/Damage.h"
#include "Common/GameType.h"

class Object;
class Player;
class SpecialPowerTemplate;
struct UABorderLine;

/// Around an order: whatever takes off between the two and belongs to this player is the strike. good: number in the shop or of a card, -1 = a power
void UAWatch_begin( const Player *player );
void UAWatch_end( const Player *player, Int good, const SpecialPowerTemplate *power, const Coord3D& at );
void UAWatch_join( const Object *flier, const Coord3D& at );		///< one more of a swarm that starts one by one

void UAWatch_hit( const Object *victim, const Object *damager, const DamageInfoInput& in, Real lost, Bool dead );
void UAWatch_jammed( const Object *flier );										///< a jammer has led it away

void UAWatch_update();																				///< once a picture
Bool UAWatch_size( Real *wide, Real *high );									///< of all lines, in units of the bar; FALSE = there are none
void UAWatch_draw( const IRegion2D& r );											///< all of them, the newest at the bottom
void UAWatch_click( const IRegion2D& r, const ICoord2D& mouse );
Bool UAWatch_clickGood( Int good );														///< the tile it was called with; FALSE = nothing of it is flying
void UAWatch_lines( std::vector<UABorderLine>& lines );				///< the place and the way there, on the ground
void UAWatch_drawMarks();																			///< above the fliers
struct UAWatchDot { Coord3D at; Bool goal; };
const std::vector<UAWatchDot>& UAWatch_dots();								///< for the small map
void UAWatch_print();																					///< self-test
