// UA build: the bar of a replay, see UAReplayBar.h. Pictures: tools/front/replay.py. Places are in units of the match bar
// (UAHud_barScale), measured from the upper left corner of the plate, which stands on the lower edge of the screen.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/UAMoney.h"
#include "GameClient/UAReplayBar.h"
#include "GameNetwork/UAReturn.h"

#include "Common/FramePacer.h"
#include "Common/GameUtility.h"
#include "Common/GlobalData.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Recorder.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/GameWindow.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Mouse.h"
#include "GameClient/Shell.h"
#include "GameClient/UAGuide.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAHudLayout.h"
#include "GameClient/UALang.h"
#include "GameClient/UAScenes.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"

#include <algorithm>
#include <vector>

namespace
{
	const Real SPEEDS[] = { 0.5f, 1.0f, 2.0f, 4.0f, 8.0f, 16.0f };
	enum { SPEED_COUNT = ARRAY_SIZE(SPEEDS), SPEED_NORMAL = 1 };
	enum { STEP_SECONDS = 15, BEFORE_MARK = 5 };			// a jump by a key; how much earlier than a mark one lands
	enum { JUMP_MS = 150, PLAY_MS = 40 };					// longest work between two pictures: in a jump, at a high speed
	enum { EYE_ALL = -1, EYE_WEST = -2, EYE_EAST = -3 };	// or the index of a player

	struct Mark { UnsignedInt frame; Int kind, side, road; };
	std::vector<Mark> s_marks;
	Bool s_marksKnown = FALSE;								///< read from the file beside the replay

	Int s_speed = SPEED_NORMAL, s_eye = EYE_ALL;
	Bool s_paused = FALSE, s_endSeen = FALSE;
	Bool s_running = FALSE;									///< a replay is there, also while it starts anew
	Bool s_keepSight = FALSE, s_sightBefore = FALSE;
	UnsignedInt s_target = 0;								///< the frame a jump goes to, 0 = none
	UnsignedInt s_jumpFrom = 0;
	Bool s_again = FALSE;									///< the jump goes back: start the battle anew first
	Bool s_restarting = FALSE;
	Bool s_viewKept = FALSE;
	ViewLocation s_view;
	double s_owed = 0.0;									///< parts of steps that the last pictures left
	Real s_stepMs = 5.0f;									///< what a step costs here, a running average
	UnsignedInt s_workSince = 0, s_workFrame = 0;
	UnsignedInt s_jumpMs = 0, s_gameMs = 0;				///< when the jump began; how much of it was the game itself, the rest are pictures

	UnsignedInt frameNow() { return TheGameLogic ? TheGameLogic->getFrame() : 0; }
	/// length of the battle; a replay that was never closed (the game broke down) does not know it, then the line ends at the present moment
	UnsignedInt known() { return TheRecorder ? TheRecorder->getPlaybackFrameCount() : 0; }
	UnsignedInt total() { return max(1u, known() ? known() : frameNow()); }
	/// a little before the last order, which ends the battle and shows the score
	UnsignedInt lastFrame()
	{
		const UnsignedInt less = LOGICFRAMES_PER_SECOND;
		return !known() ? 0x7fffffffu : known() > 2 * less ? known() - less : known();
	}

	AsciiString marksFile( const AsciiString& replay )
	{
		AsciiString name = replay;
		name.concat(".marks");
		return name;
	}

	void readMarks()
	{
		s_marks.clear();
		s_marksKnown = FALSE;
		AsciiString path = RecorderClass::getReplayDir();
		path.concat(TheRecorder->getCurrentReplayFilename());
		FILE *file = fopen(marksFile(path).str(), "rb");
		if (!file)
			return;
		Mark m;
		while (s_marks.size() < 200 && fscanf(file, "%u %d %d %d", &m.frame, &m.kind, &m.side, &m.road) == 4)
			if (m.kind >= 0 && m.kind < UAMARK_KINDS && m.side >= 0 && m.side <= 2 && m.road >= -1 && m.road <= 2)
				s_marks.push_back(m);
		fclose(file);
		s_marksKnown = TRUE;
	}

	/// straight out; GameLogic::quit() would open the menu of the pause first
	void leave()
	{
		s_paused = s_again = FALSE;
		s_target = 0;
		TheGameLogic->exitGame();
	}

	void setPause( Bool on )
	{
		s_paused = on;
		if (TheGameLogic->isGamePaused() != on)
			TheGameLogic->setGamePaused(on, FALSE, FALSE);
	}

	void setSpeed( Int n )
	{
		s_speed = clamp<Int>(0, n, SPEED_COUNT - 1);
		s_owed = 0.0;
	}

	void jumpTo( Int frame )
	{
		const UnsignedInt to = (UnsignedInt)clamp<Int>(1, frame, (Int)lastFrame());
		const UnsignedInt now = s_again || s_restarting ? 0 : frameNow();
		if (to == now)
			return;
		if (!s_target && !s_again)
		{
			s_jumpMs = timeGetTime();
			s_gameMs = 0;
		}
		s_target = to;
		s_jumpFrom = now;
		s_workSince = 0;
		if (to < now)
		{
			s_again = TRUE;
			s_jumpFrom = 0;
		}
		s_endSeen = FALSE;
		if (TheGameLogic->isGamePaused())
			TheGameLogic->setGamePaused(FALSE, FALSE, FALSE);		// s_paused stays: the picture stands still again at the end
	}

	void jumpEnds()
	{
		if (s_target && UASelfTest_on())
			fprintf(stderr, "[SELFTEST] [REPLAY] jump to %u done at %u in %.1f s, the game itself %.1f s, %.2f ms a step\n", s_target, frameNow(), (timeGetTime() - s_jumpMs) * 0.001f, s_gameMs * 0.001f, s_stepMs);
		s_target = 0;
		s_owed = 0.0;
		setPause(s_paused);
	}

	/// where a jump by the keys begins: several presses in a row add up
	Int jumpBase() { return s_target ? (Int)s_target : (Int)frameNow(); }
	void jumpBy( Int seconds ) { jumpTo(max(1, jumpBase() + seconds * LOGICFRAMES_PER_SECOND)); }

	Int beforeMark( const Mark& m ) { return max(1, (Int)m.frame - BEFORE_MARK * LOGICFRAMES_PER_SECOND); }

	const Mark *nextMark()
	{
		for (const Mark& m : s_marks)
			if (beforeMark(m) > jumpBase() + LOGICFRAMES_PER_SECOND)
				return &m;
		return nullptr;
	}

	/// how long a jump will take, in seconds
	Real cost( UnsignedInt to )
	{
		const UnsignedInt now = frameNow();
		return (to >= now ? to - now : to) * s_stepMs * 0.001f;
	}

	// ---- players ------------------------------------------------------------------------------------------------------------

	Int players( Player *out[], Int most )
	{
		Int n = 0;
		for (Int side = 0; side <= 2; ++side)
			for (Int i = 0; i < MAX_SLOTS && n < most; ++i)
			{
				AsciiString name;
				name.format("player%d", i);
				Player *p = ThePlayerList->findPlayerWithNameKey(NAMEKEY(name));
				// West first, then East, those without a side at the end
				if (p && p->getPlayerTemplate() && !p->isPlayerObserver() && UAHud_side(p) == (side == 2 ? 0 : side + 1))
					out[n++] = p;
			}
		return n;
	}

	Player *eyePlayer()
	{
		if (s_eye >= 0)
			return s_eye < ThePlayerList->getPlayerCount() ? ThePlayerList->getNthPlayer(s_eye) : nullptr;
		if (s_eye == EYE_ALL)
			return nullptr;
		// friends share their sight, so one of them who still plays is enough
		Player *all[MAX_SLOTS], *fallen = nullptr;
		const Int n = players(all, MAX_SLOTS), side = s_eye == EYE_WEST ? 1 : 2;
		for (Int i = 0; i < n; ++i)
			if (UAHud_side(all[i]) == side)
			{
				if (all[i]->isPlayerActive())
					return all[i];
				fallen = all[i];
			}
		return fallen;
	}

	// ---- places -------------------------------------------------------------------------------------------------------------

	const Real WIDE = 1440.0f, HIGH = 164.0f;				// tools/front/replay.py cuts the metal by these
	const Real LINE_X0 = 113.0f, LINE_X1 = WIDE - 113.0f, LINE_Y = 43.0f, LINE_H = 16.0f, KEYS_Y = 82.0f, KEYS_H = 58.0f;

	enum Kind { K_NONE, K_PAUSE, K_BACK, K_AHEAD, K_NEXT, K_SPEED, K_EYE, K_LEAVE, K_LINE, K_STOP };
	struct Key { Kind kind; Int value; Real x, y, w, h; };

	Real unit() { return UAHud_barScale(); }
	Real plateLeft()
	{
		const Real k = unit(), radar = 318.0f * k, middle = (TheDisplay->getWidth() - WIDE * k) * 0.5f;
		return min(max(middle, radar + 8.0f * k), TheDisplay->getWidth() - WIDE * k);
	}
	Real plateTop() { return TheDisplay->getHeight() - HIGH * unit(); }

	IRegion2D area( Real x, Real y, Real w, Real h )
	{
		const Real k = unit(), left = plateLeft(), top = plateTop();
		IRegion2D r;
		r.lo.x = (Int)floorf(left + x * k + 0.5f); r.hi.x = (Int)floorf(left + (x + w) * k + 0.5f);
		r.lo.y = (Int)floorf(top + y * k + 0.5f); r.hi.y = (Int)floorf(top + (y + h) * k + 0.5f);
		return r;
	}

	Bool inside( const IRegion2D& r, const ICoord2D& p ) { return p.x >= r.lo.x && p.x < r.hi.x && p.y >= r.lo.y && p.y < r.hi.y; }

	const Real ASK_W = 460.0f, ASK_H = 172.0f, ASK_Y = -300.0f;		// the plate of a jump

	void layout( std::vector<Key>& keys )
	{
		keys.clear();
		if (UAReplay_jumping())
			keys.push_back({ K_STOP, 0, WIDE * 0.5f - 110.0f, ASK_Y + 108.0f, 220.0f, 46.0f });
		keys.push_back({ K_LINE, 0, LINE_X0 - 6.0f, 8.0f, LINE_X1 - LINE_X0 + 12.0f, 58.0f });
		Real x = 24.0f;
		auto put = [&]( Kind kind, Int value, Real w, Real gap ) { keys.push_back({ kind, value, x, KEYS_Y, w, KEYS_H }); x += w + gap; };
		put(K_PAUSE, 0, 74.0f, 6.0f);
		put(K_BACK, 0, 58.0f, 6.0f);
		put(K_AHEAD, 0, 58.0f, 6.0f);
		put(K_NEXT, 0, 58.0f, 22.0f);
		for (Int i = 0; i < SPEED_COUNT; ++i)
			put(K_SPEED, i, 56.0f, 4.0f);
		x += 14.0f;
		put(K_EYE, EYE_ALL, 70.0f, 4.0f);
		Player *all[6];
		const Int n = players(all, 6);
		Bool sides = FALSE;
		for (Int i = 0; i < n; ++i)
			sides = sides || UAHud_side(all[i]) != 0;
		if (sides)
		{
			put(K_EYE, EYE_WEST, 84.0f, 4.0f);
			put(K_EYE, EYE_EAST, 76.0f, 4.0f);
		}
		x += 6.0f;
		for (Int i = 0; i < n; ++i)
			put(K_EYE, all[i]->getPlayerIndex(), 54.0f, 4.0f);
		keys.push_back({ K_LEAVE, 0, WIDE - 24.0f - 58.0f, KEYS_Y, 58.0f, KEYS_H });
	}

	Int frameAt( Int x )
	{
		const IRegion2D r = area(LINE_X0, LINE_Y, LINE_X1 - LINE_X0, LINE_H);
		const Real part = clamp(0.0f, (Real)(x - r.lo.x) / max(1, r.hi.x - r.lo.x), 1.0f);
		return (Int)(part * total());
	}

	Real placeOf( UnsignedInt frame ) { return LINE_X0 + (LINE_X1 - LINE_X0) * min(1.0f, (Real)frame / total()); }

	/// the mark under the pointer: they stand above the line
	const Mark *markAt( const ICoord2D& mouse )
	{
		const Mark *best = nullptr;
		Int most = (Int)(15.0f * unit());
		if (!inside(area(LINE_X0 - 16.0f, 6.0f, LINE_X1 - LINE_X0 + 32.0f, 34.0f), mouse))
			return nullptr;
		for (const Mark& m : s_marks)
		{
			const Int off = abs(area(placeOf(m.frame), 0, 0, 0).lo.x - mouse.x);
			if (off < most)
			{
				most = off;
				best = &m;
			}
		}
		return best;
	}

	Bool find( const ICoord2D& mouse, Key *out )
	{
		std::vector<Key> keys;
		layout(keys);
		for (const Key& key : keys)
			if (inside(area(key.x, key.y, key.w, key.h), mouse))
			{
				*out = key;
				return TRUE;
			}
		return FALSE;
	}

	/// nothing of the bar answers while a window lies over the battle
	Bool covered() { return !TheInGameUI || TheInGameUI->isQuitMenuVisible() || UAGuide_isOpen() || (TheShell && TheShell->isShellActive()); }

	void press( const Key& key, const ICoord2D& mouse )
	{
		uakit::click();
		switch (key.kind)
		{
			case K_PAUSE: UAReplay_test("pause", 0); break;
			case K_BACK: jumpBy(-STEP_SECONDS); break;
			case K_AHEAD: jumpBy(STEP_SECONDS); break;
			case K_NEXT:
				if (const Mark *m = nextMark())
					jumpTo(beforeMark(*m));
				break;
			case K_SPEED: setSpeed(key.value); break;
			case K_EYE: s_eye = key.value; break;
			case K_STOP: jumpEnds(); break;
			case K_LEAVE: leave(); break;
			case K_LINE:
			{
				const Mark *m = markAt(mouse);
				jumpTo(m ? beforeMark(*m) : frameAt(mouse.x));
				break;
			}
			default: break;
		}
	}

	// ---- drawing ------------------------------------------------------------------------------------------------------------

	const Color LIGHT = GameMakeColor(239, 236, 226, 255), MUTED = GameMakeColor(185, 192, 171, 255), AMBER = GameMakeColor(242, 181, 58, 255);
	const Color BLUE = GameMakeColor(169, 201, 255, 255), REDDISH = GameMakeColor(255, 179, 156, 255), DIM = GameMakeColor(132, 136, 124, 255);

	void picture( const char *name, const IRegion2D& r, Color c = 0xffffffff )
	{
		const Image *image = TheMappedImageCollection ? TheMappedImageCollection->findImageByName(name) : nullptr;
		if (image)
			TheDisplay->drawImage(image, r.lo.x, r.lo.y, r.hi.x, r.hi.y, c);
	}

	void sign( const char *name, Real cx, Real cy, Real size, Color c = 0xffffffff ) { picture(name, area(cx - size * 0.5f, cy - size * 0.5f, size, size), c); }

	void word( const char *key, const UnicodeString& t, uakit::FontKind font, Real size, Real x, Real y, Real w, Real h, Int align, Color c )
	{
		const Real u = uakit::scale(), k = unit();
		uakit::text(key, t, font, UAHud_letters(size) / u, (plateLeft() + x * k - uakit::left()) / u, (plateTop() + y * k - uakit::top()) / u, w * k / u, h * k / u, align, c, TRUE);
	}

	void bar( Real x, Real y, Real w, Real h, Color c )
	{
		const IRegion2D r = area(x, y, w, h);
		if (r.hi.x > r.lo.x)
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, max(1, r.hi.y - r.lo.y), c);
	}

	UnicodeString clockOf( UnsignedInt frame )
	{
		UnicodeString t;
		const Int s = frame / LOGICFRAMES_PER_SECOND;
		t.format(L"%d:%02d", s / 60, s % 60);
		return t;
	}

	UnicodeString speedName( Int i )
	{
		UnicodeString t;
		if (i == 0)
			t.set(UA_T(L"\u00d70,5", L"\u00d70.5"));
		else
			t.format(L"\u00d7%d", (Int)SPEEDS[i]);
		return t;
	}

	UnicodeString waitWords( Real seconds )
	{
		UnicodeString t;
		if (seconds < 1.5f)
			t.set(UA_T(L"\u043e\u0434\u0440\u0430\u0437\u0443", L"at once"));
		else if (seconds < 90.0f)
			t.format(UA_T(L"\u0447\u0435\u043a\u0430\u0442\u0438 \u0431\u043b\u0438\u0437\u044c\u043a\u043e %d \u0441", L"about %d s to wait"), (Int)(seconds + 0.5f));
		else
			t.format(UA_T(L"\u0447\u0435\u043a\u0430\u0442\u0438 \u0431\u043b\u0438\u0437\u044c\u043a\u043e %d \u0445\u0432", L"about %d min to wait"), (Int)(seconds / 60.0f + 0.5f));
		return t;
	}

	UnicodeString markWords( const Mark& m )
	{
		const wchar_t *const roads[] = { UA_T(L"\u0432\u0435\u0440\u0445\u043d\u044f \u0434\u043e\u0440\u043e\u0433\u0430", L"upper road"),
			UA_T(L"\u0446\u0435\u043d\u0442\u0440\u0430\u043b\u044c\u043d\u0430 \u0434\u043e\u0440\u043e\u0433\u0430", L"centre road"),
			UA_T(L"\u043d\u0438\u0436\u043d\u044f \u0434\u043e\u0440\u043e\u0433\u0430", L"lower road") };
		const wchar_t *of = m.side == 1 ? UA_T(L"\u0417\u0430\u0445\u043e\u0434\u0443", L"the West") : UA_T(L"\u0421\u0445\u043e\u0434\u0443", L"the East");
		UnicodeString t;
		switch (m.kind)
		{
			case UAMARK_TRENCH: t.format(UA_T(L"\u0412\u043f\u0430\u0432 \u043e\u043a\u043e\u043f %ls", L"A trench of %ls fell"), of); break;
			case UAMARK_GATE: t.format(UA_T(L"\u0412\u043f\u0430\u0432 \u0431\u043b\u043e\u043a\u043f\u043e\u0441\u0442 %ls", L"A checkpoint of %ls fell"), of); break;
			case UAMARK_HOUSE: t.format(UA_T(L"\u0417\u043d\u0438\u0449\u0435\u043d\u043e \u0448\u0442\u0430\u0431 %ls", L"A headquarters of %ls was destroyed"), of); break;
			default: t.format(UA_T(L"\u0423\u0434\u0430\u0440 \u0441\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u0457 %ls", L"Superweapon strike of %ls"), of); break;
		}
		if (m.road >= 0)
		{
			t.concat(L" \u00b7 ");
			t.concat(roads[m.road]);
		}
		return t;
	}

	UnicodeString helpOf( const Key& key, const ICoord2D& mouse )
	{
		UnicodeString t;
		switch (key.kind)
		{
			case K_PAUSE: t.set(s_paused ? UA_T(L"\u0414\u0430\u043b\u0456 \u00b7 \u043f\u0440\u043e\u0431\u0456\u043b", L"Go on \u00b7 space") : UA_T(L"\u041f\u0430\u0443\u0437\u0430 \u00b7 \u043f\u0440\u043e\u0431\u0456\u043b", L"Pause \u00b7 space")); break;
			case K_BACK:
				t.format(UA_T(L"\u041d\u0430 15 \u0441 \u043d\u0430\u0437\u0430\u0434 \u00b7 \u0441\u0442\u0440\u0456\u043b\u043a\u0430 \u0432\u043b\u0456\u0432\u043e \u00b7 %ls", L"15 s back \u00b7 left arrow \u00b7 %ls"), waitWords(cost(max(1, jumpBase() - STEP_SECONDS * LOGICFRAMES_PER_SECOND))).str());
				break;
			case K_AHEAD: t.set(UA_T(L"\u041d\u0430 15 \u0441 \u0432\u043f\u0435\u0440\u0435\u0434 \u00b7 \u0441\u0442\u0440\u0456\u043b\u043a\u0430 \u0432\u043f\u0440\u0430\u0432\u043e", L"15 s ahead \u00b7 right arrow")); break;
			case K_NEXT:
				if (const Mark *m = nextMark())
					t.format(UA_T(L"\u0414\u043e \u043d\u0430\u0441\u0442\u0443\u043f\u043d\u043e\u0457 \u043f\u043e\u0434\u0456\u0457: %ls \u00b7 %ls", L"To the next event: %ls \u00b7 %ls"), clockOf(m->frame).str(), markWords(*m).str());
				else
					t.set(UA_T(L"\u0414\u0430\u043b\u0456 \u043f\u043e\u0437\u043d\u0430\u0447\u043e\u043a \u043d\u0435\u043c\u0430\u0454", L"No more marks ahead"));
				break;
			case K_SPEED:
				t.set(key.value >= SPEED_COUNT - 2 ? UA_T(L"\u0428\u0432\u0438\u0434\u043a\u0456\u0441\u0442\u044c, \u0441\u043a\u0456\u043b\u044c\u043a\u0438 \u0432\u0441\u0442\u0438\u0433\u043d\u0435 \u043a\u043e\u043c\u043f\u02bc\u044e\u0442\u0435\u0440 \u00b7 \u0441\u0442\u0440\u0456\u043b\u043a\u0438 \u0432\u0433\u043e\u0440\u0443 \u0439 \u0432\u043d\u0438\u0437", L"Speed, as much as the computer can do \u00b7 up and down arrows")
					: UA_T(L"\u0428\u0432\u0438\u0434\u043a\u0456\u0441\u0442\u044c \u00b7 \u0441\u0442\u0440\u0456\u043b\u043a\u0438 \u0432\u0433\u043e\u0440\u0443 \u0439 \u0432\u043d\u0438\u0437", L"Speed \u00b7 up and down arrows"));
				break;
			case K_EYE:
				if (key.value == EYE_ALL) t.set(UA_T(L"\u0412\u0438\u0434\u043d\u043e \u0432\u0441\u0435 \u043f\u043e\u043b\u0435", L"The whole field is seen"));
				else if (key.value == EYE_WEST) t.set(UA_T(L"\u0429\u043e \u0431\u0430\u0447\u0438\u0442\u044c \u0417\u0430\u0445\u0456\u0434", L"What the West sees"));
				else if (key.value == EYE_EAST) t.set(UA_T(L"\u0429\u043e \u0431\u0430\u0447\u0438\u0442\u044c \u0421\u0445\u0456\u0434", L"What the East sees"));
				else if (Player *p = ThePlayerList->getNthPlayer(key.value))
					t.format(UA_T(L"\u041e\u0447\u0438\u043c\u0430 \u0433\u0440\u0430\u0432\u0446\u044f %ls", L"Through the eyes of %ls"), p->getPlayerDisplayName().str());
				break;
			case K_LEAVE: t.set(UA_T(L"\u0412\u0438\u0439\u0442\u0438 \u0437 \u0440\u0435\u043f\u043b\u0435\u044e", L"Leave the replay")); break;
			case K_LINE:
			{
				const Mark *m = markAt(mouse);
				const UnsignedInt to = m ? beforeMark(*m) : (UnsignedInt)max(1, frameAt(mouse.x));
				if (m)
					t.format(L"%ls \u00b7 %ls \u00b7 %ls", clockOf(m->frame).str(), markWords(*m).str(), waitWords(cost(to)).str());
				else
					t.format(L"%ls \u00b7 %ls", clockOf(to).str(), waitWords(cost(to)).str());
				break;
			}
			default: break;
		}
		return t;
	}

	void drawLine( const ICoord2D& mouse, Bool over )
	{
		const Real wide = LINE_X1 - LINE_X0;
		const UnsignedInt now = s_again || s_restarting ? 0 : frameNow();
		const Real x = placeOf(now);
		if (s_target)
			bar(LINE_X0, LINE_Y, placeOf(s_target) - LINE_X0, LINE_H, GameMakeColor(120, 128, 108, 110));
		bar(LINE_X0, LINE_Y, x - LINE_X0, LINE_H, AMBER);
		bar(LINE_X0, LINE_Y, x - LINE_X0, 5.0f, GameMakeColor(255, 220, 130, 160));
		const Mark *under = over ? markAt(mouse) : nullptr;
		if (over && !under)
			bar(clamp(LINE_X0, LINE_X0 + wide * frameAt(mouse.x) / total(), LINE_X1) - 1.0f, LINE_Y - 3.0f, 2.0f, LINE_H + 6.0f, GameMakeColor(255, 240, 205, 150));
		static const char *const NAMES[] = { "Trench", "Gate", "House", "Strike" };
		for (const Mark& m : s_marks)
		{
			const Real at = placeOf(m.frame);
			bar(at - 1.0f, LINE_Y - 3.0f, 2.0f, LINE_H + 6.0f, GameMakeColor(12, 14, 10, 255));
			AsciiString name;
			name.format("UA_HRM%s%s", NAMES[m.kind], m.side == 1 ? "W" : m.side == 2 ? "E" : "");
			sign(name.str(), at, 25.0f, &m == under ? 38.0f : 30.0f);
		}
		bar(x - 3.0f, LINE_Y - 9.0f, 6.0f, LINE_H + 18.0f, GameMakeColor(255, 240, 205, 255));
		word("replay now", clockOf(s_target ? s_target : now), uakit::TITLE, 24.0f, 8.0f, 39.0f, 96.0f, 24.0f, 0, s_target ? AMBER : LIGHT);
		word("replay all", clockOf(total()), uakit::TITLE, 24.0f, WIDE - 104.0f, 39.0f, 96.0f, 24.0f, 0, MUTED);
	}

	void drawJump()
	{
		const Real left = (WIDE - ASK_W) * 0.5f;
		UAHud_plate("UA_HPanel", area(left, ASK_Y, ASK_W, ASK_H));
		UnicodeString t;
		t.format(UA_T(L"\u041f\u0415\u0420\u0415\u041c\u041e\u0422\u0423\u042e \u0414\u041e %ls", L"GOING TO %ls"), clockOf(s_target).str());
		word("replay jump", t, uakit::TITLE, 28.0f, left, ASK_Y + 12.0f, ASK_W, 36.0f, 0, AMBER);
		const UnsignedInt now = s_again || s_restarting ? 0 : frameNow();
		const Real part = s_target > s_jumpFrom ? clamp(0.0f, (Real)((Int)now - (Int)s_jumpFrom) / (s_target - s_jumpFrom), 1.0f) : 0.0f;
		bar(left + 24.0f, ASK_Y + 56.0f, ASK_W - 48.0f, 12.0f, GameMakeColor(10, 13, 8, 230));
		bar(left + 24.0f, ASK_Y + 56.0f, (ASK_W - 48.0f) * part, 12.0f, AMBER);
		const Real rest = s_target > now ? (s_target - now) * s_stepMs * 0.001f : 0.0f;
		word("replay rest", waitWords(max(2.0f, rest)), uakit::BODY, 17.0f, left, ASK_Y + 76.0f, ASK_W, 24.0f, 0, LIGHT);
	}
}

//-------------------------------------------------------------------------------------------------
Bool UAReplay_on() { return s_running && !UAReturn_follows() && TheGameLogic && TheGameLogic->isInGame() && TheGameLogic->isInReplayGame(); }
Bool UAReplay_jumping() { return UAReturn_catchesUp() || (s_running && (s_target != 0 || s_again || s_restarting)); }

void UAReplay_begins()
{
	if (!s_keepSight && TheGlobalData)
	{
		s_keepSight = TRUE;
		s_sightBefore = TheGlobalData->m_enablePlayerObserver;
		TheWritableGlobalData->m_enablePlayerObserver = TRUE;
	}
}

void UAReplay_ended()
{
	if (s_restarting)
		return;
	if (s_keepSight && TheGlobalData)
		TheWritableGlobalData->m_enablePlayerObserver = s_sightBefore;
	s_keepSight = s_running = FALSE;
	s_paused = s_endSeen = s_again = s_viewKept = FALSE;
	s_target = 0;
	s_speed = SPEED_NORMAL;
	s_eye = EYE_ALL;
	s_owed = 0.0;
	s_marks.clear();
	s_marksKnown = FALSE;
}

void UAReplay_tick()
{
	if (!TheGameLogic || !TheRecorder || !TheGlobalData || TheGlobalData->m_headless)
		return;
	if (s_again && UAReplay_on())
	{
		s_again = FALSE;
		s_restarting = TRUE;
		TheTacticalView->getLocation(&s_view);
		s_viewKept = TRUE;
		if (!TheRecorder->uaPlayAgain())
		{
			s_restarting = FALSE;
			UAReplay_ended();
		}
		return;
	}
	if (!TheGameLogic->isInGame() || !TheGameLogic->isInReplayGame() || !TheRecorder->isPlaybackMode() || UAReturn_follows())
		return;
	if (!s_running)
	{
		s_running = TRUE;
		readMarks();
	}
	const UnsignedInt now = frameNow();
	if (now == 0)
		return;
	s_restarting = FALSE;
	if (s_viewKept && now > 2)
	{
		// the start of the battle has put the camera on its place
		s_viewKept = FALSE;
		TheTacticalView->setLocation(&s_view);
	}
	Player *eye = eyePlayer();
	if (TheControlBar->getObserverLookAtPlayer() != eye)
		rts::changeObservedPlayer(eye);
	if (s_target && now >= s_target)
		jumpEnds();
	// stand still before the end, or the score would close the battle; another press of the button goes there
	if (!s_target && !s_endSeen && now >= lastFrame())
	{
		s_endSeen = TRUE;
		setPause(TRUE);
	}
	// the menu of the pause lets the battle run when it closes
	if (s_paused && !s_target && !TheGameLogic->isGamePaused())
		setPause(TRUE);
}

Int UAReplay_framesDue( Real seconds )
{
	const UnsignedInt now = frameNow();
	TheFramePacer->setLogicTimeScaleFps(REAL_TO_INT(LOGICFRAMES_PER_SECOND * (s_target ? 1.0f : SPEEDS[s_speed])));
	TheFramePacer->enableLogicTimeScale(TRUE);
	if (TheGameLogic->isGamePaused())
		return 0;
	if (s_target)
		return s_target > now ? (Int)(s_target - now) : 0;
	const Real rate = LOGICFRAMES_PER_SECOND * SPEEDS[s_speed];
	s_owed = min(s_owed + min(seconds, 0.25f) * rate, (double)max(2.0f, rate * 0.1f));		// what the computer can't do is not made up for later
	const Int due = (Int)s_owed;
	s_owed -= due;
	return s_endSeen || now >= lastFrame() ? due : min(due, (Int)(lastFrame() - now));
}

Bool UAReplay_enough( UnsignedInt started )
{
	const UnsignedInt clock = timeGetTime(), now = frameNow();
	const Bool enough = clock - started >= (UnsignedInt)(s_target ? JUMP_MS : PLAY_MS);
	if (enough && s_target)
		s_gameMs += clock - started;
	// what a step costs, pictures included: measured only in a jump
	if (s_target)
	{
		if (!s_workSince || now < s_workFrame || now < LOGICFRAMES_PER_SECOND)		// the first steps still load the battle
		{
			s_workSince = clock;
			s_workFrame = now;
		}
		else if (clock - s_workSince >= 500 && now > s_workFrame)
		{
			const Real ms = (Real)(clock - s_workSince) / (now - s_workFrame);
			s_stepMs += (ms - s_stepMs) * 0.3f;
			s_workSince = clock;
			s_workFrame = now;
		}
	}
	return enough;
}

//-------------------------------------------------------------------------------------------------
void UAReplay_drawBack()
{
	const Real k = unit();
	IRegion2D r;
	UAHud_place(UAR_ArtLeft, &r);
	r.hi.x = r.lo.x + (Int)(332.0f * k + 0.5f);
	picture("UA_HRRadar", r);
}

void UAReplay_drawFront()
{
	if (!TheDisplay || !uakit::scale() || !ThePlayerList)
		return;
	static const ICoord2D NOWHERE = { -1, -1 };
	const ICoord2D mouse = TheMouse && TheMouse->getMouseStatus() && !covered() ? TheMouse->getMouseStatus()->pos : NOWHERE;
	picture("UA_HRPlate", area(0, 0, WIDE, HIGH));
	Key over = { K_NONE };
	const Bool any = find(mouse, &over);
	drawLine(mouse, any && over.kind == K_LINE);

	std::vector<Key> keys;
	layout(keys);
	Int n = 0;
	for (const Key& key : keys)
	{
		const Bool on = any && over.kind == key.kind && over.value == key.value;
		const IRegion2D r = area(key.x, key.y, key.w, key.h);
		const Real cx = key.x + key.w * 0.5f, cy = key.y + key.h * 0.5f;
		const Bool chosen = (key.kind == K_SPEED && key.value == s_speed) || (key.kind == K_EYE && key.value == s_eye);
		AsciiString name;
		name.format("replay key %d", n++);
		switch (key.kind)
		{
			case K_PAUSE:
				UAHud_plate(on ? "UA_HGoldHi" : "UA_HGold", r);
				sign(s_paused ? "UA_HRPlayInk" : "UA_HRPauseInk", cx, cy, 44.0f);
				break;
			case K_BACK:
			case K_AHEAD:
				UAHud_plate(on ? "UA_HKeyHi" : "UA_HKey", r);
				sign(key.kind == K_BACK ? (on ? "UA_HRBackHi" : "UA_HRBack") : (on ? "UA_HRAheadHi" : "UA_HRAhead"), cx, cy - 7.0f, 36.0f);
				word(name.str(), UnicodeString(UA_T(L"15 \u0441", L"15 s")), uakit::STRONG, 14.0f, key.x, key.y + 34.0f, key.w, 20.0f, 0, MUTED);
				break;
			case K_NEXT:
			{
				const Bool there = nextMark() != nullptr;
				UAHud_plate(on && there ? "UA_HKeyHi" : "UA_HKey", r);
				sign(on && there ? "UA_HRNextHi" : "UA_HRNext", cx, cy, 36.0f, there ? 0xffffffff : GameMakeColor(255, 255, 255, 90));
				break;
			}
			case K_SPEED:
				UAHud_plate(chosen ? "UA_HTileOn" : "UA_HTile", r);
				if (on && !chosen)
					bar(key.x + 4.0f, key.y + 4.0f, key.w - 8.0f, key.h - 8.0f, GameMakeColor(255, 214, 120, 34));
				word(name.str(), speedName(key.value), uakit::TITLE, 22.0f, key.x, key.y, key.w, key.h, 0, chosen ? AMBER : LIGHT);
				break;
			case K_EYE:
				UAHud_plate(chosen ? "UA_HTileOn" : "UA_HTile", r);
				if (on && !chosen)
					bar(key.x + 4.0f, key.y + 4.0f, key.w - 8.0f, key.h - 8.0f, GameMakeColor(255, 214, 120, 34));
				if (key.value >= 0)
				{
					Player *p = ThePlayerList->getNthPlayer(key.value);
					const Bool plays = p && p->isPlayerActive();
					if (p && p->getPlayerTemplate())
						uakit::flagIn(p->getPlayerTemplate()->getName(), area(cx - 19.0f, cy - 16.0f, 38.0f, 26.0f), plays ? 0xffffffff : GameMakeColor(255, 255, 255, 90));
					if (p)
						bar(cx - 19.0f, cy + 14.0f, 38.0f, 4.0f, p->getPlayerColor());
				}
				else
					word(name.str(), UnicodeString(key.value == EYE_ALL ? UA_T(L"\u0423\u0421\u0415", L"ALL") : key.value == EYE_WEST ? UA_T(L"\u0417\u0410\u0425\u0406\u0414", L"WEST") : UA_T(L"\u0421\u0425\u0406\u0414", L"EAST")),
						uakit::TITLE, 20.0f, key.x, key.y, key.w, key.h, 0, chosen ? AMBER : key.value == EYE_ALL ? LIGHT : key.value == EYE_WEST ? BLUE : REDDISH);
				break;
			case K_LEAVE:
				UAHud_plate(on ? "UA_HKeyHi" : "UA_HKey", r);
				sign(on ? "UA_HRLeaveHi" : "UA_HRLeave", cx, cy, 38.0f);
				break;
			default: break;
		}
	}

	// whose eyes: name and money over the plate
	if (s_eye >= 0 && !UAReplay_jumping())
		if (Player *p = eyePlayer())
		{
			const Real w = 320.0f, x = (WIDE - w) * 0.5f, y = -64.0f;
			UAHud_plate("UA_HTile", area(x, y, w, 40.0f));
			sign("UA_HREye", x + 26.0f, y + 20.0f, 30.0f);
			word("replay eye", p->getPlayerDisplayName(), uakit::STRONG, 18.0f, x + 48.0f, y, 170.0f, 40.0f, -1, LIGHT);
			UnicodeString money;
			const UnsignedInt m = p->getMoney()->countMoney();
			if (m >= 1000)
				money.format(L"%ls %d %03d", UAMoney_sign(UAHud_side(p)), (Int)(m / 1000), (Int)(m % 1000));
			else
				money.format(L"%ls %d", UAMoney_sign(UAHud_side(p)), (Int)m);
			word("replay money", money, uakit::TITLE, 20.0f, x + 200.0f, y, w - 216.0f, 40.0f, 1, AMBER);
		}

	if (UAReplay_jumping())
	{
		drawJump();
		for (const Key& key : keys)
			if (key.kind == K_STOP)
			{
				const Bool on = any && over.kind == K_STOP;
				UAHud_plate(on ? "UA_HKeyHi" : "UA_HKey", area(key.x, key.y, key.w, key.h));
				word("replay stop", UnicodeString(UA_T(L"\u0421\u043f\u0438\u043d\u0438\u0442\u0438\u0441\u044c \u0442\u0443\u0442", L"Stop here")), uakit::STRONG, 18.0f, key.x, key.y, key.w, key.h, 0, on ? AMBER : LIGHT);
			}
	}
	else if (any)
	{
		const UnicodeString help = helpOf(over, mouse);
		if (!help.isEmpty())
		{
			// above the plate, so it covers neither the times nor the marks; on the line it walks with the pointer
			IRegion2D r = area(over.x, 0.0f, over.w, over.y + over.h);
			if (over.kind == K_LINE)
			{
				r.lo.x = mouse.x - 2;
				r.hi.x = mouse.x + 3;
			}
			UAHud_hint(r, help);
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool UAReplay_mouse( Int gwm, const ICoord2D& mouse )
{
	static Bool s_taken = FALSE;
	static Key s_down = { K_NONE };
	if (!UAReplay_on() || !UAHud_on())
	{
		s_taken = FALSE;
		return FALSE;
	}
	const Bool down = gwm == GWM_LEFT_DOWN || gwm == GWM_LEFT_DOUBLE_CLICK;
	if (!down && gwm != GWM_LEFT_UP && gwm != GWM_LEFT_DRAG)
		return FALSE;
	if (down)
	{
		s_down.kind = K_NONE;
		s_taken = !covered() && (find(mouse, &s_down) || inside(area(0, 0, WIDE, HIGH), mouse));
		return s_taken;
	}
	const Bool ours = s_taken;
	if (gwm == GWM_LEFT_UP)
	{
		s_taken = FALSE;
		Key up = { K_NONE };
		if (ours && !covered() && s_down.kind != K_NONE && find(mouse, &up) && up.kind == s_down.kind && up.value == s_down.value)
			press(up, mouse);
	}
	return ours;
}

Bool UAReplay_key( UnsignedByte key, UnsignedByte state, Bool held )
{
	if (!UAReplay_on() || !UAHud_on() || covered())
		return FALSE;
	const Bool down = BitIsSet(state, KEY_STATE_DOWN) && !held;
	switch (key)
	{
		case KEY_SPACE: if (down) UAReplay_test("pause", 0); return TRUE;
		case KEY_LEFT: if (down) jumpBy(-STEP_SECONDS); return TRUE;
		case KEY_RIGHT: if (down) jumpBy(STEP_SECONDS); return TRUE;
		case KEY_UP: if (down) setSpeed(s_speed + 1); return TRUE;
		case KEY_DOWN: if (down) setSpeed(s_speed - 1); return TRUE;
		case KEY_ESC:
			if (!s_target)
				return FALSE;
			if (down)
				jumpEnds();
			return TRUE;
		default: return FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
void UAReplay_matchBegins()
{
	if (s_running)						// a jump back starts the same battle again
		return;
	if (TheGameLogic && !TheGameLogic->isInReplayGame())
		s_marks.clear();
}

void UAReplay_mark( UAReplayMark kind, Int side, Int road )
{
	const UnsignedInt now = frameNow();
	if (s_marksKnown || s_marks.size() >= 200)
		return;
	for (const Mark& m : s_marks)			// the battle runs once more
		if (m.frame == now && m.kind == kind && m.side == side && m.road == road)
			return;
	const Mark mark = { now, kind, side, road };
	s_marks.insert(std::upper_bound(s_marks.begin(), s_marks.end(), mark, []( const Mark& a, const Mark& b ) { return a.frame < b.frame; }), mark);
}

void UAReplay_saveMarks( const AsciiString& replay )
{
	FILE *file = fopen(marksFile(replay).str(), "wb");
	if (!file)
		return;
	for (const Mark& m : s_marks)
		fprintf(file, "%u %d %d %d\n", m.frame, m.kind, m.side, m.road);
	fclose(file);
}

void UAReplay_forgetMarks( const AsciiString& replay ) { remove(marksFile(replay).str()); }

void UAReplay_test( const char *what, Real value )
{
	if (!UAReplay_on())
		return;
	const AsciiString word = what;
	if (word == "pause")
	{
		if (s_target)
			s_paused = !s_paused;			// how it will stand when the jump is over
		else
			setPause(!s_paused);
	}
	else if (word == "speed")
	{
		for (Int i = 0; i < SPEED_COUNT; ++i)
			if (SPEEDS[i] == value)
				setSpeed(i);
	}
	else if (word == "jump")
		jumpTo((Int)(value * LOGICFRAMES_PER_SECOND));
	else if (word == "eye")
		s_eye = (Int)value;
	else if (word == "leave")
		leave();
	if (UASelfTest_on())
		fprintf(stderr, "[SELFTEST] [REPLAY] %s: frame %u of %u, speed %.1f, paused %d, eye %d, target %u, marks %d, %.2f ms a step\n", what, frameNow(), total(), SPEEDS[s_speed], (Int)s_paused, s_eye, s_target, (Int)s_marks.size(), s_stepMs);
}
