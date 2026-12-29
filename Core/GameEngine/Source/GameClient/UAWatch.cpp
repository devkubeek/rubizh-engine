// UA build, Rubizh map: the strikes the player has called in, see UAWatch.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <vector>

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameText.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Mouse.h"
#include "GameClient/UABorders.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UARange.h"
#include "GameClient/UAReport.h"
#include "GameClient/UAWatch.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/UACards.h"
#include "GameLogic/UALevels.h"
#include "GameLogic/UAOrders.h"
#include "GameLogic/UAShop.h"
#include "GameLogic/UAStrong.h"

namespace
{
	const UnsignedInt SECOND = LOGICFRAMES_PER_SECOND, SHOWN = 12 * SECOND, FALLOUT = 3 * SECOND;		///< the result stays; bombs still fall after the aircraft has turned away
	const Int MOST = 4;
	const Real ROW_HIGH = 54.0f, ROW_STEP = 60.0f, ROW_WIDE = 350.0f;
	const Real NEAR_BY = 90.0f, TRACK_STEP = 24.0f;
	const size_t TRACK = 26;

	struct Flier
	{
		ObjectID id;
		Coord3D at;
		Real speed = 0.0f;											///< units a frame, smoothed
		Real least = 1e9f;											///< the nearest it has been to the place
		Bool gone = FALSE, hit = FALSE, jammed = FALSE, shot = FALSE;
	};
	struct Watch
	{
		Int good;
		UnicodeString name;
		Coord3D at;
		Real radius;
		UnsignedInt begun, over = 0;						///< frames; over = it is done, 0 = not yet
		Bool there = FALSE;
		std::vector<Flier> fliers;
		std::vector<ObjectID> hurt, dead;				///< of the enemy
		std::vector<Coord3D> track;							///< where the middle of them has been
	};
	std::vector<Watch> s_watches;							///< the newest last
	std::vector<UAWatchDot> s_dots;
	ObjectID s_from = INVALID_ID;
	UnsignedInt s_frame = 0;
	Int s_follow = -1;												///< which of them the camera goes with
	ObjectID s_led = INVALID_ID;							///< the flier it is tied to
	UnsignedInt s_clicked = 0;								///< ms
	Int s_clickedRow = -1;

	enum { TXT_NAME = 0, TXT_STATE = MOST, TXT_MORE = 2 * MOST, TXT_COUNT = 3 * MOST };
	DisplayString *s_text[TXT_COUNT] = {};

	Real flat( const Coord3D& a, const Coord3D& b ) { return sqrtf(sqr(a.x - b.x) + sqr(a.y - b.y)); }
	Bool mine( const Player *p ) { return p && ThePlayerList && p == ThePlayerList->getLocalPlayer(); }
	Bool alive( const Object *obj ) { return obj && !obj->isEffectivelyDead() && !obj->isDestroyed(); }

	Bool isFlier( const Object *obj )
	{
		return (obj->isKindOf(KINDOF_AIRCRAFT) || obj->isKindOf(KINDOF_PROJECTILE) || obj->testStatus(OBJECT_STATUS_AIRBORNE_TARGET)) && !obj->isKindOf(KINDOF_STRUCTURE)
			&& !obj->isKindOf(KINDOF_INFANTRY) && !obj->isContained();
	}

	Int flying( const Watch& w ) { return (Int)std::count_if(w.fliers.begin(), w.fliers.end(), []( const Flier& f ) { return !f.gone; }); }

	/// the one the camera goes to: the nearest to the place
	const Flier *lead( const Watch& w )
	{
		const Flier *best = nullptr;
		for (const Flier& f : w.fliers)
			if (!f.gone && (!best || flat(f.at, w.at) < flat(best->at, w.at)))
				best = &f;
		return best;
	}

	/// seconds until the first one is there, -1 = nobody can tell
	Int secondsLeft( const Watch& w )
	{
		Real best = -1.0f;
		for (const Flier& f : w.fliers)
			if (!f.gone && f.speed > 0.4f)
			{
				const Real t = max(0.0f, flat(f.at, w.at) - 0.5f * min(w.radius, 120.0f)) / f.speed / SECOND;
				if (best < 0.0f || t < best)
					best = t;
			}
		return best < 0.0f || best > 300.0f ? -1 : (Int)(best + 0.99f);
	}

	UnicodeString nameOf( Int good, const SpecialPowerTemplate *power )
	{
		if (UALevels_is(good))
			return UALevels_name(good - UALEVELS_USE);
		if (UAOrder_is(good))
			return UAOrder_name(good);
		if (good >= 0)
			return UAShop_name(good);
		for (const CommandButton *c = TheControlBar ? TheControlBar->getCommandButtons() : nullptr; c && power; c = c->getNext())
			if (c->getSpecialPowerTemplate() == power && c->getTextLabel().isNotEmpty())
			{
				// the letter of the key is marked in the name, and some have a second line
				const UnicodeString t = TheGameText->fetch(c->getTextLabel());
				UnicodeString out;
				for (const WideChar *p = t.str(); *p && *p != L'\n' && *p != L'\\'; ++p)
					if (*p != L'&')
						out.concat(*p);
				return out;
			}
		return UnicodeString(UA_T(L"\u0412\u0438\u043b\u0456\u0442", L"Sortie"));
	}

	/// a scout has come and stays there
	Bool stays( const Watch& w ) { return std::any_of(w.fliers.begin(), w.fliers.end(), []( const Flier& f ) { return !f.gone && f.speed < 0.3f; }); }
	Bool isRaid( const Watch& w ) { return w.fliers.size() > 1 && (w.good < 0 || UAStrong_is(w.good)); }

	void words( const Watch& w, UnicodeString *state, UnicodeString *more )
	{
		const Int all = (Int)w.fliers.size(), left = flying(w), hurt = (Int)w.hurt.size(), dead = (Int)w.dead.size();
		Int hit = 0, jammed = 0, shot = 0;
		for (const Flier& f : w.fliers)
		{
			hit += f.hit;
			jammed += f.jammed && !f.hit;
			shot += f.shot && !f.hit && !f.jammed;
		}
		const Int lost = all - left - hit - jammed - shot;
		UnicodeString t;
		if (!w.over && !w.there)
		{
			const Int s = secondsLeft(w);
			if (left == 1 && s >= 0)
				state->format(UA_T(L"\u041b\u0435\u0442\u0438\u0442\u044c, \u0446\u0456\u043b\u044c \u0437\u0430 %d \u0441", L"Flying, target in %d s"), s);
			else if (s >= 0)
				state->format(UA_T(L"\u041b\u0435\u0442\u044f\u0442\u044c: %d, \u0446\u0456\u043b\u044c \u0437\u0430 %d \u0441", L"Flying: %d, target in %d s"), left, s);
			else
				state->format(UA_T(L"\u041b\u0435\u0442\u044f\u0442\u044c: %d", L"Flying: %d"), left);
		}
		else if (!w.over && hit + hurt == 0)
			state->format(UA_T(L"\u041d\u0430\u0434 \u0446\u0456\u043b\u043b\u044e: %d", L"Over the target: %d"), left);
		else if (hit > 0 || (hurt == 0 && jammed + shot > 0))
			state->format(UA_T(L"\u0412\u043b\u0443\u0447\u0438\u043b\u0438 %d \u0437 %d, \u0437\u043d\u0438\u0449\u0435\u043d\u043e %d", L"Hit: %d of %d, destroyed %d"), hit, all, dead);
		else if (hurt > 0)
			state->format(UA_T(L"\u0417\u043d\u0438\u0449\u0435\u043d\u043e %d, \u043f\u043e\u0448\u043a\u043e\u0434\u0436\u0435\u043d\u043e %d", L"Destroyed %d, damaged %d"), dead, hurt - dead);
		else if (isRaid(w))
			*state = UnicodeString(UA_T(L"\u0426\u0456\u043b\u0435\u0439 \u043d\u0435 \u0437\u043d\u0430\u0439\u0448\u043b\u0438", L"Found no targets"));
		else
			*state = UnicodeString(stays(w) ? UA_T(L"\u041d\u0430 \u043c\u0456\u0441\u0446\u0456", L"In place") : UA_T(L"\u0417\u0430\u0432\u0435\u0440\u0448\u0435\u043d\u043e", L"Done"));
		const auto add = [more, &t]( const wchar_t *how, Int n )
		{
			t.format(how, n);
			if (!more->isEmpty())
				more->concat(L", ");
			more->concat(t);
		};
		if (jammed > 0)
			add(UA_T(L"\u0420\u0415\u0411 \u0432\u0456\u0434\u0432\u0456\u0432 %d", L"jammed %d"), jammed);
		if (shot > 0)
			add(UA_T(L"\u0437\u0431\u0438\u0442\u043e %d", L"shot down %d"), shot);
		if (w.over && lost > 0 && isRaid(w) && jammed + shot + hit > 0)
			add(UA_T(L"\u0431\u0435\u0437 \u0446\u0456\u043b\u0456 %d", L"no target %d"), lost);
	}

	void drop( size_t i )
	{
		s_watches.erase(s_watches.begin() + i);
		if (s_follow == (Int)i)
			s_follow = -1;
		else if (s_follow > (Int)i)
			--s_follow;
		s_clickedRow = -1;
	}

	/// once a frame of the logic
	void look( Watch& w )
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		Coord3D middle;
		middle.zero();
		Int n = 0;
		Bool leaving = TRUE;
		for (Flier& f : w.fliers)
		{
			if (f.gone)
				continue;
			const Object *obj = TheGameLogic->findObjectByID(f.id);
			if (!alive(obj))
			{
				f.gone = TRUE;
				continue;
			}
			const Coord3D at = *obj->getPosition();
			f.speed += (flat(at, f.at) - f.speed) * (f.speed == 0.0f ? 1.0f : 0.1f);
			f.at = at;
			const Real away = flat(at, w.at);
			f.least = min(f.least, away);
			w.there = w.there || away < min(w.radius, 200.0f) + NEAR_BY;
			// it has been there and turns away, or it hangs there and stays
			leaving = leaving && w.there && (away > f.least + 60.0f || (away < w.radius + NEAR_BY && obj->isKindOf(KINDOF_AIRCRAFT) && f.speed < 0.3f && obj->isSelectable()));
			middle.x += at.x;
			middle.y += at.y;
			++n;
		}
		if (n > 0)
		{
			middle.x /= n;
			middle.y /= n;
			if (w.track.empty() || flat(w.track.back(), middle) > TRACK_STEP)
				w.track.push_back(middle);
			if (w.track.size() > TRACK)
				w.track.erase(w.track.begin());
		}
		else if (!w.track.empty() && now % 3 == 0)
			w.track.erase(w.track.begin());
		if (!w.over && (n == 0 || leaving || now > w.begun + 150 * SECOND) && now > w.begun + SECOND)
			w.over = now;
	}

	GameFont *fontOf( const char *name, Real size )
	{
		GameFont *f = TheFontLibrary->getFont(AsciiString(name), max(7, (Int)(size * 0.75f * UAHud_barScale() + 0.5f)), FALSE);
		return f ? f : TheFontLibrary->getFont(AsciiString("Arial"), max(7, (Int)(size * 0.75f * UAHud_barScale() + 0.5f)), FALSE);
	}

	void write( Int slot, const char *name, const UnicodeString& t, Real size, Int x, Int y, Int wide, Color colour )
	{
		if (!s_text[slot])
			s_text[slot] = TheDisplayStringManager->newDisplayString();
		DisplayString *s = s_text[slot];
		if (s->getText().compare(t) != 0)
			s->setText(t);
		// a long name gets smaller letters
		for (Real px = size; ; px -= 1.0f)
		{
			GameFont *f = fontOf(name, px);
			if (f && s->getFont() != f)
				s->setFont(f);
			if (s->getWidth() <= wide || px <= size * 0.6f)
				break;
		}
		s->draw(x, y, colour, GameMakeColor(0, 0, 0, 200));
	}

	IRegion2D rowAt( const IRegion2D& r, Int row, Int rows )
	{
		IRegion2D out = r;
		const Real step = ROW_STEP * UAHud_barScale();
		out.hi.y = r.hi.y - (Int)((rows - 1 - row) * step);
		out.lo.y = out.hi.y - (Int)(ROW_HIGH * UAHud_barScale());
		return out;
	}

	Int first() { return max(0, (Int)s_watches.size() - MOST); }

	void go( Int which, Bool follow )
	{
		const Watch& w = s_watches[which];
		const Flier *f = lead(w);
		const Coord3D to = f && !w.over ? f->at : w.at;
		s_follow = -1;
		s_led = INVALID_ID;
		if (!TheTacticalView->userLookAt(&to) || !follow || !f || w.over)
			return;
		s_follow = which;
		s_led = f->id;
		TheTacticalView->userSetCameraLock(f->id);
	}

	/// the camera goes on with the next one when its flier is gone, until the player moves the camera himself
	void follow()
	{
		if (s_follow < 0)
			return;
		const Watch& w = s_watches[s_follow];
		const auto led = std::find_if(w.fliers.begin(), w.fliers.end(), []( const Flier& f ) { return f.id == s_led; });
		const Bool here = led != w.fliers.end() && !led->gone && TheGameLogic->findObjectByID(s_led);
		if (here && TheTacticalView->getCameraLock() != s_led)
		{
			s_follow = -1;
			return;
		}
		const Flier *f = here && !w.over ? nullptr : lead(w);
		if (here && !w.over)
			return;
		if (f && !w.over)
		{
			s_led = f->id;
			TheTacticalView->userSetCameraLock(s_led);
			return;
		}
		if (TheTacticalView->getCameraLock() == s_led)
			TheTacticalView->userSetCameraLock(INVALID_ID);
		s_follow = -1;
	}
}

//-------------------------------------------------------------------------------------------------
void UAWatch_begin( const Player *player )
{
	s_from = mine(player) && UAHud_side(player) != 0 ? TheGameLogic->getObjectIDCounter() : INVALID_ID;
}

void UAWatch_end( const Player *player, Int good, const SpecialPowerTemplate *power, const Coord3D& at )
{
	const ObjectID from = s_from;
	s_from = INVALID_ID;
	if (from == INVALID_ID || !mine(player) || TheGameLogic->getObjectIDCounter() == from)
		return;
	Watch w;
	w.good = good;
	w.at = at;
	w.begun = TheGameLogic->getFrame();
	w.radius = max(40.0f, UAStrong_is(good) ? UAStrong_radius(good) : UAOrder_is(good) ? UAOrder_radius(good)
		: UALevels_is(good) ? UACards_radius(good - UALEVELS_USE, UALevels_grade(player, good - UALEVELS_USE)) : power ? power->getRadiusCursorRadius() : 0.0f);
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (obj->getID() >= from && obj->getControllingPlayer() == player && alive(obj) && isFlier(obj))
		{
			Flier f;
			f.id = obj->getID();
			f.at = *obj->getPosition();
			w.fliers.push_back(f);
		}
	if (w.fliers.empty())
		return;
	std::sort(w.fliers.begin(), w.fliers.end(), []( const Flier& a, const Flier& b ) { return a.id < b.id; });
	w.name = nameOf(good, power);
	s_watches.push_back(w);
}

void UAWatch_join( const Object *flier, const Coord3D& at )
{
	if (!flier || !mine(flier->getControllingPlayer()))
		return;
	Flier f;
	f.id = flier->getID();
	f.at = *flier->getPosition();
	for (Watch& w : s_watches)
		if (!w.over && w.good == -2 && flat(w.at, at) < 1.0f)
		{
			w.fliers.push_back(f);
			return;
		}
	Watch w;
	w.good = -2;
	w.name = UnicodeString(UA_T(L"\u0420\u0456\u0439", L"Swarm"));
	w.at = at;
	w.radius = 250.0f;
	w.begun = TheGameLogic->getFrame();
	w.fliers.push_back(f);
	s_watches.push_back(w);
}

void UAWatch_jammed( const Object *flier )
{
	UAReport_jammed(flier);
	for (Watch& w : s_watches)
		for (Flier& f : w.fliers)
			if (flier && f.id == flier->getID())
				f.jammed = TRUE;
}

void UAWatch_hit( const Object *victim, const Object *damager, const DamageInfoInput& in, Real lost, Bool dead )
{
	UAReport_hit(victim, damager, in, lost, dead);
	if (s_watches.empty() || !victim)
		return;
	// one of the fliers itself
	if (mine(victim->getControllingPlayer()))
	{
		for (Watch& w : s_watches)
			for (Flier& f : w.fliers)
				if (dead && f.id == victim->getID() && !in.m_kill && in.m_sourceID != f.id)
					f.shot = TRUE;
		return;
	}
	const Player *me = ThePlayerList->getLocalPlayer();
	if (lost <= 0.0f || UAHud_sideOfObject(victim) != 3 - UAHud_side(me) || victim->isKindOf(KINDOF_PROJECTILE))
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	Watch *best = nullptr;
	for (Watch& w : s_watches)
		for (Flier& f : w.fliers)
			if (f.id == in.m_sourceID || (damager && f.id == damager->getProducerID()))
			{
				if (f.id == in.m_sourceID && !(damager && damager->isKindOf(KINDOF_AIRCRAFT) && !damager->isKindOf(KINDOF_DRONE) && !isRaid(w)))
					f.hit = !f.jammed;
				best = &w;
			}
	// a bomb whose aircraft is not known: it belongs to the player and falls where he has called it
	if (!best && (damager ? mine(damager->getControllingPlayer()) && (damager->isKindOf(KINDOF_PROJECTILE) || !damager->isSelectable()) : (in.m_sourcePlayerMask & me->getPlayerMask()) != 0))
		for (Watch& w : s_watches)
			if (w.there && !isRaid(w) && (!w.over || now < w.over + FALLOUT) && flat(*victim->getPosition(), w.at) < 1.3f * w.radius + 60.0f)
				best = &w;
	if (!best)
		return;
	const auto note = [victim]( std::vector<ObjectID>& list )
	{
		if (std::find(list.begin(), list.end(), victim->getID()) == list.end())
			list.push_back(victim->getID());
	};
	note(best->hurt);
	if (dead)
		note(best->dead);
}

//-------------------------------------------------------------------------------------------------
void UAWatch_update()
{
	if (!TheGameLogic || !TheTacticalView)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < s_frame || !TheGameLogic->isInGame())					// another match
	{
		s_watches.clear();
		s_follow = -1;
	}
	if (now != s_frame)
		for (Watch& w : s_watches)
			look(w);
	s_frame = now;
	for (size_t i = 0; i < s_watches.size(); )
		if (s_watches[i].over && now > s_watches[i].over + SHOWN)
			drop(i);
		else
			++i;
	follow();
	s_dots.clear();
	for (const Watch& w : s_watches)
	{
		if (w.over)
			continue;
		s_dots.push_back(UAWatchDot{ w.at, TRUE });
		for (const Flier& f : w.fliers)
			if (!f.gone)
				s_dots.push_back(UAWatchDot{ f.at, FALSE });
	}
}

const std::vector<UAWatchDot>& UAWatch_dots() { return s_dots; }

Bool UAWatch_size( Real *wide, Real *high )
{
	const Int rows = min((Int)s_watches.size(), MOST);
	*wide = ROW_WIDE;
	*high = (rows - 1) * ROW_STEP + ROW_HIGH;
	return rows > 0;
}

void UAWatch_draw( const IRegion2D& r )
{
	const Real k = UAHud_barScale();
	const Int rows = min((Int)s_watches.size(), MOST), from = first();
	const Color amber = GameMakeColor(242, 181, 58, 255), light = GameMakeColor(239, 236, 226, 255), grey = GameMakeColor(178, 182, 164, 255), green = GameMakeColor(142, 210, 98, 255), red = GameMakeColor(232, 116, 92, 255);
	for (Int i = 0; i < rows; ++i)
	{
		const Watch& w = s_watches[from + i];
		const IRegion2D a = rowAt(r, i, rows);
		const Bool over = TheMouse && TheMouse->getMouseStatus()->pos.x >= a.lo.x && TheMouse->getMouseStatus()->pos.x < a.hi.x && TheMouse->getMouseStatus()->pos.y >= a.lo.y && TheMouse->getMouseStatus()->pos.y < a.hi.y;
		const Int high = a.hi.y - a.lo.y, bar = max(3, (Int)(5 * k)), pad = (Int)(12 * k), wide = a.hi.x - a.lo.x;
		const Bool good = !w.hurt.empty() || flying(w) > 0;
		TheDisplay->drawFillRect(a.lo.x, a.lo.y, wide, high, over ? GameMakeColor(30, 36, 22, 236) : GameMakeColor(10, 14, 8, 224));
		TheDisplay->drawOpenRect(a.lo.x, a.lo.y, wide, high, max(1.0f, k), s_follow == from + i || over ? amber : GameMakeColor(86, 98, 74, 255));
		TheDisplay->drawFillRect(a.lo.x, a.lo.y, bar, high, !w.over ? amber : good ? green : red);
		UnicodeString state, more;
		words(w, &state, &more);
		const Int x = a.lo.x + bar + pad, room = wide - bar - 2 * pad;
		if (more.isEmpty())
			write(TXT_NAME + i, "UAInterBold", w.name, 18.0f, x, a.lo.y + (Int)(7 * k), room, amber);
		else
		{
			// the name at the left, what went wrong at the right of the same line
			write(TXT_NAME + i, "UAInterBold", w.name, 18.0f, x, a.lo.y + (Int)(7 * k), room / 2, amber);
			const Int used = s_text[TXT_NAME + i]->getWidth() + (Int)(12 * k);
			write(TXT_MORE + i, "UAInterBold", more, 15.0f, x + used, a.lo.y + (Int)(9 * k), room - used, red);
		}
		write(TXT_STATE + i, "UAInterBold", state, 20.0f, x, a.lo.y + (Int)(28 * k), room, w.over ? (good ? green : grey) : light);
	}
	UAHud_hint(r, UnicodeString(UA_T(L"\u041d\u0430\u0442\u0438\u0441\u043d\u0438, \u0449\u043e\u0431 \u043f\u043e\u0434\u0438\u0432\u0438\u0442\u0438\u0441\u044c\n\u041f\u043e\u0434\u0432\u0456\u0439\u043d\u0438\u0439 \u043d\u0430\u0442\u0438\u0441\u043a: \u043a\u0430\u043c\u0435\u0440\u0430 \u043b\u0435\u0442\u0438\u0442\u044c \u0437\u0430 \u043d\u0438\u043c\u0438",
		L"Click to have a look\nDouble click: the camera flies with them")));
}

static void clicked( Int which )
{
	const UnsignedInt ms = timeGetTime();
	const Bool twice = s_clickedRow == which && ms - s_clicked < 500;		// windows are not told of double clicks
	s_clicked = ms;
	s_clickedRow = which;
	go(which, twice);
}

void UAWatch_click( const IRegion2D& r, const ICoord2D& mouse )
{
	const Int rows = min((Int)s_watches.size(), MOST);
	for (Int i = 0; i < rows; ++i)
	{
		const IRegion2D a = rowAt(r, i, rows);
		if (mouse.x >= a.lo.x && mouse.x < a.hi.x && mouse.y >= a.lo.y && mouse.y < a.hi.y)
		{
			clicked(first() + i);
			return;
		}
	}
}

Bool UAWatch_clickGood( Int good )
{
	for (Int i = (Int)s_watches.size() - 1; i >= 0; --i)
		if (s_watches[i].good == good && !s_watches[i].over)
		{
			clicked(i);
			return TRUE;
		}
	return FALSE;
}

void UAWatch_lines( std::vector<UABorderLine>& lines )
{
	const Int POINTS = 64;
	const auto point = []( Real x, Real y ) { const UABorderLine::Point p = { x, y, UARange_ground(x, y) }; return p; };
	for (const Watch& w : s_watches)
	{
		if (!w.over)
		{
			// a broken ring that turns slowly, unlike the whole ring of a superweapon
			UABorderLine ring;
			ring.colour = UABorderLine::TIGHT;
			ring.dashed = true;
			ring.strong = 0.9f;
			const Real r = min(w.radius, 200.0f);
			for (Int i = 0; i < POINTS; ++i)
			{
				const Real a = 2.0f * PI * i / POINTS;
				ring.at.push_back(point(w.at.x + r * cosf(a), w.at.y + r * sinf(a)));
			}
			lines.push_back(ring);
			for (Int i = 0; i < 4; ++i)						// a cross in the middle
			{
				const Real a = 0.5f * PI * i, c = cosf(a), s = sinf(a);
				UABorderLine arm;
				arm.closed = false;
				arm.colour = UABorderLine::TIGHT;
				for (Int j = 0; j < 4; ++j)
					arm.at.push_back(point(w.at.x + c * (8.0f + 6.0f * j), w.at.y + s * (8.0f + 6.0f * j)));
				lines.push_back(arm);
			}
		}
		// the way they have come, weaker towards its end
		for (size_t i = 1; i + 1 < w.track.size(); i += 2)
		{
			UABorderLine piece;
			piece.closed = false;
			piece.colour = UABorderLine::TIGHT;
			piece.strong = 0.75f * i / w.track.size();
			for (size_t j = i - 1; j <= i + 1; ++j)
				piece.at.push_back(point(w.track[j].x, w.track[j].y));
			lines.push_back(piece);
		}
	}
}

void UAWatch_drawMarks()
{
	const Real k = UAHud_scale();
	const Int half = max(5, (Int)(9 * k)), wide = TheDisplay->getWidth(), low = UAHud_rightTop();
	const Color dark = GameMakeColor(10, 12, 10, 210), amber = GameMakeColor(255, 208, 70, 255);
	for (const Watch& w : s_watches)
		for (const Flier& f : w.fliers)
		{
			const Object *obj = f.gone || w.over ? nullptr : TheGameLogic->findObjectByID(f.id);
			if (!obj)
				continue;
			Coord3D at = *obj->getPosition();
			if (const Drawable *seen = obj->getDrawable())
			{
				const Coord3D shift = seen->uaShift();
				at.x += shift.x; at.y += shift.y; at.z += shift.z;
			}
			at.z += 12.0f + min(30.0f, obj->getGeometryInfo().getMaxHeightAbovePosition());
			ICoord2D s;
			if (TheTacticalView->worldToScreenTriReturn(&at, &s) != View::WTS_INSIDE_FRUSTUM || s.x < half || s.x > wide - half || s.y > low)
				continue;
			// a small angle that points at it
			const Int y = s.y - (Int)(4 * k);
			for (Int pass = 0; pass < 2; ++pass)
			{
				const Real thick = (pass ? 3.0f : 6.0f) * max(1.0f, k);
				TheDisplay->drawLine(s.x - half, y - half, s.x, y, thick, pass ? amber : dark);
				TheDisplay->drawLine(s.x, y, s.x + half, y - half, thick, pass ? amber : dark);
			}
		}
}

void UAWatch_print()
{
	for (const Watch& w : s_watches)
	{
		UnicodeString state, more;
		words(w, &state, &more);
		AsciiString name, a, b;
		name.translate(w.name);
		Int hit = 0, jammed = 0, shot = 0;
		for (const Flier& f : w.fliers)
		{
			hit += f.hit;
			jammed += f.jammed;
			shot += f.shot;
		}
		fprintf(stderr, "[SELFTEST] WATCH good %d: %d of %d in the air, %d s, there %d, over %d, hit %d, jammed %d, shot %d, hurt %d, dead %d, camera %d\n", w.good, flying(w), (Int)w.fliers.size(), secondsLeft(w), (Int)w.there,
			(Int)w.over, hit, jammed, shot, (Int)w.hurt.size(), (Int)w.dead.size(), s_follow);
	}
}
