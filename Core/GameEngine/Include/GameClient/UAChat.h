// UA build: the chat of a match (UAChat.cpp): what people write and every quick signal, with its history. Only the look: nothing here
// changes the game, and only what this player may see gets in.
#pragma once

#include "Lib/BaseType.h"
#include "GameClient/Color.h"

class GameWindow;
class Player;
class UnicodeString;
class WinInstanceData;
struct Coord3D;
struct ICoord2D;

void UAChat_say( const Player *from, const UnicodeString& name, Bool allies, const UnicodeString& words );	///< a line that somebody wrote
void UAChat_line( const UnicodeString& words, Color colour );									///< any other coloured line
void UAChat_signal( const Player *from, Int kind, const Coord3D& at );						///< a signal of the own side (UASignal.h)

void UAChat_open( GameWindow *parent, GameWindow *entry, GameWindow *type, GameWindow *clear );	///< the windows of the chat come up: places them
/// a friend draws on the command tablet (UATablet.h): a click on this line opens it, also while the chat is closed
void UAChat_plan( const Player *from );
void UAChat_draw();																///< the last lines while the chat is closed
void UAChat_panelDraw( GameWindow *window, WinInstanceData *instData );
Bool UAChat_mouse( Int gwm, const ICoord2D& mouse );		///< TRUE = the open chat has used it
Bool UAChat_key( UnsignedByte key, UnsignedByte state, Bool held );
void UAChat_reset();
