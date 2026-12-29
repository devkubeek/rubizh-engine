// UA build: the table of the players in a match. See UABoard.h.
// Places are pixels of a 1920 x 1080 screen, U() makes them pixels of this one. Sending machines stays in the panel "Friends" (the
// staff in UAHud.cpp): a click on the row of a friend only opens it for that friend.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/ScoreKeeper.h"
#include "Common/Team.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/Image.h"
#include "GameClient/Mouse.h"
#include "GameClient/UAMoney.h"
#include "GameClient/UABars.h"
#include "GameClient/UABoard.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UALines.h"
#include "GameClient/UAScenes.h"
#include "GameClient/UATablet.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/UAArmies.h"
#include "GameLogic/UACoalition.h"
#include "GameLogic/UAExp.h"
#include "GameLogic/UALevels.h"
#include "GameLogic/UATakeover.h"
#include "GameLogic/VictoryConditions.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/UADirect.h"
#include "GameNetwork/UAPause.h"

#if __has_include("GameClient/UATalk.h")
#include "GameClient/UATalk.h"
#else		// the voice comes with a branch of its own; until then nobody can be heard
static Bool UATalk_canHear( Int ) { return FALSE; }
static Bool UATalk_speaks( Int ) { return FALSE; }
static Bool UATalk_isMuted( Int ) { return FALSE; }
static void UATalk_mute( Int, Bool ) {}
#endif

namespace
{
	const Real WIDE = 1186.0f, EDGE = 12.0f, HEAD = 26.0f, ROW = 66.0f, STEP = 71.0f, FRONT = 68.0f, PICTURE = 150.0f, KEY = 42.0f, CARD = 42.0f;
	const Color WORDS = GameMakeColor(239, 236, 226, 255), SECOND = GameMakeColor(185, 192, 171, 255), AMBER = GameMakeColor(242, 181, 58, 255);
	const Color BLUE = GameMakeColor(169, 201, 255, 255), RED = GameMakeColor(255, 179, 156, 255), GREEN = GameMakeColor(140, 214, 104, 255), MUTED = GameMakeColor(255, 122, 102, 255);

	enum Column { COL_KILLS, COL_LOSSES, COL_WORKS, COL_CARDS, COL_MONEY, COL_PING, COLUMNS };
	const Real MIDDLE[COLUMNS] = { 396.0f, 487.0f, 571.0f, 712.0f, 864.0f, 968.0f };		// from the inner left edge
	enum Text { TXT_LEVEL, TXT_KILLS, TXT_LOSSES, TXT_WORKS, TXT_MONEY, TXT_NAME, TXT_ARMY, TXT_PING, TXT_WAY, TXT_ROW };
	enum { TXT_HEAD = 1, TXT_SIDE = 30, TXT_LANE = 40, TXT_WATCHERS = 50, TXT_ROWS = 100 };

	enum Act { ACT_CHAT, ACT_VOICE, ACT_HELP };
	struct Hit { IRegion2D r; Act act; Int slot; };
	std::vector<Hit> s_hits;

	struct Row
	{
		Int slot;
		Player *player;
		const GameSlot *seat;
		Bool own, out, gone, open;		///< open: his level, cards and money are for these eyes
	};

	GameWindow *s_window = nullptr;
	IRegion2D s_all = { { 0, 0 }, { 0, 0 } };
	Real s_unit = 1.0f;
	UALines s_lines;
	UnsignedInt s_seen[MAX_PLAYER_COUNT][UATROOP_COUNT] = {};		///< frame when this kind of his was last seen, 0 = never
	UnsignedInt s_looked = 0;

	Int U( Real v ) { return (Int)(v * s_unit + 0.5f); }

	Bool mouseIn( const IRegion2D& r )
	{
		const ICoord2D& m = TheMouse->getMouseStatus()->pos;
		return m.x >= r.lo.x && m.x < r.hi.x && m.y >= r.lo.y && m.y < r.hi.y;
	}
	void fill( const IRegion2D& r, Color c ) { TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, c); }
	void frame( const IRegion2D& r, Color c ) { TheDisplay->drawOpenRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, max(1.0f, 1.2f * s_unit), c); }

	Color faded( Color c, Bool out )
	{
		UnsignedByte r, g, b, a;
		GameGetColorComponents(c, &r, &g, &b, &a);
		return out ? GameMakeColor(r, g, b, a * 45 / 100) : c;
	}

	/// small letters keep a size that can be read on a small screen
	Int text( Int place, const UnicodeString& t, Real size, UALines::Face face, const IRegion2D& r, Int align, Color c )
	{
		return s_lines.draw(place, t, max(size * s_unit, min(size, 12.5f)), face, r, align, c);
	}

	/// a box round a middle, in units from the inner left edge
	IRegion2D cell( const IRegion2D& row, Real middle, Real wide )
	{
		IRegion2D r = row;
		r.lo.x = s_all.lo.x + U(EDGE + middle - wide / 2);
		r.hi.x = r.lo.x + U(wide);
		return r;
	}

	/// the West or the own side first; watchers go into a list of their own
	void collect( std::vector<Row> sides[2], UnicodeString& watchers, Bool& named )
	{
		Player *me = ThePlayerList->getLocalPlayer();
		const Bool watches = !me || !me->isPlayerActive() || me->isPlayerObserver();
		const Int mine = UAHud_side(me);
		named = FALSE;
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			const GameSlot *seat = TheGameInfo->getConstSlot(i);
			Player *p = seat && seat->isOccupied() ? ThePlayerList->getPlayerFromSlotIndex(i) : nullptr;
			if (!p)
				continue;
			if (seat->getPlayerTemplate() == PLAYERTEMPLATE_OBSERVER)
			{
				if (!watchers.isEmpty())
					watchers.concat(L", ");
				watchers.concat(seat->getName());
				continue;
			}
			Row row;
			row.slot = i;
			row.player = p;
			row.seat = seat;
			row.own = p == me;
			row.gone = seat->isHuman() && (UATakeover_leads(p) || (TheNetwork && !TheNetwork->isPlayerConnected(i) && !UATakeover_hosted(p)));
			row.out = row.gone || (TheVictoryConditions && TheVictoryConditions->hasSinglePlayerBeenDefeated(p));
			const Int side = UAHud_side(p);
			const Bool ally = p == me || (side ? side == mine : me && me->getDefaultTeam() && p->getRelationship(me->getDefaultTeam()) == ALLIES);
			row.open = ally || watches || TheGameLogic->isInReplayGame();
			named |= side != 0;
			sides[side ? side - 1 : ally || (watches && sides[0].size() <= sides[1].size()) ? 0 : 1].push_back(row);
		}
	}

	UnicodeString number( Int n )
	{
		UnicodeString t;
		if (n >= 1000)
			t.format(L"%d %03d", n / 1000, n % 1000);
		else
			t.format(L"%d", n);
		return t;
	}

	Bool canHelp( const Row& row )
	{
		Player *friends[UACOALITION_FRIENDS], *me = ThePlayerList->getLocalPlayer();
		const Int n = !row.out && UACoalition_on(me) ? UACoalition_friends(me, friends) : 0;
		for (Int i = 0; i < n; ++i)
			if (friends[i] == row.player)
				return TRUE;
		return FALSE;
	}

	/// one machine that everybody knows this army by, in the light of the hall (UAArmory.cpp)
	const Image *pictureOf( const PlayerTemplate *army )
	{
		static const struct { const char *side, *tile; } TILES[] = { { "GLAToxinGeneral", "UA_Ar_DonatedTankLeopard2" }, { "America", "UA_Ar_UsVM1A2" },
			{ "AmericaAirForceGeneral", "UA_Ar_BD_Type10Tank" }, { "AmericaSuperWeaponGeneral", "UA_Ar_IsMerkavaIV" }, { "China", "UA_Ar_ChinaTankBattleMaster" },
			{ "ChinaTankGeneral", "UA_Ar_RUT90A" }, { "GLADemolitionGeneral", "UA_Ar_Baath_LionOfBabylon" }, { "ChinaNukeGeneral", "UA_Ar_NorthKorea_Chonmaho" } };
		for (const auto& t : TILES)
			if (army->getSide().compareNoCase(t.side) == 0)
				return TheMappedImageCollection->findImageByName(t.tile);
		return nullptr;
	}

	/// the middle of a picture, as flat as its place
	const Image *band( const Image *image, Int w, Int h )
	{
		static std::map<const Image *, Image *> s_cut;
		Image *&cut = s_cut[image];
		if (!cut)
			cut = newInstance(Image);
		cut->setName(image->getName());
		cut->setFilename(image->getFilename());
		cut->setTextureWidth(image->getTextureSize()->x);
		cut->setTextureHeight(image->getTextureSize()->y);
		cut->setStatus(image->getStatus());
		cut->setRawTextureData(const_cast<void *>(image->getRawTextureData()));
		Region2D uv = *image->getUV();
		const Real high = uv.hi.y - uv.lo.y, part = min(1.0f, (Real)image->getImageWidth() * h / (w * max(1, image->getImageHeight())));
		uv.lo.y += high * (1.0f - part) * 0.5f;
		uv.hi.y = uv.lo.y + high * part;
		cut->setUV(&uv);
		return cut;
	}

	void hexagon( const IRegion2D& r, Color c )
	{
		const Int x = (r.lo.x + r.hi.x) / 2, h = r.hi.y - r.lo.y;
		const ICoord2D p[6] = { { x, r.lo.y }, { r.hi.x, r.lo.y + h / 4 }, { r.hi.x, r.hi.y - h / 4 }, { x, r.hi.y }, { r.lo.x, r.hi.y - h / 4 }, { r.lo.x, r.lo.y + h / 4 } };
		for (Int i = 1; i < 5; ++i)
			TheDisplay->uaDrawTriangle(p[0], p[i], p[i + 1], c);
	}

	/// lines on a field of 24 x 24
	struct Stroke { Real x0, y0, x1, y1; };
	const Stroke BUBBLE[] = { { 3, 5, 21, 5 }, { 21, 5, 21, 16 }, { 21, 16, 10, 16 }, { 10, 16, 5, 20 }, { 5, 20, 5, 16 }, { 5, 16, 3, 16 }, { 3, 16, 3, 5 } };
	const Stroke MICROPHONE[] = { { 9, 4, 11, 2 }, { 11, 2, 13, 2 }, { 13, 2, 15, 4 }, { 15, 4, 15, 12 }, { 15, 12, 13, 14 }, { 13, 14, 11, 14 }, { 11, 14, 9, 12 }, { 9, 12, 9, 4 },
		{ 5, 11, 7, 17 }, { 7, 17, 12, 18.5f }, { 12, 18.5f, 17, 17 }, { 17, 17, 19, 11 }, { 12, 18.5f, 12, 22 } };
	template <Int N> void sign( const Stroke (&lines)[N], const IRegion2D& r, Real size, Bool crossed, Color c )
	{
		const Real k = size * s_unit / 24.0f, x = 0.5f * (r.lo.x + r.hi.x) - 12.0f * k, y = 0.5f * (r.lo.y + r.hi.y) - 12.0f * k, wide = max(1.4f, 2.0f * k);
		for (const Stroke& l : lines)
			TheDisplay->drawLine((Int)(x + l.x0 * k + 0.5f), (Int)(y + l.y0 * k + 0.5f), (Int)(x + l.x1 * k + 0.5f), (Int)(y + l.y1 * k + 0.5f), wide, c);
		if (crossed)
			TheDisplay->drawLine((Int)(x + 3 * k), (Int)(y + 21 * k), (Int)(x + 21 * k), (Int)(y + 2 * k), wide * 1.3f, c);
	}

	void key( const IRegion2D& r, Act act, Int slot, Bool muted )
	{
		const Bool lit = mouseIn(r);
		fill(r, muted ? GameMakeColor(60, 36, 30, 255) : lit ? GameMakeColor(92, 100, 84, 255) : GameMakeColor(68, 76, 66, 255));
		frame(r, muted ? MUTED : lit ? AMBER : GameMakeColor(139, 149, 124, 255));
		const Color c = muted ? MUTED : lit ? AMBER : WORDS;
		if (act == ACT_CHAT)
			sign(BUBBLE, r, 24, muted, c);
		else
			sign(MICROPHONE, r, 24, muted, c);
		UAHud_hint(r, UnicodeString(act == ACT_CHAT
			? muted ? UA_T(L"\u0417\u043d\u043e\u0432\u0443 \u043f\u043e\u043a\u0430\u0437\u0443\u0432\u0430\u0442\u0438 \u043f\u043e\u0432\u0456\u0434\u043e\u043c\u043b\u0435\u043d\u043d\u044f", L"Show the messages again")
				: UA_T(L"\u041d\u0435 \u043f\u043e\u043a\u0430\u0437\u0443\u0432\u0430\u0442\u0438 \u043f\u043e\u0432\u0456\u0434\u043e\u043c\u043b\u0435\u043d\u043d\u044f", L"Hide the messages")
			: muted ? UA_T(L"\u0423\u0432\u0456\u043c\u043a\u043d\u0443\u0442\u0438 \u0433\u043e\u043b\u043e\u0441", L"Hear the voice again")
				: UA_T(L"\u0412\u0438\u043c\u043a\u043d\u0443\u0442\u0438 \u0433\u043e\u043b\u043e\u0441", L"Mute the voice")));
		const Hit hit = { r, act, slot };
		s_hits.push_back(hit);
	}

	/// the time of the way there and back, and below it what holds the match up: the way or his computer
	void drawPing( Int id, const Row& row, const IRegion2D& r )
	{
		UAPing ping = { -1, UAWAY_SERVER, 0 };
		if (!TheNetwork || TheGameLogic->isInReplayGame() || !row.seat->isHuman() || row.gone || !(row.own ? UADirect_own(&ping) : UADirect_ping(row.seat->getIP(), &ping)))
			return;
		IRegion2D c = cell(r, MIDDLE[COL_PING], 104);
		const Bool slow = ping.pace > 0 && ping.pace < LOGICFRAMES_PER_SECOND - 3;
		UnicodeString t(L"\u2014");
		if (ping.ms >= 0)
			t.format(UA_T(L"%d \u043c\u0441", L"%d ms"), max(1, ping.ms));
		c.lo.y = r.lo.y + U(7);
		c.hi.y = r.lo.y + U(39);
		text(id + TXT_PING, t, 22, UALines::TITLE, c, 0, ping.ms < 0 ? SECOND : ping.ms <= 80 ? GREEN : ping.ms <= 160 ? AMBER : MUTED);
		c.lo.y = r.lo.y + U(36);
		c.hi.y = r.hi.y - U(6);
		if (slow)
			t = UA_T(L"\u0441\u043b\u0430\u0431\u043a\u0438\u0439 \u041f\u041a", L"slow PC");
		else
			t = ping.way <= UAWAY_NET ? UA_T(L"\u043d\u0430\u043f\u0440\u044f\u043c\u0443", L"direct") : UA_T(L"\u0441\u0435\u0440\u0432\u0435\u0440", L"server");
		text(id + TXT_WAY, t, 14, UALines::PLAIN, c, 0, slow ? MUTED : SECOND);
		c.lo.y = r.lo.y;
		c.hi.y = r.hi.y;
		UAHud_hint(c, UnicodeString(slow ? UA_T(L"\u0426\u0435\u0439 \u043a\u043e\u043c\u043f\u2019\u044e\u0442\u0435\u0440 \u043d\u0435 \u0432\u0441\u0442\u0438\u0433\u0430\u0454, \u0442\u043e\u043c\u0443 \u0431\u0456\u0439 \u0456\u0434\u0435 \u043f\u043e\u0432\u0456\u043b\u044c\u043d\u0456\u0448\u0435 \u0432 \u0443\u0441\u0456\u0445. \u0417\u0432\u2019\u044f\u0437\u043e\u043a \u0442\u0443\u0442 \u043d\u0456 \u0434\u043e \u0447\u043e\u0433\u043e", L"This computer cannot keep up, so the match runs slower for everybody. The connection is not the reason")
			: ping.way == UAWAY_NODE ? UA_T(L"\u0428\u043b\u044f\u0445 \u0447\u0435\u0440\u0435\u0437 \u043d\u0430\u0439\u0431\u043b\u0438\u0436\u0447\u0456 \u0434\u043e \u0432\u0430\u0441 \u0456 \u0434\u043e \u043d\u044c\u043e\u0433\u043e \u0432\u0443\u0437\u043b\u0438 \u0441\u0435\u0440\u0432\u0435\u0440\u0430: \u0430\u0434\u0440\u0435\u0441 \u043d\u0435 \u0431\u0430\u0447\u0438\u0442\u044c \u043d\u0456\u0445\u0442\u043e", L"The way over the nodes of the server nearest to you and to them: nobody sees an address")
			: ping.way == UAWAY_NET ? UA_T(L"\u0414\u0440\u0443\u0437\u0456 \u0432 \u0433\u0440\u0443\u043f\u0456: \u0434\u0430\u043d\u0456 \u0439\u0434\u0443\u0442\u044c \u043d\u0430\u043f\u0440\u044f\u043c\u0443 \u0447\u0435\u0440\u0435\u0437 \u0456\u043d\u0442\u0435\u0440\u043d\u0435\u0442, \u0437\u0430\u0448\u0438\u0444\u0440\u043e\u0432\u0430\u043d\u0456", L"Friends of a group: the packets go straight through the internet, encrypted")
			: ping.way == UAWAY_HOME ? UA_T(L"\u041e\u0434\u043d\u0430 \u043c\u0435\u0440\u0435\u0436\u0430: \u0434\u0430\u043d\u0456 \u0439\u0434\u0443\u0442\u044c \u043d\u0430\u043f\u0440\u044f\u043c\u0443, \u0431\u0435\u0437 \u043d\u0430\u0448\u043e\u0433\u043e \u0441\u0435\u0440\u0432\u0435\u0440\u0430", L"One network: the packets go straight, without our server")
			: UA_T(L"\u0428\u043b\u044f\u0445 \u0447\u0435\u0440\u0435\u0437 \u043d\u0430\u0448 \u0441\u0435\u0440\u0432\u0435\u0440 \u0442\u0443\u0434\u0438 \u0439 \u043d\u0430\u0437\u0430\u0434", L"The way over our server and back")));
	}

	void drawRow( Int id, const Row& row, const IRegion2D& r )
	{
		const Bool lit = mouseIn(r), helps = canHelp(row), speaks = UATalk_speaks(row.slot) && !UATalk_isMuted(row.slot);
		const Int red = row.own ? 104 : 56, green = row.own ? 82 : 64, blue = row.own ? 30 : 52, strength = lit ? 235 : 205;
		fill(r, GameMakeColor(red, green, blue, strength));
		const Color own = (Color)UADraw_playerColor(row.player);
		IRegion2D at = r;
		at.lo.x += U(6);
		at.hi.x = r.lo.x + U(PICTURE);
		if (const Image *image = pictureOf(row.player->getPlayerTemplate()))
		{
			TheDisplay->drawImage(band(image, at.hi.x - at.lo.x, at.hi.y - at.lo.y), at.lo.x, at.lo.y, at.hi.x, at.hi.y, GameMakeColor(255, 255, 255, row.out ? 90 : 255));
			for (Int i = 0; i < 8; ++i)		// it runs out into the row
			{
				const Int a = at.hi.x - U(48) + U(48) * i / 8, b = at.hi.x - U(48) + U(48) * (i + 1) / 8;
				TheDisplay->drawFillRect(a, at.lo.y, b - a, at.hi.y - at.lo.y, GameMakeColor(red, green, blue, 255 * (i + 1) / 8));
			}
		}
		at.hi.x = at.lo.x;
		at.lo.x = r.lo.x;
		fill(at, faded(own, row.out));
		at.lo.x = r.lo.x + U(10);
		at.hi.x = at.lo.x + U(34);
		at.hi.y = r.hi.y - U(4);
		at.lo.y = at.hi.y - U(22);
		uakit::flagIn(row.player->getPlayerTemplate()->getName(), at, GameMakeColor(255, 255, 255, row.out ? 110 : 255));
		if (row.open && UALevels_on())
		{
			at.lo.x = r.lo.x + U(134);
			at.hi.x = at.lo.x + U(32);
			at.lo.y = (r.lo.y + r.hi.y) / 2 - U(18);
			at.hi.y = at.lo.y + U(36);
			hexagon(at, faded(GameMakeColor(226, 164, 58, 255), row.out));
			text(id + TXT_LEVEL, number(UALevels_level(row.player)), 20, UALines::TITLE, at, 0, GameMakeColor(255, 250, 236, 255));
		}

		// name and army
		const Bool bot = row.seat->isAI();
		UnicodeString name = bot ? row.player->getPlayerDisplayName() : row.seat->getName(), below = UAArmies_name(row.player->getPlayerTemplate());
		if (bot)		// the army stands below the name
		{
			const WideChar *comma = wcschr(name.str(), L',');
			if (comma)
			{
				UnicodeString first;
				first.format(L"%.*ls", (Int)(comma - name.str()), name.str());
				name = first;
			}
			below.concat(UA_T(L" \u00b7 \u0431\u043e\u0442", L" \u00b7 bot"));
		}
		if (row.gone)
			below.concat(UA_T(L" \u00b7 \u0432\u0438\u0439\u0448\u043e\u0432 \u0437 \u0433\u0440\u0438", L" \u00b7 left the game"));
		else if (row.out)
			below.concat(UA_T(L" \u00b7 \u0432\u0438\u0431\u0443\u0432", L" \u00b7 out"));
		IRegion2D line = r;
		line.lo.x = r.lo.x + U(176);
		line.hi.x = r.lo.x + U(speaks ? 340 : 366);
		line.lo.y = r.lo.y + U(8);
		line.hi.y = r.lo.y + U(38);
		const Int wide = text(id + TXT_NAME, name, 19, UALines::BOLD, line, -1, faded(WORDS, row.out));
		if (speaks)		// four bars that move with the time
		{
			const UnsignedInt ms = timeGetTime();
			for (Int i = 0; i < 4; ++i)
			{
				const Int high = U(4.0f + 12.0f * fabsf(sinf(ms * 0.006f + i * 1.7f))), middle = (line.lo.y + line.hi.y) / 2;
				TheDisplay->drawFillRect(line.lo.x + wide + U(8.0f + 5 * i), middle - high / 2, max(2, U(2.4f)), high, GREEN);
			}
		}
		line.hi.x = r.lo.x + U(366);
		line.lo.y = r.lo.y + U(35);
		line.hi.y = r.hi.y - U(6);
		text(id + TXT_ARMY, below, 14, UALines::PLAIN, line, -1, faded(SECOND, row.out));

		// what he did
		ScoreKeeper *score = row.player->getScoreKeeper();
		text(id + TXT_KILLS, number(score->getTotalUnitsDestroyed() + score->getTotalBuildingsDestroyed()), 25, UALines::TITLE, cell(r, MIDDLE[COL_KILLS], 80), 0, faded(WORDS, row.out));
		text(id + TXT_LOSSES, number(score->getTotalUnitsLost() + score->getTotalBuildingsLost()), 25, UALines::TITLE, cell(r, MIDDLE[COL_LOSSES], 80), 0, faded(SECOND, row.out));
		if (row.open)
		{
			const IRegion2D works = cell(r, MIDDLE[COL_WORKS], 80);
			text(id + TXT_WORKS, number(UAExp_works(row.player)), 25, UALines::TITLE, works, 0, faded(BLUE, row.out));
			UAHud_hint(works, UnicodeString(UA_T(L"\u0412\u0437\u044f\u0442\u0456 \u043e\u043a\u043e\u043f\u0438 \u0439 \u0442\u043e\u0447\u043a\u0438 \u0442\u0430 \u0434\u043e\u043f\u043e\u043c\u043e\u0433\u0430 \u0441\u043e\u044e\u0437\u043d\u0438\u043a\u0430\u043c", L"Trenches and places taken, help for friends")));
			if (UALevels_on())
			{
				at = cell(r, MIDDLE[COL_CARDS], 3 * (CARD + 6) - 6);
				for (Int i = 0; i < UALEVELS_CARDS; ++i)
				{
					const Int card = UALevels_card(row.player, i), grade = card >= 0 ? UALevels_grade(row.player, card) : 0;
					IRegion2D c = { { at.lo.x + U(i * (CARD + 6)), (r.lo.y + r.hi.y) / 2 - U(CARD / 2) }, { 0, 0 } };
					c.hi.x = c.lo.x + U(CARD);
					c.hi.y = c.lo.y + U(CARD);
					fill(c, GameMakeColor(10, 12, 9, 170));
					const Image *image = grade > 0 ? TheMappedImageCollection->findImageByName(UALevels_picture(card)) : nullptr;
					if (image)
						TheDisplay->drawImage(image, c.lo.x, c.lo.y, c.hi.x, c.hi.y, GameMakeColor(255, 255, 255, row.out ? 110 : 255));
					frame(c, grade > 0 ? GameMakeColor(166, 142, 82, 255) : GameMakeColor(74, 81, 69, 255));
					for (Int g = 0; g < grade; ++g)		// how strong it is
						TheDisplay->drawFillRect(c.lo.x + U(4.0f + g * 12), c.hi.y - U(7), U(9), max(2, U(4)), AMBER);
					if (grade > 0)
						UAHud_hint(c, UALevels_name(card));
				}
			}
			UnicodeString money(UAMoney_sign(UAHud_side(row.player)));
			money.concat(L" ");
			money.concat(number((Int)row.player->getMoney()->countMoney()));
			text(id + TXT_MONEY, money, 22, UALines::TITLE, cell(r, MIDDLE[COL_MONEY], 110), 0, faded(AMBER, row.out));
		}
		else
		{
			const UnsignedInt *seen = s_seen[row.player->getPlayerIndex()], now = TheGameLogic->getFrame();
			Int x = s_all.lo.x + U(EDGE + 560);
			for (Int i = 0; i < UATROOP_COUNT; ++i)
				if (seen[i])		// what was there a minute ago is paler
				{
					UABars_sign(i, x, (r.lo.y + r.hi.y) / 2 - U(15), U(30), GameMakeColor(255, 179, 156, row.out || now - seen[i] > 60 * LOGICFRAMES_PER_SECOND ? 120 : 255));
					x += U(46);
				}
		}

		drawPing(id, row, r);
		at.hi.x = r.hi.x - U(12);
		at.lo.x = at.hi.x - U(KEY);
		at.lo.y = (r.lo.y + r.hi.y) / 2 - U(KEY / 2);
		at.hi.y = at.lo.y + U(KEY);
		if (!row.own && row.seat->isHuman() && !row.gone)
		{
			if (UATalk_canHear(row.slot))
			{
				key(at, ACT_VOICE, row.slot, UATalk_isMuted(row.slot));
				at.hi.x -= U(KEY + 8);
				at.lo.x -= U(KEY + 8);
			}
			key(at, ACT_CHAT, row.slot, row.seat->isMuted());
		}
		if (helps)
		{
			IRegion2D who = r;
			who.hi.x = r.lo.x + U(366);
			if (mouseIn(who))
				frame(r, AMBER);
			UAHud_hint(who, UnicodeString(UA_T(L"\u041d\u0430\u0434\u0456\u0441\u043b\u0430\u0442\u0438 \u0442\u0435\u0445\u043d\u0456\u043a\u0443", L"Send a machine")));
			const Hit hit = { who, ACT_HELP, row.slot };
			s_hits.push_back(hit);
		}
		if (speaks)
			frame(r, GREEN);
	}

	/// the line between the two: whose trenches stand on the three roads
	void drawFront( const IRegion2D& r, Bool named )
	{
		// the lanes of the East are counted from its own base, so its upper lane is the lower one of the West
		const struct { const WideChar *name; Int west, east; } LANES[3] =
			{ { UA_T(L"\u0412\u0435\u0440\u0445", L"Top"), 1, 2 }, { UA_T(L"\u0426\u0435\u043d\u0442\u0440", L"Centre"), 0, 0 }, { UA_T(L"\u041d\u0438\u0437", L"Bottom"), 2, 1 } };
		fill(r, GameMakeColor(12, 15, 11, 245));
		Int held[3] = {};
		const Int left = r.lo.x + U(158), step = (r.hi.x - r.lo.x - U(2 * 158 - 24)) / 3, wide = step - U(24), middle = (r.lo.y + r.hi.y) / 2;
		for (Int lane = 0; named && lane < 3; ++lane)
		{
			const Int x = left + lane * step;
			const IRegion2D name = { { x, middle - U(24) }, { x + wide, middle - U(2) } };
			text(TXT_LANE + lane, UnicodeString(LANES[lane].name), 14, UALines::PLAIN, name, 0, WORDS);
			for (Int i = 0; i < 6; ++i)
			{
				const Bool east = i >= 3;		// from the base of the West to the base of the East
				AsciiString unit;
				unit.format("Rz%cL%d%d", east ? 'E' : 'W', east ? LANES[lane].east : LANES[lane].west, east ? 5 - i : i);
				const Object *fort = TheScriptEngine->getUnitNamed(unit);
				const Int side = fort && !fort->isEffectivelyDead() ? UAHud_sideOfObject(fort) : 0;
				++held[side];
				const IRegion2D c = { { x + wide * i / 6, middle + U(2) }, { x + wide * (i + 1) / 6 - max(2, U(3)), middle + U(17) } };
				fill(c, side == 1 ? GameMakeColor(91, 155, 255, 255) : side == 2 ? GameMakeColor(255, 90, 69, 255) : GameMakeColor(24, 28, 23, 255));
				if (side == 0)
					frame(c, GameMakeColor(96, 102, 88, 255));
			}
		}
		for (Int s = 0; s < 2; ++s)
		{
			IRegion2D c = r;
			c.lo.x += U(16);
			c.hi.x -= U(16);
			const Int w = text(TXT_SIDE + s, UnicodeString(named ? (s ? UA_T(L"\u0421\u0425\u0406\u0414", L"EAST") : UA_T(L"\u0417\u0410\u0425\u0406\u0414", L"WEST"))
				: s ? UA_T(L"\u0421\u0423\u041f\u0415\u0420\u041d\u0418\u041a\u0418", L"ENEMIES") : UA_T(L"\u0421\u0412\u041e\u0407", L"FRIENDS")), 25, UALines::TITLE, c, s ? 1 : -1, s ? RED : BLUE);
			if (!named)
				continue;
			c.lo.x += w + U(14);
			c.hi.x -= w + U(14);
			text(TXT_SIDE + 2 + s, number(held[1 + s]), 32, UALines::TITLE, c, s ? 1 : -1, WORDS);
		}
	}

	void drawHead( Int id, IRegion2D r, const std::vector<Row>& side )
	{
		if (side.empty())
			return;
		Bool open = FALSE, voice = FALSE, chat = FALSE, people = FALSE;
		for (const Row& row : side)
		{
			open |= row.open;
			voice |= UATalk_canHear(row.slot);
			chat |= !row.own && row.seat->isHuman();
			people |= row.seat->isHuman();
		}
		const WideChar *const NAME[COLUMNS] = { UA_T(L"\u0437\u043d\u0438\u0449\u0435\u043d\u043e", L"destroyed"), UA_T(L"\u0432\u0442\u0440\u0430\u0447\u0435\u043d\u043e", L"lost"),
			UA_T(L"\u0432\u043d\u0435\u0441\u043e\u043a", L"team play"), UA_T(L"\u043a\u0430\u0440\u0442\u043a\u0438 \u0440\u0456\u0432\u043d\u0456\u0432", L"level cards"), UA_T(L"\u0433\u0440\u043e\u0448\u0456", L"money"), UA_T(L"\u043f\u0456\u043d\u0433", L"ping") };
		for (Int c = 0; c < COLUMNS; ++c)
			if (c == COL_PING ? people && TheNetwork && !TheGameLogic->isInReplayGame() : c < COL_WORKS || (open && (c != COL_CARDS || UALevels_on())))
				text(id + c, UnicodeString(NAME[c]), 14, UALines::PLAIN, cell(r, MIDDLE[c], c == COL_CARDS ? 170 : 90), 0, SECOND);
		if (!open)
			text(id + COLUMNS, UnicodeString(UA_T(L"\u0449\u043e \u043f\u043e\u043c\u0456\u0442\u0438\u043b\u0430 \u0440\u043e\u0437\u0432\u0456\u0434\u043a\u0430", L"seen by your side")), 14, UALines::PLAIN, cell(r, 690, 260), 0, SECOND);
		if (chat)
		{
			r.hi.x -= U(10);
			text(id + COLUMNS + 1, UnicodeString(voice ? UA_T(L"\u0447\u0430\u0442 \u00b7 \u0433\u043e\u043b\u043e\u0441", L"chat \u00b7 voice") : UA_T(L"\u0447\u0430\u0442", L"chat")), 14, UALines::PLAIN, r, 1, SECOND);
		}
	}

	void layout( Int rows, Bool watched )
	{
		const Int wide = TheDisplay->getWidth(), high = TheDisplay->getHeight(), top = UAHud_topEnd() + (Int)(high * 0.008f);
		s_unit = min(wide / 1920.0f, high / 1080.0f) * (high < 900 ? 1.12f : 1.0f);
		s_unit = min(s_unit, (wide - 16) / WIDE);
		s_all.lo.x = (wide - U(WIDE)) / 2;
		s_all.hi.x = s_all.lo.x + U(WIDE);
		s_all.lo.y = top;
		s_all.hi.y = top + U(2 * (EDGE + HEAD) + rows * STEP + FRONT + (watched ? HEAD : 0));
	}

	void draw( GameWindow *window, WinInstanceData * )
	{
		if (!TheGameInfo || !ThePlayerList || !TheMouse || !TheGameLogic || !TheGameLogic->isInGame() || !TheScriptEngine)
			return;
		std::vector<Row> sides[2];
		UnicodeString watchers;
		Bool named;
		collect(sides, watchers, named);
		layout((Int)(sides[0].size() + sides[1].size()), !watchers.isEmpty());
		window->winSetPosition(s_all.lo.x, s_all.lo.y);
		window->winSetSize(s_all.hi.x - s_all.lo.x, s_all.hi.y - s_all.lo.y);
		s_hits.clear();
		UAHud_plateWide("UA_HPanel", s_all);

		IRegion2D r = s_all;
		r.lo.x += U(EDGE);
		r.hi.x -= U(EDGE);
		r.lo.y += U(EDGE - 2);
		r.hi.y = r.lo.y + U(HEAD);
		drawHead(TXT_HEAD, r, sides[0]);
		Int y = r.hi.y;
		for (Int s = 0; s < 2; ++s)
		{
			for (size_t i = 0; i < sides[s].size(); ++i, y += U(STEP))
			{
				r.lo.y = y;
				r.hi.y = y + U(ROW);
				drawRow(TXT_ROWS + (s * MAX_SLOTS + (Int)i) * TXT_ROW, sides[s][i], r);
			}
			if (s == 0)
			{
				const IRegion2D front = { { s_all.lo.x + U(6), y }, { s_all.hi.x - U(6), y + U(FRONT - 5) } };
				drawFront(front, named);
				y += U(FRONT);
			}
		}
		r.lo.y = y - U(2);
		r.hi.y = r.lo.y + U(HEAD);
		drawHead(TXT_HEAD + COLUMNS + 2, r, sides[1]);
		if (!watchers.isEmpty())
		{
			UnicodeString t;
			t.format(UA_T(L"\u0414\u0438\u0432\u043b\u044f\u0442\u044c\u0441\u044f: %ls", L"Watching: %ls"), watchers.str());
			r.lo.y += U(HEAD);
			r.hi.y += U(HEAD);
			text(TXT_WATCHERS, t, 14, UALines::PLAIN, r, -1, SECOND);
		}
	}

	void press()
	{
		for (const Hit& hit : s_hits)
		{
			if (!mouseIn(hit.r))
				continue;
			uakit::click();
			const Hit h = hit;		// the list may go with the window
			if (h.act == ACT_CHAT && TheGameInfo)
				TheGameInfo->getSlot(h.slot)->mute(!TheGameInfo->getConstSlot(h.slot)->isMuted());
			else if (h.act == ACT_VOICE)
				UATalk_mute(h.slot, !UATalk_isMuted(h.slot));
			else if (h.act == ACT_HELP)
			{
				HideDiplomacy();
				UAHud_staffHelp(ThePlayerList->getPlayerFromSlotIndex(h.slot));
			}
			return;
		}
	}

	WindowMsgHandledType input( GameWindow *, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		switch (msg)
		{
			case GWM_LEFT_UP:
				press();
				return MSG_HANDLED;
			case GWM_LEFT_DOWN: case GWM_LEFT_DRAG: case GWM_LEFT_DOUBLE_CLICK:
			case GWM_RIGHT_DOWN: case GWM_RIGHT_UP: case GWM_RIGHT_DRAG: case GWM_RIGHT_DOUBLE_CLICK:
			case GWM_WHEEL_UP: case GWM_WHEEL_DOWN:
				return MSG_HANDLED;		// no order goes through to the map
			default:
				return MSG_IGNORED;
		}
	}

	WindowMsgHandledType system( GameWindow *, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		return msg == GWM_CREATE || msg == GWM_DESTROY ? MSG_HANDLED : MSG_IGNORED;
	}
}

Bool UABoard_isShown() { return s_window && !s_window->winIsHidden(); }
Int UABoard_left() { return UABoard_isShown() ? s_all.lo.x : (Int)TheDisplay->getWidth(); }
Int UABoard_bottom() { return UABoard_isShown() ? s_all.hi.y : 0; }

Bool UABoard_show( Bool open )
{
	if (!open)
	{
		if (UABoard_isShown())
			s_window->winHide(TRUE);
		return TRUE;
	}
	if (!UAHud_on() || !TheGameInfo || !ThePlayerList || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
		return FALSE;
	if (!s_window)
	{
		s_window = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED | WIN_STATUS_NO_FOCUS, 0, 0, 10, 10, system, nullptr);
		if (!s_window)
			return FALSE;
		s_window->winSetInputFunc(input);
		s_window->winSetDrawFunc(draw);
	}
	UATablet_show(FALSE);
	layout(6, FALSE);
	s_window->winSetPosition(s_all.lo.x, s_all.lo.y);
	s_window->winSetSize(s_all.hi.x - s_all.lo.x, s_all.hi.y - s_all.lo.y);
	s_window->winHide(FALSE);
	s_window->winBringToTop();
	return TRUE;
}

void UABoard_update()
{
	UADirect_visit();
	const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0;
	if (now < s_looked)
		s_looked = 0;		// another match
	if (!UAHud_on() || !ThePlayerList || now < s_looked + 20)
		return;
	s_looked = now;
	const Int mine = UAHud_side(ThePlayerList->getLocalPlayer());
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		const Int side = UAHud_sideOfObject(obj);
		if (side == 0 || side == mine || !UATablet_sees(obj))
			continue;
		const Player *owner = obj->getControllingPlayer();
		const Int troop = UABars_troopOf(obj);
		if (owner && troop != UATROOP_NONE)
			s_seen[owner->getPlayerIndex()][troop] = max(1u, now);
	}
}

void UABoard_reset()
{
	if (s_window)
		TheWindowManager->winDestroy(s_window);
	s_window = nullptr;
	s_hits.clear();
	s_lines.clear();
	memset(s_seen, 0, sizeof(s_seen));
	s_looked = 0;
}
