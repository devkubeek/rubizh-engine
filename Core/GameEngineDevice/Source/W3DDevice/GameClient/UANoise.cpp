// UA build: the minimap without a radar. See UANoise.h.
// Only drawing: about 40 rectangles and one texture made here, no order and no random number of the match. The sounds are the
// stock events RadarOn and RadarOff, which the player's radar count plays by itself.
// Its brightness stays even: the grain changes twelve times a second but is faint, a torn picture comes every 9 seconds or so.


#include <math.h>

#include "Common/Energy.h"
#include "Common/FramePacer.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Radar.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RadarUpgrade.h"
#include "GameLogic/Object.h"
#include "W3DDevice/GameClient/UANoise.h"
#include "WW3D2/texture.h"
#include "WW3D2/surfaceclass.h"

namespace
{
	const Int GRAIN = 128;							///< side of the texture
	const Real FADE_SECONDS = 0.7f, TORN_EVERY = 9.0f, TORN_SECONDS = 0.26f;

	enum Cause { CAUSE_POWER, CAUSE_SABOTAGE, CAUSE_JAMMED, CAUSE_BUILDING, CAUSE_BUY, CAUSE_NO_RADAR, CAUSE_NO_HOUSE, CAUSE_SCRIPT };
	struct State
	{
		Cause cause = CAUSE_SCRIPT;
		Bool house = TRUE;			///< the thing with the radar is a building, not a vehicle
		Int seconds = 0;
	};

	Real s_gone = 0.0f;					///< 0 = the map, 1 = no map
	UnsignedInt s_real = 0, s_ms = 0, s_frame = 0, s_looked = 0;
	State s_state;
	Bool s_ownRadar = TRUE;			///< the headquarters of this army carries the radar (not so in Iran)

	/// own numbers: the ones of the game belong to the match
	Real chance( UnsignedInt n )
	{
		n = (n ^ 61u) ^ (n >> 16);
		n *= 9u;
		n ^= n >> 4;
		n *= 0x27d4eb2du;
		n ^= n >> 15;
		return (n & 0xffff) / 65536.0f;
	}

	Color tint( Int r, Int g, Int b, Real alpha ) { return GameMakeColor(r, g, b, (Int)(255.0f * min(1.0f, max(0.0f, alpha)))); }

	//---------------------------------------------------------------------------------------------- the cause
	RadarUpgrade *radarOf( Object *obj )
	{
		static const NameKeyType s_key = NAMEKEY("RadarUpgrade");
		for (BehaviorModule **m = obj->getBehaviorModules(); m && *m; ++m)
			if ((*m)->getModuleNameKey() == s_key)
				return (RadarUpgrade *)*m;
		return nullptr;
	}

	struct Found { Object *off = nullptr, *raw = nullptr, *plain = nullptr; Bool works = FALSE, headquarters = FALSE; };

	void look( Object *obj, void *data )
	{
		Found& f = *(Found *)data;
		if (obj->isEffectivelyDead())
			return;
		RadarUpgrade *radar = radarOf(obj);
		if (obj->isKindOf(KINDOF_COMMANDCENTER))
		{
			f.headquarters = TRUE;
			s_ownRadar = radar != nullptr;
		}
		if (!radar)
			return;
		if (obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			f.raw = obj;
		else if (!radar->isAlreadyUpgraded())
			f.plain = obj;
		else if (obj->isDisabled())
			f.off = obj;
		else
			f.works = TRUE;
	}

	State findCause()
	{
		State s;
		Player *me = ThePlayerList->getLocalPlayer();
		if (!me || TheRadar->isRadarHidden(me->getPlayerIndex()))
			return s;
		Found f;
		me->iterateObjects(look, &f);
		const UnsignedInt now = TheGameLogic->getFrame();
		const Energy *energy = me->getEnergy();
		if (energy && energy->getPowerSabotagedTillFrame() > now)
		{
			s.cause = CAUSE_SABOTAGE;
			s.seconds = (energy->getPowerSabotagedTillFrame() - now + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND;
		}
		else if (f.off)
		{
			s.cause = f.off->isDisabledByType(DISABLED_UNDERPOWERED) ? CAUSE_POWER : CAUSE_JAMMED;
			s.house = f.off->isKindOf(KINDOF_STRUCTURE);
		}
		else if (f.works)		// it works, but the lights of the base are out
			s.cause = CAUSE_POWER;
		else if (f.raw)
			s.cause = CAUSE_BUILDING;
		else if (f.plain)
			s.cause = CAUSE_BUY;
		else
			s.cause = s_ownRadar || !f.headquarters ? CAUSE_NO_HOUSE : CAUSE_NO_RADAR;
		return s;
	}

	void words( const State& s, UnicodeString& title, UnicodeString& advice )
	{
		switch (s.cause)
		{
			case CAUSE_POWER:
				title = UA_T(L"\u0411\u0420\u0410\u041a\u0423\u0404 \u0421\u0412\u0406\u0422\u041b\u0410", L"NOT ENOUGH POWER");
				advice = UA_T(L"\u041f\u043e\u0441\u0442\u0430\u0432 \u0435\u043b\u0435\u043a\u0442\u0440\u043e\u0441\u0442\u0430\u043d\u0446\u0456\u044e", L"Build a power plant");
				break;
			case CAUSE_SABOTAGE:
				title = UA_T(L"\u0414\u0418\u0412\u0415\u0420\u0421\u0406\u042f", L"SABOTAGE");
				advice.format(UA_T(L"\u0421\u0432\u0456\u0442\u043b\u043e \u043f\u043e\u0432\u0435\u0440\u043d\u0435\u0442\u044c\u0441\u044f \u0437\u0430 %d \u0441", L"The power is back in %d s"), s.seconds);
				break;
			case CAUSE_JAMMED:
				title = UA_T(L"\u0417\u0412'\u042f\u0417\u041e\u041a \u0413\u041b\u0423\u0428\u0410\u0422\u042c", L"SIGNAL JAMMED");
				advice = s.house ? UA_T(L"\u0428\u0442\u0430\u0431 \u0432\u0438\u043c\u043a\u043d\u0435\u043d\u043e, \u0437\u0430\u0447\u0435\u043a\u0430\u0439", L"The headquarters is out, wait")
					: UA_T(L"\u0420\u0430\u0434\u0430\u0440 \u0432\u0438\u043c\u043a\u043d\u0435\u043d\u043e, \u0437\u0430\u0447\u0435\u043a\u0430\u0439", L"The radar is out, wait");
				break;
			case CAUSE_BUILDING:
				title = UA_T(L"\u0428\u0422\u0410\u0411 \u0411\u0423\u0414\u0423\u0404\u0422\u042c\u0421\u042f", L"HEADQUARTERS RISING");
				advice = UA_T(L"\u041a\u0430\u0440\u0442\u0430 \u0431\u0443\u0434\u0435, \u043a\u043e\u043b\u0438 \u0434\u043e\u0431\u0443\u0434\u0443\u0454\u0448", L"The map comes when it is done");
				break;
			case CAUSE_BUY:
				title = UA_T(L"\u041d\u0415\u041c\u0410\u0404 \u0420\u0410\u0414\u0410\u0420\u0410", L"NO RADAR");
				advice = UA_T(L"\u041a\u0443\u043f\u0438 \u0440\u0430\u0434\u0430\u0440 \u0443 \u0448\u0442\u0430\u0431\u0456", L"Buy it in the headquarters");
				break;
			case CAUSE_NO_RADAR:
				title = UA_T(L"\u041d\u0415\u041c\u0410\u0404 \u0420\u0410\u0414\u0410\u0420\u0410", L"NO RADAR");
				advice = UA_T(L"\u0417\u0430\u043c\u043e\u0432 \u0440\u0430\u0434\u0430\u0440 \u043d\u0430 \u0437\u0430\u0432\u043e\u0434\u0456", L"Order one at the tank plant");
				break;
			case CAUSE_NO_HOUSE:
				title = UA_T(L"\u0428\u0422\u0410\u0411 \u0417\u041d\u0418\u0429\u0415\u041d\u041e", L"HEADQUARTERS LOST");
				advice = UA_T(L"\u0412\u0456\u0434\u0431\u0443\u0434\u0443\u0439 \u0439\u043e\u0433\u043e", L"Build it again");
				break;
			default:
				title = UA_T(L"\u041d\u0415\u041c\u0410\u0404 \u0417\u0412'\u042f\u0417\u041a\u0423", L"NO SIGNAL");
				advice = UA_T(L"\u041a\u0430\u0440\u0442\u0430 \u043f\u043e\u0432\u0435\u0440\u043d\u0435\u0442\u044c\u0441\u044f \u0437\u0433\u043e\u0434\u043e\u043c", L"The map will be back later");
				break;
		}
	}

	//---------------------------------------------------------------------------------------------- the picture
	/// white points of any alpha; the other image of it is read stretched, so it looks like streaks
	const Image *grain( Int which, const Region2D& uv )
	{
		static Image *s_images[2] = {};
		if (!s_images[0])
		{
			TextureClass *texture = MSGNEW("TextureClass") TextureClass(GRAIN, GRAIN, WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_1);
			SurfaceClass *surface = texture ? texture->Get_Surface_Level() : nullptr;
			if (!surface)
				return nullptr;
			int pitch;
			if (char *bits = (char *)surface->Lock(&pitch))
			{
				for (Int y = 0; y < GRAIN; ++y, bits += pitch)
					for (Int x = 0; x < GRAIN; ++x)
					{
						const Real a = chance(y * GRAIN + x + 7);
						((UnsignedInt *)bits)[x] = ((UnsignedInt)(255.0f * a * a) << 24) | 0xffffffu;
					}
				surface->Unlock();
			}
			REF_PTR_RELEASE(surface);
			texture->Get_Filter().Set_U_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_REPEAT);
			texture->Get_Filter().Set_V_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_REPEAT);
			for (Image *&image : s_images)
			{
				image = newInstance(Image);
				image->setStatus(IMAGE_STATUS_RAW_TEXTURE);
				image->setRawTextureData(texture);
				image->setTextureWidth(GRAIN);
				image->setTextureHeight(GRAIN);
				ICoord2D size = { GRAIN, GRAIN };
				image->setImageSize(&size);
			}
		}
		Region2D r = uv;
		s_images[which]->setUV(&r);
		return s_images[which];
	}

	void drawGrain( const ICoord2D& ul, const ICoord2D& lr, Int which, Real pointX, Real pointY, UnsignedInt tick, Color color )
	{
		Region2D uv;
		uv.lo.x = floorf(chance(tick * 2 + which) * GRAIN) / GRAIN;
		uv.lo.y = floorf(chance(tick * 2 + 991 + which) * GRAIN) / GRAIN;
		uv.hi.x = uv.lo.x + (lr.x - ul.x) / (pointX * GRAIN);
		uv.hi.y = uv.lo.y + (lr.y - ul.y) / (pointY * GRAIN);
		if (const Image *image = grain(which, uv))
			TheDisplay->drawImage(image, ul.x, ul.y, lr.x, lr.y, color);
	}

	/// the ground of the map in one piece, or in strips that slipped to the side
	void drawGround( const Image *terrain, const ICoord2D& ul, const ICoord2D& lr, Color color, Real slip, UnsignedInt seed )
	{
		if (slip <= 0.0f)
		{
			TheDisplay->drawImage(terrain, ul.x, ul.y, lr.x, lr.y, color);
			return;
		}
		enum { STRIPS = 9 };
		static Image *s_strips[STRIPS] = {};
		const Region2D all = *terrain->getUV();
		const Int w = lr.x - ul.x, h = lr.y - ul.y;
		for (Int i = 0; i < STRIPS; ++i)
		{
			Image *&strip = s_strips[i];
			if (!strip)
			{
				strip = newInstance(Image);
				strip->setStatus(IMAGE_STATUS_RAW_TEXTURE);
			}
			strip->setRawTextureData(const_cast<void *>(terrain->getRawTextureData()));
			strip->setTextureWidth(terrain->getTextureSize()->x);
			strip->setTextureHeight(terrain->getTextureSize()->y);
			const Real a = (Real)i / STRIPS, b = (Real)(i + 1) / STRIPS, away = (chance(seed * 31 + i) - 0.5f) * slip, side = all.hi.x - all.lo.x;
			// what slips out is cut off, the free end stays dark
			const Real from = max(0.0f, away), to = min(1.0f, 1.0f + away);
			Region2D uv;
			uv.lo.x = all.lo.x + side * (from - away);
			uv.hi.x = all.lo.x + side * (to - away);
			uv.lo.y = all.lo.y + (all.hi.y - all.lo.y) * a;
			uv.hi.y = all.lo.y + (all.hi.y - all.lo.y) * b;
			strip->setUV(&uv);
			TheDisplay->drawImage(strip, ul.x + (Int)(w * from), ul.y + (Int)(h * a), ul.x + (Int)(w * to), ul.y + (Int)(h * b), color);
		}
	}

	/// a soft bar that creeps down
	void drawBar( const ICoord2D& ul, const ICoord2D& lr, Real at, Real high, Real alpha )
	{
		enum { STEPS = 10 };
		const Real h = (Real)(lr.y - ul.y), top = ul.y - high * h + at * h * (1.0f + high);
		for (Int i = 0; i < STEPS; ++i)
		{
			const Int a = max(ul.y, (Int)(top + high * h * i / STEPS)), b = min(lr.y, (Int)(top + high * h * (i + 1) / STEPS));
			const Real x = (i + 0.5f) / STEPS;
			if (b > a)
				TheDisplay->drawFillRect(ul.x, a, lr.x - ul.x, b - a, tint(158, 178, 128, alpha * x * x * (i == STEPS - 1 ? 0.6f : 1.0f)));
		}
	}

	/// sets the text, smaller if it is wider than its room; without shrink it only says whether it fits
	Bool fit( DisplayString *line, const UnicodeString& t, const char *face, Real size, Int room, Bool shrink = TRUE )
	{
		for (;; size -= 1.0f)
		{
			line->setFont(TheWindowManager->winFindFont(face, max(7, (Int)(0.82f * UAHud_letters(size) + 0.5f)), FALSE));
			line->setText(t);
			if (line->getWidth() <= room)
				return TRUE;
			if (!shrink || size < 12.0f)
				return FALSE;
		}
	}

	void drawWords( const ICoord2D& ul, const ICoord2D& lr, Real seen )
	{
		enum { LINES = 3 };		// the cause, then the advice in one or two lines
		static DisplayString *s_lines[LINES] = {};
		static UnicodeString s_title, s_advice;
		static Int s_wide = 0;
		UnicodeString title, advice;
		words(s_state, title, advice);
		const Int room = (lr.x - ul.x) * 94 / 100;
		if (s_wide != room || s_title.compare(title) != 0 || s_advice.compare(advice) != 0)
		{
			s_wide = room;
			s_title = title;
			s_advice = advice;
			for (DisplayString *&l : s_lines)
				if (!l)
					l = TheDisplayStringManager->newDisplayString();
			s_lines[2]->setText(UnicodeString::TheEmptyString);
			fit(s_lines[0], title, "UAOswald", 24.0f, room);
			if (!fit(s_lines[1], advice, "UAInter", 17.0f, room, FALSE))
			{
				// too long for one line: broken at the space next to the middle
				const WideChar *t = advice.str();
				const Int n = advice.getLength();
				Int cut = n;
				for (Int i = 0; i < n; ++i)
					if (t[i] == L' ' && abs(2 * i - n) < abs(2 * cut - n))
						cut = i;
				UnicodeString part;
				part.format(L"%.*ls", cut, t);
				fit(s_lines[1], part, "UAInter", 17.0f, room);
				if (cut < n)
					fit(s_lines[2], UnicodeString(t + cut + 1), "UAInter", 17.0f, room);
			}
		}
		Int wide[LINES], high[LINES], all = 0;
		for (Int i = 0; i < LINES; ++i)
		{
			s_lines[i]->getSize(&wide[i], &high[i]);
			if (s_lines[i]->getTextLength() == 0)
				high[i] = 0;
			all += high[i];
		}
		const Int pad = max(4, (Int)(9 * UAHud_barScale()));
		all += 2 * pad;
		Int y = (ul.y + lr.y - all) / 2;
		TheDisplay->drawFillRect(ul.x, y, lr.x - ul.x, all, tint(6, 9, 6, 0.72f * seen));
		TheDisplay->drawFillRect(ul.x, y, lr.x - ul.x, 1, tint(110, 126, 82, 0.7f * seen));
		TheDisplay->drawFillRect(ul.x, y + all - 1, lr.x - ul.x, 1, tint(110, 126, 82, 0.7f * seen));
		y += pad;
		for (Int i = 0; i < LINES; ++i)
		{
			if (high[i] > 0)
				s_lines[i]->draw((ul.x + lr.x - wide[i]) / 2, y, i ? tint(239, 236, 226, seen) : tint(242, 181, 58, seen), tint(0, 0, 0, 0.85f * seen));
			y += high[i];
		}
	}
}

void UANoise_draw( const Image *terrain, const ICoord2D& ul, const ICoord2D& lr, Bool hasRadar )
{
	const UnsignedInt real = timeGetTime(), frame = TheGameLogic->getFrame();
	const Bool fresh = frame < s_frame || frame < 2;		// another match: nothing fades
	const Real passed = FramePacer::UA_Step > 0.0f ? FramePacer::UA_Step : min(0.1f, (real - s_real) * 0.001f);		// a film of the self-test has its own time
	const Real step = passed / FADE_SECONDS;
	s_real = real;
	s_ms += (UnsignedInt)(passed * 1000.0f + 0.5f);
	const UnsignedInt ms = s_ms;
	s_frame = frame;
	if (fresh)
	{
		s_gone = hasRadar ? 0.0f : 1.0f;
		s_ownRadar = TRUE;
		s_looked = 0;
	}
	else
		s_gone = hasRadar ? max(0.0f, s_gone - step) : min(1.0f, s_gone + step);
	if (hasRadar && s_gone <= 0.0f)
		return;
	if (!hasRadar && (s_looked == 0 || frame - s_looked >= LOGICFRAMES_PER_SECOND / 3))
	{
		s_looked = max(1u, frame);
		s_state = findCause();
	}

	const Real gone = s_gone * s_gone * (3.0f - 2.0f * s_gone), changing = 4.0f * gone * (1.0f - gone), k = UAHud_barScale();
	const Real seconds = (ms % 3600000u) * 0.001f;
	const UnsignedInt turn = (UnsignedInt)(seconds / TORN_EVERY);
	const Real torn = seconds - turn * TORN_EVERY - 1.0f - chance(turn) * (TORN_EVERY - 2.0f);
	const Bool isTorn = torn >= 0.0f && torn < TORN_SECONDS;
	const Int w = lr.x - ul.x, h = lr.y - ul.y;
	if (!hasRadar)
	{
		TheDisplay->drawFillRect(ul.x, ul.y, w, h, tint(9, 13, 9, 1.0f));
		const Real slip = isTorn ? 0.16f : changing * 0.10f;
		drawGround(terrain, ul, lr, tint(205, 228, 165, 0.80f + 0.20f * (1.0f - gone)), slip, ms / 90);
	}
	drawGrain(ul, lr, 0, max(1.0f, 1.6f * k), max(1.0f, 1.6f * k), ms / 83, tint(176, 192, 150, 0.17f * gone + 0.30f * changing));
	drawGrain(ul, lr, 1, 26.0f * k, max(1.0f, 2.0f * k), ms / 140, tint(150, 168, 120, 0.10f * gone + 0.20f * changing));
	drawBar(ul, lr, fmodf(seconds / 7.0f, 1.0f), 0.22f, 0.15f * gone);
	drawBar(ul, lr, fmodf(seconds / 11.3f + 0.4f, 1.0f), 0.09f, 0.20f * gone);
	if (isTorn && !hasRadar)
	{
		const Int y = ul.y + (Int)(h * (0.15f + 0.7f * chance(turn + 77)));
		TheDisplay->drawFillRect(ul.x, y, w, max(1, (Int)(3 * k)), tint(200, 210, 170, 0.28f));
	}
	if (!hasRadar)
		drawWords(ul, lr, max(0.0f, gone * 1.6f - 0.6f));
}
