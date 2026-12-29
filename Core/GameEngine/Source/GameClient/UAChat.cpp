// UA build, Rubizh map: the chat of a match.
// No window: outlined lines stand right over the battle. Closed: the last ones, they fade. Open, with a light shadow under them
// (Enter): the history of the match and the line to write in. Every signal of the wheel is a line too; a click on it shows its place. Tab changes who reads it, the mouse wheel,
// the arrows and Page Up, Page Down turn the history, Escape closes.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/UACamera.h"

#include <deque>

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/Mouse.h"
#include "GameClient/UABoard.h"
#include "GameClient/UAChat.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAHudLayout.h"
#include "GameClient/UALang.h"
#include "GameClient/UASignal.h"
#include "GameClient/UASound.h"
#include "GameClient/UATablet.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UACoalition.h"
#include "GameNetwork/UAPause.h"

namespace
{
	enum { KEPT = 200, ROWS = 24, POPUPS = 6, MAX_LETTERS = 120 };
	const Real SHOWN = 12.0f, FADE = 1.2f;		// seconds
	// units of the plan 1920 x 1080
	const Real WIDE = 860.0f, HISTORY = 330.0f, LINE = 50.0f, PAD = 9.0f, TO = 164.0f, HINT = 190.0f, TIME = 62.0f, LETTER = 19.0f, GAP = 7.0f;

	const Color WORDS = GameMakeColor(239, 236, 226, 255), SECOND = GameMakeColor(185, 192, 171, 255), AMBER = GameMakeColor(242, 181, 58, 255);
	const Color FRIEND = GameMakeColor(169, 201, 255, 255), DANGER = GameMakeColor(240, 124, 106, 255), OWN_SIDE = GameMakeColor(140, 214, 104, 255);

	enum Kind { KIND_LINE, KIND_ALLIES, KIND_ALL, KIND_SIGNAL, KIND_PLAN };
	struct Entry
	{
		Kind kind;
		Int signal, player;
		UnicodeString name, words;
		Color colour;
		Bool own;
		Coord3D at;
		UnsignedInt frame;
		Int clock;					///< frames on the clock of the match
	};
	std::deque<Entry> s_entries;			// the newest one first
	Int s_scroll = 0;									///< so many of the newest lines are below the panel
	Int s_fresh = 0;									///< came while the player was reading older ones

	enum Part { PART_TIME, PART_TAG, PART_NAME, PART_WORDS, PARTS };
	enum { TXT_TO = ROWS * PARTS, TXT_HINT, TXT_EMPTY, TXT_FRESH, TXT_COUNT };
	DisplayString *s_text[TXT_COUNT] = {};
	Int s_wrap[TXT_COUNT] = {};

	struct Hit { IRegion2D r; Int entry; };		// entry -1: down to the newest, -2: who reads it
	const Real FIELD_MIDDLE = 22.0f;		// of the field, above the lower edge
	std::vector<Hit> s_hits;
	IRegion2D s_planLine = { { 0, 0 }, { 0, 0 } }, s_planBefore = { { 0, 0 }, { 0, 0 } };		///< "a friend draws" over the battle while the chat is closed: a click opens the tablet
	Int s_drawnWide = 0;
	IRegion2D s_panel = { { 0, 0 }, { 0, 0 } };
	Bool s_eatLeft = FALSE, s_eatRight = FALSE, s_eatMiddle = FALSE;

	Bool isInside( const IRegion2D& r, const ICoord2D& p ) { return p.x >= r.lo.x && p.x < r.hi.x && p.y >= r.lo.y && p.y < r.hi.y; }

	Color faded( Color c, Real part )
	{
		UnsignedByte r, g, b, a;
		GameGetColorComponents(c, &r, &g, &b, &a);
		return GameMakeColor(r, g, b, (Int)(a * part));
	}

	/// A light shadow under the history that is gone towards every edge. The lines are readable by their outline, not by this.
	void shadeUnder( const IRegion2D& r, Real strength )
	{
		enum { ACROSS = 20, DOWN = 14 };
		const Int w = r.hi.x - r.lo.x, h = r.hi.y - r.lo.y;
		if (h <= 0)
			return;
		const auto soft = []( Real t, Real before, Real after )		// 0 at both ends, 1 between "before" and "after"
		{
			const Real v = clamp(0.0f, min(t / before, (1.0f - t) / after), 1.0f);
			return v * v * (3.0f - 2.0f * v);
		};
		TheDisplay->beginBatch();
		for (Int j = 0; j < DOWN; ++j)
			for (Int i = 0; i < ACROSS; ++i)
			{
				const Int x0 = r.lo.x + w * i / ACROSS, x1 = r.lo.x + w * (i + 1) / ACROSS, y0 = r.lo.y + h * j / DOWN, y1 = r.lo.y + h * (j + 1) / DOWN;
				const Int alpha = (Int)(strength * soft((i + 0.5f) / ACROSS, 0.16f, 0.55f) * soft((j + 0.5f) / DOWN, 0.35f, 0.12f) + 0.5f);
				if (alpha > 0)
					TheDisplay->drawFillRect(x0, y0, x1 - x0, y1 - y0, GameMakeColor(6, 9, 5, alpha));
			}
		TheDisplay->endBatch();
	}

	/// letters with a dark outline and a shadow: they stand over snow, fire and night alike
	void outlined( DisplayString *d, Int x, Int y, Color c, Real seen )
	{
		const Int o = max(1, (Int)(1.3f * UAHud_barScale() + 0.5f));
		const Color dark = GameMakeColor(0, 0, 0, (Int)(185 * seen)), none = GameMakeColor(0, 0, 0, 0);
		d->draw(x - o, y, dark, none);
		d->draw(x + o, y, dark, none);
		d->draw(x, y - o, dark, none);
		d->draw(x, y + o, dark, dark, o, o);
		d->draw(x, y, c, none);
	}

	/// wrap: pixels, 0 = one line
	DisplayString *text( Int slot, const UnicodeString& t, Real px, Bool bold, Int wrap = 0 )
	{
		if (!s_text[slot])
			s_text[slot] = TheDisplayStringManager->newDisplayString();
		const Int points = (Int)(0.82f * UAHud_letters(px) + 0.5f);
		GameFont *font = TheWindowManager->winFindFont(bold ? "UAInterBold" : "UAInter", points < 8 ? 8 : points, FALSE);
		DisplayString *d = s_text[slot];
		if (font && d->getFont() != font)
			d->setFont(font);
		if (s_wrap[slot] != wrap)
		{
			s_wrap[slot] = wrap;
			d->setWordWrap(wrap);
		}
		if (d->getText().compare(t) != 0)
			d->setText(t);
		return d;
	}

	void add( Entry& e )
	{
		if (!TheGameLogic || !UAHud_on())
			return;
		e.frame = TheGameLogic->getFrame();
		static const AsciiString CLOCK("RzA6Clock");
		const TCounter *clock = TheScriptEngine ? TheScriptEngine->getCounter(CLOCK) : nullptr;
		e.clock = clock ? clock->value : (Int)e.frame;
		s_entries.push_front(e);
		if ((Int)s_entries.size() > KEPT)
			s_entries.pop_back();
		if (s_scroll > 0)		// who reads older lines keeps them before his eyes
		{
			++s_scroll;
			++s_fresh;
		}
	}

	/// where on the map, in two or three words
	const WideChar *placeName( const Coord3D& at )
	{
		Region3D map;
		TheTerrainLogic->getExtent(&map);
		const Real x = (at.x - map.lo.x) / max(1.0f, map.hi.x - map.lo.x), y = (at.y - map.lo.y) / max(1.0f, map.hi.y - map.lo.y);
		if (x < 0.22f) return UA_T(L"\u0431\u0456\u043b\u044f \u0431\u0430\u0437 \u0417\u0430\u0445\u043e\u0434\u0443", L"at the bases of the West");
		if (x > 0.78f) return UA_T(L"\u0431\u0456\u043b\u044f \u0431\u0430\u0437 \u0421\u0445\u043e\u0434\u0443", L"at the bases of the East");
		if (y > 0.6667f) return UA_T(L"\u0432\u0435\u0440\u0445\u043d\u044f \u0434\u043e\u0440\u043e\u0433\u0430", L"upper road");
		if (y < 0.3333f) return UA_T(L"\u043d\u0438\u0436\u043d\u044f \u0434\u043e\u0440\u043e\u0433\u0430", L"lower road");
		return UA_T(L"\u0446\u0435\u043d\u0442\u0440\u0430\u043b\u044c\u043d\u0430 \u0434\u043e\u0440\u043e\u0433\u0430", L"centre road");
	}

	/// One line whose lower edge is at "bottom"; nothing is drawn and 0 returned when it would begin above "top". compact: the
	/// chat is closed, no time.
	Int drawEntry( Int row, const Entry& e, Int left, Int wide, Int bottom, Int top, Real seen, Bool compact, Bool lit )
	{
		const Real k = UAHud_barScale();
		const Int pad = (Int)(9 * k), gap = (Int)(GAP * k), space = max(3, (Int)(6 * k)), sign = e.kind >= KIND_SIGNAL ? (Int)(24 * k) + space : 0;
		Int x = left + pad, w = 0, h = 0, wName = 0, wTag = 0;

		DisplayString *time = nullptr, *tag = nullptr, *name = nullptr;
		const Int first = row * PARTS;
		if (!compact)
		{
			UnicodeString t;
			const Int seconds = max(0, e.clock) / LOGICFRAMES_PER_SECOND;
			t.format(L"%d:%02d", seconds / 60, seconds % 60);
			time = text(first + PART_TIME, t, LETTER, FALSE);
		}
		const Int xTag = x + (compact ? 0 : (Int)(TIME * k));
		if (e.kind == KIND_ALL)
		{
			tag = text(first + PART_TAG, UnicodeString(UA_T(L"\u0423\u0441\u0456\u043c", L"All")), LETTER, FALSE);
			wTag = tag->getWidth() + space;
		}
		const Int xName = xTag + wTag + sign;
		if (!e.name.isEmpty())
		{
			UnicodeString t = e.name;
			t.concat(L":");
			name = text(first + PART_NAME, t, LETTER, TRUE);
			wName = name->getWidth() + space;
		}
		const Int xWords = xName + wName;
		UnicodeString said = e.words;
		if (e.kind == KIND_SIGNAL)
			said.format(L"%ls \u00b7 %ls", UASignal_words(e.signal), placeName(e.at));
		DisplayString *words = text(first + PART_WORDS, said, LETTER, e.kind == KIND_SIGNAL, max(40, left + wide - pad - xWords));
		words->getSize(&w, &h);
		const Int y = bottom - h - gap;
		if (y < top)
			return 0;
		if (lit)
			TheDisplay->drawFillRect(left, y, compact ? xWords + w + pad - left : wide, bottom - y, GameMakeColor(242, 181, 58, 38));
		const Int line = y + gap / 2;
		if (time)
			outlined(time, x, line, faded(SECOND, seen), seen);
		if (tag)
			outlined(tag, xTag, line, faded(AMBER, seen), seen);
		const Color mood = e.kind == KIND_PLAN ? AMBER : e.kind != KIND_SIGNAL ? WORDS : UASignal_urgent(e.signal) ? DANGER : e.own ? AMBER : FRIEND;
		if (e.kind == KIND_SIGNAL)
			UASignal_icon(e.signal, xTag + wTag + (Int)(12 * k), line + words->getFont()->height / 2, 24.0f * k, faded(mood, seen));
		else if (e.kind == KIND_PLAN)
		{
			const Int half = (Int)(15 * k), x0 = xTag + wTag + (Int)(12 * k), y0 = line + words->getFont()->height / 2;
			const IRegion2D place = { { x0 - half, y0 - half }, { x0 + half, y0 + half } };
			UATablet_sign(place, UAFeed_readable(e.colour, seen));
		}
		if (name)
			outlined(name, xName, line, UAFeed_readable(e.colour, seen), seen);
		s_drawnWide = xWords + w + pad - left;
		outlined(words, xWords, line, e.kind == KIND_LINE ? UAFeed_readable(e.colour, seen) : faded(mood, seen), seen);
		return bottom - y;
	}

	void scroll( Int lines )
	{
		s_scroll = max(0, min((Int)s_entries.size() - 1, s_scroll + lines));
		if (s_scroll == 0)
			s_fresh = 0;
	}

	Bool mayTellAll()
	{
		const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		return me && me->isPlayerActive();
	}

	Bool isShown() { return UAHud_on() && IsInGameChatActive(); }

	void otherReaders()
	{
		if (mayTellAll())		// one who watches writes to the others who watch
			SetInGameChatType(GetInGameChatType() == INGAME_CHAT_ALLIES ? INGAME_CHAT_EVERYONE : INGAME_CHAT_ALLIES);
	}

	void show( const Entry& e )
	{
		if (e.kind == KIND_PLAN)
		{
			HideInGameChat();
			UATablet_show(TRUE);
			return;
		}
		UACamera_go(&e.at);
		UASignal_again(e.player, e.signal, e.at);
	}
}

//-------------------------------------------------------------------------------------------------
void UAChat_say( const Player *from, const UnicodeString& name, Bool allies, const UnicodeString& words )
{
	Entry e = {};
	e.kind = allies ? KIND_ALLIES : KIND_ALL;
	e.player = from ? from->getPlayerIndex() : -1;
	e.name = name;
	e.words = words;
	e.colour = from ? (Color)UADraw_playerColor(from) : WORDS;
	e.own = ThePlayerList && from == ThePlayerList->getLocalPlayer();
	add(e);
	if (e.own)
		UASound_ui("UA_ChatSend");
	else
		UASound_ui("UA_ChatLine", "GUICommunicatorIncoming");
}

void UAChat_line( const UnicodeString& words, Color colour )
{
	Entry e = {};
	e.kind = KIND_LINE;
	e.player = -1;
	e.words = words;
	e.colour = colour;
	add(e);
}

void UAChat_plan( const Player *from )
{
	if (!s_entries.empty() && s_entries.front().kind == KIND_PLAN && s_entries.front().player == from->getPlayerIndex())
		s_entries.pop_front();		// who goes on drawing keeps one line
	Entry e = {};
	e.kind = KIND_PLAN;
	e.player = from->getPlayerIndex();
	e.name = UACoalition_name(from);
	e.colour = (Color)UADraw_playerColor(from);
	e.words = UA_T(L"\u043c\u0430\u043b\u044e\u0454 \u043f\u043b\u0430\u043d. \u041d\u0430\u0442\u0438\u0441\u043d\u0438, \u0449\u043e\u0431 \u0432\u0456\u0434\u043a\u0440\u0438\u0442\u0438 \u043f\u043b\u0430\u043d\u0448\u0435\u0442", L"is drawing a plan. Click to open the tablet");
	add(e);
}

void UAChat_signal( const Player *from, Int kind, const Coord3D& at )
{
	Entry e = {};
	e.kind = KIND_SIGNAL;
	e.signal = kind;
	e.player = from->getPlayerIndex();
	e.name = UACoalition_name(from);
	e.colour = (Color)UADraw_playerColor(from);
	e.own = ThePlayerList && from == ThePlayerList->getLocalPlayer();
	e.at = at;
	add(e);
}

//-------------------------------------------------------------------------------------------------
void UAChat_open( GameWindow *parent, GameWindow *entry, GameWindow *type, GameWindow *clear )
{
	if (!UAHud_on() || !parent || !entry)
		return;
	UASound_ui("UA_ChatOpen");
	s_scroll = s_fresh = 0;
	s_hits.clear();
	const Real k = UAHud_barScale();
	// over the tiles of the units, under the announcements
	IRegion2D place;
	const Int screen = TheDisplay->getHeight(), bottom = screen - (Int)((1080.0f - UAR_Units.y0 + 10.0f) * k);
	const Int line = (Int)(LINE * k), pad = (Int)(PAD * k), wide = (Int)(WIDE * k);
	const Int high = min((Int)(HISTORY * k), bottom - line - max(screen * 40 / 100, UABoard_bottom())) + line;
	place.lo.x = ((Int)TheDisplay->getWidth() - wide) / 2;
	place.lo.y = bottom - high;
	place.hi.x = place.lo.x + wide;
	place.hi.y = bottom;
	const Int w = place.hi.x - place.lo.x, h = place.hi.y - place.lo.y;
	parent->winSetPosition(place.lo.x, place.lo.y);
	parent->winSetSize(w, h);
	parent->winSetDrawFunc(UAChat_panelDraw);
	parent->winBringToTop();
	const Int field = (Int)(38 * k);
	// the field is only its letters, its strip and the line under it belong to the panel
	const Color none = WIN_COLOR_UNDEFINED;
	GadgetTextEntrySetEnabledColor(entry, none);
	GadgetTextEntrySetEnabledBorderColor(entry, none);
	GadgetTextEntrySetHiliteColor(entry, none);
	GadgetTextEntrySetHiliteBorderColor(entry, none);
	entry->winSetSize(w - 2 * pad - (Int)((TO + HINT) * k), field);
	entry->winSetFont(TheWindowManager->winFindFont("UAInter", max(8, (Int)(0.82f * UAHud_letters(LETTER) + 0.5f)), FALSE));
	entry->winClearStatus(WIN_STATUS_IMAGE | WIN_STATUS_ONE_LINE);
	entry->winSetDrawFunc(TheWindowManager->getTextEntryDrawFunc());		// the plain one: it writes 5 pixels below its upper edge
	const Int letters = entry->winGetFont() ? entry->winGetFont()->height : field;
	entry->winSetPosition(pad + (Int)(TO * k), h - (Int)(FIELD_MIDDLE * k) - letters / 2 - 5);
	GadgetTextEntrySetMaxLen(entry, MAX_LETTERS);
	if (type)
		type->winHide(TRUE);		// the panel writes it
	if (clear)
		clear->winHide(TRUE);
}

static void drawPanel( const IRegion2D& r )
{
	const Int w = r.hi.x - r.lo.x;
	s_panel = r;
	const ICoord2D mouse = TheMouse->getMouseStatus()->pos;
	Int under = -3;		// the line under the pointer in the last picture: heights are known only after the text is laid out
	for (size_t i = 0; i < s_hits.size() && under == -3; ++i)
		if (isInside(s_hits[i].r, mouse))
			under = s_hits[i].entry;
	s_hits.clear();

	const Real k = UAHud_barScale();
	const Int pad = (Int)(PAD * k), left = r.lo.x, wide = w - (Int)(12 * k), top = r.lo.y;
	const Int split = r.hi.y - (Int)(LINE * k), bottom = split;
	static Int s_high = 0;		// of the lines in the last picture
	const IRegion2D ground = { { left - (Int)(40 * k), split - s_high - (Int)(50 * k) }, { left + wide, split } };
	const Bool over = UATablet_isShown() || UABoard_isShown();		// letters over letters need more
	shadeUnder(ground, over ? 225.0f : 105.0f);
	TheDisplay->drawFillRect(left, split + (Int)(4 * k), wide, r.hi.y - split - (Int)(4 * k), GameMakeColor(6, 8, 5, over ? 235 : 165));

	// the history, the newest line at the bottom
	const Int count = (Int)s_entries.size();
	s_scroll = max(0, min(count - 1, s_scroll));
	Int y = bottom, row = 0, last = s_scroll;
	for (; last < count && row < ROWS; ++last, ++row)
	{
		const Entry& e = s_entries[last];
		const Bool lit = under == last;
		const Int used = drawEntry(row, e, left, wide, y, top, 1.0f, FALSE, lit);
		if (used == 0)
			break;
		const IRegion2D place = { { left, y - used }, { left + wide, y } };
		if (e.kind >= KIND_SIGNAL)
		{
			const Hit hit = { place, last };
			s_hits.push_back(hit);
			if (lit && e.kind == KIND_SIGNAL)
				UAHud_hint(place, UnicodeString(UA_T(L"\u041f\u043e\u043a\u0430\u0437\u0430\u0442\u0438 \u043c\u0456\u0441\u0446\u0435", L"Show the place")));
		}
		y -= used;
	}
	if (last >= count && s_scroll > 0 && y - top > (Int)(30 * k))
		scroll(-1);		// no empty room above the oldest line
	if (count == 0)
	{
		y -= (Int)(34 * k);
		DisplayString *d = text(TXT_EMPTY, UnicodeString(UA_T(L"\u0422\u0443\u0442 \u0431\u0443\u0434\u0443\u0442\u044c \u0440\u043e\u0437\u043c\u043e\u0432\u0430 \u0439 \u0441\u0438\u0433\u043d\u0430\u043b\u0438 \u0434\u0440\u0443\u0437\u0456\u0432", L"The talk and the signals of your friends will be here")), LETTER, FALSE);
		outlined(d, left + pad, (y + bottom - d->getFont()->height) / 2, SECOND, 1.0f);
	}
	s_high = bottom - y;
	const Int seen = last - s_scroll;
	if (count > seen && count > 0)
	{
		const Int track = bottom - top, thumb = max((Int)(24 * k), track * seen / count), x = r.hi.x - (Int)(4 * k);
		const Int at = top + (track - thumb) * (count - last) / max(1, count - seen);
		TheDisplay->drawFillRect(x, top, max(2, (Int)(4 * k)), track, GameMakeColor(20, 24, 15, 110));
		TheDisplay->drawFillRect(x, at, max(2, (Int)(4 * k)), thumb, GameMakeColor(190, 200, 170, 200));
	}
	if (s_fresh > 0)
	{
		UnicodeString t;
		t.format(UA_T(L"\u041d\u043e\u0432\u0456: %d", L"New: %d"), s_fresh);
		DisplayString *d = text(TXT_FRESH, t, LETTER, TRUE);
		IRegion2D place;
		place.hi.x = r.hi.x - pad - (Int)(14 * k);
		place.lo.x = place.hi.x - d->getWidth() - (Int)(20 * k);
		place.hi.y = bottom;
		place.lo.y = bottom - d->getFont()->height - (Int)(10 * k);
		TheDisplay->drawFillRect(place.lo.x, place.lo.y, place.hi.x - place.lo.x, place.hi.y - place.lo.y, AMBER);
		d->draw(place.lo.x + (Int)(10 * k), place.lo.y + (Int)(5 * k), GameMakeColor(23, 20, 10, 255), GameMakeColor(0, 0, 0, 0));
		const Hit hit = { place, -1 };
		s_hits.insert(s_hits.begin(), hit);
	}

	// the line to write in
	const Bool active = mayTellAll(), allies = GetInGameChatType() == INGAME_CHAT_ALLIES;
	const IRegion2D to = { { left, split }, { left + (Int)((TO - 8.0f) * k), r.hi.y } };
	const Hit hit = { to, -2 };
	s_hits.push_back(hit);
	DisplayString *d = text(TXT_TO, UnicodeString(!active ? UA_T(L"\u0413\u043b\u044f\u0434\u0430\u0447\u0430\u043c:", L"To watchers:") : allies ? UA_T(L"\u0421\u043e\u044e\u0437\u043d\u0438\u043a\u0430\u043c:", L"To allies:") : UA_T(L"\u0423\u0441\u0456\u043c:", L"To all:")), LETTER, TRUE);
	const Int middle = r.hi.y - (Int)(FIELD_MIDDLE * k);
	outlined(d, left + (Int)(9 * k), middle - d->getFont()->height / 2, active && isInside(to, mouse) ? WORDS : allies ? OWN_SIDE : AMBER, 1.0f);
	TheDisplay->drawFillRect(left, r.hi.y - max(2, (Int)(2 * k)), wide, max(2, (Int)(2 * k)), faded(allies ? OWN_SIDE : AMBER, 0.75f));
	if (active)
	{
		d = text(TXT_HINT, UnicodeString(allies ? UA_T(L"Tab: \u0443\u0441\u0456\u043c", L"Tab: to all") : UA_T(L"Tab: \u0441\u043e\u044e\u0437\u043d\u0438\u043a\u0430\u043c", L"Tab: to allies")), 17.0f, FALSE);
		outlined(d, left + wide - pad - d->getWidth(), middle - d->getFont()->height / 2, SECOND, 1.0f);
	}
}

void UAChat_panelDraw( GameWindow *window, WinInstanceData * )
{
	if (!TheMouse || !TheGameLogic)
		return;
	IRegion2D r;
	Int w, h;
	window->winGetScreenPosition(&r.lo.x, &r.lo.y);
	window->winGetSize(&w, &h);
	r.hi.x = r.lo.x + w;
	r.hi.y = r.lo.y + h;
	drawPanel(r);
}

void UAChat_draw()
{
	if (!TheGameLogic || !TheDisplay || !UAHud_on() || isShown())
		return;
	const Real k = UAHud_barScale();
	const UnsignedInt now = TheGameLogic->getFrame();
	const Int wide = (Int)(WIDE * k), left = ((Int)TheDisplay->getWidth() - wide) / 2;
	Int bottom = TheDisplay->getHeight() - (Int)((1080.0f - UAR_Units.y0 + 10.0f) * k), row = 0;
	s_planBefore = s_planLine;
	s_planLine.lo.x = s_planLine.lo.y = s_planLine.hi.x = s_planLine.hi.y = 0;
	for (const Entry& e : s_entries)
	{
		const Real age = now >= e.frame ? (Real)(now - e.frame) / LOGICFRAMES_PER_SECOND : SHOWN + FADE;
		if (age >= SHOWN + FADE || row >= POPUPS)
			break;
		if (e.kind == KIND_SIGNAL && e.own)
			continue;		// he sees his own mark
		const Real seen = age > SHOWN ? 1.0f - (age - SHOWN) / FADE : 1.0f;
		const Bool plan = e.kind == KIND_PLAN && !UATablet_isShown(), over = plan && isInside(s_planBefore, TheMouse->getMouseStatus()->pos);
		const Int used = drawEntry(row++, e, left, wide, bottom, UABoard_bottom(), seen, TRUE, over);
		if (plan && s_planLine.hi.x == 0 && used > 0)
		{
			s_planLine.lo.x = left;
			s_planLine.hi.x = left + s_drawnWide;
			s_planLine.lo.y = bottom - used;
			s_planLine.hi.y = bottom;
		}
		bottom -= used;
	}
}

//-------------------------------------------------------------------------------------------------
Bool UAChat_mouse( Int gwm, const ICoord2D& mouse )
{
	const Bool in = isShown() && isInside(s_panel, mouse);
	Bool eat;
	switch (gwm)
	{
		case GWM_WHEEL_UP:
		case GWM_WHEEL_DOWN:
			if (in)
				scroll(gwm == GWM_WHEEL_UP ? 2 : -2);
			return in;
		case GWM_LEFT_DOWN: case GWM_LEFT_DOUBLE_CLICK:
			s_eatLeft = in;
			if (!isShown() && isInside(s_planLine, mouse))
			{
				UATablet_show(TRUE);
				s_eatLeft = TRUE;
				return TRUE;
			}
			for (size_t i = 0; in && i < s_hits.size(); ++i)
			{
				if (!isInside(s_hits[i].r, mouse))
					continue;
				const Int entry = s_hits[i].entry;
				if (entry == -2)
					otherReaders();
				else if (entry == -1)
					scroll(-KEPT);
				else if (entry < (Int)s_entries.size())
					show(s_entries[entry]);
				break;
			}
			return in;
		case GWM_LEFT_DRAG: return s_eatLeft;
		case GWM_LEFT_UP: eat = s_eatLeft; s_eatLeft = FALSE; return eat;
		case GWM_RIGHT_DOWN: case GWM_RIGHT_DOUBLE_CLICK: s_eatRight = in; return in;
		case GWM_RIGHT_DRAG: return s_eatRight;
		case GWM_RIGHT_UP: eat = s_eatRight; s_eatRight = FALSE; return eat;
		case GWM_MIDDLE_DOWN: case GWM_MIDDLE_DOUBLE_CLICK: s_eatMiddle = in; return in;
		case GWM_MIDDLE_UP: eat = s_eatMiddle; s_eatMiddle = FALSE; return eat;
		default: return FALSE;
	}
}

Bool UAChat_key( UnsignedByte key, UnsignedByte state, Bool held )
{
	if (!isShown() || !BitIsSet(state, KEY_STATE_DOWN))
		return FALSE;
	switch (key)
	{
		case KEY_ESC: HideInGameChat(); return TRUE;
		case KEY_TAB:
			if (!held)
				otherReaders();
			return TRUE;
		case KEY_ENTER: case KEY_KPENTER: return held;		// the press that opened the chat does not close it again
		case KEY_UP: scroll(1); return TRUE;
		case KEY_DOWN: scroll(-1); return TRUE;
		case KEY_PGUP: scroll(8); return TRUE;
		case KEY_PGDN: scroll(-8); return TRUE;
		default: return FALSE;
	}
}

void UAChat_reset()
{
	s_entries.clear();
	s_hits.clear();
	s_scroll = s_fresh = 0;
	s_eatLeft = s_eatRight = s_eatMiddle = FALSE;
	for (Int i = 0; i < TXT_COUNT; ++i)
	{
		if (s_text[i])
			TheDisplayStringManager->freeDisplayString(s_text[i]);
		s_text[i] = nullptr;
		s_wrap[i] = 0;
	}
}
