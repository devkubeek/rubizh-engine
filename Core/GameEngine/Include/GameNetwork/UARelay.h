// UA build: "our own online". When the launcher passes GENERALSUA_RELAY (a wss:// address), every UDP socket of the game
// goes through a small relay server instead of the local network. Each game picks a virtual address (100.64.0.0/10), and
// the relay passes packets between the games of the room, broadcasts included, so the LAN lobby works over the internet.
#pragma once

#include "Lib/BaseType.h"

#include <string>

enum UARelayState { UARELAY_OFF, UARELAY_CONNECTING, UARELAY_ONLINE };

Bool UARelay_enabled();
UnsignedInt UARelay_virtualIP();                       ///< this game's address, host byte order; 0 when the relay is off
UARelayState UARelay_state();
void UARelay_bind(UnsignedShort port);
void UARelay_close(UnsignedShort port);
Int UARelay_write(const unsigned char *msg, UnsignedInt len, UnsignedInt ip, UnsignedShort port, UnsignedShort localPort);
/// the same without a message of its own: it leaves with the next packet of the game, or alone after 45 ms
void UARelay_ride(const unsigned char *msg, UnsignedInt len, UnsignedInt ip, UnsignedShort port, UnsignedShort localPort);
Int UARelay_read(unsigned char *msg, UnsignedInt capacity, UnsignedShort localPort, UnsignedInt *ip, UnsignedShort *port);

/// A match that was found by the search plays in a room of its own: the connection changes to it. "" = the common room again.
/// The state is "connecting" from this call on, until the new room answers
void UARelay_setMatch(const char *room);

/// a pass to the UDP nodes of the server (UATurn.h) as JSON; waits, so not from the game's own thread. FALSE: there is none
bool UARelay_pass(std::string &json);

// The search for a match (UAFind.h): the same server, its other door /find/<key>, short texts in JSON instead of packets.
Bool UAFindSocket_has();                               ///< the address of the server has a key, so there is a search
void UAFindSocket_open(const char *version);           ///< only equal versions meet; connects again by itself until it is closed
void UAFindSocket_close();
UnsignedInt UAFindSocket_visit();                      ///< the number of the connection, another one after every new one; 0 = not connected
void UAFindSocket_send(const char *text);              ///< lost without a connection
Bool UAFindSocket_poll(char *text, UnsignedInt size);  ///< FALSE: nothing new. Nobody asks for ten seconds: it closes itself
