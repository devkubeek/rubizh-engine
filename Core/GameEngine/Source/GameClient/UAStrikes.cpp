// UA build, Rubizh map: the warning of a superweapon. See UAStrikes.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <set>

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/GameAudio.h"
#include "Common/Radar.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/UAReplayBar.h"
#include "GameClient/UABorders.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UARange.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UASound.h"
#include "GameClient/UAStrikes.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/UABaseHold.h"
#include "GameLogic/UALevels.h"
#include "GameLogic/UAShop.h"
#include "GameLogic/UAStrong.h"

namespace
{
	enum { POINTS = 96, TXT_TIME = 0, TXT_WHAT, TXT_COUNT };
	DisplayString *s_text[TXT_COUNT] = {};

	struct Laid { Real x, y, radius; UABorderLine line; };
	std::vector<Laid> s_laid;					///< the ground does not move: a circle is laid once

	Int mySide() { return ThePlayerList && ThePlayerList->getLocalPlayer() ? UAHud_side(ThePlayerList->getLocalPlayer()) : 0; }

	const UABorderLine& circle( const UAStrike& s )
	{
		for (const Laid& l : s_laid)
			if (l.x == s.at.x && l.y == s.at.y && l.radius == s.radius)
				return l.line;
		if (s_laid.size() > 12)
			s_laid.clear();
		s_laid.emplace_back();
		Laid& l = s_laid.back();
		l.x = s.at.x; l.y = s.at.y; l.radius = s.radius;
		for (Int i = 0; i < POINTS; ++i)
		{
			const Real a = 2.0f * PI * i / POINTS, c = cosf(a), n = sinf(a), in = max(1.0f, s.radius - 30.0f);
			const UABorderLine::Point p = { s.at.x + c * s.radius, s.at.y + n * s.radius, UARange_ground(s.at.x + c * s.radius, s.at.y + n * s.radius) };
			const UABorderLine::Point q = { s.at.x + c * in, s.at.y + n * in, UARange_ground(s.at.x + c * in, s.at.y + n * in) };
			l.line.at.push_back(p);
			l.line.inner.push_back(q);
		}
		return l.line;
	}

	/// the recordings are called UA_Sw_<what>_<army>, tools/voices/super.py
	const char *armyOf( const SpecialPowerTemplate *power )
	{
		static const struct { const char *power, *army; } ARMY[] =
		{
			{ "Order_UAFlamingo", "ua" }, { "SuperweaponUAFlamingo", "ua" }, { "AM_SuperweaponDarkEagle", "us" }, { "NT_SuperweaponJointStrike", "nt" }, { "IL_SuperweaponJericho", "il" },
			{ "CN_SuperweaponAtlas", "cn" }, { "IN_SuperweaponKhorramshahr", "ir" }, { "RF_SuperweaponOreshnik", "ru" }, { "Order_BurstRocket", "kp" },
		};
		for (const auto& a : ARMY)
			if (power && power->getName() == a.power)
				return a.army;
		return nullptr;
	}

	/// the power that makes this object a superweapon, or null
	const SpecialPowerTemplate *superOf( const Object *obj )
	{
		for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
		{
			SpecialPowerModuleInterface *sp = (*m)->getSpecialPower();
			const SpecialPowerTemplate *power = sp ? sp->getSpecialPowerTemplate() : nullptr;
			if (power && power->hasPublicTimer() && armyOf(power))
				return power;
		}
		return nullptr;
	}

	/// FALSE = there is no such recording (older archives)
	Bool sayName( const char *what, const SpecialPowerTemplate *power )
	{
		const char *army = armyOf(power);
		if (!army || !TheAudio)
			return FALSE;
		AsciiString event;
		event.format("UA_Sw_%s_%s", what, army);
		const Bool have = TheAudio->findAudioEventInfo(event) != nullptr;
		if (UASelfTest_on())
			fprintf(stderr, "[EVA] frame %u says %s%s\n", TheGameLogic->getFrame(), event.str(), have ? "" : ": NO RECORDING");
		if (have)
			UAFeed_voice(event.str());
		return have;
	}

	DisplayString *text( Int slot, const UnicodeString& t, Real size )
	{
		if (!s_text[slot])
			s_text[slot] = TheDisplayStringManager->newDisplayString();
		GameFont *font = TheFontLibrary->getFont(AsciiString("UAInterBold"), max(8, (Int)(size * 0.75f * UAHud_scale() + 0.5f)), FALSE);
		if (!font)
			font = TheFontLibrary->getFont(AsciiString("Arial"), max(8, (Int)(size * 0.75f * UAHud_scale() + 0.5f)), TRUE);
		if (font && s_text[slot]->getFont() != font)
			s_text[slot]->setFont(font);
		if (s_text[slot]->getText().compare(t) != 0)
			s_text[slot]->setText(t);
		return s_text[slot];
	}

	/// The own superweapon has charged. The engine announces that only for buildings, the launchers of Russia and North Korea drive.
	void sayReady()
	{
		static std::set<ObjectID> s_ready;
		static UnsignedInt s_seen = 0;
		const UnsignedInt now = TheGameLogic->getFrame();
		if (now < s_seen)
			s_ready.clear();					// another match
		else if (now < s_seen + LOGICFRAMES_PER_SECOND / 3)
			return;
		s_seen = now;
		std::set<ObjectID> ready;
		const SpecialPowerTemplate *news = nullptr;
		for (const Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (!o->isKindOf(KINDOF_FS_SUPERWEAPON) || o->getControllingPlayer() != ThePlayerList->getLocalPlayer()
				|| o->isEffectivelyDead() || o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
				continue;
			const SpecialPowerTemplate *power = superOf(o);
			const SpecialPowerModuleInterface *sp = power ? o->getSpecialPowerModule(power) : nullptr;
			if (!sp || !sp->isReady())
				continue;
			ready.insert(o->getID());
			if (!s_ready.count(o->getID()))
				news = power;
		}
		s_ready.swap(ready);
		if (news && !sayName("ready", news))
			UAFeed_voice("UA_Rz_reset");
	}
}

void UAStrikes_launched( const UAStrike& strike )
{
	const Int mine = mySide();
	if (strike.card < 0 && strike.aircraft == INVALID_ID)
		UAReplay_mark(UAMARK_STRIKE, strike.side);
	if (TheRadar && !UAReplay_jumping())
		TheRadar->createEvent(&strike.at, strike.side == mine ? RADAR_EVENT_INFORMATION : RADAR_EVENT_UNDER_ATTACK, 8.0f);
	if (mine == 0 || strike.side == mine)
		return;
	UASound_ui("UA_StrikeWarn");
	if (strike.card >= 0)					// the list of events has its name already
		return;
	if (strike.aircraft != INVALID_ID)
		UAFeed_say(UAFEED_BAD, TRUE, UnicodeString(UA_T(L"\u041b\u0435\u0442\u0438\u0442\u044c \u0432\u043e\u0440\u043e\u0436\u0438\u0439 \u0431\u043e\u043c\u0431\u0430\u0440\u0434\u0443\u0432\u0430\u043b\u044c\u043d\u0438\u043a! \u0417\u0431\u0438\u0439 \u0439\u043e\u0433\u043e", L"Enemy air strike on its way! Shoot the aircraft down")));
	else if (strike.base == mine)
		UAFeed_say(UAFEED_BAD, TRUE, UnicodeString(UA_T(L"\u0421\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u044f \u043b\u0435\u0442\u0438\u0442\u044c \u043d\u0430 \u043d\u0430\u0448\u0443 \u0431\u0430\u0437\u0443!", L"A superweapon is coming to our base!")));
	else
		UAFeed_say(UAFEED_BAD, TRUE, UnicodeString(UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u0437\u0430\u043f\u0443\u0441\u0442\u0438\u0432 \u0441\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u044e!", L"The enemy has fired a superweapon!")));
}

void UAStrikes_seen( const Coord3D& at, Int side )
{
	const Int mine = mySide();
	if (mine == 0 || side == mine || UAReplay_jumping())
		return;
	if (TheRadar)
		TheRadar->createEvent(&at, RADAR_EVENT_UNDER_ATTACK, 6.0f);
	UASound_ui("UA_StrikeWarn");
	if (UASelfTest_on())
		fprintf(stderr, "[SELFTEST] cargo plane seen at %.0f %.0f, frame %u\n", at.x, at.y, TheGameLogic->getFrame());
}

void UAStrikes_built( const Object *weapon )
{
	const Int mine = mySide(), side = UAHud_sideOfObject(weapon);
	if (!UAHud_on() || mine == 0 || side == 0 || side == mine)
		return;
	UnicodeString t;
	t.format(UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u0437\u0431\u0443\u0434\u0443\u0432\u0430\u0432 \u0441\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u044e: %ls", L"The enemy has built a superweapon: %ls"), weapon->getTemplate()->getDisplayName().str());
	UASound_ui("UA_StrikeWarn");
	UAFeed_say(UAFEED_BAD, TRUE, t);
	sayName("built", superOf(weapon));
}

void UAStrikes_fired( const Object *from, const SpecialPowerTemplate *power )
{
	const Int mine = mySide();
	if (!UAHud_on() || mine == 0 || from->getControllingPlayer() == ThePlayerList->getLocalPlayer())
		return;
	sayName(UAHud_sideOfObject(from) == mine ? "ally" : "foe", power);
}

// The old recordings of the announcer know three weapons, all of another game. Built, launched and ready: see
// UAStrikes_built, UAStrikes_fired and sayReady, with the name of the weapon.
Bool UAStrikes_ownWords( EvaMessage message )
{
	return message >= EVA_SuperweaponDetected_Own_ParticleCannon && message <= EVA_SuperweaponReady_Enemy_ScudStorm
		&& UAHud_on() && TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
}

bool UAStrikes_atHome()
{
	const Int mine = mySide();
	if (mine == 0 || UABaseHold_framesLeft(mine) > 0)
		return false;
	for (const UAStrike& s : UABaseHold_strikes())
		if (s.base == mine && s.side != mine && TheGameLogic->getFrame() < s.hits + 2 * LOGICFRAMES_PER_SECOND)
			return true;
	return false;
}

void UAStrikes_lines( std::vector<UABorderLine>& lines )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	const Int mine = mySide();
	for (const UAStrike& s : UABaseHold_strikes())
	{
		UABorderLine line = circle(s);
		line.colour = s.side == mine ? UABorderLine::TIGHT : UABorderLine::SHUT;
		// it beats, quicker when the blow is near
		const Real left = now < s.hits ? (Real)(s.hits - now) / LOGICFRAMES_PER_SECOND : 0.0f;
		line.strong = 0.7f + 0.3f * sinf((timeGetTime() % 100000u) * (left < 3.0f ? 0.016f : 0.007f));
		lines.push_back(line);
	}
}

void UAStrikes_drawWords()
{
	if (!UAHud_on() || !TheTacticalView || !TheDisplay)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Int mine = mySide();
	if (mine != 0 && !UAReplay_jumping())
		sayReady();
	// one plate: the blow that comes first, those on the own base before all others
	const UAStrike *next = nullptr;
	for (const UAStrike& s : UABaseHold_strikes())
	{
		if (now >= s.hits + 2 * LOGICFRAMES_PER_SECOND)
			continue;
		const Bool home = s.base == mine && s.side != mine, was = next && next->base == mine && next->side != mine;
		if (!next || (home && !was) || (home == was && s.hits < next->hits))
			next = &s;
	}
	if (!next)
		return;
	const Bool home = next->base == mine && next->side != mine;
	UnicodeString time, what;
	if (now < next->hits)
		time.format(UA_T(L"\u0423\u0434\u0430\u0440 \u0437\u0430 %d \u0441", L"Impact in %d s"), (Int)((next->hits - now + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND));
	else
		time = UnicodeString(UA_T(L"\u0423\u0434\u0430\u0440!", L"Impact!"));
	if (home)
		what = UABaseHold_framesLeft(mine) > 0 ? UnicodeString(UA_T(L"\u0411\u0430\u0437\u0430 \u043f\u0456\u0434 \u0449\u0438\u0442\u0430\u043c\u0438", L"The base is under shields"))
			: UAHud_glyphReady() ? UnicodeString(UA_T(L"\u0422\u0438\u0441\u043d\u0438 \u00ab\u0422\u0440\u0438\u043c\u0430\u0442\u0438 \u0440\u0443\u0431\u0456\u0436!\u00bb", L"Press \"Hold the line!\"")) : UnicodeString(UA_T(L"\u0429\u0438\u0442\u0438 \u0449\u0435 \u043d\u0435 \u0433\u043e\u0442\u043e\u0432\u0456", L"The shields are not ready yet"));
	else if (next->card >= 0)
		what = UAStrong_is(next->card) ? UAShop_name(next->card) : UALevels_name(next->card);
	else if (next->aircraft != INVALID_ID)
		what = next->side == mine ? UnicodeString(UA_T(L"\u041d\u0430\u0448 \u0430\u0432\u0456\u0430\u0443\u0434\u0430\u0440", L"Our air strike")) : UnicodeString(UA_T(L"\u0412\u043e\u0440\u043e\u0436\u0438\u0439 \u0430\u0432\u0456\u0430\u0443\u0434\u0430\u0440", L"Enemy air strike"));
	else
		what = next->side == mine ? UnicodeString(UA_T(L"\u041d\u0430\u0448\u0430 \u0441\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u044f", L"Our superweapon")) : UnicodeString(UA_T(L"\u0412\u043e\u0440\u043e\u0436\u0430 \u0441\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u044f", L"Enemy superweapon"));

	const Real k = UAHud_scale();
	DisplayString *one = text(TXT_TIME, time, 34.0f), *two = text(TXT_WHAT, what, 22.0f);
	Int w1 = 0, h1 = 0, w2 = 0, h2 = 0;
	one->getSize(&w1, &h1);
	two->getSize(&w2, &h2);
	const Int pad = (Int)(12 * k), bar = max(3, (Int)(5 * k)), edge = (Int)(7 * k), w = max(w1, w2) + 2 * pad + bar, h = h1 + h2 + 2 * edge;
	const Int wide = TheDisplay->getWidth(), top = (Int)(150 * k), low = (Int)(TheDisplay->getHeight() - (1080.0f - 726.0f) * k);
	// over the middle of the circle; when that is not in the picture, in the middle at the top
	ICoord2D p;
	p.x = wide / 2;
	p.y = top + h;
	Coord3D mid = next->at;
	mid.z = UARange_ground(mid.x, mid.y);
	ICoord2D s;
	if (TheTacticalView->worldToScreenTriReturn(&mid, &s) == View::WTS_INSIDE_FRUSTUM && s.y > top && s.y < low)
		p = s;
	const Int x = max((Int)(12 * k), min(wide - w - (Int)(12 * k), p.x - w / 2)), y = max(top, min(low - h, p.y - h));
	const Color red = GameMakeColor(224, 96, 78, 255), amber = GameMakeColor(242, 181, 58, 255), shade = GameMakeColor(0, 0, 0, 200);
	TheDisplay->drawFillRect(x, y, w, h, GameMakeColor(10, 14, 8, 224));
	TheDisplay->drawOpenRect(x, y, w, h, max(1.0f, k), GameMakeColor(86, 98, 74, 255));
	TheDisplay->drawFillRect(x, y, bar, h, next->side == mine ? amber : red);
	one->draw(x + bar + pad, y + edge, next->side == mine ? amber : GameMakeColor(255, 138, 116, 255), shade);
	two->draw(x + bar + pad, y + edge + h1, GameMakeColor(239, 236, 226, 255), shade);
}
