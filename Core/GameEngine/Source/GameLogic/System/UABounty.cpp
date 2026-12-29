// UA build, Rubizh map: money for what is destroyed, see UABounty.h. The table for people: tools/bounty/README.md

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <map>

#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ScoreKeeper.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAKills.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/UABounty.h"
#include "GameLogic/UAEscort.h"
#include "GameLogic/UAGate.h"
#include "GameLogic/UALevels.h"
#include "GameLogic/UASandbox.h"
#include "GameLogic/UATrench.h"

namespace
{
	const UnsignedInt SECOND = LOGICFRAMES_PER_SECOND;

	// ---- percent of the price
	const Int USUAL = 10;
	const Int STAR = 3;								///< for every rank of its crew
	const Int LEVEL = 1;							///< for every level of its army after the first, vehicles only: a level makes only them stronger
	const Int BOUGHT = 3;							///< for everything bought for this very machine: net, jammer, drone, upgrade
	const Int MOST = 25;
	const Int WAVE_MAN = 6, WAVE_MACHINE = 20;	///< $ for the troops of the lanes: their templates have no price. The same for both sides
	const Int LEAST = 5;							///< $ for something of a player

	// ---- help
	const Int FRIEND = 33;						///< percent of the sum, on top
	const Int WORKED = 20;						///< percent of all damage that players of this side did
	const UnsignedInt FRESH = 30 * SECOND;		///< damage counts for so long after the last hit

	// ---- who is behind
	const Int BEHIND = 60, AHEAD = 30;		///< percent more and less at most
	const Int EVEN = 10, FAR_BEHIND = 100;	///< the stronger side has so many percent more: up to here nothing, from here on all of it
	const Int CUSHION = 4000;					///< $ added to both, so that the first tank of a match decides nothing
	const Int TRENCH = 400, TOWER = 800;	///< $ that a standing trench and gate tower count for
	const UnsignedInt LOOK = 2 * SECOND;

	struct Hits
	{
		Real done[MAX_PLAYER_COUNT];
		UnsignedInt last;
		Hits() : last(0) { for (Real& d : done) d = 0.0f; }
	};
	std::map<ObjectID, Hits> s_hits;			///< not saved, a loaded game starts anew
	Int s_share[3] = { 100, 100, 100 };
	Int s_paid[MAX_PLAYER_COUNT] = {}, s_waves[MAX_PLAYER_COUNT] = {}, s_extra[MAX_PLAYER_COUNT] = {};	///< only counted, for the self-test

	Bool plays( const Player *p ) { return p && p->isPlayerActive() && UAHud_side(p) != 0; }

	void look()
	{
		Int worth[3] = { 0, CUSHION, CUSHION };
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->isEffectivelyDead())
				continue;
			if (UAGate_isTower(obj))
				worth[UAHud_sideOfObject(obj)] += TOWER;
			else if (obj->isMobile() && obj->isKindOf(KINDOF_CAN_ATTACK) && !obj->isKindOf(KINDOF_PROJECTILE) && !obj->isKindOf(KINDOF_STRUCTURE))
				if (const Int side = UAHud_side(obj->getControllingPlayer()))
					worth[side] += obj->getTemplate()->calcCostToBuild(obj->getControllingPlayer());
		}
		const UATrenchPlace *places = nullptr;
		for (Int i = 0, n = UATrench_all(&places); i < n; ++i)
			if (places[i].holder != 0)
				worth[places[i].holder] += TRENCH;
		const Int weak = worth[1] < worth[2] ? 1 : 2, strong = 3 - weak;
		const Int more = (worth[strong] - worth[weak]) / max(1, worth[weak] / 100);
		const Int part = clamp(0, more - EVEN, FAR_BEHIND - EVEN);
		s_share[weak] = 100 + BEHIND * part / (FAR_BEHIND - EVEN) / 10 * 10;		// in steps of ten, so that the number on the screen does not tremble
		s_share[strong] = 100 - AHEAD * part / (FAR_BEHIND - EVEN) / 10 * 10;
		if (UASelfTest_on() && TheGameLogic->getFrame() % (60 * SECOND) < LOOK)
		{
			fprintf(stderr, "[BOUNTY] minute %d worth W %d E %d share W %d E %d:", (Int)(TheGameLogic->getFrame() / (60 * SECOND)), worth[1], worth[2], s_share[1], s_share[2]);
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
				if (Player *p = ThePlayerList->getNthPlayer(i))
					if (UAHud_side(p) != 0)
						fprintf(stderr, " p%d side %d kills %d waves %d help %d of all %d;", i, UAHud_side(p), s_paid[i], s_waves[i], s_extra[i], p->getScoreKeeper()->getTotalMoneyEarned());
			fprintf(stderr, "\n");
		}
	}

	Int boughtFor( const Object *victim )
	{
		Int n = (victim->uaHasCage() ? 1 : 0) + (victim->uaHasJammer() ? 1 : 0);
		for (Int kinds = UAEscort_has(victim); kinds; kinds &= kinds - 1)
			++n;
		if (victim->getObjectCompletedUpgradeMask().any())
			for (const UpgradeTemplate *u = TheUpgradeCenter->firstUpgradeTemplate(); u; u = u->friend_getNext())
				if (u->getUpgradeType() == UPGRADE_TYPE_OBJECT && victim->getObjectCompletedUpgradeMask().testForAny(u->getUpgradeMask()) && u->calcCostToBuild(victim->getControllingPlayer()) > 0)
					++n;
		return n;
	}

	void pay( Player *player, Int sum )
	{
		player->getMoney()->deposit(sum, FALSE, FALSE);
		player->getScoreKeeper()->addMoneyEarned(sum);
	}
}

Bool UABounty_on() { return !UASandbox_on(); }		// elsewhere nobody has a side, so nobody is paid. Never ask here what the screen shows

Int UABounty_share( Int side ) { return side == 1 || side == 2 ? s_share[side] : 100; }

Int UABounty_percent( const Object *victim )
{
	const Player *loser = victim ? victim->getControllingPlayer() : nullptr;
	if (!loser)
		return 0;
	if (UAHud_side(loser) == 0)
		return 0;
	Int percent = USUAL + STAR * (Int)victim->getVeterancyLevel();
	if (!victim->isKindOf(KINDOF_STRUCTURE))
		percent += BOUGHT * boughtFor(victim);
	if (victim->isKindOf(KINDOF_VEHICLE) && UALevels_on())
		percent += LEVEL * max(0, UALevels_level(loser) - 1);
	return min(percent, MOST);
}

//-------------------------------------------------------------------------------------------------
void UABounty_hit( const Object *victim, const Object *source, Real amount )
{
	const Player *who = source ? source->getControllingPlayer() : nullptr;
	if (amount <= 0.0f || !victim || !who || source == victim)
		return;
	const Int side = UAHud_side(who), other = UAHud_side(victim->getControllingPlayer());
	if (side == 0 || other != 3 - side)
		return;
	Hits& h = s_hits[victim->getID()];
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame - h.last > FRESH)
		h = Hits();
	h.last = frame;
	h.done[who->getPlayerIndex()] += amount;
}

void UABounty_killed( Object *killer, const Object *victim, UnsignedInt helped )
{
	Player *shooter = killer ? killer->getControllingPlayer() : nullptr;
	const Player *loser = victim ? victim->getControllingPlayer() : nullptr;
	const Int side = killer && UABounty_on() ? UAHud_sideOfObject(killer) : 0;
	if (side == 0 || !loser || victim->isKindOf(KINDOF_PROJECTILE) || victim->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return;
	const Int theirs = UAHud_side(loser);
	if (theirs == side)
		return;
	if (theirs == 0)
	{
		// troops of the lanes: not one's own ones, not the map's people and buildings (those have their own rewards)
		if (UAHud_sideOfObject(victim) != 3 - side || !plays(shooter) || !(victim->isKindOf(KINDOF_INFANTRY) || victim->isKindOf(KINDOF_VEHICLE)))
			return;
		const Int sum = victim->isKindOf(KINDOF_VEHICLE) ? WAVE_MACHINE : WAVE_MAN;
		pay(shooter, sum);
		s_waves[shooter->getPlayerIndex()] += sum;
		UAKills_add(killer, victim, shooter, sum);
		return;
	}
	const Int price = victim->getTemplate()->calcCostToBuild(const_cast<Player *>(loser)), percent = UABounty_percent(victim);
	if (price <= 0 || percent <= 0)
		return;																		// a decoy, a wreck, a part of something: no money and no line
	const Int sum = max(LEAST, price * percent / 100 * s_share[side] / 100);

	// who did how much of it
	Hits hits;
	const std::map<ObjectID, Hits>::iterator it = s_hits.find(victim->getID());
	if (it != s_hits.end())
	{
		if (TheGameLogic->getFrame() - it->second.last <= FRESH)
			hits = it->second;
		s_hits.erase(it);
	}
	Real all = 0.0f;
	Int best = -1;
	for (Int i = 0; i < ThePlayerList->getPlayerCount() && i < MAX_PLAYER_COUNT; ++i)
	{
		const Player *p = ThePlayerList->getNthPlayer(i);
		if (hits.done[i] <= 0.0f || !plays(p) || UAHud_side(p) != side)
			hits.done[i] = 0.0f;
		all += hits.done[i];
		if (hits.done[i] > 0.0f && (best < 0 || hits.done[i] > hits.done[best]))
			best = i;
	}
	Player *paid = plays(shooter) ? shooter : best >= 0 ? ThePlayerList->getNthPlayer(best) : nullptr;		// a trench only finished it
	UAKills_add(killer, victim, paid, paid ? sum : 0);
	if (!paid)
		return;
	pay(paid, sum);
	s_paid[paid->getPlayerIndex()] += sum;
	if (UASelfTest_on())
		fprintf(stderr, "[BOUNTY] frame %u player %d gets %d: %s of %d, %d %%, share %d, by %s\n", TheGameLogic->getFrame(), paid->getPlayerIndex(), sum,
			victim->getTemplate()->getName().str(), price, percent, s_share[side], killer->getTemplate()->getName().str());
	const Int part = sum * FRIEND / 100;
	if (part < LEAST)
		return;
	for (Int i = 0; i < ThePlayerList->getPlayerCount() && i < MAX_PLAYER_COUNT; ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (p == paid || (helped & (1u << i)) || hits.done[i] <= 0.0f || hits.done[i] * 100.0f < all * WORKED)
			continue;
		pay(p, part);
		s_extra[i] += part;
		UAKills_helped(killer, victim, p, part);
	}
}

//-------------------------------------------------------------------------------------------------
void UABounty_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	const Bool jumped = frame != s_last + 1;		// another match or a loaded one
	s_last = frame;
	if (frame < 5 || jumped)
	{
		s_hits.clear();
		s_share[1] = s_share[2] = 100;
		memset(s_paid, 0, sizeof(s_paid));
		memset(s_waves, 0, sizeof(s_waves));
		memset(s_extra, 0, sizeof(s_extra));
	}
	if (!UABounty_on())
		return;
	if (frame % LOOK == 31)
		look();
	if (frame % (10 * SECOND) == 47)
		for (std::map<ObjectID, Hits>::iterator it = s_hits.begin(); it != s_hits.end();)
			if (frame - it->second.last > FRESH || !TheGameLogic->findObjectByID(it->first))
				it = s_hits.erase(it);
			else
				++it;
}
