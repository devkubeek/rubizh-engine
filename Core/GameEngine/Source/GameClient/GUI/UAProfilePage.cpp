// UA build: see UAProfilePage.h

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/Display.h"
#include "GameClient/Image.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/UAArmory.h"
#include "GameClient/UADiorama.h"
#include "GameClient/UALang.h"
#include "GameClient/UAProfile.h"
#include "GameClient/UAProfilePage.h"
#include "GameClient/UAScenes.h"

namespace
{
	using namespace uakit;

	struct Box { Real x, y, w, h; };
	Bool over( const Box& b ) { return isOver(b.x, b.y, b.w, b.h); }

	enum Tab { SOLDIER, HANGAR, FIGURES, TABS };
	Bool s_open = FALSE;
	Int s_tab = SOLDIER;
	Int s_held = -1;			// place of a figure where the button went down

	const Real LEFT = 40.0f, WIDE = 376.0f, GAP = 8.0f;
	Real high() { return -top() / scale(); }				// the page keeps to the top of the display, as the bar does
	Real low() { return top() / scale(); }

	Box tabBox( Int i ) { return { LEFT + i * (120.0f + GAP), 74.0f + high(), 120.0f, 34.0f }; }
	Box doneBox() { return { (Real)UAPAGE_MAIN_X, UAPAGE_MAIN_Y + low(), (Real)UAPAGE_MAIN_W, (Real)UAPAGE_MAIN_H }; }
	/// n-th tile of a row of so many
	Box tile( Int n, Int columns, Real y, Real h, Real step = 0.0f )
	{
		const Real w = (WIDE - GAP * (columns - 1)) / columns;
		return { LEFT + (n % columns) * (w + GAP), y + high() + (n / columns) * (h + (step > 0.0f ? step : GAP)), w, h };
	}

	// ---- the soldier
	Box uniformBox( Int i ) { return tile(i, 4, 146.0f, 62.0f); }
	Box poseBox( Int i ) { return tile(i, 2, 318.0f, 36.0f); }
	Box gearBox( Int i ) { return tile(i, 2, 438.0f, 36.0f); }
	Box lineBox() { return { LEFT, 558.0f + high(), WIDE, 40.0f }; }
	Box lineStep( Int way ) { const Box b = lineBox(); return { way < 0 ? b.x : b.x + b.w - 44.0f, b.y, 44.0f, b.h }; }
	struct Choice { Int bit; const WideChar *ukrainian, *english; const char *picture; };
	const Choice POSES[UAPOSE_COUNT] = { { UAPOSE_TABLE, L"\u0417\u0430 \u0441\u0442\u043e\u043b\u043e\u043c", L"At the table", nullptr }, { UAPOSE_FREE, L"\u0412\u0456\u043b\u044c\u043d\u043e", L"At ease", nullptr }, { UAPOSE_BACK, L"\u0417\u0431\u0440\u043e\u044f \u0437\u0430 \u0441\u043f\u0438\u043d\u043e\u044e", L"Weapon on the back", nullptr }, { UAPOSE_ARMED, L"\u0417\u0456 \u0437\u0431\u0440\u043e\u0454\u044e", L"Weapon in hands", nullptr } };
	const Choice GEAR[] = { { UAWEAR_GLASSES, L"\u041e\u043a\u0443\u043b\u044f\u0440\u0438", L"Glasses", nullptr }, { UAWEAR_GOGGLES, L"\u0417\u0430\u0445\u0438\u0441\u043d\u0430 \u043c\u0430\u0441\u043a\u0430", L"Goggles", nullptr }, { UAWEAR_NIGHT, L"\u041d\u0456\u0447\u043d\u0435 \u0431\u0430\u0447\u0435\u043d\u043d\u044f", L"Night vision", nullptr }, { UAWEAR_HELMET, L"\u0406\u043d\u0448\u0438\u0439 \u0448\u043e\u043b\u043e\u043c", L"Other helmet", nullptr } };

	// ---- the hangar
	Box machineBox() { return { LEFT, 146.0f + high(), WIDE, 68.0f }; }
	Box changeBox() { const Box b = machineBox(); return { b.x + b.w - 126.0f, b.y + 14.0f, 112.0f, 40.0f }; }
	Box gateBox( Int i ) { return tile(i, 5, 254.0f, 50.0f); }
	Box thingBox( Int i ) { return tile(i, 2, 366.0f, 96.0f); }
	const Choice GATES[UADIO_COUNT] = { { UADIO_DAY, L"\u0414\u0435\u043d\u044c", L"Day", "UA_TIDay" }, { UADIO_EVENING, L"\u0417\u0430\u0445\u0456\u0434 \u0441\u043e\u043d\u0446\u044f", L"Sunset", "UA_TIEvening" }, { UADIO_NIGHT, L"\u041d\u0456\u0447", L"Night", "UA_TINight" }, { UADIO_RAIN, L"\u0414\u043e\u0449", L"Rain", "UA_TIRain" }, { UADIO_FOG, L"\u0422\u0443\u043c\u0430\u043d", L"Fog", "UA_TIFog" } };
	const Choice THINGS[] = { { UATHING_DOG, L"\u0412\u0456\u0432\u0447\u0430\u0440\u043a\u0430", L"Shepherd dog", "UA_TIDog" }, { UATHING_THERMOS, L"\u0422\u0435\u0440\u043c\u043e\u0441", L"Thermos", "UA_TIThermos" }, { UATHING_CASES, L"\u0413\u0456\u043b\u044c\u0437\u0438", L"Shell cases", "UA_TICases" }, { UATHING_DRONE, L"\u0414\u0440\u043e\u043d", L"Drone", "UA_TIDrone" } };

	// ---- the figures
	Box placeBox( Int i ) { return tile(i, 3, 146.0f, 58.0f); }
	Box figureBox( Int i ) { return tile(i, 3, 318.0f, 54.0f); }		// i from 0: the widget without "none"

	Int army() { const Int own = UAProfile_get().army; return own >= 0 ? own : UAArmory_homeArmy(); }
	Int gearThere() { return UAArmory_soldierGear(army(), UAProfile_get().gear); }

	void head( const char *key, const WideChar *ukrainian, const WideChar *english, Real y )
	{
		text(key, UnicodeString(UA_T(ukrainian, english)), STRONG, 15.0f, LEFT, y + high(), WIDE, 22.0f, -1, rgb(MUTED), TRUE);
	}

	/// a button that stays lit while its thing is chosen
	void choice( const char *group, Int n, const Box& b, const Choice& c, Bool on, Bool there = TRUE )
	{
		char key[24];
		snprintf(key, sizeof(key), "prof_%s%d", group, n);
		const Real light = glow(key, there && over(b));
		const Image *image = c.picture ? TheMappedImageCollection->findImageByName(AsciiString(c.picture)) : nullptr;
		const Real strip = c.picture ? 20.0f : b.h;
		if (c.picture)
		{
			const Int x0 = left() + px(b.x), y0 = top() + px(b.y), x1 = left() + px(b.x + b.w), y1 = top() + px(b.y + b.h - strip);
			const Int k = on ? 255 : 205 + (Int)(50 * light);
			if (image)
				TheDisplay->drawImage(image, x0, y0, x1, y1, GameMakeColor(k, k, k, 255));
			else
				TheDisplay->drawFillRect(x0, y0, x1 - x0, y1 - y0, rgb(0x20261c));
		}
		fill(b.x, b.y + b.h - strip, b.w, strip, on ? rgb(AMBER) : rgb(0x151a12, 225));
		uakit::edge(b.x, b.y, b.w, b.h, light, on);
		text(key, UnicodeString(UA_T(c.ukrainian, c.english)), STRONG, c.picture ? 12.5f : 14.5f, b.x, b.y + b.h - strip, b.w, strip, 0, on ? rgb(INK) : !there ? rgb(0x6a7259) : light > 0.5f ? rgb(BRIGHT) : rgb(TEXT));
	}

	void drawSoldier()
	{
		const UAProfile& p = UAProfile_get();
		head("prof_h1", L"\u0424\u043e\u0440\u043c\u0430", L"Uniform", 118.0f);
		char key[24];
		for (Int i = 0; i < UAArmory_armies(); ++i)
		{
			const Box b = uniformBox(i);
			const Bool on = army() == i;
			snprintf(key, sizeof(key), "prof_a%d", i);
			const Real light = glow(key, over(b));
			panel(b.x, b.y, b.w, b.h, rgb(on ? 0x2b3225 : 0x0e120b, 225), light, on);
			flag(UAArmory_faction(i), b.x + (b.w - FLAG_W) * 0.5f, b.y + 11.0f);
			text(key, UAArmory_name(i), STRONG, UAArmory_name(i).getLength() > 12 ? 10.0f : 13.0f, b.x, b.y + 36.0f, b.w, 20.0f, 0, on || light > 0.5f ? rgb(BRIGHT) : rgb(TEXT));
		}
		head("prof_h2", L"\u041f\u043e\u0437\u0430", L"Pose", 290.0f);
		for (Int i = 0; i < UAPOSE_COUNT; ++i)
			choice("p", i, poseBox(i), POSES[i], p.pose == i);
		head("prof_h3", L"\u0421\u043f\u043e\u0440\u044f\u0434\u0436\u0435\u043d\u043d\u044f", L"Gear", 410.0f);
		const Int there = gearThere();
		for (Int i = 0; i < ARRAY_SIZE(GEAR); ++i)
			choice("g", i, gearBox(i), GEAR[i], (p.gear & there & GEAR[i].bit) != 0, (there & GEAR[i].bit) != 0);
		head("prof_h4", L"\u0420\u044f\u0434\u043e\u043a \u043f\u0456\u0434 \u0456\u043c\u0435\u043d\u0435\u043c", L"Line under the name", 530.0f);
		const Box b = lineBox();
		panel(b.x, b.y, b.w, b.h, rgb(0x0e120b, 225));
		text("prof_line", p.line ? UAProfile_line(p.line) : UnicodeString(UA_T(L"\u0411\u0435\u0437 \u0440\u044f\u0434\u043a\u0430", L"No line")), STRONG, 15.0f, b.x, b.y, b.w, b.h, 0, rgb(p.line ? TEXT : MUTED));
		for (Int way = -1; way <= 1; way += 2)
		{
			const Box s = lineStep(way);
			const Color c = rgb(glow(way < 0 ? "prof_l0" : "prof_l1", over(s)) > 0.5f ? BRIGHT : TEXT);
			const Real mx = s.x + s.w * 0.5f, my = s.y + s.h * 0.5f, d = 5.0f * way;
			TheDisplay->drawLine(left() + px(mx - d), top() + px(my - 7.0f), left() + px(mx + d * 0.6f), top() + px(my), 2.6f * scale(), c);
			TheDisplay->drawLine(left() + px(mx + d * 0.6f), top() + px(my), left() + px(mx - d), top() + px(my + 7.0f), 2.6f * scale(), c);
		}
	}

	void drawHangar()
	{
		const UAProfile& p = UAProfile_get();
		head("prof_h1", L"\u0422\u0432\u043e\u044f \u043c\u0430\u0448\u0438\u043d\u0430", L"Your machine", 118.0f);
		const Box b = machineBox(), c = changeBox();
		panel(b.x, b.y, b.w, b.h, rgb(0x0e120b, 225));
		UAArmoryThing thing = UAArmory_homeMachine();
		if (thing.icon)
			TheDisplay->drawImage(thing.icon, left() + px(b.x + 8.0f), top() + px(b.y + 8.0f), left() + px(b.x + 60.0f), top() + px(b.y + 60.0f));
		text("prof_m", thing.name, STRONG, 16.0f, b.x + 72.0f, b.y, c.x - b.x - 80.0f, b.h, -1, rgb(TEXT));
		const Real down = plate(c.x, c.y, c.w, c.h, glow("prof_mc", over(c)));
		text("prof_mc", UnicodeString(UA_T(L"\u0417\u043c\u0456\u043d\u0438\u0442\u0438", L"Change")), STRONG, 15.0f, c.x, c.y + down, c.w, c.h, 0, rgb(TEXT));
		head("prof_h2", L"\u0417\u0430 \u0432\u043e\u0440\u043e\u0442\u0430\u043c\u0438", L"Beyond the gate", 226.0f);
		for (Int i = 0; i < UADIO_COUNT; ++i)
			choice("w", i, gateBox(i), GATES[i], p.weather == GATES[i].bit);
		head("prof_h3", L"\u041f\u043e\u0440\u0443\u0447 \u0456 \u043d\u0430 \u0441\u0442\u043e\u043b\u0456", L"Beside you and on the table", 338.0f);
		for (Int i = 0; i < ARRAY_SIZE(THINGS); ++i)
			choice("t", i, thingBox(i), THINGS[i], (p.things & THINGS[i].bit) != 0);
	}

	void drawFigure( const char *group, Int n, const Box& b, Int widget, Bool on, Bool lifted = FALSE )
	{
		char key[24], second[24];
		snprintf(key, sizeof(key), "prof_%s%d", group, n);
		snprintf(second, sizeof(second), "prof_%s%dw", group, n);
		const Real light = glow(key, over(b));
		panel(b.x, b.y, b.w, b.h, rgb(on ? 0x2b3225 : 0x0e120b, lifted ? 110 : 225), light, on);
		if (widget == UAWIDGET_NONE)
		{
			text(key, UnicodeString(L"+"), TITLE, 22.0f, b.x, b.y, b.w, b.h, 0, rgb(0x6a7259));
			return;
		}
		const Int alpha = lifted ? 90 : 255;
		text(key, UAProfile_value(widget), TITLE, 20.0f, b.x + 4.0f, b.y + 5.0f, b.w - 8.0f, 26.0f, 0, rgb(light > 0.5f ? BRIGHT : TEXT, alpha));
		text(second, UAProfile_name(widget), BODY, 12.5f, b.x + 2.0f, b.y + 31.0f, b.w - 4.0f, 18.0f, 0, rgb(MUTED, alpha));
	}

	void drawFigures()
	{
		const UAProfile& p = UAProfile_get();
		head("prof_h1", L"\u041d\u0430 \u0433\u043e\u043b\u043e\u0432\u043d\u043e\u043c\u0443 \u0435\u043a\u0440\u0430\u043d\u0456", L"On the main screen", 118.0f);
		if (s_held < 0)
			for (Int i = 0; i < UAPROFILE_PLACES; ++i)
				if (p.widgets[i] && isPressed(placeBox(i).x, placeBox(i).y, placeBox(i).w, placeBox(i).h))
					s_held = i;
		for (Int i = 0; i < UAPROFILE_PLACES; ++i)
			drawFigure("f", i, placeBox(i), p.widgets[i], s_held >= 0 && s_held != i && over(placeBox(i)), s_held == i);
		head("prof_h2", L"\u041d\u0430\u0442\u0438\u0441\u043d\u0438, \u0449\u043e\u0431 \u0434\u043e\u0434\u0430\u0442\u0438 \u0430\u0431\u043e \u043f\u0440\u0438\u0431\u0440\u0430\u0442\u0438", L"Press to add or take away", 290.0f);
		for (Int w = 1; w < UAWIDGET_COUNT; ++w)
		{
			Bool on = FALSE;
			for (Int place : p.widgets)
				on |= place == w;
			drawFigure("k", w, figureBox(w - 1), w, on);
		}
		text("prof_drag", UnicodeString(UA_T(L"\u041f\u0435\u0440\u0435\u0442\u044f\u0433\u043d\u0438 \u0447\u0438\u0441\u043b\u043e \u043d\u0430 \u0456\u043d\u0448\u0435 \u043c\u0456\u0441\u0446\u0435", L"Drag a figure to another place")), BODY, 13.0f, LEFT, 572.0f + high(), WIDE, 20.0f, -1, rgb(MUTED), TRUE);
	}

	Bool pressSoldier( UAProfile& p )
	{
		for (Int i = 0; i < UAArmory_armies(); ++i)
			if (over(uniformBox(i)))
				return p.army = i, TRUE;
		for (Int i = 0; i < UAPOSE_COUNT; ++i)
			if (over(poseBox(i)))
				return p.pose = i, TRUE;
		for (const Choice& g : GEAR)
			if (over(gearBox((Int)(&g - GEAR))))
			{
				if (!(gearThere() & g.bit))
					return FALSE;
				p.gear ^= g.bit;
				if (p.gear & g.bit & (UAWEAR_GLASSES | UAWEAR_GOGGLES))			// both cover the eyes
					p.gear &= ~((UAWEAR_GLASSES | UAWEAR_GOGGLES) & ~g.bit);
				return TRUE;
			}
		for (Int way = -1; way <= 1; way += 2)
			if (over(lineStep(way)))
				return p.line = (p.line + way + UAPROFILE_LINES) % UAPROFILE_LINES, TRUE;
		return FALSE;
	}

	Bool pressHangar( UAProfile& p )
	{
		for (Int i = 0; i < UADIO_COUNT; ++i)
			if (over(gateBox(i)))
				return p.weather = GATES[i].bit, TRUE;
		for (const Choice& t : THINGS)
			if (over(thingBox((Int)(&t - THINGS))))
				return p.things ^= t.bit, TRUE;
		return FALSE;
	}

	Bool pressFigures( UAProfile& p, Int held )
	{
		for (Int i = 0; i < UAPROFILE_PLACES; ++i)
			if (over(placeBox(i)))
			{
				if (held >= 0 && held != i)
				{
					const Int was = p.widgets[i];
					p.widgets[i] = p.widgets[held];
					p.widgets[held] = was;
					return TRUE;
				}
				const Bool full = p.widgets[i] != UAWIDGET_NONE;
				p.widgets[i] = UAWIDGET_NONE;
				return full;
			}
		if (held >= 0)
			return FALSE;
		for (Int w = 1; w < UAWIDGET_COUNT; ++w)
			if (over(figureBox(w - 1)))
			{
				for (Int& place : p.widgets)
					if (place == w)
						return place = UAWIDGET_NONE, TRUE;
				for (Int& place : p.widgets)
					if (place == UAWIDGET_NONE)
						return place = w, TRUE;
				return FALSE;
			}
		return FALSE;
	}
}

void UAProfilePage_open( Int tab )
{
	s_open = TRUE;
	s_tab = max(0, min(TABS - 1, tab));
	s_held = -1;
}

void UAProfilePage_close() { s_open = FALSE; }
Bool UAProfilePage_isOpen() { return s_open; }

void UAProfilePage_draw()
{
	if (!s_open)
		return;
	static const WideChar *const NAMES[TABS][2] = { { L"\u0411\u043e\u0454\u0446\u044c", L"Soldier" }, { L"\u0410\u043d\u0433\u0430\u0440", L"Hangar" }, { L"\u0412\u0456\u0434\u0436\u0435\u0442\u0438", L"Widgets" } };
	char key[16];
	for (Int i = 0; i < TABS; ++i)
	{
		const Box b = tabBox(i);
		snprintf(key, sizeof(key), "prof_tab%d", i);
		const Real light = glow(key, over(b));
		fill(b.x, b.y, b.w, b.h, i == s_tab ? rgb(AMBER) : rgb(0x151a12, 225));
		uakit::edge(b.x, b.y, b.w, b.h, light, i == s_tab);
		text(key, UnicodeString(UA_T(NAMES[i][0], NAMES[i][1])), TITLE, 16.0f, b.x, b.y, b.w, b.h, 0, i == s_tab ? rgb(INK) : light > 0.5f ? rgb(BRIGHT) : rgb(TEXT));
	}
	if (s_tab == SOLDIER)
		drawSoldier();
	else if (s_tab == HANGAR)
		drawHangar();
	else
		drawFigures();
	const Box d = doneBox();
	const Real down = plate(d.x, d.y, d.w, d.h, glow("prof_done", over(d)), GOLD);
	mainText("prof_done", UnicodeString(UA_T(L"\u0413\u043e\u0442\u043e\u0432\u043e", L"Done")), d.x, d.y + down, d.w, d.h, rgb(INK));
}

Bool UAProfilePage_press()
{
	if (!s_open)
		return FALSE;
	const Int held = s_held;
	s_held = -1;
	if (over(doneBox()))
	{
		click();
		UAProfilePage_close();
		return TRUE;
	}
	for (Int i = 0; i < TABS; ++i)
		if (over(tabBox(i)))
		{
			click();
			s_tab = i;
			return TRUE;
		}
	if (s_tab == HANGAR && over(changeBox()))
	{
		click();
		UAArmory_openHome();
		return TRUE;
	}
	UAProfile p = UAProfile_get();
	if (s_tab == SOLDIER ? pressSoldier(p) : s_tab == HANGAR ? pressHangar(p) : pressFigures(p, held))
	{
		click();
		UAProfile_set(p);
	}
	return UAFront_rowAt() == UAFRONT_NOTHING;
}

Bool UAProfilePage_key( UnsignedByte key, Bool down )
{
	if (!s_open || key != KEY_ESC)
		return FALSE;
	if (!down)
		UAProfilePage_close();
	return TRUE;
}
