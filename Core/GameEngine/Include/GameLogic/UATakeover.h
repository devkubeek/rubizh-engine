// UA build, Rubizh map: a player whose connection is gone keeps the army, a bot leads it. Without this the engine hands
// everything to the first living ally, or destroys it when there is none. Game logic: the same on every computer.
#pragma once

#include "Lib/BaseType.h"

class GameMessage;
class Player;

/// second argument of MSG_SELF_DESTRUCT: the player did not give up, he is only away, or has left for good.
/// first argument of MSG_UA_SEAT, sent by the copy that hosts a returned player; the second one is the index of that player
enum { UATAKEOVER_AWAY = 1, UATAKEOVER_BACK = 2, UATAKEOVER_LEFT = 3, UATAKEOVER_ORDER = 4 };

void UATakeover_newGame();
/// FALSE = not our map or nothing left to lead: do what the engine did before
Bool UATakeover_begin( Player *player, Bool forGood );
/// His line is broken. The bot begins some frames later: the frames that only his computer has run already stay the same for
/// all, so he can go on from where he stands. FALSE = as above
Bool UATakeover_soon( Player *player );
void UATakeover_tick();												///< once in every frame
UnsignedInt UATakeover_due( Int player );						///< the frame in which a bot begins, 0 = none waits
void UATakeover_setDue( Int player, UnsignedInt frame );	///< for a copy that has not seen the order itself
void UATakeover_hostGone( Player *host );			///< he has left the match: a bot also stands in for those who played through him
Bool UATakeover_leads( const Player *player );		///< a bot stands in for this person now
Bool UATakeover_hosted( const Player *player );		///< he is back and plays through somebody else's connection
/// MSG_UA_SEAT. Returns the order inside with the player it belongs to; the caller runs and deletes it. Null: there is none
GameMessage *UATakeover_seat( const GameMessage *msg );
/// the other way round, for the copy that sends it
GameMessage *UATakeover_wrap( Int player, Int type );
