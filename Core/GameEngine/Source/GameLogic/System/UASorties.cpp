// UA build, Rubizh map: strikes from the air that can be stopped before they fall, see UASorties.h.
// Game logic: runs the same way on every computer; Sin and Cos of the engine only, no random numbers.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <vector>

#include "Common/BuildAssistant.h"
#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UASound.h"
#include "GameClient/UAWeather.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UAApproach.h"
#include "GameLogic/UABaseHold.h"
#include "GameLogic/UAOtaman.h"
#include "GameLogic/UACards.h"
#include "GameLogic/UASorties.h"
#include "GameLogic/UASuper.h"
#include "GameLogic/UABridgeHoles.h"
#include "GameLogic/Weapon.h"

namespace
{
	const UnsignedInt SECOND = LOGICFRAMES_PER_SECOND;

	enum What { BOMBS, MISSILES, RUBBISH, WALL };
	struct Sortie
	{
		const char *power, *flier, *load, *hit, *fx;
		What what;
		Int price, count;																	///< count: of what is dropped, or of balloons
		Real speed, height, lets, circle;										///< a second; over the ground; lets go this far from the place; the circle of the order
		Real loadSpeed;
		UnsignedInt botMinute;
		Real seconds;																			///< from its appearance until it lets go or is in its place
		Real health;																			///< of the aircraft, 0 = as the rules say
	};
	const Sortie SORTIES[] = {
		{ "RF_OrderGlide", "RF_GlidePlane", "RF_GlideBomb", "RF_GlideHit", "FX_RF_GlideHit", BOMBS, 1000, 3, 100.0f, 110.0f, 240.0f, 90.0f, 150.0f, 6, 5.0f, 80.0f },
		{ "AM_OrderDragon", "AM_DragonPlane", "AM_DragonMissile", "AM_DragonHit", "FX_AM_DragonHit", MISSILES, 1500, 6, 110.0f, 120.0f, 700.0f, 200.0f, 230.0f, 7, 4.0f, 0.0f },
		{ "KP_OrderRubbish", "KP_Balloon", nullptr, nullptr, nullptr, RUBBISH, 600, 8, 90.0f, 75.0f, 0.0f, 260.0f, 0.0f, 4, 8.0f, 0.0f },
		{ "NT_OrderWall", "NT_WallDrone", nullptr, "NT_WallHit", nullptr, WALL, 900, 8, 120.0f, 65.0f, 0.0f, 170.0f, 0.0f, 5, 6.0f, 0.0f },
	};
	const Real CLIMB = 260.0f, TURN = 130.0f;										///< way of the climb, half the width of the turn
	const UnsignedInt DIRTY = 20 * SECOND;
	const Int BOT_SPARE = 300;														///< bots live from hand to mouth, more they never have
	const Real GAP = 44.0f, CATCH = 95.0f, LEAP = 240.0f;				///< drone wall: from drone to drone, how far one looks, how fast it leaps
	const Real WALL_STAYS = 90.0f;																	///< seconds
	const char *const BEAM = "IL_IronBeam", *const BEAM_HIT = "IL_IronBeamRay", *const BEAM_HOME = "SupW_AmericaCommandCenter";
	const Real BEAM_RANGE = 260.0f;
	const UnsignedInt NEARS = 5 * SECOND / 4;												///< a bomb or missile is heard so long before it strikes
	const UnsignedInt BEAM_PAUSE = 20;															///< frames from ray to ray

	/// something on its own path. Nobody steers it but this file
	struct Flier { const Sortie *kind; ObjectID id, goal; Coord3D a, at; Real way, done; UnsignedInt began; Int number; Bool empty; Player *owner; };
	struct Dirty { ObjectID id; UnsignedInt until; };
	std::vector<Flier> s_fliers;
	std::vector<Dirty> s_dirty;

	Bool alive( const Object *obj ) { return obj && !obj->isEffectivelyDead() && !obj->isDestroyed(); }
	Real flat( const Coord3D& a, const Coord3D& b ) { return sqrtf(sqr(a.x - b.x) + sqr(a.y - b.y)); }

	const Sortie *sortieOf( const SpecialPowerTemplate *power )
	{
		for (const Sortie& s : SORTIES)
			if (power && power->getName() == s.power)
				return &s;
		return nullptr;
	}

	/// buildings of the enemy in the circle that do a work, the nearest to the middle first
	std::vector<Object *> workshops( const Coord3D& at, Real circle, Int side )
	{
		std::vector<Object *> found;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (alive(obj) && obj->isKindOf(KINDOF_STRUCTURE) && !obj->isKindOf(KINDOF_FS_BASE_DEFENSE) && !obj->isKindOf(KINDOF_UNATTACKABLE) && UAHud_sideOfObject(obj) == 3 - side
				&& obj->getControllingPlayer()->getPlayerTemplate() && strncmp(obj->getTemplate()->getName().str(), "UA_Rubizh", 9) != 0 && flat(*obj->getPosition(), at) < circle)
				found.push_back(obj);
		std::stable_sort(found.begin(), found.end(), [&at]( const Object *a, const Object *b ) { return flat(*a->getPosition(), at) < flat(*b->getPosition(), at); });
		return found;
	}

	/// where the missiles go: the dearest things in the circle, one each, then once more from the beginning
	std::vector<Coord3D> dearest( const Coord3D& at, Real circle, Int side )
	{
		struct Mark { Int price; ObjectID id; Coord3D at; };
		std::vector<Mark> marks;
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (alive(obj) && (obj->isKindOf(KINDOF_VEHICLE) || obj->isKindOf(KINDOF_STRUCTURE)) && !obj->isKindOf(KINDOF_UNATTACKABLE) && !obj->isKindOf(KINDOF_PROJECTILE) && !obj->isContained()
				&& !obj->isAirborneTarget() && obj->getBodyModule() && !obj->getBodyModule()->isIndestructible() && UAHud_sideOfObject(obj) == 3 - side && flat(*obj->getPosition(), at) < circle)
				marks.push_back(Mark{ UASuper_priceSeen(obj), obj->getID(), *obj->getPosition() });
		std::sort(marks.begin(), marks.end(), []( const Mark& a, const Mark& b ) { return a.price != b.price ? a.price > b.price : a.id < b.id; });
		std::vector<Coord3D> places;
		for (const Mark& m : marks)
			places.push_back(m.at);
		return places;
	}

	/// a drone, a balloon or a Shahed in the air: no aircraft from a runway, no helicopter with a crew, no missile
	Bool smallFlier( const Object *obj )
	{
		const Bool drone = obj->isKindOf(KINDOF_DRONE);
		if (obj->isKindOf(KINDOF_PROJECTILE))
			return drone;
		if (!(obj->isAirborneTarget() || obj->isUsingAirborneLocomotor()) || obj->isKindOf(KINDOF_UNATTACKABLE) || obj->isContained() || !obj->getBodyModule())
			return FALSE;
		const AIUpdateInterface *ai = obj->getAIUpdateInterface();
		return obj->isKindOf(KINDOF_AIRCRAFT) && !(ai && ai->getJetAIUpdate()) && obj->getBodyModule()->getMaxHealth() < (drone ? 301.0f : 221.0f);
	}

	/// a small thing of the other side in the air, the nearest one; none that another drone of the wall is after
	Object *prey( const Coord3D& at, Real range, Int side, Bool alone )
	{
		Object *best = nullptr;
		Real least = range;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!alive(obj) || UAHud_sideOfObject(obj) != 3 - side || !smallFlier(obj))
				continue;
			const Real d = flat(*obj->getPosition(), at);
			if (d >= least)
				continue;
			if (alone && std::any_of(s_fliers.begin(), s_fliers.end(), [obj]( const Flier& f ) { return f.kind->what == WALL && f.goal == obj->getID(); }))
				continue;
			best = obj;
			least = d;
		}
		return best;
	}

	void strike( const char *weapon, const Object *from, Object *target )
	{
		if (const WeaponTemplate *w = TheWeaponStore->findWeaponTemplate(weapon))
			TheWeaponStore->createAndFireTempWeapon(w, from, target);
	}

	/// a drone of the wall: to its place, there it waits, and leaps at the first thing that comes near
	Bool guard( Flier& f, Object *drone )
	{
		const Sortie& s = *f.kind;
		const UnsignedInt frame = TheGameLogic->getFrame();
		const Coord3D now = *drone->getPosition();
		f.done += s.speed / SECOND;
		const Bool there = f.done >= f.way;
		if (there && f.goal == INVALID_ID && (frame + f.number) % 4 == 0)
			if (const Object *enemy = prey(now, CATCH, UAHud_sideOfObject(drone), TRUE))
			{
				f.goal = enemy->getID();
				UASound_at("UA_WallLeap", now);
			}
		Object *enemy = TheGameLogic->findObjectByID(f.goal);
		if (!alive(enemy))
		{
			f.goal = INVALID_ID;
			const Real part = min(1.0f, f.done / f.way);
			Coord3D to;
			to.x = f.a.x + (f.at.x - f.a.x) * part;
			to.y = f.a.y + (f.at.y - f.a.y) * part;
			to.z = TheTerrainLogic->getGroundHeight(to.x, to.y) + 8.0f + s.height * min(1.0f, f.done / 150.0f) + 1.5f * Sin(frame * 0.12f + f.number);
			drone->setPosition(&to);
			return f.done < f.way + WALL_STAYS * s.speed;
		}
		Coord3D to = *enemy->getPosition();
		const Real dx = to.x - now.x, dy = to.y - now.y, dz = to.z - now.z, d = sqrtf(dx * dx + dy * dy + dz * dz), step = LEAP / SECOND;
		if (d <= step + 4.0f)
		{
			strike(s.hit, drone, enemy);
			return FALSE;
		}
		to.x = now.x + dx * step / d;
		to.y = now.y + dy * step / d;
		to.z = now.z + dz * step / d;
		drone->setPosition(&to);
		return TRUE;
	}

	/// the laser of Israel: a ray costs nothing, but it sees nothing in the rain
	void ironBeams()
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if ((frame + obj->getID()) % BEAM_PAUSE != 0 || !alive(obj) || obj->getTemplate()->getName() != BEAM)
				continue;
			const Bool wet = UAWeather_mud();
			if (Drawable *draw = obj->getDrawable())
			{
				if (wet)
					draw->setCaptionText(UnicodeString(UA_T(L"\u0414\u043e\u0449: \u043f\u0440\u043e\u043c\u0456\u043d\u044c \u0441\u043b\u0456\u043f\u0438\u0439", L"Rain: the ray is blind")));
				else
					draw->clearCaptionText();
			}
			if (wet || obj->isDisabled() || obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
				continue;
			if (Object *target = prey(*obj->getPosition(), BEAM_RANGE, UAHud_sideOfObject(obj), FALSE))
			{
				strike(BEAM_HIT, obj, target);
				UASound_at("UA_IronBeam", *obj->getPosition());
			}
		}
	}

	void letGo( const Flier& f, const Object *plane )
	{
		const Sortie& s = *f.kind;
		const Coord3D from = *plane->getPosition();
		const Real dx = (f.at.x - f.a.x) / max(1.0f, f.way), dy = (f.at.y - f.a.y) / max(1.0f, f.way);
		UASound_at(s.what == MISSILES ? "UA_CruiseDrop" : "UA_GlideDrop", from);
		const std::vector<Coord3D> places = s.what == MISSILES ? dearest(f.at, s.circle, UAHud_sideOfObject(plane)) : std::vector<Coord3D>();
		for (Int i = 0; i < s.count; ++i)
		{
			Coord3D to = f.at;
			const Real beside = (i - 0.5f * (s.count - 1)) * 30.0f;
			if (!places.empty())
				to = places[i % places.size()];
			else
			{
				to.x += dx * beside - dy * beside * 0.3f;									// a short row along the way of the aircraft
				to.y += dy * beside + dx * beside * 0.3f;
			}
			to.z = UABridge_top(to.x, to.y);
			const UnsignedInt flies = (UnsignedInt)REAL_TO_INT(flat(from, to) / s.loadSpeed * SECOND);
			UASuper_fall(s.load, s.hit, s.fx, f.owner, from, to, TheGameLogic->getFrame() + i * 4, flies);
			if (flies > NEARS)
				UASound_later(s.what == MISSILES ? "UA_CruiseNear" : "UA_GlideNear", to, TheGameLogic->getFrame() + i * 4 + flies - NEARS);
		}
		if (UASelfTest_on())
			fprintf(stderr, "[SORTIE] %s lets go %.0f before the place, frame %d\n", s.flier, flat(from, f.at), (Int)TheGameLogic->getFrame());
	}

	/// FALSE = it is out of the picture
	Bool fly( Flier& f, Object *plane )
	{
		const Sortie& s = *f.kind;
		if (s.what == WALL)
			return guard(f, plane);
		f.done += s.speed / SECOND;
		const Real ux = (f.at.x - f.a.x) / max(1.0f, f.way), uy = (f.at.y - f.a.y) / max(1.0f, f.way);
		Coord3D p = f.a;
		if (s.what == RUBBISH)
		{
			const Real sway = 22.0f * Sin(f.done * 0.012f + f.number) * min(1.0f, (f.way - f.done) / 150.0f);
			p.x += ux * f.done - uy * sway;
			p.y += uy * f.done + ux * sway;
			p.z = TheTerrainLogic->getGroundHeight(p.x, p.y) + s.height * min(1.0f, min(f.done / CLIMB, (f.way - f.done) / 120.0f)) + 12.0f;
			plane->setPosition(&p);
			plane->setOrientation(0.4f * f.number + f.done * 0.004f);
			return f.done < f.way;
		}
		const Real out = max(60.0f, f.way - s.lets), arc = PI * TURN;
		Real x = f.done, y = 0.0f, angle = 0.0f;
		if (f.done > out + arc)
		{
			x = out - (f.done - out - arc);
			y = 2.0f * TURN;
			angle = PI;
		}
		else if (f.done > out)
		{
			angle = (f.done - out) / TURN;
			x = out + TURN * Sin(angle);
			y = TURN * (1.0f - Cos(angle));
		}
		if (f.done >= out && !f.empty)
		{
			f.empty = TRUE;
			letGo(f, plane);
		}
		p.x += ux * x - uy * y;
		p.y += uy * x + ux * y;
		p.z = f.a.z + 15.0f + s.height * min(1.0f, min(f.done, max(0.0f, x) + 60.0f) / CLIMB);
		plane->setPosition(&p);
		Coord2D ahead;
		ahead.x = ux * Cos(angle) - uy * Sin(angle);
		ahead.y = uy * Cos(angle) + ux * Sin(angle);
		plane->setOrientation(ahead.toAngle());
		return x > 0.0f || !f.empty;
	}

	void bury( const Flier& f )
	{
		Object *house = TheGameLogic->findObjectByID(f.goal);
		if (!alive(house) || flat(*house->getPosition(), f.at) > 60.0f)
			return;
		const UnsignedInt until = TheGameLogic->getFrame() + DIRTY;
		house->setDisabledUntil(DISABLED_HACKED, until);
		UASound_at("UA_BalloonBag", *house->getPosition());
		const auto was = std::find_if(s_dirty.begin(), s_dirty.end(), [house]( const Dirty& d ) { return d.id == house->getID(); });
		if (was != s_dirty.end())
			was->until = until;
		else
			s_dirty.push_back(Dirty{ house->getID(), until });
	}

	/// the words above a building that stands still, until it works again
	void showDirty()
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		for (size_t i = 0; i < s_dirty.size(); )
		{
			const Object *house = TheGameLogic->findObjectByID(s_dirty[i].id);
			const Bool over = !alive(house) || frame >= s_dirty[i].until;
			Drawable *draw = house ? house->getDrawable() : nullptr;
			if (draw && over)
				draw->clearCaptionText();
			else if (draw)
			{
				UnicodeString words;
				words.format(UA_T(L"\u0417\u0430\u0432\u0430\u043b\u0435\u043d\u043e \u0441\u043c\u0456\u0442\u0442\u044f\u043c: %d \u0441", L"Buried in rubbish: %d s"), (Int)((s_dirty[i].until - frame) / SECOND) + 1);
				draw->setCaptionText(words);
			}
			if (over)
				s_dirty.erase(s_dirty.begin() + i);
			else
				++i;
		}
	}

	void buyBeam( Player *p, Object *home )
	{
		ProductionUpdateInterface *shop = home->getProductionUpdateInterface();
		const ThingTemplate *plan = TheThingFactory->findTemplate(BEAM, FALSE);
		if (shop && plan && !shop->firstProduction() && (Int)p->getMoney()->countMoney() >= plan->calcCostToBuild(p) + BOT_SPARE && TheBuildAssistant->canMakeUnit(home, plan) == CANMAKE_OK)
			shop->queueCreateUnit(plan, shop->requestUniqueUnitID());
	}

	/// bots use a power that is ready: the bombs and the missiles as the other superweapons, the balloons for the nearest base of the enemy
	void askBots()
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			Player *p = obj->getControllingPlayer();
			if (!p || p->getPlayerType() != PLAYER_COMPUTER || !obj->isKindOf(KINDOF_STRUCTURE) || !alive(obj) || obj->isDisabled() || obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SOLD)
				|| (frame / (5 * SECOND) + p->getPlayerIndex()) % 2 != 0)
				continue;
			const Int side = UAHud_side(p);
			if (obj->getTemplate()->getName() == BEAM_HOME && frame > 6 * 60 * SECOND)
				buyBeam(p, obj);
			for (BehaviorModule **m = obj->getBehaviorModules(); side != 0 && *m; ++m)
			{
				SpecialPowerModuleInterface *power = (*m)->getSpecialPower();
				const Sortie *s = power ? sortieOf(power->getSpecialPowerTemplate()) : nullptr;
				if (!s || !power->isReady() || frame < s->botMinute * 60 * SECOND || (Int)p->getMoney()->countMoney() < s->price + BOT_SPARE)
					continue;
				Coord3D at;
				if (s->what == RUBBISH)
				{
					const std::vector<Object *> houses = workshops(*obj->getPosition(), 1e9f, side);
					if (houses.empty())
						continue;
					at = *houses[(frame / SECOND) % houses.size()]->getPosition();
				}
				else if (!UAOtaman::strikePlace(s->what == WALL ? 3 - side : side, s->circle, &at))		// the wall stands where the enemy would strike
					continue;
				at.z = UABridge_top(at.x, at.y);
				power->doSpecialPowerAtLocation(&at, INVALID_ANGLE, COMMAND_FIRED_BY_SCRIPT);
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool UASorties_finds( const Player *player, const SpecialPowerTemplate *power, const Coord3D& where )
{
	const Sortie *s = sortieOf(power);
	if (!s || s->what != RUBBISH)
		return TRUE;
	const std::vector<Object *> houses = workshops(where, s->circle, UAHud_side(player));
	return std::any_of(houses.begin(), houses.end(), [player]( const Object *obj ) { return UACards_sees(player, obj); });
}

void UASorties_launched( Object *from, const SpecialPowerTemplate *power, const Coord3D *at )
{
	const Sortie *s = sortieOf(power);
	Player *p = s && from && at ? from->getControllingPlayer() : nullptr;
	if (!p)
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	const Int side = UAHud_sideOfObject(from);
	const std::vector<Object *> houses = s->what == RUBBISH ? workshops(*at, s->circle, side) : std::vector<Object *>();
	const Bool poor = (Int)p->getMoney()->countMoney() < s->price;
	if (poor || (s->what == RUBBISH && houses.empty()))
	{
		if (SpecialPowerModuleInterface *module = from->getSpecialPowerModule(power))
			module->setReadyFrame(frame);										// nothing has started: the order stays ready
		if (p == ThePlayerList->getLocalPlayer())
			UAFeed_say(UAFEED_BAD, TRUE, UnicodeString(poor ? UA_T(L"\u0411\u0440\u0430\u043a\u0443\u0454 \u0433\u0440\u043e\u0448\u0435\u0439 \u043d\u0430 \u0432\u0438\u043b\u0456\u0442", L"Not enough money for this flight")
				: UA_T(L"\u0422\u0443\u0442 \u043d\u0435\u043c\u0430\u0454 \u0432\u043e\u0440\u043e\u0436\u0438\u0445 \u0431\u0443\u0434\u0456\u0432\u0435\u043b\u044c", L"No enemy buildings here")));
		return;
	}
	const ThingTemplate *plan = TheThingFactory->findTemplate(s->flier, FALSE);
	if (!plan)
		return;
	p->getMoney()->withdraw(s->price);
	const Int fliers = s->what == RUBBISH || s->what == WALL ? s->count : 1;
	for (Int i = 0; i < fliers; ++i)
	{
		Object *obj = TheThingFactory->newObject(plan, p->getDefaultTeam());
		if (!obj)
			continue;
		Flier f = { s, obj->getID(), INVALID_ID, *from->getPosition(), *at, 0.0f, -i * 45.0f, frame, i, FALSE, p };
		if (s->what == RUBBISH)
		{
			Object *house = houses[i % houses.size()];
			f.goal = house->getID();
			f.at = *house->getPosition();
		}
		else if (s->what == WALL)									// a row across the way from the own base
		{
			const Real d = max(1.0f, flat(f.a, f.at)), beside = (i - 0.5f * (s->count - 1)) * GAP;
			f.at.x -= (at->y - f.a.y) / d * beside;
			f.at.y += (at->x - f.a.x) / d * beside;
			f.done = 0.0f;
		}
		f.way = max(1.0f, flat(f.a, f.at));
		// it does not cross the whole map: it appears on its way, so far off that the place is reached in time
		const Real skip = UAApproach_skip(f.way - s->lets, s->speed, s->seconds);
		f.done += skip;
		obj->setPosition(&f.a);
		obj->setProducer(from);
		if (s->health > 0.0f && obj->getBodyModule())
			obj->getBodyModule()->setMaxHealth(s->health, FULLY_HEAL);
		obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_AIRBORNE_TARGET));
		if (skip > 0.0f)
		{
			if (f.done > 0.0f)
				fly(f, obj);
			UAApproach_appear(obj);
		}
		s_fliers.push_back(f);
		if (s->what == RUBBISH || s->what == WALL)
			UASound_later(s->what == WALL ? "UA_DroneUp" : "UA_BalloonStart", f.a, frame + i * (s->what == WALL ? 5 : 20));
		if (s->what == BOMBS || s->what == MISSILES)
			UABaseHold_warn(from, *at, s->circle, obj->getID(), (UnsignedInt)REAL_TO_INT(((max(60.0f, f.way - s->lets) - skip) / s->speed + min(f.way, s->lets) / s->loadSpeed) * SECOND));
	}
	if (s->what == RUBBISH && side != UAHud_side(ThePlayerList->getLocalPlayer()))
		UAFeed_say(UAFEED_BAD, FALSE, UnicodeString(UA_T(L"\u041a\u0443\u043b\u0456 \u0437\u0456 \u0441\u043c\u0456\u0442\u0442\u044f\u043c \u043b\u0435\u0442\u044f\u0442\u044c \u0434\u043e \u043d\u0430\u0441", L"Rubbish balloons are drifting towards us")));
	if (UASelfTest_on())
		fprintf(stderr, "[SORTIE] %s starts, frame %d, way %.0f\n", s->flier, (Int)frame, flat(*from->getPosition(), *at));
}

Int UASorties_price( const SpecialPowerTemplate *power )
{
	const Sortie *s = sortieOf(power);
	return s ? s->price : 0;
}

void UASorties_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	if (frame != s_last + 1)										// another match or a loaded one
	{
		s_fliers.clear();
		s_dirty.clear();
	}
	s_last = frame;
	for (size_t i = 0; i < s_fliers.size(); )
	{
		Flier& f = s_fliers[i];
		Object *obj = TheGameLogic->findObjectByID(f.id);
		if (!alive(obj))
		{
			if (!f.empty)
				UABaseHold_callOff(f.id);								// shot down before it let anything go
			if (UASelfTest_on())
				fprintf(stderr, "[SORTIE] %s shot down, frame %d\n", f.kind->flier, (Int)frame);
			s_fliers.erase(s_fliers.begin() + i);
			continue;
		}
		if (f.done < 0.0f)											// the balloons start one after another
			f.done += f.kind->speed / SECOND;
		else if (!fly(f, obj))
		{
			if (f.kind->what == RUBBISH)
				bury(f);
			TheGameLogic->destroyObject(obj);
			s_fliers.erase(s_fliers.begin() + i);
			continue;
		}
		++i;
	}
	if (!s_dirty.empty() && frame % 10 == 4)
		showDirty();
	ironBeams();
	if (frame % (5 * SECOND) == 41)
		askBots();
}
