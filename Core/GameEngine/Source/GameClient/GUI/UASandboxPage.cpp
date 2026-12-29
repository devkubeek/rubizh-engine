// UA build: the page "Sandbox" of the menu, see UASandboxBar.h: the ground, weather, hour and both armies are chosen before the battle
// loads. It stands beside the list of the page "Play" (UAMenu.cpp). Places are in units of 1280 x 720.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/RandomValue.h"
#include "GameClient/Display.h"
#include "GameClient/UAArmory.h"
#include "GameClient/UAFront.h"
#include "GameClient/UALang.h"
#include "GameClient/UASandboxBar.h"
#include "GameClient/UAScenes.h"

#include <string>
#include <vector>

namespace
{
	using namespace uakit;

	enum Row { R_GROUND, R_SIZE, R_RIVER, R_FOREST, R_TOWN, R_HILLS, R_SKY, R_HOUR, R_FORCE, R_ROWS, R_LESS = R_ROWS, R_MORE, R_LUCK, R_WEST, R_EAST, R_GO };
	struct Key { Row row; Int value; Real x, y, w, h; };

	struct Box { Real x, y, w, h; };
	const Box LAND = { 288, 104, 600, 356 }, AIR = { 288, 472, 600, 148 }, MEN = { 904, 104, 336, 516 };
	const Real PLAN = 256.0f;
	Bool s_typing = FALSE;

	const wchar_t *const nameOf( Row row, Int value )
	{
		const wchar_t *const WORDS[R_ROWS][4] = {
			{ UA_T(L"\u00ab\u0420\u0443\u0431\u0456\u0436\u00bb", L"Rubizh"), UA_T(L"\u041d\u043e\u0432\u0430 \u043a\u0430\u0440\u0442\u0430", L"New map") },
			{ UA_T(L"\u041c\u0430\u043b\u0430", L"Small"), UA_T(L"\u0421\u0435\u0440\u0435\u0434\u043d\u044f", L"Middle"), UA_T(L"\u0412\u0435\u043b\u0438\u043a\u0430", L"Large") },
			{ UA_T(L"\u041d\u0435\u043c\u0430\u0454", L"None"), UA_T(L"\u0404", L"Yes") },
			{ UA_T(L"\u041c\u0430\u043b\u043e", L"Little"), UA_T(L"\u041d\u043e\u0440\u043c\u0430", L"Some"), UA_T(L"\u0411\u0430\u0433\u0430\u0442\u043e", L"Much") },
			{ UA_T(L"\u041d\u0435\u043c\u0430\u0454", L"None"), UA_T(L"\u041c\u0430\u043b\u0435", L"Small"), UA_T(L"\u0412\u0435\u043b\u0438\u043a\u0435", L"Large") },
			{ UA_T(L"\u0420\u0456\u0432\u043d\u043e", L"Flat"), UA_T(L"\u0421\u0435\u0440\u0435\u0434\u043d\u0456", L"Some"), UA_T(L"\u0412\u0438\u0441\u043e\u043a\u0456", L"High") },
			{ UA_T(L"\u042f\u0441\u043d\u043e", L"Clear"), UA_T(L"\u0425\u043c\u0430\u0440\u0438", L"Clouds"), UA_T(L"\u0414\u043e\u0449", L"Rain"), UA_T(L"\u0422\u0443\u043c\u0430\u043d", L"Fog") },
			{ UA_T(L"\u0420\u0430\u043d\u043e\u043a", L"Dawn"), UA_T(L"\u0414\u0435\u043d\u044c", L"Day"), UA_T(L"\u0412\u0435\u0447\u0456\u0440", L"Dusk"), UA_T(L"\u041d\u0456\u0447", L"Night") },
			{ UA_T(L"\u041d\u0456\u043a\u043e\u0433\u043e, \u0440\u043e\u0437\u0441\u0442\u0430\u0432\u043b\u044e \u0441\u0430\u043c", L"Nobody, I will place them"), UA_T(L"\u0417\u0430\u0433\u0456\u043d", L"A squad"), UA_T(L"\u0411\u0430\u0433\u0430\u0442\u043e \u0432\u0456\u0439\u0441\u044c\u043a\u0430", L"Many troops") } };
		return WORDS[row][value];
	}
	const Int MANY[R_ROWS] = { 2, 3, 2, 3, 3, 3, 4, 4, 3 };

	int *choiceOf( Row row )
	{
		UASandboxSetup& s = UASandbox_setup();
		switch (row)
		{
			case R_SIZE: return &s.map.size;
			case R_RIVER: return &s.map.river;
			case R_FOREST: return &s.map.forest;
			case R_TOWN: return &s.map.town;
			case R_HILLS: return &s.map.hills;
			case R_SKY: return &s.sky;
			case R_HOUR: return &s.hour;
			case R_FORCE: return &s.force;
			case R_WEST: return &s.army[1];
			case R_EAST: return &s.army[2];
			default: return nullptr;
		}
	}

	Bool isChosen( const Key& key )
	{
		if (key.row == R_GROUND)
			return key.value == (UASandbox_setup().newMap ? 1 : 0);
		const int *choice = choiceOf(key.row);
		return choice && *choice == key.value;
	}

	void layout( std::vector<Key>& keys )
	{
		keys.clear();
		auto line = [&]( Row row, Int count, Real x, Real y, Real w, Real h )
		{
			for (Int i = 0; i < count; ++i)
				keys.push_back({ row, i, x + i * (w + 6.0f) / count, y, (w + 6.0f) / count - 6.0f, h });
		};
		line(R_GROUND, 2, LAND.x + 16.0f, LAND.y + 40.0f, LAND.w - 32.0f, 36.0f);
		if (UASandbox_setup().newMap)
		{
			const Real x = LAND.x + 354.0f, y = LAND.y + 86.0f, w = LAND.x + LAND.w - 16.0f - x;
			keys.push_back({ R_LESS, 0, x, y, 32.0f, 36.0f });
			keys.push_back({ R_MORE, 0, x + 92.0f, y, 32.0f, 36.0f });
			keys.push_back({ R_LUCK, 0, x + 130.0f, y, w - 130.0f, 36.0f });
			for (Int r = R_SIZE; r <= R_HILLS; ++r)
				line((Row)r, MANY[r], x, y + r * 44.0f, w, 36.0f);
		}
		line(R_SKY, MANY[R_SKY], AIR.x + 130.0f, AIR.y + 22.0f, AIR.w - 146.0f, 44.0f);
		line(R_HOUR, MANY[R_HOUR], AIR.x + 130.0f, AIR.y + 82.0f, AIR.w - 146.0f, 44.0f);
		for (Int side = 0; side < 2; ++side)
			for (Int i = 0; i < UAArmory_armies(); ++i)
				keys.push_back({ side ? R_EAST : R_WEST, i, MEN.x + 16.0f + (i % 4) * 77.5f, MEN.y + 40.0f + side * 150.0f + (i / 4) * 50.0f, 71.5f, 44.0f });
		for (Int i = 0; i < 3; ++i)
			keys.push_back({ R_FORCE, i, MEN.x + 16.0f, MEN.y + 342.0f + i * 45.0f, MEN.w - 32.0f, 39.0f });
		keys.push_back({ R_GO, 0, UAPAGE_MAIN_X, UAPAGE_MAIN_Y, UAPAGE_MAIN_W, UAPAGE_MAIN_H });
	}

	void set( Row row, Int value )
	{
		UASandboxSetup& s = UASandbox_setup();
		s_typing = FALSE;
		if (row == R_GROUND)
			s.newMap = value == 1;
		else if (row == R_LESS || row == R_MORE)
			s.map.number = (s.map.number + 9998 + (row == R_MORE ? 1 : -1)) % 9999 + 1;
		else if (row == R_LUCK)
			s.map.number = GameClientRandomValue(1, 9999);
		else if (int *choice = choiceOf(row))
			*choice = value;
	}

	void head( const char *key, const wchar_t *t, Real x, Real y )
	{
		text(key, UnicodeString(t), TITLE, 18.0f, x, y, 0.0f, 28.0f, -1, rgb(TEXT));
	}
}

void UASandboxPage_draw()
{
	const UASandboxSetup& s = UASandbox_setup();
	for (const Box& b : { LAND, AIR, MEN })
		panel(b.x, b.y, b.w, b.h, rgb(0x0a0e08, 225));
	head("sbp_land", UA_T(L"\u041a\u0430\u0440\u0442\u0430", L"Map"), LAND.x + 16.0f, LAND.y + 8.0f);
	IRegion2D plan;
	plan.lo.x = left() + px(LAND.x + 16.0f); plan.lo.y = top() + px(LAND.y + 86.0f);
	plan.hi.x = plan.lo.x + px(PLAN); plan.hi.y = plan.lo.y + px(PLAN);
	UASandbox_drawGround(plan);
	const Real labels = LAND.x + 288.0f;
	if (s.newMap)
	{
		static const char *const KEYS[6] = { "sbp_l0", "sbp_l1", "sbp_l2", "sbp_l3", "sbp_l4", "sbp_l5" };
		const wchar_t *const LABELS[6] = { UA_T(L"\u041d\u043e\u043c\u0435\u0440", L"Number"), UA_T(L"\u0420\u043e\u0437\u043c\u0456\u0440", L"Size"), UA_T(L"\u0420\u0456\u0447\u043a\u0430", L"River"), UA_T(L"\u041b\u0456\u0441", L"Forest"), UA_T(L"\u041c\u0456\u0441\u0442\u043e", L"Town"), UA_T(L"\u041f\u0430\u0433\u043e\u0440\u0431\u0438", L"Hills") };
		for (Int i = 0; i < 6; ++i)
			text(KEYS[i], UnicodeString(LABELS[i]), STRONG, 14.0f, labels, LAND.y + 86.0f + i * 44.0f, 0.0f, 36.0f, -1, rgb(MUTED));
		UnicodeString number;
		number.format(s_typing ? L"%d_" : L"%d", s.map.number);
		text("sbp_number", number, TITLE, 20.0f, LAND.x + 386.0f, LAND.y + 86.0f, 60.0f, 36.0f, 0, rgb(BRIGHT));
	}
	else
	{
		text("sbp_r1", UnicodeString(UA_T(L"\u041a\u0430\u0440\u0442\u0430 \u00ab\u0420\u0443\u0431\u0456\u0436\u00bb \u0431\u0435\u0437 \u0431\u0430\u0437", L"The Rubizh map without bases")), STRONG, 16.0f, labels, LAND.y + 90.0f, 0.0f, 26.0f, -1, rgb(TEXT));
		text("sbp_r2", UnicodeString(UA_T(L"\u0412\u0435\u043b\u0438\u043a\u0430, \u043d\u0430\u043c\u0430\u043b\u044c\u043e\u0432\u0430\u043d\u0430 \u0432\u0440\u0443\u0447\u043d\u0443.", L"Large, made by hand.")), BODY, 14.0f, labels, LAND.y + 118.0f, 0.0f, 22.0f, -1, rgb(MUTED));
		text("sbp_r3", UnicodeString(UA_T(L"\u0420\u0456\u0447\u043a\u0430, \u043c\u043e\u0441\u0442\u0438, \u043b\u0456\u0441, \u043c\u0456\u0441\u0442\u0435\u0447\u043a\u043e.", L"A river, bridges, woods, a town.")), BODY, 14.0f, labels, LAND.y + 140.0f, 0.0f, 22.0f, -1, rgb(MUTED));
	}
	head("sbp_sky", UA_T(L"\u041f\u043e\u0433\u043e\u0434\u0430", L"Weather"), AIR.x + 16.0f, AIR.y + 30.0f);
	head("sbp_hour", UA_T(L"\u0427\u0430\u0441 \u0434\u043e\u0431\u0438", L"Time of day"), AIR.x + 16.0f, AIR.y + 90.0f);
	for (Int side = 1; side <= 2; ++side)
	{
		const Real y = MEN.y + 8.0f + (side - 1) * 150.0f;
		text(side == 1 ? "sbp_west" : "sbp_east", UnicodeString(side == 1 ? UA_T(L"\u0417\u0430\u0445\u0456\u0434", L"West") : UA_T(L"\u0421\u0445\u0456\u0434", L"East")), TITLE, 18.0f, MEN.x + 16.0f, y, 0.0f, 28.0f, -1, rgb(side == 1 ? 0xa9c9ff : 0xffb39c));
		text(side == 1 ? "sbp_west_a" : "sbp_east_a", UAArmory_name(s.army[side]), STRONG, 15.0f, MEN.x + 100.0f, y, MEN.w - 116.0f, 28.0f, 1, rgb(TEXT));
	}
	head("sbp_force", UA_T(L"\u041d\u0430 \u043f\u043e\u043b\u0456 \u0432\u0456\u0434 \u043f\u043e\u0447\u0430\u0442\u043a\u0443", L"On the field at first"), MEN.x + 16.0f, MEN.y + 310.0f);
	text("sbp_note", UnicodeString(UA_T(L"\u0412\u0456\u0439\u0441\u044c\u043a\u043e, \u043f\u043e\u0433\u043e\u0434\u0443 \u0439 \u0447\u0430\u0441 \u043c\u043e\u0436\u043d\u0430 \u0437\u043c\u0456\u043d\u0438\u0442\u0438 \u0439 \u0442\u0430\u043c", L"All of it can be changed inside too")), BODY, 13.0f, MEN.x + 16.0f, MEN.y + 482.0f, MEN.w - 32.0f, 24.0f, 0, rgb(MUTED));

	std::vector<Key> keys;
	layout(keys);
	for (const Key& key : keys)
	{
		char name[24];
		snprintf(name, sizeof(name), "sbp_key%d", key.row * 10 + key.value);
		const Real on = glow(name, isOver(key.x, key.y, key.w, key.h));
		const Bool chosen = isChosen(key);
		strcat(name, "t");
		if (key.row == R_GO)
		{
			const Real drop = plate(key.x, key.y, key.w, key.h, on, GOLD);
			mainText(name, UnicodeString(UA_T(L"\u041f\u043e\u0447\u0430\u0442\u0438", L"Begin")), key.x, key.y + drop, key.w, key.h, rgb(INK));
			continue;
		}
		if (key.row == R_LESS || key.row == R_MORE || key.row == R_LUCK)
		{
			const Real drop = plate(key.x, key.y, key.w, key.h, on);
			text(name, UnicodeString(key.row == R_LESS ? L"\u2212" : key.row == R_MORE ? L"+" : UA_T(L"\u041d\u0430\u0432\u043c\u0430\u043d\u043d\u044f", L"Random")), STRONG, key.row == R_LUCK ? 14.0f : 18.0f, key.x, key.y + drop, key.w, key.h, 0, rgb(TEXT));
			continue;
		}
		panel(key.x, key.y, key.w, key.h, chosen ? rgb(0x3a3115, 235) : rgb(0x171c12, 235), on, chosen);
		if (key.row == R_WEST || key.row == R_EAST)
			flag(UAArmory_faction(key.value), key.x + (key.w - FLAG_W) * 0.5f, key.y + (key.h - FLAG_H) * 0.5f, FALSE, chosen || on > 0.5f ? 0xffffffff : GameMakeColor(190, 190, 190, 255));
		else
			text(name, UnicodeString(nameOf(key.row, key.value)), STRONG, key.row >= R_SIZE && key.row <= R_HILLS ? 14.0f : 15.0f, key.x, key.y, key.w, key.h, 0, rgb(chosen ? BRIGHT : TEXT));
	}
}

Bool UASandboxPage_press()
{
	std::vector<Key> keys;
	layout(keys);
	for (const Key& key : keys)
		if (isOver(key.x, key.y, key.w, key.h))
		{
			click();
			set(key.row, key.value);
			return key.row == R_GO;
		}
	s_typing = FALSE;
	return FALSE;
}

Bool UASandboxPage_key( UnsignedByte key, Bool down ) { return UASandbox_typeNumber(key, down, s_typing); }

void UASandboxPage_test( const char *key, Int value )
{
	static const struct { const char *name; Row row; } NAMES[] = { { "ground", R_GROUND }, { "size", R_SIZE }, { "river", R_RIVER }, { "forest", R_FOREST }, { "town", R_TOWN }, { "hills", R_HILLS },
		{ "sky", R_SKY }, { "hour", R_HOUR }, { "force", R_FORCE }, { "west", R_WEST }, { "east", R_EAST } };
	for (const auto& n : NAMES)
		if (std::string(key) == n.name)
			set(n.row, value);
	if (std::string(key) == "number")
		UASandbox_setup().map.number = max(1, value);
}
