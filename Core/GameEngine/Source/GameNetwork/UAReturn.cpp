// UA build: the way back into a running match. See UAReturn.h.
//
// Packets go through the relay on a port of their own, all numbers little-endian: 'U' 'R' | kind | id of the match | ...
//   NAME   slot, hash of the seat's secret                          at the start, from everybody to everybody
//   HELLO  slot, secret, first frame that is wanted (0 = everything)        who wants to come back, to everybody
//   OFFER  slot, answer, place in the record, frame, seconds left           from every copy that plays
//   COMING slot, per cent, seconds until the next one at the latest         to everybody
//   PULL   slot, secret, place, frame, ready, frame and value of a checksum, next order      to the host
//   DATA   slot, place, frame, its end in the record, last order, bytes          from the host
//   ORDER  slot, secret, number, order                              to the host
//   SAY    slot, slots that read it, text                           both ways

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameNetwork/UAReturn.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "Common/FramePacer.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Recorder.h"
#include "Common/file.h"
#include "GameClient/Color.h"
#include "GameClient/Display.h"
#include "GameClient/DisconnectMenu.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/InGameUI.h"
#include "GameClient/MessageBox.h"
#include "GameClient/Shell.h"
#include "GameClient/UAChat.h"
#include "GameClient/UALang.h"
#include "GameClient/UAReplayBar.h"
#include "GameClient/UAScenes.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/UAOtaman.h"
#include "GameLogic/UATakeover.h"
#include "GameLogic/VictoryConditions.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/UAPause.h"
#include "GameNetwork/UARelay.h"

extern DisconnectMenu *TheDisconnectMenu;

namespace
{
	typedef unsigned long long U64;

	enum { PORT = 8099, EVERYBODY = 0xFFFFFFFF, CHUNK = 6 * 1024, WINDOW = 96 * 1024 };
	enum { LEFT_MS = 5 * 60 * 1000, HOST_PATIENCE_MS = 10000, GUEST_PATIENCE_MS = 5000, ALONE_MS = 60000, STANDS_MS = 5000 };
	enum { READY_BEHIND = 20, LIVE_BEHIND = 4, PICTURE_MS = 250, LIVE_PICTURE_MS = 50, LOADING_S = 150 };
	enum Kind { NAME = 1, HELLO, OFFER, COMING, PULL, DATA, ORDER, SAY, HERE };
	enum Answer { YES = 1, WAIT, LATE, GONE, DIFFERS };
	const char *const RECORD = "UAReturn.stream";

	// ---------------------------------------------------------------------------------------------
	struct Out
	{
		std::vector<unsigned char> b;
		Out( Kind kind, UnsignedInt match ) { b.push_back('U'); b.push_back('R'); u8(kind); u32(match); }
		void u8( UnsignedInt x ) { b.push_back((unsigned char)x); }
		void u32( UnsignedInt x ) { for (Int i = 0; i < 4; ++i) u8(x >> (8 * i)); }
		void u64( U64 x ) { u32((UnsignedInt)x); u32((UnsignedInt)(x >> 32)); }
		void raw( const unsigned char *p, size_t n ) { b.insert(b.end(), p, p + n); }
		void words( const UnicodeString& t )
		{
			for (const WideChar *p = t.str(); p && *p; ++p)
			{
				u8((UnsignedInt)*p);
				u8((UnsignedInt)*p >> 8);
			}
		}
		void send( UnsignedInt ip ) const { UARelay_write(b.data(), (UnsignedInt)b.size(), ip, PORT, PORT); }
	};

	struct In
	{
		const unsigned char *p, *end;
		Bool ok = TRUE;
		In( const unsigned char *from, size_t n ) : p(from), end(from + n) {}
		UnsignedInt u8() { if (p >= end) { ok = FALSE; return 0; } return *p++; }
		UnsignedInt u32() { UnsignedInt x = 0; for (Int i = 0; i < 4; ++i) x |= u8() << (8 * i); return x; }
		U64 u64() { const U64 low = u32(); return low | (U64)u32() << 32; }
		size_t left() const { return end - p; }
		UnicodeString words()
		{
			std::basic_string<WideChar> t;
			while (left() >= 2 && t.size() < 300)
			{
				const UnsignedInt low = u8();
				t += (WideChar)(low | u8() << 8);
			}
			return UnicodeString(t.c_str());
		}
	};

	U64 hashOf( U64 secret )
	{
		U64 h = 1469598103934665603ull;
		for (Int i = 0; i < 16; ++i)
			h = (h ^ ((secret >> (8 * (i & 7))) & 255) ^ (i * 37)) * 1099511628211ull;
		return h;
	}

	Bool passed( UnsignedInt since, UnsignedInt ms ) { return timeGetTime() - since >= ms; }

	// ---------------------------------------------------------------------------------------------
	// both sides
	Bool s_bound = FALSE;
	UnsignedInt s_match = 0;						///< the match that runs here, 0 = none
	Int s_slot = -1;									///< the own seat
	U64 s_secret = 0;
	std::map<UnsignedInt, UnsignedInt> s_checks;		///< frame, state

	// the copy that plays on
	struct Seat
	{
		Bool known, away, forGood, restarted, pulls, asked, differs;
		Bool full;									///< plays the whole record, not from where he stood
		U64 hash;
		UnsignedInt since;							///< when he was counted out
		UnsignedInt at;								///< his address since he has come back
		UnsignedInt awayFrame;					///< the frame in which the bot took over
		UnsignedInt comingUntil;				///< he is on the way: no longer counted out by the clock
		Int percent;
		UnsignedInt ip, heard, sent, have, haveAt, order, frame, checked, askedAt, told, toldAt;
	};
	Seat s_seats[MAX_SLOTS] = {};
	std::vector<Int> s_ends;							///< end of every frame in the record
	FILE *s_file = nullptr;
	UnsignedInt s_named = 0, s_saved = 0;

	// the copy that comes back
	enum Stage { NOT, ASKS, FETCHES, FOLLOWS };
	Stage s_stage = NOT;
	Bool s_fromStart = FALSE, s_live = FALSE, s_seated = FALSE, s_alone = FALSE, s_boxOpen = FALSE, s_loaded = FALSE;
	Bool s_full = FALSE;												///< this world came from the first frame of the record
	Bool s_again = FALSE;											///< the states differed: once more from the first frame, without a question
	UnsignedInt s_hostIp = 0, s_helloAt = 0, s_heardAt = 0, s_lostAt = 0, s_pulledAt = 0, s_pulledHave = 0, s_comingAt = 0, s_silentSince = 0, s_hereAt = 0;
	std::vector<unsigned char> s_record;				///< what has come, from s_base on
	Int s_base = 0, s_read = 0;									///< place of its first byte with this host; what the recorder has read
	Int s_complete = -1, s_completeEnd = 0;			///< the last frame that is here with all its orders
	Int s_firstFrame = 0, s_hostFrame = 0;
	struct Order { UnsignedInt number; std::vector<unsigned char> data; };
	std::deque<Order> s_orders;									///< not yet confirmed
	UnsignedInt s_orderNumber = 0, s_ordersSentAt = 0;
	double s_owed = 0.0;
	UnsignedInt s_standFrame = 0, s_standSince = 0;
	UnsignedInt s_grownAt = 0;									///< the last new frame

	/// the note on the disk: which seat this computer has in a match that it has not left by itself
	struct Note { UnsignedInt match; Int slot; U64 secret; long long time; };

	std::string notePath() { return std::string(TheGlobalData->getPath_UserData().str()) + "UAReturn.txt"; }

	void writeNote()
	{
		if (FILE *f = fopen(notePath().c_str(), "wb"))
		{
			fprintf(f, "%u %d %llx %lld\n", s_match, s_slot, s_secret, (long long)time(nullptr));
			fclose(f);
		}
	}

	Bool readNote( Note& n )
	{
		FILE *f = fopen(notePath().c_str(), "rb");
		if (!f)
			return FALSE;
		const Bool ok = fscanf(f, "%u %d %llx %lld", &n.match, &n.slot, &n.secret, &n.time) == 4 && n.slot >= 0 && n.slot < MAX_SLOTS;
		fclose(f);
		return ok;
	}

	void dropNote() { remove(notePath().c_str()); }

	UnsignedInt matchOf( const GameInfo *game )
	{
		UnsignedInt h = 2166136261u ^ (UnsignedInt)game->getSeed();
		for (Int i = 0; i < MAX_SLOTS; ++i)
			if (const GameSlot *slot = game->getConstSlot(i))
				h = (h ^ (slot->isHuman() ? 7 : 3) ^ (UnsignedInt)(slot->getPlayerTemplate() + 5) * 31) * 16777619u;
		return h ? h : 1;
	}

	Bool runs() { return TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame(); }

	void bind( Bool on )
	{
		if (on == s_bound || (on && !UARelay_enabled()))
			return;
		s_bound = on;
		if (on)
			UARelay_bind(PORT);
		else
			UARelay_close(PORT);
	}

	void toMatch( GameMessage *msg )
	{
		GameMessageList *stream = TheMessageStream;
		stream->appendMessage(msg);
	}

	Player *playerOf( Int slot ) { return ThePlayerList ? ThePlayerList->getPlayerFromSlotIndex(slot) : nullptr; }

	// ---------------------------------------------------------------------------------------------
	// host
	Bool isMine( Int slot ) { Player *p = playerOf(slot); return UATakeover_hosted(p) && s_seats[slot].pulls; }

	UnsignedInt secondsLeft( const Seat& s )
	{
		const UnsignedInt gone = timeGetTime() - s.since;
		return gone >= LEFT_MS ? 0 : (LEFT_MS - gone + 999) / 1000;
	}

	void offer( UnsignedInt ip, Int slot, Answer answer, UnsignedInt from )
	{
		Out o(OFFER, s_match);
		o.u8(slot);
		o.u8(answer);
		o.u32(from > 0 && from <= s_ends.size() ? s_ends[from - 1] : 0);
		o.u32((UnsignedInt)s_ends.size());
		o.u32(secondsLeft(s_seats[slot]));
		for (Int i = 0; i < MAX_SLOTS; ++i)		// orders to the bots that he may have missed, standing some frames ahead
		{
			Player *p = playerOf(i);
			o.u32(!p ? 0 : UATakeover_leads(p) ? s_seats[i].awayFrame : UATakeover_due(p->getPlayerIndex()));
		}
		for (const Seat& seat : s_seats)
		{
			o.u8(seat.known);
			o.u64(seat.hash);
			o.u32(seat.at);
		}
		Int pauses = 0;
		UnsignedInt ago = 0;
		if (Player *p = playerOf(slot))
			UAPause_used(p->getPlayerDisplayName(), pauses, ago);
		o.u8(pauses);
		o.u32(ago);
		o.send(ip);
	}

	void onHello( UnsignedInt ip, In& in )
	{
		const UnsignedInt slot = in.u8();
		const U64 secret = in.u64();
		const UnsignedInt from = in.u32();
		if (!in.ok || slot >= MAX_SLOTS || !TheNetwork || (Int)slot == s_slot)
			return;
		Seat& s = s_seats[slot];
		if (!s.known || s.hash != hashOf(secret))
			return;
		Player *player = playerOf(slot);
		if (s.forGood || !player || (TheVictoryConditions && TheVictoryConditions->hasSinglePlayerBeenDefeated(player)))
		{
			offer(ip, slot, GONE, 0);
			return;
		}
		if (s.differs && from == 0 && !s.full)
			s.differs = FALSE;
		if (s.differs)
		{
			offer(ip, slot, DIFFERS, 0);
			return;
		}
		if (!UATakeover_leads(player))
		{
			if (TheNetwork->isPlayerConnected(slot))
			{
				// his old game is dead but still counted; this one says so to everybody, they let it go together
				if (from == 0 && s_standSince != 0 && passed(s_standSince, 2000))
				{
					if (!s.restarted)
						fprintf(stderr, "[UA_RETURN] slot %d has started the game anew\n", slot);
					s.restarted = TRUE;
					s.comingUntil = timeGetTime() + 60000;
				}
			}
			else if (isMine(slot) && passed(s.askedAt, 3000))
			{
				s.askedAt = timeGetTime();
				toMatch(UATakeover_wrap(player->getPlayerIndex(), UATAKEOVER_AWAY));
			}
			offer(ip, slot, WAIT, 0);
			return;
		}
		if (secondsLeft(s) == 0 && (Int)(s.comingUntil - timeGetTime()) <= 0)
		{
			offer(ip, slot, LATE, 0);
			return;
		}
		if (from <= s_ends.size() && !s_ends.empty())
		{
			s.full = from == 0;
			s.pulls = FALSE;						// what was sent before does not count
			offer(ip, slot, YES, from);
		}
	}

	void onPull( UnsignedInt ip, In& in )
	{
		const UnsignedInt slot = in.u8();
		const U64 secret = in.u64();
		const UnsignedInt have = in.u32(), frame = in.u32(), ready = in.u8(), checkFrame = in.u32(), check = in.u32(), nextOrder = in.u32();
		if (!in.ok || slot >= MAX_SLOTS || !TheNetwork || s_ends.empty())
			return;
		Seat& s = s_seats[slot];
		if (!s.known || s.hash != hashOf(secret) || s.forGood || (Int)have > s_ends.back())
			return;
		if (s.differs)
		{
			offer(ip, slot, DIFFERS, 0);
			return;
		}
		const UnsignedInt now = timeGetTime();
		if (!s.pulls || s.ip != ip)
		{
			s.pulls = TRUE;
			s.ip = ip;
			s.sent = s.have = have;
			s.haveAt = now;
			s.order = nextOrder - 1;
			s.checked = 0;
			fprintf(stderr, "[UA_RETURN] slot %d takes the record from %u of %d bytes, frame %u\n", slot, have, s_ends.back(), (UnsignedInt)s_ends.size());
		}
		s.heard = now;
		s.frame = frame;
		if (have != s.have)
		{
			s.have = have;
			s.haveAt = now;
		}
		else if (have < s.sent && now - s.haveAt > 1500)		// something was lost on the way
		{
			s.sent = have;
			s.haveAt = now;
		}
		auto mine = s_checks.find(checkFrame);
		if (checkFrame && mine != s_checks.end())
		{
			if (mine->second == check)
				s.checked = max(s.checked, checkFrame);
			else
			{
				fprintf(stderr, "[UA_RETURN] slot %d DIFFERS at frame %u: %08X, here %08X\n", slot, checkFrame, check, mine->second);
				s.differs = TRUE;
				Player *player = playerOf(slot);
				if (UATakeover_hosted(player))
					toMatch(UATakeover_wrap(player->getPlayerIndex(), UATAKEOVER_AWAY));
				offer(ip, slot, DIFFERS, 0);
				return;
			}
		}
		Player *player = playerOf(slot);
		if (ready && UATakeover_leads(player) && s_ends.size() - min((size_t)frame, s_ends.size()) <= 2 * READY_BEHIND && s.checked + 400 > s_ends.size() && now - s.askedAt > 3000)
		{
			s.askedAt = now;
			toMatch(UATakeover_wrap(player->getPlayerIndex(), UATAKEOVER_BACK));
			fprintf(stderr, "[UA_RETURN] slot %d is there: state equal at frame %u, now %u\n", slot, s.checked, (UnsignedInt)s_ends.size());
		}
	}

	GameMessage *orderOf( In& in, Int player )
	{
		const Int type = (Int)in.u32();
		GameMessage *msg = UATakeover_wrap(player, UATAKEOVER_ORDER);
		msg->appendIntegerArgument(type);
		const Int count = in.u8();
		for (Int i = 0; i < count && in.ok; ++i)
		{
			const UnsignedInt kind = in.u8();
			const Int x = (Int)in.u32(), y = (Int)in.u32(), z = (Int)in.u32(), w = (Int)in.u32();
			auto real = []( Int bits ) { Real r; memcpy(&r, &bits, sizeof(r)); return r; };
			switch (kind)
			{
				case ARGUMENTDATATYPE_INTEGER: msg->appendIntegerArgument(x); break;
				case ARGUMENTDATATYPE_REAL: msg->appendRealArgument(real(x)); break;
				case ARGUMENTDATATYPE_BOOLEAN: msg->appendBooleanArgument(x != 0); break;
				case ARGUMENTDATATYPE_OBJECTID: msg->appendObjectIDArgument((ObjectID)x); break;
				case ARGUMENTDATATYPE_DRAWABLEID: msg->appendDrawableIDArgument((DrawableID)x); break;
				case ARGUMENTDATATYPE_TEAMID: msg->appendTeamIDArgument((UnsignedInt)x); break;
				case ARGUMENTDATATYPE_LOCATION: { Coord3D c; c.x = real(x); c.y = real(y); c.z = real(z); msg->appendLocationArgument(c); break; }
				case ARGUMENTDATATYPE_PIXEL: { ICoord2D c; c.x = x; c.y = y; msg->appendPixelArgument(c); break; }
				case ARGUMENTDATATYPE_PIXELREGION: { IRegion2D r; r.lo.x = x; r.lo.y = y; r.hi.x = z; r.hi.y = w; msg->appendPixelRegionArgument(r); break; }
				case ARGUMENTDATATYPE_TIMESTAMP: msg->appendTimestampArgument((UnsignedInt)x); break;
				case ARGUMENTDATATYPE_WIDECHAR: msg->appendWideCharArgument((WideChar)x); break;
				default: in.ok = FALSE; break;
			}
		}
		if (in.ok)
			return msg;
		deleteInstance(msg);
		return nullptr;
	}

	void onOrder( In& in )
	{
		const UnsignedInt slot = in.u8();
		const U64 secret = in.u64();
		const UnsignedInt number = in.u32();
		if (!in.ok || slot >= MAX_SLOTS || !TheNetwork)
			return;
		Seat& s = s_seats[slot];
		Player *player = playerOf(slot);
		if (!s.known || s.hash != hashOf(secret) || !isMine(slot) || number != s.order + 1)
			return;
		s.order = number;
		if (GameMessage *msg = orderOf(in, player->getPlayerIndex()))
			toMatch(msg);
	}

	void feed( Int slot )
	{
		Seat& s = s_seats[slot];
		const UnsignedInt now = timeGetTime();
		if (!passed(s.heard, HOST_PATIENCE_MS + (s.comingUntil > now && !isMine(slot) ? LOADING_S * 1000 : 0)))
		{
			if (!s_file)
			{
				AsciiString path = RecorderClass::getReplayDir();
				path.concat(RecorderClass::getLastReplayFileName());
				path.concat(RecorderClass::getReplayExtention());
				s_file = fopen(path.str(), "rb");
				if (!s_file)
					return;
				setvbuf(s_file, nullptr, _IONBF, 0);
			}
			const Int all = s_ends.back();
			Bool said = FALSE;
			if (passed(s.toldAt, 1000))					// a sign of life while the battle rests
				s.told = 0;
			for (Int n = 0; n < 6 && ((Int)s.sent < all || (!said && s.told != s_ends.size())) && s.sent - s.have < WINDOW; ++n)
			{
				unsigned char bytes[CHUNK];
				const Int want = min((Int)CHUNK, all - (Int)s.sent);
				clearerr(s_file);
				if (want > 0 && (fseek(s_file, s.sent, SEEK_SET) != 0 || (Int)fread(bytes, 1, want, s_file) != want))
					return;
				// the last frame that is whole with these bytes
				const Int upTo = s.sent + want;
				const Int whole = (Int)(std::upper_bound(s_ends.begin(), s_ends.end(), upTo) - s_ends.begin()) - 1;
				Out o(DATA, s_match);
				o.u8(slot);
				o.u32(s.sent);
				o.u32((UnsignedInt)whole);
				o.u32(whole >= 0 ? s_ends[whole] : 0);
				o.u32((UnsignedInt)s_ends.size() - 1);
				o.u32(s.order);
				o.raw(bytes, want);
				o.send(s.ip);
				s.sent += want;
				said = TRUE;
				s.toldAt = now;
			}
			if (said && (Int)s.sent == all)
				s.told = (UnsignedInt)s_ends.size();
			return;
		}
		Player *player = playerOf(slot);
		if (UATakeover_hosted(player))
		{
			if (passed(s.askedAt, 3000))
			{
				s.askedAt = now;
				toMatch(UATakeover_wrap(player->getPlayerIndex(), UATAKEOVER_AWAY));
			}
			return;
		}
		s.pulls = FALSE;
	}

	void announce()
	{
		Out o(NAME, s_match);
		o.u8(s_slot);
		o.u64(hashOf(s_secret));
		o.send(EVERYBODY);
	}

	// ---------------------------------------------------------------------------------------------
	// guest
	class Stream : public File
	{
		MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(Stream, "UAReturnStream")
	public:
		Stream() { m_open = TRUE; m_deleteOnClose = TRUE; m_access = READ | BINARY; }
		virtual Int read( void *buffer, Int bytes ) override
		{
			const Int n = max(0, min(bytes, (Int)s_record.size() - s_read));
			if (buffer && n > 0)
				memcpy(buffer, &s_record[s_read], n);
			s_read += n;
			return n;
		}
		virtual Int readChar() override { unsigned char c; return read(&c, 1) == 1 ? c : EOF; }
		virtual Int readWideChar() override { return EOF; }
		virtual Int write( const void *, Int ) override { return -1; }
		virtual Int writeFormat( const Char *, ... ) override { return -1; }
		virtual Int writeFormat( const WideChar *, ... ) override { return -1; }
		virtual Int writeChar( const Char * ) override { return -1; }
		virtual Int writeChar( const WideChar * ) override { return -1; }
		virtual Int seek( Int to, seekMode mode ) override
		{
			const Int from = mode == START ? 0 : mode == CURRENT ? s_read : (Int)s_record.size();
			s_read = max(0, min(from + to, (Int)s_record.size()));
			return s_read;
		}
		virtual Bool flush() override { return TRUE; }
		virtual void nextLine( Char *, Int ) override {}
		virtual Bool scanInt( Int& ) override { return FALSE; }
		virtual Bool scanReal( Real& ) override { return FALSE; }
		virtual Bool scanString( AsciiString& ) override { return FALSE; }
		virtual char *readEntireAndClose() override { close(); return nullptr; }
		virtual File *convertToRAMFile() override { return this; }
	};
	Stream::~Stream() {}

	Bool online() { return UARelay_state() == UARELAY_ONLINE; }

	void hello( UnsignedInt from )
	{
		if (!passed(s_helloAt, 2000))
			return;
		s_helloAt = timeGetTime();
		Out o(HELLO, s_match);
		o.u8(s_slot);
		o.u64(s_secret);
		o.u32(from);
		o.send(EVERYBODY);
	}

	Int percent()
	{
		if (!s_loaded && s_fromStart)
			return 0;
		const Int from = s_firstFrame, to = max(s_hostFrame, from + 1);
		return clamp(0, (Int)(100.0f * ((Int)TheGameLogic->getFrame() - from) / (to - from)), 100);
	}

	void coming( Int grace )
	{
		if (s_live && s_seated)
			return;
		s_comingAt = timeGetTime();
		Out o(COMING, s_match);
		o.u8(s_slot);
		o.u8(percent());
		o.u32(grace);
		o.send(EVERYBODY);
	}

	void pull( Bool now )
	{
		const UnsignedInt have = (UnsignedInt)(s_base + s_record.size());
		if (!s_hostIp || (!now && !passed(s_pulledAt, 200) && have - s_pulledHave < WINDOW / 4))
			return;
		s_pulledAt = timeGetTime();
		s_pulledHave = have;
		const UnsignedInt frame = s_stage == FOLLOWS && runs() ? TheGameLogic->getFrame() : 0;
		const Bool ready = s_stage == FOLLOWS && s_loaded && !s_seated && s_hostFrame - (Int)frame <= READY_BEHIND;
		Out o(PULL, s_match);
		o.u8(s_slot);
		o.u64(s_secret);
		o.u32(have);
		o.u32(frame);
		o.u8(ready);
		o.u32(s_checks.empty() ? 0 : s_checks.rbegin()->first);
		o.u32(s_checks.empty() ? 0 : s_checks.rbegin()->second);
		o.u32(s_orders.empty() ? s_orderNumber + 1 : s_orders.front().number);
		o.send(s_hostIp);
	}

	void sendOrder( const Order& order )
	{
		Out o(ORDER, s_match);
		o.u8(s_slot);
		o.u64(s_secret);
		o.u32(order.number);
		o.raw(order.data.data(), order.data.size());
		o.send(s_hostIp);
	}

	/// no way back into that match any more
	void forget()
	{
		s_stage = NOT;
		s_hostIp = s_match = 0;
		s_live = s_seated = s_loaded = s_again = FALSE;
		s_record.clear();
		s_orders.clear();
		dropNote();
		bind(FALSE);
	}

	void giveUp( const wchar_t *ukrainian, const wchar_t *english )
	{
		fprintf(stderr, "[UA_RETURN] over: %ls\n", english);
		const Bool inMatch = s_stage == FOLLOWS && runs();
		forget();
		if (inMatch)
			TheGameLogic->exitGame();
		if (!TheGlobalData->m_headless)
			MessageBoxOk(UnicodeString(UA_T(L"\u041f\u041e\u0412\u0415\u0420\u041d\u0415\u041d\u041d\u042f \u0412 \u0411\u0406\u0419", L"BACK TO THE BATTLE")), UnicodeString(UA_T(ukrainian, english)), nullptr);
	}

	void saysYes()
	{
		s_boxOpen = FALSE;
		if (s_stage != ASKS)
			return;
		s_stage = FETCHES;
		s_heardAt = s_silentSince = timeGetTime();
		coming(LOADING_S);
		pull(TRUE);
	}

	void saysNo()
	{
		s_boxOpen = FALSE;
		forget();
	}

	/// a match over the network turns into one that follows a host, in the same frame
	void stepOver()
	{
		TheDisconnectMenu->hideScreen();
		UAPause_reset();
		TheRecorder->uaFollow();
		delete TheNetwork;
		TheNetwork = nullptr;
		s_stage = FOLLOWS;
		s_loaded = TRUE;
		s_fromStart = s_full = FALSE;
		s_firstFrame = TheGameLogic->getFrame();
		if (s_file)
		{
			fclose(s_file);
			s_file = nullptr;
		}
		fprintf(stderr, "[UA_RETURN] follows a host from frame %d\n", s_firstFrame);
	}

	/// the world here is not the one of the others: leave it and play their record from its first frame
	void startOver()
	{
		fprintf(stderr, "[UA_RETURN] the states differ, once more from the first frame\n");
		s_stage = ASKS;
		s_again = s_fromStart = TRUE;
		s_hostIp = 0;
		s_live = s_seated = s_loaded = FALSE;
		s_record.clear();
		s_orders.clear();
		s_orderNumber = 0;
		TheGameLogic->exitGame();
	}

	void onOffer( UnsignedInt ip, In& in )
	{
		const UnsignedInt slot = in.u8(), answer = in.u8(), place = in.u32(), frame = in.u32(), left = in.u32();
		if (!in.ok || (Int)slot != s_slot)
			return;
		UnsignedInt due[MAX_SLOTS];
		for (UnsignedInt& d : due)
			d = in.u32();
		for (Int i = 0; i < MAX_SLOTS && answer == YES; ++i)
		{
			const Bool known = in.u8() != 0;
			const U64 hash = in.u64();
			const UnsignedInt at = in.u32();
			if (in.ok && known && i != s_slot)
			{
				s_seats[i].known = TRUE;
				s_seats[i].hash = hash;
				s_seats[i].at = at;
			}
		}
		const Int pauses = (Int)in.u8();
		const UnsignedInt pausedAgo = in.u32();
		if (answer == DIFFERS && s_hostIp == ip)
		{
			if (s_stage == FOLLOWS && !s_full)
			{
				startOver();
				return;
			}
			giveUp(L"\u0421\u0442\u0430\u043d \u0431\u043e\u044e \u043d\u0430 \u0446\u044c\u043e\u043c\u0443 \u043a\u043e\u043c\u043f\u02bc\u044e\u0442\u0435\u0440\u0456 \u043d\u0435 \u0437\u0431\u0456\u0433\u0441\u044f \u0437 \u0434\u0440\u0443\u0437\u044f\u043c\u0438. \u0410\u0440\u043c\u0456\u0454\u044e \u0434\u0430\u043b\u0456 \u043a\u0435\u0440\u0443\u0454 \u0431\u043e\u0442.", L"The state of the battle on this computer differs from that of the others. A bot goes on leading the army.");
			return;
		}
		const Bool wants = s_hostIp == 0 && (s_stage == ASKS || s_stage == FOLLOWS || (s_stage == NOT && TheNetwork));
		if (!wants)
			return;
		if (answer == GONE || answer == LATE)
		{
			if (s_stage == ASKS)
				giveUp(answer == LATE ? L"5 \u0445\u0432\u0438\u043b\u0438\u043d \u043c\u0438\u043d\u0443\u043b\u043e. \u0410\u0440\u043c\u0456\u0454\u044e \u0434\u043e \u043a\u0456\u043d\u0446\u044f \u043a\u0435\u0440\u0443\u0454 \u0431\u043e\u0442." : L"\u0426\u0435\u0439 \u0431\u0456\u0439 \u0434\u043b\u044f \u0442\u0435\u0431\u0435 \u0432\u0436\u0435 \u0437\u0430\u043a\u0456\u043d\u0447\u0435\u043d\u043e.",
					answer == LATE ? L"5 minutes are over. A bot leads the army to the end." : L"This battle is over for you.");
			else if (s_stage == FOLLOWS)
				giveUp(L"\u0426\u0435\u0439 \u0431\u0456\u0439 \u0434\u043b\u044f \u0442\u0435\u0431\u0435 \u0432\u0436\u0435 \u0437\u0430\u043a\u0456\u043d\u0447\u0435\u043d\u043e.", L"This battle is over for you.");
			return;
		}
		if (answer != YES)
			return;
		s_hostIp = ip;
		s_heardAt = s_silentSince = timeGetTime();
		s_hostFrame = frame;
		if (s_stage == ASKS)
		{
			UAPause_setUsed(pauses, pausedAgo);
			s_record.clear();
			s_base = s_read = 0;
			s_complete = -1;
			s_completeEnd = 0;
			fprintf(stderr, "[UA_RETURN] the match goes on at frame %u, %u s left\n", frame, left);
			if (TheGlobalData->m_headless || s_again || (getenv("UA_SELFTEST") && !getenv("UA_SELFTEST_ASKS")))
				saysYes();
			else
			{
				UnicodeString words;
				words.format(UA_T(L"\u0422\u0432\u0456\u0439 \u0431\u0456\u0439 \u0449\u0435 \u0442\u0440\u0438\u0432\u0430\u0454, \u0430\u0440\u043c\u0456\u0454\u044e \u043a\u0435\u0440\u0443\u0454 \u0431\u043e\u0442. \u041f\u043e\u0432\u0435\u0440\u043d\u0443\u0442\u0438\u0441\u044f? \u041b\u0438\u0448\u0438\u043b\u043e\u0441\u044f %d:%02d", L"Your battle still goes on, a bot leads the army. Return? %d:%02d left"), left / 60, left % 60);
				s_boxOpen = TRUE;
				MessageBoxYesNo(UnicodeString(UA_T(L"\u041f\u041e\u0412\u0415\u0420\u041d\u0423\u0422\u0418\u0421\u042f \u0412 \u0411\u0406\u0419", L"BACK TO THE BATTLE")), words, saysYes, saysNo);
			}
			return;
		}
		if (s_stage == NOT)
		{
			stepOver();
			for (Int i = 0; i < MAX_SLOTS; ++i)
				if (Player *p = playerOf(i))
					if (due[i] >= (UnsignedInt)s_firstFrame && due[i] != 0 && !UATakeover_leads(p))
						UATakeover_setDue(p->getPlayerIndex(), due[i]);
			s_record.clear();
			s_read = 0;
			s_complete = s_firstFrame - 1;
			UAPause_setUsed(pauses, pausedAgo);
		}
		else
			s_record.resize(max(0, min((Int)s_record.size(), s_completeEnd)));
		// from the first frame that is not here yet, counted in the record of this host
		s_base = (Int)place - (Int)s_record.size();
		s_completeEnd = (Int)s_record.size();
		pull(TRUE);
	}

	void onData( UnsignedInt ip, In& in )
	{
		const UnsignedInt slot = in.u8();
		const Int place = (Int)in.u32(), whole = (Int)in.u32(), wholeEnd = (Int)in.u32(), last = (Int)in.u32();
		const UnsignedInt order = in.u32();
		if (!in.ok || (Int)slot != s_slot || ip != s_hostIp || s_stage < FETCHES)
			return;
		s_heardAt = s_silentSince = timeGetTime();
		s_hostFrame = max(s_hostFrame, last);
		while (!s_orders.empty() && s_orders.front().number <= order)
			s_orders.pop_front();
		const Int have = s_base + (Int)s_record.size();
		if (place > have)
			return;
		const Int known = have - place;
		if (known < (Int)in.left())
			s_record.insert(s_record.end(), in.p + known, in.end);
		if (whole > s_complete)
			s_grownAt = timeGetTime();
		if (whole > s_complete && wholeEnd <= s_base + (Int)s_record.size())
		{
			s_complete = whole;
			s_completeEnd = wholeEnd - s_base;
		}
		pull(FALSE);
	}

	void say( Int slot, const UnicodeString& text, Int mask )
	{
		Player *from = playerOf(slot);
		if (from && text.str() && text.str()[0] == 0x7f)		// a pause, a mark, a drawing
		{
			UAPause_handleChat(text, from->getPlayerDisplayName());
			return;
		}
		if (from && s_slot >= 0 && (mask & (1 << s_slot)))
		{
			Bool allies = FALSE;
			for (Int i = 0; i < MAX_SLOTS; ++i)
				allies = allies || (playerOf(i) && !(mask & (1 << i)));
			UAChat_say(from, from->getPlayerDisplayName(), allies, text);
		}
	}

	/// the others are gone, his line is there: he plays it to the end, bots lead every other army
	void goesOnAlone()
	{
		s_alone = TRUE;
		fprintf(stderr, "[UA_RETURN] nobody else is left, goes on alone from frame %u\n", TheGameLogic->getFrame());
		Player *own = playerOf(s_slot);
		for (Int i = 0; i < MAX_SLOTS; ++i)
			if (Player *p = playerOf(i))
				if (p != own && p->getPlayerType() == PLAYER_HUMAN)
					UATakeover_begin(p, TRUE);
		if (UATakeover_leads(own))
		{
			GameMessage *msg = UATakeover_wrap(own->getPlayerIndex(), UATAKEOVER_BACK);
			UATakeover_seat(msg);
			deleteInstance(msg);
		}
	}

	void receive()
	{
		static std::vector<unsigned char> buffer(0x10000);
		UnsignedInt ip = 0;
		UnsignedShort port = 0;
		for (Int n = 0; n < 400; ++n)
		{
			const Int size = UARelay_read(buffer.data(), (UnsignedInt)buffer.size(), PORT, &ip, &port);
			if (size <= 0)
				return;
			In in(buffer.data(), size);
			if (in.u8() != 'U' || in.u8() != 'R')
				continue;
			const UnsignedInt kind = in.u8(), match = in.u32();
			if (!in.ok || match != s_match || !s_match)
				continue;
			switch (kind)
			{
				case NAME:
				{
					const UnsignedInt slot = in.u8();
					const U64 hash = in.u64();
					if (in.ok && slot < MAX_SLOTS && !s_seats[slot].known)
					{
						s_seats[slot].known = TRUE;
						s_seats[slot].hash = hash;
					}
					break;
				}
				case HELLO: onHello(ip, in); break;
				case OFFER: onOffer(ip, in); break;
				case COMING:
				{
					const UnsignedInt slot = in.u8(), part = in.u8(), grace = in.u32();
					if (in.ok && slot < MAX_SLOTS && s_seats[slot].known && !s_seats[slot].forGood)
					{
						s_seats[slot].comingUntil = timeGetTime() + min(grace, (UnsignedInt)LOADING_S) * 1000;
						s_seats[slot].percent = part;
					}
					break;
				}
				case PULL: onPull(ip, in); break;
				case DATA: onData(ip, in); break;
				case ORDER: onOrder(in); break;
				case SAY:
				{
					const UnsignedInt slot = in.u8(), mask = in.u32();
					const UnicodeString text = in.words();
					if (!in.ok || slot >= MAX_SLOTS)
						break;
					if (s_stage == FOLLOWS && ip == s_hostIp)
						say(slot, text, mask);
					else if (TheNetwork && isMine(slot) && s_seats[slot].ip == ip)
					{
						// the others see who has really said it
						UnicodeString line;
						line.concat((WideChar)1);
						line.concat((WideChar)(L'0' + slot));
						line.concat(UAPause_refit(text));
						TheNetwork->sendChat(line, mask);
					}
					break;
				}
				case HERE:
				{
					const UnsignedInt slot = in.u8();
					const U64 secret = in.u64();
					if (in.ok && slot < MAX_SLOTS && (Int)slot != s_slot && s_seats[slot].known && s_seats[slot].hash == hashOf(secret))
						s_seats[slot].at = ip;
					break;
				}
				default: break;
			}
		}
	}

	// the match has just begun, or a restarted game looks into its note
	void tickMenu()
	{
		static Bool s_looked = FALSE;
		if (s_stage == NOT && !s_looked)
		{
			s_looked = TRUE;
			Note n;
			if (!UARelay_enabled() || !readNote(n))
				return;
			if (time(nullptr) - n.time > LEFT_MS / 1000 + 90 || time(nullptr) < n.time - 60)
			{
				dropNote();
				return;
			}
			s_match = n.match;
			s_slot = n.slot;
			s_secret = n.secret;
			s_stage = ASKS;
			s_fromStart = TRUE;
			s_silentSince = timeGetTime();
			bind(TRUE);
			fprintf(stderr, "[UA_RETURN] this seat was not left: slot %d of match %08X\n", s_slot, s_match);
		}
		if (s_stage == NOT)
			return;
		if (TheNetwork)						// another match begins
		{
			forget();
			return;
		}
		if (s_stage == ASKS && !s_hostIp)
		{
			hello(0);
			if (online() && passed(s_silentSince, 90000))		// nobody plays that match any more
			{
				forget();
				return;
			}
			else if (!online())
				s_silentSince = timeGetTime();
		}
		if (s_stage == ASKS && s_hostIp && passed(s_comingAt, 4000))
			coming(12);								// while the question is on the screen
		if (s_stage == FETCHES)
		{
			if (passed(s_comingAt, 4000))
				coming(LOADING_S);
			pull(FALSE);
			if (passed(s_heardAt, 20000))
			{
				giveUp(L"\u041d\u0435 \u0432\u0434\u0430\u043b\u043e\u0441\u044f \u043e\u0442\u0440\u0438\u043c\u0430\u0442\u0438 \u0431\u0456\u0439 \u0432\u0456\u0434 \u0434\u0440\u0443\u0437\u0456\u0432.", L"The battle could not be fetched from the others.");
				return;
			}
			if (s_complete > 0 && s_hostFrame - s_complete < 90)
			{
				fprintf(stderr, "[UA_RETURN] %u bytes are here, up to frame %d\n", (UnsignedInt)s_record.size(), s_complete);
				coming(LOADING_S);
				s_stage = FOLLOWS;
				s_loaded = FALSE;
				s_firstFrame = 0;
				s_again = FALSE;
				s_full = TRUE;
				s_checks.clear();
				TheShell->hideShell();
				if (!TheRecorder->playbackFile(RECORD))
					giveUp(L"\u041d\u0435 \u0432\u0434\u0430\u043b\u043e\u0441\u044f \u0432\u0456\u0434\u043a\u0440\u0438\u0442\u0438 \u0431\u0456\u0439.", L"The battle could not be opened.");
			}
		}
	}

	void tickPlays()
	{
		const UnsignedInt now = timeGetTime();
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (s_stage != NOT)						// the note was about an older match, this one has begun meanwhile
			forget();
		if (!s_match)
		{
			if (!TheGameInfo || !UARelay_enabled() || TheNetwork->getLocalPlayerID() >= MAX_SLOTS || frame < 2)
				return;
			for (Seat& s : s_seats)
				s = Seat();
			s_orders.clear();
			s_orderNumber = 0;
			s_match = matchOf(TheGameInfo);
			s_slot = TheNetwork->getLocalPlayerID();
			std::random_device rd;
			s_secret = (U64)rd() << 32 | rd();
			s_stage = NOT;
			s_hostIp = 0;
			s_live = s_seated = s_alone = FALSE;
			bind(TRUE);
			writeNote();
			s_saved = now;
			s_named = 0;
		}
		if (s_named == 0 || now - s_named > (frame < 1800 ? 3000u : 20000u))
		{
			s_named = now;
			announce();
		}
		if (now - s_saved > 20000)
		{
			s_saved = now;
			writeNote();
		}
		// does the battle stand here?
		if (frame != s_standFrame || UAPause_isResting())
		{
			s_standFrame = frame;
			s_standSince = now;
		}
		else if (online() && passed(s_standSince, STANDS_MS))
			hello(frame);
		if (!s_ends.empty())
			for (Int i = 0; i < MAX_SLOTS; ++i)
				if (s_seats[i].pulls)
					feed(i);
	}

	void takeSeat()
	{
		s_live = TRUE;
		Player *own = playerOf(s_slot);
		if (s_fromStart)
		{
			UAReplay_ended();
			TheRecorder->uaTakesPart(s_slot);
			TheGameLogic->setGameMode(GAME_LAN);
			rts::changeLocalPlayer(own);
			TheVictoryConditions->cachePlayerPtrs();
			ShowControlBar(TRUE);
			if (const Object *home = UAOtaman::home(own))
				TheTacticalView->lookAt(home->getPosition());
			s_fromStart = FALSE;
			writeNote();
			s_saved = timeGetTime();
		}
		s_hereAt = 0;
		fprintf(stderr, "[UA_RETURN] at the controls again, frame %u of %d\n", TheGameLogic->getFrame(), s_hostFrame);
	}

	void tickFollows()
	{
		const UnsignedInt now = timeGetTime();
		if (s_alone)
		{
			if (s_seated && !s_live)
				takeSeat();
			return;
		}
		if (!s_loaded && runs() && TheGameLogic->getFrame() > 0)
		{
			s_loaded = TRUE;
			s_heardAt = s_silentSince = now;		// loading has taken all the time
		}
		Player *own = playerOf(s_slot);
		if (s_loaded && s_seated && UATakeover_leads(own))		// the host had not heard anything for too long
			s_seated = s_live = FALSE;
		// an earlier return of his is in the record too: only the one at its end counts
		if (s_loaded && s_seated && !s_live && s_hostFrame - (Int)TheGameLogic->getFrame() <= 3 * READY_BEHIND)
			takeSeat();
		if (s_loaded && now - s_saved > 20000)
		{
			s_saved = now;
			writeNote();
		}
		if (s_loaded && s_hostIp && passed(s_heardAt, GUEST_PATIENCE_MS))
		{
			fprintf(stderr, "[UA_RETURN] the host is silent at frame %u\n", TheGameLogic->getFrame());
			s_hostIp = 0;
		}
		if (!s_hostIp)
		{
			hello(s_complete + 1);
			if (!online())
			{
				if (passed(s_silentSince, LEFT_MS))
					giveUp(L"5 \u0445\u0432\u0438\u043b\u0438\u043d \u0431\u0435\u0437 \u0437\u0432\u02bc\u044f\u0437\u043a\u0443. \u0410\u0440\u043c\u0456\u0454\u044e \u0434\u043e \u043a\u0456\u043d\u0446\u044f \u043a\u0435\u0440\u0443\u0454 \u0431\u043e\u0442.", L"5 minutes without a connection. A bot leads the army to the end.");
			}
			else if (s_loaded && passed(s_silentSince, ALONE_MS) && (Int)TheGameLogic->getFrame() > s_complete)
				goesOnAlone();
			return;
		}
		if (passed(s_comingAt, 4000))
			coming(12);
		if (s_live && (s_hereAt == 0 || passed(s_hereAt, 5000)))		// his address may be a new one, the voice needs it
		{
			s_hereAt = now;
			Out o(HERE, s_match);
			o.u8(s_slot);
			o.u64(s_secret);
			o.send(EVERYBODY);
		}
		pull(FALSE);
		if (!s_orders.empty() && now - s_ordersSentAt > 1000)
		{
			s_ordersSentAt = now;
			for (const Order& order : s_orders)
				sendOrder(order);
		}
	}
}

// -------------------------------------------------------------------------------------------------
void UAReturn_tick()
{
	if (!TheGameLogic || !TheGlobalData || !TheRecorder)
		return;
	if (s_bound)
		receive();
	if (s_stage == FOLLOWS)
		tickFollows();
	else if (!runs())
		tickMenu();
	else if (TheNetwork)
		tickPlays();
}

void UAReturn_matchOver()
{
	if (s_again)											// left only to begin the record anew
	{
		s_checks.clear();
		s_silentSince = timeGetTime();
		return;
	}
	if (s_stage == FOLLOWS && !s_loaded)			// the menu's own battle makes room for the match
		return;
	if (!runs() && s_stage != FOLLOWS)
		return;
	if (s_stage == FOLLOWS)
		UAPause_reset();
	if (s_match)
		dropNote();
	if (s_file)
		fclose(s_file);
	s_file = nullptr;
	s_match = 0;
	s_stage = NOT;
	s_hostIp = 0;
	s_live = s_seated = s_alone = s_loaded = FALSE;
	s_ends.clear();
	s_checks.clear();
	s_record.clear();
	s_orders.clear();
	bind(FALSE);
}

Bool UAReturn_isOpen()
{
	if (!TheNetwork)
		return FALSE;
	for (const Seat& s : s_seats)
		if ((s.away || s.restarted) && !s.forGood && s.comingUntil != 0 && (Int)(s.comingUntil - timeGetTime()) > 0)
			return TRUE;
	return FALSE;
}

void UAReturn_recorded( File *record, Bool grown )
{
	const size_t frame = TheGameLogic->getFrame();
	if (frame + 1 < s_ends.size())
		s_ends.clear();
	if (s_ends.empty())
		record->flush();
	const Int end = grown || s_ends.empty() ? record->seek(0, File::CURRENT) : s_ends.back();
	s_ends.resize(frame + 1, s_ends.empty() ? end : s_ends.back());
	s_ends[frame] = end;
}

void UAReturn_checksum( UnsignedInt frame, UnsignedInt crc )
{
	if (frame > 0 && (TheNetwork || s_stage == FOLLOWS))
		s_checks[frame] = crc;
	else if (frame == 0)
		s_checks.clear();
}

void UAReturn_away( Player *player, Bool forGood )
{
	const Int slot = ThePlayerList->getSlotIndex(player->getPlayerIndex());
	if (slot < 0 || slot >= MAX_SLOTS)
		return;
	Seat& s = s_seats[slot];
	s.away = TRUE;
	s.forGood = forGood;
	s.restarted = FALSE;
	s.since = timeGetTime();
	s.awayFrame = TheGameLogic->getFrame();
}

Bool UAReturn_restarted( Int slot )
{
	return slot >= 0 && slot < MAX_SLOTS && s_match && s_seats[slot].restarted;
}

Bool UAReturn_carriesChat( const UnicodeString& text, UnicodeString& plain, Int& slot )
{
	const WideChar *p = text.str();
	if (!p || p[0] != 1 || p[1] < L'0' || p[1] >= L'0' + MAX_SLOTS || !UATakeover_hosted(playerOf(p[1] - L'0')))
		return FALSE;
	slot = p[1] - L'0';
	plain = UnicodeString(p + 2);
	return TRUE;
}

void UAReturn_heard( Int slot, Int mask, const UnicodeString& text )
{
	if (!s_match || !TheNetwork)
		return;
	for (Int i = 0; i < MAX_SLOTS; ++i)
		if ((i != slot || UAPause_command(text) != UAPAUSE_NONE) && isMine(i) && (mask & (1 << i)))
		{
			Out o(SAY, s_match);
			o.u8(slot);
			o.u32(mask);
			o.words(text);
			o.send(s_seats[i].ip);
		}
}

// -------------------------------------------------------------------------------------------------
Bool UAReturn_follows() { return s_stage == FOLLOWS; }
Bool UAReturn_catchesUp() { return s_stage == FOLLOWS && !s_live; }
Bool UAReturn_stands() { return UAReturn_live() && !s_alone && s_complete < (Int)TheGameLogic->getFrame() && passed(s_grownAt, 1500); }
Bool UAReturn_live() { return s_stage == FOLLOWS && s_live; }

Int UAReturn_framesDue( Real seconds )
{
	const Int frame = TheGameLogic->getFrame();
	TheFramePacer->setLogicTimeScaleFps(LOGICFRAMES_PER_SECOND);
	TheFramePacer->enableLogicTimeScale(TRUE);
	const Int there = s_alone ? 1000 : s_complete - frame + 1;		// frames that may run
	if (s_alone && TheGameLogic->isGamePaused())
		return 0;
	if (UAPause_isActive() && (!s_live || s_alone || (there > 0 && UAPause_isResting())))		// the others are past it
		UAPause_goesOn();
	if (s_live && !s_alone && UAPause_blocksFrame(frame))
		return 0;
	if (!s_live && !s_alone)
		return max(0, there);
	// a little behind the host, so that a late packet is not seen; faster when it is more
	const Real rate = LOGICFRAMES_PER_SECOND * (s_alone || there <= LIVE_BEHIND ? 1.0f : 1.0f + 0.15f * (there - LIVE_BEHIND));
	s_owed = min(s_owed + min(seconds, 0.25f) * rate, max(2.0, rate * 0.1));
	const Int due = min((Int)s_owed, max(0, there));
	s_owed -= due;
	return due;
}

Bool UAReturn_enough( UnsignedInt started ) { return passed(started, s_live ? LIVE_PICTURE_MS : PICTURE_MS); }

File *UAReturn_openRecord( const char *name )
{
	if (!name || strcmp(name, RECORD) != 0)
		return nullptr;
	return newInstance(Stream);
}

Bool UAReturn_hasMore() { return s_read < s_completeEnd; }

void UAReturn_order( const GameMessage *msg )
{
	if (!s_live || !s_hostIp || msg->getType() == GameMessage::MSG_LOGIC_CRC || msg->getType() == GameMessage::MSG_SET_REPLAY_CAMERA)
		return;
	Out o(ORDER, 0);
	o.b.clear();
	o.u32(msg->getType());
	o.u8(msg->getArgumentCount());
	for (Int i = 0; i < msg->getArgumentCount(); ++i)
	{
		const GameMessageArgumentType& a = *msg->getArgument(i);
		const GameMessageArgumentDataType type = msg->getArgumentDataType(i);
		auto bits = []( Real r ) { UnsignedInt x; memcpy(&x, &r, sizeof(x)); return x; };
		UnsignedInt v[4] = { 0, 0, 0, 0 };
		switch (type)
		{
			case ARGUMENTDATATYPE_REAL: v[0] = bits(a.real); break;
			case ARGUMENTDATATYPE_BOOLEAN: v[0] = a.boolean ? 1 : 0; break;
			case ARGUMENTDATATYPE_LOCATION: v[0] = bits(a.location.x); v[1] = bits(a.location.y); v[2] = bits(a.location.z); break;
			case ARGUMENTDATATYPE_PIXEL: v[0] = a.pixel.x; v[1] = a.pixel.y; break;
			case ARGUMENTDATATYPE_PIXELREGION: v[0] = a.pixelRegion.lo.x; v[1] = a.pixelRegion.lo.y; v[2] = a.pixelRegion.hi.x; v[3] = a.pixelRegion.hi.y; break;
			case ARGUMENTDATATYPE_WIDECHAR: v[0] = a.wChar; break;
			default: v[0] = (UnsignedInt)a.integer; break;
		}
		o.u8(type);
		for (UnsignedInt x : v)
			o.u32(x);
	}
	s_orders.push_back({ ++s_orderNumber, o.b });
	s_ordersSentAt = timeGetTime();
	sendOrder(s_orders.back());
}

Bool UAReturn_isAlone() { return s_alone; }
Bool UAReturn_beginsAnew() { return s_again; }

void UAReturn_seated( Player *player )
{
	if (s_stage == FOLLOWS && ThePlayerList->getSlotIndex(player->getPlayerIndex()) == s_slot)
		s_seated = TRUE;
	const Int slot = ThePlayerList->getSlotIndex(player->getPlayerIndex());
	if (slot >= 0 && slot < MAX_SLOTS)
	{
		s_seats[slot].away = FALSE;
		s_seats[slot].comingUntil = 0;
	}
}

Bool UAReturn_say( const UnicodeString& text, Int mask )
{
	if (!s_live || s_alone)
		return FALSE;
	Out o(SAY, s_match);
	o.u8(s_slot);
	o.u32(mask);
	o.words(text);
	o.send(s_hostIp);
	if (UAPause_command(text) == UAPAUSE_NONE)		// a pause counts once the host has said for which frame
		say(s_slot, text, mask | (1 << s_slot));
	return TRUE;
}

Bool UAReturn_sendLine( const UnicodeString& text, Int mask )
{
	if (!TheNetwork)
		return UAReturn_say(text, mask);
	TheNetwork->sendChat(text, mask);
	return TRUE;
}

UnsignedInt UAReturn_address( Int slot ) { return slot >= 0 && slot < MAX_SLOTS && s_match ? s_seats[slot].at : 0; }

UnicodeString UAReturn_whoComes()
{
	UnicodeString t;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const Seat& s = s_seats[i];
		Player *p = playerOf(i);
		if (p && TheNetwork && (s.away || s.restarted) && !s.forGood && s.comingUntil != 0 && (Int)(s.comingUntil - timeGetTime()) > 0)
			t.format(UA_T(L"%ls \u043f\u043e\u0432\u0435\u0440\u0442\u0430\u0454\u0442\u044c\u0441\u044f \u00b7 %d %%", L"%ls is on the way back \u00b7 %d %%"), p->getPlayerDisplayName().str(), s.percent);
	}
	return t;
}

void UAReturn_draw()
{
	using namespace uakit;
	if (!UAReturn_catchesUp() || !s_loaded || !TheDisplay || !scale())
		return;
	const Real part = percent() / 100.0f;
	TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), rgb(0x0d110b));
	text("return title", UnicodeString(UA_T(L"\u041f\u041e\u0412\u0415\u0420\u0422\u0410\u0404\u041c\u041e\u0421\u042f \u0412 \u0411\u0406\u0419", L"BACK TO THE BATTLE")), TITLE, 44.0f, 140.0f, 270.0f, 1000.0f, 60.0f, 0, rgb(AMBER));
	fill(340.0f, 352.0f, 600.0f, 12.0f, rgb(0x232a1c));
	fill(340.0f, 352.0f, 600.0f * part, 12.0f, rgb(AMBER));
	UnicodeString t;
	if (!s_hostIp)
		t = UnicodeString(UA_T(L"\u041d\u0435\u043c\u0430\u0454 \u0437\u0432\u02bc\u044f\u0437\u043a\u0443, \u043f\u0456\u0434\u043a\u043b\u044e\u0447\u0430\u0454\u043c\u043e\u0441\u044f \u0437\u043d\u043e\u0432\u0443", L"No connection, trying again"));
	else
		t.format(UA_T(L"\u041d\u0430\u0437\u0434\u043e\u0433\u0430\u043d\u044f\u0454\u043c\u043e \u0434\u0440\u0443\u0437\u0456\u0432 \u00b7 %d %%", L"Catching up with the others \u00b7 %d %%"), percent());
	text("return part", t, STRONG, 20.0f, 140.0f, 380.0f, 1000.0f, 30.0f, 0, rgb(TEXT));
	text("return bot", UnicodeString(UA_T(L"\u0410\u0440\u043c\u0456\u0454\u044e \u043f\u043e\u043a\u0438 \u043a\u0435\u0440\u0443\u0454 \u0431\u043e\u0442", L"A bot leads the army until then")), BODY, 18.0f, 140.0f, 414.0f, 1000.0f, 28.0f, 0, rgb(MUTED));
}
