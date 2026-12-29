// UA build, self-test "usable": every button that the army at this computer can reach. First the rules (what can never become
// active and why), then a real press of every power, weapon and ability at a target, and whether anything came of it.
// Prints [USABLE] lines; "usable" alone = both, "usable rules" = only the first part. tools/super/README.md tells how to read them.
#include "Precompiled/PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <map>
#include <set>
#include <stdio.h>
#include <string>
#include <string.h>
#include <vector>

#include "Common/ActionManager.h"
#include "Common/GameEngine.h"
#include "Common/MessageStream.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/ProductionPrerequisite.h"
#include "Common/Science.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameText.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameClient/UAHud.h"
#include "GameLogic/UABridgeHoles.h"
#include "GameLogic/UADig.h"
#include "GameLogic/UAEscort.h"
#include "GameLogic/UAGun.h"
#include "GameLogic/UALevels.h"
#include "GameLogic/UAOrders.h"
#include "GameLogic/UAShop.h"
#include "GameLogic/UASpecOps.h"
#include "GameLogic/UAStrong.h"
#include "GameLogic/Weapon.h"

namespace
{
	enum { TARGETS = 7, STAGGER = 14, PATIENCE = 700, SEEN = 900 };		///< SEEN: frames after the shot in which its effect has to show

	struct Job
	{
		const ThingTemplate *what;
		const CommandButton *button;
		std::set<const UpgradeTemplate *> with;		///< upgrades of the object that bring this button
		Int phase;
		UnsignedInt at, ready;
		ObjectID me, target[TARGETS];
		Real health[TARGETS];
		const Player *owner[TARGETS];
		Int off[TARGETS];													///< how many ways it is disabled
		Bool marked[TARGETS];
		UnsignedInt money;
		Int things;																///< of this player
		Coord3D from;
		Bool hidden;
	};
	std::vector<Job> s_jobs;
	std::vector<Coord3D> s_places;
	std::vector<const UpgradeTemplate *> s_give;		///< all that can be had, once the shop was read
	UnsignedInt s_start = 0;
	Bool s_on = FALSE;

	Player *me() { return ThePlayerList->getLocalPlayer(); }

	Player *enemy()
	{
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *p = ThePlayerList->getNthPlayer(i);
			if (p->getPlayerTemplate() && p->getPlayerTemplate()->isPlayableSide() && me()->getRelationship(p->getDefaultTeam()) == ENEMIES)
				return p;
		}
		return nullptr;
	}

	void findPlaces()
	{
		Region3D map;
		TheTerrainLogic->getExtent(&map);
		s_places.clear();
		for (Real y = map.lo.y + 400.0f; y < map.hi.y - 400.0f; y += 430.0f)
			for (Real x = map.lo.x + 400.0f; x < map.hi.x - 400.0f; x += 430.0f)
			{
				Real least = 1e9f, most = -1e9f;
				Bool dry = TRUE;
				for (Int i = 0; i < 9; ++i)
				{
					const Real u = x + (i % 3 - 1) * 150.0f, v = y + (i / 3 - 1) * 150.0f, h = TheTerrainLogic->getGroundHeight(u, v);
					least = min(least, h);
					most = max(most, h);
					dry = dry && !TheTerrainLogic->isUnderwater(u, v);
				}
				if (dry && most - least < 30.0f)
				{
					Coord3D at;
					at.set(x, y, TheTerrainLogic->getGroundHeight(x, y));
					s_places.push_back(at);
				}
			}
	}

	Object *make( const ThingTemplate *t, Player *owner, Real x, Real y )
	{
		Object *o = t && owner ? TheThingFactory->newObject(t, owner->getDefaultTeam()) : nullptr;
		if (o)
		{
			Coord3D at;
			at.set(x, y, TheTerrainLogic->getGroundHeight(x, y));
			o->setPosition(&at);
		}
		return o;
	}

	const char *typeName( const CommandButton *b )
	{
		switch (b->getCommandType())
		{
			case GUI_COMMAND_DOZER_CONSTRUCT:		return "build";
			case GUI_COMMAND_UNIT_BUILD:				return "unit";
			case GUI_COMMAND_PLAYER_UPGRADE: case GUI_COMMAND_OBJECT_UPGRADE:		return "upgrade";
			case GUI_COMMAND_SPECIAL_POWER: case GUI_COMMAND_SPECIAL_POWER_FROM_SHORTCUT:	return "power";
			case GUI_COMMAND_SPECIAL_POWER_CONSTRUCT: case GUI_COMMAND_SPECIAL_POWER_CONSTRUCT_FROM_SHORTCUT:	return "power-build";
			case GUI_COMMAND_FIRE_WEAPON:				return "weapon";
			case GUI_COMMAND_SWITCH_WEAPON:			return "switch";
			case GUI_COMMAND_UA_MINE: case GUI_COMMAND_UA_CHARGE: case GUI_COMMAND_UA_DIG: case GUI_COMMAND_UA_HOLD: case GUI_COMMAND_UA_CAREFUL: case GUI_COMMAND_UA_ASSAULT:	return "order";
			case GUICOMMANDMODE_HIJACK_VEHICLE: case GUICOMMANDMODE_CONVERT_TO_CARBOMB: case GUICOMMANDMODE_SABOTAGE_BUILDING:	return "touch";
			default:														return "other";
		}
	}

	Bool isPressed( const CommandButton *b )
	{
		const std::string t = typeName(b);
		return t == "power" || t == "weapon" || t == "switch" || t == "order" || t == "touch" || b->getCommandType() == GUI_COMMAND_HACK_INTERNET || b->getCommandType() == GUI_COMMAND_COMBATDROP;
	}

	/// everything that the army can get, from its first building and builder on
	struct Reach
	{
		std::vector<const ThingTemplate *> things;
		std::set<const UpgradeTemplate *> upgrades;
		std::set<std::string> buttons;		///< object + button that were seen
		struct Seen { const ThingTemplate *what; const CommandButton *button; std::set<const UpgradeTemplate *> with; Int set; };
		std::vector<Seen> seen;

		void add( const ThingTemplate *t )
		{
			if (!t)
				return;
			for (const ThingTemplate *o : things)
				if (o->isEquivalentTo(t))
					return;
			things.push_back(t);
		}

		void read( const ThingTemplate *t, Object *o, const std::set<const UpgradeTemplate *>& with )
		{
			const CommandSet *set = o->getCommandSetString().isEmpty() ? nullptr : TheControlBar->findCommandSet(o->getCommandSetString());
			for (Int i = 0; set && i < MAX_COMMANDS_PER_SET; ++i)
			{
				const CommandButton *b = set->getCommandButton(i);
				if (!b || !buttons.insert(std::string(t->getName().str()) + " " + b->getName().str()).second)
					continue;
				seen.push_back({ t, b, with, i });
				const ThingTemplate *made = b->getThingTemplate();
				if (made && made->getBuildable() != BSTATUS_NO && made->getBuildable() != BSTATUS_ONLY_BY_AI && !UAShop_hides(made))
					add(made);
				if ((b->getCommandType() == GUI_COMMAND_PLAYER_UPGRADE || b->getCommandType() == GUI_COMMAND_OBJECT_UPGRADE) && b->getUpgradeTemplate() && !UAShop_hides(b->getUpgradeTemplate()))
					upgrades.insert(b->getUpgradeTemplate());
			}
		}
	};

	void say( const Reach::Seen& s, const char *state, const char *why = "", const char *more = "" )
	{
		fprintf(stderr, "[USABLE] %s | %s | %s | %s | %s %s\n", me()->getPlayerTemplate()->getSide().str(), s.what->getName().str(), s.button->getName().str(), state, why, more);
	}

	void rules()
	{
		Reach reach;
		const PlayerTemplate *side = me()->getPlayerTemplate();
		reach.add(TheThingFactory->findTemplate(side->getStartingBuilding()));
		for (Int i = 0; i < MAX_MP_STARTING_UNITS; ++i)
			if (!side->getStartingUnit(i).isEmpty())
				reach.add(TheThingFactory->findTemplate(side->getStartingUnit(i)));
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getControllingPlayer() == me())
				reach.add(o->getTemplate());
		Int goods[UASHOP_OWN];
		for (Int i = 0, n = UAShop_goods(me(), goods); i < n; ++i)
			for (const UpgradeTemplate *u : UAShop_gives(goods[i]))
				reach.upgrades.insert(u);
		// the panels as they come, then with every upgrade that can be had
		const std::set<const UpgradeTemplate *> none;
		for (Int round = 0; round < 3; ++round)
			for (size_t i = 0; i < reach.things.size(); ++i)
			{
				const ThingTemplate *t = reach.things[i];
				Object *o = make(t, me(), 500.0f, 500.0f);
				if (!o)
					continue;
				reach.read(t, o, none);
				if (round > 0)
				{
					std::set<const UpgradeTemplate *> with;
					for (const UpgradeTemplate *u : reach.upgrades)
						if (o->affectedByUpgrade(u))
						{
							Object *alone = make(t, me(), 500.0f, 500.0f);
							alone->giveUpgrade(u);
							reach.read(t, alone, { u });
							TheGameLogic->destroyObject(alone);
						}
				}
				TheGameLogic->destroyObject(o);
			}
		// what the army has once everything stands
		me()->setRankLevel(5);
		me()->getMoney()->deposit(500000);
		size_t place = s_places.size();
		for (const ThingTemplate *t : reach.things)
			if (t->isKindOf(KINDOF_STRUCTURE) && place > 0)
			{
				--place;
				make(t, me(), s_places[place].x, s_places[place].y);
				if (t->getEnergyProduction() > 0)
					for (Int i = 0; i < 8; ++i)
						make(t, me(), s_places[place].x + 90.0f * (i % 3 - 1), s_places[place].y + 110.0f * (i / 3 - 1));
			}
		s_places.resize(place);
		for (const Reach::Seen& s : reach.seen)
		{
			const CommandButton *b = s.button;
			const std::string type = typeName(b);
			const ThingTemplate *made = b->getThingTemplate();
			std::string why;
			if (made && (made->getBuildable() == BSTATUS_NO || made->getBuildable() == BSTATUS_ONLY_BY_AI))
				why += " NOBODY BUILDS IT;";
			if (made && (type == "unit" || type == "build") && !me()->canBuild(made))
			{
				why += me()->canBuildMoreOfType(made) ? " NEEDS" : " limit reached";
				for (Int k = 0; k < made->getPrereqCount(); ++k)
					if (!made->getNthPrereq(k)->isSatisfied(me()))
					{
						AsciiString need;
						need.translate(made->getNthPrereq(k)->getRequiresList(me()));
						why += std::string(" ") + (need.isEmpty() ? "?" : need.str());
					}
				why += ";";
			}
			const UpgradeTemplate *u = b->getUpgradeTemplate();
			if (u && BitIsSet(b->getOptions(), NEED_UPGRADE) && !reach.upgrades.count(u) && !me()->hasUpgradeComplete(u) && !s.with.count(u))
				why += std::string(" NOBODY SELLS ") + u->getUpgradeName().str() + ";";
			if (u && UAShop_hides(u) && type == "upgrade")
				why += " in the shop or gone;";
			if (type == "upgrade")
				for (size_t i = 0; i < b->getScienceVec().size(); ++i)
					if (!me()->hasScience(b->getScienceVec()[i]))
						why += std::string(" SCIENCE ") + TheScienceStore->getInternalNameForScience(b->getScienceVec()[i]).str() + ";";
			if (const SpecialPowerTemplate *p = b->getSpecialPowerTemplate())
			{
				if (p->getRequiredScience() != SCIENCE_INVALID && !me()->hasScience(p->getRequiredScience()))
					why += std::string(BitIsSet(b->getOptions(), NEED_SPECIAL_POWER_SCIENCE) ? " HIDDEN, SCIENCE " : " SCIENCE ") + TheScienceStore->getInternalNameForScience(p->getRequiredScience()).str() + ";";
			}
			Object *o = make(s.what, me(), 500.0f, 500.0f);
			if (o)
			{
				for (const UpgradeTemplate *w : s.with)
					o->giveUpgrade(w);
				if (type == "power" && b->getSpecialPowerTemplate() && !o->getSpecialPowerModule(b->getSpecialPowerTemplate()))
					why += " NO MODULE OF THE POWER;";
				if (b->getCommandType() == GUI_COMMAND_OBJECT_UPGRADE && !o->getProductionUpdateInterface())
					why += " NO PRODUCTION FOR THE UPGRADE;";
				if (b->getCommandType() == GUI_COMMAND_OBJECT_UPGRADE && u && !o->hasUpgrade(u) && !o->affectedByUpgrade(u))
					why += " THE UPGRADE DOES NOTHING;";
				if ((type == "weapon" || type == "switch") && !o->getWeaponInWeaponSlot(b->getWeaponSlot()))
					why += " NO WEAPON IN THE SLOT;";
				TheGameLogic->destroyObject(o);
			}
			char more[200] = "";
			if (const SpecialPowerTemplate *p = b->getSpecialPowerTemplate())
				snprintf(more, sizeof(more), "(%s, every %d s)", p->getName().str(), (Int)(p->getReloadTime() / LOGICFRAMES_PER_SECOND));
			else if (u)
				snprintf(more, sizeof(more), "(%s%s)", u->getUpgradeName().str(), BitIsSet(b->getOptions(), NEED_UPGRADE) ? " first" : "");
			else if (made)
				snprintf(more, sizeof(more), "(%s)", made->getName().str());
			say(s, type.c_str(), why.empty() ? "ok" : why.c_str(), more);
			static const char *const ONLY = getenv("UA_USABLE_ONLY");			// a part of the name of the button
			if (isPressed(b) && (!ONLY || !*ONLY || strstr(b->getName().str(), ONLY)))
				s_jobs.push_back({ s.what, b, s.with, 0, 0, 0, INVALID_ID, {}, {}, {}, {}, {}, 0, 0, {}, FALSE });
		}
		s_give.assign(reach.upgrades.begin(), reach.upgrades.end());
		// the targets: his own kinds of things, given to an enemy
		fprintf(stderr, "[USABLE] %s: %d things, %d buttons, %d to press, %d places\n", side->getSide().str(), (Int)reach.things.size(), (Int)reach.seen.size(), (Int)s_jobs.size(), (Int)s_places.size());
	}

	void result( const Job& j, const char *state, const char *more = "" )
	{
		fprintf(stderr, "[PRESSED] %s | %s | %s | %s %s\n", me()->getPlayerTemplate()->getSide().str(), j.what->getName().str(), j.button->getName().str(), state, more);
	}

	SpecialPowerModuleInterface *powerOf( const Job& j, Object *o )
	{
		return o && j.button->getSpecialPowerTemplate() ? o->getSpecialPowerModule(j.button->getSpecialPowerTemplate()) : nullptr;
	}

	void begin( Job& j, size_t index )
	{
		Coord3D at = s_places[index % s_places.size()];
		if (j.button->getCommandType() == GUI_COMMAND_UA_CHARGE)			// he needs a bridge beside him
			for (Bridge *bridge = TheTerrainLogic->getFirstBridge(); bridge; bridge = bridge->getNext())
			{
				Coord3D deck;
				const Coord3D& end = bridge->peekBridgeInfo()->from;
				if (UABridgeHoles_near(end, 110.0f, &deck) != INVALID_ID)
					at = end;
			}
		Object *o = make(j.what, me(), at.x, at.y);
		if (!o)
		{
			j.phase = 9;
			return;
		}
		for (const UpgradeTemplate *u : j.with)
			o->giveUpgrade(u);
		if (j.button->getUpgradeTemplate() && BitIsSet(j.button->getOptions(), NEED_UPGRADE) && j.button->getUpgradeTemplate()->getUpgradeType() == UPGRADE_TYPE_OBJECT)
			o->giveUpgrade(j.button->getUpgradeTemplate());
		j.me = o->getID();
		static const char *const FOES[] = { "RUT90A", "Russia_Soldier", "RU_Barracks" }, *const OURS[] = { "RUT90A", "RU_Barracks" };
		for (Int i = 0; i < TARGETS; ++i)
			j.target[i] = INVALID_ID;
		for (Int i = 0; i < 3; ++i)
			if (Object *t = make(TheThingFactory->findTemplate(FOES[i]), enemy(), at.x + (i - 1) * 90.0f, at.y + 170.0f - (i == 1 ? 40.0f : 0.0f)))
			{
				j.target[i] = t->getID();
				t->setDisabled(DISABLED_HELD);
			}
		for (Int i = 0; i < 2; ++i)
			if (Object *t = make(TheThingFactory->findTemplate(OURS[i]), me(), at.x + (i ? -140.0f : 120.0f), at.y - 90.0f))
			{
				j.target[3 + i] = t->getID();
				if (t->getBodyModule())
					t->getBodyModule()->setInitialHealth(50);
			}
		// an oil derrick of nobody, for those who capture
		if (Object *t = make(TheThingFactory->findTemplate("TechOilDerrick"), ThePlayerList->getNeutralPlayer(), at.x - 150.0f, at.y + 40.0f))
			j.target[5] = t->getID();
		// a supply centre of the enemy, for those who steal
		if (Object *t = make(TheThingFactory->findTemplate("AmericaSupplyCenter"), enemy(), at.x + 190.0f, at.y + 30.0f))
			j.target[6] = t->getID();
		if (o->getBodyModule())
			o->getBodyModule()->setIndestructible(TRUE);
	}

	Real healthOf( ObjectID id )
	{
		const Object *o = TheGameLogic->findObjectByID(id);
		return o && o->getBodyModule() ? o->getBodyModule()->getHealth() : 0.0f;
	}

	Int thingsOf( const Player *player )
	{
		Int n = 0;
		for (const Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			n += o->getControllingPlayer() == player ? 1 : 0;
		return n;
	}

	Bool marked( const Object *o ) { return o->testStatus(OBJECT_STATUS_FAERIE_FIRE) || o->testStatus(OBJECT_STATUS_MARKED) || o->testStatus(OBJECT_STATUS_BOOBY_TRAPPED) || o->testStatus(OBJECT_STATUS_IS_CARBOMB); }

	void remember( Job& j, const Object *o )
	{
		for (Int i = 0; i < TARGETS; ++i)
		{
			const Object *t = TheGameLogic->findObjectByID(j.target[i]);
			j.health[i] = healthOf(j.target[i]);
			j.owner[i] = t ? t->getControllingPlayer() : nullptr;
			j.off[i] = t ? (Int)t->getDisabledFlags().count() : 0;
			j.marked[i] = t && marked(t);
		}
		j.money = me()->getMoney()->countMoney();
		j.things = thingsOf(me());
		j.from = *o->getPosition();
		j.hidden = o->testStatus(OBJECT_STATUS_STEALTHED);
	}

	/// what has become different on the field since the press, in words; nothing = nobody would have noticed it
	/// takes a building over: only a new owner counts
	Bool captures( const Job& j )
	{
		if (!j.button->getSpecialPowerTemplate())
			return FALSE;
		const SpecialPowerType type = j.button->getSpecialPowerTemplate()->getSpecialPowerType();
		return type == SPECIAL_INFANTRY_CAPTURE_BUILDING || type == SPECIAL_BLACKLOTUS_CAPTURE_BUILDING;
	}

	/// real: not only the repair of the player's own buildings, which goes on by itself
	std::string effect( const Job& j, Bool *real )
	{
		std::string is;
		*real = FALSE;
		char word[80];
		for (Int i = 0; i < TARGETS; ++i)
		{
			const Object *t = TheGameLogic->findObjectByID(j.target[i]);
			if (j.target[i] == INVALID_ID)
				continue;
			const Real now = healthOf(j.target[i]);
			if (fabsf(now - j.health[i]) > 0.5f)
			{
				snprintf(word, sizeof(word), " target %d %+.0f", i, now - j.health[i]);
				is += word;
				*real = *real || now < j.health[i] || i == 0;
			}
			const size_t was = is.size();
			if (t && t->getControllingPlayer() != j.owner[i])
				is += " changed hands";
			if (t && (Int)t->getDisabledFlags().count() > j.off[i])
				is += " switched off";
			if (t && marked(t) && !j.marked[i])
				is += " marked";
			*real = *real || is.size() > was;
		}
		const size_t was = is.size();
		const Object *o = TheGameLogic->findObjectByID(j.me);
		if (!o || o->isEffectivelyDead())
			is += " he is gone";
		else if ((o->testStatus(OBJECT_STATUS_STEALTHED)) != j.hidden)
			is += " he hides";
		*real = *real || is.size() > was;
		if (captures(j))
			*real = is.find("changed hands") != std::string::npos;
		return is;
	}

	void press( Job& j )
	{
		Object *o = TheGameLogic->findObjectByID(j.me);
		j.phase = 9;
		if (!o || o->isEffectivelyDead())
			return result(j, "DIED BEFORE");
		GameWindow *window = nullptr;
		for (Int i = 1; i <= MAX_COMMANDS_PER_SET && !window; ++i)
		{
			AsciiString name;
			name.format("ControlBar.wnd:ButtonCommand%02d", i);
			GameWindow *w = TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(name));
			if (w && !w->winIsHidden() && GadgetButtonGetData(w) == j.button)
				window = w;
		}
		SpecialPowerModuleInterface *power = powerOf(j, o);
		char more[300];
		if (!window)
			return result(j, "NOT ON THE PANEL");
		if (!BitIsSet(window->winGetStatus(), WIN_STATUS_ENABLED))
		{
			snprintf(more, sizeof(more), "power ready %d, disabled %d, flags %s, crossing %d, wait %d, money %u, at %.0f %.0f", power ? (Int)power->isReady() : -1, (Int)o->isDisabled(), power ? "" : "no power",
				(Int)UASpecOps_atCrossing(o), UASpecOps_chargeWait(me()), me()->getMoney()->countMoney(), o->getPosition()->x, o->getPosition()->y);
			return result(j, "GREY", more);
		}
		if (healthOf(j.target[1]) <= 0.0f)			// the men around have shot the soldier while this one waited for his turn
			if (Object *t = make(TheThingFactory->findTemplate("Russia_Soldier"), enemy(), o->getPosition()->x, o->getPosition()->y + 60.0f))
			{
				j.target[1] = t->getID();
				t->setDisabled(DISABLED_HELD);
			}
		j.ready = power ? power->getReadyFrame() : 0;
		remember(j, o);
		TheWindowManager->winSendSystemMsg(window->winGetOwner(), GBM_SELECTED, (WindowMsgData)window, window->winGetWindowId());
		if (j.button->getCommandType() == GUI_COMMAND_UA_DIG)
			UAHud_aimDig();								// once more: here
		if (TheInGameUI->getGUICommand() == j.button)
		{
			Bool sent = FALSE;
			for (Int i = 0; i < TARGETS && !sent; ++i)
			{
				Object *t = TheGameLogic->findObjectByID(j.target[i]);
				if (i < TARGETS - 1 && !t)
					continue;
				Coord3D at = t ? *t->getPosition() : *o->getPosition();
				if (!t)
				{
					at.y += 120.0f;
					at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
				}
				TheInGameUI->setGUICommand(j.button);
				if (j.button->getCommandType() == GUI_COMMAND_FIRE_WEAPON && !j.button->isContextCommand())		// GUICommandTranslator does these, not evaluateContextCommand
				{
					GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_DO_WEAPON_AT_LOCATION);
					msg->appendIntegerArgument(j.button->getWeaponSlot());
					msg->appendLocationArgument(at);
					msg->appendIntegerArgument(j.button->getMaxShotsToFire());
					msg->appendObjectIDArgument(INVALID_ID);
					j.target[0] = t ? t->getID() : INVALID_ID;
					j.health[0] = t ? j.health[i] : 0.0f;
					sent = TRUE;
					continue;
				}
				const GameMessage::Type sort = TheGameClient->evaluateContextCommand(t ? t->getDrawable() : nullptr, &at, CommandTranslator::DO_COMMAND);
				if (sort == GameMessage::MSG_INVALID || sort == GameMessage::MSG_INVALID_GUICOMMAND_HINT)
					continue;
				j.target[0] = t ? t->getID() : INVALID_ID;
				j.health[0] = t ? j.health[i] : 0.0f;
				sent = TRUE;
			}
			TheInGameUI->setGUICommand(nullptr);
			if (!sent)
				{
				std::string who;
				for (ObjectID id : j.target)
					who += " " + std::to_string((Int)healthOf(id));
				return result(j, "NO VALID TARGET", who.c_str());
			}
		}
		j.phase = 3;
		j.at = TheGameLogic->getFrame();
	}

	void watch( Job& j )
	{
		if (getenv("UA_USABLE_ONLY") && (TheGameLogic->getFrame() < j.at + 12 || TheGameLogic->getFrame() % 15 == 0))
			if (Object *t = TheGameLogic->findObjectByID(j.me))
				if (AIUpdateInterface *ai = t->getAI())
					fprintf(stderr, "[PRESSED] frame %d: state %d, attacks %d, moves %d, weapon %d, height %.0f, at %.0f %.0f, last shots %d %d, target %.0f\n", (Int)(TheGameLogic->getFrame() - j.at), (Int)ai->getCurrentStateID(), (Int)ai->isAttacking(), (Int)ai->isMoving(),
						t->getCurrentWeapon() ? (Int)t->getCurrentWeapon()->getWeaponSlot() : -1, t->getHeightAboveTerrain(), t->getPosition()->x, t->getPosition()->y,
						t->getWeaponInWeaponSlot(PRIMARY_WEAPON) ? (Int)(t->getWeaponInWeaponSlot(PRIMARY_WEAPON)->getLastShotFrame() - j.at) : -1,
						t->getWeaponInWeaponSlot(SECONDARY_WEAPON) ? (Int)(t->getWeaponInWeaponSlot(SECONDARY_WEAPON)->getLastShotFrame() - j.at) : -1, healthOf(j.target[0]));
		Object *o = TheGameLogic->findObjectByID(j.me);
		SpecialPowerModuleInterface *power = powerOf(j, o);
		const UnsignedInt now = TheGameLogic->getFrame();
		const Weapon *w = o && !power ? o->getWeaponInWeaponSlot(j.button->getWeaponSlot()) : nullptr;
		char more[300];
		Bool real;
		const std::string seen = effect(j, &real);
		snprintf(more, sizeof(more), "after %d frames,%s", (Int)(now - j.at), seen.c_str());
		if (j.phase == 4)		// some time for the blow to land
		{
			const std::string type = typeName(j.button);
			const Bool asks = type == "power" || type == "weapon" || type == "touch";
			if (now >= j.ready && (!asks || real || now >= j.ready + SEEN))
			{
				snprintf(more + strlen(more), sizeof(more) - strlen(more), ", money %+d, things %+d", (Int)(me()->getMoney()->countMoney() - j.money), thingsOf(me()) - j.things);
				result(j, !asks || real ? "OK" : "FIRED, NOTHING SEEN", more);
				if (o && type == "order")
					TheGameLogic->destroyObject(o);			// a trench has places for few
				j.phase = 9;
			}
			return;
		}
		const Bool fired = power ? !power->isReady() || power->getReadyFrame() > max(j.ready, j.at) : w && w->getLastShotFrame() >= j.at && w->getLastShotFrame() > 0;
		const Bool chosen = std::string(typeName(j.button)) == "switch" && o && o->getCurrentWeapon() && o->getCurrentWeapon()->getWeaponSlot() == j.button->getWeaponSlot();
		const Bool plan = power && power->getSpecialPowerTemplate()->getSpecialPowerType() == SPECIAL_CHANGE_BATTLE_PLANS && me()->getNumBattlePlansActive() > 0;
		const std::string type = typeName(j.button);
		Int left = 0;
		const Bool ordered = type == "touch" ? real : j.button->getCommandType() == GUI_COMMAND_UA_DIG ? UADig_busy(o) : j.button->getCommandType() == GUI_COMMAND_UA_MINE ? o && UASpecOps_minesReady(o, &left) == 0
			: j.button->getCommandType() == GUI_COMMAND_UA_CHARGE && UASpecOps_chargeWait(me()) > 0;
		if (ordered || fired || chosen || plan || (j.button->getCommandType() == GUI_COMMAND_HACK_INTERNET && now > j.at + 60))
		{
			j.phase = 4;
			j.ready = now + (fired ? (getenv("UA_USABLE_ONLY") ? 400 : 60) : 1);			// asked for one button: a longer look
			return;
		}
		if (now > j.at + PATIENCE || !o || o->isEffectivelyDead())
		{
			std::string slots = more;
			for (Int i = 0; o && i < WEAPONSLOT_COUNT; ++i)
				if (const Weapon *x = o->getWeaponInWeaponSlot((WeaponSlotType)i))
					slots += std::string("; ") + x->getName().str() + (x->getLastShotFrame() >= j.at ? " fired" : " silent") + (x->getStatus() == READY_TO_FIRE ? " ready" : "");
			if (o && o->getAI())
				slots += o->getAI()->isAttacking() ? "; attacks" : o->getAI()->isMoving() ? "; moves" : "; idle";
			if (o && j.button->getCommandType() == GUI_COMMAND_UA_DIG)
			{
				UADigPlan plan;
				Coord2D here;
				here.x = o->getPosition()->x;
				here.y = o->getPosition()->y;
				UADig_near(me(), here, 1, &plan);
				slots += "; UADigNo " + std::to_string((Int)plan.why) + ", room for " + std::to_string(UADig_room(me()));
			}
			result(j, o && !o->isEffectivelyDead() ? "NOTHING HAPPENED" : "DIED", slots.c_str());
			j.phase = 9;
		}
	}
	const char *stateName( Int state )
	{
		static const char *const NAMES[] = { "NOTHING", "for sale", "POOR", "NEEDS A BUILDING", "after another", "BUSY", "coming", "used, waits", "bought" };
		return state >= 0 && state < (Int)ARRAY_SIZE(NAMES) ? NAMES[state] : "?";
	}

	void readShop()
	{
		Int goods[UASHOP_OWN];
		for (Int i = 0, n = UAShop_goods(me(), goods); i < n; ++i)
		{
			const CommandButton *b = UAShop_button(goods[i]);
			AsciiString need;
			need.translate(UAShop_missing(goods[i]));
			fprintf(stderr, "[GOODS] %s | %s | %s | %s\n", me()->getPlayerTemplate()->getSide().str(), b ? b->getName().str() : "NO BUTTON", stateName(UAShop_state(me(), goods[i])), need.str());
		}
		for (const UpgradeTemplate *u : s_give)
			if (u->getUpgradeType() == UPGRADE_TYPE_PLAYER && !me()->hasUpgradeComplete(u))
				me()->addUpgrade(u, UPGRADE_STATUS_COMPLETE);
	}

	/// goods that are used, not owned, and the three cards: one after the other, each ordered as by a click
	struct Use { Int good; std::string name; Int before; UnsignedInt money; };
	std::vector<Use> s_uses;
	size_t s_use = 0;
	UnsignedInt s_useAt = 0;

	void listUses()
	{
		s_uses.clear();
		Int strong[UASTRONG_OWN];
		for (Int i = 0, n = UAStrong_goods(me(), strong); i < n; ++i)
			s_uses.push_back({ strong[i], "reserve", 0, 0 });
		if (UAOrder_of(me()) > 0)
			s_uses.push_back({ UAOrder_of(me()), "order", 0, 0 });
		s_uses.push_back({ UASHOP_REPAIR, "repair", 0, 0 });
		s_uses.push_back({ UASHOP_SMOKE, "smoke", 0, 0 });
		s_uses.push_back({ UASHOP_TOURNIQUET, "tourniquet", 0, 0 });
		s_uses.push_back({ UASHOP_DRONEGUN, "dronegun", 0, 0 });
		s_uses.push_back({ UASHOP_JAMGUN, "jamgun", 0, 0 });
		s_uses.push_back({ UASHOP_MINES, "mines", 0, 0 });
		if (UAGun_sold(me()))
			s_uses.push_back({ UAGUN_LONG, "long gun", 0, 0 });
		// the buildings that the order and the gun ask for, fresh ones: those of the buttons may be ruins by now
		const char *const NEEDED[] = { UAOrder_of(me()) > 0 ? UAOrder_building(UAOrder_of(me())) : nullptr, UAGun_sold(me()) ? UAGun_building(me()) : nullptr };
		for (Int i = 0; i < 2; ++i)
			if (NEEDED[i] && !s_places.empty())
				make(TheThingFactory->findTemplate(NEEDED[i]), me(), s_places[s_places.size() - 1 - i].x, s_places[s_places.size() - 1 - i].y);		// the blows of the goods fall on the first places
		for (Int i = 0; i < UALEVELS_CARDS; ++i)
			if (UALevels_card(me(), i) >= 0)
			{
				s_uses.push_back({ UALEVELS_TAKE + UALevels_card(me(), i), "take card", 0, 0 });
				s_uses.push_back({ UALEVELS_USE + UALevels_card(me(), i), "use card", 0, 0 });
			}
	}

	Int stateOf( Int good )
	{
		return good >= UALEVELS_USE ? UALevels_wait(me(), good - UALEVELS_USE) : good >= UALEVELS_TAKE ? UALevels_grade(me(), good - UALEVELS_TAKE) : (Int)UAShop_state(me(), good);
	}

	/// TRUE = all goods were tried
	Bool useNext()
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		if (now < s_useAt || now < 1830)			// the first card can be taken after a minute
			return FALSE;
		if (s_use > 0)
		{
			const Use& u = s_uses[s_use - 1];
			const Int after = stateOf(u.good), paid = (Int)u.money - (Int)me()->getMoney()->countMoney();
			AsciiString name;
			name.translate(u.good >= UALEVELS_TAKE ? UALevels_name((u.good - UALEVELS_TAKE) % 100) : UAShop_name(u.good));
			fprintf(stderr, "[GOODS] %s | %s %d %s | %s | before %d, after %d, paid %d\n", me()->getPlayerTemplate()->getSide().str(), u.name.c_str(), u.good, name.str(),
				after != u.before || (u.good < UALEVELS_TAKE && paid > 0) ? "WORKED" : "NOTHING HAPPENED", u.before, after, paid);
		}
		if (s_use >= s_uses.size())
			return TRUE;
		Use& u = s_uses[s_use++];
		s_useAt = now + 45;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			for (BehaviorModule **m = o->getBehaviorModules(); *m; ++m)
				if (SpecialPowerModuleInterface *power = (*m)->getSpecialPower())
					power->setReadyFrame(now);
		// a fresh group of targets, ours and theirs, on a place of its own
		const Coord3D at = s_places[(s_jobs.size() + s_use) % s_places.size()];
		static const char *const THEIRS[] = { "RUT90A", "RU_Tunguska", "RF_Uran", "Russia_Soldier", "RU_Gvozdika" };
		for (Int i = 0; i < 5; ++i)
			if (Object *o = make(TheThingFactory->findTemplate(THEIRS[i]), enemy(), at.x + (i - 2) * 35.0f, at.y + 50.0f))
				o->setDisabled(DISABLED_HELD);
		Object *mine = nullptr;
		for (Int i = 0; i < 4; ++i)
			if (Object *o = make(TheThingFactory->findTemplate(i < 2 ? "RUT90A" : i == 2 ? "Russia_Soldier" : "RU_Barracks"), me(), at.x + (i == 2 ? 0 : i == 3 ? 1 : i - 1) * 60.0f, at.y - (i < 3 ? 30.0f : 110.0f)))
			{
				if (o->getBodyModule())
					o->getBodyModule()->setInitialHealth(40);
				mine = o;
			}
		u.before = stateOf(u.good);
		u.money = me()->getMoney()->countMoney();
		UAShop_order(me(), u.good, u.good == UASHOP_MINES && mine ? mine->getID() : INVALID_ID, at);
		return FALSE;
	}
}

void UAAudit_start( Bool press )
{
	findPlaces();
	s_jobs.clear();
	rules();
	listUses();
	s_use = 0;
	s_start = TheGameLogic->getFrame();
	s_on = press;
	if (!press)
		s_jobs.clear();
	for (size_t i = 0; i < s_jobs.size(); ++i)
		s_jobs[i].at = TheGameLogic->getFrame() + 60 + (UnsignedInt)i * STAGGER;
}

/// once per frame of the match
void UAAudit_logic()
{
	if (!s_on)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now == s_start + 25)
		readShop();
	Bool all = TRUE;
	for (size_t i = 0; i < s_jobs.size(); ++i)
	{
		Job& j = s_jobs[i];
		all = all && j.phase == 9;
		Object *o = TheGameLogic->findObjectByID(j.me);
		if (j.phase == 0 && now + 30 >= j.at)
		{
			j.phase = 1;
			begin(j, i);
		}
		else if (j.phase == 1 && now >= j.at)
		{
			if (SpecialPowerModuleInterface *power = powerOf(j, o))
				power->setReadyFrame(now);
			TheInGameUI->deselectAllDrawables();
			if (o && o->getDrawable())
			{
				TheInGameUI->selectDrawable(o->getDrawable());
				GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);		// the logic keeps its own selection
				msg->appendBooleanArgument(TRUE);
				msg->appendObjectIDArgument(o->getID());
			}
			j.phase = 2;
		}
		else if (j.phase == 2 && now >= j.at + 8)
			press(j);
		else if (j.phase == 3 || j.phase == 4)
			watch(j);
	}
	const char *only = getenv("UA_USABLE_ONLY");		// "goods" = no buttons, only the shop
	if (all && ((only && strcmp(only, "goods") != 0) || useNext()))
	{
		fprintf(stderr, "[PRESSED] all done\n");
		if (getenv("UA_USABLE_QUIT"))
			TheGameEngine->setQuitting(TRUE);
		s_on = FALSE;
	}
}
