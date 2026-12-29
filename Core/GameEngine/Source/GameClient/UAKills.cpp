// UA build, Rubizh map: the log of what was destroyed (UAKills.h). Drawing only

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GameUtility.h"
#include "Common/OptionPreferences.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/UABars.h"
#include "GameClient/UABoard.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAKills.h"
#include "GameClient/UALang.h"
#include "GameClient/UALines.h"
#include "GameClient/UAMoney.h"
#include "GameClient/UATablet.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UABounty.h"
#include "GameLogic/UACoalition.h"

#include <algorithm>
#include <vector>

namespace
{
	const UnsignedInt JOINS = 6000, STAYS = 7000, GOES = 500, COMES = 160, LIGHT = 500;		///< milliseconds
	UnsignedInt s_clock = 1000;		///< milliseconds drawn. A computer that halts for a moment must not lose lines nobody has seen, so one frame adds no more than LONGEST
	const UnsignedInt LONGEST = 250;
	enum { MOST = 6 };
	enum Kind { MINE, FRIEND, LOST };
	enum { AMBER = 0xf2b53a, GOLD = 0xffd257, RED = 0xe0604e, TEXT = 0xefece2, MUTED = 0xb9c0ab, PLATE = 0x0a0e08 };
	enum { LEAST_OVER_FIELD = 5 };		///< $: a smaller sum stands only in the log

	/// what is shown of something: its picture, or the sign of its kind, or a question mark
	struct Thing { const ThingTemplate *type; Int troop; };
	struct Entry
	{
		Kind kind;
		const Player *player;			///< whose deed; of a loss: who did it, nullptr = nobody knows
		Thing by, gone;
		Bool wave, helped;
		Int count, money;
		UnsignedInt born, last;
		Int id;										///< of its texts
	};
	std::vector<Entry> s_entries;		///< the newest is the first
	UALines s_lines;
	Int s_on = -1, s_next = 0;

	Color colour( Int rgb, Real seen ) { return GameMakeColor(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255, (Int)(255 * seen)); }

	Bool isSeen( const Object *obj, const Player *viewer )
	{
		if (!ThePartitionManager)
			return FALSE;
		Int x, y;
		ThePartitionManager->worldToCell(obj->getPosition()->x, obj->getPosition()->y, &x, &y);
		return ThePartitionManager->getShroudStatusForPlayer(viewer->getPlayerIndex(), x, y) == CELLSHROUD_CLEAR
			&& (!obj->testStatus(OBJECT_STATUS_STEALTHED) || obj->testStatus(OBJECT_STATUS_DETECTED));
	}

	Thing thingOf( const Object *obj, Bool known )
	{
		Thing t = { known ? obj->getTemplate() : nullptr, known ? UABars_troopOf(obj) : (Int)UATROOP_NONE };
		return t;
	}

	/// soldiers of all sorts are one line, so are all troops of a wave
	Bool alike( const Entry& a, const Entry& b )
	{
		return a.kind == b.kind && a.player == b.player && a.wave == b.wave && a.helped == b.helped
			&& (a.wave || a.gone.type == b.gone.type || (a.gone.type && b.gone.type && a.gone.troop == UATROOP_INFANTRY && b.gone.troop == UATROOP_INFANTRY));
	}

	void put( const Entry& e )
	{
		const UnsignedInt now = s_clock;
		for (Entry& old : s_entries)
			if (now - old.last < JOINS && alike(old, e))
			{
				old.by = e.by;
				old.gone = e.gone;
				old.count += e.count;
				old.money += e.money;
				old.last = now;
				return;
			}
		if (s_entries.size() >= MOST)
			s_entries.pop_back();
		s_entries.insert(s_entries.begin(), e);
		s_entries.front().born = s_entries.front().last = now;
		s_entries.front().id = s_next;
		s_next = (s_next + 1) % (4 * MOST);
	}

	void record( const Object *killer, const Object *victim, const Player *player, Int money, Bool helped )
	{
		const Player *me = rts::getObservedOrLocalPlayer_Safe();
		const Int mine = me ? UAHud_side(me) : 0;
		if (mine == 0 || !killer || !victim)
			return;
		if (player == me && money >= LEAST_OVER_FIELD)
		{
			UnicodeString sum;
			sum.format(L"+$%d", money);
			Coord3D over = *victim->getPosition();		// the place of the experience for it: both become one sign
			over.z = TheTerrainLogic->getGroundHeight(over.x, over.y) + 14.0f;
			UAEarn_text(sum, over, me->getPlayerColor());
		}
		if (!UAKills_on())
			return;
		Entry e = {};
		e.count = 1;
		e.money = money;
		e.helped = helped;
		if (victim->getControllingPlayer() == me)
		{
			if (helped)
				return;										// one line for one loss
			const Bool seen = isSeen(killer, me);
			e.kind = LOST;
			e.player = seen && UAHud_side(killer->getControllingPlayer()) != 0 ? killer->getControllingPlayer() : nullptr;
			e.by = thingOf(killer, seen);
			e.gone = thingOf(victim, TRUE);
			e.money = 0;
		}
		else if (player && UAHud_side(player) == mine)
		{
			e.kind = player == me ? MINE : FRIEND;
			e.player = player;
			e.wave = UAHud_side(victim->getControllingPlayer()) == 0;
			if (e.wave && e.kind == FRIEND)
				return;										// the small change of others is noise
			e.by = thingOf(killer, TRUE);
			e.gone = thingOf(victim, isSeen(victim, me));
		}
		else
			return;
		put(e);
	}

	/// the picture in its frame
	void picture( const Thing& t, const IRegion2D& r, Real seen, Bool lost, Int id )
	{
		const Int w = r.hi.x - r.lo.x, h = r.hi.y - r.lo.y;
		TheDisplay->drawFillRect(r.lo.x, r.lo.y, w, h, GameMakeColor(28, 33, 24, (Int)(235 * seen)));
		const Image *image = t.type ? UAHud_sideImage(t.type->getButtonImage() ? t.type->getButtonImage() : t.type->getSelectedPortraitImage()) : nullptr;
		if (image)
			TheDisplay->drawImage(image, r.lo.x, r.lo.y, r.hi.x, r.hi.y, lost ? GameMakeColor(214, 170, 160, (Int)(255 * seen)) : GameMakeColor(255, 255, 255, (Int)(255 * seen)));
		else if (t.type && t.troop != UATROOP_NONE)
			UABars_sign(t.troop, r.lo.x + (w - h * 7 / 10) / 2, r.lo.y + h * 3 / 20, h * 7 / 10, colour(TEXT, seen));
		else
			s_lines.draw(id, UnicodeString(t.type ? L"\u2022" : L"?"), h * 0.62f, UALines::BOLD, r, 0, colour(MUTED, seen));
		TheDisplay->drawOpenRect(r.lo.x, r.lo.y, w, h, 1.0f, GameMakeColor(10, 12, 8, (Int)(255 * seen)));
	}

	Int wideOf( Int id, const UnicodeString& t, Real size, UALines::Face face, Int most, Int y0, Int y1, Color c, Int right )
	{
		const IRegion2D r = { { right - most, y0 }, { right, y1 } };
		return s_lines.draw(id, t, size, face, r, 1, c);
	}
}

Bool UAKills_on()
{
	if (s_on < 0)
	{
		OptionPreferences pref;
		const OptionPreferences::const_iterator it = pref.find("UAKillLog");
		s_on = it != pref.end() && it->second.compareNoCase("no") == 0 ? 0 : 1;
	}
	return s_on != 0;
}

void UAKills_setOn( Bool on, OptionPreferences *pref )
{
	s_on = on ? 1 : 0;
	if (pref)
		(*pref)["UAKillLog"] = on ? "yes" : "no";
	if (!on)
		UAKills_reset();
}

void UAKills_add( const Object *killer, const Object *victim, const Player *player, Int money ) { record(killer, victim, player, money, FALSE); }
void UAKills_helped( const Object *killer, const Object *victim, const Player *player, Int money )
{
	if (player == rts::getObservedOrLocalPlayer_Safe())		// of a friend's kill only the kill is told
		record(killer, victim, player, money, TRUE);
}

static Int s_below = 0;

void UAKills_below( Int y )
{
	s_below = y;
}

void UAKills_draw()
{
	if (s_entries.empty() || !TheDisplay || !TheWindowManager || !UAHud_on() || !TheGameLogic->isInGame())
		return;
	static UnsignedInt s_drawn = 0;
	const UnsignedInt real = timeGetTime();
	s_clock += min(real - s_drawn, LONGEST);
	s_drawn = real;
	const UnsignedInt now = s_clock;
	s_entries.erase(std::remove_if(s_entries.begin(), s_entries.end(), [now](const Entry& e) { return now - e.last > STAYS + GOES; }), s_entries.end());
	const Int whole = TheDisplay->getWidth();
	if (s_entries.empty() || min(UABoard_left(), UATablet_left()) < whole)		// the table or the tablet lies there
		return;

	const Real k = UAHud_scale();
	const Int high = (Int)(48 * k), pw = (Int)(58 * k), ph = (Int)(41 * k), pad = max(2, (Int)(6 * k)), bar = max(2, (Int)(3 * k)), gap = max(2, (Int)(4 * k));
	const Int right = whole - (Int)(10 * k), floor = UAHud_rightFree();
	Int y = max((Int)(14 * k), s_below);
	const Player *me = rts::getObservedOrLocalPlayer_Safe();

	// who is behind reads why he gets more
	const Int share = me ? UABounty_share(UAHud_side(me)) : 100;
	Bool earns = FALSE;
	Real light = 0.0f;
	for (const Entry& e : s_entries)
		if (e.kind == MINE && !e.wave)
		{
			earns = TRUE;
			light = max(light, now - e.last > STAYS ? 1.0f - (Real)(now - e.last - STAYS) / GOES : min(1.0f, (Real)(now - e.born) / COMES));
		}
	if (earns && share > 100)
	{
		UnicodeString t;
		t.format(UA_T(L"\u041a\u0430\u043c\u0431\u0435\u043a: +%d %% \u0437\u0430 \u0437\u043d\u0438\u0449\u0435\u043d\u0435", L"Comeback: +%d %% for kills"), share - 100);
		const Int h = (Int)(22 * k);
		wideOf(-1, t, 15.0f * k, UALines::BOLD, (Int)(400 * k), y, y + h, colour(GOLD, light), right);
		y += h + gap;
	}

	for (const Entry& e : s_entries)
	{
		if (y + high > floor)
			break;
		const Real in = min(1.0f, (Real)(now - e.born) / COMES), quiet = (Real)(now - e.last);
		const Real seen = quiet > STAYS ? max(0.0f, 1.0f - (quiet - STAYS) / GOES) : in, fresh = quiet < LIGHT ? 1.0f - quiet / LIGHT : 0.0f;
		const Int text = e.id * 8, y1 = y + high, away = (Int)((1.0f - in) * 26 * k);
		const Int mark = e.kind == MINE ? (Int)AMBER : e.kind == LOST ? (Int)RED : -1;
		const Color paint = mark >= 0 ? colour(mark, seen) : UAFeed_readable(e.player->getPlayerColor(), seen);

		// how wide it is, from the right to the left
		UnicodeString sum, times;
		if (e.money > 0)
			sum.format(L"+%ls%d", UAMoney_sign(UAMoney_side()), e.money);
		if (e.count > 1)
			times.format(L"\u00d7%d", e.count);
		const Real size = (e.kind == MINE && !e.wave ? 23.0f : 18.0f) * k;
		// the plate is as wide as its words, so they are measured before it is drawn: with no colour first
		const Int none = GameMakeColor(0, 0, 0, 0), far_ = -4000, most = (Int)(150 * k);
		const Int wSum = e.money > 0 ? wideOf(text, sum, size, UALines::TITLE, most, y, y1, none, far_) + pad : 0;
		const Int wTimes = e.count > 1 ? wideOf(text + 1, times, 17.0f * k, UALines::BOLD, most, y, y1, none, far_) + pad : 0;
		const Player *named = e.kind == MINE ? nullptr : e.player;
		const UnicodeString name = e.helped ? UnicodeString(UA_T(L"\u0434\u043e\u043f\u043e\u043c\u043e\u0433\u0430", L"assist")) : e.wave ? UnicodeString(UA_T(L"\u0445\u0432\u0438\u043b\u044f", L"wave"))
			: named ? UACoalition_name(named) : UnicodeString::TheEmptyString;
		const Int wName = name.isEmpty() ? 0 : wideOf(text + 2, name, 14.5f * k, UALines::PLAIN, (Int)(110 * k), y, y1, none, far_) + pad;
		const Int arrow = (Int)(20 * k), wide = bar + pad + wName + pw + arrow + pw + wTimes + wSum + pad;
		Int x = right - wide + away;

		TheDisplay->drawFillRect(x, y, wide, high, GameMakeColor(PLATE >> 16, PLATE >> 8 & 255, PLATE & 255, (Int)(212 * seen)));
		if (fresh > 0.0f && e.kind != FRIEND)
			TheDisplay->drawFillRect(x, y, wide, high, colour(mark, 0.28f * fresh * seen));
		TheDisplay->drawFillRect(x, y, bar, high, paint);
		x += bar + pad;
		if (wName)
		{
			wideOf(text + 2, name, 14.5f * k, UALines::PLAIN, (Int)(110 * k), y, y1, named && !e.helped ? UAFeed_readable(named->getPlayerColor(), seen) : colour(MUTED, seen), x + wName - pad);
			x += wName;
		}
		const Int py = y + (high - ph) / 2;
		const IRegion2D by = { { x, py }, { x + pw, py + ph } };
		picture(e.by, by, seen, FALSE, text + 3);
		x += pw;
		// an arrow: who, whom
		const Int ax = x + arrow / 2, ay = y + high / 2, a = max(3, (Int)(6 * k));
		TheDisplay->drawLine(ax - a / 2, ay - a, ax + a / 2, ay, max(1.5f, 2.6f * k), paint);
		TheDisplay->drawLine(ax + a / 2, ay, ax - a / 2, ay + a, max(1.5f, 2.6f * k), paint);
		x += arrow;
		const IRegion2D gone = { { x, py }, { x + pw, py + ph } };
		picture(e.gone, gone, seen, e.kind == LOST, text + 4);
		x += pw;
		if (wTimes)
			wideOf(text + 1, times, 17.0f * k, UALines::BOLD, most, y, y1, colour(TEXT, seen), x += wTimes);
		if (wSum)
			wideOf(text, sum, size, UALines::TITLE, most, y, y1, colour(e.kind == MINE && !e.wave ? GOLD : MUTED, seen), x + wSum);
		y = y1 + gap;
	}
}

void UAKills_reset()
{
	s_entries.clear();
	if (TheDisplayStringManager)
		s_lines.clear();
}
