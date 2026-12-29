// UA build, Rubizh map: how drones lean in the air and how their motors sound. See UADroneMotion.h. Only for eye and ear.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <math.h>
#include <map>
#include <string>

#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/UADroneMotion.h"
#include "GameClient/UAWeather.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

/// what a drone remembers between two steps of the game
struct UADroneMotion
{
	Int kind;							///< place in the table, below 0 = not a drone of ours
	UnsignedInt frame;		///< of the last step, 0 = none yet
	Coord3D at, vel, acc;	///< vel and acc in units a second, smoothed
	Real pitch, pitchRate, roll, rollRate, air;		///< air: 0 on the ground, 1 in flight
	Real phase;						///< its own, so that a group does not sway in step
	Real rev, revRate, spin, shake;		///< motors: pitch of the hum, how it changes; spin 0 = they stand, 1 = they run
	UnsignedInt still;		///< steps on the ground without moving
	Coord3D dive, diveBefore;		///< the last leap onto the target, away from where the game has it: now and a step ago
	Real nose;						///< nose down in that leap, radians
};

namespace
{
	const Real STEP = 1.0f / LOGICFRAMES_PER_SECOND;
	const Real DEG = PI / 180.0f;

	enum Build { ROTORS, WINGS };
	/// angles in degrees, stiff in radians a second: how quickly it follows; damp below 1 = it swings past and settles
	struct Style
	{
		Build build;
		Real cruise;		///< ROTORS: lean at CRUISE_SPEED
		Real most;			///< greatest lean
		Real push;			///< ROTORS: degrees for each unit a second of gain in speed
		Real stiff, damp;
		Real sway, bob;	///< hovering: degrees, units
	};
	const Real CRUISE_SPEED = 80.0f;
	const Real TURN_PULL = 150.0f;		///< WINGS: the side pull of a turn that gives 45 degrees of bank

	enum { FPV, SMALL, MIDDLE, HEAVY, WING_SMALL, WING_LARGE, STYLES };
	const Style STYLE[STYLES] =
	{
		{ ROTORS, 24.0f, 42.0f, 0.34f, 9.0f, 0.55f, 1.8f, 0.35f },
		{ ROTORS, 18.0f, 32.0f, 0.28f, 7.5f, 0.55f, 1.6f, 0.35f },
		{ ROTORS, 14.0f, 25.0f, 0.24f, 5.5f, 0.60f, 1.2f, 0.40f },
		{ ROTORS, 11.0f, 18.0f, 0.20f, 3.8f, 0.65f, 0.9f, 0.45f },
		{ WINGS, 0.0f, 50.0f, 0.0f, 5.5f, 0.80f, 0.8f, 0.0f },
		{ WINGS, 0.0f, 36.0f, 0.0f, 2.8f, 0.90f, 0.4f, 0.0f },
	};
	const Real MOST_CLIMB = 32.0f;
	const Real MOST_WAY = 40.0f;			///< units in one step of the game, no drone flies faster

	/// The motors, parts of the pitch of the recording. Small ones follow at once and swing past, an engine with a big propeller hardly changes.
	struct Motor
	{
		Real hover;
		Real cruise;		///< more at SOUND_SPEED
		Real climb;			///< more at SOUND_CLIMB upwards, half of it less when it sinks
		Real dive;			///< a dive on somebody screams
		Real push;			///< more when it pulls away with SOUND_PULL
		Real brake;			///< less when it brakes with SOUND_PULL; a multicopter revs up at the end to stand still
		Real turn;			///< more in a turn with SOUND_PULL to the side
		Real shake;			///< braking and sharp turns: it flies through its own wash and the motors work against each other
		Real nerve;			///< the small corrections that never end
		Real stiff, damp;
		Real spin;			///< seconds from standing to full speed
	};
	const Real SOUND_SPEED = 130.0f, SOUND_CLIMB = 60.0f, SOUND_PULL = 100.0f, MOST_PULL = 1.2f;
	const Motor MOTOR[STYLES] =
	{
		{ 0.86f, 0.20f, 0.20f, 0.36f, 0.28f, 0.26f, 0.20f, 0.050f, 0.012f, 15.0f, 0.45f, 0.35f },
		{ 0.88f, 0.17f, 0.16f, 0.22f, 0.20f, 0.20f, 0.14f, 0.030f, 0.008f, 12.0f, 0.50f, 0.50f },
		{ 0.89f, 0.13f, 0.14f, 0.10f, 0.17f, 0.17f, 0.12f, 0.020f, 0.005f, 8.0f, 0.55f, 0.80f },
		{ 0.89f, 0.11f, 0.14f, 0.05f, 0.16f, 0.15f, 0.11f, 0.012f, 0.003f, 5.0f, 0.60f, 1.30f },
		{ 0.95f, 0.07f, 0.08f, 0.14f, 0.06f, 0.04f, 0.03f, 0.004f, 0.002f, 4.0f, 0.90f, 1.00f },
		{ 0.96f, 0.05f, 0.06f, 0.08f, 0.04f, 0.02f, 0.02f, 0.000f, 0.000f, 2.0f, 1.00f, 2.00f },
	};

	/// middle: how high the middle of the body is above the origin of the model, units; it leans round that point
	const struct { const char *name; Int style; Real middle; Bool onlyHeard; } DRONES[] =
	{
		{ "UA_FpvDrone", FPV }, { "UA_FpvPilotDrone", FPV }, { "RF_FpvDrone", FPV }, { "IN_FpvDrone", FPV }, { "NT_Hornet", FPV }, { "CN_SwarmDrone", WING_SMALL }, { "UA_CatcherDrone", FPV },
		{ "UsVLineDrone", SMALL }, { "RayUsVLineDrone", SMALL }, { "UsVScoutDrone", SMALL }, { "UsVLanceDrone", SMALL }, { "UsVEyeDrone", SMALL }, { "CnVLanceDrone", SMALL },
		{ "AM_GuardDrone", SMALL }, { "AM_EyeDrone", SMALL }, { "AM_HellDrone", SMALL }, { "AM_SpyDrone", SMALL }, { "CN_HawkDrone", SMALL }, { "CN_EyeDrone", SMALL },
		{ "IL_SpyDrone", SMALL }, { "NT_SpyDrone", SMALL, 3.5f }, { "IL_Rooster", SMALL }, { "UA_RzDroneObs", SMALL }, { "UA_RzDroneSentry", SMALL },
		{ "AM_Marker", MIDDLE }, { "NT_Link", MIDDLE, 3.5f }, { "NT_Vector", MIDDLE }, { "CN_Blowfish", MIDDLE },
		{ "UA_NightBomber", HEAVY }, { "UA_CargoDrone", HEAVY }, { "AM_SupplyDrone", HEAVY },
		{ "UA_ScoutDrone", WING_SMALL }, { "RF_Orlan", WING_SMALL }, { "RF_Lancet", WING_SMALL }, { "IL_Harop", WING_SMALL }, { "IN_Ababil", WING_SMALL }, { "IN_Shahed", WING_SMALL },
		{ "KP_Paju", WING_SMALL }, { "KP_Target", WING_SMALL }, { "AM_Fury", WING_SMALL, 4.0f },
		{ "UA_Bayraktar", WING_LARGE, 6.0f }, { "AM_Reaper", WING_LARGE, 5.0f }, { "CN_WingLoong", WING_LARGE, 5.0f }, { "CN_GJ11", WING_LARGE, 4.5f }, { "CN_JiuTian", WING_LARGE, 5.0f },
		{ "IL_Hermes", WING_LARGE, 4.5f }, { "IN_Mohajer", WING_LARGE, 4.0f }, { "KP_Saetbyol", WING_LARGE, 4.5f },
		// their own code turns these in the picture
		{ "CN_AtlasDrone", FPV, 0.0f, TRUE }, { "NT_WallDrone", SMALL, 0.0f, TRUE }, { "RF_Geran", WING_SMALL, 0.0f, TRUE },
	};

	struct Most { Real down, back, left, right; };
	std::map<std::string, Most> s_most;		///< self-test: degrees

	Real clamped( Real value, Real most ) { return value > most ? most : value < -most ? -most : value; }

	Int kindOf( const Object *obj )
	{
		const AsciiString& name = obj->getTemplate()->getName();
		for (Int k = 0; k < (Int)ARRAY_SIZE(DRONES); ++k)
			if (name == DRONES[k].name)
				return k;
		return -1;
	}

	/// a spring that pulls the lean, or the motors, to where they should be
	void pull( Real& angle, Real& rate, Real to, Real stiff, Real damp )
	{
		rate += (stiff * stiff * (to - angle) - 2.0f * damp * stiff * rate) * STEP;
		angle += rate * STEP;
	}

	/// The game sets a one-way drone off some steps before the hull and high above it. In the picture it leaps the rest of the way,
	/// so that it is on the hull when it blows up.
	const Real LEAP = 46.0f;				///< units before the place where the game sets it off
	const Real LEAP_NOSE = 38.0f;		///< degrees
	const char *const ONE_WAY[] = { "UA_FpvDrone", "UA_FpvPilotDrone", "RF_FpvDrone", "IN_FpvDrone", "NT_Hornet" };

	void leap( UADroneMotion& m, const Object *obj )
	{
		m.diveBefore = m.dive;
		m.dive.zero();
		m.nose = 0.0f;
		Bool oneWay = FALSE;
		for (const char *name : ONE_WAY)
			oneWay = oneWay || strcmp(DRONES[m.kind].name, name) == 0;
		const AIUpdateInterface *ai = oneWay && !obj->isEffectivelyDead() ? obj->getAIUpdateInterface() : nullptr;
		const Object *target = ai ? ai->getCurrentVictim() : nullptr;
		if (!target || target->isEffectivelyDead())
			return;
		Coord3D way = *target->getPosition();
		way.z += 0.55f * target->getGeometryInfo().getMaxHeightAbovePosition();
		way.sub(*obj->getPosition());
		const Real away = sqrtf(way.x * way.x + way.y * way.y);
		const Weapon *weapon = obj->getCurrentWeapon();
		const Real reach = (weapon ? weapon->getAttackRange(obj) : 5.5f) + 2.0f;
		const Real done = 1.0f - max(min((away - target->getGeometryInfo().getMajorRadius() - reach) / max(LEAP, -1.3f * way.z), 1.0f), 0.0f);
		if (done <= 0.0f)
			return;
		m.dive = way;
		m.dive.scale(0.35f * done * done);
		m.dive.z = way.z * 0.95f * done * done;
		m.nose = LEAP_NOSE * DEG * done;
	}

	/// where the lean should be for this flight
	void wanted( const UADroneMotion& m, const Style& style, const Vector3& nose, Real *pitch, Real *roll )
	{
		*pitch = *roll = 0.0f;
		const Real flat = sqrtf(nose.X * nose.X + nose.Y * nose.Y);
		if (flat < 0.05f)
			return;		// it falls straight down on somebody
		const Real x = nose.X / flat, y = nose.Y / flat;
		const Real speed = sqrtf(m.vel.x * m.vel.x + m.vel.y * m.vel.y);
		if (style.build == ROTORS)
		{
			// to the front and to the left: what holds it against the air and what makes it faster; never more than the greatest lean, whatever the direction
			const Real air = style.cruise / CRUISE_SPEED;
			Real front = air * (m.vel.x * x + m.vel.y * y) + style.push * (m.acc.x * x + m.acc.y * y);
			Real left = air * (m.vel.y * x - m.vel.x * y) + style.push * (m.acc.y * x - m.acc.x * y);
			const Real all = sqrtf(front * front + left * left);
			const Real keep = (all > style.most ? style.most / all : 1.0f) * flat * flat;		// a dive has the nose down already
			*pitch = front * keep * DEG;
			*roll = left * keep * DEG;
			return;
		}
		if (speed < 10.0f)
			return;
		const Real side = (m.vel.x * m.acc.y - m.vel.y * m.acc.x) / speed;		// > 0 = it turns to the left
		*roll = clamped(atanf(side / TURN_PULL), style.most * DEG);
		// the nose follows the climb; what the game has turned already is not turned twice
		*pitch = -clamped(atan2f(m.vel.z, speed), MOST_CLIMB * DEG) + atan2f(nose.Z, flat);
	}
}

namespace
{
	/// where the motors go for this flight
	Real wantedRev( const UADroneMotion& m, Build build, const Motor& motor, const Vector3& nose )
	{
		const Real speed = sqrtf(m.vel.x * m.vel.x + m.vel.y * m.vel.y);
		// along the flight, or along the nose while it hardly moves
		Real x = nose.X, y = nose.Y;
		if (speed > 6.0f)
			x = m.vel.x / speed, y = m.vel.y / speed;
		Real gain = (m.acc.x * x + m.acc.y * y) / SOUND_PULL, side = (m.acc.y * x - m.acc.x * y) / SOUND_PULL;
		const Real all = sqrtf(gain * gain + side * side);
		if (all > MOST_PULL)
			gain *= MOST_PULL / all, side *= MOST_PULL / all;
		const Real rise = m.vel.z / SOUND_CLIMB;
		Real along = motor.push * gain;
		if (gain < 0.0f)
			// at speed the air stops a multicopter and the motors go down; the last of the way they catch it themselves and rev up. A propeller only goes down
			along = motor.brake * gain * (build == ROTORS ? 1.6f * min(speed / 90.0f, 1.0f) - 0.8f : 1.0f);
		return motor.hover + motor.cruise * min(speed / SOUND_SPEED, 1.3f)
			+ along
			+ motor.turn * fabsf(side)
			+ motor.climb * max(min(rise, 1.0f), -0.5f)
			+ motor.dive * max(min(-rise - 0.3f, 1.0f), 0.0f);
	}

	Real wantedShake( const UADroneMotion& m )
	{
		const Real speed = sqrtf(m.vel.x * m.vel.x + m.vel.y * m.vel.y);
		if (speed < 6.0f)
			return 0.0f;
		const Real gain = (m.acc.x * m.vel.x + m.acc.y * m.vel.y) / (speed * SOUND_PULL);
		const Real side = (m.acc.y * m.vel.x - m.acc.x * m.vel.y) / (speed * SOUND_PULL);
		return min(max(-gain, 0.0f) + 0.6f * fabsf(side), 1.4f);
	}

	Bool flying( const Object *obj )
	{
		return obj->getHeightAboveTerrain() > 3.0f && !obj->isEffectivelyDead();
	}

	/// one step of the game, once, whoever asks first: the picture or the ear. born: when it was made
	void measure( const Object *obj, UADroneMotion *&motion, UnsignedInt born )
	{
		if (!motion)
		{
			motion = new UADroneMotion();
			motion->kind = kindOf(obj);
			motion->phase = (Real)((UnsignedInt)obj->getID() * 2654435761u >> 16) * (2.0f * PI / 65536.0f);
		}
		if (motion->kind < 0)
			return;

		UADroneMotion& m = *motion;
		const Style& style = STYLE[DRONES[m.kind].style];
		const Motor& motor = MOTOR[DRONES[m.kind].style];
		const UnsignedInt frame = TheGameLogic->getFrame();
		const UnsignedInt gap = m.frame ? frame - m.frame : ~0u;
		if (gap == 0)
			return;
		const Coord3D& at = *obj->getPosition();
		const Vector3 nose = obj->getTransformMatrix()->Get_X_Vector();
		const Bool flies = flying(obj);
		Coord3D way = at;
		way.sub(m.at);
		if (gap > 8 || way.length() > MOST_WAY * gap)
		{
			// new, put somewhere else (a new thing is made at 0 0 and then set in its place), or out of the picture for a while: it comes in as one that has flown like this all the time
			const PhysicsBehavior *physics = obj->getPhysics();
			m.vel.zero();
			if (physics)
			{
				m.vel = *physics->getVelocity();
				m.vel.scale((Real)LOGICFRAMES_PER_SECOND);
			}
			m.acc.zero();
			m.pitchRate = m.rollRate = m.revRate = m.shake = 0.0f;
			m.air = flies ? 1.0f : 0.0f;
			wanted(m, style, nose, &m.pitch, &m.roll);
			m.rev = wantedRev(m, style.build, motor, nose);
			m.spin = flies && frame - born > LOGICFRAMES_PER_SECOND ? 1.0f : 0.0f;		// one that was just made starts its motors
			m.still = 0;
		}
		else
		{
			const Real over = 1.0f / (gap * STEP);
			for (UnsignedInt k = 0; k < gap; ++k)
			{
				const Coord3D before = m.vel;
				m.vel.x += ((at.x - m.at.x) * over - m.vel.x) * 0.4f;
				m.vel.y += ((at.y - m.at.y) * over - m.vel.y) * 0.4f;
				m.vel.z += ((at.z - m.at.z) * over - m.vel.z) * 0.2f;
				m.acc.x += ((m.vel.x - before.x) / STEP - m.acc.x) * 0.4f;
				m.acc.y += ((m.vel.y - before.y) / STEP - m.acc.y) * 0.4f;
				Real toPitch, toRoll;
				wanted(m, style, nose, &toPitch, &toRoll);
				pull(m.pitch, m.pitchRate, toPitch, style.stiff, style.damp);
				pull(m.roll, m.rollRate, toRoll, style.stiff, style.damp);
				pull(m.rev, m.revRate, wantedRev(m, style.build, motor, nose), motor.stiff, motor.damp);
				m.shake += (wantedShake(m) - m.shake) * 0.35f;
				m.air = max(clamped(m.air + (flies ? 0.08f : -0.12f), 1.0f), 0.0f);
				// on a runway they run before it is in the air
				const Bool runs = flies || (!obj->isEffectivelyDead() && fabsf(m.vel.x) + fabsf(m.vel.y) > 4.0f);
				m.spin = max(clamped(m.spin + (runs ? STEP : -0.6f * STEP) / motor.spin, 1.0f), 0.0f);
				m.still = runs ? 0 : m.still + 1;
			}
		}
		m.at = at;
		m.frame = frame;
	}
}

Bool UADroneMotion_sound( Drawable *draw, UADroneSound *sound )
{
	const Object *obj = draw->getObject();
	if (!obj || !TheGameLogic)
		return FALSE;
	measure(obj, draw->m_uaDrone, draw->m_uaBorn);
	const UADroneMotion& m = *draw->m_uaDrone;
	if (m.kind < 0)
		return FALSE;
	const Motor& motor = MOTOR[DRONES[m.kind].style];
	const Real t = (m.frame % 108000) * STEP, p = m.phase;
	const Real flutter = motor.shake * m.shake * (0.6f * sinf(44.0f * t + p) + 0.4f * sinf(71.0f * t + 2.0f * p))
		+ motor.nerve * (0.5f * sinf(9.1f * t + 3.0f * p) + 0.5f * sinf(15.7f * t + p));
	const Real run = sinf(m.spin * PI * 0.5f);		// quick at first, the last part of the speed comes slowly
	sound->pitch = (m.rev + flutter) * (0.35f + 0.65f * run);
	sound->loud = max(min(0.85f + m.rev - motor.hover, 1.3f), 0.5f) * run;
	sound->vel = m.vel;
	return TRUE;
}

Bool UADroneMotion_rests( const Drawable *draw )
{
	const Object *obj = draw->getObject();
	if (!obj || flying(obj) || kindOf(obj) < 0)
		return FALSE;
	const PhysicsBehavior *physics = obj->getPhysics();
	return !physics || physics->getVelocity()->length() * LOGICFRAMES_PER_SECOND < 4.0f;
}

Bool UADroneMotion_step( const Drawable *draw, UADroneMotion *&motion, UnsignedInt born, Real *pitch, Real *roll, Real *z )
{
	const Object *obj = draw->getObject();
	if (!obj)
		return FALSE;
	if (!motion || (motion->kind >= 0 && UAWeather_active()))
		measure(obj, motion, born);
	if (motion->kind < 0 || DRONES[motion->kind].onlyHeard || !UAWeather_active())
		return FALSE;

	UADroneMotion& m = *motion;
	const Style& style = STYLE[DRONES[m.kind].style];
	const UnsignedInt frame = m.frame;
	leap(m, obj);

	// it never stands quite still: slow waves that do not repeat together, stronger in the rain, hardly seen in fast flight
	Real night = 0.0f, rain = 0.0f;
	UAWeather_look(&night, &rain);
	const Real speed = sqrtf(m.vel.x * m.vel.x + m.vel.y * m.vel.y);
	const Real calm = (1.0f + rain) / (1.0f + speed / 40.0f);
	const Real t = (frame % 108000) * STEP, p = m.phase;
	const Real sway = style.sway * DEG * calm;
	*pitch = m.nose + m.air * (m.pitch + sway * (0.6f * sinf(1.7f * t + p) + 0.4f * sinf(2.9f * t + 2.0f * p)));
	*roll = m.air * (m.roll + sway * (0.6f * sinf(1.3f * t + 3.0f * p) + 0.4f * sinf(3.3f * t + p)));
	*z = m.air * style.bob * calm * sinf(1.1f * t + 5.0f * p);

	Most& most = s_most[DRONES[m.kind].name];
	most.down = max(most.down, *pitch / DEG);
	most.back = max(most.back, -*pitch / DEG);
	most.left = max(most.left, *roll / DEG);
	most.right = max(most.right, -*roll / DEG);
	return TRUE;
}

Bool UADroneMotion_leap( const UADroneMotion *motion, Real phase, Coord3D *by )
{
	if (!motion || motion->kind < 0 || (motion->dive.length() == 0.0f && motion->diveBefore.length() == 0.0f))
		return FALSE;
	*by = motion->dive;
	by->sub(motion->diveBefore);
	by->scale(phase);
	by->add(motion->diveBefore);
	return TRUE;
}

Real UADroneMotion_middle( const UADroneMotion *motion )
{
	return motion && motion->kind >= 0 ? DRONES[motion->kind].middle : 0.0f;
}

void UADroneMotion_free( UADroneMotion *&motion )
{
	delete motion;
	motion = nullptr;
}

AsciiString UADroneMotion_report()
{
	AsciiString all, one;
	for (const auto& it : s_most)
	{
		one.format("%s down %.0f back %.0f left %.0f right %.0f; ", it.first.c_str(), it.second.down, it.second.back, it.second.left, it.second.right);
		all.concat(one);
	}
	s_most.clear();
	return all;
}
