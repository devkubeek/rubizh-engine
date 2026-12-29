// UA build: the panel of the search for a match, see UAFindPage.h

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/PlayerTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/Shell.h"
#include "GameClient/UAFindPage.h"
#include "GameClient/UAFront.h"
#include "GameClient/UALang.h"
#include "GameClient/UAMenu.h"
#include "GameClient/UAScenes.h"
#include "GameClient/UAStyle.h"
#include "GameClient/WindowLayout.h"
#include "GameLogic/UAArmies.h"
#include "GameClient/UAUpdate.h"
#include "GameNetwork/UAFind.h"

#include <vector>

namespace
{
	using namespace uakit;

	struct Box { Real x, y, w, h; };
	Bool over( const Box& b ) { return isOver(b.x, b.y, b.w, b.h); }

	// three scenes over the whole width right of the list, under them one row of choices and the golden button
	const Real SCENE_X = 280.0f, SCENE_STEP = 334.0f, SCENE_W = 330.0f, CHIP = 40.0f;
	const Real SIDE_W = 80.0f, DROP_W = 154.0f, BOTS_W = 128.0f, GAP = 10.0f, LINE = 36.0f;
	enum { WHITE = 0xffffff, DIM = 0xb9bfac, CREAM = 0xdcd9cc, CHIP_DARK = 0x141910, CHIP_ON = 0x2b3225, WEST = 0x4e8af0, EAST = 0xde4a38 };
	enum Drop { DROP_NONE = -1, DROP_WEST, DROP_EAST, DROP_BOTS };		///< a list that is open, upwards from its field
	Int s_drop = DROP_NONE;

	// the row of choices and the golden button keep to the lower edge of the display, whatever its shape
	Real edge() { return top() / scale(); }
	Real sceneLow() { return 570.0f + edge(); }
	Real nameY() { return 606.0f + edge(); }
	Real rowY() { return 640.0f + edge(); }
	Real noteY() { return 690.0f + edge(); }
	Real barLow() { return 50.0f - top() / scale(); }		///< a display higher than 16 : 9 has the bar further up
	Box sceneBox( Int mode )
	{
		const Real x = SCENE_X + (mode - 1) * SCENE_STEP, y = barLow();
		return { x, y, mode == UAFIND_MODES ? (TheDisplay->getWidth() - left()) / scale() - x : SCENE_W, sceneLow() - y };
	}
	Int sidesChosen() { return UAFind_side(0) && UAFind_side(1) ? 0 : UAFind_side(0) ? 1 : 2; }		///< 0 any, 1 West, 2 East
	Box sideBox( Int n ) { return { SCENE_X + n * SIDE_W, rowY(), SIDE_W, CHIP }; }
	Box dropBox( Int drop )
	{
		Real x = SCENE_X + 3.0f * SIDE_W + 14.0f;
		for (Int i = DROP_WEST; i < drop; ++i)
			if (UAFind_side(i))
				x += DROP_W + GAP;
		return { x, rowY(), drop == DROP_BOTS ? BOTS_W : DROP_W, CHIP };
	}
	Box lineBox( Int drop, Int n, Int count )
	{
		const Box b = dropBox(drop);
		return { b.x, b.y - 6.0f - (count - n) * LINE, max(b.w, drop == DROP_BOTS ? 176.0f : b.w), LINE };
	}
	Box goBox() { return { UAPAGE_MAIN_X, UAPAGE_MAIN_Y + edge(), UAPAGE_MAIN_W, UAPAGE_MAIN_H }; }

	/// the armies of a side, an empty name at the end: any of them
	const std::vector<AsciiString>& armies( Int side )
	{
		static std::vector<AsciiString> s_names[2];
		std::vector<AsciiString>& names = s_names[side];
		if (names.empty() && ThePlayerTemplateStore)
		{
			static const char *const ORDER[2][4] = { { "GLAToxinGeneral", "America", "AmericaAirForceGeneral", "AmericaSuperWeaponGeneral" }, { "China", "ChinaTankGeneral", "GLADemolitionGeneral", "ChinaNukeGeneral" } };
			for (const char *wanted : ORDER[side])
				for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
				{
					const PlayerTemplate *army = ThePlayerTemplateStore->getNthPlayerTemplate(i);
					if (army && army->getStartingBuilding().isNotEmpty() && army->getSide().compareNoCase(wanted) == 0)
					{
						names.push_back(army->getName());
						break;
					}
				}
			names.push_back(AsciiString::TheEmptyString);
		}
		return names;
	}

	UnicodeString armyName( const AsciiString& name )
	{
		const Int n = name.isEmpty() ? -1 : ThePlayerTemplateStore->getTemplateNumByName(name);
		const PlayerTemplate *army = n >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate(n) : nullptr;
		if (!army)
			return UnicodeString(UA_T(L"\u0412\u0438\u043f\u0430\u0434\u043a\u043e\u0432\u0430", L"Any"));
		const UAArmy *ours = UAArmies_find(army);
		if (ours && ours->label)
			return UnicodeString(ours->label());
		AsciiString label;
		label.format("SIDE:%s", army->getSide().str());
		return TheGameText->fetch(label);
	}

	Int part( Int alpha, Bool shut ) { return shut ? alpha * 42 / 100 : alpha; }

	void check( Real x, Real y, Real size, Bool taken, Bool shut )
	{
		if (!taken)
		{
			fill(x, y, size, size, rgb(0xa9b09b, part(255, shut)));
			fill(x + 1.0f, y + 1.0f, size - 2.0f, size - 2.0f, rgb(0x0a0c08, part(255, shut)));
			return;
		}
		fill(x, y, size, size, rgb(AMBER, part(255, shut)));
		const Color ink = rgb(INK, part(255, shut));
		const Real t = max(1.5f, size * 0.13f * scale()), u = size / 16.0f;
		const Int x0 = left() + px(x), y0 = top() + px(y);
		TheDisplay->drawLine(x0 + px(3.5f * u), y0 + px(8.0f * u), x0 + px(7.0f * u), y0 + px(11.5f * u), t, ink);
		TheDisplay->drawLine(x0 + px(7.0f * u), y0 + px(11.5f * u), x0 + px(12.5f * u), y0 + px(4.5f * u), t, ink);
	}

	void key( const char *name, const wchar_t *label, const Box& b, Bool main, Bool enabled = TRUE )
	{
		const Real on = glow(name, enabled && over(b));
		AsciiString word;
		word.format("%s_t", name);
		const Real drop = plate(b.x, b.y, b.w, b.h, on, !enabled ? SHUT : main ? GOLD : DARK);
		if (main)
			mainText(word.str(), UnicodeString(label), b.x, b.y + drop, b.w, b.h, !enabled ? rgb(0x6a7259) : rgb(INK));
		else
			text(word.str(), UnicodeString(label), TITLE, 17.0f, b.x, b.y + drop, b.w, b.h, 0, !enabled ? rgb(0x6a7259) : rgb(TEXT));
	}

	const wchar_t *noteText()
	{
		switch (UAFind_note())
		{
			case UAFINDNOTE_LATE: return UA_T(L"\u041d\u0435 \u0432\u0441\u0442\u0438\u0433 \u043f\u0456\u0434\u0442\u0432\u0435\u0440\u0434\u0438\u0442\u0438. \u041f\u043e\u0448\u0443\u043a \u0437\u0443\u043f\u0438\u043d\u0435\u043d\u043e", L"No answer in time. The search has stopped");
			case UAFINDNOTE_REFUSED: return UA_T(L"\u041f\u043e\u0448\u0443\u043a \u0437\u0443\u043f\u0438\u043d\u0435\u043d\u043e", L"The search has stopped");
			case UAFINDNOTE_LEFT: return UA_T(L"\u0413\u0440\u0443\u043f\u0430 \u0437\u043c\u0456\u043d\u0438\u043b\u0430\u0441\u044f. \u0428\u0443\u043a\u0430\u0439 \u0449\u0435 \u0440\u0430\u0437", L"The group has changed. Search again");
			case UAFINDNOTE_SIDES: return UA_T(L"\u0423 \u0433\u0440\u0443\u043f\u0438 \u043d\u0435\u043c\u0430\u0454 \u0441\u043f\u0456\u043b\u044c\u043d\u043e\u0457 \u0441\u0442\u043e\u0440\u043e\u043d\u0438", L"Your group has no side in common");
			case UAFINDNOTE_CODE: return UA_T(L"\u0413\u0440\u0443\u043f\u0438 \u0437 \u0442\u0430\u043a\u0438\u043c \u043a\u043e\u0434\u043e\u043c \u043d\u0435\u043c\u0430\u0454", L"There is no group with this code");
			case UAFINDNOTE_FULL: return UA_T(L"\u0423 \u0446\u0456\u0439 \u0433\u0440\u0443\u043f\u0456 \u0432\u0436\u0435 \u0442\u0440\u043e\u0454", L"This group is full");
			case UAFINDNOTE_BUSY: return UA_T(L"\u0426\u044f \u0433\u0440\u0443\u043f\u0430 \u0432\u0436\u0435 \u0439\u0434\u0435 \u0432 \u0431\u0456\u0439", L"This group is on its way into a match");
			case UAFINDNOTE_FAILED: return UA_T(L"\u041d\u0435 \u0432\u0441\u0456 \u0437\u0430\u0439\u0448\u043b\u0438 \u0432 \u0431\u0456\u0439. \u0428\u0443\u043a\u0430\u0439 \u0449\u0435 \u0440\u0430\u0437", L"Not everybody got in. Search again");
			default: return nullptr;
		}
	}

	/// He waits long: what he can do about it. Never how many people search: a small number would keep the next one from starting
	const Int LONG_WAIT = 90000;
	const wchar_t *advice()
	{
		if (UAFind_state() != UAFIND_SEARCHING || UAFind_waited() < LONG_WAIT)
			return nullptr;
		for (Int m = 1; m <= UAFIND_MODES; ++m)
			if (UAFind_modeFits(m) && !UAFind_mode(m))
				return UA_T(L"\u0423 \u043a\u0456\u043b\u044c\u043a\u043e\u0445 \u0440\u0435\u0436\u0438\u043c\u0430\u0445 \u0431\u0456\u0439 \u0437\u043d\u0430\u0439\u0434\u0435\u0442\u044c\u0441\u044f \u0448\u0432\u0438\u0434\u0448\u0435", L"With more modes a match is found sooner");
		return UA_T(L"\u041d\u0435 \u0445\u043e\u0447\u0435\u0448 \u0447\u0435\u043a\u0430\u0442\u0438? \u0417\u0456\u0433\u0440\u0430\u0439 \u043f\u0440\u043e\u0442\u0438 \u0431\u043e\u0442\u0456\u0432", L"Tired of waiting? Play against bots");
	}

	/// a part of the picture that fills the box; at: which part, 0 to 1
	void scene( const char *name, const Box& b, Real atX, Real atY, Real zoom, Int light )
	{
		const Image *image = TheMappedImageCollection->findImageByName(name);
		if (!image)
		{
			fill(b.x, b.y, b.w, b.h, rgb(CHIP_DARK));
			return;
		}
		const Int x0 = left() + px(b.x), y0 = top() + px(b.y), w = px(b.w), h = px(b.h);
		const Real k = max((Real)w / image->getImageWidth(), (Real)h / image->getImageHeight()) * zoom;
		const Int pw = (Int)(image->getImageWidth() * k + 0.5f), ph = (Int)(image->getImageHeight() * k + 0.5f), x = x0 + (Int)((w - pw) * atX), y = y0 + (Int)((h - ph) * atY);
		IRegion2D clip;
		clip.lo.x = x0; clip.lo.y = y0; clip.hi.x = x0 + w; clip.hi.y = y0 + h;
		TheDisplay->setClipRegion(&clip);
		TheDisplay->drawImage(image, x, y, x + pw, y + ph, GameMakeColor(light, light, light, 255));
		TheDisplay->enableClipping(FALSE);
		// the ground of the words, in fine steps: wide ones are seen as stripes
		const Int high = y0 + h * 55 / 100, low = y0 + h, steps = max(1, (low - high) / 2);
		for (Int i = 0; i < steps; ++i)
		{
			const Int from = high + (low - high) * i / steps, to = high + (low - high) * (i + 1) / steps;
			TheDisplay->drawFillRect(x0, from, w, to - from, GameMakeColor(10, 13, 8, 222 * (i + 1) / steps));
		}
	}

	void drawScenes( Bool shut )
	{
		static const struct { const char *picture; Real x, y, zoom; const wchar_t *ukrainian, *english; } LOOK[UAFIND_MODES] = {
			{ "UA_FTileSaved", 0.64f, 0.40f, 1.04f, L"\u0421\u0430\u043c \u043d\u0430 \u0441\u0430\u043c", L"You against one" },
			{ "UA_FTileFirst", 0.66f, 0.60f, 1.12f, L"\u0423\u0434\u0432\u043e\u0445 \u043f\u0440\u043e\u0442\u0438 \u0434\u0432\u043e\u0445", L"Two against two" },
			{ "UA_FTileOnline", 0.80f, 0.0f, 1.12f, L"\u0422\u0440\u043e\u0454 \u043f\u0440\u043e\u0442\u0438 \u0442\u0440\u044c\u043e\u0445", L"Three against three" } };
		AsciiString k;
		for (Int m = 1; m <= UAFIND_MODES; ++m)
		{
			const Box b = sceneBox(m);
			const Bool fits = UAFind_modeFits(m), taken = fits && UAFind_mode(m), open = s_drop == DROP_NONE && !shut && fits;
			k.format("find_m%d", m);
			const Real on = glow(k.str(), open && over(b));
			scene(LOOK[m - 1].picture, b, LOOK[m - 1].x, LOOK[m - 1].y, LOOK[m - 1].zoom + (UAScene_calm() ? 0.0f : 0.02f * on), taken ? 235 + (Int)(20 * on) : 84 + (Int)(56 * on));
			k.format("find_mt%d", m);
			UnicodeString s;
			s.format(UA_T(L"%d \u043d\u0430 %d", L"%d on %d"), m, m);
			text(k.str(), s, TITLE, 48.0f, b.x + 22.0f, sceneLow() - 106.0f, 280.0f, 60.0f, -1, rgb(taken ? WHITE : 0xc3c6b6), TRUE);
			k.format("find_ml%d", m);
			text(k.str(), UnicodeString(!fits ? UA_T(L"\u0412\u0430\u0448\u0430 \u0433\u0440\u0443\u043f\u0430 \u0437\u0430\u0432\u0435\u043b\u0438\u043a\u0430", L"Your group is too large") : UA_T(LOOK[m - 1].ukrainian, LOOK[m - 1].english)), BODY, 14.0f, b.x + 22.0f, sceneLow() - 46.0f, 280.0f, 22.0f, -1, rgb(CREAM), TRUE);
			if (fits)
				check(b.x + (m < UAFIND_MODES ? b.w : 1240.0f - b.x) - 44.0f, 72.0f, 22.0f, taken, shut);
			if (taken)
				fill(b.x, sceneLow() - 3.0f, b.w, 3.0f, rgb(AMBER));
		}
	}

	void name( const char *id, const wchar_t *label, Real x, Bool shut ) { text(id, UnicodeString(label), BODY, 13.0f, x, nameY(), 160.0f, 20.0f, -1, rgb(MUTED, part(255, shut))); }

	/// the sign of an army, a question mark for any
	void sign( const char *id, const AsciiString& army, Real x, Real y, Real h, Int alpha )
	{
		if (army.isEmpty() || !flag(army, x, y + (h - FLAG_H) * 0.5f, FALSE, GameMakeColor(255, 255, 255, alpha)))
			text(id, UnicodeString(L"?"), STRONG, 16.0f, x, y, (Real)FLAG_W, h, 0, rgb(CREAM, alpha));
	}

	const wchar_t *botsText( Bool on ) { return on ? UA_T(L"\u0417\u0430 \u043f\u043e\u0442\u0440\u0435\u0431\u0438", L"If needed") : UA_T(L"\u0411\u0435\u0437 \u0431\u043e\u0442\u0456\u0432", L"No bots"); }

	void drawDrop( Int drop, Bool shut )
	{
		const Box b = dropBox(drop);
		const Int side = drop, alpha = part(255, shut);
		AsciiString k;
		k.format("find_d%d", drop);
		const Real on = glow(k.str(), !shut && (s_drop == drop || (s_drop == DROP_NONE && over(b))));
		fill(b.x, b.y, b.w, b.h, rgb(CHIP_DARK, alpha));
		fill(b.x, b.y, b.w, b.h, rgb(CREAM, (Int)(24 * on)));
		k.format("find_dt%d", drop);
		if (drop == DROP_BOTS)
			text(k.str(), UnicodeString(botsText(UAFind_bots())), BODY, 14.0f, b.x + 12.0f, b.y, b.w - 34.0f, b.h, -1, rgb(TEXT, alpha));
		else
		{
			text(k.str(), armyName(UAFind_army(side)), BODY, 14.0f, b.x + 18.0f + FLAG_W, b.y, b.w - 38.0f - FLAG_W, b.h, -1, rgb(TEXT, alpha));
			k.format("find_ds%d", drop);
			sign(k.str(), UAFind_army(side), b.x + 10.0f, b.y, b.h, alpha);
		}
		const Int x = left() + px(b.x + b.w - 14.0f), y = top() + px(b.y + b.h * 0.5f + 2.0f), r = px(4.0f);
		const Real t = max(1.5f, 1.8f * scale());
		TheDisplay->drawLine(x - r, y - r, x, y, t, rgb(MUTED, alpha));
		TheDisplay->drawLine(x, y, x + r, y - r, t, rgb(MUTED, alpha));
	}

	Int lines( Int drop ) { return drop == DROP_BOTS ? 2 : (Int)armies(drop).size(); }

	void drawOpenDrop()
	{
		if (s_drop == DROP_NONE)
			return;
		const Int count = lines(s_drop);
		const Box first = lineBox(s_drop, 0, count);
		panel(first.x, first.y - 6.0f, first.w, count * LINE + 12.0f, rgb(0x0b0f0a, 250));
		AsciiString k;
		for (Int n = 0; n < count; ++n)
		{
			const Box b = lineBox(s_drop, n, count);
			const Bool taken = s_drop == DROP_BOTS ? UAFind_bots() == (n == 0) : UAFind_army(s_drop).compareNoCase(armies(s_drop)[n]) == 0;
			k.format("find_l%d%d", s_drop, n);
			const Real on = glow(k.str(), over(b));
			rowLight(b.x + 3.0f, b.y, b.w - 6.0f, b.h, on, taken);
			const Color color = rgb(taken ? BRIGHT : on > 0.5f ? WHITE : TEXT);
			k.format("find_lt%d%d", s_drop, n);
			if (s_drop == DROP_BOTS)
				text(k.str(), UnicodeString(botsText(n == 0)), BODY, 14.0f, b.x + 14.0f, b.y, b.w - 20.0f, b.h, -1, color);
			else
			{
				text(k.str(), armyName(armies(s_drop)[n]), BODY, 14.0f, b.x + 20.0f + FLAG_W, b.y, b.w - 24.0f - FLAG_W, b.h, -1, color);
				k.format("find_ls%d%d", s_drop, n);
				sign(k.str(), armies(s_drop)[n], b.x + 12.0f, b.y, b.h, 255);
			}
		}
	}

	void drawSides( Bool shut )
	{
		const Int chosen = sidesChosen();
		name("find_side", UA_T(L"\u041c\u043e\u044f \u0441\u0442\u043e\u0440\u043e\u043d\u0430", L"My side"), SCENE_X, shut);
		AsciiString k;
		for (Int n = 0; n < 3; ++n)
		{
			const Box b = sideBox(n);
			k.format("find_s%d", n);
			const Real on = glow(k.str(), !shut && s_drop == DROP_NONE && over(b));
			fill(b.x, b.y, b.w, b.h, rgb(n == chosen ? CHIP_ON : CHIP_DARK, part(255, shut)));
			fill(b.x, b.y, b.w, b.h, rgb(CREAM, (Int)(24 * on)));
			if (n == chosen)
				fill(b.x, b.y + b.h - 3.0f, b.w, 3.0f, rgb(AMBER, part(255, shut)));
			if (n)
				fill(b.x + 20.0f, b.y + 16.0f, 8.0f, 8.0f, rgb(n == 1 ? WEST : EAST, part(255, shut)));
			k.format("find_st%d", n);
			text(k.str(), UnicodeString(n == 0 ? UA_T(L"\u0411\u0443\u0434\u044c-\u044f\u043a\u0430", L"Any") : n == 1 ? UA_T(L"\u0417\u0430\u0445\u0456\u0434", L"West") : UA_T(L"\u0421\u0445\u0456\u0434", L"East")), STRONG, 14.0f, n ? b.x + 36.0f : b.x, b.y, n ? b.w - 36.0f : b.w, b.h, n ? -1 : 0,
				rgb(n == chosen || on > 0.5f ? WHITE : DIM, part(255, shut)));
		}
	}

	/// what belongs to the search but not to its button: a line under the choices
	void drawNote()
	{
		const UAFindState state = UAFind_state();
		const wchar_t *note = nullptr;
		Int light = TEXT;
		if (UAUpdate_available() && state != UAFIND_ENTERING)
		{
			text("find_note", UAUpdate_why(), BODY, 13.0f, SCENE_X, noteY(), 700.0f, 20.0f, -1, rgb(TEXT));
			return;
		}
		if (state == UAFIND_SEARCHING || state == UAFIND_FOUND)
		{
			note = advice();
			if (!note)
				note = UA_T(L"\u041c\u043e\u0436\u043d\u0430 \u0445\u043e\u0434\u0438\u0442\u0438 \u043f\u043e \u043c\u0435\u043d\u044e, \u043f\u043e\u0448\u0443\u043a \u043d\u0435 \u0437\u0443\u043f\u0438\u043d\u0438\u0442\u044c\u0441\u044f", L"You can look round the menu, the search goes on");
		}
		else if (state == UAFIND_OFF)
			note = UA_T(L"\u041f\u043e\u0448\u0443\u043a \u0442\u0443\u0442 \u043d\u0435\u0434\u043e\u0441\u0442\u0443\u043f\u043d\u0438\u0439", L"No search here");
		else if (!(note = noteText()) && state == UAFIND_CONNECTING)
			note = UA_T(L"\u0417'\u0454\u0434\u043d\u0443\u0454\u043c\u043e\u0441\u044f...", L"Connecting...");
		if (!note && sidesChosen())
		{
			note = UA_T(L"\u0417 \u043e\u0434\u043d\u0456\u0454\u044e \u0441\u0442\u043e\u0440\u043e\u043d\u043e\u044e \u043f\u043e\u0448\u0443\u043a \u043c\u043e\u0436\u0435 \u0442\u0440\u0438\u0432\u0430\u0442\u0438 \u0434\u043e\u0432\u0448\u0435", L"With one side only it may take longer");
			light = MUTED;
		}
		if (note)
			text("find_note", UnicodeString(note), BODY, 13.0f, SCENE_X, noteY(), 700.0f, 20.0f, -1, rgb(light));
	}

	/// "1 on 1, 3 on 3" and the time, a light walks along the lower edge: it is still at work
	const Real WAIT_H = 50.0f;
	void drawWait( const char *id, const Box& b, Real right )
	{
		fill(b.x, b.y, b.w, b.h, rgb(0x0a0d08, 216));
		if (!UAScene_calm())
		{
			const Real length = 90.0f, at = (timeGetTime() % 2600) / 2600.0f * (b.w + length) - length;
			for (Int i = 0; i < 18; ++i)
			{
				const Real from = at + length * i / 18.0f;
				if (from >= 0.0f && from + length / 18.0f <= b.w)
					fill(b.x + from, b.y + b.h - 2.0f, length / 18.0f, 2.0f, rgb(AMBER, 255 - abs(2 * i - 17) * 14));
			}
		}
		const Int seconds = UAFind_waited() / 1000;
		UnicodeString clock, modes;
		clock.format(L"%d:%02d", seconds / 60, seconds % 60);
		for (Int m = 1; m <= UAFIND_MODES; ++m)
			if (UAFind_mode(m) && UAFind_modeFits(m))
			{
				UnicodeString one;
				one.format(UA_T(L"%ls%d \u043d\u0430 %d", L"%ls%d on %d"), modes.isEmpty() ? L"" : L", ", m, m);
				modes.concat(one);
			}
		AsciiString k;
		k.format("%s_t", id);
		text(k.str(), UnicodeString(UAFind_state() == UAFIND_FOUND ? UA_T(L"\u0411\u0456\u0439 \u0437\u043d\u0430\u0439\u0434\u0435\u043d\u043e", L"Match found") : UA_T(L"\u0428\u0443\u043a\u0430\u0454\u043c\u043e \u0431\u0456\u0439", L"Finding a match")), STRONG, 14.0f, b.x + 12.0f, b.y + 5.0f, 0.0f, 20.0f, -1, rgb(TEXT));
		k.format("%s_m", id);
		text(k.str(), modes, BODY, 13.0f, b.x + 12.0f, b.y + 25.0f, 0.0f, 18.0f, -1, rgb(MUTED));
		k.format("%s_c", id);
		text(k.str(), clock, TITLE, 24.0f, b.x, b.y, b.w - right, b.h - 2.0f, 1, rgb(BRIGHT));
	}

	// ------------------------------------------------------------------------------------------------ "a match was found"
	const Real ASK_W = 520.0f, ASK_X = 380.0f;
	Real askH() { return 180.0f + 40.0f * UAFind_foundMode(); }
	Real askY() { return 360.0f - askH() * 0.5f; }
	Box noBox() { return { ASK_X + 20.0f, askY() + askH() - 66.0f, 150.0f, 46.0f }; }
	Box yesBox() { return { ASK_X + ASK_W - 228.0f, askY() + askH() - 69.0f, 208.0f, 52.0f }; }

	void drawSide( Int side, Real x, Real y, Real w, Bool signs )
	{
		const Color light = rgb(side == UA_SIDE_WEST ? 0xa9c9ff : 0xffb39c), mark = rgb(side == UA_SIDE_WEST ? 0x4e8af0 : 0xde4a38);
		text(side ? "found_e" : "found_w", UnicodeString(side ? UA_T(L"\u0421\u0445\u0456\u0434", L"East") : UA_T(L"\u0417\u0430\u0445\u0456\u0434", L"West")), STRONG, 14.0f, x, y, w, 20.0f, -1, light);
		Int row = 0;
		for (Int i = 0; row < UAFind_foundMode(); ++i, ++row)
		{
			while (i < UAFind_seats() && UAFind_seat(i).side != side)
				++i;
			const Bool person = i < UAFind_seats();
			const UAFindSeat& s = UAFind_seat(i);
			const Real ry = y + 26.0f + 40.0f * row;
			AsciiString k;
			fill(x, ry, w, 34.0f, rgb(0x151a11));
			fill(x, ry, 3.0f, 34.0f, mark);
			if (!person || s.army.isEmpty() || !flag(s.army, x + 12.0f, ry + 7.0f))
			{
				k.format("found_a%d%d", side, row);
				text(k.str(), UnicodeString(L"?"), STRONG, 16.0f, x + 12.0f, ry, (Real)FLAG_W, 34.0f, 0, rgb(MUTED));
			}
			k.format("found_n%d%d", side, row);
			text(k.str(), person ? s.name : UnicodeString(UA_T(L"\u0411\u043e\u0442", L"Bot")), STRONG, 14.0f, x + 54.0f, ry, w - 60.0f, 34.0f, -1, rgb(person ? (s.you ? BRIGHT : TEXT) : MUTED));
			if (person && signs)
				check(x + w - 26.0f, ry + 9.0f, 16.0f, s.ready, FALSE);
		}
	}

	// ------------------------------------------------------------------------------------------------ the way into the match
	GameWindow *s_cover = nullptr, *s_question = nullptr;
	const Box LEAVE = { 40.0f, 650.0f, 120.0f, 36.0f };

	void drawCover( GameWindow *, WinInstanceData * )
	{
		if (!UAStyle_backdrop())
			TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), rgb(0x0d110b));
		TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), GameMakeColor(6, 8, 5, 170));
		const Real h = 96.0f + 40.0f * UAFind_foundMode(), y = 340.0f - h * 0.5f;
		panel(ASK_X, y, ASK_W, h, rgb(0x0b0f0a, 235));
		text("cover_t", UnicodeString(UA_T(L"\u0417\u0430\u0445\u043e\u0434\u0438\u043c\u043e \u0432 \u0431\u0456\u0439", L"Entering the match")), TITLE, 21.0f, ASK_X + 20.0f, y + 12.0f, 340.0f, 30.0f, -1, rgb(BRIGHT));
		UnicodeString mode;
		mode.format(UA_T(L"%d \u043d\u0430 %d", L"%d on %d"), UAFind_foundMode(), UAFind_foundMode());
		text("cover_m", mode, STRONG, 16.0f, ASK_X + ASK_W - 140.0f, y + 12.0f, 120.0f, 30.0f, 1, rgb(MUTED));
		drawSide(UA_SIDE_WEST, ASK_X + 20.0f, y + 50.0f, 235.0f, FALSE);
		drawSide(UA_SIDE_EAST, ASK_X + 265.0f, y + 50.0f, 235.0f, FALSE);
		key("cover_out", UA_T(L"\u0412\u0438\u0439\u0442\u0438", L"Leave"), LEAVE, FALSE);
	}

	WindowMsgHandledType coverInput( GameWindow *, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		if (msg == GWM_LEFT_UP && over(LEAVE))
		{
			click();
			UAFind_giveUp();
		}
		return MSG_HANDLED;
	}

	WindowMsgHandledType coverSystem( GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		if (msg == GWM_DESTROY && window == s_cover)
			s_cover = nullptr;
		if (msg == GWM_DESTROY && window == s_question)
			s_question = nullptr;
		return msg == GWM_DESTROY ? MSG_HANDLED : MSG_IGNORED;
	}

	void drawQuestion( GameWindow *, WinInstanceData * )
	{
		if (UAFind_state() != UAFIND_FOUND)
			return;
		TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), GameMakeColor(6, 8, 5, 200));
		const Bool bots = UAFind_foundBots() > 0;
		const Real y = askY();
		panel(ASK_X, y, ASK_W, askH(), rgb(0x0b0f0a, 250), 0.0f, TRUE);
		UnicodeString s;
		s.format(bots ? UA_T(L"\u041f\u043e\u0447\u0430\u0442\u0438 %d \u043d\u0430 %d \u0437 \u0431\u043e\u0442\u0430\u043c\u0438?", L"Start %d on %d with bots?") : UA_T(L"\u0411\u0456\u0439 %d \u043d\u0430 %d \u0437\u043d\u0430\u0439\u0434\u0435\u043d\u043e", L"A match %d on %d is found"), UAFind_foundMode(), UAFind_foundMode());
		text("found_t", s, TITLE, 21.0f, ASK_X + 20.0f, y + 12.0f, ASK_W - 40.0f, 32.0f, -1, rgb(BRIGHT));
		drawSide(UA_SIDE_WEST, ASK_X + 20.0f, y + 52.0f, 235.0f, TRUE);
		drawSide(UA_SIDE_EAST, ASK_X + 265.0f, y + 52.0f, 235.0f, TRUE);
		const Real line = y + askH() - 86.0f, part = min(1.0f, UAFind_left() / 20000.0f);
		fill(ASK_X + 20.0f, line, ASK_W - 40.0f, 3.0f, rgb(0x22291b));
		fill(ASK_X + 20.0f, line, (ASK_W - 40.0f) * part, 3.0f, rgb(AMBER));
		key("found_no", bots ? UA_T(L"\u0427\u0435\u043a\u0430\u0442\u0438 \u0434\u0430\u043b\u0456", L"Wait on") : UA_T(L"\u0412\u0456\u0434\u043c\u043e\u0432\u0438\u0442\u0438\u0441\u044f", L"Refuse"), noBox(), FALSE);
		if (UAFind_iAmReady())
			text("found_wait", UnicodeString(UA_T(L"\u0427\u0435\u043a\u0430\u0454\u043c\u043e \u043d\u0430 \u0456\u043d\u0448\u0438\u0445", L"Waiting for the others")), STRONG, 14.0f, yesBox().x, yesBox().y, yesBox().w, yesBox().h, 1, rgb(MUTED));
		else
		{
			s.format(bots ? UA_T(L"\u041f\u043e\u0447\u0430\u0442\u0438 %d", L"Start %d") : UA_T(L"\u0413\u043e\u0442\u043e\u0432\u0438\u0439 %d", L"Ready %d"), (Int)(UAFind_left() + 999) / 1000);
			key("found_yes", s.str(), yesBox(), TRUE);
		}
	}

	WindowMsgHandledType questionInput( GameWindow *, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		if (msg != GWM_LEFT_UP || UAFind_state() != UAFIND_FOUND)
			return MSG_HANDLED;
		const Bool yes = !UAFind_iAmReady() && over(yesBox());
		if (yes || over(noBox()))
		{
			click();
			UAFind_answer(yes);
		}
		return MSG_HANDLED;
	}

	/// a window over everything, there while it is wanted
	void keep( GameWindow *&window, Bool wanted, GameWinDrawFunc draw, GameWinInputFunc input )
	{
		if (!wanted)
		{
			if (window)
				TheWindowManager->winDestroy(window);
			return;
		}
		if (window)
		{
			if (TheWindowManager->uaModal() != window)		// a page or a question that has come later
				TheWindowManager->winSetModal(window);
			return;
		}
		window = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED | WIN_STATUS_NO_FOCUS | WIN_STATUS_ABOVE, 0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), coverSystem, nullptr);
		if (window)
		{
			window->winSetInputFunc(input);
			window->winSetDrawFunc(draw);
			TheWindowManager->winSetModal(window);
		}
	}

	// ------------------------------------------------------------------------------------------------ the strip in the bar
	enum { NOTE_MS = 7000 };
	UAFindNote s_noteSeen = UAFINDNOTE_NONE;
	UnsignedInt s_noteSince = 0;
	Bool s_stripHeld = FALSE;
	UnsignedInt s_stripDrawn = 0;		///< in a match or under another screen it is not there to press

	Bool noteShown() { return s_noteSeen != UAFINDNOTE_NONE && timeGetTime() - s_noteSince < NOTE_MS; }
	Bool stripShown() { return UAFind_state() == UAFIND_SEARCHING || UAFind_state() == UAFIND_FOUND || (noteShown() && !UAMenu_isPlay()); }
	Box stripBox( Bool below )
	{
		if (below)
			return { UAPAGE_MAIN_X, 664.0f + edge(), UAPAGE_MAIN_W + 0.0f, WAIT_H };
		return { 884.0f, 9.0f - edge(), 256.0f, 32.0f };		// between the entries of the bar and the gear
	}
	Box crossBox( const Box& b ) { return { b.x + b.w - 40.0f, b.y, 40.0f, b.h }; }
}

void UAFindButton_draw( Real above )
{
	const UAFindState state = UAFind_state();
	const Box b = goBox();
	const Bool old = UAUpdate_available() && state != UAFIND_FOUND && state != UAFIND_ENTERING, lead = UAFind_isLeader();
	const Bool locked = !old && state >= UAFIND_SEARCHING, can = old || locked || (state != UAFIND_OFF && lead);
	const Real drop = plate(b.x, b.y, b.w, b.h, glow("find_go", can && over(b)), locked ? DARK : can ? GOLD : SHUT);
	mainText("find_go_t", UnicodeString(old ? UA_T(L"\u041e\u043d\u043e\u0432\u0438\u0442\u0438", L"Update") : locked ? UA_T(L"\u0421\u043a\u0430\u0441\u0443\u0432\u0430\u0442\u0438", L"Cancel") : lead ? UA_T(L"\u0428\u0443\u043a\u0430\u0442\u0438 \u0431\u0456\u0439", L"Find a match") : UA_T(L"\u041f\u043e\u0447\u0438\u043d\u0430\u0454 \u0433\u043e\u043b\u043e\u0432\u043d\u0438\u0439", L"The leader starts")),
		b.x, b.y + drop, b.w, b.h, locked ? rgb(TEXT) : can ? rgb(INK) : rgb(MUTED));
	if (locked)
	{
		drawWait("find_w", { b.x, b.y - WAIT_H - 8.0f, b.w, WAIT_H }, 12.0f);
		if (above > 0.0f && advice())			// the page "Battle" has a line for it
			text("find_people", UnicodeString(advice()), BODY, 13.0f, b.x, b.y - WAIT_H - 34.0f, b.w, 20.0f, 1, rgb(TEXT), TRUE);
		return;
	}
	const Real y = b.y - 28.0f - above;
	if (old)
		text("find_people", UAUpdate_line(), BODY, 13.0f, b.x, y, b.w, 20.0f, 0, rgb(BRIGHT), TRUE);
	else if (above > 0.0f && noteShown() && noteText())		// the page "Battle" has a line for it
		text("find_people", UnicodeString(noteText()), BODY, 13.0f, b.x, y, b.w, 20.0f, 1, rgb(TEXT), TRUE);
}

Bool UAFindButton_press()
{
	if (!over(goBox()))
		return FALSE;
	const UAFindState state = UAFind_state();
	if (UAUpdate_available() && state != UAFIND_FOUND && state != UAFIND_ENTERING)
	{
		click();
		UAUpdate_go();
		return TRUE;
	}
	const Bool can = state != UAFIND_OFF && (state == UAFIND_SEARCHING || UAFind_isLeader());
	click(!can);
	if (state == UAFIND_SEARCHING)
		UAFind_stop();
	else if (can)
		UAFind_start();
	return TRUE;
}

void UAFindStrip_draw( Bool below )
{
	if (!stripShown() || UAMenu_isPlay())		// that page has the button itself
		return;
	s_stripDrawn = max(1u, (UnsignedInt)timeGetTime());
	const Box b = stripBox(below), cross = crossBox(b);
	const Real on = glow("strip", over(b) && !over(cross)), shut = glow("strip_x", over(cross));
	if (UAFind_state() != UAFIND_SEARCHING && UAFind_state() != UAFIND_FOUND)
	{
		fill(b.x, b.y, b.w, b.h, rgb(0x0a0d08, 216));
		text("strip_note", UnicodeString(s_noteSeen == UAFINDNOTE_LATE ? UA_T(L"\u041f\u043e\u0448\u0443\u043a \u0437\u0443\u043f\u0438\u043d\u0435\u043d\u043e, \u043d\u0435 \u0432\u0441\u0442\u0438\u0433", L"The search has stopped, too late") : noteText()), BODY, 13.0f, b.x + 12.0f, b.y, b.w - 20.0f, b.h, -1, rgb(TEXT));
		return;
	}
	if (below)
		drawWait("strip", b, 44.0f);
	else
	{
		fill(b.x, b.y, b.w, b.h, rgb(0x0a0d08, 216));
		const Int seconds = UAFind_waited() / 1000;
		UnicodeString clock;
		clock.format(L"%d:%02d", seconds / 60, seconds % 60);
		text("strip_t", UnicodeString(UAFind_state() == UAFIND_FOUND ? UA_T(L"\u0411\u0456\u0439 \u0437\u043d\u0430\u0439\u0434\u0435\u043d\u043e", L"Match found") : UA_T(L"\u0428\u0443\u043a\u0430\u0454\u043c\u043e \u0431\u0456\u0439", L"Finding a match")), STRONG, 14.0f, b.x + 12.0f, b.y, 0.0f, b.h, -1, rgb(TEXT));
		text("strip_c", clock, TITLE, 19.0f, b.x, b.y, b.w - 44.0f, b.h, 1, rgb(BRIGHT));
	}
	if (on > 0.01f)
		fill(b.x, b.y, b.w, b.h, rgb(CREAM, (Int)(22 * on)));
	const Real t = max(1.5f, 2.0f * scale()), half = 5.0f, cx = cross.x + 20.0f, cy = b.y + b.h * 0.5f;
	const Color ink = rgb(shut > 0.5f ? BRIGHT : CREAM);
	TheDisplay->drawLine(left() + px(cx - half), top() + px(cy - half), left() + px(cx + half), top() + px(cy + half), t, ink);
	TheDisplay->drawLine(left() + px(cx + half), top() + px(cy - half), left() + px(cx - half), top() + px(cy + half), t, ink);
}

Bool UAFindStrip_mouse( GameWindowMessage msg, Bool below )
{
	if (msg != GWM_LEFT_DOWN && msg != GWM_LEFT_UP)
		return FALSE;
	const Box b = stripBox(below);
	const Bool at = stripShown() && s_stripDrawn && timeGetTime() - s_stripDrawn < 500 && !s_question && !s_cover && over(b), held = s_stripHeld;
	s_stripHeld = msg == GWM_LEFT_DOWN && at;
	if (msg == GWM_LEFT_DOWN)
		return at;
	if (!held || !at)
		return held;
	click();
	if (UAFind_state() == UAFIND_SEARCHING && over(crossBox(b)))
		UAFind_stop();
	else if (!UAMenu_isPlay())
		UAFront_go(UAFRONT_PLAY);
	return TRUE;
}

void UAFindPage_update()
{
	if (!TheWindowManager || !TheDisplay || !TheShell)
		return;
	if (!TheShell->isShellActive())
	{
		// another match has begun, against bots or with friends: nobody may wait for him
		if (UAFind_state() == UAFIND_SEARCHING || UAFind_state() == UAFIND_FOUND)
			UAFind_close();
		keep(s_question, FALSE, drawQuestion, questionInput);
		keep(s_cover, FALSE, drawCover, coverInput);
		return;
	}
	// the search goes on wherever he walks, a group stays together
	const UAFindState was = UAFind_state();
	if (UAMenu_isPlay() || was == UAFIND_SEARCHING || was == UAFIND_FOUND || was == UAFIND_ENTERING || UAFind_members() > 1)
		UAFind_use();
	UAFind_update();
	if (UAUpdate_available() && UAFind_state() == UAFIND_SEARCHING)		// it came out meanwhile: only equal versions meet. A match that is found already goes on
		UAFind_stop();
	const UAFindState state = UAFind_state();
	if (UAFind_note() != s_noteSeen)
	{
		s_noteSeen = UAFind_note();
		s_noteSince = timeGetTime();
	}

	// from any page, a room of friends too, through the main screen into the room of the match: the list of rooms has to open anew
	static Bool s_sent = FALSE;
	const Bool entering = state == UAFIND_ENTERING;
	if (!entering)
		s_sent = FALSE;
	else if (!s_sent && !s_question && !UAFront_isGoing())
	{
		s_sent = TRUE;
		UAFront_go(UAFRONT_FRIENDS);
	}
	keep(s_question, state == UAFIND_FOUND, drawQuestion, questionInput);
	keep(s_cover, entering && s_sent && !UAFront_isGoing() && TheShell->top() && strstr(TheShell->top()->getFilename().str(), "Lan"), drawCover, coverInput);
}

void UAFindPage_draw()
{
	const UAFindState state = UAFind_state();
	const Bool shut = UAUpdate_available() || state == UAFIND_SEARCHING || state == UAFIND_FOUND || state == UAFIND_ENTERING;		// what is chosen is fixed now
	if (shut)
		s_drop = DROP_NONE;
	drawScenes(shut);
	drawSides(shut);
	for (Int side = 0; side < 2; ++side)
		if (UAFind_side(side))
		{
			name(side ? "find_ne" : "find_nw", sidesChosen() ? UA_T(L"\u041c\u043e\u044f \u0430\u0440\u043c\u0456\u044f", L"My army") : side ? UA_T(L"\u0410\u0440\u043c\u0456\u044f \u0437\u0430 \u0421\u0445\u0456\u0434", L"Army for the East") : UA_T(L"\u0410\u0440\u043c\u0456\u044f \u0437\u0430 \u0417\u0430\u0445\u0456\u0434", L"Army for the West"), dropBox(side).x, shut);
			drawDrop(side, shut);
		}
	name("find_nb", UA_T(L"\u0411\u043e\u0442\u0438", L"Bots"), dropBox(DROP_BOTS).x, shut);
	drawDrop(DROP_BOTS, shut);
	drawNote();
	UAFindButton_draw(0.0f);
	drawOpenDrop();
}

Bool UAFindPage_press()
{
	const UAFindState state = UAFind_state();
	if (s_drop != DROP_NONE)			// an open list takes every press, one beside it closes it
	{
		const Int drop = s_drop, count = lines(drop);
		s_drop = DROP_NONE;
		click();
		for (Int n = 0; n < count; ++n)
			if (over(lineBox(drop, n, count)))
			{
				if (drop == DROP_BOTS)
					UAFind_setBots(n == 0);
				else
					UAFind_setArmy(drop, armies(drop)[n]);
			}
		return TRUE;
	}
	if (UAFindButton_press())
		return TRUE;
	if (UAUpdate_available() || state == UAFIND_SEARCHING || state == UAFIND_FOUND || state == UAFIND_ENTERING)
		return FALSE;
	for (Int m = 1; m <= UAFIND_MODES; ++m)
		if (over(sceneBox(m)))
		{
			click(!UAFind_modeFits(m));
			if (UAFind_modeFits(m))
				UAFind_toggleMode(m);
			return TRUE;
		}
	for (Int n = 0; n < 3; ++n)
		if (over(sideBox(n)))
		{
			click();
			UAFind_setSides(n != 2, n != 1);
			return TRUE;
		}
	for (Int drop = DROP_WEST; drop <= DROP_BOTS; ++drop)
		if ((drop == DROP_BOTS || UAFind_side(drop)) && over(dropBox(drop)))
		{
			click();
			s_drop = drop;
			return TRUE;
		}
	return FALSE;
}
