// UA build, Rubizh map: infantry digs in, see UADig.h.
// Game logic: runs the same way on every computer, no random numbers.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <vector>

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UASound.h"
#include "GameLogic/AI.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UABase.h"
#include "GameLogic/UADig.h"
#include "GameLogic/UADigLine.h"
#include "GameLogic/UAField.h"
#include "GameLogic/UAJammer.h"
#include "GameLogic/Weapon.h"
#include "WWMath/matrix3d.h"
#include "WWMath/wwmath.h"

namespace
{
	const char *const TRENCH = "UA_Foxhole";
	const Int SECOND = LOGICFRAMES_PER_SECOND;
	const Real SLOW = 0.2f;																			///< while he climbs out
	const Int CLIMB = 2 * SECOND;
	const Real HEAVY = 300.0f;																	///< a hit as heavy as this goes through
	const Real GATHER = 150.0f, BESIDE = 30.0f, FILL = 100.0f;
	const Real SNAP_DRAWN = 26.0f, SNAP_HERE = 48.0f, MEET = 4.0f;	///< how near an open end is taken; ends as near as MEET are one
	const UnsignedInt WALK = 20 * SECOND, WALK_FAR = 60 * SECOND, PAUSE = 6 * SECOND, FALLS_IN = 2 * SECOND;
	const Int BOT_EVERY = 5 * SECOND, BOT_MOST = 3, BOT_MEN = 3;
	const UnsignedInt BOT_FROM = 2 * 60 * SECOND;
	const Real SUNK_MAN = 4.0f, SUNK_TRENCH = 2.6f, FLOOR = 1.0f, SPREAD = 26.0f;							///< drawing; SPREAD: so far from a man it grows last

	enum State { GOING, DIGGING, READY, FALLING };
	struct Dig
	{
		State state;
		ObjectID trench;																					///< none while they go there
		Int owner, side;
		UADigLink link;
		UnsignedInt since;																				///< of the state; READY: somebody was in it or beside it last
		UnsignedInt patience;																			///< frames they may take to come
		Int work;																									///< frames dug
		ObjectID men[UADIG_MEN];
		Int out[UADIG_MEN];																				///< frames he has been climbing out
		Bool dug[UADIG_MEN];																			///< somebody has dug at this place: there it grows first
	};
	std::vector<Dig> s_digs;
	const ThingTemplate *s_kind = nullptr;
	Bool s_on = FALSE;

	Real flat2( const Coord3D& a, const Coord3D& b ) { return sqr(a.x - b.x) + sqr(a.y - b.y); }

	Coord3D slot( const Dig& d, Int i ) { return d.link.stand(i); }
	Bool inside( const Dig& d, const Coord3D& p, Real more = 0.0f ) { return d.link.holds(p.x, p.y, more); }
	Real away2( const Dig& d, const Coord3D& p ) { return sqr(d.link.middle.x - p.x) + sqr(d.link.middle.y - p.y); }
	Bool meets( const Coord2D& a, const Coord2D& b ) { return sqr(a.x - b.x) + sqr(a.y - b.y) < sqr(MEET); }
	const Coord2D& tip( const Dig& d, Int end ) { return d.link.knot[end ? UADigLink::KNOTS : 1]; }

	/// the link of the same side that goes on at this end, -1 = none
	Int next( const Dig& d, Int end, Bool also )
	{
		for (size_t i = 0; i < s_digs.size(); ++i)
			if (&s_digs[i] != &d && s_digs[i].side == d.side && s_digs[i].state != FALLING && (also || s_digs[i].state != GOING) && (meets(tip(d, end), tip(s_digs[i], 0)) || meets(tip(d, end), tip(s_digs[i], 1))))
				return (Int)i;
		return -1;
	}

	/// the trench whose man he is, -1 = none
	Int digOf( ObjectID id )
	{
		for (size_t i = 0; i < s_digs.size(); ++i)
			for (ObjectID man : s_digs[i].men)
				if (man == id)
					return (Int)i;
		return -1;
	}

	/// to his place and no other: the usual order to move looks for a free cell beside his friends
	void walk( Object *man, const Coord3D& to, CommandSourceType source )
	{
		std::vector<Coord3D> way(1, to);
		man->getAIUpdateInterface()->aiFollowExitProductionPath(&way, nullptr, source);
	}

	void leave( ObjectID id )
	{
		for (Dig& d : s_digs)
			for (ObjectID& man : d.men)
				if (man == id)
					man = INVALID_ID;
	}

	Int count( const Dig& d )
	{
		Int n = 0;
		for (ObjectID man : d.men)
			n += man != INVALID_ID ? 1 : 0;
		return n;
	}

	Int ownedBy( Int player )
	{
		Int n = 0;
		for (const Dig& d : s_digs)
			n += d.owner == player && d.state != FALLING ? 1 : 0;
		return n;
	}

	void fallIn( Dig& d )
	{
		if (d.state == FALLING)
			return;
		d.state = FALLING;
		d.since = TheGameLogic->getFrame();
		for (ObjectID& man : d.men)
			man = INVALID_ID;
	}

	/// the shape goes into the name of the object, in quarters of a unit
	AsciiString write( const UADigLink& link )
	{
		AsciiString name("UADig"), part;
		for (const Coord2D& k : link.knot)
		{
			part.format(" %d %d", REAL_TO_INT_FLOOR(k.x * 4.0f + 0.5f), REAL_TO_INT_FLOOR(k.y * 4.0f + 0.5f));
			name.concat(part);
		}
		return name;
	}

	Bool read( const char *name, UADigLink *link )
	{
		if (strncmp(name, "UADig ", 6) != 0)
			return FALSE;
		const char *at = name + 5;
		for (Coord2D& k : link->knot)
			for (Real *to : { &k.x, &k.y })
			{
				char *end = nullptr;
				const long v = strtol(at, &end, 10);
				if (end == at)
					return FALSE;
				*to = (Real)v / 4.0f;
				at = end;
			}
		link->measure();
		return link->length > 1.0f;
	}

	/// after loading a match, or in a new one
	void remember()
	{
		s_digs.clear();
		s_kind = TheThingFactory->findTemplate(TRENCH, FALSE);
		s_on = s_kind && TheScriptEngine && TheScriptEngine->getCounter("RzA6Clock") != nullptr;
		for (Object *obj = s_on ? TheGameLogic->getFirstObject() : nullptr; obj; obj = obj->getNextObject())
		{
			if (!obj->getTemplate()->isEquivalentTo(s_kind) || obj->isDestroyed() || !obj->getControllingPlayer())
				continue;
			Dig d = Dig();
			if (!read(obj->getName().str(), &d.link))
				continue;
			d.state = READY;
			d.trench = obj->getID();
			d.owner = obj->getControllingPlayer()->getPlayerIndex();
			d.side = UAHud_sideOfObject(obj);
			d.work = UADIG_WORK;
			d.since = TheGameLogic->getFrame();
			s_digs.push_back(d);
		}
	}

	void tell( const Player *player, const WideChar *words )
	{
		if (player->isLocalPlayer())
			UAFeed_say(UAFEED_NOTE, FALSE, UnicodeString(words));
	}

	void refuse( const Player *player, UADigNo why ) { tell(player, UADig_why(why)); }

	Int emptyOf( Int player )
	{
		Int n = 0;
		for (const Dig& d : s_digs)
			n += d.owner == player && d.state == READY && count(d) == 0 ? 1 : 0;
		return n;
	}

	/// TRUE = a link more may be dug; the one that is empty longest gives way
	Bool room( Int player, Int most )
	{
		if (ownedBy(player) < most)
			return TRUE;
		Dig *oldest = nullptr;
		for (Dig& d : s_digs)
			if (d.owner == player && d.state == READY && count(d) == 0 && (!oldest || d.since < oldest->since))
				oldest = &d;
		if (oldest)
			fallIn(*oldest);
		return oldest != nullptr;
	}

	/// the men go to the places of this plan, in the order of the line, so that nobody crosses the way of a friend; how many links were begun
	Int send( Player *player, std::vector<Object *> men, CommandSourceType source, Int most, const std::vector<UADigLink>& links, UnsignedInt patience )
	{
		const Int me = player->getPlayerIndex(), side = UAHud_side(player);
		std::vector<Dig> digs;
		std::vector<std::pair<Int, Int>> places;					// link, place
		for (const UADigLink& link : links)
		{
			if (!room(me, most - (Int)digs.size()))
				break;
			Dig d = Dig();
			d.owner = me;
			d.side = side;
			d.state = GOING;
			d.since = TheGameLogic->getFrame();
			d.patience = patience;
			d.link = link;
			for (Int i = 0; i < link.places(); ++i)
				places.push_back(std::make_pair((Int)digs.size(), i));
			digs.push_back(d);
		}
		if (digs.empty())
			return 0;
		std::vector<std::pair<Real, Object *>> order;
		for (Object *man : men)
		{
			Real best = 1.0e10f, where = 0.0f, gone = 0.0f;
			for (const Dig& d : digs)
			{
				Real along;
				const Real off = d.link.aside(man->getPosition()->x, man->getPosition()->y, &along), beyond = max(0.0f, max(-along, along - d.link.length));
				if (off + beyond < best)
				{
					best = off + beyond;
					where = gone + along;
				}
				gone += d.link.length;
			}
			order.push_back(std::make_pair(where, man));
		}
		std::sort(order.begin(), order.end(), []( const std::pair<Real, Object *>& a, const std::pair<Real, Object *>& b ) { return a.first != b.first ? a.first < b.first : a.second->getID() < b.second->getID(); });
		const size_t n = min(order.size(), places.size());
		for (size_t i = 0; i < n; ++i)
		{
			const std::pair<Int, Int>& p = places[(2 * i + 1) * places.size() / (2 * n)];			// evenly along the line
			Object *man = order[i].second;
			leave(man->getID());
			digs[p.first].men[p.second] = man->getID();
			walk(man, slot(digs[p.first], p.second), source);
		}
		Int begun = 0;
		for (const Dig& d : digs)
			if (count(d) > 0)
			{
				s_digs.push_back(d);
				++begun;
				if (UASelfTest_on())
					fprintf(stderr, "[DIG] player %d: %d men go to %.0f %.0f, length %.0f, frame %u\n", me, count(d), d.link.middle.x, d.link.middle.y, d.link.length, TheGameLogic->getFrame());
			}
		return begun;
	}

	/// the place near by where most of a trench for so many men can be dug, across the way of the enemy
	void planNear( const Player *player, const Coord2D& centre, Int men, Int may, UADigPlan *best )
	{
		static const Int WAYS[8][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 }, { 1, 1 }, { -1, -1 }, { 1, -1 }, { -1, 1 } };
		const Real length = max(UADigLink::MOST, min(may * UADigLink::MOST, men * UADIG_STEP));
		const Coord2D front = UADigLine_front(player, centre);
		UADigField field;
		UADigLine_field(player, centre, length + 100.0f, &field);
		best->good = 0.0f;
		best->why = UADIG_NO_PLACE;
		for (Int ring = 0; ring <= 6 && best->good < length - 4.0f; ++ring)
			for (const auto& way : WAYS)
			{
				const Coord2D at = { centre.x + way[0] * ring * 15.0f, centre.y + way[1] * ring * 15.0f };
				std::vector<Coord2D> line;
				for (Real off : { -0.5f, 0.5f })
				{
					Coord2D p;
					p.x = at.x - front.y * off * length;
					p.y = at.y + front.x * off * length;
					line.push_back(p);
				}
				UADigPlan plan;
				UADigLine_plan(field, line, front, length, SNAP_HERE, &plan);
				if (plan.good > best->good + 1.0f || (ring == 0 && plan.good <= 0.0f))
					*best = plan;
				if (ring == 0 || best->good >= length - 4.0f)
					break;
			}
	}

	/// a trench where they stand, across the way of the enemy
	Int begin( Player *player, const std::vector<Object *>& men, CommandSourceType source, Int most, const Coord3D *wish )
	{
		if (men.empty() || UAHud_side(player) == 0)
			return 0;
		Coord2D centre;
		centre.x = centre.y = 0.0f;
		for (const Object *man : men)
		{
			centre.x += man->getPosition()->x / men.size();
			centre.y += man->getPosition()->y / men.size();
		}
		if (wish)
		{
			centre.x = wish->x;
			centre.y = wish->y;
		}
		const Int may = min(most, most - ownedBy(player->getPlayerIndex()) + emptyOf(player->getPlayerIndex()));
		if (may <= 0)
		{
			if (source == CMD_FROM_PLAYER)
				refuse(player, UADIG_NO_MORE);
			return 0;
		}
		UADigPlan best;
		planNear(player, centre, (Int)men.size(), may, &best);
		const Int begun = best.links.empty() ? 0 : send(player, men, source, most, best.links, wish ? WALK_FAR : WALK);		// a click may be far away
		if (begun == 0 && source == CMD_FROM_PLAYER)
			refuse(player, best.why == UADIG_FINE ? UADIG_NO_PLACE : best.why);
		if (begun == 0 && UASelfTest_on())
			fprintf(stderr, "[DIG] player %d: no place at %.0f %.0f, reason %d\n", player->getPlayerIndex(), centre.x, centre.y, (Int)best.why);
		return begun;
	}

	/// the line that the player drew
	Int draw( Player *player, const std::vector<Object *>& men, const std::vector<Coord3D>& corners )
	{
		std::vector<Coord2D> line;
		Coord2D centre;
		centre.x = centre.y = 0.0f;
		for (const Coord3D& c : corners)
		{
			Coord2D p;
			p.x = c.x;
			p.y = c.y;
			line.push_back(p);
			centre.x += c.x / corners.size();
			centre.y += c.y / corners.size();
		}
		UADigField field;
		UADigLine_field(player, centre, 600.0f, &field);
		const Real most = UADig_reach(player, (Int)men.size());
		UADigPlan plan;
		UADigLine_plan(field, line, UADigLine_front(player, centre), most, SNAP_DRAWN, &plan);
		const Int begun = plan.links.empty() ? 0 : send(player, men, CMD_FROM_PLAYER, UADIG_MOST, plan.links, WALK_FAR);
		if (begun == 0)
			refuse(player, most <= 0.0f ? UADIG_NO_MORE : plan.why == UADIG_FINE ? UADIG_NO_PLACE : plan.why);
		if (UASelfTest_on())
			fprintf(stderr, "[DIG] player %d draws %d corners for %d men: %.0f of %.0f, %d links, reason %d\n", player->getPlayerIndex(), (Int)corners.size(), (Int)men.size(), plan.good, most, begun, (Int)plan.why);
		if (UASelfTest_on())
			for (const UADigPlan::Step& s : plan.steps)
				if (s.no != UADIG_FINE)
				{
					fprintf(stderr, "[DIG] not at %.0f %.0f: reason %d, ground", s.at.x, s.at.y, (Int)s.no);
					for (Int k = 0; k < 9; ++k)
						fprintf(stderr, " %.1f", TheTerrainLogic->getGroundHeight(s.at.x + (k % 3 - 1) * 11.0f, s.at.y + (k / 3 - 1) * 11.0f));
					for (const UADigField::Solid& o : field.solids)
						if (sqr(o.at.x - s.at.x) + sqr(o.at.y - s.at.y) < sqr(o.reach))
							fprintf(stderr, ", solid at %.0f %.0f reach %.0f", o.at.x, o.at.y, o.reach);
					fprintf(stderr, "\n");
				}
		return begun;
	}

	void dust( const Dig& d )
	{
		const ParticleSystemTemplate *t = TheParticleSystemManager ? TheParticleSystemManager->findTemplate(AsciiString("InfantryDustTrails")) : nullptr;
		ParticleSystem *puff = t ? TheParticleSystemManager->createParticleSystem(t) : nullptr;
		if (!puff)
			return;
		Coord3D at = slot(d, (Int)(TheGameLogic->getFrame() / 10) % d.link.places());
		at.z += 2.0f;
		puff->setPosition(&at);
		puff->setSystemLifetime(8);
	}

	/// he stands still at his place: the last units of the way he slides, the path finder knows only its cells
	void settle( const Dig& d, Int i, Object *man )
	{
		const AIUpdateInterface *ai = man->getAIUpdateInterface();
		if (!ai->isIdle())
			return;
		const Coord3D to = slot(d, i), from = *man->getPosition();
		const Real off2 = flat2(to, from);
		if (off2 < 0.04f)
		{
			const Real turn = normalizeAngle(d.link.look(i) + (d.state == DIGGING ? (i % 3 == 1 ? 2.01f : -1.13f) : 0.0f) - man->getOrientation());			// he looks over the parapet; the spade throws to his left, most onto the parapet, some behind
			if (!ai->getCurrentVictim() && fabsf(turn) > 0.02f)
				man->setOrientation(normalizeAngle(man->getOrientation() + max(-0.15f, min(0.15f, turn))));
			return;
		}
		if (off2 > sqr(14.0f))
			return;
		const Real part = min(1.0f, 0.3f / WWMath::Sqrtf(off2));
		Coord3D now;
		now.set(from.x + (to.x - from.x) * part, from.y + (to.y - from.y) * part, 0.0f);
		now.z = TheTerrainLogic->getGroundHeight(now.x, now.y);
		man->setPosition(&now);
	}

	Bool tracked( const Object *obj )
	{
		const Locomotor *way = obj->getAIUpdateInterface() ? obj->getAIUpdateInterface()->getCurLocomotor() : nullptr;
		return way && way->getAppearance() == LOCO_TREADS;
	}

	/// the free place nearest to him becomes his and he goes there; FALSE = none is free
	Bool claim( Dig& d, Object *man )
	{
		Int best = -1;
		for (Int i = 0; i < d.link.places(); ++i)
			if (d.men[i] == INVALID_ID && (best < 0 || flat2(slot(d, i), *man->getPosition()) < flat2(slot(d, best), *man->getPosition())))
				best = i;
		if (best < 0)
			return FALSE;
		leave(man->getID());
		d.men[best] = man->getID();
		d.out[best] = 0;
		walk(man, slot(d, best), CMD_FROM_AI);
		return TRUE;
	}

	/// one frame of one trench; FALSE = it is over
	Bool live( Dig& d )
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		const Bool look = (frame + d.owner) % 5 == 0;
		Object *trench = d.trench != INVALID_ID ? TheGameLogic->findObjectByID(d.trench) : nullptr;
		if (d.state != GOING && !trench)
			return FALSE;
		if (d.state == FALLING)
		{
			if (frame - d.since < FALLS_IN)
				return TRUE;
			TheGameLogic->destroyObject(trench);
			return FALSE;
		}

		Int here = 0, coming = 0;
		for (Int i = 0; i < UADIG_MEN; ++i)
		{
			ObjectID& id = d.men[i];
			Object *man = id != INVALID_ID ? TheGameLogic->findObjectByID(id) : nullptr;
			AIUpdateInterface *ai = man ? man->getAIUpdateInterface() : nullptr;
			if (!ai || man->isEffectivelyDead() || man->isContained() || UAHud_sideOfObject(man) != d.side)
			{
				id = INVALID_ID;
				continue;
			}
			if (inside(d, *man->getPosition(), d.state == GOING ? 6.0f : 0.0f))
			{
				++here;
				// an order to go somewhere else: he climbs out first, then he is free
				d.out[i] = d.state == READY && ai->isMoving() && !inside(d, *ai->getGoalPosition()) ? d.out[i] + 1 : 0;
				if (d.out[i] >= CLIMB)
				{
					id = INVALID_ID;
					d.out[i] = 0;
					--here;
				}
				else
				{
					settle(d, i, man);
					d.dug[i] = TRUE;
				}
				continue;
			}
			// he is outside: on his way here, sent elsewhere, or made way for a machine of ours
			const Coord3D place = slot(d, i);
			const Bool toUs = ai->isMoving() && flat2(*ai->getGoalPosition(), place) < sqr(25.0f);
			if (toUs)
				++coming;
			else if (d.state == GOING ? frame - d.since > 5 : ai->getLastCommandSource() == CMD_FROM_PLAYER || flat2(*man->getPosition(), place) > sqr(120.0f))
			{
				if (d.state != GOING || !ai->isIdle() || flat2(*man->getPosition(), place) > sqr(GATHER))
					id = INVALID_ID;
				else if (look)
					walk(man, place, CMD_FROM_AI);
			}
			else if (look && ai->isIdle() && man->getControllingPlayer()->getPlayerType() == PLAYER_HUMAN)
				walk(man, place, CMD_FROM_AI);
		}

		if (d.state == GOING)
		{
			if (count(d) == 0 || frame - d.since > d.patience)
				return FALSE;
			if (here == 0)
				return TRUE;								// the first one begins
			Player *owner = ThePlayerList->getNthPlayer(d.owner);
			trench = TheThingFactory->newObject(s_kind, owner->getDefaultTeam());
			if (!trench)
				return FALSE;
			Coord3D at;
			at.set(d.link.middle.x, d.link.middle.y, TheTerrainLogic->getGroundHeight(d.link.middle.x, d.link.middle.y));
			trench->setName(write(d.link));
			trench->setPosition(&at);
			d.trench = trench->getID();
			d.state = DIGGING;
			d.since = frame;
			UASound_at("UA_DigIn", at, "UA_StageSlab");
			return TRUE;
		}

		// a tank of the enemy drives over it
		if (look)
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				if (obj->isKindOf(KINDOF_VEHICLE) && obj->isKindOf(KINDOF_CAN_ATTACK) && obj->getCrusherLevel() >= 2 && tracked(obj) && !obj->isEffectivelyDead() && !obj->isContained()
					&& inside(d, *obj->getPosition(), 4.0f) && UAHud_sideOfObject(obj) == 3 - d.side)
				{
					if (UASelfTest_on())
						fprintf(stderr, "[DIG] %d is run over, frame %u\n", (Int)d.trench, frame);
					fallIn(d);
					return TRUE;
				}

		if (d.state == DIGGING)
		{
			if (here > 0)
			{
				d.since = frame;
				if (2 * here >= count(d) || frame % 2 == 0)		// while most of them are still on their way it goes slower
				{
					++d.work;
					if (d.work % 10 == 0)
						dust(d);
				}
				if (d.work >= (Int)UADIG_WORK)
				{
					d.state = READY;
					if (UASelfTest_on())
						fprintf(stderr, "[DIG] %d of player %d is ready with %d men at %.0f %.0f, frame %u\n", (Int)d.trench, d.owner, here, d.link.middle.x, d.link.middle.y, frame);
				}
			}
			else if (count(d) == 0 || frame - d.since > PAUSE)
				fallIn(d);
			return TRUE;
		}

		// READY: a soldier of this side who has come to it, or was sent there with a group and stopped beside it, gets a free place
		if (look && count(d) < d.link.places())
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				if (obj->isKindOf(KINDOF_INFANTRY) && UAHud_sideOfObject(obj) == d.side && inside(d, *obj->getPosition(), BESIDE)
					&& UADig_fits(obj) && obj->getAIUpdateInterface()->isIdle() && digOf(obj->getID()) < 0 && !claim(d, obj))
					break;
		Bool kept = here > 0;
		if (!kept && look)
			for (Int end = 0; end < 2; ++end)		// men in the link next to it keep it standing
			{
				const Int n = next(d, end, FALSE);
				for (Int i = 0; n >= 0 && i < UADIG_MEN; ++i)
				{
					const Object *man = s_digs[n].men[i] != INVALID_ID ? TheGameLogic->findObjectByID(s_digs[n].men[i]) : nullptr;
					kept = kept || (man && !man->isEffectivelyDead() && inside(s_digs[n], *man->getPosition()));
				}
			}
		if (kept)
			d.since = frame;
		else if (frame - d.since > UADIG_EMPTY)
		{
			if (UASelfTest_on())
				fprintf(stderr, "[DIG] %d falls in, frame %u\n", (Int)d.trench, frame);
			fallIn(d);
		}
		return TRUE;
	}

	/// a bot digs in where three or more of its soldiers stand and wait in the field
	void bots( UnsignedInt frame )
	{
		for (Int p = 0; p < ThePlayerList->getPlayerCount(); ++p)
		{
			Player *bot = ThePlayerList->getNthPlayer(p);
			if ((frame + p * 7) % BOT_EVERY != 0 || !bot || bot->getPlayerType() != PLAYER_COMPUTER || UAHud_side(bot) == 0)
				continue;
			std::vector<Object *> idle;
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				if (obj->isKindOf(KINDOF_INFANTRY) && obj->getControllingPlayer() == bot && UADig_fits(obj) && obj->getAIUpdateInterface()->isIdle() && digOf(obj->getID()) < 0
					&& !UABase::inside(obj->getPosition()->x, obj->getPosition()->y, UABase::east(obj->getPosition()->x)))
					idle.push_back(obj);
			for (size_t i = 0; i < idle.size(); ++i)
			{
				std::vector<Object *> squad;
				for (size_t k = 0; k < idle.size() && squad.size() < UADIG_MEN; ++k)
					if (flat2(*idle[i]->getPosition(), *idle[k]->getPosition()) < sqr(75.0f))
						squad.push_back(idle[k]);
				if ((Int)squad.size() >= BOT_MEN && begin(bot, squad, CMD_FROM_AI, BOT_MOST, nullptr) > 0)
					break;
			}
		}
	}

	/// from the air by a drone, from above by a mortar
	Bool fromAbove( const DamageInfoInput& in )
	{
		const Object *from = TheGameLogic->findObjectByID(in.m_sourceID);
		if (!from)
			return FALSE;
		const AsciiString& name = from->getTemplate()->getName();
		const Weapon *gun = from->getCurrentWeapon();
		if (gun && UAJammer_isDrone(gun->getTemplate()->getProjectileTemplate()))
			return TRUE;									// the crew of an FPV drone
		return from->isKindOf(KINDOF_DRONE) || from->isKindOf(KINDOF_AIRCRAFT) || strstr(name.str(), "Mortar") != nullptr;
	}

	Bool stops( DamageType type )
	{
		switch (type)
		{
			case DAMAGE_EXPLOSION: case DAMAGE_SMALL_ARMS: case DAMAGE_GATTLING: case DAMAGE_ARMOR_PIERCING: case DAMAGE_INFANTRY_MISSILE: case DAMAGE_JET_MISSILES:
			case DAMAGE_STEALTHJET_MISSILES: case DAMAGE_SNIPER: case DAMAGE_COMANCHE_VULCAN:
				return TRUE;
			default:
				return FALSE;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void UADig_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	if (frame != s_last + 1 || frame < 5 || (!s_on && frame % SECOND == 0))		// another match or a loaded one; the scripts of the map make the counter a little later
		remember();
	s_last = frame;
	if (!s_on)
		return;
	for (size_t i = 0; i < s_digs.size(); )
		if (live(s_digs[i]))
			++i;
		else
			s_digs.erase(s_digs.begin() + i);
	if (frame >= BOT_FROM)
		bots(frame);
}

void UADig_order( Player *player, AIGroup *group, const std::vector<Coord3D>& line )
{
	if (!s_on || !player || !group || UAHud_side(player) == 0)
		return;
	const Bool here = line.empty() || (line.size() == 1 && line[0].x == 0.0f && line[0].y == 0.0f), drawn = line.size() > 1;
	std::vector<Object *> men;
	const VecObjectID ids = group->getAllIDs();
	for (ObjectID id : ids)
	{
		Object *obj = TheGameLogic->findObjectByID(id);
		if (!obj || obj->getControllingPlayer() != player || !UADig_fits(obj))
			continue;
		if (here)
		{
			const Int in = digOf(id);
			if (in >= 0 && s_digs[in].state != GOING)
				continue;												// who has a trench stays in it
			Dig *nearest = nullptr;						// first the free places of a trench that is there
			for (Dig& d : s_digs)
				if (d.owner == player->getPlayerIndex() && (d.state == DIGGING || d.state == READY) && count(d) < d.link.places() && away2(d, *obj->getPosition()) < sqr(FILL)
					&& (!nearest || away2(d, *obj->getPosition()) < away2(*nearest, *obj->getPosition())))
					nearest = &d;
			if (nearest && claim(*nearest, obj))
				continue;
		}
		men.push_back(obj);
	}
	if (!here && !men.empty())
	{
		for (const Object *man : men)
			leave(man->getID());
		if (drawn)
			draw(player, men, line);
		else
			begin(player, men, CMD_FROM_PLAYER, UADIG_MOST, &line[0]);
		return;
	}
	// men far from the others do not run across the field to them: groups by nearness
	std::sort(men.begin(), men.end(), []( const Object *a, const Object *b ) { return a->getID() < b->getID(); });
	while (!men.empty())
	{
		std::vector<Object *> squad(1, men[0]), rest;
		for (size_t i = 1; i < men.size(); ++i)
			(flat2(*men[0]->getPosition(), *men[i]->getPosition()) < sqr(GATHER) ? squad : rest).push_back(men[i]);
		begin(player, squad, CMD_FROM_PLAYER, UADIG_MOST, nullptr);
		men.swap(rest);
	}
}

Real UADig_damage( const Object *victim, const DamageInfoInput& in, Real amount )
{
	if (amount <= 0.0f || s_digs.empty() || !stops(in.m_damageType) || !UADig_holds(victim) || amount >= HEAVY || fromAbove(in))
		return amount;
	const Real through = 1.0f - UADIG_LESS / 100.0f;
	return amount * (UAField_framesLeft(victim) ? min(1.0f, through / UAFIELD_THROUGH) : through);		// the smoke has taken its part already
}

Bool UADig_shelter( Object *man, Real reach )
{
	if (s_digs.empty() || !UADig_fits(man) || digOf(man->getID()) >= 0)
		return FALSE;
	Dig *nearest = nullptr;
	for (Dig& d : s_digs)
		if (d.owner == man->getControllingPlayer()->getPlayerIndex() && d.state == READY && count(d) < d.link.places() && away2(d, *man->getPosition()) < sqr(reach)
			&& (!nearest || away2(d, *man->getPosition()) < away2(*nearest, *man->getPosition())))
			nearest = &d;
	return nearest && claim(*nearest, man);
}

Bool UADig_has( const Object *obj ) { return !s_digs.empty() && digOf(obj->getID()) >= 0; }

Bool UADig_stops( const DamageInfoInput& in ) { return stops(in.m_damageType) && in.m_amount < HEAVY && !fromAbove(in); }

Real UADig_speed( const Object *obj )
{
	if (!UADig_holds(obj))
		return 1.0f;
	const Dig& d = s_digs[digOf(obj->getID())];
	for (Int i = 0; i < UADIG_MEN; ++i)
		if (d.men[i] == obj->getID() && d.out[i] > 0)
			return SLOW;
	return 1.0f;
}

//-------------------------------------------------------------------------------------------------
Bool UADig_on() { return s_on && TheGameLogic && TheGameLogic->getFrame() > 0; }

Bool UADig_fits( const Object *obj )
{
	return obj && obj->isKindOf(KINDOF_INFANTRY) && obj->isKindOf(KINDOF_CAN_ATTACK) && !obj->isKindOf(KINDOF_DOZER) && !obj->isKindOf(KINDOF_HARVESTER) && !obj->isKindOf(KINDOF_IGNORED_IN_GUI)
		&& obj->isMobile() && obj->getAIUpdateInterface() && !obj->isContained() && !obj->isEffectivelyDead() && !obj->isDestroyed();
}

Bool UADig_holds( const Object *obj )
{
	if (s_digs.empty() || !obj->isKindOf(KINDOF_INFANTRY))
		return FALSE;
	const Int i = digOf(obj->getID());
	return i >= 0 && s_digs[i].state == READY && inside(s_digs[i], *obj->getPosition());
}

Int UADig_left( const Object *obj )
{
	const Int i = s_digs.empty() ? -1 : digOf(obj->getID());
	return i >= 0 && s_digs[i].state == DIGGING ? max(1, (Int)UADIG_WORK - s_digs[i].work) : 0;
}

Bool UADig_busy( const Object *obj ) { return !s_digs.empty() && obj && digOf(obj->getID()) >= 0; }

Int UADig_room( const Player *player )
{
	const Int me = player->getPlayerIndex();
	return max(0, UADIG_MOST - ownedBy(me) + emptyOf(me));
}

Real UADig_reach( const Player *player, Int men )
{
	const Int links = UADig_room(player);
	return links > 0 && men > 0 ? max((Real)UADigLink::LEAST, min(links * UADigLink::MOST, men * UADIG_STEP)) : 0.0f;
}

void UADig_near( const Player *player, const Coord2D& at, Int men, UADigPlan *plan )
{
	*plan = UADigPlan();
	plan->good = 0.0f;
	plan->why = UADIG_NO_MORE;
	const Int may = UADig_room(player);
	if (s_on && men > 0 && may > 0 && UAHud_side(player) != 0)
		planNear(player, at, men, may, plan);
}

void UADig_links( Int side, std::vector<const UADigLink *> *links, std::vector<UADigField::Open> *open )
{
	links->clear();
	open->clear();
	for (const Dig& d : s_digs)
	{
		if (d.state == FALLING)
			continue;
		links->push_back(&d.link);
		for (Int end = 0; d.side == side && end < 2; ++end)
			if (next(d, end, TRUE) < 0)
			{
				UADigField::Open o;
				o.at = tip(d, end);
				d.link.at(end ? 1.0f : 0.0f, nullptr, &o.way);
				if (!end)
				{
					o.way.x = -o.way.x;
					o.way.y = -o.way.y;
				}
				o.of = &d.link;
				open->push_back(o);
			}
	}
}

const WideChar *UADig_why( UADigNo no )
{
	switch (no)
	{
		case UADIG_NO_ROAD:	return UA_T(L"\u041d\u0430 \u0434\u043e\u0440\u043e\u0437\u0456 \u043d\u0435 \u043e\u043a\u043e\u043f\u0430\u0442\u0438\u0441\u044f: \u0432\u0456\u0434\u0456\u0439\u0434\u0438 \u043d\u0430 \u0437\u0435\u043c\u043b\u044e", L"No digging on a road: step aside to the earth");
		case UADIG_NO_BASE:	return UA_T(L"\u041d\u0430 \u0431\u0430\u0437\u0456 \u043d\u0435 \u043e\u043a\u043e\u043f\u0443\u044e\u0442\u044c\u0441\u044f, \u043b\u0438\u0448\u0435 \u0432 \u043f\u043e\u043b\u0456", L"No digging in a base, only in the field");
		case UADIG_NO_GATE:	return UA_T(L"\u0417\u0430\u043d\u0430\u0434\u0442\u043e \u0431\u043b\u0438\u0437\u044c\u043a\u043e \u0434\u043e \u0432\u043e\u0440\u043e\u0436\u0438\u0445 \u0432\u043e\u0440\u0456\u0442", L"Too close to the gates of the enemy");
		case UADIG_NO_TREE:	return UA_T(L"\u041a\u043e\u0440\u0456\u043d\u043d\u044f \u0434\u0435\u0440\u0435\u0432 \u0437\u0430\u0432\u0430\u0436\u0430\u0454 \u043a\u043e\u043f\u0430\u0442\u0438", L"Roots of a tree are in the way");
		case UADIG_NO_MORE:	return UA_T(L"\u0411\u0456\u043b\u044c\u0448\u0435 \u043e\u043a\u043e\u043f\u0456\u0432 \u043d\u0435 \u043c\u043e\u0436\u043d\u0430: \u0443 \u0442\u0435\u0431\u0435 \u0432\u0436\u0435 6 \u043b\u0430\u043d\u043e\u043a \u043f\u043e 5 \u0431\u0456\u0439\u0446\u0456\u0432", L"No more trenches: you have 6 sections of 5 men already");
		default:						return UA_T(L"\u0422\u0443\u0442 \u043d\u0435 \u043e\u043a\u043e\u043f\u0430\u0442\u0438\u0441\u044f: \u043d\u0435\u043c\u0430\u0454 \u0440\u0456\u0432\u043d\u043e\u0433\u043e \u0432\u0456\u043b\u044c\u043d\u043e\u0433\u043e \u043c\u0456\u0441\u0446\u044f", L"No level free ground to dig in here");
	}
}

//-------------------------------------------------------------------------------------------------
namespace
{
	/// how far the work is here: it begins where a man digs and spreads from him to both sides
	Real grownAt( const Dig& d, Real along )
	{
		if (d.state == READY)
			return 1.0f;
		if (d.state == GOING)
			return 0.0f;
		const Int places = d.link.places();
		Real nearest = SPREAD;
		for (Int i = 0; i < places; ++i)
			if (d.dug[i])
				nearest = min(nearest, fabsf(along - (i + 0.5f) / places * d.link.length));
		const Real x = max(0.0f, min(1.0f, 1.6f * d.work / UADIG_WORK - 0.6f * nearest / SPREAD)), grown = x * x * (3.0f - 2.0f * x);
		return d.state == FALLING ? grown * max(0.0f, 1.0f - (Real)(TheGameLogic->getFrame() - d.since) / FALLS_IN) : grown;
	}
}

void UADig_views( std::vector<UADigView>& all )
{
	all.clear();
	for (const Dig& d : s_digs)
		if (d.state != FALLING)
			all.push_back(UADigView{ &d.link, d.side, d.owner, count(d), d.state == READY ? 1.0f : (Real)d.work / UADIG_WORK, d.trench });
}

Real UADig_height( Real x, Real y )
{
	// across, from the middle: the floor, the heaps of earth pressed down by the weight, their foot
	static const Real OFF[] = { 5.2f, 7.5f, 11.5f, 16.0f }, HIGH[] = { FLOOR, 3.0f, 2.2f, 0.0f };
	for (const Dig& d : s_digs)
	{
		if (d.state == GOING || !d.link.holds(x, y, OFF[3] - UADIG_HALF))
			continue;
		Real along;
		const Real off = d.link.aside(x, y, &along), grown = grownAt(d, max(0.0f, min(d.link.length, along)));
		for (Int i = 0; i < 4; ++i)
			if (off < OFF[i])
				return grown * (i == 0 ? HIGH[0] : HIGH[i - 1] + (HIGH[i] - HIGH[i - 1]) * (off - OFF[i - 1]) / (OFF[i] - OFF[i - 1]));
	}
	return 0.0f;
}

Bool UADig_edge( const Object *obj, Real x, Real y, UADigEdge *edge )
{
	const Real CLOSE_BY = 9.5f;
	const Dig *best = nullptr;
	Real bestIn = -CLOSE_BY, bestOff = 0.0f, bestAlong = 0.0f;
	for (const Dig& d : s_digs)
	{
		if (d.state == GOING || !d.link.holds(x, y, CLOSE_BY + UADIG_LIP - UADIG_HALF))
			continue;
		Real along;
		const Real off = d.link.aside(x, y, &along);
		Real in = UADIG_LIP - off;
		if (next(d, 0, FALSE) < 0)
			in = min(in, along);
		if (next(d, 1, FALSE) < 0)
			in = min(in, d.link.length - along);
		if (in > bestIn)
		{
			best = &d;
			bestIn = in;
			bestOff = off;
			bestAlong = along;
		}
	}
	if (!best)
		return FALSE;
	const Dig& d = *best;
	edge->in = bestIn;
	edge->off = bestOff;
	edge->grown = grownAt(d, max(0.0f, min(d.link.length, bestAlong)));
	edge->his = edge->climbing = FALSE;
	for (Int i = 0; i < UADIG_MEN; ++i)
		if (d.men[i] == obj->getID())
		{
			edge->his = TRUE;
			edge->climbing = d.out[i] > 1;
		}
	// across the line; he leaves it on the side where he wants to go, along the line on his own side
	Coord2D at, way;
	d.link.at(max(0.0f, min(1.0f, bestAlong / d.link.length)), &at, &way);
	Coord2D out;
	out.x = way.y;
	out.y = -way.x;
	const Coord3D *goal = edge->climbing && obj->getAI() ? obj->getAI()->getGoalPosition() : nullptr;
	Real side = goal ? (goal->x - at.x) * out.x + (goal->y - at.y) * out.y : 0.0f;
	const Real here = (x - at.x) * out.x + (y - at.y) * out.y;
	if (fabsf(side) < UADIG_HALF)
		side = here;
	edge->out.x = side < 0.0f ? -out.x : out.x;
	edge->out.y = side < 0.0f ? -out.y : out.y;
	edge->off = side < 0.0f ? -here : here;				// as seen in this direction
	return TRUE;
}

Bool UADig_shape( const Object *trench, UADigShape *shape )
{
	for (const Dig& d : s_digs)
	{
		if (d.trench != trench->getID())
			continue;
		for (Int i = 0; i < UADIG_RINGS; ++i)
		{
			const Real part = (Real)i / (UADIG_RINGS - 1);
			Coord2D at, way;
			d.link.at(part, &at, &way);
			Real height, slope;
			UADigLine_ground(at, way, &height, &slope);
			shape->grown[i] = grownAt(d, part * d.link.length);
			// first the turf goes and dark earth shows, then the walls grow; the floor stays where it is
			const Real p = shape->grown[i], early = min(1.0f, p / 0.12f), high = 0.42f + 0.58f * max(0.0f, (p - 0.12f) / 0.88f);
			shape->ring[i].Set(Vector3(way.y, -way.x, slope), Vector3(way.x, way.y, 0.0f), Vector3(0.0f, 0.0f, high), Vector3(at.x, at.y, height + FLOOR * (1.0f - high) - (1.0f - early) * SUNK_TRENCH));
		}
		for (Int end = 0; end < 2; ++end)
			shape->open[end] = next(d, end, FALSE) < 0;
		shape->number = (Int)d.trench;
		return TRUE;
	}
	return FALSE;
}
