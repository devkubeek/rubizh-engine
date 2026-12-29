// UA build, Rubizh map: the video report of a strike, see UAReport.h.
//
// The time is counted in frames of the match, so a paused match stops the report as well. At most one new picture for each of them is drawn:
// thirty in a second, as such cameras have, and the second view of the world costs nothing in the pictures between.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <map>
#include <math.h>
#include <string.h>
#include <vector>

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/Mouse.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UAReport.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UAWeather.h"
#include "GameClient/View.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"

UAReportDraw g_uaReportDraw = nullptr;

namespace
{
	const Real STEP = 1.0f / LOGICFRAMES_PER_SECOND;
	const Real BEFORE = 1.9f, PREPARE = 4.0f;		///< seconds to the target: the window opens, the land gets ready
	const Real FREEZE = 0.10f, CUT = 0.55f, RESULT = 2.0f, LOST = 1.1f, OPEN = 0.14f, CLOSE = 0.14f;
	const Real PAUSE = 18.0f, PAUSE_MEN = 40.0f, PAUSE_CLOSED = 30.0f;		///< seconds after a report
	const Real DEAR = 1200.0f;									///< a friend's strike is shown from this price on
	const Real WIDE = 416.0f, HIGH = 312.0f;		///< 4 to 3, as the cameras of these drones
	const Real METRES = 0.28f;									///< of a unit of the map

	enum Phase { NONE, AIM, LIVE, SEVERED, AFTER, GONE };
	enum Fate { FLIES, HIT, KILLED, JAMMED, SHOT, MISSED };

	struct Flight
	{
		ObjectID drone, target;
		Coord3D at;
		Real speed;							///< units a frame, smoothed
		UnsignedInt when;							///< the frame of "at"
	};
	std::vector<Flight> s_flights;

	Phase s_phase = NONE;
	Fate s_fate = FLIES;
	ObjectID s_drone = INVALID_ID, s_target = INVALID_ID;	///< the target may become another victim of the blast, see UAReport_hit
	ObjectID s_aim = INVALID_ID;				///< what the drone was sent at
	Bool s_aimSeen = FALSE;							///< s_seen of it
	Coord3D s_eye, s_way, s_place;			///< camera, where it looks (length 1), the target
	Real s_speed, s_roll, s_near, s_radius, s_left;	///< units a second; radians; units to the target; size of the target; seconds to it
	Real s_lost, s_health;											///< of the target
	Real s_worth = 0.0f;
	Real s_since = 0.0f;												///< seconds in this phase
	Real s_rest = 0.0f, s_restMen = 0.0f;				///< seconds until the next report may come
	Bool s_men = FALSE;
	UnicodeString s_name;
	Bool s_seen = FALSE;									///< the target has been in sight of the player since the window is open
	UnsignedInt s_frame = 0;
	Bool s_fresh = FALSE;												///< a picture is wanted for this frame of the match
	Bool s_closing = FALSE;

	IRegion2D s_window = {};

	enum { TXT_HEAD, TXT_LEFT, TXT_MIDDLE, TXT_RIGHT, TXT_BIG, TXT_NAME, TXT_COUNT };
	DisplayString *s_text[TXT_COUNT] = {};

	Real flat( const Coord3D& a, const Coord3D& b ) { return sqrtf(sqr(a.x - b.x) + sqr(a.y - b.y)); }
	Bool alive( const Object *obj ) { return obj && !obj->isEffectivelyDead() && !obj->isDestroyed(); }
	Real mix( Real a, Real b, Real k ) { return a + (b - a) * k; }
	Real clamp01( Real x ) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }

	/// drones that strike once and are gone
	Bool isOneWay( const ThingTemplate *kind )
	{
		static const char *const NAMES[] = { "UA_FpvDrone", "UA_FpvPilotDrone", "UA_DrnFPV", "RF_FpvDrone", "IN_FpvDrone", "CN_SwarmDrone", "CN_AtlasDrone", "RF_Lancet", "IN_Ababil", "IL_Harop", "KP_Target", "NT_Hornet" };
		static std::map<const ThingTemplate *, Bool> s_known;
		static const void *s_store = nullptr;
		if (s_store != TheThingFactory)
			s_known.clear();
		s_store = TheThingFactory;
		const auto found = s_known.find(kind);
		if (found != s_known.end())
			return found->second;
		const Bool yes = std::any_of(std::begin(NAMES), std::end(NAMES), [kind]( const char *name ) { return strcmp(kind->getName().str(), name) == 0; });
		s_known[kind] = yes;
		return yes;
	}

	const Object *targetOf( const Object *drone )
	{
		const AIUpdateInterface *ai = drone->getAIUpdateInterface();
		if (!ai)
			return nullptr;
		const Object *victim = ai->getCurrentVictim();
		if (!victim)
			victim = const_cast<AIUpdateInterface *>(ai)->getGoalObject();
		return alive(victim) && victim != drone ? victim : nullptr;
	}

	Bool inSight( const Object *obj )
	{
		return obj && obj->getShroudedStatus(ThePlayerList->getLocalPlayer()->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR;
	}

	/// how much the player wants to see it, 0 = not at all
	Real worthOf( const Object *drone, const Object *target )
	{
		const Player *const me = ThePlayerList->getLocalPlayer(), *const owner = drone->getControllingPlayer();
		const Int side = UAHud_side(me);
		if (!owner || side == 0 || UAHud_side(owner) != side || UAHud_sideOfObject(target) == side || target->isKindOf(KINDOF_PROJECTILE))
			return 0.0f;
		if (owner != me && !inSight(target))		// where his own drone goes he knows, the picture and the name keep to the fog of war all the same
			return 0.0f;
		Real worth = max(150.0f, (Real)target->getTemplate()->friend_getBuildCost());
		if (target->isKindOf(KINDOF_INFANTRY))
			worth = min(100.0f, 0.1f * worth);
		if (owner == me)
			return worth * 1.3f;
		return worth >= DEAR ? worth : 0.0f;
	}

	Bool allowed( Real worth )
	{
		if (worth <= 0.0f)
			return FALSE;
		if (worth <= 130.0f)
			return s_restMen <= 0.0f && s_rest <= 0.0f;
		return s_rest <= 0.0f || (worth > 2.0f * s_worth && s_rest < 3.0f);
	}

	void go( Phase phase )
	{
		s_phase = phase;
		s_since = 0.0f;
		s_closing = FALSE;
	}

	void end( Real rest )
	{
		s_rest = rest;
		if (s_men)
			s_restMen = max(rest, PAUSE_MEN);
		s_drone = s_target = INVALID_ID;
		go(NONE);
	}

	/// all drones of this side that go for a target; not in every frame, there are many things in a match
	void gather()
	{
		const std::vector<Flight> before = s_flights;
		s_flights.clear();
		const Int side = UAHud_side(ThePlayerList->getLocalPlayer());
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!isOneWay(obj->getTemplate()) || !alive(obj) || UAHud_side(obj->getControllingPlayer()) != side)
				continue;
			const Object *target = targetOf(obj);
			if (!target)
				continue;
			Flight f = { obj->getID(), target->getID(), *obj->getPosition(), 0.0f, TheGameLogic->getFrame() };
			for (const Flight& b : before)
				if (b.drone == f.drone)
				{
					f.speed = b.speed;
					f.at = b.at;
					f.when = b.when;
				}
			s_flights.push_back(f);
		}
	}

	/// seconds until it is there, -1 = it does not come nearer
	Real secondsOf( const Flight& f, const Object *drone, const Object *target )
	{
		if (f.speed < 0.6f)
			return -1.0f;
		return max(0.0f, flat(*drone->getPosition(), *target->getPosition()) - 0.6f * target->getGeometryInfo().getMajorRadius()) / f.speed * STEP;
	}

	/// the camera keeps above the drone while the target is far
	Real lift( Real away ) { return 16.0f * clamp01((away - 25.0f) / 130.0f); }

	void choose()
	{
		Real best = 0.0f;
		const Flight *chosen = nullptr;
		Real left = 0.0f;
		for (Flight& f : s_flights)
		{
			const Object *drone = TheGameLogic->findObjectByID(f.drone), *target = TheGameLogic->findObjectByID(f.target);
			if (!alive(drone) || !alive(target))
				continue;
			// a slow computer draws one picture for several frames of the match
			const UnsignedInt now = TheGameLogic->getFrame();
			if (now > f.when)
			{
				const Real way = flat(*drone->getPosition(), f.at) / (now - f.when);
				f.speed += (way - f.speed) * (f.speed == 0.0f ? 1.0f : 0.3f);
				f.at = *drone->getPosition();
				f.when = now;
			}
			if (s_phase != NONE && s_phase != AIM)
				continue;
			const Real t = secondsOf(f, drone, target);
			if (t < 1.0f || t > PREPARE)
				continue;
			Real worth = worthOf(drone, target);
			if (f.drone == s_drone)
				worth *= 1.5f;							// no change of mind for a little more
			if (worth > best && allowed(worth))
			{
				best = worth;
				chosen = &f;
				left = t;
			}
		}
		if (!chosen)
		{
			if (s_phase == AIM)
				go(NONE), s_drone = s_target = INVALID_ID;
			return;
		}
		if (s_drone != chosen->drone)
		{
			s_drone = chosen->drone;
			go(AIM);
		}
		s_target = s_aim = chosen->target;
		const Object *target = TheGameLogic->findObjectByID(s_target);
		s_place = *target->getPosition();
		s_men = target->isKindOf(KINDOF_INFANTRY);
		s_left = left;
		if (left <= BEFORE && s_since > 0.25f)
		{
			const Object *drone = TheGameLogic->findObjectByID(s_drone);
			s_worth = best;
			s_fate = FLIES;
			s_lost = 0.0f;
			s_health = target->getBodyModule() ? max(1.0f, target->getBodyModule()->getMaxHealth()) : 1.0f;
			s_name = target->getTemplate()->getDisplayName();
			s_seen = inSight(target);
			s_radius = target->getGeometryInfo().getBoundingSphereRadius();
			s_speed = chosen->speed / STEP;
			s_eye = *drone->getPosition();
			s_eye.z += lift(flat(s_eye, s_place));
			s_way = s_place;
			s_way.sub(s_eye);
			s_way.normalize();
			s_roll = 0.0f;
			go(LIVE);
			if (UASelfTest_on())
				fprintf(stderr, "[REPORT] frame %u: %s of %s goes for %s, %.1f s left, worth %.0f\n", TheGameLogic->getFrame(), drone->getTemplate()->getName().str(),
					drone->getControllingPlayer() == ThePlayerList->getLocalPlayer() ? "the player" : "a friend", target->getTemplate()->getName().str(), left, best);
		}
	}

	/// the camera under the nose of the drone, once a frame of the match
	void fly()
	{
		const Object *drone = TheGameLogic->findObjectByID(s_drone), *target = TheGameLogic->findObjectByID(s_target);
		if (alive(target))
		{
			s_place = *target->getPosition();
			s_place.z += 0.35f * target->getGeometryInfo().getMaxHeightAbovePosition();
			s_seen = s_seen || inSight(target);
		}
		if (!alive(drone) || s_fate != FLIES)
		{
			if (s_fate == FLIES)
				s_fate = s_near < 45.0f + s_radius ? MISSED : SHOT;
			go(SEVERED);
			if (UASelfTest_on())
				fprintf(stderr, "[REPORT] frame %u: the drone is gone, fate %d, lost %.0f of %.0f\n", TheGameLogic->getFrame(), (Int)s_fate, s_lost, s_health);
			return;
		}
		// a little above the drone while the target is far: over the bushes and the crowns
		Coord3D at = *drone->getPosition();
		at.z += lift(flat(at, s_place));
		for (const Flight& f : s_flights)
			if (f.drone == s_drone)
				s_speed = mix(s_speed, f.speed / STEP, 0.2f);
		Coord3D way = s_place;
		way.sub(at);
		s_near = way.length();
		if (s_near > 1.0f)
			way.scale(1.0f / s_near);
		// it looks at the target, the hand of the pilot comes a little late; a turn leans the picture
		const Real late = 0.35f, turn = s_way.x * way.y - s_way.y * way.x;
		s_way.x = mix(s_way.x, way.x, late); s_way.y = mix(s_way.y, way.y, late); s_way.z = mix(s_way.z, way.z, late);
		s_way.normalize();
		s_roll = mix(s_roll, max(-0.6f, min(0.6f, turn * 6.0f)), 0.25f);
		s_eye = at;
		if (s_since > BEFORE + 3.0f)					// it circles or has lost its way
			end(PAUSE);
	}

	void step()
	{
		s_rest = max(0.0f, s_rest - STEP);
		s_restMen = max(0.0f, s_restMen - STEP);
		s_since += STEP;
		s_fresh = TRUE;
		static UnsignedInt s_gathered = 0;
		const UnsignedInt fifth = TheGameLogic->getFrame() / 5;
		if (fifth != s_gathered)
			gather();
		s_gathered = fifth;
		choose();
		switch (s_phase)
		{
			case LIVE:
				fly();
				break;
			case SEVERED:
				if (s_since >= FREEZE + CUT)
					go(s_fate == HIT || s_fate == KILLED ? AFTER : GONE);
				break;
			case AFTER:
			{
				const Object *target = TheGameLogic->findObjectByID(s_target);
				if (target && !target->isDestroyed())
					s_place = *target->getPosition();
				if (s_since >= RESULT)
					end(PAUSE);
				break;
			}
			case GONE:
				if (s_since >= LOST)
					end(PAUSE);
				break;
			default:
				break;
		}
	}

	Bool shown() { return s_phase >= LIVE; }

	/// it opens and closes as an old screen does
	Real opened()
	{
		if (s_phase == LIVE)
			return clamp01((s_since + STEP) / OPEN);
		const Real left = s_phase == AFTER ? RESULT - s_since : s_phase == GONE ? LOST - s_since : 1.0f;
		return clamp01(left / CLOSE);
	}

	// ---- the window
	GameFont *fontOf( const char *name, Real size )
	{
		const Int points = max(7, (Int)(size * 0.75f * UAHud_barScale() + 0.5f));
		GameFont *f = TheFontLibrary->getFont(AsciiString(name), points, FALSE);
		return f ? f : TheFontLibrary->getFont(AsciiString("Arial"), points, FALSE);
	}

	/// side: -1 begins at x, 0 its middle is there, 1 ends there. Returns how wide it is
	Int write( Int slot, const char *name, const UnicodeString& t, Real size, Int x, Int y, Int wide, Int side, Color colour )
	{
		if (!s_text[slot])
			s_text[slot] = TheDisplayStringManager->newDisplayString();
		DisplayString *s = s_text[slot];
		if (s->getText().compare(t) != 0)
			s->setText(t);
		for (Real px = size; ; px -= 1.0f)
		{
			GameFont *f = fontOf(name, px);
			if (f && s->getFont() != f)
				s->setFont(f);
			if (s->getWidth() <= wide || px <= size * 0.6f)
				break;
		}
		const Int w = s->getWidth();
		s->draw(side < 0 ? x : side > 0 ? x - w : x - w / 2, y, colour, GameMakeColor(0, 0, 0, 220));
		return w;
	}

	IRegion2D crossOf( const IRegion2D& r )
	{
		const Int side = (Int)(26 * UAHud_barScale());
		const IRegion2D out = { { r.hi.x - side, r.lo.y }, { r.hi.x, r.lo.y + side } };
		return out;
	}

	Bool in( const IRegion2D& r, const ICoord2D& p ) { return p.x >= r.lo.x && p.x < r.hi.x && p.y >= r.lo.y && p.y < r.hi.y; }

	void corners( const IRegion2D& r, Int arm, Real thick, Color c )
	{
		for (Int i = 0; i < 4; ++i)
		{
			const Int x = i & 1 ? r.hi.x : r.lo.x, y = i & 2 ? r.hi.y : r.lo.y, dx = i & 1 ? -arm : arm, dy = i & 2 ? -arm : arm;
			TheDisplay->drawLine(x, y, x + dx, y, thick, c);
			TheDisplay->drawLine(x, y, x, y + dy, thick, c);
		}
	}

	UnicodeString nameNow() { return s_seen ? s_name : UnicodeString(UA_T(L"\u0426\u0456\u043b\u044c", L"Target")); }

	/// what the drone writes over its picture
	void drawFlight( const IRegion2D& r, Real k )
	{
		const Color white = GameMakeColor(236, 240, 228, 235), red = GameMakeColor(255, 74, 58, 255), amber = GameMakeColor(255, 206, 110, 255);
		const Int pad = (Int)(10 * k), x = (r.lo.x + r.hi.x) / 2, y = (r.lo.y + r.hi.y) / 2, wide = r.hi.x - r.lo.x;
		const Real line = max(1.0f, 1.5f * k);
		// the cross in the middle, and the angle round the target that closes
		const Int gap = (Int)(7 * k), arm = (Int)(16 * k);
		for (Int i = 0; i < 4; ++i)
		{
			const Int dx = i == 0 ? 1 : i == 1 ? -1 : 0, dy = i == 2 ? 1 : i == 3 ? -1 : 0;
			TheDisplay->drawLine(x + dx * gap, y + dy * gap, x + dx * arm, y + dy * arm, line, white);
		}
		const Int half = (Int)((34.0f + 0.25f * min(200.0f, s_near)) * k);
		const IRegion2D box = { { x - half, y - half * 3 / 4 }, { x + half, y + half * 3 / 4 } };
		corners(box, (Int)(12 * k), line, s_near < 90.0f ? red : amber);
		// recording, and whom it goes for
		const Int dot = max(4, (Int)(8 * k));
		if ((Int)(s_since * 3.0f) % 2 == 0)
			TheDisplay->drawFillRect(r.lo.x + pad, r.lo.y + pad + (Int)(4 * k), dot, dot, red);
		write(TXT_HEAD, "UAInterBold", nameNow(), 16.0f, r.lo.x + pad + dot + (Int)(7 * k), r.lo.y + (Int)(7 * k), wide - 2 * pad - dot - (Int)(34 * k), -1, white);
		UnicodeString t;
		const Int low = r.hi.y - (Int)(27 * k);
		const Real ground = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(s_eye.x, s_eye.y) : 0.0f;
		t.format(UA_T(L"\u0412\u0418\u0421 %d \u043c", L"ALT %d m"), max(1, (Int)((s_eye.z - ground) * METRES + 0.5f)));
		write(TXT_LEFT, "UANumber", t, 15.0f, r.lo.x + pad, low, wide / 3, -1, white);
		t.format(UA_T(L"%d \u043c", L"%d m"), max(0, (Int)(s_near * METRES + 0.5f)));
		write(TXT_MIDDLE, "UANumber", t, 21.0f, x, low - (Int)(5 * k), wide / 3, 0, s_near < 90.0f ? red : amber);
		t.format(UA_T(L"%d \u043a\u043c/\u0433\u043e\u0434", L"%d km/h"), (Int)(s_speed * METRES * 3.6f + 0.5f));
		write(TXT_RIGHT, "UANumber", t, 15.0f, r.hi.x - pad, low, wide / 3, 1, white);
	}

	/// a strip across the lower edge with what came of it
	void drawWords( const IRegion2D& r, Real k, const UnicodeString& name, const UnicodeString& words, Color colour )
	{
		const Int high = (Int)(50 * k), pad = (Int)(12 * k), top = r.hi.y - high, bar = max(3, (Int)(5 * k)), wide = r.hi.x - r.lo.x;
		TheDisplay->drawFillRect(r.lo.x, top, wide, high, GameMakeColor(8, 11, 7, 205));
		TheDisplay->drawFillRect(r.lo.x, top, bar, high, colour);
		write(TXT_NAME, "UAInterBold", name, 16.0f, r.lo.x + bar + pad, top + (Int)(5 * k), wide - bar - 2 * pad, -1, GameMakeColor(236, 240, 228, 255));
		write(TXT_BIG, "UAOswald", words, 21.0f, r.lo.x + bar + pad, top + (Int)(23 * k), wide - bar - 2 * pad, -1, colour);
	}
}

//-------------------------------------------------------------------------------------------------
void UAReport_forget()
{
	s_flights.clear();
	s_drone = s_target = INVALID_ID;
	s_phase = NONE;
	s_rest = s_restMen = s_worth = 0.0f;
	s_frame = 0;
}

void UAReport_update()
{
	if (!TheGameLogic || !TheTacticalView || !ThePlayerList)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Player *me = ThePlayerList->getLocalPlayer();
	if (now < s_frame || !TheGameLogic->isInGame() || !UALook_on(UALOOK_REPORT) || !g_uaReportDraw || !UAWeather_active() || UAHud_side(me) == 0)
	{
		if (s_phase != NONE || now < s_frame)
			UAReport_forget();
		s_frame = now;
		return;
	}
	if (now == s_frame)
		return;
	// what was missed while the pictures were slower than the match is made up for, but not a long wait
	for (UnsignedInt i = now - s_frame > 60 ? now - 1 : s_frame; i < now; ++i)
		step();
	s_frame = now;
}

void UAReport_setPlace( const IRegion2D& r ) { s_window = r; }

Bool UAReport_place( IRegion2D *out )
{
	*out = s_window;
	return shown() && s_window.hi.x > s_window.lo.x;
}

Bool UAReport_ground( Coord3D *middle )
{
	if (s_phase == NONE)
		return FALSE;
	*middle = s_place;
	return TRUE;
}

Bool UAReport_shot( UAReportShot *shot )
{
	if (!shown() || !s_fresh)
		return FALSE;
	s_fresh = FALSE;
	const Real t = s_frame * STEP;
	memset(shot, 0, sizeof(*shot));
	shot->world = s_phase == LIVE && s_fate == FLIES;		// the hit itself is not seen: its flash would stay in the last picture
	shot->drone = TRUE;
	shot->own = s_drone;
	shot->target = s_place;
	shot->round = s_radius;
	if (s_phase == AFTER)
	{
		// the last thing the drone has sent, out of the snow and still disturbed, now and then nearly lost again
		const Bool gust = (s_frame / 3) * 7919u % 7u == 0;
		shot->bad = 0.42f + 0.12f * sinf(t * 9.0f) + (gust ? 0.35f : 0.0f);
		shot->snow = max(0.10f + (gust ? 0.14f : 0.0f), clamp01(1.0f - s_since / 0.25f));
		return TRUE;
	}
	// the nearer, the more it trembles and the weaker the signal behind the houses and trees
	const Real close = clamp01(1.0f - s_near / 200.0f), shake = 0.004f + 0.010f * close;
	shot->eye = s_eye;
	shot->eye.x -= s_way.x * 2.0f;
	shot->eye.y -= s_way.y * 2.0f;
	shot->eye.z += 2.6f;
	shot->look = shot->eye;
	shot->look.x += 100.0f * (s_way.x + shake * sinf(t * 37.0f) * s_way.y);
	shot->look.y += 100.0f * (s_way.y - shake * sinf(t * 37.0f) * s_way.x);
	shot->look.z += 100.0f * (s_way.z + shake * sinf(t * 29.0f + 1.0f));
	shot->roll = s_roll + 0.012f * sinf(t * 7.0f) + shake * sinf(t * 23.0f);
	shot->wide = mix(0.48f, 1.0f, clamp01((s_near - 25.0f) / 260.0f));		// it draws the target nearer: at the end that fills the picture
	shot->bad = 0.10f + 0.30f * close * close;
	if ((s_frame / 4) * 7919u % 11u == 0)				// now and then a jump
		shot->bad += 0.35f;
	if (s_phase == SEVERED)
	{
		shot->bad = 1.0f;
		shot->snow = s_since < FREEZE ? 0.0f : clamp01((s_since - FREEZE) / 0.08f);
	}
	else if (s_phase == GONE)
		shot->bad = shot->snow = 1.0f;
	return TRUE;
}

void UAReport_hit( const Object *victim, const Object *damager, const DamageInfoInput& in, Real lost, Bool dead )
{
	if (s_phase != LIVE && s_phase != SEVERED)
		return;
	if (victim && victim->getID() == s_drone)
	{
		// DETONATED is its own warhead: it has arrived, nobody has shot it down
		if (dead && !in.m_kill && in.m_deathType != DEATH_DETONATED && in.m_sourceID != s_drone && s_fate == FLIES)
			s_fate = SHOT;
		return;
	}
	if (!victim || lost <= 0.0f)
		return;
	// a drone of a crew is a projectile, and what it does is put down to the crew (Weapon.cpp): then it counts beside the drone only
	const Object *drone = TheGameLogic->findObjectByID(s_drone);
	const Bool byCrew = drone && drone->isKindOf(KINDOF_PROJECTILE) && drone->getProducerID() == in.m_sourceID
		&& flat(*drone->getPosition(), *victim->getPosition()) < 40.0f + victim->getGeometryInfo().getMajorRadius();
	if (in.m_sourceID != s_drone && !(damager && damager->getID() == s_drone) && !byCrew)
		return;
	// its blast has met others too: they matter only when the target itself was missed. The blast may name them first,
	// so the target takes the report back whenever its own turn comes
	if (victim->getID() != s_target)
	{
		const Bool aim = victim->getID() == s_aim;
		if (!aim && (s_fate == HIT || s_fate == KILLED || UAHud_sideOfObject(victim) == UAHud_side(ThePlayerList->getLocalPlayer())))
			return;
		if (s_target == s_aim)
			s_aimSeen = s_seen;
		s_fate = FLIES;
		s_target = victim->getID();
		s_name = victim->getTemplate()->getDisplayName();
		s_seen = inSight(victim) || (aim && s_aimSeen);
		s_radius = victim->getGeometryInfo().getBoundingSphereRadius();
		s_place = *victim->getPosition();
		s_health = victim->getBodyModule() ? max(1.0f, victim->getBodyModule()->getMaxHealth()) : 1.0f;
		s_lost = 0.0f;
	}
	s_lost += lost;
	s_fate = dead ? KILLED : s_fate == KILLED ? KILLED : HIT;
}

void UAReport_jammed( const Object *flier )
{
	if (s_phase == LIVE && flier && flier->getID() == s_drone)
		s_fate = JAMMED;
}

Bool UAReport_size( Real *wide, Real *high )
{
	*wide = WIDE;
	*high = HIGH;
	return shown();
}

void UAReport_draw( const IRegion2D& all )
{
	if (!shown() || !g_uaReportDraw)
		return;
	const Real k = UAHud_barScale(), open = opened();
	IRegion2D r = all;
	if (open < 1.0f)			// first a line, then the picture
	{
		const Int mid = (all.lo.y + all.hi.y) / 2, half = max(1, (Int)((all.hi.y - all.lo.y) * 0.5f * open));
		r.lo.y = mid - half;
		r.hi.y = mid + half;
	}
	const Int edge = max(2, (Int)(3 * k)), wide = r.hi.x - r.lo.x, high = r.hi.y - r.lo.y;
	TheDisplay->drawFillRect(r.lo.x - edge, r.lo.y - edge, wide + 2 * edge, high + 2 * edge, GameMakeColor(10, 14, 8, 240));
	if (!(*g_uaReportDraw)(r))
		TheDisplay->drawFillRect(r.lo.x, r.lo.y, wide, high, GameMakeColor(26, 28, 26, 255));
	const Bool over = TheMouse && in(all, TheMouse->getMouseStatus()->pos);
	TheDisplay->drawOpenRect(r.lo.x - edge, r.lo.y - edge, wide + 2 * edge, high + 2 * edge, max(1.0f, k), over ? GameMakeColor(242, 181, 58, 255) : GameMakeColor(86, 98, 74, 255));
	if (open < 1.0f)
	{
		TheDisplay->drawFillRect(r.lo.x, r.lo.y, wide, high, GameMakeColor(225, 235, 225, (Int)(190 * (1.0f - open))));
		return;
	}

	const Color green = GameMakeColor(142, 210, 98, 255), amber = GameMakeColor(255, 196, 84, 255), red = GameMakeColor(255, 96, 74, 255), white = GameMakeColor(240, 244, 236, 255);
	UnicodeString t;
	switch (s_phase)
	{
		case LIVE:
			drawFlight(r, k);
			break;
		case SEVERED:
			if (s_since > FREEZE + 0.06f)
				write(TXT_BIG, "UAOswald", UnicodeString(UA_T(L"\u0421\u0418\u0413\u041d\u0410\u041b \u0412\u0422\u0420\u0410\u0427\u0415\u041d\u041e", L"SIGNAL LOST")), 24.0f, (r.lo.x + r.hi.x) / 2, (r.lo.y + r.hi.y) / 2 - (Int)(16 * k), wide - (Int)(20 * k), 0, white);
			break;
		case AFTER:
		case GONE:
			if (s_fate == KILLED)
				t = UnicodeString(UA_T(L"\u0426\u0406\u041b\u042c \u0417\u041d\u0418\u0429\u0415\u041d\u041e", L"TARGET DESTROYED"));
			else if (s_fate == HIT && s_seen)
				t.format(UA_T(L"\u0423\u0420\u0410\u0416\u0415\u041d\u041e, \u2212%d %%", L"HIT, \u2212%d %%"), max(1, min(99, (Int)(100.0f * s_lost / s_health + 0.5f))));
			else if (s_fate == HIT)
				t = UnicodeString(UA_T(L"\u0423\u0420\u0410\u0416\u0415\u041d\u041e", L"HIT"));
			else if (s_fate == JAMMED)
				t = UnicodeString(UA_T(L"\u0420\u0415\u0411 \u041f\u0420\u0418\u0414\u0423\u0428\u0418\u0412 \u0421\u0418\u0413\u041d\u0410\u041b", L"SIGNAL JAMMED"));
			else if (s_fate == SHOT)
				t = UnicodeString(UA_T(L"\u0414\u0420\u041e\u041d \u0417\u0411\u0418\u0422\u041e", L"DRONE SHOT DOWN"));
			else
				t = UnicodeString(UA_T(L"\u041f\u0420\u041e\u041c\u0410\u0425", L"MISSED"));
			drawWords(r, k, nameNow(), t, s_fate == KILLED ? green : s_fate == HIT ? amber : red);
			break;
		default:
			break;
	}
	if (over)
	{
		const IRegion2D c = crossOf(all);
		const Bool there = in(c, TheMouse->getMouseStatus()->pos);
		const Int in_ = (Int)(8 * k);
		TheDisplay->drawFillRect(c.lo.x, c.lo.y, c.hi.x - c.lo.x, c.hi.y - c.lo.y, GameMakeColor(10, 14, 8, 200));
		TheDisplay->drawLine(c.lo.x + in_, c.lo.y + in_, c.hi.x - in_, c.hi.y - in_, max(1.5f, 2.0f * k), there ? amber : white);
		TheDisplay->drawLine(c.hi.x - in_, c.lo.y + in_, c.lo.x + in_, c.hi.y - in_, max(1.5f, 2.0f * k), there ? amber : white);
	}
}

void UAReport_click( const IRegion2D& r, const ICoord2D& mouse )
{
	if (!shown())
		return;
	if (in(crossOf(r), mouse))
	{
		end(PAUSE_CLOSED);
		return;
	}
	TheTacticalView->userLookAt(&s_place);
}
