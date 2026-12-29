// UA build: the search for an online match, see UAFind.h. The words of the server: online/src/find.js on the main branch.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/MultiplayerSettings.h"
#include "Common/OptionPreferences.h"
#include "Common/PlayerTemplate.h"
#include "Common/UserPreferences.h"
#include "GameLogic/UAArmies.h"
#include "GameNetwork/LANAPI.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/LANGameInfo.h"
#include "GameNetwork/UABattleFiles.h"
#include "GameNetwork/UAFind.h"
#include "GameNetwork/UARelay.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

extern Bool LANbuttonPushed;		// LanLobbyMenu.cpp
void StartPressed();						// LanGameOptionsMenu.cpp

namespace
{
	// ------------------------------------------------------------------------------------------------ the little JSON that is needed
	struct Json
	{
		std::string text;							// a string
		double number = 0.0;					// a number, true = 1
		std::vector<std::pair<std::string, Json>> fields;
		std::vector<Json> items;

		const Json& operator[]( const char *name ) const
		{
			static const Json s_none;
			for (const auto& f : fields)
				if (f.first == name)
					return f.second;
			return s_none;
		}
		Int integer() const { return number > -2.0e9 && number < 2.0e9 ? (Int)number : 0; }
	};

	void addUtf8( std::string& out, UnsignedInt c )
	{
		if (c < 0x80)
			out += (char)c;
		else if (c < 0x800)
		{
			out += (char)(0xC0 | (c >> 6));
			out += (char)(0x80 | (c & 63));
		}
		else
		{
			out += (char)(0xE0 | (c >> 12));
			out += (char)(0x80 | ((c >> 6) & 63));
			out += (char)(0x80 | (c & 63));
		}
	}

	struct Reader
	{
		const char *p;
		Int depth = 0;

		void blanks() { while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') ++p; }
		Bool take( char c ) { blanks(); if (*p != c) return FALSE; ++p; return TRUE; }

		Bool string( std::string& out )
		{
			if (!take('"'))
				return FALSE;
			for (; *p && *p != '"'; ++p)
			{
				if (*p != '\\')
				{
					out += *p;
					continue;
				}
				++p;
				if (*p == 'u')
				{
					UnsignedInt c = 0;
					for (Int i = 0; i < 4; ++i)
					{
						const char d = p[1];
						const Int v = d >= '0' && d <= '9' ? d - '0' : d >= 'a' && d <= 'f' ? d - 'a' + 10 : d >= 'A' && d <= 'F' ? d - 'A' + 10 : -1;
						if (v < 0)
							return FALSE;
						c = c * 16 + v;
						++p;
					}
					addUtf8(out, c);
				}
				else if (!*p)
					return FALSE;
				else
					out += *p == 'n' ? '\n' : *p == 't' ? '\t' : *p;
			}
			return take('"');
		}

		Bool value( Json& out )
		{
			if (++depth > 8)
				return FALSE;
			blanks();
			Bool ok = TRUE;
			if (*p == '"')
				ok = string(out.text);
			else if (*p == '{' || *p == '[')
			{
				const Bool object = *p == '{';
				const char end = object ? '}' : ']';
				++p;
				if (!take(end))
					do
					{
						std::string name;
						Json v;
						ok = (!object || (string(name) && take(':'))) && value(v);
						if (!ok)
							break;
						if (object)
							out.fields.push_back(std::make_pair(name, v));
						else
							out.items.push_back(v);
					}
					while (take(','));
				ok = ok && (p[-1] == end || take(end));
			}
			else if (strncmp(p, "true", 4) == 0) { out.number = 1.0; p += 4; }
			else if (strncmp(p, "false", 5) == 0) p += 5;
			else if (strncmp(p, "null", 4) == 0) p += 4;
			else
			{
				char *end = nullptr;
				out.number = strtod(p, &end);
				ok = end != p;
				p = end;
			}
			--depth;
			return ok;
		}
	};

	UnicodeString wide( const std::string& s )
	{
		UnicodeString out;
		for (size_t i = 0; i < s.size(); )
		{
			UnsignedInt c = (unsigned char)s[i++];
			const Int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
			c = more == 3 ? c & 7 : more == 2 ? c & 15 : more == 1 ? c & 31 : c;
			for (Int k = 0; k < more && i < s.size(); ++k)
				c = (c << 6) | ((unsigned char)s[i++] & 63);
			if (c >= 32 && c < 0x10000)
				out.concat((WideChar)c);
		}
		return out;
	}

	std::string quoted( const UnicodeString& s )
	{
		std::string out = "\"";
		for (const WideChar *c = s.str(); *c; ++c)
		{
			if (*c == L'"' || *c == L'\\')
				out += '\\';
			if (*c >= 32)
				addUtf8(out, (UnsignedInt)*c & 0xFFFF);
		}
		return out + "\"";
	}

	// ------------------------------------------------------------------------------------------------ what is known
	const Int ALL_MODES = 7;
	const UnsignedInt ENTER_MS = 45000, READY_MS = 700, SETTLE_MS = 1000, START_MS = 12000;

	Bool s_loaded = FALSE;
	Int s_modes = ALL_MODES;				// a bit for each mode
	Bool s_sides[2] = { TRUE, TRUE };
	AsciiString s_armies[2];
	Bool s_botsToo = TRUE;

	UnsignedInt s_visit = 0;				// of the socket; another one means that the server knows nothing about us
	Bool s_wanted = FALSE;					// the search was started here and goes on after a lost connection
	Bool s_searching = FALSE;
	UnsignedInt s_since = 0, s_until = 0;
	Int s_counts[UAFIND_MODES] = { 0, 0, 0 };
	UAFindNote s_note = UAFINDNOTE_NONE;
	AsciiString s_code;
	std::vector<UAFindMember> s_members;
	unsigned char s_key[32];
	Bool s_hasKey = FALSE;

	void takeKey( const std::string& hex )
	{
		if (hex.size() != 2 * sizeof(s_key) || strspn(hex.c_str(), "0123456789abcdef") != hex.size())
			return;
		for (size_t i = 0; i < sizeof(s_key); ++i)
			s_key[i] = (unsigned char)strtoul(hex.substr(2 * i, 2).c_str(), nullptr, 16);
		s_hasKey = TRUE;
	}
	std::vector<UAFindSeat> s_seats;
	Bool s_found = FALSE;
	Int s_mode = 0, s_foundBots = 0;

	Bool s_entering = FALSE, s_inRoom = FALSE, s_created = FALSE, s_played = FALSE, s_return = FALSE;
	UnsignedInt s_enterSince = 0, s_hostIP = 0, s_asked = 0, s_changed = 0, s_started = 0;

	UnsignedInt now() { return timeGetTime(); }
	Bool passed( UnsignedInt since, UnsignedInt ms ) { return now() - since >= ms; }

	UnicodeString ownName()
	{
		LANPreferences pref;
		UnicodeString name = pref.getUserName();
		name.truncateTo(g_lanPlayerNameLength);
		return name;
	}

	void load()
	{
		if (s_loaded)
			return;
		s_loaded = TRUE;
		OptionPreferences pref;
		s_modes = pref.getInt("UAFindModes", ALL_MODES) & ALL_MODES;
		if (!s_modes)
			s_modes = ALL_MODES;
		const Int sides = pref.getInt("UAFindSides", 3) & 3;
		s_sides[0] = sides != 2;
		s_sides[1] = sides != 1;
		s_armies[0] = pref.getAsciiString("UAFindWest", AsciiString::TheEmptyString);
		s_armies[1] = pref.getAsciiString("UAFindEast", AsciiString::TheEmptyString);
		s_botsToo = pref.getInt("UAFindBots", 1) != 0;
	}

	void save()
	{
		OptionPreferences pref;
		pref.setInt("UAFindModes", s_modes);
		pref.setInt("UAFindSides", (s_sides[0] ? 1 : 0) | (s_sides[1] ? 2 : 0));
		pref.setAsciiString("UAFindWest", s_armies[0]);
		pref.setAsciiString("UAFindEast", s_armies[1]);
		pref.setInt("UAFindBots", s_botsToo ? 1 : 0);
		pref.write();
	}

	/// the version of the program and the sum of the files of the match: both must be equal, as in the rooms
	std::string version()
	{
		std::string v;
		const char *build = getenv("GENERALSUA_BUILD");
		for (Int i = 0; build && build[i] && i < 40; ++i)
			v += isalnum((unsigned char)build[i]) || build[i] == '.' || build[i] == '-' ? build[i] : '_';
		char id[16];
		snprintf(id, sizeof(id), "%s%08X", v.empty() ? "" : "-", UABattleFiles_id());
		return v + id;
	}

	void say( const std::string& text ) { UAFindSocket_send(text.c_str()); }

	void sayArmies()
	{
		std::string word[2];
		for (Int i = 0; i < 2; ++i)
			word[i] = !s_sides[i] ? "" : s_armies[i].isEmpty() ? "?" : s_armies[i].str();
		say("{\"t\":\"army\",\"west\":\"" + word[0] + "\",\"east\":\"" + word[1] + "\"}");
	}

	void saySearch()
	{
		std::string modes;
		for (Int m = 1; m <= UAFIND_MODES; ++m)
			if (UAFind_mode(m) && UAFind_modeFits(m))
				modes += (modes.empty() ? "" : ",") + std::to_string(m);
		say("{\"t\":\"search\",\"modes\":[" + modes + "],\"bots\":" + (s_botsToo ? "true" : "false") + "}");
	}

	AsciiString s_machine;				// the own one
	Int s_machineLook = 0, s_lookMax = 0;
	void sayMachine()
	{
		if (!s_machine.isEmpty())
			say("{\"t\":\"machine\",\"machine\":\"" + std::string(s_machine.str()) + "\",\"look\":" + std::to_string(s_machineLook <= s_lookMax ? s_machineLook : s_machineLook & 7) + "}");
	}

	void sayHello()
	{
		s_lookMax = 0;
		const UnsignedInt ip = UARelay_virtualIP();
		char address[32];
		snprintf(address, sizeof(address), "%u.%u.%u.%u", ip >> 24, (ip >> 16) & 255, (ip >> 8) & 255, ip & 255);
		say("{\"t\":\"hello\",\"name\":" + quoted(ownName()) + ",\"ip\":\"" + address + "\",\"code\":\"" + s_code.str() + "\"}");
		sayArmies();
		sayMachine();
	}

	void forgetSearch()
	{
		s_searching = FALSE;
		s_found = FALSE;
		s_seats.clear();
	}

	UnsignedInt addressOf( const std::string& s )
	{
		unsigned a = 0, b = 0, c = 0, d = 0;
		return sscanf(s.c_str(), "%u.%u.%u.%u", &a, &b, &c, &d) == 4 ? (a << 24) | (b << 16) | (c << 8) | d : 0;
	}

	void readSeats( const Json& m )
	{
		s_mode = min((Int)UAFIND_MODES, max(1, m["mode"].integer()));
		s_seats.clear();
		for (const Json& j : m["seats"].items)
		{
			UAFindSeat s;
			s.name = wide(j["name"].text);
			const std::string& army = j["army"].text;
			s.army = army == "?" ? "" : army.c_str();
			s.side = j["side"].text == "east" ? UA_SIDE_EAST : UA_SIDE_WEST;
			s.ready = j["ready"].number != 0.0;
			s.you = j["you"].number != 0.0;
			s.ip = addressOf(j["ip"].text);
			if (s_seats.size() < UAFIND_SEATS)
				s_seats.push_back(s);
		}
	}

	void hear( const char *text )
	{
		Json m;
		Reader reader = { text };
		if (!reader.value(m))
			return;
		const std::string& t = m["t"].text;
		if (t == "group")
		{
			s_code = m["code"].text.c_str();
			const Int most = m["lookMax"].integer();
			if (most != s_lookMax)			// first heard after every new connection: now it may hear about the soldier too
			{
				s_lookMax = most;
				if (s_machineLook > 7 && s_machineLook <= s_lookMax)
					sayMachine();
			}
			takeKey(m["key"].text);
			s_members.clear();
			for (const Json& j : m["members"].items)
			{
				UAFindMember member = { wide(j["name"].text), j["lead"].number != 0.0, j["you"].number != 0.0, j["machine"].text.c_str(), j["look"].integer() };
				s_members.push_back(member);
			}
			if (s_wanted && !s_searching && !s_found)		// the connection was lost, or it was pressed before there was one
			{
				if (UAFind_isLeader())
					saySearch();
				else
					s_wanted = FALSE;
			}
		}
		else if (t == "count")
		{
			for (size_t i = 0; i < UAFIND_MODES && i < m["modes"].items.size(); ++i)
				s_counts[i] = m["modes"].items[i].integer();
		}
		else if (t == "search")
		{
			forgetSearch();
			s_searching = TRUE;
			s_since = now() - max(0, m["waited"].integer());
			s_note = UAFINDNOTE_NONE;
		}
		else if (t == "stop")
		{
			forgetSearch();
			s_wanted = FALSE;
			const std::string& why = m["why"].text;
			s_note = why == "late" ? UAFINDNOTE_LATE : why == "refused" ? UAFINDNOTE_REFUSED : why == "left" ? UAFINDNOTE_LEFT : why == "sides" ? UAFINDNOTE_SIDES : UAFINDNOTE_NONE;
		}
		else if (t == "found")
		{
			readSeats(m);
			s_found = TRUE;
			s_foundBots = m["bots"].integer();
			s_until = now() + max(0, m["left"].integer());
		}
		else if (t == "go")
		{
			const std::string& room = m["room"].text;
			readSeats(m);
			s_hostIP = addressOf(m["host"].text);
			s_wanted = s_searching = s_found = FALSE;
			if (room.size() != 24 || !s_hostIP || strspn(room.c_str(), "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") != room.size())
				return;
			fprintf(stderr, "[UA_FIND] %d on %d, %d people, %s\n", s_mode, s_mode, (Int)s_seats.size(), s_hostIP == UARelay_virtualIP() ? "opens the room" : "joins");
			s_entering = TRUE;
			s_inRoom = s_created = FALSE;
			s_enterSince = s_asked = now();
			s_started = 0;
			UAFindSocket_close();
			UARelay_setMatch(room.c_str());
		}
		else if (t == "error")
		{
			const std::string& why = m["why"].text;
			s_note = why == "full" ? UAFINDNOTE_FULL : why == "busy" ? UAFINDNOTE_BUSY : UAFINDNOTE_CODE;
		}
	}

	const UAFindSeat *mine()
	{
		for (const UAFindSeat& s : s_seats)
			if (s.you)
				return &s;
		return nullptr;
	}

	void endEntering( Bool failed )
	{
		s_entering = FALSE;
		s_note = failed ? UAFINDNOTE_FAILED : UAFINDNOTE_NONE;
		s_return = TheLAN != nullptr;
		if (TheLAN && TheLAN->GetMyGame() && !TheLAN->GetMyGame()->isGameInProgress())
			TheLAN->RequestGameLeave();			// the list of rooms comes back and does the rest: UAFind_lobby
		else
			UAFind_lobby();
	}

	/// from the list of rooms into the room of the match
	void enter()
	{
		const UAFindSeat *me = mine();
		if (!me || passed(s_enterSince, ENTER_MS))
		{
			fprintf(stderr, "[UA_FIND] the match did not come together\n");
			endEntering(TRUE);
			return;
		}
		if (!TheLAN || TheLAN->GetMyGame() || LANbuttonPushed || UARelay_state() != UARELAY_ONLINE)
			return;
		if (TheLAN->GetMyName().compare(me->name) != 0)
		{
			TheLAN->RequestSetName(me->name);		// two people may have the same name, in the room they must not
			return;
		}
		if (s_hostIP == UARelay_virtualIP())
		{
			if (!s_created)
				TheLAN->RequestGameCreate(L"", FALSE);
			s_created = TRUE;
			return;
		}
		if (!passed(s_asked, 1000))
			return;
		s_asked = now();
		LANGameInfo *game = TheLAN->LookupGameByHost(s_hostIP);
		if (game && !game->isGameInProgress())
			TheLAN->RequestGameJoin(game);
		else
			TheLAN->RequestLocations();
	}

	Int templateOf( const AsciiString& army, Int side )
	{
		const Int n = army.isEmpty() ? -1 : ThePlayerTemplateStore->getTemplateNumByName(army);
		return n >= 0 && UAArmies_allowed(ThePlayerTemplateStore->getNthPlayerTemplate(n), side) ? n : PLAYERTEMPLATE_RANDOM;
	}

	Bool sit( GameSlot *slot, Int place, Int side, Int army )
	{
		if (slot->getStartPos() == place && slot->getTeamNumber() == side && slot->getPlayerTemplate() == army)
			return FALSE;
		slot->setPlayerTemplate(army);
		slot->setStartPos(place);
		slot->setTeamNumber(side);
		return TRUE;
	}

	/// the one who opened the room: everybody on the seat that the server gave, bots on the empty ones, then the start
	void lead( LANGameInfo *game )
	{
		Bool changed = FALSE, accepted = TRUE;
		Int people = 0, next[2] = { 0, 0 };
		for (const UAFindSeat& s : s_seats)
		{
			const Int place = s.side * UA_SIDE_SEATS + next[s.side]++;
			for (Int i = 0; i < MAX_SLOTS; ++i)
			{
				GameSlot *slot = game->getSlot(i);
				if (!slot || !slot->isHuman() || slot->getIP() != s.ip)
					continue;
				++people;
				changed = sit(slot, place, s.side, templateOf(s.army, s.side)) || changed;
				accepted = accepted && (i == 0 || slot->isAccepted());
				break;
			}
		}
		const Bool complete = people == (Int)s_seats.size();
		for (Int side = 0; complete && side < 2; ++side)
			for (; next[side] < s_mode; ++next[side])
			{
				const Int place = side * UA_SIDE_SEATS + next[side];
				Int own = -1, open = -1;
				for (Int i = MAX_SLOTS - 1; i > 0; --i)
				{
					const GameSlot *slot = game->getConstSlot(i);
					if (slot->isAI() && slot->getStartPos() == place)
						own = i;
					else if (!slot->isOccupied())
						open = i;
				}
				if (own >= 0 || open < 0)
					continue;
				game->getSlot(open)->setState(SLOT_MED_AI);
				sit(game->getSlot(open), place, side, PLAYERTEMPLATE_RANDOM);
				changed = TRUE;
			}
		const Money& cash = TheMultiplayerSettings->getDefaultStartingMoney();
		if (game->getStartingCash().countMoney() != cash.countMoney() || game->getSuperweaponRestriction() != 0 || !game->getSight())
		{
			game->setStartingCash(cash);
			game->setSuperweaponRestriction(0);
			game->setSight(TRUE);
			changed = TRUE;
		}
		if (changed)
		{
			game->resetAccepted();
			TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
			lanUpdateSlotList();
			s_changed = now();
			s_started = 0;
			return;
		}
		if (!complete || !accepted || !passed(s_changed, SETTLE_MS) || (s_started && !passed(s_started, START_MS)))
			return;
		s_started = max(1u, now());
		StartPressed();
	}
}

void UAFind_use()
{
	load();
	if (!s_entering && UAFindSocket_has())
	{
		static const std::string s_version = version();
		UAFindSocket_open(s_version.c_str());
	}
}

void UAFind_update()
{
	if (s_entering)
	{
		if (!s_inRoom || passed(s_enterSince, ENTER_MS))
			enter();
		return;
	}
	const UnsignedInt visit = UAFindSocket_visit();
	if (visit != s_visit)
	{
		s_visit = visit;
		forgetSearch();
		s_members.clear();
		for (Int& n : s_counts)
			n = 0;
		if (visit)
			sayHello();
	}
	static char s_text[8192];
	while (!s_entering && UAFindSocket_poll(s_text, sizeof(s_text)))
		hear(s_text);
}

void UAFind_rename()
{
	const UnicodeString name = ownName();
	for (UAFindMember& m : s_members)			// an older server does not answer to this
		if (m.you)
			m.name = name;
	if (s_visit && !s_entering)
		say("{\"t\":\"name\",\"name\":" + quoted(name) + "}");
}

void UAFind_setMachine( const AsciiString& machine, Int look )
{
	if (machine == s_machine && look == s_machineLook)
		return;
	s_machine = machine;
	s_machineLook = look;
	if (s_visit && !s_entering)
		sayMachine();
}

Int UAFind_lookMax() { return s_lookMax; }

void UAFind_close()
{
	s_wanted = FALSE;
	forgetSearch();
	UAFindSocket_close();
	if (s_entering && !s_inRoom)
		endEntering(FALSE);
}

UAFindState UAFind_state()
{
	return s_entering ? UAFIND_ENTERING : !UAFindSocket_has() ? UAFIND_OFF : s_found ? UAFIND_FOUND : s_searching ? UAFIND_SEARCHING : !s_visit || s_members.empty() ? UAFIND_CONNECTING : UAFIND_IDLE;
}
UAFindNote UAFind_note() { return s_note; }

Bool UAFind_mode( Int mode ) { load(); return mode >= 1 && mode <= UAFIND_MODES && (s_modes >> (mode - 1) & 1) != 0; }
Bool UAFind_modeFits( Int mode ) { return mode >= max(1, UAFind_members()); }

void UAFind_toggleMode( Int mode )
{
	load();
	if (mode < 1 || mode > UAFIND_MODES || s_searching || s_found)
		return;
	const Int modes = s_modes ^ (1 << (mode - 1));
	if (!modes)
		return;
	s_note = UAFINDNOTE_NONE;
	s_modes = modes;
	save();
}

Bool UAFind_side( Int side ) { load(); return (side == 0 || side == 1) && s_sides[side]; }

void UAFind_setSides( Bool west, Bool east )
{
	load();
	if ((!west && !east) || s_searching || s_found)
		return;
	s_note = UAFINDNOTE_NONE;
	s_sides[0] = west;
	s_sides[1] = east;
	save();
	sayArmies();
}

AsciiString UAFind_army( Int side ) { load(); return side == 0 || side == 1 ? s_armies[side] : AsciiString::TheEmptyString; }

void UAFind_setArmy( Int side, const AsciiString& army )
{
	load();
	if ((side != 0 && side != 1) || s_searching || s_found)
		return;
	s_note = UAFINDNOTE_NONE;
	s_armies[side] = army;
	s_sides[side] = TRUE;
	save();
	sayArmies();
}

Bool UAFind_bots() { load(); return s_botsToo; }

void UAFind_setBots( Bool on )
{
	load();
	if (s_searching || s_found)
		return;
	s_botsToo = on;
	save();
}

Bool UAFind_isLeader()
{
	for (const UAFindMember& m : s_members)
		if (m.you)
			return m.lead;
	return TRUE;
}

void UAFind_start()
{
	load();
	if (s_searching || s_found || s_entering || !UAFind_isLeader() || !UAFindSocket_has())
		return;
	s_note = UAFINDNOTE_NONE;
	s_wanted = TRUE;
	if (UAFind_state() == UAFIND_IDLE)
		saySearch();
}

void UAFind_stop()
{
	s_wanted = FALSE;
	if (s_searching)
		say("{\"t\":\"stop\"}");
}

UnsignedInt UAFind_waited() { return s_searching ? now() - s_since : 0; }
Int UAFind_searching( Int mode ) { return mode >= 1 && mode <= UAFIND_MODES ? s_counts[mode - 1] : 0; }

Int UAFind_foundMode() { return s_mode; }
Int UAFind_foundBots() { return s_foundBots; }
UnsignedInt UAFind_left() { const Int left = (Int)(s_until - now()); return s_found && left > 0 ? left : 0; }
Int UAFind_seats() { return (Int)s_seats.size(); }
const UAFindSeat& UAFind_seat( Int n ) { static const UAFindSeat s_none = {}; return n >= 0 && n < (Int)s_seats.size() ? s_seats[n] : s_none; }
Bool UAFind_iAmReady() { const UAFindSeat *me = mine(); return me && me->ready; }

void UAFind_answer( Bool ready )
{
	if (s_found)
		say(ready ? "{\"t\":\"ready\"}" : "{\"t\":\"refuse\"}");
}

void UAFind_giveUp()
{
	if (s_entering)
		endEntering(FALSE);
}

AsciiString UAFind_code() { return s_members.empty() ? AsciiString::TheEmptyString : s_code; }
Bool UAFind_groupKey( unsigned char *key )
{
	const char *test = getenv("UA_GROUP_KEY");			// for tests without a search
	if (test && !s_hasKey)
		takeKey(test);
	if (s_hasKey)
		memcpy(key, s_key, sizeof(s_key));
	return s_hasKey;
}
Int UAFind_members() { return (Int)s_members.size(); }
const UAFindMember& UAFind_member( Int n ) { static const UAFindMember s_none = {}; return n >= 0 && n < (Int)s_members.size() ? s_members[n] : s_none; }

void UAFind_join( const AsciiString& code )
{
	if (s_found || s_entering)
		return;
	std::string text;
	for (const char *c = code.str(); *c && text.size() < 8; ++c)
		if (isalnum((unsigned char)*c))
			text += *c;
	s_note = UAFINDNOTE_NONE;
	s_wanted = FALSE;
	say("{\"t\":\"join\",\"code\":\"" + text + "\"}");
}

void UAFind_leave()
{
	s_wanted = FALSE;
	say("{\"t\":\"leave\"}");
}

void UAFind_lobby()
{
	if (s_entering && !s_inRoom)
		return;							// this page was opened to go on from here into the match
	if (s_entering)			// the room is closed without a match: the one who opened it has gone
		s_note = UAFINDNOTE_FAILED;
	s_return = s_return || s_entering || s_inRoom || s_played;
	s_entering = s_inRoom = s_played = FALSE;
	s_started = 0;
	s_seats.clear();
	UARelay_setMatch("");
	if (TheLAN && !TheLAN->GetMyGame())
		TheLAN->RequestSetName(ownName());
}

void UAFind_begun()
{
	s_played = s_played || s_entering;
	s_entering = s_inRoom = FALSE;
}

Bool UAFind_takeReturn()
{
	const Bool was = s_return;
	s_return = FALSE;
	return was;
}

Bool UAFind_joinFailed() { return s_entering; }

void UAFind_room( LANGameInfo *game )
{
	if (!s_entering || !game)
		return;
	s_inRoom = TRUE;
	if (game->isGameInProgress())
		return;
	if (game->amIHost())
	{
		lead(game);
		return;
	}
	const Int own = game->getLocalSlotNum();
	const GameSlot *slot = own >= 0 ? game->getConstSlot(own) : nullptr;
	if (!slot || slot->isAccepted() || slot->getStartPos() < 0 || !passed(s_asked, READY_MS))
		return;
	s_asked = now();
	TheLAN->RequestAccept();
}
