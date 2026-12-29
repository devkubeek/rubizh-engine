// UA build, Rubizh map: wounded soldiers and those who drag them away, see UARescue.h.
// Game logic: runs the same way on every computer, no random numbers.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <map>
#include <set>
#include <vector>

#include "Common/FramePacer.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "GameClient/UAHud.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/AI.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameClient/UABlood.h"
#include "GameLogic/UABlast.h"
#include "GameLogic/UACover.h"
#include "GameLogic/UADig.h"
#include "GameLogic/UARescue.h"
#include "GameLogic/UAMenSize.h"
#include "GameLogic/UATourniquet.h"
#include "GameLogic/Weapon.h"
#include "WWMath/wwmath.h"

namespace
{
	const Int SECOND = LOGICFRAMES_PER_SECOND;
	const Int AT_ONCE = 4;																			///< wounded of one player
	const Int APART = 4 * SECOND;															///< from one to the next of a player
	const Int WAITS = 20 * SECOND, RUNS = 8 * SECOND, DRAGS = 12 * SECOND, DRESSES = 4 * SECOND, MEDIC_DRESSES = 2 * SECOND, FALLS = 58;		///< FALLS: frames of the falling clip
	const Int ROLLS = 20;																				///< frames in which he is rolled over
	// the scene of two bodies in tools/cover/duo.py, the same numbers there. Places are seen from the wounded man on his back: x to his feet, y to his left.
	// He squats over the head and takes the straps, raises the shoulders; drags; lets him down, goes round to his side (from WALKS to SIDE) and kneels; stands up.
	const Int TAKES = 54, TAKES_PLACE = 10, LETS = 74, WALKS = 24, SIDE = 62, STANDS = 40;		///< the wounded man rises only when the helper stands and has stepped back
	const Real S = UAMEN_SIZE, POST = 13.6f * S, AXIS = -1.35f * S, FLANK_X = -4.6f * S, FLANK_Y = 5.2f * S, STEPS_BACK = 4.6f * S;		///< of the clips, both bodies are as large as all men are drawn
	const Real PACE = 0.22f, STARTS = 0.012f, STRIDE = 5.28f * S;		///< dragging: units a frame, how it grows and ends; both feet once: the way is a whole number of them
	const Real CALL = 110.0f, CALL_MEDIC = 220.0f, GRAB = 4.0f, ROLLS_AT = 30.0f;		///< who hears him; so near to the place he squats down; so near is the helper when he turns over on his back
	const Int LOOKS = 95;																				///< who can crawl does so for a while before a comrade runs to him
	const Real CRAWLS = 0.16f, NEAR_ENOUGH = 32.0f;							///< units in a frame towards him, until he is so near
	const Real AWAY = 38.0f;																		///< without cover: so far from the shooter
	const Real LEFT = 0.05f, BADLY = 0.25f, TORN = 0.5f;				///< health: the least that he keeps; he fights on until so little is left; a hit so far beyond the last of it kills
	const Real UP = 0.4f, MEDIC_UP = 0.7f;											///< health when the tourniquet has done its work: just enough, or well dressed by a medic
	const Real STANDS_UP = 0.15f;																///< with so much he gets up, the rest comes little by little
	// he fires with one hand, on his back, over his feet: seldom and badly. The clip _SHO knows the same frames.
	const Int AIMS = 60, SHOT_1 = 18, SHOT_2 = 30, RESTS = 40, CRAWLS_FOR = 110, DRAG_SHOTS = 40, BURST = 2;		///< frames
	const Real ARC = 0.5f;																			///< cosine: so far to both sides

	enum State { LYING, COMING, TAKEN, DRAGGED, DRESSED };
	struct Case
	{
		State state;
		ObjectID helper, foe, hope;																///< hope: the comrade next to him when he fell
		UnsignedInt fell, since;
		Coord3D at, to, stain;
		Real angle;
		Bool thrown, back;																				///< by an explosion, he lies on his back
		Bool fresh;																								///< nobody has been called yet
		Bool creeps, crawls;															///< his head points to that comrade: he will crawl to him; he does it now
		UnsignedInt rolled;																				///< when he turned over from his back to crawl
		Bool goesOn, helperGoesOn;																///< bots: the attack that they were on
		Coord3D goal, helperGoal;
		Coord3D post, aim;																					///< behind his head on the line of his body; where the helper is sent
		Real pace, base;																						///< in this frame; without the heaves
		UnsignedInt shoots;																				///< since then he aims and fires, 0 = he does not
		Int shots;
	};
	std::map<ObjectID, Case> s_cases;
	std::map<ObjectID, Bool> s_bodies;													///< died waiting: TRUE = on his back; drawing only
	std::set<ObjectID> s_once;																	///< who has been wounded already
	std::map<Int, UnsignedInt> s_last;													///< of a player: when the last one fell
	Bool s_on = FALSE, s_wanted = UARESCUE_ON;
	Int s_fallen = 0, s_saved = 0, s_died = 0;									///< self-test

	Real flat2( const Coord3D& a, const Coord3D& b ) { return sqr(a.x - b.x) + sqr(a.y - b.y); }

	void lay( Object *man, Bool down )
	{
		const ObjectStatusMaskType all = MAKE_OBJECT_STATUS_MASK2(OBJECT_STATUS_MASKED, OBJECT_STATUS_NO_ATTACK);
		if (down)
		{
			man->setStatus(all);
			TheGameLogic->deselectObject(man, PLAYERMASK_ALL, TRUE);
			man->getAIUpdateInterface()->aiIdle(CMD_FROM_AI);
		}
		else
			man->clearStatus(all);
	}

	/// he can stand again; the tourniquet brings him up to this share of his health
	void restore( Object *man, Real goal, Object *helper )
	{
		const BodyModuleInterface *body = man->getBodyModule();
		man->attemptHealing(max(0.0f, STANDS_UP * body->getMaxHealth() - body->getHealth()), helper);
		UATourniquet_put(man, goal - body->getHealth() / body->getMaxHealth(), UATOURNIQUET_FRAMES, helper != nullptr);
	}

	/// every army has its own, the word in the name of the template is enough
	Bool isMedic( const Object *man ) { return man && strstr(man->getTemplate()->getName().str(), "Medic") != nullptr; }

	Int dressing( const Object *helper ) { return isMedic(helper) ? MEDIC_DRESSES : DRESSES; }

	Bool helps( ObjectID id )
	{
		for (const auto& c : s_cases)
			if (c.second.helper == id)
				return TRUE;
		return FALSE;
	}

	/// the nearest free man of the same player who can run to him in a straight line
	Object *helperFor( const Object *man )
	{
		Object *best = nullptr;
		Real least = 0.0f;
		Bool medic = FALSE;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj == man || !obj->isKindOf(KINDOF_INFANTRY) || obj->getControllingPlayer() != man->getControllingPlayer())
				continue;
			const Real way = flat2(*obj->getPosition(), *man->getPosition());
			const Bool knows = isMedic(obj);
			if (way > sqr(knows ? CALL_MEDIC : CALL) || (best && (medic && !knows || medic == knows && way >= least)) || s_cases.count(obj->getID()) || helps(obj->getID()))
				continue;
			if (UACover_free(obj) && UACover_open(obj, *man->getPosition()))
			{
				best = obj;
				least = way;
				medic = knows;
			}
		}
		return best;
	}

	/// the way he points when he lies on his back, his head stays where it is
	Real backAngle( const Case& c ) { return c.back ? c.angle : normalizeAngle(c.angle + PI); }

	Coord3D seenFrom( const Coord3D& at, Real angle, Real x, Real y )
	{
		const Real co = WWMath::Cosf(angle), si = WWMath::Sinf(angle);
		Coord3D p;
		p.set(at.x + co * x - si * y, at.y + si * x + co * y, 0.0f);
		p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
		return p;
	}

	void findPost( Case& c ) { c.post = seenFrom(c.at, backAngle(c), -POST, 0.0f); }

	/// where the helper stands at his head; the clips of the lying men are a little beside their middle
	Coord3D spot( const Case& c ) { return seenFrom(c.at, backAngle(c), -POST, AXIS); }

	void rollOver( Case& c )
	{
		if (c.back)
			return;
		c.back = TRUE;
		c.angle = normalizeAngle(c.angle + PI);
		c.creeps = c.crawls = FALSE;
	}

	/// he comes from beyond the head, so that he sees his comrade in front of him when he stops; from the side of the feet he runs round him
	void approach( Case& c, Object *helper )
	{
		findPost(c);
		c.aim = c.post;
		const Coord3D place = spot(c);
		const Real hx = (c.post.x - c.at.x) / POST, hy = (c.post.y - c.at.y) / POST;
		const Real rx = helper->getPosition()->x - c.post.x, ry = helper->getPosition()->y - c.post.y, along = rx * hx + ry * hy, aside = ry * hx - rx * hy, side = aside < 0.0f ? -1.0f : 1.0f;
		std::vector<Coord3D> way;
		const auto through = [&]( Real a, Real s )
		{
			Coord3D p;
			p.set(c.post.x + hx * a - hy * s * side, c.post.y + hy * a + hx * s * side, 0.0f);
			p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
			way.push_back(p);
		};
		if (along < -4.0f)
			through(-3.0f, 11.0f);
		if (along < 0.7f * fabs(aside))
			through(7.0f, 5.0f);
		way.push_back(place);
		helper->getAIUpdateInterface()->aiFollowExitProductionPath(&way, nullptr, CMD_FROM_AI);
	}

	void send( Case& c, Object *helper )
	{
		c.helper = helper->getID();
		c.helperGoesOn = UACover_attackGoal(helper, &c.helperGoal);
		c.state = COMING;
		c.since = TheGameLogic->getFrame();
		UACover_forget(c.helper);
		approach(c, helper);
	}

	void goOn( Object *man, Bool goesOn, const Coord3D& goal )
	{
		if (man && goesOn && !man->isEffectivelyDead() && man->getAIUpdateInterface()->isIdle())
			man->getAIUpdateInterface()->aiAttackMoveToPosition(&goal, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
	}

	void die( Object *man, const Case& c )
	{
		lay(man, FALSE);
		s_bodies[man->getID()] = c.back;
		DamageInfo hit;
		hit.in.m_damageType = DAMAGE_UNRESISTABLE;
		hit.in.m_deathType = DEATH_NORMAL;
		hit.in.m_sourceID = TheGameLogic->findObjectByID(c.foe) ? c.foe : INVALID_ID;
		hit.in.m_amount = HUGE_DAMAGE_AMOUNT;
		hit.in.m_kill = TRUE;
		man->attemptDamage(&hit);
		++s_died;
	}

	/// Lies his head towards the nearest comrade and not towards the enemy? Then nobody has to turn him round, and he helps himself.
	void decide( Case& c )
	{
		const Object *hope = TheGameLogic->findObjectByID(c.hope), *foe = TheGameLogic->findObjectByID(c.foe);
		c.creeps = FALSE;
		if (!hope)
			return;
		const Real hx = hope->getPosition()->x - c.at.x, hy = hope->getPosition()->y - c.at.y, d = WWMath::Sqrtf(hx * hx + hy * hy), head = c.back ? -1.0f : 1.0f;
		c.creeps = d > 2.0f * NEAR_ENOUGH && (hx * WWMath::Cosf(c.angle) + hy * WWMath::Sinf(c.angle)) * head > 0.35f * d
			&& (!foe || hx * (c.at.x - foe->getPosition()->x) + hy * (c.at.y - foe->getPosition()->y) > 0.0f);
	}

	/// an enemy on foot in front of his feet whom he sees
	Object *targetOf( const Object *man, const Case& c )
	{
		const Weapon *gun = man->getWeaponInWeaponSlot(PRIMARY_WEAPON);
		if (!c.back || !gun || gun->getDamageType() != DAMAGE_SMALL_ARMS || !man->getControllingPlayer())
			return nullptr;
		const Real reach = min(170.0f, gun->getAttackRange(man)), fx = WWMath::Cosf(c.angle), fy = WWMath::Sinf(c.angle);
		const Int player = man->getControllingPlayer()->getPlayerIndex();
		Object *best = nullptr;
		Real least = sqr(reach);
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!obj->isKindOf(KINDOF_INFANTRY) || obj->isEffectivelyDead() || obj->isContained() || obj->testStatus(OBJECT_STATUS_MASKED))
				continue;
			const Real dx = obj->getPosition()->x - c.at.x, dy = obj->getPosition()->y - c.at.y, d2 = sqr(dx) + sqr(dy);
			if (d2 >= least || d2 < 1.0f || dx * fx + dy * fy < ARC * WWMath::Sqrtf(d2) || man->getRelationship(obj) != ENEMIES || obj->getShroudedStatus(player) != OBJECTSHROUD_CLEAR)
				continue;
			best = obj;
			least = d2;
		}
		return best;
	}

	/// two rounds, one after the other
	Bool shotNow( Int t, Int first ) { return t >= first && t < first + 3 * BURST && (t - first) % 3 == 0; }

	void fire( Object *man, Case& c )
	{
		Object *foe = targetOf(man, c);
		if (!foe)
			return;
		const WeaponTemplate *gun = man->getWeaponInWeaponSlot(PRIMARY_WEAPON)->getTemplate();
		++c.shots;
		if (UASelfTest_on())
			fprintf(stderr, "[RESCUE] frame %u %d fires with one hand at %d, shot %d\n", TheGameLogic->getFrame(), (Int)man->getID(), (Int)foe->getID(), c.shots);
		if (c.shots % (3 * BURST) == 0)
		{
			TheWeaponStore->createAndFireTempWeapon(gun, man, foe);
			return;
		}
		// past him; one round in six hits
		Coord3D by = *foe->getPosition();
		const Real side = c.shots % 2 ? 7.0f : -7.0f, dx = by.x - c.at.x, dy = by.y - c.at.y, d = WWMath::Sqrtf(dx * dx + dy * dy);
		by.x -= dy / d * side;
		by.y += dx / d * side;
		TheWeaponStore->createAndFireTempWeapon(gun, man, &by);
	}

	/// on his back while he waits
	void shoot( Object *man, Case& c, UnsignedInt frame )
	{
		if (c.shoots && frame - c.shoots >= (UnsignedInt)(AIMS + RESTS))
			c.shoots = 0;
		if (!c.shoots)
		{
			if (c.back && !c.creeps && frame % 10 == 0 && frame - c.fell > (UnsignedInt)(FALLS + 20) && targetOf(man, c))
				c.shoots = frame;
			return;
		}
		const Int t = (Int)(frame - c.shoots);
		if (shotNow(t, SHOT_1) || shotNow(t, SHOT_2))
			fire(man, c);
	}

	/// he does not wait: he turns over and crawls towards his comrade, now and then he turns round and fires
	void crawl( Object *man, const Object *helper, Case& c, UnsignedInt frame )
	{
		c.crawls = FALSE;
		if (!c.creeps || !helper || helper->isEffectivelyDead() || frame - c.fell <= (UnsignedInt)(FALLS + 8))
			return;
		const Real dx = helper->getPosition()->x - c.at.x, dy = helper->getPosition()->y - c.at.y;
		if (c.shoots && frame - c.shoots < (UnsignedInt)AIMS)
			return;
		if (sqr(dx) + sqr(dy) < sqr(NEAR_ENOUGH))
		{
			if (!c.back)
				rollOver(c);																				// here he waits for him
			return;
		}
		if (c.back)
		{
			c.back = FALSE;
			c.angle = normalizeAngle(c.angle + PI);									// his head stays where it is
			c.rolled = frame;
		}
		if (c.rolled && frame - c.rolled < (UnsignedInt)ROLLS)
			return;
		if (c.rolled && frame - c.rolled >= (UnsignedInt)CRAWLS_FOR)
		{
			Case back = c;
			back.back = TRUE;
			back.angle = normalizeAngle(c.angle + PI);
			if (targetOf(man, back))
			{
				c.back = TRUE;
				c.angle = back.angle;
				c.shoots = frame;
				return;
			}
			c.rolled = frame - ROLLS;
		}
		const Real turn = normalizeAngle(WWMath::Atan2f(dy, dx) - c.angle);
		c.angle = normalizeAngle(c.angle + max(-0.035f, min(0.035f, turn)));
		Coord3D p = c.at;
		p.x += WWMath::Cosf(c.angle) * CRAWLS;
		p.y += WWMath::Sinf(c.angle) * CRAWLS;
		p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
		if (!UACover_open(man, p))
			return;
		c.at = p;
		c.crawls = TRUE;
		if (flat2(c.at, c.stain) > sqr(2.5f))
		{
			UABlood_trail(man, c.stain, c.at, 0.7f);
			c.stain = c.at;
		}
	}

	/// Where the helper takes him: backwards from where he squats, so that nobody has to turn round
	Coord3D shelter( Object *helper, const Case& c )
	{
		const Coord3D here = c.post;
		const Real hx = (c.post.x - c.at.x) / POST, hy = (c.post.y - c.at.y) / POST;
		const Object *foe = TheGameLogic->findObjectByID(c.foe);
		Coord3D to = here;
		if (foe && UACover_place(helper, foe, &to))
		{
			const Real dx = to.x - here.x, dy = to.y - here.y, d = WWMath::Sqrtf(dx * dx + dy * dy);
			if (d > 10.0f && dx * hx + dy * hy > 0.7f * d)
				return to;
		}
		static const Real TURNS[5] = { 0.0f, 0.35f, -0.35f, 0.7f, -0.7f };
		for (Real way = AWAY; way > 10.0f; way -= 10.0f)
			for (Real turn : TURNS)
			{
				const Real c1 = WWMath::Cosf(turn), s1 = WWMath::Sinf(turn);
				Coord3D p;
				p.set(here.x + (hx * c1 - hy * s1) * way, here.y + (hy * c1 + hx * s1) * way, 0.0f);
				p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
				if (UACover_open(helper, p) && UACover_open(helper, seenFrom(p, WWMath::Atan2f(here.y - p.y, here.x - p.x), POST + FLANK_X, FLANK_Y)))
					return p;
			}
		return here;
	}

	void put( Object *man, Coord3D at, Real angle )
	{
		if (man->getLayer() == LAYER_GROUND)
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
		man->setPosition(&at);
		man->setOrientation(angle);
	}

	/// one frame of one wounded; FALSE = it is over
	Bool live( ObjectID id, Case& c, UnsignedInt frame )
	{
		Object *man = TheGameLogic->findObjectByID(id), *helper = c.helper != INVALID_ID ? TheGameLogic->findObjectByID(c.helper) : nullptr;
		if (!man || man->isEffectivelyDead())
		{
			if (c.state != LYING)
				goOn(helper, c.helperGoesOn, c.helperGoal);
			return FALSE;
		}
		AIUpdateInterface *own = man->getAIUpdateInterface();
		if (own && !own->isIdle() && own->getLastCommandSource() == CMD_FROM_PLAYER)		// his commander sends him away: he gets up as he is, limps and bleeds
		{
			lay(man, FALSE);
			UABlast_rise(man, c.back);
			if (c.state != LYING)
				goOn(helper, c.helperGoesOn, c.helperGoal);
			if (UASelfTest_on())
				fprintf(stderr, "[RESCUE] frame %u %d is ordered up with %.0f\n", frame, (Int)id, man->getBodyModule()->getHealth());
			return FALSE;
		}
		AIUpdateInterface *legs = helper ? helper->getAIUpdateInterface() : nullptr;
		const Bool mine = legs && !helper->isEffectivelyDead() && !helper->isContained() && helper->getControllingPlayer() == man->getControllingPlayer()
			&& (legs->isIdle() || (legs->getAIStateType() == AI_FOLLOW_EXITPRODUCTION_PATH || c.state >= TAKEN) && legs->getLastCommandSource() == CMD_FROM_AI);
		if (c.state != LYING && !mine)					// he fell too, or has another order
		{
			if (c.state == TAKEN && !c.back)
				c.creeps = FALSE;
			c.state = LYING;
			c.helper = INVALID_ID;
			c.since = frame;
			c.crawls = FALSE;
		}
		if (UABlast_flies(id) || (c.thrown && frame - c.fell < (UnsignedInt)FALLS))		// UABlast moves him
		{
			c.at = *man->getPosition();
			c.angle = man->getOrientation();
			c.stain = c.at;
			return TRUE;
		}

		switch (c.state)
		{
			case LYING:
				if (frame - c.since > (UnsignedInt)WAITS || frame - c.fell > (UnsignedInt)(3 * WAITS / 2))
				{
					die(man, c);
					return FALSE;
				}
				if (c.fresh && c.thrown)														// only now he lies still
					decide(c);
				if (((frame + id) % 15 == 0 || c.fresh) && (!c.creeps || frame - c.fell >= (UnsignedInt)LOOKS))
					if (Object *who = helperFor(man))
					{
						c.hope = who->getID();
						send(c, who);
					}
				c.fresh = FALSE;
				if (c.state == LYING)
				{
					crawl(man, TheGameLogic->findObjectByID(c.hope), c, frame);
					shoot(man, c, frame);
				}
				break;
			case COMING:
				if (frame - c.fell > (UnsignedInt)FALLS && !c.crawls && flat2(*helper->getPosition(), spot(c)) < sqr(GRAB) && flat2(c.aim, c.post) < 1.0f)
				{
					rollOver(c);
					c.state = TAKEN;
					c.since = frame;
					legs->aiIdle(CMD_FROM_AI);
				}
				else if (frame - c.since > (UnsignedInt)RUNS)
				{
					c.state = LYING;
					c.helper = INVALID_ID;
					c.crawls = FALSE;
				}
				else
				{
					if (frame - c.fell > (UnsignedInt)(FALLS + 8) && flat2(*helper->getPosition(), c.at) < sqr(ROLLS_AT))
					{
						rollOver(c);																// on his back before anybody stands over him, and quiet
						c.shoots = 0;
					}
					else
					{
						crawl(man, helper, c, frame);
						shoot(man, c, frame);
					}
					findPost(c);
					if (flat2(c.aim, c.post) >= 1.0f && (!c.crawls || (frame + id) % 15 == 0) || legs->isIdle())
						approach(c, helper);
				}
				break;
			case TAKEN:
			{
				// he squats down over the head and gets to the exact place while he does
				const Int t = (Int)(frame - c.since);
				const Real left = (Real)max(1, TAKES_PLACE - t + 1);
				const Coord3D place = spot(c);
				Coord3D p = *helper->getPosition();
				p.x += (place.x - p.x) / left;
				p.y += (place.y - p.y) / left;
				put(helper, p, normalizeAngle(helper->getOrientation() + normalizeAngle(c.angle - helper->getOrientation()) / left));
				if (t >= TAKES)
				{
					c.to = shelter(helper, c);
					// whole steps, so that he ends on the feet on which he began
					const Real dx = c.to.x - c.post.x, dy = c.to.y - c.post.y, d = WWMath::Sqrtf(dx * dx + dy * dy), whole = WWMath::Floor(d / STRIDE + 0.05f) * STRIDE;
					c.to.x = c.post.x + (d > 0.1f ? dx / d * whole : 0.0f);
					c.to.y = c.post.y + (d > 0.1f ? dy / d * whole : 0.0f);
					c.state = DRAGGED;
					c.since = frame;
					c.pace = c.base = 0.0f;
					c.shoots = 0;
				}
				break;
			}
			case DRAGGED:
			{
				// the helper goes backwards, the wounded man hangs behind him as on a rope
				const Real dx = c.to.x - c.post.x, dy = c.to.y - c.post.y, d = WWMath::Sqrtf(dx * dx + dy * dy);
				c.base = min(min(PACE, c.base + STARTS), max(0.03f, WWMath::Sqrtf(2.0f * STARTS * d)));
				// he heaves with every step; the way is a whole number of strides, so what is left of it tells the step
				c.pace = min(d, c.base * (1.0f - 0.45f * WWMath::Cosf(4.0f * PI * (2.0f * PACE - d) / STRIDE)));
				if (shotNow((Int)((frame - c.since) % DRAG_SHOTS), 20))
					fire(man, c);
				if (d < 0.01f || frame - c.since > (UnsignedInt)DRAGS)
				{
					c.state = DRESSED;
					c.since = frame;
					break;
				}
				c.post.x += dx / d * c.pace;
				c.post.y += dy / d * c.pace;
				const Real rx = c.at.x - c.post.x, ry = c.at.y - c.post.y, long_ = max(0.1f, WWMath::Sqrtf(rx * rx + ry * ry));
				c.at.x = c.post.x + rx / long_ * POST;
				c.at.y = c.post.y + ry / long_ * POST;
				c.at.z = TheTerrainLogic->getGroundHeight(c.at.x, c.at.y);
				c.angle = WWMath::Atan2f(ry, rx);
				put(helper, spot(c), c.angle);
				if (flat2(c.at, c.stain) > sqr(2.5f))
				{
					UABlood_trail(man, c.stain, c.at, 1.0f);
					c.stain = c.at;
				}
				break;
			}
			case DRESSED:
			{
				// the way round his shoulders and at the end a step away from him, helper_place() and rise_place() in duo.py
				const Int t = (Int)(frame - c.since), up = t - LETS - dressing(helper);
				const auto ease = []( Real x ) { x = max(0.0f, min(1.0f, x)); return x * x * x * (10.0f + x * (6.0f * x - 15.0f)); };
				const Real k = ease((Real)(t - WALKS) / (SIDE - WALKS)), a = 0.5f * PI * k, b = 0.5f * PI * min(1.0f, 1.4f * k), away = STEPS_BACK * ease((Real)(up - 12) / (STANDS - 14));
				c.pace = 0.0f;
				put(helper, seenFrom(c.at, c.angle, -POST + (FLANK_X + POST) * (1.0f - WWMath::Cosf(a)), AXIS + FLANK_Y * WWMath::Sinf(b) + away), normalizeAngle(c.angle - a));
				if (up >= STANDS)
				{
					lay(man, FALSE);
					restore(man, isMedic(helper) ? MEDIC_UP : UP, helper);
					if (isMedic(helper))
						s_once.erase(id);
					goOn(helper, c.helperGoesOn, c.helperGoal);
					goOn(man, c.goesOn, c.goal);
					UABlast_rise(man, c.back);
					++s_saved;
					if (UASelfTest_on())
						fprintf(stderr, "[RESCUE] frame %u %d gets up with %.0f of %.0f\n", frame, (Int)id, man->getBodyModule()->getHealth(), man->getBodyModule()->getMaxHealth());
					return FALSE;
				}
				break;
			}
		}
		man->setPosition(&c.at);
		man->setOrientation(c.angle);
		return TRUE;
	}
}

//-------------------------------------------------------------------------------------------------
void UARescue_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_before = 0;
	if (frame != s_before + 1 || frame < 5)
	{
		// another match or a loaded one: nobody stays on the ground for ever
		s_cases.clear();
		s_once.clear();
		s_bodies.clear();
		s_last.clear();
		s_fallen = s_saved = s_died = 0;
		s_on = FALSE;
		if (frame > 5)
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				if (UADig_fits(obj) && obj->testStatus(OBJECT_STATUS_MASKED) && obj->testStatus(OBJECT_STATUS_NO_ATTACK))
					lay(obj, FALSE);
	}
	s_before = frame;
	UABlood_walk();
	if (!s_on && s_wanted && frame % SECOND == 0)
		s_on = TheScriptEngine && TheScriptEngine->getCounter("RzA6Clock") != nullptr;
	for (auto it = s_cases.begin(); it != s_cases.end(); )
		it = live(it->first, it->second, frame) ? std::next(it) : s_cases.erase(it);
}

Bool UARescue_falls( Object *victim, const DamageInfoInput& in, Real *amount )
{
	if (!s_on || in.m_kill || !UADig_fits(victim) || !UADig_stops(in) || UADig_has(victim) || victim->getLayer() != LAYER_GROUND || s_cases.count(victim->getID()) || s_once.count(victim->getID()))
		return FALSE;
	const Player *owner = victim->getControllingPlayer();
	const Object *foe = TheGameLogic->findObjectByID(in.m_sourceID);
	if (!owner || UAHud_side(owner) == 0 || !foe || foe->getRelationship(victim) != ENEMIES)
		return FALSE;
	const BodyModuleInterface *body = victim->getBodyModule();
	const Real left = body->getHealth() - *amount, whole = body->getMaxHealth();
	if (left > BADLY * whole || left < -TORN * whole)
		return FALSE;
	const UnsignedInt frame = TheGameLogic->getFrame();
	const Int player = owner->getPlayerIndex();
	const auto last = s_last.find(player);
	if (last != s_last.end() && frame - last->second < (UnsignedInt)APART)
		return FALSE;
	Int now = 0;
	for (const auto& c : s_cases)
	{
		const Object *other = TheGameLogic->findObjectByID(c.first);
		now += other && other->getControllingPlayer() == owner ? 1 : 0;
	}
	Object *helper = now < AT_ONCE ? helperFor(victim) : nullptr;
	if (!helper)
		return FALSE;

	Case c;
	memset(&c, 0, sizeof(c));
	c.foe = foe->getID();
	c.hope = helper->getID();
	c.fell = frame;
	c.at = *victim->getPosition();
	c.to = c.at;
	c.stain = c.at;
	c.angle = victim->getOrientation();
	c.thrown = FALSE;
	// forward if a comrade is there and the enemy is not, else on his back
	c.back = FALSE;
	decide(c);
	if (!c.creeps)
	{
		c.back = TRUE;
		decide(c);
	}
	c.goesOn = UACover_attackGoal(victim, &c.goal);
	UACover_forget(victim->getID());
	c.fresh = TRUE;
	c.state = LYING;																						// somebody comes in the next frame, or later if he crawls
	c.since = frame;
	s_cases[victim->getID()] = c;
	s_once.insert(victim->getID());
	s_last[player] = frame;
	++s_fallen;
	lay(victim, TRUE);
	*amount = max(0.0f, body->getHealth() - max(left, whole * LEFT));
	if (UASelfTest_on())
		fprintf(stderr, "[RESCUE] frame %u %s %d of player %d falls at %.0f %.0f, %d is the nearest\n", frame, victim->getTemplate()->getName().str(), (Int)victim->getID(), player, c.at.x, c.at.y, (Int)helper->getID());
	return TRUE;
}

Real UARescue_damage( const Object *victim, const DamageInfoInput& in, Real amount )
{
	return !s_cases.empty() && !in.m_kill && UADig_stops(in) && s_cases.count(victim->getID()) ? 0.0f : amount;
}

Real UARescue_speed( const Object *obj )
{
	if (s_cases.empty())
		return 1.0f;
	for (const auto& c : s_cases)
		if (c.second.helper == obj->getID())
			return c.second.state == COMING ? (flat2(*obj->getPosition(), c.second.post) < sqr(12.0f) ? 0.75f : 1.2f) : 1.0f;
	return 1.0f;
}

Bool UARescue_busy( ObjectID unit ) { return !s_cases.empty() && (s_cases.count(unit) || helps(unit)); }

Bool UARescue_lies( ObjectID unit ) { return !s_cases.empty() && s_cases.count(unit); }
Bool UARescue_still( ObjectID unit )
{
	if (s_cases.empty())
		return FALSE;
	if (s_cases.count(unit))
		return TRUE;
	for (const auto& c : s_cases)
		if (c.second.helper == unit)
			return c.second.state >= TAKEN;
	return FALSE;
}

Bool UARescue_any() { return !s_cases.empty() || !s_bodies.empty(); }

Real UARescue_pace( const Object *obj )
{
	for (const auto& c : s_cases)
		if (c.first == obj->getID() || c.second.helper == obj->getID())
			return c.second.pace;
	return 0.0f;
}

Bool UARescue_treatable( ObjectID unit )
{
	const auto it = s_cases.find(unit);
	return it != s_cases.end() && !UABlast_flies(unit) && TheGameLogic->getFrame() - it->second.fell >= (UnsignedInt)FALLS;
}

namespace
{
	/// whoever was busy with him goes back to what he did
	Bool getsUp( Object *man )
	{
		if (!man || man->isEffectivelyDead() || !UARescue_treatable(man->getID()))
			return FALSE;
		const auto it = s_cases.find(man->getID());
		const Case c = it->second;
		s_cases.erase(it);
		Object *helper = TheGameLogic->findObjectByID(c.helper);
		if (c.state != LYING && helper && !helper->isEffectivelyDead() && helper->getAIUpdateInterface()->getLastCommandSource() == CMD_FROM_AI)
			helper->getAIUpdateInterface()->aiIdle(CMD_FROM_AI);			// an order of the player stays
		lay(man, FALSE);
		if (c.state != LYING)
			goOn(helper, c.helperGoesOn, c.helperGoal);
		goOn(man, c.goesOn, c.goal);
		UABlast_rise(man, c.back);
		++s_saved;
		if (UASelfTest_on())
			fprintf(stderr, "[RESCUE] frame %u %d gets up by a tourniquet\n", TheGameLogic->getFrame(), (Int)man->getID());
		return TRUE;
	}
}

Bool UARescue_heal( Object *man, Real share, UnsignedInt frames )
{
	if (!man || man->isEffectivelyDead())
		return FALSE;
	if (UARescue_lies(man->getID()))
	{
		if (!getsUp(man))
			return FALSE;
		const BodyModuleInterface *body = man->getBodyModule();
		man->attemptHealing(max(0.0f, STANDS_UP * body->getMaxHealth() - body->getHealth()), nullptr);
	}
	return UATourniquet_put(man, share, frames);
}

Bool UARescue_tightens( ObjectID unit, Real *tight, Real *turn )
{
	const auto it = s_cases.empty() ? s_cases.end() : s_cases.find(unit);
	const Object *helper = it != s_cases.end() && it->second.state == DRESSED ? TheGameLogic->findObjectByID(it->second.helper) : nullptr;
	const Int t = helper ? (Int)(TheGameLogic->getFrame() - it->second.since) - LETS : -1;
	if (t < 0)
		return FALSE;
	const Int work = dressing(helper);
	*tight = min(1.0f, (Real)t / (0.8f * work));
	*turn = (Real)min(t, work) / SECOND;			// the hand goes round once a second, treating() in duo.py
	return TRUE;
}

Bool UARescue_dragged( ObjectID unit )
{
	const auto it = s_cases.find(unit);
	return it != s_cases.end() && it->second.state >= TAKEN;
}

void UARescue_thrown( ObjectID unit, Bool back )
{
	const auto it = s_cases.find(unit);
	if (it == s_cases.end())
		return;
	it->second.thrown = TRUE;
	it->second.back = back;
}

UAPose UARescue_pose( const Object *obj )
{
	if (!obj)
		return UAPOSE_NONE;
	if (obj->isEffectivelyDead())
	{
		const auto body = s_bodies.find(obj->getID());
		return body == s_bodies.end() ? UAPOSE_NONE : body->second ? UAPOSE_DEAD_BACK : UAPOSE_DEAD_FRONT;
	}
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (s_cases.empty())
		return UAPOSE_NONE;
	const auto it = s_cases.find(obj->getID());
	if (it != s_cases.end())
	{
		const Case& c = it->second;
		if (c.state == TAKEN)
			return UAPOSE_LIFTED;
		if (c.state == DRAGGED)
			return UAPOSE_DRAGGED;
		if (c.state == DRESSED && frame - c.since < (UnsignedInt)LETS)
			return UAPOSE_LAID;
		if (c.state == DRESSED)
			return UAPOSE_TREATED;
		return !c.thrown && frame - c.fell < (UnsignedInt)FALLS ? (c.back ? UAPOSE_FALLS : UAPOSE_FALLS_FRONT) : c.shoots && frame - c.shoots < (UnsignedInt)AIMS ? UAPOSE_SHOOTS : c.crawls ? UAPOSE_CRAWLS : c.back ? UAPOSE_LIES_BACK : UAPOSE_LIES_FRONT;
	}
	for (const auto& c : s_cases)
		if (c.second.helper == obj->getID())
			switch (c.second.state)
			{
				case TAKEN: return UAPOSE_TAKES;
				case DRAGGED: return UAPOSE_DRAGS;
				case DRESSED: return frame - c.second.since < (UnsignedInt)LETS ? UAPOSE_LETS : frame - c.second.since < (UnsignedInt)(LETS + dressing(obj)) ? UAPOSE_DRESSES : UAPOSE_STANDS;
				default: return UAPOSE_NONE;
			}
	return UAPOSE_NONE;
}

const Object *UARescue_tends( const Object *helper, Real *share )
{
	for (const auto& c : s_cases)
		if (c.second.helper == helper->getID() && c.second.state >= TAKEN)
		{
			const Real t = (Real)(Int)(TheGameLogic->getFrame() - c.second.since) - 1.0f + TheFramePacer->getLogicFramePhase(), up = t - LETS - dressing(helper);
			const Real k = max(0.0f, min(1.0f, c.second.state == TAKEN ? t / 24.0f : c.second.state == DRESSED ? 1.0f - (up - 4.0f) / 28.0f : 1.0f));
			*share = k * k * (3.0f - 2.0f * k);
			return TheGameLogic->findObjectByID(c.first);
		}
	return nullptr;
}

void UARescue_test( Bool on )
{
	s_wanted = on;
	s_on = s_on && on;
}

void UARescue_print()
{
	fprintf(stderr, "[RESCUE] frame %u %s: %d fell, %d got up, %d died waiting, %d lie there now\n", TheGameLogic->getFrame(), s_on ? "on" : "off", s_fallen, s_saved, s_died, (Int)s_cases.size());
}
