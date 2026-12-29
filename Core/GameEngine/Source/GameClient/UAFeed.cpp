// UA build: the list of events on the left of the screen: who took the money, what has fallen, weather, waves.
// Every line has a plate and a stripe in the colour of its kind. Important ones are larger, flash and stay longer.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventRTS.h"
#include "Common/AudioHandleSpecialValues.h"
#include "Common/GameAudio.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Color.h"
#include "GameClient/UALang.h"
#include "GameClient/Diplomacy.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UABoard.h"
#include "GameClient/UAChat.h"
#include "GameClient/UATablet.h"
#include "GameClient/UATabletFront.h"
#include "GameClient/UASummary.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAGuide.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAMoment.h"
#include "GameClient/UAMusic.h"
#include "GameLogic/UASandbox.h"
#include "GameLogic/UACoalition.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

namespace
{
	enum { LINES = 9 };
	const Real NORMAL_SECONDS = 9.0f, IMPORTANT_SECONDS = 15.0f, FADE_SECONDS = 1.2f, FLASH_SECONDS = 1.6f;

	struct Line
	{
		UnicodeString text;
		DisplayString *shown;
		GameFont *font;
		UnsignedInt frame;
		Color colour;
		UAFeedKind kind;
		Bool important;
	};
	Line s_lines[LINES] = {};		// 0 is the newest
	UAFeedKind s_nextKind = UAFEED_NOTE;
	Bool s_nextImportant = FALSE;
	// crates that one player takes one after another are one line
	const Player *s_moneyWho = nullptr;
	UnsignedInt s_moneySum = 0, s_moneyFrame = 0;
	UnicodeString s_moneyText;

	Bool starts( const char *s, const char *with ) { return strncmp(s, with, strlen(with)) == 0; }

	Color colourOf( UAFeedKind kind, Int alpha )
	{
		switch (kind)
		{
			case UAFEED_GOOD:	return GameMakeColor(118, 214, 104, alpha);
			case UAFEED_BAD:	return GameMakeColor(255, 104, 84, alpha);
			case UAFEED_MONEY:	return GameMakeColor(255, 200, 84, alpha);
			case UAFEED_SKY:	return GameMakeColor(128, 188, 244, alpha);
			default:			return GameMakeColor(214, 218, 200, alpha);
		}
	}

	void drop( Line& l )
	{
		if (l.shown)
			TheDisplayStringManager->freeDisplayString(l.shown);
		l.shown = nullptr;
		l.font = nullptr;
		l.text.clear();
	}

	/// good or bad news for the player at the screen, when it is good for that side (1 West, 2 East)
	UAFeedKind newsFor( Int goodSide )
	{
		const Int mine = ThePlayerList ? UAHud_side(ThePlayerList->getLocalPlayer()) : 0;
		return mine == 0 || goodSide == 0 ? UAFEED_NOTE : mine == goodSide ? UAFEED_GOOD : UAFEED_BAD;
	}

	Bool s_finale = FALSE;
	UnsignedInt s_finaleFrame = 0;
	UnsignedInt s_finaleSound = 0;
	Bool onOurMap() { return UAHud_on() && TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame(); }
}

/// colours of players can be dark (blue): lift them towards white until they can be read on the plate
Color UAFeed_readable( Color c, Real seen )
{
	UnsignedByte r, g, b, a;
	GameGetColorComponents(c, &r, &g, &b, &a);
	const Real bright = 0.30f * r + 0.59f * g + 0.11f * b;
	const Real lift = bright < 165.0f ? (165.0f - bright) / (255.0f - bright) : 0.0f;
	return GameMakeColor(r + (Int)((255 - r) * lift), g + (Int)((255 - g) * lift), b + (Int)((255 - b) * lift), (Int)(255 * seen));
}

void UAFeed_label( const AsciiString& label )
{
	const char *s = label.str();
	s_nextKind = UAFEED_NOTE;
	s_nextImportant = FALSE;
	if (starts(s, "RUBIZH:"))
	{
		s += 7;
		const Int n = (Int)strlen(s), side = n > 0 && s[n - 1] == 'W' ? 1 : n > 0 && s[n - 1] == 'E' ? 2 : 0;
		if (starts(s, "HQ"))
		{
			s_nextKind = newsFor(3 - side);
			s_nextImportant = TRUE;
		}
		else if (starts(s, "Super"))
		{
			s_nextKind = newsFor(side);
			s_nextImportant = TRUE;
		}
		else if (starts(s, "Radar") || starts(s, "Gun") || starts(s, "Shop"))		// a place was captured
			s_nextKind = newsFor(side);
		else if (starts(s, "Hold"))
			s_nextKind = newsFor(side);
		else if (starts(s, "Drop") || starts(s, "AfClear"))
		{
			s_nextKind = UAFEED_MONEY;
			s_nextImportant = TRUE;
		}
	}
	else if (starts(s, "GUI:NotEnough"))
		s_nextKind = UAFEED_BAD;
	else if (starts(s, "GUI:PlayerHasBeenDefeated"))
		s_nextImportant = TRUE;
}

void UAFeed_add( const UnicodeString& text, Color colour )
{
	const UAFeedKind kind = s_nextKind;
	const Bool important = s_nextImportant;
	s_nextKind = UAFEED_NOTE;
	s_nextImportant = FALSE;
	if (!TheGameLogic || text.isEmpty())
		return;
	// only the chat comes with a colour of its own: that of the player
	if (colour)
	{
		UAChat_line(text, colour);
		return;
	}
	// the same words again only start the time of the line anew
	const UnsignedInt now = TheGameLogic->getFrame();
	if (s_lines[0].shown && s_lines[0].text.compare(text) == 0 && now - s_lines[0].frame < 5 * LOGICFRAMES_PER_SECOND)
	{
		s_lines[0].frame = now;
		return;
	}
	drop(s_lines[LINES - 1]);
	for (Int i = LINES - 1; i > 0; --i)
		s_lines[i] = s_lines[i - 1];
	Line& l = s_lines[0];
	l.text = text;
	l.shown = TheDisplayStringManager->newDisplayString();
	l.font = nullptr;
	l.frame = now;
	l.colour = colour;
	l.kind = kind;
	l.important = important;
}

void UAFeed_say( UAFeedKind kind, Bool important, const UnicodeString& text )
{
	if (!onOurMap() || !TheInGameUI || UASandbox_on())
		return;
	s_nextKind = kind;
	s_nextImportant = important;
	TheInGameUI->messageNoFormat(text);
}

// The last word of the match on our map: the side that won, with its music. Nothing speaks or plays over it,
// and the game waits for its end before the score.
Bool UAFeed_finale( const AsciiString& speech )
{
	if (!onOurMap() || !starts(speech.str(), "UA_Rz_hqlost"))
		return FALSE;
	UAGuide_finale(speech.endsWithNoCase("e") ? 2 : 1);		// UA_Rz_hqlostw, UA_Rz_hqloste
	s_finale = TRUE;
	UAMoment_fall(speech.endsWithNoCase("e") ? 2 : 1);
	s_finaleFrame = TheGameLogic->getFrame();
	if (!UAMusic_finale(speech))
		TheAudio->removeAudioEvent(AHSV_StopTheMusicFade);
	return TRUE;
}

void UAFeed_finaleSound( UnsignedInt handle )
{
	s_finaleSound = handle;
}

Bool UAFeed_finaleSounds()
{
	return s_finale && TheAudio->isCurrentlyPlaying(s_finaleSound);
}

// 12 seconds from the announcement on: the words and the music last 11.2
Int UAFeed_finaleFramesLeft()
{
	return (Int)(s_finaleFrame + 12 * LOGICFRAMES_PER_SECOND) - (Int)TheGameLogic->getFrame();
}

Bool UAFeed_isFinale()
{
	return s_finale && onOurMap();
}

void UAFeed_voice( const char *speech )
{
	if (s_finale)
		return;
	if (!onOurMap() || !TheAudio || !ThePlayerList)
		return;
	// the prize that recharges a superweapon says "ready", and so does the weapon a moment later
	static AsciiString s_said;
	static UnsignedInt s_saidFrame = 0;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (s_said == speech && now >= s_saidFrame && now - s_saidFrame < 3 * LOGICFRAMES_PER_SECOND)
		return;
	s_said = speech;
	s_saidFrame = now;
	AudioEventRTS event((AsciiString(speech)));
	event.setPlayerIndex(ThePlayerList->getLocalPlayer()->getPlayerIndex());
	TheAudio->addAudioEvent(&event);
}

void UAFeed_crate( const Object *crate, const Player *who, UnsignedInt money )
{
	if (!onOurMap() || !crate || !who || !starts(crate->getTemplate()->getName().str(), "UA_"))
		return;
	UnicodeString name = UACoalition_name(who), t;
	if (name.isEmpty())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (money == 0)
	{
		t.format(UA_T(L"%ls: \u043f\u0440\u0438\u0437 \u0437 \u044f\u0449\u0438\u043a\u0430", L"%ls: prize from a crate"), name.str());
		UAFeed_say(UAFEED_MONEY, FALSE, t);
		return;
	}
	const Bool more = who == s_moneyWho && now - s_moneyFrame < 4 * LOGICFRAMES_PER_SECOND && s_lines[0].shown && s_lines[0].text.compare(s_moneyText) == 0;
	s_moneySum = more ? s_moneySum + money : money;
	s_moneyWho = who;
	s_moneyFrame = now;
	t.format(UA_T(L"%ls: +$%u \u0437 \u044f\u0449\u0438\u043a\u0430", L"%ls: +$%u from a crate"), name.str(), s_moneySum);
	s_moneyText = t;
	if (more)
	{
		s_lines[0].text = t;
		s_lines[0].font = nullptr;
		s_lines[0].frame = now;
	}
	else
		UAFeed_say(UAFEED_MONEY, FALSE, t);
}

void UAFeed_destroyed( const Object *victim )
{
	if (!victim || !onOurMap() || !TheTerrainLogic)
		return;
	const char *name = victim->getTemplate()->getName().str();
	if (!starts(name, "UA_Rubizh"))
		return;
	const WideChar *what = nullptr;
	if (strcmp(name, "UA_RubizhFort") == 0) what = UA_T(L"\u043e\u043a\u043e\u043f", L"a trench");
	else if (strcmp(name, "UA_RubizhPost") == 0) what = UA_T(L"\u043a\u0430\u0437\u0430\u0440\u043c\u0443", L"a barracks");
	else if (starts(name, "UA_RubizhGateFort")) what = UA_T(L"\u0431\u043b\u043e\u043a\u043f\u043e\u0441\u0442", L"a checkpoint");
	const Int side = what ? UAHud_sideOfObject(victim) : 0;
	if (side == 0)
		return;
	Region3D map;
	TheTerrainLogic->getExtent(&map);
	const Real place = (victim->getPosition()->y - map.lo.y) / max(1.0f, map.hi.y - map.lo.y);
	UnicodeString t;
	t.format(UA_T(L"%ls \u0432\u0442\u0440\u0430\u0442\u0438\u0432 %ls \u043d\u0430 %ls \u0434\u043e\u0440\u043e\u0437\u0456", L"%ls lost %ls on the %ls road"), side == 1 ? UA_T(L"\u0417\u0430\u0445\u0456\u0434", L"West") : UA_T(L"\u0421\u0445\u0456\u0434", L"East"), what,
		place > 0.6667f ? UA_T(L"\u0432\u0435\u0440\u0445\u043d\u0456\u0439", L"upper") : place < 0.3333f ? UA_T(L"\u043d\u0438\u0436\u043d\u0456\u0439", L"lower") : UA_T(L"\u0446\u0435\u043d\u0442\u0440\u0430\u043b\u044c\u043d\u0456\u0439", L"centre"));
	UAFeed_say(newsFor(3 - side), FALSE, t);		// the great ones are announced across the screen, so the line stays calm
}

void UAFeed_bought( const Player *who )
{
	if (!onOurMap() || !who || !ThePlayerList)
		return;
	Player *me = ThePlayerList->getLocalPlayer();
	UAGuide_bought(who);
	if (who == me || UAHud_side(me) == 0 || UAHud_side(who) != UAHud_side(me))
		return;
	UnicodeString t;
	t.format(UA_T(L"%ls \u0437\u0430\u043f\u0443\u0441\u0442\u0438\u0432 \u0434\u0440\u043e\u043d", L"%ls launched a drone"), UACoalition_name(who).str());
	UAFeed_say(UAFEED_NOTE, FALSE, t);
}

static Int s_top = 0x7fffffff;

Int UAFeed_top() { return s_top; }

void UAFeed_draw()
{
	s_top = 0x7fffffff;
	if (!TheGameLogic || !TheDisplay || UASandbox_on())
		return;
	UAChat_draw();
	UABoard_update();
	UATabletFront_update();
	UASummary_update();
	const Real k = UAHud_scale();
	if (min(UABoard_left(), UATablet_left()) < TheDisplay->getUILayoutOriginX() + (Int)(420 * k))		// that window lies over the lines
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Int left = TheDisplay->getUILayoutOriginX() + (Int)(8 * k), wide = (Int)(400 * k), pad = max(3, (Int)(6 * k)), gap = max(2, (Int)(3 * k));
	Int bottom = TheDisplay->getHeight() * 66 / 100;
	const Int top = TheDisplay->getHeight() * 22 / 100;
	for (Int i = 0; i < LINES; ++i)
	{
		Line& l = s_lines[i];
		if (!l.shown)
			continue;
		const Real age = now >= l.frame ? (Real)(now - l.frame) / LOGICFRAMES_PER_SECOND : 0.0f, stay = l.important ? IMPORTANT_SECONDS : NORMAL_SECONDS;
		if (age >= stay + FADE_SECONDS || now < l.frame)
		{
			drop(l);
			continue;
		}
		if (bottom <= top)
			continue;
		const Real seen = age > stay ? 1.0f - (age - stay) / FADE_SECONDS : 1.0f;
		const Int size = (Int)((l.important ? 16.5f : 14.0f) * 0.82f * k + 0.5f);
		GameFont *font = TheWindowManager->winFindFont(l.important ? "UAInterBold" : "UAInter", size < 8 ? 8 : size, FALSE);
		if (font != l.font)
		{
			l.font = font;
			l.shown->setFont(font);
			l.shown->setWordWrap(wide);
			l.shown->setText(l.text);
		}
		Int w = 0, h = 0;
		l.shown->getSize(&w, &h);
		const Int stripe = max(2, (Int)((l.important ? 5 : 3) * k)), y = bottom - h - 2 * (pad * 2 / 3), x = left + stripe + pad, right = x + w + pad * 2;
		// an important line lights up when it comes
		const Real flash = l.important && age < FLASH_SECONDS ? (1.0f - age / FLASH_SECONDS) * (0.55f + 0.45f * cosf(age * 14.0f)) : 0.0f;
		TheDisplay->drawFillRect(left, y, right - left, bottom - y, GameMakeColor(10, 13, 8, (Int)((l.important ? 176 : 118) * seen)));
		if (l.important)
		{
			UnsignedByte r, g, b, a;
			GameGetColorComponents(colourOf(l.kind, 255), &r, &g, &b, &a);
			TheDisplay->drawFillRect(left, y, right - left, bottom - y, GameMakeColor(r, g, b, (Int)((26 + 150 * flash) * seen)));
		}
		TheDisplay->drawFillRect(left, y, stripe, bottom - y, colourOf(l.kind, (Int)(255 * seen)));
		Color c = l.colour ? l.colour : l.important || l.kind != UAFEED_NOTE ? colourOf(l.kind, 255) : GameMakeColor(236, 238, 228, 255);
		if (l.important && l.kind == UAFEED_NOTE)
			c = GameMakeColor(255, 255, 255, 255);
		l.shown->draw(x, y + pad * 2 / 3, UAFeed_readable(c, seen), GameMakeColor(0, 0, 0, (Int)(220 * seen)));
		s_top = y;
		bottom = y - gap;
	}
}

void UAFeed_reset()
{
	s_finale = FALSE;
	for (Line& l : s_lines)
		drop(l);
	UAChat_reset();
	s_moneyWho = nullptr;
	s_moneySum = 0;
	s_nextKind = UAFEED_NOTE;
	s_nextImportant = FALSE;
}
