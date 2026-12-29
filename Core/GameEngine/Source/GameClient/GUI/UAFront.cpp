// UA build: the main screen and the bar of the menu, see UAFront.h

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/NameKeyGenerator.h"
#include "GameClient/Display.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/MapUtil.h"
#include "GameClient/MessageBox.h"
#include "GameClient/Shell.h"
#include "GameClient/UAArmory.h"
#include "GameClient/UADiorama.h"
#include "GameClient/UAFront.h"
#include "GameClient/UAGuide.h"
#include "GameClient/UAHistory.h"
#include "GameClient/UALang.h"
#include "GameClient/UAFindPage.h"
#include "GameClient/UAMenu.h"
#include "GameClient/UAMissions.h"
#include "GameClient/UAMoment.h"
#include "GameClient/UAProfile.h"
#include "GameClient/UAProfilePage.h"
#include "GameClient/UAScenes.h"
#include "GameClient/UASkin.h"
#include "GameClient/UAStyle.h"
#include "GameClient/WindowLayout.h"
#include "GameClient/UAUpdate.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/UAFind.h"
#if __has_include("GameNetwork/UABridge.h")		// the talk with a shop's service comes from another branch
#include "GameNetwork/UABridge.h"
#define UA_BRIDGE
#endif

#include <string>

extern GameWindow *g_uaMenuOverlay;			// GameWindowManager.cpp: our main screen
Bool UAOptionsPage_asks();							// UAOptionsPage.cpp: a question about unsaved changes stands there
void UAOptionsPage_back();							// one step back, as Escape

namespace
{
	using namespace uakit;

	// The bar is designed in 1920 x 1080, the rest in the units of uakit. The bar and the panels keep to the top of the display, the
	// buttons to its bottom, whatever the shape of the screen
	Real kitX( Real x ) { return x / 1.5f; }
	Real edge() { return top() / scale(); }			// of the display above the middle 16 : 9
	Real fromTop( Real y ) { return y / 1.5f - edge(); }

	struct Box { Real x, y, w, h; };
	const Real LEFT = 40.0f, WIDE = 300.0f, NOTE = 13.5f;
	Box high( Real y, Real h ) { return { LEFT, y - edge(), WIDE, h }; }
	Box low( Real x, Real w ) { return { x, 640.0f + edge(), w, 52.0f }; }
	Box profileBox() { return high(76.0f, 124.0f); }
	Box battleBox() { return high(222.0f, 168.0f); }
	Box trainingBox() { return high(410.0f, 74.0f); }
	Box machineBox() { return low(LEFT, 340.0f); }
	Box playBox() { return low(UAPAGE_MAIN_X, UAPAGE_MAIN_W); }
	Box againBox() { return low(844.0f, 152.0f); }
	Bool over( const Box& b ) { return isOver(b.x, b.y, b.w, b.h); }

	struct Entry { UAFrontEntry entry; Real from, to; const WideChar *ukrainian, *english; const char *sign, *paint; };		// a sign stands without its word
	const Entry ENTRIES[] = {
		{ UAFRONT_PLAY, 345.0f, 455.0f, L"\u0423 \u0411\u0406\u0419", L"BATTLE", nullptr, "PaintPlay" },
		{ UAFRONT_ARMIES, 455.0f, 589.0f, L"\u0410\u0420\u041c\u0406\u0407", L"ARMIES", nullptr, "PaintArmies" },
		{ UAFRONT_BATTLES, 589.0f, 723.0f, L"\u0406\u0421\u0422\u041e\u0420\u0406\u042f", L"HISTORY", nullptr, "PaintBattles" },
		{ UAFRONT_GUIDE, 723.0f, 895.0f, L"\u041d\u0410\u0412\u0427\u0410\u041d\u041d\u042f", L"TRAINING", nullptr, "PaintGuide" },
		{ UAFRONT_SETTINGS, 1722.0f, 1794.0f, L"\u041d\u0430\u043b\u0430\u0448\u0442\u0443\u0432\u0430\u043d\u043d\u044f", L"Settings", "UA_FGear", "PaintSettings" },
		{ UAFRONT_EXIT, 1794.0f, 1866.0f, L"\u0412\u0438\u0439\u0442\u0438 \u0437 \u0433\u0440\u0438", L"Exit the game", "UA_FDoor", nullptr } };

	const Image *picture( const char *name ) { return TheMappedImageCollection->findImageByName(AsciiString(name)); }

	/// a part of the top row, made pixel for pixel for this size of screen (tools/front/topbar.py); without those pictures the older one
	/// beside a name that can be changed: quiet, amber under the pointer
	void drawPencil( Real x, Real y, Bool over )
	{
		if (const Image *pencil = picture("UA_TIPencil"))
			TheDisplay->drawImage(pencil, left() + px(x), top() + px(y), left() + px(x + 22.0f), top() + px(y + 22.0f), rgb(over ? AMBER : MUTED));
	}

	const Image *topPart( const char *part, const char *older )
	{
		const Int wide = px(1280.0f);
		AsciiString name;
		name.format("UA_FTop%s%s", wide <= 1920 ? "10" : wide <= 2560 ? "14" : "21", part);
		const Image *image = picture(name.str());
		return image ? image : picture(older);
	}

	const UABattle *shown()
	{
		const std::vector<UABattle>& all = UAHistory_all();
		return all.empty() ? nullptr : &all[0];
	}

	const UABattleRow *own( const UABattle& b )
	{
		for (const UABattleRow& r : b.rows)
			if (r.own)
				return &r;
		return nullptr;
	}

	/// the falling headquarters of that battle, saved with it; else the map
	void drawPhoto( const UABattle& b, Real x, Real y, Real w, Real h )
	{
		const Int x0 = left() + px(x), y0 = top() + px(y), x1 = left() + px(x + w), y1 = top() + px(y + h);
		if (UAMoment_photo(UAHistory_photo(b).str(), x0, y0, x1, y1))
		{
			if (b.won < 0)
				TheDisplay->drawFillRect(x0, y0, x1 - x0, y1 - y0, GameMakeColor(20, 26, 34, 90));
			return;
		}
		TheDisplay->drawFillRect(x0, y0, x1 - x0, y1 - y0, GameMakeColor(14, 17, 13, 255));
		if (const Image *map = picture("UA_MapShot"))
			TheDisplay->drawImage(map, (x0 + x1 - (y1 - y0)) / 2, y0, (x0 + x1 + (y1 - y0)) / 2, y1);
	}

	// ------------------------------------------------------------------------------------------------ the way from page to page
	// The bar stands on every page. The page draws it, so it is there only where it can be pressed.
	const Real LOGO_W = 152.0f, LOGO_H = 38.0f;
	Real s_logoX = 0.0f, s_logoY = 0.0f;
	Int s_barSeen = 0;							// above 0: it stood in the last picture
	UAFrontEntry s_barHeld = UAFRONT_NOTHING;		// pressed there, not released yet
	UAFrontEntry s_open = UAFRONT_NOTHING;			// the section of the page
	Bool s_inside = FALSE;
	UAFrontEntry s_goal = UAFRONT_NOTHING, s_taken = UAFRONT_NOTHING;		// where he goes after the main screen
	Bool s_homeWaits = FALSE;				// for the answer to a question of the settings
	UnsignedInt s_homeSince = 0, s_homeStep = 0;		// on the way, 0 = no
	const WindowLayout *s_homeFrom = nullptr;

	/// a question or a message lies over the page
	Bool asked()
	{
		static const char *const BOXES[] = { "MessageBox.wnd:MessageBoxParent", "QuitMessageBox.wnd:MessageBoxParent" };
		for (const char *name : BOXES)
		{
			GameWindow *box = TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(name));
			if (box && !box->winIsHidden())
				return TRUE;
		}
		const WindowLayout *settings = TheShell ? TheShell->getOptionsLayout(FALSE) : nullptr;		// modal too, as the pages are
		return TheWindowManager->uaHasModal() && !UAMenu_isOpen() && !UAArmory_isOpen() && !UAGuide_isOpen() && !(settings && !settings->isHidden());
	}

	Bool settingsOpen()
	{
		const WindowLayout *settings = TheShell ? TheShell->getOptionsLayout(FALSE) : nullptr;
		return settings && !settings->isHidden();
	}

	/// what a press on the bar of this page would do
	UAFrontEntry barAt()
	{
		if (s_barSeen <= 0 || UAFront_page() == 0 || asked() || (settingsOpen() && UAOptionsPage_asks()))
			return UAFRONT_NOTHING;
		return isOver(s_logoX, s_logoY, LOGO_W, LOGO_H) ? UAFRONT_HOME : UAFront_rowAt();
	}

	/// a press on the lit entry does something: it leads from a page inside to its section, and from the settings to what is under them
	/// the search stands at the lower right of a page that has no golden button of its own there
	Bool searchBelow() { return s_open == UAFRONT_ARMIES || s_open == UAFRONT_GUIDE; }
	Bool canLeave() { return s_inside || s_open == UAFRONT_SETTINGS; }

	void drawLogo( Real x, Real y, Bool leads )
	{
		const Image *logo = topPart("Logo", "UA_SLogo");
		if (!logo)
			return;
		Real on = 0.0f;
		if (leads)
		{
			s_logoX = x;
			s_logoY = y;
			s_barSeen = 2;
			on = glow("logo", barAt() == UAFRONT_HOME);
		}
		const Int x0 = left() + px(x), y0 = top() + px(y), k = leads ? 222 + (Int)(33 * on) : 255;
		TheDisplay->drawImage(logo, x0, y0, x0 + px(LOGO_W), y0 + px(LOGO_H), GameMakeColor(k, k, k, 255));
	}

	void goHome()
	{
		UAMenu_forget(TRUE);			// "Play" would open again on the way
		s_homeSince = max(1u, (UnsignedInt)timeGetTime());
		s_homeStep = 0;
		s_homeFrom = nullptr;
	}

	/// open: the entry whose screen is shown; the stone between its cuts is painted yellow, its word stays dark (Kubeek, 2026-12-28: no glow as in Dota)
	void drawRow( UAFrontEntry at, UAFrontEntry open = UAFRONT_NOTHING )
	{
		// a display wider than 16 : 9 gets more of the same stone at both ends
		const Int x0 = left(), x1 = left() + px(1280.0f), h = px(100.0f), W = TheDisplay->getWidth();
		if (x0 > 0)
		{
			if (const Image *end = topPart("RowLeft", "UA_FRowLeft"))
				TheDisplay->drawImage(end, 0, 0, x0 + 1, h);
			if (const Image *end = topPart("RowRight", "UA_FRowRight"))
				TheDisplay->drawImage(end, x1 - 1, 0, W, h);
		}
		if (const Image *stone = topPart("Row", "UA_FRow"))
			TheDisplay->drawImage(stone, x0, 0, x1, h);
		drawLogo(LEFT, 14.0f - edge(), open != UAFRONT_NOTHING);
		for (const Entry& e : ENTRIES)
		{
			char key[16];
			snprintf(key, sizeof(key), open == UAFRONT_NOTHING ? "front%d" : "bar%d", (int)e.entry);		// the main screen is drawn below an open page and would put its light out
			const Real on = glow(key, at == e.entry || open == e.entry), mid = (e.from + e.to) * 0.5f, w = e.to - e.from;
			const Image *paint = open == e.entry && e.paint ? topPart(e.paint, "") : nullptr;
			if (paint)
			{
				const Int x = left() + px(kitX(e.from - 12.0f));
				const Int k = canLeave() ? 224 + (Int)(31 * glow("paint", at == e.entry && barAt() == e.entry)) : 255;		// a press leads out of the page inside
				TheDisplay->drawImage(paint, x, 0, x + px(kitX(w + 24.0f)), px(kitX(76.0f)), GameMakeColor(k, k, k, 255));
			}
			const Int r = 232, g = 229, b = 216;
			if (e.sign)
			{
				const Color c = paint ? rgb(INK) : GameMakeColor(r + (Int)((255 - r) * on), g + (Int)((214 - g) * on), b + (Int)((120 - b) * on), 255);
				const Int sx = left() + px(kitX(mid) - 11.0f), sy = px(12.5f), size = px(22.0f);
				if (const Image *sign = topPart(e.entry == UAFRONT_EXIT ? "Door" : "Gear", e.sign))
					TheDisplay->drawImage(sign, sx, sy, sx + size, sy + size, c);
				// the word comes out under the stone
				if (on > 0.3f && at == e.entry)
				{
					const Real pw = 196.0f, x = min(mid - pw * 0.5f, 1888.0f - pw), y = 82.0f;
					panel(kitX(x), fromTop(y), kitX(pw), kitX(42.0f), rgb(0x0a0e08, 235));
					text(key, UnicodeString(UA_T(e.ukrainian, e.english)), STRONG, 22.0f / 1.5f, kitX(x), fromTop(y), kitX(pw), kitX(42.0f), 0, rgb(TEXT));
				}
				continue;
			}
			const UnicodeString word(UA_T(e.ukrainian, e.english));
			const Real y = -edge(), h = 47.0f, size = 15.5f;
			text(key, word, TITLE, size, kitX(e.from), y, kitX(w), h, 0, paint ? rgb(INK) : GameMakeColor(r + (Int)((255 - r) * on), g + (Int)((198 - g) * on), b + (Int)((90 - b) * on), 255), paint == nullptr);
		}
		if (open != UAFRONT_NOTHING)				// the main screen has it at its golden button
			UAFindStrip_draw(searchBelow());
	}

	/// the ground of the words: dark at the left and along the lower edge, no boxes; the hall fills the whole screen
	void drawShade()
	{
		UAScene_veil(0.72f, 0.40f);
		const Int H = TheDisplay->getHeight(), from = H * 74 / 100, steps = max(1, (H - from) / 2);
		for (Int i = 0; i < steps; ++i)
		{
			const Int y0 = from + (H - from) * i / steps, y1 = from + (H - from) * (i + 1) / steps;
			TheDisplay->drawFillRect(0, y0, TheDisplay->getWidth(), y1 - y0, GameMakeColor(5, 7, 5, min(215, 300 * (i + 1) / steps)));
		}
	}

	/// a large number over its word, as on a sheet of results
	void number( const char *key, const UnicodeString& n, const WideChar *word, Real x, Real y, Color color )
	{
		char second[24];
		snprintf(second, sizeof(second), "%s_w", key);
		text(key, n, TITLE, 30.0f, x, y, 0.0f, 36.0f, -1, color, TRUE);
		text(second, UnicodeString(word), BODY, NOTE, x, y + 35.0f, 0.0f, 18.0f, -1, rgb(MUTED), TRUE);
	}

	UnicodeString plain( Int n ) { UnicodeString s; s.format(L"%d", n); return s; }

	/// 1 battle, 2 battles, 5 battles: Ukrainian has three forms
	const WideChar *form( Int n, const WideChar *one, const WideChar *few, const WideChar *many )
	{
		const Int d = n % 10, t = n % 100;
		return d == 1 && t != 11 ? one : d >= 2 && d <= 4 && (t < 12 || t > 14) ? few : many;
	}

	/// who sits here: the name, the army he plays most and what came of it. All of it is counted on this computer
	// ------------------------------------------------------------------------------------------------ the name of the player
	// A press on it writes a new one at the same place: Enter or a press beside it keeps it, Escape leaves the old one
	const Int NAME_SIGNS = 12;				// g_lanPlayerNameLength: longer does not fit into the messages of a room
	Bool s_nameOpen = FALSE;
	UnicodeString s_nameText;
	UnsignedInt s_nameDrawn = 0;
	Real s_nameWide = 0.0f;

	Int s_testFriends = 0;					// self-test: so many invented friends stand at the table, the player leads them
	Bool s_atTable = FALSE;					// the name stands over his soldier, see drawTag()
	Box s_nameAt = { 0.0f, 0.0f, 0.0f, 0.0f };
	Box nameBox() { const Box b = profileBox(); return s_atTable ? s_nameAt : Box{ b.x, b.y, s_nameWide, 40.0f }; }

	void closeName( Bool keep )
	{
		if (!s_nameOpen)
			return;
		s_nameOpen = FALSE;
		s_nameText.trim();
		if (keep && !s_nameText.isEmpty())
			UAFront_rename(s_nameText);
	}

	void drawName( const UnicodeString& name )
	{
		const Box b = profileBox();
		if (s_nameOpen && timeGetTime() - s_nameDrawn > 2000)		// he went to another page meanwhile
			closeName(TRUE);
		s_nameDrawn = timeGetTime();
		if (s_nameOpen)
		{
			fill(b.x - 10.0f, b.y, 260.0f, 40.0f, rgb(0x0a0e08, 225));
			fill(b.x - 10.0f, b.y + 38.0f, 260.0f, 2.0f, rgb(AMBER));
			const Real wide = s_nameText.isEmpty() ? 0.0f : text("home_name", s_nameText, TITLE, 34.0f, b.x, b.y - 1.0f, 0.0f, 40.0f, -1, rgb(TEXT));
			if (timeGetTime() % 1000 < 550)
				fill(b.x + wide + 3.0f, b.y + 6.0f, 2.0f, 26.0f, rgb(AMBER));
			text("home_name2", UnicodeString(UA_T(L"Enter \u0437\u0431\u0435\u0440\u0435\u0436\u0435", L"Enter keeps it")), BODY, 14.0f, b.x + 262.0f, b.y, 0.0f, 40.0f, -1, rgb(TEXT), TRUE);
			s_nameWide = 250.0f;
			return;
		}
		const Real on = glow("home_name", over(nameBox()));
		const Real wide = text("home_name", name, TITLE, 34.0f, b.x, b.y, 0.0f, 40.0f, -1, rgb(on > 0.5f ? 0xffffff : TEXT), TRUE);
		drawPencil(b.x + wide + 11.0f, b.y + 9.0f, on > 0.5f);
		s_nameWide = wide + 40.0f;
	}

	void drawProfile( const UnicodeString& name )
	{
		const Box b = profileBox();
		Int ended = 0, won = 0;
		for (Int i = 0; i < UAArmory_armies(); ++i)
		{
			Int e = 0, w = 0;
			UASkin_record(UAArmory_faction(i), e, w);
			ended += e;
			won += w;
		}
		const Int army = UAArmory_homeArmy();
		drawName(name);
		flag(UAArmory_faction(army), b.x, b.y + 43.0f);
		text("home_army", UAArmory_name(army), BODY, 15.0f, b.x + 40.0f, b.y + 43.0f, 0.0f, 20.0f, -1, rgb(TEXT), TRUE);
		if (ended == 0)
		{
			text("home_none", UnicodeString(UA_T(L"\u0422\u0443\u0442 \u0431\u0443\u0434\u0435 \u0440\u0430\u0445\u0443\u043d\u043e\u043a \u0442\u0432\u043e\u0457\u0445 \u0431\u043e\u0457\u0432", L"Your record will stand here")), BODY, 15.0f, b.x, b.y + 78.0f, 0.0f, 24.0f, -1, rgb(MUTED), TRUE);
			return;
		}
		number("home_ended", plain(ended), UA_T(form(ended, L"\u0431\u0456\u0439", L"\u0431\u043e\u0457", L"\u0431\u043e\u0457\u0432"), ended == 1 ? L"battle" : L"battles"), b.x, b.y + 72.0f, rgb(TEXT));
		number("home_won", plain(won), UA_T(form(won, L"\u043f\u0435\u0440\u0435\u043c\u043e\u0433\u0430", L"\u043f\u0435\u0440\u0435\u043c\u043e\u0433\u0438", L"\u043f\u0435\u0440\u0435\u043c\u043e\u0433"), won == 1 ? L"win" : L"wins"), b.x + 90.0f, b.y + 72.0f, rgb(TEXT));
		UnicodeString share;
		share.format(L"%d%%", (won * 100 + ended / 2) / ended);
		number("home_share", share, UA_T(L"\u0432\u0438\u0433\u0440\u0430\u043d\u043e", L"won"), b.x + 198.0f, b.y + 72.0f, rgb(BRIGHT));
	}

	/// the picture of the last battle carries its words
	void drawLast( const UABattle& b, Bool on )
	{
		const Box box = battleBox();
		const Real light = glow("home_last", on), x = box.x + 14.0f, w = box.w - 28.0f;
		drawPhoto(b, box.x, box.y, box.w, box.h);
		const Int steps = 40;
		for (Int i = 0; i < steps; ++i)
			fill(box.x, box.y + box.h * (0.40f + 0.60f * i / steps), box.w, box.h * 0.60f / steps, GameMakeColor(5, 7, 5, 225 * (i + 1) / steps));
		fill(box.x, box.y, box.w, 28.0f, GameMakeColor(5, 7, 5, 150));
		uakit::edge(box.x, box.y, box.w, box.h, light);
		text("home_last1", UnicodeString(UA_T(L"\u041e\u0441\u0442\u0430\u043d\u043d\u0456\u0439 \u0431\u0456\u0439", L"Last battle")), STRONG, 14.0f, x, box.y, 0.0f, 28.0f, -1, rgb(TEXT), TRUE);
		text("home_last2", UAHistory_when(b), BODY, NOTE, x, box.y, w, 28.0f, 1, rgb(TEXT), TRUE);
		const Real y = box.y + box.h;
		text("home_last3", UnicodeString(b.won > 0 ? UA_T(L"\u041f\u0415\u0420\u0415\u041c\u041e\u0413\u0410", L"VICTORY") : b.won < 0 ? UA_T(L"\u041f\u041e\u0420\u0410\u0417\u041a\u0410", L"DEFEAT") : UA_T(L"\u041d\u0415 \u0414\u041e\u0413\u0420\u0410\u041d\u041e", L"NOT FINISHED")), TITLE, 25.0f, x, y - 62.0f, 0.0f, 32.0f, -1,
			b.won > 0 ? rgb(BRIGHT) : b.won < 0 ? rgb(0xff8a72) : rgb(TEXT), TRUE);
		const UABattleRow *me = own(b);
		if (!me)
			return;
		Int count[2] = { 0, 0 };
		for (const UABattleRow& r : b.rows)
			++count[r.side != 0];
		UnicodeString s;
		s.format(UA_T(L"%d \u043d\u0430 %d, %d:%02d", L"%d on %d, %d:%02d"), count[me->side != 0], count[me->side == 0], b.seconds / 60, b.seconds % 60);
		text("home_last4", s, BODY, NOTE, x, y - 30.0f, 0.0f, 20.0f, -1, rgb(TEXT), TRUE);
		s.format(UA_T(L"\u0437\u043d\u0438\u0449\u0435\u043d\u043e %d", L"%d destroyed"), me->killed);
		text("home_last5", s, BODY, NOTE, x, y - 30.0f, w, 20.0f, 1, rgb(TEXT), TRUE);
	}

	Int missionsDone()
	{
		Int done = 0;
		for (Int i = 0; i < UAMission_count(); ++i)
			done += UAMission_done(i) != 0;
		return done;
	}

	/// the lessons until all are passed; before the first battle, and without lessons, the battle with hints
	Bool hasTraining() { return UAMission_count() > 0 ? missionsDone() < UAMission_count() : !shown(); }

	void drawTraining( Bool on )
	{
		const Box b = UAMission_count() > 0 || shown() ? trainingBox() : battleBox();
		const Real light = glow("home_learn", on), x = b.x, w = b.w;
		const Int all = UAMission_count(), done = missionsDone();
		if (all == 0)
		{
			panel(b.x, b.y, b.w, b.h, rgb(0x0a0e08, 200), light);
			text("home_learn1", UnicodeString(UA_T(L"\u041f\u0435\u0440\u0448\u0438\u0439 \u0431\u0456\u0439", L"First battle")), TITLE, 25.0f, x + 18.0f, b.y + 18.0f, 0.0f, 34.0f, -1, rgb(BRIGHT));
			text("home_learn2", UnicodeString(UA_T(L"\u0417 \u043f\u0456\u0434\u043a\u0430\u0437\u043a\u0430\u043c\u0438, \u043a\u0440\u043e\u043a \u0437\u0430 \u043a\u0440\u043e\u043a\u043e\u043c,", L"With hints, step by step,")), BODY, 15.0f, x + 18.0f, b.y + 62.0f, 0.0f, 22.0f, -1, rgb(TEXT));
			text("home_learn3", UnicodeString(UA_T(L"\u0432\u043e\u0440\u043e\u0433\u0438 \u043b\u0435\u0433\u043a\u0456.", L"against easy enemies.")), BODY, 15.0f, x + 18.0f, b.y + 84.0f, 0.0f, 22.0f, -1, rgb(TEXT));
			return;
		}
		UnicodeString s;
		s.format(UA_T(L"%d \u0437 %d", L"%d of %d"), done, all);
		text("home_learn1", UnicodeString(UA_T(L"\u041d\u0430\u0432\u0447\u0430\u043d\u043d\u044f", L"Training")), STRONG, 15.0f, x, b.y, 0.0f, 24.0f, -1, light > 0.5f ? rgb(BRIGHT) : rgb(TEXT), TRUE);
		text("home_learn2", s, BODY, NOTE, x, b.y, w, 24.0f, 1, rgb(MUTED), TRUE);
		const Real step = (w + 6.0f) / all;
		Int next = -1;
		for (Int i = 0; i < all; ++i)
		{
			const Bool passed = UAMission_done(i);
			if (!passed && next < 0)
				next = i;
			fill(x + step * i, b.y + 30.0f, step - 6.0f, 4.0f, passed ? rgb(AMBER) : rgb(0x6e7862, 170));
		}
		s.format(UA_T(L"\u0414\u0430\u043b\u0456: %ls", L"Next: %ls"), next >= 0 ? UAMission_get(next).name : L"");
		text("home_learn3", s, BODY, 14.0f, x, b.y + 42.0f, 0.0f, 22.0f, -1, rgb(MUTED), TRUE);
	}

	// ------------------------------------------------------------------------------------------------ friends and the search
	// Shown only while the server answers; without it the golden button leads to the page "Battle" as before
	Bool s_codeOpen = FALSE;				// the code of a friend is being written
	std::string s_codeText;
	UnsignedInt s_copied = 0, s_onlineDrawn = 0;

	Bool online() { return UAFind_state() >= UAFIND_IDLE; }
	Bool searching() { return UAFind_state() >= UAFIND_SEARCHING; }
	const Real ROW = 34.0f;
	Bool outdated() { return UAUpdate_available() && UAFind_state() != UAFIND_FOUND && UAFind_state() != UAFIND_ENTERING; }		///< nothing online until the game is updated
	Real groupY() { return 76.0f - edge(); }
	Box codeBox() { return { 1130.0f, groupY(), 110.0f, 30.0f }; }
	Box memberBox( Int i ) { return { 980.0f, groupY() + 38.0f + i * (ROW + 4.0f), 260.0f, ROW }; }
	Box underBox() { Box b = memberBox(min(UAFind_members() + 1, (Int)UAFIND_GROUP)); b.h = 26.0f; return b; }		// the way into the group of a friend, or out of the own
	Box s_codeAt = { 0.0f, 0.0f, 0.0f, 0.0f };		// in the panel at the table, w = 0: under the group
	Box signBox( Int i ) { const Box b = s_codeAt.w > 0.0f ? s_codeAt : underBox(); return { b.x + i * 36.0f, b.y, 32.0f, ROW }; }
	Box joinBox() { const Box b = s_codeAt.w > 0.0f ? s_codeAt : underBox(); return { b.x + 160.0f, b.y, 100.0f, ROW }; }
	Box modeBox( Int m ) { const Box b = playBox(); return { b.x + (m - 1) * 78.0f, b.y - 44.0f, 74.0f, 34.0f }; }

	/// the four signs the server gives; no I, O, 0 and 1
	Bool isSign( char c ) { return (c >= 'A' && c <= 'Z' && c != 'I' && c != 'O') || (c >= '2' && c <= '9'); }

	void openCode()
	{
		s_codeOpen = TRUE;
		s_codeText.clear();
		if (!g_uaClipboardGet)
			return;
		AsciiString text = g_uaClipboardGet();
		text.trim();
		text.toUpper();
		if (text.getLength() != 4 || text.compare(UAFind_code()) == 0)
			return;
		for (const char *c = text.str(); *c; ++c)
			if (!isSign(*c))
				return;
		s_codeText = text.str();
	}

	void joinFriend()
	{
		if (s_codeText.size() == 4)
			UAFind_join(AsciiString(s_codeText.c_str()));
		s_codeOpen = s_codeText.size() != 4;
	}

	/// whose machine that is, over it; it comes when the machine has rolled in
	void drawFriends( const UAArmoryHome& home, const UnicodeString *names )
	{
		static Real s_there[UAARMORY_FRIENDS] = { 0 };
		static UnsignedInt s_then = 0;
		const UnsignedInt now = timeGetTime();
		const Real dt = min(0.1f, (now - s_then) / 1000.0f);
		s_then = now;
		for (Int i = 0; i < UAARMORY_FRIENDS; ++i)
		{
			Int x = 0, y = 0;
			const Bool seen = !home.friends[i].name.isEmpty() && g_uaDioramaGuestAt && g_uaDioramaGuestAt(i, x, y);
			s_there[i] = seen ? min(1.0f, s_there[i] + dt / 0.6f) : 0.0f;
			if (!seen)
				continue;
			const Real wide = 240.0f, low = (y - top()) / scale();
			char key[16];
			static Real s_wide[UAARMORY_FRIENDS] = { 0 };			// of the last picture; a plate, the floor may be bright there
			const Real half = s_wide[i] * 0.5f + 10.0f, cx = min(UAPAGE_RIGHT - half, max(356.0f + half, (x - left()) / scale()));		// beside the training
			if (s_wide[i] > 0.0f)
				fill(cx - s_wide[i] * 0.5f - 10.0f, low + 4.0f, s_wide[i] + 20.0f, 42.0f, rgb(0x0a0e08, (Int)(165 * s_there[i])));
			snprintf(key, sizeof(key), "frd_n%d", i);
			const Real first = text(key, names[i], TITLE, 18.0f, cx - wide * 0.5f, low + 5.0f, wide, 22.0f, 0, rgb(TEXT, (Int)(255 * s_there[i])));
			snprintf(key, sizeof(key), "frd_m%d", i);
			s_wide[i] = max(first, text(key, home.friends[i].name, BODY, 13.0f, cx - wide * 0.5f, low + 26.0f, wide, 16.0f, 0, rgb(TEXT, (Int)(255 * s_there[i]))));
		}
	}

	void drawGroup()
	{
		const Bool old = outdated(), locked = searching() || old, open = UAFind_members() < UAFIND_GROUP && !locked;
		const Box code = codeBox();
		text("grp_t", UnicodeString(UA_T(L"\u0413\u0440\u0443\u043f\u0430", L"Group")), TITLE, 21.0f, 980.0f, code.y, 0.0f, code.h, -1, rgb(TEXT), TRUE);
		UnicodeString s;
		s.translate(UAFind_code());
		const Real on = glow("grp_c", open && over(code));
		const Real wide = text("grp_c", s, TITLE, 21.0f, code.x, code.y, code.w, code.h, 1, old ? rgb(0x6a7259) : on > 0.5f ? rgb(TEXT) : rgb(BRIGHT), TRUE);
		text("grp_w", UnicodeString(UA_T(L"\u041a\u043e\u0434", L"Code")), BODY, NOTE, code.x - 40.0f, code.y + 1.0f, code.w + 40.0f - wide - 8.0f, code.h, 1, rgb(MUTED), TRUE);
		char key[16];
		for (Int i = 0; i < UAFind_members(); ++i)
		{
			const UAFindMember& m = UAFind_member(i);
			const Box b = memberBox(i);
			fill(b.x, b.y, b.w, b.h, rgb(0x0a0e08, 190));
			fill(b.x, b.y, 3.0f, b.h, rgb(m.you ? AMBER : 0x4e8af0));
			snprintf(key, sizeof(key), "grp_m%d", i);
			text(key, m.name, STRONG, 15.0f, b.x + 14.0f, b.y, b.w - 100.0f, b.h, -1, rgb(old ? 0x6a7259 : m.you ? BRIGHT : TEXT));
			if (m.lead && UAFind_members() > 1)
				text("grp_l", UnicodeString(UA_T(L"\u0433\u043e\u043b\u043e\u0432\u043d\u0438\u0439", L"leader")), BODY, 13.0f, b.x, b.y, b.w - 12.0f, b.h, 1, rgb(MUTED));
		}
		if (open)
		{
			const Box b = memberBox(UAFind_members());
			const Real warm = glow("grp_i", over(b));
			const Bool copied = s_copied && timeGetTime() - s_copied < 4000;
			fill(b.x, b.y, b.w, b.h, rgb(0x0a0e08, 120 + (Int)(70 * warm)));
			const Color c = rgb(copied || warm > 0.5f ? BRIGHT : TEXT);
			if (!copied)
			{
				fill(b.x + 14.0f, b.y + 16.0f, 11.0f, 2.0f, rgb(AMBER));
				fill(b.x + 18.5f, b.y + 11.5f, 2.0f, 11.0f, rgb(AMBER));
			}
			text("grp_i", UnicodeString(copied ? UA_T(L"\u041a\u043e\u0434 \u0441\u043a\u043e\u043f\u0456\u0439\u043e\u0432\u0430\u043d\u043e", L"The code is copied") : UA_T(L"\u041f\u043e\u043a\u043b\u0438\u043a\u0430\u0442\u0438 \u0434\u0440\u0443\u0433\u0430", L"Invite a friend")), BODY, 14.0f, b.x + (copied ? 14.0f : 34.0f), b.y, b.w - 20.0f, b.h, -1, c);
		}
		if (old)
		{
			const Box b = memberBox(UAFind_members());
			text("grp_old", UAUpdate_why(), BODY, 14.0f, b.x, b.y, b.w, 24.0f, -1, rgb(TEXT), TRUE);
		}
		if (locked)
			return;
		const Box u = underBox();
		if (UAFind_members() > 1)
			text("grp_u", UnicodeString(UA_T(L"\u0412\u0438\u0439\u0442\u0438 \u0437 \u0433\u0440\u0443\u043f\u0438", L"Leave the group")), STRONG, 14.0f, u.x, u.y, u.w, u.h, 1, rgb(glow("grp_u", over(u)) > 0.5f ? BRIGHT : MUTED), TRUE);
		else if (!s_codeOpen)
			text("grp_u", UnicodeString(UA_T(L"\u0423 \u043c\u0435\u043d\u0435 \u0454 \u043a\u043e\u0434 \u0434\u0440\u0443\u0433\u0430", L"I have a friend's code")), STRONG, 14.0f, u.x, u.y, u.w, u.h, 1, rgb(glow("grp_u", over(u)) > 0.5f ? BRIGHT : MUTED), TRUE);
		else
		{
			for (Int i = 0; i < 4; ++i)
			{
				const Box b = signBox(i);
				const Bool next = i == (Int)s_codeText.size();
				fill(b.x, b.y, b.w, b.h, rgb(0x0a0e08, 225));
				fill(b.x, b.y + b.h - 2.0f, b.w, 2.0f, rgb(next ? AMBER : 0x6e7862));
				snprintf(key, sizeof(key), "grp_s%d", i);
				UnicodeString one;
				if (i < (Int)s_codeText.size())
					one.format(L"%c", s_codeText[i]);
				text(key, one, TITLE, 21.0f, b.x, b.y, b.w, b.h, 0, rgb(TEXT));
			}
			const Box j = joinBox();
			const Bool full = s_codeText.size() == 4;
			const Real down = plate(j.x, j.y, j.w, j.h, glow("grp_j", full && over(j)), full ? DARK : SHUT);
			text("grp_j", UnicodeString(UA_T(L"\u0417\u0430\u0439\u0442\u0438", L"Join")), STRONG, 15.0f, j.x, j.y + down, j.w, j.h, 0, rgb(full ? TEXT : 0x6a7259));
		}
	}

	// ------------------------------------------------------------------------------------------------ the command table
	// The new main screen: soldiers at a table with the map, the hangar behind them. Over each his name; what the player wants to
	// tell of himself stands at the upper left as he has put it (UAProfile.h). Everything about a group hangs at the free places
	Bool s_table = FALSE;						// it was drawn in the last picture
	Int s_invite = 0;								// the panel of the free place 1 (left) or 2 (right) is open, 0 = none
	Bool s_free[UADIO_MEN] = { FALSE };		// a place at the table that a friend may take
	const Real TAG = 34.0f, INVITE_W = 292.0f, FRIEND_ROW = 46.0f;
	enum { INVITE_ROWS = 4 };

	Box editBox() { return { LEFT, 644.0f + edge(), 226.0f, 44.0f }; }
	Box freeBox( Int place ) { return place == 1 ? Box{ 176.0f, 236.0f, 166.0f, 44.0f } : Box{ 936.0f, 160.0f, 166.0f, 44.0f }; }
	Box leaveBox() { return { 1080.0f, 76.0f - edge(), 160.0f, 24.0f }; }
	Int inviteRows()
	{
#ifdef UA_BRIDGE
		return UABridge_on() ? min((Int)INVITE_ROWS, max(1, (Int)UABridge_friends().size())) : 0;
#else
		return 0;
#endif
	}
	Box inviteBox()
	{
		const Box f = freeBox(s_invite);
		const Int rows = inviteRows();
		const Real h = 158.0f + (rows ? 32.0f + rows * FRIEND_ROW : 0.0f);
		return { s_invite == 1 ? f.x - 40.0f : f.x + f.w - INVITE_W + 30.0f, min(f.y + f.h + 8.0f, 588.0f - h), INVITE_W, h };
	}
	Box copyBox() { const Box b = inviteBox(); return { b.x + b.w - 128.0f, b.y + 20.0f, 112.0f, 36.0f }; }
	Box friendBox( Int i ) { const Box b = inviteBox(); return { b.x + 10.0f, b.y + 106.0f + i * FRIEND_ROW, b.w - 20.0f, FRIEND_ROW - 4.0f }; }
	Box askBox( Int i ) { const Box b = friendBox(i); return { b.x + b.w - 108.0f, b.y + 5.0f, 102.0f, b.h - 10.0f }; }

	/// the shield of the leader of a group, no word
	void drawShield( Real x, Real y )
	{
		auto stroke = [&]( Real x0, Real y0, Real x1, Real y1, Real thick, Int color ) { TheDisplay->drawLine(left() + px(x + x0), top() + px(y + y0), left() + px(x + x1), top() + px(y + y1), thick * scale(), rgb(color)); };
		for (Int i = 0; i < 9; ++i)			// rows of a shield that grows narrow below
		{
			const Real half = i < 5 ? 7.0f : 7.0f - (i - 4) * 1.55f;
			fill(x + 8.0f - half, y + i * 1.9f, half * 2.0f, 2.1f, rgb(AMBER));
		}
		for (Int i = 0; i < 2; ++i)
		{
			stroke(4.2f, 7.6f + i * 3.8f, 8.0f, 4.4f + i * 3.8f, 1.8f, INK);
			stroke(8.0f, 4.4f + i * 3.8f, 11.8f, 7.6f + i * 3.8f, 1.8f, INK);
		}
	}

	/// over the helmet of a soldier: the shield of the leader, the flag of his army, his name, the line he has chosen
	void drawTag( Int place, const UnicodeString& name, Bool leads, Int army, const UnicodeString& line, Bool own, Real there )
	{
		static Real s_wide[UADIO_MEN] = { 0 };
		Int x = 0, y = 0;
		if (!g_uaDioramaManAt || !g_uaDioramaManAt(place, x, y))
			return;
		const Bool writes = own && s_nameOpen;
		const Real h = line.isEmpty() || writes ? TAG : TAG + 15.0f, w = writes ? 230.0f : max(90.0f, s_wide[place]);
		const Real cx = min(UAPAGE_RIGHT - w * 0.5f, max(LEFT + w * 0.5f, (x - left()) / scale())), x0 = cx - w * 0.5f, y0 = max(74.0f - edge(), (y - top()) / scale() - h - 6.0f);
		const Int alpha = (Int)(255 * there);
		if (own)
			s_nameAt = { x0, y0, w, h };
		fill(x0, y0, w, h, rgb(0x0a0e08, alpha * 190 / 255));
		fill(x0, y0 + h - 2.0f, w, 2.0f, rgb(own ? AMBER : 0x4e8af0, alpha));
		char key[16];
		snprintf(key, sizeof(key), "tag_n%d", place);
		if (writes)
		{
			const Real wide = s_nameText.isEmpty() ? 0.0f : text(key, s_nameText, TITLE, 19.0f, x0 + 12.0f, y0, 0.0f, h - 2.0f, -1, rgb(TEXT));
			if (timeGetTime() % 1000 < 550)
				fill(x0 + 14.0f + wide, y0 + 8.0f, 2.0f, 17.0f, rgb(AMBER));
			text("tag_e", UnicodeString(L"Enter"), BODY, 13.0f, x0, y0, w - 10.0f, h - 2.0f, 1, rgb(MUTED));
			return;
		}
		const Real on = own ? glow("home_name", over(s_nameAt)) : 0.0f;
		Real at = x0 + 12.0f;
		if (leads)
		{
			drawShield(at, y0 + 8.5f);
			at += 23.0f;
		}
		if (flag(UAArmory_faction(army), at, y0 + 7.0f, FALSE, rgb(0xffffff, alpha)))
			at += FLAG_W + 9.0f;
		at += text(key, name, TITLE, 19.0f, at, y0, 0.0f, TAG - 1.0f, -1, rgb(on > 0.5f ? 0xffffff : own ? BRIGHT : TEXT, alpha));
		if (own)
		{
			drawPencil(at + 9.0f, y0 + 5.0f, on > 0.5f);
			at += 32.0f;
		}
		Real wide = at - x0 + 12.0f;
		if (!line.isEmpty())
		{
			snprintf(key, sizeof(key), "tag_l%d", place);
			wide = max(wide, text(key, line, BODY, 13.0f, x0, y0 + TAG - 5.0f, w, 16.0f, 0, rgb(TEXT, alpha)) + 24.0f);
		}
		s_wide[place] = wide;
	}

	/// the figures of his record that he wants to show, in two rows
	void drawWidgets()
	{
		const UAProfile& p = UAProfile_get();
		Int ended = 0;
		for (Int i = 0; i < UAArmory_armies(); ++i)
		{
			Int e = 0, w = 0;
			UASkin_record(UAArmory_faction(i), e, w);
			ended += e;
		}
		if (ended == 0 && !shown())
			return;									// the first battle stands there
		static Real s_wide[UAPROFILE_PLACES] = { 0 };
		Real x = LEFT;
		for (Int i = 0; i < UAPROFILE_PLACES; ++i)
		{
			if (i == UAPROFILE_PLACES / 2)
				x = LEFT;
			if (!p.widgets[i])
				continue;
			char key[16], second[16];
			snprintf(key, sizeof(key), "wid_n%d", i);
			snprintf(second, sizeof(second), "wid_w%d", i);
			const Real y = (i < UAPROFILE_PLACES / 2 || !(p.widgets[0] || p.widgets[1] || p.widgets[2]) ? 74.0f : 134.0f) - edge();
			const Real n = text(key, UAProfile_value(p.widgets[i]), TITLE, 25.0f, x, y, 0.0f, 32.0f, -1, rgb(p.widgets[i] == UAWIDGET_SHARE ? BRIGHT : TEXT), TRUE);
			s_wide[i] = max(n, text(second, UAProfile_name(p.widgets[i]), BODY, NOTE, x, y + 30.0f, 0.0f, 18.0f, -1, rgb(TEXT), TRUE));
			x += max(48.0f, s_wide[i]) + 26.0f;
		}
	}

	void drawInvite()
	{
		const Box b = inviteBox(), c = copyBox();
		panel(b.x, b.y, b.w, b.h, rgb(0x0a0e08, 240));
		text("inv_t", UnicodeString(UA_T(L"\u041a\u043e\u0434 \u0433\u0440\u0443\u043f\u0438", L"Group code")), BODY, 14.0f, b.x + 16.0f, b.y + 12.0f, 0.0f, 20.0f, -1, rgb(TEXT));
		UnicodeString s;
		s.translate(UAFind_code());
		text("inv_c", s, TITLE, 26.0f, b.x + 16.0f, b.y + 32.0f, 0.0f, 32.0f, -1, rgb(BRIGHT));
		const Bool copied = s_copied && timeGetTime() - s_copied < 4000;
		Real down = plate(c.x, c.y, c.w, c.h, glow("inv_k", over(c)));
		text("inv_k", UnicodeString(copied ? UA_T(L"\u0421\u043a\u043e\u043f\u0456\u0439\u043e\u0432\u0430\u043d\u043e", L"Copied") : UA_T(L"\u0421\u043a\u043e\u043f\u0456\u044e\u0432\u0430\u0442\u0438", L"Copy")), STRONG, 14.0f, c.x, c.y + down, c.w, c.h, 0, rgb(copied ? BRIGHT : TEXT));
#ifdef UA_BRIDGE
		if (UABridge_on())
		{
			UABridge_wantFriends();
			const std::vector<UABridgeFriend>& all = UABridge_friends();
			fill(b.x + 16.0f, b.y + 74.0f, b.w - 32.0f, 1.0f, rgb(0x6e7862, 170));
			s.format(UA_T(L"\u0414\u0440\u0443\u0437\u0456 \u0437\u0456 %ls", L"Friends on %ls"), UABridge_service().str());
			text("inv_f", s, BODY, 14.0f, b.x + 16.0f, b.y + 80.0f, 0.0f, 22.0f, -1, rgb(TEXT));
			if (all.empty())
				text("inv_none", UnicodeString(UA_T(L"\u0417\u0430\u0440\u0430\u0437 \u043d\u0456\u043a\u043e\u0433\u043e \u043d\u0435\u043c\u0430\u0454 \u0432 \u043c\u0435\u0440\u0435\u0436\u0456", L"Nobody is online now")), BODY, 14.0f, friendBox(0).x + 6.0f, friendBox(0).y, 0.0f, friendBox(0).h, -1, rgb(MUTED));
			for (Int i = 0; i < inviteRows() && i < (Int)all.size(); ++i)
			{
				const UABridgeFriend& f = all[i];
				const Box r = friendBox(i), a = askBox(i);
				char key[16];
				fill(r.x, r.y, r.w, r.h, rgb(0x1a2016, 220));
				fill(r.x + 8.0f, r.y + 18.0f, 7.0f, 7.0f, rgb(f.state == UABRIDGE_PLAYS ? 0x86c05a : 0x8a9384));
				snprintf(key, sizeof(key), "inv_n%d", i);
				text(key, f.name, STRONG, 14.5f, r.x + 24.0f, r.y + 3.0f, a.x - r.x - 30.0f, 20.0f, -1, rgb(TEXT));
				snprintf(key, sizeof(key), "inv_s%d", i);
				text(key, UnicodeString(f.state == UABRIDGE_PLAYS ? UA_T(L"\u0443 RUBIZH", L"in RUBIZH") : f.state == UABRIDGE_THERE ? UA_T(L"\u0443 \u043c\u0435\u0440\u0435\u0436\u0456", L"online") : UA_T(L"\u043d\u0435 \u0432 \u043c\u0435\u0440\u0435\u0436\u0456", L"offline")), BODY, 12.5f, r.x + 24.0f, r.y + 22.0f, 0.0f, 16.0f, -1, rgb(MUTED));
				snprintf(key, sizeof(key), "inv_a%d", i);
				if (UABridge_invited(f.id))
					text(key, UnicodeString(UA_T(L"\u0417\u0430\u043f\u0440\u043e\u0448\u0435\u043d\u043e", L"Invited")), STRONG, 14.0f, a.x, a.y, a.w, a.h, 0, rgb(0x86c05a));
				else
				{
					down = plate(a.x, a.y, a.w, a.h, glow(key, over(a)));
					text(key, UnicodeString(UA_T(L"\u0417\u0430\u043f\u0440\u043e\u0441\u0438\u0442\u0438", L"Invite")), STRONG, 14.0f, a.x, a.y + down, a.w, a.h, 0, rgb(TEXT));
				}
			}
		}
#endif
		if (UAFind_members() > 1)
			return;
		const Box first = signBox(0), j = joinBox();
		fill(b.x + 16.0f, first.y - 32.0f, b.w - 32.0f, 1.0f, rgb(0x6e7862, 170));
		text("inv_j", UnicodeString(UA_T(L"\u0423 \u043c\u0435\u043d\u0435 \u0454 \u043a\u043e\u0434 \u0434\u0440\u0443\u0433\u0430", L"I have a friend's code")), BODY, 14.0f, b.x + 16.0f, first.y - 26.0f, 0.0f, 22.0f, -1, rgb(TEXT));
		for (Int i = 0; i < 4; ++i)
		{
			const Box q = signBox(i);
			char key[16];
			fill(q.x, q.y, q.w, q.h, rgb(0x1a2016, 225));
			fill(q.x, q.y + q.h - 2.0f, q.w, 2.0f, rgb(s_codeOpen && i == (Int)s_codeText.size() ? AMBER : 0x6e7862));
			snprintf(key, sizeof(key), "grp_s%d", i);
			UnicodeString one;
			if (s_codeOpen && i < (Int)s_codeText.size())
				one.format(L"%c", s_codeText[i]);
			text(key, one, TITLE, 21.0f, q.x, q.y, q.w, q.h, 0, rgb(TEXT));
		}
		const Bool full = s_codeOpen && s_codeText.size() == 4;
		down = plate(j.x, j.y, j.w, j.h, glow("grp_j", full && over(j)), full ? DARK : SHUT);
		text("grp_j", UnicodeString(UA_T(L"\u0417\u0430\u0439\u0442\u0438", L"Join")), STRONG, 15.0f, j.x, j.y + down, j.w, j.h, 0, rgb(full ? TEXT : 0x6a7259));
	}

	/// a free place at the table: a dashed frame that asks for a friend
	void drawFree( Int place )
	{
		const Box b = freeBox(place);
		char key[16];
		snprintf(key, sizeof(key), "free%d", place);
		const Real on = glow(key, over(b) || s_invite == place);
		fill(b.x, b.y, b.w, b.h, rgb(0x0a0e08, 150 + (Int)(70 * on)));
		const Color c = rgb(on > 0.5f ? BRIGHT : MUTED, 200);
		for (Real x = 0.0f; x < b.w; x += 9.0f)
		{
			fill(b.x + x, b.y, min(5.0f, b.w - x), 1.0f, c);
			fill(b.x + x, b.y + b.h - 1.0f, min(5.0f, b.w - x), 1.0f, c);
		}
		for (Real y = 0.0f; y < b.h; y += 9.0f)
		{
			fill(b.x, b.y + y, 1.0f, min(5.0f, b.h - y), c);
			fill(b.x + b.w - 1.0f, b.y + y, 1.0f, min(5.0f, b.h - y), c);
		}
		fill(b.x + 16.0f, b.y + 21.0f, 9.0f, 2.0f, rgb(AMBER));
		fill(b.x + 19.5f, b.y + 17.5f, 2.0f, 9.0f, rgb(AMBER));
		text(key, UnicodeString(UA_T(L"\u0417\u0430\u043f\u0440\u043e\u0441\u0438\u0442\u0438 \u0434\u0440\u0443\u0433\u0430", L"Invite a friend")), STRONG, 15.0f, b.x + 32.0f, b.y, b.w - 40.0f, b.h, 0, rgb(on > 0.5f ? BRIGHT : TEXT));
	}

	void drawTable( const UnicodeString& name, const UAArmoryHome& home, const UnicodeString *friends )
	{
		static Real s_there[UADIO_MEN] = { 0 };
		static UnsignedInt s_then = 0;
		const UnsignedInt now = timeGetTime();
		const Real dt = min(0.1f, (now - s_then) / 1000.0f);
		s_then = now;
		const UAProfile& own = UAProfile_get();
		const Bool together = online() && UAFind_members() > 1, edits = UAProfilePage_isOpen();
		if (s_nameOpen && now - s_nameDrawn > 2000)
			closeName(TRUE);
		s_nameDrawn = now;
		for (Int i = 0; i < UADIO_MEN; ++i)
		{
			Int x = 0, y = 0;
			const Bool here = i == 0 || !friends[i - 1].isEmpty();
			const Bool seen = here && g_uaDioramaManAt && g_uaDioramaManAt(i, x, y);
			s_there[i] = seen ? min(1.0f, s_there[i] + dt / 0.5f) : 0.0f;
			s_free[i] = i > 0 && !here && online() && !searching() && !outdated() && !edits;
			if (!seen || (edits && i == 1))			// the page lies over the friend at the left
				continue;
			if (i == 0)
			{
				drawTag(0, name, together && UAFind_isLeader() || s_testFriends > 0, own.army >= 0 ? own.army : UAArmory_homeArmy(), UAProfile_line(own.line), TRUE, s_there[0]);
				continue;
			}
			Bool leads = FALSE;
			for (Int m = 0; m < UAFind_members(); ++m)
				leads |= UAFind_member(m).lead && !UAFind_member(m).you && UAFind_member(m).name.compare(friends[i - 1]) == 0;
			Int look = 0;
			UAProfile his;
			UAProfile_decode(max(0, home.friends[i - 1].code), look, his);
			drawTag(i, friends[i - 1], leads, his.army, UAProfile_line(his.line), FALSE, s_there[i]);
		}
		if (edits)
		{
			s_invite = 0;
			UAProfilePage_draw();
			return;
		}
		drawWidgets();
		const Box e = editBox();
		const Real down = plate(e.x, e.y, e.w, e.h, glow("home_edit", over(e)));
		text("home_edit", UnicodeString(UA_T(L"\u0420\u0435\u0434\u0430\u0433\u0443\u0432\u0430\u0442\u0438 \u043f\u0440\u043e\u0444\u0456\u043b\u044c", L"Edit profile")), STRONG, 16.0f, e.x + 42.0f, e.y + down, e.w - 52.0f, e.h, 0, rgb(TEXT));
		for (Int i = 0; i < 12; ++i)			// a head and shoulders
		{
			const Real t = (i + 0.5f) / 12.0f, head = sqrtf(max(0.0f, 1.0f - (2.0f * t - 1.0f) * (2.0f * t - 1.0f))) * 4.6f, body = sqrtf(max(0.0f, 1.0f - (1.0f - t) * (1.0f - t))) * 8.0f;
			fill(e.x + 26.0f - head, e.y + down + 12.0f + t * 9.2f, head * 2.0f, 1.0f, rgb(TEXT));
			fill(e.x + 26.0f - body, e.y + down + 23.0f + t * 8.0f, body * 2.0f, 0.9f, rgb(TEXT));
		}
		if (s_invite && !s_free[s_invite])		// he has come, or the search has begun
			s_invite = 0;
		for (Int i = 1; i < UADIO_MEN; ++i)
			if (s_free[i])
				drawFree(i);
		if (s_invite)
			drawInvite();
		if (outdated())
			text("grp_old", UAUpdate_why(), BODY, 14.0f, 840.0f, 76.0f - edge(), 400.0f, 24.0f, 1, rgb(TEXT), TRUE);
		else if (together && !searching())
			text("grp_u", UnicodeString(UA_T(L"\u0412\u0438\u0439\u0442\u0438 \u0437 \u0433\u0440\u0443\u043f\u0438", L"Leave the group")), STRONG, 14.0f, leaveBox().x, leaveBox().y, leaveBox().w, leaveBox().h, 1, rgb(glow("grp_u", over(leaveBox())) > 0.5f ? BRIGHT : TEXT), TRUE);
	}

	void copyCode()
	{
		if (!g_uaClipboardSet || UAFind_code().isEmpty())
			return;
		g_uaClipboardSet(UAFind_code().str());
		s_copied = max(1u, (UnsignedInt)timeGetTime());
	}

	/// TRUE: the press was for something of the table
	Bool pressTable()
	{
		if (UAProfilePage_isOpen())
			return UAProfilePage_press();
		if (over(editBox()))
		{
			click();
			UAProfilePage_open();
			return TRUE;
		}
		for (Int i = 1; i < UADIO_MEN; ++i)
			if (s_free[i] && over(freeBox(i)))
			{
				click();
				s_invite = s_invite == i ? 0 : i;
				s_codeOpen = FALSE;
				return TRUE;
			}
		if (online() && !searching() && !outdated() && UAFind_members() > 1 && over(leaveBox()))
		{
			click();
			UAFind_leave();
			return TRUE;
		}
		if (!s_invite)
			return FALSE;
		if (!over(inviteBox()))
		{
			s_invite = 0;
			s_codeOpen = FALSE;
			return UAFront_rowAt() == UAFRONT_NOTHING;
		}
		if (over(copyBox()))
		{
			click();
			copyCode();
		}
		else if (UAFind_members() <= 1 && s_codeOpen && over(joinBox()))
		{
			click(s_codeText.size() != 4);
			joinFriend();
		}
		else if (UAFind_members() <= 1 && !s_codeOpen && over({ signBox(0).x, signBox(0).y, 256.0f, ROW }))
		{
			click();
			openCode();
		}
#ifdef UA_BRIDGE
		else if (UABridge_on())
			for (Int i = 0; i < inviteRows() && i < (Int)UABridge_friends().size(); ++i)
				if (over(askBox(i)) && !UABridge_invited(UABridge_friends()[i].id))
				{
					click();
					UABridge_invite(UABridge_friends()[i].id);
				}
#endif
		return TRUE;
	}

	/// the modes stand over the golden button; while it searches, the time stands there
	void drawSearch()
	{
		const Bool old = outdated();
		UAFindButton_draw(44.0f);
		if (searching() && !old)
			return;
		char key[16];
		for (Int m = 1; m <= UAFIND_MODES; ++m)
		{
			const Box b = modeBox(m);
			const Bool fits = UAFind_modeFits(m) && !old, taken = fits && UAFind_mode(m);
			snprintf(key, sizeof(key), "home_f%d", m);
			const Real on = glow(key, fits && over(b));
			fill(b.x, b.y, b.w, b.h, rgb(taken ? 0x2b3225 : 0x0a0e08, 200 + (Int)(40 * on)));
			if (taken)
				fill(b.x, b.y + b.h - 3.0f, b.w, 3.0f, rgb(AMBER));
			UnicodeString s;
			s.format(UA_T(L"%d \u043d\u0430 %d", L"%d on %d"), m, m);
			text(key, s, STRONG, 15.0f, b.x, b.y, b.w, b.h, 0, !fits ? rgb(0x6a7259) : on > 0.5f ? rgb(BRIGHT) : taken ? rgb(TEXT) : rgb(MUTED));
		}
	}

	/// the machine in the hall: its name, its paint and the way to another one
	void drawMachine( const UAArmoryHome& home, Bool on )
	{
		const Box b = machineBox();
		const Real light = glow("home_tank", on);
		text("home_tank1", home.name, TITLE, 24.0f, b.x, b.y, 0.0f, 30.0f, -1, rgb(TEXT), TRUE);
		Real x = b.x;
		if (const Int look = UASkin_chosen(home.faction))
		{
			UnicodeString s;
			s.format(UA_T(L"\u0421\u043a\u0456\u043d \u00ab%ls\u00bb", L"Skin: %ls"), UASkin_name(home.faction, look).str());
			x += text("home_tank2", s, BODY, 14.0f, x, b.y + 30.0f, 0.0f, 20.0f, -1, rgb(MUTED), TRUE) + 14.0f;
		}
		text("home_tank3", UnicodeString(UA_T(L"\u0417\u043c\u0456\u043d\u0438\u0442\u0438", L"Change")), STRONG, 14.0f, x, b.y + 30.0f, 0.0f, 20.0f, -1, light > 0.5f ? rgb(TEXT) : rgb(BRIGHT), TRUE);
	}
}

static Int s_testScene = 0;
static Bool s_hall = FALSE;						// the hall stands behind the main screen
static Int s_hallMissed = 0;				// rounds of the menu since then: one slow picture is not a player who has left
static UnsignedInt s_hallAt = 0;			// when it was drawn last; its pictures go once the player has left it

void (*g_uaClipboardSet)( const char *text ) = nullptr;
AsciiString (*g_uaClipboardGet)() = nullptr;

Bool UAFront_writes() { return s_nameOpen && timeGetTime() - s_nameDrawn < 2000; }

void UAFront_text( UnsignedInt sign )
{
	// Latin and Cyrillic letters, digits and signs; without those that separate the players in the message of a room
	if (sign < 32 || (sign >= 127 && sign < 0xc0) || sign >= 0x0530 || (sign < 127 && strchr(",:;=/\"\\", (Int)sign)))
		return;
	if (s_nameText.getLength() < NAME_SIGNS && !(sign == ' ' && s_nameText.isEmpty()))
		s_nameText.concat((WideChar)sign);
}

Bool UAFront_press()
{
	if (UAFront_has() && !s_testScene)
	{
		if (s_table && UAProfilePage_isOpen())
			return UAProfilePage_press();
		if (s_nameOpen)
		{
			if (!over(nameBox()))
				closeName(TRUE);
			return TRUE;
		}
		if (over(nameBox()))
		{
			click();
			s_codeOpen = FALSE;
			s_nameOpen = TRUE;
			s_nameText = UAFront_name();
			s_nameText.truncateTo(NAME_SIGNS);
			return TRUE;
		}
		if (s_table && pressTable())
			return TRUE;
	}
	const Bool wrote = s_codeOpen;
	if ((!online() && !outdated()) || !UAFront_has())
		return s_codeOpen = FALSE;
	const Bool locked = searching() || outdated();
	if (UAFindButton_press())
	{
		s_codeOpen = FALSE;
		return TRUE;
	}
	if (locked)
		return s_codeOpen = FALSE;
	for (Int m = 1; m <= UAFIND_MODES; ++m)
		if (over(modeBox(m)))
		{
			click(!UAFind_modeFits(m));
			if (UAFind_modeFits(m))
				UAFind_toggleMode(m);
			return TRUE;
		}
	if (s_table)
		return FALSE;
	if (UAFind_members() < UAFIND_GROUP && (over(codeBox()) || over(memberBox(UAFind_members()))))
	{
		click();
		if (g_uaClipboardSet && !UAFind_code().isEmpty())
		{
			g_uaClipboardSet(UAFind_code().str());
			s_copied = max(1u, (UnsignedInt)timeGetTime());
		}
		return TRUE;
	}
	if (s_codeOpen && over(joinBox()))
	{
		click(s_codeText.size() != 4);
		joinFriend();
		return TRUE;
	}
	if (!s_codeOpen && over(underBox()))
	{
		click();
		if (UAFind_members() > 1)
			UAFind_leave();
		else
			openCode();
		return TRUE;
	}
	if (s_codeOpen && over({ signBox(0).x, signBox(0).y, 144.0f, ROW }))
		return TRUE;
	s_codeOpen = FALSE;
	return wrote && UAFront_rowAt() == UAFRONT_NOTHING;			// a press beside it only closes the field
}

/// by the place of the key, so the Ukrainian layout writes the same signs
Bool UAFront_key( UnsignedByte key, Bool down )
{
	if (s_table && !UAFront_writes() && !UAArmory_isOpen() && UAFront_page() != 0 && s_hallAt && timeGetTime() - s_hallAt < 500 && UAProfilePage_key(key, down))
		return TRUE;
	if (UAFront_writes())				// the letters come as text, UAFront_text()
	{
		if (!down)
			return key != KEY_ESC;
		if (key == KEY_ESC || key == KEY_ENTER || key == KEY_KPENTER)
			closeName(key != KEY_ESC);
		else if (key == KEY_BACKSPACE && !s_nameText.isEmpty())
			s_nameText.removeLastChar();
		return TRUE;
	}
	if (!s_codeOpen || !online() || timeGetTime() - s_onlineDrawn > 500 || UAFront_page() == 0)
		return FALSE;
	static const struct { Int key; char sign; } SIGNS[] = {
		{ KEY_A, 'A' }, { KEY_B, 'B' }, { KEY_C, 'C' }, { KEY_D, 'D' }, { KEY_E, 'E' }, { KEY_F, 'F' }, { KEY_G, 'G' }, { KEY_H, 'H' }, { KEY_J, 'J' }, { KEY_K, 'K' }, { KEY_L, 'L' },
		{ KEY_M, 'M' }, { KEY_N, 'N' }, { KEY_P, 'P' }, { KEY_Q, 'Q' }, { KEY_R, 'R' }, { KEY_S, 'S' }, { KEY_T, 'T' }, { KEY_U, 'U' }, { KEY_V, 'V' }, { KEY_W, 'W' }, { KEY_X, 'X' }, { KEY_Y, 'Y' },
		{ KEY_Z, 'Z' }, { KEY_2, '2' }, { KEY_3, '3' }, { KEY_4, '4' }, { KEY_5, '5' }, { KEY_6, '6' }, { KEY_7, '7' }, { KEY_8, '8' }, { KEY_9, '9' } };
	static Int s_held = KEY_NONE;			// a key that stays down writes once
	if (!down)
	{
		s_held = KEY_NONE;
		return key != KEY_ESC;
	}
	if (key == s_held && key != KEY_BACKSPACE)
		return TRUE;
	s_held = key;
	if (key == KEY_ESC)
		s_codeOpen = FALSE;
	else if (key == KEY_ENTER)
		joinFriend();
	else if (key == KEY_BACKSPACE)
	{
		if (!s_codeText.empty())
			s_codeText.pop_back();
	}
	else if (s_codeText.size() < 4)
		for (const auto& s : SIGNS)
			if (s.key == key)
				s_codeText += s.sign;
	return TRUE;
}

Bool UAFront_keepsHall() { return s_hallAt != 0; }

void UAFront_test( Int scene )
{
	if (scene >= 10)						// 11, 12: friends come to the table
		s_testFriends = scene - 10;
	else
		s_testScene = scene;
}

Bool UAFront_has()
{
	return TheMappedImageCollection && picture("UA_FRow") && UAMoment_menuHas(TRUE, 1) && UAMoment_menuHas(FALSE, 1);
}

Int UAFront_battle() { return UAHistory_all().empty() ? -1 : 0; }

Bool UAFront_drawBar( UAFrontEntry open, Bool inside )
{
	if (!TheShell || !TheShell->isShellActive() || !TheGameLogic || (TheGameLogic->isInGame() && !TheGameLogic->isInShellGame()) || !TheMappedImageCollection || !picture("UA_FRow"))
		return FALSE;
	s_open = open;
	s_inside = inside;
	const UAFrontEntry at = barAt();
	drawRow(at < 0 ? open : at, open);
	return TRUE;
}

UAFrontEntry UAFront_takeEntry()
{
	const UAFrontEntry was = s_taken;
	s_taken = UAFRONT_NOTHING;
	return was;
}

void UAFront_stay()
{
	s_homeSince = 0;
	s_goal = UAFRONT_NOTHING;
	s_homeWaits = FALSE;
}

UAFrontEntry UAFront_rowAt()
{
	for (const Entry& e : ENTRIES)
		if (isOver(kitX(e.from), fromTop(0.0f), kitX(e.to - e.from), 50.0f))
			return e.entry;
	return UAFRONT_NOTHING;
}

UAFrontEntry UAFront_at( const UnicodeString& again )
{
	const UAFrontEntry entry = UAFront_rowAt();
	if (entry != UAFRONT_NOTHING)
		return entry;
	if (s_table && UAProfilePage_isOpen())
		return UAFRONT_NOTHING;
	if (over(playBox()))
		return online() || outdated() ? UAFRONT_NOTHING : UAFRONT_PLAY;		// UAFront_press() has it
	if (!again.isEmpty() && over(againBox()))
		return UAFRONT_AGAIN;
	if (s_hall && !s_table && over(machineBox()))
		return UAFRONT_MACHINE;
	if (!s_table && shown() && over(battleBox()))
		return UAFRONT_TABLE;
	if (hasTraining() && !(s_table && shown()) && over(UAMission_count() > 0 || shown() ? trainingBox() : battleBox()))
		return UAMission_count() > 0 ? UAFRONT_GUIDE : UAFRONT_HINTS;
	return UAFRONT_NOTHING;
}

/// what stood behind the menu before the hall: the end of the last battle, or the field at dawn. Without the hall it still does
static void drawScene( const UABattle *b )
{
	const UABattleRow *me = b ? own(*b) : nullptr;
	Int side = me && b->rubizh && me->side == 1 && UAMoment_menuHas(b->won > 0, 2) ? 2 : 1;
	Bool won = b && b->won > 0;
	if (s_testScene > 0)
	{
		won = s_testScene <= 2;
		side = s_testScene % 2 ? 1 : 2;
	}
	else if (!b || b->won == 0)
	{
		if (!UAScene_draw(UASCENE_DAWN))
			TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), GameMakeColor(14, 18, 12, 255));
		return;
	}
	UAMoment_menu(won, side, UAScene_calm());
}

/// one number of the server: the paint of his machine, and with a newer server his soldier too
static void putFriend( UAArmoryFriend& f, Int number )
{
	f.company = TRUE;
	f.look = number & 7;
	f.code = UAFind_lookMax() > 999 ? number : -1;
}

void UAFront_draw( const UnicodeString& again, const UnicodeString& name )
{
	UAFind_use();
	const UAFrontEntry at = UAFront_at(again);
	const UABattle *b = shown();
	UAArmoryHome home;
	// everybody keeps his place in the hall; the server names the group in any order
	static UnicodeString friends[UAARMORY_FRIENDS];
	Bool company = FALSE, placed[UAFIND_GROUP] = { FALSE };
	for (Int i = 0; i < UAARMORY_FRIENDS; ++i)
	{
		Int found = -1;
		for (Int m = 0; online() && !friends[i].isEmpty() && m < UAFind_members() && m < UAFIND_GROUP && found < 0; ++m)
			if (!placed[m] && !UAFind_member(m).you && UAFind_member(m).name.compare(friends[i]) == 0)
				found = m;
		if (found < 0)
			friends[i].clear();
		else
		{
			placed[found] = TRUE;
			home.friends[i].machine = UAFind_member(found).machine;
			putFriend(home.friends[i], UAFind_member(found).look);
		}
	}
	for (Int m = 0; online() && m < UAFind_members() && m < UAFIND_GROUP; ++m)			// the new ones take what is free
		for (Int i = 0; i < UAARMORY_FRIENDS && !placed[m] && !UAFind_member(m).you; ++i)
			if (friends[i].isEmpty())
			{
				placed[m] = TRUE;
				friends[i] = UAFind_member(m).name;
				home.friends[i].machine = UAFind_member(m).machine;
				putFriend(home.friends[i], UAFind_member(m).look);
			}
	for (Int i = 0; i < min(s_testFriends, (Int)UAARMORY_FRIENDS); ++i)
	{
		friends[i] = UnicodeString(i ? L"Oleh" : L"Taras");
		putFriend(home.friends[i], 0);
		home.friends[i].code = i ? UAPOSE_FREE << 7 | 3 << 13 : 1 << 3 | UAPOSE_BACK << 7 | 2 << 13;
		if (s_testFriends > UAARMORY_FRIENDS)			// 13, 14, 15: the other armies by twos
			home.friends[i].code = (2 * (s_testFriends - UAARMORY_FRIENDS) + i) << 3 | (i ? UAPOSE_BACK : UAPOSE_TABLE) << 7 | 7 << 9 | (4 + i) << 13;
	}
	for (const UAArmoryFriend& f : home.friends)
		company |= !f.machine.isEmpty();
	static UnsignedInt s_came[UAARMORY_FRIENDS] = { 0 };
	static UnicodeString s_cameName[UAARMORY_FRIENDS];
	for (Int i = 0; i < UAARMORY_FRIENDS; ++i)
	{
		if (s_cameName[i].compare(friends[i]) != 0)
		{
			s_cameName[i] = friends[i];
			s_came[i] = timeGetTime();
		}
		home.friends[i].fresh = timeGetTime() - s_came[i] < 12000;
	}
	s_hall = s_testScene == 0 && !UAArmory_isOpen() && UAArmory_drawHome(home);
	// while the machine is being read the hall is dark; without a hall that ever comes the old scene stands there
	static UnsignedInt s_waits = 0;
	const UnsignedInt now = max(1u, (UnsignedInt)timeGetTime());
	if (s_hall)
		s_waits = 0;
	else if (!s_waits)
		s_waits = now;
	if (!s_hall && !home.name.isEmpty() && now - s_waits < 5000)
	{
		s_hall = TRUE;
		TheDisplay->drawFillRect(0, 0, TheDisplay->getWidth(), TheDisplay->getHeight(), rgb(UADIORAMA_DARK));
	}
	s_hallMissed = 0;
	if (s_hall)
		s_hallAt = now;
	else
		drawScene(b);
	s_table = s_atTable = s_hall && UAArmory_hasTable();
	const Bool edits = s_table && UAProfilePage_isOpen();
	s_codeAt = { 0.0f, 0.0f, 0.0f, 0.0f };
	if (s_table)
	{
		if (s_invite)
			s_codeAt = { inviteBox().x + 16.0f, inviteBox().y + inviteBox().h - ROW - 14.0f, 260.0f, ROW };
		UAScene_veil(edits ? 0.90f : 0.45f, edits ? 0.46f : 0.30f);
	}
	else
		drawShade();
	if (online() && !s_table)				// the group stands at the right
		UAScene_veil(company ? 0.36f : 0.66f, 0.34f, TRUE);		// the first friend parks there
	drawRow(at);

	if (s_table)
		drawTable(name, home, friends);
	else
	{
		drawProfile(name);
		if (b)
			drawLast(*b, at == UAFRONT_TABLE);
	}
	if (hasTraining() && !edits && !(s_table && (b || home.friends[0].company)))		// his soldier stands there
		drawTraining(at == UAFRONT_HINTS || (at == UAFRONT_GUIDE && UAFront_rowAt() != UAFRONT_GUIDE));
	if (s_hall)
	{
		if (!s_table)
		{
			drawMachine(home, at == UAFRONT_MACHINE);
			drawFriends(home, friends);
		}
		if (!home.machine.isEmpty())
			UAFind_setMachine(home.machine, s_table ? UAProfile_code(home.look, UAArmory_homeArmy()) : home.look);
	}

	if (edits)
	{
		s_onlineDrawn = 0;
		return;
	}
	if (!again.isEmpty())
	{
		const Box a = againBox();
		const Real down = plate(a.x, a.y, a.w, a.h, glow("home_again", at == UAFRONT_AGAIN));
		text("home_again1", UnicodeString(b && b->won < 0 ? UA_T(L"\u0420\u0435\u0432\u0430\u043d\u0448", L"Rematch") : UA_T(L"\u0429\u0435 \u0440\u0430\u0437", L"Once more")), TITLE, 17.0f, a.x, a.y + 6.0f + down, a.w, 22.0f, 0, rgb(TEXT), TRUE);
		text("home_again2", UnicodeString(UA_T(L"\u0442\u0456 \u0441\u0430\u043c\u0456 \u0430\u0440\u043c\u0456\u0457", L"the same armies")), BODY, NOTE, a.x, a.y + 28.0f + down, a.w, 18.0f, 0, rgb(MUTED));
	}
	if (online())
	{
		s_onlineDrawn = now;
		if (!s_table)
			drawGroup();
		drawSearch();
		return;
	}
	if (outdated())
	{
		UAFindButton_draw(0.0f);
		return;
	}
	const Box p = playBox();
	const Real down = plate(p.x, p.y, p.w, p.h, glow("home_play", at == UAFRONT_PLAY), GOLD);
	mainText("home_play", UnicodeString(UA_T(L"\u0423 \u0431\u0456\u0439", L"Battle")), p.x, p.y + down, p.w, p.h, rgb(INK));
}

Bool UAFront_barMouse( GameWindowMessage msg )
{
	if (UAFindStrip_mouse(msg, searchBelow()))
		return TRUE;
	if (msg == GWM_LEFT_DOWN)
		return (s_barHeld = barAt()) != UAFRONT_NOTHING;
	if (msg != GWM_LEFT_UP || s_barHeld == UAFRONT_NOTHING)
		return FALSE;
	const UAFrontEntry held = s_barHeld;
	s_barHeld = UAFRONT_NOTHING;
	if (barAt() != held || s_homeSince || (held == s_open && !canLeave()))
		return TRUE;
	click();
	if (held == UAFRONT_SETTINGS && settingsOpen())
	{
		UAOptionsPage_back();
		return TRUE;
	}
	s_goal = held == UAFRONT_HOME ? UAFRONT_NOTHING : held;
	const WindowLayout *page = TheShell ? TheShell->top() : nullptr;
	if (page && strstr(page->getFilename().str(), "LanGameOptions") && !settingsOpen())
		MessageBoxYesNo(UnicodeString(UA_T(L"\u0412\u0418\u0419\u0422\u0418 \u0417 \u041a\u0406\u041c\u041d\u0410\u0422\u0418?", L"LEAVE THE ROOM?")),
			UnicodeString(UA_T(L"\u041a\u0456\u043c\u043d\u0430\u0442\u0430 \u0433\u043e\u0441\u043f\u043e\u0434\u0430\u0440\u044f \u0437\u0430\u043a\u0440\u0438\u0454\u0442\u044c\u0441\u044f \u0434\u043b\u044f \u0432\u0441\u0456\u0445.", L"If it is yours, it closes for everybody.")), goHome, nullptr);
	else
		goHome();
	return TRUE;
}

void UAFront_go( UAFrontEntry entry )
{
	if (s_homeSince)
		return;
	s_goal = entry;
	goHome();
}

Bool UAFront_isGoing() { return s_homeSince != 0; }

void UAFront_update()
{
	UAFindPage_update();
	if (s_barSeen > 0)
		--s_barSeen;
	if (s_hallAt && !UAArmory_isOpen() && ++s_hallMissed > 3 && timeGetTime() - s_hallAt > 1500)
	{
		s_hallAt = 0;
		UAArmory_leaveHome();
	}
	if (!s_homeSince || !TheShell || !TheWindowManager)
		return;
	const UnsignedInt now = timeGetTime();
	const WindowLayout *page = TheShell->top();
	const Bool set = settingsOpen();
	s_homeWaits = set && UAOptionsPage_asks();
	if (s_homeWaits)
	{
		s_homeSince = max(1u, now);
		return;
	}
	if (!TheShell->isShellActive() || !page || asked() || now - s_homeSince > 6000)
	{
		UAFront_stay();					// something wants an answer first, or a page does not close: it stays where it is
		return;
	}
	if (TheShell->uaIsChanging() || (page == s_homeFrom && now - s_homeStep < 1500))
		return;
	if (UAGuide_key(KEY_ESC) || UAArmory_key(KEY_ESC) || UAMenu_key(KEY_ESC))
		return;
	if (!set && strstr(page->getFilename().str(), "MainMenu"))
	{
		if (s_goal != UAFRONT_NOTHING && !g_uaMenuOverlay)
			return;								// it is being made
		s_taken = s_goal;
		UAFront_stay();
		if (s_taken != UAFRONT_NOTHING)
			TheWindowManager->winSendInputMsg(g_uaMenuOverlay, GWM_LEFT_UP, 0, 0);
		s_taken = UAFRONT_NOTHING;
		return;
	}
	if (set)						// closes what is open there, then asks or closes
	{
		UAOptionsPage_back();
		return;
	}
	s_homeFrom = page;		// each page is left once and then gets the time it needs
	s_homeStep = now;
	TheShell->uaEscape();
}

static UnsignedInt s_leaving = 0;		// an entry was taken and its screen is not there yet
static Int s_leavingAsked = 0;				// once a picture: on a slow computer the time alone is over before the screen can come

void UAFront_leave()
{
	s_leaving = max(1u, (UnsignedInt)timeGetTime());
	s_leavingAsked = 0;
}

Bool UAFront_isLeaving()
{
	const WindowLayout *settings = TheShell ? TheShell->getOptionsLayout(FALSE) : nullptr;
	if (s_leaving && ((timeGetTime() - s_leaving > 400 && ++s_leavingAsked > 8) || !TheShell || !TheShell->top() || !strstr(TheShell->top()->getFilename().str(), "MainMenu") || (settings && !settings->isHidden())))
		s_leaving = 0;
	return s_leaving != 0 || (s_homeSince != 0 && !s_homeWaits);		// the pages between are not shown
}

UnsignedInt UAFront_page()
{
	if (!TheShell || !TheShell->isShellActive() || !TheShell->top() || !UAStyle_on() || !TheGameLogic || (TheGameLogic->isInGame() && !TheGameLogic->isInShellGame()))
		return 0;
	const WindowLayout *settings = TheShell->getOptionsLayout(FALSE);
	const UnsignedInt page = (UnsignedInt)((size_t)TheShell->top() >> 4) * 16u;
	return page + (settings && !settings->isHidden() ? 1 : 0) + (UAMenu_isOpen() ? 2 : 0) + (UAArmory_isOpen() ? 4 : 0) + (UAGuide_isOpen() ? 8 : 0);
}
