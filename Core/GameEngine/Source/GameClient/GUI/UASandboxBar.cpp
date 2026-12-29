// UA build: bar and panel of the sandbox, see UASandboxBar.h. Places are in units of the match bar (UAHud_barScale): those of the
// bar from its upper left corner, those of the panel from its own, those of the count from the middle of the upper edge.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/UASandboxBar.h"

#include "Common/FramePacer.h"
#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/RandomValue.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/GameWindow.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Mouse.h"
#include "GameClient/Shell.h"
#include "GameClient/UAArmory.h"
#include "GameClient/UAGuide.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAHudLayout.h"
#include "GameClient/UALang.h"
#include "GameClient/UAScenes.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UAWeather.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GameInfo.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UASandbox.h"

#include <sstream>
#include <string>
#include <vector>

extern Bool g_uaQuickStart;

namespace
{
	const Real SPEEDS[] = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f };
	const Int COUNTS[] = { 1, 5, 10, 20 };
	enum { SPEED_COUNT = ARRAY_SIZE(SPEEDS), SPEED_NORMAL = 2, COUNT_COUNT = ARRAY_SIZE(COUNTS), COLUMNS = 4 };
	enum Sky { SKY_CLEAR, SKY_CLOUDY, SKY_RAIN, SKY_FOG, SKIES };
	enum Hour { HOUR_MORNING, HOUR_DAY, HOUR_EVENING, HOUR_NIGHT, HOURS };
	enum Tool { TOOL_NONE, TOOL_PUT, TOOL_RUB };
	const Real RUB = 40.0f, TURN_FROM = 12.0f;				// world units: size of the eraser; a shorter pull does not turn the troops

	Int s_speed = SPEED_NORMAL, s_sky = SKY_CLEAR, s_hour = HOUR_DAY;
	Int s_side = 1, s_army = 0, s_kind = 1, s_count = 2;
	Bool s_paused = FALSE, s_hidden = FALSE, s_seen = FALSE;
	Tool s_tool = TOOL_NONE;
	const ThingTemplate *s_thing = nullptr;
	double s_owed = 0.0;
	Bool s_anchored = FALSE;									///< the button is held: the troops will stand here and look where the pointer goes
	Coord3D s_anchor;
	std::vector<UAArmoryThing> s_row;
	Int s_rowArmy = -1, s_rowKind = -1;
	Int s_alive[3] = { 0, 0, 0 };
	// the page of the map: what is chosen there, the match gets it with the button
	Bool s_mapPage = FALSE, s_typing = FALSE;
	UASandboxSetup s_setup;
	Bool& s_newMap = s_setup.newMap;
	UAMapChoice& s_choice = s_setup.map;
	Bool s_bring = FALSE;									///< the troops of the setup have still to come
	enum { PLAN = 104 };									///< squares along a side of the little plan
	struct Strip { UnsignedByte x, y, wide; Color c; };		///< neighbours of one colour
	std::vector<Strip> s_plan;
	UAMapChoice s_planOf;
	UnsignedInt s_countedAt = 0;

	const Color LIGHT = GameMakeColor(239, 236, 226, 255), MUTED = GameMakeColor(185, 192, 171, 255), AMBER = GameMakeColor(242, 181, 58, 255), INK = GameMakeColor(23, 20, 10, 255);
	const Color BLUE = GameMakeColor(169, 201, 255, 255), REDDISH = GameMakeColor(255, 179, 156, 255);

	Color paintOf( Int side ) { return side == 1 ? BLUE : REDDISH; }

	void setSky()
	{
		UAWeather_force(FALSE, s_sky == SKY_RAIN ? 1.0f : 0.0f);
		UAWeather_forceMood("fog", s_sky == SKY_FOG ? 1.0f : 0.0f);
		UAWeather_forceMood("cloudy", s_sky == SKY_CLOUDY || s_sky == SKY_RAIN ? 1.0f : 0.0f);
		static const Real PLACES[HOURS] = { 0.10f, 0.45f, 0.91f, 0.45f };		// of the sun, the last one of the moon
		UAWeather_force(TRUE, s_hour == HOUR_NIGHT ? 1.0f : 0.0f);
		UAWeather_forceHour(PLACES[s_hour]);
	}

	void setPause( Bool on )
	{
		s_paused = on;
		if (TheGameLogic->isGamePaused() != on)
			TheGameLogic->setGamePaused(on, FALSE, FALSE);
	}

	void drop() { s_tool = TOOL_NONE; s_thing = nullptr; s_anchored = FALSE; }

	void drawnPlan()
	{
		if (!s_plan.empty() && s_planOf == s_choice)
			return;
		s_planOf = s_choice;
		s_plan.clear();
		std::vector<unsigned> colours;
		UAMapGen_plan(s_choice, PLAN, colours);
		for (Int y = 0; y < PLAN; ++y)
			for (Int x = 0, from = 0; x < PLAN; ++x)
				if (x == PLAN - 1 || colours[y * PLAN + x + 1] != colours[y * PLAN + x])
				{
					s_plan.push_back({ (UnsignedByte)from, (UnsignedByte)y, (UnsignedByte)(x + 1 - from), (Color)colours[y * PLAN + x] });
					from = x + 1;
				}
	}

	/// the same match begins again on the chosen ground, the troops are gone
	void makeMap()
	{
		s_choice.number = max(1u, s_choice.number);
		UASandbox_setMap(s_newMap, s_choice);
		const AsciiString map = TheGlobalData->m_mapName;
		const Int fps = TheFramePacer->getFramesPerSecondLimit(), seed = TheSkirmishGameInfo ? TheSkirmishGameInfo->getSeed() : 0;
		setPause(FALSE);
		TheGameLogic->clearGameData(FALSE);
		TheGameEngine->setQuitting(FALSE);
		UASandbox_want();
		UASandbox_begins();
		TheWritableGlobalData->m_pendingFile = map;
		GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_NEW_GAME);
		msg->appendIntegerArgument(GAME_SKIRMISH);
		msg->appendIntegerArgument(DIFFICULTY_NORMAL);
		msg->appendIntegerArgument(0);
		msg->appendIntegerArgument(fps);
		InitRandom(seed);
		TheInGameUI->setClientQuiet(TRUE);
	}

	/// a group of the first troops: the place near "at" where most of it can stand
	void bringGroup( const ThingTemplate *what, Int side, Int count, const Coord3D& at )
	{
		const Real angle = side == 1 ? 0.0f : PI, away = side == 1 ? -1.0f : 1.0f;
		Coord3D best = at;
		Int most = -1;
		std::vector<UASandboxSpot> spots;
		for (Int back = 0; back < 5 && most < count; ++back)
			for (Int i = 0; i < 7 && most < count; ++i)
			{
				Coord3D p = at;
				p.x += away * back * 45.0f;
				p.y += ((i + 1) / 2) * (i % 2 ? 35.0f : -35.0f);
				UASandbox_formation(what, count, p, angle, spots);
				Int good = 0;
				for (const UASandboxSpot& spot : spots)
					good += spot.good ? 1 : 0;
				if (good > most)
				{
					most = good;
					best = p;
				}
			}
		UASandbox_put(what, side, count, best, angle);
	}

	/// both armies of the setup face each other over open ground: infantry in front, vehicles behind it. The lists of the screen
	/// "Armies" begin with what is most telling of an army, and that is armed
	void bringTroops()
	{
		struct Group { Int kind, place, count; Real x, y; };
		static const Group SQUAD[] = { { 0, 0, 5, 140, -45 }, { 0, 1, 3, 140, 45 }, { 1, 0, 3, 200, -50 }, { 1, 1, 2, 200, 60 } };
		static const Group MANY[] = { { 0, 0, 10, 190, -150 }, { 0, 0, 10, 190, 60 }, { 0, 1, 10, 190, -45 }, { 0, 1, 5, 190, 150 }, { 1, 0, 6, 270, -110 }, { 1, 1, 6, 270, 110 }, { 1, 2, 4, 350, -80 }, { 1, 3, 4, 350, 80 } };
		const Group *groups = s_setup.force == 2 ? MANY : SQUAD;
		const Int count = s_setup.force == 2 ? ARRAY_SIZE(MANY) : ARRAY_SIZE(SQUAD);
		std::vector<UAArmoryThing> things;
		for (Int side = 1; side <= 2 && s_setup.force > 0; ++side)
			for (Int i = 0; i < count; ++i)
			{
				UAArmory_things(s_setup.army[side], groups[i].kind, things);
				if (groups[i].place >= (Int)things.size())
					continue;
				Coord3D at = UASandbox_middle();
				at.x += side == 1 ? -groups[i].x : groups[i].x;
				at.y += groups[i].y;
				bringGroup(things[groups[i].place].thing, side, groups[i].count, at);
			}
	}

	const std::vector<UAArmoryThing>& row()
	{
		if (s_rowArmy != s_army || s_rowKind != s_kind)
		{
			s_rowArmy = s_army;
			s_rowKind = s_kind;
			UAArmory_things(s_army, s_kind, s_row);
		}
		return s_row;
	}

	void countSides()
	{
		const UnsignedInt clock = timeGetTime();
		if (s_countedAt && clock - s_countedAt < 200)
			return;
		s_countedAt = clock;
		for (Int side = 1; side <= 2; ++side)
			s_alive[side] = UASandbox_alive(side);
	}

	// ---- places -------------------------------------------------------------------------------------------------------------

	enum Plate { BAR, PANEL, TOP };
	enum Kind { K_NONE, K_START, K_AGAIN, K_SPEED, K_LEAD, K_SKY, K_HOUR, K_HIDE, K_LEAVE, K_SIDE, K_ARMY, K_KIND, K_THING, K_COUNT, K_RUB, K_CLEAR,
		K_TAB, K_GROUND, K_NUMBER, K_LUCK, K_SIZE, K_RIVER, K_FOREST, K_TOWN, K_HILLS, K_MAKE };
	struct Key { Kind kind; Int value; Plate on; Real x, y, w, h; };

	const Real WIDE = 1850.0f, HIGH = 108.0f, KEYS_Y = 38.0f, KEYS_H = 56.0f;
	const Real PANEL_W = 448.0f, PANEL_H = 888.0f, GRID_Y = 214.0f, TILE_H = 80.0f, NAME_Y = 636.0f, COUNT_Y = 674.0f, TOOLS_Y = 730.0f, HELP_Y = 790.0f;
	const Real TAB_H = 50.0f, PLAN_Y = 116.0f, PLAN_SIDE = 312.0f, NUMBER_Y = 438.0f, CHOICES_Y = 488.0f, CHOICE_H = 45.0f, MAKE_Y = 722.0f, NOTE_Y = 790.0f;
	const Real TOP_W = 620.0f, TOP_H = 58.0f;

	/// the bar stands beside the small map, on a narrow screen it shrinks
	Real unit() { return min(UAHud_barScale(), (TheDisplay->getWidth() - 334.0f * UAHud_barScale()) / WIDE); }

	void origin( Plate on, Real *x, Real *y )
	{
		const Real k = unit(), w = TheDisplay->getWidth(), h = TheDisplay->getHeight();
		switch (on)
		{
			case BAR: *x = min(max((w - WIDE * k) * 0.5f, 326.0f * UAHud_barScale()), w - WIDE * k); *y = h - (HIGH + 6.0f) * k; break;
			case PANEL: *x = w - (PANEL_W + 8.0f) * k; *y = max(4.0f, h - (HIGH + 18.0f + PANEL_H) * k); break;
			default: *x = (w - TOP_W * k) * 0.5f; *y = 6.0f * k; break;
		}
	}

	IRegion2D area( Plate on, Real x, Real y, Real w, Real h )
	{
		Real left, top;
		origin(on, &left, &top);
		const Real k = unit();
		IRegion2D r;
		r.lo.x = (Int)floorf(left + x * k + 0.5f); r.hi.x = (Int)floorf(left + (x + w) * k + 0.5f);
		r.lo.y = (Int)floorf(top + y * k + 0.5f); r.hi.y = (Int)floorf(top + (y + h) * k + 0.5f);
		return r;
	}

	Bool inside( const IRegion2D& r, const ICoord2D& p ) { return p.x >= r.lo.x && p.x < r.hi.x && p.y >= r.lo.y && p.y < r.hi.y; }
	Bool placing() { return !UASandbox_fighting(); }

	void layout( std::vector<Key>& keys )
	{
		keys.clear();
		Real x = 18.0f;
		auto put = [&]( Kind kind, Int value, Real w, Real gap ) { keys.push_back({ kind, value, BAR, x, KEYS_Y, w, KEYS_H }); x += w + gap; };
		put(K_START, 0, 164.0f, 6.0f);
		put(K_AGAIN, 0, 136.0f, 20.0f);
		for (Int i = 0; i < SPEED_COUNT; ++i)
			put(K_SPEED, i, 58.0f, i == SPEED_COUNT - 1 ? 20.0f : 4.0f);
		for (Int i = 0; i < 3; ++i)
			put(K_LEAD, i, i == 0 ? 112.0f : 92.0f, i == 2 ? 20.0f : 4.0f);
		for (Int i = 0; i < SKIES; ++i)
			put(K_SKY, i, 84.0f, i == SKIES - 1 ? 20.0f : 4.0f);
		for (Int i = 0; i < HOURS; ++i)
			put(K_HOUR, i, 78.0f, i == HOURS - 1 ? 20.0f : 4.0f);
		x = WIDE - 18.0f - 2 * 58.0f - 6.0f;
		put(K_HIDE, 0, 58.0f, 6.0f);
		put(K_LEAVE, 0, 58.0f, 0.0f);
		if (!placing())
			return;
		const Real in = 14.0f, all = PANEL_W - 2 * in;
		for (Int i = 0; i < 2; ++i)
			keys.push_back({ K_TAB, i, PANEL, in + i * (all + 6.0f) * 0.5f, 12.0f, (all - 6.0f) * 0.5f, 42.0f });
		if (s_mapPage)
		{
			for (Int i = 0; i < 2; ++i)
				keys.push_back({ K_GROUND, i, PANEL, in + i * (all + 6.0f) * 0.5f, 14.0f + TAB_H, (all - 6.0f) * 0.5f, 40.0f });
			keys.push_back({ K_MAKE, 0, PANEL, in, MAKE_Y, all, 56.0f });
			if (!s_newMap)
				return;
			keys.push_back({ K_NUMBER, -1, PANEL, in + 112.0f, NUMBER_Y, 44.0f, 42.0f });
			keys.push_back({ K_NUMBER, 1, PANEL, in + 252.0f, NUMBER_Y, 44.0f, 42.0f });
			keys.push_back({ K_LUCK, 0, PANEL, in + 304.0f, NUMBER_Y, all - 304.0f, 42.0f });
			static const Int MANY[5] = { 3, 2, 3, 3, 3 };
			for (Int r = 0; r < 5; ++r)
				for (Int i = 0; i < MANY[r]; ++i)
					keys.push_back({ (Kind)(K_SIZE + r), i, PANEL, in + 112.0f + i * (all - 108.0f) / MANY[r], CHOICES_Y + r * CHOICE_H, (all - 108.0f) / MANY[r] - 4.0f, CHOICE_H - 5.0f });
			return;
		}
		for (Int i = 0; i < 2; ++i)
			keys.push_back({ K_SIDE, i + 1, PANEL, in + i * (all + 6.0f) * 0.5f, 14.0f + TAB_H, (all - 6.0f) * 0.5f, 46.0f });
		for (Int i = 0; i < UAArmory_armies(); ++i)
			keys.push_back({ K_ARMY, i, PANEL, in + i * all / 8.0f, 68.0f + TAB_H, all / 8.0f - 3.0f, 40.0f });
		static const Real WORDS[5] = { 74.0f, 86.0f, 86.0f, 76.0f, 98.0f };
		x = in;
		for (Int i = 0; i < 5; ++i)
		{
			keys.push_back({ K_KIND, i, PANEL, x, 116.0f + TAB_H, WORDS[i] - 3.0f, 38.0f });
			x += WORDS[i];
		}
		const std::vector<UAArmoryThing>& things = row();
		for (Int i = 0; i < (Int)things.size(); ++i)
			keys.push_back({ K_THING, i, PANEL, in + (i % COLUMNS) * all / COLUMNS, GRID_Y + (i / COLUMNS) * (TILE_H + 4.0f), all / COLUMNS - 4.0f, TILE_H });
		for (Int i = 0; i < COUNT_COUNT; ++i)
			keys.push_back({ K_COUNT, i, PANEL, in + 150.0f + i * 68.0f, COUNT_Y, 64.0f, 46.0f });
		keys.push_back({ K_RUB, 0, PANEL, in, TOOLS_Y, (all - 6.0f) * 0.5f, 46.0f });
		keys.push_back({ K_CLEAR, 0, PANEL, in + (all + 6.0f) * 0.5f, TOOLS_Y, (all - 6.0f) * 0.5f, 46.0f });
	}

	Bool find( const ICoord2D& mouse, Key *out )
	{
		std::vector<Key> keys;
		layout(keys);
		for (const Key& key : keys)
			if (inside(area(key.on, key.x, key.y, key.w, key.h), mouse))
			{
				*out = key;
				return TRUE;
			}
		return FALSE;
	}

	Bool overPlate( const ICoord2D& mouse )
	{
		return inside(area(BAR, 0, 0, WIDE, HIGH), mouse) || (placing() && inside(area(PANEL, 0, 0, PANEL_W, PANEL_H), mouse));
	}

	Bool overMap( const ICoord2D& mouse )
	{
		IRegion2D r;
		UAHud_place(UAR_ArtLeft, &r);
		r.hi.x = r.lo.x + (Int)(326.0f * UAHud_barScale());
		return inside(r, mouse);
	}

	/// nothing answers while a window lies over the battle
	Bool covered() { return !TheInGameUI || TheInGameUI->isQuitMenuVisible() || UAGuide_isOpen() || (TheShell && TheShell->isShellActive()); }

	void again()
	{
		UASandbox_again();
		setPause(FALSE);
		s_countedAt = 0;
	}

	int *choiceOf( Kind kind )
	{
		return kind == K_SIZE ? &s_choice.size : kind == K_RIVER ? &s_choice.river : kind == K_FOREST ? &s_choice.forest : kind == K_TOWN ? &s_choice.town : &s_choice.hills;
	}

	void press( const Key& key )
	{
		uakit::click();
		switch (key.kind)
		{
			case K_START:
				if (!placing())
					setPause(!s_paused);
				else if (s_alive[1] + s_alive[2] > 0)
				{
					drop();
					UASandbox_start();
					setPause(FALSE);
				}
				break;
			case K_AGAIN: again(); break;
			case K_SPEED: s_speed = key.value; s_owed = 0.0; break;
			case K_LEAD: UASandbox_setLead(key.value); break;
			case K_SKY: s_sky = s_setup.sky = key.value; setSky(); break;
			case K_HOUR: s_hour = s_setup.hour = key.value; setSky(); break;
			case K_HIDE: s_hidden = TRUE; drop(); break;
			case K_LEAVE: setPause(FALSE); TheGameLogic->exitGame(); break;
			case K_SIDE: s_side = key.value; s_army = s_setup.army[s_side]; drop(); break;
			case K_ARMY: s_army = s_setup.army[s_side] = key.value; drop(); break;
			case K_KIND: s_kind = key.value; drop(); break;
			case K_THING:
			{
				const ThingTemplate *thing = row()[key.value].thing;
				const Bool same = s_tool == TOOL_PUT && s_thing == thing;
				drop();
				if (!same)
				{
					s_tool = TOOL_PUT;
					s_thing = thing;
					TheInGameUI->deselectAllDrawables();
				}
				break;
			}
			case K_COUNT: s_count = key.value; break;
			case K_RUB:
			{
				const Bool same = s_tool == TOOL_RUB;
				drop();
				s_tool = same ? TOOL_NONE : TOOL_RUB;
				break;
			}
			case K_CLEAR: UASandbox_clear(); s_countedAt = 0; break;
			case K_TAB: s_mapPage = key.value == 1; s_typing = FALSE; drop(); break;
			case K_GROUND: s_newMap = key.value == 1; break;
			case K_NUMBER: s_choice.number = (s_choice.number + 9998 + key.value) % 9999 + 1; s_typing = FALSE; break;
			case K_LUCK: s_choice.number = GameClientRandomValue(1, 9999); s_typing = FALSE; break;
			case K_SIZE: case K_RIVER: case K_FOREST: case K_TOWN: case K_HILLS: *choiceOf(key.kind) = key.value; break;
			case K_MAKE: makeMap(); break;
			default: break;
		}
	}

	// ---- the field ----------------------------------------------------------------------------------------------------------

	Bool ground( const ICoord2D& mouse, Coord3D *at ) { return TheTacticalView && TheTacticalView->screenToTerrain(&mouse, at); }

	/// where the troops under the pointer will look: at the other side, or where the player pulls
	Real turnTo( const Coord3D& from, const Coord3D& to )
	{
		const Real x = to.x - from.x, y = to.y - from.y;
		return x * x + y * y > sqr(TURN_FROM) ? atan2f(y, x) : s_side == 1 ? 0.0f : PI;
	}

	void line( const Coord3D& a, const Coord3D& b, Real wide, Color c )
	{
		ICoord2D from, to;
		if (TheTacticalView->worldToScreen(&a, &from) && TheTacticalView->worldToScreen(&b, &to))
			TheDisplay->drawLine(from.x, from.y, to.x, to.y, wide, c);
	}

	Coord3D onGround( Real x, Real y )
	{
		Coord3D p;
		p.set(x, y, TheTerrainLogic->getGroundHeight(x, y) + 1.0f);
		return p;
	}

	/// before they are put: one arrow for each, where it will stand and look
	void drawPlan( const ICoord2D& mouse )
	{
		Coord3D at;
		if (!ground(mouse, &at))
			return;
		const Real wide = max(1.5f, 2.6f * unit());
		if (s_tool == TOOL_RUB)
		{
			Coord3D before = onGround(at.x + RUB, at.y);
			for (Int i = 1; i <= 28; ++i)
			{
				const Coord3D next = onGround(at.x + RUB * cosf(2.0f * PI * i / 28), at.y + RUB * sinf(2.0f * PI * i / 28));
				line(before, next, wide, GameMakeColor(255, 90, 70, 235));
				before = next;
			}
			return;
		}
		const Coord3D centre = s_anchored ? s_anchor : at;
		const Real turn = turnTo(centre, at);
		std::vector<UASandboxSpot> spots;
		UASandbox_formation(s_thing, COUNTS[s_count], centre, turn, spots);
		const Real size = s_thing->isKindOf(KINDOF_INFANTRY) ? 5.0f : max(9.0f, s_thing->getTemplateGeometryInfo().getMajorRadius() * 0.8f);
		for (const UASandboxSpot& spot : spots)
		{
			const Color c = !spot.good ? GameMakeColor(255, 70, 50, 235) : s_side == 1 ? GameMakeColor(120, 175, 255, 255) : GameMakeColor(255, 130, 100, 255);
			auto corner = [&]( Real far_, Real angle ) { return onGround(spot.at.x + cosf(turn + angle) * far_ * size, spot.at.y + sinf(turn + angle) * far_ * size); };
			if (!spot.good)
			{
				line(corner(0.9f, PI * 0.25f), corner(0.9f, PI * 1.25f), wide, c);
				line(corner(0.9f, PI * 0.75f), corner(0.9f, PI * 1.75f), wide, c);
				continue;
			}
			const Coord3D nose = corner(1.2f, 0.0f), left = corner(1.0f, PI * 0.78f), right = corner(1.0f, -PI * 0.78f), tail = corner(0.35f, PI);
			line(nose, left, wide, c);
			line(left, tail, wide, c);
			line(tail, right, wide, c);
			line(right, nose, wide, c);
		}
	}

	// ---- drawing ------------------------------------------------------------------------------------------------------------

	void picture( const Image *image, const IRegion2D& r, Color c = 0xffffffff )
	{
		if (image)
			TheDisplay->drawImage(image, r.lo.x, r.lo.y, r.hi.x, r.hi.y, c);
	}

	void sign( const char *name, Plate on, Real cx, Real cy, Real size )
	{
		picture(TheMappedImageCollection->findImageByName(name), area(on, cx - size * 0.5f, cy - size * 0.5f, size, size));
	}

	void word( const char *key, const wchar_t *t, uakit::FontKind font, Real size, Plate on, Real x, Real y, Real w, Real h, Int align, Color c, Bool shadow = TRUE )
	{
		const Real u = uakit::scale(), k = unit();
		Real left, top;
		origin(on, &left, &top);
		// the letters shrink with the bar where the screen is narrow
		uakit::text(key, UnicodeString(t), font, UAHud_letters(size) * k / UAHud_barScale() / u, (left + x * k - uakit::left()) / u, (top + y * k - uakit::top()) / u, w * k / u, h * k / u, align, c, shadow);
	}

	void fill( Plate on, Real x, Real y, Real w, Real h, Color c )
	{
		const IRegion2D r = area(on, x, y, w, h);
		TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, max(1, r.hi.y - r.lo.y), c);
	}

	const wchar_t *const nameOf( const Key& key )
	{
		switch (key.kind)
		{
			case K_START: return placing() ? UA_T(L"\u0421\u0422\u0410\u0420\u0422", L"START") : s_paused ? UA_T(L"\u0414\u0410\u041b\u0406", L"GO ON") : UA_T(L"\u041f\u0410\u0423\u0417\u0410", L"PAUSE");
			case K_AGAIN: return UA_T(L"\u0421\u041f\u041e\u0427\u0410\u0422\u041a\u0423", L"AGAIN");
			case K_SPEED:
			{
				static const wchar_t *const WORDS[SPEED_COUNT] = { L"\u00d70.25", L"\u00d70.5", L"\u00d71", L"\u00d72", L"\u00d74" };
				return WORDS[key.value];
			}
			case K_LEAD: return key.value == 0 ? UA_T(L"\u0414\u0418\u0412\u041b\u042e\u0421\u042c", L"WATCH") : key.value == 1 ? UA_T(L"\u0417\u0410\u0425\u0406\u0414", L"WEST") : UA_T(L"\u0421\u0425\u0406\u0414", L"EAST");
			case K_SIDE: return key.value == 1 ? UA_T(L"\u0417\u0410\u0425\u0406\u0414", L"WEST") : UA_T(L"\u0421\u0425\u0406\u0414", L"EAST");
			case K_SKY:
				return key.value == SKY_CLEAR ? UA_T(L"\u042f\u0421\u041d\u041e", L"CLEAR") : key.value == SKY_CLOUDY ? UA_T(L"\u0425\u041c\u0410\u0420\u0418", L"CLOUDS") : key.value == SKY_RAIN ? UA_T(L"\u0414\u041e\u0429", L"RAIN") : UA_T(L"\u0422\u0423\u041c\u0410\u041d", L"FOG");
			case K_HOUR:
				return key.value == HOUR_MORNING ? UA_T(L"\u0420\u0410\u041d\u041e\u041a", L"DAWN") : key.value == HOUR_DAY ? UA_T(L"\u0414\u0415\u041d\u042c", L"DAY") : key.value == HOUR_EVENING ? UA_T(L"\u0412\u0415\u0427\u0406\u0420", L"DUSK") : UA_T(L"\u041d\u0406\u0427", L"NIGHT");
			case K_KIND:
			{
				static const wchar_t *const UK[5] = { L"\u041f\u0456\u0445\u043e\u0442\u0430", L"\u0422\u0435\u0445\u043d\u0456\u043a\u0430", L"\u0410\u0432\u0456\u0430\u0446\u0456\u044f", L"\u0414\u0440\u043e\u043d\u0438", L"\u041e\u0431\u043e\u0440\u043e\u043d\u0430" };
				static const wchar_t *const EN[5] = { L"Infantry", L"Armor", L"Aircraft", L"Drones", L"Defence" };
				return UA_T(UK[key.value], EN[key.value]);
			}
			case K_COUNT:
			{
				static const wchar_t *const WORDS[COUNT_COUNT] = { L"1", L"5", L"10", L"20" };
				return WORDS[key.value];
			}
			case K_RUB: return UA_T(L"\u0413\u0443\u043c\u043a\u0430", L"Eraser");
			case K_CLEAR: return UA_T(L"\u041f\u0440\u0438\u0431\u0440\u0430\u0442\u0438 \u0432\u0441\u0435", L"Clear the field");
			case K_TAB: return key.value == 0 ? UA_T(L"\u0412\u0406\u0419\u0421\u042c\u041a\u0410", L"TROOPS") : UA_T(L"\u041a\u0410\u0420\u0422\u0410", L"MAP");
			case K_GROUND: return key.value == 0 ? UA_T(L"\u0420\u0443\u0431\u0456\u0436", L"Rubizh") : UA_T(L"\u041d\u043e\u0432\u0430 \u043a\u0430\u0440\u0442\u0430", L"New map");
			case K_NUMBER: return key.value < 0 ? L"\u2212" : L"+";
			case K_LUCK: return UA_T(L"\u041d\u0430\u0432\u043c\u0430\u043d\u043d\u044f", L"Random");
			case K_SIZE: return key.value == 0 ? UA_T(L"\u041c\u0430\u043b\u0430", L"Small") : key.value == 1 ? UA_T(L"\u0421\u0435\u0440\u0435\u0434\u043d\u044f", L"Middle") : UA_T(L"\u0412\u0435\u043b\u0438\u043a\u0430", L"Large");
			case K_RIVER: return key.value == 0 ? UA_T(L"\u041d\u0435\u043c\u0430\u0454", L"None") : UA_T(L"\u0404", L"Yes");
			case K_FOREST: return key.value == 0 ? UA_T(L"\u041c\u0430\u043b\u043e", L"Little") : key.value == 1 ? UA_T(L"\u041d\u043e\u0440\u043c\u0430", L"Some") : UA_T(L"\u0411\u0430\u0433\u0430\u0442\u043e", L"Much");
			case K_TOWN: return key.value == 0 ? UA_T(L"\u041d\u0435\u043c\u0430\u0454", L"None") : key.value == 1 ? UA_T(L"\u041c\u0430\u043b\u0435", L"Small") : UA_T(L"\u0412\u0435\u043b\u0438\u043a\u0435", L"Large");
			case K_HILLS: return key.value == 0 ? UA_T(L"\u0420\u0456\u0432\u043d\u043e", L"Flat") : key.value == 1 ? UA_T(L"\u0421\u0435\u0440\u0435\u0434\u043d\u0456", L"Some") : UA_T(L"\u0412\u0438\u0441\u043e\u043a\u0456", L"High");
			case K_MAKE: return s_newMap ? UA_T(L"\u0421\u0422\u0412\u041e\u0420\u0418\u0422\u0418 \u041a\u0410\u0420\u0422\u0423", L"MAKE THE MAP") : UA_T(L"\u041f\u0415\u0420\u0415\u0419\u0422\u0418 \u041d\u0410 \u00ab\u0420\u0423\u0411\u0406\u0416\u00bb", L"GO TO RUBIZH");
			default: return L"";
		}
	}

	Bool isChosen( const Key& key )
	{
		switch (key.kind)
		{
			case K_SPEED: return key.value == s_speed;
			case K_LEAD: return key.value == UASandbox_lead();
			case K_SKY: return key.value == s_sky;
			case K_HOUR: return key.value == s_hour;
			case K_SIDE: return key.value == s_side;
			case K_ARMY: return key.value == s_army;
			case K_KIND: return key.value == s_kind;
			case K_THING: return s_tool == TOOL_PUT && row()[key.value].thing == s_thing;
			case K_COUNT: return key.value == s_count;
			case K_RUB: return s_tool == TOOL_RUB;
			case K_TAB: return key.value == (s_mapPage ? 1 : 0);
			case K_GROUND: return key.value == (s_newMap ? 1 : 0);
			case K_SIZE: case K_RIVER: case K_FOREST: case K_TOWN: case K_HILLS: return *choiceOf(key.kind) == key.value;
			default: return FALSE;
		}
	}

	UnicodeString helpOf( const Key& key )
	{
		UnicodeString t;
		switch (key.kind)
		{
			case K_START:
				t.set(placing() ? UA_T(L"\u041e\u0431\u0438\u0434\u0432\u0430 \u0431\u043e\u043a\u0438 \u043f\u043e\u0447\u0438\u043d\u0430\u044e\u0442\u044c \u0431\u0456\u0439 \u00b7 \u043f\u0440\u043e\u0431\u0456\u043b", L"Both sides begin to fight \u00b7 space")
					: UA_T(L"\u041f\u0430\u0443\u0437\u0430 \u00b7 \u043f\u0440\u043e\u0431\u0456\u043b", L"Pause \u00b7 space"));
				break;
			case K_AGAIN: t.set(UA_T(L"\u0412\u0456\u0439\u0441\u044c\u043a\u0430 \u0441\u0442\u0430\u044e\u0442\u044c \u0442\u0430\u043a, \u044f\u043a \u0431\u0443\u043b\u0438 \u043f\u0435\u0440\u0435\u0434 \u0441\u0442\u0430\u0440\u0442\u043e\u043c", L"The troops stand as they did before the start")); break;
			case K_LEAD: t.set(key.value == 0 ? UA_T(L"\u041e\u0431\u0438\u0434\u0432\u0430 \u0431\u043e\u043a\u0438 \u0432\u043e\u044e\u044e\u0442\u044c \u0441\u0430\u043c\u0456", L"Both sides fight by themselves") : UA_T(L"\u0422\u0438 \u043a\u043e\u043c\u0430\u043d\u0434\u0443\u0454\u0448, \u0434\u0440\u0443\u0433\u0438\u0439 \u0431\u0456\u043a \u0432\u043e\u044e\u0454 \u0441\u0430\u043c", L"You command, the other side fights by itself")); break;
			case K_HIDE: t.set(UA_T(L"\u0421\u0445\u043e\u0432\u0430\u0442\u0438 \u0432\u0441\u0435 \u0434\u043b\u044f \u0437\u0439\u043e\u043c\u043a\u0438 \u00b7 H \u043f\u043e\u0432\u0435\u0440\u0442\u0430\u0454", L"Hide everything for filming \u00b7 H brings it back")); break;
			case K_LEAVE: t.set(UA_T(L"\u0412\u0438\u0439\u0442\u0438 \u0437 \u043f\u0456\u0441\u043e\u0447\u043d\u0438\u0446\u0456", L"Leave the sandbox")); break;
			case K_ARMY: t = UAArmory_name(key.value); break;
			case K_THING: t = row()[key.value].name; break;
			default: break;
		}
		return t;
	}

	void drawKey( const Key& key, Bool on, const char *name )
	{
		const IRegion2D r = area(key.on, key.x, key.y, key.w, key.h);
		const Real cx = key.x + key.w * 0.5f, cy = key.y + key.h * 0.5f;
		const Bool chosen = isChosen(key);
		if (key.kind == K_START)
		{
			UAHud_plate(on ? "UA_HGoldHi" : "UA_HGold", r);
			sign(placing() || s_paused ? "UA_HRPlayInk" : "UA_HRPauseInk", key.on, key.x + 32.0f, cy, 38.0f);
			word(name, nameOf(key), uakit::TITLE, 24.0f, key.on, key.x + 48.0f, key.y, key.w - 54.0f, key.h, 0, INK, FALSE);
			return;
		}
		if (key.kind == K_MAKE)
		{
			UAHud_plate(on ? "UA_HGoldHi" : "UA_HGold", r);
			word(name, nameOf(key), uakit::TITLE, 22.0f, key.on, key.x, key.y, key.w, key.h, 0, INK, FALSE);
			return;
		}
		if (key.kind == K_AGAIN || key.kind == K_CLEAR || key.kind == K_LUCK)
		{
			UAHud_plate(on ? "UA_HKeyHi" : "UA_HKey", r);
			word(name, nameOf(key), key.kind == K_AGAIN ? uakit::TITLE : uakit::STRONG, key.kind == K_AGAIN ? 20.0f : key.kind == K_LUCK ? 16.0f : 18.0f, key.on, key.x, key.y, key.w, key.h, 0, on ? AMBER : LIGHT);
			return;
		}
		if (key.kind == K_HIDE)
		{
			UAHud_plate(on ? "UA_HKeyHi" : "UA_HKey", r);
			sign("UA_HREye", key.on, cx, cy, 36.0f);
			word(name, L"H", uakit::STRONG, 14.0f, key.on, key.x, key.y + 3.0f, key.w - 7.0f, 18.0f, 1, MUTED);
			return;
		}
		if (key.kind == K_LEAVE)
		{
			UAHud_plate(on ? "UA_HKeyHi" : "UA_HKey", r);
			sign(on ? "UA_HRLeaveHi" : "UA_HRLeave", key.on, cx, cy, 38.0f);
			return;
		}
		UAHud_plate(chosen ? "UA_HTileOn" : "UA_HTile", r);
		if (key.kind == K_THING)
		{
			const Image *icon = row()[key.value].icon;
			const IRegion2D in = area(key.on, key.x + 5.0f, key.y + 5.0f, key.w - 10.0f, key.h - 10.0f);
			picture(UAHud_square(icon, in.hi.x - in.lo.x, in.hi.y - in.lo.y), in, chosen || on ? 0xffffffff : GameMakeColor(214, 214, 214, 255));
		}
		if (on && !chosen)
			fill(key.on, key.x + 4.0f, key.y + 4.0f, key.w - 8.0f, key.h - 8.0f, GameMakeColor(255, 214, 120, 34));
		if (key.kind == K_ARMY)
			uakit::flagIn(UAArmory_faction(key.value), area(key.on, cx - 19.0f, cy - 13.0f, 38.0f, 26.0f), chosen || on ? 0xffffffff : GameMakeColor(200, 200, 200, 255));
		else if (key.kind != K_THING)
		{
			const Bool side = key.kind == K_SIDE || (key.kind == K_LEAD && key.value != 0);
			const Bool loud = key.on == BAR || key.kind == K_SIDE || key.kind == K_COUNT || key.kind == K_TAB || key.kind == K_NUMBER;
			word(name, nameOf(key), loud ? uakit::TITLE : uakit::STRONG, key.kind == K_SIDE || key.kind == K_COUNT || key.kind == K_SPEED ? 23.0f : key.on == BAR ? 18.0f : 16.0f, key.on, key.x, key.y, key.w, key.h, 0,
				side ? paintOf(key.value) : chosen ? AMBER : LIGHT);
			if (key.kind == K_SIDE && chosen)
				fill(key.on, key.x + 8.0f, key.y + key.h - 7.0f, key.w - 16.0f, 3.0f, key.value == 1 ? GameMakeColor(78, 138, 240, 255) : GameMakeColor(222, 74, 56, 255));
		}
	}

	/// the plan of the chosen ground and what the rows are for
	void drawMapPage()
	{
		const Real in = 14.0f, all = PANEL_W - 2 * in;
		const IRegion2D r = area(PANEL, (PANEL_W - PLAN_SIDE) * 0.5f, PLAN_Y, PLAN_SIDE, PLAN_SIDE);
		UASandbox_drawGround(r);
		if (s_newMap)
		{
			static const char *const NAMES[6] = { "sandbox map number", "sandbox map size", "sandbox map river", "sandbox map forest", "sandbox map town", "sandbox map hills" };
			const wchar_t *const WORDS[6] = { UA_T(L"\u041d\u043e\u043c\u0435\u0440", L"Number"), UA_T(L"\u0420\u043e\u0437\u043c\u0456\u0440", L"Size"), UA_T(L"\u0420\u0456\u0447\u043a\u0430", L"River"), UA_T(L"\u041b\u0456\u0441", L"Forest"), UA_T(L"\u041c\u0456\u0441\u0442\u043e", L"Town"), UA_T(L"\u041f\u0430\u0433\u043e\u0440\u0431\u0438", L"Hills") };
			for (Int i = 0; i < 6; ++i)
				word(NAMES[i], WORDS[i], uakit::STRONG, 17.0f, PANEL, in + 2.0f, i == 0 ? NUMBER_Y : CHOICES_Y + (i - 1) * CHOICE_H, 108.0f, 41.0f, -1, LIGHT);
			UnicodeString number;
			number.format(s_typing ? L"%d_" : L"%d", s_choice.number);
			word("sandbox map which", number.str(), uakit::TITLE, 26.0f, PANEL, in + 158.0f, NUMBER_Y, 92.0f, 42.0f, 0, AMBER);
		}
		word("sandbox map note 1", s_newMap ? UA_T(L"\u041d\u043e\u043c\u0435\u0440 \u043c\u043e\u0436\u043d\u0430 \u043d\u0430\u0431\u0440\u0430\u0442\u0438 \u043d\u0430 \u043a\u043b\u0430\u0432\u0456\u0430\u0442\u0443\u0440\u0456", L"You can type the number on the keyboard") : UA_T(L"\u0412\u0435\u043b\u0438\u043a\u0430 \u043a\u0430\u0440\u0442\u0430, \u043d\u0430\u043c\u0430\u043b\u044c\u043e\u0432\u0430\u043d\u0430 \u0432\u0440\u0443\u0447\u043d\u0443", L"The large map made by hand"), uakit::BODY, 16.0f, PANEL, in, NOTE_Y, all, 26.0f, 0, MUTED);
		word("sandbox map note 2", s_newMap ? UA_T(L"\u0422\u043e\u0439 \u0441\u0430\u043c\u0438\u0439 \u0432\u0438\u0431\u0456\u0440 \u0434\u0430\u0454 \u0442\u0443 \u0441\u0430\u043c\u0443 \u043a\u0430\u0440\u0442\u0443", L"Same number and choices, same map") : L" ", uakit::BODY, 16.0f, PANEL, in, NOTE_Y + 27.0f, all, 26.0f, 0, MUTED);
		word("sandbox map note 3", UA_T(L"\u0420\u043e\u0437\u0441\u0442\u0430\u0432\u043b\u0435\u043d\u0456 \u0432\u0456\u0439\u0441\u044c\u043a\u0430 \u0437\u043d\u0438\u043a\u043d\u0443\u0442\u044c", L"The troops you have placed will be gone"), uakit::BODY, 16.0f, PANEL, in, NOTE_Y + 54.0f, all, 26.0f, 0, MUTED);
	}

	void drawTop()
	{
		UAHud_plate("UA_HPanel", area(TOP, 0, 0, TOP_W, TOP_H));
		const Bool fights = !placing();
		const Bool west = s_alive[1] > 0, east = s_alive[2] > 0, over = fights && west != east && UASandbox_stood(1) > 0 && UASandbox_stood(2) > 0;
		const wchar_t *said = !fights ? UA_T(L"\u0420\u041e\u0417\u0421\u0422\u0410\u041d\u041e\u0412\u041a\u0410", L"PLACING") : over ? (west ? UA_T(L"\u0417\u0410\u0425\u0406\u0414 \u041f\u0415\u0420\u0415\u041c\u0406\u0413", L"WEST HAS WON") : UA_T(L"\u0421\u0425\u0406\u0414 \u041f\u0415\u0420\u0415\u041c\u0406\u0413", L"EAST HAS WON"))
			: s_paused ? UA_T(L"\u041f\u0410\u0423\u0417\u0410", L"PAUSE") : UA_T(L"\u0411\u0406\u0419", L"BATTLE");
		word("sandbox state", said, uakit::TITLE, 21.0f, TOP, 180.0f, 0.0f, TOP_W - 360.0f, TOP_H, 0, over ? AMBER : LIGHT);
		for (Int side = 1; side <= 2; ++side)
		{
			UnicodeString t;
			if (fights)
				t.format(L"%ls  %d / %d", side == 1 ? UA_T(L"\u0417\u0410\u0425\u0406\u0414", L"WEST") : UA_T(L"\u0421\u0425\u0406\u0414", L"EAST"), s_alive[side], max(s_alive[side], UASandbox_stood(side)));		// a machine may have let its drone out
			else
				t.format(L"%ls  %d", side == 1 ? UA_T(L"\u0417\u0410\u0425\u0406\u0414", L"WEST") : UA_T(L"\u0421\u0425\u0406\u0414", L"EAST"), s_alive[side]);
			word(side == 1 ? "sandbox west" : "sandbox east", t.str(), uakit::TITLE, 22.0f, TOP, side == 1 ? 20.0f : TOP_W - 200.0f, 0.0f, 180.0f, TOP_H, side == 1 ? -1 : 1, paintOf(side));
		}
	}
}

//-------------------------------------------------------------------------------------------------
void UASandbox_open()
{
	s_choice.number = max(1u, s_choice.number);
	UASandbox_setMap(s_newMap, s_choice);
	s_bring = s_setup.force > 0;
	s_mapPage = FALSE;
	UASandbox_want();
	g_uaQuickStart = TRUE;
	TheShell->push("Menus/SkirmishGameOptionsMenu.wnd");
}

UASandboxSetup& UASandbox_setup() { return s_setup; }

void UASandbox_drawGround( const IRegion2D& r )
{
	const Int wide = r.hi.x - r.lo.x, high = r.hi.y - r.lo.y;
	TheDisplay->drawFillRect(r.lo.x - 2, r.lo.y - 2, wide + 4, high + 4, GameMakeColor(12, 14, 10, 255));
	if (!s_newMap)
	{
		picture(TheMappedImageCollection->findImageByName("UA_TabletMap"), r);
		return;
	}
	drawnPlan();
	TheDisplay->beginBatch();
	for (const Strip& s : s_plan)
	{
		const Int x0 = r.lo.x + wide * s.x / PLAN, x1 = r.lo.x + wide * (s.x + s.wide) / PLAN, y0 = r.hi.y - high * (s.y + 1) / PLAN, y1 = r.hi.y - high * s.y / PLAN;
		TheDisplay->drawFillRect(x0, y0, x1 - x0, y1 - y0, s.c);
	}
	TheDisplay->endBatch();
}

Bool UASandbox_typeNumber( UnsignedByte key, Bool down, Bool& typing )
{
	static const UnsignedByte DIGITS[10] = { KEY_0, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9 };
	if (!s_newMap)
		return FALSE;
	for (Int i = 0; i < 10; ++i)
		if (key == DIGITS[i])
		{
			if (down)
				s_choice.number = ((typing ? s_choice.number % 1000 : 0) * 10) + i;
			typing = TRUE;
			return TRUE;
		}
	if (key != KEY_BACKSPACE)
		return FALSE;
	if (down)
		s_choice.number /= 10;
	typing = TRUE;
	return TRUE;
}

Bool UASandbox_shown() { return UASandbox_on() && TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame(); }

void UASandbox_forgetView()
{
	drop();
	s_speed = SPEED_NORMAL;
	s_sky = SKY_CLEAR;
	s_hour = HOUR_DAY;
	s_side = 1;
	s_paused = s_hidden = s_seen = FALSE;
	s_owed = 0.0;
	s_countedAt = 0;
	UASelfTest_hudHidden = FALSE;
	if (TheGameLogic)
		TheGameLogic->setDrawIconUI(TRUE);
	UAWeather_force(FALSE, -1.0f);
	UAWeather_force(TRUE, -1.0f);
	UAWeather_forceHour(-1.0f);
	UAWeather_forceMood("fog", -1.0f);
	UAWeather_forceMood("cloudy", -1.0f);
}

Int UASandbox_framesDue( Real seconds )
{
	if (!s_seen)
	{
		s_seen = TRUE;
		s_sky = s_setup.sky;
		s_hour = s_setup.hour;
		s_army = s_setup.army[s_side];
		setSky();
	}
	if (s_bring && UASandbox_ready())
	{
		s_bring = FALSE;
		bringTroops();
		s_countedAt = 0;
	}
	UASelfTest_hudHidden = s_hidden && !covered();
	TheGameLogic->setDrawIconUI(!s_hidden);		// health bars and signs above the troops too: nothing but the battle in a film
	TheFramePacer->setLogicTimeScaleFps(max(1, REAL_TO_INT(LOGICFRAMES_PER_SECOND * SPEEDS[s_speed])));
	TheFramePacer->enableLogicTimeScale(TRUE);
	// the menu of the pause lets the battle run when it closes
	if (s_paused && !TheGameLogic->isGamePaused())
		setPause(TRUE);
	if (TheGameLogic->isGamePaused())
		return 0;
	const Real rate = LOGICFRAMES_PER_SECOND * SPEEDS[s_speed];
	s_owed = min(s_owed + min(seconds, 0.25f) * rate, (double)max(2.0f, rate * 0.1f));		// what the computer can't do is not made up for later
	const Int due = (Int)s_owed;
	s_owed -= due;
	return due;
}

//-------------------------------------------------------------------------------------------------
void UASandbox_drawFront()
{
	if (!TheDisplay || !uakit::scale() || !ThePlayerList || !TheMappedImageCollection)
		return;
	static const ICoord2D NOWHERE = { -1, -1 };
	const ICoord2D mouse = TheMouse && TheMouse->getMouseStatus() && !covered() ? TheMouse->getMouseStatus()->pos : NOWHERE;
	countSides();
	if (!placing())
		drop();
	if (s_tool != TOOL_NONE && mouse.x >= 0 && (s_anchored || (!overPlate(mouse) && !overMap(mouse))))
		drawPlan(mouse);

	drawTop();
	UAHud_plateWide("UA_HPanel", area(BAR, 0, 0, WIDE, HIGH));
	if (placing())
		UAHud_plate("UA_HPanel", area(PANEL, 0, 0, PANEL_W, PANEL_H));

	Key over = { K_NONE };
	const Bool any = find(mouse, &over);
	std::vector<Key> keys;
	layout(keys);
	Int n = 0;
	for (const Key& key : keys)
	{
		AsciiString name;
		name.format("sandbox key %d", n++);
		drawKey(key, any && over.kind == key.kind && over.value == key.value, name.str());
		// what a row of keys is for stands over its first one
		if (key.on == BAR && key.value == 0 && (key.kind == K_SPEED || key.kind == K_LEAD || key.kind == K_SKY || key.kind == K_HOUR))
		{
			name.concat(" head");
			word(name.str(), key.kind == K_SPEED ? UA_T(L"\u0428\u0432\u0438\u0434\u043a\u0456\u0441\u0442\u044c", L"Speed") : key.kind == K_LEAD ? UA_T(L"\u041a\u043e\u043c\u0430\u043d\u0434\u0443\u044e", L"I command") : key.kind == K_SKY ? UA_T(L"\u041f\u043e\u0433\u043e\u0434\u0430", L"Weather") : UA_T(L"\u0427\u0430\u0441 \u0434\u043e\u0431\u0438", L"Time of day"),
				uakit::STRONG, 15.0f, BAR, key.x + 3.0f, 11.0f, 260.0f, 22.0f, -1, MUTED);
		}
	}
	if (placing() && s_mapPage)
		drawMapPage();
	else if (placing())
	{
		const Real in = 14.0f, all = PANEL_W - 2 * in;
		UnicodeString what;
		if (any && over.kind == K_THING)
			what = row()[over.value].name;
		else if (any && over.kind == K_ARMY)
			what = UAArmory_name(over.value);
		else if (s_tool == TOOL_PUT)
			for (const UAArmoryThing& t : row())
				if (t.thing == s_thing)
					what = t.name;
		if (what.isEmpty())
			what = UAArmory_name(s_army);
		word("sandbox name", what.str(), uakit::STRONG, 19.0f, PANEL, in, NAME_Y, all, 28.0f, 0, AMBER);
		word("sandbox many", UA_T(L"\u0421\u043a\u0456\u043b\u044c\u043a\u0438", L"How many"), uakit::STRONG, 16.0f, PANEL, in + 2.0f, COUNT_Y, 146.0f, 46.0f, -1, LIGHT);
		const wchar_t *first, *second, *third;
		if (s_tool == TOOL_PUT)
		{
			first = UA_T(L"\u041d\u0430\u0442\u0438\u0441\u043d\u0438 \u043d\u0430 \u043f\u043e\u043b\u0435, \u0449\u043e\u0431 \u043f\u043e\u0441\u0442\u0430\u0432\u0438\u0442\u0438", L"Click on the field to place them");
			second = UA_T(L"\u041f\u043e\u0442\u044f\u0433\u043d\u0438, \u0449\u043e\u0431 \u043f\u043e\u0432\u0435\u0440\u043d\u0443\u0442\u0438", L"Drag to turn them");
			third = UA_T(L"\u041f\u0440\u0430\u0432\u0430 \u043a\u043d\u043e\u043f\u043a\u0430 \u2014 \u0434\u043e\u0441\u0438\u0442\u044c", L"Right button when done");
		}
		else if (s_tool == TOOL_RUB)
		{
			first = UA_T(L"\u0412\u0435\u0434\u0438 \u0437 \u043d\u0430\u0442\u0438\u0441\u043d\u0443\u0442\u043e\u044e \u043a\u043d\u043e\u043f\u043a\u043e\u044e,", L"Hold the button and move");
			second = UA_T(L"\u0449\u043e\u0431 \u043f\u0440\u0438\u0431\u0440\u0430\u0442\u0438 \u0432\u0456\u0439\u0441\u044c\u043a\u0430", L"to take troops away");
			third = UA_T(L"\u041f\u0440\u0430\u0432\u0430 \u043a\u043d\u043e\u043f\u043a\u0430 \u2014 \u0434\u043e\u0441\u0438\u0442\u044c", L"Right button when done");
		}
		else
		{
			first = UA_T(L"\u041e\u0431\u0435\u0440\u0438 \u0431\u0456\u043a, \u0430\u0440\u043c\u0456\u044e \u0439 \u0432\u0456\u0439\u0441\u044c\u043a\u0430,", L"Choose a side, an army and troops,");
			second = UA_T(L"\u043f\u043e\u0441\u0442\u0430\u0432 \u0457\u0445 \u043d\u0430 \u043f\u043e\u043b\u0435 \u0439 \u043d\u0430\u0442\u0438\u0441\u043d\u0438 \u00ab\u0421\u0442\u0430\u0440\u0442\u00bb", L"place them and press Start");
			third = UA_T(L"\u0411\u0443\u0434\u044c-\u044f\u043a\u0430 \u0430\u0440\u043c\u0456\u044f \u043c\u043e\u0436\u0435 \u0431\u0443\u0442\u0438 \u0437 \u0431\u0443\u0434\u044c-\u044f\u043a\u043e\u0433\u043e \u0431\u043e\u043a\u0443", L"Any army can fight for any side");
		}
		word("sandbox help 1", first, uakit::BODY, 16.0f, PANEL, in, HELP_Y, all, 26.0f, 0, MUTED);
		word("sandbox help 2", second, uakit::BODY, 16.0f, PANEL, in, HELP_Y + 27.0f, all, 26.0f, 0, MUTED);
		word("sandbox help 3", third, uakit::BODY, 16.0f, PANEL, in, HELP_Y + 54.0f, all, 26.0f, 0, MUTED);
	}
	if (any)
	{
		const UnicodeString help = helpOf(over);
		if (!help.isEmpty())
			UAHud_hint(area(over.on, over.x, over.on == BAR ? 0.0f : over.y, over.w, over.on == BAR ? over.y + over.h : over.h), help);
	}
}

//-------------------------------------------------------------------------------------------------
Bool UASandbox_mouse( Int gwm, const ICoord2D& mouse )
{
	static Bool s_taken = FALSE, s_rightTaken = FALSE;
	static Key s_down = { K_NONE };
	if (!UASandbox_shown() || !UAHud_on() || s_hidden)
	{
		s_taken = s_rightTaken = FALSE;
		return FALSE;
	}
	if (gwm == GWM_RIGHT_DOWN && s_tool != TOOL_NONE && !covered())
	{
		drop();
		return s_rightTaken = TRUE;
	}
	if (gwm == GWM_RIGHT_UP || gwm == GWM_RIGHT_DRAG)
	{
		const Bool ours = s_rightTaken;
		if (gwm == GWM_RIGHT_UP)
			s_rightTaken = FALSE;
		return ours;
	}
	const Bool down = gwm == GWM_LEFT_DOWN || gwm == GWM_LEFT_DOUBLE_CLICK;
	if (!down && gwm != GWM_LEFT_UP && gwm != GWM_LEFT_DRAG)
		return FALSE;
	Coord3D at;
	if (down)
	{
		s_down.kind = K_NONE;
		s_anchored = FALSE;
		if (covered())
			return s_taken = FALSE;
		s_taken = find(mouse, &s_down) || overPlate(mouse);
		if (!s_taken && s_tool != TOOL_NONE && placing() && !overMap(mouse))
		{
			s_taken = TRUE;
			if (ground(mouse, &at))
			{
				s_anchored = TRUE;
				s_anchor = at;
				if (s_tool == TOOL_RUB)
					UASandbox_rub(at, RUB);
			}
		}
		return s_taken;
	}
	const Bool ours = s_taken;
	if (s_anchored && s_tool == TOOL_RUB && ground(mouse, &at))
		UASandbox_rub(at, RUB);
	if (gwm == GWM_LEFT_UP)
	{
		s_taken = FALSE;
		Key up = { K_NONE };
		if (s_anchored && s_tool == TOOL_PUT && placing())
			UASandbox_put(s_thing, s_side, COUNTS[s_count], s_anchor, ground(mouse, &at) ? turnTo(s_anchor, at) : turnTo(s_anchor, s_anchor));
		else if (ours && !covered() && s_down.kind != K_NONE && find(mouse, &up) && up.kind == s_down.kind && up.value == s_down.value)
			press(up);
		s_anchored = FALSE;
		s_countedAt = 0;
	}
	return ours;
}

Bool UASandbox_key( UnsignedByte key, UnsignedByte state, Bool held )
{
	if (!UASandbox_shown() || !UAHud_on() || covered())
		return FALSE;
	const Bool down = BitIsSet(state, KEY_STATE_DOWN) && !held;
	if (placing() && s_mapPage && !s_hidden && UASandbox_typeNumber(key, down, s_typing))
		return TRUE;
	switch (key)
	{
		case KEY_SPACE: if (down) press({ K_START, 0 }); return TRUE;
		case KEY_H: if (down) { drop(); s_hidden = !s_hidden; } return TRUE;
		case KEY_ESC:
			if (!s_hidden && s_tool == TOOL_NONE)
				return FALSE;
			if (down)
			{
				s_hidden = FALSE;
				drop();
			}
			return TRUE;
		default: return FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
void UASandbox_test( const char *text )
{
	std::istringstream line(text);
	std::string what;
	line >> what;
	if (what == "open")
	{
		UASandbox_open();
		return;
	}
	if (what == "set")					// on the page of the menu: "set west 3", "set ground 1" ...
	{
		std::string key;
		Int value = 0;
		line >> key >> value;
		UASandboxPage_test(key.c_str(), value);
		return;
	}
	if (!UASandbox_shown())
		return;
	Int n = 0;
	if (what == "place")
	{
		std::string name;
		Int side = 1, count = 1;
		Real x = 0.0f, y = 0.0f, turn = 0.0f;
		line >> name >> side >> count >> x >> y >> turn;
		const ThingTemplate *thing = TheThingFactory->findTemplate(AsciiString(name.c_str()), FALSE);
		Coord3D at;
		at.set(x, y, 0.0f);
		if (!thing)
			fprintf(stderr, "[SELFTEST] [SANDBOX] no %s in the rules\n", name.c_str());
		UASandbox_put(thing, side, count, at, turn * PI / 180.0f);
	}
	else if (what == "army") { line >> n; press({ K_ARMY, n }); }
	else if (what == "kind") { line >> n; press({ K_KIND, n }); }
	else if (what == "take") { line >> n; if (n < (Int)row().size()) press({ K_THING, n }); }
	else if (what == "count") { line >> n; press({ K_COUNT, n }); }
	else if (what == "side") { line >> n; press({ K_SIDE, n }); }
	else if (what == "speed") { line >> n; press({ K_SPEED, n }); }
	else if (what == "lead") { line >> n; press({ K_LEAD, n }); }
	else if (what == "weather") { line >> n; press({ K_SKY, n }); }
	else if (what == "time") { line >> n; press({ K_HOUR, n }); }
	else if (what == "map")				// "map": the page; "map number size river forest town hills": a new match on it; "map 0": on the Rubizh
	{
		s_mapPage = TRUE;
		if (line >> n)
		{
			s_newMap = n > 0;
			s_choice.number = max(1, n);
			line >> s_choice.size >> s_choice.river >> s_choice.forest >> s_choice.town >> s_choice.hills;
			std::string look;
			if (line >> look)
				return;							// only shown
			press({ K_MAKE, 0 });
			return;
		}
	}
	else if (what == "troops") press({ K_TAB, 0 });
	else if (what == "start" || what == "pause") { s_countedAt = 0; countSides(); press({ K_START, 0 }); }
	else if (what == "again") press({ K_AGAIN, 0 });
	else if (what == "clear") press({ K_CLEAR, 0 });
	else if (what == "hide") s_hidden = !s_hidden;
	else if (what == "leave") press({ K_LEAVE, 0 });
	fprintf(stderr, "[SELFTEST] [SANDBOX] %s: frame %u, fights %d, paused %d, West %d of %d, East %d of %d, lead %d\n", text, TheGameLogic->getFrame(), (Int)UASandbox_fighting(), (Int)s_paused,
		UASandbox_alive(1), UASandbox_stood(1), UASandbox_alive(2), UASandbox_stood(2), UASandbox_lead());
}
