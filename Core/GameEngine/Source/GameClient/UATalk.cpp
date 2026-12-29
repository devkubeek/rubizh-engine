// UA build: talking to the friends of a match while a key is held, see UATalk.h. This half belongs to the thread of the game.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GameAudio.h"
#include "Common/GameEngine.h"
#include "Common/OptionPreferences.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Keyboard.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAHudLayout.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UASettings.h"
#include "GameClient/UATalk.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameLogic/UATakeover.h"
#include "GameNetwork/UARelay.h"
#include "GameNetwork/UAReturn.h"

UATalkDriver *TheUATalkDriver = nullptr;

static_assert((Int)UATalkDriver::SPEAKERS >= (Int)MAX_SLOTS, "a voice for every slot");

namespace
{
	enum { LONGEST = 90000 };		// ms; a key held longer lies under a book

	Bool s_on = TRUE;
	Int s_volume = 80;
	AsciiString s_microphone;												///< UTF-8 hexadecimal, see uaPack; empty = that of the system
	std::vector<UnicodeString> s_names;

	Bool s_muted[MAX_SLOTS] = {};
	Bool s_hold = FALSE, s_page = FALSE, s_pageHold = FALSE;
	Int s_heldKey = KEY_NONE;
	UnsignedInt s_holdSince = 0;
	Int s_pageVolume = 0, s_pageMicrophone = 0;
	Real s_duck = 1.0f;
	enum { STAYS = 2500, LATE = 700, OFF_PAUSE = 20000, BARS = 9 };	// ms: a reason stays after the key; the driver may find it so late; "off" not at every press
	enum { OFF = 100 };															///< beside UATalkDriver::Trouble: the player switched the voice off
	Int s_pretend = -1;															///< self-test: this trouble instead of the true one
	Int s_reason = 0;																///< why the own microphone is crossed out, 0 = it works
	UnsignedInt s_reasonSince = 0, s_released = 0, s_offSaid = 0;
	Real s_bars[BARS] = {};													///< the last moments of the own voice, the newest is the last
	UnsignedInt s_barsMoved = 0;
	DisplayString *s_text[MAX_SLOTS + 1] = {};
	Real s_shown[MAX_SLOTS + 1] = {};								///< 0..1, how much of a plate is there; the last is the trouble line

	/// Options.ini holds plain letters only, a microphone may be called anything
	AsciiString uaPack( const UnicodeString& t )
	{
		AsciiString all, one;
		for (const WideChar *p = t.str(); p && *p; ++p)
		{
			one.format("%04x", (UnsignedInt)*p & 0xFFFF);
			all.concat(one);
		}
		return all;
	}

	/// a human friend in this slot, still in the match
	Bool isFriend( Int slot )
	{
		if (!TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() || (!TheNetwork && (!UAReturn_live() || UAReturn_isAlone())) || !TheGameInfo || !ThePlayerList || slot < 0 || slot >= MAX_SLOTS)
			return FALSE;
		const Int own = TheGameInfo->getLocalSlotNum();
		const GameSlot *seat = TheGameInfo->getConstSlot(slot);
		if (own < 0 || slot == own || !seat || !seat->isHuman())
			return FALSE;
		const Player *he = ThePlayerList->getPlayerFromSlotIndex(slot), *me = ThePlayerList->getPlayerFromSlotIndex(own);
		if (!he || !me || he->isPlayerObserver() || me->isPlayerObserver())
			return FALSE;
		// who has come back is no member of the network any more, but he hears and speaks (UAReturn.h)
		if (UATakeover_leads(he) || (TheNetwork && !TheNetwork->isPlayerConnected(slot) && !UATakeover_hosted(he)))
			return FALSE;
		const Int side = UAHud_side(me);
		if (side != 0)
			return UAHud_side(he) == side;
		return me->getDefaultTeam() && he->getRelationship(me->getDefaultTeam()) == ALLIES;
	}

	Bool typing()
	{
		GameWindow *focus = TheWindowManager ? TheWindowManager->winGetFocus() : nullptr;
		return focus && BitIsSet(focus->winGetStyle(), GWS_ENTRY_FIELD);
	}

	UnicodeString nameAt( Int place ) { return place > 0 && place < (Int)s_names.size() ? s_names[place] : UnicodeString::TheEmptyString; }

	/// the saved name as the system knows it
	UnicodeString chosen()
	{
		UnicodeString t;
		if (s_microphone.getLength() % 4 != 0)
			return t;
		for (Int i = 0; i + 4 <= s_microphone.getLength(); i += 4)
		{
			UnsignedInt c = 0;
			if (sscanf(s_microphone.str() + i, "%4x", &c) != 1 || c == 0)
				return UnicodeString::TheEmptyString;
			t.concat((WideChar)c);
		}
		return t;
	}

	void push()
	{
		if (!TheUATalkDriver)
			return;
		UATalkDriver::Plan p;
		p.page = s_page;
		if (s_on)
			for (Int i = 0; i < MAX_SLOTS; ++i)
				if (isFriend(i))
				{
					p.friends[i] = UAReturn_address(i) ? UAReturn_address(i) : TheGameInfo->getConstSlot(i)->getIP();
					p.muted[i] = s_muted[i];
					p.match = TRUE;
				}
		if (p.match)
			p.localIP = UAReturn_live() ? UARelay_virtualIP() : TheGameInfo->getLocalIP();
		p.hold = s_page ? s_pageHold : s_hold && p.match;
		p.volume = UASettings_masterGain() / UA_FULL_VOLUME * (s_page ? s_pageVolume : s_volume) / 100.0f;
		const UnicodeString name = s_page ? nameAt(s_pageMicrophone) : chosen();
		p.microphone = name.str();
		TheUATalkDriver->plan(p);
	}

	Color faded( Color c, Real part )
	{
		UnsignedByte r, g, b, a;
		GameGetColorComponents(c, &r, &g, &b, &a);
		return GameMakeColor(r, g, b, (Int)(a * part));
	}

	DisplayString *text( Int slot, const UnicodeString& t, Real size )
	{
		if (!s_text[slot])
			s_text[slot] = TheDisplayStringManager->newDisplayString();
		GameFont *font = TheFontLibrary->getFont(AsciiString("UAInterBold"), max(8, (Int)(size * 0.75f * UAHud_scale() + 0.5f)), FALSE);
		if (font && s_text[slot]->getFont() != font)
			s_text[slot]->setFont(font);
		if (s_text[slot]->getText().compare(t) != 0)
			s_text[slot]->setText(t);
		return s_text[slot];
	}

	Int troubleNow()
	{
		if (s_pretend >= 0 && UASelfTest_on())
			return s_pretend;
		return TheUATalkDriver ? TheUATalkDriver->trouble() : UATalkDriver::NO_MICROPHONE;
	}

	/// for the plate in a match, the page of the settings has room for a whole sentence
	const WideChar *reasonWord( Int reason )
	{
		switch (reason)
		{
			case OFF: return UA_T(L"\u0413\u043e\u043b\u043e\u0441 \u0432\u0438\u043c\u043a\u043d\u0435\u043d\u043e \u0432 \u043d\u0430\u043b\u0430\u0448\u0442\u0443\u0432\u0430\u043d\u043d\u044f\u0445", L"Voice is off in the settings");
			case UATalkDriver::NO_MICROPHONE: return UA_T(L"\u041d\u0435\u043c\u0430\u0454 \u043c\u0456\u043a\u0440\u043e\u0444\u043e\u043d\u0430", L"No microphone");
			case UATalkDriver::REFUSED: return UA_T(L"\u041d\u0435\u043c\u0430\u0454 \u0434\u043e\u0437\u0432\u043e\u043b\u0443 \u0441\u0438\u0441\u0442\u0435\u043c\u0438", L"No permission from the system");
			case UATalkDriver::ASKS: return UA_T(L"\u0414\u043e\u0437\u0432\u043e\u043b\u044c\u0442\u0435 \u043c\u0456\u043a\u0440\u043e\u0444\u043e\u043d \u0443 \u0441\u0438\u0441\u0442\u0435\u043c\u0456", L"Allow the microphone in the system");
		case UATalkDriver::OLD_APP: return UA_T(L"\u041f\u043e\u0442\u0440\u0456\u0431\u0435\u043d \u043d\u043e\u0432\u0438\u0439 \u0456\u043d\u0441\u0442\u0430\u043b\u044f\u0442\u043e\u0440 RUBIZH", L"Needs the new RUBIZH installer");
			default: return UA_T(L"\u041c\u0456\u043a\u0440\u043e\u0444\u043e\u043d \u043c\u043e\u0432\u0447\u0438\u0442\u044c", L"The microphone is silent");
		}
	}

	/// a small microphone, (x, y) is its middle; crossed out over a line of the ground
	void microphone( Int x, Int y, Real size, Color c, Bool crossed = FALSE, Color ground = 0 )
	{
		const Real k = size / 24.0f, wide = max(1.5f, 2.2f * k);
		auto line = [&]( Real x0, Real y0, Real x1, Real y1, Real wide, Color c )
		{
			TheDisplay->drawLine(x + (Int)floorf((x0 - 12.0f) * k + 0.5f), y + (Int)floorf((y0 - 12.0f) * k + 0.5f), x + (Int)floorf((x1 - 12.0f) * k + 0.5f), y + (Int)floorf((y1 - 12.0f) * k + 0.5f), wide, c);
		};
		TheDisplay->drawFillRect(x - (Int)(3.5f * k), y - (Int)(9.0f * k), max(3, (Int)(7.0f * k)), (Int)(12.0f * k), c);
		line(5, 11, 5, 14, wide, c);
		line(5, 14, 8, 18, wide, c);
		line(8, 18, 16, 18, wide, c);
		line(16, 18, 19, 14, wide, c);
		line(19, 14, 19, 11, wide, c);
		line(12, 18, 12, 22, wide, c);
		if (crossed)
		{
			line(3, 1, 23, 21, wide * 1.3f, ground);		// a gap on the upper side only, so that the microphone stays one
			line(2, 2, 22, 22, wide * 1.1f, c);
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool UATalk_canHear( Int slot ) { return s_on && TheUATalkDriver && isFriend(slot); }

Bool UATalk_takesPart()
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
		if (UATalk_canHear(i))
			return TRUE;
	return FALSE;
}

Bool UATalk_speaks( Int slot )
{
	if (!TheUATalkDriver || !TheGameInfo || slot < 0 || slot >= MAX_SLOTS)
		return FALSE;
	return slot == TheGameInfo->getLocalSlotNum() ? s_hold : TheUATalkDriver->speaks(slot) && UATalk_canHear(slot);
}

Bool UATalk_isMuted( Int slot ) { return slot >= 0 && slot < MAX_SLOTS && s_muted[slot]; }

void UATalk_mute( Int slot, Bool on )
{
	if (slot >= 0 && slot < MAX_SLOTS)
		s_muted[slot] = on;
}

//-------------------------------------------------------------------------------------------------
void UATalk_update()
{
	const Bool here = UATalk_takesPart();
	if (!TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
		for (Bool& m : s_muted)
			m = FALSE;
	// the release of a key gets lost with the window
	if (s_hold && (!here || (TheGameEngine && !TheGameEngine->isActive() && !UASelfTest_on()) || timeGetTime() - s_holdSince > LONGEST))
		s_hold = FALSE;
	push();

	Bool heard = FALSE;
	for (Int i = 0; here && i < MAX_SLOTS && !heard; ++i)
		heard = !s_muted[i] && TheUATalkDriver->speaks(i);
	const Bool page = s_page && UATalk_pageState(nullptr) != UATALKTEST_IDLE;
	// an open microphone should not hear the battle, and a friend should not have to shout over it
	const Real wanted = s_hold || page ? 0.4f : heard ? 0.6f : 1.0f;
	const UnsignedInt now = timeGetTime();
	if (s_hold || (s_released != 0 && now - s_released < LATE))
	{
		const Int trouble = troubleNow();
		if (trouble != UATalkDriver::FINE)
		{
			s_reason = trouble;
			s_reasonSince = now;
		}
		else if (s_hold)
			s_reason = 0;
	}
	if (now - s_barsMoved >= 50)
	{
		s_barsMoved = now;
		memmove(s_bars, s_bars + 1, sizeof(s_bars) - sizeof(s_bars[0]));
		s_bars[BARS - 1] = s_hold && TheUATalkDriver ? TheUATalkDriver->level() : 0.0f;
	}
	const Real was = s_duck;
	s_duck += clamp(-0.08f, wanted - s_duck, 0.03f);
	if (s_duck != was && TheAudio)
		TheAudio->applyMasterGain();
}

Real UATalk_duck() { return s_duck; }

Bool UATalk_key( UnsignedByte key, UnsignedByte state )
{
	if (!BitIsSet(state, KEY_STATE_DOWN))
	{
		if (s_heldKey == KEY_NONE || key != s_heldKey)
			return FALSE;
		s_heldKey = KEY_NONE;
		s_hold = FALSE;
		s_released = timeGetTime();
		return TRUE;
	}
	if (s_heldKey != KEY_NONE && key == s_heldKey)		// the repeats of a held key do not always say what they are
		return TRUE;
	if (key == KEY_NONE || key != UASettings_actionKey(UAACTION_TALK) || BitIsSet(state, KEY_STATE_CONTROL) || BitIsSet(state, KEY_STATE_ALT) || typing())
		return FALSE;
	if (!UATalk_takesPart())
	{
		// switched off: say so, but the key belongs to the buttons again and may be pressed all the time
		const UnsignedInt now = timeGetTime();
		if (!s_on && (s_offSaid == 0 || now - s_offSaid > OFF_PAUSE))
			for (Int i = 0; i < MAX_SLOTS; ++i)
				if (isFriend(i))
				{
					s_reason = OFF;
					s_reasonSince = s_offSaid = now;
					break;
				}
		return FALSE;
	}
	s_heldKey = key;
	s_hold = TRUE;
	s_reason = 0;
	s_holdSince = timeGetTime();
	return TRUE;
}

Bool UATalk_ownsLetter( char letter )
{
	return (letter == 'g' || letter == 'G') && UASettings_actionKey(UAACTION_TALK) == KEY_G && UATalk_takesPart();
}

//-------------------------------------------------------------------------------------------------
/// above the minimap, one below the other: who speaks. The own plate says that the microphone is open
void UATalk_draw()
{
	if (!TheDisplay || !TheGameInfo || !TheDisplayStringManager)
		return;
	const Int own = TheGameInfo->getLocalSlotNum();
	const Real k = UAHud_scale();
	IRegion2D map;
	if (!UAHud_place(UAR_ArtLeft, &map))
		return;
	const Int high = (Int)(34 * k), left = map.lo.x + (Int)(14 * k);
	Int y = map.lo.y - (Int)(8 * k);
	const Bool wrongNow = s_reason != 0 && timeGetTime() - s_reasonSince < STAYS;
	for (Int n = -1; n < MAX_SLOTS; ++n)
	{
		const Int slot = n < 0 ? own : n;			// the own plate is the lowest
		if (slot < 0 || (n >= 0 && slot == own))
			continue;
		const Bool on = (UATalk_speaks(slot) && !s_muted[slot]) || (slot == own && wrongNow);
		Real& part = s_shown[slot];
		part = clamp(0.0f, part + (on ? 0.25f : -0.12f), 1.0f);
		const GameSlot *seat = TheGameInfo->getConstSlot(slot);
		if (part <= 0.0f || !seat)
			continue;
		const Player *player = ThePlayerList->getPlayerFromSlotIndex(slot);
		const Bool wrong = slot == own && s_reason != 0;
		UnicodeString words = seat->getName();
		if (slot == own)
			words = wrong ? UnicodeString(reasonWord(s_reason)) : UnicodeString(UA_T(L"\u041c\u0456\u043a\u0440\u043e\u0444\u043e\u043d \u0443\u0432\u0456\u043c\u043a\u043d\u0435\u043d\u043e", L"Microphone on"));
		DisplayString *d = text(slot, words, 20.0f);
		Int w = 0, h = 0;
		d->getSize(&w, &h);
		const Int wide = high + (Int)(8 * k) + w + (Int)(14 * k) + (slot == own && !wrong ? (Int)(BARS * 7 * k) + (Int)(6 * k) : 0);
		y -= high;
		const Color paint = wrong ? (s_reason == OFF ? GameMakeColor(104, 110, 98, 255) : GameMakeColor(196, 62, 48, 255)) : slot == own ? GameMakeColor(242, 181, 58, 255) : GameMakeColor(78, 138, 240, 255);
		TheDisplay->drawFillRect(left, y, wide, high, faded(GameMakeColor(10, 14, 8, 224), part));
		TheDisplay->drawFillRect(left, y, high, high, faded(paint, part));
		TheDisplay->drawOpenRect(left, y, wide, high, max(1.0f, k), faded(paint, part));
		if (player)
			TheDisplay->drawFillRect(left + high, y + high - max(2, (Int)(3 * k)), wide - high, max(2, (Int)(3 * k)), faded(player->getPlayerColor(), part));
		microphone(left + high / 2, y + high / 2, 24.0f * k, faded(slot == own && !wrong ? GameMakeColor(23, 20, 10, 255) : GameMakeColor(239, 236, 226, 255), part), wrong, faded(paint, part));
		d->draw(left + high + (Int)(8 * k), y + (high - h) / 2, faded(GameMakeColor(239, 236, 226, 255), part), GameMakeColor(0, 0, 0, (Int)(200 * part)));
		if (slot == own && !wrong)				// the own voice moves: the player sees that he is heard
			for (Int i = 0; i < BARS; ++i)
			{
				const Int tall = max(max(2, (Int)(3 * k)), (Int)((high - 12 * k) * s_bars[i]));
				TheDisplay->drawFillRect(left + wide - (Int)((BARS - i) * 7 * k) - (Int)(6 * k), y + (high - tall) / 2, max(2, (Int)(4 * k)), tall, faded(paint, part));
			}
		y -= (Int)(5 * k);
	}
}

//-------------------------------------------------------------------------------------------------
void UATalk_load( const OptionPreferences& pref )
{
	OptionPreferences::const_iterator it = pref.find("UATalk");
	s_on = it == pref.end() || it->second.compareNoCase("no") != 0;
	it = pref.find("UATalkVolume");
	s_volume = it == pref.end() ? 80 : clamp<Int>(0, atoi(it->second.str()), 100);
	it = pref.find("UATalkMic");
	s_microphone = it == pref.end() ? AsciiString::TheEmptyString : it->second;
}

Bool UATalk_on() { return s_on; }
Int UATalk_volume() { return s_volume; }

const std::vector<UnicodeString>& UATalk_microphones( Bool look )
{
	if (look || s_names.empty())
	{
		s_names.assign(1, UnicodeString(UA_T(L"\u042f\u043a \u0443 \u0441\u0438\u0441\u0442\u0435\u043c\u0456", L"That of the system")));
		if (TheUATalkDriver)
			TheUATalkDriver->microphones(s_names);
	}
	return s_names;
}

Int UATalk_microphone()
{
	for (Int i = 1; i < (Int)s_names.size(); ++i)
		if (!s_microphone.isEmpty() && uaPack(s_names[i]).compare(s_microphone) == 0)
			return i;
	return 0;
}

void UATalk_set( OptionPreferences& pref, Bool on, Int volume, Int microphone )
{
	s_on = on;
	pref["UATalk"] = on ? "yes" : "no";
	s_volume = clamp<Int>(0, volume, 100);
	AsciiString t;
	t.format("%d", s_volume);
	pref["UATalkVolume"] = t;
	if (microphone != UATalk_microphone())		// one that is unplugged today stays chosen
	{
		s_microphone = uaPack(nameAt(microphone));
		pref["UATalkMic"] = s_microphone;
	}
}

//-------------------------------------------------------------------------------------------------
void UATalk_page( Bool open, Int volume, Int microphone )
{
	if (!open && !s_page)
		return;
	s_page = open;
	s_pageVolume = volume;
	s_pageMicrophone = microphone;
	if (!open)
		s_pageHold = FALSE;
	push();
}

void UATalk_pageHold( Bool on ) { s_pageHold = on && s_page; }

UATalkTest UATalk_pageState( Real *level )
{
	if (level)
		*level = TheUATalkDriver ? TheUATalkDriver->level() : 0.0f;
	return TheUATalkDriver ? TheUATalkDriver->test() : UATALKTEST_IDLE;
}

const WideChar *UATalk_trouble()
{
	switch (troubleNow())
	{
		case UATalkDriver::NO_MICROPHONE: return UA_T(L"\u041c\u0456\u043a\u0440\u043e\u0444\u043e\u043d \u043d\u0435 \u0437\u043d\u0430\u0439\u0434\u0435\u043d\u043e", L"No microphone found");
		case UATalkDriver::SILENT_MICROPHONE: return UA_T(L"\u041c\u0456\u043a\u0440\u043e\u0444\u043e\u043d \u043c\u043e\u0432\u0447\u0438\u0442\u044c: \u043f\u0435\u0440\u0435\u0432\u0456\u0440\u0442\u0435 \u0434\u043e\u0437\u0432\u0456\u043b \u0443 \u0441\u0438\u0441\u0442\u0435\u043c\u0456", L"The microphone is silent: check its permission in the system");
		case UATalkDriver::REFUSED: return UA_T(L"\u0421\u0438\u0441\u0442\u0435\u043c\u0430 \u043d\u0435 \u0434\u043e\u0437\u0432\u043e\u043b\u044f\u0454 \u043c\u0456\u043a\u0440\u043e\u0444\u043e\u043d \u0434\u043b\u044f RUBIZH", L"The system does not allow the microphone for RUBIZH");
		case UATalkDriver::ASKS: return UA_T(L"\u0414\u043e\u0437\u0432\u043e\u043b\u044c\u0442\u0435 \u043c\u0456\u043a\u0440\u043e\u0444\u043e\u043d \u0443 \u0432\u0456\u043a\u043d\u0456 \u0441\u0438\u0441\u0442\u0435\u043c\u0438", L"Allow the microphone in the window of the system");
		case UATalkDriver::OLD_APP: return UA_T(L"\u0414\u043b\u044f \u0433\u043e\u043b\u043e\u0441\u0443 \u0432\u0441\u0442\u0430\u043d\u043e\u0432\u0456\u0442\u044c \u043d\u043e\u0432\u0438\u0439 RUBIZH \u0437 \u0444\u0430\u0439\u043b\u0443", L"Install the new RUBIZH from its file to speak");
		default: return nullptr;
	}
}

void UATalk_pretend( Int trouble, Bool on )
{
	s_pretend = trouble;
	s_on = on;
	s_offSaid = 0;
}
