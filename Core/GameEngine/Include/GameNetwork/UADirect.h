// UA build: the short ways between players, and the times of all ways.
// 1. One local network:
// The relay (UARelay) always works, but its server can be a thousand kilometres away, also for two computers on one table. So the
// games of a match tell each other their local addresses through the relay, try to reach each other, and as soon as that holds their
// packets go straight. When the short way is silent for a second the next packet takes the relay again; nobody has to choose anything.
//
// Nobody shall see a question of the system because of it:
//  - macOS asks before a program SENDS to the local network, but not before it lets others in. So a Mac waits (TCP) and Windows calls.
//    Only between two Macs one of them must call, there macOS asks once.
//  - the firewall of Windows asks when a program waits for others. So Windows never waits: between two of them both send UDP at the
//    same time from a port of an ordinary client, and each lets the answers of the other in.
//
// 2. Friends of one group (UAFind) in different networks: straight through the internet, UDP. Each tells the other his address, locked
//    with the key of the group, so a stranger in the same match cannot read it. Both knock at the same time and so open their routers.
// 3. Everybody else, and friends whose routers do not let it happen: over the UDP nodes of the server (UATurn), nobody sees an address.
// 4. The relay, when nothing else holds.
// Whatever goes the short ways is sealed for the one who receives it. Addresses are never written into the log or shown.
#pragma once

#include "Lib/BaseType.h"

enum UAWay { UAWAY_HOME, UAWAY_NET, UAWAY_NODE, UAWAY_SERVER };	///< the same numbers as 1 to 4 above

struct UAPing
{
	Int ms;				///< there and back, without the time that a picture takes; -1 = not known (yet)
	Int way;			///< UAWay; of the own row the longest one that is used
	Int pace;			///< steps of the battle a second that his computer can hold, 0 = not known
};

Bool UADirect_ping( UnsignedInt ip, UAPing *ping );		///< the way to this player; FALSE = nothing known about him
Bool UADirect_own( UAPing *ping );						///< own row: the way to the server, or the longest of the short ways when nobody needs it
Bool UADirect_all();									///< every player of this match is reached by a short way
void UADirect_visit();									///< from the game: who is in this match, how fast is this computer

void UADirect_cut( Bool cut );							///< for tests: the local network is broken

// ---- for UARelay.cpp only
typedef void (*UADirectDeliver)( const unsigned char *records, UnsignedInt size, UnsignedInt sender );
enum { UADIRECT_PORT = 8098 };							///< cards go over the relay under this number; older games drop them
void UADirect_start( UnsignedInt ownIP, UADirectDeliver deliver );
Bool UADirect_send( const unsigned char *msg, UnsignedInt len, UnsignedInt ip, UnsignedShort port, UnsignedShort localPort );	///< FALSE: take the relay
UnsignedInt UADirect_cards( unsigned char *records, UnsignedInt capacity );				///< what the relay shall carry now, 0 = nothing
void UADirect_card( const unsigned char *card, UnsignedInt size, UnsignedInt sender );
void UADirect_server( Int ms );							///< the way to the server and back
