// UA build: what beats the enemy under the pointer, see UACounter.h.
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/BuildAssistant.h"
#include "Common/OptionPreferences.h"
#include "Common/PlayerTemplate.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/UACounter.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UATip.h"
#include "GameLogic/Armor.h"
#include "GameLogic/ArmorSet.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/Weapon.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace
{
	const Real FIGHT = 20.0f;			///< seconds that are looked at
	const Real WORTH = 0.15f;			///< at least this part of the health in that time, or it is no answer
	const Real SIEGE = 0.03f;			///< the same for a building, those take longer
	const Real ONE_OF_A_CROWD = 135.0f;	///< health of one man where the crowd itself cannot die
	const Real NEARLY = 0.35f;			///< an answer this much worse than the best one is not named
	enum { ANSWERS = 3, AT_THE_TARGET = 15, OVER_THE_TARGET = 30, KILLS_ALWAYS = 5000, NO_HEALTH = 50000, LONG_RANGE = 300, DEARER = 3 };
	enum Kind { KIND_INFANTRY, KIND_VEHICLE, KIND_AIRCRAFT, KIND_DRONE, KINDS };

	struct Blow { Real damage, reach; Bool dies, oneLoad, airToo; };		///< health taken in a fight

	enum { FIRST_BATTLES = 5, A_BATTLE = 180 };		///< how many; seconds that make one
	enum { CHOICE_NONE, CHOICE_YES, CHOICE_NO };
	Bool s_loaded = FALSE;
	Int s_choice = CHOICE_NONE, s_battles = 0;
	std::map<const PlayerTemplate *, std::vector<const ThingTemplate *>> s_rosters;
	std::map<std::pair<const PlayerTemplate *, const ThingTemplate *>, std::vector<const ThingTemplate *>> s_answers;

	void load()
	{
		if (s_loaded)
			return;
		s_loaded = TRUE;
		OptionPreferences pref;
		OptionPreferences::const_iterator it = pref.find("UACounter");
		if (it != pref.end())
			s_choice = it->second.compareNoCase("no") == 0 ? CHOICE_NO : CHOICE_YES;
		it = pref.find("UACounterBattles");
		if (it != pref.end())
			s_battles = max(0, atoi(it->second.str()));
	}

	const ThingTemplate *bodyOf( const ThingTemplate *thing )
	{
		const ThingTemplate *body = thing->getBuildVariations().empty() ? nullptr : TheThingFactory->findTemplate(thing->getBuildVariations()[0], FALSE);
		return (const ThingTemplate *)(body ? body : thing)->getFinalOverride();
	}

	/// everything an army can make, from its first building on through the buttons
	const std::vector<const ThingTemplate *>& rosterOf( const PlayerTemplate *army )
	{
		const auto known = s_rosters.find(army);
		if (known != s_rosters.end())
			return known->second;
		std::vector<const ThingTemplate *>& all = s_rosters[army];
		std::set<const ThingTemplate *> seen;
		std::vector<const ThingTemplate *> open;
		const AsciiString first[] = { army->getStartingBuilding(), army->getStartingUnit(0) };
		for (const AsciiString& name : first)
			if (const ThingTemplate *t = name.isEmpty() ? nullptr : TheThingFactory->findTemplate(name, FALSE))
				open.push_back(bodyOf(t));
		while (!open.empty())
		{
			const ThingTemplate *t = open.back();
			open.pop_back();
			if (!seen.insert(t).second)
				continue;
			all.push_back(t);
			const CommandSet *set = t->friend_getCommandSetString().isEmpty() ? nullptr : TheControlBar->findCommandSet(t->friend_getCommandSetString());
			for (Int i = 0; set && i < MAX_COMMANDS_PER_SET; ++i)
			{
				const CommandButton *b = set->getCommandButton(i);
				if (b && b->getThingTemplate() && (b->getCommandType() == GUI_COMMAND_UNIT_BUILD || b->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT))
					open.push_back(bodyOf(b->getThingTemplate()));
			}
		}
		return all;
	}

	Real healthOf( const ThingTemplate *thing )
	{
		const ModuleInfo& modules = thing->getBehaviorModuleInfo();
		for (Int i = 0; i < modules.getCount(); ++i)
			if (const ActiveBodyModuleData *data = dynamic_cast<const ActiveBodyModuleData *>(modules.getNthData(i)))
				return data->m_maxHealth;
		return 0.0f;
	}

	/// an anti-aircraft vehicle: some weapon of it reaches far up. Nobody sends one against a tank or a building, whatever the rules allow
	Bool isAirDefence( const ThingTemplate *t )
	{
		if (t->isKindOf(KINDOF_INFANTRY) || t->isKindOf(KINDOF_AIRCRAFT))
			return FALSE;
		WeaponSetFlags plain;
		WeaponBonus none;
		const WeaponTemplateSet *set = t->findWeaponTemplateSet(plain);
		for (Int slot = 0; set && slot < WEAPONSLOT_COUNT; ++slot)
		{
			const WeaponTemplate *w = set->getNth((WeaponSlotType)slot);
			if (w && (w->getAntiMask() & WEAPON_ANTI_AIRBORNE_VEHICLE) && w->getPrimaryDamage(none) >= 1.5f && w->getUnmodifiedAttackRange() >= LONG_RANGE)
				return TRUE;
		}
		return FALSE;
	}

	/// rifles and machine guns scratch a building, but that is no answer to it
	Bool isBullet( DamageType type )
	{
		return type == DAMAGE_SMALL_ARMS || type == DAMAGE_GATTLING || type == DAMAGE_COMANCHE_VULCAN || type == DAMAGE_SNIPER || type == DAMAGE_MELEE;
	}

	/// the best weapon of one against the other, without upgrades on either side
	Blow blow( const ThingTemplate *from, const ThingTemplate *to )
	{
		Blow best = { 0.0f, 0.0f, FALSE, FALSE, FALSE };
		WeaponSetFlags plain;
		ArmorSetFlags bare;
		WeaponBonus none;
		const WeaponTemplateSet *set = from->findWeaponTemplateSet(plain);
		const ArmorTemplateSet *armour = to->findArmorTemplateSet(bare);
		const Int need = !to->isKindOf(KINDOF_AIRCRAFT) ? (Int)WEAPON_ANTI_GROUND : (Int)WEAPON_ANTI_AIRBORNE_VEHICLE;
		const Bool noBullets = to->isKindOf(KINDOF_STRUCTURE) || (from->isKindOf(KINDOF_INFANTRY) && !to->isKindOf(KINDOF_INFANTRY) && !to->isKindOf(KINDOF_DRONE));
		for (Int slot = 0; set && slot < WEAPONSLOT_COUNT; ++slot)
		{
			const WeaponTemplate *w = set->getNth((WeaponSlotType)slot);
			if (!w || !(w->getAntiMask() & need) || !UATip_damageName(w->getDamageType()))
				continue;
			const Real once = w->getPrimaryDamage(none);
			if (once < 1.5f || once >= KILLS_ALWAYS || (isBullet(w->getDamageType()) && noBullets))
				continue;
			const Real hurt = armour && armour->getArmorTemplate() ? armour->getArmorTemplate()->adjustDamage(w->getDamageType(), once) : once;
			const Real reach = w->getUnmodifiedAttackRange(), pause = max(w->uaShotSeconds(), 1.0f / LOGICFRAMES_PER_SECOND);
			const Int clip = w->getClipSize();
			Blow b = { 0.0f, reach, FALSE, FALSE, (w->getAntiMask() & WEAPON_ANTI_AIRBORNE_VEHICLE) != 0 };
			if (reach <= AT_THE_TARGET && !from->isKindOf(KINDOF_INFANTRY))
			{
				b.damage = hurt;				// a drone that strikes once
				b.dies = TRUE;
			}
			else if (clip > 0 && !w->getAutoReloadsClip())
			{
				b.damage = hurt * clip;		// an aircraft: one load, then home
				b.oneLoad = TRUE;
			}
			else
			{
				const Real aiming = w->getPrefireType() == PREFIRE_PER_CLIP ? (Real)w->getPreAttackDelay(none) / LOGICFRAMES_PER_SECOND : 0.0f;
				const Real cycle = clip > 0 ? (clip - 1) * pause + max(w->uaClipSeconds(), pause) + aiming : pause;
				b.damage = hurt * max(clip, 1) * max(1.0f, FIGHT / cycle);
			}
			if (b.damage > best.damage)
				best = b;
		}
		return best;
	}

	/// what players use it for: the rules alone would send rocket men after jets and fighters against headquarters
	Real fitness( const ThingTemplate *mine, const ThingTemplate *enemy, const Blow& b )
	{
		if (enemy->isKindOf(KINDOF_AIRCRAFT))
			return mine->isKindOf(KINDOF_INFANTRY) && b.reach < LONG_RANGE ? 0.4f : 1.0f;
		if (mine->isKindOf(KINDOF_AIRCRAFT) && b.airToo)
			return 0.4f;
		if (!enemy->isKindOf(KINDOF_STRUCTURE))
			return 1.0f;
		return mine->isKindOf(KINDOF_INFANTRY) ? 0.5f : b.reach >= LONG_RANGE && !mine->isKindOf(KINDOF_AIRCRAFT) ? 2.0f : 1.0f;
	}

	/// how much a unit of money does; 0 = no answer at all
	Real score( const ThingTemplate *mine, const ThingTemplate *enemy )
	{
		const Real health = healthOf(mine), its = enemy->isKindOf(KINDOF_MOB_NEXUS) ? ONE_OF_A_CROWD : healthOf(enemy), cost = (Real)mine->friend_getBuildCost();
		if (mine->isKindOf(KINDOF_STRUCTURE) || cost < 1.0f || health < 2.0f || health >= NO_HEALTH || its < 2.0f)
			return 0.0f;
		if (mine->getName() == "IsHeavyRadar" || mine->getName() == "SupWUsVCargoHeli")		// a radar and a lorry of Israel with a gun for their own defence
			return 0.0f;
		if (isAirDefence(mine) && !enemy->isKindOf(KINDOF_AIRCRAFT))
			return 0.0f;
		const Blow b = blow(mine, enemy), back = blow(enemy, mine);
		const Bool moves = !enemy->isKindOf(KINDOF_STRUCTURE);
		Real done = b.damage / its;
		if (moves && b.reach >= LONG_RANGE && !mine->isKindOf(KINDOF_AIRCRAFT) && !enemy->isKindOf(KINDOF_AIRCRAFT))
			done *= 0.35f;		// its shells land where the machine was
		if (moves && !enemy->isKindOf(KINDOF_AIRCRAFT) && b.reach < OVER_THE_TARGET && !b.dies)
			done *= 0.5f;		// and so do bombs
		if (b.oneLoad && cost > DEARER * enemy->friend_getBuildCost() && (enemy->isKindOf(KINDOF_INFANTRY) || enemy->isKindOf(KINDOF_AIRCRAFT)))
			done *= 0.3f;		// nobody sends a fighter after one soldier or a cheap drone
		if (done < (moves ? WORTH : SIEGE))
			return 0.0f;
		Real lost = b.dies ? 1.0f : min(1.0f, back.damage / health);
		if (!b.dies && b.reach > back.reach * 1.15f)
			lost *= 0.4f;		// it is out of the enemy's reach most of the time
		return min(done, 3.0f) * fitness(mine, enemy, b) / (cost * (0.25f + lost));
	}

	Kind kindOf( const ThingTemplate *t )
	{
		return t->isKindOf(KINDOF_DRONE) ? KIND_DRONE : t->isKindOf(KINDOF_AIRCRAFT) ? KIND_AIRCRAFT : t->isKindOf(KINDOF_INFANTRY) ? KIND_INFANTRY : KIND_VEHICLE;
	}

	/// the best of each kind: a player has not every factory at hand
	std::vector<const ThingTemplate *> answersOf( const ThingTemplate *enemy, const PlayerTemplate *army )
	{
		std::pair<Real, const ThingTemplate *> best[KINDS] = {};
		for (const ThingTemplate *t : rosterOf(army))
		{
			const Real s = score(t, enemy);
			if (s > best[kindOf(t)].first && !t->getDisplayName().isEmpty())
				best[kindOf(t)] = std::make_pair(s, t);
		}
		std::sort(best, best + KINDS, []( const std::pair<Real, const ThingTemplate *>& a, const std::pair<Real, const ThingTemplate *>& b ) { return a.first > b.first; });
		std::vector<const ThingTemplate *> answers;
		for (Int i = 0; i < ANSWERS && best[i].second && best[i].first >= best[0].first * NEARLY; ++i)
			answers.push_back(best[i].second);
		return answers;
	}
}

const std::vector<const ThingTemplate *>& UACounter_answers( const ThingTemplate *enemy, const PlayerTemplate *army )
{
	static const std::vector<const ThingTemplate *> NOTHING;
	if (!enemy || !army || !TheControlBar || !TheThingFactory || enemy->isKindOf(KINDOF_UNATTACKABLE))
		return NOTHING;
	enemy = (const ThingTemplate *)enemy->getFinalOverride();
	if (enemy->getName() == "IN_Decoy")		// the inflatable launcher must read like the real one (UASuper.cpp)
		if (const ThingTemplate *real = TheThingFactory->findTemplate("IN_ShahedTruck", FALSE))
			enemy = (const ThingTemplate *)real->getFinalOverride();
	const auto key = std::make_pair(army, enemy);
	const auto known = s_answers.find(key);
	return known != s_answers.end() ? known->second : (s_answers[key] = answersOf(enemy, army));
}

UnicodeString UACounter_line( const ThingTemplate *enemy, const PlayerTemplate *army )
{
	UnicodeString line;
	for (const ThingTemplate *t : UACounter_answers(enemy, army))
	{
		line.concat(line.isEmpty() ? UA_T(L"\u0427\u0438\u043c \u0431\u0438\u0442\u0438: ", L"Good against it: ") : L", ");
		line.concat(t->getDisplayName());
	}
	return line;
}

Bool UACounter_on()
{
	load();
	return s_choice == CHOICE_NONE ? UACounter_isNewcomer() : s_choice == CHOICE_YES;
}

Bool UACounter_isNewcomer()
{
	load();
	return s_battles < FIRST_BATTLES;
}

void UACounter_battleOver( Int seconds )
{
	load();
	if (seconds < A_BATTLE || s_battles >= FIRST_BATTLES)
		return;
	++s_battles;
	if (UASelfTest_on())
		return;
	OptionPreferences pref;
	AsciiString n;
	n.format("%d", s_battles);
	pref["UACounterBattles"] = n;
	pref.write();
}

void UACounter_setOn( Bool on, OptionPreferences *pref )
{
	load();
	s_choice = on ? CHOICE_YES : CHOICE_NO;
	if (pref)
		(*pref)["UACounter"] = on ? "yes" : "no";
}

void UACounter_reset()
{
	s_rosters.clear();
	s_answers.clear();
}

void UACounter_dump()
{
	std::vector<const PlayerTemplate *> armies;
	for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
	{
		const PlayerTemplate *p = ThePlayerTemplateStore->getNthPlayerTemplate(i);
		if (p && p->isPlayableSide() && !p->getStartingBuilding().isEmpty())
			armies.push_back(p);
	}
	for (const PlayerTemplate *its : armies)
		for (const ThingTemplate *t : rosterOf(its))		// what the advice is made of
		{
			WeaponSetFlags plain;
			WeaponBonus none;
			const WeaponTemplateSet *set = t->findWeaponTemplateSet(plain);
			std::string arms;
			for (Int slot = 0; set && slot < WEAPONSLOT_COUNT; ++slot)
				if (const WeaponTemplate *w = set->getNth((WeaponSlotType)slot))
				{
					char text[200];
					snprintf(text, sizeof(text), " / %s type %d, %.0f x %d, reach %.0f, air %d", w->getName().str(), (Int)w->getDamageType(), w->getPrimaryDamage(none), w->getClipSize(), w->getUnmodifiedAttackRange(), (w->getAntiMask() & WEAPON_ANTI_AIRBORNE_VEHICLE) ? 1 : 0);
					arms += text;
				}
			fprintf(stderr, "[ROSTER] %s | %s | %s | %s | %d $ | %.0f | %s%s\n", its->getName().str(), t->getName().str(), UATip_utf8(t->getDisplayName()).c_str(),
				t->isKindOf(KINDOF_STRUCTURE) ? "building" : t->isKindOf(KINDOF_DRONE) ? "drone" : t->isKindOf(KINDOF_AIRCRAFT) ? "aircraft" : t->isKindOf(KINDOF_INFANTRY) ? "infantry" : "vehicle",
				t->friend_getBuildCost(), healthOf(t), isAirDefence(t) ? "air defence" : "", arms.c_str());
		}
	for (const PlayerTemplate *its : armies)
		for (const ThingTemplate *enemy : rosterOf(its))
			for (const PlayerTemplate *army : armies)
				if (army != its)
					fprintf(stderr, "[COUNTER] %s | %s | %s\n", army->getName().str(), enemy->getName().str(), UATip_utf8(UACounter_line(enemy, army)).c_str());
}
