// UA build: see UATurn.h.
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameNetwork/UATurn.h"
#include "GameNetwork/UACrypt.h"
#include "GameNetwork/UARelay.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <random>
#include <thread>

namespace
{
	typedef UATurn::Bytes Bytes;

	const char *const STUN_HOST = "stun.cloudflare.com:3478";
	const UnsignedInt COOKIE = 0x2112A442;
	enum { BINDING = 0x001, ALLOCATE = 0x003, REFRESH = 0x004, CHANNEL_BIND = 0x009, ANSWER = 0x100, REFUSED = 0x110 };
	enum { USERNAME = 0x06, INTEGRITY = 0x08, ERROR_CODE = 0x09, CHANNEL = 0x0C, LIFETIME = 0x0D, PEER = 0x12, REALM = 0x14, NONCE = 0x15,
		LENT = 0x16, TRANSPORT = 0x19, MAPPED = 0x20 };
	enum { HEAD = 20, AGAIN = 400, TRIES = 8, BIND_EVERY = 240000, REFRESH_EVERY = 240000, STUN_EVERY = 20000, LIFE = 600 };	// ms, LIFE in s

	/// what the server said; filled by a thread that may wait
	struct Pass
	{
		std::mutex mutex;
		Bool asked = FALSE, ready = FALSE;
		UnsignedInt ip = 0;
		UnsignedShort port = 0;
		std::string user, pass;
	};
	Pass &pass() { static Pass *s_pass = new Pass; return *s_pass; }		// never destroyed, as in UADirect

	void put16( Bytes& v, UnsignedInt x ) { v.push_back((unsigned char)(x >> 8)); v.push_back((unsigned char)x); }
	void put32( Bytes& v, UnsignedInt x ) { put16(v, x >> 16); put16(v, x & 0xFFFF); }
	UnsignedInt get16( const unsigned char *p ) { return ((UnsignedInt)p[0] << 8) | p[1]; }
	UnsignedInt get32( const unsigned char *p ) { return (get16(p) << 16) | get16(p + 2); }

	void attribute( Bytes& m, UnsignedInt type, const void *data, size_t size )
	{
		put16(m, type);
		put16(m, (UnsignedInt)size);
		m.insert(m.end(), (const unsigned char *)data, (const unsigned char *)data + size);
		while (m.size() % 4)
			m.push_back(0);
	}
	void number( Bytes& m, UnsignedInt type, UnsignedInt value ) { Bytes v; put32(v, value); attribute(m, type, v.data(), 4); }
	void setLength( Bytes& m, size_t size ) { m[2] = (unsigned char)(size >> 8); m[3] = (unsigned char)size; }

	std::string field( const std::string& json, const char *name )
	{
		const std::string key = std::string("\"") + name + "\":\"";
		const size_t at = json.find(key), from = at + key.size();
		return at == std::string::npos ? "" : json.substr(from, json.find('"', from) - from);
	}

	Bool resolve( const std::string& place, UnsignedInt *ip, UnsignedShort *port )
	{
		const size_t colon = place.rfind(':');
		addrinfo hints, *found = nullptr;
		memset(&hints, 0, sizeof(hints));
		hints.ai_family = AF_INET;
		hints.ai_socktype = SOCK_DGRAM;
		if (colon == std::string::npos || getaddrinfo(place.substr(0, colon).c_str(), nullptr, &hints, &found) != 0 || !found)
			return FALSE;
		*ip = ntohl(((const sockaddr_in *)found->ai_addr)->sin_addr.s_addr);
		*port = (UnsignedShort)atoi(place.c_str() + colon + 1);
		freeaddrinfo(found);
		return *port != 0;
	}

	void fetch()
	{
		std::string json, place, user, secret;
		if (UARelay_pass(json))
		{
			place = field(json, "at");
			user = field(json, "user");
			secret = field(json, "pass");
		}
		const Bool relay = !place.empty() && !user.empty() && !secret.empty();
		if (!relay)
			place = getenv("UA_STUN") ? getenv("UA_STUN") : STUN_HOST;
		UnsignedInt ip = 0;
		UnsignedShort port = 0;
		const Bool good = resolve(place, &ip, &port);
		fprintf(stderr, "[UA_TURN] %s\n", !good ? "no node found" : relay ? "the nearest node may be used" : "no pass, only the own address is asked for");
		Pass& p = pass();
		std::lock_guard<std::mutex> lock(p.mutex);
		p.ready = TRUE;
		p.ip = good ? ip : 0;
		p.port = port;
		p.user = relay ? user : "";
		p.pass = relay ? secret : "";
	}
}

Bytes UATurn::start( Int type )
{
	static std::random_device s_random;
	Bytes m;
	put16(m, type);
	put16(m, 0);
	put32(m, COOKIE);
	for (Int i = 0; i < 3; ++i)
		put32(m, s_random());
	return m;
}

void UATurn::finish( Bytes& m, UnsignedInt player, Bool sign )
{
	if (sign)
	{
		attribute(m, USERNAME, m_user.data(), m_user.size());
		attribute(m, REALM, m_realm.data(), m_realm.size());
		attribute(m, NONCE, m_nonce.data(), m_nonce.size());
		setLength(m, m.size() - HEAD + 24);				// with the signature itself
		unsigned char mac[20];
		UACrypt_hmacSha1(m_key, sizeof(m_key), m.data(), m.size(), mac);
		attribute(m, INTEGRITY, mac, sizeof(mac));
	}
	setLength(m, m.size() - HEAD);
	Ask a;
	a.text = m;
	a.type = get16(&m[0]);
	a.player = player;
	m_asks.push_back(a);
}

void UATurn::allocate()
{
	Bytes m = start(ALLOCATE);
	number(m, TRANSPORT, 17u << 24);					// UDP
	number(m, LIFETIME, LIFE);
	finish(m, 0, !m_nonce.empty());						// the first one is always refused, with the realm and the nonce
}

void UATurn::refresh( UnsignedInt seconds )
{
	Bytes m = start(REFRESH);
	number(m, LIFETIME, seconds);
	finish(m, 0, TRUE);
}

void UATurn::tick( UnsignedInt now, Bool relay, std::vector<Bytes>& out )
{
	if (!m_began)
	{
		Pass& p = pass();
		std::lock_guard<std::mutex> lock(p.mutex);
		if (!p.asked)
		{
			p.asked = TRUE;
			std::thread(fetch).detach();
		}
		if (!p.ready)
			return;
		if (p.ip == 0)									// no internet, perhaps later
		{
			if (!m_againAt)
				m_againAt = now + 20000;
			if ((Int)(now - m_againAt) >= 0)
			{
				m_againAt = 0;
				p.asked = p.ready = FALSE;
			}
			return;
		}
		m_ip = p.ip;
		m_port = p.port;
		m_user = p.user;
		m_pass = p.pass;
		m_relay = relay && !m_user.empty();
		m_began = TRUE;
		m_failed = 0;
		m_bindAt = m_againAt = now;
	}

	if (m_relay && m_lentIp == 0 && m_failed < 5 && (Int)(now - m_againAt) >= 0)
	{
		m_againAt = now + 5000;
		m_nonce.clear();
		m_asks.clear();
		++m_failed;
		allocate();
	}
	if (m_lentIp != 0 && (Int)(now - m_refreshAt) >= 0)
	{
		m_refreshAt = now + REFRESH_EVERY;
		refresh(LIFE);
	}
	if ((Int)(now - m_bindAt) >= 0)						// also keeps the port of the router open
	{
		m_bindAt = now + (m_outIp ? STUN_EVERY : 1000);
		Bytes m = start(BINDING);
		out.push_back(m);
	}
	for (auto& i : m_mates)
	{
		Mate& mate = i.second;
		const Bool old = mate.boundAt == 0 || now - mate.boundAt > BIND_EVERY;
		if (m_lentIp == 0 || !old || (mate.askedAt && now - mate.askedAt < AGAIN * TRIES))
			continue;
		mate.askedAt = now;
		if (!mate.channel)
			mate.channel = m_nextChannel++;
		Bytes m = start(CHANNEL_BIND), v;
		number(m, CHANNEL, (UnsignedInt)mate.channel << 16);
		put16(v, 1);
		put16(v, mate.port ^ (COOKIE >> 16));
		put32(v, mate.ip ^ COOKIE);
		attribute(m, PEER, v.data(), v.size());
		finish(m, i.first, TRUE);
	}
	for (size_t i = 0; i < m_asks.size(); )
	{
		Ask& a = m_asks[i];
		if (a.times == 0 || now - a.sentAt >= AGAIN)
		{
			if (a.times == TRIES)
			{
				if (a.type == REFRESH)					// the node has gone: another one
					m_lentIp = 0;
				m_asks.erase(m_asks.begin() + i);
				continue;
			}
			++a.times;
			a.sentAt = now;
			out.push_back(a.text);
		}
		++i;
	}
}

UATurn::Bytes UATurn::hear( const unsigned char *data, size_t size, UnsignedInt now )
{
	if (size >= 4 && (data[0] & 0xC0) == 0x40)			// a packet of a player
	{
		const size_t length = get16(data + 2);
		for (const auto& i : m_mates)
			if (i.second.channel == get16(data) && length + 4 <= size)
				return Bytes(data + 4, data + 4 + length);
		return Bytes();
	}
	if (size < HEAD || get32(data + 4) != COOKIE || get16(data + 2) + HEAD > size)
		return Bytes();
	const Int type = get16(data);
	Int code = 0;
	UnsignedInt life = 0;
	std::string realm, nonce;
	UnsignedInt mappedIp = 0, lentIp = 0;
	UnsignedShort mappedPort = 0, lentPort = 0;
	for (size_t at = HEAD; at + 4 <= HEAD + get16(data + 2); )
	{
		const UnsignedInt what = get16(data + at), n = get16(data + at + 2);
		const unsigned char *v = data + at + 4;
		if (at + 4 + n > size)
			return Bytes();
		if ((what == MAPPED || what == LENT) && n >= 8 && v[1] == 1)
		{
			(what == MAPPED ? mappedPort : lentPort) = (UnsignedShort)(get16(v + 2) ^ (COOKIE >> 16));
			(what == MAPPED ? mappedIp : lentIp) = get32(v + 4) ^ COOKIE;
		}
		else if (what == ERROR_CODE && n >= 4)
			code = v[2] * 100 + v[3];
		else if (what == LIFETIME && n >= 4)
			life = get32(v);
		else if (what == REALM)
			realm.assign((const char *)v, n);
		else if (what == NONCE)
			nonce.assign((const char *)v, n);
		at += 4 + (n + 3) / 4 * 4;
	}
	if (type == (BINDING | ANSWER) || type == (ALLOCATE | ANSWER))
		if (mappedIp)
		{
			m_outIp = mappedIp;
			m_outPort = mappedPort;
		}
	Ask ask;
	for (size_t i = 0; i < m_asks.size(); ++i)
		if (memcmp(&m_asks[i].text[8], data + 8, 12) == 0)
		{
			ask = m_asks[i];
			m_asks.erase(m_asks.begin() + i);
			break;
		}
	if (ask.type == 0)									// an answer to an older copy, or the plain question above
		return Bytes();
	auto mate = m_mates.find(ask.player);
	if (type == (ask.type | REFUSED))
	{
		if ((code == 401 || code == 438) && !nonce.empty() && (code == 438 || m_nonce.empty()))
		{
			if (!realm.empty())
				m_realm = realm;
			m_nonce = nonce;
			const std::string text = m_user + ":" + m_realm + ":" + m_pass;
			UACrypt_md5((const unsigned char *)text.data(), text.size(), m_key);
			if (ask.type == ALLOCATE)
				allocate();
			else if (ask.type == REFRESH)
				refresh(LIFE);
			else if (mate != m_mates.end())
				mate->second.askedAt = 0;
			return Bytes();
		}
		fprintf(stderr, "[UA_TURN] request %d refused: %d\n", ask.type, code);
		if (ask.type == REFRESH)
			m_lentIp = 0;
	}
	else if (type == (ALLOCATE | ANSWER) && lentIp)
	{
		m_lentIp = lentIp;
		m_lentPort = lentPort;
		m_refreshAt = now + (life && life < LIFE ? life * 400 : (UnsignedInt)REFRESH_EVERY);
		m_failed = 0;
		m_againAt = now + 5000;
		for (auto& i : m_mates)
			i.second.boundAt = i.second.askedAt = 0;
		fprintf(stderr, "[UA_TURN] a node is ready\n");
	}
	else if (type == (CHANNEL_BIND | ANSWER) && mate != m_mates.end())
	{
		mate->second.boundAt = now;
		mate->second.askedAt = 0;
	}
	return Bytes();
}

Bool UATurn::outside( UnsignedInt *ip, UnsignedShort *port ) const { *ip = m_outIp; *port = m_outPort; return m_outIp != 0; }
Bool UATurn::relayed( UnsignedInt *ip, UnsignedShort *port ) const { *ip = m_lentIp; *port = m_lentPort; return m_lentIp != 0; }

void UATurn::want( UnsignedInt player, UnsignedInt ip, UnsignedShort port )
{
	Mate& m = m_mates[player];
	if (m.ip == ip && m.port == port)
		return;
	m = Mate();
	m.ip = ip;
	m.port = port;
}

UATurn::Bytes UATurn::wrap( UnsignedInt player, const Bytes& packet ) const
{
	const auto i = m_mates.find(player);
	Bytes b;
	if (i == m_mates.end() || i->second.boundAt == 0 || m_lentIp == 0)
		return b;
	put16(b, i->second.channel);
	put16(b, (UnsignedInt)packet.size());
	b.insert(b.end(), packet.begin(), packet.end());
	return b;
}

UATurn::Bytes UATurn::end()
{
	Bytes b;
	if (m_lentIp != 0)
	{
		m_asks.clear();
		refresh(0);
		b = m_asks.back().text;
	}
	*this = UATurn();
	Pass& p = pass();									// a new pass for the next match
	std::lock_guard<std::mutex> lock(p.mutex);
	if (p.ready)
		p.asked = p.ready = FALSE;
	return b;
}
