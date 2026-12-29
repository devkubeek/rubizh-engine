// UA build: the list of events on the left of the screen (UAFeed.cpp). Only the look: nothing here changes the game.
#pragma once

#include "Lib/BaseType.h"
#include "GameClient/Color.h"

class AsciiString;
class Object;
class Player;
class UnicodeString;

enum UAFeedKind { UAFEED_NOTE, UAFEED_GOOD, UAFEED_BAD, UAFEED_MONEY, UAFEED_SKY };

void UAFeed_label( const AsciiString& label );							///< the next message has this text label: choose its looks
void UAFeed_add( const UnicodeString& text, Color colour );				///< every message of the game comes here; colour 0 = as its kind
void UAFeed_say( UAFeedKind kind, Bool important, const UnicodeString& text );
void UAFeed_voice( const char *speech );									///< the announcer says it, on our map only
Bool UAFeed_finale( const AsciiString& speech );							///< is it the announcement of the winner? Then the finale begins
Bool UAFeed_isFinale();
void UAFeed_finaleSound( UnsignedInt handle );
Bool UAFeed_finaleSounds();
Int UAFeed_finaleFramesLeft();
void UAFeed_crate( const Object *crate, const Player *who, UnsignedInt money );	///< somebody took a crate
void UAFeed_destroyed( const Object *victim );							///< a building of a lane may have fallen
void UAFeed_bought( const Player *who );								///< a friend used the shop
Color UAFeed_readable( Color c, Real seen );								///< the colour of a player, light enough for a dark ground; seen 0..1
void UAFeed_draw();
Int UAFeed_top();											///< the upper edge of the lines on the screen now, a very large number = there are none
void UAFeed_reset();
