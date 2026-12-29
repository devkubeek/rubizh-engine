// UA build, Rubizh map: infantry behind cover and infantry against tanks, see UAHide.h.
// Game logic: runs the same way on every computer, no random numbers.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <map>
#include <vector>

#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "GameClient/UAHud.h"
#include "GameClient/UASelfTest.h"
#include "Common/PlayerList.h"
#include "GameLogic/AI.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/UAAmbush.h"
#include "GameLogic/UACover.h"
#include "GameLogic/UADig.h"
#include "GameLogic/UAHide.h"
#include "GameLogic/UASight.h"
#include "GameLogic/Weapon.h"
#include "WWMath/wwmath.h"

namespace
{
	const Int SECOND = LOGICFRAMES_PER_SECOND, EVERY = 10;
	const Real BESIDE = 18.0f;																///< so near to the wall he can be behind it
	const Real FRONT = 0.5f;																	///< cosine: 60 degrees to each side are the front, as many the rear
	const Int SETTLED = 2 * SECOND;														///< so long he has to be hidden before his shot is an ambush
	const Int VOLLEY = 6 * SECOND;														///< how long the shot may be on its way

	const Int RUN_OVER = 15;																	///< so often while he is under the tracks

	struct Man
	{
		UnsignedInt since;																			///< hidden from this frame on, 0 = not hidden
		UnsignedInt ambush;																			///< until this frame his next hit is the one from the ambush, 0 = none
		UnsignedInt look;																				///< the last look that found him behind something
	};
	std::map<ObjectID, Man> s_men;
	Bool s_on = FALSE, s_wanted = TRUE;
	Int s_front = 0, s_side = 0, s_rear = 0, s_ambushes = 0;		///< self-test

	Real flat2( const Coord3D& a, const Coord3D& b ) { return sqr(a.x - b.x) + sqr(a.y - b.y); }

	/// it flies level and meets the armour, however heavy; mortars, drones and what falls from above find the roof
	Bool meetsArmour( const DamageInfoInput& in )
	{
		DamageInfoInput light = in;
		light.m_amount = 1.0f;
		return UADig_stops(light);
	}

	/// the frame of the last shot with any of his weapons
	UnsignedInt lastShot( const Object *man )
	{
		UnsignedInt last = 0;
		for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
			if (const Weapon *w = man->getWeaponInWeaponSlot((WeaponSlotType)i))
				last = max(last, w->getLastShotFrame());
		return last;
	}

	/// the straight line between the two goes through the thing
	Bool crosses( const UACoverWall& o, const Coord3D& a, const Coord3D& b )
	{
		const Real dx = b.x - a.x, dy = b.y - a.y;
		if (o.minor < 0.0f)
		{
			const Real d2 = dx * dx + dy * dy;
			const Real t = d2 > 0.01f ? max(0.0f, min(1.0f, ((o.at.x - a.x) * dx + (o.at.y - a.y) * dy) / d2)) : 0.0f;
			return sqr(a.x + dx * t - o.at.x) + sqr(a.y + dy * t - o.at.y) < sqr(o.major);
		}
		// in the axes of the box
		const Real px = a.x - o.at.x, py = a.y - o.at.y;
		const Real p[2] = { px * o.c + py * o.s, py * o.c - px * o.s }, d[2] = { dx * o.c + dy * o.s, dy * o.c - dx * o.s }, half[2] = { o.major, o.minor };
		Real from = 0.0f, to = 1.0f;
		for (Int i = 0; i < 2; ++i)
		{
			if (fabsf(d[i]) < 0.0001f)
			{
				if (fabsf(p[i]) > half[i])
					return FALSE;
				continue;
			}
			Real t0 = (-half[i] - p[i]) / d[i], t1 = (half[i] - p[i]) / d[i];
			if (t0 > t1)
				std::swap(t0, t1);
			from = max(from, t0);
			to = min(to, t1);
		}
		return from < to;
	}

	struct Viewer { Coord3D at; Real range2; Bool over; Int side; };

	void look( UnsignedInt frame )
	{
		std::vector<Object *> men;
		std::vector<Viewer> viewers;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->isDestroyed() || obj->isEffectivelyDead())
				continue;
			const Int side = UAHud_sideOfObject(obj);
			if (side == 0)
				continue;
			const Real range = obj->getShroudClearingRange();
			if (range > 0.0f && !obj->isContained())
				viewers.push_back(Viewer{ *obj->getPosition(), sqr(range), !UASight_isBlocked(obj) || UASight_eye(obj) > UASight_eyeOfUnits(), side });
			if (!UADig_fits(obj) || obj->getLayer() != LAYER_GROUND || obj->getAIUpdateInterface()->isMoving())
				continue;
			const UnsignedInt shot = lastShot(obj);
			if (shot == 0 || frame - shot >= (UnsignedInt)UAHIDE_SHOT)
				men.push_back(obj);
		}
		std::vector<UACoverWall> walls;
		if (!men.empty())
			UACover_walls(nullptr, 0.0f, walls);
		std::vector<const UACoverWall *> beside;
		for (Object *man : men)
		{
			const Coord3D at = *man->getPosition();
			beside.clear();
			for (const UACoverWall& w : walls)
				if (!w.machine && flat2(w.at, at) < sqr(w.reach + BESIDE))
					beside.push_back(&w);
			if (beside.empty())
				continue;
			const Int side = UAHud_sideOfObject(man);
			Bool seen = FALSE;
			for (const Viewer& v : viewers)
			{
				const Real d2 = flat2(v.at, at);
				if (v.side == side || d2 > v.range2)
					continue;
				seen = v.over || d2 < sqr(UAHIDE_CLOSE);
				if (!seen)
				{
					seen = TRUE;
					for (const UACoverWall *w : beside)
						if (crosses(*w, v.at, at))
						{
							seen = FALSE;
							break;
						}
				}
				if (seen)
					break;
			}
			if (seen)
				continue;
			Man& m = s_men[man->getID()];
			if (m.since == 0)
				m.since = frame;
			m.look = frame;
		}
		for (auto it = s_men.begin(); it != s_men.end(); )
		{
			Man& m = it->second;
			if (m.look != frame && m.since != 0)
			{
				// he comes out, moves or has shot: that shot is the ambush
				const Object *man = TheGameLogic->findObjectByID(it->first);
				const UnsignedInt shot = man ? lastShot(man) : 0;
				m.ambush = shot > m.look && m.look - m.since >= (UnsignedInt)SETTLED ? shot + VOLLEY : 0;
				m.since = 0;
			}
			if (m.since == 0 && m.ambush < frame)
				it = s_men.erase(it);
			else
				++it;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void UAHide_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	if (frame != s_last + 1 || frame < 5)			// another match or a loaded one
	{
		s_men.clear();
		s_on = FALSE;
		s_front = s_side = s_rear = s_ambushes = 0;
	}
	s_last = frame;
	if (!s_wanted || frame % EVERY != 3)
		return;
	if (!s_on)
		s_on = TheScriptEngine && TheScriptEngine->getCounter("RzA6Clock") != nullptr;
	if (s_on)
		look(frame);
}

Bool UAHide_hidden( const Object *man )
{
	if (man->isKindOf(KINDOF_VEHICLE))
		return UAAmbush_hidden(man);
	if (s_men.empty() || !man->isKindOf(KINDOF_INFANTRY))
		return FALSE;
	const auto it = s_men.find(man->getID());
	if (it == s_men.end() || it->second.since == 0)
		return FALSE;
	const UnsignedInt shot = lastShot(man);
	return shot == 0 || TheGameLogic->getFrame() - shot >= (UnsignedInt)UAHIDE_SHOT;		// a shot gives him away in the same frame
}

Bool UAHide_from( const Object *man, Int player )
{
	if (man->isKindOf(KINDOF_VEHICLE) ? !UAAmbush_hidden(man) : s_men.empty() || !man->isKindOf(KINDOF_INFANTRY))
		return FALSE;
	const Player *who = ThePlayerList->getNthPlayer(player);
	const Int side = who ? UAHud_side(who) : 0;
	return side != 0 && side != UAHud_sideOfObject(man) && UAHide_hidden(man);
}

Bool UAHide_isTank( const Object *obj )
{
	return obj->isKindOf(KINDOF_VEHICLE) && !obj->isKindOf(KINDOF_AIRCRAFT) && !obj->isKindOf(KINDOF_DRONE) && obj->getCrusherLevel() > 1 && !UASight_flies(obj);
}

Real UAHide_aspect( const Object *tank, const Coord3D& from )
{
	const Coord3D& at = *tank->getPosition();
	const Real dx = from.x - at.x, dy = from.y - at.y, d = max(1.0f, WWMath::Sqrtf(dx * dx + dy * dy));
	return (dx * WWMath::Cosf(tank->getOrientation()) + dy * WWMath::Sinf(tank->getOrientation())) / d;
}

Real UAHide_damage( const Object *victim, const DamageInfoInput& in, Real amount )
{
	if (!s_on || !s_wanted || amount <= 0.0f || in.m_kill || !IsHealthDamagingDamage(in.m_damageType))
		return amount;
	const Object *source = TheGameLogic->findObjectByID(in.m_sourceID);
	if (!source || source == victim)
		return amount;
	if (in.m_damageType == DAMAGE_CRUSH)		// a rule of UAInfantry for late minutes, here from the first one
	{
		if (!victim->isKindOf(KINDOF_INFANTRY) || !source->isKindOf(KINDOF_VEHICLE) || UAHud_sideOfObject(victim) == 0)
			return amount;
		return (TheGameLogic->getFrame() + victim->getID()) % RUN_OVER == 0 ? min(amount, victim->getBodyModule()->getMaxHealth() * (UAHIDE_CRUSH / 100.0f)) : 0.0f;
	}
	if (victim->isKindOf(KINDOF_INFANTRY))
		return UAHide_isTank(source) ? amount * (UAHIDE_TANKS / 100.0f) : amount;
	if (source->isKindOf(KINDOF_VEHICLE))
		return UAAmbush_damage(source, victim, amount);
	if (!source->isKindOf(KINDOF_INFANTRY) || !UAHide_isTank(victim) || !meetsArmour(in))
		return amount;
	const Real ahead = UAHide_aspect(victim, *source->getPosition());
	const Bool front = ahead > FRONT, rear = ahead < -FRONT;
	if (front)
		amount = min(amount * (UAHIDE_FRONT / 100.0f), victim->getBodyModule()->getMaxHealth() * (UAHIDE_FRONT_MOST / 100.0f));
	else if (rear)
		amount *= UAHIDE_REAR / 100.0f;
	const auto it = s_men.find(in.m_sourceID);
	if (it != s_men.end())
	{
		const Man& m = it->second;
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (m.ambush >= frame || (m.since != 0 && m.look - m.since >= (UnsignedInt)SETTLED))
			amount *= UAHIDE_AMBUSH / 100.0f;
	}
	return amount;
}

/// the hit was real, not only reckoned: the ambush is over
void UAHide_struck( const Object *victim, const DamageInfoInput& in )
{
	if (UASelfTest_on() && victim->isKindOf(KINDOF_INFANTRY))
	{
		const Object *by = TheGameLogic->findObjectByID(in.m_sourceID);
		fprintf(stderr, "[MAN] frame %u at %.0f %.0f type %d amount %.0f left %.0f by %s\n", TheGameLogic->getFrame(), victim->getPosition()->x, victim->getPosition()->y, (Int)in.m_damageType, in.m_amount,
			victim->getBodyModule()->getHealth(), by ? by->getTemplate()->getName().str() : "-");
	}
	const Object *source = TheGameLogic->findObjectByID(in.m_sourceID);
	if (s_on && s_wanted && source && source->isKindOf(KINDOF_VEHICLE) && in.m_damageType != DAMAGE_CRUSH && IsHealthDamagingDamage(in.m_damageType))
		UAAmbush_struck(source, victim);
	if (!s_on || !UAHide_isTank(victim) || !meetsArmour(in))
		return;
	if (!source || !source->isKindOf(KINDOF_INFANTRY))
		return;
	const Real ahead = UAHide_aspect(victim, *source->getPosition());
	++(ahead > FRONT ? s_front : ahead < -FRONT ? s_rear : s_side);
	if (UASelfTest_on())
		fprintf(stderr, "[HIT] frame %u at %.0f %.0f aspect %.2f distance %.0f by %s\n", TheGameLogic->getFrame(), victim->getPosition()->x, victim->getPosition()->y, ahead,
			WWMath::Sqrtf(flat2(*victim->getPosition(), *source->getPosition())), source->getTemplate()->getName().str());
	const auto it = s_men.find(in.m_sourceID);
	if (it == s_men.end())
		return;
	Man& m = it->second;
	if (m.ambush >= TheGameLogic->getFrame() || (m.since != 0 && m.look - m.since >= (UnsignedInt)SETTLED))
		++s_ambushes;
	s_men.erase(it);
}

void UAHide_test( Bool on )
{
	s_wanted = on;
	s_men.clear();
}

void UAHide_print()
{
	Int hidden = 0;
	for (const auto& m : s_men)
		hidden += m.second.since != 0 ? 1 : 0;
	fprintf(stderr, "[HIDE] frame %u %s: %d men hidden now; hits on tanks: %d in front, %d from the side, %d from behind, %d from an ambush\n", TheGameLogic->getFrame(), s_on && s_wanted ? "on" : "off",
		hidden, s_front, s_side, s_rear, s_ambushes);
}
