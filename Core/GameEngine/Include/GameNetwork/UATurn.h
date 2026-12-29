// UA build: STUN and TURN (RFC 8489, 8656) over the UDP socket of UADirect.
//  - STUN tells the own address on the internet; UADirect gives it only to friends of the group.
//  - TURN lends an address at the nearest node of the server. Packets to a player go: own node, his node, he. So nobody sees the
//    address of another, and one lost packet holds nothing up. The pass for it comes from our server; without one there is only STUN.
// Only the thread of UADirect calls these functions, with its mutex held; what has to wait (name, pass) has a thread of its own.
#pragma once

#include "Lib/BaseType.h"

#include <map>
#include <string>
#include <vector>

class UATurn
{
public:
	typedef std::vector<unsigned char> Bytes;

	UnsignedInt serverIP() const { return m_ip; }				///< 0 = not known yet
	UnsignedShort serverPort() const { return m_port; }

	void tick( UnsignedInt now, Bool relay, std::vector<Bytes>& out );	///< what goes to the server now; relay: also lend an address
	Bytes hear( const unsigned char *data, size_t size, UnsignedInt now );	///< from the server; what is left is a packet of a player

	Bool outside( UnsignedInt *ip, UnsignedShort *port ) const;
	Bool relayed( UnsignedInt *ip, UnsignedShort *port ) const;

	void want( UnsignedInt player, UnsignedInt ip, UnsignedShort port );	///< this player is to be reached at his lent address
	void forget( UnsignedInt player ) { m_mates.erase(player); }
	Bytes wrap( UnsignedInt player, const Bytes& packet ) const;	///< empty = not reached yet
	Bytes end();												///< gives the address back

private:
	struct Mate { UnsignedInt ip = 0; UnsignedShort port = 0, channel = 0; UnsignedInt boundAt = 0, askedAt = 0; };
	struct Ask { Bytes text; UnsignedInt sentAt = 0, player = 0; Int type = 0, times = 0; };

	Bytes start( Int type );
	void finish( Bytes& m, UnsignedInt player, Bool sign );
	void allocate();
	void refresh( UnsignedInt seconds );

	UnsignedInt m_ip = 0;
	UnsignedShort m_port = 0;
	std::string m_user, m_realm, m_nonce;
	unsigned char m_key[16] = {};
	std::string m_pass;
	Bool m_relay = FALSE;								///< there is a pass
	Bool m_began = FALSE;
	UnsignedInt m_outIp = 0, m_lentIp = 0;
	UnsignedShort m_outPort = 0, m_lentPort = 0, m_nextChannel = 0x4000;
	UnsignedInt m_refreshAt = 0, m_bindAt = 0, m_againAt = 0;
	Int m_failed = 0;
	std::vector<Ask> m_asks;
	std::map<UnsignedInt, Mate> m_mates;
};
