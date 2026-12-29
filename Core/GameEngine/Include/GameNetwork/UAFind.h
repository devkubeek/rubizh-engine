// UA build: the search for an online match. Everybody chooses modes (1 on 1, 2 on 2, 3 on 3, several at once), a side or both
// and an army for each; the server (online/src/find.js on the main branch) puts people together. Up to three friends search as
// a group, which they enter with a code of four signs. When everybody has pressed "ready", the game goes by itself into a room
// of this match and starts it.
//
// Only the logic, nothing is drawn here: UAFindPage.cpp draws the page, the main screen may use the same functions.
// A screen that shows any of it calls UAFind_use() in every picture. Without that the connection ends after a few seconds and
// with it a search; the group is remembered and comes together again.
#pragma once

#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"
#include "Lib/BaseType.h"

class LANGameInfo;

enum { UAFIND_MODES = 3, UAFIND_GROUP = 3, UAFIND_SEATS = 6 };

enum UAFindState
{
	UAFIND_OFF,						///< this game has no server for it (another relay, or none)
	UAFIND_CONNECTING,
	UAFIND_IDLE,
	UAFIND_SEARCHING,
	UAFIND_FOUND,					///< everybody has to answer: UAFind_answer()
	UAFIND_ENTERING				///< all are ready: the way into the match, nothing to press but UAFind_giveUp()
};

enum UAFindNote					///< why the search ended, or what went wrong; stays until something is pressed
{
	UAFINDNOTE_NONE,
	UAFINDNOTE_LATE,			///< he, or a friend of his group, did not answer in time
	UAFINDNOTE_REFUSED,		///< the same, but said no
	UAFINDNOTE_LEFT,			///< somebody came into the group or left it
	UAFINDNOTE_SIDES,			///< the group has no side that all of them want
	UAFINDNOTE_CODE,			///< there is no group with this code
	UAFINDNOTE_FULL,
	UAFINDNOTE_BUSY,			///< that group is on its way into a match
	UAFINDNOTE_FAILED			///< somebody did not get into the room of the match
};

struct UAFindMember { UnicodeString name; Bool lead, you; AsciiString machine; Int look; };		///< machine: what stands in his hall, with its skin; empty from an older server or game
struct UAFindSeat { UnicodeString name; AsciiString army; Int side; Bool ready, you; UnsignedInt ip; };		///< army: name of a PlayerTemplate, empty = any; side: UA_SIDE_WEST or UA_SIDE_EAST

void UAFind_use();
void UAFind_update();								///< every picture of the menu that shows it, before anything is asked
void UAFind_setMachine( const AsciiString& machine, Int look );	///< what the friends see beside their own machine
Int UAFind_lookMax();									///< the largest look the server passes on, 0 = not known yet; an older one takes only the paint
void UAFind_close();								///< the page is left: at once, not after a few seconds
void UAFind_rename();						///< the player has a new name: the friends in the group see it at once
UAFindState UAFind_state();
UAFindNote UAFind_note();

// what is chosen; kept in Options.ini, it is there again the next time
Bool UAFind_mode( Int mode );				///< 1 to 3
Bool UAFind_modeFits( Int mode );		///< FALSE: the group is too large for it
void UAFind_toggleMode( Int mode );	///< at least one stays
Bool UAFind_side( Int side );
void UAFind_setSides( Bool west, Bool east );		///< at least one
AsciiString UAFind_army( Int side );				///< empty = any
void UAFind_setArmy( Int side, const AsciiString& army );	///< also takes the side
Bool UAFind_bots();
void UAFind_setBots( Bool on );			///< ask after a minute if bots may fill the empty places

// the search
Bool UAFind_isLeader();							///< only the leader of a group can start it; alone he is the leader
void UAFind_start();
void UAFind_stop();
UnsignedInt UAFind_waited();				///< ms since the start
Int UAFind_searching( Int mode );		///< how many people search in this mode now

// a match was found
Int UAFind_foundMode();
Int UAFind_foundBots();							///< places that bots would take, 0 = people only
UnsignedInt UAFind_left();					///< ms to answer
Int UAFind_seats();
const UAFindSeat& UAFind_seat( Int n );
Bool UAFind_iAmReady();
void UAFind_answer( Bool ready );
void UAFind_giveUp();								///< out of the way into a match

// the group
AsciiString UAFind_code();					///< four signs, empty before the server has answered
/// 32 bytes that only the friends of this group have; kept through a match, where the connection of the search is closed
Bool UAFind_groupKey( unsigned char *key );
Int UAFind_members();
const UAFindMember& UAFind_member( Int n );
void UAFind_join( const AsciiString& code );
void UAFind_leave();

// ---- for the two screens of the network game
void UAFind_lobby();								///< the list of rooms has been opened: after a match the common room is taken again
void UAFind_begun();									///< the match starts to load
Bool UAFind_takeReturn();						///< TRUE once, after a match or a way that led nowhere: the list of rooms goes back to the page "Battle"
Bool UAFind_joinFailed();						///< TRUE: the search tries again by itself, no message
void UAFind_room( LANGameInfo *game );		///< every picture of the room of a match: seats, armies, bots, "ready" and the start
