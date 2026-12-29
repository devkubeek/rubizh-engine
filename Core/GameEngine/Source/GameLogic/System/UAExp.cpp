// UA build, Rubizh map: experience of the armies, see UAExp.h. The table of all amounts for people: /tools/levels/EXPERIENCE.md

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAMoney.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/UASandbox.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UAExp.h"
#include "GameLogic/UALevels.h"

namespace
{
	const UnsignedInt SECOND = LOGICFRAMES_PER_SECOND;

	// ---- kills, percent
	const Int KILL = 7;									///< of the price
	const Int GUN = 125;								///< guns, launchers and air defence are worth more
	const Int BUILDING = 50;						///< it does not run away
	const Int WAVE = 50;								///< the troops of the lanes
	const Int STAR = 20;								///< more for every rank of the victim
	const Int HIGHER = 25;							///< more for every level that its army is ahead: nobody runs away for good
	const Int FRIEND = 33;							///< for a friend who helped or stood near; nothing is taken from the shooter
	const Int LEAST = 5;
	const Real NEAR_ = 300.0f;

	// ---- what a level gives, percent for every level after the first
	const Int HIT = 8, HEALTH = 10;

	// ---- farming, for one box
	const Int BOX_HOME = 1, BOX_FIELD = 4, BOX_FOREST = 10, BOX_ENEMY_FOREST = 15;
	const Real HOME = 1150.0f;					///< from the headquarters
	const char *const FOREST = "UA_RubizhForestPile";

	const Int TRENCH_TAKEN = 100;
	const Int RAID = 20;								///< dollars of a raid for one point
	const UnsignedInt AGAIN = 5 * 60 * SECOND;		///< the same place pays the same side once in this time

	enum Way { BY_KILL, BY_FRIEND, BY_BOX, BY_CRATE, BY_PLACE, WAYS };
	const char *const WAY_NAMES[WAYS] = { "kills", "friends", "boxes", "crates", "places" };

	struct Worth { const char *name; Int points; };
	/// buildings of the map have no price
	const Worth KILLS[] =
	{
		{ "UA_RubizhFort", 60 }, { "UA_RubizhOkop", 60 }, { "UA_RubizhGateFort", 150 }, { "UA_RubizhGateFortB", 150 }, { "UA_RubizhPost", 120 },
		{ "UA_AfPillbox", 60 }, { "UA_AfSam", 60 },
	};
	const Worth PLACES[] = { { "UA_TwDerrick", 120 }, { "UA_CornerRadar", 100 }, { "UA_CornerGun", 100 }, { "UA_FordShop", 100 } };
	/// those of the airfield are for every friend who stands near
	const Worth CRATES[] =
	{
		{ "UA_DropMoney", 100 }, { "UA_DropHeal", 60 }, { "UA_DropTank", 60 },
		{ "UA_AfCrateMoneyS", 150 }, { "UA_AfCrateMoneyM", 250 }, { "UA_AfCrateMoneyL", 300 },
	};

	std::map<ObjectID, Int> s_load;			///< experience that a truck carries
	std::map<UnsignedInt, UnsignedInt> s_paid;		///< place and side: pays again from this frame
	Int s_works[MAX_PLAYER_COUNT] = {};		///< only counted, nothing in the match depends on it
	Int s_sum[MAX_PLAYER_COUNT][WAYS] = {};
	UnsignedInt s_shared = 0;						///< who already has a share of the last kill
	Coord3D s_home[3] = {};
	Bool s_homes = FALSE;

	template <size_t N> Int find( const Worth (&list)[N], const Object *obj )
	{
		for (const Worth& w : list)
			if (obj->getTemplate()->getName() == w.name)
				return w.points;
		return 0;
	}

	Real away2( const Coord3D& a, const Coord3D& b ) { return sqr(a.x - b.x) + sqr(a.y - b.y); }

	Bool plays( const Player *p ) { return p && p->isPlayerActive() && UAHud_side(p) != 0; }

	void give( Player *player, Int points, const Coord3D& at, Way way )
	{
		if (!plays(player) || points <= 0 || UASandbox_on())
			return;
		UALevels_deed(player, points);
		s_sum[player->getPlayerIndex()][way] += points;
		if (!player->isLocalPlayer() || !TheInGameUI)
			return;
		Coord3D over = at;						// only a picture from here on
		over.z = TheTerrainLogic->getGroundHeight(at.x, at.y) + 14.0f;
		UAEarn_experience(points, over);
	}

	/// has troops there
	Bool isNear( const Player *player, const Coord3D& at, Real reach )
	{
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->getControllingPlayer() == player && obj->isMobile() && !obj->isEffectivelyDead() && !obj->isKindOf(KINDOF_PROJECTILE) && away2(*obj->getPosition(), at) < sqr(reach))
				return TRUE;
		return FALSE;
	}

	/// once in five minutes for each side
	Bool pays( const Coord3D& at, Int side )
	{
		const UnsignedInt key = ((UnsignedInt)(at.x * 0.1f) * 4096u + (UnsignedInt)(at.y * 0.1f)) * 4u + (UnsignedInt)side, frame = TheGameLogic->getFrame();
		UnsignedInt& from = s_paid[key];
		if (frame < from)
			return FALSE;
		from = frame + AGAIN;
		return TRUE;
	}

	void readHomes()
	{
		if (s_homes)
			return;
		Int n = 0;
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->getTemplate()->getName() == "UA_RubizhHQ")
			{
				const Int side = obj->getPosition()->x < 2300.0f ? 1 : 2;		// the west of the map belongs to the first side
				s_home[side] = *obj->getPosition();
				++n;
			}
		s_homes = n == 2;
	}

	Int boxOf( const Object *pile, const Player *player )
	{
		const Int side = player ? UAHud_side(player) : 0;
		if (side == 0)
			return 0;
		readHomes();
		if (!s_homes)
			return 0;
		const Real mine = away2(*pile->getPosition(), s_home[side]), theirs = away2(*pile->getPosition(), s_home[3 - side]);
		if (pile->getTemplate()->getName() == FOREST)
			return mine > theirs ? BOX_ENEMY_FOREST : BOX_FOREST;
		return mine < sqr(HOME) ? BOX_HOME : BOX_FIELD;
	}

	Bool levelled( const Object *obj )
	{
		return obj && obj->isKindOf(KINDOF_VEHICLE) && !obj->isKindOf(KINDOF_PROJECTILE) && !obj->isKindOf(KINDOF_STRUCTURE);
	}

	Int levelOf( const Player *player ) { return player && UALevels_card(player, 0) >= 0 ? UALevels_level(player) : 1; }

	/// a bot sends one of its trucks to the forest, the nearest pile of its own half; the truck stays there until the pile is empty
	void botFarms( Player *player )
	{
		const Int side = UAHud_side(player);
		readHomes();
		if (!s_homes || side == 0)
			return;
		Object *truck = nullptr;
		Int trucks = 0;
		std::vector<const Object *> piles;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getTemplate()->getName() == FOREST && away2(*obj->getPosition(), s_home[side]) < away2(*obj->getPosition(), s_home[3 - side]))
				piles.push_back(obj);
			if (obj->getControllingPlayer() != player || obj->isKindOf(KINDOF_DOZER) || !obj->getAIUpdateInterface() || obj->isEffectivelyDead())
				continue;
			const SupplyTruckAIInterface *ai = obj->getAIUpdateInterface()->getSupplyTruckAIInterface();
			if (!ai)
				continue;
			++trucks;
			const Object *dock = TheGameLogic->findObjectByID(ai->getPreferredDockID());
			if (dock && dock->getTemplate()->getName() == FOREST)
				return;																// one is there already
			if (!truck && ai->getNumberBoxes() == 0)
				truck = obj;
		}
		if (trucks < 2 || !truck || piles.empty())
			return;
		const Object *best = piles[0];
		for (const Object *pile : piles)
			if (away2(*pile->getPosition(), *truck->getPosition()) < away2(*best->getPosition(), *truck->getPosition()))
				best = pile;
		truck->getAIUpdateInterface()->aiDock(const_cast<Object *>(best), CMD_FROM_PLAYER);		// as a player's order: the truck remembers the place
		if (UASelfTest_on())
			fprintf(stderr, "[EXP] bot %d farms the forest, frame %u\n", player->getPlayerIndex(), TheGameLogic->getFrame());
	}
}

//-------------------------------------------------------------------------------------------------
Int UAExp_ofKill( const Object *victim, const Player *hunter )
{
	const Player *loser = victim ? victim->getControllingPlayer() : nullptr;
	if (!loser || !UALevels_on() || victim->isKindOf(KINDOF_PROJECTILE))
		return 0;
	if (const Int fixed = find(KILLS, victim))
		return fixed;
	const Int price = victim->getTemplate()->calcCostToBuild(loser);
	if (price <= 0)
		return 0;
	Int percent = 100;
	if (victim->isKindOf(KINDOF_STRUCTURE))
		percent = BUILDING;
	else if (victim->isKindOf(KINDOF_VEHICLE) && !victim->isKindOf(KINDOF_AIRCRAFT) && victim->getLargestWeaponRange() >= 260.0f)
		percent = GUN;
	if (UAHud_side(loser) == 0)
		percent = percent * WAVE / 100;
	percent = percent * (100 + STAR * (Int)victim->getVeterancyLevel()) / 100;
	percent = percent * (100 + HIGHER * max(0, levelOf(loser) - levelOf(hunter))) / 100;
	return max(LEAST, price * KILL / 100 * percent / 100);
}

void UAExp_killed( const Object *killer, const Object *victim )
{
	s_shared = 0;
	Player *shooter = killer ? killer->getControllingPlayer() : nullptr;
	const Int side = shooter ? UAHud_side(shooter) : 0;
	if (side == 0 || !UALevels_on() || victim->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return;
	const Coord3D at = *victim->getPosition();
	const Int points = UAExp_ofKill(victim, shooter);
	give(shooter, points, at, BY_KILL);
	if (points * FRIEND / 100 < LEAST)
		return;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (p == shooter || !plays(p) || UAHud_side(p) != side || !isNear(p, at, NEAR_))
			continue;
		give(p, points * FRIEND / 100, at, BY_FRIEND);
		s_shared |= 1u << i;
	}
}

void UAExp_helped( Player *player, const Object *victim )
{
	if (!UALevels_on() || (s_shared & (1u << player->getPlayerIndex())))
		return;
	s_shared |= 1u << player->getPlayerIndex();
	++s_works[player->getPlayerIndex()];
	give(player, UAExp_ofKill(victim, player) * FRIEND / 100, *victim->getPosition(), BY_FRIEND);
}

//-------------------------------------------------------------------------------------------------
void UAExp_loaded( const Object *truck, const Object *pile )
{
	if (UALevels_on() && truck && pile)
		s_load[truck->getID()] += boxOf(pile, truck->getControllingPlayer());
}

void UAExp_delivered( const Object *truck, Player *player )
{
	const std::map<ObjectID, Int>::iterator it = s_load.find(truck->getID());
	if (it == s_load.end())
		return;
	const Int points = it->second;
	s_load.erase(it);
	give(player, points, *truck->getPosition(), BY_BOX);
}

void UAExp_crate( const Object *crate, const Object *finder )
{
	const Int points = UALevels_on() ? find(CRATES, crate) : 0;
	Player *who = finder ? finder->getControllingPlayer() : nullptr;
	if (points <= 0 || !who)
		return;
	const Bool forAll = crate->getTemplate()->getName().startsWith("UA_Af");
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (p == who || (forAll && plays(p) && UAHud_side(p) == UAHud_side(who) && isNear(p, *crate->getPosition(), 2.0f * NEAR_)))
			give(p, points, *crate->getPosition(), BY_CRATE);
	}
}

Int UAExp_works( const Player *player ) { return player ? s_works[player->getPlayerIndex()] : 0; }

void UAExp_captured( const Object *place, Player *player )
{
	const Int side = player ? UAHud_side(player) : 0;
	if (side == 0 || !UALevels_on())
		return;
	if (const Int points = find(PLACES, place))
	{
		++s_works[player->getPlayerIndex()];
		if (pays(*place->getPosition(), side))
			give(player, points, *place->getPosition(), BY_PLACE);
	}
}

void UAExp_trench( Int side, const Coord3D& at )
{
	if (!UALevels_on())
		return;
	const Bool paid = pays(at, side);
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (plays(p) && UAHud_side(p) == side && isNear(p, at, NEAR_))
		{
			++s_works[i];
			if (paid)
				give(p, TRENCH_TAKEN, at, BY_PLACE);
		}
	}
}

void UAExp_raid( Player *player, Int money )
{
	readHomes();
	if (UALevels_on() && s_homes && plays(player))
		give(player, money / RAID, s_home[UAHud_side(player)], BY_CRATE);
}

//-------------------------------------------------------------------------------------------------
void UAExp_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame <= 1)
	{
		s_load.clear();
		s_paid.clear();
		memset(s_sum, 0, sizeof(s_sum));
		memset(s_works, 0, sizeof(s_works));
		s_homes = FALSE;
	}
	if (!UALevels_on())
		return;
	if (frame % 10 == 7)					// new machines and those of a new level: more health, the share that is left stays the same
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (levelled(obj) && !obj->isEffectivelyDead())
				if (BodyModuleInterface *body = obj->getBodyModule())
					body->uaSetHealthShare(1.0f + 0.01f * UAExp_healthPercent(levelOf(obj->getControllingPlayer())));
	if (frame >= 100 * SECOND && frame % (15 * SECOND) == 41)
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *p = ThePlayerList->getNthPlayer(i);
			if (plays(p) && p->getPlayerType() == PLAYER_COMPUTER)
				botFarms(p);
		}
	if (UASelfTest_on() && frame % (60 * SECOND) == 0)
		UAExp_print();
}

Int UAExp_hitPercent( Int level ) { return HIT * max(0, level - 1); }
Int UAExp_healthPercent( Int level ) { return HEALTH * max(0, level - 1); }

Real UAExp_hitShare( const Object *obj )
{
	return UALevels_on() && levelled(obj) ? 1.0f + 0.01f * UAExp_hitPercent(levelOf(obj->getControllingPlayer())) : 1.0f;
}

Real UAExp_damage( const Object *target, const DamageInfoInput& hit, Real amount )
{
	if (amount <= 0.0f || !UALevels_on() || !IsHealthDamagingDamage(hit.m_damageType))
		return amount;
	const Object *source = TheGameLogic->findObjectByID(hit.m_sourceID);
	return source && source != target ? amount * UAExp_hitShare(source) : amount;
}

//-------------------------------------------------------------------------------------------------
Int UAExp_ofPlace( const Object *place )
{
	const Player *me = ThePlayerList->getLocalPlayer();
	if (!place || !me || !UALevels_on())
		return 0;
	if (place->isKindOf(KINDOF_SUPPLY_SOURCE))
		return boxOf(place, me);
	return max(find(PLACES, place), find(CRATES, place));
}

void UAExp_print()
{
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player *p = ThePlayerList->getNthPlayer(i);
		if (!plays(p))
			continue;
		fprintf(stderr, "[EXP] minute %d player %d level %d points %d:", (Int)(TheGameLogic->getFrame() / (60 * SECOND)), i, UALevels_level(p), p->getSkillPoints());
		for (Int w = 0; w < WAYS; ++w)
			fprintf(stderr, " %s %d", WAY_NAMES[w], s_sum[i][w]);
		fprintf(stderr, "\n");
	}
}
