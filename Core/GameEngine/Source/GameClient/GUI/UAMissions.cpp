// UA build: the training missions (UAMissions.h): the table of them, what is passed, and the troops that a mission puts on the map.
// A mission is a match on the Rubizh map against easy bots; in the first four the bots do nothing. One player only, so troops may
// come without an order. The steps, the card and the words are in UAGuide.cpp.
#include "PreRTS.h"

#include "Common/OptionPreferences.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/UAGuide.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UAMissions.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"

#include <algorithm>
#include <stdlib.h>
#include <vector>

namespace
{
	struct Row { const wchar_t *name, *nameEn, *trains, *trainsEn; Int minutes; const char *picture; };
	const Row ROWS[] = {
		{ L"\u041f\u0435\u0440\u0448\u0456 \u043d\u0430\u043a\u0430\u0437\u0438", L"First orders",
			L"\u0440\u0443\u0445, \u0430\u0442\u0430\u043a\u0430 \u0456 \u0433\u0440\u0443\u043f\u0438 \u043d\u0430 \u043a\u043b\u0430\u0432\u0456\u0448\u0430\u0445", L"moving, attacking, groups on keys", 2, "UA_Mission1" },
		{ L"\u0421\u0432\u043e\u044f \u0431\u0430\u0437\u0430", L"Your base",
			L"\u0435\u043d\u0435\u0440\u0433\u0456\u044f, \u043a\u0430\u0437\u0430\u0440\u043c\u0430 \u0439 \u0437\u0430\u0440\u043e\u0431\u0456\u0442\u043e\u043a", L"power, barracks, income", 4, "UA_Mission2" },
		{ L"\u041b\u0456\u043d\u0456\u044f \u0444\u0440\u043e\u043d\u0442\u0443", L"Front line",
			L"\u0443\u0437\u044f\u0442\u0438 \u043e\u043a\u043e\u043f \u0456 \u0432\u0442\u0440\u0438\u043c\u0430\u0442\u0438 \u0439\u043e\u0433\u043e", L"taking a trench and holding it", 3, "UA_Mission3" },
		{ L"\u041d\u0435\u0431\u043e \u0439 \u0434\u0440\u043e\u043d\u0438", L"Sky and drones",
			L"\u0441\u0456\u0442\u043a\u0430, \u0420\u0415\u0411 \u0456 \u0437\u0430\u0445\u0438\u0441\u0442 \u0432\u0456\u0434 \u0434\u0440\u043e\u043d\u0456\u0432", L"cages, jammers, air defence", 3, "UA_Mission4" },
		{ L"\u0420\u0430\u0437\u043e\u043c \u0456\u0437 \u0434\u0440\u0443\u0433\u043e\u043c", L"With a friend",
			L"\u0434\u043e\u043f\u043e\u043c\u043e\u0433\u0430 \u0456 \u0441\u043f\u0456\u043b\u044c\u043d\u0438\u0439 \u0443\u0434\u0430\u0440", L"help and joint strike", 4, "UA_Mission5" },
		{ L"\u041f\u0435\u0440\u0448\u0438\u0439 \u0431\u0456\u0439", L"First battle",
			L"\u0443\u0441\u0435 \u0440\u0430\u0437\u043e\u043c, \u0434\u043e \u0448\u0442\u0430\u0431\u0443 \u0432\u043e\u0440\u043e\u0433\u0430", L"the whole way to victory", 15, "UA_Mission6" },
	};

	static_assert(ARRAY_SIZE(ROWS) == UAMISSIONS, "one row for each mission");

	// ---- passed ones: bits in Options.ini
	Bool s_read = FALSE;
	UnsignedInt s_done = 0;

	void read()
	{
		if (s_read)
			return;
		s_read = TRUE;
		OptionPreferences pref;
		const OptionPreferences::const_iterator it = pref.find("UAMissions");
		s_done = it == pref.end() ? 0 : (UnsignedInt)atoi(it->second.str());
	}

	Int s_next = UAMISSION_NONE, s_now = UAMISSION_NONE;

	// ---- troops
	struct Party { const char *name; Int count; };
	struct Troop { Bool enemy; Party parties[3]; };
	const Troop TROOPS[UATROOPS] =
	{
		{ FALSE, { { "Ukraine_MilitiaRifleman", 6 }, { "UkraineRPGTrooper", 2 } } },
		{ FALSE, { { "UkT64ChassisOne", 2 } } },
		{ TRUE, { { "RF_StormBur", 3 }, { "RF_BMD4M", 1 } } },
		{ TRUE, { { "UA_FpvDrone", 4 } } },
		{ TRUE, { { "RF_StormBur", 4 }, { "RF_BMD4M", 1 } } },
	};
	const Real SPREAD = 26.0f, DRONE_HIGH = 45.0f, ARRIVED = 60.0f;

	struct Order { UAMissionTroop what; Coord3D at, goal; };
	std::vector<Order> s_orders;
	std::vector<ObjectID> s_troops[UATROOPS];
	Coord3D s_goal[UATROOPS];

	Object *living( ObjectID id )
	{
		Object *o = TheGameLogic->findObjectByID(id);
		return o && !o->isEffectivelyDead() && !o->isDestroyed() ? o : nullptr;
	}

	Player *enemy()
	{
		const Int side = UAHud_side(ThePlayerList->getLocalPlayer());
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			if (UAHud_side(ThePlayerList->getNthPlayer(i)) == 3 - side)
				return ThePlayerList->getNthPlayer(i);
		return nullptr;
	}

	void make( const Order& order )
	{
		const Troop& troop = TROOPS[order.what];
		Player *owner = troop.enemy ? enemy() : ThePlayerList->getLocalPlayer();
		std::vector<ObjectID>& ids = s_troops[order.what];
		s_goal[order.what] = order.goal;
		Coord2D way;
		way.x = order.goal.x - order.at.x;
		way.y = order.goal.y - order.at.y;
		const Real angle = way.toAngle();
		Int n = 0;
		for (const Party& p : troop.parties)
		{
			const ThingTemplate *kind = p.name && owner ? TheThingFactory->findTemplate(p.name) : nullptr;
			if (p.name && !kind && UASelfTest_on())
				fprintf(stderr, "[SELFTEST] [MISSION] no %s\n", p.name);
			for (Int i = 0; kind && i < p.count; ++i, ++n)
			{
				Object *o = TheThingFactory->newObject(kind, owner->getDefaultTeam());
				if (!o)
					continue;
				const Bool drone = order.what == UATROOP_RAID;
				const Real wide = kind->isKindOf(KINDOF_VEHICLE) && !drone ? 2.0f * SPREAD : SPREAD;
				const Real across = (n % 4 - 1.5f) * wide, back = (n / 4) * wide;
				Coord3D at;
				at.set(order.at.x - Sin(angle) * across - Cos(angle) * back, order.at.y + Cos(angle) * across - Sin(angle) * back, 0.0f);
				at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
				if (drone)
					at.z += DRONE_HIGH;
				else
				{
					FindPositionOptions free;
					free.maxRadius = 160.0f;
					free.startAngle = 0.0f;
					Coord3D found;
					if (ThePartitionManager->findPositionAround(&at, &free, &found))
						at = found;
				}
				o->setPosition(&at);
				o->setOrientation(angle);
				if (AIUpdateInterface *ai = o->getAIUpdateInterface())
					if (order.what == UATROOP_STORM)
						ai->aiAttackMoveToPosition(&order.goal, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
				ids.push_back(o->getID());
			}
		}
		if (UASelfTest_on())
			fprintf(stderr, "[SELFTEST] [MISSION] frame %u: troop %d, %d of them at %.0f %.0f\n", TheGameLogic->getFrame(), order.what, n, order.at.x, order.at.y);
	}

	/// each drone dives at the next tank; without tanks they fall
	void leadRaid()
	{
		std::vector<Object *> prey;
		for (const ObjectID id : s_troops[UATROOP_TANKS])
			if (Object *o = living(id))
				prey.push_back(o);
		size_t n = 0;
		for (const ObjectID id : s_troops[UATROOP_RAID])
		{
			Object *drone = living(id);
			AIUpdateInterface *ai = drone ? drone->getAIUpdateInterface() : nullptr;
			if (!ai)
				continue;
			if (prey.empty())
				drone->kill();
			else if (ai->isIdle())
				ai->aiAttackObject(prey[n % prey.size()], NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
			++n;
		}
	}

	/// whoever stopped on the way goes on
	void leadStorm()
	{
		for (const ObjectID id : s_troops[UATROOP_STORM])
			if (Object *o = living(id))
				if (AIUpdateInterface *ai = o->getAIUpdateInterface())
				{
					const Coord3D& goal = s_goal[UATROOP_STORM];
					const Real dx = goal.x - o->getPosition()->x, dy = goal.y - o->getPosition()->y;
					if (ai->isIdle() && dx * dx + dy * dy > ARRIVED * ARRIVED)
						ai->aiAttackMoveToPosition(&goal, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
				}
	}

	/// what the map sends against him while the bots rest is gone before anybody sees it: nobody but the troops of the mission attacks
	void keepQuiet()
	{
		const Player *me = ThePlayerList->getLocalPlayer();
		std::vector<Object *> all;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (!(o->isKindOf(KINDOF_INFANTRY) || o->isKindOf(KINDOF_VEHICLE)) || o->isKindOf(KINDOF_DOZER) || o->isKindOf(KINDOF_HARVESTER) || o->isContained()
				|| o->isEffectivelyDead() || me->getRelationship(o->getTeam()) != ENEMIES || !o->getAIUpdateInterface() || !o->getAIUpdateInterface()->isMoving())
				continue;
			Bool ours = FALSE;
			for (const std::vector<ObjectID>& t : s_troops)
				ours |= std::find(t.begin(), t.end(), o->getID()) != t.end();
			if (!ours)
				all.push_back(o);
		}
		for (Object *o : all)
			TheGameLogic->destroyObject(o);
		if (UASelfTest_on() && !all.empty())
			fprintf(stderr, "[SELFTEST] [MISSION] frame %u: %d of the map sent home\n", TheGameLogic->getFrame(), (Int)all.size());
	}

	void forget()
	{
		s_orders.clear();
		for (std::vector<ObjectID>& t : s_troops)
			t.clear();
	}
}

Int UAMission_count() { return ARRAY_SIZE(ROWS); }

UAMission UAMission_get( Int i )
{
	const Row& r = ROWS[i];
	return { UA_T(r.name, r.nameEn), UA_T(r.trains, r.trainsEn), r.minutes, r.picture };
}

Bool UAMission_done( Int i )
{
	read();
	return (s_done & (1u << i)) != 0;
}

Int UAMission_passed()
{
	Int n = 0;
	for (Int i = 0; i < UAMISSIONS; ++i)
		n += UAMission_done(i);
	return n;
}

void UAMission_pass( Int i )
{
	if (i < 0 || i >= UAMISSIONS || UAMission_done(i))
		return;
	s_done |= 1u << i;
	if (UASelfTest_on())
	{
		fprintf(stderr, "[SELFTEST] [MISSION] passed %d, %d in all\n", i, UAMission_passed());
		return;
	}
	OptionPreferences pref;
	AsciiString n;
	n.format("%u", s_done);
	pref["UAMissions"] = n;
	pref.write();
}

void UAMission_start( Int i ) { UAGuide_mission(i); }

UAMissionReward UAMission_reward() { return { UA_T(L"\u0413\u0430\u0440\u0442", L"Tempered"), "UA_MissionSkin", UAMission_passed() == UAMISSIONS }; }

//-------------------------------------------------------------------------------------------------
void UAMission_next( Int i ) { s_next = i; }

void UAMission_begins()
{
	s_now = s_next;
	s_next = UAMISSION_NONE;
	forget();
}

void UAMission_ended()
{
	s_now = UAMISSION_NONE;
	forget();
}

Int UAMission_now() { return s_now; }
Bool UAMission_isLesson() { return s_now != UAMISSION_NONE && s_now != UAMISSION_FIRST; }
Bool UAMission_botsRest() { return UAMission_isLesson() && s_now != UAMISSION_FRIEND; }

void UAMission_send( UAMissionTroop what, const Coord3D& at, const Coord3D& goal ) { s_orders.push_back({ what, at, goal }); }

Bool UAMission_came( UAMissionTroop what ) { return !s_troops[what].empty(); }

Int UAMission_count( UAMissionTroop what, Bool (*test)( const Object *o ) )
{
	Int n = 0;
	for (const ObjectID id : s_troops[what])
		if (const Object *o = living(id))
			n += test(o) ? 1 : 0;
	return n;
}

Int UAMission_left( UAMissionTroop what ) { return UAMission_count(what, []( const Object * ) -> Bool { return TRUE; }); }

Bool UAMission_middle( UAMissionTroop what, Coord3D *where )
{
	Int n = 0;
	where->zero();
	for (const ObjectID id : s_troops[what])
		if (const Object *o = living(id))
		{
			where->add(*o->getPosition());
			++n;
		}
	if (n)
		where->scale(1.0f / n);
	return n > 0;
}

void UAMission_logicUpdate()
{
	if (!UAMission_isLesson())
		return;
	if (UAMission_botsRest())
		TheScriptEngine->uaHoldTimer("RzA5Next", 45 * LOGICFRAMES_PER_SECOND);		// no waves while he learns
	for (const Order& order : s_orders)
		make(order);
	s_orders.clear();
	if (TheGameLogic->getFrame() % (LOGICFRAMES_PER_SECOND / 3) == 0)
	{
		leadRaid();
		leadStorm();
		if (UAMission_botsRest())
			keepQuiet();
	}
}
