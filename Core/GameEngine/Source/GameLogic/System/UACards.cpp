// UA build, Rubizh map: what the cards of the levels do, see UACards.h and tools/levels/README.md.
// Game logic: runs the same way on every computer; Sin and Cos of the engine only.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <vector>

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/FXList.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAStrikes.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UAApproach.h"
#include "GameLogic/UABaseHold.h"
#include "GameLogic/UACards.h"
#include "GameLogic/UAEscort.h"
#include "GameLogic/UAJammer.h"
#include "GameLogic/UALevels.h"
#include "GameLogic/UAOtaman.h"
#include "GameLogic/UASuper.h"
#include "GameLogic/UATrench.h"
#include "GameLogic/UABridgeHoles.h"
#include "GameLogic/Weapon.h"

namespace
{
	const UnsignedInt SECOND = LOGICFRAMES_PER_SECOND;

	/// circle by grade (0 = no place is asked) and seconds until the next time
	struct Kind { Real radius[UALEVELS_GRADES]; Int again; };
	const Kind KINDS[UALEVELS_ALL] =
	{
		{ { 220, 220, 220 }, 180 }, { { 90, 90, 90 }, 180 }, { { 0, 0, 0 }, 120 },
		{ { 60, 80, 100 }, 180 }, { { 190, 190, 190 }, 300 }, { { 100, 150, 200 }, 240 },
		{ { 150, 150, 150 }, 150 }, { { 60, 60, 60 }, 240 }, { { 330, 330, 330 }, 180 },
		{ { 50, 60, 70 }, 210 }, { { 0, 0, 0 }, 240 }, { { 110, 150, 190 }, 180 },
		{ { 60, 80, 100 }, 210 }, { { 60, 60, 60 }, 240 }, { { 0, 0, 0 }, 180 },
		{ { 180, 180, 180 }, 270 }, { { 150, 210, 210 }, 120 }, { { 70, 100, 100 }, 150 },
		{ { 70, 80, 100 }, 180 }, { { 60, 60, 60 }, 240 }, { { 120, 190, 190 }, 180 },
		{ { 130, 180, 180 }, 180 }, { { 60, 60, 60 }, 240 }, { { 130, 190, 190 }, 180 },
	};

	// what the rules of tools/levels/levels.py bring
	const char *const SHELL = "IN_Bomblet", *const BOMB = "RF_GlideBomb", *const MISSILE = "AM_DragonMissile";
	const char *const SHELL_HIT = "UA_CardShellHit", *const HEAVY_HIT = "UA_CardHeavyHit", *const ROCKET_HIT = "UA_CardRocketHit", *const AIR_HIT = "UA_CardAirHit",
		*const FATEH_HIT = "UA_CardFatehHit", *const ROW_HIT = "UA_CardRowHit", *const GUN_HIT = "UA_CardGunHit";
	const char *const SMALL_FX = "FX_AM_DragonHit", *const BIG_FX = "FX_RF_GlideHit";

	const Int DEAREST_BACK = 2500;													///< the reservists bring no machine that costs more
	const UnsignedInt REMEMBERED = 60 * SECOND;
	const Real FAST = 1.7f;
	// seconds from the order until the aircraft opens fire, lets go or begins its circle; what it drops needs one to three more
	const Real JETS = 5.0f, BOMBERS = 4.0f, CARGO = 4.5f, CIRCLERS = 6.0f, UNSEEN = 3.5f, QUIET = 8.0f;
	const Real LOW = 220.0f, FRAIL = 1.0f / 3.0f;									///< jets open that near, bombers and jets have that part of their health: four defences at the place stop a part of the load
	const Real ROCKETS_FLY = 1.0f, BOMBS_FALL = 2.0f, FLYERS_FALL = 2.5f;				///< from there to the first hit
	const Real TRENCH_NEAR = 700.0f;												///< a click so near means the nearest trench, so nobody has to hit it

	/// an aircraft on its own path. orbit: circles over the place until its time is over; else it flies over the place and away
	struct Flier { Int card, grade; ObjectID id; Player *owner; Coord3D from, at; Real done, speed, height, ring; UnsignedInt until, next; Bool empty; };
	/// a missile that follows its target
	struct Homing { ObjectID id, goal; Coord3D last; UnsignedInt starts, until; const char *hit; Real speed; };
	struct Lost { Int player; const ThingTemplate *kind; Int price; UnsignedInt when; };
	struct Marked { ObjectID id; UnsignedInt until; };
	struct Seen { Coord3D at; PlayerMaskType eyes; UnsignedInt until; };
	struct Rows { Player *owner; Coord3D at; Real ux, uy; Int row, rows, wide; UnsignedInt next; };
	struct Blocks { ObjectID id; UnsignedInt until; };
	struct Raid { std::vector<ObjectID> planes; };							///< the enemy is warned of it; the first one stands for all

	// nothing of this is saved: it is over in seconds, a loaded match has lost what was in the air
	std::vector<Flier> s_fliers;
	std::vector<Homing> s_homing;
	std::vector<Lost> s_lost;
	std::vector<Marked> s_ordered, s_fast;
	std::vector<Seen> s_seen;
	std::vector<Rows> s_rows;
	std::vector<Blocks> s_walls;
	std::vector<Raid> s_raids;
	struct { UnsignedInt until; Bool friends; } s_cable[MAX_PLAYER_COUNT] = {};

	Bool alive( const Object *obj ) { return obj && !obj->isEffectivelyDead() && !obj->isDestroyed() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !obj->testStatus(OBJECT_STATUS_SOLD); }
	Real flat( const Coord3D& a, const Coord3D& b ) { return sqrtf(sqr(a.x - b.x) + sqr(a.y - b.y)); }
	Real ground( Real x, Real y ) { return UABridge_top(x, y); }
	Real radiusOf( Int card, Int grade ) { return KINDS[card].radius[max(1, min(grade, (Int)UALEVELS_GRADES)) - 1]; }

	Bool isMachine( const Object *obj ) { return obj->isKindOf(KINDOF_VEHICLE) && !obj->isKindOf(KINDOF_AIRCRAFT) && !obj->isKindOf(KINDOF_PROJECTILE) && obj->getAIUpdateInterface(); }
	Bool flies( const Object *obj ) { return obj->isAirborneTarget() || (obj->isKindOf(KINDOF_AIRCRAFT) && obj->isUsingAirborneLocomotor()); }

	/// a gun or a launcher that shoots over the heads of the others, or an air defence
	Bool isGun( const Object *obj )
	{
		if (!obj->isKindOf(KINDOF_CAN_ATTACK) || obj->isKindOf(KINDOF_INFANTRY) || obj->isKindOf(KINDOF_AIRCRAFT) || !(isMachine(obj) || obj->isKindOf(KINDOF_FS_BASE_DEFENSE)))
			return FALSE;
		return obj->getLargestWeaponRange() >= 260.0f;
	}

	template <class Wanted> std::vector<Object *> enemies( const Player *player, const Coord3D& at, Real radius, Wanted wanted )
	{
		const Int side = UAHud_side(player);
		std::vector<Object *> found;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (alive(obj) && !obj->isContained() && !obj->isKindOf(KINDOF_PROJECTILE) && obj->getBodyModule() && !obj->getBodyModule()->isIndestructible() && UAHud_sideOfObject(obj) == 3 - side
				&& flat(*obj->getPosition(), at) < radius && wanted(obj))
				found.push_back(obj);
		std::stable_sort(found.begin(), found.end(), [&at]( const Object *a, const Object *b ) { return flat(*a->getPosition(), at) < flat(*b->getPosition(), at); });
		return found;
	}

	Object *homeOf( const Player *player )
	{
		Object *any = nullptr;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->getControllingPlayer() == player && obj->isKindOf(KINDOF_STRUCTURE) && alive(obj))
			{
				if (obj->isKindOf(KINDOF_COMMANDCENTER))
					return obj;
				if (!any)
					any = obj;
			}
		return any;
	}

	Object *make( const char *name, Player *owner, const Coord3D& at )
	{
		const ThingTemplate *kind = TheThingFactory->findTemplate(name, FALSE);
		Object *obj = kind && owner ? TheThingFactory->newObject(kind, owner->getDefaultTeam()) : nullptr;
		if (obj)
			obj->setPosition(&at);
		return obj;
	}

	/// a unit stands in a free place close to the point; made by nobody, so no factory counts it
	Object *stand( const ThingTemplate *kind, Player *owner, const Coord3D& close, Real most )
	{
		FindPositionOptions options;
		options.minRadius = 0.0f;
		options.maxRadius = most;
		options.flags = FPF_CLEAR_CELLS_ONLY;
		Coord3D to = close;
		if (!kind || !ThePartitionManager->findPositionAround(&close, &options, &to))
			return nullptr;
		Object *obj = TheThingFactory->newObject(kind, owner->getDefaultTeam());
		if (!obj)
			return nullptr;
		to.z = ground(to.x, to.y);
		obj->setPosition(&to);
		obj->setOrientation(UAHud_side(owner) == 1 ? 0.0f : PI);
		if (AIUpdateInterface *ai = obj->getAIUpdateInterface())
			ai->aiIdle(CMD_FROM_AI);
		return obj;
	}

	Int squad( Player *owner, const Coord3D& at, const char *kind, Int count )
	{
		const ThingTemplate *t = TheThingFactory->findTemplate(kind, FALSE);
		Int stood = 0;
		for (Int i = 0; i < count; ++i)
		{
			Coord3D close = at;
			close.x += 24.0f * Cos(2.4f * i);
			close.y += 24.0f * Sin(2.4f * i);
			stood += stand(t, owner, close, 130.0f) != nullptr;
		}
		return stood;
	}

	void strike( const char *weapon, const Object *from, Object *target )
	{
		if (const WeaponTemplate *w = from ? TheWeaponStore->findWeaponTemplate(weapon) : nullptr)
			TheWeaponStore->createAndFireTempWeapon(w, from, target);
	}

	/// stock strikes of the rules: planes that are there after so many seconds, squads that come out of the ground (0)
	Bool plan( const char *name, Player *player, const Coord3D& where, Real seconds, Real aside = 0.0f, Real closer = 0.0f, Real health = 1.0f )
	{
		const ObjectCreationList *list = TheObjectCreationListStore->findObjectCreationList(name);
		const Object *home = homeOf(player);
		if (!list || !home)
			return FALSE;
		Coord3D to = where, from = where;
		to.x += aside;
		to.z = ground(to.x, to.y);				// a rocket sent to a place under the ground lies on it and never goes off
		if (seconds > 0.0f)
			from.y -= 1000.0f;							// only the direction counts, UAApproach_start says where they begin
		const UAApproach soon(seconds, closer, health);
		ObjectCreationList::create(list, home, &from, &to, INVALID_ANGLE);
		return TRUE;
	}

	/// the numbered lists of the rules: one for each grade
	Bool planOf( const char *base, Int grade, Player *player, const Coord3D& where, Real seconds, Real closer = 0.0f, Real health = 1.0f )
	{
		AsciiString name;
		name.format("%s%d", base, grade);
		return plan(name.str(), player, where, seconds, 0.0f, closer, health);
	}

	/// circle and countdown for a raid that has just begun; its aircraft are those made since the number from
	void warn( Player *player, Int card, Int grade, const Coord3D& where, ObjectID from, Real seconds )
	{
		Raid raid;
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->getID() >= from && obj->getControllingPlayer() == player && obj->isKindOf(KINDOF_AIRCRAFT))
				raid.planes.push_back(obj->getID());
		if (raid.planes.empty())
			return;
		std::sort(raid.planes.begin(), raid.planes.end());
		UABaseHold_warn(homeOf(player), where, radiusOf(card, grade), raid.planes[0], (UnsignedInt)REAL_TO_INT(seconds * SECOND), card);
		s_raids.push_back(raid);
	}

	/// cargo planes bring no circle, but the enemy hears them and sees on the small map where they came in; first = the first of them
	void signal( Player *player, ObjectID first )
	{
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->getID() >= first && obj->getControllingPlayer() == player && obj->isKindOf(KINDOF_AIRCRAFT))
			{
				UAStrikes_seen(*obj->getPosition(), UAHud_side(player));
				return;
			}
	}

	/// the warning ends when the last aircraft has been shot down
	void watchRaids()
	{
		for (size_t i = 0; i < s_raids.size(); )
		{
			const Raid& r = s_raids[i];
			if (std::any_of(r.planes.begin(), r.planes.end(), []( ObjectID id ) { return alive(TheGameLogic->findObjectByID(id)); }))
			{
				++i;
				continue;
			}
			UABaseHold_callOff(r.planes[0]);
			s_raids.erase(s_raids.begin() + i);
		}
	}

	/// shells that come down steeply out of the sky of the own side
	void shell( Player *player, const Coord3D& to, UnsignedInt late, UnsignedInt lasts, const char *load, const char *hit, const char *fx )
	{
		Coord3D from = to;
		from.x += UAHud_side(player) == 1 ? -260.0f : 260.0f;
		from.z += 700.0f;
		UASuper_fall(load, hit, fx, player, from, to, TheGameLogic->getFrame() + late, lasts);
	}

	void homing( const char *load, const char *hit, Player *player, const Coord3D& from, const Object *target, UnsignedInt late, Real speed )
	{
		if (Object *obj = make(load, player, from))
		{
			const UnsignedInt starts = TheGameLogic->getFrame() + late;
			s_homing.push_back(Homing{ obj->getID(), target->getID(), *target->getPosition(), starts, starts + 20 * SECOND, hit, speed });
		}
	}

	Bool fly( Flier& f, Object *plane );

	Bool launch( Int card, Int grade, const char *model, Player *player, const Coord3D& at, Real speed, Real height, Real ring, UnsignedInt lasts, Real seconds, Real late = 0.0f, Real aside = 0.0f )
	{
		const Object *home = homeOf(player);
		if (!home)
			return FALSE;
		Flier f = { card, grade, INVALID_ID, player, *home->getPosition(), at, -late, speed, height, ring, TheGameLogic->getFrame() + lasts, 0, FALSE };
		f.from.y += aside;
		f.at.y += aside;
		Object *obj = make(model, player, f.from);
		if (!obj)
			return FALSE;
		if (!obj->isKindOf(KINDOF_UNATTACKABLE))	// the invisible jet and the quiet biplane: air defence does not see them
			obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_AIRBORNE_TARGET));
		f.id = obj->getID();
		// the stealth jet lets go 160 before the place, those that circle begin at their ring
		const Real skip = UAApproach_skip(flat(f.from, f.at) - (card == UACARD_STEALTH ? 160.0f : ring), speed, seconds);
		if (skip > 0.0f)
		{
			f.done += skip;
			fly(f, obj);
			UAApproach_appear(obj);
		}
		s_fliers.push_back(f);
		return TRUE;
	}

	/// what an aircraft does while it circles, and when it passes over the place
	void work( Flier& f, Object *plane )
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		const Real radius = radiusOf(f.card, f.grade);
		if (f.card == UACARD_GUNSHIP && frame >= f.next)
		{
			f.next = frame + 20;
			const std::vector<Object *> prey = enemies(f.owner, f.at, radius, []( const Object *obj ) { return !flies(obj) && !obj->isKindOf(KINDOF_UNATTACKABLE); });
			if (!prey.empty())
			{
				const Coord3D to = *prey[(frame / 20) % min(prey.size(), (size_t)4)]->getPosition();
				UASuper_fall(SHELL, GUN_HIT, SMALL_FX, f.owner, *plane->getPosition(), to, frame, 12);
			}
		}
		else if (f.card == UACARD_AWACS && frame >= f.next)
		{
			f.next = frame + (f.grade >= 3 ? 1 : 2) * SECOND;
			for (Object *obj : enemies(f.owner, f.at, radius, []( const Object *obj ) { return flies(obj); }))
				if (std::none_of(s_homing.begin(), s_homing.end(), [obj]( const Homing& h ) { return h.goal == obj->getID(); }))
				{
					homing(MISSILE, AIR_HIT, f.owner, *plane->getPosition(), obj, 0, 420.0f);
					break;
				}
		}
	}

	void over( Flier& f, Object *plane )
	{
		f.empty = TRUE;
		if (f.card == UACARD_STEALTH)
		{
			const std::vector<Object *> houses = enemies(f.owner, f.at, radiusOf(f.card, f.grade) + 40.0f, []( const Object *obj ) { return obj->isKindOf(KINDOF_STRUCTURE); });
			Coord3D to = houses.empty() ? f.at : *houses[0]->getPosition();
			to.z = ground(to.x, to.y);
			UASuper_fall(BOMB, HEAVY_HIT, BIG_FX, f.owner, *plane->getPosition(), to, TheGameLogic->getFrame(), 2 * SECOND);
			UABaseHold_warn(plane, to, radiusOf(f.card, f.grade), INVALID_ID, 2 * SECOND, f.card);			// nobody sees the jet, but everybody the bomb
		}
		else if (f.card == UACARD_BIPLANE)
		{
			squad(f.owner, f.at, "NKpGunner", 3);
			squad(f.owner, f.at, "NKpTankStriker", 3);
		}
	}

	/// FALSE = it is out of the picture
	Bool fly( Flier& f, Object *plane )
	{
		f.done += f.speed / SECOND;
		if (f.done < 0.0f)																					// the second and the third one start later
			return TRUE;
		const Real way = max(1.0f, flat(f.from, f.at)), ux = (f.at.x - f.from.x) / way, uy = (f.at.y - f.from.y) / way;
		Coord3D p = f.from;
		Coord2D ahead;
		ahead.x = ux;
		ahead.y = uy;
		const Real top = f.from.z + 15.0f + f.height * min(1.0f, f.done / 300.0f);
		if (f.ring > 0.0f && f.done > way - f.ring)
		{
			// the circle begins at its nearest point to home and is left there too
			const Real a = (f.done - way + f.ring) / f.ring, bx = -ux * Cos(a) + uy * Sin(a), by = -uy * Cos(a) - ux * Sin(a);
			p.x = f.at.x + f.ring * bx;
			p.y = f.at.y + f.ring * by;
			ahead.x = ux * Sin(a) + uy * Cos(a);
			ahead.y = uy * Sin(a) - ux * Cos(a);
			if (TheGameLogic->getFrame() < f.until)
				work(f, plane);
			else
				return FALSE;
		}
		else
		{
			p.x += ux * f.done;
			p.y += uy * f.done;
			if (f.ring <= 0.0f && !f.empty && f.done >= way - (f.card == UACARD_STEALTH ? 160.0f : 0.0f))
				over(f, plane);
		}
		p.z = max(top, ground(p.x, p.y) + 60.0f);
		plane->setPosition(&p);
		plane->setOrientation(ahead.toAngle());
		return f.done < way + 1500.0f || f.ring > 0.0f;
	}

	void moveFliers()
	{
		for (size_t i = 0; i < s_fliers.size(); )
		{
			Object *obj = TheGameLogic->findObjectByID(s_fliers[i].id);
			const Bool here = alive(obj);
			if (here && fly(s_fliers[i], obj))
			{
				++i;
				continue;
			}
			if (here)
				TheGameLogic->destroyObject(obj);
			s_fliers.erase(s_fliers.begin() + i);
		}
	}

	void moveHoming()
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		for (size_t i = 0; i < s_homing.size(); )
		{
			Homing& h = s_homing[i];
			Object *obj = TheGameLogic->findObjectByID(h.id), *goal = TheGameLogic->findObjectByID(h.goal);
			if (alive(goal))
				h.last = *goal->getPosition();
			if (!alive(obj) || frame > h.until)
			{
				if (alive(obj))
					TheGameLogic->destroyObject(obj);
				s_homing.erase(s_homing.begin() + i);
				continue;
			}
			if (frame < h.starts)
			{
				++i;
				continue;
			}
			Coord3D now = *obj->getPosition();
			const Real dx = h.last.x - now.x, dy = h.last.y - now.y, dz = h.last.z - now.z, d = sqrtf(dx * dx + dy * dy + dz * dz), step = h.speed / SECOND;
			if (d <= step + 5.0f)
			{
				if (alive(goal))
					strike(h.hit, obj, goal);
				if (const FXList *list = TheFXListStore->findFXList(SMALL_FX))
					FXList::doFXPos(list, &h.last);
				TheGameLogic->destroyObject(obj);
				s_homing.erase(s_homing.begin() + i);
				continue;
			}
			Coord2D ahead;
			ahead.x = dx;
			ahead.y = dy;
			now.x += dx * step / d;
			now.y += dy * step / d;
			now.z += dz * step / d;
			obj->setPosition(&now);
			if (dx * dx + dy * dy > 1.0f)
				obj->setOrientation(ahead.toAngle());
			++i;
		}
	}

	/// strip by strip away from the own side
	void moveRows()
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		for (size_t i = 0; i < s_rows.size(); )
		{
			Rows& r = s_rows[i];
			if (frame >= r.next)
			{
				const Real along = (r.row - 0.5f * (r.rows - 1)) * 52.0f;
				for (Int k = 0; k < r.wide; ++k)
				{
					const Real beside = (k - 0.5f * (r.wide - 1)) * (200.0f / r.wide) + ((r.row & 1) ? 12.0f : -12.0f);
					Coord3D to = r.at;
					to.x += r.ux * along - r.uy * beside;
					to.y += r.uy * along + r.ux * beside;
					to.z = ground(to.x, to.y);
					shell(r.owner, to, k * 3, SECOND, SHELL, ROW_HIT, SMALL_FX);
				}
				++r.row;
				r.next = frame + 2 * SECOND;
			}
			if (r.row >= r.rows)
				s_rows.erase(s_rows.begin() + i);
			else
				++i;
		}
	}

	/// the machines that believe the false order drive home, whatever their owner says
	void sendBack()
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		for (size_t i = 0; i < s_ordered.size(); )
		{
			Object *obj = TheGameLogic->findObjectByID(s_ordered[i].id);
			AIUpdateInterface *ai = alive(obj) ? obj->getAIUpdateInterface() : nullptr;
			const Object *home = ai ? homeOf(obj->getControllingPlayer()) : nullptr;
			if (!home || frame >= s_ordered[i].until)
			{
				if (ai)
					ai->aiIdle(CMD_FROM_AI);
				s_ordered.erase(s_ordered.begin() + i);
				continue;
			}
			if (frame % 10 == 3)
				ai->aiMoveToPosition(home->getPosition(), CMD_FROM_AI);
			++i;
		}
	}

	/// a row of concrete across the way from the own base
	/// the i-th block of a wall across the way from the own base
	Coord3D blockAt( const Object *home, Int i, Int blocks, const Coord3D& where )
	{
		Coord2D ahead;
		ahead.x = where.x - home->getPosition()->x;
		ahead.y = where.y - home->getPosition()->y;
		const Real d = max(1.0f, sqrtf(sqr(ahead.x) + sqr(ahead.y))), ux = ahead.x / d, uy = ahead.y / d;
		const Real beside = (i - 0.5f * (blocks - 1)) * 27.0f;
		Coord3D to = where;
		to.x -= uy * beside;
		to.y += ux * beside;
		to.z = ground(to.x, to.y);
		return to;
	}

	/// somebody stands there; seenBy: counts only what he can see
	Bool taken( const Coord3D& to, const Player *seenBy = nullptr )
	{
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (alive(obj) && !flies(obj) && !obj->isKindOf(KINDOF_PROJECTILE) && !obj->isKindOf(KINDOF_NO_COLLIDE) && !obj->isContained()
				&& (obj->isKindOf(KINDOF_VEHICLE) || obj->isKindOf(KINDOF_INFANTRY) || obj->isKindOf(KINDOF_STRUCTURE)) && flat(*obj->getPosition(), to) < 13.0f + obj->getGeometryInfo().getBoundingCircleRadius()
				&& (!seenBy || UACards_sees(seenBy, obj)))
				return TRUE;
		return FALSE;
	}

	Bool wall( Player *player, Int grade, const Coord3D& where )
	{
		const Object *home = homeOf(player);
		if (!home)
			return FALSE;
		const Int blocks = grade >= 2 ? 7 : 5;
		Coord2D ahead;
		ahead.x = where.x - home->getPosition()->x;
		ahead.y = where.y - home->getPosition()->y;
		Int stood = 0;
		for (Int i = 0; i < blocks; ++i)
		{
			const Coord3D to = blockAt(home, i, blocks, where);
			if (taken(to))
				continue;
			Object *block = make(grade >= 3 ? "UA_CardWallHard" : "UA_CardWall", player, to);
			if (!block)
				continue;
			block->setOrientation(ahead.toAngle());
			TheAI->pathfinder()->addObjectToPathfindMap(block);
			s_walls.push_back(Blocks{ block->getID(), TheGameLogic->getFrame() + 90 * SECOND });
			++stood;
		}
		return stood > 0;
	}

	void inform( Player *player, Int grade )
	{
		const Int side = UAHud_side(player);
		PlayerMaskType eyes = 0;
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			if (UAHud_side(ThePlayerList->getNthPlayer(i)) == side)
				eyes |= ThePlayerList->getNthPlayer(i)->getPlayerMask();
		const UnsignedInt until = TheGameLogic->getFrame() + (grade >= 2 ? 25 : 12) * SECOND;
		Coord3D middle;
		middle.zero();
		for (const Object *obj : enemies(player, middle, 1e9f, [grade]( const Object *obj ) { return isGun(obj) || (grade >= 3 && isMachine(obj)); }))
		{
			ThePartitionManager->doShroudReveal(obj->getPosition()->x, obj->getPosition()->y, 70.0f, eyes);
			s_seen.push_back(Seen{ *obj->getPosition(), eyes, until });
		}
	}

	Bool reserve( Player *player, Int grade )
	{
		const Object *home = homeOf(player);
		std::vector<Lost> mine;
		for (const Lost& l : s_lost)
			if (l.player == player->getPlayerIndex())
				mine.push_back(l);
		if (!home || mine.empty())
			return FALSE;
		std::stable_sort(mine.begin(), mine.end(), []( const Lost& a, const Lost& b ) { return a.price > b.price; });
		Coord3D gate = *home->getPosition();
		gate.x += UAHud_side(player) == 1 ? 90.0f : -90.0f;
		Int back = 0;
		for (size_t i = 0; i < mine.size() && back < grade; ++i)
			back += stand(mine[i].kind, player, gate, 300.0f) != nullptr;
		s_lost.erase(std::remove_if(s_lost.begin(), s_lost.end(), [player]( const Lost& l ) { return l.player == player->getPlayerIndex(); }), s_lost.end());
		return back > 0;
	}

	Bool isEscort( const Object *obj )
	{
		for (Int k = 0; k < UAESCORT_KINDS; ++k)
		{
			const ThingTemplate *t = UAEscort_drone(obj->getControllingPlayer(), k);
			if (t && obj->getTemplate()->isEquivalentTo(t))
				return TRUE;
		}
		return FALSE;
	}

	/// a drone that flies by itself, no escort of a machine; grade 3 takes ground robots too
	Bool isDrone( const Object *obj, Int grade )
	{
		if (isEscort(obj) || !obj->getAIUpdateInterface())
			return FALSE;
		if (obj->isKindOf(KINDOF_AIRCRAFT) || flies(obj))
			return UAJammer_isDrone(obj->getTemplate()) || obj->isKindOf(KINDOF_DRONE);
		return grade >= 3 && (obj->isKindOf(KINDOF_DRONE) || strstr(obj->getTemplate()->getName().str(), "Ugv"));
	}

	/// the trench of the own side that is nearest to the place
	Bool ownTrench( const Player *player, const Coord3D& where, Real within, Coord3D *out )
	{
		const UATrenchPlace *places = nullptr;
		const Int n = UATrench_all(&places);
		Real least = within;
		for (Int i = 0; i < n; ++i)
			if (places[i].holder == UAHud_side(player) && flat(places[i].at, where) < least)
			{
				least = flat(places[i].at, where);
				*out = places[i].at;
			}
		return least < within;
	}

	void words( UnicodeString *why, const wchar_t *text ) { if (why) *why = UnicodeString(text); }
}

//-------------------------------------------------------------------------------------------------
void UACards_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	if (frame != s_last + 1)										// another match or a loaded one
	{
		s_fliers.clear();
		s_homing.clear();
		s_lost.clear();
		s_ordered.clear();
		s_fast.clear();
		s_seen.clear();
		s_rows.clear();
		s_walls.clear();
		s_raids.clear();
		memset(s_cable, 0, sizeof(s_cable));
	}
	s_last = frame;
	if (!UALevels_on())
		return;
	moveFliers();
	watchRaids();
	moveHoming();
	moveRows();
	sendBack();
	s_fast.erase(std::remove_if(s_fast.begin(), s_fast.end(), [frame]( const Marked& m ) { return m.until <= frame; }), s_fast.end());
	s_lost.erase(std::remove_if(s_lost.begin(), s_lost.end(), [frame]( const Lost& l ) { return l.when + REMEMBERED <= frame; }), s_lost.end());
	for (size_t i = 0; i < s_seen.size(); )
		if (s_seen[i].until <= frame)
		{
			ThePartitionManager->undoShroudReveal(s_seen[i].at.x, s_seen[i].at.y, 70.0f, s_seen[i].eyes);
			s_seen.erase(s_seen.begin() + i);
		}
		else
			++i;
	for (size_t i = 0; i < s_walls.size(); )
	{
		Object *block = TheGameLogic->findObjectByID(s_walls[i].id);
		const Bool stands = alive(block);
		if (stands && s_walls[i].until > frame)
		{
			++i;
			continue;
		}
		if (stands)
			block->kill();
		s_walls.erase(s_walls.begin() + i);
	}
}

Bool UACards_use( Player *player, Int card, Int grade, const Coord3D& where, UnicodeString *why )
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	const Real radius = radiusOf(card, grade);
	const Object *home = homeOf(player);
	if (!home)
		return FALSE;
	const ObjectID first = TheGameLogic->getObjectIDCounter();
	const auto raid = [&]( Bool flies, Real seconds )
	{
		if (flies)
			warn(player, card, grade, where, first, seconds);
		return flies;
	};
	const auto cargo = [&]( Bool flies )
	{
		if (flies)
			signal(player, first);
		return flies;
	};
	switch (card)
	{
		case UACARD_COUNTER:
		{
			const std::vector<Object *> guns = enemies(player, where, radius, isGun);
			const Int shells = 6 + 4 * grade;
			for (Int i = 0; i < shells; ++i)
			{
				// without a gun the shells fall all over the circle, so nothing is told about what the player does not see
				Coord3D to = where;
				const Real r = radius * sqrtf((i + 0.5f) / shells), a = 2.4f * i;
				if (guns.empty()) { to.x += r * Cos(a); to.y += r * Sin(a); }
				else { to = *guns[i % guns.size()]->getPosition(); to.x += 9.0f * Cos(a); to.y += 9.0f * Sin(a); }
				to.z = ground(to.x, to.y);
				shell(player, to, SECOND + i * 5, SECOND, SHELL, SHELL_HIT, SMALL_FX);
			}
			return TRUE;
		}
		case UACARD_GARRISON:
		{
			Coord3D trench;
			if (!ownTrench(player, where, TRENCH_NEAR, &trench))
			{
				words(why, UA_T(L"\u0412\u0438\u0431\u0435\u0440\u0456\u0442\u044c \u0441\u0432\u0456\u0439 \u043e\u043a\u043e\u043f", L"Choose a trench of your side"));
				return FALSE;
			}
			trench.x += UAHud_side(player) == 1 ? -30.0f : 30.0f;
			squad(player, trench, "Ukraine_MilitiaRifleman", 2 + 2 * grade);
			squad(player, trench, "Ukraine_JavelinMissile", 1 + min(grade, 2));
			if (grade >= 3)
				squad(player, trench, "UA_MortarCrew", 1);
			return TRUE;
		}
		case UACARD_INFORMER: inform(player, grade); return TRUE;
		case UACARD_WARTHOG: return raid(planOf("Drop_A10ThunderboltRocketStrike", grade, player, where, JETS, LOW, FRAIL), JETS + ROCKETS_FLY);
		case UACARD_GUNSHIP: return raid(launch(card, grade, grade >= 3 ? "UA_CardGunshipHard" : "UA_CardGunship", player, where, 110.0f, 150.0f, 150.0f, (grade >= 2 ? 51 : 36) * SECOND, CIRCLERS), CIRCLERS);
		case UACARD_LEAFLETS:
			for (Int i = 0; i < grade; ++i)
				if (!plan("NT_SUPERWEAPON_LeafletDrop", player, where, BOMBERS, (i - 0.5f * (grade - 1)) * 110.0f, 0.0f, FRAIL))
					return FALSE;
			return raid(TRUE, BOMBERS + FLYERS_FALL);
		case UACARD_BRIMSTONE:
		{
			std::vector<Object *> prey = enemies(player, where, radius, isMachine);
			if (prey.empty())
			{
				words(why, UA_T(L"\u0422\u0443\u0442 \u043d\u0435\u043c\u0430 \u0432\u043e\u0440\u043e\u0436\u0438\u0445 \u043c\u0430\u0448\u0438\u043d", L"No enemy vehicles here"));
				return FALSE;
			}
			std::stable_sort(prey.begin(), prey.end(), []( const Object *a, const Object *b ) { return UASuper_priceSeen(a) > UASuper_priceSeen(b); });
			for (Int i = 0; i < 1 + grade; ++i)
			{
				Coord3D from = *prey[i % prey.size()]->getPosition();
				from.x += UAHud_side(player) == 1 ? -700.0f : 700.0f;
				from.z += 260.0f;
				homing(MISSILE, ROCKET_HIT, player, from, prey[i % prey.size()], i * 12, 260.0f);
			}
			return TRUE;
		}
		case UACARD_ALLIES: return cargo(planOf("NT_SUPERWEAPON_BlueDragonsParadrop", grade, player, where, CARGO));
		case UACARD_AWACS: return launch(card, grade, "UA_CardAwacs", player, where, 130.0f, 230.0f, 190.0f, (grade >= 2 ? 57 : 37) * SECOND, CIRCLERS);
		case UACARD_STEALTH:
		{
			Bool any = FALSE;
			for (Int i = 0; i < grade; ++i)
				any = launch(card, grade, "UA_CardStealth", player, where, 330.0f, 170.0f, 0.0f, 60 * SECOND, UNSEEN, i * 190.0f) || any;
			return any;
		}
		case UACARD_RESERVE:
			if (reserve(player, grade))
				return TRUE;
			words(why, UA_T(L"\u0417\u0430 \u043e\u0441\u0442\u0430\u043d\u043d\u044e \u0445\u0432\u0438\u043b\u0438\u043d\u0443 \u0432\u0438 \u043d\u0435 \u0432\u0442\u0440\u0430\u0442\u0438\u043b\u0438 \u043c\u0430\u0448\u0438\u043d", L"You have lost no vehicles in the last minute"));
			return FALSE;
		case UACARD_ORDER:
		{
			const std::vector<Object *> fooled = enemies(player, where, radius, isMachine);
			for (Object *obj : fooled)
			{
				s_ordered.push_back(Marked{ obj->getID(), frame + 4 * SECOND });
				Coord3D at = *obj->getPosition();
				at.z += 22.0f;
				TheInGameUI->addFloatingText(UnicodeString(UA_T(L"\u0424\u0430\u043b\u044c\u0448\u0438\u0432\u0438\u0439 \u043d\u0430\u043a\u0430\u0437: \u043d\u0430\u0437\u0430\u0434!", L"False order: fall back!")), &at, GameMakeColor(255, 170, 90, 255));
			}
			words(why, UA_T(L"\u0422\u0443\u0442 \u043d\u0435\u043c\u0430 \u0432\u043e\u0440\u043e\u0436\u0438\u0445 \u043c\u0430\u0448\u0438\u043d", L"No enemy vehicles here"));
			return !fooled.empty();
		}
		case UACARD_ROCKETS: return raid(planOf("Drop_SU25RocketStrike", grade, player, where, JETS, LOW, FRAIL), JETS + ROCKETS_FLY);
		case UACARD_BMD: return cargo(planOf("RF_Russia_SUPERWEAPON_TankParadrop", grade, player, where, CARGO));
		case UACARD_CABLE:
			s_cable[player->getPlayerIndex()].until = frame + (grade >= 2 ? 50 : 30) * SECOND;
			s_cable[player->getPlayerIndex()].friends = grade >= 3;
			return TRUE;
		case UACARD_CARPET:
			for (Int i = 0; i < grade; ++i)
				if (!plan("CN_SUPERWEAPON_ChinaCarpetBomb", player, where, BOMBERS, (i - 0.5f * (grade - 1)) * 90.0f, 0.0f, FRAIL))
					return FALSE;
			return raid(TRUE, BOMBERS + BOMBS_FALL);
		case UACARD_COLUMN:
		{
			Int n = 0;
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				if (alive(obj) && isMachine(obj) && obj->getControllingPlayer() == player && flat(*obj->getPosition(), where) < radius)
				{
					s_fast.push_back(Marked{ obj->getID(), frame + (grade >= 3 ? 50 : 30) * SECOND });
					++n;
				}
			words(why, UA_T(L"\u0422\u0443\u0442 \u043d\u0435\u043c\u0430 \u0432\u0430\u0448\u0438\u0445 \u043c\u0430\u0448\u0438\u043d", L"No vehicles of yours here"));
			return n > 0;
		}
		case UACARD_WALL:
			words(why, UA_T(L"\u0422\u0443\u0442 \u0434\u043b\u044f \u0441\u0442\u0456\u043d\u0438 \u043d\u0435\u043c\u0430 \u043c\u0456\u0441\u0446\u044f", L"No room for a wall here"));
			return wall(player, grade, where);
		case UACARD_FATEH:
		{
			UABaseHold_warn(home, where, radius, INVALID_ID, 2 * SECOND, card);
			Coord3D to = where;
			to.z = ground(to.x, to.y);
			shell(player, to, 0, 2 * SECOND, MISSILE, grade >= 2 ? "UA_CardFatehHitTwo" : FATEH_HIT, BIG_FX);
			if (grade >= 3)
				shell(player, to, SECOND, 2 * SECOND, MISSILE, "UA_CardFatehHitTwo", BIG_FX);
			return TRUE;
		}
		case UACARD_HATCH: return planOf("IN_SUPERWEAPON_RebelAmbush", grade, player, where, 0.0f);
		case UACARD_MAGNET:
		{
			const std::vector<Object *> drones = enemies(player, where, radius, [grade]( const Object *obj ) { return isDrone(obj, grade); });
			for (Object *obj : drones)
			{
				obj->setTeam(player->getDefaultTeam());
				if (AIUpdateInterface *ai = obj->getAIUpdateInterface())
					ai->aiIdle(CMD_FROM_AI);
			}
			words(why, UA_T(L"\u0422\u0443\u0442 \u043d\u0435\u043c\u0430 \u0432\u043e\u0440\u043e\u0436\u0438\u0445 \u0434\u0440\u043e\u043d\u0456\u0432", L"No enemy drones here"));
			return !drones.empty();
		}
		case UACARD_BARRAGE:
		{
			const Real d = max(1.0f, flat(*home->getPosition(), where));
			s_rows.push_back(Rows{ player, where, (where.x - home->getPosition()->x) / d, (where.y - home->getPosition()->y) / d, 0, grade >= 2 ? 7 : 5, grade >= 3 ? 9 : 6, frame + SECOND });
			UABaseHold_warn(home, where, radius, INVALID_ID, 2 * SECOND, card);
			return TRUE;
		}
		case UACARD_BIPLANE:
		{
			Bool any = FALSE;
			for (Int i = 0; i < grade; ++i)
				any = launch(card, grade, "UA_CardBiplane", player, where, 90.0f, 70.0f, 0.0f, 90 * SECOND, QUIET, i * 60.0f, (i - 0.5f * (grade - 1)) * 70.0f) || any;
			return cargo(any);
		}
		case UACARD_QUAKE:
		{
			const std::vector<Object *> shaken = enemies(player, where, radius, isMachine);
			for (Object *obj : shaken)
				obj->setDisabledUntil(DISABLED_HELD, frame + (grade >= 3 ? 10 : 6) * SECOND);
			Coord3D at = where;
			at.z = ground(at.x, at.y);
			if (const FXList *list = TheFXListStore->findFXList("FX_UA_CardQuake"))
				FXList::doFXPos(list, &at);
			return TRUE;
		}
	}
	return FALSE;
}

Int UACards_trenches( const Player *player, Int card, const Coord3D& where, Coord3D out[], Int most, Int *chosen )
{
	*chosen = -1;
	if (card != UACARD_GARRISON)
		return 0;
	Coord3D best;
	const Bool any = ownTrench(player, where, TRENCH_NEAR, &best);
	const UATrenchPlace *places = nullptr;
	const Int all = UATrench_all(&places);
	Int n = 0;
	for (Int i = 0; i < all && n < most; ++i)
	{
		if (places[i].holder != UAHud_side(player))
			continue;
		if (any && places[i].at.x == best.x && places[i].at.y == best.y)
			*chosen = n;
		out[n++] = places[i].at;
	}
	return n;
}

Bool UACards_sees( const Player *player, const Object *obj )
{
	return obj->getShroudedStatus(player->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR && (!obj->testStatus(OBJECT_STATUS_STEALTHED) || obj->testStatus(OBJECT_STATUS_DETECTED));
}

Bool UACards_mayUse( const Player *player, Int card, Int grade, const Coord3D *where, UnicodeString *why )
{
	const Object *home = homeOf(player);
	if (!home)
	{
		words(why, UA_T(L"\u041f\u043e\u0442\u0440\u0456\u0431\u0435\u043d \u0448\u0442\u0430\u0431", L"You need a headquarters"));
		return FALSE;
	}
	const Real radius = radiusOf(card, grade);
	const Bool clear = where && ThePartitionManager->getShroudStatusForPlayer(player->getPlayerIndex(), where) == CELLSHROUD_CLEAR;
	const auto seen = [player]( const std::vector<Object *>& found ) { return std::any_of(found.begin(), found.end(), [player]( const Object *obj ) { return UACards_sees(player, obj); }); };
	switch (card)
	{
		case UACARD_GARRISON:
		{
			Coord3D trench;
			if (ownTrench(player, where ? *where : *home->getPosition(), where ? TRENCH_NEAR : 1e9f, &trench))
				return TRUE;
			words(why, where ? UA_T(L"\u0412\u0438\u0431\u0435\u0440\u0456\u0442\u044c \u0441\u0432\u0456\u0439 \u043e\u043a\u043e\u043f", L"Choose a trench of your side") : UA_T(L"\u0423 \u0432\u0430\u0448\u043e\u0457 \u0441\u0442\u043e\u0440\u043e\u043d\u0438 \u043d\u0435\u043c\u0430\u0454 \u043e\u043a\u043e\u043f\u0456\u0432", L"Your side holds no trench"));
			return FALSE;
		}
		case UACARD_BRIMSTONE: case UACARD_ORDER:
			if (!clear || seen(enemies(player, *where, radius, isMachine)))
				return TRUE;
			words(why, UA_T(L"\u0412\u043e\u0440\u043e\u0436\u0438\u0445 \u043c\u0430\u0448\u0438\u043d \u0442\u0443\u0442 \u043d\u0435 \u0432\u0438\u0434\u043d\u043e", L"No enemy vehicles in sight here"));
			return FALSE;
		case UACARD_MAGNET:
			if (!clear || seen(enemies(player, *where, radius, [grade]( const Object *obj ) { return isDrone(obj, grade); })))
				return TRUE;
			words(why, UA_T(L"\u0412\u043e\u0440\u043e\u0436\u0438\u0445 \u0434\u0440\u043e\u043d\u0456\u0432 \u0442\u0443\u0442 \u043d\u0435 \u0432\u0438\u0434\u043d\u043e", L"No enemy drones in sight here"));
			return FALSE;
		case UACARD_RESERVE:
			if (std::any_of(s_lost.begin(), s_lost.end(), [player]( const Lost& l ) { return l.player == player->getPlayerIndex(); }))
				return TRUE;
			words(why, UA_T(L"\u0417\u0430 \u043e\u0441\u0442\u0430\u043d\u043d\u044e \u0445\u0432\u0438\u043b\u0438\u043d\u0443 \u0432\u0438 \u043d\u0435 \u0432\u0442\u0440\u0430\u0442\u0438\u043b\u0438 \u043c\u0430\u0448\u0438\u043d", L"You have lost no vehicles in the last minute"));
			return FALSE;
		case UACARD_COLUMN:
			for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				if (alive(obj) && isMachine(obj) && obj->getControllingPlayer() == player && (!where || flat(*obj->getPosition(), *where) < radius))
					return TRUE;
			words(why, where ? UA_T(L"\u0422\u0443\u0442 \u043d\u0435\u043c\u0430\u0454 \u0432\u0430\u0448\u0438\u0445 \u043c\u0430\u0448\u0438\u043d", L"No vehicles of yours here") : UA_T(L"\u0423 \u0432\u0430\u0441 \u043d\u0435\u043c\u0430\u0454 \u043c\u0430\u0448\u0438\u043d", L"You have no vehicles"));
			return FALSE;
		case UACARD_WALL:
		{
			const Int blocks = grade >= 2 ? 7 : 5;
			for (Int i = 0; i < blocks; ++i)
				if (!where || !taken(blockAt(home, i, blocks, *where), player))
					return TRUE;
			words(why, UA_T(L"\u0422\u0443\u0442 \u0434\u043b\u044f \u0441\u0442\u0456\u043d\u0438 \u043d\u0435\u043c\u0430\u0454 \u043c\u0456\u0441\u0446\u044f", L"No room for a wall here"));
			return FALSE;
		}
		default:
			return TRUE;
	}
}

/// a bot uses a card where it helps; every place is one that this bot could know
Bool UACards_botWants( Player *player, Int card, Int grade, Coord3D *where )
{
	const Int side = UAHud_side(player);
	const Real radius = radiusOf(card, grade);
	Coord3D middle;
	middle.zero();
	switch (card)
	{
		case UACARD_RESERVE:
			return std::any_of(s_lost.begin(), s_lost.end(), [player]( const Lost& l ) { return l.player == player->getPlayerIndex() && l.price >= 900; });
		case UACARD_CABLE: return TheGameLogic->getFrame() > 5 * 60 * SECOND;
		case UACARD_INFORMER: return TheGameLogic->getFrame() > 4 * 60 * SECOND;
		case UACARD_GARRISON: case UACARD_WALL:
		{
			// the front trench that the enemy is close to
			const UATrenchPlace *places = nullptr;
			const Int n = UATrench_all(&places);
			for (Int i = 0; i < n; ++i)
				if (places[i].holder == side && enemies(player, places[i].at, 420.0f, []( const Object *obj ) { return isMachine(obj) || obj->isKindOf(KINDOF_INFANTRY); }).size() >= 3)
				{
					*where = places[i].at;
					if (card == UACARD_WALL)
						where->x += side == 1 ? 130.0f : -130.0f;
					return TRUE;
				}
			return FALSE;
		}
		case UACARD_COLUMN:
		{
			for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				if (!alive(obj) || !isMachine(obj) || obj->getControllingPlayer() != player || !obj->getAIUpdateInterface()->isMoving())
					continue;
				Int n = 0;
				for (const Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
					n += alive(o) && isMachine(o) && o->getControllingPlayer() == player && o->getAIUpdateInterface()->isMoving() && flat(*o->getPosition(), *obj->getPosition()) < radius;
				if (n >= 4)
				{
					*where = *obj->getPosition();
					return TRUE;
				}
			}
			return FALSE;
		}
		case UACARD_MAGNET: case UACARD_AWACS: case UACARD_LEAFLETS: case UACARD_COUNTER:
		{
			const std::vector<Object *> all = enemies(player, middle, 1e9f, [card, grade]( const Object *obj )
				{ return card == UACARD_MAGNET ? isDrone(obj, grade) : card == UACARD_AWACS ? flies(obj) : card == UACARD_LEAFLETS ? obj->isKindOf(KINDOF_INFANTRY) : isGun(obj); });
			size_t most = card == UACARD_LEAFLETS ? 5 : 1;
			Bool found = FALSE;
			for (const Object *a : all)
			{
				if (a->getShroudedStatus(player->getPlayerIndex()) > OBJECTSHROUD_PARTIAL_CLEAR)
					continue;
				const size_t n = std::count_if(all.begin(), all.end(), [a, radius]( const Object *b ) { return flat(*a->getPosition(), *b->getPosition()) < radius; });
				if (n > most)
				{
					most = n;
					*where = *a->getPosition();
					found = TRUE;
				}
			}
			return found;
		}
		case UACARD_STEALTH:
		{
			const std::vector<Object *> houses = enemies(player, *homeOf(player)->getPosition(), 1e9f, []( const Object *obj ) { return obj->isKindOf(KINDOF_STRUCTURE) && !obj->isKindOf(KINDOF_COMMANDCENTER) && obj->isKindOf(KINDOF_SCORE); });
			if (houses.empty())
				return FALSE;
			*where = *houses[0]->getPosition();
			return TRUE;
		}
		default:
			return homeOf(player) && UAOtaman::strikePlace(side, max(90.0f, radius), where);
	}
}

Real UACards_radius( Int card, Int grade ) { return card >= 0 && card < UALEVELS_ALL ? radiusOf(card, grade) : 0.0f; }
UnsignedInt UACards_again( Int card ) { return KINDS[card].again * SECOND; }

void UACards_killed( const Object *victim )
{
	const Player *owner = victim ? victim->getControllingPlayer() : nullptr;
	if (!UALevels_on() || !owner || !isMachine(victim) || victim->isKindOf(KINDOF_DRONE) || victim->isKindOf(KINDOF_FS_SUPERWEAPON) || UALevels_grade(owner, UACARD_RESERVE) == 0)
		return;
	const Int price = victim->getTemplate()->calcCostToBuild(owner);
	if (price > 0 && price <= DEAREST_BACK)
		s_lost.push_back(Lost{ owner->getPlayerIndex(), victim->getTemplate(), price, TheGameLogic->getFrame() });
}

Real UACards_speed( const Object *obj )
{
	for (const Marked& m : s_fast)
		if (m.id == obj->getID())
			return FAST;
	return 1.0f;
}

Bool UACards_offRadar( const Object *obj )
{
	const Int mine = UAHud_side(ThePlayerList->getLocalPlayer()), his = UAHud_sideOfObject(obj);
	if (mine == 0 || his == 0 || mine == his || obj->isKindOf(KINDOF_STRUCTURE))
		return FALSE;
	const UnsignedInt frame = TheGameLogic->getFrame();
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		if (s_cable[i].until > frame && (obj->getControllingPlayer() == ThePlayerList->getNthPlayer(i) || (s_cable[i].friends && UAHud_side(ThePlayerList->getNthPlayer(i)) == his)))
			return TRUE;
	return FALSE;
}
