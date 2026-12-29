// UA build: client of the relay server (see UARelay.h). The server side is online/ on the main branch.
//
// Frames are binary WebSocket messages, each a chain of records (all numbers big-endian):
//   u16 length | u32 peer address | u16 destination port | u16 source port | payload
// "peer" is the receiver on the way up and the sender on the way down; 255.255.255.255 reaches the whole room.
#ifndef UARELAY_STANDALONE_TEST
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#endif

#include "GameNetwork/UARelay.h"
#include "GameNetwork/UADirect.h"

#if defined(SAGE_USE_NGMP) && !defined(__EMSCRIPTEN__)

#include <curl/curl.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace
{
	struct Packet
	{
		UnsignedInt ip;
		UnsignedShort port;
		std::vector<unsigned char> data;
	};

	// The free plan of the server counts messages and not bytes, so the voice adds none while the game sends its 30 a second
	enum { RIDER_WAIT = 45, RIDERS_MAX_BYTES = 32 * 1024 };
	enum { RECORD_HEAD = 10, INBOX_MAX = 1024, OUTBOX_MAX_BYTES = 256 * 1024, FRAME_MAX = 48 * 1024 };

	struct Relay
	{
		std::string url;
		std::string match;                                   // the room of a match that was found, empty = the common one
		int visit = 0;                                       // counts the changes of the room
		UnsignedInt ip = 0;
		std::mutex mutex;
		std::map<UnsignedShort, std::deque<Packet>> inbox;   // one per bound port
		std::vector<unsigned char> outbox;                   // whole records, ready to send
		std::vector<unsigned char> riders;                   // records of the voice: they leave with the next packet of the game
		std::chrono::steady_clock::time_point ridersSince;   // when the oldest of them came
		std::atomic<int> state{UARELAY_CONNECTING};
		bool started = false;
	};

	void put16(std::vector<unsigned char> &v, unsigned x) { v.push_back((unsigned char)(x >> 8)); v.push_back((unsigned char)x); }
	void put32(std::vector<unsigned char> &v, unsigned x) { put16(v, x >> 16); put16(v, x & 0xFFFF); }
	unsigned get16(const unsigned char *p) { return ((unsigned)p[0] << 8) | p[1]; }
	unsigned get32(const unsigned char *p) { return (get16(p) << 16) | get16(p + 2); }

	// never destroyed: the worker thread may still use it while the process exits
	Relay &relay()
	{
		static Relay *s_relay = [] {
			Relay *r = new Relay;
			const char *u = getenv("GENERALSUA_RELAY");
			if (u && (strncmp(u, "wss://", 6) == 0 || strncmp(u, "ws://", 5) == 0))
			{
				r->url = u;
				std::random_device rd;
				// 100.64.0.0/10 without the .0 and .255 ends
				r->ip = 0x64400000u | ((rd() & 0x3FFFu) << 8) | (1u + rd() % 254u);
			}
			return r;
		}();
		return *s_relay;
	}

	void deliver(Relay &r, const std::vector<unsigned char> &frame)
	{
		// the cards of the short way are not for the game
		for (size_t at = 0; at + RECORD_HEAD <= frame.size(); )
		{
			const size_t len = get16(&frame[at]);
			if (at + RECORD_HEAD + len > frame.size())
				break;
			if (len > 0 && get16(&frame[at + 6]) == UADIRECT_PORT)
				UADirect_card(&frame[at + RECORD_HEAD], (UnsignedInt)len, get32(&frame[at + 2]));
			at += RECORD_HEAD + len;
		}
		std::lock_guard<std::mutex> lock(r.mutex);
		size_t at = 0;
		while (at + RECORD_HEAD <= frame.size())
		{
			const unsigned char *p = &frame[at];
			const size_t len = get16(p);
			if (at + RECORD_HEAD + len > frame.size())
				break;
			auto box = r.inbox.find((UnsignedShort)get16(p + 6));
			if (box != r.inbox.end() && len > 0)
			{
				if (box->second.size() >= INBOX_MAX)
					box->second.pop_front();
				Packet k;
				k.ip = get32(p + 2);
				k.port = (UnsignedShort)get16(p + 8);
				k.data.assign(p + RECORD_HEAD, p + RECORD_HEAD + len);
				box->second.push_back(std::move(k));
			}
			at += RECORD_HEAD + len;
		}
	}

	/// what came straight, without the relay
	void deliverDirect(const unsigned char *records, UnsignedInt size, UnsignedInt sender)
	{
		std::vector<unsigned char> frame(records, records + size);
		if (size < RECORD_HEAD || RECORD_HEAD + get16(records) != size)
			return;
		for (int i = 0; i < 4; ++i)
			frame[2 + i] = (unsigned char)(sender >> (24 - 8 * i));
		deliver(relay(), frame);
	}

	bool sendAll(CURL *curl, const void *data, size_t size, unsigned flags)
	{
		const char *p = (const char *)data;
		size_t off = 0;
		const auto start = std::chrono::steady_clock::now();
		for (;;)
		{
			size_t sent = 0;
			const CURLcode res = curl_ws_send(curl, p + off, size - off, &sent, 0, flags);
			off += sent;
			if (res == CURLE_OK && off >= size)
				return true;
			if (res != CURLE_OK && res != CURLE_AGAIN)
				return false;
			if (std::chrono::steady_clock::now() - start > std::chrono::seconds(10))
				return false;
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
	}

	/// an open WebSocket or nullptr; name: for the log, never the address, there is a key in it
	CURL *dial(const std::string &full, const char *name, curl_socket_t &sock)
	{
		CURL *curl = curl_easy_init();
		if (!curl)
			return nullptr;
		curl_easy_setopt(curl, CURLOPT_URL, full.c_str());
		curl_easy_setopt(curl, CURLOPT_CONNECT_ONLY, 2L);     // WebSocket mode
		curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 8L);
		curl_easy_setopt(curl, CURLOPT_TIMEOUT, 12L);
		curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
		curl_easy_setopt(curl, CURLOPT_TCP_NODELAY, 1L);
		curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
		curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
		curl_easy_setopt(curl, CURLOPT_USERAGENT, "GeneralsUA");
		const CURLcode res = curl_easy_perform(curl);
		if (res != CURLE_OK)
		{
			long http = 0;
			curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http);
			fprintf(stderr, "[%s] no connection: %s (HTTP %ld)\n", name, curl_easy_strerror(res), http);
			fflush(stderr);
			curl_easy_cleanup(curl);
			return nullptr;
		}
		curl_easy_setopt(curl, CURLOPT_TIMEOUT, 0L);
		curl_easy_getinfo(curl, CURLINFO_ACTIVESOCKET, &sock);
		return curl;
	}

	void waitFor(curl_socket_t sock, int us)
	{
		fd_set rd;
		FD_ZERO(&rd);
		FD_SET(sock, &rd);
		struct timeval tv = { 0, us };
		select((int)sock + 1, &rd, nullptr, nullptr, &tv);
	}

	void session(Relay &r)
	{
		char query[64];
		snprintf(query, sizeof(query), "?ip=%u.%u.%u.%u", r.ip >> 24, (r.ip >> 16) & 255, (r.ip >> 8) & 255, r.ip & 255);
		std::string full = r.url;
		int visit;
		{
			std::lock_guard<std::mutex> lock(r.mutex);
			visit = r.visit;
			if (!r.match.empty())
				full += "/" + r.match;
		}
		curl_socket_t sock = CURL_SOCKET_BAD;
		CURL *curl = dial(full + query, "UA_RELAY", sock);
		if (!curl)
			return;
		{
			std::lock_guard<std::mutex> lock(r.mutex);
			if (visit != r.visit)                            // another room is wanted by now
			{
				curl_easy_cleanup(curl);
				return;
			}
			r.outbox.clear();
			r.riders.clear();
			r.state = UARELAY_ONLINE;
		}
		fprintf(stderr, "[UA_RELAY] connected as %s%s\n", query + 4, full == r.url ? "" : ", room of a match");
		fflush(stderr);

		typedef std::chrono::steady_clock Clock;
		Clock::time_point lastSend = Clock::now(), lastPing = lastSend, lastHeard = lastSend, lastUsed = lastSend;
		std::vector<unsigned char> frame, out;
		std::vector<char> buf(64 * 1024);
		const char *why = "another room";
		UAPing own;
		bool asked = false;
		for (;;)
		{
			const Clock::time_point now = Clock::now();

			// packets of the last few milliseconds leave as one message
			if (now - lastSend >= std::chrono::milliseconds(8))
			{
				bool inUse;
				{
					std::lock_guard<std::mutex> lock(r.mutex);
					if (visit != r.visit)
						break;
					out.swap(r.outbox);
					if (!r.riders.empty() && (!out.empty() || now - r.ridersSince >= std::chrono::milliseconds(RIDER_WAIT)))
					{
						out.insert(out.end(), r.riders.begin(), r.riders.end());
						r.riders.clear();
					}
					inUse = !r.inbox.empty();
				}
				if (inUse)
					lastUsed = now;
				else if (now - lastUsed > std::chrono::seconds(20))
				{
					curl_easy_cleanup(curl);        // nobody plays online any more
					r.state = UARELAY_CONNECTING;
					fprintf(stderr, "[UA_RELAY] idle, disconnected\n");
					return;
				}
				const UnsignedInt cards = UADirect_cards((unsigned char *)buf.data(), (UnsignedInt)buf.size());
				out.insert(out.end(), buf.data(), buf.data() + cards);
				size_t at = 0;
				bool ok = true;
				while (ok && at < out.size())
				{
					size_t end = at;
					while (end < out.size())
					{
						const size_t rec = RECORD_HEAD + get16(&out[end]);
						if (end > at && end + rec - at > FRAME_MAX)
							break;
						end += rec;
					}
					ok = sendAll(curl, &out[at], end - at, CURLWS_BINARY);
					at = end;
				}
				if (!out.empty())
					lastSend = now;
				out.clear();
				if (!ok) { why = "send failed"; break; }
			}
			// a line that has gone dead says nothing by itself: when it is silent, ask sooner
			if (now - lastPing >= std::chrono::seconds(UADirect_own(&own) ? 5 : 15) || (now - lastHeard >= std::chrono::seconds(4) && now - lastPing >= std::chrono::seconds(4)))
			{
				lastPing = now;
				asked = true;
				if (!sendAll(curl, "ping", 4, CURLWS_TEXT)) { why = "ping failed"; break; }
			}
			if (now - lastHeard > std::chrono::seconds(14)) { why = "no answer"; break; }

			bool any = false, dead = false;
			for (;;)
			{
				size_t got = 0;
				const struct curl_ws_frame *meta = nullptr;
				const CURLcode rc = curl_ws_recv(curl, buf.data(), buf.size(), &got, &meta);
				if (rc == CURLE_AGAIN)
					break;
				if (rc != CURLE_OK || meta == nullptr || (meta->flags & CURLWS_CLOSE)) { dead = true; why = "closed by the server"; break; }
				any = true;
				lastHeard = Clock::now();
				if (!(meta->flags & CURLWS_BINARY))
				{
					if (asked)                       // the pong: the way to the server and back
						UADirect_server((Int)std::chrono::duration_cast<std::chrono::milliseconds>(lastHeard - lastPing).count());
					asked = false;
					continue;
				}
				frame.insert(frame.end(), buf.data(), buf.data() + got);
				if (meta->bytesleft == 0 && !(meta->flags & CURLWS_CONT))
				{
					deliver(r, frame);
					frame.clear();
				}
				else if (frame.size() > 1024 * 1024) { dead = true; break; }
			}
			if (dead)
				break;
			if (!any && sock != CURL_SOCKET_BAD)
				waitFor(sock, 3000);
		}
		UADirect_server(-1);
		fprintf(stderr, "[UA_RELAY] connection lost: %s\n", why);
		fflush(stderr);
		r.state = UARELAY_CONNECTING;
		curl_easy_cleanup(curl);
	}

	void worker()
	{
		Relay &r = relay();
		for (;;)
		{
			bool wanted, moved = false;
			int visit;
			{
				std::lock_guard<std::mutex> lock(r.mutex);
				wanted = !r.inbox.empty();
				visit = r.visit;
			}
			if (wanted)
			{
				session(r);
				std::lock_guard<std::mutex> lock(r.mutex);
				moved = visit != r.visit;
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(wanted && !moved ? 1500 : 200));
		}
	}

	// ---- the search

	struct Find
	{
		std::mutex mutex;
		std::string url;                                     // empty = not wanted
		int order = 0;                                       // counts open and close
		std::deque<std::string> inbox, outbox;
		std::chrono::steady_clock::time_point asked;
		std::atomic<unsigned> visit{0};
		unsigned visits = 0;
		bool started = false;
	};
	Find &finder() { static Find *s_find = new Find; return *s_find; }    // never destroyed, as above

	void findSession(Find &f, const std::string &url, int order)
	{
		curl_socket_t sock = CURL_SOCKET_BAD;
		CURL *curl = dial(url, "UA_FIND", sock);
		if (!curl)
			return;
		{
			std::lock_guard<std::mutex> lock(f.mutex);
			f.inbox.clear();
			f.outbox.clear();
			f.visit = ++f.visits;
		}
		fprintf(stderr, "[UA_FIND] connected\n");
		typedef std::chrono::steady_clock Clock;
		Clock::time_point lastPing = Clock::now(), lastHeard = lastPing;
		std::vector<char> buf(16 * 1024);
		std::string text;
		for (bool alive = true; alive; )
		{
			const Clock::time_point now = Clock::now();
			std::deque<std::string> out;
			{
				std::lock_guard<std::mutex> lock(f.mutex);
				if (f.order != order)
					break;
				if (now - f.asked > std::chrono::seconds(10))
				{
					f.url.clear();
					++f.order;
					break;
				}
				out.swap(f.outbox);
			}
			if (now - lastPing >= std::chrono::seconds(15))
			{
				lastPing = now;
				out.push_back("ping");
			}
			for (const std::string &m : out)
				alive = alive && sendAll(curl, m.data(), m.size(), CURLWS_TEXT);
			if (now - lastHeard > std::chrono::seconds(45))
				break;
			for (;;)
			{
				size_t got = 0;
				const struct curl_ws_frame *meta = nullptr;
				const CURLcode rc = curl_ws_recv(curl, buf.data(), buf.size(), &got, &meta);
				if (rc == CURLE_AGAIN)
					break;
				if (rc != CURLE_OK || meta == nullptr || (meta->flags & CURLWS_CLOSE)) { alive = false; break; }
				lastHeard = Clock::now();
				if (!(meta->flags & CURLWS_TEXT))
					continue;
				text.append(buf.data(), got);
				if (meta->bytesleft == 0 && !(meta->flags & CURLWS_CONT))
				{
					std::lock_guard<std::mutex> lock(f.mutex);
					if (text != "pong" && f.inbox.size() < 256)
						f.inbox.push_back(text);
					text.clear();
				}
				else if (text.size() > 64 * 1024) { alive = false; break; }
			}
			if (alive && sock != CURL_SOCKET_BAD)
				waitFor(sock, 30000);
		}
		f.visit = 0;
		fprintf(stderr, "[UA_FIND] disconnected\n");
		// a proper goodbye, else the server has to notice it by itself while others wait for this player
		size_t sent = 0;
		curl_ws_send(curl, "\x03\xe8", 2, &sent, 0, CURLWS_CLOSE);
		curl_easy_cleanup(curl);
	}

	void findWorker()
	{
		Find &f = finder();
		for (int tries = 0;;)
		{
			std::string url;
			int order;
			{
				std::lock_guard<std::mutex> lock(f.mutex);
				url = f.url;
				order = f.order;
			}
			if (url.empty())
				tries = 0;
			else
			{
				const unsigned before = f.visits;
				findSession(f, url, order);
				tries = f.visits != before ? 0 : tries + 1;
				for (int i = 0; i < 10 * (tries < 5 ? tries + 1 : 6); ++i)		// a server that is away is not asked all the time
				{
					std::this_thread::sleep_for(std::chrono::milliseconds(100));
					std::lock_guard<std::mutex> lock(f.mutex);
					if (f.order != order)
						break;
				}
			}
			std::this_thread::sleep_for(std::chrono::milliseconds(100));
		}
	}
}

static size_t uaTake(char *data, size_t one, size_t n, void *to)
{
	std::string &text = *(std::string *)to;
	if (text.size() + one * n > 16 * 1024)
		return 0;
	text.append(data, one * n);
	return one * n;
}

bool UARelay_pass(std::string &json)
{
	std::string url = relay().url;
	const size_t at = url.find("/room/");
	if (at == std::string::npos)
		return false;
	url.replace(at, 6, "/turn/");
	url.replace(0, 2, "http");                               // ws, wss
	CURL *curl = curl_easy_init();
	if (!curl)
		return false;
	json.clear();
	curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
	curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 6L);
	curl_easy_setopt(curl, CURLOPT_TIMEOUT, 8L);
	curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
	curl_easy_setopt(curl, CURLOPT_USERAGENT, "GeneralsUA");
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, uaTake);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, &json);
	long http = 0;
	const CURLcode res = curl_easy_perform(curl);
	curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http);
	curl_easy_cleanup(curl);
	return res == CURLE_OK && http == 200;
}

void UARelay_setMatch(const char *room)
{
	Relay &r = relay();
	std::lock_guard<std::mutex> lock(r.mutex);
	if (r.match == (room ? room : ""))
		return;
	r.match = room ? room : "";
	++r.visit;
	r.state = UARELAY_CONNECTING;
	r.outbox.clear();
	r.riders.clear();
	for (auto &box : r.inbox)                                // what came from the other room
		box.second.clear();
}

Bool UAFindSocket_has()
{
	const std::string &url = relay().url;
	const size_t at = url.find("/room/");
	return at != std::string::npos && at + 6 < url.size();
}

void UAFindSocket_open(const char *version)
{
	if (!UAFindSocket_has())
		return;
	std::string url = relay().url;
	url.replace(url.find("/room/"), 6, "/find/");
	url += "?v=";
	url += version;
	Find &f = finder();
	std::lock_guard<std::mutex> lock(f.mutex);
	f.asked = std::chrono::steady_clock::now();
	if (f.url == url)
		return;
	f.url = url;
	++f.order;
	if (!f.started)
	{
		f.started = true;
		curl_global_init(CURL_GLOBAL_DEFAULT);
		std::thread(findWorker).detach();
	}
}

void UAFindSocket_close()
{
	Find &f = finder();
	std::lock_guard<std::mutex> lock(f.mutex);
	if (f.url.empty())
		return;
	f.url.clear();
	f.inbox.clear();
	f.visit = 0;
	++f.order;
}

UnsignedInt UAFindSocket_visit() { return finder().visit; }

void UAFindSocket_send(const char *text)
{
	Find &f = finder();
	std::lock_guard<std::mutex> lock(f.mutex);
	if (f.visit != 0 && f.outbox.size() < 64)
		f.outbox.push_back(text);
}

Bool UAFindSocket_poll(char *text, UnsignedInt size)
{
	Find &f = finder();
	std::lock_guard<std::mutex> lock(f.mutex);
	f.asked = std::chrono::steady_clock::now();
	if (f.inbox.empty() || size == 0)
		return FALSE;
	const std::string m = std::move(f.inbox.front());
	f.inbox.pop_front();
	const size_t n = m.size() < size - 1 ? m.size() : size - 1;
	memcpy(text, m.data(), n);
	text[n] = 0;
	return TRUE;
}

Bool UARelay_enabled() { return relay().ip != 0; }
UnsignedInt UARelay_virtualIP() { return relay().ip; }
UARelayState UARelay_state() { return UARelay_enabled() ? (UARelayState)relay().state.load() : UARELAY_OFF; }

void UARelay_bind(UnsignedShort port)
{
	Relay &r = relay();
	std::lock_guard<std::mutex> lock(r.mutex);
	r.inbox[port].clear();
	if (!r.started)
	{
		r.started = true;
		curl_global_init(CURL_GLOBAL_DEFAULT);
		UADirect_start(r.ip, deliverDirect);
		std::thread(worker).detach();
	}
}

void UARelay_close(UnsignedShort port)
{
	Relay &r = relay();
	std::lock_guard<std::mutex> lock(r.mutex);
	r.inbox.erase(port);
}

static Int uaPut(Relay &r, std::vector<unsigned char> &box, size_t most, const unsigned char *msg, UnsignedInt len, UnsignedInt ip, UnsignedShort port, UnsignedShort localPort)
{
	if (box.size() + RECORD_HEAD + len > most)
		return (Int)len;
	put16(box, len);
	put32(box, ip);
	put16(box, port);
	put16(box, localPort);
	box.insert(box.end(), msg, msg + len);
	return (Int)len;
}

Int UARelay_write(const unsigned char *msg, UnsignedInt len, UnsignedInt ip, UnsignedShort port, UnsignedShort localPort)
{
	Relay &r = relay();
	if (ip != r.ip && UADirect_send(msg, len, ip, port, localPort))
		return (Int)len;
	// like UDP: with no connection the packet is simply lost, the game sends it again when it matters
	if (r.state != UARELAY_ONLINE || len == 0 || len > 0xFFFF || ip == r.ip)
		return (Int)len;
	std::lock_guard<std::mutex> lock(r.mutex);
	return uaPut(r, r.outbox, OUTBOX_MAX_BYTES, msg, len, ip, port, localPort);
}

void UARelay_ride(const unsigned char *msg, UnsignedInt len, UnsignedInt ip, UnsignedShort port, UnsignedShort localPort)
{
	Relay &r = relay();
	if (ip != r.ip && UADirect_send(msg, len, ip, port, localPort))
		return;
	if (r.state != UARELAY_ONLINE || len == 0 || len > 0xFFFF || ip == r.ip)
		return;
	std::lock_guard<std::mutex> lock(r.mutex);
	if (r.riders.empty())
		r.ridersSince = std::chrono::steady_clock::now();
	uaPut(r, r.riders, RIDERS_MAX_BYTES, msg, len, ip, port, localPort);
}

Int UARelay_read(unsigned char *msg, UnsignedInt capacity, UnsignedShort localPort, UnsignedInt *ip, UnsignedShort *port)
{
	Relay &r = relay();
	std::lock_guard<std::mutex> lock(r.mutex);
	auto box = r.inbox.find(localPort);
	if (box == r.inbox.end() || box->second.empty())
		return 0;
	const Packet k = std::move(box->second.front());
	box->second.pop_front();
	const size_t n = k.data.size() < capacity ? k.data.size() : capacity;
	memcpy(msg, k.data.data(), n);
	if (ip) *ip = k.ip;
	if (port) *port = k.port;
	return (Int)n;
}

#else

void UARelay_setMatch(const char *) {}
bool UARelay_pass(std::string &) { return false; }
Bool UAFindSocket_has() { return FALSE; }
void UAFindSocket_open(const char *) {}
void UAFindSocket_close() {}
UnsignedInt UAFindSocket_visit() { return 0; }
void UAFindSocket_send(const char *) {}
Bool UAFindSocket_poll(char *, UnsignedInt) { return FALSE; }
Bool UARelay_enabled() { return FALSE; }
UnsignedInt UARelay_virtualIP() { return 0; }
UARelayState UARelay_state() { return UARELAY_OFF; }
void UARelay_bind(UnsignedShort) {}
void UARelay_close(UnsignedShort) {}
Int UARelay_write(const unsigned char *, UnsignedInt, UnsignedInt, UnsignedShort, UnsignedShort) { return -1; }
void UARelay_ride(const unsigned char *, UnsignedInt, UnsignedInt, UnsignedShort, UnsignedShort) {}
Int UARelay_read(unsigned char *, UnsignedInt, UnsignedShort, UnsignedInt *, UnsignedShort *) { return 0; }

#endif
