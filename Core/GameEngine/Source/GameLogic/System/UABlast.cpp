// UA build, Rubizh map: explosions throw infantry, see UABlast.h.
// Game logic: runs the same way on every computer, no random numbers.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <map>

#include "Common/FramePacer.h"
#include "Common/ThingTemplate.h"
#include "GameClient/UABlood.h"
#include "GameClient/UAHud.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UABlast.h"
#include "GameLogic/UACover.h"
#include "GameLogic/UADig.h"
#include "GameLogic/UARescue.h"
#include "GameLogic/UAMenSize.h"
#include "WWMath/matrix3d.h"
#include "WWMath/wwmath.h"

namespace
{
	const Int SECOND = LOGICFRAMES_PER_SECOND;
	const Real LEAST_DAMAGE = 15.0f, LEAST_LOST = 0.08f;				///< of the explosion; share of the health that throws a man who lives
	const Real FAR_ = 2.7f, FARTHEST = 60.0f;										///< length = FAR_ * fourth root of (damage * radius): RPG 15 to 19 units, shell 30, bomb 45; a man is 12 high
	const Real TUMBLES = 17.0f;																	///< farther than this he turns over in the air, else he is only knocked off his feet
	const Real GRAVITY = 0.13f;																///< units a frame a frame, about twice the real one (UADoll.h has it too): a hard push, a flat arc, a hard fall
	const Real PUSH = 5.0f;																			///< units a frame: how fast the push runs outwards, so that the near ones fly first
	const Real SLIDES = 0.12f;																	///< share of the way that he slides on the ground
	const Int SLIDE = 9, LANDS = 22, RISES_BACK = 40, RISES_FRONT = 35, AGAIN = 6 * SECOND;		///< frames; after getting up nothing throws him for so long
	const Real RISING = 1.0f;																		///< speed of the clips of getting up (40 and 35 frames)
	const Real PER_FRAME = 0.22f * UAMEN_SIZE;												///< way of the clips of dragging
	const Real HURRY = 1.5f;																		///< who has an order gets up faster
	const Int IN_AIR = 10;																			///< the first frames of the clips of knocked men are in the air
	const Int CORPSE = 20 * SECOND;

	struct Flight
	{
		Coord3D from, to;
		UnsignedInt since, rises;																	///< since: a few frames ahead until the push has reached him; rises: the frame, 0 = not yet decided
		Int air, down;																						///< frames in the air, then on the ground
		Real top, turnFrom, turn, over, roll;											///< height; heading at the start and how much it changes; turns about the sides and along the body
		Coord3D middle;																						///< of the explosion
		Bool back, tumbles, dead, hurries, stays;									///< on his back; stays: wounded, UARescue decides about him
	};
	std::map<ObjectID, Flight> s_flights;
	const Int SHAKEN = 75;																			///< frames after getting up: drawing only, some kneel a while, some sway
	std::map<ObjectID, UnsignedInt> s_safe;											///< nothing throws him before this frame
	Bool s_on = FALSE, s_wanted = UABLAST_ON;
	Int s_lived = 0, s_dead = 0;																///< self-test

	struct Here { Coord3D at; Real radius, damage; Bool throws; } s_here = { { 0.0f, 0.0f, 0.0f }, 0.0f, 0.0f, FALSE };

	// drawing only: whoever stands near enough and is not thrown sways away from the explosion, stronger the closer he is
	const Real SWAY = 0.42f, SWAY_FROM = 1.6f, SWAY_LEAST = 30.0f, WAVE = 7.0f;		///< radians; how many times the radius, at least so far; units a frame
	const Int SWAYS = 26, WAVES = 24, DUCKS = 40;
	struct Wave { Coord3D at; Real reach; UnsignedInt since; } s_waves[WAVES] = {};
	Int s_nextWave = 0;

	Real scatter( UnsignedInt a, UnsignedInt b )										///< 0 to 1, the same everywhere
	{
		UnsignedInt h = a * 2654435761u ^ (b + 0x9e3779b9u) * 2246822519u;
		h ^= h >> 15;
		h *= 2654435761u;
		h ^= h >> 13;
		return (Real)(h % 1000u) / 999.0f;
	}

	Real smooth( Real t ) { t = max(0.0f, min(1.0f, t)); return t * t * (3.0f - 2.0f * t); }

	/// share of the way along the ground after so many frames
	Real way( const Flight& f, Real t )
	{
		if (t < f.air)
		{
			const Real part = t / f.air;														// fast at first
			return (1.0f - SLIDES) * part * (1.35f - 0.35f * part);
		}
		const Real rest = 1.0f - min(1.0f, (t - f.air) / SLIDE);
		return 1.0f - SLIDES * rest * rest;
	}

	void send( Object *man, const Coord3D& middle, Real length, Bool dead, Real lost )
	{
		const UnsignedInt frame = TheGameLogic->getFrame(), id = (UnsignedInt)man->getID();
		const Coord3D here = *man->getPosition();
		Real dx = here.x - middle.x, dy = here.y - middle.y;
		Real d = WWMath::Sqrtf(dx * dx + dy * dy);
		if (d < 1.0f)																							// it went off under his feet
		{
			const Real any = scatter(id, frame) * 2.0f * PI;
			dx = WWMath::Cosf(any);
			dy = WWMath::Sinf(any);
			d = 1.0f;
		}
		const Int waits = min(12, (Int)(d / PUSH + 2.0f * scatter(id, frame + 9)));
		const Real aside = (scatter(id, frame + 1) - 0.5f) * 0.6f, c = WWMath::Cosf(aside), s = WWMath::Sinf(aside);
		const Real x = (dx * c - dy * s) / d, y = (dx * s + dy * c) / d;
		length = min(FARTHEST, length * (0.85f + 0.3f * scatter(id, frame + 2)));

		Flight f;
		f.from = here;
		f.middle = middle;
		f.to = here;
		f.since = frame + waits;
		f.rises = 0;
		f.dead = dead;
		f.hurries = f.stays = FALSE;
		Real gone = length;
		if (man->getLayer() == LAYER_GROUND && man->getAIUpdateInterface())
			for (; gone > 3.0f; gone = gone > 12.0f ? gone * 0.7f : gone - 3.0f)			// a wall or water in the way: he falls short of it
			{
				Coord3D p;
				p.set(here.x + x * gone, here.y + y * gone, 0.0f);
				p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
				if (UACover_open(man, p))
				{
					f.to = p;
					break;
				}
			}
		f.tumbles = length > TUMBLES;
		f.top = f.tumbles ? length * (0.20f + 0.20f * scatter(id, frame + 3)) + 3.0f : 2.0f + length * 0.12f;
		f.air = max(IN_AIR, (Int)(2.0f * WWMath::Sqrtf(2.0f * f.top / GRAVITY)));
		f.down = LANDS + (Int)(30.0f * scatter(id, frame + 4) + 40.0f * lost);

		// backwards off his feet if he faced the explosion, else on his belly; high in the air anything may happen
		const Real away = WWMath::Atan2f(y, x), facing = man->getOrientation();
		const Bool faced = fabsf(normalizeAngle(facing - away)) > PI * 0.5f;
		f.back = f.tumbles ? scatter(id, frame + 5) < 0.55f : faced;
		f.turnFrom = normalizeAngle(faced ? away + PI : away);
		f.turn = f.over = f.roll = 0.0f;
		if (f.tumbles)
		{
			f.turn = (scatter(id, frame + 6) - 0.5f) * 2.4f;
			// the body ends flat: a quarter backwards or forwards, or the long way round, once more if he flies high
			const Real quarter = f.back ? -0.5f * PI : 0.5f * PI;
			const Bool long_ = f.back != faced;
			f.over = long_ ? quarter + (f.back ? 2.0f : -2.0f) * PI : quarter;
			if (f.top > 14.0f && scatter(id, frame + 7) < 0.5f)
				f.over += (f.over > 0.0f ? 2.0f : -2.0f) * PI;
			const Real rolls = scatter(id, frame + 8);
			f.roll = rolls < 0.3f ? -2.0f * PI : rolls > 0.7f ? 2.0f * PI : 0.0f;
		}
		s_flights[man->getID()] = f;
		UARescue_thrown(man->getID(), f.back);
		if (PhysicsBehavior *body = man->getPhysics())
		{
			body->scrubVelocity2D(0.0f);
			body->clearAcceleration();
		}
		UACover_forget(man->getID());
		if (UASelfTest_on())
			fprintf(stderr, "[BLAST] frame %u %s %d %s: %.0f units, %.0f high, %d frames, %s\n", frame, man->getTemplate()->getName().str(), (Int)id, dead ? "dead" : "lives",
				WWMath::Sqrtf(sqr(f.to.x - here.x) + sqr(f.to.y - here.y)), f.top, f.air, f.back ? "on his back" : "on his belly");
	}

	/// how far this explosion throws somebody who stands there
	Real strength( const Coord3D& at )
	{
		const Real d = WWMath::Sqrtf(sqr(at.x - s_here.at.x) + sqr(at.y - s_here.at.y));
		return FAR_ * WWMath::Sqrtf(WWMath::Sqrtf(s_here.damage * s_here.radius)) * (1.3f - 1.0f * min(1.0f, d / s_here.radius));
	}

	/// one frame of one man; FALSE = he is on his feet again
	Bool live( ObjectID id, Flight& f, UnsignedInt frame )
	{
		Object *man = TheGameLogic->findObjectByID(id);
		if (!man || man->isContained())
			return FALSE;
		const Int t = (Int)(frame - f.since);
		if (man->isEffectivelyDead())
		{
			f.dead = TRUE;
			f.rises = 0;
		}
		if (t < 0)
			return TRUE;
		if (t <= f.air + SLIDE)
		{
			const Real part = way(f, (Real)t);
			Coord3D p;
			p.set(f.from.x + (f.to.x - f.from.x) * part, f.from.y + (f.to.y - f.from.y) * part, f.from.z);
			if (man->getLayer() == LAYER_GROUND)
				p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
			man->setPosition(&p);
			man->setOrientation(normalizeAngle(f.turnFrom + f.turn * min(1.0f, (Real)t / f.air)));
			if (t == f.air)
				UABlood_add(man, f.dead ? UABLOOD_POOL : UABLOOD_SPLASH, f.dead ? 1.0f : 0.6f);
		}
		if (f.dead)
			return t < CORPSE;
		AIUpdateInterface *legs = man->getAIUpdateInterface();
		if (UARescue_lies(id))
		{
			f.stays = TRUE;
			return t <= f.air + SLIDE + 18;												// from here on he is one of the wounded
		}
		if (!f.rises)
		{
			f.hurries = f.hurries || !legs->isIdle();
			if (t < f.air + (f.hurries ? min(LANDS, f.down) : f.down))
				return TRUE;
			f.rises = frame;
		}
		const Real rises = (Real)(f.back ? RISES_BACK : RISES_FRONT);
		if (frame - f.rises < (UnsignedInt)(f.hurries ? rises / HURRY : rises))
			return TRUE;
		s_safe[id] = frame + AGAIN;
		return FALSE;
	}
}

//-------------------------------------------------------------------------------------------------
UABlastHere::UABlastHere( const Coord3D *at, Real radius, Real damage, Int damageType, Int deathType )
	: m_at(s_here.at), m_radius(s_here.radius), m_damage(s_here.damage), m_throws(s_here.throws)		// one explosion may set off the next
{
	Bool bursts = FALSE;
	switch (damageType)
	{
		case DAMAGE_EXPLOSION: case DAMAGE_ARMOR_PIERCING: case DAMAGE_INFANTRY_MISSILE: case DAMAGE_JET_MISSILES: case DAMAGE_STEALTHJET_MISSILES: case DAMAGE_AURORA_BOMB:
		case DAMAGE_LAND_MINE: bursts = TRUE; break;
		default: break;
	}
	s_here.throws = bursts && at && radius > 0.0f && damage >= LEAST_DAMAGE && (deathType == DEATH_EXPLODED || deathType == DEATH_NORMAL);
	if (s_here.throws)
	{
		s_here.at = *at;
		s_here.radius = max(5.0f, radius);
		s_here.damage = min(damage, 3000.0f);
		if (s_on)
		{
			Wave& w = s_waves[s_nextWave++ % WAVES];
			w.at = *at;
			w.reach = max(SWAY_LEAST, s_here.radius * SWAY_FROM);
			w.since = TheGameLogic->getFrame();
			if (UASelfTest_on())
				fprintf(stderr, "[BLAST] frame %u explosion at %.0f %.0f, radius %.0f, damage %.0f, kneeling up to %.0f\n", w.since, at->x, at->y, s_here.radius, s_here.damage, w.reach * 0.85f);
		}
	}
}

UABlastHere::~UABlastHere()
{
	s_here.at = m_at;
	s_here.radius = m_radius;
	s_here.damage = m_damage;
	s_here.throws = m_throws;
}

Bool UABlast_here() { return s_on && s_here.throws; }

void UABlast_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_before = 0;
	if (frame != s_before + 1 || frame < 5)			// another match or a loaded one
	{
		s_flights.clear();
		s_safe.clear();
		for (Wave& w : s_waves)
			w.reach = 0.0f;
		s_on = FALSE;
		s_lived = s_dead = 0;
	}
	s_before = frame;
	if (!s_on && s_wanted && frame % SECOND == 0)
		s_on = TheScriptEngine && TheScriptEngine->getCounter("RzA6Clock") != nullptr;
	for (auto it = s_flights.begin(); it != s_flights.end(); )
		it = live(it->first, it->second, frame) ? std::next(it) : s_flights.erase(it);
	if (frame % (60 * SECOND) == 0)
		for (auto it = s_safe.begin(); it != s_safe.end(); )
			it = it->second < frame ? s_safe.erase(it) : std::next(it);
}

void UABlast_hit( Object *victim, const DamageInfoInput& in, Real lost )
{
	if (!s_on || !s_here.throws || !UADig_fits(victim) || victim->getLayer() != LAYER_GROUND || UADig_holds(victim) || s_flights.count(victim->getID()) || UARescue_dragged(victim->getID()))
		return;
	const Real share = lost / max(1.0f, victim->getBodyModule()->getMaxHealth());
	const auto safe = s_safe.find(victim->getID());
	if (share < LEAST_LOST || (safe != s_safe.end() && safe->second > TheGameLogic->getFrame()))
		return;
	++s_lived;
	send(victim, s_here.at, strength(*victim->getPosition()), FALSE, min(1.0f, share));
}

Bool UABlast_dies( Object *victim, ObjectID from, Bool flings )
{
	if (!s_on || !victim->isKindOf(KINDOF_INFANTRY) || victim->isContained())
		return FALSE;
	const auto old = s_flights.find(victim->getID());
	if (old != s_flights.end() && (Int)(TheGameLogic->getFrame() - old->second.since) <= old->second.air)		// killed in the air
	{
		old->second.dead = TRUE;
		return TRUE;
	}
	const Object *source = TheGameLogic->findObjectByID(from);
	if (!s_here.throws && (!source || !flings))
		return FALSE;
	++s_dead;
	if (s_here.throws)
		send(victim, s_here.at, strength(*victim->getPosition()) * 1.25f, TRUE, 1.0f);
	else
		send(victim, *source->getPosition(), 9.0f, TRUE, 1.0f);
	return TRUE;
}

void UABlast_rise( Object *man, Bool back )
{
	if (!s_on)
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	Flight f;
	f.from = f.to = f.middle = *man->getPosition();
	f.air = f.down = 1;
	f.since = frame - 1 - f.air - SLIDE;											// he came down long ago
	f.rises = frame;
	f.top = f.turn = f.over = f.roll = 0.0f;
	f.turnFrom = man->getOrientation();
	f.back = back;
	f.tumbles = f.dead = f.stays = FALSE;
	f.hurries = man->getAIUpdateInterface() && !man->getAIUpdateInterface()->isIdle();
	s_flights[man->getID()] = f;
}

Bool UABlast_flies( ObjectID unit )
{
	const auto it = s_flights.find(unit);
	return it != s_flights.end() && (Int)(TheGameLogic->getFrame() - it->second.since) < it->second.air;
}

Bool UABlast_stops( const Object *obj )
{
	return (!s_flights.empty() && s_flights.count(obj->getID())) || UARescue_still(obj->getID());
}

namespace
{
	/// frames since he got up after an explosion, -1 = long ago or never; chance: 0 to 1, what he does then
	Int shaken( const Object *obj, Real *chance )
	{
		const auto it = s_safe.find(obj->getID());
		const Int t = it == s_safe.end() ? -1 : (Int)(TheGameLogic->getFrame() + AGAIN - it->second);
		*chance = t < 0 ? 0.0f : scatter((UnsignedInt)obj->getID(), it->second);
		return t < SHAKEN ? t : -1;
	}

	/// the pressure of the explosions near him: he leans away, a bit too far back, and stands again
	void sway( const Object *obj, Matrix3D *mtx )
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		const Coord3D *here = obj->getPosition();
		const Real phase = TheFramePacer->getLogicFramePhase();
		const Wave *best = nullptr;
		Real lean = 0.0f;
		for (const Wave& w : s_waves)
		{
			if (w.reach <= 0.0f || frame - w.since > (UnsignedInt)(SWAYS + 2 + w.reach / WAVE))
				continue;
			const Real d = WWMath::Sqrtf(sqr(here->x - w.at.x) + sqr(here->y - w.at.y)), t = ((Real)(frame - w.since) - 1.0f + phase - d / WAVE) / SWAYS;
			if (d >= w.reach || d < 0.5f || t <= 0.0f || t >= 1.0f)
				continue;
			const Real now = SWAY * WWMath::Sqrtf(1.0f - d / w.reach) * (1.0f - t) * (1.0f - t) * WWMath::Sin(min(t * 9.0f, 0.5f * PI + (t - 0.1745f) * 5.0f));
			if (fabsf(now) > fabsf(lean))
			{
				lean = now;
				best = &w;
			}
		}
		Real chance;
		const Int up = best ? -1 : shaken(obj, &chance);
		if (up > 0 && chance >= 0.45f && chance < 0.85f)				// still giddy: he staggers to one side and the other
		{
			const Real t = (Real)up - 1.0f + phase, fades = 1.0f - t / SHAKEN;
			mtx->Rotate_X(0.13f * smooth(t / 10.0f) * fades * WWMath::Sin(t * (0.13f + 0.05f * chance) + chance * 40.0f));
			mtx->Rotate_Y(0.08f * smooth(t / 10.0f) * fades * WWMath::Sin(t * 0.11f + chance * 90.0f));
		}
		if (!best)
			return;
		const Real away = WWMath::Atan2f(here->y - best->at.y, here->x - best->at.x) - obj->getOrientation();
		mtx->Rotate_Z(away);
		mtx->Rotate_Y(lean);
		mtx->Rotate_Z(-away);
	}
}

Bool UABlast_ducks( const Object *obj )
{
	if (!obj || obj->isEffectivelyDead())
		return FALSE;
	const UnsignedInt HIT = 3 * SECOND, LATELY = 2 * SECOND, frame = TheGameLogic->getFrame();
	const BodyModuleInterface *body = obj->getBodyModule();
	const UnsignedInt *last = body ? body->getLastDamageTimestamp() : nullptr;
	if (last && *last != 0 && *last != 0xffffffff && frame - *last < HIT)
		return TRUE;
	const Coord3D *here = obj->getPosition();
	for (const Wave& w : s_waves)
		if (w.reach > 0.0f && frame - w.since < LATELY && sqr(here->x - w.at.x) + sqr(here->y - w.at.y) < sqr(w.reach * 1.5f))
			return TRUE;
	return FALSE;
}

namespace
{
	/// the arc of a man, and his somersault if his model cannot do better
	void raise( const Flight& f, Matrix3D *mtx )
	{
		const Real t = (Real)(Int)(TheGameLogic->getFrame() - f.since) - 1.0f + TheFramePacer->getLogicFramePhase()		/* as Drawable::uaGlide */;
		if (t < 0.0f || t > f.air + 7)
			return;
		if (t >= f.air)															// one small bounce
		{
			if (f.tumbles)
				mtx->Set_Z_Translation(mtx->Get_Z_Translation() + min(1.6f, f.top * 0.1f) * WWMath::Sin((t - f.air) / 7.0f * PI));
			return;
		}
		const Real part = t / f.air, high = 4.0f * f.top * part * (1.0f - part);
		mtx->Set_Z_Translation(mtx->Get_Z_Translation() + high);
		if (!f.tumbles)
			return;
		// about the middle of the body, which comes down from the height of the hips to that of a lying man
		const Real S = UAMEN_SIZE, MIDDLE = 6.0f * S, LIES = 1.3f * S, end = smooth((part - 0.7f) / 0.3f);
		mtx->Translate(Vector3((f.back ? -3.6f : 0.8f) * S * end, 0.0f, MIDDLE + (LIES - MIDDLE) * part * part));
		mtx->Rotate_Y(f.over * (0.35f * part + 0.65f * WWMath::Sin(part * PI * 0.5f)));
		mtx->Rotate_Z(f.roll * smooth(part));
		mtx->Translate(Vector3(0.0f, 0.0f, -MIDDLE));
	}
}

void UABlast_slope( Real x, Real y, Real *alongX, Real *alongY )
{
	const Real D = 6.0f, MOST = 0.7f;
	*alongX = max(-MOST, min(MOST, (TheTerrainLogic->getGroundHeight(x + D, y) - TheTerrainLogic->getGroundHeight(x - D, y)) / (2.0f * D)));
	*alongY = max(-MOST, min(MOST, (TheTerrainLogic->getGroundHeight(x, y + D) - TheTerrainLogic->getGroundHeight(x, y - D)) / (2.0f * D)));
}

namespace
{
	/// who lies follows the slope, else his head or his feet are in the ground
	void lean( const Object *obj, Matrix3D *mtx, Real share )
	{
		if (share <= 0.0f || obj->getLayer() != LAYER_GROUND)
			return;
		Real sx, sy;
		UABlast_slope(mtx->Get_X_Translation(), mtx->Get_Y_Translation(), &sx, &sy);
		const Real c = WWMath::Cosf(obj->getOrientation()), s = WWMath::Sinf(obj->getOrientation());
		mtx->Rotate_Y(-share * WWMath::Atan2f(sx * c + sy * s, 1.0f));
		mtx->Rotate_X(share * WWMath::Atan2f(sy * c - sx * s, 1.0f));
	}

	/// who drags or dresses him stands on the same plane, or on a slope his hands would be above him or beside him
	void tend( const Object *man, Matrix3D *mtx, Real share )
	{
		if (share <= 0.0f || man->getLayer() != LAYER_GROUND)
			return;
		const Coord3D *at = man->getPosition();
		Matrix3D level(TRUE);
		level.Set_Translation(Vector3(at->x, at->y, at->z));
		level.Rotate_Z(man->getOrientation());
		Matrix3D plane = level, back;
		lean(man, &plane, share);
		level.Get_Orthogonal_Inverse(back);
		mtx->Set_Z_Translation(mtx->Get_Z_Translation() + share * (at->z - mtx->Get_Z_Translation()));
		Matrix3D turned, whole;
		Matrix3D::Multiply(plane, back, &turned);
		Matrix3D::Multiply(turned, *mtx, &whole);
		*mtx = whole;
	}
}

void UABlast_draw( const Object *obj, Matrix3D *mtx )
{
	if (!obj || !obj->isKindOf(KINDOF_INFANTRY))
		return;
	const auto it = s_flights.find(obj->getID());
	if (it == s_flights.end())
	{
		Real share = 0.0f;
		if (const Object *wounded = UARescue_any() ? UARescue_tends(obj, &share) : nullptr)
			return tend(wounded, mtx, share);
		if (s_on && !obj->isEffectivelyDead() && !UADig_holds(obj) && !UARescue_lies(obj->getID()))
			sway(obj, mtx);
		if (UARescue_lies(obj->getID()))
			lean(obj, mtx, 1.0f);
		return;
	}
	const Flight& f = it->second;
	const Real t = (Real)(Int)(TheGameLogic->getFrame() - f.since) - 1.0f + TheFramePacer->getLogicFramePhase();
	if (f.rises)
	{
		const Real rises = (Real)(f.back ? RISES_BACK : RISES_FRONT) / (f.hurries ? HURRY : 1.0f);
		lean(obj, mtx, 1.0f - smooth(((Real)(Int)(TheGameLogic->getFrame() - f.rises) - 1.0f + TheFramePacer->getLogicFramePhase()) / rises));
	}
	else if (!f.tumbles && !f.dead)
		lean(obj, mtx, smooth(t / f.air));
	if (it->second.tumbles || it->second.dead)
		return;																		// UALimbs or UABlast_arc
	raise(it->second, mtx);
}

void UABlast_arc( const Object *obj, Matrix3D *mtx )
{
	const auto it = s_flights.find(obj->getID());
	if (it != s_flights.end())
		raise(it->second, mtx);
}

Bool UABlast_limbs( const Object *obj, UABlastThrow *out )
{
	if (s_flights.empty())
		return FALSE;
	const auto it = s_flights.find(obj->getID());
	if (it == s_flights.end() || !(it->second.tumbles || it->second.dead) || it->second.rises || TheGameLogic->getFrame() < it->second.since)
		return FALSE;
	const Flight& f = it->second;
	out->since = f.since;
	out->from = f.from;
	out->to = f.to;
	out->middle = f.middle;
	out->air = (Real)f.air;
	out->top = f.top;
	out->dead = f.dead;
	out->back = f.back;
	return TRUE;
}

Bool UABlast_kneels( const Object *obj )
{
	if (!s_on || !UADig_fits(obj) || UADig_holds(obj))
		return FALSE;
	Real chance;
	const Int up = shaken(obj, &chance);
	if (up >= 0 && chance < 0.45f && up < 25 + (Int)(chance * 100.0f))
		return TRUE;
	const UnsignedInt frame = TheGameLogic->getFrame();
	for (const Wave& w : s_waves)
		if (w.reach > 0.0f && frame - w.since < (UnsignedInt)DUCKS)
		{
			const Real d = WWMath::Sqrtf(sqr(obj->getPosition()->x - w.at.x) + sqr(obj->getPosition()->y - w.at.y));
			if (d < w.reach * 0.85f && (Real)(frame - w.since) > d / WAVE)
				return TRUE;
		}
	return FALSE;
}

UAPose UABlast_pose( const Object *obj, Real *rate )
{
	*rate = 1.0f;
	if (!obj || (s_flights.empty() && !UARescue_any()))
		return UAPOSE_NONE;
	const auto it = s_flights.find(obj->getID());
	if (it == s_flights.end())
	{
		const UAPose pose = UARescue_pose(obj);
		if (pose == UAPOSE_DRAGS || pose == UAPOSE_DRAGGED)
			*rate = UARescue_pace(obj) / PER_FRAME;
		else if (pose == UAPOSE_CRAWLS)
			*rate = 1.5f / UAMEN_SIZE;																// 0.16 units a frame, the clip makes 4.71 in 44
		return pose;
	}
	const Flight& f = it->second;
	const Int t = (Int)(TheGameLogic->getFrame() - f.since);
	if (t < 0)
		return UAPOSE_NONE;
	if (t < f.air)
	{
		*rate = f.tumbles ? 1.0f : (Real)IN_AIR / f.air;
		return f.tumbles ? UAPOSE_AIR : f.back ? UAPOSE_KNOCKED_BACK : UAPOSE_KNOCKED_FRONT;
	}
	if (f.rises)
	{
		*rate = f.hurries ? RISING * HURRY : RISING;
		return f.back ? UAPOSE_RISES_BACK : UAPOSE_RISES_FRONT;
	}
	return f.back ? UAPOSE_HITS_BACK : UAPOSE_HITS_FRONT;
}

void UABlast_test( Bool on )
{
	s_wanted = on;
	s_on = s_on && on;
}

void UABlast_print()
{
	fprintf(stderr, "[BLAST] frame %u %s: %d thrown and alive, %d thrown and dead\n", TheGameLogic->getFrame(), s_on ? "on" : "off", s_lived, s_dead);
}
