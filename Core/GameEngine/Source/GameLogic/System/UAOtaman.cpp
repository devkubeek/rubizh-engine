// UA build, Rubizh map: the bot «Отаман». See UAOtaman.h.
// Every half second each bot looks at the roads, picks one, gathers at the foremost own trench of it and goes forward with
// the wave when it is strong enough. Everything is worked out from the game state in the same order on every computer.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/UASpike.h"
#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "Common/ActionManager.h"
#include "Common/BuildAssistant.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/RandomValue.h"
#include "Common/SpecialPower.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/TerrainVisual.h"
#include "GameClient/UAHud.h"
#include "GameClient/UASignal.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/DozerAIUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/SidesList.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UABlackout.h"
#include "GameLogic/UACover.h"
#include "GameLogic/UACrew.h"
#include "GameLogic/UAGunField.h"
#include "GameLogic/UASpecOps.h"
#include "GameLogic/UAHitFrom.h"
#include "GameLogic/UAOtaman.h"
#include "GameLogic/UAGate.h"
#include "GameLogic/UABase.h"
#include "GameLogic/UAPlots.h"
#include "GameLogic/UATraffic.h"
#include "GameLogic/UATrench.h"
#include "GameLogic/UASuper.h"
#include "GameLogic/UABridgeHoles.h"
#include "GameLogic/Weapon.h"

namespace
{
	enum { LANES = 3, NO_LANE = -1 };
	const UnsignedInt SECOND = LOGICFRAMES_PER_SECOND, LOOK = SECOND / 2;
	const Int OPPOSITE[LANES] = { 0, 2, 1 };			///< the same road seen from the other side
	const Real ON_ROAD = 420.0f;										///< farther from a road than this = not on it
	const Real FORT_POWER = 1300.0f;								///< what a trench or a checkpoint is worth in a fight

	Real gap( const Coord3D& a, const Coord3D& b )
	{
		const Real x = a.x - b.x, y = a.y - b.y;
		return sqrtf(x * x + y * y);
	}

	/// a superweapon on wheels: stays at home and is not part of the army
	Bool rollingSuper( const Object *obj )
	{
		return obj->isKindOf(KINDOF_FS_SUPERWEAPON) && obj->isKindOf(KINDOF_VEHICLE);
	}

	struct Seen
	{
		Object *obj;
		Coord3D at;
		Int side;						///< 1 West, 2 East, 0 = the guard of the airfield
		Player *owner;
		Real power;
		Bool man, fort, creep;	///< a unit of a player, a building that shoots, a unit of a wave
		Int lane, step;			///< nearest road, counted from the own base of the WEST side, and the place on it
	};

	struct Order { Coord3D goal; UnsignedInt frame; ObjectID foe; };
	struct Bot
	{
		Int lane;
		UnsignedInt laneSince, backUntil, stuckSince;
		Bool push;
		std::map<ObjectID, Order> orders;
		std::map<ObjectID, UnsignedInt> front;		///< who went forward with the group
		std::set<std::string> outside;						///< buildings that found no place inside the wall: they may stand on the yards
		std::map<std::string, UnsignedInt> tried;	///< building -> not again before this frame
		Real strength;														///< for the others of the side
		Int step;
		const char *does;
		Int bad, wish;														///< the road where he was beaten; the one he fancies now, to surprise
		UnsignedInt badUntil, wishUntil, superNext;
		UnsignedInt superFail, superRest;					///< since when the superweapon finds no place though there is money; no saving for it before this frame
		Real ready, began;												///< value of those at the gathering place; of those who set out
	};
	struct Raid { Bool on, inside; UnsignedInt since, next; Real began; Int failed; };

	Bot s_bots[MAX_PLAYER_COUNT];
	Raid s_raid[3];
	/// the whole side goes for one gate and through it to the headquarters
	struct Siege { Bool on, inside; UnsignedInt since, next; Real began; Int failed, lane; Real low; };		///< low: the least health of the headquarters in this siege
	Siege s_siege[3];
	std::vector<Seen> s_seen;
	std::vector<Coord3D> s_road[3][LANES];			///< side, lane: from the own gate to the HQ of the enemy
	UnsignedInt s_seenFrame = 0, s_lastFrame = 0;
	std::map<UnsignedInt, UnsignedInt> s_taken;		///< crate and side: somebody goes there till this frame
	Int s_middle[LANES] = {};

	Int counter( const char *name )
	{
		const TCounter *c = TheScriptEngine->getCounter(name);
		return c ? c->value : 0;
	}

	Bool ourMap() { return TheScriptEngine && TheScriptEngine->getCounter("RzA6Clock") != nullptr; }

	/// one line of the self-test's log
	void note( Int me, const char *what, Real a = 0.0f, Real b = 0.0f )
	{
		if (UASelfTest_on())
			fprintf(stderr, "[OTAMAN] %4d s player %d lane %d: %s %.0f %.0f\n", (Int)(TheGameLogic->getFrame() / SECOND), me, s_bots[me].lane, what, a, b);
	}

	void readRoads()
	{
		for (Int side = 1; side <= 2; ++side)
			for (Int l = 0; l < LANES; ++l)
			{
				AsciiString label;
				label.format("Lane%c%d", side == 1 ? 'W' : 'E', l);
				std::map<Int, Coord3D> all;			// by number: the order of the road
				for (Waypoint *w = TheTerrainLogic->getFirstWaypoint(); w; w = w->getNext())
					if (w->getPathLabel1() == label)
						all[(Int)w->getID()] = *w->getLocation();
				s_road[side][l].clear();
				for (const auto& p : all)
					s_road[side][l].push_back(p.second);
			}
		for (Int l = 0; l < LANES; ++l)
			s_middle[l] = (Int)s_road[1][l].size() / 2;
	}

	Int stepAt( const std::vector<Coord3D>& road, const Coord3D& p, Real *away )
	{
		Int best = 0;
		Real most = 1e9f;
		for (Int i = 0; i < (Int)road.size(); ++i)
		{
			const Real d = gap(road[i], p);
			if (d < most)
			{
				most = d;
				best = i;
			}
		}
		if (away)
			*away = most;
		return best;
	}

	Real hurt( const Object *obj )
	{
		const BodyModuleInterface *b = obj->getBodyModule();
		return b && b->getMaxHealth() > 0.0f ? b->getHealth() / b->getMaxHealth() : 1.0f;
	}

	void lookAround()
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (s_seenFrame == frame && !s_seen.empty())
			return;
		s_seenFrame = frame;
		s_seen.clear();
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->isEffectivelyDead() || obj->isDestroyed() || obj->isContained() || !obj->getTeam())
				continue;
			const Bool building = obj->isKindOf(KINDOF_STRUCTURE);
			const char *name = obj->getTemplate()->getName().str();
			const Bool fort = building && (strncmp(name, "UA_RubizhFort", 13) == 0 || strncmp(name, "UA_RubizhGateFort", 17) == 0 || strcmp(name, "UA_RubizhPost") == 0);
			if ((building && !fort) || (!building && !obj->isKindOf(KINDOF_CAN_ATTACK)))
				continue;
			if (obj->isKindOf(KINDOF_PROJECTILE) || obj->isKindOf(KINDOF_DOZER) || obj->isKindOf(KINDOF_HARVESTER) || obj->isKindOf(KINDOF_DRONE))
				continue;
			Seen s;
			s.obj = obj;
			s.at = *obj->getPosition();
			s.owner = obj->getControllingPlayer();
			s.side = UAHud_sideOfObject(obj);
			s.man = s.owner && UAHud_side(s.owner) != 0;
			s.fort = fort;
			s.creep = !s.man && !fort && s.side != 0;
			if (s.side == 0 && strcmp(obj->getTeam()->getName().str(), "teamCAF") != 0)
				continue;
			s.power = fort ? FORT_POWER : (Real)obj->getTemplate()->calcCostToBuild(s.owner) * (0.35f + 0.65f * hurt(obj));
			s.lane = NO_LANE;
			s.step = 0;
			Real near_ = ON_ROAD;
			for (Int l = 0; l < LANES; ++l)
			{
				Real away = 0.0f;
				const Int k = stepAt(s_road[1][l], s.at, &away);
				if (away < near_)
				{
					near_ = away;
					s.lane = l;
					s.step = k;
				}
			}
			s_seen.push_back(s);
		}
	}

	/// a road of the own side as the list of the West side has it, and the place on it counted from the own gate
	Int westLane( Int side, Int lane ) { return side == 1 ? lane : OPPOSITE[lane]; }
	Int ownStep( Int side, Int lane, const Seen& s ) { return side == 1 ? s.step : (Int)s_road[1][westLane(side, lane)].size() - 1 - s.step; }

	Bool knows( const Seen& s, Int player )
	{
		const ObjectShroudStatus shroud = s.obj->getShroudedStatus(player);
		if (s.fort)
			return TRUE;		// everybody knows where the trenches are
		return shroud <= OBJECTSHROUD_PARTIAL_CLEAR && (!s.obj->testStatus(OBJECT_STATUS_STEALTHED) || s.obj->testStatus(OBJECT_STATUS_DETECTED));
	}

	Object *named( const char *name )
	{
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->getName() == name)
				return obj->isEffectivelyDead() ? nullptr : obj;
		return nullptr;
	}

	/// what stands on this road, from the front to the base: three trenches, the barracks (without it no waves), two halves of the checkpoint
	enum { FORTS = 6 };
	struct Line { Object *fort[FORTS]; Int gone; Bool open; };
	Line line( Int side, Int lane )
	{
		Line r;
		r.gone = 0;
		const char tag = side == 1 ? 'W' : 'E';
		for (Int i = 0; i < FORTS; ++i)
		{
			AsciiString n;
			if (i == 3)
				n.format("Rz%cP%d", tag, lane);
			else
				n.format("Rz%c%c%d%d", tag, i < 3 ? 'L' : 'G', lane, i < 3 ? 2 - i : i - 4);
			r.fort[i] = nullptr;
			for (const Seen& s : s_seen)
				if (s.fort && s.side == side && s.obj->getName() == n)
					r.fort[i] = s.obj;
			if (!r.fort[i])
				++r.gone;
		}
		r.open = !r.fort[4] && !r.fort[5];
		return r;
	}

	Coord3D place( Int side, Int lane, Int step, ObjectID id )
	{
		const std::vector<Coord3D>& road = s_road[side][lane];
		const Int last = (Int)road.size() - 1;
		const Int k = max(0, min(last, step));
		const Coord3D& a = road[max(0, k - 1)];
		const Coord3D& b = road[min(last, k + 1)];
		Real dx = b.x - a.x, dy = b.y - a.y;
		const Real len = sqrtf(dx * dx + dy * dy);
		Coord3D p = road[k];
		if (len > 1.0f)
		{
			const Real off = ((Int)((UnsignedInt)id % 7) - 3) * 42.0f;
			p.x -= dy / len * off;
			p.y += dx / len * off;
		}
		p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
		return p;
	}

	void go( Bot& bot, Object *obj, const Coord3D& to, Bool fight )
	{
		AIUpdateInterface *ai = obj->getAIUpdateInterface();
		if (!ai || UAHitFrom_busy(obj->getID()) || UACrew_busy(obj->getID()) || UACover_busy(obj->getID()))
			return;
		const UnsignedInt frame = TheGameLogic->getFrame();
		const auto it = bot.orders.find(obj->getID());
		if (it != bot.orders.end() && it->second.foe == INVALID_ID)
		{
			const Bool same = gap(it->second.goal, to) < 130.0f;
			const UnsignedInt ago = frame - it->second.frame;
			if (same && (!ai->isIdle() || gap(*obj->getPosition(), to) < 170.0f || ago < 2 * SECOND))
				return;
			if (fight && ago < 4 * SECOND && ai->isAttacking())
				return;
		}
		else if (gap(*obj->getPosition(), to) < 120.0f && ai->isIdle())
			return;
		bot.orders[obj->getID()] = Order{ to, frame, INVALID_ID };
		if (fight)
			ai->aiAttackMoveToPosition(&to, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		else
			ai->aiMoveToPosition(&to, CMD_FROM_AI);
	}

	void strike( Bot& bot, Object *obj, Object *foe )
	{
		AIUpdateInterface *ai = obj->getAIUpdateInterface();
		if (!ai || !foe || UAHitFrom_busy(obj->getID()) || UACrew_busy(obj->getID()) || UACover_busy(obj->getID()))
			return;
		const UnsignedInt frame = TheGameLogic->getFrame();
		const auto it = bot.orders.find(obj->getID());
		if (it != bot.orders.end() && it->second.foe == foe->getID() && (!ai->isIdle() || frame - it->second.frame < 2 * SECOND))
			return;
		const CanAttackResult can = obj->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET, foe, CMD_FROM_AI);
		if (can != ATTACKRESULT_POSSIBLE && can != ATTACKRESULT_POSSIBLE_AFTER_MOVING)
		{
			go(bot, obj, *foe->getPosition(), TRUE);
			return;
		}
		bot.orders[obj->getID()] = Order{ *foe->getPosition(), frame, foe->getID() };
		ai->aiAttackObject(foe, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
	}

	Real range( const Object *obj )
	{
		const Weapon *w = obj->getCurrentWeapon();
		return w ? w->getAttackRange(obj) : 0.0f;
	}

	/// badly hit vehicles drive to the own factory and stay there until they are whole
	Bool repair( Bot& bot, Object *obj, const std::vector<Object *>& shops )
	{
		if (obj->isKindOf(KINDOF_STRUCTURE) || shops.empty())
			return FALSE;
		AIUpdateInterface *ai = obj->getAIUpdateInterface();
		const auto it = bot.orders.find(obj->getID());
		const Bool there = it != bot.orders.end() && it->second.frame > 0 && it->second.foe == shops[0]->getID();
		const Real h = hurt(obj);
		if (h > (there ? 0.92f : 0.45f))
			return FALSE;
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (there && frame - it->second.frame < 25 * SECOND)
			return TRUE;
		if (!TheActionManager->canGetRepairedAt(obj, shops[0], CMD_FROM_AI))
			return FALSE;
		bot.orders[obj->getID()] = Order{ *shops[0]->getPosition(), frame, shops[0]->getID() };
		ai->aiGetRepaired(shops[0], CMD_FROM_AI);
		return TRUE;
	}

	/// may the headquarters of this side be hurt? It opens a few frames after its first gate has fallen: that gap counts as open, or the army goes home
	Bool hqOpen( Int side )
	{
		const Object *hq = named(side == 1 ? "RzHQW" : "RzHQE");
		if (!hq || !hq->getBodyModule())
			return FALSE;
		if (!hq->getBodyModule()->isIndestructible())
			return TRUE;
		if (TheGameLogic->getFrame() < UAGATE_HQ_SAFE)
			return FALSE;
		for (Int l = 0; l < LANES; ++l)
			if (line(side, l).open)
				return TRUE;
		return FALSE;
	}

	//---------------------------------------------------------------------------------------------
	// People and bots share one base and three roads. In the base everybody has his plot (UAPlots.h). Out on the map bots keep off the
	// houses of a person and the road where he fights and leave to him what he is about to take. His signals bring them to him.
	const Real HOUSE_ROOM = 70.0f;									///< free ground round every building of a person
	struct House { Coord3D at; Real radius; };
	struct Person { Int player; Coord3D start; std::vector<House> houses; };
	std::vector<Person> s_people[3];
	UnsignedInt s_peopleFrame = 0;
	Int s_personLane[MAX_PLAYER_COUNT];							///< the road where he fights, plus one; 0 = not known yet

	/// by the start and not by the side of the scripts, which is known only after some seconds
	Bool startOf( Player *p, Coord3D *at, Int *side )
	{
		if (!p || p->getMpStartIndex() < 0)
			return FALSE;
		AsciiString name;
		name.format("Player_%d_Start", p->getMpStartIndex() + 1);
		const Waypoint *w = TheTerrainLogic->getWaypointByName(name);
		if (!w)
			return FALSE;
		*at = *w->getLocation();
		*side = UABase::east(at->x) ? 2 : 1;
		return TRUE;
	}

	const std::vector<Person>& people( Int side )
	{
		const UnsignedInt frame = TheGameLogic->getFrame() + 1;		// 0 = never
		if (s_peopleFrame == frame)
			return s_people[side];
		s_peopleFrame = frame;
		for (std::vector<Person>& all : s_people)
			all.clear();
		Person *of[MAX_PLAYER_COUNT] = {};
		for (Int k = 0; k < ThePlayerList->getPlayerCount(); ++k)
		{
			Player *p = ThePlayerList->getNthPlayer(k);
			Person who;
			Int his = 0;
			if (!p || p->getPlayerType() != PLAYER_HUMAN || p->isPlayerObserver() || !p->isPlayerActive() || !startOf(p, &who.start, &his))
				continue;
			who.player = k;
			s_people[his].push_back(who);
		}
		for (Int i = 1; i <= 2; ++i)
			for (Person& who : s_people[i])
				of[who.player] = &who;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->isKindOf(KINDOF_STRUCTURE) && !obj->isEffectivelyDead() && obj->getControllingPlayer() && of[obj->getControllingPlayer()->getPlayerIndex()])
				of[obj->getControllingPlayer()->getPlayerIndex()]->houses.push_back(House{ *obj->getPosition(), obj->getGeometryInfo().getMajorRadius() });
		return s_people[side];
	}

	Int laneOf( const Person& who )
	{
		static const Int OF_START[LANES] = { 1, 0, 2 };		// the gate nearest to each start; the East is the mirror of the West
		if (s_personLane[who.player] > 0)
			return s_personLane[who.player] - 1;
		return OF_START[ThePlayerList->getNthPlayer(who.player)->getMpStartIndex() % LANES];
	}

	/// a person fights on this road, and there is another one for the bots
	Bool personLane( Int side, Int lane )
	{
		Bool his[LANES] = {};
		for (const Person& who : people(side))
			his[laneOf(who)] = TRUE;
		return his[lane] && !(his[0] && his[1] && his[2]);
	}

	/// for the small things of a bot that spread over the roads by their number
	Int laneFor( Int side, ObjectID id )
	{
		Int lane = (Int)((UnsignedInt)id % LANES);
		for (Int i = 0; i < LANES && personLane(side, lane); ++i)
			lane = (lane + 1) % LANES;
		return lane;
	}

	/// is this place in the base a plot of somebody else, or does it belong to a person of the bot's side out on the map; radius of what the bot wants to put there
	Bool ofPerson( Player *bot, const Coord3D& at, Real radius )
	{
		Coord3D start;
		Int side = 0;
		if (!startOf(bot, &start, &side))
			return FALSE;
		if (UABase::inside(at.x, at.y, side == 2) || UABase::yard(at.x, at.y, side == 2))
			return UAPlots_foreign(bot, at);		// the base has a plot for everybody, bots too
		const std::vector<Person>& all = people(side);
		if (all.empty())
			return FALSE;
		for (const Person& who : all)
		{
			for (const House& h : who.houses)
				if (gap(h.at, at) < h.radius + radius + HOUSE_ROOM)
					return TRUE;
		}
		if (s_road[side][0].size() < 8 || s_road[side][1].size() < 8 || s_road[side][2].size() < 8)
			return FALSE;
		Int lane = 0;
		Real most = 1e9f;
		for (Int l = 0; l < LANES; ++l)
		{
			Real away = 0.0f;
			stepAt(s_road[side][l], at, &away);
			if (away < most)
			{
				most = away;
				lane = l;
			}
		}
		return personLane(side, lane);
	}

	/// a person of this side has troops there; soldiers = only those who can take something
	Bool personNear( Int side, const Coord3D& at, Real reach, Bool soldiers )
	{
		for (const Seen& s : s_seen)
			if (s.man && s.side == side && s.owner->getPlayerType() == PLAYER_HUMAN && s.obj->isMobile() && !s.obj->isKindOf(KINDOF_AIRCRAFT)
				&& (!soldiers || s.obj->isKindOf(KINDOF_INFANTRY)) && gap(s.at, at) < reach)
				return TRUE;
		return FALSE;
	}

	/// the bots of this side that are on the way to this thing turn round, a person is there. Who is already at work stays
	void callOff( Int side, const Object *thing )
	{
		const Real AT_WORK = 120.0f;
		for (const Seen& s : s_seen)
		{
			if (!s.man || s.side != side || s.owner->getPlayerType() != PLAYER_COMPUTER || gap(s.at, *thing->getPosition()) < AT_WORK)
				continue;
			auto& orders = s_bots[s.owner->getPlayerIndex()].orders;
			const auto it = orders.find(s.obj->getID());
			if (it == orders.end() || it->second.foe != thing->getID() || it->second.frame <= TheGameLogic->getFrame())
				continue;
			orders.erase(it);
			if (AIUpdateInterface *ai = s.obj->getAIUpdateInterface())
				ai->aiIdle(CMD_FROM_AI);
			note(s.owner->getPlayerIndex(), "leaves it to a person");
		}
	}

	/// the first minutes of a bot in one base with a person
	Bool sharesEarly( Player *bot )
	{
		const UnsignedInt EARLY = 8 * 60 * SECOND;
		Coord3D start;
		Int side = 0;
		return ourMap() && TheGameLogic->getFrame() < EARLY && startOf(bot, &start, &side) && !people(side).empty();
	}

	/// the road of a person changes only when clearly more of his troops are on another one
	void watchPeople()
	{
		const Real ENOUGH = 2500.0f;
		for (Int side = 1; side <= 2; ++side)
			for (const Person& who : people(side))
			{
				Real power[LANES] = {};
				for (const Seen& s : s_seen)
					if (s.man && s.lane != NO_LANE && s.owner->getPlayerIndex() == who.player && !UABase::inside(s.at.x, s.at.y, side == 2))
						power[westLane(side, s.lane)] += s.power;
				const Int now = laneOf(who);
				Int best = now;
				for (Int l = 0; l < LANES; ++l)
					if (power[l] > ENOUGH && power[l] > power[now] * 2.0f && power[l] > power[best])
						best = l;
				if (best != now)
					note(who.player, "a person fights on another road now", (Real)best);
				s_personLane[who.player] = best + 1;
			}
	}

	/// "help me", "attack here", "gather here" of a person
	struct Call { Bool on; Int kind; Coord3D at; UnsignedInt until; std::set<ObjectID> sent; };
	Call s_calls[3];
	const Real CALL_REACH = 2600.0f;
	const UnsignedInt CALL_LASTS = 45 * SECOND;

	Bool called( Int side ) { return s_calls[side].on && TheGameLogic->getFrame() < s_calls[side].until; }

	/// not all on one point
	Coord3D beside( const Coord3D& at, ObjectID id )
	{
		Coord3D p = at;
		p.x += ((Int)((UnsignedInt)id % 5) - 2) * 45.0f;
		p.y += ((Int)((UnsignedInt)id / 5 % 5) - 2) * 45.0f;
		p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
		return p;
	}

	/// the bots that follow their scripts: once to the place, and back to a road of the bots when it is over. An Otaman answers in lead()
	void answerCalls()
	{
		for (Int side = 1; side <= 2; ++side)
		{
			Call& c = s_calls[side];
			if (!c.on)
				continue;
			const Bool over = !called(side);
			for (const Seen& s : s_seen)
			{
				AIUpdateInterface *ai = s.obj->getAIUpdateInterface();
				if (!s.man || s.side != side || s.owner->getPlayerType() != PLAYER_COMPUTER || !s.owner->uaGetAI() || UAOtaman::leads(*s.owner->uaGetAI()) || !ai || !s.obj->isMobile()
					|| s.obj->isKindOf(KINDOF_AIRCRAFT) || s.obj->isKindOf(KINDOF_MONEY_HACKER) || rollingSuper(s.obj) || UAHitFrom_busy(s.obj->getID()) || UACrew_busy(s.obj->getID()))
					continue;
				Coord3D to;
				if (over)
				{
					if (c.sent.count(s.obj->getID()) == 0)
						continue;
					const Int lane = laneFor(side, s.obj->getID());
					to = place(side, lane, stepAt(s_road[side][lane], s.at, nullptr), s.obj->getID());
				}
				else
				{
					if (gap(s.at, c.at) > CALL_REACH || !c.sent.insert(s.obj->getID()).second)
						continue;
					to = beside(c.at, s.obj->getID());
				}
				ai->aiAttackMoveToPosition(&to, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			}
			if (over)
			{
				c.on = FALSE;
				c.sent.clear();
			}
		}
	}

	void forget()
	{
		for (Bot& b : s_bots)
			b = Bot{ NO_LANE, 0, 0, 0, FALSE, {}, {}, {}, {}, 0.0f, 0, "", NO_LANE, NO_LANE, 0, 0, 0, 0, 0, 0.0f, 0.0f };
		for (Raid& r : s_raid)
			r = Raid{ FALSE, FALSE, 0, 0, 0.0f, 0 };
		for (Siege& s : s_siege)
			s = Siege{ FALSE, FALSE, 0, 0, 0.0f, 0, NO_LANE };
		s_taken.clear();
		s_seen.clear();
		s_peopleFrame = 0;
		memset(s_personLane, 0, sizeof(s_personLane));
		for (Call& c : s_calls)
			c = Call{ FALSE, 0, {}, 0, {} };
		for (Int s = 0; s < 3; ++s)
			for (Int l = 0; l < LANES; ++l)
				s_road[s][l].clear();
	}

	Int chooseLane( Int me, Int side )
	{
		Bot& bot = s_bots[me];
		Real score[LANES] = {};
		const Int foe = 3 - side;
		for (Int l = 0; l < LANES; ++l)
		{
			const Line his = line(foe, OPPOSITE[l]), mine = line(side, l);
			Real danger = 0.0f, help = 0.0f;
			for (const Seen& s : s_seen)
			{
				if (s.fort || s.lane != westLane(side, l))
					continue;
				const Int k = ownStep(side, l, s);
				if (s.side == foe && k < s_middle[s.lane] + 2 && knows(s, me))
					danger += s.power * (s.man ? 1.5f : 0.6f);
				if (s.side == side && s.man && s.owner->getPlayerType() == PLAYER_HUMAN)
					help += s.power;
			}
			Int others = 0;
			for (Int k = 0; k < MAX_PLAYER_COUNT; ++k)
				if (k != me && s_bots[k].lane == l && UAHud_side(ThePlayerList->getNthPlayer(k)) == side)
					++others;
			score[l] = min(3.0f, danger / 2500.0f) + mine.gone * 0.35f + his.gone * 0.6f - others * (TheGameLogic->getFrame() < 8 * 60 * SECOND ? 1.6f : 0.7f) - min(1.5f, help / 4000.0f);
			if (his.open)
			{
				// once the HQ can be hurt: straight to it, before that to another road
				score[l] += hqOpen(foe) ? 6.0f : -8.0f;
			}
			if (l == bot.lane)
				score[l] += 1.2f;
			if (l == bot.bad && TheGameLogic->getFrame() < bot.badUntil)
				score[l] -= 2.4f;			// beaten here not long ago: try another road
			if (l == bot.wish)
				score[l] += 1.6f;
			if (personLane(side, l))
				score[l] -= 3.0f;			// a person leads there; only great danger brings a bot
		}
		Int best = 0;
		for (Int l = 1; l < LANES; ++l)
			if (score[l] > score[best] + 0.01f)
				best = l;
		return best;
	}

	/// crates: of every side one unit of its bots goes for each of them, the one that is there first
	void crates()
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		for (Object *c = TheGameLogic->getFirstObject(); c; c = c->getNextObject())
		{
			if (!c->isKindOf(KINDOF_CRATE) || c->isDestroyed())
				continue;
			const char *name = c->getTemplate()->getName().str();
			if (strncmp(name, "UA_Drop", 7) != 0 && strncmp(name, "UA_AfCrate", 10) != 0)
				continue;
			for (Int side = 1; side <= 2; ++side)
			{
				if (personNear(side, *c->getPosition(), 450.0f, FALSE))
				{
					callOff(side, c);
					continue;
				}
				UnsignedInt& busy = s_taken[(UnsignedInt)c->getID() * 2u + (side - 1)];
				if (frame < busy && busy <= frame + 60 * SECOND)
					continue;
				Object *best = nullptr;
				Real most = 2300.0f;
				for (const Seen& s : s_seen)
				{
					if (!s.man || s.side != side || s.owner->getPlayerType() != PLAYER_COMPUTER || !s.obj->isMobile() || s.obj->isKindOf(KINDOF_AIRCRAFT) || s.obj->isKindOf(KINDOF_MONEY_HACKER)
						|| !s.obj->getAIUpdateInterface() || hurt(s.obj) < 0.4f || range(s.obj) >= 300.0f)
						continue;
					const Real d = gap(s.at, *c->getPosition()) * (s.obj->isKindOf(KINDOF_INFANTRY) ? 2.0f : 1.0f);
					if (d < most)
					{
						most = d;
						best = s.obj;
					}
				}
				if (!best)
					continue;
				busy = frame + 50 * SECOND;
				s_bots[best->getControllingPlayer()->getPlayerIndex()].orders[best->getID()] = Order{ *c->getPosition(), busy, c->getID() };		// left alone till then
				best->getAIUpdateInterface()->aiMoveToPosition(c->getPosition(), CMD_FROM_AI);
				note(best->getControllingPlayer()->getPlayerIndex(), "sends one for a crate, distance", most);
			}
		}
	}

	/// radar and old gun in the corners, workshops by the outer bridges: of every side one soldier of its bots goes to capture what the side does not hold
	const char *const CAPTURE = "Upgrade_InfantryCaptureBuilding";
	void corners()
	{
		static const char *const NAMES[] = { "RzCrRW", "RzCrPW", "RzCrRE", "RzCrPE", "RzFdSW", "RzFdSE" };
		const Real FAR_ = 2300.0f;				// from the own base to the own corners; those of the enemy only when the front is near
		const UnsignedInt frame = TheGameLogic->getFrame();
		for (const char *name : NAMES)
		{
			Object *c = named(name);
			if (!c)
				continue;		// this map has no corners
			for (Int side = 1; side <= 2; ++side)
			{
				Player *holder = c->getControllingPlayer();
				if (holder && UAHud_side(holder) == side)
					continue;
				if (personNear(side, *c->getPosition(), 500.0f, TRUE))
				{
					callOff(side, c);
					continue;
				}
				UnsignedInt& busy = s_taken[(UnsignedInt)c->getID() * 2u + (side - 1)];
				if (frame < busy && busy <= frame + 150 * SECOND)
					continue;
				Object *best = nullptr;
				Real most = FAR_;
				for (const Seen& s : s_seen)
				{
					if (!s.man || s.side != side || s.owner->getPlayerType() != PLAYER_COMPUTER || !s.obj->isKindOf(KINDOF_INFANTRY) || !s.obj->isMobile()
						|| !s.obj->getAIUpdateInterface() || hurt(s.obj) < 0.6f)
						continue;
					const Real d = gap(s.at, *c->getPosition());
					const SpecialPowerModuleInterface *can = d < most ? s.obj->findSpecialPowerModuleInterface(SPECIAL_INFANTRY_CAPTURE_BUILDING) : nullptr;
					if (!can || !can->isReady() || !TheActionManager->canCaptureBuilding(s.obj, c, CMD_FROM_AI))		// isReady: not before the upgrade
						continue;
					const auto& orders = s_bots[s.owner->getPlayerIndex()].orders;
					const auto it = orders.find(s.obj->getID());
					if (it != orders.end() && it->second.frame > frame)
						continue;			// already sent for something
					most = d;
					best = s.obj;
				}
				SpecialPowerModuleInterface *power = best ? best->findSpecialPowerModuleInterface(SPECIAL_INFANTRY_CAPTURE_BUILDING) : nullptr;
				if (!power)
					continue;
				busy = frame + 140 * SECOND;		// the walk and 25 s of work; if he fell on the way, the next one goes after that
				const Int me = best->getControllingPlayer()->getPlayerIndex();
				s_bots[me].orders[best->getID()] = Order{ *c->getPosition(), busy, c->getID() };		// left alone till then
				power->doSpecialPowerAtObject(c, COMMAND_FIRED_BY_SCRIPT);
				note(me, "sends one to capture a corner, distance", most);
			}
		}
	}

	/// the airfield island: all bots of a side go together
	Bool raid( Int me, Int side, const std::vector<Object *>& army, Real baseDanger )
	{
		Raid& r = s_raid[side];
		const UnsignedInt frame = TheGameLogic->getFrame();
		std::vector<const Seen *> guard;
		for (const Seen& s : s_seen)
			if (s.side == 0)
				guard.push_back(&s);		// the helicopter too: the prizes come when all of the guard is gone
		Real all = 0.0f;
		Int first = -1;
		for (Int k = 0; k < MAX_PLAYER_COUNT; ++k)
			if (s_bots[k].lane != NO_LANE && UAHud_side(ThePlayerList->getNthPlayer(k)) == side)
			{
				all += s_bots[k].strength;
				if (first < 0)
					first = k;
			}
		if (me == first)
		{
			const Int round = max(1, min(3, counter("RzAfRound")));
			const Real NEED[4] = { 0.0f, 24000.0f, 32000.0f, 42000.0f };
			const Real enough = NEED[round] * (1.0f + 0.35f * r.failed);
			if (!r.on && !guard.empty() && counter("RzAfRound") > 0 && frame > r.next && frame > 6 * 60 * SECOND && all > enough && baseDanger < 1500.0f && !hqOpen(3 - side) && !s_siege[side].on)
			{
				note(me, "raid begins", all, enough);
				r = Raid{ TRUE, FALSE, frame, 0, all, r.failed };
			}
			else if (r.on && !r.inside && hqOpen(3 - side))		// the way to the headquarters is worth more
			{
				note(me, "raid off, the headquarters is open", all, r.began);
				r = Raid{ FALSE, FALSE, frame, frame + 120 * SECOND, 0.0f, r.failed };
			}
			else if (r.on && guard.empty())
			{
				note(me, "raid WON", all, r.began);
				r = Raid{ FALSE, FALSE, frame, frame + 120 * SECOND, 0.0f, 0 };
			}
			else if (r.on && (all < r.began * 0.45f || frame - r.since > 300 * SECOND || baseDanger > 4000.0f))
			{
				note(me, "raid lost", all, r.began);
				r = Raid{ FALSE, FALSE, frame, frame + 300 * SECOND, 0.0f, r.failed + 1 };
			}
		}
		if (!r.on)
			return FALSE;
		Coord3D door;
		door.set(side == 1 ? 2140.0f : 2750.0f, side == 1 ? 3035.0f : 3465.0f, 0.0f);
		if (me == first && !r.inside)
		{
			Real here = 0.0f;
			for (const Seen& s : s_seen)
				if (s.man && s.side == side && s_bots[s.owner->getPlayerIndex()].lane != NO_LANE && gap(s.at, door) < 750.0f)
					here += s.power;
			r.inside = here > all * 0.6f || frame - r.since > 80 * SECOND;
		}
		for (Object *u : army)
		{
			if (!r.inside)
			{
				Coord3D p = door;
				p.x += ((Int)((UnsignedInt)u->getID() % 7) - 3) * 45.0f;
				p.y += ((Int)((UnsignedInt)u->getID() / 7 % 7) - 3) * 45.0f;
				p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
				go(s_bots[me], u, p, TRUE);
				continue;
			}
			const Seen *best = nullptr;
			Real most = 1e9f;
			for (const Seen *s : guard)
			{
				const Real d = gap(s->at, *u->getPosition()) + (s->obj->isKindOf(KINDOF_AIRCRAFT) ? 5000.0f : 0.0f);		// it is shot from the ground on the way, hunted last
				if (d < most)
				{
					most = d;
					best = s;
				}
			}
			if (best && !u->getAIUpdateInterface()->isAttacking())
				strike(s_bots[me], u, best->obj);
		}
		s_bots[me].does = r.inside ? "airfield" : "to the airfield";
		return TRUE;
	}

	/// Where the three trenches of a road are gone all bots of the side meet before the gate, break it together and go on to the headquarters.
	/// One or two of them never get through there: in a match of 45 minutes the gate was open and 39000 $ of troops came in handfuls.
	Bool siege( Int me, Int side, const std::vector<Object *>& army, Real baseDanger )
	{
		const UnsignedInt FROM = 20 * 60 * SECOND;			// earlier it ends matches before minute 20
		const Real NEED_GATE = 22000.0f, NEED_HQ = 14000.0f, NEED_MOST = 40000.0f, CLOSE = 750.0f, FIXED = 650.0f;
		const UnsignedInt ALL_IN = 25 * 60 * SECOND;		// from here on all of them go on, equal sides stood there till minute 44
		const Int BEFORE = 6;										// steps before the gate, out of reach of its guns
		Siege& g = s_siege[side];
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (frame < FROM)
			return FALSE;
		const Int foe = 3 - side;
		Real all = 0.0f;
		Int first = -1;
		for (Int k = 0; k < MAX_PLAYER_COUNT; ++k)
			if (s_bots[k].lane != NO_LANE && UAHud_side(ThePlayerList->getNthPlayer(k)) == side)
			{
				all += s_bots[k].strength;
				if (first < 0)
					first = k;
			}
		if (me == first && !g.on && frame > g.next && baseDanger < 1500.0f && !s_raid[side].on)
		{
			const Bool open = hqOpen(foe);
			Real best = 0.0f;
			g.lane = NO_LANE;
			for (Int l = 0; l < LANES; ++l)
			{
				const Line his = line(foe, OPPOSITE[l]);
				if (his.fort[0] || his.fort[1] || his.fort[2] || (his.open && !open))
					continue;
				Real score = his.open ? 100.0f : 10.0f;
				for (Int i = 4; i < FORTS; ++i)
					score += his.fort[i] ? 1.0f - hurt(his.fort[i]) : 1.0f;
				for (Int k = 0; k < MAX_PLAYER_COUNT; ++k)
					if (s_bots[k].lane == l && UAHud_side(ThePlayerList->getNthPlayer(k)) == side)
						score += 0.3f;
				if (score > best)
				{
					best = score;
					g.lane = l;
				}
			}
			const Real need = min(NEED_MOST, (best >= 100.0f ? NEED_HQ : NEED_GATE) * (1.0f + 0.25f * g.failed));
			if (g.lane != NO_LANE && all > need && named(foe == 1 ? "RzHQW" : "RzHQE"))
			{
				g = Siege{ TRUE, FALSE, frame, 0, all, g.failed, g.lane };
				g.low = hurt(named(foe == 1 ? "RzHQW" : "RzHQE"));
				note(me, "siege begins: strength, road", all, (Real)g.lane);
			}
		}
		if (!g.on)
			return FALSE;

		const Line his = line(foe, OPPOSITE[g.lane]);
		Object *hq = named(foe == 1 ? "RzHQW" : "RzHQE");
		if (!hq || (his.open && !hqOpen(foe)))
		{
			g = Siege{ FALSE, FALSE, frame, frame + 20 * SECOND, 0.0f, g.failed, NO_LANE };
			return FALSE;
		}
		const std::vector<Coord3D>& road = s_road[side][g.lane];
		Int gate = 0;
		while (gate < (Int)road.size() - 1 && !UABase::inside(road[gate].x, road[gate].y, foe == 2))
			++gate;
		const Int meet = max(0, gate - BEFORE);
		const Coord3D door = place(side, g.lane, meet, (ObjectID)3);
		if (me == first)
		{
			if (!g.inside)
			{
				Real here = 0.0f;
				for (const Seen& s : s_seen)
					if (s.man && s.side == side && s_bots[s.owner->getPlayerIndex()].lane != NO_LANE && gap(s.at, door) < CLOSE)
						here += s.power;
				if (here > all * 0.6f || (frame - g.since > 150 * SECOND && here > all * 0.3f))
				{
					note(me, "siege: all at once, here, strength", here, all);
					g.inside = TRUE;
					g.since = frame;
				}
			}
			else if (frame % (20 * SECOND) < LOOK)
			{
				Real near_ = 0.0f;
				for (const Seen& s : s_seen)
					if (s.man && s.side == side && gap(s.at, *hq->getPosition()) < FIXED)
						near_ += s.power;
				note(me, "siege: near the headquarters, its health", near_, hurt(hq) * 100.0f);
			}
			if (g.inside && hurt(hq) < g.low - 0.02f)			// it works: nobody goes home while the headquarters burns
			{
				g.low = hurt(hq);
				g.since = max(g.since, frame - 150 * SECOND);
			}
			if (all < g.began * 0.45f || frame - g.since > 240 * SECOND || baseDanger > 6000.0f)
			{
				note(me, "siege over: strength, health of the headquarters", all, hurt(hq) * 100.0f);
				g = Siege{ FALSE, FALSE, frame, frame + (hurt(hq) < 0.7f ? 15 : 60) * SECOND, 0.0f, hurt(hq) < 0.7f ? 0 : g.failed + 1, NO_LANE };		// a hurt one is finished off soon
				return FALSE;
			}
		}

		Bot& bot = s_bots[me];
		bot.lane = g.lane;
		bot.laneSince = frame;
		bot.push = FALSE;
		bot.front.clear();
		bot.does = g.inside ? "storms" : "to the gate";
		bot.step = meet;
		for (Object *u : army)
		{
			Object *target = hq;
			for (Int i = 4; i < FORTS; ++i)
				if (his.fort[i] && (target == hq || gap(*his.fort[i]->getPosition(), *u->getPosition()) < gap(*target->getPosition(), *u->getPosition())))
					target = his.fort[i];
			const Real away = gap(*u->getPosition(), *target->getPosition());
			// those who come later meet there too
			if (!g.inside || (away > 1500.0f && gap(*u->getPosition(), door) > CLOSE))
			{
				go(bot, u, place(side, g.lane, meet - (range(u) >= 300.0f ? 2 : 0), u->getID()), TRUE);
				continue;
			}
			const AIUpdateInterface *ai = u->getAIUpdateInterface();
			const Object *v = ai->getCurrentVictim();
			// with the gate open every second one goes on: the defenders come one by one and would hold all of them there
			if (away > FIXED && (!his.open || ((u->getID() & 1) && frame < ALL_IN)) && v && !v->isKindOf(KINDOF_STRUCTURE) && ai->isAttacking() && gap(*v->getPosition(), *u->getPosition()) < 300.0f)
				continue;				// moving enemies first, they shoot back
			strike(bot, u, target);
		}
		return TRUE;
	}

	/// a trench on the own half of the road that the enemy has taken
	Object *lostTrench( Int side, Int lane )
	{
		for (Int i = 2; i >= 0; --i)
		{
			AsciiString n;
			n.format("Rz%cL%d%d", side == 1 ? 'W' : 'E', lane, i);
			for (const Seen& s : s_seen)
				if (s.fort && s.side == 3 - side && s.obj->getName() == n)
					return s.obj;
		}
		return nullptr;
	}

	/// a fallen trench rises for the side whose infantry stands there (UATrench.h): the bot with soldiers near sends three of them, if it is quiet
	void sendDiggers( Int me, Int side, const std::vector<Object *>& army, std::set<ObjectID> *sent )
	{
		static struct { Int bot; UnsignedInt until; } s_claims[2][32];		// of each side one bot goes to a place
		const size_t SQUAD = 3;
		const Real FAR_AWAY = 1300.0f, QUIET = 340.0f;
		const UnsignedInt frame = TheGameLogic->getFrame();
		const UATrenchPlace *places = nullptr;
		const Int n = min(32, UATrench_places(&places));
		for (Int i = 0; i < n; ++i)
		{
			const UATrenchPlace& p = places[i];
			auto& claim = s_claims[side - 1][i];
			if (p.holder == 0 && personNear(side, p.at, 400.0f, TRUE))
				continue;				// a person takes it
			if (p.holder != 0 || (claim.bot != me && frame < claim.until && claim.until <= frame + 5 * SECOND))
				continue;
			Real danger = 0.0f;
			for (const Seen& s : s_seen)
				if (s.side == 3 - side && gap(s.at, p.at) < QUIET && knows(s, me))
					danger += s.power;
			if (danger > 900.0f)
				continue;
			std::vector<std::pair<Real, Object *> > near_;
			for (Object *u : army)
				if (u->isKindOf(KINDOF_INFANTRY) && u->isMobile() && !u->isContained() && !sent->count(u->getID()) && gap(*u->getPosition(), p.at) < FAR_AWAY)
					near_.push_back(std::make_pair(gap(*u->getPosition(), p.at), u));
			if (near_.empty())
				continue;
			std::stable_sort(near_.begin(), near_.end(), []( const std::pair<Real, Object *>& a, const std::pair<Real, Object *>& b ) { return a.first < b.first; });
			if (claim.bot != me || frame >= claim.until)
				note(me, "sends soldiers to a fallen trench, place, distance", (Real)i, near_[0].first);
			claim.bot = me;
			claim.until = frame + 3 * SECOND;
			for (size_t k = 0; k < near_.size() && k < SQUAD; ++k)
			{
				go(s_bots[me], near_[k].second, p.at, TRUE);
				sent->insert(near_[k].second->getID());
			}
			return;						// one place at a time
		}
	}

	void lead( Int me, Int side, const std::vector<Object *>& army, const std::vector<Object *>& shops )
	{
		Bot& bot = s_bots[me];
		const UnsignedInt frame = TheGameLogic->getFrame();
		const Int foe = 3 - side;

		// the base first
		Real baseDanger = 0.0f;
		const Seen *thief = nullptr;
		for (const Seen& s : s_seen)
			if (s.side == foe && !s.fort && !s.obj->isKindOf(KINDOF_AIRCRAFT))
			{
				if (UABase::inside(s.at.x, s.at.y, side == 2) || UABase::yard(s.at.x, s.at.y, side == 2))
				{
					baseDanger += s.power;
					if (!thief || s.power > thief->power)
						thief = &s;
				}
			}

		if (bot.lane == NO_LANE || frame - bot.laneSince > 20 * SECOND)
		{
			if (frame > bot.wishUntil)
			{
				bot.wish = GameLogicRandomValue(0, LANES - 1);
				bot.wishUntil = frame + GameLogicRandomValue(150, 300) * SECOND;
			}
			const Int l = bot.push ? bot.lane : chooseLane(me, side);		// nobody turns round on the way
			if (l != bot.lane)
				note(me, "takes the road", (Real)l);
			if (l != bot.lane)
			{
				bot.push = FALSE;
				bot.front.clear();
			}
			bot.lane = l;
			bot.laneSince = frame;
		}
		const Int lane = bot.lane, west = westLane(side, lane);
		const Line his = line(foe, OPPOSITE[lane]), mine = line(side, lane);

		Object *target = lostTrench(side, lane);		// first what the enemy holds on the own half of this road
		for (Int i = 0; i < FORTS && !target; ++i)
			target = his.fort[i];
		if (!target)
		{
			target = named(foe == 1 ? "RzHQW" : "RzHQE");
			if (!hqOpen(foe))
				target = nullptr;
		}
		const std::vector<Coord3D>& road = s_road[side][lane];
		const Int last = (Int)road.size() - 1;
		const Int targetStep = target ? stepAt(road, *target->getPosition(), nullptr) : last - 6;
		Int hold = 0;
		for (Int i = 0; i < FORTS && hold == 0; ++i)
			if (mine.fort[i])
				hold = max(1, stepAt(road, *mine.fort[i]->getPosition(), nullptr) - 1);
		const Coord3D post = place(side, lane, hold, (ObjectID)3);

		// a few soldiers take the trench that has fallen
		std::set<ObjectID> diggers;
		sendDiggers(me, side, army, &diggers);

		// who can go
		std::vector<Object *> men;
		Real strength = 0.0f, ready = 0.0f, forward = 0.0f;
		struct Marcher { Int step; Real power; Coord3D at; };
		std::vector<Marcher> column;
		for (Object *u : army)
		{
			if (diggers.count(u->getID()))
				continue;
			const auto it = bot.orders.find(u->getID());
			if (it != bot.orders.end() && it->second.frame > frame)
			{
				if (TheGameLogic->findObjectByID(it->second.foe))
					continue;			// on the way to a crate or a corner
				bot.orders.erase(it);		// it is taken
			}
			if (repair(bot, u, shops))
				continue;
			men.push_back(u);
			const Real p = (Real)u->getTemplate()->calcCostToBuild(u->getControllingPlayer()) * (0.35f + 0.65f * hurt(u));
			strength += p;
			const Coord3D& at = *u->getPosition();
			if (bot.front.count(u->getID()))
			{
				forward += p;
				column.push_back({ stepAt(road, at, nullptr), p, at });
			}
			else if (gap(at, post) < 800.0f)
				ready += p;
		}
		bot.strength = strength;
		for (auto it = bot.front.begin(); it != bot.front.end();)
			it = TheGameLogic->findObjectByID(it->first) ? std::next(it) : bot.front.erase(it);
		for (auto it = bot.orders.begin(); it != bot.orders.end();)
			it = TheGameLogic->findObjectByID(it->first) ? std::next(it) : bot.orders.erase(it);

		// an enemy in the base: those who are near come at once, everybody when it is serious
		if (thief && baseDanger > 500.0f)
		{
			std::vector<Object *> rest;
			for (Object *u : men)
				if (gap(*u->getPosition(), thief->at) < (baseDanger > (s_siege[side].inside ? 6000.0f : 3500.0f) ? 5000.0f : 1300.0f))		// a siege does not turn back half way, both sides came to nothing that way
					go(bot, u, thief->at, TRUE);
				else
					rest.push_back(u);
			men.swap(rest);
			bot.does = "defends the base";
			if (men.empty())
				return;
		}
		if (called(side) && !s_siege[side].inside)
		{
			std::vector<Object *> rest;
			for (Object *u : men)
				if (gap(*u->getPosition(), s_calls[side].at) < CALL_REACH)
					go(bot, u, beside(s_calls[side].at, u->getID()), TRUE);
				else
					rest.push_back(u);
			men.swap(rest);
			bot.does = "answers a call";
			if (men.empty())
				return;
		}
		if (raid(me, side, men, baseDanger) || siege(me, side, men, baseDanger))
			return;

		const Real minutes = (Real)frame / (60.0f * SECOND);
				// bots of the same road go at the same time
		bot.ready = ready;
		Real pool = ready;
		Int mates = 0;
		for (Int k = 0; k < MAX_PLAYER_COUNT; ++k)
			if (k != me && s_bots[k].lane == lane && !s_bots[k].push && frame > s_bots[k].backUntil && UAHud_side(ThePlayerList->getNthPlayer(k)) == side)
			{
				pool += s_bots[k].ready;
				++mates;
			}
		// for the headquarters all bots of the side go together: one after another they only die there
		Real whole = 0.0f;
		Bool joined = FALSE;
		for (Int k = 0; k < MAX_PLAYER_COUNT; ++k)
			if (s_bots[k].lane != NO_LANE && UAHud_side(ThePlayerList->getNthPlayer(k)) == side)
			{
				whole += s_bots[k].strength;
				joined = joined || (k != me && s_bots[k].lane == lane && s_bots[k].push);
			}
		const Bool lastBlow = target && target == named(foe == 1 ? "RzHQW" : "RzHQE");
		const Real need = min(9000.0f, 4500.0f + 600.0f * minutes);
		const Coord3D *centre = &post;
		Coord3D middle;
		if (forward > 0.0f)
		{
			// where the first 40 percent are: the group is not held back by those who have just left the base
			std::stable_sort(column.begin(), column.end(), [](const Marcher& a, const Marcher& b) { return a.step > b.step; });
			Real head = 0.0f, sumX = 0.0f, sumY = 0.0f;
			for (const Marcher& m : column)
			{
				head += m.power;
				sumX += m.at.x * m.power;
				sumY += m.at.y * m.power;
				if (head >= forward * 0.4f)
					break;
			}
			middle.set(sumX / head, sumY / head, 0.0f);
			centre = &middle;
		}
		const Int step = bot.push && forward > 0.0f ? stepAt(road, *centre, nullptr) : hold;
		bot.step = step;

		Real friends = 0.0f, foes = 0.0f;
		Int wave = -1, waveMen = 0;
		for (const Seen& s : s_seen)
		{
			if (s.lane == west && s.creep && s.side == side)
			{
				const Int k = ownStep(side, lane, s);
				if (k >= step - 7 && k <= step + 12)
				{
					++waveMen;
					wave = max(wave, k);
				}
			}
			if (gap(s.at, *centre) > 850.0f)
				continue;
			if (s.side == side)
				friends += s.power;
			else if (s.side == foe && knows(s, me))
				foes += s.power;
		}

		if (!bot.push)
		{
			bot.does = "holds";
			if (target && frame > bot.backUntil && (lastBlow ? pool > min(16000.0f, whole * 0.65f) || (joined && ready > need * 0.5f) || (ready > need && frame > bot.backUntil + 100 * SECOND) : ready > need || (mates > 0 && ready > need * 0.45f && pool > need * 1.35f)) && foes < friends * 0.8f)
			{
				note(me, "goes forward: ready, needed", ready, need);
				bot.push = TRUE;
				bot.began = ready;
				bot.stuckSince = frame;
				for (Object *u : men)
					if (gap(*u->getPosition(), post) < 800.0f)
						bot.front[u->getID()] = frame;
			}
		}
		else if (forward < bot.began * 0.3f || (forward < bot.began * 0.6f && foes > friends * 0.8f) || foes > friends * 1.6f || !target)
		{
			note(me, !target ? "falls back, nothing to take" : "falls back: friends, foes", friends, foes);
			note(me, "   forward, step", forward, (Real)step);
			bot.push = FALSE;
			bot.front.clear();
			bot.backUntil = frame + 20 * SECOND;
			bot.bad = lane;
			bot.badUntil = frame + 150 * SECOND;
		}
		else if (ready > need * 0.5f)		// a second group follows
			for (Object *u : men)
				if (gap(*u->getPosition(), post) < 800.0f)
					bot.front[u->getID()] = frame;

		// how far: with the wave up to the next trench, there wait for a wave, then all at once
		const Int stand = max(hold, targetStep - 6);
		Int goal = hold;
		Bool assault = FALSE;
		if (bot.push)
		{
			const Bool withWave = waveMen >= 3;
			goal = min(stand, step + 6);
			if (step >= stand - 3)
			{
				if (withWave || forward > need * 1.3f || frame - bot.stuckSince > 70 * SECOND)
					assault = TRUE;
			}
			else
				bot.stuckSince = frame;
			if (assault && strcmp(bot.does, "storms") != 0)
				note(me, "storms: forward, target step", forward, (Real)targetStep);
			bot.does = assault ? "storms" : "goes";
		}
		for (Object *u : men)
		{
			const Bool front = bot.push && bot.front.count(u->getID()) != 0;
			const Bool gun = range(u) >= 300.0f;
			if (front && assault && target)
			{
				// moving enemies first, they shoot back
				AIUpdateInterface *ai = u->getAIUpdateInterface();
				const Object *v = ai->getCurrentVictim();
				if (v && !v->isKindOf(KINDOF_STRUCTURE) && ai->isAttacking() && gap(*v->getPosition(), *u->getPosition()) < 400.0f)
					continue;
				strike(bot, u, target);
				continue;
			}
			Int k = front ? goal : hold;
			if (gun)
				k -= 3;
			go(bot, u, place(side, lane, k, u->getID()), front || gap(*u->getPosition(), post) < 1500.0f);
		}
	}
}

namespace
{
	struct Plot { const ThingTemplate *plan; Int owner; Coord3D at; Real angle, reach; };
	std::vector<Plot> s_plots;
	UnsignedInt s_plotsSeen = 0;

	/// more money than a bot can use. Not at the start of the match: everybody begins with 10000
	Bool rich( const Player *p )
	{
		return p->getMoney()->countMoney() >= 9000 && TheGameLogic->getFrame() >= 600 * SECOND;
	}

	/// with superOnly the places kept for smaller buildings count no more
	Bool onPlot( const Coord3D& at, const ThingTemplate *plan, Int owner, Bool superOnly = FALSE )
	{
		const Real r = plan->getTemplateGeometryInfo().getMajorRadius();
		for (const Plot& q : s_plots)
		{
			if ((q.owner == owner && q.plan == plan) || (superOnly && q.plan->getName() != "UA_Flamingo"))
				continue;
			if (gap(q.at, at) < q.reach + r)
				return TRUE;
		}
		return FALSE;
	}

	void choosePlots()
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (s_plotsSeen > 0 && frame + 1 >= s_plotsSeen)
		{
			s_plotsSeen = frame + 1;
			return;
		}
		s_plotsSeen = frame + 1;
		s_plots.clear();
		for (Bot& b : s_bots)
		{
			b.superFail = b.superRest = 0;
			b.outside.clear();
		}
		if (frame > 60 * SECOND)
			return;				// a loaded game: the bases stand already
		UASpike spike("bot: places kept for the large buildings", 5.0);
		// the largest one first
		static const char *const KEEP[] = { "UA_Flamingo", "Ukraine_Warehouse", "Ukraine_NewsTent", "Ukraine_DonationBin" };
		struct Wish { Int owner; const ThingTemplate *plan; Bool large; };
		std::vector<Wish> wishes;
		Coord3D start;
		Int half = 0;
		for (const char *name : KEEP)
			for (Int k = 0; k < ThePlayerList->getPlayerCount(); ++k)
			{
				Player *p = ThePlayerList->getNthPlayer(k);
				if (p && p->getPlayerType() == PLAYER_COMPUTER && p->getPlayerTemplate() && p->getPlayerTemplate()->getName() == "FactionGLAToxinGeneral")
					wishes.push_back(Wish{ k, TheThingFactory->findTemplate(name), name == KEEP[0] });
			}
		// the plot in the middle has no yard outside the wall: without a kept place smaller buildings take the only room for an airfield
		for (Int k = 0; k < ThePlayerList->getPlayerCount(); ++k)
		{
			Player *p = ThePlayerList->getNthPlayer(k);
			if (!p || p->getPlayerType() != PLAYER_COMPUTER || p->getMpStartIndex() % 3 != 1 || !startOf(p, &start, &half) || UAPlots_seat(start.x, start.y) < 0)
				continue;
			for (BuildListInfo *b = p->getBuildList(); b; b = b->getNext())
			{
				const ThingTemplate *t = TheThingFactory->findTemplate(b->getTemplateName());
				if (!t || !t->isKindOf(KINDOF_FS_AIRFIELD))
					continue;
				wishes.push_back(Wish{ k, t, FALSE });
				break;
			}
		}
		for (const Wish& wish : wishes)
		{
			const Int k = wish.owner;
			Player *p = ThePlayerList->getNthPlayer(k);
			const ThingTemplate *plan = wish.plan;
			const Object *home = UAOtaman::home(p);
			if (!plan || !home)
				continue;
			// deep in the base, away from the gates and the trenches, not in the yard of a neighbour
			const Bool large = wish.large, wings = plan->isKindOf(KINDOF_FS_AIRFIELD), west = home->getPosition()->x < 2300.0f;
			const Real step = 60.0f, side = 720.0f;
			std::vector<Coord3D> others;
			for (Int o = 0; o < ThePlayerList->getPlayerCount(); ++o)
				if (o != k && ThePlayerList->getNthPlayer(o)->getPlayerTemplate() && ThePlayerList->getNthPlayer(o)->getPlayerTemplate()->isPlayableSide())
					if (const Object *his = UAOtaman::home(ThePlayerList->getNthPlayer(o)))
						others.push_back(*his->getPosition());
			// The cheapest place first, so the search ends at the first good one: the question about a place is dear, and asking
			// for all of them took 0.2 s. Of equal ones the first in this order wins, on every computer.
			std::vector<std::pair<Real, Plot> > places;
			Plot q;
			q.plan = plan;
			q.owner = k;
			const GeometryInfo& geo = plan->getTemplateGeometryInfo();
			q.reach = wings ? 0.5f * (geo.getMajorRadius() + geo.getMinorRadius()) : geo.getMajorRadius() + 30.0f;
			q.at.z = 0.0f;
			for (Int turn = 0; turn < 2; ++turn)
				for (Real dx = -side; dx <= side; dx += step)
					for (Real dy = -side; dy <= side; dy += step)
					{
						q.angle = plan->getPlacementViewAngle() + (turn ? PI / 2 : 0.0f);
						q.at.x = home->getPosition()->x + dx;
						q.at.y = home->getPosition()->y + dy;
						const Real front = west ? q.at.x : 4600.0f - q.at.x;
						// the airfield at the far end of the plot, so the rest stays in one piece
						const Real cost = 1.6f * front + (wings ? -1.5f : large ? 0.25f : 0.8f) * sqrtf(dx * dx + dy * dy) + (UABase::yard(q.at.x, q.at.y, !west) ? 5000.0f : 0.0f);		// a yard only when the base has no place
						places.push_back(std::make_pair(cost, q));
					}
			std::stable_sort(places.begin(), places.end(), []( const std::pair<Real, Plot>& a, const std::pair<Real, Plot>& b ) { return a.first < b.first; });
			Bool found = FALSE;
			Plot pick;
			for (size_t i = 0; i < places.size() && !found; ++i)
			{
				pick = places[i].second;
				if (onPlot(pick.at, plan, k) || ofPerson(p, pick.at, plan->getTemplateGeometryInfo().getMajorRadius()))
					continue;
				Bool foreign = FALSE;
				for (const Coord3D& his : others)
					foreign = foreign || gap(his, pick.at) < pick.reach + 130.0f;
				if (foreign)
					continue;
				pick.at.z = TheTerrainLogic->getGroundHeight(pick.at.x, pick.at.y);
				found = TheBuildAssistant->isLocationLegalToBuild(&pick.at, plan, pick.angle,
					BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP, nullptr, p) == LBC_OK;
			}
			if (found)
				s_plots.push_back(pick);
			if (UASelfTest_on())
				fprintf(stderr, "[OTAMAN]    0 s player %d keeps a place for %s: %d at %.0f %.0f\n", k, plan->getName().str(), (Int)found, found ? s_plots.back().at.x : 0.0f, found ? s_plots.back().at.y : 0.0f);
		}
		TheTerrainVisual->removeAllBibs();
	}
}

void UAOtaman_keptPlaces( std::vector<UAKeptPlace>& all )
{
	for (const Plot& q : s_plots)
		all.push_back(UAKeptPlace{ q.plan, q.at, q.angle });
}

LegalBuildCode UAOtaman::legal( AIPlayer& ai, const Coord3D *at, const ThingTemplate *plan, Real angle, UnsignedInt options, const Object *builder, Player *p )
{
	if (ourMap())
	{
		choosePlots();
		if (ofPerson(p, *at, plan->getTemplateGeometryInfo().getMajorRadius()) || UAPlots_taken(p, plan, *at, angle))
			return LBC_OBJECTS_IN_THE_WAY;
		// a bot with more money than it can use has no room for what it wants: then only the places of the superweapons are kept
		if (onPlot(*at, plan, p->getPlayerIndex(), rich(p)))
			return LBC_OBJECTS_IN_THE_WAY;
		// the base first, the yards outside the wall only for what found no place in it
		if (UABase::yard(at->x, at->y, UABase::east(at->x)) && s_bots[p->getPlayerIndex()].outside.count(plan->getName().str()) == 0)
		{
			Bool own = FALSE;
			for (const Plot& q : s_plots)
				own = own || (q.owner == p->getPlayerIndex() && q.plan == plan && gap(q.at, *at) < 1.0f);
			if (!own)
				return LBC_OBJECTS_IN_THE_WAY;
		}
		options &= ~(UnsignedInt)BuildAssistant::CLEAR_PATH;		// a tractor that cannot get there is set down there anyway (AIPlayer.cpp)
	}
	// the superweapon matters more to a bot than a yard behind it; the roads stay free anyway
	const Bool super = ourMap() && (plan->isKindOf(KINDOF_FS_SUPERWEAPON) || plan->getName() == "UA_Flamingo");
	const auto ask = [&]( Player *who ) -> LegalBuildCode
	{
		LegalBuildCode code = TheBuildAssistant->isLocationLegalToBuild(at, plan, angle, options, builder, who);
		if (code == LBC_NO_CLEAR_PATH && super)
		{
			UATraffic_letShut(TRUE);
			code = TheBuildAssistant->isLocationLegalToBuild(at, plan, angle, options, builder, who);
			UATraffic_letShut(FALSE);
		}
		return code;
	};
	const LegalBuildCode code = ask(p);
	if (code != LBC_OBJECTS_IN_THE_WAY || !ourMap())
		return code;
	// bots keep an extra yard round every building; on this small base the large ones do without it
	Bool large = rich(p);
	for (const Plot& q : s_plots)
		large = large || q.plan == plan;
	return large ? ask(nullptr) : code;
}

Bool UAOtaman::leavesTo( const Player *bot, const Coord3D& at )
{
	return bot && ourMap() && ofPerson(ThePlayerList->getNthPlayer(bot->getPlayerIndex()), at, 0.0f);
}

void UAOtaman::signal( const Player *from, Int kind, const Coord3D& where )
{
	const Int side = UAHud_side(from);
	if (!ourMap() || side == 0 || !from || const_cast<Player *>(from)->getPlayerType() != PLAYER_HUMAN)
		return;
	if (kind == UASIGNAL_HELP || kind == UASIGNAL_ATTACK || kind == UASIGNAL_GATHER)
	{
		s_calls[side] = Call{ TRUE, kind, where, TheGameLogic->getFrame() + CALL_LASTS, {} };
		note(from->getPlayerIndex(), "a person calls the bots", where.x, where.y);
	}
	else if (kind == UASIGNAL_BACK && s_calls[side].on)
		s_calls[side].until = TheGameLogic->getFrame();
}

void UAOtaman::noPlace( AIPlayer& ai, const ThingTemplate *plan )
{
	if (!ourMap() || !s_bots[ai.m_player->getPlayerIndex()].outside.insert(plan->getName().str()).second)
		return;
	if (UASelfTest_on())
		fprintf(stderr, "[OTAMAN] %4d s player %d has no place in the base for %s, the yards are open\n", (Int)(TheGameLogic->getFrame() / SECOND), ai.m_player->getPlayerIndex(), plan->getName().str());
}

void UAOtaman::ownPlot( AIPlayer& ai, const ThingTemplate *plan, Coord3D *at, Real *angle )
{
	if (!ourMap())
		return;
	choosePlots();
	for (const Plot& q : s_plots)
		if (q.owner == ai.m_player->getPlayerIndex() && q.plan == plan)
		{
			*at = q.at;
			*angle = q.angle;
		}
}

Bool UAOtaman::camera( Coord3D *at )
{
	// the bot that storms, else the one that goes, else anybody
	Int best = -1, most = -1;
	for (Int k = 0; k < MAX_PLAYER_COUNT; ++k)
		if (s_bots[k].lane != NO_LANE && s_bots[k].does)
		{
			const Int v = strcmp(s_bots[k].does, "airfield") == 0 ? 4 : strcmp(s_bots[k].does, "storms") == 0 ? 3 : s_bots[k].push ? 2 : 1;
			if (v > most)
			{
				most = v;
				best = k;
			}
		}
	if (best < 0)
		return FALSE;
	Real x = 0.0f, y = 0.0f;
	Int n = 0;
	const Bool all = s_bots[best].front.empty();
	for (const auto& o : s_bots[best].orders)
		if (const Object *obj = TheGameLogic->findObjectByID(o.first))
			if (all || s_bots[best].front.count(o.first))
			{
				x += obj->getPosition()->x;
				y += obj->getPosition()->y;
				++n;
			}
	if (n == 0)
		return FALSE;
	at->set(x / n, y / n, 0.0f);
	return TRUE;
}

namespace
{
	/// who earns by sitting still: one from this minute, one more every so many minutes, never more than so many
	struct Earner { const char *army, *name; UnsignedInt from, each; Int most; };
	const Earner EARNERS[] = {
		{ "FactionChina", "ChinaInfantryHacker", 4, 1, 10 },
		{ "FactionChinaNukeGeneral", "NorthKorea_Hacker", 4, 1, 10 },
		{ "FactionChinaTankGeneral", "Tank_ChinaInfantryHacker", 5, 2, 5 },
	};
	const Int EARNER_SPARE = 400;			///< what stays for the army

	/// the kind this army has, "due" = one more of them is wanted now
	const ThingTemplate *earnerOf( const Player *p, Bool *due )
	{
		*due = FALSE;
		const Earner *plan = nullptr;
		for (const Earner& e : EARNERS)
			if (ourMap() && p->getPlayerTemplate() && p->getPlayerTemplate()->getName() == e.army)
				plan = &e;
		const ThingTemplate *what = plan ? TheThingFactory->findTemplate(plan->name, FALSE) : nullptr;
		const UnsignedInt minute = TheGameLogic->getFrame() / (60 * SECOND);
		if (!what || minute < plan->from)
			return what;
		Int have = 0;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			have += obj->getControllingPlayer() == p && !obj->isEffectivelyDead() && what->isEquivalentTo(obj->getTemplate());
		*due = have < plan->most && have <= (Int)((minute - plan->from) / plan->each);
		return what;
	}
}

// The scripts of the old game train a hacker or two and leave them at the door, so the bots of these armies lived on the depots alone.
void UAOtaman::earners( AIPlayer& ai )
{
	Player *p = ai.m_player;
	Bool due = FALSE;
	const ThingTemplate *what = earnerOf(p, &due);
	if (!what)
		return;
	std::vector<Object *> shops;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() != p || obj->isEffectivelyDead())
			continue;
		if (obj->isKindOf(KINDOF_STRUCTURE))
		{
			if (obj->getProductionUpdateInterface() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !obj->testStatus(OBJECT_STATUS_SOLD))
				shops.push_back(obj);
			continue;
		}
		AIUpdateInterface *mind = what->isEquivalentTo(obj->getTemplate()) ? obj->getAIUpdateInterface() : nullptr;
		if (mind && mind->isIdle() && !obj->isContained())
			mind->aiHackInternet(CMD_FROM_AI);
	}
	if (!due || (Int)p->getMoney()->countMoney() < what->calcCostToBuild(p) + EARNER_SPARE)
		return;
	for (Object *shop : shops)			// also a busy one: the soldiers of the scripts would never leave it a free moment
	{
		ProductionUpdateInterface *line = shop->getProductionUpdateInterface();
		if (line->getProductionCount() > 2 || TheBuildAssistant->canMakeUnit(shop, what) != CANMAKE_OK)
			continue;
		if (line->queueCreateUnit(what, line->requestUniqueUnitID()))
			note(p->getPlayerIndex(), what->getName().str());
		return;
	}
}

//-------------------------------------------------------------------------------------------------
Bool UAOtaman::leads( AIPlayer& ai )
{
	return ai.isMaverickAI() && ourMap();
}

Object *UAOtaman::home( Player *p )
{
	Object *first = p->findNaturalCommandCenter();
	for (Object *obj = TheGameLogic->getFirstObject(); obj && !first; obj = obj->getNextObject())
		if (obj->getControllingPlayer() == p && obj->isKindOf(KINDOF_COMMANDCENTER) && obj->isKindOf(KINDOF_STRUCTURE) && !obj->isEffectivelyDead())
			first = obj;
	return first;
}

Bool UAOtaman::roomFor( AIPlayer& ai, const ThingTemplate *plan )
{
	// before the superweapon stands, after it
	struct Cap { const char *name; Int first, most; };
	static const Cap CAPS[] = { { "KN_FireBase", 2, 4 }, { "UA_Okop", 1, 3 }, { "UkraineStealthOutpost", 5, 9 }, { "Chem_GLASupplyStash", 2, 3 }, { "UkraineAirfield", 1, 1 } };
	const Cap *cap = nullptr;
	for (const Cap& c : CAPS)
		if (plan->getName() == c.name)
			cap = &c;
	const Bool defence = plan->isKindOf(KINDOF_FS_BASE_DEFENSE);		// other armies
	// beside a person a bot begins with a small base: one factory, barracks ... of a kind; what gives money or power is no luxury
	if (sharesEarly(ai.m_player))
	{
		const Bool one = !defence && !plan->isKindOf(KINDOF_FS_POWER) && !plan->isKindOf(KINDOF_CASH_GENERATOR) && !plan->isKindOf(KINDOF_FS_SUPPLY_CENTER);
		Int stand = 0;
		for (Object *obj = TheGameLogic->getFirstObject(); obj && (one || defence); obj = obj->getNextObject())
			if (obj->getControllingPlayer() == ai.m_player && !obj->isEffectivelyDead() && (defence ? obj->isKindOf(KINDOF_FS_BASE_DEFENSE) : plan->isEquivalentTo(obj->getTemplate())))
				++stand;
		if ((one && stand >= 1) || (defence && stand >= 2))
			return FALSE;
	}
	if (!cap && !defence)
		return TRUE;
	Int same = 0;
	Bool core = FALSE, super = FALSE;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (obj->getControllingPlayer() == ai.m_player && !obj->isEffectivelyDead())
		{
			if (cap ? obj->getTemplate()->getName() == cap->name : obj->isKindOf(KINDOF_FS_BASE_DEFENSE))
				++same;
			core = core || obj->getTemplate()->getName() == "Ukraine_NewsTent";
			super = super || obj->isKindOf(KINDOF_FS_SUPERWEAPON) || obj->getTemplate()->getName() == "UA_Flamingo";
		}
	if (!cap)
		return same < (super ? 14 : 7);
	if (same > 0 && !maySpend(ai, plan->calcCostToBuild(ai.m_player)))
		return FALSE;
	if (!core && TheGameLogic->getFrame() < 6 * 60 * SECOND && same >= (strcmp(cap->name, "UkraineStealthOutpost") == 0 ? 3 : strcmp(cap->name, "Chem_GLASupplyStash") == 0 ? 1 : 0))
		return FALSE;
	return same < (super ? cap->most : cap->first);
}

namespace
{
	const char *const POWER_PLANT = "UkrainePowerPlant";

	/// what is left of the power once everything under construction stands. Returns the number of plants
	Int powerPlants( const Player *p, Int *left )
	{
		Int plants = 0;
		*left = 0;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->getControllingPlayer() == p && obj->isKindOf(KINDOF_STRUCTURE) && !obj->isEffectivelyDead() && !obj->testStatus(OBJECT_STATUS_SOLD))
			{
				*left += obj->getTemplate()->getEnergyProduction();
				if (obj->getTemplate()->getName() == POWER_PLANT)
					++plants;
			}
		return plants;
	}

	Bool ukrainian( const Player *p )
	{
		return p->getPlayerTemplate() && p->getPlayerTemplate()->getName() == "FactionGLAToxinGeneral";
	}
}

Bool UAOtaman::wantsPower( AIPlayer& ai )
{
	if (!ourMap() || !ukrainian(ai.m_player))
		return FALSE;
	Int left;
	return powerPlants(ai.m_player, &left) == 0 || left < 3;		// 3 = the largest building but the superweapon
}

namespace
{
	/// the building with the superweapon of an army. Russia and North Korea have theirs on wheels, DroneWish below buys it
	const ThingTemplate *superOf( const Player *p )
	{
		static const char *const SUPERS[][2] = {
			{ "FactionGLAToxinGeneral", "UA_Flamingo" },
			{ "FactionAmerica", "AmericaParticleCannonUplink" },
			{ "FactionChina", "ChinaNuclearMissileLauncher" },
			{ "FactionAmericaAirForceGeneral", "AirF_AmericaParticleCannonUplink" },		// NATO
			{ "FactionAmericaSuperWeaponGeneral", "SupW_AmericaParticleCannonUplink" },		// Israel
			{ "FactionGLADemolitionGeneral", "BaathIraqScudStorm" },						// Iran
		};
		for (const auto& s : SUPERS)
			if (p->getPlayerTemplate() && p->getPlayerTemplate()->getName() == s[0])
				return TheThingFactory->findTemplate(s[1], FALSE);
		return nullptr;
	}

	/// the superweapon a bot may build now: allowed, everything before it stands, and it has none yet (the one of Iran has no limit in the rules)
	const ThingTemplate *superDue( Player *p )
	{
		const ThingTemplate *plan = superOf(p);
		if (!plan || !p->canBuild(plan))
			return nullptr;
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->getControllingPlayer() == p && obj->getTemplate()->isEquivalentTo(plan) && !obj->isEffectivelyDead())
				return nullptr;
		return plan;
	}
}

/// a superweapon costs more than a bot ever has at once: from some minute on it stops spending for a while
Bool UAOtaman::savesForSuper( AIPlayer& ai )
{
	Player *p = ai.m_player;
	if (!ourMap())
		return FALSE;
	const UnsignedInt minute = TheGameLogic->getFrame() / (60 * SECOND);
	const UnsignedInt from = leads(ai) ? 10 : ai.getAIDifficulty() == DIFFICULTY_EASY ? 18 : ai.getAIDifficulty() == DIFFICULTY_NORMAL ? 13 : 10;
	if (minute < from || (minute - from) % 10 >= 7)
		return FALSE;
	if (p->getMoney()->countMoney() > 9000)
		return FALSE;			// money enough, it is the place that is missing: do not hold the army back
	return TheGameLogic->getFrame() >= s_bots[p->getPlayerIndex()].superRest && superDue(p) != nullptr;
}

/// tries to build the superweapon. Without a place for a minute the bot spends its money on the army for three minutes
Bool UAOtaman::buildSuper( AIPlayer& ai )
{
	Player *p = ai.m_player;
	const UnsignedInt frame = TheGameLogic->getFrame();
	Bot& bot = s_bots[p->getPlayerIndex()];
	const ThingTemplate *plan = superDue(p);
	if (!plan)
		return FALSE;
	const Bool built = buildOne(ai, plan->getName().str());
	if (UASelfTest_on())
		fprintf(stderr, "[OTAMAN] %4d s player %d %s the superweapon, money %d\n", (Int)(frame / SECOND), p->getPlayerIndex(), built ? "builds" : "finds no place or builder for", (Int)p->getMoney()->countMoney());
	if (built)
		bot.superFail = bot.superRest = 0;
	else if (bot.superFail == 0 || frame > bot.superFail + 120 * SECOND)
		bot.superFail = frame;
	else if (frame >= bot.superFail + 60 * SECOND)
	{
		bot.superFail = 0;
		bot.superRest = frame + 180 * SECOND;
	}
	return built;
}

/// money that must stay untouched now
Int UAOtaman::reserve( AIPlayer& ai )
{
	Player *p = ai.m_player;
	Bool due = FALSE;
	if (const ThingTemplate *earner = earnerOf(p, &due))
		return due ? earner->calcCostToBuild(p) + EARNER_SPARE : 0;
	if (!ourMap())
		return 0;
	const Int super = savesForSuper(ai) ? superOf(p)->calcCostToBuild(p) : 0;
	if (!ukrainian(p))
		return super;
	Int left;
	if (powerPlants(p, &left) > 0 && left < 0)		// everything is slow and the superweapon stands still: the next plant comes first
		if (const ThingTemplate *plant = TheThingFactory->findTemplate(POWER_PLANT))
			return plant->calcCostToBuild(p);
	const UnsignedInt minute = TheGameLogic->getFrame() / (60 * SECOND);
	if (minute >= 2 && (minute - 2) % 8 < 5)
	{
		const ThingTemplate *plan = TheThingFactory->findTemplate("Ukraine_NewsTent");
		if (plan && p->canBuild(plan))			// one at most: it can be built, so there is none
			return plan->calcCostToBuild(p);
	}
	return super;
}

Bool UAOtaman::maySpend( AIPlayer& ai, Int cost )
{
	const Int keep = reserve(ai);
	if (keep == 0)
		return TRUE;
	if ((Int)ai.m_player->getMoney()->countMoney() >= cost + keep)
		return TRUE;
	Int army = 0;					// never without any army
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (obj->getControllingPlayer() == ai.m_player && obj->isKindOf(KINDOF_CAN_ATTACK) && !obj->isKindOf(KINDOF_STRUCTURE) && !obj->isContained() && !obj->isEffectivelyDead())
			++army;
	return army < 4;
}

Bool UAOtaman::mayTrain( AIPlayer& ai, const ThingTemplate *what )
{
	return !what || what->isKindOf(KINDOF_DOZER) || what->isKindOf(KINDOF_HARVESTER) || maySpend(ai, what->calcCostToBuild(ai.m_player));
}

/// every bot but a Ukrainian «Отаман», who has a plan: TRUE = no new teams now
Bool UAOtaman::savingBot( AIPlayer& ai )
{
	const Bool saves = savesForSuper(ai);
	const ThingTemplate *plan = superOf(ai.m_player);
	if (!plan)
		return FALSE;
	if (!saves && (!ourMap() || ai.m_player->getMoney()->countMoney() <= 9000 || TheGameLogic->getFrame() < 600 * SECOND))
		return FALSE;
	const UnsignedInt frame = TheGameLogic->getFrame();
	UnsignedInt& next = s_bots[ai.m_player->getPlayerIndex()].superNext;
	if (next > frame + 60 * SECOND)
		next = 0;					// left from another match
	if ((Int)ai.m_player->getMoney()->countMoney() >= plan->calcCostToBuild(ai.m_player) && frame >= next)
	{
		next = frame + 15 * SECOND;
		buildSuper(ai);
	}
	return saves;
}

Bool UAOtaman::buildOne( AIPlayer& ai, const char *name )
{
	Player *p = ai.m_player;
	const ThingTemplate *plan = TheThingFactory->findTemplate(name);
	const Object *home = UAOtaman::home(p);
	if (!plan || !home)
		return FALSE;
	BuildListInfo *info = nullptr;
	for (BuildListInfo *b = p->getBuildList(); b && !info; b = b->getNext())
		if (b->getTemplateName() == name && !TheGameLogic->findObjectByID(b->getObjectID()))
			info = b;
	if (!info)
	{
		Coord3D at = *home->getPosition();
		at.z = 0.0f;
		p->addToPriorityBuildList(name, &at, plan->getPlacementViewAngle());
		info = p->getBuildList();
	}
	Object *dozer = ai.findDozer(home->getPosition());
	if (!dozer || TheBuildAssistant->canMakeUnit(dozer, plan) != CANMAKE_OK)
		return FALSE;
	Object *b = ai.buildStructureWithDozer(plan, info);
	if (!b)
		return FALSE;
	info->setObjectID(b->getID());
	info->decrementNumRebuilds();
	return TRUE;
}

void UAOtaman::build( AIPlayer& ai )
{
	Player *p = ai.m_player;
	const UnsignedInt now = TheGameLogic->getFrame();
	UnsignedInt& capture = s_bots[p->getPlayerIndex()].tried[CAPTURE];
	if (now >= 5 * 60 * SECOND && now >= capture && p->getMoney()->countMoney() >= 3500 && named("RzCrRW"))		// for the corners of the map
	{
		capture = now + 40 * SECOND;
		if (ai.buildUpgrade(CAPTURE))
			note(p->getPlayerIndex(), "learns to capture");
	}
	if (!ukrainian(p))
	{
		savingBot(ai);
		return;		// the plan is for the Ukrainian army, others build by their scripts
	}
	struct Want { const char *name; Int count; Int minute; Int spare; };
	static const Want PLAN[] = {
		{ "UkrainePowerPlant", 1, 0, 0 }, { "Ukraine_MilitiaOutpost", 1, 0, 0 }, { "Chem_GLASupplyStash", 1, 0, 0 },
		{ "Ukraine_Warehouse", 1, 0, 0 }, { "Ukraine_NewsTent", 1, 0, 400 }, 
		{ "Ukraine_Warehouse", 2, 4, 1500 }, { "Ukraine_DonationBin", 1, 5, 1500 }, 
		{ "Ukraine_MilitiaOutpost", 2, 8, 2500 }, { "Ukraine_Warehouse", 3, 11, 5000 }, { "UA_Flamingo", 1, 10, 0 },
	};
	const UnsignedInt frame = TheGameLogic->getFrame();
	Bot& bot = s_bots[p->getPlayerIndex()];
	Int left;
	if (ourMap() && powerPlants(p, &left) > 0 && left < 3 && frame >= bot.tried[POWER_PLANT])		// the first plant is in the plan
	{
		const ThingTemplate *plant = TheThingFactory->findTemplate(POWER_PLANT);
		if (plant && p->canBuildMoreOfType(plant))
		{
			if ((Int)p->getMoney()->countMoney() >= plant->calcCostToBuild(p))
			{
				if (!buildOne(ai, POWER_PLANT))
					bot.tried[POWER_PLANT] = frame + 40 * SECOND;
				return;
			}
			if (left < 0)
				return;		// nothing else before it
		}
	}
	for (const Want& w : PLAN)
	{
		if (frame < (UnsignedInt)w.minute * 60 * SECOND || frame < bot.tried[w.name] || (w.count > 1 && sharesEarly(p)))
			continue;
		Int have = 0;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->getControllingPlayer() == p && obj->getTemplate()->getName() == w.name && !obj->isEffectivelyDead())
				++have;
		if (have >= w.count)
			continue;
		const ThingTemplate *plan = TheThingFactory->findTemplate(w.name);
		if (!plan)
			continue;
		if ((Int)p->getMoney()->countMoney() < plan->calcCostToBuild(p) + w.spare)
		{
			if (w.minute == 0 || (strcmp(w.name, "UA_Flamingo") == 0 && savesForSuper(ai)))
				return;		// the core of the base: nothing else before it
			continue;
		}
		if (!(strcmp(w.name, "UA_Flamingo") == 0 ? buildSuper(ai) : buildOne(ai, w.name)))
			bot.tried[w.name] = frame + 40 * SECOND;
		return;
	}
}

namespace
{
	/// soldiers, and guns on legs such as the recoilless rifle of North Korea, which is neither infantry nor a vehicle
	Bool onFoot( const ThingTemplate *t )
	{
		return t->isKindOf(KINDOF_INFANTRY) || (!t->isKindOf(KINDOF_VEHICLE) && !t->isKindOf(KINDOF_AIRCRAFT));
	}
}

void UAOtaman::train( AIPlayer& ai )
{
	Player *p = ai.m_player;
	// most = a specialist: so many of him at a time. The trenches are always full of riflemen, so specialists have places of their own,
	// SPECIALISTS for all of them together
	const Int SPECIALISTS = 8;
	struct Kind { const char *name; Real share; Int minute; Int most; };
	static const Kind KINDS[] = {
		{ "Ukraine_T64", 5.0f, 0 }, { "Ukraine_BMP2", 2.5f, 0 }, { "UA_L200Technical", 1.0f, 0 }, { "UA_UgvFlak", 1.3f, 2 },
		{ "KN_DozerB", 0.7f, 6 }, { "KN_Gvozdika", 2.4f, 5 }, { "UkraineHimars", 1.6f, 7 },
		{ "UA_UgvGun", 0.8f, 1 }, { "UA_UgvMine", 0.0f, 0 },
		{ "Ukraine_TroopCrawler", 0.4f, 6 }, { "Ukraine_Radar", 0.0f, 0 },
		{ "Ukraine_Soldier", 3.0f, 0 },
		{ "Ukraine_JavelinMissile", 3.0f, 0 }, { "Ukraine_StingerMissile", 0.8f, 0 }, { "UA_MortarCrew", 0.9f, 4 },
		{ "UA_Medic", 0.9f, 2, 2 }, { "UA_Recon", 0.6f, 3, 2 }, { "UA_FpvPilot", 0.9f, 3, 2 }, { "UA_Sapper", 0.3f, 4, 1 }, { "UA_Sniper", 0.4f, 5, 1 }, { "UA_SSO", 0.5f, 6, 1 },
		{ "AM_Medic", 0.9f, 2, 2 }, { "NT_Medic", 0.9f, 2, 2 }, { "IL_Medic", 0.9f, 2, 2 }, { "CN_Medic", 0.9f, 2, 2 }, { "RF_Medic", 0.9f, 2, 2 }, { "IN_Medic", 0.9f, 2, 2 }, { "KP_Medic", 0.9f, 2, 2 },
	};
	const UnsignedInt frame = TheGameLogic->getFrame();
	std::map<std::string, Int> have;
	std::vector<Object *> shops;
	Int army = 0, inside = 0, foot = 0, specialists = 0, builders = 0, foeAir = 0, factories = 0;
	Bool exportStands = FALSE;
	std::vector<const Object *> men;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isEffectivelyDead())
			continue;
		if (obj->getControllingPlayer() != p)
		{
			if (obj->isKindOf(KINDOF_AIRCRAFT) && obj->isKindOf(KINDOF_CAN_ATTACK) && p->getRelationship(obj->getTeam()) == ENEMIES)
				++foeAir;
			continue;
		}
		if (obj->isKindOf(KINDOF_STRUCTURE))
		{
			exportStands = exportStands || obj->getTemplate()->getName() == "Ukraine_NewsTent";
			if (obj->getProductionUpdateInterface() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !obj->testStatus(OBJECT_STATUS_SOLD))
			{
				shops.push_back(obj);
				if (obj->isKindOf(KINDOF_FS_WARFACTORY))
					++factories;
			}
			continue;
		}
		if (obj->isKindOf(KINDOF_DOZER) && !obj->isKindOf(KINDOF_HARVESTER))
			++builders;
		else if (obj->isKindOf(KINDOF_CAN_ATTACK) && !obj->isKindOf(KINDOF_PORTABLE_STRUCTURE) && !obj->isKindOf(KINDOF_MONEY_HACKER))	// no launchers on top of a tank, no hackers
		{
			++(obj->isContained() ? inside : army);
			Bool special = FALSE;
			for (const Kind& k : KINDS)
				special = special || (k.most > 0 && obj->getTemplate()->getName() == k.name);
			if (special)
				++specialists;
			else if (onFoot(obj->getTemplate()) && !obj->isContained())
				++foot;
			men.push_back(obj);
		}
	}
	const Int cash = (Int)p->getMoney()->countMoney();
	const Int minutes = (Int)(frame / (60 * SECOND));
	Int saving = 0;			// for the next building of the core, once there is a little army
	if (p->getPlayerTemplate() && p->getPlayerTemplate()->getName() == "FactionGLAToxinGeneral" && army + inside >= 6 + 2 * minutes)
		saving = factories == 0 ? 2100 : !exportStands ? 2900 : 0;
	saving = max(saving, army >= 4 ? reserve(ai) : 0);
	const Int footLimit = 10 + minutes / 2;
	// GeneralsX @bugfix UA 25/12/2026 soldiers beyond their own limit do not count. With the trenches full of them the bot never bought
	// another vehicle and sat on its money (North Korea, 88000 dollars in minute 33).
	if (army - max(0, foot - footLimit) >= 50)
		return;
	for (Object *shop : shops)
	{
		ProductionUpdateInterface *pu = shop->getProductionUpdateInterface();
		const CommandSet *set = TheControlBar->findCommandSet(shop->getCommandSetString());
		if (!set || (Int)pu->getProductionCount() >= (cash > 8000 ? 2 : 1))
			continue;
		const ThingTemplate *best = nullptr;
		Real worst = 1e9f;
		for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
		{
			const CommandButton *c = set->getCommandButton(i);
			const ThingTemplate *t = c && c->getCommandType() == GUI_COMMAND_UNIT_BUILD ? c->getThingTemplate() : nullptr;
			if (!t || TheBuildAssistant->canMakeUnit(shop, t) != CANMAKE_OK)
				continue;
			const char *name = t->getName().str();
			if (t->isKindOf(KINDOF_DOZER) && !t->isKindOf(KINDOF_HARVESTER))
			{
				if (builders < 2)
				{
					best = t;
					worst = -1.0f;
					++builders;
					break;
				}
				continue;
			}
			if (!t->isKindOf(KINDOF_CAN_ATTACK) || t->isKindOf(KINDOF_DOZER) || t->isKindOf(KINDOF_HARVESTER) || t->isKindOf(KINDOF_AIRCRAFT))
				continue;
			Real share = t->isKindOf(KINDOF_INFANTRY) ? 1.2f : 1.5f;
			Int minute = 0, most = 0;
			for (const Kind& k : KINDS)
				if (strcmp(k.name, name) == 0)
				{
					share = k.share;
					minute = k.minute;
					most = k.most;
				}
			if (foeAir > 1 && (strcmp(name, "UA_UgvFlak") == 0 || strcmp(name, "Ukraine_StingerMissile") == 0))
				share *= 2.5f;
			if (share <= 0.0f || frame < (UnsignedInt)minute * 60 * SECOND)
				continue;
			if (most > 0 && (specialists >= SPECIALISTS || cash < t->calcCostToBuild(p) + saving))
				continue;			// nobody waits for the money of a sniper
			if (most == 0 && onFoot(t) && foot >= footLimit)
				continue;			// the trenches of the base are full, the money goes to vehicles
			Int now = have[name];		// ordered in this turn; those in the field may be another look of the same unit
			for (const Object *m : men)
				if (m->getTemplate()->isEquivalentTo(t))
					++now;
			if (most > 0 && now >= most)
				continue;
			const Real full = (now + 1) / share;
			if (full < worst)
			{
				worst = full;
				best = t;
			}
		}
		if (!best)
			continue;
		if (worst >= 0.0f && (Int)p->getMoney()->countMoney() < best->calcCostToBuild(p) + saving)
			continue;
		if (pu->queueCreateUnit(best, pu->requestUniqueUnitID()))
		{
			++have[best->getName().str()];
			for (const Kind& k : KINDS)
				if (k.most > 0 && best->getName() == k.name)
				{
					++specialists;
					if (UASelfTest_on())
						fprintf(stderr, "[OTAMAN] player %d orders %s, %d specialists, frame %u\n", p->getPlayerIndex(), k.name, specialists, frame);
				}
		}
	}
}

namespace
{
	/// the superweapon of a building or of a launcher on wheels that is ready to fire now
	SpecialPowerModuleInterface *readySuper( const Object *obj )
	{
		if (!(obj->isKindOf(KINDOF_STRUCTURE) || rollingSuper(obj)) || obj->isContained() || (!obj->isKindOf(KINDOF_FS_SUPERWEAPON) && obj->getTemplate()->getName() != "UA_Flamingo")
			|| obj->isEffectivelyDead() || obj->isDisabled() || obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SOLD))
			return nullptr;
		for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
			if (SpecialPowerModuleInterface *sp = (*m)->getSpecialPower())
				if (sp->isReady() && !sp->isScriptOnly())
					return sp;
		return nullptr;
	}

	/// where it hurts the other side the most and nobody of the own side stands. The base of the enemy is known, so the fog does not matter:
	/// the ordinary choice of the bots looks only at what they see and never found anything.
	/// troops = this one kills an army and only scratches houses: it goes for a crowd, wherever it stands
	Bool superTarget( Int side, Real radius, Bool troops, Coord3D *at )
	{
		struct Mark { Coord3D pos; Real worth; Bool stands; };
		std::vector<Mark> marks;
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			const Int his = UAHud_sideOfObject(obj);
			if (his == 0 || obj->isEffectivelyDead() || obj->isContained() || obj->isKindOf(KINDOF_PROJECTILE) || obj->isKindOf(KINDOF_UNATTACKABLE)
				|| (obj->isKindOf(KINDOF_AIRCRAFT) && obj->isSignificantlyAboveTerrain()) || !obj->getBodyModule() || obj->getBodyModule()->isIndestructible())
				continue;
			Mark m;
			m.pos = *obj->getPosition();
			m.stands = obj->isKindOf(KINDOF_STRUCTURE);
			m.worth = (Real)UASuper_priceSeen(obj);
			if (strncmp(obj->getTemplate()->getName().str(), "UA_Rubizh", 9) == 0)
				m.worth = strcmp(obj->getTemplate()->getName().str(), "UA_RubizhHQ") == 0 ? 6000.0f : 1500.0f;
			else if (obj->isKindOf(KINDOF_COMMANDCENTER) || obj->isKindOf(KINDOF_FS_SUPERWEAPON))
				m.worth *= 0.2f;			// one shot does not bring them down
			if (troops && m.stands)
				m.worth *= 0.25f;
			if (his == side)
				m.worth = -3.0f * max(m.worth, 200.0f);
			marks.push_back(m);
		}
		Real best = 1500.0f;				// nothing worth it: wait
		Bool found = FALSE;
		for (const Mark& c : marks)
		{
			if (c.worth <= 0.0f || c.stands == troops)
				continue;
			Real sum = 0.0f;
			for (const Mark& m : marks)
			{
				const Real away = gap(c.pos, m.pos), reach = m.worth < 0.0f ? radius * 1.4f : radius;
				if (away < reach)
					sum += m.worth * (1.0f - 0.5f * away / reach);
			}
			if (sum > best)
			{
				best = sum;
				*at = c.pos;
				found = TRUE;
			}
		}
		return found;
	}

	UnsignedInt s_superShot[3];				///< when a side fired last: not all of them in one second

	/// every bot of the map, «Отаман» or not, fires what is ready
	void fireSupers( UnsignedInt frame )
	{
		if (frame < 5 * SECOND)
			s_superShot[1] = s_superShot[2] = 0;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			Player *p = obj->getControllingPlayer();
			if (!p || p->getPlayerType() != PLAYER_COMPUTER)
				continue;
			const Int side = UAHud_side(p);
			if (side == 0 || (s_superShot[side] != 0 && frame < s_superShot[side] + 12 * SECOND))
				continue;
			SpecialPowerModuleInterface *super = readySuper(obj);
			if (!super)
				continue;
			const Real radius = max(80.0f, super->getSpecialPowerTemplate()->getRadiusCursorRadius());
			Coord3D at;
			if (!superTarget(side, radius, UASuper_huntsTroops(super->getSpecialPowerTemplate()), &at))
				continue;
			at.z = UABridge_top(at.x, at.y);
			s_superShot[side] = frame;
			super->doSpecialPowerAtLocation(&at, INVALID_ANGLE, COMMAND_FIRED_BY_SCRIPT);
			note(p->getPlayerIndex(), obj->getTemplate()->getName().str(), at.x, at.y);
		}
	}
}

Bool UAOtaman::strikePlace( Int side, Real radius, Coord3D *at ) { return superTarget(side, radius, TRUE, at); }

/// the other bots have their teams from the scripts, and those know nothing of the drone factory: a few robots on top of them
void UAOtaman::robots( AIPlayer& ai, Object *factory )
{
	Player *p = ai.m_player;
	const Int side = UAHud_side(p);
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (leads(ai) || !ourMap() || side == 0 || s_road[side][0].size() < 8)
		return;

	Int guns = 0;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isEffectivelyDead() || obj->getControllingPlayer() != p || obj->getTemplate()->getName() != "UA_UgvGun")
			continue;
		++guns;
		AIUpdateInterface *mind = obj->getAIUpdateInterface();
		if (!mind || !mind->isIdle())
			continue;
		// one short piece of the road after the other: a single long way costs too much at once
		const Int lane = laneFor(side, obj->getID());
		const std::vector<Coord3D>& road = s_road[side][lane];
		const Int step = stepAt(road, *obj->getPosition(), nullptr);
		if (step + 1 >= (Int)road.size())
			continue;
		const Coord3D to = place(side, lane, step + 1, obj->getID());
		mind->aiAttackMoveToPosition(&to, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
	}

	const Int most = ai.getAIDifficulty() == DIFFICULTY_EASY ? 1 : ai.getAIDifficulty() == DIFFICULTY_NORMAL ? 2 : 3;
	const UnsignedInt turn = frame / (5 * SECOND);			// this is asked every 5 seconds, bought at most every 45
	if (frame < 3 * 60 * SECOND || turn % 9 != (UnsignedInt)p->getPlayerIndex() % 9 || guns >= most)
		return;
	ProductionUpdateInterface *shop = factory->getProductionUpdateInterface();
	const ThingTemplate *plan = TheThingFactory->findTemplate("UA_UgvGun");
	if (!shop || shop->firstProduction() || !plan || TheBuildAssistant->canMakeUnit(factory, plan) != CANMAKE_OK)
		return;
	const Int cost = plan->calcCostToBuild(p);
	if ((Int)p->getMoney()->countMoney() < cost + 1000 || !maySpend(ai, cost))
		return;
	if (shop->queueCreateUnit(plan, shop->requestUniqueUnitID()))
		note(p->getPlayerIndex(), plan->getName().str(), (Real)guns, 0.0f);
}

/// a bot that follows its scripts (not an Otaman, see train): a few specialists beside the teams of the scripts, the other armies have only their medics; sent as far as the middle
/// of a road; the sniper and the sapper look for their places themselves (UASpecOps.cpp)
void UAOtaman::specialists( AIPlayer& ai )
{
	struct Wish { const char *name; UnsignedInt minute; Int most; };
	static const Wish WISHES[] = { { "UA_Medic", 2, 2 }, { "UA_Recon", 3, 2 }, { "UA_FpvPilot", 4, 1 }, { "UA_Sapper", 5, 1 }, { "UA_SSO", 6, 1 }, { "UA_Sniper", 7, 1 },
		{ "AM_Medic", 2, 2 }, { "NT_Medic", 2, 2 }, { "IL_Medic", 2, 2 }, { "CN_Medic", 2, 2 }, { "RF_Medic", 2, 2 }, { "IN_Medic", 2, 2 }, { "KP_Medic", 2, 2 } };
	Player *p = ai.m_player;
	const Int side = UAHud_side(p);
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (leads(ai) || !ourMap() || side == 0 || s_road[side][0].size() < 8)
		return;

	Int have[ARRAY_SIZE(WISHES)] = {}, all = 0;
	std::vector<Object *> shops;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() != p || obj->isEffectivelyDead())
			continue;
		if (obj->isKindOf(KINDOF_STRUCTURE))
		{
			if (obj->getProductionUpdateInterface() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !obj->testStatus(OBJECT_STATUS_SOLD))
				shops.push_back(obj);
			continue;
		}
		for (Int i = 0; i < (Int)ARRAY_SIZE(WISHES); ++i)
		{
			if (obj->getTemplate()->getName() != WISHES[i].name)
				continue;
			++have[i];
			++all;
			AIUpdateInterface *mind = obj->getAIUpdateInterface();
			if (!mind || !mind->isIdle() || obj->isContained() || UASpecOps_covered(obj) || UACrew_busy(obj->getID()))
				continue;
			const Int lane = laneFor(side, obj->getID());
			const std::vector<Coord3D>& road = s_road[side][lane];
			const Int step = stepAt(road, *obj->getPosition(), nullptr);
			if (step + 1 >= (Int)road.size() / 2)
				continue;
			const Coord3D to = place(side, lane, step + 1, obj->getID());
			mind->aiAttackMoveToPosition(&to, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		}
	}

	const Int most = ai.getAIDifficulty() == DIFFICULTY_EASY ? 2 : ai.getAIDifficulty() == DIFFICULTY_NORMAL ? 3 : 4;
	const UnsignedInt turn = frame / (5 * SECOND);			// this is asked every 5 seconds, bought at most every 45
	if (turn % 9 != (UnsignedInt)(p->getPlayerIndex() + 4) % 9 || all >= most)
		return;
	const Int first = (Int)(turn / 9 % ARRAY_SIZE(WISHES));		// each time another one has the first word, or the last ones would never come
	for (Int k = 0; k < (Int)ARRAY_SIZE(WISHES); ++k)
	{
		const Int i = (first + k) % (Int)ARRAY_SIZE(WISHES);
		const ThingTemplate *plan = TheThingFactory->findTemplate(WISHES[i].name, FALSE);
		if (!plan || have[i] >= WISHES[i].most || frame < WISHES[i].minute * 60 * SECOND)
			continue;
		const Int cost = plan->calcCostToBuild(p);
		if ((Int)p->getMoney()->countMoney() < cost + 300 || !maySpend(ai, cost))
			continue;
		for (Object *shop : shops)		// also a busy one: the soldiers of the scripts would never leave it a free moment
		{
			ProductionUpdateInterface *line = shop->getProductionUpdateInterface();
			if (line->getProductionCount() > 2 || TheBuildAssistant->canMakeUnit(shop, plan) != CANMAKE_OK)
				continue;
			if (line->queueCreateUnit(plan, line->requestUniqueUnitID()))
			{
				if (UASelfTest_on())
					fprintf(stderr, "[OTAMAN] player %d by scripts orders %s, has %d specialists, frame %u\n", p->getPlayerIndex(), WISHES[i].name, all, frame);
				return;
			}
		}
	}
}

/// every bot with a drone factory: one lorry with hidden drones in four minutes, UASuper.cpp drives it
namespace
{
	/// a drone of an army on Rubizh: where it is made, from which minute one and from which more, how many, what money must stay
	struct DroneWish { const char *name, *shop; UnsignedInt from, more; Int few, many, left; Bool runway; };
	/// in the order in which a bot wants them
	const DroneWish CHINA_DRONES[] = {
		{ "CN_RobotWolf", "ChinaBarracks", 2, 12, 2, 3, 1200, FALSE },
		{ "CN_Blowfish", "ChinaAirfield", 6, 15, 2, 3, 1800, FALSE },
		{ "CN_WingLoong", "ChinaAirfield", 9, 18, 1, 2, 2500, TRUE },
		{ "CN_GJ11", "ChinaAirfield", 14, 14, 1, 1, 3000, TRUE },
		{ "CN_JiuTian", "ChinaAirfield", 18, 18, 1, 1, 4000, TRUE },
	};
	enum { WOLF, BLOWFISH, LOONG, SHARP, JIUTIAN, CHINA_KINDS };
	const DroneWish USA_DRONES[] = {
		{ "AM_Marker", "AmericaAirfield", 6, 15, 1, 2, 1800, FALSE },
		{ "AM_SupplyDrone", "AmericaSupplyCenter", 7, 15, 1, 2, 2000, FALSE },
		{ "AM_Reaper", "AmericaAirfield", 10, 18, 1, 2, 3000, TRUE },
		{ "AM_Fury", "AmericaAirfield", 8, 16, 1, 2, 2500, TRUE },
	};
	enum { MARKER, LIFTER, REAPER, FURY, USA_KINDS };
	const DroneWish RUSSIA_DRONES[] = {
		{ "RF_Orlan", "RU_Airfield", 5, 14, 1, 2, 1500, FALSE },
		{ "RF_Lancet", "RU_MissileFactory", 7, 15, 2, 3, 2000, FALSE },
		{ "RF_Uran", "RU_TankWarehouse", 9, 14, 1, 2, 2500, FALSE },
		{ "RF_FpvCrew", "RU_Barracks", 4, 10, 1, 2, 1200, FALSE },
		{ "RF_GeranTruck", "RU_MissileFactory", 8, 16, 1, 2, 2200, FALSE },
		{ "RUAtomLauncher", "RU_MissileFactory", 13, 13, 1, 1, 1500, FALSE },			// the superweapon, a vehicle here; fireSupers() uses it
	};
	enum { ORLAN, LANCET, URAN, CREW, GERAN, ORESHNIK, RUSSIA_KINDS };
	const DroneWish IRAN_DRONES[] = {
		{ "IN_ShahedTruck", "BaathIraqwarfactory", 6, 12, 1, 3, 1200, FALSE },
		{ "IN_Ababil", "BaathIraqairfield", 5, 12, 3, 6, 1500, FALSE },
		{ "IN_Mohajer", "BaathIraqairfield", 8, 14, 1, 2, 2000, TRUE },
		{ "IN_FpvCrew", "BaathIraqBarracks", 4, 10, 1, 2, 1000, FALSE },
		{ "IN_Decoy", "BaathIraqwarfactory", 2, 6, 1, 3, 600, FALSE },			// UASuper.cpp puts them before the base
	};
	enum { TRUCK, ABABIL, MOHAJER, IRAN_CREW, IN_DECOY, IRAN_KINDS };
	const DroneWish ISRAEL_DRONES[] = {
		{ "IL_Jaguar", "SupW_AmericaWarFactory", 5, 10, 1, 2, 1200, FALSE },
		{ "IL_Rooster", "SupW_AmericaAirfield", 5, 5, 1, 1, 1000, FALSE },
		{ "IL_Harop", "SupW_AmericaAirfield", 7, 12, 1, 2, 1800, FALSE },
		{ "IL_Hermes", "SupW_AmericaAirfield", 9, 15, 1, 2, 2500, TRUE },
	};
	enum { JAGUAR, ROOSTER, HAROP, HERMES, ISRAEL_KINDS };
	const DroneWish NATO_DRONES[] = {
		{ "NT_Hornet", "AirF_AmericaBarracks", 3, 3, 1, 1, 800, FALSE },
		{ "NT_Link", "AirF_AmericaAirfield", 7, 7, 1, 1, 1500, FALSE },
		{ "NT_Vector", "AirF_AmericaAirfield", 8, 13, 1, 2, 1800, FALSE },
	};
	enum { HORNET, LINK, VECTOR, NATO_KINDS };
	const DroneWish KOREA_DRONES[] = {
		{ "KP_Paju", "NorthKorea_Airfield", 5, 10, 1, 2, 800, FALSE },
		{ "KP_Saetbyol", "NorthKorea_Airfield", 7, 13, 1, 3, 1500, TRUE },
		{ "KP_Target", "NorthKorea_Airfield", 7, 7, 2, 2, 1500, FALSE },
		{ "NKpAtomLauncher", "NorthKorea_WarFactory", 13, 13, 1, 1, 1500, FALSE },
	};
	enum { PAJU, SAETBYOL, DECOY, HWASONG, KOREA_KINDS };
	enum { MOST_KINDS = 6 };			///< room in Hangar; a longer list writes over the memory behind it
	static_assert((Int)CHINA_KINDS <= (Int)MOST_KINDS && (Int)USA_KINDS <= (Int)MOST_KINDS && (Int)RUSSIA_KINDS <= (Int)MOST_KINDS && (Int)IRAN_KINDS <= (Int)MOST_KINDS && (Int)ISRAEL_KINDS <= (Int)MOST_KINDS && (Int)NATO_KINDS <= (Int)MOST_KINDS && (Int)KOREA_KINDS <= (Int)MOST_KINDS, "raise MOST_KINDS");
	const Int RUNWAY_DRONES = 2;		///< for each airfield: the other places are for the jets

	Bool shootsAircraft( const Object *obj )
	{
		for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
			if (const Weapon *w = obj->getWeaponInWeaponSlot((WeaponSlotType)i))
				if (w->getAntiMask() & WEAPON_ANTI_AIRBORNE_VEHICLE)
					return TRUE;
		return FALSE;
	}

	/// stands on its place with every missile
	Bool loaded( const Object *jet )
	{
		const Weapon *w = jet->getWeaponInWeaponSlot(PRIMARY_WEAPON);
		return w && !jet->isSignificantlyAboveTerrain() && w->getRemainingAmmo() >= (UnsignedInt)w->getClipSize();
	}

	/// the drones, finished shops and airfields of one bot
	struct Hangar
	{
		const ThingTemplate *plans[MOST_KINDS];
		Int have[MOST_KINDS], runway, fields;
		std::vector<Object *> shops;
		std::vector<std::pair<Int, Object *>> drones;		///< kind, object
	};

	/// FALSE = this build of the mod has no such drones
	Bool lookInHangar( Player *p, const DroneWish *list, Int kinds, const char *field, Hangar& h )
	{
		h = Hangar();
		Bool any = FALSE;
		for (Int k = 0; k < kinds; ++k)
			any = (h.plans[k] = TheThingFactory->findTemplate(list[k].name, FALSE)) != nullptr || any;
		if (!any)
			return FALSE;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getControllingPlayer() != p || obj->isEffectivelyDead())
				continue;
			const AsciiString& name = obj->getTemplate()->getName();
			if (obj->isKindOf(KINDOF_STRUCTURE))
			{
				Bool shop = FALSE;
				for (Int k = 0; k < kinds; ++k)
					shop = shop || name == list[k].shop;
				if (shop && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !obj->testStatus(OBJECT_STATUS_SOLD))
				{
					h.shops.push_back(obj);
					h.fields += name == field;
				}
				continue;
			}
			for (Int k = 0; k < kinds; ++k)
				if (name == list[k].name)
				{
					++h.have[k];
					h.runway += list[k].runway;
					h.drones.push_back(std::make_pair(k, obj));
				}
		}
		return TRUE;
	}

	/// one purchase in 30 seconds, the first on the list that is missing and can be paid
	void buyDrone( AIPlayer& ai, Player *p, const DroneWish *list, Int kinds, const Hangar& h, Int never, Int places = RUNWAY_DRONES )
	{
		const UnsignedInt frame = TheGameLogic->getFrame(), minute = frame / (60 * SECOND), me = p->getPlayerIndex();
		if (frame / (5 * SECOND) % 6 != me % 6)
			return;
		for (Int k = 0; k < kinds; ++k)
		{
			const DroneWish& d = list[k];
			Int most = minute >= d.more ? d.many : d.few;
			if (ai.getAIDifficulty() == DIFFICULTY_EASY)
				most = 1;
			if (k == never || !h.plans[k] || minute < d.from || h.have[k] >= most || (d.runway && h.runway >= places * h.fields))
				continue;
			const Int cost = h.plans[k]->calcCostToBuild(p);
			if ((Int)p->getMoney()->countMoney() < cost + d.left || !UAOtaman::maySpend(ai, cost))
				continue;
			for (Object *shop : h.shops)
			{
				ProductionUpdateInterface *line = shop->getProductionUpdateInterface();
				if (shop->getTemplate()->getName() != d.shop || !line || line->firstProduction() || TheBuildAssistant->canMakeUnit(shop, h.plans[k]) != CANMAKE_OK)
					continue;
				if (line->queueCreateUnit(h.plans[k], line->requestUniqueUnitID()))
					note(me, d.name, (Real)h.have[k], (Real)h.runway);
				return;
			}
		}
	}

	/// what a drone of the runway should attack now, or nothing
	Object *chinaTarget( Player *p, Int side, Int kind, const Object *jet )
	{
		const Int me = p->getPlayerIndex(), foe = 3 - side;
		Object *best = nullptr;
		Real most = 0.0f;
		if (kind == LOONG)			// the nearest vehicle or trench that the bot sees
		{
			for (const Seen& s : s_seen)
				if (s.side == foe && (s.fort || s.obj->isKindOf(KINDOF_VEHICLE)) && !s.obj->isKindOf(KINDOF_AIRCRAFT) && knows(s, me))
				{
					const Real v = 1.0f / (1.0f + gap(s.at, *jet->getPosition()));
					if (v > most)
					{
						most = v;
						best = s.obj;
					}
				}
			return best;
		}
		if (kind == JIUTIAN)			// the thickest crowd
		{
			for (const Seen& s : s_seen)
			{
				if (s.side != foe || s.fort || s.obj->isKindOf(KINDOF_AIRCRAFT) || !knows(s, me))
					continue;
				Int n = 0;
				for (const Seen& o : s_seen)
					if (o.side == foe && !o.fort && !o.obj->isKindOf(KINDOF_AIRCRAFT) && gap(o.at, s.at) < 80.0f)
						++n;
				if (n >= 4 && (Real)n > most)
				{
					most = (Real)n;
					best = s.obj;
				}
			}
			return best;
		}
		// a dear building without any gun against aircraft near it
		std::vector<Coord3D> flak;
		for (const Seen& s : s_seen)
			if (s.side == foe && knows(s, me) && shootsAircraft(s.obj))
				flak.push_back(s.at);
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			Player *owner = obj->getControllingPlayer();
			if (!obj->isKindOf(KINDOF_STRUCTURE) || obj->isEffectivelyDead() || !owner || UAHud_side(owner) != foe || obj->isKindOf(KINDOF_UNATTACKABLE)
				|| obj->isKindOf(KINDOF_COMMANDCENTER) || obj->getShroudedStatus(me) > OBJECTSHROUD_FOGGED || !obj->getBodyModule() || obj->getBodyModule()->isIndestructible())
				continue;
			const Real v = (Real)obj->getTemplate()->calcCostToBuild(owner);
			if (v <= most || shootsAircraft(obj))
				continue;
			Bool guarded = FALSE;
			for (const Coord3D& f : flak)
				guarded = guarded || gap(f, *obj->getPosition()) < 250.0f;
			if (!guarded)
			{
				most = v;
				best = obj;
			}
		}
		return best;
	}
}

/// bots of China buy the drones of this map and lead them. The map alone gives the buttons, so elsewhere nothing can be bought
void UAOtaman::chinaDrones( AIPlayer& ai )
{
	Player *p = ai.m_player;
	const Int side = UAHud_side(p);
	if (!ourMap() || side == 0 || s_road[side][0].size() < 8 || !p->getPlayerTemplate() || p->getPlayerTemplate()->getName() != "FactionChina")
		return;
	Hangar h;
	if (!lookInHangar(p, CHINA_DRONES, CHINA_KINDS, "ChinaAirfield", h))
		return;
	lookAround();

	const UnsignedInt turn = TheGameLogic->getFrame() / (5 * SECOND), me = p->getPlayerIndex();
	for (const auto& d : h.drones)
	{
		const Int kind = d.first;
		Object *obj = d.second;
		AIUpdateInterface *mind = obj->getAIUpdateInterface();
		if (!mind)
			continue;
		if (CHINA_DRONES[kind].runway)
		{
			const UnsignedInt every = kind == LOONG ? 12 : kind == SHARP ? 18 : 24;		// in turns of 5 seconds
			if ((turn + (UnsignedInt)obj->getID()) % every != 0 || !loaded(obj))
				continue;
			if (Object *target = chinaTarget(p, side, kind, obj))
			{
				mind->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
				note(me, CHINA_DRONES[kind].name, target->getPosition()->x, target->getPosition()->y);
			}
			continue;
		}
		if (kind == WOLF && leads(ai))
			continue;									// goes with the group of the leading bot
		const std::vector<Coord3D>& road = s_road[side][laneFor(side, obj->getID())];
		const Int lane = laneFor(side, obj->getID()), step = stepAt(road, *obj->getPosition(), nullptr);
		if (kind == BLOWFISH && hurt(obj) < 0.4f)
		{
			if (step > 1)
			{
				const Coord3D back = place(side, lane, 0, obj->getID());
				mind->aiMoveToPosition(&back, CMD_FROM_AI);
			}
			continue;
		}
		if (!mind->isIdle())
			continue;
		Int to = step + 1;
		if (kind == BLOWFISH)			// stays behind the foremost soldier of the wave
		{
			Int head = 0;
			for (const Seen& s : s_seen)
				if (s.creep && s.side == side && s.lane == westLane(side, lane))
					head = max(head, ownStep(side, lane, s));
			to = min(to, head - 1);
		}
		if (to <= step || to >= (Int)road.size())
			continue;
		const Coord3D at = place(side, lane, to, obj->getID());
		mind->aiAttackMoveToPosition(&at, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
	}

	buyDrone(ai, p, CHINA_DRONES, CHINA_KINDS, h, -1);
}

namespace
{
	/// the road and the place on it where the soldiers and vehicles of this side are strongest; FALSE = nobody is out
	Bool strongestGroup( Int side, Int& lane, Int& head )
	{
		Real worth[LANES] = {};
		Int front[LANES] = {};
		for (const Seen& s : s_seen)
			for (Int l = 0; l < LANES; ++l)
				if (s.man && s.side == side && !s.obj->isKindOf(KINDOF_AIRCRAFT) && s.lane == westLane(side, l) && ownStep(side, l, s) > 1)
				{
					worth[l] += s.power;
					front[l] = max(front[l], ownStep(side, l, s));
				}
		lane = 0;
		for (Int l = 1; l < LANES; ++l)
			if (worth[l] > worth[lane])
				lane = l;
		head = front[lane];
		return worth[lane] > 0.0f;
	}

	/// the dearest vehicle or trench of the enemy that the bot sees. free = none that has a gun against aircraft near it
	Object *dearest( Int side, Int me, const Coord3D& from, Real reach, Bool free )
	{
		Object *best = nullptr;
		Real most = 0.0f;
		for (const Seen& s : s_seen)
		{
			if (s.side != 3 - side || s.obj->isKindOf(KINDOF_AIRCRAFT) || (!s.fort && !s.obj->isKindOf(KINDOF_VEHICLE)) || (free && s.fort)
				|| s.power <= most || gap(s.at, from) > reach || !knows(s, me))
				continue;
			Bool guarded = FALSE;
			if (free)
				for (const Seen& o : s_seen)
					guarded = guarded || (o.side == 3 - side && gap(o.at, s.at) < 250.0f && shootsAircraft(o.obj) && knows(o, me));
			if (!guarded)
			{
				most = s.power;
				best = s.obj;
			}
		}
		return best;
	}
}

/// bots of the USA: one drone marks targets for the strongest group, one carries crates, Reaper and wingman start from the airfield
void UAOtaman::usaDrones( AIPlayer& ai )
{
	Player *p = ai.m_player;
	const Int side = UAHud_side(p);
	if (!ourMap() || side == 0 || s_road[side][0].size() < 8 || !p->getPlayerTemplate() || p->getPlayerTemplate()->getName() != "FactionAmerica")
		return;
	Hangar h;
	if (!lookInHangar(p, USA_DRONES, USA_KINDS, "AmericaAirfield", h))
		return;
	lookAround();

	const UnsignedInt turn = TheGameLogic->getFrame() / (5 * SECOND), me = p->getPlayerIndex();
	Int lane = 0, head = 0;
	const Bool out = strongestGroup(side, lane, head);
	const Coord3D gate = place(side, lane, 0, INVALID_ID), front = place(side, lane, head, INVALID_ID);
	for (const auto& d : h.drones)
	{
		const Int kind = d.first;
		Object *obj = d.second, *target = nullptr;
		AIUpdateInterface *mind = obj->getAIUpdateInterface();
		if (!mind)
			continue;
		if (kind == REAPER || kind == FURY)
		{
			if (!loaded(obj) || (kind == REAPER && (turn + (UnsignedInt)obj->getID()) % 12 != 0))		// the Reaper once a minute
				continue;
			if (kind == REAPER)
			{
				target = dearest(side, me, *obj->getPosition(), 1e9f, TRUE);
				if (!target)
					target = chinaTarget(p, side, SHARP, obj);			// a dear building without cover
			}
			else
			{
				Real most = 700.0f;					// aircraft near the base or the group
				for (const Seen& s : s_seen)
					if (s.side == 3 - side && s.obj->isKindOf(KINDOF_AIRCRAFT) && s.obj->isAirborneTarget() && knows(s, me))
					{
						const Real away = out ? min(gap(s.at, gate), gap(s.at, front)) : gap(s.at, gate);
						if (away < most)
						{
							most = away;
							target = s.obj;
						}
					}
			}
			if (target)
			{
				mind->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
				note(me, USA_DRONES[kind].name, target->getPosition()->x, target->getPosition()->y);
			}
			continue;
		}
		if (kind == LIFTER)			// carries crates by itself
			continue;
		const Coord3D post = place(side, lane, out && hurt(obj) >= 0.4f ? max(0, head - 1) : 0, obj->getID());
		if (gap(*obj->getPosition(), post) > 150.0f)
			mind->aiMoveToPosition(&post, CMD_FROM_AI);
		else if (kind == MARKER && !mind->isAttacking() && (target = dearest(side, me, *obj->getPosition(), 280.0f, FALSE)) != nullptr)
			mind->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
	}

	Bool wings = FALSE;				// is there anything for the wingman
	for (Object *obj = TheGameLogic->getFirstObject(); obj && !wings; obj = obj->getNextObject())
	{
		Player *owner = obj->getControllingPlayer();
		wings = owner && UAHud_side(owner) == 3 - side && !obj->isEffectivelyDead() && obj->isKindOf(KINDOF_FS_AIRFIELD);
	}
	buyDrone(ai, p, USA_DRONES, USA_KINDS, h, wings ? -1 : (Int)FURY);
}

namespace
{
	/// the guns of Russia that shoot faster at what the Orlan marks
	Bool russianGun( const Object *obj )
	{
		static const char *const names[] = { "RU_Smerch", "RU_Burantino", "RU_Gvozdika", "RU_GradRocketLauncher" };
		for (const char *name : names)
			if (obj->getTemplate()->getName() == name)
				return TRUE;
		return FALSE;
	}

	/// one piece of the road after the other, not farther than this place
	void follow( Int side, Int lane, Int last, Object *obj )
	{
		AIUpdateInterface *mind = obj->getAIUpdateInterface();
		const Int step = stepAt(s_road[side][lane], *obj->getPosition(), nullptr), to = min(step + 1, last);
		if (!mind->isIdle() || to <= step)
			return;
		const Coord3D at = place(side, lane, to, obj->getID());
		mind->aiAttackMoveToPosition(&at, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
	}

	/// what a Lancet, an Ababil or a Harop should hit: a dear vehicle, guns and those that shoot aircraft first. It dies with the strike, so nothing cheap
	Object *lancetTarget( Int side, Int me, const Coord3D& from, Real reach, Int least )
	{
		Object *best = nullptr;
		Real most = 0.0f;
		for (const Seen& s : s_seen)
		{
			if (s.side != 3 - side || s.fort || s.creep || !s.obj->isKindOf(KINDOF_VEHICLE) || s.obj->isKindOf(KINDOF_AIRCRAFT) || gap(s.at, from) > reach || !knows(s, me))
				continue;
			const Int cost = UASuper_priceSeen(s.obj);
			if (cost < least)
				continue;
			const Weapon *w = s.obj->getWeaponInWeaponSlot(PRIMARY_WEAPON);
			const Bool longArm = w && w->getAttackRange(s.obj) > 250.0f;
			const Real worth = (Real)cost * (longArm || shootsAircraft(s.obj) ? 2.0f : 1.0f);
			if (worth > most)
			{
				most = worth;
				best = s.obj;
			}
		}
		return best;
	}
}

namespace
{
	const Real SHAHED_NEAREST = 190.0f, SHAHED_REACH = 580.0f;		///< a little inside the range of the truck
	const Real GERAN_NEAREST = 210.0f, GERAN_REACH = 500.0f;		///< the launcher of Russia, see tools/dronefactory/geran_step.py
	const Int SHAHEDS = 5, GERANS = 3;

	/// where the trucks fire: the dearest building or trench of the enemy in reach, else three enemies that stand close together. The own side is not near
	Bool shahedTarget( Int side, Int me, const Coord3D& from, Coord3D *at, Real nearest = SHAHED_NEAREST, Real reach = SHAHED_REACH )
	{
		struct Goal { Coord3D pos; Real worth; };
		std::vector<Goal> goals;
		const Int foe = 3 - side;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			Player *owner = obj->getControllingPlayer();
			if (!owner || !obj->isKindOf(KINDOF_STRUCTURE) || obj->isEffectivelyDead() || UAHud_sideOfObject(obj) != foe || obj->isKindOf(KINDOF_UNATTACKABLE)
				|| obj->getShroudedStatus(me) > OBJECTSHROUD_FOGGED || !obj->getBodyModule() || obj->getBodyModule()->isIndestructible())
				continue;
			const Goal g = { *obj->getPosition(), max(500.0f, (Real)obj->getTemplate()->calcCostToBuild(owner)) + 1000.0f };
			goals.push_back(g);
		}
		for (const Seen& s : s_seen)
		{
			if (s.side != foe || s.fort || s.obj->isKindOf(KINDOF_AIRCRAFT) || !knows(s, me) || !s.obj->getAIUpdateInterface() || s.obj->getAIUpdateInterface()->isMoving())
				continue;
			Int n = 0;
			for (const Seen& o : s_seen)
				if (o.side == foe && !o.fort && !o.obj->isKindOf(KINDOF_AIRCRAFT) && o.obj->getAIUpdateInterface() && !o.obj->getAIUpdateInterface()->isMoving() && gap(o.at, s.at) < 45.0f)
					++n;
			const Goal g = { s.at, 100.0f * (Real)n };
			if (n >= 3)
				goals.push_back(g);
		}
		Real most = 0.0f;
		for (const Goal& g : goals)
		{
			const Real away = gap(g.pos, from);
			if (g.worth <= most || away < nearest || away > reach)
				continue;
			Bool ours = FALSE;
			for (const Seen& s : s_seen)
				ours = ours || (s.side == side && gap(s.at, g.pos) < 80.0f);
			if (ours)
				continue;
			most = g.worth;
			*at = g.pos;
		}
		return most > 0.0f;
	}
}

/// bots of Russia: the Orlan marks what the artillery shoots at, Lancets wait behind the strongest group for dear vehicles, robots and crews go with it
void UAOtaman::russiaDrones( AIPlayer& ai )
{
	Player *p = ai.m_player;
	const Int side = UAHud_side(p);
	if (!ourMap() || side == 0 || s_road[side][0].size() < 8 || !p->getPlayerTemplate() || p->getPlayerTemplate()->getName() != "FactionChinaTankGeneral")
		return;
	Hangar h;
	if (!lookInHangar(p, RUSSIA_DRONES, RUSSIA_KINDS, "RU_Airfield", h))
		return;
	lookAround();

	const Int me = p->getPlayerIndex();
	Int lane = 0, head = 0;
	const Bool out = strongestGroup(side, lane, head);
	const Coord3D front = place(side, lane, head, INVALID_ID);
	Object *gun = nullptr;				// the own artillery piece nearest to the front, one that shoots before all others
	Bool fires = FALSE;
	for (const Seen& s : s_seen)
	{
		if (s.obj->getControllingPlayer() != p || !russianGun(s.obj) || !s.obj->getAIUpdateInterface())
			continue;
		const Bool busy = s.obj->getAIUpdateInterface()->getCurrentVictim() != nullptr;
		if (!gun || (busy && !fires) || (busy == fires && gap(s.at, front) < gap(*gun->getPosition(), front)))
		{
			gun = s.obj;
			fires = busy;
		}
	}

	for (const auto& d : h.drones)
	{
		const Int kind = d.first;
		Object *obj = d.second, *target = nullptr;
		AIUpdateInterface *mind = obj->getAIUpdateInterface();
		if (!mind || kind == ORESHNIK)
			continue;
		if (kind == URAN || kind == CREW)
		{
			if (!leads(ai) && out)				// else it goes with the group of the leading bot
				follow(side, lane, head - (kind == URAN ? 1 : 2), obj);
			continue;
		}
		if (kind == GERAN)					// three groups behind the front, shoots by itself as soon as it is loaded
		{
			if (mind->isAttacking() || mind->isMoving())
				continue;
			Coord3D goal;
			const Coord3D stand = place(side, lane, out ? max(0, head - 3) : 0, obj->getID());
			if (loaded(obj) && shahedTarget(side, me, *obj->getPosition(), &goal, GERAN_NEAREST, GERAN_REACH))
			{
				note(me, RUSSIA_DRONES[kind].name, goal.x, goal.y);
				mind->aiAttackPosition(&goal, GERANS, CMD_FROM_AI);
			}
			else if (gap(*obj->getPosition(), stand) > 150.0f)
				mind->aiMoveToPosition(&stand, CMD_FROM_AI);
			continue;
		}
		const Bool well = hurt(obj) >= 0.4f;
		Coord3D post = place(side, lane, out && well ? max(0, head - 1) : 0, obj->getID());
		if (kind == LANCET)
		{
			if (mind->isAttacking())
				continue;
			target = lancetTarget(side, me, *obj->getPosition(), 400.0f, 600);
			if (target)
				note(me, RUSSIA_DRONES[kind].name, target->getPosition()->x, target->getPosition()->y);
		}
		else if (well)
		{
			if (gun)						// 60 before the gun
			{
				post = *gun->getPosition();
				const Real away = gap(post, front);
				if (away > 60.0f)
				{
					post.x += (front.x - post.x) * 60.0f / away;
					post.y += (front.y - post.y) * 60.0f / away;
				}
				target = gun->getAIUpdateInterface()->getCurrentVictim();
				if (target && (gap(*target->getPosition(), *obj->getPosition()) > 400.0f || target->isEffectivelyDead()))
					target = nullptr;
			}
			if (!target)
				target = dearest(side, me, *obj->getPosition(), 260.0f, FALSE);
			if (target && target == mind->getCurrentVictim())
				continue;
		}
		if (target)
			mind->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		else if (gap(*obj->getPosition(), post) > 150.0f)
			mind->aiMoveToPosition(&post, CMD_FROM_AI);
	}

	buyDrone(ai, p, RUSSIA_DRONES, RUSSIA_KINDS, h, -1);
}

/// bots of Iran: the trucks stand behind the strongest group and fire together, Ababils wait there for vehicles, the Mohajer starts from the airfield
void UAOtaman::iranDrones( AIPlayer& ai )
{
	Player *p = ai.m_player;
	const Int side = UAHud_side(p);
	if (!ourMap() || side == 0 || s_road[side][0].size() < 8 || !p->getPlayerTemplate() || p->getPlayerTemplate()->getName() != "FactionGLADemolitionGeneral")
		return;
	Hangar h;
	if (!lookInHangar(p, IRAN_DRONES, IRAN_KINDS, "BaathIraqairfield", h))
		return;
	lookAround();

	const Int me = p->getPlayerIndex();
	const UnsignedInt turn = TheGameLogic->getFrame() / (5 * SECOND);
	Int lane = 0, head = 0;
	const Bool out = strongestGroup(side, lane, head);
	const Coord3D front = place(side, lane, head, INVALID_ID);
	Int behind = out ? head : 0;				// the place of the trucks: at least 150 behind the front
	while (behind > 0 && gap(place(side, lane, behind, INVALID_ID), front) < 150.0f)
		--behind;

	std::vector<Object *> trucks;
	Bool ready = TRUE;
	for (const auto& d : h.drones)
	{
		const Int kind = d.first;
		Object *obj = d.second, *target = nullptr;
		AIUpdateInterface *mind = obj->getAIUpdateInterface();
		if (!mind)
			continue;
		if (kind == TRUCK)
		{
			trucks.push_back(obj);
			ready = ready && loaded(obj) && !mind->isAttacking();
			continue;
		}
		if (kind == IN_DECOY)
			continue;
		if (kind == IRAN_CREW)
		{
			if (!leads(ai) && out)
				follow(side, lane, head - 2, obj);
			continue;
		}
		if (kind == MOHAJER)
		{
			if (loaded(obj) && (turn + (UnsignedInt)obj->getID()) % 6 == 0)
				target = dearest(side, me, *obj->getPosition(), 1e9f, TRUE);
		}
		else if (!mind->isAttacking())
		{
			target = lancetTarget(side, me, *obj->getPosition(), 400.0f, 500);
			const Coord3D post = place(side, lane, out ? max(0, head - 1) : 0, obj->getID());
			if (!target && gap(*obj->getPosition(), post) > 150.0f)
				mind->aiMoveToPosition(&post, CMD_FROM_AI);
		}
		if (target)
		{
			mind->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			note(me, IRAN_DRONES[kind].name, target->getPosition()->x, target->getPosition()->y);
		}
	}

	Coord3D goal;
	const Bool strike = ready && !trucks.empty() && shahedTarget(side, me, *trucks[0]->getPosition(), &goal);
	if (strike)
		note(me, IRAN_DRONES[TRUCK].name, goal.x, goal.y);
	for (Object *truck : trucks)
	{
		AIUpdateInterface *mind = truck->getAIUpdateInterface();
		const Real away = strike ? gap(*truck->getPosition(), goal) : 0.0f;
		if (strike && away > SHAHED_NEAREST && away < SHAHED_REACH)
		{
			mind->aiAttackPosition(&goal, SHAHEDS, CMD_FROM_AI);
			continue;
		}
		const Coord3D post = place(side, lane, behind, truck->getID());
		if (!mind->isAttacking() && !mind->isMoving() && gap(*truck->getPosition(), post) > 150.0f)
			mind->aiMoveToPosition(&post, CMD_FROM_AI);
	}

	buyDrone(ai, p, IRAN_DRONES, IRAN_KINDS, h, -1);
}

/// bots of Israel: the Jaguar covers the strongest group against missiles, the Rooster looks for hidden enemies there, Harop and Hermes strike
void UAOtaman::israelDrones( AIPlayer& ai )
{
	Player *p = ai.m_player;
	const Int side = UAHud_side(p);
	if (!ourMap() || side == 0 || s_road[side][0].size() < 8 || !p->getPlayerTemplate() || p->getPlayerTemplate()->getName() != "FactionAmericaSuperWeaponGeneral")
		return;
	Hangar h;
	if (!lookInHangar(p, ISRAEL_DRONES, ISRAEL_KINDS, "SupW_AmericaAirfield", h))
		return;
	lookAround();

	const Int me = p->getPlayerIndex();
	const UnsignedInt turn = TheGameLogic->getFrame() / (5 * SECOND);
	Int lane = 0, head = 0;
	const Bool out = strongestGroup(side, lane, head);
	Int guard = head, guardLane = lane;				// without a group the Jaguar stands at the own trench nearest to the enemy
	if (!out)
		for (const Seen& s : s_seen)
			for (Int l = 0; l < LANES; ++l)
				if (s.fort && s.side == side && s.lane == westLane(side, l) && ownStep(side, l, s) > guard)
				{
					guard = ownStep(side, l, s);
					guardLane = l;
				}
	for (const auto& d : h.drones)
	{
		const Int kind = d.first;
		Object *obj = d.second, *target = nullptr;
		AIUpdateInterface *mind = obj->getAIUpdateInterface();
		if (!mind)
			continue;
		if (kind == JAGUAR)
		{
			if (!leads(ai))				// else it goes with the group of the leading bot
				follow(side, guardLane, guard, obj);
			continue;
		}
		if (kind == HERMES)
		{
			if (loaded(obj) && (turn + (UnsignedInt)obj->getID()) % 12 == 0)
				target = dearest(side, me, *obj->getPosition(), 1e9f, TRUE);
		}
		else if (!mind->isAttacking())
		{
			const Bool scout = kind == ROOSTER && out && hurt(obj) >= 0.4f;
			const Coord3D post = place(side, lane, scout ? max(0, head - 1) : 0, obj->getID());		// the Harop waits over the base
			if (kind == HAROP)
				target = lancetTarget(side, me, out ? place(side, lane, head, INVALID_ID) : post, 400.0f, 800);
			if (!target && gap(*obj->getPosition(), post) > 150.0f)
				mind->aiMoveToPosition(&post, CMD_FROM_AI);
		}
		if (target)
		{
			mind->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			note(me, ISRAEL_DRONES[kind].name, target->getPosition()->x, target->getPosition()->y);
		}
	}

	buyDrone(ai, p, ISRAEL_DRONES, ISRAEL_KINDS, h, -1);
}

namespace
{
	const ObjectID MIDDLE = (ObjectID)3;		///< place() puts this id on the road itself, INVALID_ID 126 beside it

	/// the dearest vehicle near the group that still drives; two drones never take the same one
	Object *vectorTarget( Int side, Int me, const Coord3D& front, const std::vector<Object *>& taken )
	{
		Object *best = nullptr;
		Int most = 0;
		for (const Seen& s : s_seen)
		{
			if (s.side != 3 - side || s.fort || !s.obj->isKindOf(KINDOF_VEHICLE) || s.obj->isKindOf(KINDOF_AIRCRAFT) || s.obj->isDisabledByType(DISABLED_SUBDUED)
				|| gap(s.at, front) > 200.0f || !knows(s, me) || std::find(taken.begin(), taken.end(), s.obj) != taken.end())
				continue;
			const Int cost = UASuper_priceSeen(s.obj);
			if (cost > most)
			{
				most = cost;
				best = s.obj;
			}
		}
		return best;
	}

	/// what the shells of a Paju should fall on: a trench or a building near it that the bot sees, with nobody of the own side within 60
	Object *pajuTarget( Int side, Int me, const Coord3D& from )
	{
		Object *best = nullptr;
		Real most = 0.0f;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			Player *owner = obj->getControllingPlayer();
			if (!obj->isKindOf(KINDOF_STRUCTURE) || obj->isEffectivelyDead() || !owner || UAHud_sideOfObject(obj) != 3 - side || obj->isKindOf(KINDOF_UNATTACKABLE)
				|| gap(*obj->getPosition(), from) > 400.0f || obj->getShroudedStatus(me) > OBJECTSHROUD_PARTIAL_CLEAR || !obj->getBodyModule() || obj->getBodyModule()->isIndestructible())
				continue;
			Bool own = FALSE;
			for (const Seen& s : s_seen)
				own = own || (s.side == side && gap(s.at, *obj->getPosition()) < 60.0f);
			const Real worth = (obj->isKindOf(KINDOF_FS_BASE_DEFENSE) || shootsAircraft(obj) ? 2.0f : 1.0f) * (1.0f + (Real)obj->getTemplate()->calcCostToBuild(owner));
			if (!own && worth > most)
			{
				most = worth;
				best = obj;
			}
		}
		return best;
	}
}

/// bots of NATO: a hidden Hornet looks ahead of the strongest group, the Link makes it shoot faster, Vectors stop dear vehicles
void UAOtaman::natoDrones( AIPlayer& ai )
{
	Player *p = ai.m_player;
	const Int side = UAHud_side(p);
	if (!ourMap() || side == 0 || s_road[side][0].size() < 8 || !p->getPlayerTemplate() || p->getPlayerTemplate()->getName() != "FactionAmericaAirForceGeneral")
		return;
	Hangar h;
	if (!lookInHangar(p, NATO_DRONES, NATO_KINDS, "AirF_AmericaAirfield", h))
		return;
	lookAround();

	const Int me = p->getPlayerIndex();
	Int lane = 0, head = 0;
	const Bool out = strongestGroup(side, lane, head);
	const Coord3D front = place(side, lane, head, MIDDLE);
	Int ahead = head;					// the place of the Hornet: about 150 before the front
	while (out && ahead < (Int)s_road[side][lane].size() - 2 && gap(place(side, lane, ahead, MIDDLE), front) < 150.0f)
		++ahead;
	std::vector<Object *> taken;
	for (const auto& d : h.drones)
	{
		const Int kind = d.first;
		Object *obj = d.second;
		AIUpdateInterface *mind = obj->getAIUpdateInterface();
		if (!mind)
			continue;
		if (kind == VECTOR && mind->isAttacking())
		{
			if (mind->getCurrentVictim())
				taken.push_back(mind->getCurrentVictim());
			continue;
		}
		const Bool goes = out && (kind == HORNET || hurt(obj) >= 0.4f);
		Object *target = kind == VECTOR && goes ? vectorTarget(side, me, front, taken) : nullptr;
		if (target)
		{
			taken.push_back(target);
			mind->aiAttackObject(target, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			note(me, NATO_DRONES[kind].name, target->getPosition()->x, target->getPosition()->y);
			continue;
		}
		const Coord3D post = place(side, lane, !goes ? 0 : kind == HORNET ? ahead : max(0, head - 1), kind == LINK ? MIDDLE : obj->getID());	// the Link helps only 130 around it
		if (gap(*obj->getPosition(), post) > (kind == LINK ? 80.0f : 150.0f))
			mind->aiMoveToPosition(&post, CMD_FROM_AI);
	}

	buyDrone(ai, p, NATO_DRONES, NATO_KINDS, h, -1);
}

/// bots of North Korea: the Paju calls shells on trenches and buildings, once a minute decoys draw the fire and 5 seconds later the Saetbyol strike
void UAOtaman::koreaDrones( AIPlayer& ai )
{
	Player *p = ai.m_player;
	const Int side = UAHud_side(p);
	if (!ourMap() || side == 0 || s_road[side][0].size() < 8 || !p->getPlayerTemplate() || p->getPlayerTemplate()->getName() != "FactionChinaNukeGeneral")
		return;
	Hangar h;
	if (!lookInHangar(p, KOREA_DRONES, KOREA_KINDS, "NorthKorea_Airfield", h))
		return;
	lookAround();

	const Int me = p->getPlayerIndex();
	const UnsignedInt beat = (TheGameLogic->getFrame() / (5 * SECOND) + (UnsignedInt)me) % 12;		// 0 = the decoys start, 1 = the strike
	Int lane = 0, head = 0;
	const Bool out = strongestGroup(side, lane, head);
	const Coord3D gate = place(side, lane, 0, INVALID_ID);
	Bool ready = FALSE;
	for (const auto& d : h.drones)
		ready = ready || (d.first == SAETBYOL && loaded(d.second));

	Object *prey = nullptr, *flak = nullptr;			// covered targets only while decoys are in the air
	if (ready && beat <= 1)
		prey = dearest(side, me, gate, 1e9f, h.have[DECOY] == 0);
	if (prey && beat == 0)
	{
		Real most = 300.0f;
		for (const Seen& s : s_seen)
			if (s.side == 3 - side && !s.obj->isKindOf(KINDOF_AIRCRAFT) && shootsAircraft(s.obj) && knows(s, me) && gap(s.at, *prey->getPosition()) < most)
			{
				most = gap(s.at, *prey->getPosition());
				flak = s.obj;
			}
	}
	for (const auto& d : h.drones)
	{
		const Int kind = d.first;
		Object *obj = d.second, *target = nullptr;
		AIUpdateInterface *mind = obj->getAIUpdateInterface();
		if (!mind || kind == HWASONG)
			continue;
		if (kind == SAETBYOL)
		{
			if (beat == 1 && loaded(obj))
				target = prey;
		}
		else if (!mind->isAttacking())
		{
			const Coord3D post = place(side, lane, kind == PAJU && out && hurt(obj) >= 0.4f ? max(0, head - 1) : 0, obj->getID());
			const Weapon *w = obj->getWeaponInWeaponSlot(PRIMARY_WEAPON);
			if (kind == DECOY)
				target = flak;
			else if (out && hurt(obj) >= 0.4f && w && w->getStatus() == READY_TO_FIRE)
				target = pajuTarget(side, me, *obj->getPosition());
			if (!target && gap(*obj->getPosition(), post) > 150.0f)
				mind->aiMoveToPosition(&post, CMD_FROM_AI);
		}
		if (target)
		{
			mind->aiAttackObject(target, kind == PAJU ? 1 : NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			note(me, KOREA_DRONES[kind].name, target->getPosition()->x, target->getPosition()->y);
		}
	}

	buyDrone(ai, p, KOREA_DRONES, KOREA_KINDS, h, h.have[SAETBYOL] > 0 ? -1 : (Int)DECOY, 3);
}

void UAOtaman::fieldGun( AIPlayer& ai )
{
	const char *const TRY = "gun on the map";
	const Real QUIET = 420.0f;						// no enemy that near to the place
	Player *p = ai.m_player;
	const Int me = p->getPlayerIndex(), side = UAHud_side(p);
	const UnsignedInt frame = TheGameLogic->getFrame();
	UnsignedInt& next = s_bots[me].tried[TRY];
	if (side == 0 || frame < UAGUN_BOT_FROM || frame < next || !TheControlBar)
		return;
	next = frame + 40 * SECOND;
	const Object *home = UAOtaman::home(p);
	if (!home)
		return;

	Int have = 0;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!obj->isKindOf(KINDOF_STRUCTURE) || obj->getControllingPlayer() != p || obj->isEffectivelyDead() || !UAGunField_outside(obj))
			continue;
		++have;
		// its builder was killed: another one goes on
		if (obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !TheGameLogic->findObjectByID(obj->getBuilderID()))
			if (Object *other = ai.findDozer(obj->getPosition()))
				if (other->getAI())
					other->getAI()->aiResumeConstruction(obj, CMD_FROM_AI);
	}
	if (have >= UAGunField_most(p) || UAGunField_wait(p) > 0)
		return;

	Object *dozer = ai.findDozer(home->getPosition());
	const CommandSet *set = dozer && dozer->getAI() ? TheControlBar->findCommandSet(dozer->getCommandSetString()) : nullptr;
	if (!set)
		return;
	const ThingTemplate *plan = nullptr;			// the dearest gun against the ground that it can pay
	Int cost = 0;
	for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
	{
		const CommandButton *c = set->getCommandButton(i);
		const ThingTemplate *t = c && c->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT ? c->getThingTemplate() : nullptr;
		if (!t || !UAGunField_rules(t) || !t->isKindOf(KINDOF_CAN_ATTACK) || UAGunField_reach(t) < 200.0f || TheBuildAssistant->canMakeUnit(dozer, t) != CANMAKE_OK)
			continue;
		const Int price = t->calcCostToBuild(p);
		if ((Int)p->getMoney()->countMoney() < price + 2500 || !maySpend(ai, price) || price <= cost)
			continue;
		plan = t;
		cost = price;
	}
	if (!plan)
		return;

	// the foremost trenches first
	const UATrenchPlace *all = nullptr;
	const Int trenches = UATrench_all(&all);
	std::vector<Coord3D> own;
	for (Int i = 0; i < trenches; ++i)
		if (all[i].holder == side)
			own.push_back(all[i].at);
	std::stable_sort(own.begin(), own.end(), [side]( const Coord3D& a, const Coord3D& b ) { return side == 1 ? a.x > b.x : a.x < b.x; });
	const Real back = side == 1 ? -1.0f : 1.0f;		// away from the enemy
	static const Real SPOTS[][2] = { { 0.4f, 0.9f }, { 0.4f, -0.9f }, { 0.0f, 1.0f }, { 0.0f, -1.0f }, { 0.9f, 0.4f }, { 0.9f, -0.4f }, { 1.0f, 0.0f } };
	const Real angle = plan->getPlacementViewAngle();
	for (size_t i = 0; i < own.size() && i < 4; ++i)
	{
		Bool quiet = TRUE;
		for (const Seen& s : s_seen)
			quiet = quiet && (s.side == side || s.side == 0 || gap(s.at, own[i]) > QUIET);
		if (!quiet)
			continue;
		for (const Real away : { 170.0f, 230.0f, 290.0f })
			for (const Real (&spot)[2] : SPOTS)
			{
				Coord3D at = own[i];
				at.x += back * spot[0] * away;
				at.y += spot[1] * away;
				at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
				if (UAGunField_home(at.x, at.y, side) || UAOtaman::leavesTo(p, at))
					continue;
				const LegalBuildCode code = TheBuildAssistant->isLocationLegalToBuild(&at, plan, angle, BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP, dozer, p);
				TheTerrainVisual->removeAllBibs();
				if (code != LBC_OK || !TheAI->pathfinder()->clientSafeQuickDoesPathExist(dozer->getAI()->getLocomotorSet(), dozer->getPosition(), &at))
					continue;
				if (TheBuildAssistant->buildObjectNow(dozer, plan, &at, angle, p))
					note(me, plan->getName().str(), at.x, at.y);
				return;
			}
	}
}

namespace
{
	/// self-test: how many buildings of every bot stand in the part of a person
	void tellBases()
	{
		for (Int k = 0; k < ThePlayerList->getPlayerCount(); ++k)
		{
			Player *p = ThePlayerList->getNthPlayer(k);
			Coord3D start;
			Int side = 0, all = 0, foreign = 0;
			if (!p || p->getPlayerType() != PLAYER_COMPUTER || UAHud_side(p) == 0 || !startOf(p, &start, &side) || people(side).empty())
				continue;
			std::string list;
			for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
				if (obj->getControllingPlayer() == p && obj->isKindOf(KINDOF_STRUCTURE) && !obj->isEffectivelyDead())
				{
					const Bool his = ofPerson(p, *obj->getPosition(), 0.0f);
					++all;
					foreign += his ? 1 : 0;
					list += std::string(" ") + obj->getTemplate()->getName().str() + "@" + std::to_string((Int)obj->getPosition()->x) + "," + std::to_string((Int)obj->getPosition()->y) + (his ? "!" : "");
				}
			fprintf(stderr, "[OTAMAN] %4d s player %d start %.0f %.0f: %d buildings, %d in the part of a person:%s\n", (Int)(TheGameLogic->getFrame() / SECOND), k, start.x, start.y, all, foreign, list.c_str());
		}
	}
}

void UAOtaman::logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame < s_lastFrame || frame < 3)
		forget();
	s_lastFrame = frame;
	if (frame % (2 * SECOND) == 11 && ourMap())
		fireSupers(frame);
	if (frame % (60 * SECOND) == 30 * SECOND && ourMap() && UASelfTest_on())
		tellBases();
	if (frame >= 30 * SECOND && s_road[1][0].size() >= 8 && s_road[2][0].size() >= 8 && ourMap())
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)		// every bot in a frame of its own
			if (frame % (5 * SECOND) == (UnsignedInt)(i * 7 + 23) % (5 * SECOND))
				if (Player *p = ThePlayerList->getNthPlayer(i))
					if (p->getPlayerType() == PLAYER_COMPUTER && p->uaGetAI())
					{
						earners(*p->uaGetAI());
						specialists(*p->uaGetAI());
						chinaDrones(*p->uaGetAI());
						usaDrones(*p->uaGetAI());
						russiaDrones(*p->uaGetAI());
						iranDrones(*p->uaGetAI());
						israelDrones(*p->uaGetAI());
						natoDrones(*p->uaGetAI());
						koreaDrones(*p->uaGetAI());
						fieldGun(*p->uaGetAI());
					}
	if (frame < 30 * SECOND || frame % (2 * SECOND) != LOOK + 4 || !ourMap())
		return;
	if (s_road[1][0].empty())
		readRoads();
	if (s_road[1][0].size() < 8 || s_road[2][0].size() < 8)
		return;
	lookAround();
	watchPeople();
	answerCalls();
	crates();
	corners();
}

Bool UAOtaman::update( AIPlayer& ai, ObjectID busyMan )
{
	if (!ourMap())
		return FALSE;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame < SECOND)
		return TRUE;
	if (s_road[1][0].empty())
		readRoads();
	if (s_road[1][0].size() < 8 || s_road[2][0].size() < 8 || s_road[1][1].size() < 8 || s_road[1][2].size() < 8)
		return FALSE;

	Player *p = ai.m_player;
	const Int me = p->getPlayerIndex();
	if (frame % (2 * SECOND) == (UnsignedInt)(me * 3 % (2 * SECOND)))
	{
		UASpike spike("otaman: builds", 3.0);
		build(ai);
	}
	if (frame % (2 * SECOND) == (UnsignedInt)((me * 3 + SECOND) % (2 * SECOND)))
	{
		UASpike spike("otaman: trains", 3.0);
		train(ai);
	}
	const Int side = UAHud_side(p);
	if (frame % LOOK != 0 || side == 0)
		return TRUE;

	UASpike spike("otaman: looks around", 3.0);
	lookAround();
	spike.next("otaman: leads", 3.0, nullptr);
	std::vector<Object *> army, shops;
	for (const Seen& s : s_seen)
		if (s.owner == p && s.man && !s.fort && s.obj->getAIUpdateInterface() && s.obj->getID() != busyMan && !s.obj->isKindOf(KINDOF_AIRCRAFT) && !s.obj->isKindOf(KINDOF_MONEY_HACKER) && !rollingSuper(s.obj)
			&& s.obj->isMobile())
			army.push_back(s.obj);
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (obj->getControllingPlayer() == p && obj->isKindOf(KINDOF_REPAIR_PAD) && !obj->isEffectivelyDead() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			shops.push_back(obj);
	lead(me, side, army, shops);
	return TRUE;
}

void UAOtaman::print( AIPlayer& ai )
{
	Player *p = ai.m_player;
	const Bot& bot = s_bots[p->getPlayerIndex()];
	std::map<std::string, Int> army;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getControllingPlayer() != p || obj->isEffectivelyDead())
			continue;
		if (obj->isKindOf(KINDOF_CAN_ATTACK) && !obj->isKindOf(KINDOF_STRUCTURE))
			++army[obj->getTemplate()->getName().str()];
		if (obj->isKindOf(KINDOF_DOZER) && !obj->isKindOf(KINDOF_HARVESTER) && obj->getAIUpdateInterface())
		{
			DozerAIInterface *d = obj->getAIUpdateInterface()->getDozerAIInterface();
			fprintf(stderr, "[SELFTEST]   builder %s at %.0f %.0f idle %d build %d any %d\n", obj->getTemplate()->getName().str(), obj->getPosition()->x, obj->getPosition()->y,
				(Int)obj->getAIUpdateInterface()->isIdle(), d ? (Int)d->isTaskPending(DOZER_TASK_BUILD) : -1, d ? (Int)d->isAnyTaskPending() : -1);
		}
	}
	std::string all;
	for (const auto& a : army)
		all += " " + a.first + "x" + std::to_string(a.second);
	fprintf(stderr, "[SELFTEST]   side %d otaman %d lane %d step %d strength %.0f %s ready %d timer %d delay %d saves %d army:%s\n", UAHud_side(p), (Int)leads(ai), bot.lane, bot.step, bot.strength,
		bot.does ? bot.does : "", (Int)ai.m_readyToBuildStructure, ai.m_structureTimer, ai.m_buildDelay, reserve(ai), all.c_str());
	Int left;
	const Int plants = powerPlants(p, &left);
	fprintf(stderr, "[SELFTEST]   power: plants %d left %d short now %d\n", plants, left, (Int)!p->getEnergy()->hasSufficientPower());
	std::string list;
	for (BuildListInfo *b = p->getBuildList(); b; b = b->getNext())
		if (!TheGameLogic->findObjectByID(b->getObjectID()) && (b->isPriorityBuild() || b->isAutomaticBuild()))
			list += std::string(" ") + b->getTemplateName().str() + (b->isPriorityBuild() ? "!" : "") + (b->isBuildable() ? "" : "-") + "@" + std::to_string(b->getObjectTimestamp());
	fprintf(stderr, "[SELFTEST]   waiting:%s\n", list.c_str());
	for (const Plot& q : s_plots)
		if (q.owner == p->getPlayerIndex())
		{
			std::string there;
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
				if (gap(*o->getPosition(), q.at) < q.reach && !o->isMobile())
					there += std::string(" ") + o->getTemplate()->getName().str();
			fprintf(stderr, "[SELFTEST]   plot %s at %.0f %.0f code %d:%s\n", q.plan->getName().str(), q.at.x, q.at.y,
				(Int)TheBuildAssistant->isLocationLegalToBuild(&q.at, q.plan, q.angle, BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP, nullptr, nullptr), there.c_str());
		}
	TheTerrainVisual->removeAllBibs();
	const Object *home = UAOtaman::home(p);
	Object *dozer = home ? ai.findDozer(home->getPosition()) : nullptr;
	for (const char *name : { "Ukraine_NewsTent", "Ukraine_Warehouse", "Ukraine_DonationBin" })
	{
		const ThingTemplate *t = TheThingFactory->findTemplate(name);
		if (t && dozer)
			fprintf(stderr, "[SELFTEST]   can %s make %s: %d may %d more %d possible %d set %s\n", dozer->getTemplate()->getName().str(), name, (Int)TheBuildAssistant->canMakeUnit(dozer, t),
				(Int)p->canBuild(t), (Int)p->canBuildMoreOfType(t), (Int)TheBuildAssistant->isPossibleToMakeUnit(dozer, t), dozer->getCommandSetString().str());
		else
			fprintf(stderr, "[SELFTEST]   no builder or no %s\n", name);
	}
}
