// UA build, Rubizh map: the way back into a match for a player who lost the connection, or whose game or computer went down.
//
// The engine plays in lockstep, so nobody can step into a running match with a picture of it: he has to live through the same
// orders. Every copy records all orders for the replay anyway. A friend's copy (the host of the seat) sends that record and goes
// on sending what comes. The one who returns plays it as fast as the computer can, then follows the match a moment behind the
// others. He is not a member of the lockstep any more: a slow computer or line of his holds up nobody. His own orders go to
// the host, who puts them into the match in his name (MSG_UA_SEAT). A bot leads the army until he is there (UATakeover.h).
#pragma once

#include "Common/UnicodeString.h"
#include "Lib/BaseType.h"

class File;
class GameMessage;
class Player;

void UAReturn_tick();												///< every picture, in the menu too
void UAReturn_matchOver();									///< the battle is left or over
Bool UAReturn_isOpen();											///< somebody is on the way back right now: the others may hold the pause for him

// the copies that play on
void UAReturn_recorded( File *record, Bool grown );		///< the record is complete up to this frame
void UAReturn_checksum( UnsignedInt frame, UnsignedInt crc );		///< both sides: the state at the start of this frame
void UAReturn_away( Player *player, Bool forGood );		///< game logic: a bot has the army now
UnicodeString UAReturn_whoComes();					///< for the banner of a pause, empty = nobody
Bool UAReturn_restarted( Int slot );				///< his game was started anew: no use waiting for the old one
Bool UAReturn_carriesChat( const UnicodeString& text, UnicodeString& plain, Int& slot );		///< a line that a host has passed on
void UAReturn_heard( Int slot, Int mask, const UnicodeString& text );									///< a line of the match, for those who follow

// the copy that comes back
Bool UAReturn_follows();										///< the match comes from a host, not from the network
Bool UAReturn_catchesUp();									///< and it is still behind: nothing to see yet
Bool UAReturn_beginsAnew();									///< the match is left only to play its record from the first frame
Bool UAReturn_isAlone();										///< everybody else is gone: his orders are carried out here
Bool UAReturn_live();												///< he has the army again
Bool UAReturn_stands();										///< and the battle stands at the others: a pause, or they wait for somebody
Int UAReturn_framesDue( Real seconds );
Bool UAReturn_enough( UnsignedInt started );
File *UAReturn_openRecord( const char *name );		///< the record that comes in, for the recorder; null for any other name
Bool UAReturn_hasMore();
void UAReturn_order( const GameMessage *msg );		///< an order of his own, on its way to the host
void UAReturn_seated( Player *player );			///< game logic: the army is his again
Bool UAReturn_say( const UnicodeString& text, Int mask );		///< the chat; FALSE = not this way
Bool UAReturn_sendLine( const UnicodeString& text, Int mask );		///< over the network or through the host, whatever there is; FALSE = neither
UnsignedInt UAReturn_address( Int slot );		///< where the voice for a player who has come back goes, 0 = he is where he was
void UAReturn_draw();												///< over everything
