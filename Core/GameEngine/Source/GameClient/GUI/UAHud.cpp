// UA build: our own in-game interface.
//
// The stock control bar keeps working underneath: its windows, contexts and commands are the same, they only move
// to new places on plates drawn from our pictures (UA_H*, built by tools/front/hud.py together with UAHudLayout.h).
// New parts: the round defence button beside the minimap, health and name of the selection, and the shop panel.
// The shop shows the drones, nets and jammers of the command set UA_ShopPanelCommandSet and the goods of UAShop.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/UACamera.h"

#include "Common/Energy.h"
#include "Common/MessageStream.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/OptionPreferences.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/UADigAim.h"
#include "GameClient/UATacticsAim.h"
#include "GameLogic/UATactics.h"
#include "GameClient/UAMoney.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAGuide.h"
#include "GameClient/UALang.h"
#include "GameClient/UASound.h"
#include "GameClient/UAUnits.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/Eva.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Mouse.h"
#include "GameClient/UABars.h"
#include "GameClient/UAHits.h"
#include "GameClient/UAEffects.h"
#include "GameClient/UAHud.h"
#include "GameClient/UACounter.h"
#include "GameClient/UAPortrait.h"
#include "GameClient/UAWeather.h"
#include "GameClient/UATip.h"
#include "GameLogic/UASuperReset.h"
#include "GameClient/UAHudLayout.h"
#include "GameClient/UAScenes.h"
#include "GameClient/UASkin.h"
#include "GameClient/UABorders.h"
#include "GameClient/UAPanelOrder.h"
#include "GameClient/UAPlaceReach.h"
#include "GameClient/UAStrikes.h"
#include "GameClient/UAReport.h"
#include "GameClient/UAWatch.h"
#include "GameClient/Shell.h"
#include "GameClient/UAReplayBar.h"
#include "GameNetwork/UAReturn.h"
#include "GameClient/UASandboxBar.h"
#include "GameClient/UASettings.h"
#include "GameClient/UATablet.h"
#include "GameClient/UASignal.h"
#include "GameClient/UATalk.h"
#include "GameClient/UAStyle.h"
#include "GameClient/View.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/UABlackout.h"
#include "GameLogic/UACoalition.h"
#include "GameLogic/UACage.h"
#include "GameLogic/UAEscort.h"
#include "GameLogic/UADroneShot.h"
#include "GameLogic/UAJammer.h"
#include "GameLogic/UASalvo.h"
#include "GameLogic/UAField.h"
#include "GameLogic/UAShop.h"
#include "GameLogic/UAGun.h"
#include "GameLogic/UAOrders.h"
#include "GameLogic/UAPontoon.h"
#include "GameLogic/UACards.h"
#include "GameLogic/UAExp.h"
#include "GameLogic/UAInfantry.h"
#include "GameLogic/UALevels.h"
#include "GameLogic/UAStrong.h"
#include "GameLogic/Weapon.h"

namespace
{
	enum { SHOP_ITEMS = 4, SHOP_TILES = 25, AF_ROWS = 7, AF_TILES = 4, AF_COLUMNS = 3 };
	const char *SHOP_OBJECT = "UA_RubizhHoldBeacon";
	const char *SHOP_SET = "UA_ShopPanelCommandSet";
	const char *GLYPH_BUTTON = "Command_UAHudHoldLine";
	const char *PRIZE_BUTTON = "Command_UAPanelSuperReset";
	const char *NIGHT_BUTTON = "Command_UAHudBlackout";

	enum { TIP_ROWS = 12 };		///< numbers in one hint
	enum { TXT_GLYPH, TXT_HEALTH, TXT_DAMAGE, TXT_BELOW = TXT_DAMAGE + 3, TXT_CHANGE = TXT_BELOW + 3, TXT_NAME = TXT_CHANGE + 6, TXT_POWER, TXT_SHOP, TXT_SHOP_TITLE, TXT_SHOP_FIRST, TXT_LABEL, TXT_LABEL_WORDS,
		TXT_SHOP_TIP, TXT_SHOP_TIP2, TXT_SHOP_NEED, TXT_GOOD_FOR, TXT_ITEM, TXT_ITEM2 = TXT_ITEM + SHOP_TILES, TXT_PRICE = TXT_ITEM2 + SHOP_TILES, TXT_AF_TAG = TXT_PRICE + SHOP_TILES, TXT_AF_TAG2, TXT_AF_TITLE, TXT_AF_STATE,
		TXT_AF_HEAD1, TXT_AF_HEAD2, TXT_AF_NOTE, TXT_AF_HP, TXT_AF_HIT, TXT_PRIZE, TXT_NIGHT, TXT_TABLET, TXT_NIGHT_NAME, TXT_NIGHT_WORDS, TXT_NIGHT_STATE, TXT_TIP_NAME, TXT_TIP_KEY, TXT_TIP_COST, TXT_AF_PRIZE, TXT_AF_GUARD = TXT_AF_PRIZE + AF_TILES,
		TXT_ST_BUTTON = TXT_AF_GUARD + AF_ROWS * AF_COLUMNS, TXT_ST_TITLE, TXT_ST_MARK, TXT_ST_HEAD, TXT_ST_STRIKE, TXT_ST_ASK, TXT_ST_ASK2,
		TXT_ST_FRIEND, TXT_ST_ITEM = TXT_ST_FRIEND + UACOALITION_FRIENDS, TXT_WATCH = TXT_ST_ITEM + UACOALITION_ITEMS, TXT_WATCH_HEAD = TXT_WATCH + 17, TXT_WATCH_NOTE, TXT_WATCH_WEST, TXT_WATCH_EAST,
		TXT_THING, TXT_THING_OWNER, TXT_THING_HEAD, TXT_THING_ANSWER, TXT_ROW = TXT_THING_ANSWER + 3, TXT_ROW_VALUE = TXT_ROW + TIP_ROWS,
		TXT_ES_NAME = TXT_ROW_VALUE + TIP_ROWS, TXT_ES_ITEM, TXT_ES_WHO = TXT_ES_ITEM + UAESCORT_KINDS, TXT_ES_COST = TXT_ES_WHO + 2 * UAESCORT_KINDS, TXT_LV_NUMBER = TXT_ES_COST + 2 * UAESCORT_KINDS, TXT_LV_TITLE, TXT_LV_NOTE, TXT_LV_LATER, TXT_LV_STEP, TXT_LV_NAME = TXT_LV_STEP + UALEVELS_CROWN, TXT_LV_TAG = TXT_LV_NAME + UALEVELS_CARDS,
		TXT_LV_WAIT = TXT_LV_TAG + UALEVELS_CARDS, TXT_AIM_WHY = TXT_LV_WAIT + UALEVELS_CARDS, TXT_CURSOR_WORD, TXT_BACK, TXT_CMD_KEY, TXT_COUNT = TXT_CMD_KEY + UAPANEL_PLACES };

	DisplayString *s_text[TXT_COUNT] = {};
	GameWindow *s_master = nullptr, *s_glyph = nullptr, *s_shopButton = nullptr, *s_shop = nullptr;
	GameWindow *s_items[SHOP_ITEMS] = {};
	const CommandButton *s_itemCommand[SHOP_ITEMS] = {};
	Int s_masterY = 0;
	GameWindow *s_night = nullptr, *s_tablet = nullptr;
	GameWindow *s_signWindow = nullptr;	///< the upgrades under the portrait
	GameWindow *s_slots = nullptr;		///< drones for a machine: the two places under the portrait; they are sold on a page of the shop
	DisplayString *s_tipText = nullptr;		///< the long part of a description
	UnicodeString s_tipName, s_tipKey, s_tipCost;
	DisplayString *s_tipNeed = nullptr;		///< what is missing for it, in a colour of its own
	UATipRows s_tipRows, s_shopTipRows;		///< the numbers under the words
	// the airfield: sign over the island, panel, slot of the prize
	GameWindow *s_fieldTag = nullptr, *s_field = nullptr, *s_fieldClose = nullptr, *s_prize = nullptr, *s_prizeButton = nullptr;
	UnsignedInt s_prizeSince = 0;
	GameWindow *s_staffButton = nullptr, *s_staff = nullptr;		// help between friends
	GameWindow *s_level = nullptr, *s_choice = nullptr, *s_cards = nullptr, *s_called = nullptr, *s_report = nullptr;		///< levels of the armies; what the player has called in
	enum { AIM_NOTHING, AIM_MARK, AIM_STRIKE, AIM_MINES, AIM_REPAIR, AIM_SMOKE, AIM_STRONG, AIM_PONTOON, AIM_ORDER, AIM_CARD, AIM_DIG, AIM_TOURNIQUET, AIM_DRONEGUN, AIM_JAMGUN, AIM_ASSAULT };
	Int s_aimGood = -1;										///< which good, with AIM_STRONG, AIM_ORDER and AIM_CARD
	Int s_aim = AIM_NOTHING;							///< the next click on the map says where: of the staff or of the shop
	Int s_shopTip = -1;										///< place in the shop under the mouse
	UnicodeString s_shopTipName, s_shopTipCost, s_shopTipWords, s_shopTipNeed;		///< the last: why it cannot be had now, in red
	DisplayString *s_shopTipText = nullptr;
	UAThingTip s_thing;											///< words about a thing on the map
	DisplayString *s_thingWords = nullptr;

	// the first place of the windows that show a context (observer, construction and so on)
	struct Kept { GameWindow *window; Int x, y, w, h; GameFont *font; };
	std::vector<Kept> s_kept;
	std::vector<GameWindow *> s_replayHid;		///< windows that a replay has no use for

	const Color AMBER = GameMakeColor(236, 184, 78, 255), LIGHT = GameMakeColor(228, 230, 212, 255);
	const Color DIM = GameMakeColor(140, 148, 120, 255), GREEN = GameMakeColor(140, 214, 104, 255), SHADE = GameMakeColor(0, 0, 0, 210);
	const Color CARVED = GameMakeColor(44, 30, 8, 255);		///< letters cut into gold

	GameWindow *named( const char *name )
	{
		AsciiString full; full.format("ControlBar.wnd:%s", name);
		return TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(full));
	}

	const Image *picture( const char *name )
	{
		return TheMappedImageCollection ? TheMappedImageCollection->findImageByName(name) : nullptr;
	}

	Int hudX( Real x )
	{
		const Real k = UAHud_barScale(), w = (Real)TheDisplay->getWidth();
		if (x < 480.0f)
			return (Int)(x * k + 0.5f);
		if (x > 1500.0f)
			return (Int)(w - (1920.0f - x) * k + 0.5f);
		return (Int)(w * 0.5f + (x - 960.0f) * k + 0.5f);
	}

	Int hudY( Real y )
	{
		return (Int)(TheDisplay->getHeight() - (1080.0f - y) * UAHud_barScale() + 0.5f);
	}

	// while the bar slides in or out its plates and texts move with it
	Int slide()
	{
		if (!s_master)
			return 0;
		Int x, y;
		s_master->winGetScreenPosition(&x, &y);
		return y - s_masterY;
	}

	IRegion2D area( const UAHudRect& r, Bool moving = TRUE, Real lift = 0.0f )
	{
		IRegion2D out;
		const Int dy = moving ? slide() : 0;
		out.lo.x = hudX(r.x0); out.lo.y = hudY(r.y0 - lift) + dy;
		out.hi.x = hudX(r.x1); out.hi.y = hudY(r.y1 - lift) + dy;
		return out;
	}

	Bool mouseIn( const IRegion2D& r )
	{
		if (!TheMouse || !TheMouse->getMouseStatus())
			return FALSE;
		const ICoord2D &m = TheMouse->getMouseStatus()->pos;
		return m.x >= r.lo.x && m.x < r.hi.x && m.y >= r.lo.y && m.y < r.hi.y;
	}

	void place( GameWindow *window, const IRegion2D& r )
	{
		if (!window)
			return;
		Int px = 0, py = 0;
		if (window->winGetParent())
			window->winGetParent()->winGetScreenPosition(&px, &py);
		window->winSetPosition(r.lo.x - px, r.lo.y - py);
		window->winSetSize(r.hi.x - r.lo.x, r.hi.y - r.lo.y);
	}

	void place( const char *name, const UAHudRect& r ) { place(named(name), area(r)); }

	/// the letters of the menu: narrow and heavy for headings, plain ones for the rest
	GameFont *font( Real px, Bool bold )
	{
		const Int points = (Int)(0.82f * UAHud_letters(px) + 0.5f);
		return TheWindowManager->winFindFont(bold && px >= 17 ? "UAOswald" : bold ? "UAInterBold" : "UAInter", points < 7 ? 7 : points, FALSE);
	}

	DisplayString *text( Int slot, GameFont *f, const UnicodeString& t )
	{
		if (!s_text[slot])
			s_text[slot] = TheDisplayStringManager->newDisplayString();
		DisplayString *d = s_text[slot];
		if (d->getFont() != f)
			d->setFont(f);
		if (d->getText().compare(t) != 0)
			d->setText(t);
		return d;
	}

	/// one line in the middle of a place; a line that is too long gets smaller letters, then loses its end
	void centred( Int slot, const IRegion2D& r, Real px, Bool bold, const UnicodeString& t, Color c, Color shade = SHADE, Bool left = FALSE )
	{
		const Int w = r.hi.x - r.lo.x;
		static UnicodeString s_fits[TXT_COUNT];
		static Int s_room[TXT_COUNT] = {};
		static Real s_asked[TXT_COUNT] = {}, s_letters[TXT_COUNT] = {};
		if (s_fits[slot].compare(t) != 0 || s_room[slot] != w || s_asked[slot] != px)
		{
			s_fits[slot] = t; s_room[slot] = w; s_asked[slot] = s_letters[slot] = px;
			while (text(slot, font(s_letters[slot], bold), t)->getWidth() > w - 4 && s_letters[slot] - 1.0f >= 0.78f * px)
				s_letters[slot] -= 1.0f;		// smaller letters first
		}
		DisplayString *d = text(slot, font(s_letters[slot], bold), t);
		static UnicodeString s_long[TXT_COUNT], s_short[TXT_COUNT];
		static Int s_width[TXT_COUNT] = {};
		if (d->getWidth() > w - 4 && t.getLength() > 3)
		{
			if (s_long[slot].compare(t) != 0 || s_width[slot] != w)
			{
				Int n = t.getLength();
				UnicodeString cut = t;
				while (n > 2 && d->getWidth() > w - 4)
				{
					--n;
					cut.format(L"%.*ls.", n, t.str());
					d->setText(cut);
				}
				s_long[slot] = t; s_short[slot] = cut; s_width[slot] = w;
			}
			d->setText(s_short[slot]);
		}
		Int tw, th;
		d->getSize(&tw, &th);
		d->draw(left ? r.lo.x : (r.lo.x + r.hi.x - tw) / 2, (r.lo.y + r.hi.y - th) / 2, c, shade);
	}

	/// the numbers of a hint: sign and number, three in a line where they fit; returns the height. Only one hint is open at a time.
	Int tipRows( const UATipRows& rows, Int x, Int y, Int w, Bool draw )
	{
		enum { COLUMNS = 3 };
		const Real k = UAHud_barScale();
		const Int line = (Int)(24 * k), gap = (Int)(7 * k), column = w / COLUMNS;
		Int height = 0, used = COLUMNS;
		for (Int i = 0; i < (Int)rows.size() && i < TIP_ROWS; ++i)
		{
			Int size = 0;
			const Image *sign = UATip_sign(rows[i].sign, (Int)(20 * k + 0.5f), &size);
			DisplayString *label = !sign || rows[i].said ? text(TXT_ROW + i, font(13, FALSE), rows[i].label) : nullptr, *value = text(TXT_ROW_VALUE + i, font(15, TRUE), rows[i].value);
			const Int lead = sign ? size + (Int)(5 * k) : 0, lw = label ? label->getWidth() + gap : 0, need = lead + lw + value->getWidth() + gap;
			const Int columns = rows[i].wide ? COLUMNS : min((Int)COLUMNS, (need + column - 1) / column);
			if (used + columns > COLUMNS)
			{
				used = 0;
				height += line;
			}
			if (draw)
			{
				const Int cx = x + used * column, cy = y + height - line;
				Int tw, h;
				if (sign)
					TheDisplay->drawImage(sign, cx, cy + (line - size) / 2, cx + size, cy + (line - size) / 2 + size, GameMakeColor(206, 206, 180, 255));
				if (label)
				{
					label->getSize(&tw, &h);
					label->draw(cx + lead, cy + (line - h) / 2, GameMakeColor(182, 186, 166, 255), SHADE);
				}
				value->getSize(&tw, &h);
				value->draw(cx + lead + lw, cy + (line - h) / 2, GameMakeColor(255, 226, 160, 255), SHADE);
			}
			used += columns;
		}
		return height;
	}

	const Real PANEL_EDGE = 9.0f, PANEL_CUT = 11.5f;		// UA_HPanel: its dark window begins 9 inside the edge and has its corners cut, see key() in tools/front/hud.py
	const Real CELL_CUT = 4.5f;		// corners of a picture in a window of the metal, whose own corners are cut by 6

	/// while it lives, everything that is drawn loses the corners of this place, so that it fits a frame with cut corners
	struct Cut
	{
		Cut( const IRegion2D& r, Real cut ) { TheDisplay->uaCutCorners(r, cut); }
		~Cut() { const IRegion2D none = { { 0, 0 }, { 0, 0 } }; TheDisplay->uaCutCorners(none, 0.0f); }
	};

	void drawPicture( const char *name, const IRegion2D& r )
	{
		const Image *image = picture(name);
		if (image)
			TheDisplay->drawImage(UAHud_square(image, r.hi.x - r.lo.x, r.hi.y - r.lo.y), r.lo.x, r.lo.y, r.hi.x, r.hi.y);
	}

	/// a sign with its clear edge: the picture is larger than the sign by 5 on each side
	void drawSign( const char *name, Real cx, Real cy, Real side )
	{
		if (const Image *image = picture(name))
		{
			const Int half = (Int)((side * 0.5f + 5.0f) * UAHud_barScale() + 0.5f);
			TheDisplay->drawImage(image, (Int)cx - half, (Int)cy - half, (Int)cx + half, (Int)cy + half);
		}
	}

	/// a whole button of metal, its shadow lies in a clear edge of 8 round the place
	void drawKey( const char *name, const IRegion2D& r )
	{
		const Int edge = (Int)(8 * UAHud_barScale() + 0.5f);
		if (const Image *image = picture(name))
			TheDisplay->drawImage(image, r.lo.x - edge, r.lo.y - edge, r.hi.x + edge, r.hi.y + edge);
	}

	/// a gauge of short segments with a light upper edge
	void gauge( const IRegion2D& r, Real part, Int red, Int green, Int blue, Int segments, Real trail = 0.0f )
	{
		const Int pad = max(1, (Int)(2 * UAHud_barScale()));
		const Int x0 = r.lo.x + pad, y0 = r.lo.y + pad, w = r.hi.x - r.lo.x - 2 * pad, h = r.hi.y - r.lo.y - 2 * pad;
		if (part <= 0.0f || w <= 0 || h <= 0)
			return;
		if (part > 1.0f)
			part = 1.0f;
		const IRegion2D inside = { { x0, y0 }, { x0 + w, y0 + h } };
		const Cut cut(inside, CELL_CUT * UAHud_barScale());
		const Int full = (Int)(w * part + 0.5f), gap = max(1, (Int)UAHud_barScale());
		TheDisplay->drawFillRect(x0, y0, full, h, GameMakeColor(red * 3 / 4, green * 3 / 4, blue * 3 / 4, 255));
		TheDisplay->drawFillRect(x0, y0, full, max(1, h * 45 / 100), GameMakeColor(red, green, blue, 255));
		TheDisplay->drawFillRect(x0, y0 + max(1, h / 8), full, max(1, h / 8), GameMakeColor(min(255, red + 70), min(255, green + 60), min(255, blue + 60), 255));
		const Int lost = min(w, (Int)(w * trail + 0.5f)) - full;		// what the last hits took
		if (lost > 0)
		{
			TheDisplay->drawFillRect(x0 + full, y0, lost, h, GameMakeColor(134, 139, 131, 255));
			TheDisplay->drawFillRect(x0 + full, y0, lost, max(1, h * 45 / 100), GameMakeColor(UABARS_TRAIL >> 16, (UABARS_TRAIL >> 8) & 255, UABARS_TRAIL & 255, 255));
		}
		for (Int i = 1; i < segments; ++i)
		{
			const Int x = x0 + w * i / segments;
			if (x < x0 + full)
				TheDisplay->drawFillRect(x, y0, gap, h, GameMakeColor(12, 16, 10, 170));
		}
	}

	/// a line round a place whose corners are cut off, cut pixels along each edge
	void outline( const IRegion2D& r, Int cut, Real width, Color colour )
	{
		if (cut <= 0)
		{
			TheDisplay->drawOpenRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, width, colour);
			return;
		}
		const ICoord2D at[8] =
		{
			{ r.lo.x + cut, r.lo.y }, { r.hi.x - cut, r.lo.y }, { r.hi.x, r.lo.y + cut }, { r.hi.x, r.hi.y - cut },
			{ r.hi.x - cut, r.hi.y }, { r.lo.x + cut, r.hi.y }, { r.lo.x, r.hi.y - cut }, { r.lo.x, r.lo.y + cut }
		};
		for (Int i = 0; i < 8; ++i)
			TheDisplay->drawLine(at[i].x, at[i].y, at[(i + 1) % 8].x, at[(i + 1) % 8].y, width, colour);
	}

	void glow( const IRegion2D& r, Int cut = 0 )
	{
		TheDisplay->uaCutCorners(r, (Real)cut);
		TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor(255, 200, 90, 46));
		TheDisplay->uaCutCorners(r, 0.0f);
		outline(r, cut, UAHud_barScale() > 1.5f ? 2.0f : 1.0f, GameMakeColor(255, 206, 110, 255));
	}

	/// name of the thing under the mouse, on a small plate above it
	/// the hint of a place, above it: one line alone, or the first line as the head of the plate and the words below it. paint 0 = olive
	/// Buttons beside the panel do not show their key all the time (Kubeek, 29 Dec 2026), only the words under the mouse name it
	void addKey( UnicodeString& about, const UnicodeString& key )
	{
		if (key.isEmpty())
			return;
		about.concat(UA_T(L"\n\u041a\u043b\u0430\u0432\u0456\u0448\u0430: ", L"\nKey: "));
		about.concat(key);
	}
	void addKey( UnicodeString& about, UASideKey which )
	{
		const Int key = UASettings_sideKey(which);
		if (key != KEY_NONE)
			addKey(about, UASettings_groupKeyName(key, FALSE));
	}
	UnicodeString strikeKey( Int nth )
	{
		UnicodeString key;
		if (nth >= 0 && nth < 9)
			key.format(L"Alt + %d", nth + 1);
		return key;
	}

	void label( const IRegion2D& r, const wchar_t *what, Color paint = 0 )
	{
		const Real k = UAHud_barScale();
		const Int pad = (Int)(12 * k + 0.5f), low = (Int)(7 * k + 0.5f), wide = (Int)TheDisplay->getWidth();
		const wchar_t *more = wcschr(what, L'\n');
		UnicodeString name;
		for (const wchar_t *c = what; *c && c != more; ++c)
			name.concat(*c);
		DisplayString *title = text(TXT_LABEL, font(more ? 16 : 14, TRUE), name), *words = more ? text(TXT_LABEL_WORDS, font(14, FALSE), UnicodeString(more + 1)) : nullptr;
		Int tw, th, ww = 0, wh = 0;
		title->getSize(&tw, &th);
		if (words)
		{
			words->setWordWrap((Int)(430 * k));
			words->getSize(&ww, &wh);
		}
		const Int head = words ? th + 2 * low : 0, w = max(tw, ww) + 2 * pad, h = words ? head + wh + 2 * pad : th + 2 * low, gap = (Int)(7 * k + 0.5f);
		IRegion2D all;
		all.lo.x = max(2, min((r.lo.x + r.hi.x - w) / 2, wide - w - 2));
		all.lo.y = r.lo.y - h - gap >= 2 ? r.lo.y - h - gap : r.hi.y + gap;
		all.hi.x = all.lo.x + w;
		all.hi.y = all.lo.y + h;
		UAHud_hintPlate(all, head, paint ? paint : UAHud_hintPaint(0));
		title->draw(all.lo.x + pad, all.lo.y + low, GameMakeColor(255, 255, 255, 255), SHADE);
		if (words)
			words->draw(all.lo.x + pad, all.lo.y + head + pad, GameMakeColor(239, 236, 226, 255), SHADE);
	}

	// what the top bar wants to say about the thing under the mouse; drawn over everything else
	UnicodeString s_hint;
	Color s_hintColour = 0;
	Bool s_hinted = FALSE;		///< a hint of the bar stands on the screen: none for the thing under the bar
	IRegion2D s_hintArea;

	/// how much of the damage of this kind armour and net stop, in percent. What only passes (smoke, a mark, the glyph) is not in it
	Int stopped( const Object *obj, DamageType type )
	{
		const BodyModuleInterface *body = obj->getBodyModule();
		return body ? 100 - (Int)(UACage_damage(obj, body->uaArmourOnly(type, 100.0f)) + 0.5f) : 0;
	}

	const DamageType ARMOR_KINDS[] =
	{
		DAMAGE_SMALL_ARMS, DAMAGE_ARMOR_PIERCING, DAMAGE_INFANTRY_MISSILE,
		DAMAGE_EXPLOSION, DAMAGE_FLAME, DAMAGE_POISON,
	};
	enum { ARMOR_MAIN = 4 };	// the first four make the short number on the health bar

	/// own = without the net of the shop
	Int armorOf( const Object *obj, Bool own = FALSE )
	{
		const Real more = own ? 100.0f / UACage_damage(obj, 100.0f) : 1.0f;
		Int sum = 0;
		for (Int i = 0; i < ARMOR_MAIN; ++i)
			sum += max(0, 100 - (Int)((100 - stopped(obj, ARMOR_KINDS[i])) * more + 0.5f));
		return sum / ARMOR_MAIN;
	}

	/// what passing effects add to the armour or take from it, in percent of a hit
	Int armorMore( const Object *obj )
	{
		if (!obj->getBodyModule())
			return 0;
		Real through = 0.0f;
		for (Int i = 0; i < ARMOR_MAIN; ++i)
			through += (100 - stopped(obj, ARMOR_KINDS[i])) / (Real)ARMOR_MAIN;
		const Real more = through * (1.0f - UAEffects_taken(obj));
		return (Int)(more + (more < 0.0f ? -0.5f : 0.5f));
	}

	/// damage of one shot with all bonuses, 0 = no such weapon
	Int damageOf( const Object *obj, Int slot, const wchar_t **name = nullptr, Int *range = nullptr )
	{
		const Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)slot);
		const wchar_t *kind = w ? UATip_damageName(w->getDamageType()) : nullptr;
		if (!kind)
			return 0;
		if (name) *name = kind;
		if (range) *range = (Int)(w->getAttackRange(obj) + 0.5f);
		return (Int)(w->getPrimaryDamage(obj) * UAExp_hitShare(obj) * UAInfantry_hitShare(obj) + 0.5f);
	}

	UnicodeString damageText( const Object *obj )
	{
		UnicodeString t, line;
		for (Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot)
		{
			const wchar_t *name = L"";
			Int range = 0;
			const Int damage = damageOf(obj, slot, &name, &range);
			if (damage <= 0)
				continue;
			line.format(UA_T(L"\u0428\u043a\u043e\u0434\u0430 \u0437\u0430 \u043f\u043e\u0441\u0442\u0440\u0456\u043b: %d (%ls), \u0434\u0430\u043b\u044c\u043d\u0456\u0441\u0442\u044c %d\n", L"Damage per shot: %d (%ls), range %d\n"), damage, name, range);
			t.concat(line);
			const UAShotChange change = UAEffects_shot(obj, obj->getWeaponInWeaponSlot((WeaponSlotType)slot));
			if (change.more == -change.normal)
				t.concat(UA_T(L"\u0417\u0430\u0440\u0430\u0437 \u043d\u0435 \u0441\u0442\u0440\u0456\u043b\u044f\u0454\n", L"Cannot fire now\n"));
			else if (change.more)
			{
				line.format(UA_T(L"\u0415\u0444\u0435\u043a\u0442\u0438: %+d \u0434\u043e \u0448\u043a\u043e\u0434\u0438\n", L"Effects: %+d damage\n"), change.more);
				t.concat(line);
			}
			if (change.rate)
			{
				line.format(UA_T(L"\u0427\u0430\u0441\u0442\u043e\u0442\u0430 \u0432\u043e\u0433\u043d\u044e \u0437\u0430\u0440\u0430\u0437: %+d%%\n", L"Rate of fire now: %+d%%\n"), change.rate);
				t.concat(line);
			}
		}
		return t;
	}

	UnicodeString armorText( const Object *obj )
	{
		UnicodeString t, line;
		t.concat(UA_T(L"\u0411\u0440\u043e\u043d\u044f \u0433\u0430\u0441\u0438\u0442\u044c: ", L"Armour stops: "));
		for (Int i = 0; i < (Int)ARRAY_SIZE(ARMOR_KINDS); ++i)
		{
			line.format(i ? L", %ls %d%%" : L"%ls %d%%", UATip_damageName(ARMOR_KINDS[i]), stopped(obj, ARMOR_KINDS[i]));
			t.concat(line);
		}
		if (UABars_shields(obj) & UASHIELD_NET)
		{
			line.format(UA_T(L"\n\u0421\u0456\u0442\u043a\u0430, \u043b\u0438\u0448\u0438\u043b\u043e\u0441\u044c %d%%: \u043d\u0430 \u0442\u0440\u0435\u0442\u0438\u043d\u0443 \u043c\u0435\u043d\u0448\u0435 \u0448\u043a\u043e\u0434\u0438 \u0432\u0456\u0434 \u0443\u0441\u044c\u043e\u0433\u043e, \u0445\u0456\u0434 \u043d\u0430 10%% \u043f\u043e\u0432\u0456\u043b\u044c\u043d\u0456\u0448\u0438\u0439. \u0423 \u0431\u0440\u043e\u043d\u0456 \u0432\u0436\u0435 \u0432\u0440\u0430\u0445\u043e\u0432\u0430\u043d\u043e", L"\nNet, %d%% left: a third less damage from everything, 10%% slower. Already counted in the armour"), max(1, (Int)(100 * obj->uaCageLeft() + 0.5f)));
			t.concat(line);
		}
		if (const Int more = armorMore(obj))
		{
			line.format(UA_T(L"\n\u0415\u0444\u0435\u043a\u0442\u0438 \u0437\u0430\u0440\u0430\u0437: %+d%% \u0434\u043e \u0431\u0440\u043e\u043d\u0456", L"\nEffects now: %+d%% armour"), more);
			t.concat(line);
		}
		return t;
	}

	UnicodeString missText( const Object *obj )
	{
		UnicodeString t;
		if (UABars_shields(obj) & UASHIELD_JAMMER)
			t.format(UA_T(L"\u0420\u0415\u0411: \u0437\u0431\u0438\u0432\u0430\u0454 \u0437 \u043a\u0443\u0440\u0441\u0443 %d%% \u0434\u0440\u043e\u043d\u0456\u0432 FPV \u0456 %d%% \u0431\u0456\u043b\u044c\u0448\u0438\u0445", L"Jammer: throws off %d%% of FPV drones and %d%% of the larger ones"), UAJAMMER_STRONG, UAJAMMER_WEAK);
		return t;
	}

	/// what the portrait does under the mouse, a line of a hint
	UnicodeString faceText( Bool stands )
	{
		UnicodeString t(UA_T(L"\n\u041f\u043e\u0434\u0432\u0456\u0439\u043d\u0438\u0439 \u043d\u0430\u0442\u0438\u0441\u043a: \u043f\u043e\u043a\u0430\u0437\u0430\u0442\u0438 \u043d\u0430 \u043a\u0430\u0440\u0442\u0456", L"\nDouble-click: show on the map"));
		if (!stands)
			t.concat(UA_T(L"\n\u0423\u0442\u0440\u0438\u043c\u0443\u0439\u0442\u0435: \u043a\u0430\u043c\u0435\u0440\u0430 \u0457\u0434\u0435 \u0441\u043b\u0456\u0434\u043e\u043c", L"\nHold: the camera follows"));
		return t;
	}

	UnicodeString statsText( const Object *obj )
	{
		UnicodeString t = damageText(obj);
		t.concat(armorText(obj));
		const UnicodeString miss = missText(obj);
		if (!miss.isEmpty())
		{
			t.concat(L"\n");
			t.concat(miss);
		}
		return t;
	}

	Int s_numbersEnd = 0;					///< right end of the numbers where they stand above the panel, the signs of the effects begin after it
	UnsignedInt s_numbersMs = 0;

	/// damage, armour and the chance to be missed: a small plate at the left of the portrait, only the lines that this unit has
	void drawNumbers( const Object *obj )
	{
		struct Line { const char *sign; UnicodeString value, below, words; Color color, belowColor; Bool net; UnicodeString change[2]; Bool worse[2]; Int changes; Real light; Bool better; };
		Line lines[5];
		for (Line& l : lines)
		{
			l.net = FALSE;
			l.changes = 0;
			l.light = 0.0f;
			l.better = TRUE;
		}
		// what a passing effect adds or takes stands in green or red behind the normal number
		auto change = []( Line& l, const wchar_t *form, Int more )
		{
			l.change[l.changes].format(form, more);
			l.worse[l.changes++] = more < 0;
		};
		Int n = 0, damage = 0;
		UAShotChange shot = { 0, 0, 0 };
		for (Int slot = 0; slot < WEAPONSLOT_COUNT && damage <= 0; ++slot)
			if ((damage = damageOf(obj, slot)) > 0)
				shot = UAEffects_shot(obj, obj->getWeaponInWeaponSlot((WeaponSlotType)slot));
		if (damage > 0)
		{
			Line& l = lines[n++];
			l.sign = "UA_HStDamage";
			const UAPulse p = UAHits_pulse(0, obj, shot.normal, shot.more ? shot.more : shot.rate);
			l.light = p.light; l.better = p.better;
			l.value.format(L"%d", p.value);
			if (shot.more)
				change(l, L"%+d", shot.more);
			if (shot.rate)
				change(l, shot.more ? L"%+d%%" : UA_T(L"%+d%% \u0442\u0435\u043c\u043f", L"%+d%% rate"), shot.rate);
			l.below = UnicodeString(UA_T(L"\u0448\u043a\u043e\u0434\u0430", L"damage"));
			l.words = UnicodeString(UA_T(L"\u0428\u043a\u043e\u0434\u0430\n", L"Damage\n"));
			l.words.concat(damageText(obj));
			l.words.trimEnd();
			l.color = GameMakeColor(255, 214, 132, 255); l.belowColor = LIGHT;
		}
		const Int shields = UABars_shields(obj), all = armorOf(obj), own = shields & UASHIELD_NET ? armorOf(obj, TRUE) : all, more = armorMore(obj);
		if (all > 0 || more)
		{
			Line& l = lines[n++];
			l.sign = "UA_HStArmour";
			const UAPulse p = UAHits_pulse(1, obj, own, all - own + more);
			l.light = p.light; l.better = p.better;
			l.value.format(L"%d%%", p.value);
			l.below = UnicodeString(UA_T(L"\u0431\u0440\u043e\u043d\u044f", L"armour"));
			l.color = GameMakeColor(172, 210, 255, 255); l.belowColor = LIGHT;
			if (shields & UASHIELD_NET)
			{
				l.below.format(L"+%d%%", all - own);
				l.belowColor = GameMakeColor(214, 226, 233, 255);
				l.net = TRUE;
			}
			if (more)
				change(l, L"%+d", more);
			l.words = UnicodeString(UA_T(L"\u0411\u0440\u043e\u043d\u044f\n", L"Armour\n"));
			l.words.concat(armorText(obj));
		}
		if (shields & UASHIELD_JAMMER)
		{
			Line& l = lines[n++];
			l.sign = "UA_HStMissed";
			l.value.format(L"%d%%", UAJAMMER_STRONG);
			l.below = UnicodeString(UA_T(L"\u0432\u0456\u0434 FPV", L"vs FPV"));
			l.words = UnicodeString(UA_T(L"\u0428\u0430\u043d\u0441, \u0449\u043e \u043f\u0440\u043e\u043c\u0430\u0436\u0443\u0442\u044c\n", L"Chance to be missed\n"));
			l.words.concat(missText(obj));
			l.color = GameMakeColor(143, 208, 255, 255); l.belowColor = LIGHT;
		}
		if (const Int gun = UADroneShot_gun(obj->getID()))
		{
			Line& l = lines[n++];
			l.sign = "UA_HStMissed";
			l.value.format(L"%d%%", UADroneShot_percent(gun));
			l.below = UnicodeString(UA_T(L"\u043f\u043e FPV", L"at FPV"));
			l.words = UnicodeString(gun == UADRONESHOT_JAMGUN ? UA_T(L"\u0420\u0415\u0411-\u0440\u0443\u0448\u043d\u0438\u0446\u044f\n\u0428\u0430\u043d\u0441 \u0437\u0430\u0433\u043b\u0443\u0448\u0438\u0442\u0438 FPV. \u0414\u0440\u043e\u043d \u043f\u0430\u0434\u0430\u0454 \u0439 \u0432\u0438\u0431\u0443\u0445\u0430\u0454 \u0442\u0430\u043c, \u0434\u0435 \u0432\u043f\u0430\u0432", L"Jammer rifle\nChance to jam an FPV drone. It falls and blows up where it lands") : UA_T(L"\u0420\u0443\u0448\u043d\u0438\u0446\u044f \u043f\u0440\u043e\u0442\u0438 \u0434\u0440\u043e\u043d\u0456\u0432\n\u0428\u0430\u043d\u0441 \u0437\u0431\u0438\u0442\u0438 FPV, \u0449\u043e \u043f\u0456\u0434\u043b\u0456\u0442\u0430\u0454 \u0431\u043b\u0438\u0437\u044c\u043a\u043e", L"Anti-drone gun\nChance to bring down an FPV drone that comes close"));
			l.color = GameMakeColor(143, 208, 255, 255); l.belowColor = LIGHT;
		}
		if (!n)
			return;
		// measured from the portrait: a wide screen moves the plan of the left corner away from the middle
		const Real k = UAHud_barScale();
		const IRegion2D portrait = area(UAR_Portrait);
		const Int high = (Int)(45 * k + 0.5f), rim = (Int)(9 * k + 0.5f);
		IRegion2D plate;
		plate.hi.x = portrait.lo.x - (Int)(19 * k); plate.lo.x = plate.hi.x - (Int)(142 * k);
		const Int in = (Int)(12 * k + 0.5f), cell = (Int)(118 * k);
		plate.lo.y = portrait.lo.y - rim; plate.hi.y = plate.lo.y + 2 * rim + n * high;
		// a large bar leaves no room between the plates: then the lines lie side by side above the panel, or they would cover the shield and the night
		const Bool above = plate.lo.x < area(UAR_ArtLeft).hi.x;
		if (above)
		{
			plate.lo.x = area(UAR_ArtCentre).lo.x + (Int)(28 * k); plate.hi.x = plate.lo.x + 2 * in + n * cell;
			plate.hi.y = area(UAR_Effects).hi.y - (UAUnits_needs(plate.hi.x) ? (Int)(82 * k) : 0); plate.lo.y = plate.hi.y - 2 * rim - high;
			s_numbersEnd = plate.hi.x;
			s_numbersMs = timeGetTime();
		}
		UAHud_plate("UA_HPanel", plate);
		UAUnits_block(plate);
		for (Int i = 0; i < n; ++i)
		{
			const Line& l = lines[i];
			IRegion2D r;
			r.lo.x = plate.lo.x + in + (above ? i * cell : 0); r.hi.x = above ? r.lo.x + cell : plate.hi.x - in;
			r.lo.y = plate.lo.y + rim + (above ? 0 : i * high); r.hi.y = r.lo.y + high;
			if (i && above)
				TheDisplay->drawFillRect(r.lo.x - 1, r.lo.y + (Int)(4 * k), 1, high - (Int)(8 * k), GameMakeColor(96, 100, 90, 150));
			else if (i)
				TheDisplay->drawFillRect(r.lo.x + (Int)(4 * k), r.lo.y, r.hi.x - r.lo.x - (Int)(8 * k), 1, GameMakeColor(96, 100, 90, 150));
			const Int size = (Int)(34 * k + 0.5f), y = (r.lo.y + r.hi.y - size) / 2;
			if (const Image *sign = picture(l.sign))
				TheDisplay->drawImage(sign, r.lo.x, y, r.lo.x + size, y + size, l.color);
			// what has just changed lights up for a moment, green when it is for the better
			const Color good = GameMakeColor(142, 226, 98, 255), bad = GameMakeColor(255, 112, 84, 255);
			if (l.light > 0.0f)
			{
				const Int a = (Int)(74 * l.light * l.light);
				TheDisplay->drawFillRect(r.lo.x + (Int)(2 * k), r.lo.y + (Int)(2 * k), r.hi.x - r.lo.x - (Int)(4 * k), high - (Int)(4 * k), l.better ? GameMakeColor(126, 214, 84, a) : GameMakeColor(255, 88, 58, a));
			}
			auto lit = [&l]( Color c ) -> Color
			{
				UnsignedByte cr, cg, cb, ca;
				GameGetColorComponents(c, &cr, &cg, &cb, &ca);
				auto to = [&l]( Int from, Int white ) { return (Int)(from + (white - from) * 0.85f * l.light + 0.5f); };
				return GameMakeColor(to(cr, 255), to(cg, 255), to(cb, 255), ca);
			};
			IRegion2D words = r;
			words.lo.x += size; words.hi.y = r.lo.y + (r.hi.y - r.lo.y) * 55 / 100;
			// the number and, right behind it, what passes adds or takes: "42% +15"
			const Bool beside = l.changes && l.change[0].getLength() <= 5;		// "+20% rate" is too long for it
			if (beside)
			{
				const Int room = words.hi.x - words.lo.x, space = (Int)(3 * k + 0.5f);
				Int first = min(text(TXT_DAMAGE + i, font(21, TRUE), l.value)->getWidth() + 5, room * 6 / 10);
				Int second = min(text(TXT_CHANGE + 2 * i, font(15, TRUE), l.change[0])->getWidth() + 5, room - first - space);
				IRegion2D part = words;
				part.lo.x = words.lo.x + (room - first - space - second) / 2; part.hi.x = part.lo.x + first;
				centred(TXT_DAMAGE + i, part, 21, TRUE, l.value, lit(l.color));
				part.lo.x = part.hi.x + space; part.hi.x = part.lo.x + second;
				part.lo.y += (Int)(2 * k);
				centred(TXT_CHANGE + 2 * i, part, 15, TRUE, l.change[0], lit(l.worse[0] ? bad : good));
			}
			else
				centred(TXT_DAMAGE + i, words, 21, TRUE, l.value, lit(l.color));
			words.lo.y = r.lo.y + (r.hi.y - r.lo.y) * 62 / 100 - (Int)(3 * k); words.hi.y = r.hi.y - (Int)(2 * k);
			if (l.net)										// what the net adds, with its sign
			{
				const Int net = max(7, (Int)(12 * k + 0.5f));
				UABars_shieldSign(UASHIELD_NET, words.lo.x + (Int)(12 * k), (words.lo.y + words.hi.y - net) / 2, net);
				words.lo.x += (Int)(12 * k) + net;
			}
			if (l.changes > (beside ? 1 : 0))				// another change stands where the word was
				centred(TXT_CHANGE + 2 * i + 1, words, 13, TRUE, l.change[beside ? 1 : 0], l.worse[beside ? 1 : 0] ? bad : good);
			else
				centred(TXT_BELOW + i, words, 12, l.net, l.below, l.belowColor);
			if (mouseIn(r))
			{
				s_hint = l.words;
				s_hintColour = 0;
				s_hintArea = plate;				// above the plate, or it hides the numbers
			}
		}
	}

	/// what was bought for good, the row under the portrait: the pictures are windows of the bar, here are their hints and the look at what is new
	UAUpgradeSign s_signs[UASHOP_SIGNS];
	Int s_signCount = 0;
	ObjectID s_signsOf = INVALID_ID;

	void drawUpgrades( const Object *obj )
	{
		Int& s_count = s_signCount;
		ObjectID& s_of = s_signsOf;
		static UnsignedInt s_ms = 0;
		const Drawable *draw = obj->getDrawable();
		if (!draw || draw->getStealthLook() == STEALTHLOOK_DISGUISED_ENEMY)
			return;
		const UnsignedInt ms = timeGetTime();
		if (s_of != obj->getID() || ms - s_ms >= 300)
		{
			UAUpgradeSign now[UASHOP_SIGNS];
			const Int count = max(0, UAShop_signs(obj, obj->getTemplate(), obj->getControllingPlayer(), now));
			Bool same = s_of == obj->getID() && count == s_count;
			for (Int i = 0; same && i < count; ++i)
				same = now[i].has == s_signs[i].has && now[i].good == s_signs[i].good && now[i].upgrade == s_signs[i].upgrade;
			if (!same && s_of == obj->getID() && TheControlBar)
				TheControlBar->markUIDirty();
			std::copy(now, now + count, s_signs);
			s_count = count;
			s_of = obj->getID();
			s_ms = ms;
		}
		const Real k = UAHud_barScale();
		for (Int i = 0; i < s_count; ++i)
		{
			if (!TheControlBar || !TheControlBar->uaUpgradeShown(i))
				continue;
			// what it has for good glows steel blue, without a clock: green, red and gold are for what passes. The rest is dim
			IRegion2D r = area(UAR_Upgrade[i]);
			const Int cut = (Int)(5 * k + 0.5f);
			if (s_signs[i].has)
				outline(r, cut, max(1.5f, 2.4f * k), GameMakeColor(150, 200, 255, 255));
			else
			{
				TheDisplay->uaCutCorners(r, (Real)cut);
				TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor(8, 10, 8, 130));
				TheDisplay->uaCutCorners(r, 0.0f);
			}
			if (mouseIn(r))
			{
				const Bool mine = obj->isLocallyControlled();
				if (mine && !s_signs[i].has)						// a click buys it or shows where
					outline(r, cut, max(1.5f, 2.4f * k), AMBER);
				s_hint = UAShop_signHint(s_signs[i], mine ? ThePlayerList->getLocalPlayer() : nullptr);
				s_hintColour = 0;
				s_hintArea = area(UAR_Portrait);
			}
		}
	}

	UnicodeString clockText( UnsignedInt frames )
	{
		const Int secs = (frames + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND;
		UnicodeString t;
		t.format(L"%d:%02d", secs / 60, secs % 60);
		return t;
	}

	const UAHudRect ST_BUTTON = UAR_Staff;

	/// the staff takes the right half of the row while it is there
	IRegion2D shopRect()
	{
		return area(s_staffButton && !s_staffButton->winIsHidden() ? UAR_ShopHalf : UAR_Shop);
	}

	Object *shopObject()
	{
		static const ThingTemplate *s_thing = nullptr;
		if (!s_thing && TheThingFactory)
			s_thing = TheThingFactory->findTemplate(SHOP_OBJECT, FALSE);
		Player *p = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		if (!s_thing || !p || !p->isPlayerActive() || !TheGameLogic || !TheGameLogic->isInGame())
			return nullptr;
		return p->findAnyExistingObjectWithThingTemplate(s_thing);
	}

	/// frames until the power is ready, 0 = ready, -1 = nobody has it
	Int waitFor( const CommandButton *command )
	{
		if (UABlackout_isPower(command->getSpecialPowerTemplate()))
			return UABlackout_state(ThePlayerList->getLocalPlayer()) == UABLACKOUT_READY ? 0 : -1;
		if (UASuperReset_isPower(command->getSpecialPowerTemplate()) && UASuperReset_count(ThePlayerList->getLocalPlayer()) == 0)
			return -1;	// a prize that the player has not won yet
		Object *obj = UAShortcut_findObject(command);
		SpecialPowerModuleInterface *m = obj ? obj->getSpecialPowerModule(command->getSpecialPowerTemplate()) : nullptr;
		if (!m)
			return -1;
		if (m->isReady())
			return 0;
		const Int left = (Int)m->getReadyFrame() - (Int)TheGameLogic->getFrame();
		return left > 1 ? left : 1;
	}

	Bool shopOpen() { return s_shop && !s_shop->winIsHidden(); }

	void staffAim( Int what )
	{
		TheInGameUI->setGUICommand(nullptr);
		TheInGameUI->placeBuildAvailable(nullptr, nullptr);
		s_aim = what;
	}

	void shopOrder( Int good, ObjectID target, const Coord3D& where )
	{
		GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_UA_SHOP);
		msg->appendIntegerArgument(good);
		msg->appendObjectIDArgument(target);
		msg->appendLocationArgument(where);
	}

	Int s_shopShow = -1;						///< the good that a sign under the portrait led to, it beats for a moment and its description stands beside it
	UnsignedInt s_shopShowTill = 0;
	void placeShop();

	void openShop( Bool open )
	{
		if (!s_shop)
			return;
		if (open)
			placeShop();
		if (open == shopOpen())
			return;
		s_shop->winHide(!open);
		if (open)
			s_shop->winBringToTop();		// over the cards
		if (open && s_field)
			s_field->winHide(TRUE);	// all of them stand at the right edge
		if (open && s_staff)
			s_staff->winHide(TRUE);
		if (open)
			s_shop->winBringToTop();
	}

	WindowMsgHandledType shopButtonInput( GameWindow *window, UnsignedInt msg, WindowMsgData mData1, WindowMsgData mData2 )
	{
		switch (msg)
		{
			case GWM_LEFT_DOWN: case GWM_LEFT_DRAG: case GWM_RIGHT_DOWN: case GWM_RIGHT_UP:
				return MSG_HANDLED;
			case GWM_LEFT_UP:
				if (shopObject())
					openShop(!shopOpen());
				if (TheAudio)
				{
					AudioEventRTS click("GUIClick");
					TheAudio->addAudioEvent(&click);
				}
				return MSG_HANDLED;
			default:
				return MSG_IGNORED;
		}
	}

	void shopButtonDraw( GameWindow *window, WinInstanceData *instData )
	{
		const Bool usable = shopObject() != nullptr;
		const IRegion2D r = shopRect();
		const Bool over = usable && mouseIn(r);
		// the way to spend money is the one golden thing on the bar
		UAHud_plate(!usable ? "UA_HKeyOff" : over || shopOpen() ? "UA_HGoldHi" : "UA_HGold", r);
		centred(TXT_SHOP, r, 25, TRUE, UnicodeString(UA_T(L"\u041c\u0410\u0413\u0410\u0417\u0418\u041d", L"SHOP")), usable ? CARVED : DIM, usable ? GameMakeColor(255, 226, 140, 120) : SHADE);
	}

	// The shop is one page of pictures without words: the name, what it does, its circle and what is missing come under the mouse.
	// A picture has only its price, or the clock until it is ready. Rows by what a player wants to do now: keep his troops alive,
	// see and take ground, strike, send drones along; what an army learns once in a battle lies last. The same places for all armies.
	// Air between the pictures, one thin line between the rows, quiet frames: only what can be bought now has a golden one (Kubeek, 28 Dec).
	const UAHudRect SHOP_PANEL = { 1412.0f, 194.0f, 1920.0f, 770.0f };
	const Real SHOP_HEAD = 60.0f, SHOP_X = 68.0f, SHOP_RIGHT = 36.0f, TILE_SIZE = 68.0f, TILE_STEP = 84.0f, ROW_STEP = 100.0f, GROUP_GAP = 18.0f;		// two rows for the army: 758 high, that still fits at the largest size
	const Int SHOP_COLUMNS = 5;
	enum { GROUP_PROTECT, GROUP_SCOUT, GROUP_STRIKE, GROUP_DRONES, GROUP_ARMY, SHOP_GROUPS };
	enum { TILE_CAPTURE = 0, TILE_SCOUT, TILE_THERMAL, TILE_NET, TILE_JAMMER, TILE_MINES, TILE_REPAIR, TILE_SMOKE, TILE_TOURNIQUET, TILE_DRONEGUN, TILE_JAMGUN, TILE_PONTOON, TILE_OWN, TILE_GUN = TILE_OWN + UASHOP_OWN - 1, TILE_ORDER = TILE_GUN + 2, TILE_STRONG, TILE_DRONE = TILE_STRONG + UASTRONG_OWN };
	static_assert(TILE_DRONE + UAESCORT_KINDS == SHOP_TILES, "places of the shop");
	const Int ITEM_TILE[SHOP_ITEMS] = { TILE_SCOUT, TILE_THERMAL, TILE_NET, TILE_JAMMER };

	/// the good of UAShop.h in this place, -1 = none; the buttons of the game (ITEM_TILE) and the drones are no such goods
	Int tileGood( Int tile )
	{
		const Player *me = ThePlayerList->getLocalPlayer();
		switch (tile)
		{
			case TILE_SCOUT: case TILE_THERMAL: case TILE_NET: case TILE_JAMMER: return -1;
			case TILE_MINES: return UASHOP_MINES;
			case TILE_REPAIR: return UASHOP_REPAIR;
			case TILE_SMOKE: return UASHOP_SMOKE;
			case TILE_TOURNIQUET: return UASHOP_TOURNIQUET;
			case TILE_DRONEGUN: return UASHOP_DRONEGUN;
			case TILE_JAMGUN: return UASHOP_JAMGUN;
			case TILE_PONTOON: return UASHOP_PONTOON;
			case TILE_ORDER: return UAOrder_of(me);
			default: break;
		}
		if (tile >= TILE_DRONE)
			return -1;
		if (tile >= TILE_STRONG)
		{
			Int strong[UASTRONG_OWN];
			return tile - TILE_STRONG < UAStrong_goods(me, strong) ? strong[tile - TILE_STRONG] : -1;
		}
		if (tile >= TILE_GUN)
			return UAGun_sold(me) ? UAGUN_FIRST + tile - TILE_GUN : -1;
		Int goods[UASHOP_OWN];
		const Int own = tile == TILE_CAPTURE ? 0 : 1 + tile - TILE_OWN;
		return own < UAShop_goods(me, goods) ? goods[own] : -1;
	}

	/// a place of the shop: all of it hangs on the right edge, also what lies left of the bar's right part
	IRegion2D shopArea( const UAHudRect& r )
	{
		IRegion2D out = area(r, FALSE);
		const Real k = UAHud_barScale(), w = (Real)TheDisplay->getWidth();
		out.lo.x = (Int)(w - (1920.0f - r.x0) * k + 0.5f);
		out.hi.x = (Int)(w - (1920.0f - r.x1) * k + 0.5f);
		return out;
	}

	struct ShopPlan { UAHudRect panel, tile[SHOP_TILES], who[2]; Bool has[SHOP_TILES]; Real top[SHOP_GROUPS], bottom[SHOP_GROUPS]; };

	/// where everything stands; the panel grows upwards from the plate of the money
	const ShopPlan& shopPlan()
	{
		static const Int ORDER[SHOP_GROUPS][8] =
		{
			{ TILE_NET, TILE_JAMMER, TILE_REPAIR, TILE_TOURNIQUET, TILE_DRONEGUN, -1 },
			{ TILE_SCOUT, TILE_THERMAL, TILE_CAPTURE, TILE_PONTOON, TILE_MINES, -1 },
			{ TILE_STRONG, TILE_STRONG + 1, TILE_ORDER, TILE_SMOKE, TILE_JAMGUN, -1 },
			{ TILE_DRONE, TILE_DRONE + 1, TILE_DRONE + 2, -1 },
			{ TILE_OWN, TILE_OWN + 1, TILE_OWN + 2, TILE_OWN + 3, TILE_OWN + 4, TILE_GUN, TILE_GUN + 1, -1 },
		};
		static ShopPlan s_plan;
		static UnsignedInt s_ms = 0;
		static const Player *s_of = nullptr;
		const Player *me = ThePlayerList->getLocalPlayer();
		if (s_of == me && s_ms == timeGetTime())
			return s_plan;
		s_of = me;
		s_ms = timeGetTime();
		Real y = SHOP_HEAD;
		for (Bool& h : s_plan.has)
			h = FALSE;
		for (Int g = 0; g < SHOP_GROUPS; ++g)
		{
			Int n = 0, all = 0;
			for (Int i = 0; i < 8 && ORDER[g][i] >= 0; ++i)
				all += ORDER[g][i] >= TILE_DRONE || ORDER[g][i] == TILE_SCOUT || ORDER[g][i] == TILE_THERMAL || ORDER[g][i] == TILE_NET || ORDER[g][i] == TILE_JAMMER || tileGood(ORDER[g][i]) >= 0 ? 1 : 0;
			const Int columns = all > SHOP_COLUMNS ? SHOP_COLUMNS - 1 : SHOP_COLUMNS;		// four and two, not five and a lonely one
			s_plan.top[g] = y;
			for (Int i = 0; i < 8 && ORDER[g][i] >= 0; ++i)
			{
				const Int tile = ORDER[g][i];
				if (tile < TILE_DRONE && tileGood(tile) < 0 && tile != TILE_SCOUT && tile != TILE_THERMAL && tile != TILE_NET && tile != TILE_JAMMER)
					continue;
				const Real x = SHOP_X + TILE_STEP * (n % columns), at = y + ROW_STEP * (n / columns);
				s_plan.tile[tile] = { x, at, x + TILE_SIZE, at + TILE_SIZE };
				s_plan.has[tile] = TRUE;
				++n;
			}
			if (n)
				y += ROW_STEP * ((n + columns - 1) / columns);
			s_plan.bottom[g] = y;
			y += n ? GROUP_GAP : 0.0f;
		}
		const Real x0 = SHOP_PANEL.x0, y0 = SHOP_PANEL.y1 - y;
		for (Int i = 0; i < 2; ++i)			// for whom the drones are, right of them
		{
			const Real x = SHOP_X + 3 * TILE_STEP, at = s_plan.top[GROUP_DRONES] + 36.0f * i;
			s_plan.who[i] = { x0 + x, y0 + at, x0 + x + TILE_STEP + TILE_SIZE, y0 + at + 32.0f };
		}
		for (UAHudRect& r : s_plan.tile)
			r = { r.x0 + x0, r.y0 + y0, r.x1 + x0, r.y1 + y0 };
		for (Int g = 0; g < SHOP_GROUPS; ++g)
		{
			s_plan.top[g] += y0;
			s_plan.bottom[g] += y0;
		}
		s_plan.panel = { x0, y0, SHOP_PANEL.x1, SHOP_PANEL.y1 };
		return s_plan;
	}

	UAHudRect tileRect( Int tile ) { return shopPlan().tile[tile]; }
	UAHudRect shopClose() { const UAHudRect& p = shopPlan().panel; return { p.x1 - 58.0f, p.y0 + 11.0f, p.x1 - 30.0f, p.y0 + 39.0f }; }

	void placeShop()
	{
		place(s_shop, shopArea(shopPlan().panel));
		for (Int i = 0; i < SHOP_ITEMS; ++i)
			if (s_items[i])
				place(s_items[i], shopArea(tileRect(ITEM_TILE[i])));
	}

	/// what a glance must tell: can I have it now, what is missing, how long do I wait
	enum TileFace { FACE_READY, FACE_POOR, FACE_WAIT, FACE_COMING, FACE_CLOSED, FACE_OWNED };
	const Color POOR_RED = GameMakeColor(240, 122, 100, 255);

	void tileFace( Int tile, const IRegion2D& r, const Image *image, TileFace face, Int left, Int whole, Bool lock )
	{
		const Int w = r.hi.x - r.lo.x, h = r.hi.y - r.lo.y, edge = max(1, (Int)(2 * UAHud_barScale() + 0.5f));
		const Bool grey = face == FACE_WAIT || face == FACE_CLOSED;
		TheDisplay->drawFillRect(r.lo.x, r.lo.y, w, h, GameMakeColor(6, 8, 4, 255));
		if (image)
			TheDisplay->drawImageFine(UAHud_square(image, w, h), r.lo.x, r.lo.y, r.hi.x, r.hi.y, grey ? Display::DRAW_IMAGE_GRAYSCALE : Display::DRAW_IMAGE_ALPHA);
		if (grey)
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, w, h, GameMakeColor(10, 12, 8, face == FACE_CLOSED ? 70 : 60));
		else if (face == FACE_POOR || face == FACE_OWNED)
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, w, h, GameMakeColor(10, 12, 8, face == FACE_POOR ? 104 : 60));
		if ((face == FACE_WAIT || face == FACE_COMING) && whole > 0)
			TheDisplay->drawRemainingRectClock(r.lo.x, r.lo.y, w, h, max(0, min(100, 100 - 100 * left / whole)), GameMakeColor(6, 8, 4, 150));
		if (face == FACE_WAIT || face == FACE_COMING)
			centred(TXT_ITEM + tile, r, 24, TRUE, clockText(left), face == FACE_COMING ? AMBER : GameMakeColor(255, 255, 255, 255));
		if (face == FACE_CLOSED && lock)
		{
			const Int u = max(1, w / 30), s = 13 * u, cx = r.hi.x - s / 2, cy = r.hi.y - s / 2 + u;
			TheDisplay->drawFillRect(r.hi.x - s, r.hi.y - s, s, s, GameMakeColor(10, 12, 8, 220));
			TheDisplay->drawOpenRect(cx - 2 * u, cy - 5 * u, 4 * u, 5 * u, (Real)max(1, u), GameMakeColor(222, 224, 206, 255));
			TheDisplay->drawFillRect(cx - 4 * u, cy - u, 8 * u, 5 * u, GameMakeColor(222, 224, 206, 255));
		}
		if (face == FACE_OWNED)
		{
			const Int s = w * 34 / 100, x = r.hi.x - s, y = r.lo.y;
			TheDisplay->drawFillRect(x, y, s, s, GameMakeColor(44, 78, 32, 240));
			TheDisplay->drawLine(x + s * 22 / 100, y + s * 52 / 100, x + s * 42 / 100, y + s * 74 / 100, (Real)(edge + 1), GameMakeColor(196, 240, 150, 255));
			TheDisplay->drawLine(x + s * 42 / 100, y + s * 74 / 100, x + s * 80 / 100, y + s * 28 / 100, (Real)(edge + 1), GameMakeColor(196, 240, 150, 255));
		}
		TheDisplay->drawOpenRect(r.lo.x, r.lo.y, w, h, (Real)(face == FACE_READY ? edge : 1), face == FACE_READY ? GameMakeColor(198, 156, 74, 255) : face == FACE_OWNED ? GameMakeColor(112, 150, 84, 255) : GameMakeColor(70, 74, 60, 255));
	}

	void tilePrice( Int tile, const UnicodeString& below, Color color )
	{
		const UAHudRect at = tileRect(tile);
		const UAHudRect b = { at.x0 - 7.0f, at.y1 + 3.0f, at.x1 + 7.0f, at.y1 + 24.0f };
		centred(TXT_PRICE + tile, shopArea(b), 17, TRUE, below, color);
	}

	/// the strongest good of an army: a double golden frame with heavy corners, a spark runs round it while it can be bought
	void strongFrame( const IRegion2D& tile, Bool alive )
	{
		const Int t = max(2, (Int)(3 * UAHud_barScale()));
		const IRegion2D r = { { tile.lo.x + t - 1, tile.lo.y + t - 1 }, { tile.hi.x - t + 1, tile.hi.y - t + 1 } };	// inside the tile: neighbours and the price keep their room
		const Int w = r.hi.x - r.lo.x, h = r.hi.y - r.lo.y, c = w / 4;
		const Real wave = alive ? 0.5f + 0.5f * sinf((timeGetTime() % 100000u) * 0.003f) : 0.0f;
		const Color gold = alive ? GameMakeColor(236, 178, 62, 255) : GameMakeColor(118, 96, 48, 255);
		TheDisplay->drawOpenRect(r.lo.x - t, r.lo.y - t, w + 2 * t, h + 2 * t, 1.0f, GameMakeColor(236, 178, 62, (Int)(alive ? 120 + 90 * wave : 60)));
		for (Int i = 0; i < 4; ++i)
		{
			const Int x = i & 1 ? r.hi.x + t - c : r.lo.x - t, y = i & 2 ? r.hi.y : r.lo.y - t;
			TheDisplay->drawFillRect(x, y, c, t, gold);
			TheDisplay->drawFillRect(i & 1 ? r.hi.x : r.lo.x - t, i & 2 ? r.hi.y + t - c : r.lo.y - t, t, c, gold);
		}
		if (!alive)
			return;
		const Int round = 2 * (w + h);
		for (Int k = 0; k < 7; ++k)			// the spark and its tail
		{
			const Int at = (Int)((timeGetTime() % 3600u) * (Real)round / 3600.0f + round - k * t * 1.6f) % round;
			const Int x = at < w ? at : at < w + h ? w : at < 2 * w + h ? 2 * w + h - at : 0, y = at < w ? 0 : at < w + h ? at - w : at < 2 * w + h ? h : round - at;
			TheDisplay->drawFillRect(r.lo.x + x - t, r.lo.y + y - t, 2 * t, 2 * t, GameMakeColor(255, 236, 170, 230 - 32 * k));
		}
	}

	/// who is new to the game sees what to buy first
	void firstTag( const IRegion2D& r )
	{
		const IRegion2D t = { { r.lo.x, r.lo.y }, { r.hi.x, r.lo.y + (Int)(19 * UAHud_barScale()) } };
		TheDisplay->drawFillRect(t.lo.x, t.lo.y, t.hi.x - t.lo.x, t.hi.y - t.lo.y, AMBER);
		centred(TXT_SHOP_FIRST, t, 13, TRUE, UnicodeString(UA_T(L"\u0421\u041f\u0415\u0420\u0428\u0423", L"FIRST")), CARVED, GameMakeColor(255, 226, 140, 120));
	}

	void shopTile( Int tile, Int good )
	{
		const Player *me = ThePlayerList->getLocalPlayer();
		Int left = 0, whole = UAShop_again(good);
		const UAShopState state = UAShop_state(me, good, &left);
		if (state == UASHOP_NOTHING)
			return;
		const IRegion2D r = shopArea(tileRect(tile));
		const Int w = r.hi.x - r.lo.x, h = r.hi.y - r.lo.y, price = UAShop_price(me, good), lacks = price - (Int)me->getMoney()->countMoney();
		const CommandButton *button = UAShop_button(good);
		const Image *image = UAShop_image(good);
		if (!image && button)
			image = UAHud_sideImage(button->getButtonImage());

		UnicodeString below, need;
		Color color = AMBER;
		TileFace face = FACE_READY;
		below.format(L"$ %d", price);
		switch (state)
		{
			case UASHOP_BOUGHT:
				face = FACE_OWNED;
				below = UnicodeString(UA_T(L"\u0454", L"owned"));
				color = GREEN;
				break;
			case UASHOP_COMING:
				face = FACE_COMING;
				whole = UAGun_is(good) ? (Int)UAGUN_REFIT : 30 * LOGICFRAMES_PER_SECOND;
				below = UnicodeString(UA_T(L"\u0457\u0434\u0435", L"coming"));
				color = LIGHT;
				break;
			case UASHOP_WAIT:
				face = FACE_WAIT;
				color = DIM;
				need.format(UA_T(L"\u0411\u0443\u0434\u0435 \u0437\u0430 %ls", L"Ready in %ls"), clockText(left).str());
				break;
			case UASHOP_BUSY:
				face = FACE_CLOSED;
				color = DIM;
				need = UnicodeString(UAOrder_is(good) ? UA_T(L"\u0417\u0430\u0447\u0435\u043a\u0430\u0439\u0442\u0435: \u0431\u0443\u0434\u0456\u0432\u043b\u044f, \u0449\u043e \u0432\u0438\u043a\u043e\u043d\u0443\u0454 \u0446\u0435\u0439 \u043d\u0430\u043a\u0430\u0437, \u0437\u0430\u0440\u0430\u0437 \u043d\u0435 \u043f\u0440\u0430\u0446\u044e\u0454", L"Wait: the building that carries out this order does not work now") : UA_T(L"\u0417\u0430\u0447\u0435\u043a\u0430\u0439\u0442\u0435: \u043f\u043e\u043f\u0435\u0440\u0435\u0434\u043d\u044f \u043f\u043e\u043a\u0443\u043f\u043a\u0430 \u0449\u0435 \u0432 \u0434\u043e\u0440\u043e\u0437\u0456", L"Wait: your last purchase is still on its way"));
				break;
			case UASHOP_AFTER: case UASHOP_BUILDING:
				face = FACE_CLOSED;
				color = DIM;
				need.format(UA_T(L"\u0421\u043f\u0435\u0440\u0448\u0443 \u043f\u043e\u0442\u0440\u0456\u0431\u043d\u043e: %ls", L"Needed first: %ls"), UAShop_missing(good).str());
				break;
			case UASHOP_POOR:
				face = FACE_POOR;
				color = POOR_RED;
				need.format(UA_T(L"\u0411\u0440\u0430\u043a\u0443\u0454 $ %d", L"$ %d short"), lacks);
				break;
			default:
				break;
		}
		UnicodeString why;
		if (state == UASHOP_FOR_SALE && !UAShop_mayUse(me, good, nullptr, &why))		// there is no place for it now
		{
			face = FACE_CLOSED;
			color = DIM;
			need = why;
		}
		tileFace(tile, r, image, face, left, whole, state == UASHOP_AFTER || state == UASHOP_BUILDING);
		const Bool aims = (good == UASHOP_MINES && s_aim == AIM_MINES) || (good == UASHOP_REPAIR && s_aim == AIM_REPAIR) || (good == UASHOP_SMOKE && s_aim == AIM_SMOKE) || (good == UASHOP_TOURNIQUET && s_aim == AIM_TOURNIQUET) || (good == UASHOP_DRONEGUN && s_aim == AIM_DRONEGUN) || (good == UASHOP_JAMGUN && s_aim == AIM_JAMGUN) || (good == UASHOP_PONTOON && s_aim == AIM_PONTOON) || ((s_aim == AIM_STRONG || s_aim == AIM_ORDER) && good == s_aimGood);
		if (aims)
			TheDisplay->drawOpenRect(r.lo.x, r.lo.y, w, h, 3.0f, AMBER);
		const Bool shown = good == s_shopShow && timeGetTime() < s_shopShowTill;
		if (mouseIn(r) || (shown && s_shopTip < 0))
		{
			if (face == FACE_READY)
				glow(r);
			s_shopTip = tile;
			s_shopTipName = UAShop_name(good);
			s_shopTipCost.format(L"$ %d", price);		// the tile shows a clock instead while the good is not ready
			s_shopTipWords = UAShop_words(good);
			s_shopTipNeed = need;
			s_shopTipRows = UATip_ofGood(good, ThePlayerList->getLocalPlayer());
		}
		if (UAShop_strong(good) && face == FACE_READY)
			strongFrame(r, TRUE);
		if (shown)
			TheDisplay->drawOpenRect(r.lo.x - 3, r.lo.y - 3, w + 6, h + 6, 4.0f, GameMakeColor(255, 206, 104, (Int)(150 + 105 * sinf((timeGetTime() % 100000u) * 0.012f))));
		if (tile == TILE_CAPTURE && (state == UASHOP_FOR_SALE || state == UASHOP_POOR) && UACounter_isNewcomer())
			firstTag(r);
		tilePrice(tile, below, color);
	}

	Int shopEdge();

	/// what the good under the mouse does, to the left of the panel; at = the height of the good on the screen
	void shopTipDraw( Int at )
	{
		const Real k = UAHud_barScale();
		const Int w = (Int)(330 * k), pad = (Int)(15 * k);
		if (!s_shopTipText)
			s_shopTipText = TheDisplayStringManager->newDisplayString();
		if (s_shopTipText->getFont() != font(15, FALSE))
			s_shopTipText->setFont(font(15, FALSE));
		s_shopTipText->setWordWrap(w - 2 * pad);
		if (s_shopTipText->getText().compare(s_shopTipWords) != 0)
			s_shopTipText->setText(s_shopTipWords);
		DisplayString *name = text(TXT_SHOP_TIP, font(17, TRUE), s_shopTipName);
		Int nw, nh, bw, bh;
		name->getSize(&nw, &nh);
		s_shopTipText->getSize(&bw, &bh);
		const Int numbers = tipRows(s_shopTipRows, 0, 0, w - 2 * pad, FALSE), below = numbers > 0 ? numbers + (Int)(16 * k) : 0;
		DisplayString *need = nullptr;
		Int lw = 0, lh = 0;
		if (!s_shopTipNeed.isEmpty())
		{
			need = text(TXT_SHOP_NEED, font(15, TRUE), s_shopTipNeed);
			need->setWordWrap(w - 2 * pad);
			need->getSize(&lw, &lh);
			lh += (Int)(9 * k);
		}
		const Int h = nh + bh + lh + below + (Int)(39 * k);
		Int x = shopEdge() - w - max(2, (Int)(3 * k));
		Int y = min(at, (Int)TheDisplay->getHeight() - h);
		IRegion2D back;
		back.lo.x = x; back.lo.y = y; back.hi.x = x + w; back.hi.y = y + h;
		UAHud_hintPlate(back, nh + (Int)(19 * k), UAHud_hintPaint(0));
		name->draw(x + pad, y + (Int)(9 * k), GameMakeColor(255, 255, 255, 255), SHADE);
		DisplayString *cost = text(TXT_SHOP_TIP2, font(17, TRUE), s_shopTipCost);
		cost->draw(x + w - pad - cost->getWidth(), y + (Int)(9 * k), AMBER, SHADE);
		s_shopTipText->draw(x + pad, y + (Int)(27 * k) + nh, GameMakeColor(239, 236, 226, 255), SHADE);
		if (need)
			need->draw(x + pad, y + (Int)(36 * k) + nh + bh, POOR_RED, SHADE);
		if (numbers > 0)
		{
			const Int line = y + (Int)(36 * k) + nh + bh + lh;
			TheDisplay->drawFillRect(x + pad, line, w - 2 * pad, 1, GameMakeColor(150, 150, 110, 120));
			tipRows(s_shopTipRows, x + pad, line + (Int)(6 * k), w - 2 * pad, TRUE);
		}
	}

	void escortDraw();
	void escortClick();

	/// the sign of a row at its left end, its words under the mouse
	void shopGroup( Int group )
	{
		static const struct { const char *sign; Color colour; const wchar_t *ua, *en; } HEADS[SHOP_GROUPS] =
		{
			{ "UA_ShProtect", GameMakeColor(150, 196, 108, 255), L"\u0417\u0430\u0445\u0438\u0441\u0442\n\u0411\u0435\u0440\u0435\u0433\u0442\u0438 \u0432\u0456\u0439\u0441\u044c\u043a\u0430 \u0439 \u0431\u0443\u0434\u0456\u0432\u043b\u0456: \u0432\u0430\u0448\u0456 \u0439 \u0434\u0440\u0443\u0437\u0456\u0432.", L"Protection\nKeeps troops and buildings alive, yours and friends\u2019." },
			{ "UA_ShScout", GameMakeColor(122, 184, 226, 255), L"\u0420\u043e\u0437\u0432\u0456\u0434\u043a\u0430 \u0439 \u043d\u0430\u0441\u0442\u0443\u043f\n\u041f\u043e\u0431\u0430\u0447\u0438\u0442\u0438 \u0432\u043e\u0440\u043e\u0433\u0430, \u0437\u0430\u0439\u043d\u044f\u0442\u0438 \u0442\u043e\u0447\u043a\u0438, \u043f\u0435\u0440\u0435\u0439\u0442\u0438 \u0440\u0456\u0447\u043a\u0443.", L"Recon and advance\nSee the enemy, take points, cross the river." },
			{ "UA_ShStrike", GameMakeColor(236, 124, 84, 255), L"\u0420\u0435\u0437\u0435\u0440\u0432\n\u041d\u0430\u0439\u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0435 \u0434\u043b\u044f \u0432\u0435\u043b\u0438\u043a\u043e\u0433\u043e \u0431\u043e\u044e, \u0437 10-\u0457 \u0445\u0432\u0438\u043b\u0438\u043d\u0438.", L"Reserve\nThe strongest help for a big battle, from minute 10." },
			{ "UA_ShDrones", GameMakeColor(122, 184, 226, 255), L"\u0414\u0440\u043e\u043d\u0438 \u0441\u0443\u043f\u0440\u043e\u0432\u043e\u0434\u0443\n\u041b\u0435\u0442\u044f\u0442\u044c \u043f\u043e\u0440\u0443\u0447 \u0456\u0437 \u0432\u0438\u0431\u0440\u0430\u043d\u043e\u044e \u043c\u0430\u0448\u0438\u043d\u043e\u044e, \u0434\u043e \u0434\u0432\u043e\u0445 \u043d\u0430 \u043a\u043e\u0436\u043d\u0443.", L"Escort drones\nFly beside the selected vehicle, up to two for each." },
			{ "UA_ShArmy", GameMakeColor(242, 181, 58, 255), L"\u041e\u0437\u0431\u0440\u043e\u0454\u043d\u043d\u044f \u0430\u0440\u043c\u0456\u0457\n\u041a\u0443\u043f\u0443\u0454\u0442\u044c\u0441\u044f \u043e\u0434\u0438\u043d \u0440\u0430\u0437 \u0456 \u0434\u0456\u0454 \u0434\u043e \u043a\u0456\u043d\u0446\u044f \u0431\u043e\u044e.", L"Armament\nBought once, works to the end of the battle." },
		};
		const ShopPlan& plan = shopPlan();
		if (plan.bottom[group] <= plan.top[group])
			return;
		const Real x0 = plan.panel.x0, low = plan.bottom[group] - ROW_STEP + TILE_SIZE;		// the pictures end here, below are the last prices
		const UAHudRect strip = { x0 + 10.0f, plan.top[group], x0 + SHOP_X - 8.0f, low }, sign = { x0 + 19.0f, plan.top[group] + 17.0f, x0 + 53.0f, plan.top[group] + 51.0f };
		const IRegion2D s = shopArea(strip), i = shopArea(sign), line = shopArea(UAHudRect{ x0 + 18.0f, plan.top[group] - 0.5f * GROUP_GAP, plan.panel.x1 - SHOP_RIGHT, plan.bottom[group] });
		if (group > 0)
			TheDisplay->drawFillRect(line.lo.x, line.lo.y, line.hi.x - line.lo.x, 1, GameMakeColor(120, 124, 92, 90));
		TheDisplay->drawFillRect(s.lo.x, s.lo.y, max(2, (Int)(3 * UAHud_barScale())), s.hi.y - s.lo.y, HEADS[group].colour);
		if (const Image *image = picture(HEADS[group].sign))
			TheDisplay->drawImage(image, i.lo.x, i.lo.y, i.hi.x, i.hi.y, HEADS[group].colour);
		if (mouseIn(s))
		{
			s_hint = UnicodeString(UA_T(HEADS[group].ua, HEADS[group].en));
			s_hintColour = 0;
			s_hintArea = s;
		}
	}

	/// a button of the game in the shop: scout, thermal, net, jammer
	const Image *itemImage( Int i )
	{
		const SpecialPowerTemplate *power = s_itemCommand[i] ? s_itemCommand[i]->getSpecialPowerTemplate() : nullptr;
		return picture(UACage_isPower(power) ? "UA_ShopNet" : UAJammer_isPower(power) ? "UA_ShopJammer" : i == 0 ? "UA_ShopScout" : "UA_ShopThermal");
	}

	TileFace itemFace( Int i, Int *left )
	{
		const Int wait = waitFor(s_itemCommand[i]);
		*left = max(0, wait);
		return wait > 0 ? FACE_WAIT : wait < 0 ? FACE_CLOSED : ThePlayerList->getLocalPlayer()->getMoney()->countMoney() < UAShop_powerCost(s_itemCommand[i]->getSpecialPowerTemplate()) ? FACE_POOR : FACE_READY;
	}

	void shopDraw( GameWindow *window, WinInstanceData *instData )
	{
		const Player *me = ThePlayerList->getLocalPlayer();
		if (!me || !me->getMoney())
			return;
		const ShopPlan& plan = shopPlan();
		UAHud_plate("UA_HPanel", shopArea(plan.panel));
		centred(TXT_SHOP_TITLE, shopArea(UAHudRect{ plan.panel.x0 + 40.0f, plan.panel.y0 + 10.0f, plan.panel.x1 - 40.0f, plan.panel.y0 + 40.0f }), 22, TRUE, UnicodeString(UA_T(L"\u041c\u0410\u0413\u0410\u0417\u0418\u041d", L"SHOP")), AMBER);
		const IRegion2D head = shopArea(UAHudRect{ plan.panel.x0 + 18.0f, plan.panel.y0 + 46.0f, plan.panel.x1 - SHOP_RIGHT, plan.panel.y0 + 48.0f });
		TheDisplay->drawFillRect(head.lo.x, head.lo.y, head.hi.x - head.lo.x, 1, GameMakeColor(198, 156, 74, 150));
		drawPicture(mouseIn(shopArea(shopClose())) ? "UA_HCloseHi" : "UA_HClose", shopArea(shopClose()));
		for (Int g = 0; g < SHOP_GROUPS; ++g)
			shopGroup(g);
		s_shopTip = -1;
		for (Int i = 0; i < SHOP_ITEMS; ++i)
		{
			if (!s_itemCommand[i])
				continue;
			Int left;
			const TileFace face = itemFace(i, &left);
			UnicodeString t;
			t.format(L"$ %d", (Int)UAShop_powerCost(s_itemCommand[i]->getSpecialPowerTemplate()));
			tilePrice(ITEM_TILE[i], t, face == FACE_READY ? AMBER : face == FACE_POOR ? POOR_RED : DIM);
		}
		for (Int tile = 0; tile < TILE_DRONE; ++tile)
			if (plan.has[tile] && tileGood(tile) >= 0)
				shopTile(tile, tileGood(tile));
		escortDraw();
		if (s_shopTip >= 0)
			shopTipDraw(shopArea(tileRect(s_shopTip)).lo.y);
	}

	WindowMsgHandledType shopInput( GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		const WindowMsgHandledType blocked = GameWinBlockInput(window, msg, 0, 0);
		if (msg != GWM_LEFT_UP)
			return blocked;
		if (mouseIn(shopArea(shopClose())))
			openShop(FALSE);
		escortClick();
		for (Int tile = 0; tile < TILE_DRONE; ++tile)
		{
			const Int good = shopPlan().has[tile] ? tileGood(tile) : -1;
			if (good < 0 || !mouseIn(shopArea(tileRect(tile))))
				continue;
			const UAShopState state = UAShop_state(ThePlayerList->getLocalPlayer(), good);
			if (state == UASHOP_POOR && TheEva)
				TheEva->setShouldPlay(EVA_InsufficientFunds);
			if (state != UASHOP_FOR_SALE)
			{
				if (UAWatch_clickGood(good))			// it is on its way: there it flies
					openShop(FALSE);
				break;
			}
			if (!UAShop_mayUse(ThePlayerList->getLocalPlayer(), good, nullptr, nullptr))
			{
				UASound_ui("GUIClickDisabled");
				break;
			}
			if (good >= UASHOP_MINES && !UAGun_is(good))
			{
				s_aimGood = good;
				staffAim(UAOrder_is(good) ? AIM_ORDER : UAStrong_is(good) ? AIM_STRONG : good == UASHOP_MINES ? AIM_MINES : good == UASHOP_SMOKE ? AIM_SMOKE : good == UASHOP_TOURNIQUET ? AIM_TOURNIQUET : good == UASHOP_DRONEGUN ? AIM_DRONEGUN : good == UASHOP_JAMGUN ? AIM_JAMGUN : good == UASHOP_PONTOON ? AIM_PONTOON : AIM_REPAIR);		// the next click on the map takes the place
				openShop(FALSE);
			}
			else
			{
				Coord3D nowhere;
				nowhere.zero();
				shopOrder(good, INVALID_ID, nowhere);
			}
			break;
		}
		if (TheAudio)
		{
			AudioEventRTS click("GUIClick");
			TheAudio->addAudioEvent(&click);
		}
		return MSG_HANDLED;
	}

	// ---- drones for a machine: a row of the shop, and two places in the row under the portrait
	Bool s_escortAll = FALSE;			///< the drones are for all machines of this type, not only for the selected ones

	const Image *escortImage( const Player *player, Int kind )
	{
		static const char *const NAMES[UAESCORT_KINDS] = { "UA_ShopEscortScout", "UA_ShopEscortGuard", "UA_ShopEscortRocket" };
		if (const Image *own = picture(NAMES[kind]))
			return own;
		const ThingTemplate *drone = UAEscort_drone(player, kind);
		return drone ? drone->getButtonImage() : nullptr;
	}

	/// the selected machines that can carry drones, asked for a few times a second
	struct EscortChoice
	{
		std::vector<ObjectID> machines;
		Int same, free[UAESCORT_KINDS], one[UAESCORT_KINDS], has, room;		///< of the first one's type; who of the selected and who of that type has room; what the first one has; machines that may still get a first drone
	};

	const EscortChoice& escortChoice()
	{
		static EscortChoice s_choice;
		static UnsignedInt s_ms = 0;
		static ObjectID s_first = INVALID_ID;
		static Int s_selected = -1;
		const Drawable *d = TheInGameUI->getFirstSelectedDrawable();
		const ObjectID first = d && d->getObject() ? d->getObject()->getID() : INVALID_ID;
		const UnsignedInt ms = timeGetTime();
		if (first == s_first && s_selected == TheInGameUI->getSelectCount() && ms - s_ms < 300)
			return s_choice;
		s_ms = ms;
		s_first = first;
		s_selected = TheInGameUI->getSelectCount();
		s_choice = EscortChoice();
		const Player *me = ThePlayerList->getLocalPlayer();
		const DrawableList *all = TheInGameUI->getAllSelectedDrawables();
		s_choice.room = me ? UAEscort_room(me) : 0;
		Int bare = 0;
		for (DrawableListCIt it = all->begin(); it != all->end(); ++it)
		{
			const Object *o = *it ? (*it)->getObject() : nullptr;
			if (!o || o->getControllingPlayer() != me || !UAEscort_fits(o))
				continue;
			const Int has = UAEscort_has(o);
			if (s_choice.machines.empty())
			{
				s_choice.has = has;
				for (Int k = 0; k < UAESCORT_KINDS; ++k)
					s_choice.same = UAEscort_same(me, o, k, &s_choice.free[k]);
			}
			s_choice.machines.push_back(o->getID());
			bare += has ? 0 : 1;
			for (Int k = 0; k < UAESCORT_KINDS; ++k)
				s_choice.one[k] += has && UAEscort_takes(has, k) ? 1 : 0;
		}
		for (Int& n : s_choice.one)
			n += min(bare, s_choice.room);
		return s_choice;
	}

	/// the panels at the right edge end here: what is said about a good stands to the left of it
	Int shopEdge() { return shopArea(shopOpen() ? SHOP_PANEL : UAHudRect{ 1536.0f, 194.0f, 1920.0f, 770.0f }).lo.x; }

	/// how many get it for this order, and what that costs
	Int escortBuyers( const EscortChoice& c, Int kind, Bool all ) { return all ? c.free[kind] : c.one[kind]; }

	/// for whom: the selected machines, or all of the type of the first one
	void escortWho( const EscortChoice& c, Bool all )
	{
		const IRegion2D r = shopArea(shopPlan().who[all]);
		const Bool on = s_escortAll == all;
		UAHud_plate(on || mouseIn(r) ? "UA_HKeyHi" : "UA_HKey", r);
		UnicodeString who;
		if (all)
			who.format(UA_T(L"\u0423\u0441\u0456\u043c: %d", L"All: %d"), c.same);
		else if (c.machines.size() > 1)
			who.format(UA_T(L"\u0412\u0438\u0431\u0440\u0430\u043d\u0438\u043c: %d", L"Selected: %d"), (Int)c.machines.size());
		else
			who = UnicodeString(UA_T(L"\u0426\u0456\u0439 \u043c\u0430\u0448\u0438\u043d\u0456", L"This one"));
		centred(TXT_ES_WHO + all, r, 15, TRUE, who, on ? AMBER : LIGHT);
	}

	/// the row of the drones; without a machine it shows what there is and what it costs
	void escortDraw()
	{
		const Player *me = ThePlayerList->getLocalPlayer();
		const EscortChoice& c = escortChoice();
		const Object *first = c.machines.empty() ? nullptr : TheGameLogic->findObjectByID(c.machines[0]);
		const ShopPlan& plan = shopPlan();
		if (first)
		{
			escortWho(c, FALSE);
			escortWho(c, TRUE);
		}
		else
		{
			const UAHudRect up = { plan.who[0].x0, plan.who[0].y0 + 12.0f, plan.who[0].x1, plan.who[0].y0 + 34.0f }, down = { up.x0, up.y0 + 20.0f, up.x1, up.y1 + 20.0f };
			centred(TXT_ES_NAME, area(up, FALSE), 15, FALSE, UnicodeString(UA_T(L"\u0412\u0438\u0431\u0435\u0440\u0456\u0442\u044c", L"Select a")), LIGHT);
			centred(TXT_ES_ITEM, area(down, FALSE), 15, FALSE, UnicodeString(UA_T(L"\u043c\u0430\u0448\u0438\u043d\u0443", L"vehicle")), LIGHT);
		}
		const Int money = (Int)me->getMoney()->countMoney();
		for (Int k = 0; k < UAESCORT_KINDS; ++k)
		{
			const Int tile = TILE_DRONE + k, n = first ? escortBuyers(c, k, s_escortAll) : 0, cost = UAEscort_price(k) * max(1, n);
			const IRegion2D r = shopArea(tileRect(tile));
			const Bool has = first && !n && !s_escortAll && c.machines.size() == 1 && (c.has & (1 << k));
			const TileFace face = has ? FACE_OWNED : !n ? FACE_CLOSED : money < cost ? FACE_POOR : FACE_READY;
			tileFace(tile, r, escortImage(me, k), face, 0, 0, FALSE);
			UnicodeString t;
			t.format(L"$ %d", cost);
			tilePrice(tile, has ? UnicodeString(UA_T(L"\u0454", L"owned")) : t, has ? GREEN : face == FACE_READY ? AMBER : face == FACE_POOR ? POOR_RED : DIM);
			if (s_shopShow == UAESCORT_ONE && timeGetTime() < s_shopShowTill)
				TheDisplay->drawOpenRect(r.lo.x - 3, r.lo.y - 3, r.hi.x - r.lo.x + 6, r.hi.y - r.lo.y + 6, 4.0f, GameMakeColor(255, 206, 104, (Int)(150 + 105 * sinf((timeGetTime() % 100000u) * 0.012f))));
			if (!mouseIn(r))
				continue;
			if (face == FACE_READY)
				glow(r);
			s_shopTip = tile;
			s_shopTipName = UAEscort_name(k);
			s_shopTipCost.format(L"$ %d", UAEscort_price(k));
			s_shopTipWords = UAEscort_words(k);
			s_shopTipWords.concat(UA_T(L"\n\n\u041c\u0430\u0448\u0438\u043d\u0430 \u043c\u0430\u0454 \u0434\u0432\u0430 \u043c\u0456\u0441\u0446\u044f \u0434\u043b\u044f \u0434\u0440\u043e\u043d\u0456\u0432. \u0420\u0430\u0437\u043e\u043c \u0456\u0437 \u043d\u0435\u044e \u0433\u0438\u043d\u0443\u0442\u044c \u0456 \u0432\u043e\u043d\u0438.", L"\n\nA vehicle has two places for drones. They are lost with it."));
			s_shopTipNeed.clear();
			if (!first)
				s_shopTipNeed = UnicodeString(UA_T(L"\u0421\u043f\u0435\u0440\u0448\u0443 \u0432\u0438\u0431\u0435\u0440\u0456\u0442\u044c \u0441\u0432\u043e\u044e \u043c\u0430\u0448\u0438\u043d\u0443 \u043d\u0430 \u043a\u0430\u0440\u0442\u0456", L"Select a vehicle of yours on the map first"));
			else if (!n && !has)
				s_shopTipNeed = UnicodeString(!c.room && !c.has ? UA_T(L"\u0414\u0440\u043e\u043d\u0438 \u0432\u0436\u0435 \u043c\u0430\u044e\u0442\u044c \u0448\u0456\u0441\u0442\u044c \u043c\u0430\u0448\u0438\u043d, \u0431\u0456\u043b\u044c\u0448\u0435 \u043d\u0435 \u043c\u043e\u0436\u043d\u0430", L"Six vehicles have drones already, no more are allowed") : UA_T(L"\u0412\u0456\u043b\u044c\u043d\u043e\u0433\u043e \u043c\u0456\u0441\u0446\u044f \u043d\u0435\u043c\u0430\u0454", L"No free place"));
			else if (face == FACE_POOR)
				s_shopTipNeed.format(UA_T(L"\u0411\u0440\u0430\u043a\u0443\u0454 $ %d", L"$ %d short"), cost - money);
			s_shopTipRows = UATip_ofGood(UAESCORT_ONE + k, ThePlayerList->getLocalPlayer());
		}
	}

	void escortClick()
	{
		const Player *me = ThePlayerList->getLocalPlayer();
		const EscortChoice c = escortChoice();
		if (!me || !me->getMoney() || c.machines.empty())
			return;
		for (Int all = 0; all < 2; ++all)
			if (mouseIn(shopArea(shopPlan().who[all])))
				s_escortAll = all != 0;
		for (Int kind = 0; kind < UAESCORT_KINDS; ++kind)
		{
			const Int n = escortBuyers(c, kind, s_escortAll);
			if (!mouseIn(shopArea(tileRect(TILE_DRONE + kind))) || n <= 0)
				continue;
			if ((Int)me->getMoney()->countMoney() < UAEscort_price(kind) * n)
			{
				if (TheEva)
					TheEva->setShouldPlay(EVA_InsufficientFunds);
				break;
			}
			UAHud_escortOrder(kind, s_escortAll);
			break;
		}
	}

	/// the two places in the row under the portrait: a click opens the shop
	IRegion2D escortSlot( Int i ) { return area(UAR_Upgrade[UASHOP_SIGNS - UAESCORT_SLOTS + i]); }

	void escortSlots( const Object *obj )
	{
		if (!shopObject() || !obj->isLocallyControlled() || !UAEscort_fits(obj))
			return;
		const EscortChoice& c = escortChoice();
		const Int has = !c.machines.empty() && c.machines[0] == obj->getID() ? c.has : UAEscort_has(obj);
		const Real k = UAHud_barScale();
		for (Int i = 0, kind = 0; i < UAESCORT_SLOTS; ++i, ++kind)
		{
			while (kind < UAESCORT_KINDS && !(has & (1 << kind)))
				++kind;
			const IRegion2D r = escortSlot(i);
			const Int cut = (Int)(5 * k + 0.5f), w = r.hi.x - r.lo.x, h = r.hi.y - r.lo.y;
			const Bool full = kind < UAESCORT_KINDS, over = mouseIn(r);
			if (full)
			{
				if (const Image *image = escortImage(obj->getControllingPlayer(), kind))
				{
					const Cut corners(r, (Real)cut);
					TheDisplay->drawImage(UAHud_square(image, w, h), r.lo.x, r.lo.y, r.hi.x, r.hi.y);
				}
				outline(r, cut, max(1.5f, 2.4f * k), GameMakeColor(150, 200, 255, 255));
			}
			else
			{
				// an empty place: a plus, brighter under the mouse
				const Color line = over ? AMBER : GameMakeColor(150, 152, 122, 210);
				const Int thick = max(2, (Int)(3 * k + 0.5f)), arm = w * 24 / 100, cx = (r.lo.x + r.hi.x) / 2, cy = (r.lo.y + r.hi.y) / 2;
				outline(r, cut, max(1.0f, 1.4f * k), GameMakeColor(120, 124, 92, over ? 255 : 170));
				TheDisplay->drawFillRect(cx - arm, cy - thick / 2, 2 * arm, thick, line);
				TheDisplay->drawFillRect(cx - thick / 2, cy - arm, thick, 2 * arm, line);
			}
			if (over)
			{
				if (full)
				{
					s_hint = UAEscort_name(kind);
					s_hint.concat(L"\n");
					s_hint.concat(UAEscort_words(kind));
				}
				else
					s_hint = UnicodeString(UA_T(L"\u041c\u0456\u0441\u0446\u0435 \u0434\u043b\u044f \u0434\u0440\u043e\u043d\u0430\n\u041f\u043e\u0440\u043e\u0436\u043d\u0454. \u0414\u0440\u043e\u043d\u0438 \u0434\u043b\u044f \u0446\u0456\u0454\u0457 \u043c\u0430\u0448\u0438\u043d\u0438 \u0430\u0431\u043e \u0434\u043b\u044f \u0432\u0441\u0456\u0445 \u0442\u0430\u043a\u0438\u0445 \u043a\u0443\u043f\u0443\u044e\u0442\u044c\u0441\u044f \u0432 \u043c\u0430\u0433\u0430\u0437\u0438\u043d\u0456: \u043d\u0430\u0442\u0438\u0441\u043d\u0456\u0442\u044c.", L"Room for a drone\nEmpty. Drones for this vehicle or for all of its type are sold in the shop: click."));
				s_hintColour = 0;
				s_hintArea = area(UAR_Portrait);
			}
		}
	}

	WindowMsgHandledType slotInput( GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		if (msg == GWM_LEFT_UP)
		{
			openShop(TRUE);
			s_shopShow = UAESCORT_ONE;		// the row of the drones beats
			s_shopShowTill = timeGetTime() + 4000;
			if (TheAudio)
			{
				AudioEventRTS click("GUIClick");
				TheAudio->addAudioEvent(&click);
			}
		}
		return GameWinBlockInput(window, msg, 0, 0);
	}

	void slotDraw( GameWindow *window, WinInstanceData *instData ) {}

	/// a sign that is still dim: the shop opens and shows this good (Kubeek, 27 Dec 2026: it does not buy by itself). What a building sells: the building
	void signClick( const UAUpgradeSign& sign )
	{
		if (sign.has)
			return;
		if (sign.good < 0)
		{
			const Object *seller = UAShop_seller(ThePlayerList->getLocalPlayer(), sign.upgrade);
			if (!seller || !seller->getDrawable())
			{
				UASound_ui("GUIClickDisabled");
				return;
			}
			TheInGameUI->deselectAllDrawables();
			GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
			msg->appendBooleanArgument(TRUE);
			msg->appendObjectIDArgument(seller->getID());
			TheInGameUI->selectDrawable(seller->getDrawable());
			UACamera_go(seller->getPosition());
		}
		else
		{
			openShop(TRUE);
			s_shopShow = sign.good;
			s_shopShowTill = timeGetTime() + 10000;
		}
		UASound_ui("GUIClick");
	}

	WindowMsgHandledType signInput( GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		for (Int i = 0; msg == GWM_LEFT_UP && i < s_signCount; ++i)
			if (mouseIn(area(UAR_Upgrade[i])))
			{
				signClick(s_signs[i]);
				break;
			}
		return GameWinBlockInput(window, msg, 0, 0);
	}

	/// the places under the portrait come and go with the selection
	void updateEscort()
	{
		if (s_slots)
		{
			const Drawable *d = TheInGameUI->getFirstSelectedDrawable();
			const Object *o = d ? d->getObject() : nullptr;
			s_slots->winHide(!o || !shopObject() || !o->isLocallyControlled() || !UAEscort_fits(o));
			const Bool signs = o && shopObject() && o->isLocallyControlled() && s_signsOf == o->getID() && s_signCount > 0;
			if (signs && s_signWindow)
			{
				const UAHudRect row = { UAR_Upgrade[0].x0, UAR_Upgrade[0].y0, UAR_Upgrade[s_signCount - 1].x1, UAR_Upgrade[0].y1 };
				place(s_signWindow, area(row));
			}
			if (s_signWindow)
				s_signWindow->winHide(!signs);
		}
	}

	// goods of the shop: only the picture; name, price and description come under the mouse
	void itemDraw( GameWindow *window, WinInstanceData *instData )
	{
		Int x, y, w, h;
		window->winGetScreenPosition(&x, &y);
		window->winGetSize(&w, &h);
		IRegion2D r;
		r.lo.x = x; r.lo.y = y; r.hi.x = x + w; r.hi.y = y + h;
		const Bool on = BitIsSet(window->winGetStatus(), WIN_STATUS_ENABLED);
		for (Int i = 0; i < SHOP_ITEMS; ++i)
		{
			if (s_items[i] != window || !s_itemCommand[i])
				continue;
			Int left;
			const TileFace face = itemFace(i, &left);
			tileFace(ITEM_TILE[i], r, itemImage(i), face, left, (Int)s_itemCommand[i]->getSpecialPowerTemplate()->getReloadTime(), FALSE);
			if (on && mouseIn(r) && face == FACE_READY)
				glow(r);
			return;
		}
		TheWindowManager->getPushButtonImageDrawFunc()(window, instData);
	}

	/// night camouflage: bright when it can be used, a countdown while the base is dark
	void nightDraw( GameWindow *window, WinInstanceData *instData )
	{
		const IRegion2D r = area(UAR_Night);
		const Player *me = ThePlayerList->getLocalPlayer();
		const UABlackoutState state = UABlackout_state(me);
		const Bool ready = state == UABLACKOUT_READY, on = state == UABLACKOUT_ON, over = ready && mouseIn(r);
		const Real k = UAHud_barScale();
		UAHud_plate(over || on ? "UA_HKeyHi" : ready ? "UA_HKey" : "UA_HKeyOff", r);
		if (ready)			// it can be used now: the edge is lit, and still, for that is so for most of the match
		{
			const IRegion2D inside = { { r.lo.x + 2, r.lo.y + 2 }, { r.hi.x - 2, r.hi.y - 2 } };
			outline(inside, (Int)(5 * k), k > 1.5f ? 2.0f : 1.0f, GameMakeColor(190, 214, 255, 120));
		}
		// only the moon: the name and the description are in the plate under the mouse, see nightTip
		const Real cy = 0.5f * (r.lo.y + r.hi.y);
		if (!on)
			drawSign(over ? "UA_HMoonHi" : ready ? "UA_HMoon" : "UA_HMoonOff", 0.5f * (r.lo.x + r.hi.x), cy, 38);
		if (!on)
			return;
		UnicodeString left;		// a half of the row: the countdown takes the place of the moon
		left.format(UA_T(L"%d \u0441", L"%d s"), (UABlackout_framesLeft(me) + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND);
		centred(TXT_NIGHT, r, 24, TRUE, left, AMBER);
	}

	/// the command tablet, see UATablet.h; it blinks while a friend has drawn something that was not looked at
	void tabletDraw( GameWindow *, WinInstanceData * )
	{
		const IRegion2D r = area(UAR_Tablet);
		UnsignedInt friendly = AMBER;
		const Int news = UATablet_news(&friendly);
		const Bool lit = UATablet_isShown() || mouseIn(r) || (news && timeGetTime() % 900 < 520);
		UAHud_plate(lit ? "UA_HKeyHi" : "UA_HKey", r);
		if (news)
		{
			UnsignedByte red, green, blue, alpha;
			GameGetColorComponents((Color)friendly, &red, &green, &blue, &alpha);
			TheDisplay->drawFillRect(r.lo.x + 3, r.lo.y + 3, r.hi.x - r.lo.x - 6, r.hi.y - r.lo.y - 6, GameMakeColor(red, green, blue, lit ? 90 : 45));
		}
		UATablet_sign(r, news ? friendly : lit ? (UnsignedInt)AMBER : (UnsignedInt)GameMakeColor(240, 238, 226, 255));
		if (news)
		{
			const Int size = (r.hi.y - r.lo.y) * 46 / 100;		// how many, in the corner
			const IRegion2D badge = { { r.hi.x - size, r.lo.y }, { r.hi.x, r.lo.y + size } };
			TheDisplay->drawFillRect(badge.lo.x - 1, badge.lo.y - 1, size + 2, size + 2, GameMakeColor(0, 0, 0, 255));
			TheDisplay->drawFillRect(badge.lo.x, badge.lo.y, size, size, (Color)friendly);
			UnicodeString t;
			t.format(L"%d", news);
			centred(TXT_TABLET, badge, 16, TRUE, t, GameMakeColor(12, 14, 10, 255));
		}
	}

	WindowMsgHandledType tabletInput( GameWindow *, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		if (msg != GWM_LEFT_DOWN && msg != GWM_LEFT_DRAG && msg != GWM_LEFT_UP && msg != GWM_RIGHT_DOWN && msg != GWM_RIGHT_UP)
			return MSG_IGNORED;
		if (msg == GWM_LEFT_UP)
		{
			uakit::click();
			UATablet_show(!UATablet_isShown());
		}
		return MSG_HANDLED;
	}

	/// the plate over the night button: also by day and after its use, when the stock description of a dead button may stay away
	void nightTip()
	{
		const IRegion2D r = area(UAR_Night);
		const CommandButton *c = s_night ? (const CommandButton *)GadgetButtonGetData(s_night) : nullptr;
		if (!c || s_night->winIsHidden() || !mouseIn(r))
			return;
		const wchar_t *state = nullptr;
		Color colour = AMBER;
		switch (UABlackout_state(ThePlayerList->getLocalPlayer()))
		{
			case UABLACKOUT_DAY: state = UA_T(L"\u0417\u0430\u0440\u0430\u0437 \u0434\u0435\u043d\u044c: \u0434\u043e\u0447\u0435\u043a\u0430\u0439\u0441\u044f \u043d\u043e\u0447\u0456.", L"It is day now: wait for the night."); break;
			case UABLACKOUT_READY: state = UA_T(L"\u0413\u043e\u0442\u043e\u0432\u043e", L"Ready"); colour = GREEN; break;
			case UABLACKOUT_ON: state = UA_T(L"\u0421\u0432\u0456\u0442\u043b\u043e \u0432\u0436\u0435 \u043f\u043e\u0433\u0430\u0448\u0435\u043d\u0435.", L"The lights are off now."); break;
			case UABLACKOUT_USED: state = UA_T(L"\u0426\u0456\u0454\u0457 \u043d\u043e\u0447\u0456 \u0432\u0436\u0435 \u0432\u0438\u043a\u043e\u0440\u0438\u0441\u0442\u0430\u043d\u043e.", L"Already used this night."); break;
			default: break;
		}
		const Real k = UAHud_barScale();
		const Int pad = (Int)(15 * k), wide = (Int)(330 * k), gap = (Int)(8 * k);
		DisplayString *name = text(TXT_NIGHT_NAME, font(16, TRUE), TheGameText->fetch(c->getTextLabel()));
		UnicodeString about = TheGameText->fetch(c->getDescriptionLabel());
		addKey(about, UASIDE_NIGHT);
		DisplayString *words = text(TXT_NIGHT_WORDS, font(14, FALSE), about);
		DisplayString *note = state ? text(TXT_NIGHT_STATE, font(14, TRUE), UnicodeString(state)) : nullptr;
		words->setWordWrap(wide - 2 * pad);
		Int nw, nh, ww, wh, sw = 0, sh = 0;
		name->getSize(&nw, &nh);
		words->getSize(&ww, &wh);
		if (note)
			note->getSize(&sw, &sh);
		const Int high = 2 * pad + nh + 2 * gap + wh + (note ? gap + sh : 0);
		const Int x = max(4, min((r.lo.x + r.hi.x - wide) / 2, (Int)TheDisplay->getWidth() - wide - 4));
		Int y = max(4, r.lo.y - high - gap);
		IRegion2D all;
		all.lo.x = x; all.lo.y = y; all.hi.x = x + wide; all.hi.y = y + high;
		UAHud_hintPlate(all, nh + 2 * gap, UAHud_hintPaint(0));
		y += gap;
		name->draw(x + pad, y, GameMakeColor(255, 255, 255, 255), SHADE);
		y += nh + gap + pad;
		words->draw(x + pad, y, LIGHT, SHADE);
		if (note)
			note->draw(x + pad, y + wh + gap, colour, SHADE);
	}

	// the shield of the lines stands in a round window, its time runs round it: a ring that is open below, where the words are
	void glyphDraw( GameWindow *window, WinInstanceData *instData )
	{
		const IRegion2D r = area(UAR_Glyph);
		const CommandButton *c = (const CommandButton *)GadgetButtonGetData(window);
		const Bool ready = BitIsSet(window->winGetStatus(), WIN_STATUS_ENABLED), over = ready && mouseIn(r);
		const Real k = UAHud_barScale(), cx = 0.5f * (r.lo.x + r.hi.x), cy = 0.5f * (r.lo.y + r.hi.y);
		Real part = ready ? 1.0f : 0.0f;
		if (!ready && c && shopObject())
			if (Object *obj = UAShortcut_findObject(c))
				if (SpecialPowerModuleInterface *m = obj->getSpecialPowerModule(c->getSpecialPowerTemplate()))
					part = min(1.0f, m->getPercentReady());
		enum { TICKS = 40 };
		for (Int i = 0; i < TICKS; ++i)
		{
			const Real turn = (0.5f + 0.125f + 0.75f * (i + 0.5f) / TICKS) * 2.0f * PI, sx = sinf(turn), sy = -cosf(turn);
			const Bool full = (i + 0.5f) / TICKS <= part;
			const Color col = !full ? GameMakeColor(66, 70, 62, 255) : ready ? GameMakeColor(255, 206, 104, 255) : GameMakeColor(222, 166, 66, 255);
			TheDisplay->drawLine((Int)(cx + 43.0f * k * sx + 0.5f), (Int)(cy + 43.0f * k * sy + 0.5f), (Int)(cx + 50.0f * k * sx + 0.5f), (Int)(cy + 50.0f * k * sy + 0.5f), max(2.0f, 3.4f * k), col);
		}
		if (ready && UAStrikes_atHome())		// a superweapon is coming: this is the answer
		{
			const Real beat = 0.5f + 0.5f * sinf((timeGetTime() % 100000u) * 0.012f);
			outline(r, (r.hi.x - r.lo.x) * 29 / 100, max(2.0f, 4.0f * k), GameMakeColor(255, 96, 70, (Int)(70 + 185 * beat)));
		}
		drawSign(!ready ? "UA_HGlyphOff" : over ? "UA_HGlyphHi" : "UA_HGlyph", cx, cy - 3.0f * k, 62);
	}

	GameWindow *makeButton( GameWindow *parent, const CommandButton *command )
	{
		WinInstanceData inst;
		inst.init();
		BitSet(inst.m_style, GWS_PUSH_BUTTON | GWS_MOUSE_TRACK);
		GameWindow *b = TheWindowManager->gogoGadgetPushButton(parent, WIN_STATUS_ENABLED | WIN_STATUS_IMAGE | WIN_STATUS_NO_FOCUS,
																													 0, 0, 10, 10, &inst, nullptr, TRUE);
		if (!b)
			return nullptr;
		b->winSetStatus(WIN_STATUS_USE_OVERLAY_STATES);
		TheControlBar->setControlCommand(b, command);
		GadgetButtonSetText(b, UnicodeString::TheEmptyString);
		return b;
	}

	void iconButton( const char *window, const UAHudRect& r, const char *icon )
	{
		GameWindow *w = named(window);
		if (!w)
			return;
		AsciiString hi, off;
		hi.format("UA_H%sHi", icon); off.format("UA_H%sOff", icon);
		AsciiString normal; normal.format("UA_H%s", icon);
		GadgetButtonSetEnabledImage(w, picture(normal.str()));
		GadgetButtonSetHiliteImage(w, picture(hi.str()));
		GadgetButtonSetHiliteSelectedImage(w, picture(hi.str()));
		GadgetButtonSetEnabledSelectedImage(w, picture(hi.str()));
		GadgetButtonSetDisabledImage(w, picture(off.str()));
		IRegion2D a = area(r);			// the picture has a clear edge of 8 for the shadow
		const Int edge = (Int)(8 * UAHud_barScale() + 0.5f);
		a.lo.x -= edge; a.lo.y -= edge; a.hi.x += edge; a.hi.y += edge;
		place(w, a);
		w->winSetTooltipFunc(nullptr);	// the name shows at once, see UAHud_drawFront
	}

	void keep( GameWindow *w )
	{
		for (size_t i = 0; i < s_kept.size(); ++i)
			if (s_kept[i].window == w)
				return;
		Kept k;
		k.window = w; k.font = w->winGetFont();
		w->winGetScreenPosition(&k.x, &k.y);
		w->winGetSize(&k.w, &k.h);
		s_kept.push_back(k);
		for (GameWindow *c = w->winGetChild(); c; c = c->winGetNext())
			keep(c);
	}

	/// shrinks a whole context window with everything in it into a new place
	void fit( const char *name, const UAHudRect& to )
	{
		GameWindow *root = named(name);
		if (!root)
			return;
		keep(root);
		const IRegion2D r = area(to);
		Kept base = s_kept[0];
		for (size_t i = 0; i < s_kept.size(); ++i)
			if (s_kept[i].window == root)
				base = s_kept[i];
		if (base.w <= 0 || base.h <= 0)
			return;
		const Real sx = (Real)(r.hi.x - r.lo.x) / base.w, sy = (Real)(r.hi.y - r.lo.y) / base.h;
		for (size_t i = 0; i < s_kept.size(); ++i)
		{
			const Kept &k = s_kept[i];
			if (k.window != root && !root->winIsChild(k.window))
				continue;
			IRegion2D n;
			n.lo.x = r.lo.x + (Int)((k.x - base.x) * sx); n.lo.y = r.lo.y + (Int)((k.y - base.y) * sy);
			n.hi.x = n.lo.x + (Int)(k.w * sx); n.hi.y = n.lo.y + (Int)(k.h * sy);
			place(k.window, n);
			if (k.font)
			{
				Int size = (Int)(k.font->pointSize * sy * 1.1f);
				k.window->winSetFont(TheWindowManager->winFindFont(k.font->nameString, size < 7 ? 7 : size, k.font->bold));
			}
		}
	}

	void hide( const char *name )
	{
		GameWindow *w = named(name);
		if (w)
			w->winHide(TRUE);
	}

	// Who lost his headquarters or came to look on: the list of the players, or the numbers of one of them, over the
	// empty places of the orders.
	enum { WATCH_PLAYERS = 8, WATCH_NAME = WATCH_PLAYERS, WATCH_NUMBERS };
	const char *const WATCH_INFO[] = { "StaticTextObsUnits", "StaticTextObsBuildings", "StaticTextObsUnitsKilled", "StaticTextObsUnitsLost",
		"StaticTextNumberOfUnits", "StaticTextNumberOfBuildings", "StaticTextNumberOfUnitsKilled", "StaticTextNumberOfUnitsLost" };
	Bool s_watchSides = FALSE;
	GameWindow *s_watch[WATCH_NUMBERS + ARRAY_SIZE(WATCH_INFO)] = {};

	void watchBack( GameWindow *, WinInstanceData * )
	{
		const Int edge = max(1, (Int)(3 * UAHud_barScale()));
		const IRegion2D r = area(UAR_Commands);
		TheDisplay->drawFillRect(r.lo.x - edge, r.lo.y - edge, r.hi.x - r.lo.x + 2 * edge, r.hi.y - r.lo.y + 2 * edge, GameMakeColor(10, 13, 11, 255));
	}

	IRegion2D windowArea( GameWindow *window )
	{
		IRegion2D r;
		window->winGetScreenPosition(&r.lo.x, &r.lo.y);
		window->winGetSize(&r.hi.x, &r.hi.y);
		r.hi.x += r.lo.x; r.hi.y += r.lo.y;
		return r;
	}

	/// the sign of an army as on the top plate, whole and not stretched
	void watchSign( const Player *p, const IRegion2D& r )
	{
		if (!p || !p->getPlayerTemplate())
			return;
		if (uakit::flagIn(p->getPlayerTemplate()->getName(), r))
			return;
		AsciiString key;
		key.format("UA_Army_%s", p->getPlayerTemplate()->getName().str());
		const Image *image = picture(key.str());
		if (!image)
			image = p->getPlayerTemplate()->getEnabledImage();
		if (!image)
			return;
		const Int side = min(r.hi.x - r.lo.x, r.hi.y - r.lo.y), x = (r.lo.x + r.hi.x - side) / 2, y = (r.lo.y + r.hi.y - side) / 2;
		TheDisplay->drawImage(image, x, y, x + side, y + side);
	}

	/// the colour of the player as a stripe: as letters a dark blue or violet can't be read
	void watchName( Int slot, IRegion2D r, Real px, const UnicodeString& name, Color colour )
	{
		const Int bar = max(2, (Int)(3 * UAHud_barScale() + 0.5f)), h = r.hi.y - r.lo.y;
		TheDisplay->drawFillRect(r.lo.x, r.lo.y + h / 6, bar, h - h / 3, colour);
		r.lo.x += 3 * bar;
		centred(slot, r, px, TRUE, name, LIGHT, SHADE, TRUE);
	}

	void watchButtonDraw( GameWindow *window, WinInstanceData * )
	{
		// the whole row is the button: sign, colour and name
		IRegion2D r = windowArea(window), sign = r;
		if (mouseIn(r))
			glow(r);
		Player *p = (Player *)GadgetButtonGetData(window);
		const Int in = max(1, (Int)(3 * UAHud_barScale() + 0.5f));
		sign.lo.x += in; sign.lo.y += in; sign.hi.y -= in; sign.hi.x = sign.lo.x + sign.hi.y - sign.lo.y;
		watchSign(p, sign);
		for (Int i = 0; p && i < WATCH_PLAYERS; ++i)
		{
			AsciiString n;
			n.format("ButtonPlayer%d", i);
			if (named(n.str()) != window || !s_watch[i])
				continue;
			r.lo.x = sign.hi.x + 2 * in;
			r.hi.x -= in;
			watchName(TXT_WATCH + i, r, 15, s_watchSides ? p->getPlayerDisplayName() : GadgetStaticTextGetText(s_watch[i]), p->getPlayerColor());
		}
	}

	void watchFlagDraw( GameWindow *window, WinInstanceData * )
	{
		watchSign(TheControlBar->getObserverLookAtPlayer(), windowArea(window));
	}

	/// West on the left and East on the right with a heading, or one after another where the map has no sides
	void watchSort()
	{
		GameWindow *sign[WATCH_PLAYERS];
		Int side[WATCH_PLAYERS], count[3] = {};
		for (Int i = 0; i < WATCH_PLAYERS; ++i)
		{
			AsciiString n;
			n.format("ButtonPlayer%d", i);
			sign[i] = named(n.str());
			const Bool there = sign[i] && !BitIsSet(sign[i]->winGetStatus(), WIN_STATUS_HIDDEN);
			side[i] = there ? UAHud_side((const Player *)GadgetButtonGetData(sign[i])) : -1;
			if (side[i] >= 0)
				++count[side[i]];
		}
		s_watchSides = count[0] == 0 && count[1] <= 3 && count[2] <= 3 && count[1] + count[2] > 0;
		const Real x0 = UAR_Commands.x0, y0 = UAR_Commands.y0, wide = (UAR_Commands.x1 - x0) * 0.5f, high = (UAR_Commands.y1 - y0) * 0.25f;
		Int row[3] = { 0, 1, 1 };
		for (Int i = 0; i < WATCH_PLAYERS; ++i)
		{
			if (side[i] < 0)
				continue;
			const Int column = s_watchSides ? side[i] - 1 : i / 4, line = s_watchSides ? row[side[i]]++ : i % 4;
			const Real x = x0 + column * wide, y = y0 + line * high;
			const UAHudRect at = { x + 5, y, x + wide - 6, y + high };
			place(sign[i], area(at));
		}
		if (s_watchSides)
		{
			const UAHudRect west = { x0 + 8, y0, x0 + wide, y0 + high }, east = { x0 + wide + 8, y0, x0 + 2 * wide, y0 + high };
			centred(TXT_WATCH_WEST, area(west), 17, TRUE, UnicodeString(UA_T(L"\u0417\u0410\u0425\u0406\u0414", L"WEST")), GameMakeColor(169, 201, 255, 255), SHADE, TRUE);
			centred(TXT_WATCH_EAST, area(east), 17, TRUE, UnicodeString(UA_T(L"\u0421\u0425\u0406\u0414", L"EAST")), GameMakeColor(255, 179, 156, 255), SHADE, TRUE);
		}
	}

	void watchListDraw( GameWindow *window, WinInstanceData *data )
	{
		watchBack(window, data);
		watchSort();
		const UAHudRect head = { UAR_Portrait.x0, 890.0f, UAR_Portrait.x1, 920.0f }, note = { UAR_Portrait.x0, 922.0f, UAR_Portrait.x1, 944.0f };
		centred(TXT_WATCH_HEAD, area(head), 22, TRUE, UnicodeString(UA_T(L"\u0413\u041b\u042f\u0414\u0410\u0427", L"WATCHING")), AMBER);
		centred(TXT_WATCH_NOTE, area(note), 13, FALSE, UnicodeString(UA_T(L"\u0412\u0438\u0431\u0435\u0440\u0456\u0442\u044c \u0433\u0440\u0430\u0432\u0446\u044f", L"Choose a player")), LIGHT);
	}

	void watchTextDraw( GameWindow *window, WinInstanceData * )
	{
		Int slot = 0;
		while (slot < (Int)ARRAY_SIZE(s_watch) && s_watch[slot] != window)
			++slot;
		if (slot == (Int)ARRAY_SIZE(s_watch))
			return;
		IRegion2D r = windowArea(window);
		const UnicodeString t = GadgetStaticTextGetText(window);
		if (slot == WATCH_NAME)
			watchName(TXT_WATCH + slot, r, 20, t, window->winGetEnabledTextColor());
		else if (slot < WATCH_NUMBERS + (Int)ARRAY_SIZE(WATCH_INFO) / 2)
		{
			const wchar_t *const what[] = { UA_T(L"\u0412\u0456\u0439\u0441\u044c\u043a\u0430", L"Troops"), UA_T(L"\u0411\u0443\u0434\u0456\u0432\u043b\u0456", L"Buildings"),
				UA_T(L"\u0417\u043d\u0438\u0449\u0435\u043d\u043e", L"Destroyed"), UA_T(L"\u0412\u0442\u0440\u0430\u0447\u0435\u043d\u043e", L"Lost") };
			centred(TXT_WATCH + slot, r, 14, FALSE, UnicodeString(what[slot - WATCH_NUMBERS]), LIGHT);
		}
		else
			centred(TXT_WATCH + slot, r, 25, TRUE, t, AMBER);
	}

	void watchNothing( GameWindow *, WinInstanceData * ) {}

	void watchText( Int slot, const char *name, const UAHudRect& r )
	{
		s_watch[slot] = named(name);
		place(s_watch[slot], area(r));
		if (s_watch[slot])
			s_watch[slot]->winSetDrawFunc(watchTextDraw);
	}

	void watchLayout()
	{
		// "see through" would skip the drawing of these two
		if (GameWindow *list = named("ObserverPlayerListWindow"))
		{
			list->winClearStatus(WIN_STATUS_SEE_THRU);
			list->winSetDrawFunc(watchListDraw);
		}
		if (GameWindow *info = named("ObserverPlayerInfoWindow"))
		{
			info->winClearStatus(WIN_STATUS_SEE_THRU);
			info->winSetDrawFunc(watchBack);
		}
		for (Int i = 0; i < WATCH_PLAYERS; ++i)
		{
			AsciiString n;
			n.format("ButtonPlayer%d", i);
			if (GameWindow *w = named(n.str()))
				w->winSetDrawFunc(watchButtonDraw);
			n.format("StaticTextPlayer%d", i);
s_watch[i] = named(n.str());					// keeps the name, the button draws it
			if (s_watch[i])
			{
				s_watch[i]->winSetDrawFunc(watchNothing);
				s_watch[i]->winSetSize(0, 0);
			}
		}

		const Real x0 = UAR_Commands.x0, y0 = UAR_Commands.y0;
		const UAHudRect flag = { 614.0f, 867.0f, 728.0f, 981.0f }, name = { x0 + 6, y0 + 4, x0 + 420, y0 + 44 }, back = { x0 + 434, y0 + 4, UAR_Commands.x1 - 4, y0 + 42 };
		place("WinFlag", flag);
		place("WinGeneralPortrait", flag);
		if (GameWindow *w = named("WinFlag"))
			w->winSetDrawFunc(watchFlagDraw);
		place("ButtonCancel", back);
		if (GameWindow *w = named("ButtonCancel"))
			w->winSetFont(font(15, TRUE));
		watchText(WATCH_NAME, "StaticTextPlayerName", name);
		const Int columns = ARRAY_SIZE(WATCH_INFO) / 2;
		for (Int i = 0; i < 2 * columns; ++i)
		{
			const Real w = (UAR_Commands.x1 - x0) / columns, x = x0 + (i % columns) * w, y = i < columns ? y0 + 62 : y0 + 88;
			const UAHudRect r = { x + 2, y, x + w - 2, y + (i < columns ? 24 : 50) };
			watchText(WATCH_NUMBERS + i, WATCH_INFO[i], r);
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool UAHud_on()
{
	static Bool s_on = FALSE;
	static Int s_tries = 5000;
	if (!s_on && s_tries > 0 && TheMappedImageCollection && TheDisplay)
	{
		--s_tries;
		s_on = UAStyle_on() && picture("UA_HLeft") != nullptr;
	}
	return s_on;
}

// the bar takes four fifths of what the 1920x1080 places say; on a small screen it stops shrinking, or nobody can read it
static const Real BAR_SIZE = 0.8f, BAR_LEAST = 0.6f;

Real UAHud_barScale()
{
	const Real byHeight = TheDisplay->getHeight() / 1080.0f, byWidth = TheDisplay->getWidth() / 1800.0f;
	const Real whole = byHeight < byWidth ? byHeight : byWidth;
	const Real k = max(whole * BAR_SIZE, min(whole, BAR_LEAST)) * UAHud_size() * 0.01f;
	return min(whole, k);		// more would push the three plates into each other
}

/// the player's own size of the bar in percent, 100 = as it comes; only for this computer
static Int s_hudSize = 0;

Int UAHud_size()
{
	if (!s_hudSize)
	{
		OptionPreferences pref;
		const OptionPreferences::const_iterator it = pref.find("UAHudSize");
		s_hudSize = it == pref.end() ? 100 : clamp<Int>(UAHUD_SIZE_MIN, atoi(it->second.str()), UAHUD_SIZE_MAX);
	}
	return s_hudSize;
}

void UAHud_setSize( Int percent, OptionPreferences *pref )
{
	percent = clamp<Int>(UAHUD_SIZE_MIN, percent, UAHUD_SIZE_MAX);
	const Bool other = percent != UAHud_size();
	s_hudSize = percent;
	if (pref)
	{
		AsciiString value;
		value.format("%d", percent);
		(*pref)["UAHudSize"] = value;
	}
	// in a match the windows of the bar move at once, also while the game is paused
	if (other && s_master && TheControlBar)
		TheControlBar->uaHudLayout();
}

/// a letter of px units at the size of the bar: the small ones shrink less than the metal round them
Real UAHud_letters( Real px )
{
	const Real tiny = px <= 16.0f ? 1.0f : px >= 24.0f ? 0.0f : (24.0f - px) / 8.0f;
	return px * UAHud_barScale() * (1.0f + 0.13f * tiny);
}

/// what stands over the field has its own size
Real UAHud_scale()
{
	const Real byHeight = TheDisplay->getHeight() / 1080.0f, byWidth = TheDisplay->getWidth() / 1800.0f;
	return 0.88f * min(byHeight, byWidth);
}

Object *UAShortcut_findObject( const CommandButton *command )
{
	Player *p = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	const SpecialPowerTemplate *power = command ? command->getSpecialPowerTemplate() : nullptr;
	if (!p || !power)
		return nullptr;
	if (UAShop_powerCost(power) > 0 || UASuperReset_isPower(power) || UABlackout_isPower(power))
		return shopObject();
	return p->findMostReadyShortcutSpecialPowerOfType(power->getSpecialPowerType(), power);
}

//-------------------------------------------------------------------------------------------------
// The airfield in the river: a click shows who guards it and what for (like the pit of Roshan), and the prize that a
// player has won lies in a slot between the unit block and the money.
//-------------------------------------------------------------------------------------------------
namespace
{
	enum { AF_CLOSED, AF_GUARDED, AF_CRATES, AF_WAITING };

	Int counter( const char *name )
	{
		const TCounter *c = TheScriptEngine ? TheScriptEngine->getCounter(name) : nullptr;
		return c ? c->value : 0;
	}

	/// middle of the island in the world; FALSE on maps without it
	Bool airfieldPlace( Coord3D *at )
	{
		if (!UAHud_on() || !TheGameLogic || !TheGameLogic->isInGame() || !TheTerrainLogic)
			return FALSE;
		const Waypoint *w = TheTerrainLogic->getWaypointByName("AfC1");
		if (!w)
			return FALSE;
		*at = *w->getLocation();
		at->x -= 15.0f;
		at->y += 20.0f;
		at->z = TheTerrainLogic->getGroundHeight(at->x, at->y);
		return TRUE;
	}

	Bool cratesLie()
	{
		static UnsignedInt s_looked = 0;
		static Bool s_lie = FALSE;
		const UnsignedInt now = TheGameLogic->getFrame();
		if (now - s_looked >= LOGICFRAMES_PER_SECOND / 2 || now < s_looked)
		{
			s_looked = now;
			s_lie = FALSE;
			for (const Object *o = TheGameLogic->getFirstObject(); o && !s_lie; o = o->getNextObject())
				s_lie = strncmp(o->getTemplate()->getName().str(), "UA_AfCrate", 10) == 0;
		}
		return s_lie;
	}

	Int airfieldState()
	{
		if (TheScriptEngine->uaGetFlag("RzAfLive"))
			return AF_GUARDED;
		if (cratesLie())
			return AF_CRATES;
		return counter("RzAfRound") > 0 ? AF_WAITING : AF_CLOSED;
	}

	/// which guard and prizes to show: those that are there now, or the next ones
	Int airfieldRound( Int state )
	{
		const Int done = counter("RzAfRound");
		return max(1, min(3, state == AF_GUARDED || state == AF_CRATES ? done : done + 1));
	}

	UnicodeString airfieldText( Int state )
	{
		if (state == AF_GUARDED)
			return UnicodeString(UA_T(L"\u0417\u0430\u0445\u043e\u043f\u0438\u043b\u0438 \u0441\u0435\u043f\u0430\u0440\u0430\u0442\u0438\u0441\u0442\u0438", L"Held by separatists"));
		if (state == AF_CRATES)
			return UnicodeString(UA_T(L"\u041f\u0440\u0438\u0437\u0438 \u043b\u0435\u0436\u0430\u0442\u044c \u043d\u0430 \u043f\u0435\u0440\u043e\u043d\u0456!", L"Prizes are on the apron!"));
		UnicodeString t;
		// the guard comes with wave 5; one wave a minute, RzA5Next counts down to the next one
		const Int left = state == AF_WAITING ? counter("RzAfTimer") : max(0, 4 - counter("RubizhWave")) * 60 * LOGICFRAMES_PER_SECOND + counter("RzA5Next");
		t.format(UA_T(L"\u0421\u0435\u043f\u0430\u0440\u0430\u0442\u0438\u0441\u0442\u0438 \u0447\u0435\u0440\u0435\u0437 %ls", L"Separatists in %ls"), clockText(max(0, left)).str());
		return t;
	}

	void openAirfield( Bool open )
	{
		if (!s_field || open == !s_field->winIsHidden())
			return;
		s_field->winHide(!open);
		if (open)
			openShop(FALSE);
		if (open && s_staff)
			s_staff->winHide(TRUE);
		if (open)
			s_field->winBringToTop();
	}

	WindowMsgHandledType airfieldInput( GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		switch (msg)
		{
			case GWM_LEFT_DOWN: case GWM_LEFT_DRAG: case GWM_RIGHT_DOWN: case GWM_RIGHT_UP:
				return MSG_HANDLED;
			case GWM_LEFT_UP:
				openAirfield(window == s_fieldTag && s_field && s_field->winIsHidden());
				if (TheAudio)
				{
					AudioEventRTS click("GUIClick");
					TheAudio->addAudioEvent(&click);
				}
				return MSG_HANDLED;
			default:
				return MSG_IGNORED;
		}
	}

	IRegion2D placeOf( GameWindow *w )
	{
		Int x, y, cx, cy;
		w->winGetScreenPosition(&x, &y);
		w->winGetSize(&cx, &cy);
		IRegion2D r;
		r.lo.x = x; r.lo.y = y; r.hi.x = x + cx; r.hi.y = y + cy;
		return r;
	}

	/// the sign over the island
	void airfieldTagDraw( GameWindow *window, WinInstanceData * )
	{
		const IRegion2D r = placeOf(window);
		const Bool over = mouseIn(r);
		const Real k = UAHud_barScale();
		UAHud_plate(over ? "UA_HTileOn" : "UA_HTile", r);
		const Int h = r.hi.y - r.lo.y, pad = (Int)(5 * k);
		IRegion2D icon;
		icon.lo.x = r.lo.x + pad; icon.lo.y = r.lo.y + pad; icon.hi.x = icon.lo.x + h - 2 * pad; icon.hi.y = r.hi.y - pad;
		drawPicture(over ? "UA_HCrateHi" : "UA_HCrate", icon);
		const Int state = airfieldState();
		DisplayString *a = text(TXT_AF_TAG, font(14, TRUE), UnicodeString(UA_T(L"\u0410\u0415\u0420\u041e\u0414\u0420\u041e\u041c", L"AIRFIELD"))), *b = text(TXT_AF_TAG2, font(12, FALSE), airfieldText(state));
		a->draw(icon.hi.x + pad, r.lo.y + (Int)(4 * k), AMBER, SHADE);
		b->draw(icon.hi.x + pad, r.lo.y + (Int)(22 * k), state == AF_CRATES ? GREEN : LIGHT, SHADE);
	}

	/// one line "a|b|c" of a text of the map, cut into parts; FALSE when there are no more lines
	Bool nextRow( const WideChar *& s, UnicodeString *part, Int parts )
	{
		if (!*s)
			return FALSE;
		for (Int i = 0; i < parts; ++i)
		{
			const WideChar *from = s;
			while (*s && *s != L'|' && *s != L'\n')
				++s;
			part[i].format(L"%.*ls", (Int)(s - from), from);
			if (*s == L'|')
				++s;
		}
		while (*s && *s != L'\n')
			++s;
		if (*s)
			++s;
		return TRUE;
	}

	Int rows( const AsciiString& label )
	{
		const UnicodeString all = TheGameText->fetch(label);
		const WideChar *s = all.str();
		UnicodeString one;
		Int n = 0;
		while (nextRow(s, &one, 1))
			++n;
		return n;
	}

	void tile( const UnicodeString& name, Int x, Int y, Int side )
	{
		AsciiString ascii;
		ascii.translate(name);
		TheDisplay->drawFillRect(x - 1, y - 1, side + 2, side + 2, GameMakeColor(6, 8, 4, 255));
		if (const Image *image = picture(ascii.str()))
			TheDisplay->drawImage(UAHud_square(image, side, side), x, y, x + side, y + side);
		TheDisplay->drawOpenRect(x - 1, y - 1, side + 2, side + 2, 1.0f, GameMakeColor(120, 124, 92, 255));
	}

	const Real AF_WIDTH = 392.0f, AF_TOP = 72.0f, AF_TILE = 80.0f, AF_ROW = 56.0f;

	Int airfieldHeight( Int round )
	{
		AsciiString guard;
		guard.format("RUBIZH:AfPanelGuard%d", round);
		return (Int)((AF_TOP + 26 + AF_TILE + 24 + 18 + 26 + AF_ROW * min(rows(guard), (Int)AF_ROWS) + 34) * UAHud_barScale());
	}

	void airfieldDraw( GameWindow *window, WinInstanceData *instData )
	{
		UAHud_panelDraw(window, instData);
		const Real k = UAHud_barScale();
		const IRegion2D r = placeOf(window);
		const Int state = airfieldState(), round = airfieldRound(state), pad = (Int)(18 * k), left = r.lo.x + pad, right = r.hi.x - pad;
		AsciiString guard, prize;
		guard.format("RUBIZH:AfPanelGuard%d", round); prize.format("RUBIZH:AfPanelPrize%d", round);
		IRegion2D head = r; head.lo.y += (Int)(11 * k); head.hi.y = head.lo.y + (Int)(26 * k);
		centred(TXT_AF_TITLE, head, 18, TRUE, UnicodeString(UA_T(L"\u0410\u0415\u0420\u041e\u0414\u0420\u041e\u041c", L"AIRFIELD")), AMBER);
		head.lo.y = head.hi.y; head.hi.y += (Int)(20 * k);
		centred(TXT_AF_STATE, head, 13, FALSE, airfieldText(state), state == AF_CRATES ? GREEN : LIGHT);
		const Color line = GameMakeColor(120, 124, 92, 110);

		// prizes: square pictures in a row, what each gives is under the mouse
		Int y = r.lo.y + (Int)(AF_TOP * k);
		TheDisplay->drawFillRect(left, y - (Int)(6 * k), right - left, 1, line);
		text(TXT_AF_HEAD1, font(13, TRUE), UnicodeString(UA_T(L"\u041f\u0420\u0418\u0417\u0418 \u0417\u0410 \u041f\u0415\u0420\u0415\u041c\u041e\u0413\u0423", L"PRIZES FOR VICTORY")))->draw(left, y, AMBER, SHADE);
		y += (Int)(26 * k);
		const Int side = (Int)(AF_TILE * k), gap = (right - left - AF_TILES * side) / (AF_TILES - 1);
		{
			const UnicodeString all = TheGameText->fetch(prize);
			const WideChar *s = all.str();
			UnicodeString part[3];
			for (Int n = 0; n < AF_TILES && nextRow(s, part, 3); ++n)
			{
				const Int x = left + n * (side + gap);
				tile(part[0], x, y, side);
				IRegion2D c;
				c.lo.x = x - gap / 2; c.hi.x = x + side + gap / 2; c.lo.y = y + side + (Int)(3 * k); c.hi.y = c.lo.y + (Int)(19 * k);
				centred(TXT_AF_PRIZE + n, c, 13, TRUE, part[1], GameMakeColor(255, 226, 150, 255));
				c.lo.x = x; c.hi.x = x + side; c.lo.y = y; c.hi.y = y + side;
				if (mouseIn(c))
				{
					glow(c);
					UAHud_hint(c, part[2]);
				}
			}
		}
		y += side + (Int)(24 * k) + (Int)(18 * k);

		// the guard: picture, name and number, health and damage of one in columns
		const Int hitX = right - (Int)(62 * k), hpX = hitX - (Int)(66 * k), icon = (Int)(48 * k);
		TheDisplay->drawFillRect(left, y - (Int)(6 * k), right - left, 1, line);
		text(TXT_AF_HEAD2, font(13, TRUE), UnicodeString(UA_T(L"\u0412\u041e\u0420\u041e\u0413\u0418", L"ENEMIES")))->draw(left, y, AMBER, SHADE);
		IRegion2D c;
		c.lo.y = y - (Int)(2 * k); c.hi.y = y + (Int)(18 * k);
		c.lo.x = hpX; c.hi.x = hitX;
		centred(TXT_AF_HP, c, 12, TRUE, UnicodeString(UA_T(L"\u0425\u041f", L"HP")), DIM);
		c.lo.x = hitX; c.hi.x = right;
		centred(TXT_AF_HIT, c, 12, TRUE, UnicodeString(UA_T(L"\u0428\u041a\u041e\u0414\u0410", L"DAMAGE")), DIM);
		y += (Int)(26 * k);
		{
			const UnicodeString all = TheGameText->fetch(guard);
			const WideChar *s = all.str();
			UnicodeString part[6];
			for (Int n = 0; n < AF_ROWS && nextRow(s, part, 6); ++n)
			{
				tile(part[0], left, y, icon);
				UnicodeString name;
				name.format(L"%ls x%ls", part[1].str(), part[2].str());
				DisplayString *d = text(TXT_AF_GUARD + n * AF_COLUMNS, font(14, TRUE), name);
				Int w, h;
				d->getSize(&w, &h);
				d->draw(left + icon + (Int)(11 * k), y + (icon - h) / 2, LIGHT, SHADE);
				c.lo.y = y; c.hi.y = y + icon;
				c.lo.x = hpX; c.hi.x = hitX;
				centred(TXT_AF_GUARD + n * AF_COLUMNS + 1, c, 15, TRUE, part[3], GREEN);
				c.lo.x = hitX; c.hi.x = right;
				centred(TXT_AF_GUARD + n * AF_COLUMNS + 2, c, 15, TRUE, part[4], GameMakeColor(240, 132, 96, 255));
				c.lo.x = left; c.hi.x = right;
				if (mouseIn(c))
				{
					TheDisplay->drawFillRect(left, y, right - left, icon, GameMakeColor(255, 206, 110, 26));
					UAHud_hint(c, part[5]);
				}
				y += (Int)(AF_ROW * k);
			}
		}
		head.lo.y = y; head.hi.y = y + (Int)(22 * k);
		centred(TXT_AF_NOTE, head, 12, FALSE, UnicodeString(round < 3 ? UA_T(L"\u0429\u043e\u0440\u0430\u0437\u0443 \u0432\u043e\u043d\u0438 \u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0456, \u0430 \u043f\u0440\u0438\u0437\u0438 \u043a\u0440\u0430\u0449\u0456", L"They get stronger each time, prizes get better") : UA_T(L"\u041d\u0430\u0439\u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0438\u0439 \u0437\u0430\u0433\u0456\u043d \u0456 \u043d\u0430\u0439\u043a\u0440\u0430\u0449\u0456 \u043f\u0440\u0438\u0437\u0438", L"The strongest squad and the best prizes")), DIM);
		const IRegion2D x = placeOf(s_fieldClose);
		drawPicture(mouseIn(x) ? "UA_HCloseHi" : "UA_HClose", x);
	}

	/// the slot of the prize; it lights up when the prize has just come
	void prizeDraw( GameWindow *window, WinInstanceData *instData )
	{
		UAHud_panelDraw(window, instData);
		const IRegion2D r = placeOf(window);
		const Real k = UAHud_barScale(), age = (timeGetTime() - s_prizeSince) / 1000.0f;
		const Real wave = 0.5f + 0.5f * sinf(age * (age < 8.0f ? 7.0f : 2.4f));
		const Int glowing = (Int)((age < 8.0f ? 210 : 70) * wave);
		for (Int i = 1; i <= 3; ++i)
		{
			const IRegion2D round = { { r.lo.x - i, r.lo.y - i }, { r.hi.x + i, r.hi.y + i } };
			outline(round, (Int)(16 * k) + i / 2, 1.0f, GameMakeColor(255, 206, 110, glowing / i));
		}
		IRegion2D t = r;
		t.lo.y = r.hi.y - (Int)(23 * k);
		const Int have = UASuperReset_count(ThePlayerList->getLocalPlayer());
		UnicodeString words;
		if (have > 1)
			words.format(UA_T(L"\u041f\u0420\u0418\u0417 x%d", L"PRIZE x%d"), have);
		else
			words = UnicodeString(UA_T(L"\u041f\u0420\u0418\u0417", L"PRIZE"));
		centred(TXT_PRIZE, t, 13, TRUE, words, AMBER);
	}

	void prizeButtonDraw( GameWindow *window, WinInstanceData *instData )
	{
		const IRegion2D r = placeOf(window);
		{
			const Cut cut(r, PANEL_CUT * UAHud_barScale());
			drawPicture("UA_ResetCameo", r);
		}
		if (mouseIn(r))
			glow(r, (Int)(PANEL_CUT * UAHud_barScale()));	// what it does is said by the usual description of a button
	}

	GameWindow *plain( GameWindow *parent, GameWinInputFunc input, GameWinDrawFunc draw )
	{
		GameWindow *w = TheWindowManager->winCreate(parent, WIN_STATUS_ENABLED | WIN_STATUS_NO_FOCUS, 0, 0, 10, 10, ControlBarSystem, nullptr);
		if (w)
		{
			w->winSetInputFunc(input);
			w->winSetDrawFunc(draw);
		}
		return w;
	}

	void put( GameWindow *w, Int x, Int y, Int cx, Int cy )
	{
		w->winSetPosition(x, y);
		w->winSetSize(cx, cy);
	}

	void makeFieldWindows()
	{
		if (!s_fieldTag && (s_fieldTag = plain(nullptr, airfieldInput, airfieldTagDraw)))
			s_fieldTag->winHide(TRUE);
		if (!s_field && (s_field = plain(nullptr, GameWinBlockInput, airfieldDraw)))
		{
			s_field->winHide(TRUE);
			s_fieldClose = plain(s_field, airfieldInput, []( GameWindow *, WinInstanceData * ) {});
		}
		if (!s_prize && (s_prize = plain(nullptr, GameWinBlockInput, prizeDraw)))
		{
			s_prize->winHide(TRUE);
			if (const CommandButton *c = TheControlBar->findCommandButton(PRIZE_BUTTON))
				if ((s_prizeButton = makeButton(s_prize, c)))
					s_prizeButton->winSetDrawFunc(prizeButtonDraw);
		}
	}

	void updateField()
	{
		const Real k = UAHud_barScale();
		const Bool usable = s_master && !s_master->winIsHidden() && !TheInGameUI->isQuitMenuVisible();
		Coord3D at;
		const Bool here = usable && airfieldPlace(&at);
		if (s_fieldTag)
		{
			ICoord2D s;
			at.z += 75.0f;
			const Int w = (Int)(236 * k), h = (Int)(43 * k);
			Bool show = here && TheTacticalView->worldToScreenTriReturn(&at, &s) == View::WTS_INSIDE_FRUSTUM;
			show = show && s.y - h > (Int)(110 * k) && s.y < hudY(UAR_ArtCentre.y0) && s.x > w / 2 && s.x < (Int)TheDisplay->getWidth() - w / 2;
			if (show)
				put(s_fieldTag, s.x - w / 2, s.y - h, w, h);
			if (show == s_fieldTag->winIsHidden())
				s_fieldTag->winHide(!show);
		}
		if (s_field && !s_field->winIsHidden())
		{
			if (!here)
				openAirfield(FALSE);
			else
			{
				const Int round = airfieldRound(airfieldState());
				const Int w = (Int)(AF_WIDTH * k), h = airfieldHeight(round), c = (Int)(24 * k);
				put(s_field, (Int)TheDisplay->getWidth() - w - (Int)(14 * k), (Int)(76 * k), w, h);
				if (s_fieldClose)
					put(s_fieldClose, w - c - (Int)(9 * k), (Int)(9 * k), c, c);
			}
		}
		if (s_prize)
		{
			const Bool show = usable && shopObject() && UASuperReset_count(ThePlayerList->getLocalPlayer()) > 0;
			if (show)
			{
				const Int w = (Int)(98 * k), h = (Int)(112 * k), pad = (Int)(PANEL_EDGE * k + 0.5f);
				put(s_prize, (hudX(UAR_ArtCentre.x1) + hudX(UAR_ArtRight.x0) - w) / 2, hudY(1046.0f) - h, w, h);
				if (s_prizeButton)
					put(s_prizeButton, pad, pad, w - 2 * pad, w - 2 * pad);
			}
			if (show == s_prize->winIsHidden())
			{
				if (show)
					s_prizeSince = timeGetTime();
				s_prize->winHide(!show);
			}
		}
	}

	void forgetField()
	{
		GameWindow *all[] = { s_fieldTag, s_field, s_prize };
		for (GameWindow *w : all)
			if (w && TheWindowManager)
				TheWindowManager->winDestroy(w);
		s_fieldTag = s_field = s_fieldClose = s_prize = s_prizeButton = nullptr;
	}
}

//-------------------------------------------------------------------------------------------------
// The staff: help between friends (UACoalition.h). A narrow panel at the right edge, opened by the button beside the
// shop: machines for a friend, a target for all, the joint strike. A place on the map is taken by the next click.
//-------------------------------------------------------------------------------------------------
namespace
{
	const UAHudRect ST_PANEL = { 1600.0f, 430.0f, 1906.0f, 768.0f }, ST_CLOSE = { 1872.0f, 438.0f, 1898.0f, 464.0f };
	const UAHudRect ST_MARK = { 1612.0f, 640.0f, 1894.0f, 674.0f }, ST_BAR = { 1612.0f, 700.0f, 1894.0f, 716.0f }, ST_STRIKE = { 1612.0f, 724.0f, 1894.0f, 758.0f };
	Int s_friend = 0;

	Player *staffPlayer()
	{
		Player *p = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		return TheGameLogic && TheGameLogic->isInGame() && UACoalition_on(p) ? p : nullptr;
	}

	Bool staffOpen() { return s_staff && !s_staff->winIsHidden(); }

	void openStaff( Bool open )
	{
		if (!s_staff || open == staffOpen())
			return;
		s_staff->winHide(!open);
		if (open)
		{
			openShop(FALSE);
			openAirfield(FALSE);
			s_staff->winBringToTop();
		}
	}

	UAHudRect friendRect( Int i, Int n )
	{
		const Real w = 282.0f / max(1, n);
		const UAHudRect r = { 1612.0f + i * w, 474.0f, 1612.0f + (i + 1) * w - (i + 1 < n ? 6.0f : 0.0f), 502.0f };
		return r;
	}

	UAHudRect itemRect( Int i )
	{
		const UAHudRect r = { 1612.0f + i * 97.0f, 510.0f, 1700.0f + i * 97.0f, 598.0f };
		return r;
	}

	void staffOrder( Int order, Int a, Int b, const Coord3D& where )
	{
		GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_UA_COALITION);
		msg->appendIntegerArgument(order);
		msg->appendIntegerArgument(a);
		msg->appendIntegerArgument(b);
		msg->appendLocationArgument(where);
	}

	/// a friend waits for the consent of this player
	const Player *staffAsker( Coord3D *where = nullptr )
	{
		const Player *me = staffPlayer(), *asker = me ? UACoalition_asks(UAHud_side(me), where) : nullptr;
		return asker != me ? asker : nullptr;
	}

	Bool staffAgree()
	{
		if (!staffAsker())
			return FALSE;
		Coord3D nowhere;
		nowhere.zero();
		staffOrder(UACOALITION_AGREE, 0, 0, nowhere);
		return TRUE;
	}

	void staffClick()
	{
		Player *me = staffPlayer(), *friends[UACOALITION_FRIENDS];
		if (!me)
			return;
		if (mouseIn(area(ST_CLOSE, FALSE)))
			openStaff(FALSE);
		const Int n = UACoalition_friends(me, friends);
		for (Int i = 0; i < n; ++i)
			if (mouseIn(area(friendRect(i, n), FALSE)))
				s_friend = i;
		const Player *to = n > 0 ? friends[min(s_friend, n - 1)] : nullptr;
		Coord3D nowhere;
		nowhere.zero();
		for (Int i = 0; i < UACOALITION_ITEMS; ++i)
			if (mouseIn(area(itemRect(i), FALSE)) && UACoalition_canSend(me, to, i))
				staffOrder(UACOALITION_SEND, to->getPlayerIndex(), i, nowhere);
		if (mouseIn(area(ST_MARK, FALSE)) && UACoalition_markWait(me) == 0)
			staffAim(AIM_MARK);
		if (mouseIn(area(ST_STRIKE, FALSE)) && !staffAgree() && !UACoalition_asks(UAHud_side(me), nullptr) && UACoalition_charge(me) >= 1.0f)
			staffAim(AIM_STRIKE);
	}

	WindowMsgHandledType staffInput( GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		switch (msg)
		{
			case GWM_LEFT_DOWN: case GWM_LEFT_DRAG: case GWM_RIGHT_DOWN: case GWM_RIGHT_UP:
				return MSG_HANDLED;
			case GWM_LEFT_UP:
				if (window == s_staff)
					staffClick();
				else
					openStaff(!staffOpen());
				if (TheAudio)
				{
					AudioEventRTS click("GUIClick");
					TheAudio->addAudioEvent(&click);
				}
				return MSG_HANDLED;
			default:
				return MSG_IGNORED;
		}
	}

	/// a button of the panel
	void plate( Int slot, const UAHudRect& at, Bool usable, Bool chosen, const UnicodeString& t )
	{
		const IRegion2D r = area(at, FALSE);
		UAHud_plate(!usable ? "UA_HKeyOff" : chosen || mouseIn(r) ? "UA_HKeyHi" : "UA_HKey", r);
		centred(slot, r, 15, TRUE, t, !usable ? DIM : chosen ? AMBER : LIGHT);
	}

	void staffButtonDraw( GameWindow *, WinInstanceData * )
	{
		const Player *me = staffPlayer();
		if (!me)
			return;
		const IRegion2D r = area(ST_BUTTON);
		const Bool lit = mouseIn(r) || staffOpen() || (staffAsker() && timeGetTime() / 400 % 2 == 0);
		UAHud_plate(lit ? "UA_HKeyHi" : "UA_HKey", r);
		IRegion2D t = r, bar = r;
		t.hi.y -= (r.hi.y - r.lo.y) / 9;
		centred(TXT_ST_BUTTON, t, 25, TRUE, UnicodeString(UA_T(L"\u0414\u0420\u0423\u0417\u0406", L"FRIENDS")), lit ? AMBER : LIGHT);
		if (mouseIn(r) && !staffOpen())
		{
			s_hint = UnicodeString(UA_T(L"\u0414\u0440\u0443\u0437\u0456: \u0441\u043f\u0456\u043b\u044c\u043d\u0438\u0439 \u0443\u0434\u0430\u0440, \u0434\u043e\u043f\u043e\u043c\u043e\u0433\u0430, \u0433\u0440\u043e\u0448\u0456", L"Friends: joint strike, help, money"));
			addKey(s_hint, UASIDE_FRIENDS);
			s_hintColour = 0;
			s_hintArea = r;
		}
		// the charge of the joint strike
		const Real charge = UACoalition_charge(me);
		bar.lo.x += (r.hi.x - r.lo.x) / 8; bar.hi.x -= (r.hi.x - r.lo.x) / 8;
		bar.hi.y -= (r.hi.y - r.lo.y) / 8; bar.lo.y = bar.hi.y - max(4, (r.hi.y - r.lo.y) / 9);
		TheDisplay->drawFillRect(bar.lo.x, bar.lo.y, bar.hi.x - bar.lo.x, bar.hi.y - bar.lo.y, GameMakeColor(14, 16, 15, 255));
		TheDisplay->drawFillRect(bar.lo.x + 1, bar.lo.y + 1, (Int)((bar.hi.x - bar.lo.x - 2) * min(1.0f, charge)), bar.hi.y - bar.lo.y - 2, charge >= 1.0f ? GREEN : AMBER);
	}

	void staffDraw( GameWindow *, WinInstanceData * )
	{
		Player *me = staffPlayer(), *friends[UACOALITION_FRIENDS];
		if (!me)
			return;
		const IRegion2D all = area(ST_PANEL, FALSE);
		UAHud_plate("UA_HPanel", all);
		const UAHudRect title = { 1640.0f, 438.0f, 1866.0f, 466.0f }, none = friendRect(0, 1);
		centred(TXT_ST_TITLE, area(title, FALSE), 18, TRUE, UnicodeString(UA_T(L"\u0414\u0420\u0423\u0417\u0406", L"FRIENDS")), AMBER);
		drawPicture(mouseIn(area(ST_CLOSE, FALSE)) ? "UA_HCloseHi" : "UA_HClose", area(ST_CLOSE, FALSE));

		// machines for a friend
		const Int n = UACoalition_friends(me, friends);
		s_friend = max(0, min(s_friend, n - 1));
		if (n == 0)
			centred(TXT_ST_FRIEND, area(none, FALSE), 13, FALSE, UnicodeString(UA_T(L"\u0414\u0440\u0443\u0437\u0456\u0432 \u0443 \u0433\u0440\u0456 \u043d\u0435\u043c\u0430\u0454", L"No friends in this game")), DIM);
		for (Int i = 0; i < n; ++i)
		{
			UnicodeString t = UACoalition_name(friends[i]);
			if (n == 1)
				t.format(UA_T(L"\u041d\u0430\u0434\u0456\u0441\u043b\u0430\u0442\u0438: %ls", L"Send to: %ls"), UACoalition_name(friends[i]).str());
			plate(TXT_ST_FRIEND + i, friendRect(i, n), TRUE, i == s_friend, t);
			// bots have the same name: the color of the player tells them apart, as in the bar at the top
			const IRegion2D r = area(friendRect(i, n), FALSE);
			const Int line = max(2, (Int)(3 * UAHud_barScale()));
			TheDisplay->drawFillRect(r.lo.x + 1, r.hi.y - line - 1, r.hi.x - r.lo.x - 2, line, friends[i]->getPlayerColor());
		}
		for (Int i = 0; i < UACOALITION_ITEMS; ++i)
		{
			const ThingTemplate *thing = UACoalition_item(me, i);
			if (!thing)
				continue;
			const UAHudRect at = itemRect(i), under = { at.x0, at.y1 + 2.0f, at.x1, at.y1 + 24.0f };
			const IRegion2D r = area(at, FALSE);
			const Bool usable = n > 0 && UACoalition_canSend(me, friends[s_friend], i);
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor(6, 8, 4, 255));
			if (const Image *image = UAHud_sideImage(thing->getButtonImage(), nullptr))
				TheDisplay->drawImage(UAHud_square(image, r.hi.x - r.lo.x, r.hi.y - r.lo.y), r.lo.x, r.lo.y, r.hi.x, r.hi.y);
			if (!usable)
				TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor(10, 12, 8, 160));
			TheDisplay->drawOpenRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, 1.0f, GameMakeColor(120, 124, 92, 255));
			if (mouseIn(r))
			{
				if (usable)
					glow(r);
				UnicodeString hint = thing->getDisplayName();
				if (n > 0 && !UACoalition_canMake(me, i))
					hint.concat(UA_T(L"\n\u0421\u043f\u0435\u0440\u0448\u0443 \u0432\u0456\u0434\u043a\u0440\u0438\u0439 \u0457\u0457 \u0443 \u0441\u0432\u043e\u0457\u0439 \u0430\u0440\u043c\u0456\u0457", L"\nUnlock it in your own army first"));
				else if ((Int)me->getMoney()->countMoney() < thing->calcCostToBuild(me))
					hint.concat(UA_T(L"\n\u0411\u0440\u0430\u043a\u0443\u0454 \u0433\u0440\u043e\u0448\u0435\u0439", L"\nNot enough money"));
				IRegion2D over = r;		// above the panel, so the names of the friends stay free
				over.lo.y = all.lo.y;
				UAHud_hint(over, hint);
			}
			UnicodeString price;
			price.format(L"%d $", thing->calcCostToBuild(me));
			centred(TXT_ST_ITEM + i, area(under, FALSE), 14, TRUE, price, usable ? AMBER : DIM);
		}

		// a target for all
		const Int wait = UACoalition_markWait(me);
		UnicodeString t(UA_T(L"\u041f\u041e\u0417\u041d\u0410\u0427\u0418\u0422\u0418 \u0426\u0406\u041b\u042c", L"MARK A TARGET"));
		if (s_aim == AIM_MARK)
			t = UnicodeString(UA_T(L"\u041a\u041b\u0410\u0426\u041d\u0418 \u041f\u041e \u0426\u0406\u041b\u0406", L"CLICK THE TARGET"));
		else if (wait > 0)
			t.format(UA_T(L"\u041d\u041e\u0412\u0410 \u0426\u0406\u041b\u042c \u0427\u0415\u0420\u0415\u0417 %ls", L"NEW TARGET IN %ls"), clockText(wait).str());
		plate(TXT_ST_MARK, ST_MARK, wait == 0, s_aim == AIM_MARK, t);

		// the joint strike
		const UAHudRect head = { ST_BAR.x0, ST_BAR.y0 - 21.0f, ST_BAR.x1, ST_BAR.y0 - 2.0f };
		const Real charge = UACoalition_charge(me);
		const Bool ready = charge >= 1.0f;
		if (ready)
			t = UnicodeString(UA_T(L"\u0421\u043f\u0456\u043b\u044c\u043d\u0438\u0439 \u0443\u0434\u0430\u0440 \u0433\u043e\u0442\u043e\u0432\u0438\u0439", L"Joint strike ready"));
		else
			t.format(UA_T(L"\u0421\u043f\u0456\u043b\u044c\u043d\u0438\u0439 \u0443\u0434\u0430\u0440: %ls", L"Joint strike: %ls"), clockText(UACoalition_chargeLeft(me)).str());
		centred(TXT_ST_HEAD, area(head, FALSE), 13, TRUE, t, ready ? GREEN : LIGHT);
		const IRegion2D bar = area(ST_BAR, FALSE);
		TheDisplay->drawFillRect(bar.lo.x, bar.lo.y, bar.hi.x - bar.lo.x, bar.hi.y - bar.lo.y, GameMakeColor(6, 8, 4, 255));
		gauge(bar, charge, ready ? 120 : 214, ready ? 200 : 150, ready ? 84 : 52, 12);
		const Player *asker = UACoalition_asks(UAHud_side(me), nullptr);
		if (asker && asker != me)
			t = UnicodeString(UA_T(L"\u041f\u041e\u0413\u041e\u0414\u0418\u0422\u0418\u0421\u042f (J)", L"AGREE (J)"));
		else if (asker)
			t = UnicodeString(UA_T(L"\u0427\u0415\u041a\u0410\u0404\u041c\u041e \u041d\u0410 \u0414\u0420\u0423\u0413\u0410", L"WAITING FOR A FRIEND"));
		else
			t = UnicodeString(s_aim == AIM_STRIKE ? UA_T(L"\u041a\u041b\u0410\u0426\u041d\u0418, \u041a\u0423\u0414\u0418 \u0411\u0418\u0422\u0418", L"CLICK WHERE TO HIT") : UA_T(L"\u0423\u0414\u0410\u0420\u0418\u0422\u0418 \u0420\u0410\u0417\u041e\u041c", L"STRIKE TOGETHER"));
		plate(TXT_ST_STRIKE, ST_STRIKE, asker ? asker != me : ready, s_aim == AIM_STRIKE, t);
	}

	void cross( Int x, Int y, Int size, Color c )
	{
		const Real w = UAHud_barScale() > 1.5f ? 3.0f : 2.0f;
		const Int gap = size / 3;
		for (Int sx = -1; sx <= 1; sx += 2)
			for (Int sy = -1; sy <= 1; sy += 2)
			{
				TheDisplay->drawLine(x + sx * size, y + sy * size, x + sx * size, y + sy * gap, w, c);
				TheDisplay->drawLine(x + sx * size, y + sy * size, x + sx * gap, y + sy * size, w, c);
			}
	}

	/// the good, order or card that is aimed with a circle, -1 = something else is aimed
	Int aimedGood()
	{
		switch (s_aim)
		{
			case AIM_STRONG: case AIM_ORDER: case AIM_CARD: return s_aimGood;
			case AIM_REPAIR: return UASHOP_REPAIR;
			case AIM_SMOKE: return UASHOP_SMOKE;
			case AIM_TOURNIQUET: return UASHOP_TOURNIQUET;
			case AIM_DRONEGUN: return UASHOP_DRONEGUN;
			case AIM_JAMGUN: return UASHOP_JAMGUN;
			default: return -1;
		}
	}

	/// a click under the mouse would do nothing; asked once for each frame of the match and place of the mouse
	Bool aimRefused( UnicodeString *why )
	{
		static UnsignedInt s_frame = 0;
		static ICoord2D s_mouse = { -1, -1 };
		static Int s_what = -1, s_good = -1;
		static Bool s_no = FALSE;
		static UnicodeString s_why;
		const Player *me = staffPlayer();
		if (s_aim == AIM_NOTHING || !me || !TheMouse || !TheMouse->getMouseStatus())
			return FALSE;
		const ICoord2D mouse = TheMouse->getMouseStatus()->pos;
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (frame != s_frame || mouse.x != s_mouse.x || mouse.y != s_mouse.y || s_aim != s_what || s_aimGood != s_good)
		{
			s_frame = frame; s_mouse = mouse; s_what = s_aim; s_good = s_aimGood;
			s_no = FALSE;
			s_why.clear();
			Coord3D at;
			if (aimedGood() >= 0)
				s_no = TheTacticalView->screenToTerrain(&mouse, &at) && !UAShop_mayUse(me, aimedGood(), &at, &s_why);
			else if (s_aim == AIM_MINES || s_aim == AIM_MARK)
			{
				const Drawable *d = TheTacticalView->pickDrawable(&mouse, FALSE, PICK_TYPE_SELECTABLE);
				const Object *obj = d ? d->getObject() : nullptr;
				s_no = !(s_aim == AIM_MINES ? UAShop_canMine(me, obj) : UACoalition_canMark(me, obj));
				s_why = UnicodeString(s_aim == AIM_MINES ? UA_T(L"\u0412\u0438\u0431\u0435\u0440\u0456\u0442\u044c \u0441\u0432\u043e\u044e \u0431\u0443\u0434\u0456\u0432\u043b\u044e \u0431\u0435\u0437 \u043c\u0456\u043d", L"Choose a building of your side without mines") : UA_T(L"\u0412\u0438\u0431\u0435\u0440\u0456\u0442\u044c \u0432\u043e\u0440\u043e\u0433\u0430", L"Choose an enemy"));
			}
		}
		if (why)
			*why = s_why;
		return s_no;
	}

	/// a few words on a small plate under the mouse
	void aimWords( const UnicodeString& why, const ICoord2D& mouse, Bool calm = FALSE )
	{
		const Real k = UAHud_barScale();
		DisplayString *t = text(TXT_AIM_WHY, font(17, TRUE), why);
		Int w, h;
		t->getSize(&w, &h);
		const Int padX = (Int)(14 * k), padY = (Int)(7 * k);
		IRegion2D r;
		r.lo.x = max(0, min(mouse.x - w / 2 - padX, (Int)TheDisplay->getWidth() - w - 2 * padX));
		r.lo.y = mouse.y + (Int)(56 * k);
		r.hi.x = r.lo.x + w + 2 * padX;
		r.hi.y = r.lo.y + h + 2 * padY;
		TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, calm ? GameMakeColor(10, 16, 9, 200) : GameMakeColor(24, 9, 6, 215));
		TheDisplay->drawFillRect(r.lo.x, r.lo.y, max(2, (Int)(4 * k)), r.hi.y - r.lo.y, calm ? GREEN : GameMakeColor(255, 86, 60, 255));
		t->draw(r.lo.x + padX, r.lo.y + padY, calm ? LIGHT : GameMakeColor(255, 214, 200, 255), SHADE);
	}

	const WideChar *s_refused = nullptr;
	UnsignedInt s_refusedAt = 0;

	/// marked targets, the place of the strike and the question to this player, over the map
	void drawStaff()
	{
		const Player *me = staffPlayer();
		if (!me)
			return;
		const Real k = UAHud_barScale();
		const Int floor = hudY(UAR_ArtCentre.y0);
		const Color red = GameMakeColor(255, 86, 60, 255);
		ICoord2D s;
		UACoalitionMark marks[UACOALITION_FRIENDS + 1];
		const Int n = UACoalition_marks(UAHud_side(me), marks);
		for (Int i = 0; i < n; ++i)
		{
			Coord3D at = *marks[i].target->getPosition();
			at.z += marks[i].target->getGeometryInfo().getMaxHeightAbovePosition() * 0.5f;
			if (TheTacticalView->worldToScreenTriReturn(&at, &s) == View::WTS_INSIDE_FRUSTUM && s.y < floor)
				cross(s.x, s.y, (Int)((30 + marks[i].framesLeft % LOGICFRAMES_PER_SECOND / 5) * k), red);
		}
		Coord3D where;
		if (UACoalition_asks(UAHud_side(me), &where) && TheTacticalView->worldToScreenTriReturn(&where, &s) == View::WTS_INSIDE_FRUSTUM && s.y < floor)
			cross(s.x, s.y, (Int)(46 * k), AMBER);
		if (s_refused && timeGetTime() - s_refusedAt > 2500)
			s_refused = nullptr;
		if (s_refused && s_aim == AIM_NOTHING && TheMouse && TheMouse->getMouseStatus())
			aimWords(UnicodeString(s_refused), TheMouse->getMouseStatus()->pos);
		if (s_aim == AIM_DIG && TheMouse && TheMouse->getMouseStatus())
		{
			UnicodeString words;
			const Bool no = UADigAim_words(&words);
			aimWords(words, TheMouse->getMouseStatus()->pos, !no);
		}
		else if (s_aim == AIM_ASSAULT && TheMouse && TheMouse->getMouseStatus())
		{
			UnicodeString words;
			UATacticsAim_words(&words);
			aimWords(words, TheMouse->getMouseStatus()->pos, TRUE);
		}
		else if (s_aim != AIM_NOTHING && TheMouse && TheMouse->getMouseStatus())
		{
			UnicodeString why;
			const ICoord2D mouse = TheMouse->getMouseStatus()->pos;
			const Bool no = aimRefused(&why);
			cross(mouse.x, mouse.y, (Int)((s_aim == AIM_MARK || s_aim == AIM_MINES ? 24 : 46) * k), no || s_aim == AIM_MARK ? red : s_aim == AIM_REPAIR || s_aim == AIM_SMOKE || s_aim == AIM_TOURNIQUET || s_aim == AIM_DRONEGUN || s_aim == AIM_JAMGUN || s_aim == AIM_STRONG || s_aim == AIM_PONTOON || s_aim == AIM_ORDER || s_aim == AIM_CARD || s_aim == AIM_MINES ? GREEN : AMBER);
			if (no && !why.isEmpty())
				aimWords(why, mouse);
			// the trenches that a card may go to stand in brackets too, the one that a click takes in brighter ones
			Coord3D places[24];
			Int chosen;
			const Int p = UAHud_aimPlaces(places, (Int)ARRAY_SIZE(places), &chosen);
			for (Int i = 0; i < p; ++i)
				if (TheTacticalView->worldToScreenTriReturn(&places[i], &s) == View::WTS_INSIDE_FRUSTUM && s.y < floor)
					cross(s.x, s.y, (Int)((i == chosen ? 78 : 60) * k), i == chosen ? GREEN : GameMakeColor(140, 190, 120, 120));
		}
		if (const Player *asker = staffAsker())
		{
			const Int w = (Int)(470 * k), h = (Int)(62 * k), y = (Int)(250 * k);
			IRegion2D r;
			r.lo.x = ((Int)TheDisplay->getWidth() - w) / 2; r.lo.y = y; r.hi.x = r.lo.x + w; r.hi.y = y + h;
			UAHud_plate("UA_HPanel", r);
			IRegion2D upper = r, lower = r;
			upper.lo.y += h / 10; upper.hi.y = lower.lo.y = y + h / 2; lower.hi.y -= h / 10;
			UnicodeString t;
			t.format(UA_T(L"%ls \u043f\u0440\u043e\u043f\u043e\u043d\u0443\u0454 \u0441\u043f\u0456\u043b\u044c\u043d\u0438\u0439 \u0443\u0434\u0430\u0440", L"%ls proposes a joint strike"), UACoalition_name(asker).str());
			centred(TXT_ST_ASK, upper, 17, TRUE, t, LIGHT);
			centred(TXT_ST_ASK2, lower, 17, TRUE, UnicodeString(UA_T(L"\u041d\u0430\u0442\u0438\u0441\u043d\u0456\u0442\u044c J, \u0449\u043e\u0431 \u043f\u043e\u0433\u043e\u0434\u0438\u0442\u0438\u0441\u044f", L"Press J to agree")), AMBER);
		}
	}

	void updateStaff()
	{
		const Player *me = staffPlayer();
		if (s_staffButton && s_staffButton->winIsHidden() != (me == nullptr))
		{
			s_staffButton->winHide(me == nullptr);
			place(s_shopButton, shopRect());
		}
		if (!me || s_master->winIsHidden())
		{
			openStaff(FALSE);
			s_aim = AIM_NOTHING;
		}
		if (s_aim != AIM_NOTHING && TheInGameUI->getGUICommand())
			s_aim = AIM_NOTHING;		// another button wants a place on the map
		if (s_aim == AIM_DIG && UADigAim_men() == 0)
			s_aim = AIM_NOTHING;
		if (s_aim == AIM_ASSAULT && UATacticsAim_men() == 0)
			s_aim = AIM_NOTHING;
		if (s_aim != AIM_DIG)
			UADigAim_drop();
		if (s_aim != AIM_ASSAULT)
			UATacticsAim_drop();
	}
}

void UAHud_refused( const wchar_t *why )
{
	s_refused = why;
	s_refusedAt = timeGetTime();
}

//-------------------------------------------------------------------------------------------------
// ---- levels of the armies (UALevels.h): the level in the place of the star, the window of the choice, the cards above the right plate
namespace
{
	const UAHudRect LV_PANEL = { 437.0f, 366.0f, 1483.0f, 832.0f }, LV_LATER = { 1356.0f, 380.0f, 1458.0f, 416.0f };
	const Real LV_CARD = 312.0f, LV_GAP = 27.0f, LV_TOP = 430.0f, LV_PICTURE = 193.0f, LV_TILE = 76.0f, LV_STEP = 86.0f;
	const Color GOLD = GameMakeColor(255, 198, 90, 255), PAPER = GameMakeColor(239, 236, 226, 255), FAINT = GameMakeColor(185, 192, 171, 255);
	DisplayString *s_cardWords[UALEVELS_CARDS] = {};
	Bool s_levelsShown = FALSE;

	/// the window stands in the middle, above the tiles of the groups
	IRegion2D midArea( const UAHudRect& r )
	{
		const Real k = UAHud_barScale(), mid = 0.5f * TheDisplay->getWidth();
		IRegion2D out;
		out.lo.x = (Int)(mid + (r.x0 - 960.0f) * k + 0.5f); out.lo.y = hudY(r.y0 - 130.0f);
		out.hi.x = (Int)(mid + (r.x1 - 960.0f) * k + 0.5f); out.hi.y = hudY(r.y1 - 130.0f);
		return out;
	}

	Bool levelOpen() { return s_choice && !s_choice->winIsHidden(); }

	UAHudRect cardRect( Int place )
	{
		const Real x = LV_PANEL.x0 + 28.0f + place * (LV_CARD + LV_GAP);
		const UAHudRect r = { x, LV_TOP, x + LV_CARD, LV_PANEL.y1 - 24.0f };
		return r;
	}

	/// the card that was taken first stands at the right, over the corner of the plate.
	UAHudRect cardTile( Int nth )
	{
		const Real x1 = 1908.0f - nth * LV_STEP, y1 = UAR_ArtRight.y0 - 12.0f;
		const UAHudRect r = { x1 - LV_TILE, y1 - LV_TILE, x1, y1 };
		return r;
	}

	/// on the screen. The row never moves (Kubeek, 27 Dec 2026): an open panel lies over it and takes the clicks
	IRegion2D tileArea( const UAHudRect& r ) { return area(r, FALSE); }

	Bool underPanel()
	{
		for (GameWindow *w : { s_shop, s_staff, s_field })
			if (w && !w->winIsHidden())
			{
				IRegion2D r;
				w->winGetScreenPosition(&r.lo.x, &r.lo.y);
				w->winGetSize(&r.hi.x, &r.hi.y);
				r.hi.x += r.lo.x;
				r.hi.y += r.lo.y;
				if (mouseIn(r))
					return TRUE;
			}
		return FALSE;
	}

	Int cardsTaken( const Player *me, Int out[UALEVELS_CARDS] )
	{
		Int n = 0;
		for (Int i = 0; i < UALEVELS_CARDS; ++i)
			if (UALevels_grade(me, UALevels_card(me, i)) > 0)
				out[n++] = UALevels_card(me, i);
		return n;
	}

	void openLevels( Bool open )
	{
		if (!s_choice || open == levelOpen())
			return;
		s_choice->winHide(!open);
		if (open)
			s_choice->winBringToTop();
	}

	/// three small bars: how strong the card is; next = the one that would come now
	void pips( Real x, Real y, Real wide, Real high, Int has, Bool next, Bool moving )
	{
		for (Int i = 0; i < UALEVELS_GRADES; ++i)
		{
			const UAHudRect at = { x + i * (wide + 4.0f), y, x + i * (wide + 4.0f) + wide, y + high };
			const IRegion2D r = area(at, moving);
			const Bool on = i < has, now = next && i == has;
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, on ? GameMakeColor(242, 172, 52, 255) : now ? GameMakeColor(107, 74, 20, 255) : GameMakeColor(28, 32, 24, 235));
			TheDisplay->drawOpenRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, 1.0f, on || now ? GOLD : GameMakeColor(96, 104, 84, 255));
		}
	}

	void cardPicture( Int card, const IRegion2D& r, Int cut )
	{
		TheDisplay->uaCutCorners(r, (Real)cut);
		TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor(8, 10, 6, 255));
		drawPicture(UALevels_picture(card), r);
		TheDisplay->uaCutCorners(r, 0.0f);
	}

	/// experience runs round the sign of the level, clockwise from its top: 40 pictures made by tools/front/hud.py
	void levelRing( Real cx, Real cy, Real k, Real part, Color colour )
	{
		enum { STEPS = 40 };
		const Int step = part >= 1.0f ? (Int)STEPS : min((Int)STEPS - 1, (Int)ceilf(part * STEPS));
		if (step <= 0)
			return;
		AsciiString name;
		name.format("UA_HRing%d", step);
		if (const Image *ring = picture(name.str()))
			TheDisplay->drawImage(ring, (Int)(cx - 34 * k), (Int)(cy - 38 * k), (Int)(cx + 34 * k), (Int)(cy + 38 * k), colour);
	}

	void levelDraw( GameWindow *, WinInstanceData * )
	{
		const Player *me = ThePlayerList->getLocalPlayer();
		if (!me || !UALevels_on())
			return;
		const IRegion2D r = area(UAR_General);
		const Real k = (r.hi.y - r.lo.y) / 74.0f;				// the sign is drawn 74 high by tools/front/hud.py
		const Bool waits = UALevels_free(me) > 0, over = mouseIn(r);
		const Int level = UALevels_level(me);
		const Real cx = (r.lo.x + r.hi.x) * 0.5f, cy = (r.lo.y + r.hi.y) * 0.5f;
		const UnsignedInt now = timeGetTime();
		static Int s_known = 0;
		static UnsignedInt s_since = 0;
		if (level != s_known)
		{
			s_since = level == s_known + 1 ? now : 0;
			s_known = level;
		}
		const Real fresh = s_since && now - s_since < 2500 ? 1.0f - (now - s_since) / 2500.0f : 0.0f;		// a new level flares up and fades
		const Real wave = waits && !levelOpen() ? 0.5f + 0.5f * sinf((now % 100000u) * 0.005f) : 0.0f;		// a choice waits: it breathes until somebody looks
		if (const Image *glow = waits && !levelOpen() || fresh > 0.0f ? picture("UA_HLevelGlow") : nullptr)
		{
			const Int half = (Int)(66 * k * (1.0f + 0.25f * fresh));
			const Real strong = max(fresh, waits && !levelOpen() ? 0.35f + 0.65f * wave : 0.0f);
			TheDisplay->drawImage(glow, (Int)cx - half, (Int)cy - half, (Int)cx + half, (Int)cy + half, GameMakeColor(255, 255, 255, (Int)(255 * strong)));
		}
		if (const Image *sign = picture(over || levelOpen() || wave > 0.5f ? "UA_HLevelHi" : "UA_HLevel"))
			TheDisplay->drawImage(sign, (Int)(cx - 41 * k), (Int)(cy - 44 * k), (Int)(cx + 41 * k), (Int)(cy + 44 * k));
		levelRing(cx, cy, k, level >= UALEVELS_CROWN ? 1.0f : UALevels_part(me), GameMakeColor(255, 243, 200, 255));
		UnicodeString t;
		t.format(L"%d", level);
		centred(TXT_LV_NUMBER, r, 28, TRUE, t, CARVED, GameMakeColor(255, 226, 140, 120));
		if (over)
		{
			UnicodeString about;
			about.format(UA_T(L"\u0420\u0456\u0432\u0435\u043d\u044c %d\n", L"Level %d\n"), UALevels_level(me));
			if (UALevels_level(me) < UALEVELS_CROWN)
			{
				UnicodeString earned;
				earned.format(UA_T(L"\u0414\u043e\u0441\u0432\u0456\u0434: %d \u0437 %d\n", L"Experience: %d of %d\n"), me->getSkillPoints(), me->getSkillPointsLevelUp());
				about.concat(earned);
			}
			UnicodeString gain;
			gain.format(UA_T(L"\u0423\u0441\u044f \u0432\u0430\u0448\u0430 \u0442\u0435\u0445\u043d\u0456\u043a\u0430: +%d%% \u0448\u043a\u043e\u0434\u0438, +%d%% \u0437\u0434\u043e\u0440\u043e\u0432\u02bc\u044f.\n", L"All your vehicles: +%d%% damage, +%d%% health.\n"), UAExp_hitPercent(UALevels_level(me)), UAExp_healthPercent(UALevels_level(me)));
			about.concat(gain);
			about.concat(UALevels_level(me) >= UALEVELS_CROWN ? UA_T(L"\u041c\u043e\u0436\u043d\u0430 \u0431\u0443\u0434\u0443\u0432\u0430\u0442\u0438 \u0441\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u044e.", L"You may build the superweapon.")
				: waits ? UA_T(L"\u041e\u0431\u0435\u0440\u0456\u0442\u044c \u043a\u0430\u0440\u0442\u043a\u0443: \u043d\u043e\u0432\u0443 \u0430\u0431\u043e \u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0443.", L"Choose a card: a new one or a stronger one.")
				: UA_T(L"\u0414\u043e\u0441\u0432\u0456\u0434 \u0434\u0430\u044e\u0442\u044c: \u0437\u043d\u0438\u0449\u0435\u043d\u0456 \u0432\u043e\u0440\u043e\u0433\u0438, \u044f\u0449\u0438\u043a\u0438 (\u043d\u0430\u0439\u0431\u0456\u043b\u044c\u0448\u0435 \u0437 \u043b\u0456\u0441\u0443), \u0437\u0430\u0445\u043e\u043f\u043b\u0435\u043d\u0456 \u043c\u0456\u0441\u0446\u044f, \u043e\u043a\u043e\u043f\u0438 \u0439 \u0434\u043e\u043f\u043e\u043c\u043e\u0433\u0430 \u0434\u0440\u0443\u0437\u044f\u043c. \u041d\u0430 \u043f\u02bc\u044f\u0442\u043e\u043c\u0443 \u0440\u0456\u0432\u043d\u0456 \u043c\u043e\u0436\u043d\u0430 \u0431\u0443\u0434\u0443\u0432\u0430\u0442\u0438 \u0441\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u044e.", L"Experience comes from destroyed enemies, supply boxes (most from the forest), captured places, trenches and help for friends. The fifth level allows the superweapon."));
			addKey(about, UASIDE_LEVEL);
			s_hint = about;
			s_hintColour = 0;
			s_hintArea = r;
		}
	}

	WindowMsgHandledType levelInput( GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		const WindowMsgHandledType blocked = GameWinBlockInput(window, msg, 0, 0);
		if (msg != GWM_LEFT_UP)
			return blocked;
		openLevels(!levelOpen());
		if (TheAudio)
		{
			AudioEventRTS click("GUIClick");
			TheAudio->addAudioEvent(&click);
		}
		return MSG_HANDLED;
	}

	void choiceDraw( GameWindow *, WinInstanceData * )
	{
		const Player *me = ThePlayerList->getLocalPlayer();
		if (!me || UALevels_card(me, 0) < 0)
			return;
		const Real k = UAHud_barScale();
		const Int level = UALevels_level(me);
		const Bool waits = UALevels_free(me) > 0;
		UAHud_plate("UA_HPanel", midArea(LV_PANEL));
		UnicodeString t;
		t.format(UA_T(L"\u0420\u0406\u0412\u0415\u041d\u042c %d", L"LEVEL %d"), level);
		const UAHudRect title = { LV_PANEL.x0 + 32.0f, 378.0f, LV_PANEL.x0 + 190.0f, 420.0f }, note = { LV_PANEL.x0 + 180.0f, 380.0f, LV_PANEL.x0 + 560.0f, 420.0f };
		centred(TXT_LV_TITLE, midArea(title), 28, TRUE, t, GOLD, SHADE, TRUE);
		centred(TXT_LV_NOTE, midArea(note), 18, FALSE, UnicodeString(waits ? UA_T(L"\u041e\u0431\u0435\u0440\u0456\u0442\u044c \u043e\u0434\u043d\u0443 \u043a\u0430\u0440\u0442\u043a\u0443", L"Choose one card") : level >= UALEVELS_CROWN ? UA_T(L"\u041c\u043e\u0436\u043d\u0430 \u0431\u0443\u0434\u0443\u0432\u0430\u0442\u0438 \u0441\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u044e", L"You may build the superweapon")
			: UA_T(L"\u041d\u043e\u0432\u0438\u0439 \u0432\u0438\u0431\u0456\u0440 \u043d\u0430 \u043d\u0430\u0441\u0442\u0443\u043f\u043d\u043e\u043c\u0443 \u0440\u0456\u0432\u043d\u0456", L"The next choice comes with the next level")), PAPER, SHADE, TRUE);
		for (Int i = 1; i <= UALEVELS_CROWN; ++i)			// the way through the match, the crown at its end
		{
			const UAHudRect at = { 1060.0f + (i - 1) * 50.0f, 382.0f, 1102.0f + (i - 1) * 50.0f, 414.0f };
			const IRegion2D r = midArea(at);
			const Bool on = i <= level;
			TheDisplay->uaCutCorners(r, 7.0f * k);
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, on ? GameMakeColor(240, 170, 56, 255) : GameMakeColor(36, 41, 31, 255));
			TheDisplay->uaCutCorners(r, 0.0f);
			if (i < UALEVELS_CROWN)
			{
				t.format(L"%d", i);
				centred(TXT_LV_STEP + i - 1, r, 20, TRUE, t, on ? CARVED : DIM, on ? GameMakeColor(255, 226, 140, 120) : SHADE);
				continue;
			}
			const Color c = on ? CARVED : DIM;
			const Int x = (r.lo.x + r.hi.x) / 2, y = r.hi.y - (Int)(8 * k), w = (Int)(11 * k), h = (Int)(15 * k);
			const Real thick = max(2.0f, 3.0f * k);
			TheDisplay->drawLine(x - w, y, x + w, y, thick, c);
			TheDisplay->drawLine(x - w, y, x - w, y - h, thick, c);
			TheDisplay->drawLine(x - w, y - h, x - w / 2, y - h / 2, thick, c);
			TheDisplay->drawLine(x - w / 2, y - h / 2, x, y - h, thick, c);
			TheDisplay->drawLine(x, y - h, x + w / 2, y - h / 2, thick, c);
			TheDisplay->drawLine(x + w / 2, y - h / 2, x + w, y - h, thick, c);
			TheDisplay->drawLine(x + w, y - h, x + w, y, thick, c);
		}
		const IRegion2D later = midArea(LV_LATER);
		UAHud_plate(mouseIn(later) ? "UA_HKeyHi" : "UA_HKey", later);
		centred(TXT_LV_LATER, later, 17, TRUE, UnicodeString(waits ? UA_T(L"\u041f\u041e\u0422\u0406\u041c", L"LATER") : UA_T(L"\u0417\u0410\u041a\u0420\u0418\u0422\u0418", L"CLOSE")), LIGHT);

		for (Int i = 0; i < UALEVELS_CARDS; ++i)
		{
			const Int card = UALevels_card(me, i), grade = UALevels_grade(me, card);
			const UAHudRect c = cardRect(i);
			const IRegion2D r = midArea(c);
			const Bool full = grade >= UALEVELS_GRADES, may = waits && !full, over = may && mouseIn(r);
			const Int cut = (Int)(11 * k), in = max(2, (Int)(3 * k));
			TheDisplay->uaCutCorners(r, (Real)cut);
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, over ? GameMakeColor(38, 34, 20, 255) : GameMakeColor(20, 24, 17, 255));
			const IRegion2D pic = { { r.lo.x + in, r.lo.y + in }, { r.hi.x - in, midArea(UAHudRect{ c.x0, c.y0 + LV_PICTURE, c.x1, c.y1 }).lo.y } };
			drawPicture(UALevels_picture(card), pic);
			if (!may && grade == 0)
				TheDisplay->drawFillRect(pic.lo.x, pic.lo.y, pic.hi.x - pic.lo.x, pic.hi.y - pic.lo.y, GameMakeColor(10, 12, 8, 120));
			TheDisplay->uaCutCorners(r, 0.0f);
			TheDisplay->drawFillRect(pic.lo.x, pic.hi.y, pic.hi.x - pic.lo.x, max(1, (Int)(2 * k)), over ? GOLD : GameMakeColor(74, 79, 67, 255));
			outline(r, cut, over ? max(2.0f, 3.5f * k) : max(1.0f, 2.0f * k), over ? GOLD : GameMakeColor(122, 128, 110, 255));
			const Real left = c.x0 + 18.0f, right = c.x1 - 12.0f, y = c.y0 + LV_PICTURE;
			centred(TXT_LV_NAME + i, midArea(UAHudRect{ left, y + 8.0f, right, y + 44.0f }), 25, TRUE, UALevels_name(card), over ? GOLD : PAPER, SHADE, TRUE);
			if (!s_cardWords[i])
				s_cardWords[i] = TheDisplayStringManager->newDisplayString();
			DisplayString *words = s_cardWords[i];
			const IRegion2D body = midArea(UAHudRect{ left, y + 46.0f, right, c.y1 - 50.0f });
			if (words->getFont() != font(16, FALSE))
				words->setFont(font(16, FALSE));
			words->setWordWrap(body.hi.x - body.lo.x);
			if (words->getText().compare(UALevels_words(card)) != 0)
				words->setText(UALevels_words(card));
			words->draw(body.lo.x, body.lo.y, GameMakeColor(223, 224, 212, 255), SHADE);
			pips(left, c.y1 - 46.0f, 27.0f, 9.0f, grade, may, FALSE);
			if (full)
				t = UnicodeString(UA_T(L"\u041d\u0430\u0439\u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0430", L"As strong as it gets"));
			else if (grade == 0)
				t = UnicodeString(UA_T(L"\u041d\u043e\u0432\u0430 \u043a\u0430\u0440\u0442\u043a\u0430", L"New card"));
			else
			{
				t = UnicodeString(UA_T(L"\u041f\u043e\u0441\u0438\u043b\u0438\u0442\u0438: ", L"Stronger: "));
				t.concat(UALevels_more(card, grade + 1));
			}
			if (over)
			{
				UnicodeString key;
				key.format(L"%d", i + 1);
				t = UnicodeString(UA_T(L"\u041a\u043b\u0430\u0432\u0456\u0448\u0430: ", L"Key: "));
				t.concat(key);
			}
			centred(TXT_LV_TAG + i, midArea(UAHudRect{ left, c.y1 - 34.0f, right, c.y1 - 8.0f }), 15, FALSE, t, grade > 0 && !full ? GOLD : FAINT, SHADE, TRUE);
		}
	}

	Bool takeCard( const Player *me, Int card )
	{
		if (UALevels_free(me) <= 0 || UALevels_grade(me, card) >= UALEVELS_GRADES)
			return FALSE;
		Coord3D nowhere;
		nowhere.zero();
		shopOrder(UALEVELS_TAKE + card, INVALID_ID, nowhere);
		if (UALevels_free(me) <= 1)
			openLevels(FALSE);
		return TRUE;
	}

	WindowMsgHandledType choiceInput( GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		const WindowMsgHandledType blocked = GameWinBlockInput(window, msg, 0, 0);
		if (msg != GWM_LEFT_UP)
			return blocked;
		const Player *me = ThePlayerList->getLocalPlayer();
		Bool did = mouseIn(midArea(LV_LATER));
		if (did)
			openLevels(FALSE);
		for (Int i = 0; i < UALEVELS_CARDS && !did; ++i)
		{
			const Int card = UALevels_card(me, i);
			did = card >= 0 && mouseIn(midArea(cardRect(i))) && takeCard(me, card);
		}
		if (did && TheAudio)
		{
			AudioEventRTS click("GUIClick");
			TheAudio->addAudioEvent(&click);
		}
		return MSG_HANDLED;
	}

	/// what he has taken: a click, then a place on the map
	void cardsDraw( GameWindow *, WinInstanceData * )
	{
		const Player *me = ThePlayerList->getLocalPlayer();
		Int cards[UALEVELS_CARDS];
		const Int n = me ? cardsTaken(me, cards) : 0;
		const Real k = UAHud_barScale();
		for (Int i = 0; i < n; ++i)
		{
			const UAHudRect at = cardTile(i);
			const IRegion2D r = tileArea(at);
			const Int card = cards[i], wait = UALevels_wait(me, card), grade = UALevels_grade(me, card), cut = (Int)(9 * k);
			const Bool over = mouseIn(r) && !underPanel(), aims = s_aim == AIM_CARD && s_aimGood == UALEVELS_USE + card;
			cardPicture(card, r, cut);
			UnicodeString why;
			const Bool idle = wait == 0 && !UAShop_mayUse(me, UALEVELS_USE + card, nullptr, &why);		// there is no place for it now
			if (idle)
			{
				TheDisplay->uaCutCorners(r, (Real)cut);
				TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor(10, 12, 8, 170));
				TheDisplay->uaCutCorners(r, 0.0f);
			}
			if (wait > 0)
			{
				TheDisplay->uaCutCorners(r, (Real)cut);
				TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, (Int)((r.hi.y - r.lo.y) * min(1.0f, (Real)wait / UACards_again(card))), GameMakeColor(8, 10, 8, 190));
				TheDisplay->uaCutCorners(r, 0.0f);
				centred(TXT_LV_WAIT + i, r, 21, TRUE, clockText(wait), LIGHT);
			}
			else if (over && !idle)
				glow(r, cut);
			outline(r, cut, aims ? max(2.0f, 4.0f * k) : max(1.0f, 2.4f * k), aims || (over && wait == 0 && !idle) ? GOLD : wait == 0 && !idle ? GameMakeColor(214, 160, 66, 255) : GameMakeColor(110, 116, 98, 255));
			pips(at.x0 + 5.0f, at.y1 - 11.0f, 19.0f, 7.0f, grade, FALSE, FALSE);
			if (over)
			{
				UnicodeString about = UALevels_name(card);
				about.concat(L"\n");
				about.concat(UALevels_words(card));
				for (Int g = 2; g <= grade; ++g)
				{
					about.concat(g == 2 ? UA_T(L"\n\u041f\u043e\u0441\u0438\u043b\u0435\u043d\u043e: ", L"\nStronger: ") : L", ");
					about.concat(UALevels_more(card, g));
				}
				UnicodeString again;
				again.format(UA_T(L"\n\u041f\u043e\u0432\u0442\u043e\u0440\u043d\u043e \u0447\u0435\u0440\u0435\u0437 %ls", L"\nAgain after %ls"), clockText(UACards_again(card)).str());
				about.concat(again);
				if (idle)
				{
					about.concat(UA_T(L"\n\n\u0417\u0430\u0440\u0430\u0437 \u043d\u0456: ", L"\n\nNot now: "));
					about.concat(why);
				}
				addKey(about, strikeKey(i));
				s_hint = about;
				s_hintColour = 0;
				s_hintArea = r;
			}
		}
	}

	void useCard( const Player *me, Int card )
	{
		if (UALevels_wait(me, card) != 0)
		{
			UAWatch_clickGood(UALEVELS_USE + card);
			return;
		}
		if (!UAShop_mayUse(me, UALEVELS_USE + card, nullptr, nullptr))
		{
			UASound_ui("GUIClickDisabled");
			return;
		}
		if (UACards_radius(card, UALevels_grade(me, card)) > 0.0f)
		{
			s_aimGood = UALEVELS_USE + card;
			staffAim(AIM_CARD);
		}
		else
		{
			Coord3D nowhere;
			nowhere.zero();
			shopOrder(UALEVELS_USE + card, INVALID_ID, nowhere);
		}
		UASound_ui("GUIClick");
	}

	WindowMsgHandledType cardsInput( GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		const WindowMsgHandledType blocked = GameWinBlockInput(window, msg, 0, 0);
		if (msg != GWM_LEFT_UP)
			return blocked;
		const Player *me = ThePlayerList->getLocalPlayer();
		Int cards[UALEVELS_CARDS];
		const Int n = me ? cardsTaken(me, cards) : 0;
		for (Int i = 0; i < n; ++i)
		{
			if (mouseIn(tileArea(cardTile(i))))
				useCard(me, cards[i]);
		}
		return MSG_HANDLED;
	}

	// ---- what he has called in, beside the tiles (UAWatch.h)
	void calledDraw( GameWindow *window, WinInstanceData * ) { UAWatch_draw(placeOf(window)); }

	WindowMsgHandledType calledInput( GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		const WindowMsgHandledType blocked = GameWinBlockInput(window, msg, 0, 0);
		if (msg != GWM_LEFT_UP)
			return blocked;
		UAWatch_click(placeOf(window), TheMouse->getMouseStatus()->pos);
		if (TheAudio)
		{
			AudioEventRTS click("GUIClick");
			TheAudio->addAudioEvent(&click);
		}
		return MSG_HANDLED;
	}

	void updateCalled()
	{
		if (!s_called && !(s_called = plain(nullptr, calledInput, calledDraw)))
			return;
		Real wide = 0.0f, high = 0.0f;
		const Bool any = !s_master->winIsHidden() && UAWatch_size(&wide, &high);
		if (any)
		{
			// at the left of the taken cards, or of the column of powers
			Int cards[UALEVELS_CARDS];
			const Player *me = staffPlayer();
			const Int taken = me && s_levelsShown ? cardsTaken(me, cards) : 0;
			const Real x1 = taken > 0 ? cardTile(taken - 1).x0 - 12.0f : 1814.0f, y1 = UAR_ArtRight.y0 - 12.0f;
			const UAHudRect r = { x1 - wide, y1 - high, x1, y1 };
			place(s_called, tileArea(r));
		}
		if (s_called->winIsHidden() == any)
			s_called->winHide(!any);
	}

	// ---- the video report of a strike, at the left edge above the lines of the chat (UAReport.h)
	void reportDraw( GameWindow *window, WinInstanceData * ) { UAReport_draw(placeOf(window)); }

	WindowMsgHandledType reportInput( GameWindow *window, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		const WindowMsgHandledType blocked = GameWinBlockInput(window, msg, 0, 0);
		if (msg != GWM_LEFT_UP)
			return blocked;
		UAReport_click(placeOf(window), TheMouse->getMouseStatus()->pos);
		return MSG_HANDLED;
	}

	void updateReport()
	{
		UAReport_update();
		if (!s_report && !(s_report = plain(nullptr, reportInput, reportDraw)))
			return;
		Real wide = 0.0f, high = 0.0f;
		const Bool any = UAReport_size(&wide, &high) && !s_master->winIsHidden();
		if (any)
		{
			const Real x0 = UAR_Radar.x0 + 3.0f, y1 = 590.0f;
			const UAHudRect r = { x0, y1 - high, x0 + wide, y1 };
			IRegion2D at = tileArea(r);
			// over the lines of events; it goes up for them, but not down again while it is there
			static Real s_up = 0.0f;
			const Int room = max(0, at.lo.y - (Int)TheDisplay->getHeight() * 16 / 100);
			const Real up = (Real)min(room, max(0, at.hi.y + (Int)(8 * UAHud_barScale()) - UAFeed_top()));
			s_up = s_report->winIsHidden() ? up : up > s_up ? min(up, s_up + max(1.0f, 0.25f * (up - s_up))) : s_up;
			at.lo.y -= (Int)s_up;
			at.hi.y -= (Int)s_up;
			place(s_report, at);
			UAReport_setPlace(at);
		}
		if (s_report->winIsHidden() == any)
			s_report->winHide(!any);
	}

	void makeLevels()
	{
		if (!s_level && (s_level = plain(s_master, levelInput, levelDraw)))
			s_level->winHide(TRUE);
		place(s_level, area(UAR_General));
		if (!s_choice && (s_choice = plain(nullptr, choiceInput, choiceDraw)))
			s_choice->winHide(TRUE);
		place(s_choice, midArea(LV_PANEL));
		if (!s_cards && (s_cards = plain(nullptr, cardsInput, cardsDraw)))
			s_cards->winHide(TRUE);
	}

	void updateLevels()
	{
		const Player *me = staffPlayer();
		const Bool on = UALevels_card(me, 0) >= 0;
		if (s_level && s_level->winIsHidden() == on)
		{
			s_level->winHide(!on);
			if (on)
				s_level->winBringToTop();
		}
		GameWindow *star = named("ButtonGeneral");
		if (on && star && !star->winIsHidden())
			star->winHide(TRUE);
		if (!on || s_master->winIsHidden())
			openLevels(FALSE);
		Int cards[UALEVELS_CARDS];
		const Int n = on && !s_master->winIsHidden() ? cardsTaken(me, cards) : 0;
		s_levelsShown = n > 0;
		if (s_cards)
		{
			if (n > 0)
			{
				const UAHudRect first = cardTile(0), last = cardTile(n - 1), all = { last.x0, first.y0, first.x1, first.y1 };
				place(s_cards, tileArea(all));
			}
			if (s_cards->winIsHidden() == (n > 0))
				s_cards->winHide(n == 0);
		}
	}
}

/// self-test: opens the window of the choice
void UAHud_levelsShow( Bool open ) { openLevels(open); }

/// a mouse event that no window took; TRUE when the staff waited for it
Bool UAHud_staffMouse( Int msg, const ICoord2D& mouse )
{
	if (s_aim == AIM_NOTHING || !staffPlayer())
		return FALSE;
	if (s_aim == AIM_DIG && (msg == GWM_LEFT_DOWN || msg == GWM_LEFT_DOUBLE_CLICK))
		UADigAim_press(mouse);
	if (s_aim == AIM_ASSAULT && (msg == GWM_LEFT_DOWN || msg == GWM_LEFT_DOUBLE_CLICK))
		UATacticsAim_press(mouse);
	switch (msg)
	{
		case GWM_LEFT_DOWN: case GWM_LEFT_DRAG: case GWM_LEFT_DOUBLE_CLICK: case GWM_RIGHT_DOWN: case GWM_RIGHT_DOUBLE_CLICK:
			return TRUE;
		case GWM_RIGHT_UP:
			s_aim = AIM_NOTHING;
			return TRUE;
		case GWM_LEFT_UP:
			break;
		default:
			return FALSE;
	}
	if (s_aim == AIM_DIG)
	{
		if (UADigAim_release(mouse))
			s_aim = AIM_NOTHING;
		else
			UASound_ui("GUIClickDisabled");		// the words under the mouse say why; the player may draw again
		return TRUE;
	}
	if (s_aim == AIM_ASSAULT)
	{
		if (UATacticsAim_release(mouse))
			s_aim = AIM_NOTHING;
		return TRUE;
	}
	Coord3D at;
	at.zero();
	if (s_aim == AIM_STRIKE)
	{
		if (TheTacticalView->screenToTerrain(&mouse, &at))
			staffOrder(UACOALITION_ASK, 0, 0, at);
		s_aim = AIM_NOTHING;
		return TRUE;
	}
	if (aimedGood() >= 0)
	{
		if (TheTacticalView->screenToTerrain(&mouse, &at))
		{
			if (!UAShop_mayUse(staffPlayer(), aimedGood(), &at, nullptr))		// the words under the mouse say why; he may choose another place
			{
				UASound_ui("GUIClickDisabled");
				return TRUE;
			}
			shopOrder(aimedGood(), INVALID_ID, at);
		}
		s_aim = AIM_NOTHING;
		return TRUE;
	}
	// a click beside a target waits for the next one
	if (s_aim == AIM_PONTOON)
	{
		if (!TheTacticalView->screenToTerrain(&mouse, &at))
			return TRUE;
		shopOrder(UASHOP_PONTOON, INVALID_ID, at);				// the shop says why it does not fit there
		UAPontoonLine line;
		if (UAPontoon_find(at, line) == UAPONTOON_DONE)
			s_aim = AIM_NOTHING;
		return TRUE;
	}
	const Drawable *d = TheTacticalView->pickDrawable(&mouse, FALSE, PICK_TYPE_SELECTABLE);
	const Object *obj = d ? d->getObject() : nullptr;
	if (s_aim == AIM_MINES)
	{
		if (UAShop_canMine(staffPlayer(), obj))
		{
			shopOrder(UASHOP_MINES, obj->getID(), at);
			s_aim = AIM_NOTHING;
		}
	}
	else if (UACoalition_canMark(staffPlayer(), obj))
	{
		staffOrder(UACOALITION_MARK, obj->getID(), 0, at);
		s_aim = AIM_NOTHING;
	}
	return TRUE;
}

/// the button "Dig in": the next line on the map is a trench; the button once more: here
void UAHud_aimDig()
{
	if (s_aim != AIM_DIG && staffPlayer())
	{
		staffAim(AIM_DIG);
		return;
	}
	s_aim = AIM_NOTHING;
	UADigAim_drop();
	UADigAim_order(std::vector<Coord3D>());
}
Bool UAHud_aimsDig() { return s_aim == AIM_DIG; }

/// the button of the assault: the next click on the map is its target; the button once more: no assault
void UAHud_aimAssault()
{
	if (s_aim != AIM_ASSAULT && staffPlayer())
		staffAim(AIM_ASSAULT);
	else
		s_aim = AIM_NOTHING;
}
Bool UAHud_aimsAssault() { return s_aim == AIM_ASSAULT; }

Bool UAHud_aimsOrder() { return s_aim == AIM_ORDER; }
Bool UAHud_aimsPontoon() { return s_aim == AIM_PONTOON; }

Bool UAHud_aims() { return s_aim != AIM_NOTHING; }
Bool UAHud_aimRefused() { return aimRefused(nullptr); }

Int UAHud_aimPlaces( Coord3D out[], Int most, Int *chosen )
{
	Coord3D at;
	*chosen = -1;
	return s_aim == AIM_CARD && TheMouse && TheMouse->getMouseStatus() && TheTacticalView->screenToTerrain(&TheMouse->getMouseStatus()->pos, &at)
		? UACards_trenches(ThePlayerList->getLocalPlayer(), s_aimGood - UALEVELS_USE, at, out, most, chosen) : 0;
}

Real UAHud_aimCircle( Coord3D *at )
{
	const Real radius = s_aim == AIM_CARD ? UACards_radius(s_aimGood - UALEVELS_USE, UALevels_grade(ThePlayerList->getLocalPlayer(), s_aimGood - UALEVELS_USE)) : s_aim == AIM_ORDER ? UAOrder_radius(s_aimGood) : s_aim == AIM_STRONG ? UAStrong_radius(s_aimGood) : s_aim == AIM_SMOKE ? UAFIELD_SMOKE_RADIUS : s_aim == AIM_REPAIR ? UASHOP_REPAIR_RADIUS : s_aim == AIM_TOURNIQUET ? UASHOP_TOURNIQUET_RADIUS : s_aim == AIM_DRONEGUN || s_aim == AIM_JAMGUN ? UASHOP_DRONEGUN_RADIUS : 0.0f;
	return radius > 0.0f && TheMouse && TheMouse->getMouseStatus() && TheTacticalView->screenToTerrain(&TheMouse->getMouseStatus()->pos, at) ? radius : 0.0f;
}

void UAHud_shopShow( Bool open )
{
	openShop(open);
}

void UAHud_escortOrder( Int kind, Bool all )
{
	const std::vector<ObjectID> machines = escortChoice().machines;
	Coord3D nowhere;
	nowhere.zero();
	for (size_t i = 0; i < machines.size() && (i == 0 || !all); ++i)
		shopOrder((all ? UAESCORT_ALL : UAESCORT_ONE) + kind, machines[i], nowhere);
}

/// Escape lets the choice of a place go, else the panel stays as it is
Bool UAHud_staffEscape()
{
	const Bool was = s_aim != AIM_NOTHING;
	s_aim = AIM_NOTHING;
	return was;
}

/// the consent key; does nothing while nobody asks, so the key keeps its other uses
/// Selects the next idle builder and shows the place, like the button with the helmet. Only this computer's selection changes.
Bool UAHud_workerKey( UnsignedByte key, UnsignedByte state )
{
	if (key == KEY_NONE || key != UASettings_actionKey(UAACTION_WORKER) || !BitIsSet(state, KEY_STATE_DOWN) || BitIsSet(state, KEY_STATE_CONTROL) || BitIsSet(state, KEY_STATE_ALT))
		return FALSE;
	const GameWindow *focus = TheWindowManager ? TheWindowManager->winGetFocus() : nullptr;
	if (focus && BitIsSet(const_cast<GameWindow *>(focus)->winGetStyle(), GWS_ENTRY_FIELD))
		return FALSE;
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!me || !me->isPlayerActive() || !UAHud_on() || !TheTacticalView || (TheShell && TheShell->isShellActive())
		|| !TheInGameUI || !TheInGameUI->getInputEnabled() || TheInGameUI->isQuitMenuVisible())
		return FALSE;
	if (TheInGameUI->getIdleWorkerCount() > 0)
	{
		TheInGameUI->selectNextIdleWorker();
		return TRUE;
	}
	static UnsignedInt s_said = 0;		// a key pressed again and again does not fill the screen
	if (s_said == 0 || timeGetTime() - s_said > 2500)
	{
		s_said = timeGetTime();
		TheInGameUI->message(UnicodeString(UA_T(L"\u0412\u0456\u043b\u044c\u043d\u0438\u0445 \u0431\u0443\u0434\u0456\u0432\u0435\u043b\u044c\u043d\u0438\u043a\u0456\u0432 \u043d\u0435\u043c\u0430\u0454", L"No idle builders")));
	}
	return TRUE;
}

Bool UAHud_staffKey()
{
	const GameWindow *focus = TheWindowManager ? TheWindowManager->winGetFocus() : nullptr;
	if (focus && BitIsSet(const_cast<GameWindow *>(focus)->winGetStyle(), GWS_ENTRY_FIELD))
		return FALSE;
	return staffAgree();
}

void UAHud_staffShow( Bool open ) { openStaff(open); }

Bool UAHud_spot( UAHudSpot what, IRegion2D *out )
{
	GameWindow *w = nullptr;
	switch (what)
	{
		case UASPOT_RADAR:	w = named("LeftHUD"); break;
		case UASPOT_GLYPH:	w = s_glyph; break;
		case UASPOT_POWER:	w = named("PowerWindow"); break;
		case UASPOT_MONEY:	w = named("MoneyDisplay"); break;
		case UASPOT_STAR:	w = UALevels_on() ? s_level : named("ButtonGeneral"); break;
		case UASPOT_WORKER:	w = named("ButtonIdleWorker"); break;
		case UASPOT_SHOP:	w = s_shopButton; break;
		case UASPOT_STAFF:	w = s_staffButton; break;
	}
	if (!s_master || s_master->winIsHidden() || !w || w->winIsHidden())
		return FALSE;
	*out = placeOf(w);
	return TRUE;
}

Bool UAHud_buildSpot( const ThingTemplate *building, IRegion2D *out )
{
	for (Int i = 1; i <= 14; ++i)
	{
		AsciiString name;
		name.format("ButtonCommand%2.2d", i);
		GameWindow *w = named(name.str());
		if (!w || w->winIsHidden() || (w->winGetParent() && w->winGetParent()->winIsHidden()))
			continue;
		const CommandButton *c = (const CommandButton *)GadgetButtonGetData(w);
		if (!c || c->getCommandType() != GUI_COMMAND_DOZER_CONSTRUCT || c->getThingTemplate() != building)
			continue;
		*out = placeOf(w);
		return TRUE;
	}
	return FALSE;
}

Bool UAHud_glyphReady()
{
	const CommandButton *c = s_glyph ? (const CommandButton *)GadgetButtonGetData(s_glyph) : nullptr;
	return c && shopObject() && waitFor(c) == 0;
}

Int UAHud_rightFree()
{
	Int free = tileArea(cardTile(0)).lo.y;
	if (shopOpen())
		free = min(free, (Int)shopArea(shopPlan().panel).lo.y);
	if (s_staff && !s_staff->winIsHidden())
		free = min(free, (Int)placeOf(s_staff).lo.y);
	return free - (Int)(8 * UAHud_barScale());
}

Bool UAHud_sidePanel() { return shopOpen() || (s_staff && !s_staff->winIsHidden()); }
Int UAHud_topEnd()
{
	return (Int)(124.0f * UAHud_barScale() + 0.5f);		// the clock and the lanes are on one plate
}
Int UAHud_rightTop() { return hudY(UAR_ArtRight.y0); }

/// a click on the world while nothing is selected that could get an order
void UAHud_worldClick( const ICoord2D& mouse )
{
	Coord3D at, ground;
	if (!s_field || !airfieldPlace(&at) || TheInGameUI->getGUICommand() || !TheTacticalView->screenToTerrain(&mouse, &ground))
		return;
	const Real x = (ground.x - at.x) / 165.0f, y = (ground.y - at.y) / 310.0f;
	if (x * x + y * y < 1.0f)
	{
		const Drawable *d = TheInGameUI->getFirstSelectedDrawable();
		const Object *o = d ? d->getObject() : nullptr;
		if (!o || !o->isLocallyControlled() || o->isKindOf(KINDOF_IMMOBILE))
			openAirfield(TRUE);
	}
	else
		openAirfield(FALSE);
}

//-------------------------------------------------------------------------------------------------
void UAHud_forget()
{
	forgetField();
	if (s_shop && TheWindowManager)
		TheWindowManager->winDestroy(s_shop);
	if (s_staff && TheWindowManager)
		TheWindowManager->winDestroy(s_staff);
	s_slots = nullptr;
	s_signWindow = nullptr;
	for (GameWindow *w : { s_choice, s_cards, s_called, s_report })
		if (w && TheWindowManager)
			TheWindowManager->winDestroy(w);
	s_level = s_choice = s_cards = s_called = s_report = nullptr;
	UAReport_forget();
	s_shop = s_master = s_glyph = s_night = s_tablet = s_shopButton = s_staff = s_staffButton = nullptr;
	for (Int i = 0; i < SHOP_ITEMS; ++i)
	{
		s_items[i] = nullptr;
		s_itemCommand[i] = nullptr;
	}
	s_kept.clear();
	s_replayHid.clear();
	for (size_t i = 0; i < ARRAY_SIZE(s_watch); ++i)
		s_watch[i] = nullptr;
}

void UAHud_reset()
{
	openShop(FALSE);
	openAirfield(FALSE);
	openStaff(FALSE);
	openLevels(FALSE);
	s_aim = AIM_NOTHING;
}

/// puts every window of the control bar in its place on our plates; runs after each change of the stock scheme
Bool ControlBar::uaUpgradeShown( Int i ) const { return m_rightHUDUpgradeCameos[i] && !m_rightHUDUpgradeCameos[i]->winIsHidden(); }

void ControlBar::uaHudLayout()
{
	if (!UAHud_on())
		return;
	s_master = m_contextParent[ CP_MASTER ];
	if (!s_master)
		return;

	// before anything moves: the first places of the context windows
	static const char *contexts[] = { "BeaconWindow", "UnderConstructionWindow", "ObserverPlayerInfoWindow", "ObserverPlayerListWindow", "OCLTimerWindow" };
	for (size_t i = 0; i < ARRAY_SIZE(contexts); ++i)
		if (GameWindow *w = named(contexts[i]))
			keep(w);

	s_masterY = hudY(UAR_ArtLeft.y0);
	m_defaultControlBarPosition.x = 0;
	m_defaultControlBarPosition.y = s_masterY;
	s_master->winSetPosition(0, s_masterY);
	s_master->winSetSize(TheDisplay->getWidth(), TheDisplay->getHeight() - s_masterY);

	// clicks go to the world everywhere but on the three plates
	const UAHudRect plateLeft = { 0, 760, 434, 1080 }, plateCentre = { 556, 846, 1364, 1080 }, plateRight = { 1572, 800, 1920, 1080 };
	GameWindow *centre = named("CenterBackground");
	place(centre, area(plateCentre));
	Int block = 0;
	for (GameWindow *w = s_master->winGetChild(); w; w = w->winGetNext())
	{
		if (w == centre || w->winGetChild() || w->winGetInputFunc() != GameWinBlockInput)
			continue;
		const AsciiString &n = w->winGetInstanceData()->m_decoratedNameString;
		if (n.isNotEmpty() && !n.endsWith(":"))
			continue;
		if (block < 2)
			place(w, area(block == 0 ? plateLeft : plateRight));
		else
			w->winHide(TRUE);
		++block;
	}

	// commands and the other contexts
	if (m_contextParent[ CP_COMMAND ])
		place(m_contextParent[ CP_COMMAND ], area(UAR_Commands));
	uaPackCommands();
	for (size_t i = 0; i < ARRAY_SIZE(contexts); ++i)
		fit(contexts[i], UAR_Commands);
	watchLayout();
	m_commandButtonBorderBuildColor = m_commandButtonBorderActionColor = GAME_COLOR_UNDEFINED;
	m_commandButtonBorderUpgradeColor = m_commandButtonBorderSystemColor = GAME_COLOR_UNDEFINED;

	// minimap, portrait with upgrades, build queue
	place("LeftHUD", UAR_Radar);
	const UAHudRect unit = { UAR_Portrait.x0, UAR_Portrait.y0, UAR_Portrait.x1, UAR_Upgrade[0].y1 };
	place(m_rightHUDWindow, area(unit));
	place(m_rightHUDUnitSelectParent, area(unit));
	place(m_rightHUDCameoWindow, area(UAR_Portrait));
	for (Int i = 0; i < MAX_RIGHT_HUD_UPGRADE_CAMEOS && i < (Int)ARRAY_SIZE(UAR_Upgrade); ++i)
		place(m_rightHUDUpgradeCameos[i], area(UAR_Upgrade[i]));
	if (GameWindow *queue = m_contextParent[ CP_BUILD_QUEUE ])
	{
		if (queue->winGetParent() != s_master)
			queue->winSetParent(s_master);
		place(queue, area(UAR_Queue));
		for (size_t i = 0; i < ARRAY_SIZE(UAR_Queue_); ++i)
		{
			AsciiString n; n.format("ButtonQueue%02d", (Int)i + 1);
			GameWindow *w = named(n.str());
			place(w, area(UAR_Queue_[i]));
			if (w)
				GadgetButtonSetDisabledImage(w, nullptr);
		}
	}

	// small buttons
	iconButton("ButtonOptions", UAR_Options, "Menu");
	iconButton("PopupCommunicator", UAR_Chat, "Chat");
	iconButton("ButtonPlaceBeacon", UAR_Beacon, "Ping");
	iconButton("ButtonIdleWorker", UAR_Worker, "Worker");
	iconButton("ButtonGeneral", UAR_General, "Star");
	m_generalButtonEnable = picture("UA_HStar");
	m_generalButtonHighlight = picture("UA_HStarHi");

	// money and power
	if (GameWindow *money = named("MoneyDisplay"))
	{
		UAHudRect right = UAR_Money;				// the banknote stands before the number
		right.x0 += 74.0f;
		place(money, area(right));
		money->winSetFont(font(33, TRUE));
		money->winSetEnabledTextColors(GameMakeColor(255, 196, 84, 255), SHADE);
		money->winSetTooltipFunc(nullptr);
	}
	place("PowerWindow", UAR_Power);
	if (GameWindow *power = named("PowerWindow"))
		power->winSetTooltipFunc(nullptr);

	// parts that our look does not have
	hide("ButtonLarge"); hide("ButtonSmall"); hide("ButtonMedium");
	hide("GeneralsExp"); hide("ExpBarForeground"); hide("WinUAttack");

	// the generals' powers panel: a plain dark plate
	if (GameWindow *science = m_contextParent[ CP_PURCHASE_SCIENCE ])
		science->winSetDrawFunc(UAHud_panelDraw);

	// our own buttons
	if (!s_glyph)
		if (const CommandButton *c = findCommandButton(GLYPH_BUTTON))
		{
			s_glyph = makeButton(s_master, c);
			if (s_glyph)
				s_glyph->winSetDrawFunc(glyphDraw);
		}
	place(s_glyph, area(UAR_Glyph));
	if (!s_night)
		if (const CommandButton *c = findCommandButton(NIGHT_BUTTON))
		{
			s_night = makeButton(s_master, c);
			if (s_night)
			{
				s_night->winSetDrawFunc(nightDraw);
				s_night->winSetTooltipFunc(nullptr);	// it has its own plate, see nightTip
			}
		}
	place(s_night, area(UAR_Night));
	if (!s_tablet)
	{
		s_tablet = TheWindowManager->winCreate(s_master, WIN_STATUS_ENABLED | WIN_STATUS_NO_FOCUS, 0, 0, 10, 10, nullptr, nullptr);
		if (s_tablet)
		{
			s_tablet->winSetInputFunc(tabletInput);
			s_tablet->winSetDrawFunc(tabletDraw);
		}
	}
	place(s_tablet, area(UAR_Tablet));
	if (!s_shopButton)
	{
		s_shopButton = TheWindowManager->winCreate(s_master, WIN_STATUS_ENABLED | WIN_STATUS_NO_FOCUS, 0, 0, 10, 10, nullptr, nullptr);
		if (s_shopButton)
		{
			s_shopButton->winSetInputFunc(shopButtonInput);
			s_shopButton->winSetDrawFunc(shopButtonDraw);
		}
	}
	if (!s_staffButton && (s_staffButton = plain(s_master, staffInput, staffButtonDraw)))
		s_staffButton->winHide(TRUE);
	place(s_staffButton, area(ST_BUTTON));
	place(s_shopButton, shopRect());
	if (!s_staff && (s_staff = plain(nullptr, staffInput, staffDraw)))
		s_staff->winHide(TRUE);
	place(s_staff, area(ST_PANEL, FALSE));
	if (!s_slots && (s_slots = plain(s_master, slotInput, slotDraw)))
		s_slots->winHide(TRUE);
	if (!s_signWindow && (s_signWindow = plain(s_master, signInput, slotDraw)))
		s_signWindow->winHide(TRUE);
	const UAHudRect slots = { UAR_Upgrade[UASHOP_SIGNS - UAESCORT_SLOTS].x0, UAR_Upgrade[0].y0, UAR_Upgrade[UASHOP_SIGNS - 1].x1, UAR_Upgrade[0].y1 };
	place(s_slots, area(slots));
	makeFieldWindows();
	makeLevels();

	if (!s_shop)
	{
		s_shop = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED | WIN_STATUS_NO_FOCUS, 0, 0, 10, 10, ControlBarSystem, nullptr);
		if (s_shop)
		{
			s_shop->winSetInputFunc(shopInput);
			s_shop->winSetDrawFunc(shopDraw);
			s_shop->winHide(TRUE);
			const CommandSet *goods = findCommandSet(SHOP_SET);
			for (Int i = 0, slot = 0; i < SHOP_ITEMS && slot < MAX_COMMANDS_PER_SET; ++slot)
			{
				const CommandButton *c = goods ? goods->getCommandButton(slot) : nullptr;
				if (!c || !c->getSpecialPowerTemplate() || UASalvo_isPower(c->getSpecialPowerTemplate()))
					continue;
				s_items[i] = makeButton(s_shop, c);
				if (!s_items[i])
					continue;
				s_items[i]->winSetDrawFunc(itemDraw);
				s_itemCommand[i++] = c;
			}
		}
	}
	if (s_shop)
	{
		placeShop();
	}
}

//-------------------------------------------------------------------------------------------------
/// a replay needs only the small map of all this; the bar of UAReplayBar.cpp takes the place of the rest

static void hideForReplay()
{
	static const char *const STAY[] = { "LeftHUD", "BackgroundMarker", "OnTopDraw" };
	for (GameWindow *w = s_master->winGetChild(); w; w = w->winGetNext())
	{
		Bool stay = BitIsSet(w->winGetStatus(), WIN_STATUS_HIDDEN);
		for (const char *name : STAY)
			if (GameWindow *s = named(name))
				stay = stay || w == s || w->winIsChild(s);
		if (stay)
			continue;
		w->winHide(TRUE);
		s_replayHid.push_back(w);
	}
}

static void showAfterReplay()
{
	for (GameWindow *w = s_master ? s_master->winGetChild() : nullptr; w; w = w->winGetNext())
		if (std::find(s_replayHid.begin(), s_replayHid.end(), w) != s_replayHid.end())
			w->winHide(FALSE);
	s_replayHid.clear();
}

void UAHud_update()
{
	if (!s_master || !UAHud_on() || !TheGameLogic || !TheInGameUI)
		return;
	if (UAReplay_on() || UASandbox_shown())
	{
		hideForReplay();
		return;
	}
	if (!s_replayHid.empty())
		showAfterReplay();
	updateField();
	updateStaff();
	updateLevels();
	UAWatch_update();
	updateCalled();
	updateReport();
	updateEscort();

	if (shopOpen())
	{
		// the panel goes away with the bar, without a shop, and as soon as a drone is picked and needs a place on the map
		Bool close = s_master->winIsHidden() || !shopObject();
		const CommandButton *pending = TheInGameUI->getGUICommand();
		Player *p = ThePlayerList->getLocalPlayer();
		const UnsignedInt money = p && p->getMoney() ? p->getMoney()->countMoney() : 0;
		for (Int i = 0; i < SHOP_ITEMS && !close; ++i)
		{
			if (!s_items[i])
				continue;
			if (pending && pending == s_itemCommand[i])
				close = TRUE;
			GadgetButtonSetEnabledImage(s_items[i], UAHud_sideImage(s_itemCommand[i]->getButtonImage()));
			s_items[i]->winEnable(waitFor(s_itemCommand[i]) == 0 && money >= UAShop_powerCost(s_itemCommand[i]->getSpecialPowerTemplate()));
		}
		if (close)
			openShop(FALSE);
	}

	if (s_tablet)
		s_tablet->winHide(!UAHud_fixedCamera());		// a map without its picture has no tablet
	if (s_night)
		s_night->winEnable(shopObject() && UABlackout_state(ThePlayerList->getLocalPlayer()) == UABLACKOUT_READY);
	if (s_glyph)
	{
		const CommandButton *c = (const CommandButton *)GadgetButtonGetData(s_glyph);
		s_glyph->winEnable(c && shopObject() && waitFor(c) == 0);
	}
}

//-------------------------------------------------------------------------------------------------
static void closeCells();

void UAHud_drawBack()
{
	if (UAReplay_on() || UASandbox_shown())
	{
		UAReplay_drawBack();
		return;
	}
	drawPicture("UA_HLeft", area(UAR_ArtLeft));
	drawPicture("UA_HCentre", area(UAR_ArtCentre));
	closeCells();
	drawPicture("UA_HRight", area(UAR_ArtRight));
}

static void drawPanelKeys();
static void drawTactic();
static void drawGroups();

void UAHud_drawFront()
{
	if (UAReplay_on())
	{
		UAReplay_drawFront();
		return;
	}
	if (UASandbox_shown())
	{
		UASandbox_drawFront();
		return;
	}
	Player *player = TheControlBar->getCurrentlyViewedPlayer();
	if (!player || !TheInGameUI)
		return;

	// an attack on the base: the frame of the minimap blinks red
	if (GameWindow *alarm = named("WinUAttack"))
	{
		if (!BitIsSet(alarm->winGetStatus(), WIN_STATUS_ENABLED))
		{
			const IRegion2D r = area(UAR_Radar);
			for (Int i = 0; i < 3; ++i)
			{
				const IRegion2D round = { { r.lo.x - i, r.lo.y - i }, { r.hi.x + i, r.hi.y + i } };
				outline(round, (Int)(CELL_CUT * UAHud_barScale()), 1.0f, GameMakeColor(255, 64, 44, 255));
			}
		}
	}

	drawGroups();
	drawTactic();
	drawPanelKeys();

	// defence button: ready or the time left
	const CommandButton *glyph = s_glyph ? (const CommandButton *)GadgetButtonGetData(s_glyph) : nullptr;
	const Int wait = glyph && shopObject() ? waitFor(glyph) : -1;
	if (wait == 0)
		centred(TXT_GLYPH, area(UAR_GlyphText), 13, TRUE, UnicodeString(UA_T(L"\u0413\u041e\u0422\u041e\u0412\u041e", L"READY")), GREEN);
	else if (wait > 0)
		centred(TXT_GLYPH, area(UAR_GlyphText), 18, TRUE, clockText(wait), AMBER);
	else
		centred(TXT_GLYPH, area(UAR_GlyphText), 12, TRUE, UnicodeString(L"\u2014"), DIM);

	// the selection: name and health
	Drawable *draw = TheInGameUI->getFirstSelectedDrawable();
	Object *obj = draw ? draw->getObject() : nullptr;
	if (obj)
	{
		const Int count = TheInGameUI->getSelectCount();
		UnicodeString name;
		if (count > 1)
			name.format(UA_T(L"\u0412\u0438\u0431\u0440\u0430\u043d\u043e: %d", L"Selected: %d"), count);
		else if (draw->getTemplate())
			name = draw->getTemplate()->getDisplayName();
		if (count == 1 || !UAHud_fixedCamera())
		{
			const IRegion2D n = area(UAR_Name);
			TheDisplay->drawFillRect(n.lo.x, n.lo.y, n.hi.x - n.lo.x, n.hi.y - n.lo.y, GameMakeColor(12, 14, 13, 214));
			centred(TXT_NAME, n, 15, TRUE, name, LIGHT);
		}
		// a building of the map without orders: what it is good for stands where the orders would be
		const UnicodeString good = count == 1 ? UATip_ofObject(obj) : UnicodeString::TheEmptyString;
		if (!good.isEmpty())
		{
			const IRegion2D c = area(UAR_Commands);
			const Int pad = (Int)(16 * UAHud_barScale());
			TheDisplay->drawFillRect(c.lo.x, c.lo.y, c.hi.x - c.lo.x, c.hi.y - c.lo.y, GameMakeColor(12, 14, 13, 236));
			DisplayString *d = text(TXT_GOOD_FOR, font(18, FALSE), good);
			d->setWordWrap(c.hi.x - c.lo.x - 2 * pad);
			Int gw, gh;
			d->getSize(&gw, &gh);
			d->draw(c.lo.x + pad, (c.lo.y + c.hi.y - gh) / 2, LIGHT, SHADE);
		}
	}
	IRegion2D effects;
	IRegion2D signs = area(UAR_Effects);
	if (TheInGameUI->getSelectCount() == 1 && timeGetTime() - s_numbersMs < 200)
		signs.lo.x = max(signs.lo.x, s_numbersEnd + (Int)(8 * UAHud_barScale()));
	if (obj && UAHud_fixedCamera() && UAEffects_draw(signs, &effects))
		UAUnits_block(effects);
	if (obj && UAHud_fixedCamera() && TheInGameUI->getSelectCount() > 1)
	{
		UAUnits_drawSelection(area(UAR_Portrait), area(UAR_Health));		// each machine by itself
		drawUpgrades(obj);
		escortSlots(obj);
	}
	else if (obj)
	{
		const Int count = TheInGameUI->getSelectCount();
		UnicodeString name;

		Real now = 0.0f, most = 0.0f;
		const DrawableList *all = TheInGameUI->getAllSelectedDrawables();
		for (DrawableListCIt it = all->begin(); it != all->end(); ++it)
		{
			Object *o = (*it) ? (*it)->getObject() : nullptr;
			BodyModuleInterface *body = o ? o->getBodyModule() : nullptr;
			if (body)
			{
				now += body->getHealth();
				most += body->getMaxHealth();
			}
		}
		if (most > 0.0f)
		{
			const Real part = now / most, trail = count == 1 ? UABars_trail(obj) : 0.0f;
			const IRegion2D r = area(UAR_Health);
			if (part > 0.55f) gauge(r, part, 112, 186, 78, 1, trail);
			else if (part > 0.25f) gauge(r, part, 226, 172, 58, 1, trail);
			else gauge(r, part, 220, 70, 50, 1, trail);
			UnicodeString t;
			UAHealthShown shown = { now, 0.0f };
			if (count == 1)
				shown = UAHits_health(obj);
			t.format(L"%d / %d", (Int)(shown.now + 0.5f), (Int)(most + 0.5f));
			centred(TXT_HEALTH, r, 19, TRUE, t, GameMakeColor(255, 255, 255, 255));
			if (shown.back >= 0.05f)					// what comes back in a second, at the right end as long as it goes on
			{
				const Int tenth = (Int)(shown.back * 10.0f + 0.5f);
				if (tenth < 100)
					t.format(UA_T(L"+%d,%d", L"+%d.%d"), tenth / 10, tenth % 10);
				else
					t.format(L"+%d", tenth / 10);
				IRegion2D b = r;
				b.hi.x -= (Int)(10 * UAHud_barScale()); b.lo.x = b.hi.x - (Int)(70 * UAHud_barScale());
				centred(TXT_BACK, b, 17, TRUE, t, part > 0.9f ? GameMakeColor(240, 255, 226, 255) : GameMakeColor(168, 240, 122, 255));
			}

			if (count == 1)
			{
				if (obj->uaHasCage() && !obj->isKindOf(KINDOF_STRUCTURE))			// the net of the shop: a fine grid along the bar
				{
					const Real k = UAHud_barScale();
					const Int in = max(1, (Int)(2 * k));
					const Cut cut(r, CELL_CUT * k);
					UABars_net(r.lo.x + in, r.lo.y + in, r.hi.x - r.lo.x - 2 * in, max(2, (Int)(4 * k + 0.5f)), obj->uaCageLeft());
				}
				drawNumbers(obj);
				drawUpgrades(obj);
				escortSlots(obj);
			}
		}
	}

	// experience to the next general's rank, under the star
	const Int need = player->getSkillPointsLevelUp() - player->getSkillPointsLevelDown();
	if (need > 0 && !UALevels_on())
	{
		const Real part = (Real)(player->getSkillPoints() - player->getSkillPointsLevelDown()) / need;
		const UAHudRect e = { UAR_General.x0 + 9.0f, UAR_General.y1 - 11.0f, UAR_General.x1 - 9.0f, UAR_General.y1 - 6.0f };
		const IRegion2D r = area(e);
		TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor(10, 13, 8, 220));
		if (part > 0.0f)
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, (Int)((r.hi.x - r.lo.x) * (part > 1.0f ? 1.0f : part)), r.hi.y - r.lo.y, AMBER);
	}

	// beacons are only for games with people: the button has a dim icon otherwise
	GameWindow *beacon = named("ButtonPlaceBeacon");
	if (!beacon || beacon->winIsHidden())
		drawKey("UA_HPingOff", area(UAR_Beacon));
}

/// where a rectangle of the plan is on the screen now, with the bar sliding. FALSE = the interface is not ours or hidden
enum { UACMD_PLACES = ARRAY_SIZE(UAR_Cmd) };
static Int s_cmdPlace[UACMD_PLACES];		///< where on the panel the window of each command stands

/// the first free cell: the wished one, then the rest of its part of the panel, then any
static Int freeCell( const Bool (&taken)[UACMD_PLACES], Int wish )
{
	const Int part = wish >= 0 ? wish / 4 * 4 : 0;
	if (wish >= 0 && !taken[wish])
		return wish;
	for (Int i = part; i < part + 4 && i < UACMD_PLACES; ++i)
		if (!taken[i])
			return i;
	for (Int i = 0; i < UACMD_PLACES; ++i)
		if (!taken[i])
			return i;
	return UACMD_PLACES - 1;		// never: there are as many cells as buttons
}

/// A builder, barracks, vehicle works and airfields: every role has its own cell, the same in all armies (UAPanelOrder.h). The rest of the buttons
/// (upgrades, orders) stand in what is left. TRUE = done
static Bool placeByRole( GameWindow *const (&windows)[MAX_COMMANDS_PER_SET], const Object *chosen )
{
	const Bool builder = chosen && chosen->isKindOf(KINDOF_DOZER);
	if (!builder && !(chosen && (chosen->isKindOf(KINDOF_FS_BARRACKS) || chosen->isKindOf(KINDOF_FS_WARFACTORY) || chosen->isKindOf(KINDOF_FS_AIRFIELD))))
		return FALSE;
	static const Int UPGRADES[] = { 11, 10, 9, 8, 7, 5, 3, 1, 6, 4, 2, 0, 12, 13 };		// beside units: from the end
	static const Int ALONE[] = { 0, 2, 4, 6, 8, 10, 1, 3, 5, 7, 9, 11, 12, 13 };		// a choice of upgrades and nothing else
	Bool taken[UACMD_PLACES] = {}, done[UACMD_PLACES] = {};
	Int wish[UACMD_PLACES];
	for (Int i = 0; i < UACMD_PLACES; ++i)
	{
		wish[i] = -1;
		done[i] = TRUE;
		if (!windows[i] || windows[i]->winIsHidden())
			continue;
		const CommandButton *c = (const CommandButton *)GadgetButtonGetData(windows[i]);
		const GUICommandType type = c ? c->getCommandType() : GUI_COMMAND_NONE;
		const ThingTemplate *what = type == GUI_COMMAND_UNIT_BUILD || type == GUI_COMMAND_DOZER_CONSTRUCT ? c->getThingTemplate() : nullptr;
		if (!builder && !what && type != GUI_COMMAND_PLAYER_UPGRADE && type != GUI_COMMAND_OBJECT_UPGRADE && type != GUI_COMMAND_SPECIAL_POWER)
		{
			taken[i] = TRUE;		// rally point, sell and the like stand where they always do
			continue;
		}
		done[i] = FALSE;
		if (what)
		{
			const UAPanelHome home = builder ? UAPanelOrder_building(what) : UAPanelOrder_unit(what);
			wish[i] = home.cell;
			if (home.cell >= 0 && !home.late && !taken[home.cell])
			{
				s_cmdPlace[i] = home.cell;
				taken[home.cell] = done[i] = TRUE;
			}
		}
		else if (builder)
			wish[i] = UABUILD_ORDER;
	}
	for (Int i = 0; i < UACMD_PLACES; ++i)			// second of its role, or one of a role without a cell of its own
		if (!done[i] && wish[i] >= 0 && !(builder && wish[i] == UABUILD_ORDER))
		{
			s_cmdPlace[i] = freeCell(taken, wish[i]);
			taken[s_cmdPlace[i]] = done[i] = TRUE;
		}
	for (Int i = UACMD_PLACES - 1; i >= 0; --i)	// clearing mines is the last order of every builder
		if (!done[i] && builder)
		{
			s_cmdPlace[i] = !taken[UABUILD_ORDER] ? (Int)UABUILD_ORDER : !taken[UABUILD_SCIENCE] ? (Int)UABUILD_SCIENCE : freeCell(taken, UABUILD_GUN);
			taken[s_cmdPlace[i]] = done[i] = TRUE;
		}
	Bool units = FALSE;
	for (Int i = 0; i < UACMD_PLACES; ++i)
		units = units || wish[i] >= 0;
	Int next = 0;
	for (Int k = 0; k < UACMD_PLACES; ++k)
	{
		const Int i = units ? UACMD_PLACES - 1 - k : k;
		if (done[i])
			continue;
		const Int *const order = units ? UPGRADES : ALONE;
		while (taken[order[next]])
			++next;
		s_cmdPlace[i] = order[next];
		taken[order[next]] = TRUE;
	}
	return TRUE;
}

/// what is built or bought stands in rows like a text, without holes: machines on the ground, aircraft, upgrades, powers, in each part first what needs
/// nothing else. It follows from the rules alone, so a button never moves while the match goes on. Orders (stop, sell, rally point) keep their places
void ControlBar::uaPackCommands()
{
	static const Int FEW[] = { 0, 2, 4, 6, 8, 1, 3, 5, 7, 9, 10, 12, 11, 13 };		// up to ten leave the last two columns to the orders
	static const Int MANY[] = { 0, 2, 4, 6, 8, 10, 12, 1, 3, 5, 7, 9, 11, 13 };
	if (!UAHud_on())
		return;
	std::vector<std::pair<Int, Int>> goods;
	Bool taken[UACMD_PLACES] = {};
	const Drawable *first = TheInGameUI ? TheInGameUI->getFirstSelectedDrawable() : nullptr;
	for (Int i = 0; i < UACMD_PLACES; ++i)
		s_cmdPlace[i] = i;
	const Bool byRole = placeByRole(m_commandWindows, first ? first->getObject() : nullptr);
	const Bool building = first && first->getObject() && first->getObject()->isKindOf(KINDOF_STRUCTURE);
	for (Int i = 0; i < UACMD_PLACES && !byRole; ++i)
	{
		GameWindow *w = m_commandWindows[i];
		if (!w || w->winIsHidden())
			continue;
		const CommandButton *c = (const CommandButton *)GadgetButtonGetData(w);
		const GUICommandType type = c ? c->getCommandType() : GUI_COMMAND_NONE;
		const Bool upgrade = type == GUI_COMMAND_PLAYER_UPGRADE || type == GUI_COMMAND_OBJECT_UPGRADE;
		const Bool power = building && type == GUI_COMMAND_SPECIAL_POWER;			// a machine keeps its power where the hand knows it
		if (!upgrade && !power && type != GUI_COMMAND_UNIT_BUILD && type != GUI_COMMAND_DOZER_CONSTRUCT)
		{
			taken[i] = TRUE;
			continue;
		}
		const ThingTemplate *what = upgrade || power ? nullptr : c->getThingTemplate();
		const Int part = power ? 3 : upgrade ? 2 : what && what->isKindOf(KINDOF_AIRCRAFT) ? 1 : 0;
		goods.push_back({ part * 2 + (what && what->getPrereqCount() > 0 ? 1 : 0), i });
	}
	std::sort(goods.begin(), goods.end());
	const Int *order = goods.size() > 10 ? MANY : FEW;
	Int next = 0;
	for (const std::pair<Int, Int>& g : goods)
	{
		while (taken[order[next]])
			++next;
		s_cmdPlace[g.second] = order[next++];
	}
	for (Int i = 0; i < UACMD_PLACES; ++i)
		if (m_commandWindows[i])
			place(m_commandWindows[i], area(UAR_Cmd[s_cmdPlace[i]]));
}

/// metal over the cells of the panel that have no button: an empty hole looks like something that is missing
static void closeCells()
{
	static const Image *s_fill[UACMD_PLACES];
	static Bool s_known = FALSE;
	AsciiString name;
	for (Int i = 0; !s_known && i < UACMD_PLACES; ++i)
	{
		name.format("UA_HFill%d", i + 1);
		s_fill[i] = picture(name.str());
	}
	s_known = TRUE;
	Bool used[UACMD_PLACES] = {};
	for (Int i = 0; i < UACMD_PLACES; ++i)
	{
		name.format("ButtonCommand%2.2d", i + 1);
		GameWindow *w = named(name.str());
		if (w && !w->winIsHidden() && !(w->winGetParent() && w->winGetParent()->winIsHidden()))
			used[s_cmdPlace[i]] = TRUE;
	}
	for (Int i = 0; i < UACMD_PLACES; ++i)
	{
		if (used[i] || !s_fill[i])
			continue;
		// the cell with its rim, up to the middle of the gap: 3 + 2.5 round the button
		const UAHudRect cell = { UAR_Cmd[i].x0 - 5.5f, UAR_Cmd[i].y0 - 5.5f, UAR_Cmd[i].x1 + 5.5f, UAR_Cmd[i].y1 + 5.5f };
		const IRegion2D r = area(cell);
		TheDisplay->drawImage(s_fill[i], r.lo.x, r.lo.y, r.hi.x, r.hi.y);
	}
}

static_assert((Int)UACMD_PLACES == (Int)UAPANEL_PLACES, "UASettings.h counts the buttons of the panel");

/// the button that stands on this place of the panel now; null = none
static GameWindow *buttonAt( Int place )
{
	AsciiString name;
	for (Int i = 0; i < UACMD_PLACES; ++i)
	{
		if (s_cmdPlace[i] != place)
			continue;
		name.format("ButtonCommand%2.2d", i + 1);
		GameWindow *w = named(name.str());
		if (w && !w->winIsHidden() && !(w->winGetParent() && w->winGetParent()->winIsHidden()))
			return w;
	}
	return nullptr;
}

static Int keyOfButton( GameWindow *button, Int place )
{
	return button && GadgetButtonGetData(button) ? UASettings_panelKey(place) : (Int)KEY_NONE;
}

/// A sale can't be taken back: its key counts only when it is pressed twice in a short time for the same building
static ObjectID s_sellOf = INVALID_ID;
static UnsignedInt s_sellMs = 0;

static Bool isSale( GameWindow *button )
{
	const CommandButton *c = button ? (const CommandButton *)GadgetButtonGetData(button) : nullptr;
	return c && c->getCommandType() == GUI_COMMAND_SELL;
}

static Bool saleWaits()
{
	const Drawable *d = TheInGameUI->getFirstSelectedDrawable();
	return s_sellOf != INVALID_ID && d && d->getObject() && d->getObject()->getID() == s_sellOf && timeGetTime() - s_sellMs < 2000;
}

/// for the description of a button
static Int keyOfWindow( const GameWindow *button )
{
	for (Int place = 0; place < UACMD_PLACES; ++place)
		if (GameWindow *w = buttonAt(place))
			if (w == button)
				return keyOfButton(w, place);
	return KEY_NONE;
}

/// the builder: a frame of one quiet colour round what belongs together. Not gold (chosen) nor the blue and red of the sides
static void drawGroups()
{
	static const Int FRAME[][3] = { { 0, 0, 0 }, { 108, 158, 92 }, { 84, 156, 150 }, { 190, 116, 58 }, { 148, 118, 190 } };
	for (Int place = 0; place < UACMD_PLACES; ++place)
	{
		GameWindow *w = buttonAt(place);
		const CommandButton *c = w ? (const CommandButton *)GadgetButtonGetData(w) : nullptr;
		if (!c || c->getCommandType() != GUI_COMMAND_DOZER_CONSTRUCT || !c->getThingTemplate())
			continue;
		const UAPanelGroup group = UAPanelOrder_group(c->getThingTemplate());
		if (group == UAGROUP_NONE)
			continue;
		const UAHudRect& b = UAR_Cmd[place];
		const UAHudRect round = { b.x0 - 3.0f, b.y0 - 3.0f, b.x1 + 3.0f, b.y1 + 3.0f };
		const IRegion2D r = area(round);
		TheDisplay->drawOpenRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, max(2.0f, 4.5f * UAHud_barScale()),
			GameMakeColor(FRAME[group][0], FRAME[group][1], FRAME[group][2], BitIsSet(w->winGetStatus(), WIN_STATUS_ENABLED) ? 255 : 190));
	}
}

/// the tactic of the selected infantry has a bright frame, and the one that waits for its target
static void drawTactic()
{
	Int now = UATACTIC_NONE;
	Bool asked = FALSE;
	for (Int place = 0; place < UACMD_PLACES; ++place)
	{
		GameWindow *w = buttonAt(place);
		const CommandButton *c = w ? (const CommandButton *)GadgetButtonGetData(w) : nullptr;
		if (!c || c->getCommandType() < GUI_COMMAND_UA_HOLD || c->getCommandType() > GUI_COMMAND_UA_ASSAULT)
			continue;
		if (!asked)
			now = s_aim == AIM_ASSAULT ? (Int)UATACTIC_ASSAULT : UATacticsAim_now();
		asked = TRUE;
		if (c->getCommandType() - GUI_COMMAND_UA_HOLD != now)
			continue;
		const UAHudRect& b = UAR_Cmd[place];
		const UAHudRect round = { b.x0 - 2.0f, b.y0 - 2.0f, b.x1 + 2.0f, b.y1 + 2.0f };
		const IRegion2D r = area(round);
		TheDisplay->drawOpenRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, max(2.0f, 5.0f * UAHud_barScale()), AMBER);
	}
}

static void drawPanelKeys()
{
	for (Int place = 0; place < UACMD_PLACES; ++place)
	{
		GameWindow *w = buttonAt(place);
		const Int key = keyOfButton(w, place);
		if (key == KEY_NONE)
			continue;
		UnicodeString name = UASettings_groupKeyName(key, TRUE);
		const Bool sale = isSale(w), waits = sale && saleWaits();
		if (sale && !waits)
		{
			const UnicodeString once = name;
			name.concat(L" ");
			name.concat(once);
		}
		const UAHudRect& b = UAR_Cmd[place];
		const UAHudRect corner = { b.x1 - (name.getLength() > 3 ? 56.0f : name.getLength() > 1 ? 36.0f : 23.0f), b.y1 - 23.0f, b.x1 - 1.0f, b.y1 - 1.0f };
		const IRegion2D r = area(corner);
		TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor(10, 13, 8, 220));
		centred(TXT_CMD_KEY + place, r, 15, TRUE, name, waits ? AMBER : BitIsSet(w->winGetStatus(), WIN_STATUS_ENABLED) ? LIGHT : DIM);
	}
}

struct OwnHouses
{
	Int cell;
	std::vector<Object *> all;
};

static void addHouse( Object *obj, void *data )
{
	OwnHouses *houses = (OwnHouses *)data;
	if (obj->isKindOf(KINDOF_STRUCTURE) && obj->getDrawable() && obj->isSelectable() && !obj->isEffectivelyDead() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !obj->testStatus(OBJECT_STATUS_SOLD)
		&& UAPanelOrder_building(obj->getTemplate()).cell == houses->cell && UAPanelOrder_group(obj->getTemplate()) != UAGROUP_NONE)
		houses->all.push_back(obj);
}

/// Shift and the key a building has in the menu of the builder: selects ours from anywhere. Pressed again it shows the place, then goes to the next one
/// of the kind. Only this computer's selection changes.
static void selectHouse( const Player *me, Int cell )
{
	static ObjectID s_shown = INVALID_ID;
	OwnHouses houses;
	houses.cell = cell;
	me->iterateObjects(addHouse, &houses);
	if (houses.all.empty())
	{
		static UnsignedInt s_said = 0;
		if (s_said == 0 || timeGetTime() - s_said > 2500)
		{
			s_said = timeGetTime();
			TheInGameUI->message(UnicodeString(UA_T(L"\u0422\u0430\u043a\u043e\u0457 \u0431\u0443\u0434\u0456\u0432\u043b\u0456 \u0449\u0435 \u043d\u0435\u043c\u0430\u0454", L"You have no such building yet")));
		}
		return;
	}
	std::sort(houses.all.begin(), houses.all.end(), []( const Object *a, const Object *b ) { return a->getID() < b->getID(); });
	const Drawable *now = TheInGameUI->getSelectCount() == 1 ? TheInGameUI->getFirstSelectedDrawable() : nullptr;
	size_t i = 0;
	while (i < houses.all.size() && (!now || houses.all[i] != now->getObject()))
		++i;
	const Bool chosen = i < houses.all.size();
	if (chosen && s_shown != houses.all[i]->getID())
	{
		s_shown = houses.all[i]->getID();
		UACamera_go(houses.all[i]->getPosition());
		return;
	}
	if (chosen && houses.all.size() == 1)
	{
		UACamera_go(houses.all[i]->getPosition());
		return;
	}
	Object *next = houses.all[chosen ? (i + 1) % houses.all.size() : 0];
	TheInGameUI->deselectAllDrawables();
	GameMessage *group = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
	group->appendBooleanArgument(TRUE);
	group->appendObjectIDArgument(next->getID());
	TheInGameUI->selectDrawable(next->getDrawable());
	s_shown = INVALID_ID;
	if (chosen)		// going through all of them: each one is shown
	{
		s_shown = next->getID();
		UACamera_go(next->getPosition());
	}
}

/// Quick cast, a choice in the settings: what was just called by its key goes at once where the mouse is, without a click. The first click still
/// waits for a superweapon (the ones with a public clock) and while the mouse is over a panel; buildings and trenches never come here.
static void quickAim()
{
	if (!UASettings_quickCast() || !TheMouse || !TheMouse->getMouseStatus() || !TheWindowManager)
		return;
	const ICoord2D at = TheMouse->getMouseStatus()->pos;
	if (TheWindowManager->getWindowUnderCursor(at.x, at.y))
		return;
	if (s_aim == AIM_CARD || s_aim == AIM_ASSAULT)
	{
		if (s_aim == AIM_ASSAULT)		// a press and a release at one place: no side chosen for the way round
			UAHud_staffMouse(GWM_LEFT_DOWN, at);
		UAHud_staffMouse(GWM_LEFT_UP, at);
		return;
	}
	const CommandButton *c = TheInGameUI->getGUICommand();
	if (!c || (c->getSpecialPowerTemplate() && c->getSpecialPowerTemplate()->hasPublicTimer()))
		return;
	GameMessage *click = TheMessageStream->appendMessage(GameMessage::MSG_MOUSE_LEFT_CLICK);		// as MetaEvent.cpp makes it from the mouse
	IRegion2D point;
	point.lo = point.hi = at;
	click->appendPixelRegionArgument(point);
	click->appendIntegerArgument(0);
}

static void pressByKey( GameWindow *w )
{
	const Bool enabled = BitIsSet(w->winGetStatus(), WIN_STATUS_ENABLED);
	UASound_ui(enabled ? "GUIClick" : "GUIClickDisabled");
	if (!enabled)
		return;
	TheWindowManager->winSendSystemMsg(w->winGetParent(), GBM_SELECTED, (WindowMsgData)w, w->winGetWindowId());
	quickAim();
}

/// the powers in the column at the right edge that can be seen, counted from the lowest
static GameWindow *columnButton( Int nth )
{
	std::vector<GameWindow *> all;
	for (Int i = 0; i < MAX_SPECIAL_POWER_SHORTCUTS && TheControlBar; ++i)
	{
		GameWindow *w = TheControlBar->uaShortcutButton(i);
		Bool shown = w && GadgetButtonGetData(w);
		for (GameWindow *up = w; shown && up; up = up->winGetParent())
			shown = !up->winIsHidden();
		if (shown)
			all.push_back(w);
	}
	std::sort(all.begin(), all.end(), []( GameWindow *a, GameWindow *b ) { return placeOf(a).lo.y > placeOf(b).lo.y; });
	return nth >= 0 && nth < (Int)all.size() ? all[nth] : nullptr;
}

/// the key of a button beside the panel, for its description
static UnicodeString sideKeyOf( const GameWindow *button )
{
	UnicodeString name;
	const Int key = button == s_glyph ? UASettings_sideKey(UASIDE_GLYPH) : button == s_night ? UASettings_sideKey(UASIDE_NIGHT) : (Int)KEY_NONE;
	if (key != KEY_NONE)
		return UASettings_groupKeyName(key, TRUE);
	if (!button || !BitIsSet(const_cast<GameWindow *>(button)->winGetStatus(), WIN_STATUS_SHORTCUT_BUTTON))
		return name;
	Int cards[UALEVELS_CARDS];
	const Player *me = ThePlayerList->getLocalPlayer();
	const Int n = me && s_cards && !s_cards->winIsHidden() ? cardsTaken(me, cards) : 0;
	for (Int i = 0; i < MAX_SPECIAL_POWER_SHORTCUTS; ++i)
		if (columnButton(i) == button)
			return strikeKey(n + i);
	return name;
}

/// Presses the button like the mouse does. While something with buttons is selected its keys belong to the panel, also those of empty places,
/// so a letter never means one thing for this machine and another for the next.
Bool UAHud_panelKey( UnsignedByte key, UnsignedByte state, Bool repeat )
{
	static Int s_held = KEY_NONE;
	static UnsignedInt s_heldMs = 0;
	if (key == KEY_NONE)
		return FALSE;
	if (!BitIsSet(state, KEY_STATE_DOWN))
	{
		const Bool mine = key == s_held;
		if (mine)
			s_held = KEY_NONE;
		return mine;
	}
	if (BitIsSet(state, KEY_STATE_CONTROL) || BitIsSet(state, KEY_STATE_ALT))
		return FALSE;
	const Bool shift = BitIsSet(state, KEY_STATE_SHIFT);
	const GameWindow *focus = TheWindowManager ? TheWindowManager->winGetFocus() : nullptr;
	if (focus && BitIsSet(const_cast<GameWindow *>(focus)->winGetStyle(), GWS_ENTRY_FIELD))
		return FALSE;
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!me || !me->isPlayerActive() || !UAHud_on() || !TheGameLogic || !TheGameLogic->isInGame() || (TheShell && TheShell->isShellActive())
		|| !TheInGameUI || !TheInGameUI->getInputEnabled() || TheInGameUI->isQuitMenuVisible() || UAGuide_isOpen()
		|| UAReplay_on() || UASandbox_shown() || !s_master || s_master->winIsHidden())
		return FALSE;
	Int place = 0;
	while (place < UACMD_PLACES && UASettings_panelKey(place) != key)
		++place;
	if (place == UACMD_PLACES)
		return FALSE;
	Bool any = FALSE;
	for (Int i = 0; i < UACMD_PLACES && !any; ++i)
		any = buttonAt(i) != nullptr;
	if (!any && !shift)
		return FALSE;
	const UnsignedInt now = timeGetTime();
	const Bool again = repeat || (s_held == key && now - s_heldMs < 700);		// the repeats of a held key do not always say what they are
	s_held = key;
	s_heldMs = now;
	if (shift)
	{
		if (!again && place != UABUILD_ORDER)
			selectHouse(me, place);
		return TRUE;
	}
	GameWindow *w = buttonAt(place);
	if (again || keyOfButton(w, place) == KEY_NONE)
		return TRUE;
	if (isSale(w) && BitIsSet(w->winGetStatus(), WIN_STATUS_ENABLED))
	{
		const Drawable *d = TheInGameUI->getFirstSelectedDrawable();
		if (!saleWaits())
		{
			s_sellOf = d && d->getObject() ? d->getObject()->getID() : INVALID_ID;
			s_sellMs = now;
			UASound_ui("GUIClick");
			UnicodeString more;
			more.format(UA_T(L"\u041f\u0440\u043e\u0434\u0430\u0442\u0438? \u041d\u0430\u0442\u0438\u0441\u043d\u0438 %ls \u0449\u0435 \u0440\u0430\u0437", L"Sell? Press %ls again"), UASettings_groupKeyName(key, TRUE).str());
			TheInGameUI->message(more);
			return TRUE;
		}
		s_sellOf = INVALID_ID;
	}
	pressByKey(w);
	return TRUE;
}

/// the strikes a player can call, by number: first his cards, from the right, then the column of powers, from below
static Bool callStrike( const Player *me, Int nth )
{
	TheInGameUI->setWaypointMode(FALSE);		// the Alt of this key draws no route, or the strike would become one
	Int cards[UALEVELS_CARDS];
	const Int n = s_cards && !s_cards->winIsHidden() ? cardsTaken(me, cards) : 0;
	if (nth < n)
	{
		useCard(me, cards[nth]);
		quickAim();
		return TRUE;
	}
	GameWindow *w = columnButton(nth - n);
	if (w)
		pressByKey(w);
	return w != nullptr;
}

/// The keys of what stands beside the panel: shop, friends, level, defence, night, tablet, beacon; Alt and a digit call a strike.
/// While the cards are open for a choice 1 to 3 take one.
Bool UAHud_sideKey( UnsignedByte key, UnsignedByte state )
{
	if (key == KEY_NONE || !BitIsSet(state, KEY_STATE_DOWN) || BitIsSet(state, KEY_STATE_CONTROL) || BitIsSet(state, KEY_STATE_SHIFT))
		return FALSE;
	const GameWindow *focus = TheWindowManager ? TheWindowManager->winGetFocus() : nullptr;
	if (focus && BitIsSet(const_cast<GameWindow *>(focus)->winGetStyle(), GWS_ENTRY_FIELD))
		return FALSE;
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!me || !me->isPlayerActive() || !UAHud_on() || !TheGameLogic || !TheGameLogic->isInGame() || (TheShell && TheShell->isShellActive())
		|| !TheInGameUI || !TheInGameUI->getInputEnabled() || TheInGameUI->isQuitMenuVisible() || UAGuide_isOpen()
		|| UAReplay_on() || UASandbox_shown() || !s_master || s_master->winIsHidden())
		return FALSE;
	if (BitIsSet(state, KEY_STATE_ALT))
		return key >= KEY_1 && key <= KEY_9 && callStrike(me, key - KEY_1);
	if (levelOpen() && key >= KEY_1 && key < KEY_1 + UALEVELS_CARDS)
	{
		const Int card = UALevels_card(me, key - KEY_1);
		if (card < 0 || !takeCard(me, card))
			return FALSE;
		UASound_ui("GUIClick");
		return TRUE;
	}
	Int which = 0;
	while (which < UASIDE_COUNT && UASettings_sideKey((UASideKey)which) != key)
		++which;
	GameWindow *w = nullptr;
	switch (which)
	{
		case UASIDE_SHOP:
			if (!shopObject())
				return TRUE;
			openShop(!shopOpen());
			break;
		case UASIDE_LEVEL:
			if (!s_level || s_level->winIsHidden())
				return TRUE;
			openLevels(!levelOpen());
			break;
		case UASIDE_FRIENDS:
			if (!s_staffButton || s_staffButton->winIsHidden())
				return TRUE;
			openStaff(!staffOpen());
			break;
		case UASIDE_TABLET:
			if (!s_tablet || s_tablet->winIsHidden())
				return TRUE;
			UATablet_show(!UATablet_isShown());
			break;
		case UASIDE_GLYPH:	w = s_glyph; break;
		case UASIDE_NIGHT:	w = s_night; break;
		case UASIDE_BEACON:	w = named("ButtonPlaceBeacon"); break;
		default: return FALSE;
	}
	if (w && !w->winIsHidden())
		pressByKey(w);
	else if (which == UASIDE_SHOP || which == UASIDE_LEVEL || which == UASIDE_FRIENDS || which == UASIDE_TABLET)
		UASound_ui("GUIClick");
	return TRUE;
}

Bool UAHud_place( const UAHudRect& r, IRegion2D *out )
{
	if (!UAHud_on() || !s_master || s_master->winIsHidden())
		return FALSE;
	*out = area(r);
	return TRUE;
}

/// 1 = West, 2 = East, 0 = no sides on this map
static Int sideOfPlayer( const Player *p )
{
	if (!p || !TheScriptEngine || !ThePlayerList)
		return 0;
	// asked for thousands of things in a step: the names are written only once
	static AsciiString s_name[MAX_SLOTS], s_west[MAX_SLOTS], s_east[MAX_SLOTS];
	if (s_name[0].isEmpty())
		for (Int n = 0; n < MAX_SLOTS; ++n)
		{
			s_name[n].format("player%d", n);
			s_west[n].format("RzP%dW", n);
			s_east[n].format("RzP%dE", n);
		}
	for (Int n = 0; n < MAX_SLOTS; ++n)
		if (ThePlayerList->findPlayerWithNameKey(NAMEKEY(s_name[n])) == p)
			return TheScriptEngine->uaGetFlag(s_west[n]) ? 1 : TheScriptEngine->uaGetFlag(s_east[n]) ? 2 : 0;
	return 0;
}

Int UAHud_side( const Player *p ) { return sideOfPlayer(p); }

Bool UAHud_fixedCamera()
{
	return ThePlayerList && ThePlayerList->getLocalPlayer() && sideOfPlayer(ThePlayerList->getLocalPlayer()) != 0;
}

Int UAHud_sideOfObject( const Object *obj )
{
	Int side = sideOfPlayer(obj->getControllingPlayer());
	// buildings of the map belong to the creeps of a side
	if (side == 0 && obj->getTeam())
	{
		const char *team = obj->getTeam()->getName().str();
		side = strstr(team, "CW") ? 1 : strstr(team, "CE") ? 2 : 0;
	}
	return side;
}

Bool UAHud_isElite( const Object *obj )
{
	if (!obj || !obj->getTeam() || strcmp(obj->getTeam()->getName().str(), "teamCAF") != 0)
		return FALSE;
	return !obj->isKindOf(KINDOF_STRUCTURE) || strcmp(obj->getTemplate()->getName().str(), "UA_AfPillbox") == 0 || strcmp(obj->getTemplate()->getName().str(), "UA_AfSam") == 0;
}

const Image *UAHud_sideImage( const Image *image, const Object *owner )
{
	if (!image || !UAHud_on() || !TheMappedImageCollection || !TheGameLogic || !TheGameLogic->isInGame())
		return image;
	struct Versions { const Image *west, *east, *ukraine; };
	static std::map<const Image *, Versions> s_versions;
	std::map<const Image *, Versions>::iterator it = s_versions.find(image);
	if (it == s_versions.end())
	{
		AsciiString west = image->getName(), east = image->getName(), ukraine = image->getName();
		west.concat("_W"); east.concat("_E"); ukraine.concat("_UA");
		Versions v;
		v.west = TheMappedImageCollection->findImageByName(west);
		v.east = TheMappedImageCollection->findImageByName(east);
		v.ukraine = TheMappedImageCollection->findImageByName(ukraine);
		if (v.east && !v.west)						// only the East has its own, for example a yuan on the coin
			v.west = v.ukraine ? v.ukraine : image;
		it = s_versions.insert(std::make_pair(image, v)).first;
	}
	// the Ukrainian army has its own pictures, also for the orders it shares with others
	if (it->second.ukraine)
	{
		const Player *p = owner ? owner->getControllingPlayer() : ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		if (p && p->getPlayerTemplate() && p->getPlayerTemplate()->getName() == "FactionGLAToxinGeneral")
			return it->second.ukraine;
	}
	if (!it->second.west || !it->second.east)
		return image;
	const Int side = owner ? UAHud_sideOfObject(owner) : ThePlayerList ? sideOfPlayer(ThePlayerList->getLocalPlayer()) : 0;
	return side == 1 ? it->second.west : side == 2 ? it->second.east : image;
}

/// after the whole interface: the name of whatever is under the mouse, at once and without the stock delay
void UAHud_hint( const IRegion2D& r, const UnicodeString& t, Color paint )
{
	if (!mouseIn(r))
		return;
	s_hint = t;
	s_hintArea = r;
	s_hintColour = paint;
}

/// before the number of the money lies a banknote of the own side
static void drawNote()
{
	GameWindow *money = named("MoneyDisplay");
	for (GameWindow *w = money; w; w = w->winGetParent())
		if (BitIsSet(w->winGetStatus(), WIN_STATUS_HIDDEN))
			return;
	if (!money || !TheInGameUI || TheInGameUI->isQuitMenuVisible() || UAGuide_isOpen())		// it comes after all windows and would lie on the menu
		return;
	const IRegion2D r = area(UAR_Money);
	const Real high = r.hi.y - r.lo.y;
	UAMoney_note(UAMoney_side(), r.lo.x + high * 0.86f, (r.lo.y + r.hi.y) * 0.5f, high * 0.72f, 255);
}

void UAHud_drawLabels()
{
	if (UAReturn_catchesUp())
	{
		UAReturn_draw();
		return;
	}
	drawNote();
	const UnicodeString hint = s_hint;
	s_hint.clear();
	s_hinted = FALSE;
	UASkin_draw();
	if (!s_master || s_master->winIsHidden() || !UAHud_on() || !TheControlBar || !TheInGameUI || TheInGameUI->isQuitMenuVisible() || UAGuide_isOpen())		// they come after all windows
		return;
	if (UAReplay_on() || UASandbox_shown())				// nothing else of the bar is there
	{
		s_hinted = !hint.isEmpty();
		if (s_hinted)
			label(s_hintArea, hint.str(), s_hintColour);
		return;
	}
	Player *player = TheControlBar->getCurrentlyViewedPlayer();
	if (!player)
		return;
	drawStaff();
	UAPlaceReach_drawWords();
	UABorders_drawWords();
	UAWatch_drawMarks();
	UAStrikes_drawWords();
	UASignal_draw();
	UATalk_draw();
	nightTip();
	s_hinted = !hint.isEmpty();
	if (s_hinted)
	{
		label(s_hintArea, hint.str(), s_hintColour);
		return;
	}
	if (TheInGameUI->getSelectCount() == 1)
	{
		const Drawable *d = TheInGameUI->getFirstSelectedDrawable();
		const Object *o = d ? d->getObject() : nullptr;
		const UAHudRect *spots[] = { &UAR_Portrait, &UAR_Health };
		for (size_t i = 0; o && o->getBodyModule() && i < ARRAY_SIZE(spots); ++i)
		{
			IRegion2D r = area(*spots[i]);
			if (mouseIn(r))
			{
				r.lo.y = area(UAR_Portrait).lo.y - (Int)(20 * UAHud_barScale());		// above the plate, or it hides the orders
				UnicodeString about = d->getTemplate()->getDisplayName();
				about.concat(L"\n");
				about.concat(statsText(o));
				if (i == 0)
					about.concat(faceText(o->isKindOf(KINDOF_IMMOBILE)));
				label(r, about.str());
				return;
			}
		}
	}
	else if (TheInGameUI->getSelectCount() > 1 && mouseIn(area(UAR_Portrait)))
	{
		IRegion2D r = area(UAR_Portrait);
		r.lo.y -= (Int)(20 * UAHud_barScale());
		UnicodeString about;
		about.format(UA_T(L"\u0412\u0438\u0431\u0440\u0430\u043d\u043e: %d", L"Selected: %d"), TheInGameUI->getSelectCount());
		about.concat(faceText(FALSE));
		label(r, about.str());
		return;
	}
	if (s_tablet && !s_tablet->winIsHidden() && mouseIn(area(UAR_Tablet)))
	{
		UnicodeString about(UA_T(L"\u041a\u043e\u043c\u0430\u043d\u0434\u043d\u0438\u0439 \u043f\u043b\u0430\u043d\u0448\u0435\u0442\n\u041c\u0430\u043b\u044e\u0439 \u043f\u043b\u0430\u043d \u0431\u043e\u044e, \u0441\u043e\u044e\u0437\u043d\u0438\u043a\u0438 \u0431\u0430\u0447\u0430\u0442\u044c \u0439\u043e\u0433\u043e \u0432\u0456\u0434\u0440\u0430\u0437\u0443", L"Command tablet\nDraw a plan of the battle, your friends see it at once"));
		addKey(about, UASIDE_TABLET);
		label(area(UAR_Tablet), about.str());
		return;
	}
	struct Hint { const UAHudRect *rect; const char *window; const wchar_t *name; };
	const Hint hints[] =
	{
		{ &UAR_Options, "ButtonOptions", UA_T(L"\u041c\u0435\u043d\u044e \u0433\u0440\u0438", L"Game menu") },
		{ &UAR_Chat, "PopupCommunicator", UA_T(L"\u0413\u0440\u0430\u0432\u0446\u0456 \u0439 \u0447\u0430\u0442", L"Players and chat") },
		{ &UAR_Beacon, "ButtonPlaceBeacon", UA_T(L"\u041f\u043e\u0441\u0442\u0430\u0432\u0438\u0442\u0438 \u043c\u0430\u044f\u043a", L"Place a beacon") },
		{ &UAR_Worker, "ButtonIdleWorker", UA_T(L"\u0412\u0456\u043b\u044c\u043d\u0438\u0439 \u0431\u0443\u0434\u0456\u0432\u0435\u043b\u044c\u043d\u0438\u043a", L"Idle builder") },		// with the key below
		{ &UAR_General, "ButtonGeneral", UA_T(L"\u041d\u0430\u0432\u0438\u0447\u043a\u0438 \u0433\u0435\u043d\u0435\u0440\u0430\u043b\u0430", L"General's skills") },
		{ &UAR_Shop, nullptr, UA_T(L"\u041c\u0430\u0433\u0430\u0437\u0438\u043d: \u0437\u0430\u0431\u0435\u0437\u043f\u0435\u0447\u0435\u043d\u043d\u044f, \u043e\u0437\u0431\u0440\u043e\u0454\u043d\u043d\u044f, \u0434\u0440\u043e\u043d\u0438", L"Shop: support, armament, drones") },
		{ &UAR_Money, nullptr, UA_T(L"\u0413\u0440\u043e\u0448\u0456", L"Money") },
	};
	for (size_t i = 0; i < ARRAY_SIZE(hints); ++i)
	{
		const IRegion2D r = hints[i].rect == &UAR_Shop ? shopRect() : area(*hints[i].rect);
		GameWindow *w = hints[i].window ? named(hints[i].window) : nullptr;
		const Bool there = !hints[i].window || (w && !w->winIsHidden());
		if (!mouseIn(r) || (hints[i].rect == &UAR_General && UALevels_on()))
			continue;
		if (there && hints[i].window)
			glow(r, (Int)(6 * UAHud_barScale()));
		if (!there && hints[i].rect != &UAR_Beacon)
			continue;
		const Int key = UASettings_actionKey(UAACTION_WORKER);
		if (hints[i].rect == &UAR_Worker && key != KEY_NONE)
		{
			UnicodeString about;
			about.format(UA_T(L"\u0412\u0456\u043b\u044c\u043d\u0438\u0439 \u0431\u0443\u0434\u0456\u0432\u0435\u043b\u044c\u043d\u0438\u043a\n\u041a\u043b\u0430\u0432\u0456\u0448\u0430 %ls. \u0429\u0435 \u0440\u0430\u0437: \u043d\u0430\u0441\u0442\u0443\u043f\u043d\u0438\u0439", L"Idle builder\nKey %ls. Again: the next one"), UASettings_groupKeyName(key, FALSE).str());
			label(r, about.str());
			continue;
		}
		if (there)
		{
			UnicodeString about(hints[i].name);
			if (hints[i].rect == &UAR_Options)
				addKey(about, UnicodeString(L"Esc"));
			else if (hints[i].rect == &UAR_Chat)
				addKey(about, UnicodeString(L"Tab"));
			else if (hints[i].rect == &UAR_Beacon)
				addKey(about, UASIDE_BEACON);
			else if (hints[i].rect == &UAR_Shop)
				addKey(about, UASIDE_SHOP);
			label(r, about.str());
			continue;
		}
		label(r, there ? hints[i].name : UA_T(L"\u041c\u0430\u044f\u043a: \u0442\u0456\u043b\u044c\u043a\u0438 \u0432 \u043e\u043d\u043b\u0430\u0439\u043d\u0456", L"Beacon: online games only"));
	}
	{
		const IRegion2D r = area(UAR_Power);
		Energy *energy = player->getEnergy();
		if (energy && mouseIn(r))
		{
			const Int used = energy->getConsumption(), made = energy->getProduction();
			UnicodeString t;
			if (used > made)
				t.format(UA_T(L"\u0415\u043d\u0435\u0440\u0433\u0456\u044f: \u043d\u0435 \u0432\u0438\u0441\u0442\u0430\u0447\u0430\u0454 %d\n\u0411\u0443\u0434\u0456\u0432\u043b\u0456 \u0431\u0435\u0440\u0443\u0442\u044c %d, \u0435\u043b\u0435\u043a\u0442\u0440\u043e\u0441\u0442\u0430\u043d\u0446\u0456\u0457 \u0434\u0430\u044e\u0442\u044c %d\n\u0420\u0430\u0434\u0430\u0440 \u0456 \u0437\u0430\u0445\u0438\u0441\u0442 \u0432\u0438\u043c\u043a\u043d\u0435\u043d\u0456, \u0431\u0443\u0434\u0443\u0454\u0442\u044c\u0441\u044f \u043f\u043e\u0432\u0456\u043b\u044c\u043d\u0456\u0448\u0435", L"Power: short by %d\nBuildings use %d, power plants give %d\nRadar and defences are off, building is slower"), used - made, used, made);
			else
				t.format(UA_T(L"\u0415\u043d\u0435\u0440\u0433\u0456\u044f: \u0437\u0430\u043f\u0430\u0441 %d\n\u0411\u0443\u0434\u0456\u0432\u043b\u0456 \u0431\u0435\u0440\u0443\u0442\u044c %d, \u0435\u043b\u0435\u043a\u0442\u0440\u043e\u0441\u0442\u0430\u043d\u0446\u0456\u0457 \u0434\u0430\u044e\u0442\u044c %d", L"Power: %d to spare\nBuildings use %d, power plants give %d"), made - used, used, made);
			label(r, t.str());
		}
	}
}

void UAHud_drawPower( GameWindow *window )
{
	Player *player = TheControlBar->getCurrentlyViewedPlayer();
	Energy *energy = player ? player->getEnergy() : nullptr;
	if (!energy)
		return;
	const Int used = energy->getConsumption(), made = energy->getProduction();
	if (used <= 0 && made <= 0)
		return;
	const IRegion2D r = area(UAR_Power);
	const Real part = made > 0 ? (Real)used / made : 1.0f;
	const Bool low = used > made;
	if (low) gauge(r, 1.0f, 150, 44, 32, 1);
	else if (part > 0.85f) gauge(r, part, 206, 152, 50, 1);
	else gauge(r, part, 92, 158, 66, 1);
	UnicodeString t;
	if (low)
		t.format(UA_T(L"\u0431\u0440\u0430\u043a\u0443\u0454 \u0435\u043d\u0435\u0440\u0433\u0456\u0457: %d", L"power short by %d"), used - made);
	else
		t.format(UA_T(L"\u0435\u043d\u0435\u0440\u0433\u0456\u044f %d / %d", L"power %d / %d"), used, made);
	centred(TXT_POWER, r, 14, TRUE, t, low && timeGetTime() / 500 % 2 ? GameMakeColor(255, 214, 190, 255) : GameMakeColor(255, 255, 255, 255));
	const Real k = UAHud_barScale();
	drawSign(low ? "UA_HBoltOff" : "UA_HBoltHi", r.lo.x + 13 * k, 0.5f * (r.lo.y + r.hi.y), 20);
}

/// nothing selected: the emblem of the army stands in the frame of the portrait
void UAHud_drawPortrait( GameWindow *window )
{
	const Image *image = BitIsSet(window->winGetStatus(), WIN_STATUS_IMAGE) ? window->winGetEnabledImage(0) : nullptr;
	if (!image)
		return;
	// armies that were grown from another one have a crest of their own in the mod
	const Player *local = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (TheScriptEngine && TheScriptEngine->getCounter("RzA6Clock") && local && local->getPlayerTemplate())	// only on the Rubizh map
	{
		AsciiString key;
		key.format("UA_Crest_%s", local->getPlayerTemplate()->getName().str());
		if (const Image *crest = picture(key.str()))
			image = crest;
	}
	const IRegion2D r = area(UAR_Portrait);
	const Cut cut(r, CELL_CUT * UAHud_barScale());
	TheDisplay->drawImage(UAHud_square(image, r.hi.x - r.lo.x, r.hi.y - r.lo.y), r.lo.x, r.lo.y, r.hi.x, r.hi.y);
}

/// metal of any size: the four corners of a large picture, each up to the middle, so that nothing is stretched. The picture has a
/// clear edge of 8 round the metal for its shadow and two pixels for each unit of the plan
static void plateAt( const char *name, const IRegion2D& r, Real k )
{
	const Image *image = picture(name);
	if (!image)
		return;
	const Int edge = (Int)(8 * k + 0.5f), x0 = r.lo.x - edge, y0 = r.lo.y - edge, x1 = r.hi.x + edge, y1 = r.hi.y + edge, mx = (x0 + x1) / 2, my = (y0 + y1) / 2;
	const Int w = min(image->getImageWidth(), (Int)((x1 - x0) * 2 / k + 0.5f)), h = min(image->getImageHeight(), (Int)((y1 - y0) * 2 / k + 0.5f));
	struct Size { const Image *image; Int w, h; Bool operator<( const Size& o ) const { return image != o.image ? image < o.image : w != o.w ? w < o.w : h < o.h; } };
	struct Corners { Image *part[4]; };
	static std::map<Size, Corners> s_plates;
	const Size size = { image, w, h };
	std::map<Size, Corners>::iterator it = s_plates.find(size);
	if (it == s_plates.end())
	{
		Corners c;
		const Region2D all = *image->getUV();
		const Real u = (all.hi.x - all.lo.x) * w / image->getImageWidth() * 0.5f, v = (all.hi.y - all.lo.y) * h / image->getImageHeight() * 0.5f;
		for (Int i = 0; i < 4; ++i)
		{
			Image *part = c.part[i] = newInstance(Image);
			part->setName(image->getName());
			part->setFilename(image->getFilename());
			part->setTextureWidth(image->getTextureSize()->x);
			part->setTextureHeight(image->getTextureSize()->y);
			part->setStatus(image->getStatus());
			part->setRawTextureData(const_cast<void *>(image->getRawTextureData()));
			Region2D uv;
			uv.lo.x = i & 1 ? all.hi.x - u : all.lo.x; uv.hi.x = uv.lo.x + u;
			uv.lo.y = i & 2 ? all.hi.y - v : all.lo.y; uv.hi.y = uv.lo.y + v;
			part->setUV(&uv);
			ICoord2D half;
			half.x = w / 2; half.y = h / 2;
			part->setImageSize(&half);
		}
		it = s_plates.insert(std::make_pair(size, c)).first;
	}
	TheDisplay->drawImage(it->second.part[0], x0, y0, mx, my);
	TheDisplay->drawImage(it->second.part[1], mx, y0, x1, my);
	TheDisplay->drawImage(it->second.part[2], x0, my, mx, y1);
	TheDisplay->drawImage(it->second.part[3], mx, my, x1, y1);
}

Int UAHud_armour( const Object *obj )
{
	if (!obj || !obj->getBodyModule())
		return 0;
	// what goes through armour hardly harms a man, so the short number of machines would call him a tank: for him only bullets count,
	// and for the men round a towed gun too, a machine for the rules, but a sniper hurts them
	const Int own = obj->isKindOf(KINDOF_INFANTRY) || (!obj->isKindOf(KINDOF_STRUCTURE) && stopped(obj, DAMAGE_SNIPER) < 100) ? stopped(obj, DAMAGE_SMALL_ARMS) : armorOf(obj, TRUE);
	return max(0, 100 - (Int)((100 - own) * UAEffects_taken(obj) + 0.5f));
}

void UAHud_plate( const char *name, const IRegion2D& r )
{
	plateAt(name, r, UAHud_barScale());
}

/// The picture is repeated in its length, each second piece mirrored so that no seam shows: stretched, its rim would grow thick.
void UAHud_plateWide( const char *name, const IRegion2D& r )
{
	const Image *image = picture(name);
	if (!image)
		return;
	const Real k = UAHud_barScale();
	const Int edge = (Int)(8 * k + 0.5f), x0 = r.lo.x - edge, x1 = r.hi.x + edge, y[3] = { r.lo.y - edge, (r.lo.y + r.hi.y) / 2, r.hi.y + edge };
	const Int corner = 60, high = min(image->getImageHeight(), (Int)((y[2] - y[0]) * 2 / k + 0.5f)), middle = image->getImageWidth() - 2 * corner;		// pixels of the picture
	const Int side = (Int)(corner * k / 2 + 0.5f), length = x1 - x0 - 2 * side, pieces = max(1, (Int)(length * 2 / k / middle + 0.5f));
	if (middle <= 0 || length <= 0)
		return;
	static std::map<AsciiString, Image *> s_parts;
	const Region2D all = *image->getUV();
	const Real u = (all.hi.x - all.lo.x) / image->getImageWidth(), v = (all.hi.y - all.lo.y) * high / image->getImageHeight() * 0.5f;
	for (Int row = 0; row < 2; ++row)
	{
		for (Int i = -1; i <= pieces; ++i)
		{
			const Int kind = i < 0 ? 0 : i == pieces ? 1 : 2 + (i & 1);
			AsciiString key;
			key.format("%s %d %d", name, kind, row);
			Image *&part = s_parts[key];
			if (!part)
			{
				part = newInstance(Image);
				part->setName(image->getName());
				part->setFilename(image->getFilename());
				part->setTextureWidth(image->getTextureSize()->x);
				part->setTextureHeight(image->getTextureSize()->y);
				part->setStatus(image->getStatus());
			}
			part->setRawTextureData(const_cast<void *>(image->getRawTextureData()));
			Region2D uv;
			uv.lo.x = kind == 0 ? all.lo.x : kind == 1 ? all.hi.x - u * corner : kind == 2 ? all.lo.x + u * corner : all.hi.x - u * corner;
			uv.hi.x = kind == 0 ? all.lo.x + u * corner : kind == 1 ? all.hi.x : kind == 2 ? all.hi.x - u * corner : all.lo.x + u * corner;
			uv.lo.y = row ? all.hi.y - v : all.lo.y;
			uv.hi.y = uv.lo.y + v;
			part->setUV(&uv);
			const Int a = i < 0 ? x0 : i == pieces ? x1 - side : x0 + side + length * i / pieces;
			const Int b = i < 0 ? x0 + side : i == pieces ? x1 : x0 + side + length * (i + 1) / pieces;
			TheDisplay->drawImage(part, a, y[row], b, y[row + 1]);
		}
	}
}

void UAHud_staffHelp( const Player *whom )
{
	Player *me = staffPlayer(), *friends[UACOALITION_FRIENDS];
	const Int n = me ? UACoalition_friends(me, friends) : 0;
	for (Int i = 0; i < n; ++i)
		if (friends[i] == whom)
			s_friend = i;
	openStaff(TRUE);
}

void UAHud_setThingTip( const UAThingTip& tip ) { s_thing = tip; }

Color UAHud_hintPaint( Int side )
{
	return side == 1 ? GameMakeColor(48, 88, 150, 245) : side == 2 ? GameMakeColor(150, 52, 38, 245) : GameMakeColor(88, 98, 100, 245);
}

static std::vector<IRegion2D> s_plates, s_covered;		///< the hints of this picture and of the one before

void UAHud_nextHints()
{
	s_covered.swap(s_plates);
	s_plates.clear();
}

Bool UAHud_underHint( const IRegion2D& r )
{
	for (size_t i = 0; i < s_covered.size(); ++i)
		if (r.hi.x > s_covered[i].lo.x && r.lo.x < s_covered[i].hi.x && r.hi.y > s_covered[i].lo.y && r.lo.y < s_covered[i].hi.y)
			return TRUE;
	return FALSE;
}

void UAHud_hintPlate( const IRegion2D& r, Int head, Color paint )
{
	s_plates.push_back(r);
	const Real k = UAHud_barScale();
	const Int w = r.hi.x - r.lo.x, h = r.hi.y - r.lo.y, soft = max(2, (Int)(4 * k));
	{
		IRegion2D shadow = r;
		shadow.lo.x += soft; shadow.lo.y += soft; shadow.hi.x += soft; shadow.hi.y += soft;
		Cut cut(shadow, 9 * k);
		TheDisplay->drawFillRect(shadow.lo.x, shadow.lo.y, w, h, GameMakeColor(0, 0, 0, 90));
	}
	Cut cut(r, 9 * k);
	TheDisplay->drawFillRect(r.lo.x, r.lo.y, w, h, GameMakeColor(62, 69, 52, 255));
	if (head <= 0)
		return;
	TheDisplay->drawFillRect(r.lo.x, r.lo.y, w, head, paint);
	TheDisplay->drawFillRect(r.lo.x, r.lo.y, w, head / 2, GameMakeColor(255, 255, 255, 16));		// light from above
	TheDisplay->drawFillRect(r.lo.x, r.lo.y + head, w, max(2, (Int)(3 * k)), GameMakeColor(0, 0, 0, 60));
}

/// the head in the colour of its side, below it what the thing is good for or the pictures of what beats it
void UAHud_drawCursorWord( const ICoord2D& mouse, const wchar_t *word )
{
	if (!UAHud_on())
		return;
	const Real k = UAHud_barScale();
	DisplayString *t = text(TXT_CURSOR_WORD, font(20, TRUE), UnicodeString(word));
	Int w, h;
	t->getSize(&w, &h);
	const Int padX = (Int)(9 * k), padY = (Int)(3 * k), side = max(24, (Int)(28 * k));
	const Int all = w + 2 * padX, tall = h + 2 * padY;
	Int x = mouse.x + side;
	if (x + all > (Int)TheDisplay->getWidth())
		x = mouse.x - side - all;		// no room at the right edge
	const Int y = max(0, min(mouse.y - tall / 2, (Int)TheDisplay->getHeight() - tall));
	TheDisplay->drawFillRect(x, y, all, tall, GameMakeColor(16, 19, 13, 205));
	TheDisplay->drawFillRect(x, y, max(2, (Int)(3 * k)), tall, GameMakeColor(238, 176, 52, 255));
	t->draw(x + padX, y + padY, GameMakeColor(255, 250, 236, 255), SHADE);
}

void UAHud_drawThingTip( const ICoord2D& mouse )
{
	if (s_hinted)
		return;
	enum { MOST = 3 };
	const Real k = UAHud_barScale();
	const Int pad = (Int)(12 * k), head = (Int)(36 * k), side = (Int)(70 * k), cell = (Int)(108 * k), name = (Int)(24 * k), label = (Int)(32 * k);
	const Int answers = min((Int)MOST, (Int)s_thing.answers.size());
	DisplayString *title = text(TXT_THING, font(18, TRUE), s_thing.name), *owner = text(TXT_THING_OWNER, font(13, FALSE), s_thing.owner);
	Int tw, th, ow, oh, bw = 0, bh = 0;
	title->getSize(&tw, &th);
	owner->getSize(&ow, &oh);
	if (!s_thing.words.isEmpty())
	{
		if (!s_thingWords)
			s_thingWords = TheDisplayStringManager->newDisplayString();
		if (s_thingWords->getFont() != font(15, FALSE))
			s_thingWords->setFont(font(15, FALSE));
		s_thingWords->setWordWrap((Int)(330 * k));
		if (s_thingWords->getText().compare(s_thing.words) != 0)
			s_thingWords->setText(s_thing.words);
		s_thingWords->getSize(&bw, &bh);
	}
	const Int w = max(max(tw + (ow ? ow + 2 * pad : 0), bw) + 2 * pad, max(answers * cell + pad, (Int)(180 * k)));
	const Int h = head + (bh ? bh + 2 * pad : 0) + (answers ? label + side + name + pad / 2 : 0);

	// below the pointer: the name and the health stand above the thing. Over the bar it goes above
	IRegion2D all;
	all.lo.x = max(0, min(mouse.x + pad, (Int)TheDisplay->getWidth() - w));
	all.lo.y = mouse.y + (Int)(44 * k);
	if (all.lo.y + h > (Int)TheDisplay->getHeight() * 3 / 4)
		all.lo.y = max(0, mouse.y - h - (Int)(60 * k));
	all.hi.x = all.lo.x + w;
	all.hi.y = all.lo.y + h;
	Color paint = UAHud_hintPaint(s_thing.side);
	if (s_thing.side == 0 && s_thing.colour)
	{
		UnsignedByte red, green, blue, alpha;
		GameGetColorComponents(s_thing.colour, &red, &green, &blue, &alpha);
		paint = GameMakeColor(red * 3 / 5, green * 3 / 5, blue * 3 / 5, 245);
	}
	UAHud_hintPlate(all, head, paint);
	title->draw(all.lo.x + pad, all.lo.y + (head - th) / 2, GameMakeColor(255, 255, 255, 255), SHADE);
	if (ow)
		owner->draw(all.hi.x - pad - ow, all.lo.y + (head - oh) / 2, GameMakeColor(236, 226, 214, 255), SHADE);
	Int y = all.lo.y + head;
	if (bh)
	{
		s_thingWords->draw(all.lo.x + pad, y + pad, GameMakeColor(239, 236, 226, 255), SHADE);
		y += bh + 2 * pad;
	}
	if (!answers)
		return;
	IRegion2D line;
	line.lo.x = all.lo.x + pad; line.hi.x = all.hi.x - pad; line.lo.y = y + (Int)(2 * k); line.hi.y = y + label;
	centred(TXT_THING_HEAD, line, 14, TRUE, UnicodeString(UA_T(L"\u0427\u0438\u043c \u0431\u0438\u0442\u0438", L"Good against it")), GameMakeColor(255, 206, 110, 255), SHADE, TRUE);
	y += label;
	for (Int i = 0; i < answers; ++i)
	{
		const ThingTemplate *t = s_thing.answers[i];
		IRegion2D r;
		r.lo.x = all.lo.x + pad / 2 + i * cell + (cell - side) / 2; r.hi.x = r.lo.x + side;
		r.lo.y = y; r.hi.y = y + side;
		{
			Cut cut(r, 6 * k);
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, side, side, GameMakeColor(110, 118, 90, 255));		// the rim of the picture
		}
		const Int rim = max(1, (Int)(2 * k));
		r.lo.x += rim; r.lo.y += rim; r.hi.x -= rim; r.hi.y -= rim;
		{
			Cut cut(r, 5 * k);
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor(24, 28, 19, 255));
			if (const Image *image = UAHud_sideImage(t->getButtonImage()))
				TheDisplay->drawImage(UAHud_square(image, r.hi.x - r.lo.x, r.hi.y - r.lo.y), r.lo.x, r.lo.y, r.hi.x, r.hi.y);
		}
		IRegion2D under;
		under.lo.x = all.lo.x + pad / 2 + i * cell + 2; under.hi.x = under.lo.x + cell - 4;
		under.lo.y = r.hi.y; under.hi.y = r.hi.y + name;
		centred(TXT_THING_ANSWER + i, under, 13, FALSE, t->getDisplayName(), GameMakeColor(239, 236, 226, 255));
	}
}

void UAHud_panelDraw( GameWindow *window, WinInstanceData *instData )
{
	Int x, y, w, h;
	window->winGetScreenPosition(&x, &y);
	window->winGetSize(&w, &h);
	IRegion2D r;
	r.lo.x = x; r.lo.y = y; r.hi.x = x + w; r.hi.y = y + h;
	UAHud_plate("UA_HPanel", r);
}

/// the middle of a wide picture for a square place, so nothing is squeezed
const Image *UAHud_square( const Image *image, Int w, Int h )
{
	if (!image || w <= 0 || h <= 0 || !UAHud_on())
		return image;
	const Int iw = image->getImageWidth(), ih = image->getImageHeight();
	const Real place = (Real)w / h, own = ih > 0 ? (Real)iw / ih : 1.0f;
	const Bool wide = place > 1.5f && place < 1.8f && own > 0.9f && own < 1.45f;		// the portrait: above and below it goes
	if (!wide && (place < 0.9f || place > 1.1f || own < 1.1f || own > 1.7f))
		return image;
	static std::map<const Image *, Image *> s_cut, s_flat;
	Image *&cut = wide ? s_flat[image] : s_cut[image];
	if (!cut || cut->getFilename().compare(image->getFilename()) != 0)		// the second: a picture with letters after a change of the language
	{
		if (!cut)
			cut = newInstance(Image);
		cut->setName(image->getName());
		cut->setFilename(image->getFilename());
		cut->setTextureWidth(image->getTextureSize()->x);
		cut->setTextureHeight(image->getTextureSize()->y);
		cut->setStatus(image->getStatus());
		cut->setRawTextureData(const_cast<void *>(image->getRawTextureData()));
		Region2D uv = *image->getUV();
		const Real spare = (1.0f - (wide ? own / place : 1.0f / own)) * 0.5f;
		// a picture that lies on its side in the texture is wide along v
		if ((BitIsSet(image->getStatus(), IMAGE_STATUS_ROTATED_90_CLOCKWISE) != 0) != (wide != 0))
		{
			const Real d = (uv.hi.y - uv.lo.y) * spare;
			uv.lo.y += d; uv.hi.y -= d;
		}
		else
		{
			const Real d = (uv.hi.x - uv.lo.x) * spare;
			uv.lo.x += d; uv.hi.x -= d;
		}
		cut->setUV(&uv);
		ICoord2D size;
		size.x = wide ? iw : ih; size.y = wide ? (Int)(iw / place) : ih;
		cut->setImageSize(&size);
	}
	return cut;
}

/// a power of the side column: a square plate of our metal and a picture that fills its window. The whole button follows the
/// layout of the column, so its frame is finer than that of a large panel
const Real SHORTCUT_PLATE = 112.0f;		// units of UA_HPanel along one side
void UAHud_shortcutPlace( GameWindow *plate, GameWindow *button )
{
	Int x, y, w, h, bx, by;
	plate->winGetPosition(&x, &y);
	plate->winGetSize(&w, &h);
	const Int side = min(w, h), edge = (Int)(side * PANEL_EDGE / SHORTCUT_PLATE + 0.5f);
	plate->winSetPosition(x + w - side, y + (h - side) / 2);
	plate->winSetSize(side, side);
	plate->winGetScreenPosition(&x, &y);
	button->winGetScreenPosition(&bx, &by);
	button->winGetPosition(&w, &h);
	button->winSetPosition(w + x + edge - bx, h + y + edge - by);
	button->winSetSize(side - 2 * edge, side - 2 * edge);
}

/// the column stands on the plate at the lower right, whatever size the player gave it. Called all the time: the slide only moves it sideways
void UAHud_shortcutColumn( GameWindow *column, GameWindow *lowest )
{
	if (!column || !lowest || !UAHud_on() || !s_master)
		return;
	const Int wanted = hudY(UAR_ArtRight.y0 + 4.0f - (s_levelsShown ? 90.0f : 0.0f)) - placeOf(lowest).hi.y;		// the metal itself begins 10 below the edge of its picture
	if (wanted == 0)
		return;
	Int x, y;
	column->winGetPosition(&x, &y);
	column->winSetPosition(x, y + wanted);
}

void UAHud_shortcutDraw( GameWindow *window, WinInstanceData *instData )
{
	const IRegion2D r = placeOf(window);
	plateAt("UA_HPanel", r, (r.hi.x - r.lo.x) / SHORTCUT_PLATE);
}

/// how much of each corner a button loses to fit its frame, in pixels; 0 = its frame is square
UAPortraitDraw g_uaPortraitDraw = nullptr;

Bool UAHud_drawLiving( GameWindow *window, const IRegion2D& place )
{
	static const NameKeyType PORTRAIT = TheNameKeyGenerator->nameToKey("ControlBar.wnd:CameoWindow");
	if (!g_uaPortraitDraw || window->winGetWindowId() != PORTRAIT || !UAHud_on() || !UALook_on(UALOOK_PORTRAIT) || !TheInGameUI || TheInGameUI->getSelectCount() != 1)
		return FALSE;
	const Drawable *one = TheInGameUI->getFirstSelectedDrawable();
	return one && one->getObject() && g_uaPortraitDraw(one->getObject(), place);
}

Real UAHud_cornerCut( GameWindow *window )
{
	if (!UAHud_on() || !TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
		return 0.0f;
	Int w, h;
	window->winGetSize(&w, &h);
	if (BitIsSet(window->winGetStatus(), WIN_STATUS_SHORTCUT_BUTTON))
		return w * PANEL_CUT / (SHORTCUT_PLATE - 2.0f * PANEL_EDGE);
	const IRegion2D r = placeOf(window);
	ICoord2D middle;
	middle.x = (r.lo.x + r.hi.x) / 2;
	middle.y = (r.lo.y + r.hi.y) / 2;
	for (const UAHudRect *plate : { &UAR_ArtCentre, &UAR_ArtRight })		// only the windows in the metal of the bar
	{
		const IRegion2D a = area(*plate);
		if (middle.x >= a.lo.x && middle.x < a.hi.x && middle.y >= a.lo.y && middle.y < a.hi.y)
			return CELL_CUT * UAHud_barScale();
	}
	return 0.0f;
}

/// order buttons outside our plates (superweapons at the side, skills of the general) become square too
void UAHud_squareWindow( GameWindow *window, const Image *image )
{
	if (!UAHud_on() || !image || !window || !TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
		return;
	const Real own = image->getImageHeight() > 0 ? (Real)image->getImageWidth() / image->getImageHeight() : 1.0f;
	Int x, y, w, h;
	window->winGetPosition(&x, &y);
	window->winGetSize(&w, &h);
	if (own < 1.1f || own > 1.7f || h < 12 || w * 10 < h * 11 || w * 10 > h * 16)		// the portrait is wider, it keeps its shape
		return;
	window->winSetPosition(x + (w - h) / 2, y);
	window->winSetSize(h, h);
}

namespace
{
	const Real TIP_WIDTH = 344.0f;

	void tipDraw( GameWindow *window, WinInstanceData *instData )
	{
		const IRegion2D r = placeOf(window);
		const Real k = UAHud_barScale();
		const Int pad = (Int)(15 * k);
		Int y = r.lo.y + (Int)(12 * k), w, h, right = r.hi.x - pad;
		{
			Int nw = 0, nh = 0;
			text(TXT_TIP_NAME, font(16, TRUE), s_tipName)->getSize(&nw, &nh);		// wrapped to its width when the tip was opened
			const Bool alone = s_tipRows.empty() && (!s_tipNeed || s_tipNeed->getTextLength() == 0) && (!s_tipText || s_tipText->getTextLength() == 0);
			UAHud_hintPlate(r, alone ? r.hi.y - r.lo.y : nh + (Int)(19 * k), UAHud_hintPaint(0));
		}
		if (!s_tipCost.isEmpty())
		{
			DisplayString *d = text(TXT_TIP_COST, font(16, TRUE), s_tipCost);
			d->getSize(&w, &h);
			d->draw(right - w, y, GameMakeColor(255, 206, 96, 255), SHADE);
			right -= w + (Int)(10 * k);
		}
		if (!s_tipKey.isEmpty())
		{
			DisplayString *d = text(TXT_TIP_KEY, font(13, TRUE), s_tipKey);
			d->getSize(&w, &h);
			const Int box = max(w, h) + (Int)(6 * k);
			TheDisplay->drawOpenRect(right - box, y, box, h + (Int)(4 * k), 1.0f, GameMakeColor(236, 226, 214, 200));
			d->draw(right - (box + w) / 2, y + (Int)(2 * k), GameMakeColor(236, 226, 214, 255), SHADE);
			right -= box + (Int)(8 * k);
		}
		DisplayString *d = text(TXT_TIP_NAME, font(16, TRUE), s_tipName);
		d->setWordWrap(right - r.lo.x - pad);
		d->getSize(&w, &h);
		d->draw(r.lo.x + pad, y, GameMakeColor(255, 255, 255, 255), SHADE);
		if (s_tipText && s_tipText->getTextLength() > 0)
		{
			y += h + (Int)(7 * k);
			s_tipText->draw(r.lo.x + pad, y + (Int)(8 * k), LIGHT, SHADE);
			s_tipText->getSize(&w, &h);
			y += (Int)(8 * k);
		}
		if (s_tipNeed && s_tipNeed->getTextLength() > 0)
		{
			y += h + (Int)(8 * k);
			s_tipNeed->draw(r.lo.x + pad, y, GameMakeColor(255, 150, 118, 255), SHADE);
			s_tipNeed->getSize(&w, &h);
		}
		if (!s_tipRows.empty())
		{
			y += h + (Int)(8 * k);
			TheDisplay->drawFillRect(r.lo.x + pad, y, r.hi.x - r.lo.x - 2 * pad, 1, GameMakeColor(150, 150, 110, 120));
			tipRows(s_tipRows, r.lo.x + pad, y + (Int)(6 * k), r.hi.x - r.lo.x - 2 * pad, TRUE);
		}
	}
}

/// the description of a button: name and key on the left, price on the right, the words under a line
void UAHud_tip( GameWindow *popup, GameWindow *button, const UnicodeString& name, const UnicodeString& cost, const UnicodeString& words, const UnicodeString& need, const UATipRows& rows )
{
	if (!popup)
		return;
	for (GameWindow *c = popup->winGetChild(); c; c = c->winGetNext())
		c->winHide(TRUE);
	popup->winSetDrawFunc(tipDraw);

	// "Name (&K)", "&Name" and "Name ($150)" -> the name; the key goes by the place of the button and not by the letter of the text
	UnicodeString clean;
	s_tipKey.clear();
	const Int key = keyOfWindow(button);
	if (key != KEY_NONE)
		s_tipKey = UASettings_groupKeyName(key, TRUE);
	else
		s_tipKey = sideKeyOf(button);
	const WideChar *s = name.str();
	for (Int i = 0; s[i]; ++i)
	{
		if (s[i] == L'(' && s[i + 1] == L'&' && s[i + 2] && s[i + 3] == L')')
		{
			i += 3;
			continue;
		}
		if (s[i] == L'&' && s[i + 1])
			continue;
		if (s[i] == L' ' && s[i + 1] == L'(' && s[i + 2] == L'$')
			break;
		clean.concat(s[i]);
	}
	clean.trim();
	s_tipName = clean;
	s_tipCost = cost;
	s_tipRows = rows;

	const Real k = UAHud_barScale();
	const Int w = (Int)(TIP_WIDTH * k), pad = (Int)(15 * k);
	if (!s_tipText)
		s_tipText = TheDisplayStringManager->newDisplayString();
	s_tipText->setFont(font(14, FALSE));
	s_tipText->setWordWrap(w - 2 * pad);
	UnicodeString body = words;
	body.trim();
	s_tipText->setText(body);
	if (!s_tipNeed)
		s_tipNeed = TheDisplayStringManager->newDisplayString();
	s_tipNeed->setFont(font(14, TRUE));
	s_tipNeed->setWordWrap(w - 2 * pad);
	s_tipNeed->setText(need);

	// the name may need two lines when the price is long
	Int nw, nh, bw = 0, bh = 0, cw = 0, ch;
	if (!s_tipCost.isEmpty())
		text(TXT_TIP_COST, font(16, TRUE), s_tipCost)->getSize(&cw, &ch);
	DisplayString *d = text(TXT_TIP_NAME, font(16, TRUE), s_tipName);
	d->setWordWrap(w - 2 * pad - (cw > 0 ? cw + (Int)(10 * k) : 0) - (s_tipKey.isEmpty() ? 0 : (Int)(32 * k)));
	d->getSize(&nw, &nh);
	if (!body.isEmpty())
		s_tipText->getSize(&bw, &bh);
	Int lw = 0, lh = 0;
	if (!need.isEmpty())
		s_tipNeed->getSize(&lw, &lh);
	const Int numbers = tipRows(rows, 0, 0, w - 2 * pad, FALSE);
	popup->winSetSize(w, (Int)(12 * k) + nh + (lh > 0 ? lh + (Int)(8 * k) : 0) + (body.isEmpty() ? 0 : (Int)(15 * k) + bh) + (numbers > 0 ? numbers + (Int)(14 * k) : 0) + (Int)(13 * k));
	UAHud_placePopup(popup, button);
}

/// the description of a button: above the plate it is on, or to the left of the shop
void UAHud_placePopup( GameWindow *popup, GameWindow *button )
{
	if (!popup || !button || !s_master)
		return;
	Int bx, by, bw, bh, w, h;
	button->winGetScreenPosition(&bx, &by);
	button->winGetSize(&bw, &bh);
	popup->winGetSize(&w, &h);
	const Int gap = max(6, (Int)(8 * UAHud_barScale())), right = (Int)TheDisplay->getWidth() - w - gap;
	Int x = bx + bw / 2 - w / 2, y;
	if (s_shop && s_shop->winIsChild(button))
	{
		x = shopEdge() - w - max(2, (Int)(3 * UAHud_barScale()));
		y = by;
	}
	else if (BitIsSet(button->winGetStatus(), WIN_STATUS_SHORTCUT_BUTTON))		// beside the column, not over it
	{
		x = bx - w - 2 * gap;
		y = min(by, hudY(UAR_ArtRight.y0) - h);
	}
	else if (bx < hudX(UAR_ArtLeft.x1))
		y = hudY(UAR_ArtLeft.y0) - h - gap;
	else if (bx > hudX(UAR_ArtRight.x0))
		y = min(by, hudY(UAR_ArtRight.y0)) - h - gap;
	else
		y = min(by, hudY(UAR_ArtCentre.y0)) - h - gap;
	popup->winSetPosition(max(gap, min(x, right)), max(gap, y));
}

//-------------------------------------------------------------------------------------------------
void UAHud_topRect( const UAHudRect& r, IRegion2D *out )
{
	const Real k = UAHud_barScale();
	const Int cx = TheDisplay->getUILayoutOriginX() + TheDisplay->getUILayoutWidth() / 2;
	out->lo.x = cx + (Int)((r.x0 - 960.0f) * k); out->hi.x = cx + (Int)((r.x1 - 960.0f) * k);
	out->lo.y = (Int)(r.y0 * k); out->hi.y = (Int)(r.y1 * k);
}

Bool UAHud_topBar( Int cx )
{
	if (!UAHud_on() || !picture("UA_HTop"))
		return FALSE;
	IRegion2D r;
	UAHud_topRect(UAR_ArtTop, &r);
	drawPicture("UA_HTop", r);
	return TRUE;
}

