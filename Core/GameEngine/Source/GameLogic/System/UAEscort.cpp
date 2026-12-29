// UA build, Rubizh map: small drones that fly with a machine. See UAEscort.h; the panel and the places are in UAHud.cpp.
// Game logic: runs the same way on every computer.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <map>
#include <vector>

#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Eva.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UASound.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/UAEscort.h"
#include "GameLogic/UAOtaman.h"
#include "GameLogic/UAShop.h"

namespace
{
	const Int PRICE[UAESCORT_KINDS] = { 200, 300, 500 };
	const Real ABOVE = 10.0f;					// where a new drone starts, over its machine
	const UnsignedInt BOT_EVERY = 15 * LOGICFRAMES_PER_SECOND;
	const Int BOT_KEEPS = 2500;			// money for its army
	const Real MEND = 0.002f, GUARD_FIGHT = 0.004f, GUARD_QUIET = 0.015f;		// shares of the full health in a second; the guard's comes on top
	const UnsignedInt QUIET = 6 * LOGICFRAMES_PER_SECOND;		// without a hit for so long = out of the fight

	/// the armies that have drones of their own, the others fly the first column
	enum { MAKERS = 3 };
	const char *const DRONES[UAESCORT_KINDS][MAKERS] =
	{
		{ "UsVScoutDrone", "AM_EyeDrone", "CN_EyeDrone" },
		{ "UsVLineDrone", "AM_GuardDrone", "UsVLineDrone" },
		{ "UsVLanceDrone", "AM_HellDrone", "CN_HawkDrone" },
	};

	const ThingTemplate *droneOf( Int kind, Int maker )
	{
		return TheThingFactory->findTemplate(DRONES[kind][maker], FALSE);
	}

	/// -1 = not one of these drones
	Int kindOf( const ThingTemplate *thing )
	{
		for (Int k = 0; k < UAESCORT_KINDS; ++k)
			for (Int m = 0; m < MAKERS; ++m)
				if (thing->getName().compareNoCase(DRONES[k][m]) == 0)
					return k;
		return -1;
	}

	Bool flies( const Object *drone )
	{
		return drone->isKindOf(KINDOF_DRONE) && drone->getProducerID() != INVALID_ID && !drone->isEffectivelyDead() && !drone->isDestroyed()
			&& !drone->isDisabledByType(DISABLED_UNMANNED);
	}

	typedef std::map<ObjectID, Int> Fleet;		///< machine, a bit for each kind

	Fleet fleet()
	{
		Fleet all;
		for (const Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			const Int kind = flies(o) ? kindOf(o->getTemplate()) : -1;
			if (kind >= 0)
				all[o->getProducerID()] |= 1 << kind;
		}
		return all;
	}

	/// machines that may still get a first drone
	Int roomIn( const Fleet& all, const Player *player )
	{
		Int n = UAESCORT_MACHINES;
		for (const auto& one : all)
			if (const Object *machine = TheGameLogic->findObjectByID(one.first))
				n -= machine->getControllingPlayer() == player && UAEscort_fits(machine) ? 1 : 0;
		return max(n, 0);
	}

	Int count( Int mask )
	{
		Int n = 0;
		for (; mask; mask &= mask - 1)
			++n;
		return n;
	}

	/// a tank comes from the factory as one of several bodies: the thing that is ordered there, or the body itself
	const ThingTemplate *orderedAs( const ThingTemplate *body )
	{
		static std::map<AsciiString, const ThingTemplate *> s_orders;
		if (s_orders.empty())
			for (const ThingTemplate *t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate())
				for (const AsciiString& name : t->getBuildVariations())
					s_orders.insert(std::make_pair(name, t));
		const auto it = s_orders.find(body->getName());
		return it == s_orders.end() ? body : it->second;
	}

	Bool isSame( const Object *a, const Object *b )
	{
		return a->getTemplate()->isEquivalentTo(b->getTemplate()) || orderedAs(a->getTemplate())->isEquivalentTo(orderedAs(b->getTemplate()));
	}

	void launch( Player *player, Object *machine, Int kind )
	{
		const ThingTemplate *thing = UAEscort_drone(player, kind);
		if (!thing)
			return;
		Object *drone = TheThingFactory->newObject(thing, machine->getTeam());
		drone->setProducer(machine);
		for (BehaviorModule **m = drone->getBehaviorModules(); *m; ++m)
			if (SlavedUpdateInterface *slave = (*m)->getSlavedUpdateInterface())
			{
				slave->onEnslave(machine);
				break;
			}
		Coord3D at = *machine->getPosition();
		at.z += ABOVE;
		drone->setOrientation(machine->getOrientation());
		drone->setPosition(&at);
		UASound_at("UA_DroneUp", at);
		if (UASelfTest_on())
			fprintf(stderr, "[ESCORT] player %d: %s for %s %d, frame %u\n", player->getPlayerIndex(), thing->getName().str(), machine->getTemplate()->getName().str(), (Int)machine->getID(), TheGameLogic->getFrame());
	}

	void say( const Object *obj, const UnicodeString& text )
	{
		if (!TheInGameUI)
			return;
		Coord3D pos = *obj->getPosition();
		pos.z += 48.0f;		// above the health bar and its numbers
		TheInGameUI->addFloatingText(text, &pos, GameMakeColor(242, 181, 58, 255));
	}
}

//-------------------------------------------------------------------------------------------------
Bool UAEscort_fits( const Object *obj )
{
	return obj && obj->isKindOf(KINDOF_VEHICLE) && !obj->isKindOf(KINDOF_AIRCRAFT) && !obj->isKindOf(KINDOF_DRONE) && !obj->isKindOf(KINDOF_IMMOBILE)
		&& !obj->isKindOf(KINDOF_STRUCTURE) && obj->getAIUpdateInterface() && !obj->isEffectivelyDead() && !obj->isDestroyed()
		&& !obj->isDisabledByType(DISABLED_UNMANNED) && !obj->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION);
}

Int UAEscort_has( const Object *machine )
{
	Int mask = 0;
	for (const Object *o = machine ? TheGameLogic->getFirstObject() : nullptr; o; o = o->getNextObject())
		if (o->getProducerID() == machine->getID() && flies(o) && kindOf(o->getTemplate()) >= 0)
			mask |= 1 << kindOf(o->getTemplate());
	return mask;
}

Bool UAEscort_takes( Int has, Int kind ) { return !(has & (1 << kind)) && count(has) < UAESCORT_SLOTS; }

Int UAEscort_same( const Player *player, const Object *machine, Int kind, Int *without )
{
	const Fleet all = fleet();
	Int n = 0, first = 0;
	*without = 0;
	for (const Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (o->getControllingPlayer() != player || !isSame(o, machine) || !UAEscort_fits(o))
			continue;
		++n;
		const Fleet::const_iterator it = all.find(o->getID());
		if (it == all.end())
			++first;
		else
			*without += UAEscort_takes(it->second, kind) ? 1 : 0;
	}
	*without += min(first, roomIn(all, player));
	return n;
}

Int UAEscort_room( const Player *player ) { return roomIn(fleet(), player); }

Int UAEscort_price( Int kind ) { return kind >= 0 && kind < UAESCORT_KINDS ? PRICE[kind] : 0; }

const ThingTemplate *UAEscort_drone( const Player *player, Int kind )
{
	if (!player || !player->getPlayerTemplate() || kind < 0 || kind >= UAESCORT_KINDS)
		return nullptr;
	const AsciiString side = player->getPlayerTemplate()->getSide();
	const ThingTemplate *own = droneOf(kind, side.compareNoCase("America") == 0 ? 1 : side.compareNoCase("China") == 0 ? 2 : 0);
	return own ? own : droneOf(kind, 0);
}

//-------------------------------------------------------------------------------------------------
void UAEscort_order( Player *player, Int good, Object *machine )
{
	if (!machine || machine->getControllingPlayer() != player || !UAEscort_fits(machine) || !UAEscort_is(good))
		return;
	const Int kind = UAEscort_kind(good), price = PRICE[kind];
	const Bool mine = player->isLocalPlayer();
	const Fleet all = fleet();
	std::vector<Object *> buyers;
	for (Object *o = good >= UAESCORT_ALL ? TheGameLogic->getFirstObject() : machine; o; o = good >= UAESCORT_ALL ? o->getNextObject() : nullptr)
	{
		const Fleet::const_iterator it = all.find(o->getID());
		if (o->getControllingPlayer() == player && isSame(o, machine) && UAEscort_fits(o) && UAEscort_takes(it == all.end() ? 0 : it->second, kind))
			buyers.push_back(o);
	}
	if (buyers.empty() || !UAEscort_drone(player, kind))
		return;
	// the one that was pointed at first: the money may not last for all
	std::sort(buyers.begin(), buyers.end(), [machine]( const Object *a, const Object *b ) { return (a == machine) != (b == machine) ? a == machine : a->getID() < b->getID(); });
	// no more than so many machines with drones
	Int room = roomIn(all, player);
	buyers.erase(std::remove_if(buyers.begin(), buyers.end(), [&all, &room]( const Object *o ) { return all.find(o->getID()) == all.end() && --room < 0; }), buyers.end());
	size_t bought = 0;
	for (; bought < buyers.size() && (Int)player->getMoney()->countMoney() >= price; ++bought)
	{
		player->getMoney()->withdraw(price);
		launch(player, buyers[bought], kind);
		if (mine)
			say(buyers[bought], UAEscort_name(kind));
	}
	if (bought)
		UAFeed_bought(player);
	if (mine && bought < buyers.size())
	{
		if (TheEva)
			TheEva->setShouldPlay(EVA_InsufficientFunds);
		if (TheInGameUI)
			TheInGameUI->message("GUI:NotEnoughMoneyToBuild");
	}
}

Int UAEscort_giveAll()
{
	const Fleet all = fleet();
	std::vector<Object *> machines;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (UAEscort_fits(o) && UAHud_side(o->getControllingPlayer()) != 0)
			machines.push_back(o);
	Int n = 0;
	for (Object *machine : machines)
	{
		const Fleet::const_iterator it = all.find(machine->getID());
		Int has = it == all.end() ? 0 : it->second;
		for (Int k = 0; k < UAESCORT_KINDS; ++k)
		{
			const Int kind = (k + (Int)machine->getID()) % UAESCORT_KINDS;
			if (!UAEscort_takes(has, kind) || !UAEscort_drone(machine->getControllingPlayer(), kind))
				continue;
			launch(machine->getControllingPlayer(), machine, kind);
			has |= 1 << kind;
			++n;
		}
	}
	return n;
}

/// Once a second. Every machine of a player mends itself a little: a full repair takes more than eight minutes, so it changes no fight and
/// only saves a survivor a drive home. A guard drone is a real repair man, but hardly while its machine is under fire.
static void mend()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	const Fleet all = fleet();
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!(obj->isKindOf(KINDOF_VEHICLE) || obj->isKindOf(KINDOF_AIRCRAFT)) || obj->isKindOf(KINDOF_DRONE) || obj->isKindOf(KINDOF_PROJECTILE) || obj->isKindOf(KINDOF_STRUCTURE)
			|| obj->isEffectivelyDead() || obj->isDestroyed() || obj->isDisabledByType(DISABLED_UNMANNED) || UAHud_side(obj->getControllingPlayer()) == 0)
			continue;
		BodyModuleInterface *body = obj->getBodyModule();
		if (!body || body->getHealth() >= body->getMaxHealth())
			continue;
		const auto drones = all.find(obj->getID());
		const UnsignedInt *hit = body->getLastDamageTimestamp();
		const Bool fights = hit && *hit != 0xffffffff && frame < *hit + QUIET;
		const Real part = MEND + (drones != all.end() && (drones->second & (1 << UAESCORT_GUARD)) ? (fights ? GUARD_FIGHT : GUARD_QUIET) : 0.0f);
		obj->attemptHealing(body->getMaxHealth() * part, obj);
	}
}

void UAEscort_logicUpdate()
{
	if (TheGameLogic->getFrame() % LOGICFRAMES_PER_SECOND == 11 && TheScriptEngine->getCounter("RzA6Clock"))
		mend();
	if (TheGameLogic->getFrame() % BOT_EVERY != BOT_EVERY / 3)
		return;
	Fleet all;
	Bool known = FALSE;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *player = ThePlayerList->getNthPlayer(i);
		if (!player || player->getPlayerType() != PLAYER_COMPUTER || UAHud_side(player) == 0 || (Int)player->getMoney()->countMoney() < BOT_KEEPS + PRICE[UAESCORT_ROCKET]
			|| (player->uaGetAI() && !UAOtaman::maySpend(*player->uaGetAI(), PRICE[UAESCORT_ROCKET])))
			continue;
		if (!known)
			all = fleet();
		known = TRUE;
		// a machine that fights; each one a drone, no second one
		Object *best = nullptr;
		Int have = 0;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getControllingPlayer() != player || !UAEscort_fits(o) || o->isKindOf(KINDOF_DOZER) || o->isKindOf(KINDOF_HARVESTER) || !o->isAbleToAttack())
				continue;
			if (all.find(o->getID()) != all.end())
				++have;
			else if (!best)
				best = o;
		}
		if (!best || roomIn(all, player) == 0)
			continue;
		const Int kind = have % 3 == 2 ? UAESCORT_ROCKET : have % 3 == 1 ? UAESCORT_SCOUT : UAESCORT_GUARD;
		if (!UAEscort_drone(player, kind))
			continue;
		player->getMoney()->withdraw(PRICE[kind]);
		launch(player, best, kind);
	}
}

//-------------------------------------------------------------------------------------------------
UnicodeString UAEscort_name( Int kind )
{
	return UnicodeString(kind == UAESCORT_SCOUT ? UA_T(L"\u0414\u0440\u043e\u043d-\u0440\u043e\u0437\u0432\u0456\u0434\u043d\u0438\u043a", L"Scout drone")
		: kind == UAESCORT_GUARD ? UA_T(L"\u0414\u0440\u043e\u043d-\u043e\u0445\u043e\u0440\u043e\u043d\u0435\u0446\u044c", L"Guard drone") : UA_T(L"\u0420\u0430\u043a\u0435\u0442\u043d\u0438\u0439 \u0434\u0440\u043e\u043d", L"Rocket drone"));
}

UnicodeString UAEscort_words( Int kind )
{
	return UnicodeString(kind == UAESCORT_SCOUT ? UA_T(L"\u041b\u0435\u0442\u0438\u0442\u044c \u043f\u043e\u043f\u0435\u0440\u0435\u0434\u0443 \u043c\u0430\u0448\u0438\u043d\u0438, \u0434\u0430\u043b\u0435\u043a\u043e \u0431\u0430\u0447\u0438\u0442\u044c \u0456 \u043f\u043e\u043c\u0456\u0447\u0430\u0454 \u043f\u0440\u0438\u0445\u043e\u0432\u0430\u043d\u0438\u0445 \u0432\u043e\u0440\u043e\u0433\u0456\u0432.", L"Flies ahead of the machine, sees far and spots hidden enemies.")
		: kind == UAESCORT_GUARD ? UA_T(L"\u0421\u0442\u0440\u0456\u043b\u044f\u0454 \u0437 \u043a\u0443\u043b\u0435\u043c\u0435\u0442\u0430 \u043f\u043e \u043f\u0456\u0445\u043e\u0442\u0456 \u0439 \u043f\u043e\u0441\u0442\u0456\u0439\u043d\u043e \u043b\u0430\u0433\u043e\u0434\u0438\u0442\u044c \u043c\u0430\u0448\u0438\u043d\u0443. \u041f\u043e\u0437\u0430 \u0431\u043e\u0454\u043c \u043b\u0430\u0433\u043e\u0434\u0438\u0442\u044c \u0437\u043d\u0430\u0447\u043d\u043e \u0448\u0432\u0438\u0434\u0448\u0435.", L"Fires a machine gun at infantry and keeps repairing the machine. Out of a fight it repairs much faster.")
		: UA_T(L"\u0411\u02bc\u0454 \u0440\u0430\u043a\u0435\u0442\u0430\u043c\u0438 \u043f\u043e \u0442\u0435\u0445\u043d\u0456\u0446\u0456, \u044f\u043a\u0443 \u0430\u0442\u0430\u043a\u0443\u0454 \u043c\u0430\u0448\u0438\u043d\u0430.", L"Fires rockets at the vehicles that the machine attacks."));
}
