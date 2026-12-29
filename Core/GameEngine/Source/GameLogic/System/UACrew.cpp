// UA build, Rubizh map: machines without a crew, see UACrew.h.
// Game logic: runs the same way on every computer, no random numbers. The part at the end only draws.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <map>
#include <vector>

#include "Common/ActionManager.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/Drawable.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/View.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UACrew.h"
#include "GameLogic/UASpecOps.h"
#include "GameLogic/Weapon.h"

namespace
{
	const Int SECOND = LOGICFRAMES_PER_SECOND;
	const Real HEAVY = 400.0f;												///< health behind armour (shells of tanks it takes) of a machine whose crew takes two shots
	const Int BOT_EVERY = 2 * SECOND;
	const Real BOT_REACH = 420.0f;										///< so far a bot sends a soldier for a machine
	const UnsignedInt BOT_WALK = 25 * SECOND;
	const Real HUNT_REACH = 520.0f, FLEE_REACH = 360.0f, FLEE_WAY = 200.0f;
	const Int HUNTERS = 3;
	const UnsignedInt HUNT = 10 * SECOND, FLEE = 6 * SECOND;

	std::map<ObjectID, UnsignedInt> s_wounded;				///< heavy machine -> until then the next shot empties it
	struct Errand { ObjectID machine; UnsignedInt until; };
	std::map<ObjectID, Errand> s_errands;							///< soldiers of bots on the way to a machine, and machines that flee
	UnsignedInt s_last = 0;

	Real gap2( const Coord3D& a, const Coord3D& b ) { return sqr(a.x - b.x) + sqr(a.y - b.y); }

	Bool isBot( const Player *p ) { return p && p->getPlayerType() == PLAYER_COMPUTER && UAHud_side(p) != 0; }

	void say( const Object *obj, const WideChar *words, Color colour )
	{
		if (!TheInGameUI || !obj->getDrawable() || obj->getDrawable()->isDrawableEffectivelyHidden())
			return;
		Coord3D pos = *obj->getPosition();
		pos.z += 22.0f;
		TheInGameUI->addFloatingText(UnicodeString(words), &pos, colour);
	}

	/// tanks: one shot only wounds the crew
	Bool heavy( const Object *machine )
	{
		const BodyModuleInterface *body = machine->getBodyModule();		// health alone tells nothing: strong armour comes with less of it
		return body->getMaxHealth() >= HEAVY * max(0.1f, body->uaArmourOnly(DAMAGE_ARMOR_PIERCING, 1.0f));
	}

	/// a soldier who rides inside; the crew of a gun on top is no rider
	Object *rider( const Object *machine )
	{
		const ContainModuleInterface *contain = machine->getContain();
		const ContainedItemsList *list = contain && contain->getContainCount() > 0 ? contain->getContainedItemsList() : nullptr;
		if (list)
			for (Object *o : *list)
				if (o->isKindOf(KINDOF_INFANTRY) && !o->isKindOf(KINDOF_PORTABLE_STRUCTURE) && !o->isKindOf(KINDOF_IGNORED_IN_GUI) && !o->isEffectivelyDead())
					return o;
		return nullptr;
	}

	/// bots answer her shot: soldiers near go and look, light machines near her drive away
	void answer( const Player *bot, const Object *machine, const Object *shooter )
	{
		const Coord3D from = *shooter->getPosition();
		const UnsignedInt now = TheGameLogic->getFrame();
		Int hunters = 0, fled = 0;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			AIUpdateInterface *ai = o->getControllingPlayer() == bot && o->isMobile() && !o->isContained() && !o->isEffectivelyDead() && !UACrew_busy(o->getID()) ? o->getAIUpdateInterface() : nullptr;
			if (!ai || !o->isKindOf(KINDOF_CAN_ATTACK))
				continue;
			const Real d2 = gap2(*o->getPosition(), from);
			if (o->isKindOf(KINDOF_INFANTRY))
			{
				if (hunters < HUNTERS && d2 < sqr(HUNT_REACH) && !o->isKindOf(KINDOF_DOZER))
				{
					ai->aiAttackMoveToPosition(&from, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
					s_errands[o->getID()] = Errand{ INVALID_ID, now + HUNT };
					++hunters;
				}
			}
			else if (o != machine && !heavy(o) && d2 > 1.0f && d2 < sqr(FLEE_REACH) && UACrew_canLose(o))
			{
				const Real part = FLEE_WAY / WWMath::Sqrtf(d2);
				Coord3D to;
				to.set(o->getPosition()->x + (o->getPosition()->x - from.x) * part, o->getPosition()->y + (o->getPosition()->y - from.y) * part, 0.0f);
				Region3D map;
				TheTerrainLogic->getExtent(&map);
				if (to.x < map.lo.x + 80.0f || to.y < map.lo.y + 80.0f || to.x > map.hi.x - 80.0f || to.y > map.hi.y - 80.0f || TheTerrainLogic->isUnderwater(to.x, to.y))
					continue;
				to.z = TheTerrainLogic->getGroundHeight(to.x, to.y);
				ai->aiMoveToPosition(&to, CMD_FROM_AI);
				s_errands[o->getID()] = Errand{ INVALID_ID, now + FLEE };
				++fled;
			}
		}
		if (UASelfTest_on())
			fprintf(stderr, "[CREW] player %d answers the sniper: %d go and look, %d drive away, frame %u\n", bot->getPlayerIndex(), hunters, fled, now);
	}

	/// each empty machine: the nearest free soldier of a bot who may take it runs there
	void sendDrivers()
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		std::vector<Object *> empty;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (UACrew_empty(o) && !o->isEffectivelyDead())
				empty.push_back(o);
		for (Object *machine : empty)
			for (Int side = 1; side <= 2; ++side)
			{
				Object *best = nullptr;
				Real nearest = sqr(BOT_REACH);
				Bool sent = FALSE;
				for (Object *o = TheGameLogic->getFirstObject(); o && !sent; o = o->getNextObject())
				{
					if (!o->isKindOf(KINDOF_INFANTRY) || o->isContained() || o->isEffectivelyDead() || !o->getAIUpdateInterface() || !isBot(o->getControllingPlayer()) || UAHud_side(o->getControllingPlayer()) != side)
						continue;
					const auto it = s_errands.find(o->getID());
					if (it != s_errands.end())
					{
						sent = it->second.machine == machine->getID();
						continue;
					}
					const Real d2 = gap2(*o->getPosition(), *machine->getPosition());
					if (d2 >= nearest || !o->isMobile() || o->isKindOf(KINDOF_DOZER) || o->isKindOf(KINDOF_HARVESTER) || o->isKindOf(KINDOF_MONEY_HACKER) || o->isKindOf(KINDOF_HERO) || UASpecOps_isPrecious(o)
						|| machine->getShroudedStatus(o->getControllingPlayer()->getPlayerIndex()) > OBJECTSHROUD_PARTIAL_CLEAR || !TheActionManager->canEnterObject(o, machine, CMD_FROM_AI, DONT_CHECK_CAPACITY))
						continue;
					nearest = d2;
					best = o;
				}
				if (sent || !best)
					continue;
				best->getAIUpdateInterface()->aiEnter(machine, CMD_FROM_AI);
				s_errands[best->getID()] = Errand{ machine->getID(), now + BOT_WALK };
				if (UASelfTest_on())
					fprintf(stderr, "[CREW] player %d sends %s to the empty %s, %.0f away, frame %u\n", best->getControllingPlayer()->getPlayerIndex(), best->getTemplate()->getName().str(),
						machine->getTemplate()->getName().str(), WWMath::Sqrtf(nearest), now);
			}
	}
}

//-------------------------------------------------------------------------------------------------
Bool UACrew_on() { return TheGameLogic && TheScriptEngine && TheScriptEngine->getCounter("RzA6Clock") != nullptr; }

// a drone whose machine is gone is unmanned for the stock rules too, but nobody can sit in it
Bool UACrew_empty( const Object *machine ) { return machine->isKindOf(KINDOF_VEHICLE) && machine->isDisabledByType(DISABLED_UNMANNED) && !machine->isKindOf(KINDOF_DRONE) && !machine->isKindOf(KINDOF_AIRCRAFT); }

Bool UACrew_canLose( const Object *machine )
{
	return machine && machine->isKindOf(KINDOF_VEHICLE) && !machine->isKindOf(KINDOF_AIRCRAFT) && !machine->isKindOf(KINDOF_DRONE) && !machine->isKindOf(KINDOF_DOZER) && !machine->isKindOf(KINDOF_FS_SUPERWEAPON)
		&& !machine->isKindOf(KINDOF_IMMOBILE) && !machine->isAirborneTarget() && !UACrew_empty(machine);
}

Bool UACrew_busy( ObjectID man )
{
	const auto it = s_errands.find(man);
	return it != s_errands.end() && TheGameLogic->getFrame() < it->second.until;
}

Int UACrew_wounded( const Object *machine )
{
	const auto it = s_wounded.find(machine->getID());
	return it != s_wounded.end() && it->second > TheGameLogic->getFrame() ? (Int)(it->second - TheGameLogic->getFrame()) : 0;
}

void UACrew_logicUpdate()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now != s_last + 1)										// another match or a loaded one
	{
		s_wounded.clear();
		s_errands.clear();
	}
	s_last = now;
	if (now % BOT_EVERY != 11 || !UACrew_on())
		return;
	for (auto it = s_wounded.begin(); it != s_wounded.end(); )
		it = it->second <= now || !TheGameLogic->findObjectByID(it->first) ? s_wounded.erase(it) : std::next(it);
	for (auto it = s_errands.begin(); it != s_errands.end(); )
	{
		const Object *machine = TheGameLogic->findObjectByID(it->second.machine);
		const Bool over = it->second.until <= now || !TheGameLogic->findObjectByID(it->first) || (it->second.machine != INVALID_ID && (!machine || !UACrew_empty(machine)));
		it = over ? s_errands.erase(it) : std::next(it);
	}
	sendDrivers();
}

Bool UACrew_shot( Object *machine, Object *shooter )
{
	if (!UACrew_on())
		return TRUE;
	if (!UACrew_canLose(machine))
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Player *owner = machine->getControllingPlayer();
	const Color warn = GameMakeColor(255, 206, 84, 255), bad = GameMakeColor(255, 120, 96, 255);
	Bool empties = TRUE;
	if (heavy(machine) && UACrew_wounded(machine) == 0)
	{
		s_wounded[machine->getID()] = now + UACREW_AGAIN;
		say(machine, UA_T(L"\u0415\u043a\u0456\u043f\u0430\u0436 \u043f\u043e\u0440\u0430\u043d\u0435\u043d\u043e", L"Crew wounded"), warn);
		empties = FALSE;
	}
	else
	{
		s_wounded.erase(machine->getID());
		if (Object *man = rider(machine))
		{
			machine->getContain()->removeFromContain(man);
			if (shooter)
				shooter->scoreTheKill(man);
			man->kill();
			say(machine, UA_T(L"\u0417\u0430 \u043a\u0435\u0440\u043c\u043e \u0441\u0456\u0432 \u0434\u0435\u0441\u0430\u043d\u0442\u043d\u0438\u043a", L"A passenger took the wheel"), warn);
			empties = FALSE;
		}
		else
			say(machine, UA_T(L"\u0411\u0435\u0437 \u0435\u043a\u0456\u043f\u0430\u0436\u0443!", L"No crew!"), bad);
	}
	if (UASelfTest_on())
		fprintf(stderr, "[CREW] %s of player %d is shot at by %d: %s, frame %u\n", machine->getTemplate()->getName().str(), owner ? owner->getPlayerIndex() : -1, shooter ? (Int)shooter->getID() : 0,
			empties ? "empty" : "keeps its crew", now);
	if (isBot(owner) && shooter)
		answer(owner, machine, shooter);
	return empties;
}

void UACrew_taken( Object *machine, Object *man )
{
	if (!UACrew_on())
		return;
	s_errands.erase(man->getID());
	s_wounded.erase(machine->getID());
	const Player *owner = man->getControllingPlayer();
	const Bool ours = UAHud_side(owner) != 0 && UAHud_side(owner) == UAHud_side(ThePlayerList->getLocalPlayer());
	say(machine, UA_T(L"\u041c\u0430\u0448\u0438\u043d\u0443 \u0437\u0430\u0439\u043d\u044f\u0442\u043e", L"Machine taken"), ours ? GameMakeColor(140, 214, 104, 255) : GameMakeColor(255, 120, 96, 255));
	if (UASelfTest_on())
		fprintf(stderr, "[CREW] %s belongs to player %d now, seated by %s, health %.0f, frame %u\n", machine->getTemplate()->getName().str(), owner ? owner->getPlayerIndex() : -1,
			man->getTemplate()->getName().str(), machine->getBodyModule()->getHealth(), TheGameLogic->getFrame());
}

//-------------------------------------------------------------------------------------------------
// drawing only
const std::vector<UACrewSign>& UACrew_signs()
{
	static std::vector<UACrewSign> s_signs;
	static UnsignedInt s_frame = ~0u;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now == s_frame)
		return s_signs;
	s_frame = now;
	s_signs.clear();
	if (!UACrew_on())
		return s_signs;
	const Player *me = ThePlayerList->getLocalPlayer();
	const Bool looksOn = !me->isPlayerActive();
	std::map<ObjectID, Bool> wanted;
	for (const Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
	{
		if (UACrew_empty(o) && !o->isEffectivelyDead() && (looksOn || o->getShroudedStatus(me->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR))
			s_signs.push_back(UACrewSign{ o->getID(), *o->getPosition(), (UnsignedInt)GameMakeColor(236, 236, 228, 255) });
	}
	if (s_signs.empty() || looksOn)
		return s_signs;
	for (const Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (o->isKindOf(KINDOF_INFANTRY) && o->getControllingPlayer() == me && o->getAI())
			if (const Object *to = const_cast<AIUpdateInterface *>(o->getAI())->getEnterTarget())
				wanted[to->getID()] = TRUE;
	for (UACrewSign& s : s_signs)
		if (wanted.count(s.id))
			s.colour = me->getPlayerColor() | 0xff000000u;
	return s_signs;
}

namespace
{
	const Image *picture( const char *name, const Image *& kept )
	{
		if (!kept)
			kept = TheMappedImageCollection->findImageByName(name);
		return kept;
	}

	/// above the middle of the health bar
	void sign( const Object *obj, const Image *image, Color colour, Int size, Real k )
	{
		const Drawable *drawable = obj->getDrawable();
		IRegion2D bar;
		if (!drawable || !image || drawable->isDrawableEffectivelyHidden() || !drawable->uaBarPlace(&bar))
			return;
		const Int x = (bar.lo.x + bar.hi.x) / 2, y = bar.hi.y - (Int)(16.0f * k) - size;	// above the plates of armour that lie on the bar
		TheDisplay->drawImage(image, x - size / 2, y, x - size / 2 + size, y + size, colour);
	}
}

void UACrew_draw()
{
	if (!UACrew_on())
		return;
	static const Image *s_wheel = nullptr, *s_mark = nullptr;
	const Real k = UAHud_scale();
	for (const UACrewSign& s : UACrew_signs())
		if (const Object *obj = TheGameLogic->findObjectByID(s.id))
			sign(obj, picture("UA_SignEmpty", s_wheel), s.colour, max(18, (Int)(28.0f * k + 0.5f)), k);
	const Player *me = ThePlayerList->getLocalPlayer();
	const Int side = UAHud_side(me);
	for (const UASpecMark& m : UASpecOps_marks())
	{
		const Object *o = TheGameLogic->findObjectByID(m.target);
		if (o && (!me->isPlayerActive() || (m.side == side && o->getShroudedStatus(me->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR)))
			sign(o, picture("UA_HFxMark", s_mark), GameMakeColor(255, 255, 255, 255), max(16, (Int)(24.0f * k + 0.5f)), k);
	}
}
