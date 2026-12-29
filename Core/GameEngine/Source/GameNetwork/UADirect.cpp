// UA build: see UADirect.h. Everything runs in a thread of its own, so the times do not depend on the pictures.
//
// Card (over the relay, to each player of the match, every 3 s):
//   u8 1 | u8 flags | 32 bytes: the key for what is sent to me | u16 port | u8 n | n x u32 local address
//   | u32 u16 relayed address of TURN, 0 = none | u8 size | sealed with the key of the group: u32 u16 own address on the internet | times
// Frame (TCP puts a u16 length before it):  "RZD2" | u32 sender | u64 number | sealed with the key of the receiver: u8 way * 16 + kind | body
//   kind 0: times,  kind 1: a record as in UARelay.cpp
// Times:  u32 own clock | u32 last clock heard from you | u16 ms since then | u8 pace
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameNetwork/UADirect.h"
#include "GameNetwork/UACrypt.h"
#include "GameNetwork/UAFind.h"
#include "GameNetwork/UALead.h"
#include "GameNetwork/UARelay.h"
#include "GameNetwork/UASteps.h"
#include "GameNetwork/UATurn.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/LANAPI.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameLogic/GameLogic.h"

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET Sock;
typedef int SockLen;
static const Sock NO_SOCK = INVALID_SOCKET;
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int Sock;
typedef socklen_t SockLen;
static const Sock NO_SOCK = -1;
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <random>
#include <thread>
#include <vector>

namespace
{
	typedef std::vector<unsigned char> Bytes;

	enum { CARD_EVERY = 3000, CARD_SOONEST = 300, TIMES_EVERY = 250, KNOCK_SLOW = 2000, KNOCK_FAST_FOR = 10000 };	// ms
	enum { SILENT = 1000, STEADY = 1000, CARD_OLD = 12000, CONNECT_WAIT = 1500, GUEST_WAIT = 3000 };
	enum { AGAIN_AFTER = 15, OUTSIDE_AFTER = 1500, OUTSIDE_MOST = 100000 };		// ms
	enum { FRAME_HEAD = 16, TIMES = 11, RECORD_HEAD = 10, DATAGRAM = 1200, OUT_MOST = 128 * 1024, MOST_PEOPLE = 8, MOST_ADDRESSES = 6 };
	enum { STREAM_PORT = 8099 };			///< UAReturn counts on the order of the relay
	enum { FLAG_WAITS = 1 };
	/// the ways to a player: our server, the local network, straight through the internet (friends of a group), the UDP relays
	enum { SERVER, HOME, NET, TURN, WAYS };
	const char *const WAY_NAME[WAYS] = { "server", "home", "net", "turn" };

	struct Way							///< a stream to one player
	{
		Sock sock = NO_SOCK;
		Bool open = FALSE;
		UnsignedInt since = 0;
		Bytes in, out;
	};

	struct Peer
	{
		unsigned char key[UACRYPT_KEY] = {};
		Bool known = FALSE, waits = FALSE;		///< his card came; he waits for a call
		UnsignedShort port = 0;
		std::vector<UnsignedInt> addresses;
		size_t next = 0;						///< the address to call next
		UnsignedInt tryAt = 0, firstTry = 0, timesAt = 0;
		Way way;
		sockaddr_in at[WAYS] = {};				///< UDP: where he was heard from, or where he says that he is
		Bool heardAt[WAYS] = {}, told[WAYS] = {};
		UnsignedInt knockAt[WAYS] = {};

		UnsignedInt clock[WAYS] = {}, clockAt[WAYS] = {}, heard[WAYS] = {};
		Bool any[WAYS] = {};
		Int ms[WAYS] = { -1, -1, -1, -1 };		///< the middle one of the last times: one late packet says nothing about the way
		Int last[WAYS][7] = {}, count[WAYS] = {};
		UnsignedInt steady[WAYS] = {};			///< since when it is heard there without a gap
		Int used = SERVER;
		Int pace = 0;
		unsigned long long newest = 0, seen[16] = {};	///< numbers of the frames that came, the last 1024
	};

	struct Direct
	{
		std::mutex mutex;
		Bool on = FALSE, waits = FALSE;
		UnsignedInt ip = 0;
		unsigned char key[UACRYPT_KEY] = {}, group[UACRYPT_KEY] = {};
		Bool hasGroup = FALSE;
		unsigned long long number = 0;			///< of the last frame that was sealed
		Bool ways[WAYS] = { TRUE, TRUE, TRUE, TRUE };	///< for tests: which of them may be tried
		UADirectDeliver deliver = nullptr;
		std::vector<UnsignedInt> own;			///< local addresses of this computer
		Sock udp = NO_SOCK, door = NO_SOCK;
		UnsignedShort port = 0;
		std::vector<Way> guests;				///< called, not yet said who they are
		std::map<UnsignedInt, Peer> peers;
		Bool dirty = FALSE;
		UnsignedInt cardAt = 0;
		Int server = -1, pace = 0;
		Bool cut = FALSE;						///< for tests: the short ways are broken
		UnsignedInt since = 0;					///< somebody is not reached at home since then
		sockaddr_in outside = {}, relayed = {};	///< own address on the internet, and the one that TURN lent
		Bool hasOutside = FALSE, hasRelayed = FALSE;
		UATurn turn;
		struct Again { UnsignedInt due, ip; Int way; Bytes frame; };
		std::deque<Again> again;				///< the second copy of each packet that goes through the internet
	};

	Direct &direct() { static Direct *s_direct = new Direct; return *s_direct; }		// never destroyed: the thread may outlive main()

	UnsignedInt nowMs()
	{
		const long long ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
		return (UnsignedInt)ms ? (UnsignedInt)ms : 1;
	}

	/// ms since then; a time heard a moment after "now" was taken counts as now
	Int ago( UnsignedInt now, UnsignedInt then ) { return max(0, (Int)(now - then)); }

	void put8( Bytes& v, UnsignedInt x ) { v.push_back((unsigned char)x); }
	void put16( Bytes& v, UnsignedInt x ) { put8(v, x >> 8); put8(v, x); }
	void put32( Bytes& v, UnsignedInt x ) { put16(v, x >> 16); put16(v, x & 0xFFFF); }
	UnsignedInt get16( const unsigned char *p ) { return ((UnsignedInt)p[0] << 8) | p[1]; }
	UnsignedInt get32( const unsigned char *p ) { return (get16(p) << 16) | get16(p + 2); }

	// ---- sockets

	void shut( Sock& s )
	{
		if (s == NO_SOCK)
			return;
#ifdef _WIN32
		closesocket(s);
#else
		close(s);
#endif
		s = NO_SOCK;
	}
	void shut( Way& w ) { shut(w.sock); w = Way(); }

	Bool wouldWait()
	{
#ifdef _WIN32
		const int e = WSAGetLastError();
		return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS;
#else
		return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS || errno == EINTR;
#endif
	}

	void prepare( Sock s, Bool stream )
	{
#ifdef _WIN32
		u_long yes = 1;
		ioctlsocket(s, FIONBIO, &yes);
#else
		fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
		fcntl(s, F_SETFD, FD_CLOEXEC);
#endif
		const int one = 1;
		if (stream)
			setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof(one));
#ifdef SO_NOSIGPIPE
		setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, (const char *)&one, sizeof(one));
#endif
	}

	int sendTo( Sock s, const Bytes& b, size_t at, const sockaddr_in *to )
	{
#ifdef MSG_NOSIGNAL
		const int flags = MSG_NOSIGNAL;
#else
		const int flags = 0;
#endif
		return (int)sendto(s, (const char *)&b[at], (int)(b.size() - at), flags, (const sockaddr *)to, to ? sizeof(*to) : 0);
	}

	sockaddr_in address( UnsignedInt ip, UnsignedShort port )
	{
		sockaddr_in a;
		memset(&a, 0, sizeof(a));
		a.sin_family = AF_INET;
		a.sin_addr.s_addr = htonl(ip);
		a.sin_port = htons(port);
		return a;
	}

	/// for tests of two games on a computer without a network: 127.0.0.1 counts as a local address
	Bool aloneTest() { static const Bool s_alone = getenv("UA_DIRECT_ALONE") != nullptr; return s_alone; }

	Bool isLocal( UnsignedInt ip )
	{
		if (ip == 0x7F000001)
			return aloneTest();
		return (ip >> 24) == 10 || (ip >> 20) == 0xAC1 || (ip >> 16) == 0xC0A8 || (ip >> 16) == 0xA9FE;
	}

	std::vector<UnsignedInt> ownAddresses()
	{
		std::vector<UnsignedInt> list;
#ifdef _WIN32
		char name[256] = {};
		addrinfo hints, *found = nullptr;
		memset(&hints, 0, sizeof(hints));
		hints.ai_family = AF_INET;
		hints.ai_socktype = SOCK_STREAM;
		if (gethostname(name, sizeof(name) - 1) == 0 && getaddrinfo(name, nullptr, &hints, &found) == 0)
		{
			for (addrinfo *i = found; i; i = i->ai_next)
				list.push_back(ntohl(((const sockaddr_in *)i->ai_addr)->sin_addr.s_addr));
			freeaddrinfo(found);
		}
#else
		ifaddrs *found = nullptr;
		if (getifaddrs(&found) == 0)
		{
			for (ifaddrs *i = found; i; i = i->ifa_next)
				if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET)
					list.push_back(ntohl(((const sockaddr_in *)i->ifa_addr)->sin_addr.s_addr));
			freeifaddrs(found);
		}
#endif
		std::vector<UnsignedInt> local;
		for (UnsignedInt ip : list)
			if (isLocal(ip) && local.size() < MOST_ADDRESSES)
				local.push_back(ip);
		return local;
	}

	/// the masks are not known everywhere; the same first half is near enough, a wrong try costs nothing
	Bool canReach( const Direct& d, UnsignedInt ip )
	{
		for (UnsignedInt mine : d.own)
			if (isLocal(ip) && (mine >> 16) == (ip >> 16))
				return TRUE;
		return FALSE;
	}

	// ---- frames, all with the mutex held

	void addTimes( const Direct& d, const Peer& p, Int way, Bytes& b )
	{
		const UnsignedInt now = nowMs();
		put32(b, now);
		put32(b, p.any[way] ? p.clock[way] : 0);
		put16(b, min(ago(now, p.clockAt[way]), 65535));
		put8(b, clamp(0, d.pace, 255));
	}

	void hearTimes( Peer& p, Int way, const unsigned char *t )
	{
		const UnsignedInt now = nowMs(), echo = get32(t + 4), held = get16(t + 8);
		p.clock[way] = get32(t);
		p.clockAt[way] = now;
		p.any[way] = TRUE;
		p.pace = t[10];
		const Int ms = (Int)(now - echo - held);
		if (echo == 0 || held == 65535 || ms < 0 || ms > 60000)
			return;
		const Int keep = way == SERVER ? 3 : 7;
		p.last[way][p.count[way]++ % keep] = ms;
		Int sorted[7];
		const Int n = min(p.count[way], keep);
		std::copy(p.last[way], p.last[way] + n, sorted);
		std::sort(sorted, sorted + n);
		p.ms[way] = sorted[n / 2];
	}

	void nonceOf( const unsigned char *head, unsigned char *nonce ) { memcpy(nonce, head + 4, UACRYPT_NONCE); }

	Bytes frameFor( Direct& d, const Peer& p, Int way, Int kind, const Bytes& body )
	{
		Bytes b = { 'R', 'Z', 'D', '2' }, text;
		put32(b, d.ip);
		++d.number;								// so no nonce comes twice
		put32(b, (UnsignedInt)(d.number >> 32));
		put32(b, (UnsignedInt)d.number);
		unsigned char head[FRAME_HEAD], nonce[UACRYPT_NONCE];
		memcpy(head, b.data(), FRAME_HEAD);
		nonceOf(head, nonce);
		text.reserve(body.size() + 1);
		put8(text, way * 16 + kind);
		text.insert(text.end(), body.begin(), body.end());
		UACrypt_seal(p.key, nonce, head, FRAME_HEAD, text.data(), text.size(), b);
		return b;
	}

	Bool flush( Way& w )
	{
		if (direct().cut)
			return TRUE;
		size_t at = 0;
		while (w.open && at < w.out.size())
		{
			const int n = sendTo(w.sock, w.out, at, nullptr);
			if (n > 0)
				at += n;
			else if (n < 0 && wouldWait())
				break;
			else
				return FALSE;
		}
		w.out.erase(w.out.begin(), w.out.begin() + at);
		return w.out.size() < OUT_MOST;
	}

	Bool byCall( const Direct& d, const Peer& p ) { return d.waits || p.waits; }

	void sendFrame( Direct& d, UnsignedInt ip, Peer& p, Int way, const Bytes& frame )
	{
		if (way == HOME && byCall(d, p))
		{
			if (!p.way.open)
				return;
			put16(p.way.out, (UnsignedInt)frame.size());
			p.way.out.insert(p.way.out.end(), frame.begin(), frame.end());
			if (!flush(p.way))
				shut(p.way);
		}
		else if (d.udp != NO_SOCK && !d.cut)
		{
			if (way == TURN)
			{
				const Bytes b = d.turn.wrap(ip, frame);
				if (!b.empty())
				{
					const sockaddr_in to = address(d.turn.serverIP(), d.turn.serverPort());
					sendTo(d.udp, b, 0, &to);
				}
			}
			else if (p.heardAt[way] || p.told[way])
				sendTo(d.udp, frame, 0, &p.at[way]);
		}
	}

	void sendTimes( Direct& d, UnsignedInt ip, Peer& p, Int way )
	{
		Bytes b;
		addTimes(d, p, way, b);
		sendFrame(d, ip, p, way, frameFor(d, p, way, 0, b));
	}

	Bool holds( const Peer& p, Int way, UnsignedInt now )
	{
		return p.known && p.steady[way] != 0 && p.ms[way] >= 0 && ago(now, p.heard[way]) < SILENT && ago(now, p.steady[way]) >= STEADY;
	}

	/// the best way that holds now, SERVER = none of the short ones
	Int bestWay( const Peer& p, UnsignedInt now )
	{
		if (holds(p, HOME, now))
			return HOME;
		const Bool net = holds(p, NET, now), turn = holds(p, TURN, now);
		if (net && turn)						// a change needs a reason, or it would jump to and fro
			return p.ms[TURN] + (p.used == TURN ? 5 : 15) < p.ms[NET] ? TURN : NET;
		return net ? NET : turn ? TURN : SERVER;
	}

	/// whose frame is it; opened only by the key that he was told over the relay. `twice`: this one came before
	Peer *senderOf( Direct& d, const unsigned char *f, size_t size, UnsignedInt *ip, Bytes& text, Bool *twice )
	{
		if (size < FRAME_HEAD + 1 + UACRYPT_TAG || memcmp(f, "RZD2", 4) != 0)
			return nullptr;
		*ip = get32(f + 4);
		auto at = d.peers.find(*ip);
		unsigned char nonce[UACRYPT_NONCE];
		nonceOf(f, nonce);
		if (at == d.peers.end() || !UACrypt_open(d.key, nonce, f, FRAME_HEAD, f + FRAME_HEAD, size - FRAME_HEAD, text))
			return nullptr;
		Peer& p = at->second;
		const unsigned long long number = (unsigned long long)get32(f + 8) << 32 | get32(f + 12), kept = 1024;
		if (number > p.newest)
		{
			for (unsigned long long n = number - p.newest >= kept ? number - kept + 1 : p.newest + 1; n <= number; ++n)
				p.seen[n % kept / 64] &= ~(1ULL << n % 64);
			p.newest = number;
		}
		*twice = number + kept <= p.newest || (p.seen[number % kept / 64] >> number % 64 & 1) != 0;
		if (!*twice)
			p.seen[number % kept / 64] |= 1ULL << number % 64;
		return &p;
	}

	struct Mail { UnsignedInt sender; Bytes records; };

	void hearFrame( Peer& p, UnsignedInt ip, const Bytes& text, std::vector<Mail>& mail )
	{
		const UnsignedInt now = nowMs();
		const Int way = text[0] >> 4, kind = text[0] & 15;
		if (way <= SERVER || way >= WAYS)
			return;
		if (p.steady[way] == 0 || ago(now, p.heard[way]) >= SILENT)
		{
			p.steady[way] = now;
			p.count[way] = 0;					// another time, perhaps another way
		}
		p.heard[way] = now;
		const size_t left = text.size() - 1;
		if (kind == 0 && left >= TIMES)
			hearTimes(p, way, &text[1]);
		else if (kind == 1 && left > RECORD_HEAD)
		{
			mail.push_back(Mail());
			mail.back().sender = ip;
			mail.back().records.assign(text.begin() + 1, text.end());
		}
	}

	void hearDatagram( Direct& d, const unsigned char *data, size_t size, const sockaddr_in *from, std::vector<Mail>& mail )
	{
		UnsignedInt ip = 0;
		Bytes text;
		Bool twice = FALSE;
		Peer *p = senderOf(d, data, size, &ip, text, &twice);
		if (!p || twice)
			return;
		const Int way = text[0] >> 4;
		if ((way == TURN) != (from == nullptr))
			return;
		if (from && (way == HOME || way == NET))
		{
			p->at[way] = *from;
			p->heardAt[way] = TRUE;
		}
		hearFrame(*p, ip, text, mail);
	}

	/// FALSE: the stream has ended. ip 0 = it has not said yet whose it is
	Bool readWay( Direct& d, Way& w, UnsignedInt& ip, std::vector<Mail>& mail )
	{
		char buffer[16 * 1024];
		for (;;)
		{
			const int n = (int)recv(w.sock, buffer, sizeof(buffer), 0);
			if (n == 0 || (n < 0 && !wouldWait()))
				return FALSE;
			if (n < 0)
				break;
			w.in.insert(w.in.end(), buffer, buffer + n);
			if (ip == 0 && w.in.size() > 1024)
				return FALSE;
			if (n < (int)sizeof(buffer))
				break;
		}
		size_t at = 0;
		while (at + 2 <= w.in.size())
		{
			const size_t size = get16(&w.in[at]);
			if (at + 2 + size > w.in.size())
				break;
			UnsignedInt sender = 0;
			Bytes text;
			Bool twice = FALSE;
			Peer *p = size ? senderOf(d, &w.in[at + 2], size, &sender, text, &twice) : nullptr;
			if (!p || (ip != 0 && ip != sender))
				return FALSE;
			ip = sender;
			if (!twice)
				hearFrame(*p, sender, text, mail);
			at += 2 + size;
		}
		w.in.erase(w.in.begin(), w.in.begin() + at);
		return TRUE;
	}

	Bool openDoor( Direct& d )
	{
		sockaddr_in a = address(0, 0);
		SockLen size = sizeof(a);
		d.door = socket(AF_INET, SOCK_STREAM, 0);
		if (d.door == NO_SOCK)
			return FALSE;
		prepare(d.door, FALSE);
		if (bind(d.door, (const sockaddr *)&a, sizeof(a)) == 0 && listen(d.door, 8) == 0 && getsockname(d.door, (sockaddr *)&a, &size) == 0)
		{
			d.port = ntohs(a.sin_port);
			return TRUE;
		}
		shut(d.door);
		return FALSE;
	}

	/// Never bound by hand: a socket that sends first is a client for the firewall of Windows, so it asks nothing. A Mac sends from it
	/// only to the internet, so it asks nothing there either.
	Bool openUdp( Direct& d )
	{
		sockaddr_in a = address(0, 0);
		SockLen size = sizeof(a);
		d.udp = socket(AF_INET, SOCK_DGRAM, 0);
		if (d.udp == NO_SOCK)
			return FALSE;
		prepare(d.udp, FALSE);
		const sockaddr_in self = address(0x7F000001, 9);
		const Bytes nothing(1, 0);
		sendTo(d.udp, nothing, 0, &self);
		if (getsockname(d.udp, (sockaddr *)&a, &size) != 0 || a.sin_port == 0)
		{
			shut(d.udp);
			return FALSE;
		}
		if (!d.waits)
			d.port = ntohs(a.sin_port);
		return TRUE;
	}

	void openSockets( Direct& d )
	{
		if (d.waits && d.door == NO_SOCK && !d.own.empty() && openDoor(d))
			d.dirty = TRUE;
		if (d.udp == NO_SOCK && openUdp(d))
			d.dirty = TRUE;
	}

	/// calls him, or knocks at all his addresses
	void reachFor( Direct& d, UnsignedInt ip, Peer& p, UnsignedInt now )
	{
		if (!p.known || p.addresses.empty())
			return;
		if (byCall(d, p))
		{
			if (!p.waits || (d.waits && d.ip > ip))		// both wait: the smaller number calls
				return;
			if (p.way.sock != NO_SOCK)
			{
				if (!p.way.open && ago(now, p.way.since) > CONNECT_WAIT)
					shut(p.way);
				return;
			}
			if ((Int)(now - p.tryAt) < 0)
				return;
			if (!p.firstTry)
				p.firstTry = now;
			p.tryAt = now + (ago(now, p.firstTry) < KNOCK_FAST_FOR ? 500 : 5000);
			const sockaddr_in to = address(p.addresses[p.next++ % p.addresses.size()], p.port);
			Sock s = socket(AF_INET, SOCK_STREAM, 0);
			if (s == NO_SOCK)
				return;
			prepare(s, TRUE);
			if (connect(s, (const sockaddr *)&to, sizeof(to)) != 0 && !wouldWait())
			{
				shut(s);
				return;
			}
			p.way.sock = s;
			p.way.since = now;
		}
		else if (d.udp != NO_SOCK && ago(now, p.heard[HOME]) >= SILENT && (Int)(now - p.tryAt) >= 0)
		{
			if (!p.firstTry)
				p.firstTry = now;
			p.tryAt = now + (ago(now, p.firstTry) < KNOCK_FAST_FOR ? TIMES_EVERY : KNOCK_SLOW);
			Bytes b;
			addTimes(d, p, HOME, b);
			b = frameFor(d, p, HOME, 0, b);
			for (UnsignedInt a : p.addresses)
			{
				const sockaddr_in to = address(a, p.port);
				sendTo(d.udp, b, 0, &to);
			}
		}
	}

	/// The ways through the internet. Both knock all the time, so the routers of both let the other in; that also keeps them open.
	void outside( Direct& d, UnsignedInt now )
	{
		Bool wanted = FALSE;
		for (const auto& i : d.peers)
			wanted = wanted || (i.second.known && !holds(i.second, HOME, now));
		if (!wanted)
			d.since = 0;
		else if (!d.since)
			d.since = now;
		if (d.udp == NO_SOCK || !(d.hasOutside || d.hasRelayed || (d.since && (ago(now, d.since) > OUTSIDE_AFTER || d.own.empty()))))
			return;

		std::vector<Bytes> out;
		d.turn.tick(now, d.ways[TURN], out);
		const sockaddr_in server = address(d.turn.serverIP(), d.turn.serverPort());
		for (const Bytes& b : out)
			sendTo(d.udp, b, 0, &server);
		UnsignedInt ip = 0;
		UnsignedShort port = 0;
		if (d.turn.outside(&ip, &port) && (aloneTest() || !isLocal(ip)) && (!d.hasOutside || ntohl(d.outside.sin_addr.s_addr) != ip || ntohs(d.outside.sin_port) != port))
		{
			d.outside = address(ip, port);
			d.hasOutside = d.dirty = TRUE;
		}
		const Bool lent = d.turn.relayed(&ip, &port);
		if (lent != d.hasRelayed || (lent && (ntohl(d.relayed.sin_addr.s_addr) != ip || ntohs(d.relayed.sin_port) != port)))
		{
			d.relayed = address(ip, port);
			d.hasRelayed = lent;
			d.dirty = TRUE;
		}
		for (auto& i : d.peers)
		{
			Peer& p = i.second;
			if (p.known && p.told[TURN])
				d.turn.want(i.first, ntohl(p.at[TURN].sin_addr.s_addr), ntohs(p.at[TURN].sin_port));
			for (Int way = NET; way < WAYS; ++way)
				if (p.known && p.told[way] && d.ways[way] && ago(now, p.knockAt[way]) >= TIMES_EVERY
					&& (ago(now, p.heard[way]) < SILENT || p.any[way] || ago(now, d.since ? d.since : now) < OUTSIDE_MOST))
				{
					p.knockAt[way] = now;
					sendTimes(d, i.first, p, way);
				}
		}
		while (!d.again.empty() && (Int)(now - d.again.front().due) >= 0)
		{
			auto i = d.peers.find(d.again.front().ip);
			if (i != d.peers.end())
				sendFrame(d, i->first, i->second, d.again.front().way, d.again.front().frame);
			d.again.pop_front();
		}
	}

	void turn( Direct& d, std::vector<Mail>& mail )
	{
		if (d.cut)
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(50));
			return;
		}
		fd_set rd, wr;
		FD_ZERO(&rd);
		FD_ZERO(&wr);
		Sock most = 0;
		Bool any = FALSE;
		const auto watch = [&]( Sock s, Bool write )
		{
			if (s == NO_SOCK)
				return;
#ifndef _WIN32
			if (s >= FD_SETSIZE)
				return;
#endif
			FD_SET(s, &rd);
			if (write)
				FD_SET(s, &wr);
			most = max(most, s);
			any = TRUE;
		};
		{
			std::lock_guard<std::mutex> lock(d.mutex);
			if (!d.peers.empty())
				openSockets(d);
			watch(d.udp, FALSE);
			watch(d.door, FALSE);
			for (const Way& w : d.guests)
				watch(w.sock, FALSE);
			for (auto& i : d.peers)
				watch(i.second.way.sock, !i.second.way.open || !i.second.way.out.empty());
		}
		timeval wait = { 0, 5000 };
		if (!any || select((int)most + 1, &rd, &wr, nullptr, &wait) < 0)
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(any ? 5 : 100));
			return;
		}

		std::lock_guard<std::mutex> lock(d.mutex);
		const UnsignedInt now = nowMs();
		if (d.udp != NO_SOCK)
		{
			unsigned char buffer[2048];
			for (Int i = 0; i < 256; ++i)
			{
				sockaddr_in from;
				SockLen size = sizeof(from);
				const int n = (int)recvfrom(d.udp, (char *)buffer, sizeof(buffer), 0, (sockaddr *)&from, &size);
				if (n < 0)
				{
#ifdef _WIN32
					if (WSAGetLastError() == WSAECONNRESET)		// "nobody there" to an earlier packet
						continue;
#endif
					break;
				}
				if (ntohl(from.sin_addr.s_addr) == d.turn.serverIP() && ntohs(from.sin_port) == d.turn.serverPort())
				{
					const Bytes inner = d.turn.hear(buffer, n, now);
					if (!inner.empty())
						hearDatagram(d, inner.data(), inner.size(), nullptr, mail);
				}
				else if (n > 0)
					hearDatagram(d, buffer, n, &from, mail);
			}
		}
		if (d.door != NO_SOCK)
			for (;;)
			{
				Way w;
				w.sock = accept(d.door, nullptr, nullptr);
				if (w.sock == NO_SOCK)
					break;
				if (d.guests.size() >= 16)
				{
					shut(w.sock);
					break;
				}
				prepare(w.sock, TRUE);
				w.open = TRUE;
				w.since = now;
				d.guests.push_back(w);
			}
		for (size_t i = 0; i < d.guests.size(); )
		{
			Way& w = d.guests[i];
			UnsignedInt ip = 0;
			const Bool good = readWay(d, w, ip, mail) && ago(now, w.since) < GUEST_WAIT;
			if (good && ip == 0)
			{
				++i;
				continue;
			}
			if (good)
			{
				Peer& p = d.peers[ip];
				shut(p.way);
				p.way = w;
			}
			else
				shut(w);
			d.guests.erase(d.guests.begin() + i);
		}

		for (auto& i : d.peers)
		{
			Peer& p = i.second;
			Way& w = p.way;
			if (w.sock != NO_SOCK && !w.open && FD_ISSET(w.sock, &wr))
			{
				int error = 0;
				SockLen size = sizeof(error);
				getsockopt(w.sock, SOL_SOCKET, SO_ERROR, (char *)&error, &size);
				if (error)
					shut(w);
				else
				{
					w.open = TRUE;
					p.timesAt = 0;
				}
			}
			if (w.open)
			{
				UnsignedInt ip = i.first;
				// a stream that says nothing for long is dead, the call begins again
				if (!readWay(d, w, ip, mail) || !flush(w) || (ago(now, w.since) > 5000 && ago(now, p.heard[HOME]) > 5000))
					shut(w);
			}
			if (d.ways[HOME])
				reachFor(d, i.first, p, now);
			if ((w.open || (!byCall(d, p) && p.heardAt[HOME])) && ago(now, p.timesAt) >= TIMES_EVERY)
			{
				p.timesAt = now;
				sendTimes(d, i.first, p, HOME);
			}
			const Int way = bestWay(p, now);
			if (way != p.used)
			{
				p.used = way;
				if (way != SERVER)
					fprintf(stderr, "[UA_DIRECT] player %u is reached by way of %s, %d ms there and back, over the server %d ms\n", i.first & 0xFFFF, WAY_NAME[way], p.ms[way], p.ms[SERVER]);
				else
					fprintf(stderr, "[UA_DIRECT] the short way to player %u is silent, the server carries on\n", i.first & 0xFFFF);
				fflush(stderr);
			}
		}
		outside(d, now);
	}

	void worker()
	{
		Direct& d = direct();
		std::vector<Mail> mail;
		for (;;)
		{
			mail.clear();
			turn(d, mail);
			for (const Mail& m : mail)
				d.deliver(m.records.data(), (UnsignedInt)m.records.size(), m.sender);
		}
	}
}

void UADirect_start( UnsignedInt ownIP, UADirectDeliver deliver )
{
	Direct& d = direct();
	const char *mode = getenv("UA_DIRECT");			// for tests: off, udp (as Windows), tcp (as a Mac)
#ifdef _WIN32
	WSADATA data;
	WSAStartup(MAKEWORD(2, 2), &data);
	d.waits = mode && strcmp(mode, "tcp") == 0;
#else
	d.waits = !(mode && strcmp(mode, "udp") == 0);
#endif
	d.on = !(mode && strcmp(mode, "off") == 0);
	for (Int way = NET; way < WAYS; ++way)		// "net" and "turn": only this way
		if (mode && strcmp(mode, WAY_NAME[way]) == 0)
			for (Int other = HOME; other < WAYS; ++other)
				d.ways[other] = other == way;
	std::random_device random;
	d.ip = ownIP;
	for (Int i = 0; i < UACRYPT_KEY; ++i)
		d.key[i] = (unsigned char)random();
	d.deliver = deliver;
	if (d.on)
		std::thread(worker).detach();
}

Bool UADirect_send( const unsigned char *msg, UnsignedInt len, UnsignedInt ip, UnsignedShort port, UnsignedShort localPort )
{
	Direct& d = direct();
	if (port == STREAM_PORT || len == 0 || len > 60000)
		return FALSE;
	std::lock_guard<std::mutex> lock(d.mutex);
	auto i = d.peers.find(ip);
	if (i == d.peers.end())
		return FALSE;
	Peer& p = i->second;
	const Int way = bestWay(p, nowMs());
	if (way == SERVER || (len > DATAGRAM && !(way == HOME && byCall(d, p))))
		return FALSE;
	Bytes b;
	b.reserve(RECORD_HEAD + len);
	put16(b, len);
	put32(b, d.ip);
	put16(b, port);
	put16(b, localPort);
	b.insert(b.end(), msg, msg + len);
	b = frameFor(d, p, way, 1, b);
	sendFrame(d, ip, p, way, b);
	if (way != HOME && d.again.size() < 512)	// a lost packet would stop the battle until it is asked for again
		d.again.push_back({ nowMs() + AGAIN_AFTER, ip, way, b });
	return TRUE;
}

UnsignedInt UADirect_cards( unsigned char *records, UnsignedInt capacity )
{
	Direct& d = direct();
	std::lock_guard<std::mutex> lock(d.mutex);
	const UnsignedInt now = nowMs();
	if (d.peers.empty() || ago(now, d.cardAt) < (d.dirty ? CARD_SOONEST : CARD_EVERY))
		return 0;
	d.dirty = FALSE;
	d.cardAt = now;
	Bytes b;
	for (auto& i : d.peers)
	{
		const Bool offer = d.on && d.port != 0;
		Bytes c;
		put8(c, 1);
		put8(c, d.waits ? FLAG_WAITS : 0);
		c.insert(c.end(), d.key, d.key + UACRYPT_KEY);
		put16(c, d.port);
		put8(c, offer ? (UnsignedInt)d.own.size() : 0);
		for (size_t a = 0; offer && a < d.own.size(); ++a)
			put32(c, d.own[a]);
		put32(c, d.hasRelayed ? ntohl(d.relayed.sin_addr.s_addr) : 0);
		put16(c, d.hasRelayed ? ntohs(d.relayed.sin_port) : 0);
		Bytes locked;
		if (d.hasOutside && d.hasGroup && d.ways[NET])
		{
			// only friends of the group have this key; a stranger, and our server, see noise
			Bytes text;
			put32(text, ntohl(d.outside.sin_addr.s_addr));
			put16(text, ntohs(d.outside.sin_port));
			std::random_device random;
			for (Int n = 0; n < UACRYPT_NONCE; ++n)
				put8(locked, random() & 255);
			const Bytes nonce = locked;
			UACrypt_seal(d.group, nonce.data(), nullptr, 0, text.data(), text.size(), locked);
		}
		put8(c, (UnsignedInt)locked.size());
		c.insert(c.end(), locked.begin(), locked.end());
		addTimes(d, i.second, SERVER, c);
		put16(b, (UnsignedInt)c.size());
		put32(b, i.first);
		put16(b, UADIRECT_PORT);
		put16(b, UADIRECT_PORT);
		b.insert(b.end(), c.begin(), c.end());
	}
	if (b.size() > capacity)
		return 0;
	memcpy(records, b.data(), b.size());
	return (UnsignedInt)b.size();
}

void UADirect_card( const unsigned char *card, UnsignedInt size, UnsignedInt sender )
{
	if (size > 0 && card[0] == 2)
		UALead_hear(card, size, sender);
	enum { KEY_AT = 2, PORT_AT = KEY_AT + UACRYPT_KEY, LIST_AT = PORT_AT + 3 };
	if (size < LIST_AT || card[0] != 1)
		return;
	const UnsignedInt n = card[LIST_AT - 1], turnAt = LIST_AT + 4 * n, lockedAt = turnAt + 7;
	if (n > MOST_ADDRESSES || size < lockedAt || size < lockedAt + card[lockedAt - 1] + TIMES)
		return;
	const UnsignedInt locked = card[lockedAt - 1];
	Direct& d = direct();
	std::lock_guard<std::mutex> lock(d.mutex);
	auto i = d.peers.find(sender);
	if (i == d.peers.end())				// not of this match
		return;
	Peer& p = i->second;
	std::vector<UnsignedInt> addresses;
	for (UnsignedInt a = 0; a < n; ++a)
		if (canReach(d, get32(card + LIST_AT + 4 * a)))
			addresses.push_back(get32(card + LIST_AT + 4 * a));
	const UnsignedShort port = (UnsignedShort)get16(card + PORT_AT);
	const Bool other = !p.known || memcmp(p.key, card + KEY_AT, UACRYPT_KEY) != 0;
	if (other || port != p.port || addresses != p.addresses)
	{
		if (!p.known)
			d.dirty = TRUE;				// he may not have ours
		if (other)
		{
			p.newest = 0;				// his program has begun anew
			memset(p.seen, 0, sizeof(p.seen));
		}
		p.known = TRUE;
		p.waits = (card[1] & FLAG_WAITS) != 0;
		memcpy(p.key, card + KEY_AT, UACRYPT_KEY);
		p.port = port;
		p.addresses = addresses;
		p.next = 0;
		p.tryAt = nowMs();
		p.firstTry = 0;
	}
	const auto tell = [&p]( Int way, UnsignedInt ip, UnsignedShort at )
	{
		const sockaddr_in there = address(ip, at);
		if (ip == 0 || at == 0 || (isLocal(ip) && !aloneTest()))
			return;
		if (!p.told[way] || !p.heardAt[way] || ago(nowMs(), p.heard[way]) >= SILENT)	// where he is heard from is truer
			p.at[way] = there;
		p.told[way] = TRUE;
	};
	tell(TURN, get32(card + turnAt), (UnsignedShort)get16(card + turnAt + 4));
	Bytes text;
	if (d.hasGroup && locked > UACRYPT_NONCE
		&& UACrypt_open(d.group, card + lockedAt, nullptr, 0, card + lockedAt + UACRYPT_NONCE, locked - UACRYPT_NONCE, text) && text.size() == 6)
		tell(NET, get32(&text[0]), (UnsignedShort)get16(&text[4]));
	p.heard[SERVER] = nowMs();
	hearTimes(p, SERVER, card + lockedAt + locked);
}

void UADirect_server( Int ms )
{
	Direct& d = direct();
	std::lock_guard<std::mutex> lock(d.mutex);
	d.server = d.server < 0 || ms < 0 ? ms : (d.server * 2 + ms + 1) / 3;
}

static void uaPingOf( const Peer& p, UAPing *ping )
{
	const UnsignedInt now = nowMs();
	const Int way = bestWay(p, now);
	ping->way = way == HOME ? UAWAY_HOME : way == NET ? UAWAY_NET : way == TURN ? UAWAY_NODE : UAWAY_SERVER;
	ping->ms = way != SERVER ? p.ms[way] : p.ms[SERVER] >= 0 && ago(now, p.heard[SERVER]) < CARD_OLD ? p.ms[SERVER] : -1;
	ping->pace = p.pace;
}

Bool UADirect_ping( UnsignedInt ip, UAPing *ping )
{
	Direct& d = direct();
	std::lock_guard<std::mutex> lock(d.mutex);
	auto i = d.peers.find(ip);
	if (i == d.peers.end())
		return FALSE;
	uaPingOf(i->second, ping);
	return TRUE;
}

Bool UADirect_own( UAPing *ping )
{
	Direct& d = direct();
	std::lock_guard<std::mutex> lock(d.mutex);
	if (d.peers.empty())
		return FALSE;
	ping->way = UAWAY_HOME;
	ping->ms = -1;
	ping->pace = d.pace;
	for (const auto& i : d.peers)
	{
		UAPing his;
		uaPingOf(i.second, &his);
		if (his.way == UAWAY_SERVER)
		{
			ping->way = UAWAY_SERVER;
			ping->ms = d.server;
			break;
		}
		ping->way = max(ping->way, his.way);
		ping->ms = max(ping->ms, his.ms);
	}
	return TRUE;
}

void UADirect_cut( Bool cut )
{
	std::lock_guard<std::mutex> lock(direct().mutex);
	direct().cut = cut;
}

Bool UADirect_all()
{
	Direct& d = direct();
	std::lock_guard<std::mutex> lock(d.mutex);
	for (const auto& i : d.peers)
		if (bestWay(i.second, nowMs()) == SERVER)
			return FALSE;
	return !d.peers.empty();
}

void UADirect_visit()
{
	static UnsignedInt last = 0;
	const UnsignedInt now = nowMs();
	if (!UARelay_enabled() || ago(now, last) < 500)
		return;
	last = now;

	const Bool fights = TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() && !TheGameLogic->isInReplayGame();
	const GameInfo *game = fights ? TheGameInfo : TheLAN ? TheLAN->GetMyGame() : nullptr;
	std::vector<UnsignedInt> people;
	for (Int i = 0; game && i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = game->getConstSlot(i);
		if (slot && slot->isHuman() && slot->getIP() != 0 && slot->getIP() != UARelay_virtualIP() && people.size() < MOST_PEOPLE)
			people.push_back(slot->getIP());
	}
	const Int pace = fights ? UASteps_held() : 0;
	static UnsignedInt looked = 0;
	std::vector<UnsignedInt> own;
	const Bool look = !people.empty() && (looked == 0 || ago(now, looked) > 15000);		// another network may have come
	if (look)
	{
		looked = now;
		own = ownAddresses();
	}

	unsigned char group[UACRYPT_KEY];
	const Bool hasGroup = UAFind_groupKey(group);

	Direct& d = direct();
	std::lock_guard<std::mutex> lock(d.mutex);
	d.pace = pace;
	if (hasGroup && (!d.hasGroup || memcmp(group, d.group, sizeof(group)) != 0))
	{
		memcpy(d.group, group, sizeof(group));
		d.hasGroup = d.dirty = TRUE;
	}
	if (look && own != d.own)
	{
		d.own = own;
		d.dirty = TRUE;
	}
	for (auto i = d.peers.begin(); i != d.peers.end(); )
		if (std::find(people.begin(), people.end(), i->first) == people.end())
		{
			shut(i->second.way);
			d.turn.forget(i->first);
			i = d.peers.erase(i);
		}
		else
			++i;
	for (UnsignedInt ip : people)
		if (d.peers.find(ip) == d.peers.end())
		{
			d.peers[ip];
			d.dirty = TRUE;
		}
	if (people.empty())					// nobody can call from now on
	{
		for (Way& w : d.guests)
			shut(w);
		d.guests.clear();
		if (d.udp != NO_SOCK)
		{
			const Bytes bye = d.turn.end();
			const sockaddr_in server = address(d.turn.serverIP(), d.turn.serverPort());
			if (!bye.empty())
				sendTo(d.udp, bye, 0, &server);
		}
		d.again.clear();
		d.hasOutside = d.hasRelayed = FALSE;
		d.since = 0;
		shut(d.udp);
		shut(d.door);
		d.port = 0;
	}
}
