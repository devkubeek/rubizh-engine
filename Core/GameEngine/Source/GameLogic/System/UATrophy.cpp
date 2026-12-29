// UA build, Rubizh map: the trait of Ukraine, see UATrophy.h.
// Wrecks of ordinary vehicles of the enemy lie longer than others. The headquarters sends a tractor to the one nearest to the chosen place;
// the tractor tows it home, and there the vehicle is ours with half of its health. On the way both can be shot.
// Game logic: runs the same way on every computer, no random numbers. Not saved: after loading a tractor with nothing to do goes home.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <vector>

#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Mouse.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UATrophy.h"
#include "GameLogic/UABridgeHoles.h"

namespace
{
	const char *const ORDER = "UA_OrderTrophy", *const TRACTOR = "UA_TowTractor", *const ARMY = "GLAToxinGeneral";
	const UnsignedInt SECOND = LOGICFRAMES_PER_SECOND;
	const UnsignedInt LIES = 120 * SECOND, SETTLES = 8 * SECOND, GIVES_UP = 300 * SECOND;		///< a trophy can be fetched so long; its wreck must have appeared by then; a tractor that never arrives
	const Int PRICE = 300, BOT_SPARE = 100, MOST = 6;								///< of the order; what a bot keeps; wrecks that wait for one side
	const Int CHEAP = 400, DEAR = 2600;																///< worth of a vehicle that can be a trophy
	const Real PICK = 220.0f, HOOK = 45.0f, HOME = 135.0f, ROPE = 8.0f, POINTED = 30.0f;
	const Real TOWED_HEALTH = 0.35f, HOME_HEALTH = 0.5f, SLOWER = 0.75f;
	const UnsignedInt BOT_FROM = 3 * 60 * SECOND;

	/// a vehicle of side `loser` that was destroyed. The wreck is another object, it comes a little later
	struct Trophy { ObjectID victim, wreck, tractor; const ThingTemplate *plan; Int loser; Coord3D at; Real angle; UnsignedInt began; };
	struct Job { ObjectID tractor, home, load; UnsignedInt began; };
	std::vector<Trophy> s_trophies;
	std::vector<Job> s_jobs;
	Bool s_told = FALSE;																							///< the player at this computer has read once what can be done

	Bool alive( const Object *obj ) { return obj && !obj->isEffectivelyDead() && !obj->isDestroyed(); }
	Real flat( const Coord3D& a, const Coord3D& b ) { return sqrtf(sqr(a.x - b.x) + sqr(a.y - b.y)); }
	Bool ours( const Player *p ) { return p && p->getPlayerTemplate() && p->getPlayerTemplate()->getSide() == ARMY; }

	/// somebody of the other side who could fetch it
	Bool wanted( Int loser )
	{
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			const Player *p = ThePlayerList->getNthPlayer(i);
			if (ours(p) && UAHud_side(p) == 3 - loser)
				return TRUE;
		}
		return FALSE;
	}

	/// no trophy: launchers of superweapons, builders, drones, aircraft, what sits in something
	Bool ordinary( const Object *obj )
	{
		if (!obj->isKindOf(KINDOF_VEHICLE) || obj->isKindOf(KINDOF_AIRCRAFT) || obj->isKindOf(KINDOF_DRONE) || obj->isKindOf(KINDOF_DOZER) || obj->isKindOf(KINDOF_HARVESTER) || obj->isKindOf(KINDOF_FS_SUPERWEAPON)
			|| obj->isContained() || obj->isAirborneTarget() || !obj->getAI() || !obj->getBodyModule())
			return FALSE;
		const Int price = obj->getTemplate()->friend_getBuildCost();
		return price >= CHEAP && price <= DEAR;
	}

	Trophy *nearest( const Coord3D& at, Real range, Int side )
	{
		Trophy *best = nullptr;
		for (Trophy& t : s_trophies)
			if (t.wreck != INVALID_ID && t.tractor == INVALID_ID && t.loser == 3 - side && flat(t.at, at) < range)
			{
				best = &t;
				range = flat(t.at, at);
			}
		return best;
	}

	Trophy *trophyOf( ObjectID tractor )
	{
		for (Trophy& t : s_trophies)
			if (t.tractor == tractor)
				return &t;
		return nullptr;
	}

	void mark( Object *obj, const WideChar *words )
	{
		if (Drawable *draw = obj ? obj->getDrawable() : nullptr)
		{
			if (words)
				draw->setCaptionText(UnicodeString(words));
			else
				draw->clearCaptionText();
		}
	}

	/// words above every wreck fill the picture of a large battle: only while the order is aimed, or under the pointer. Drawing only
	Bool wantsWords( const Coord3D& at )
	{
		if (UAHud_aimsOrder())
			return TRUE;
		Coord3D ground;
		return TheMouse && TheTacticalView && TheTacticalView->screenToTerrain(&TheMouse->getMouseStatus()->pos, &ground) && flat(ground, at) < POINTED;
	}

	/// finds the wreck of a destroyed vehicle; FALSE = it is no trophy any more
	Bool settle( Trophy& t )
	{
		const UnsignedInt age = TheGameLogic->getFrame() - t.began;
		if (t.wreck == INVALID_ID)
		{
			if (const Object *victim = TheGameLogic->findObjectByID(t.victim))
			{
				t.at = *victim->getPosition();
				t.angle = victim->getOrientation();
			}
			Real range = 40.0f;
			for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				if (!obj->isKindOf(KINDOF_HULK) || obj->isDestroyed() || flat(*obj->getPosition(), t.at) >= range)
					continue;
				const ObjectID id = obj->getID();
				if (std::any_of(s_trophies.begin(), s_trophies.end(), [id]( const Trophy& o ) { return o.wreck == id; }))
					continue;
				range = flat(*obj->getPosition(), t.at);
				t.wreck = id;
			}
			return age < SETTLES || t.wreck != INVALID_ID;
		}
		Object *wreck = TheGameLogic->findObjectByID(t.wreck);
		if (!wreck || wreck->isDestroyed())
			return FALSE;
		t.at = *wreck->getPosition();
		const Player *local = ThePlayerList->getLocalPlayer();
		const Bool over = age > LIES && t.tractor == INVALID_ID;
		if (ours(local) && UAHud_side(local) == 3 - t.loser)
		{
			if (!s_told)
				UAFeed_say(UAFEED_GOOD, FALSE, UnicodeString(UA_T(L"\u041f\u0456\u0434\u0431\u0438\u0442\u0443 \u0432\u043e\u0440\u043e\u0436\u0443 \u043c\u0430\u0448\u0438\u043d\u0443 \u043c\u043e\u0436\u043d\u0430 \u0437\u0430\u0431\u0440\u0430\u0442\u0438 \u0442\u0440\u0430\u043a\u0442\u043e\u0440\u043e\u043c: \u043c\u0430\u0433\u0430\u0437\u0438\u043d, \u0440\u044f\u0434 \u0441\u0432\u043e\u0454\u0457 \u0430\u0440\u043c\u0456\u0457", L"A tractor can fetch a knocked out enemy vehicle: shop, the row of your army")));
			s_told = TRUE;
			UnicodeString words;
			if (t.tractor != INVALID_ID)
				words.set(UA_T(L"\u0417\u0430 \u0442\u0440\u043e\u0444\u0435\u0454\u043c \u0457\u0434\u0443\u0442\u044c", L"Trophy: tractor on its way"));
			else
				words.format(UA_T(L"\u0422\u0440\u043e\u0444\u0435\u0439: %d \u0441", L"Trophy: %d s"), over ? 0 : (Int)((LIES - age) / SECOND) + 1);
			mark(wreck, over || !wantsWords(t.at) ? nullptr : words.str());
		}
		return !over;
	}

	/// the wreck becomes the vehicle again, on the rope and with nobody in it
	void hook( Job& job, Object *tractor, Trophy& t )
	{
		Player *p = tractor->getControllingPlayer();
		Object *wreck = TheGameLogic->findObjectByID(t.wreck);
		Object *load = p ? TheThingFactory->newObject(t.plan, p->getDefaultTeam()) : nullptr;
		if (!load)
			return;
		Coord3D at = t.at;
		at.z = UABridge_top(at.x, at.y);
		load->setPosition(&at);
		load->setOrientation(t.angle);
		load->setProducer(tractor);
		load->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS));
		if (BodyModuleInterface *body = load->getBodyModule())
			body->setInitialHealth(REAL_TO_INT(100.0f * TOWED_HEALTH));
		job.load = load->getID();
		if (AIUpdateInterface *ai = tractor->getAIUpdateInterface())
			ai->ignoreObstacle(load);
		if (wreck)
			TheGameLogic->destroyObject(wreck);
		if (UASelfTest_on())
			fprintf(stderr, "[TROPHY] %s on the rope, frame %d\n", t.plan->getName().str(), (Int)TheGameLogic->getFrame());
	}

	/// it follows like a trailer
	void tow( const Object *tractor, Object *load )
	{
		const Coord3D front = *tractor->getPosition();
		Coord3D at = *load->getPosition();
		const Real length = tractor->getGeometryInfo().getMajorRadius() + load->getGeometryInfo().getMajorRadius() + ROPE;
		Coord2D way;
		way.x = front.x - at.x;
		way.y = front.y - at.y;
		const Real d = sqrtf(way.x * way.x + way.y * way.y);
		load->setDisabledUntil(DISABLED_FREEFALL, TheGameLogic->getFrame() + 5);
		if (d <= length)
			return;
		at.x = front.x - way.x / d * length;
		at.y = front.y - way.y / d * length;
		at.z = TheTerrainLogic->getLayerHeight(at.x, at.y, tractor->getLayer());
		load->setLayer(tractor->getLayer());
		load->setPosition(&at);
		load->setOrientation(way.toAngle());
	}

	/// FALSE = the job is over
	Bool work( Job& job )
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		Object *tractor = TheGameLogic->findObjectByID(job.tractor);
		Object *load = TheGameLogic->findObjectByID(job.load);
		if (!alive(tractor))
		{
			if (alive(load))
				load->kill();																	// nobody drives it, it burns where it stands
			return FALSE;
		}
		if (job.load != INVALID_ID && !alive(load))
			job.load = INVALID_ID;
		Object *home = TheGameLogic->findObjectByID(job.home);
		AIUpdateInterface *ai = tractor->getAIUpdateInterface();
		Trophy *t = job.load == INVALID_ID ? trophyOf(job.tractor) : nullptr;
		if (!ai || frame > job.began + GIVES_UP)
		{
			if (alive(load))
				load->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS));
			TheGameLogic->destroyObject(tractor);
			return FALSE;
		}
		if (t && flat(*tractor->getPosition(), t->at) < HOOK + tractor->getGeometryInfo().getMajorRadius())
		{
			hook(job, tractor, *t);
			const ObjectID id = job.tractor;
			s_trophies.erase(std::remove_if(s_trophies.begin(), s_trophies.end(), [id]( const Trophy& o ) { return o.tractor == id; }), s_trophies.end());
			ai->aiIdle(CMD_FROM_AI);
			return TRUE;
		}
		if (load)
			tow(tractor, load);
		if (!t && alive(home) && flat(*tractor->getPosition(), *home->getPosition()) < HOME)
		{
			if (load)
			{
				load->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS));
				if (BodyModuleInterface *body = load->getBodyModule())
					body->setInitialHealth(REAL_TO_INT(100.0f * HOME_HEALTH));
				if (tractor->getControllingPlayer() == ThePlayerList->getLocalPlayer())
				{
					UnicodeString words;
					words.format(UA_T(L"\u0422\u0440\u043e\u0444\u0435\u0439 \u043d\u0430\u0448: %ls", L"The trophy is ours: %ls"), load->getTemplate()->getDisplayName().str());
					UAFeed_say(UAFEED_GOOD, FALSE, words);
				}
				if (UASelfTest_on())
					fprintf(stderr, "[TROPHY] %s is ours, frame %d\n", load->getTemplate()->getName().str(), (Int)frame);
			}
			TheGameLogic->destroyObject(tractor);
			return FALSE;
		}
		if ((frame + job.tractor) % 15 == 0 && ai->isIdle())						// an order of the player comes first, then it goes on by itself
		{
			if (!t && !alive(home))																// the headquarters is gone: it stays where it is, the load too
			{
				if (load)
					load->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_NO_COLLISIONS));
				return FALSE;
			}
			const Coord3D to = t ? t->at : *home->getPosition();
			ai->aiMoveToPosition(&to, CMD_FROM_AI);
		}
		return TRUE;
	}

	void askBots()
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (s_trophies.empty() || frame < BOT_FROM)
			return;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			const Player *p = obj->getControllingPlayer();
			if (!ours(p) || p->getPlayerType() != PLAYER_COMPUTER || !obj->isKindOf(KINDOF_COMMANDCENTER) || !alive(obj) || obj->isDisabled()
				|| obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
				continue;
			const Trophy *t = nearest(*obj->getPosition(), 1e9f, UAHud_side(p));
			if (t && UASelfTest_on())
				fprintf(stderr, "[TROPHY] bot %d sees %s, has %d, frame %d\n", p->getPlayerIndex(), t->plan->getName().str(), (Int)p->getMoney()->countMoney(), (Int)frame);
			if ((Int)p->getMoney()->countMoney() < PRICE + BOT_SPARE)
				continue;
			for (BehaviorModule **m = obj->getBehaviorModules(); t && *m; ++m)
			{
				SpecialPowerModuleInterface *power = (*m)->getSpecialPower();
				if (!power || !power->getSpecialPowerTemplate() || power->getSpecialPowerTemplate()->getName() != ORDER || !power->isReady())
					continue;
				const Coord3D at = t->at;
				power->doSpecialPowerAtLocation(&at, INVALID_ANGLE, COMMAND_FIRED_BY_SCRIPT);
				break;
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
Bool UATrophy_finds( const Player *player, const SpecialPowerTemplate *power, const Coord3D& where )
{
	return !power || power->getName() != ORDER || nearest(where, PICK, UAHud_side(player)) != nullptr;
}

void UATrophy_launched( Object *from, const SpecialPowerTemplate *power, const Coord3D *at )
{
	Player *p = from && at && power && power->getName() == ORDER ? from->getControllingPlayer() : nullptr;
	if (!p)
		return;
	const Bool poor = (Int)p->getMoney()->countMoney() < PRICE;
	Trophy *t = nearest(*at, p->getPlayerType() == PLAYER_COMPUTER ? 1e9f : PICK, UAHud_side(p));
	const ThingTemplate *plan = TheThingFactory->findTemplate(TRACTOR, FALSE);
	if (poor || !t || !plan)
	{
		if (SpecialPowerModuleInterface *module = from->getSpecialPowerModule(power))
			module->setReadyFrame(TheGameLogic->getFrame());				// nothing has started: the order stays ready
		if (p == ThePlayerList->getLocalPlayer())
			UAFeed_say(UAFEED_BAD, TRUE, UnicodeString(poor ? UA_T(L"\u0411\u0440\u0430\u043a\u0443\u0454 \u0433\u0440\u043e\u0448\u0435\u0439 \u043d\u0430 \u0442\u0440\u0430\u043a\u0442\u043e\u0440", L"Not enough money for the tractor")
				: UA_T(L"\u0422\u0443\u0442 \u043d\u0435\u043c\u0430\u0454 \u043f\u0456\u0434\u0431\u0438\u0442\u043e\u0457 \u0432\u043e\u0440\u043e\u0436\u043e\u0457 \u0442\u0435\u0445\u043d\u0456\u043a\u0438", L"No knocked out enemy vehicle here")));
		return;
	}
	Object *tractor = TheThingFactory->newObject(plan, p->getDefaultTeam());
	if (!tractor)
		return;
	p->getMoney()->withdraw(PRICE);
	const Coord3D home = *from->getPosition();
	const Real d = max(1.0f, flat(home, t->at)), out = min(d, HOME - 40.0f);
	Coord3D start = home;
	start.x += (t->at.x - home.x) / d * out;
	start.y += (t->at.y - home.y) / d * out;
	start.z = TheTerrainLogic->getGroundHeight(start.x, start.y);
	Coord2D way;
	way.x = t->at.x - home.x;
	way.y = t->at.y - home.y;
	tractor->setPosition(&start);
	tractor->setOrientation(way.toAngle());
	tractor->setProducer(from);
	t->tractor = tractor->getID();
	s_jobs.push_back(Job{ tractor->getID(), from->getID(), INVALID_ID, TheGameLogic->getFrame() });
	if (AIUpdateInterface *ai = tractor->getAIUpdateInterface())
		ai->aiMoveToPosition(&t->at, CMD_FROM_AI);
	if (UASelfTest_on())
		fprintf(stderr, "[TROPHY] tractor for %s, way %.0f, frame %d\n", t->plan->getName().str(), d, (Int)TheGameLogic->getFrame());
}

Int UATrophy_price( const SpecialPowerTemplate *power ) { return power && power->getName() == ORDER ? PRICE : 0; }

void UATrophy_killed( const Object *victim )
{
	const Int loser = victim ? UAHud_sideOfObject(victim) : 0;
	if ((loser != 1 && loser != 2) || !ordinary(victim) || !wanted(loser))
		return;
	Int lying = 0;
	size_t oldest = s_trophies.size();
	for (size_t i = 0; i < s_trophies.size(); ++i)
		if (s_trophies[i].loser == loser && s_trophies[i].tractor == INVALID_ID)
		{
			if (lying++ == 0)
				oldest = i;
		}
	if (lying >= MOST)
	{
		mark(TheGameLogic->findObjectByID(s_trophies[oldest].wreck), nullptr);
		s_trophies.erase(s_trophies.begin() + oldest);
	}
	if (UASelfTest_on())
		fprintf(stderr, "[TROPHY] %s destroyed, frame %d\n", victim->getTemplate()->getName().str(), (Int)TheGameLogic->getFrame());
	s_trophies.push_back(Trophy{ victim->getID(), INVALID_ID, INVALID_ID, victim->getTemplate(), loser, *victim->getPosition(), victim->getOrientation(), TheGameLogic->getFrame() });
}

Bool UATrophy_holds( const Object *wreck )
{
	if (s_trophies.empty() || !wreck->isKindOf(KINDOF_HULK))
		return FALSE;
	const ObjectID id = wreck->getID();
	return std::any_of(s_trophies.begin(), s_trophies.end(), [id]( const Trophy& t ) { return t.wreck == id; });
}

Real UATrophy_speed( const Object *obj )
{
	for (const Job& job : s_jobs)
		if (job.tractor == obj->getID() && job.load != INVALID_ID)
			return SLOWER;
	return 1.0f;
}

void UATrophy_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	if (frame != s_last + 1)										// another match or a loaded one
	{
		s_trophies.clear();
		s_jobs.clear();
		s_told = FALSE;
	}
	s_last = frame;
	if (frame % 10 == 7)
		for (size_t i = 0; i < s_trophies.size(); )
		{
			if (s_trophies[i].tractor != INVALID_ID && !alive(TheGameLogic->findObjectByID(s_trophies[i].tractor)))
				s_trophies[i].tractor = INVALID_ID;				// the tractor was destroyed on its way there
			if (settle(s_trophies[i]))
				++i;
			else
				s_trophies.erase(s_trophies.begin() + i);
		}
	for (size_t i = 0; i < s_jobs.size(); )
	{
		if (work(s_jobs[i]))
			++i;
		else
			s_jobs.erase(s_jobs.begin() + i);
	}
	if (frame % (5 * SECOND) == 67)
		askBots();
}
