// UA build, Rubizh map: soldiers and guns fire at FPV drones, see UADroneShot.h.
// Game logic: runs the same way on every computer.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <map>
#include <set>
#include <utility>
#include <vector>

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/FXList.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UASound.h"
#include "GameClient/UAWatch.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/MissileAIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/UADroneShot.h"
#include "GameLogic/UARescue.h"
#include "GameLogic/Weapon.h"

namespace
{
	const Int MAN_HITS = 2;						///< percent, for one soldier and one flight past him: five of them stop about 10 % of the drones, ten 18 %
	const Int GUN_HITS = 25;					///< percent, for a gun against aircraft. Drones that are units it hits with its own fire, these only here
	const Int MOST_MEN = 10;					///< so many soldiers fire at one drone, a crowd is no shield
	const Real MAN_REACH = 75.0f, MAN_STEP = 10.0f;		///< plus 0 to 4 steps: they do not all fire in the same moment
	const Real GUN_REACH = 160.0f;
	const Int MOST_SHOTGUNS = 2;				///< so many of them fire at one drone: 64 % together
	const Real SHOTGUN_REACH = 100.0f;		///< plus the same steps: further than a rifle is any use
	const Int MOST_JAMMERS = 2;				///< 84 % together
	const Real JAMMER_REACH = 200.0f;		///< twice the shotgun
	const UnsignedInt JAMMER_AGAIN = 10 * LOGICFRAMES_PER_SECOND;		///< its battery
	const UnsignedInt JAMMER_HOLDS = 6;	///< frames that he keeps it on the drone before the drone falls
	const UnsignedInt FALLS = 6 * LOGICFRAMES_PER_SECOND;	///< at the longest
	const UnsignedInt SHOWS = LOGICFRAMES_PER_SECOND;		///< the gun stays in his hands after a shot, picture only
	const UnsignedInt TRAIL = 15;			///< frames between two marks of where a drone flies
	const UnsignedInt FACED = 180 * LOGICFRAMES_PER_SECOND;	///< bots arm themselves so long after the last drone of the other side
	const UnsignedInt AGAIN = 4 * LOGICFRAMES_PER_SECOND;		///< until the same soldier or gun tries again: longer than a drone takes to fly past
	const Int EVERY = 3;							///< frames between two looks
	const Int ROUNDS = 4, BETWEEN = 2;		///< of one burst, frames between them; the last round is the one that hits
	const Real LOW = 3.0f;						///< a drone that sits on the ground is no target

	struct Burst
	{
		ObjectID who, drone;
		const WeaponTemplate *weapon;
		UnsignedInt begun;
		Bool hits, posed;
		Int gun;
	};
	struct Tried { ObjectID who; UnsignedInt since, until; };
	struct Fired { ObjectID drone; Int by[UADRONESHOT_GUNS]; };		///< soldiers with their own weapon, with a shotgun, with a jammer rifle
	struct Mark { ObjectID drone; Int side; Real x, y; UnsignedInt frame; };		///< a drone flew here against this side
	struct Falls { ObjectID drone; UnsignedInt until; };

	std::vector<Burst> s_bursts;
	std::vector<Tried> s_tried;
	std::vector<Fired> s_fired;
	std::map<ObjectID, Int> s_guns;				///< who carries a shotgun or a jammer rifle, until he dies
	std::vector<Mark> s_marks;						///< where drones flew in the last minutes: bots arm themselves there
	std::set<std::pair<ObjectID, ObjectID>> s_told;		///< self-test: armed man and drone already reported
	std::vector<Falls> s_falls;						///< jammed drones on their way down
	UnsignedInt s_faced[3] = {};					///< frame of the last drone that flew against this side
	UnsignedInt s_last = 0;
	Int s_forced = -1;
	Int s_seen = 0, s_rolls = 0, s_down = 0;		///< self-test

	Bool alive( const Object *obj ) { return obj && !obj->isEffectivelyDead() && !obj->isDestroyed(); }

	Bool falling( ObjectID drone )
	{
		for (const Falls& f : s_falls)
			if (f.drone == drone)
				return TRUE;
		return FALSE;
	}

	Bool flying( const Object *obj )
	{
		return alive(obj) && !obj->testStatus(OBJECT_STATUS_MISSILE_KILLING_SELF) && obj->getHeightAboveTerrain() > LOW && !falling(obj->getID());
	}

	/// what he can fire with at a drone, nullptr = nothing
	const WeaponTemplate *weaponOf( const Object *obj, Bool isMan )
	{
		for (Int slot = PRIMARY_WEAPON; slot < WEAPONSLOT_COUNT; ++slot)
		{
			const Weapon *weapon = obj->getWeaponInWeaponSlot((WeaponSlotType)slot);
			const WeaponTemplate *t = weapon ? weapon->getTemplate() : nullptr;
			if (!t || t->getProjectileTemplate() || t->getLaserName().isNotEmpty())
				continue;
			const DamageType kind = t->getDamageType();
			if (kind != DAMAGE_SMALL_ARMS && kind != DAMAGE_GATTLING && kind != DAMAGE_COMANCHE_VULCAN)
				continue;
			if (isMan || (t->getAntiMask() & WEAPON_ANTI_AIRBORNE_VEHICLE))
				return t;
		}
		return nullptr;
	}

	Bool ready( const Object *obj, Bool isMan )
	{
		if (!alive(obj) || obj->isDisabled() || obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SOLD) || obj->testStatus(OBJECT_STATUS_STEALTHED))
			return FALSE;
		if (const Object *in = obj->getContainedBy())		// from a trench or a house he fires, from a lorry he does not
		{
			if (!in->isKindOf(KINDOF_STRUCTURE) || !in->getContain() || !in->getContain()->isPassengerAllowedToFire(obj->getID()))
				return FALSE;
		}
		if (!isMan)
			return TRUE;
		const AIUpdateInterface *ai = obj->getAIUpdateInterface();
		return ai && !ai->isMoving() && !UARescue_busy(obj->getID());
	}

	Bool hasTried( ObjectID who )
	{
		for (const Tried& t : s_tried)
			if (t.who == who)
				return TRUE;
		return FALSE;
	}

	Fired& firedAt( ObjectID drone )
	{
		for (Fired& f : s_fired)
			if (f.drone == drone)
				return f;
		s_fired.push_back(Fired{ drone, { 0, 0, 0 } });
		++s_seen;
		return s_fired.back();
	}

	void look()
	{
		static std::vector<Object *> drones;
		drones.clear();
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if ((obj->isKindOf(KINDOF_PROJECTILE) || obj->isKindOf(KINDOF_AIRCRAFT)) && UADroneShot_isFpv(obj->getTemplate()) && UAHud_sideOfObject(obj) != 0 && flying(obj))
				drones.push_back(obj);
		if (drones.empty())
			return;
		for (const Object *drone : drones)
		{
			const Int side = 3 - UAHud_sideOfObject(drone);
			s_faced[side] = TheGameLogic->getFrame();
			if (TheGameLogic->getFrame() % TRAIL == 0)
				s_marks.push_back(Mark{ drone->getID(), side, drone->getPosition()->x, drone->getPosition()->y, TheGameLogic->getFrame() });
		}
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			const Bool isMan = obj->isKindOf(KINDOF_INFANTRY);
			if ((!isMan && !obj->isKindOf(KINDOF_VEHICLE) && !obj->isKindOf(KINDOF_STRUCTURE)) || obj->isKindOf(KINDOF_AIRCRAFT) || obj->isKindOf(KINDOF_PROJECTILE))
				continue;
			const Int side = UAHud_sideOfObject(obj);
			if (side == 0)
				continue;
			const Int gun = isMan ? UADroneShot_gun(obj->getID()) : 0;
			const Real reach = isMan ? (gun == UADRONESHOT_JAMGUN ? JAMMER_REACH : gun ? SHOTGUN_REACH : MAN_REACH) + MAN_STEP * ((UnsignedInt)obj->getID() % 5) : GUN_REACH;
			for (Object *drone : drones)
			{
				const Coord3D& at = *drone->getPosition(), &from = *obj->getPosition();
				if (UAHud_sideOfObject(drone) != 3 - side || sqr(at.x - from.x) + sqr(at.y - from.y) > reach * reach || (!isMan && !drone->isKindOf(KINDOF_PROJECTILE)))
					continue;
				if (hasTried(obj->getID()))
					break;
				const WeaponTemplate *weapon = weaponOf(obj, isMan);
				if (!weapon || !ready(obj, isMan))
				{
					if (gun && UASelfTest_on() && s_told.insert({ obj->getID(), drone->getID() }).second)
						fprintf(stderr, "[FPV] frame %u: %u has a gun, but %s, drone %u is %.0f away\n", TheGameLogic->getFrame(), (UnsignedInt)obj->getID(),
							!weapon ? "no rifle" : obj->getContainedBy() ? "sits inside" : obj->getAIUpdateInterface() && obj->getAIUpdateInterface()->isMoving() ? "walks" : "is busy", (UnsignedInt)drone->getID(), sqrtf(sqr(at.x - from.x) + sqr(at.y - from.y)));
					break;
				}
				Fired& fired = firedAt(drone->getID());
				if ((isMan && fired.by[gun] >= (gun == UADRONESHOT_JAMGUN ? MOST_JAMMERS : gun ? MOST_SHOTGUNS : MOST_MEN)) || !ThePartitionManager->isClearLineOfSightTerrain(obj, from, drone, at))
					continue;
				fired.by[gun] += isMan ? 1 : 0;
				const Int chance = s_forced >= 0 ? s_forced : gun ? UADroneShot_percent(gun) : isMan ? MAN_HITS : GUN_HITS;
				const Int roll = GameLogicRandomValue(1, 100);
				++s_rolls;
				const UnsignedInt now = TheGameLogic->getFrame();
				if (UASelfTest_on())				// both computers of a network match must print the same lines
					fprintf(stderr, "[FPV] frame %u: %s %u fires at %s %u, %.0f away, roll %d of %d\n", now, obj->getTemplate()->getName().str(), (UnsignedInt)obj->getID(),
						drone->getTemplate()->getName().str(), (UnsignedInt)drone->getID(), sqrtf(sqr(at.x - from.x) + sqr(at.y - from.y)), roll, chance);
				s_tried.push_back(Tried{ obj->getID(), now, now + (gun == UADRONESHOT_JAMGUN ? JAMMER_AGAIN : AGAIN) });
				// who has nothing else to do turns to it; who fights only spares it a burst
				AIUpdateInterface *ai = obj->getAIUpdateInterface();
				const Bool posed = isMan && !obj->isContained() && ai && ai->isIdle() && !ai->getCurrentVictim();
				if (posed)
				{
					Coord2D way;
					way.x = at.x - from.x;
					way.y = at.y - from.y;
					obj->setOrientation(way.toAngle());
					obj->setModelConditionState(MODELCONDITION_FIRING_A);
				}
				s_bursts.push_back(Burst{ obj->getID(), drone->getID(), weapon, now, roll <= chance, posed, gun });
				break;
			}
		}
	}

	/// the picture and the sound of one round, no logic
	void fire( const Object *man, const Object *drone, const WeaponTemplate *weapon, Bool first, Int gun )
	{
		if (man->getShroudedStatus(ThePlayerList->getLocalPlayer()->getPlayerIndex()) > OBJECTSHROUD_PARTIAL_CLEAR)
			return;
		Coord3D from = *man->getPosition();
		from.z += man->isKindOf(KINDOF_INFANTRY) ? 8.0f : 0.8f * man->getGeometryInfo().getMaxHeightAbovePosition();
		if (gun == UADRONESHOT_JAMGUN)			// no flash and no bullets, only its hum
		{
			UASound_at("UA_JamGun", from, "UA_JammerWorks");
			return;
		}
		FXList::doFXPos(weapon->getFireFX(man->getVeterancyLevel()), &from, man->getTransformMatrix(), weapon->getWeaponSpeed(), drone->getPosition());
		if (gun)
			UASound_at("UA_DroneGun", from, weapon->getFireSound().getEventName().str());
		else if (first)
		{
			AudioEventRTS sound = weapon->getFireSound();
			sound.setPosition(&from);
			TheAudio->addAudioEvent(&sound);
		}
	}

	void blowUp( const Object *man, Object *drone )
	{
		++s_down;
		const Coord3D at = *drone->getPosition();
		if (UASelfTest_on())
			fprintf(stderr, "[FPV] frame %u: %s %u is shot down by %u, %.0f above the ground\n", TheGameLogic->getFrame(), drone->getTemplate()->getName().str(), (UnsignedInt)drone->getID(),
				(UnsignedInt)man->getID(), drone->getHeightAboveTerrain());
		if (drone->getShroudedStatus(ThePlayerList->getLocalPlayer()->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR)
			FXList::doFXPos(TheFXListStore->findFXList("WeaponFX_UA_FpvHit"), &at);
		if (TheInGameUI && man->getControllingPlayer() && man->getControllingPlayer()->isLocalPlayer())
			TheInGameUI->addFloatingText(UnicodeString(UA_T(L"\u0414\u0440\u043e\u043d \u0437\u0431\u0438\u0442\u043e", L"Drone shot down")), &at, GameMakeColor(140, 214, 104, 255));
		DamageInfo hit;
		hit.in.m_damageType = DAMAGE_UNRESISTABLE;
		hit.in.m_deathType = DEATH_NORMAL;				// not DETONATED: the warhead does nothing to those below
		hit.in.m_sourceID = man->getID();
		hit.in.m_sourcePlayerMask = man->getControllingPlayer() ? man->getControllingPlayer()->getPlayerMask() : 0;
		hit.in.m_amount = 10.0f * drone->getBodyModule()->getMaxHealth();
		drone->attemptDamage(&hit);
	}

	/// its radio is dead: it drops with its warhead, which goes off where it lands
	void bringDown( const Object *man, Object *drone )
	{
		++s_down;
		const Coord3D at = *drone->getPosition();
		if (UASelfTest_on())
			fprintf(stderr, "[FPV] frame %u: %s %u is jammed by %u and falls, %.0f above the ground\n", TheGameLogic->getFrame(), drone->getTemplate()->getName().str(), (UnsignedInt)drone->getID(),
				(UnsignedInt)man->getID(), drone->getHeightAboveTerrain());
		if (drone->getShroudedStatus(ThePlayerList->getLocalPlayer()->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR)
			for (const char *name : { "SparksMedium", "SparksSmall" })		// its electronics; the big ring of the jammer tanks hid the drone
				if (const ParticleSystemTemplate *sparks = TheParticleSystemManager->findTemplate(name))
					if (ParticleSystem *system = TheParticleSystemManager->createParticleSystem(sparks))
						system->setPosition(&at);
		if (TheInGameUI && man->getControllingPlayer() && man->getControllingPlayer()->isLocalPlayer())
			TheInGameUI->addFloatingText(UnicodeString(UA_T(L"\u0414\u0440\u043e\u043d \u0437\u0430\u0433\u043b\u0443\u0448\u0435\u043d\u043e", L"Drone jammed")), &at, GameMakeColor(130, 200, 255, 255));
		if (drone->isKindOf(KINDOF_PROJECTILE))
		{
			if (MissileAIUpdate *missile = dynamic_cast<MissileAIUpdate *>(drone->getAIUpdateInterface()))
				missile->uaFall();
		}
		PhysicsBehavior *physics = drone->getPhysics();
		if (physics)
		{
			// it tumbles, to one side or the other
			physics->setAllowToFall(TRUE);
			physics->setRollRate(drone->getID() & 1 ? 0.16f : -0.16f);
			physics->setPitchRate(0.09f);
		}
		UAWatch_jammed(drone);
		s_falls.push_back(Falls{ drone->getID(), TheGameLogic->getFrame() + FALLS });
	}

	/// what a falling drone that is a unit has come down on, itself = the ground, nullptr = it is still in the air
	const Object *landedOn( const Object *drone )
	{
		if (drone->getHeightAboveTerrain() <= 1.5f)
			return drone;
		SimpleObjectIterator *near_ = ThePartitionManager->iterateObjectsInRange(drone, 5.0f, FROM_BOUNDINGSPHERE_2D);
		MemoryPoolObjectHolder hold(near_);
		for (const Object *other = near_->first(); other; other = near_->next())
			if (alive(other) && !other->isKindOf(KINDOF_PROJECTILE) && !other->isKindOf(KINDOF_AIRCRAFT) && !other->getContainedBy()
					&& ThePartitionManager->geomCollidesWithGeom(drone->getPosition(), drone->getGeometryInfo(), drone->getOrientation(), other->getPosition(), other->getGeometryInfo(), other->getOrientation()))
				return other;
		return nullptr;
	}

	/// FALSE = it is down. The missile ones fall and go off by themselves (MissileAIUpdate), the units here
	Bool fall( const Falls& f )
	{
		Object *drone = TheGameLogic->findObjectByID(f.drone);
		if (!alive(drone))
			return FALSE;
		if (drone->isKindOf(KINDOF_PROJECTILE))
			return !drone->testStatus(OBJECT_STATUS_MISSILE_KILLING_SELF);
		drone->setDisabledUntil(DISABLED_FREEFALL, TheGameLogic->getFrame() + 3);
		const Object *on = landedOn(drone);
		if (!on && TheGameLogic->getFrame() < f.until)
			return TRUE;
		if (UASelfTest_on())
			fprintf(stderr, "[FPV] frame %u: %s %u goes off on %s\n", TheGameLogic->getFrame(), drone->getTemplate()->getName().str(), (UnsignedInt)drone->getID(), on && on != drone ? on->getTemplate()->getName().str() : "the ground");
		const Coord3D at = *drone->getPosition();
		if (const Weapon *weapon = drone->getWeaponInWeaponSlot(PRIMARY_WEAPON))
			TheWeaponStore->createAndFireTempWeapon(weapon->getTemplate(), drone, &at);
		if (alive(drone))
			drone->kill(DAMAGE_UNRESISTABLE, DEATH_SUICIDED);
		return FALSE;
	}

	/// FALSE = it is over
	Bool goOn( const Burst& b )
	{
		const UnsignedInt age = TheGameLogic->getFrame() - b.begun;
		Object *man = TheGameLogic->findObjectByID(b.who), *drone = TheGameLogic->findObjectByID(b.drone);
		const Bool there = alive(man) && flying(drone), jams = b.gun == UADRONESHOT_JAMGUN;
		const UnsignedInt end = jams ? JAMMER_HOLDS : (UnsignedInt)((ROUNDS - 1) * BETWEEN);
		const Bool last = age == end, before = age < end;
		if (there && (before || last) && (jams ? age == 0 : b.gun ? age == 0 || last : age % BETWEEN == 0))		// two loud shots instead of a burst
			fire(man, drone, b.weapon, age == 0, b.gun);
		if (there && last && b.hits)
			jams ? bringDown(man, drone) : blowUp(man, drone);
		if (there && before)
			return TRUE;
		// with the gun he stays at the ready for a moment, or nobody would see him raise it
		if (b.gun && b.posed && age < SHOWS && alive(man) && man->getAIUpdateInterface() && !man->getAIUpdateInterface()->isMoving() && !man->getAIUpdateInterface()->getCurrentVictim())
			return TRUE;
		if (b.posed && man && !(man->getAIUpdateInterface() && man->getAIUpdateInterface()->getCurrentVictim()))
			man->clearModelConditionState(MODELCONDITION_FIRING_A);
		return FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
Bool UADroneShot_isFpv( const ThingTemplate *kind )
{
	static const char *const NAMES[] = { "UA_FpvDrone", "UA_FpvPilotDrone", "RF_FpvDrone", "IN_FpvDrone" };
	for (const char *name : NAMES)
		if (kind && kind->getName() == name)
			return TRUE;
	return FALSE;
}

Int UADroneShot_gun( ObjectID man )
{
	if (s_guns.empty())
		return 0;
	const auto it = s_guns.find(man);
	return it == s_guns.end() ? 0 : it->second;
}

Int UADroneShot_percent( Int gun ) { return gun == UADRONESHOT_JAMGUN ? UADRONESHOT_JAMMER : UADRONESHOT_SHOTGUN; }

Bool UADroneShot_mayCarry( const Object *man )
{
	return alive(man) && man->isKindOf(KINDOF_INFANTRY) && !man->getContainedBy() && !UARescue_lies(man->getID()) && !UADroneShot_gun(man->getID()) && weaponOf(man, TRUE);
}

void UADroneShot_arm( const Object *man, Int gun ) { s_guns[man->getID()] = gun; }

Bool UADroneShot_faced( Int side ) { return side > 0 && side < 3 && s_faced[side] && TheGameLogic->getFrame() < s_faced[side] + FACED; }

Int UADroneShot_visits( Int side, const Coord3D& where, Real radius )
{
	std::set<ObjectID> drones;
	for (const Mark& m : s_marks)
		if (m.side == side && sqr(m.x - where.x) + sqr(m.y - where.y) <= radius * radius)
			drones.insert(m.drone);
	return (Int)drones.size();
}

Bool UADroneShot_aims( ObjectID man )
{
	for (const Tried& t : s_tried)
		if (t.who == man)
			return TheGameLogic->getFrame() < t.since + SHOWS;
	return FALSE;
}

void UADroneShot_reset()
{
	s_guns.clear();
	s_falls.clear();
	s_marks.clear();
	s_told.clear();
	s_faced[1] = s_faced[2] = 0;
}

/// jammers = FALSE: a match saved before there were jammer rifles, everybody in it has a shotgun
void UADroneShot_xfer( Xfer *xfer, Bool jammers )
{
	const Bool load = xfer->getXferMode() == XFER_LOAD;
	Int count = (Int)s_guns.size(), falls = (Int)s_falls.size();
	xfer->xferInt(&count);
	for (Int side = 1; side <= 2; ++side)
		xfer->xferUnsignedInt(&s_faced[side]);
	auto it = s_guns.begin();
	std::map<ObjectID, Int> loaded;
	for (Int i = 0; i < count; ++i)
	{
		ObjectID id = load ? INVALID_ID : it->first;
		Int gun = load ? (Int)UADRONESHOT_GUN : it->second;
		xfer->xferObjectID(&id);
		if (jammers)
			xfer->xferInt(&gun);
		if (load)
			loaded[id] = gun;
		else
			++it;
	}
	if (load)
	{
		s_guns.swap(loaded);
		s_falls.clear();
		s_marks.clear();
	}
	if (!jammers)
		return;
	xfer->xferInt(&falls);
	if (load)
		s_falls.resize(falls, Falls{ INVALID_ID, 0 });
	for (Falls& f : s_falls)
	{
		xfer->xferObjectID(&f.drone);
		xfer->xferUnsignedInt(&f.until);
	}
	Int marks = (Int)s_marks.size();
	xfer->xferInt(&marks);
	if (load)
		s_marks.resize(marks, Mark{ INVALID_ID, 0, 0.0f, 0.0f, 0 });
	for (Mark& m : s_marks)
	{
		xfer->xferObjectID(&m.drone);
		xfer->xferInt(&m.side);
		xfer->xferReal(&m.x);
		xfer->xferReal(&m.y);
		xfer->xferUnsignedInt(&m.frame);
	}
}

void UADroneShot_logicUpdate()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now != s_last + 1)										// another match or a loaded one
	{
		s_bursts.clear();
		s_tried.clear();
		s_fired.clear();
	}
	s_last = now;
	for (size_t i = 0; i < s_bursts.size(); )
	{
		const Burst b = s_bursts[i];
		if (goOn(b))
			++i;
		else
			s_bursts.erase(s_bursts.begin() + i);
	}
	for (size_t i = 0; i < s_falls.size(); )
	{
		const Falls f = s_falls[i];
		if (fall(f))
			++i;
		else
			s_falls.erase(s_falls.begin() + i);
	}
	if (now % EVERY != 0)
		return;
	for (size_t i = 0; i < s_tried.size(); )
		if (s_tried[i].until <= now)
			s_tried.erase(s_tried.begin() + i);
		else
			++i;
	for (size_t i = 0; i < s_fired.size(); )
		if (!TheGameLogic->findObjectByID(s_fired[i].drone))
			s_fired.erase(s_fired.begin() + i);
		else
			++i;
	if (now % LOGICFRAMES_PER_SECOND < EVERY)
	{
		s_marks.erase(std::remove_if(s_marks.begin(), s_marks.end(), [now]( const Mark& m ) { return m.frame + FACED < now; }), s_marks.end());
		for (auto it = s_guns.begin(); it != s_guns.end(); )
			it = alive(TheGameLogic->findObjectByID(it->first)) ? std::next(it) : s_guns.erase(it);
	}
	look();
}

void UADroneShot_chance( Int percent ) { s_forced = percent; }

void UADroneShot_print()
{
	fprintf(stderr, "[FPV] frame %u: %d drones fired at, %d bursts, %d brought down, %d men with a gun\n", TheGameLogic->getFrame(), s_seen, s_rolls, s_down, (Int)s_guns.size());
}
