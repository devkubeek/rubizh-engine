// UA build: the main screen of RUBIZH: the hall with the machine of the player, at the left who he is, his last battle and his training,
// below the one golden button. The entries stand in a stone lintel along the top of every page. Pictures: tools/front.
#pragma once

#include "Lib/BaseType.h"
#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"
#include "GameClient/GameWindow.h"

enum UAFrontEntry
{
	UAFRONT_HOME = -2,			///< the logo of the bar: the main screen
	UAFRONT_NOTHING = -1,
	UAFRONT_PLAY,				///< the page with everything one can play: UAMenu.h
	UAFRONT_AGAIN,			///< the same armies as in the last battle, starts at once
	UAFRONT_FRIENDS,		///< of the page "Play": the rooms of the network game
	UAFRONT_BOTS,				///< the same: a setup against bots
	UAFRONT_CONTINUE,		///< the same: a saved battle
	UAFRONT_BATTLES,		///< the battles of the last days and their replays: UAMenu.h
	UAFRONT_GUIDE,
	UAFRONT_SETTINGS,
	UAFRONT_EXIT,
	UAFRONT_TABLE,			///< the table of the battle that is shown: UAFront_battle()
	UAFRONT_HINTS,			///< before the first battle: a battle with hints
	UAFRONT_ARMIES,			///< a look at all armies: UAArmory.h
	UAFRONT_SANDBOX,		///< of the page "Play": troops of any army against each other, UASandbox.h
	UAFRONT_MACHINE			///< the machine in the hall: "Armies" opens at it
};

/// the mod has the pictures; without them the older main screen is drawn
Bool UAFront_has();
void UAFront_test( Int scene );					///< self-test: 1 victory West, 2 victory East, 3 defeat West, 4 defeat East, 0 = by the last battle; 11, 12 = so many friends come to the table; 13, 14, 15 = two of the other armies

/// again: what "once more" starts, empty = there is nothing to repeat; name: of the player
void UAFront_draw( const UnicodeString& again, const UnicodeString& name );
Bool UAFront_press();									///< the left button went up over the group, its code, the modes or the search. TRUE: it was for them
/// a press on his name writes a new one; the letters come from SDL as text while UAFront_writes()
Bool UAFront_writes();
void UAFront_text( UnsignedInt sign );
UnicodeString UAFront_name();							///< MainMenu.cpp
void UAFront_rename( const UnicodeString& name );		///< the same; for the rooms, the matches against bots, the group and the search
Bool UAFront_key( UnsignedByte key, Bool down );		///< while the code of a friend is written
extern void (*g_uaClipboardSet)( const char *text );				///< set by the device, null without a clipboard
extern AsciiString (*g_uaClipboardGet)();
Bool UAFront_keepsHall();							///< it stands behind the main screen: the page "Armies" leaves its pictures to it
UAFrontEntry UAFront_at( const UnicodeString& again );		///< under the pointer

/// The stone with the logo and the entries stands on every page of the menu in the same place: one press leads from section to
/// section. open: the section of the page, it stays lit; inside: the page lies deeper in it, so a press on it leads there.
/// FALSE: there is no bar here, as in a match
Bool UAFront_drawBar( UAFrontEntry open, Bool inside = FALSE );
Bool UAFront_barMouse( GameWindowMessage msg );		///< before the windows get it. TRUE: it was for the bar
UAFrontEntry UAFront_rowAt();					///< the entry of the stone under the pointer
UAFrontEntry UAFront_takeEntry();			///< what was pressed there; the main screen asks for it once everything over it is closed
void UAFront_update();						///< the way there, one page after the other
void UAFront_go( UAFrontEntry entry );	///< the way to an entry from any page, as if it was pressed there
Bool UAFront_isGoing();
void UAFront_stay();							///< he does not want to leave the page after all

/// The common edges of every page of the menu, in units of 1280 x 720 (times 1.5 in a design of 1920 x 1080): the logo, tabs, panels
/// and "Back" begin at the left one. UAPAGE_MIDDLE is the line of the title in a match, UAPAGE_NOTE the line under the bar for the
/// name of a page inside a section and short notes at the right
/// the golden button, the thing one came to the page for: lower right, the same size on every page; dark ones stand left of it
enum { UAPAGE_MAIN_X = 1010, UAPAGE_MAIN_Y = 640, UAPAGE_MAIN_W = 230, UAPAGE_MAIN_H = 52, UAPAGE_SECOND_W = 200, UAPAGE_SECOND_X = UAPAGE_MAIN_X - 16 - UAPAGE_SECOND_W };
enum { UAPAGE_LEFT = 40, UAPAGE_RIGHT = 1240, UAPAGE_MIDDLE = 52, UAPAGE_NOTE = 78 };

/// another number for every page of the menu, 0 outside of it: the display fades from one to the next
UnsignedInt UAFront_page();
void UAFront_leave();							///< an entry of the main screen was taken: the way to its screen is not shown
Bool UAFront_isLeaving();

Int UAFront_battle();						///< which of UAHistory_all() is shown, -1 = there is none
