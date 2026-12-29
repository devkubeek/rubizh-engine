// UA build: the shop of the Rubizh map, see UAShop.h. The panel is in UAHud.cpp.
// Game logic: runs the same way on every computer, nothing here depends on who sits at this one except the texts.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Eva.h"
#include "GameClient/GameText.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UAWatch.h"
#include "GameClient/UASound.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/MinefieldBehavior.h"
#include "GameLogic/Module/UpgradeModule.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectIter.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UAEscort.h"
#include "GameLogic/UAField.h"
#include "GameLogic/UAHelp.h"
#include "GameLogic/UAOtaman.h"
#include "GameLogic/UANames.h"
#include "GameLogic/UAShop.h"
#include "GameLogic/UARescue.h"
#include "GameLogic/UADroneShot.h"
#include "GameLogic/UATourniquet.h"
#include "GameLogic/UAGun.h"
#include "GameLogic/UAOrders.h"
#include "GameLogic/UAPontoon.h"
#include "GameLogic/UACards.h"
#include "GameLogic/UALevels.h"
#include "GameLogic/UASorties.h"
#include "GameLogic/UATrophy.h"
#include "GameLogic/UAStrong.h"

namespace
{
	const UnsignedInt SECOND = LOGICFRAMES_PER_SECOND;
	const UnsignedInt ROAD = 30 * SECOND;								///< from the payment to the good
	const UnsignedInt BOT_LOOK = 10 * SECOND, BOT_FROM = 4 * 60 * SECOND;
	const UnsignedInt REPAIR_AGAIN = 60 * SECOND, SMOKE_AGAIN = 90 * SECOND, TOURNIQUET_AGAIN = 45 * SECOND, DRONEGUN_AGAIN = 10 * SECOND;
	const Int DRONEGUNS = 2;							///< in one purchase; of the jammer rifle one
	const UnsignedInt CIRCLE_SHOWS = 5 * SECOND / 3;			///< of repair and tourniquets, after they came down
	const Real MINE_STEP = 22.0f;
	const size_t MOST_REPAIRED = 6;
	const Real REPAIRED = 1.0f / 3.0f;
	const size_t MOST_TREATED = 10;
	const Real TREATED = 0.5f;
	const Int BOT_SPARE = 2500;													///< what a bot keeps for its army
	const Int BOT_DRONES = 2;							///< so many drones must have flown near a group before a bot arms it
	const Int BOT_DRONEGUNS = 4, BOT_JAMGUNS = 2;		///< living men of one bot with such a gun
	const Int BOT_FIELD_SPARE = 1000, BOT_GROUP = 3;		///< the same for help on the battlefield, and for how many troops it is worth it

	enum Text
	{
		CAPTURE, UA_FPV, UA_NIGHT, UA_FAR, UA_ROCKET, UA_CHARGE, US_SUPPLY, US_TOW, US_CREWS, US_AIR, NT_35, NT_50, NT_SHELL, NT_ENGINE,
		IL_EXPORT, IL_MACHBET, IL_BODY, RF_TANKS, RF_TUNGUSKA, RF_GRENADES, CN_NATION, CN_MODERN, CN_NAPALM, CN_HACK,
		KP_CONTRACT, KP_MISSILES, KP_URANIUM, KP_NUKE, IN_FLEET, IN_LINE, IN_ROCKETS, IN_GUARD
	};

	struct Good
	{
		const char *army;
		const char *button;							///< of the rules, it knows the upgrade and the picture
		const char *building;						///< his own finished building of this kind
		Text text;
		const char *after;							///< upgrade that must be bought before
		Int price;											///< 0 = as in the rules
		const char *more[3];						///< upgrades that come with it
		const char *picture;						///< tools/abilicons/goods.py; without the file that of the button
	};

	const char *const USA = "America", *const NATO = "AmericaAirForceGeneral", *const UKRAINE = "GLAToxinGeneral", *const ISRAEL = "AmericaSuperWeaponGeneral";
	const char *const CHINA = "China", *const KOREA = "ChinaNukeGeneral", *const RUSSIA = "ChinaTankGeneral", *const IRAN = "GLADemolitionGeneral";

	// Three or four goods of its own for every army, no two armies share one. The first is the capture of buildings, which all
	// can learn; bots buy from the top to the bottom.
	const Good GOODS[] =
	{
		{ UKRAINE, "Command_UAPow_UpgradeGLARebelCaptureBuilding", "Ukraine_MilitiaOutpost", CAPTURE, nullptr, 500, {}, "UA_ShopCapture" },
		{ UKRAINE, "Command_UpgradeUADronesFPV", "Ukraine_NewsTent", UA_FPV, nullptr, 0, {}, "UA_ShopFPV" },
		{ UKRAINE, "Command_UpgradeUADronesNight", "Ukraine_NewsTent", UA_NIGHT, "Upgrade_UADronesFPV", 0, {}, "UA_ShopNight" },
		{ UKRAINE, "Command_UpgradeUADronesFar", "Ukraine_NewsTent", UA_FAR, "Upgrade_UADronesNight", 0, {}, "UA_ShopFar" },
		{ UKRAINE, "Command_UpgradeUkraineBMPRocket", "Ukraine_Warehouse", UA_ROCKET, nullptr, 2000, { "Upgrade_ComancheRocketPods" }, "UA_ShopPierce" },
		{ UKRAINE, "Button_BetterUkFpvCharge", "Ukraine_MilitiaOutpost", UA_CHARGE, nullptr, 1500, {}, "UA_ShopFpvCharge" },

		{ USA, "Command_UpgradeAmericaRangerCaptureBuilding", "AmericaBarracks", CAPTURE, nullptr, 500, {}, "UA_ShopCapture" },
		{ USA, "Command_UpgradeAmericaSupplyLines", "AmericaStrategyCenter", US_SUPPLY, nullptr, 0, {}, "UA_ShopDrop" },
		{ USA, "Command_UpgradeAmericaTOWMissile", "AmericaWarFactory", US_TOW, nullptr, 0, {}, "UA_ShopTow" },
		{ USA, "Command_UpgradeAmericaAdvancedTraining", "AmericaStrategyCenter", US_CREWS, nullptr, 2500, { "Upgrade_AmericaCompositeArmor" }, "UA_ShopCrew" },
		{ USA, "Command_UpgradeAmericaLaserMissiles", "AmericaAirfield", US_AIR, nullptr, 0, { "Upgrade_AmericaBunkerBusters", "Upgrade_ComancheRocketPods" }, "UA_ShopStrike" },

		{ NATO, "Command_UpgradeAmericaRangerCaptureBuilding", "AirF_AmericaBarracks", CAPTURE, nullptr, 500, {}, "UA_ShopCapture" },
		{ NATO, "Command_NT_Pledge35", "AirF_AmericaCommandCenter", NT_35, nullptr, 0, {}, "UA_ShopPledge" },
		{ NATO, "Command_NT_Pledge50", "AirF_AmericaCommandCenter", NT_50, "NT_Upgrade_Pledge35", 0, {}, "UA_ShopPledge50" },
		{ NATO, "Command_UpgradeBlueDragonsGuidedShell", "AirF_AmericaWarFactory", NT_SHELL, nullptr, 2500, { "Upgrade_AmericaLaserMissiles", "Upgrade_AmericaBunkerBusters", "Upgrade_ComancheRocketPods" }, "UA_ShopShell" },
		{ NATO, "Command_UpgradeBlueDragonsImprovedEngine", "AirF_AmericaStrategyCenter", NT_ENGINE, nullptr, 0, {}, "UA_ShopEngine" },

		{ ISRAEL, "Command_UpgradeAmericaRangerCaptureBuilding", "SupW_AmericaBarracks", CAPTURE, nullptr, 500, {}, "UA_ShopCapture" },
		{ ISRAEL, "Command_IL_ArmsExport", "SupW_AmericaStrategyCenter", IL_EXPORT, nullptr, 0, {}, "UA_ShopExport" },
		{ ISRAEL, "Command_UpgradeMachbetMissile", "SupW_AmericaWarFactory", IL_MACHBET, nullptr, 0, {}, "UA_ShopLaunch" },
		{ ISRAEL, "Command_UpgradeBodyArmor", "DF_FieldHospital", IL_BODY, nullptr, 0, { "Upgrade_IDFConscriptGear" }, "UA_ShopVest" },

		{ RUSSIA, "Command_UpgradeGLARebelCaptureBuilding", "RU_Barracks", CAPTURE, nullptr, 500, {}, "UA_ShopCapture" },
		{ RUSSIA, "Command_UpgradeMBTUpgrade", "RU_ResearchCenter", RF_TANKS, nullptr, 0, {}, "UA_ShopArmour" },
		{ RUSSIA, "Command_UpgradeTunguskaMissile", "RU_ResearchCenter", RF_TUNGUSKA, nullptr, 0, {}, "UA_ShopFlak" },
		{ RUSSIA, "Command_UpgradeBTRGrenadeLauncher", "RU_ResearchCenter", RF_GRENADES, nullptr, 2500, { "Upgrade_IraqBMPRocket", "Upgrade_ComancheRocketPods" }, "UA_ShopGrenades" },

		{ CHINA, "Command_UpgradeChinaRedguardCaptureBuilding", "ChinaBarracks", CAPTURE, nullptr, 500, {}, "UA_ShopCapture" },
		{ CHINA, "Command_UpgradeChinaNationalism", "ChinaPropagandaCenter", CN_NATION, nullptr, 0, { "Upgrade_ChinaSubliminalMessaging" }, "UA_ShopFormation" },
		{ CHINA, "Button_BetterCnModernMilitaryFromProp", "ChinaPropagandaCenter", CN_MODERN, nullptr, 0, {}, "CN_AbModAll" },		// one purchase instead of one for every machine, tools/super/trim.py
		{ CHINA, "Command_UpgradeChinaBlackNapalm", "ChinaWarFactory", CN_NAPALM, nullptr, 0, {}, "UA_ShopNapalm" },
		{ CHINA, "Command_UpgradeChinaSatelliteHackTwo", "ChinaInternetCenter", CN_HACK, nullptr, 0, {}, "UA_ShopHack" },

		{ KOREA, "Command_UpgradeChinaRedguardCaptureBuilding", "NorthKorea_Barracks", CAPTURE, nullptr, 500, {}, "UA_ShopCapture" },
		{ KOREA, "Command_KP_ShellContract", "Nuke_ChinaSupplyCenter", KP_CONTRACT, nullptr, 0, {}, "UA_ShopContract" },
		{ KOREA, "Command_UpgradeStrela2Missile", "NorthKorea_WarFactory", KP_MISSILES, nullptr, 0, {}, "UA_ShopSam" },
		{ KOREA, "Command_UpgradeChinaUraniumShells", "NorthKorea_ResearchCenter", KP_URANIUM, nullptr, 0, {}, "UA_ShopUranium" },
		{ KOREA, "Command_UpgradeNukeWarhead", "NorthKorea_ResearchCenter", KP_NUKE, nullptr, 0, {}, "UA_ShopNuke" },

		{ IRAN, "Command_UpgradeGLARebelCaptureBuilding", "BaathIraqBarracks", CAPTURE, nullptr, 500, {}, "UA_ShopCapture" },
		{ IRAN, "Command_IN_ShadowFleet", "BaathIraqOilSupply", IN_FLEET, nullptr, 0, {}, "UA_ShopFleet" },
		{ IRAN, "Command_IN_ShahedLine", "BaathIraqwarfactory", IN_LINE, nullptr, 0, {}, "UA_ShopShaheds" },
		{ IRAN, "Command_UpgradeGLAAPRockets", "BaathIraqSaddamPalace", IN_ROCKETS, nullptr, 2500, { "Upgrade_IraqBMPRocket", "Upgrade_ComancheRocketPods" }, "UA_ShopRpg" },
		{ IRAN, "Command_UpgradeBaath_IraqCamouflage", "BaathIraqSaddamPalace", IN_GUARD, nullptr, 2500, { "Upgrade_AmericaCompositeArmor" }, "UA_ShopGuard" },
	};
	const Int COUNT = (Int)ARRAY_SIZE(GOODS);

	/// nobody sells them on this map: they changed little, or come with the machine (FREE)
	const char *const GONE[] =
	{
		"Upgrade_UkraineChemArmor", "Upgrade_AmericaChemicalSuits", "Upgrade_IraqChemArmor", "Upgrade_ChinaNeutronShells", "Upgrade_AmericaMOAB",
		"Upgrade_AmericaDroneArmor", "Upgrade_AmericaRangerFlashBangGrenade", "Upgrade_FalconImprovedAfterBurner", "Upgrade_ChinaRadar",
		"Upgrade_GLARadarVanScan", "Upgrade_GLAAPBullets", "Upgrade_IraqPatriotism", "Upgrade_GLAInfantryRebelBoobyTrapAttack",
		"Nuke_Upgrade_ChinaFusionReactors", "Upgrade_MerkavaMissileDefense", "Upgrade_AmericaSentryDroneGun", "Upgrade_AmericaAdvancedControlRods",
		"Upgrade_AmericaCountermeasures", "Upgrade_NamerArmor", "Upgrade_ChinaAircraftArmor",
		// the drones of single machines: every machine buys them here, see UAEscort.h
		"Work_UsScoutDrone", "Work_UsLineDrone", "Work_UsLanceDrone", "Upgrade_AM_EyeDrone", "Upgrade_AM_GuardDrone", "Upgrade_AM_HellDrone",
		"Upgrade_CN_EyeDrone", "Upgrade_CN_HawkDrone",
	};
	const char *const MINES[] = { "Upgrade_ChinaMines", "Upgrade_ChinaEMPMines" };		///< the ones of single buildings: the shop lays a ring instead

	/// what an army has from the first second
	const struct { const char *army, *upgrade; } FREE[] =
	{
		{ USA, "Upgrade_AmericaRangerFlashBangGrenade" },		// its button stands on the soldier, nobody sells it any more
		{ USA, "Upgrade_AmericaSentryDroneGun" }, { USA, "Upgrade_AmericaAdvancedControlRods" }, { USA, "Upgrade_AmericaCountermeasures" },
		{ NATO, "Upgrade_AmericaAdvancedControlRods" }, { NATO, "Upgrade_AmericaCountermeasures" },
		{ ISRAEL, "Upgrade_AmericaAdvancedControlRods" }, { ISRAEL, "Upgrade_AmericaCountermeasures" }, { ISRAEL, "Upgrade_NamerArmor" },
		{ RUSSIA, "Upgrade_AmericaCountermeasures" }, { RUSSIA, "Upgrade_GLARadarVanScan" }, { CHINA, "Upgrade_ChinaAircraftArmor" },
		{ IRAN, "Upgrade_AmericaSentryDroneGun" }, { IRAN, "Upgrade_AmericaCountermeasures" }, { IRAN, "Upgrade_GLAInfantryRebelBoobyTrapAttack" },
	};

	struct Order { Int good; UnsignedInt due; };				///< one per player, good < 0 = none

	Order s_orders[MAX_PLAYER_COUNT];
	Bool s_built[MAX_PLAYER_COUNT][COUNT] = {};				///< has the building that this good needs, looked up twice a second
	UnsignedInt s_repairAgain[MAX_PLAYER_COUNT] = {}, s_smokeAgain[MAX_PLAYER_COUNT] = {}, s_tourniquetAgain[MAX_PLAYER_COUNT] = {}, s_dronegunAgain[MAX_PLAYER_COUNT] = {}, s_jamgunAgain[MAX_PLAYER_COUNT] = {};
	struct Came { Coord3D at; UnsignedInt until; } s_came[MAX_PLAYER_COUNT] = {};		///< drawing only
	Bool s_on = FALSE;																///< the Rubizh map
	std::vector<NameKeyType> s_hidden;								///< sorted

	Player *playerAt( Int index ) { return index >= 0 && index < ThePlayerList->getPlayerCount() ? ThePlayerList->getNthPlayer(index) : nullptr; }

	Bool isArmy( const Player *player, const char *army ) { return player->getPlayerTemplate() && player->getPlayerTemplate()->getSide().compareNoCase(army) == 0; }

	const UpgradeTemplate *findUpgrade( const char *name )
	{
		const UpgradeTemplate *u = name && TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(name) : nullptr;
		return u || !name || !TheUpgradeCenter ? u : TheUpgradeCenter->findUpgrade(UANames_ours(name));
	}

	const ThingTemplate *findBuilding( const char *name )
	{
		const ThingTemplate *t = TheThingFactory->findTemplate(name, FALSE);
		return t ? t : TheThingFactory->findTemplate(UANames_ours(name), FALSE);
	}

	const UpgradeTemplate *upgradeOf( Int good )
	{
		const CommandButton *b = UAShop_button(good);
		return b ? b->getUpgradeTemplate() : nullptr;
	}

	Bool shopper( const Player *player ) { return s_on && player && player->isPlayerActive() && UAHud_side(player) != 0; }

	Bool stands( const Object *obj )
	{
		return !obj->isEffectivelyDead() && !obj->isDestroyed() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && !obj->testStatus(OBJECT_STATUS_SOLD);
	}

	const ThingTemplate *mineKind() { return findBuilding("ChinaStandardMine"); }

	/// where the mines of a building lie: in a ring around it, whatever army built it
	Real ringOf( const Object *building ) { return building->getGeometryInfo().getBoundingCircleRadius() + 14.0f; }
	Int ringCount( const Object *building ) { return max(8, REAL_TO_INT(2.0f * PI * ringOf(building) / MINE_STEP)); }

	/// a building can be mined again once half of its ring is gone
	Bool wantsMines( const Object *building )
	{
		const ThingTemplate *kind = mineKind();
		Int lie = 0;
		for (const Object *o = kind ? TheGameLogic->getFirstObject() : nullptr; o; o = o->getNextObject())
			lie += o->getProducerID() == building->getID() && o->getTemplate()->isEquivalentTo(kind) && !o->isEffectivelyDead() ? 1 : 0;
		return kind && 2 * lie < ringCount(building);
	}

	/// one mine, not in water, on a cliff or under another building that one can click (the slabs of the bases are structures too)
	Bool layMine( const Object *building, Coord3D at )
	{
		if (TheTerrainLogic->isUnderwater(at.x, at.y) || TheTerrainLogic->isCliffCell(at.x, at.y))
			return FALSE;
		const ThingTemplate *kind = mineKind();
		ObjectIterator *touching = ThePartitionManager->iteratePotentialCollisions(&at, kind->getTemplateGeometryInfo(), 0.0f);
		MemoryPoolObjectHolder hold(touching);
		for (Object *o = touching->first(); o; o = touching->next())
			if (o != building && o->isKindOf(KINDOF_STRUCTURE) && o->isKindOf(KINDOF_SELECTABLE) && UAHud_side(o->getControllingPlayer()) != 0)
			{
				if (UASelfTest_on())
					fprintf(stderr, "[SHOP] no mine under %s\n", o->getTemplate()->getName().str());
				return FALSE;
			}
		at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
		Object *mine = TheThingFactory->newObject(kind, building->getControllingPlayer()->getDefaultTeam());
		mine->setPosition(&at);
		mine->setOrientation(building->getOrientation());
		mine->setProducer(building);
		for (BehaviorModule **m = mine->getBehaviorModules(); *m; ++m)
			if (LandMineInterface *land = (*m)->getLandMineInterface())
			{
				land->setScootParms(*building->getPosition(), at);
				break;
			}
		return TRUE;
	}

	void makeHidden()
	{
		s_hidden.clear();
		const auto hide = [](const char *name)
		{
			s_hidden.push_back(TheNameKeyGenerator->nameToKey(name));
			s_hidden.push_back(TheNameKeyGenerator->nameToKey(UANames_ours(name)));
		};
		for (Int i = 0; i < COUNT; ++i)
		{
			if (const UpgradeTemplate *u = upgradeOf(i))
				s_hidden.push_back(u->getUpgradeNameKey());
			for (const char *more : GOODS[i].more)
				if (more)
					hide(more);
		}
		for (const char *name : GONE)
			hide(name);
		for (const char *name : MINES)
			hide(name);
		std::sort(s_hidden.begin(), s_hidden.end());
		s_hidden.erase(std::unique(s_hidden.begin(), s_hidden.end()), s_hidden.end());
	}

	/// the buildings that stand; an upgrade of one building (the drones of the factory) goes to every such building, later ones too
	void lookForBuildings()
	{
		static const ThingTemplate *s_kinds[COUNT] = {};
		for (Int i = 0; i < COUNT; ++i)
			s_kinds[i] = findBuilding(GOODS[i].building);
		memset(s_built, 0, sizeof(s_built));
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			const Player *p = obj->isKindOf(KINDOF_STRUCTURE) ? obj->getControllingPlayer() : nullptr;
			if (!p || !p->getPlayerTemplate() || !stands(obj))
				continue;
			for (Int i = 0; i < COUNT; ++i)
			{
				if (!s_kinds[i] || !isArmy(p, GOODS[i].army) || !obj->getTemplate()->isEquivalentTo(s_kinds[i]))
					continue;
				s_built[p->getPlayerIndex()][i] = TRUE;
				const UpgradeTemplate *u = upgradeOf(i);
				if (u && u->getUpgradeType() == UPGRADE_TYPE_OBJECT && p->hasUpgradeComplete(u) && !obj->hasUpgrade(u))
					obj->giveUpgrade(u);
			}
		}
	}

	void complete( Player *player, Int good )
	{
		const UpgradeTemplate *u = upgradeOf(good);
		if (!u)
			return;
		player->addUpgrade(u, UPGRADE_STATUS_COMPLETE);
		for (const char *more : GOODS[good].more)
			if (const UpgradeTemplate *m = findUpgrade(more))
				if (!player->hasUpgradeComplete(m))
					player->addUpgrade(m, UPGRADE_STATUS_COMPLETE);
		TheScriptEngine->notifyOfCompletedUpgrade(player->getPlayerIndex(), u->getUpgradeName(), INVALID_ID);
		if (UASelfTest_on())
			fprintf(stderr, "[SHOP] player %d has %s, frame %u\n", player->getPlayerIndex(), u->getUpgradeName().str(), TheGameLogic->getFrame());
		if (player->isLocalPlayer())
		{
			UnicodeString t;
			t.format(UA_T(L"%ls: \u0443\u0436\u0435 \u0434\u0456\u0454", L"%ls: ready"), UAShop_name(good).str());
			UAFeed_say(UAFEED_GOOD, TRUE, t);
			UASound_ui("UA_ShopReady");
			if (TheEva)
				TheEva->setShouldPlay(EVA_UpgradeComplete);
		}
	}

	Bool buy( Player *player, Int good )
	{
		const UAShopState state = UAShop_state(player, good);
		if (state == UASHOP_POOR && player->isLocalPlayer() && TheEva)
			TheEva->setShouldPlay(EVA_InsufficientFunds);
		if (state != UASHOP_FOR_SALE)
			return FALSE;
		Order& o = s_orders[player->getPlayerIndex()];
		player->getMoney()->withdraw(UAShop_price(player, good));
		player->addUpgrade(upgradeOf(good), UPGRADE_STATUS_IN_PRODUCTION);
		UASound_mine(player, "UA_ShopBuy");
		o.good = good;
		o.due = TheGameLogic->getFrame() + ROAD;
		if (UASelfTest_on())
			fprintf(stderr, "[SHOP] player %d buys %s for %d, frame %u\n", player->getPlayerIndex(), upgradeOf(good)->getUpgradeName().str(), UAShop_price(player, good), TheGameLogic->getFrame());
		return TRUE;
	}

	void mine( Player *player, Object *building )
	{
		if (!UAShop_canMine(player, building))
			return;
		if ((Int)player->getMoney()->countMoney() < UASHOP_MINES_PRICE)
		{
			if (player->isLocalPlayer() && TheEva)
				TheEva->setShouldPlay(EVA_InsufficientFunds);
			return;
		}
		const Int count = ringCount(building);
		Int laid = 0;
		for (Int i = 0; i < count; ++i)
		{
			const Real a = 2.0f * PI * i / count;
			Coord3D where = *building->getPosition();
			where.x += ringOf(building) * Cos(a);
			where.y += ringOf(building) * Sin(a);
			laid += layMine(building, where) ? 1 : 0;
		}
		if (laid == 0)
			return;
		player->getMoney()->withdraw(UASHOP_MINES_PRICE);
		UASound_at("UA_MinesLaid", *building->getPosition());
		if (UASelfTest_on())
			fprintf(stderr, "[SHOP] player %d mines %s, %d of %d, frame %u\n", player->getPlayerIndex(), building->getTemplate()->getName().str(), laid, count, TheGameLogic->getFrame());
		if (player->isLocalPlayer() && TheInGameUI)
		{
			Coord3D at = *building->getPosition();
			at.z += building->getGeometryInfo().getMaxHeightAbovePosition();
			TheInGameUI->addFloatingText(UnicodeString(UA_T(L"\u0417\u0430\u043c\u0456\u043d\u043e\u0432\u0430\u043d\u043e", L"Mined")), &at, GameMakeColor(242, 181, 58, 255));
		}
	}

	/// where = nullptr: anywhere
	Bool wantsRepair( const Object *obj, const Player *player, const Coord3D *where )
	{
		const BodyModuleInterface *body = obj->isKindOf(KINDOF_VEHICLE) && !obj->isKindOf(KINDOF_AIRCRAFT) && stands(obj) ? obj->getBodyModule() : nullptr;
		if (!body || !obj->getControllingPlayer() || UAHud_side(obj->getControllingPlayer()) != UAHud_side(player) || body->getHealth() >= body->getMaxHealth())
			return FALSE;
		const Real dx = where ? obj->getPosition()->x - where->x : 0.0f, dy = where ? obj->getPosition()->y - where->y : 0.0f;
		return dx * dx + dy * dy <= UASHOP_REPAIR_RADIUS * UASHOP_REPAIR_RADIUS;
	}

	/// machines in the circle that lack health: his own first, then those of his friends, the worst hit first
	void repair( Player *player, const Coord3D& where )
	{
		struct Hurt { Bool own; Real health; Object *machine; };
		UnsignedInt& again = s_repairAgain[player->getPlayerIndex()];
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (frame < again)
			return;
		std::vector<Hurt> hurt;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!wantsRepair(obj, player, &where))
				continue;
			const BodyModuleInterface *body = obj->getBodyModule();
			hurt.push_back(Hurt{ obj->getControllingPlayer() == player, body->getHealth() / body->getMaxHealth(), obj });
		}
		if (hurt.empty())
		{
			if (player->isLocalPlayer() && TheInGameUI)
				TheInGameUI->message(UnicodeString(UA_T(L"\u0422\u0443\u0442 \u043d\u0435\u043c\u0430 \u0447\u043e\u0433\u043e \u043b\u0430\u0433\u043e\u0434\u0438\u0442\u0438", L"Nothing to repair here")));
			return;
		}
		if ((Int)player->getMoney()->countMoney() < UASHOP_REPAIR_PRICE)
		{
			if (player->isLocalPlayer() && TheEva)
				TheEva->setShouldPlay(EVA_InsufficientFunds);
			return;
		}
		std::sort(hurt.begin(), hurt.end(), []( const Hurt& a, const Hurt& b )
			{ return a.own != b.own ? a.own : a.health != b.health ? a.health < b.health : a.machine->getID() < b.machine->getID(); });
		player->getMoney()->withdraw(UASHOP_REPAIR_PRICE);
		again = frame + REPAIR_AGAIN;
		s_came[player->getPlayerIndex()] = Came{ where, frame + CIRCLE_SHOWS };
		for (size_t i = 0; i < hurt.size() && i < MOST_REPAIRED; ++i)
		{
			Object *machine = hurt[i].machine;
			const Real points = machine->getBodyModule()->getMaxHealth() * REPAIRED;
			machine->attemptHealing(points, nullptr);
			UASound_at("UA_FieldRepair", *machine->getPosition());
			UAHelp_repaired(player, machine, points);
			const Bool seen = player->isLocalPlayer() || machine->getControllingPlayer()->isLocalPlayer();
			if (seen && TheInGameUI)
			{
				Coord3D at = *machine->getPosition();
				at.z += 22.0f;
				TheInGameUI->addFloatingText(UnicodeString(UA_T(L"\u041f\u043e\u043b\u0430\u0433\u043e\u0434\u0436\u0435\u043d\u043e", L"Repaired")), &at, GameMakeColor(140, 214, 104, 255));
			}
		}
		if (UASelfTest_on())
			fprintf(stderr, "[SHOP] player %d repairs %d machines, frame %u\n", player->getPlayerIndex(), min((Int)hurt.size(), (Int)MOST_REPAIRED), frame);
	}

	/// soldiers of his side who lack health or lie wounded; where = nullptr: anywhere
	Bool wantsTourniquet( const Object *obj, const Player *player, const Coord3D *where )
	{
		const BodyModuleInterface *body = obj->isKindOf(KINDOF_INFANTRY) && stands(obj) ? obj->getBodyModule() : nullptr;
		if (!body || !obj->getControllingPlayer() || UAHud_side(obj->getControllingPlayer()) != UAHud_side(player) || body->getHealth() >= body->getMaxHealth())
			return FALSE;
		if ((UARescue_lies(obj->getID()) && !UARescue_treatable(obj->getID())) || UATourniquet_left(obj->getID()) > 0)		// a second one adds nothing
			return FALSE;
		const Real dx = where ? obj->getPosition()->x - where->x : 0.0f, dy = where ? obj->getPosition()->y - where->y : 0.0f;
		return dx * dx + dy * dy <= UASHOP_TOURNIQUET_RADIUS * UASHOP_TOURNIQUET_RADIUS;
	}

	/// Soldiers in the circle: his own first, then those of his friends; who lies on the ground before the others, he gets up at once
	void tourniquet( Player *player, const Coord3D& where )
	{
		struct Hurt { Bool own, lies; Real health; Object *man; };
		UnsignedInt& again = s_tourniquetAgain[player->getPlayerIndex()];
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (frame < again)
			return;
		std::vector<Hurt> hurt;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (wantsTourniquet(obj, player, &where))
				hurt.push_back(Hurt{ obj->getControllingPlayer() == player, UARescue_lies(obj->getID()), obj->getBodyModule()->getHealth() / obj->getBodyModule()->getMaxHealth(), obj });
		if (hurt.empty())
		{
			if (player->isLocalPlayer() && TheInGameUI)
				TheInGameUI->message(UnicodeString(UA_T(L"\u0422\u0443\u0442 \u043d\u0435\u043c\u0430\u0454 \u043f\u043e\u0440\u0430\u043d\u0435\u043d\u0438\u0445", L"Nobody is wounded here")));
			return;
		}
		if ((Int)player->getMoney()->countMoney() < UASHOP_TOURNIQUET_PRICE)
		{
			if (player->isLocalPlayer() && TheEva)
				TheEva->setShouldPlay(EVA_InsufficientFunds);
			return;
		}
		std::sort(hurt.begin(), hurt.end(), []( const Hurt& a, const Hurt& b )
			{ return a.own != b.own ? a.own : a.lies != b.lies ? a.lies : a.health != b.health ? a.health < b.health : a.man->getID() < b.man->getID(); });
		player->getMoney()->withdraw(UASHOP_TOURNIQUET_PRICE);
		again = frame + TOURNIQUET_AGAIN;
		s_came[player->getPlayerIndex()] = Came{ where, frame + CIRCLE_SHOWS };
		UASound_at("UA_Tourniquet", where, "UA_NetOn");
		Bool seen = player->isLocalPlayer();
		Int treated = 0, up = 0;
		for (size_t i = 0; i < hurt.size() && i < MOST_TREATED; ++i)
		{
			Object *man = hurt[i].man;
			const Real whole = man->getBodyModule()->getMaxHealth(), gets = min(whole * TREATED, whole - man->getBodyModule()->getHealth());
			if (!UARescue_heal(man, TREATED, UATOURNIQUET_FRAMES))		// little by little, see UATourniquet.h
				continue;
			up += hurt[i].lies ? 1 : 0;
			UAHelp_repaired(player, man, gets);			// all of it at once: whoever fights on with it owes it to him from now on
			seen = seen || man->getControllingPlayer()->isLocalPlayer();
			++treated;
		}
		if (seen && TheInGameUI)
		{
			Coord3D at = where;
			at.z = TheTerrainLogic->getGroundHeight(at.x, at.y) + 26.0f;
			UnicodeString text;
			text.format(UA_T(L"\u041f\u0456\u0434\u043b\u0456\u043a\u043e\u0432\u0430\u043d\u043e: %d", L"Treated: %d"), treated);
			TheInGameUI->addFloatingText(text, &at, GameMakeColor(140, 214, 104, 255));
		}
		if (UASelfTest_on())
			fprintf(stderr, "[SHOP] player %d treats %d soldiers, %d of them get up, frame %u\n", player->getPlayerIndex(), treated, up, frame);
	}

	/// soldiers of his side who can carry a gun against drones and have none; where = nullptr: anywhere
	Bool wantsDronegun( const Object *obj, const Player *player, const Coord3D *where )
	{
		if (!obj->isKindOf(KINDOF_INFANTRY) || !obj->getControllingPlayer() || UAHud_side(obj->getControllingPlayer()) != UAHud_side(player) || !UADroneShot_mayCarry(obj))
			return FALSE;
		const Real dx = where ? obj->getPosition()->x - where->x : 0.0f, dy = where ? obj->getPosition()->y - where->y : 0.0f;
		return dx * dx + dy * dy <= UASHOP_DRONEGUN_RADIUS * UASHOP_DRONEGUN_RADIUS;
	}

	Bool isGun( Int good ) { return good == UASHOP_DRONEGUN || good == UASHOP_JAMGUN; }		///< for soldiers, against drones

	/// his own soldiers first, then those of his friends; the nearest to the middle of the circle before the others
	void dronegun( Player *player, const Coord3D& where, Int good )
	{
		struct Man { Bool own; Real gap; Object *man; };
		const Bool jams = good == UASHOP_JAMGUN;
		const Int price = jams ? UASHOP_JAMGUN_PRICE : UASHOP_DRONEGUN_PRICE;
		const size_t guns = jams ? 1 : DRONEGUNS;
		UnsignedInt& again = (jams ? s_jamgunAgain : s_dronegunAgain)[player->getPlayerIndex()];
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (frame < again)
			return;
		std::vector<Man> men;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (wantsDronegun(obj, player, &where))
				men.push_back(Man{ obj->getControllingPlayer() == player, sqr(obj->getPosition()->x - where.x) + sqr(obj->getPosition()->y - where.y), obj });
		if (men.empty())
		{
			if (player->isLocalPlayer() && TheInGameUI)
				TheInGameUI->message(UnicodeString(UA_T(L"\u0422\u0443\u0442 \u043d\u0435\u043c\u0430\u0454 \u0431\u0456\u0439\u0446\u0456\u0432 \u0434\u043b\u044f \u0440\u0443\u0448\u043d\u0438\u0446\u0456", L"No soldiers here for the gun")));
			return;
		}
		if ((Int)player->getMoney()->countMoney() < price)
		{
			if (player->isLocalPlayer() && TheEva)
				TheEva->setShouldPlay(EVA_InsufficientFunds);
			return;
		}
		std::sort(men.begin(), men.end(), []( const Man& a, const Man& b )
			{ return a.own != b.own ? a.own : a.gap != b.gap ? a.gap < b.gap : a.man->getID() < b.man->getID(); });
		player->getMoney()->withdraw(price);
		again = frame + DRONEGUN_AGAIN;
		s_came[player->getPlayerIndex()] = Came{ where, frame + CIRCLE_SHOWS };
		UASound_at("UA_DroneGunTaken", where, "UA_NetOn");
		for (size_t i = 0; i < men.size() && i < guns; ++i)
		{
			UADroneShot_arm(men[i].man, jams ? UADRONESHOT_JAMGUN : UADRONESHOT_GUN);
			if (TheInGameUI && (player->isLocalPlayer() || men[i].man->getControllingPlayer()->isLocalPlayer()))
			{
				Coord3D at = *men[i].man->getPosition();
				at.z += 18.0f;
				TheInGameUI->addFloatingText(UnicodeString(jams ? UA_T(L"\u0420\u0415\u0411-\u0440\u0443\u0448\u043d\u0438\u0446\u044f", L"Jammer rifle") : UA_T(L"\u0420\u0443\u0448\u043d\u0438\u0446\u044f \u043f\u0440\u043e\u0442\u0438 \u0434\u0440\u043e\u043d\u0456\u0432", L"Anti-drone gun")), &at, GameMakeColor(140, 214, 104, 255));
			}
		}
		if (UASelfTest_on())
			fprintf(stderr, "[SHOP] player %d arms %d soldiers against drones%s, frame %u\n", player->getPlayerIndex(), (Int)min(men.size(), guns), jams ? " with a jammer" : "", frame);
	}

	void smoke( Player *player, const Coord3D& where )
	{
		UnsignedInt& again = s_smokeAgain[player->getPlayerIndex()];
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (frame < again)
			return;
		if ((Int)player->getMoney()->countMoney() < UASHOP_SMOKE_PRICE)
		{
			if (player->isLocalPlayer() && TheEva)
				TheEva->setShouldPlay(EVA_InsufficientFunds);
			return;
		}
		player->getMoney()->withdraw(UASHOP_SMOKE_PRICE);
		again = frame + SMOKE_AGAIN;
		UAField_smoke(player, where);
		UASound_at("UA_SmokeShot", where);
		if (UASelfTest_on())
			fprintf(stderr, "[SHOP] player %d lays smoke at %.0f %.0f, frame %u\n", player->getPlayerIndex(), where.x, where.y, frame);
	}

	/// bought for a circle on the battlefield, again and again
	Bool inCircle( Int good ) { return good == UASHOP_REPAIR || good == UASHOP_SMOKE || good == UASHOP_TOURNIQUET || isGun(good); }

	Bool notHere( const Player *player, const wchar_t *why )
	{
		if (player->isLocalPlayer() && TheInGameUI)
		{
			TheInGameUI->message(UnicodeString(why));
			UASound_ui("GUIClickDisabled");
		}
		return FALSE;
	}

	const wchar_t *swarmText() { return UA_T(L"\u041d\u0430\u043b\u0456\u0442 FPV \u0432\u0430\u0448\u043e\u0457 \u0441\u0442\u043e\u0440\u043e\u043d\u0438 \u0432\u0436\u0435 \u0442\u0440\u0438\u0432\u0430\u0454", L"Your side already has an FPV raid in the air"); }
	const wchar_t *hushedText() { return UA_T(L"\u0422\u0443\u0442 \u0433\u043b\u0443\u0448\u0430\u0442\u044c \u0437\u0432\u02bc\u044f\u0437\u043e\u043a: \u0437\u0430\u0447\u0435\u043a\u0430\u0439\u0442\u0435 \u043a\u0456\u043b\u044c\u043a\u0430 \u0441\u0435\u043a\u0443\u043d\u0434", L"The enemy jams this place: wait a few seconds"); }

	/// a strong good, see UAStrong.h; paid only if it works
	Bool strong( Player *player, Int good, const Coord3D& where )
	{
		const UAShopState state = UAShop_state(player, good);
		if (state == UASHOP_POOR && player->isLocalPlayer() && TheEva)
			TheEva->setShouldPlay(EVA_InsufficientFunds);
		if (state != UASHOP_FOR_SALE)
			return FALSE;
		switch (UAStrong_use(player, good, where))
		{
			case UASTRONG_NOBODY: return notHere(player, UA_T(L"\u0423 \u043a\u043e\u043b\u0456 \u043d\u0435\u043c\u0430 \u043a\u043e\u043c\u0443 \u0434\u043e\u043f\u043e\u043c\u043e\u0433\u0442\u0438", L"There is nobody to help in the circle"));
			case UASTRONG_SWARM_FLIES: return notHere(player, swarmText());
			case UASTRONG_HUSHED: return notHere(player, hushedText());
			default: break;
		}
		static const char *const HEARD[UASTRONG_END - UASTRONG_FIRST] = { "UA_StrongLift", "UA_StrongIron", "UA_StrongSwarm", "UA_StrongNet", "UA_StrongHush" };
		UASound_at(HEARD[good - UASTRONG_FIRST], where);
		player->getMoney()->withdraw(UAShop_price(player, good));
		if (UASelfTest_on())
			fprintf(stderr, "[SHOP] player %d uses strong good %d at %.0f %.0f, frame %u\n", player->getPlayerIndex(), good, where.x, where.y, TheGameLogic->getFrame());
		return TRUE;
	}

	/// a crossing over the river, see UAPontoon.h; paid only if it can lie there
	Bool pontoon( Player *player, const Coord3D& where )
	{
		const UAShopState state = UAShop_state(player, UASHOP_PONTOON);
		if (state == UASHOP_POOR && player->isLocalPlayer() && TheEva)
			TheEva->setShouldPlay(EVA_InsufficientFunds);
		if (state != UASHOP_FOR_SALE)
			return FALSE;
		switch (UAPontoon_lay(player, where))
		{
			case UAPONTOON_FAR: return notHere(player, UA_T(L"\u0422\u0443\u0442 \u043d\u0435\u043c\u0430\u0454 \u0440\u0456\u0447\u043a\u0438, \u043d\u0430\u0432\u0435\u0434\u0456\u0442\u044c \u043d\u0430 \u0432\u043e\u0434\u0443", L"No river here, point at the water"));
			case UAPONTOON_BANK: return notHere(player, UA_T(L"\u0411\u0435\u0440\u0435\u0433\u0438 \u0442\u0443\u0442 \u0437\u0430\u0432\u0438\u0441\u043e\u043a\u0456 \u0430\u0431\u043e \u0440\u0456\u0447\u043a\u0430 \u0437\u0430\u0448\u0438\u0440\u043e\u043a\u0430", L"The banks are too steep here or the river is too wide"));
			case UAPONTOON_TAKEN: return notHere(player, UA_T(L"\u0422\u0443\u0442 \u0443\u0436\u0435 \u0454 \u043c\u0456\u0441\u0442, \u043e\u0431\u0435\u0440\u0456\u0442\u044c \u0456\u043d\u0448\u0435 \u043c\u0456\u0441\u0446\u0435", L"There is a bridge here already, pick another place"));
			case UAPONTOON_SECOND: return FALSE;
			default: break;
		}
		player->getMoney()->withdraw(UASHOP_PONTOON_PRICE);
		UASound_mine(player, "UA_ShopBuy");
		return TRUE;
	}

	/// one of the two guns for the main tank, see UAGun.h
	Bool gun( Player *player, Int good )
	{
		const UAShopState state = UAShop_state(player, good);
		if (state == UASHOP_POOR && player->isLocalPlayer() && TheEva)
			TheEva->setShouldPlay(EVA_InsufficientFunds);
		if (state != UASHOP_FOR_SALE)
			return FALSE;
		player->getMoney()->withdraw(UAShop_price(player, good));
		UAGun_order(player, good);
		UASound_mine(player, "UA_ShopBuy");
		if (UASelfTest_on())
			fprintf(stderr, "[SHOP] player %d buys gun %d, frame %u\n", player->getPlayerIndex(), good, TheGameLogic->getFrame());
		return TRUE;
	}

	/// the building that the tanks come from is looked up with the goods that need it too
	Bool gunBuilding( const Player *player )
	{
		const char *building = UAGun_building(player);
		for (Int i = 0; building && i < COUNT; ++i)
			if (isArmy(player, GOODS[i].army) && strcmp(GOODS[i].building, building) == 0)
				return s_built[player->getPlayerIndex()][i];
		return FALSE;
	}

	/// A bot helps its own group: smoke over troops under fire, repair for machines and tourniquets for soldiers that are badly hit.
	/// Its friends in the circle get their part of it.
	void botHelps( Player *player, Int good )
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		const Bool withSmoke = good == UASHOP_SMOKE, men = good == UASHOP_TOURNIQUET;
		if (UAShop_state(player, good) != UASHOP_FOR_SALE || (Int)player->getMoney()->countMoney() < UAShop_price(player, good) + BOT_FIELD_SPARE)
			return;
		std::vector<Coord3D> need;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getControllingPlayer() != player || obj->isKindOf(KINDOF_AIRCRAFT) || !obj->isKindOf(KINDOF_CAN_ATTACK) || !((!men && obj->isKindOf(KINDOF_VEHICLE)) || ((withSmoke || men) && obj->isKindOf(KINDOF_INFANTRY))) || !stands(obj))
				continue;
			const BodyModuleInterface *body = obj->getBodyModule();
			const UnsignedInt *hit = body ? body->getLastDamageTimestamp() : nullptr;
			if (body && (withSmoke ? hit && *hit != 0xffffffff && *hit + 2 * SECOND >= frame : body->getHealth() < 0.6f * body->getMaxHealth()))
				need.push_back(*obj->getPosition());
		}
		const Real reach = withSmoke ? UAFIELD_SMOKE_RADIUS : men ? UASHOP_TOURNIQUET_RADIUS : UASHOP_REPAIR_RADIUS;
		Int best = -1, most = withSmoke || men ? BOT_GROUP : BOT_GROUP - 1;
		for (size_t i = 0; i < need.size(); ++i)
		{
			Int n = 0;
			for (const Coord3D& other : need)
				if (sqr(other.x - need[i].x) + sqr(other.y - need[i].y) <= reach * reach)
					++n;
			if (n > most)
			{
				most = n;
				best = (Int)i;
			}
		}
		if (best < 0)
			return;
		if (withSmoke)
			smoke(player, need[best]);
		else if (men)
			tourniquet(player, need[best]);
		else
			repair(player, need[best]);
	}

	/// a bot arms a group of its soldiers that has no gun of this kind near, where drones keep flying, and never more than a few men; TRUE = it bought one
	Bool botArms( Player *player, Int good )
	{
		if (!UADroneShot_faced(UAHud_side(player)) || UAShop_state(player, good) != UASHOP_FOR_SALE || (Int)player->getMoney()->countMoney() < UAShop_price(player, good) + BOT_FIELD_SPARE)
			return FALSE;
		const Bool jams = good == UASHOP_JAMGUN;
		const Int kind = jams ? UADRONESHOT_JAMGUN : UADRONESHOT_GUN;
		const Real reach = jams ? 200.0f : 110.0f;			// of the gun
		Int armed = 0;
		std::vector<const Object *> men;
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->isKindOf(KINDOF_INFANTRY) && obj->getControllingPlayer() == player && stands(obj))
			{
				men.push_back(obj);
				armed += UADroneShot_gun(obj->getID()) == kind;
			}
		if (armed >= (jams ? BOT_JAMGUNS : BOT_DRONEGUNS))
			return FALSE;
		const Object *best = nullptr;
		Int most = BOT_GROUP;
		for (const Object *man : men)
		{
			if (!UADroneShot_mayCarry(man) || man->getAIUpdateInterface()->isMoving() || UADroneShot_visits(UAHud_side(player), *man->getPosition(), reach) < BOT_DRONES)
				continue;
			Int n = 0;
			for (const Object *other : men)
			{
				const Real gap = sqr(other->getPosition()->x - man->getPosition()->x) + sqr(other->getPosition()->y - man->getPosition()->y);
				if (gap <= reach * reach && UADroneShot_gun(other->getID()) == kind)
					n = -MAX_PLAYER_COUNT * 1000;
				else if (gap <= UASHOP_DRONEGUN_RADIUS * UASHOP_DRONEGUN_RADIUS)
					++n;
			}
			if (n > most)
			{
				most = n;
				best = man;
			}
		}
		if (best)
			dronegun(player, *best->getPosition(), good);
		return best != nullptr;
	}

	/// a bot uses a strong good when a whole group gains by it
	void botStrong( Player *player )
	{
		Int own[UASTRONG_OWN];
		const Int n = UAStrong_goods(player, own);
		for (Int i = 0; i < n; ++i)
		{
			Coord3D where;
			if (UAShop_state(player, own[i]) == UASHOP_FOR_SALE && (Int)player->getMoney()->countMoney() >= UAShop_price(player, own[i]) + BOT_FIELD_SPARE
				&& UAStrong_botWants(player, own[i], &where) && strong(player, own[i], where))
				return;
		}
	}

	/// the first good that a rich bot can have; it learns to capture by its own plan (UAOtaman)
	void botShops( Player *player )
	{
		for (Int i = 0; i < COUNT; ++i)
		{
			if (GOODS[i].text == CAPTURE || !isArmy(player, GOODS[i].army) || UAShop_state(player, i) != UASHOP_FOR_SALE)
				continue;
			const Int price = UAShop_price(player, i);
			if ((Int)player->getMoney()->countMoney() < price + BOT_SPARE || (player->uaGetAI() && !UAOtaman::maySpend(*player->uaGetAI(), price)))
				continue;
			buy(player, i);
			return;
		}
	}
}

//-------------------------------------------------------------------------------------------------
void UAShop_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	const Bool jumped = frame != s_last + 1;		// another match or a loaded one
	s_last = frame;
	const Bool was = s_on;
	s_on = TheScriptEngine && TheScriptEngine->getCounter("RzA6Clock") != nullptr;
	if (s_on && (!was || jumped))
	{
		makeHidden();
		if (TheControlBar)
			TheControlBar->markUIDirty();
	}
	if (!s_on || !ThePlayerList || !TheUpgradeCenter)
		return;
	if (jumped)
	{
		// what was on the way is not saved: a loaded game delivers it at once
		for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
		{
			s_orders[i].good = -1;
			s_repairAgain[i] = s_smokeAgain[i] = s_tourniquetAgain[i] = s_dronegunAgain[i] = s_jamgunAgain[i] = s_came[i].until = 0;
			Player *p = playerAt(i);
			for (Int k = 0; p && p->getPlayerTemplate() && k < COUNT; ++k)
				if (isArmy(p, GOODS[k].army) && upgradeOf(k) && p->hasUpgradeInProduction(upgradeOf(k)))
					complete(p, k);
		}
		lookForBuildings();
	}
	if (frame % (SECOND / 2) == 3)
		lookForBuildings();

	for (Int i = 0; i < ThePlayerList->getPlayerCount() && i < MAX_PLAYER_COUNT; ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!shopper(p))
			continue;
		if (s_orders[i].good >= 0 && frame >= s_orders[i].due)
		{
			const Int good = s_orders[i].good;
			s_orders[i].good = -1;
			complete(p, good);
		}
		if (frame % SECOND == 9)
			for (const auto& f : FREE)
			{
				const UpgradeTemplate *u = isArmy(p, f.army) ? findUpgrade(f.upgrade) : nullptr;
				if (u && !p->hasUpgradeComplete(u))
					p->addUpgrade(u, UPGRADE_STATUS_COMPLETE);
			}
		if (p->getPlayerType() == PLAYER_COMPUTER && frame >= BOT_FROM && frame % BOT_LOOK == (UnsignedInt)(13 + i))
			botShops(p);
		if (p->getPlayerType() == PLAYER_COMPUTER && frame >= BOT_FROM && frame % (3 * SECOND) == (UnsignedInt)(31 + i))
		{
			const Int turns[] = { UASHOP_SMOKE, UASHOP_REPAIR, UASHOP_TOURNIQUET };
			botHelps(p, turns[frame / (3 * SECOND) % 3]);
		}
		if (p->getPlayerType() == PLAYER_COMPUTER && frame >= BOT_FROM && frame % (4 * SECOND) == (UnsignedInt)(47 + i))
			botStrong(p);
		if (p->getPlayerType() == PLAYER_COMPUTER && frame >= BOT_FROM && frame % (12 * SECOND) == (UnsignedInt)(71 + i))
			if (!botArms(p, UASHOP_DRONEGUN))
				botArms(p, UASHOP_JAMGUN);
	}
}

//-------------------------------------------------------------------------------------------------
void UAShop_order( Player *player, Int good, ObjectID target, const Coord3D& where )
{
	if (UALevels_is(good))
	{
		UAWatch_begin(player);
		UALevels_order(player, good, where);
		UAWatch_end(player, good, nullptr, where);
		return;
	}
	if (!shopper(player))
		return;
	if (good == UASHOP_MINES)
		mine(player, TheGameLogic->findObjectByID(target));
	else if (UAStrong_is(good) || UAOrder_is(good))
	{
		UAWatch_begin(player);
		if (UAStrong_is(good))
			strong(player, good, where);
		else
			UAOrder_give(player, good, where);
		UAWatch_end(player, good, nullptr, where);
	}
	else if (UAEscort_is(good))
		UAEscort_order(player, good, TheGameLogic->findObjectByID(target));
	else if (UAGun_is(good))
		gun(player, good);
	else if (good == UASHOP_PONTOON)
		pontoon(player, where);
	else if (inCircle(good) && UAStrong_hushed(player, where))
		notHere(player, hushedText());
	else if (good == UASHOP_REPAIR)
		repair(player, where);
	else if (good == UASHOP_SMOKE)
		smoke(player, where);
	else if (good == UASHOP_TOURNIQUET)
		tourniquet(player, where);
	else if (isGun(good))
		dronegun(player, where, good);
	else
		buy(player, good);
}

Bool UAShop_hides( const UpgradeTemplate *upgrade )
{
	// before the first frame of a match the answer would come from the last one
	return s_on && upgrade && TheGameLogic && TheGameLogic->getFrame() > 0 && std::binary_search(s_hidden.begin(), s_hidden.end(), upgrade->getUpgradeNameKey());
}

Bool UAShop_hides( const ThingTemplate *unit )
{
	// the rocket pods of the Mi-24 are an upgrade dressed up as a unit, among the planes of the airfield: they come with a good of the shop
	return s_on && unit && TheGameLogic && TheGameLogic->getFrame() > 0 && unit->getName().compareNoCase("Mi24RocketsBetterUnit") == 0;
}

Bool UAShop_buy( Player *player, const UpgradeTemplate *upgrade )
{
	if (!shopper(player) || !upgrade)
		return FALSE;
	for (Int i = 0; i < COUNT; ++i)
		if (isArmy(player, GOODS[i].army) && upgradeOf(i) == upgrade)
			return buy(player, i);
	return FALSE;
}

Bool UAShop_mayUse( const Player *player, Int good, const Coord3D *where, UnicodeString *why )
{
	const auto no = [why]( const wchar_t *text ) { if (why) *why = UnicodeString(text); return FALSE; };
	if (good >= UALEVELS_USE && UALevels_is(good))
		return UACards_mayUse(player, good - UALEVELS_USE, UALevels_grade(player, good - UALEVELS_USE), where, why);
	if (where && UAShop_state(player, good) == UASHOP_POOR)
		return no(UA_T(L"\u0411\u0440\u0430\u043a\u0443\u0454 \u0433\u0440\u043e\u0448\u0435\u0439", L"Not enough money"));
	if (UAOrder_is(good))
	{
		if (where && ThePartitionManager->getShroudStatusForPlayer(player->getPlayerIndex(), where) == CELLSHROUD_CLEAR)
		{
			const SpecialPowerTemplate *power = UAOrder_power(good);
			if (!UATrophy_finds(player, power, *where))
				return no(UA_T(L"\u0422\u0443\u0442 \u043d\u0435\u043c\u0430\u0454 \u043f\u0456\u0434\u0431\u0438\u0442\u043e\u0457 \u0432\u043e\u0440\u043e\u0436\u043e\u0457 \u0442\u0435\u0445\u043d\u0456\u043a\u0438", L"No knocked out enemy vehicle here"));
			if (!UASorties_finds(player, power, *where))
				return no(UA_T(L"\u0412\u043e\u0440\u043e\u0436\u0438\u0445 \u0431\u0443\u0434\u0456\u0432\u0435\u043b\u044c \u0442\u0443\u0442 \u043d\u0435 \u0432\u0438\u0434\u043d\u043e", L"No enemy buildings in sight here"));
		}
		return TRUE;
	}
	if (UAStrong_is(good))
		switch (UAStrong_mayUse(player, good, where))
		{
			case UASTRONG_NOBODY:
				if (good == UASTRONG_IRON)
					return no(UA_T(L"\u0422\u0443\u0442 \u043d\u0435\u043c\u0430\u0454 \u0432\u0456\u0439\u0441\u044c\u043a \u0441\u043e\u044e\u0437\u043d\u0438\u043a\u0456\u0432", L"No troops of your allies here"));
				return no(where ? UA_T(L"\u0422\u0443\u0442 \u043d\u0435\u043c\u0430\u0454 \u0434\u0443\u0436\u0435 \u043f\u043e\u0448\u043a\u043e\u0434\u0436\u0435\u043d\u0438\u0445 \u043c\u0430\u0448\u0438\u043d", L"No badly damaged vehicles here") : UA_T(L"\u0417\u0430\u0440\u0430\u0437 \u043d\u0435\u043c\u0430\u0454 \u0434\u0443\u0436\u0435 \u043f\u043e\u0448\u043a\u043e\u0434\u0436\u0435\u043d\u0438\u0445 \u043c\u0430\u0448\u0438\u043d", L"No vehicle is badly damaged now"));
			case UASTRONG_SWARM_FLIES: return no(swarmText());
			case UASTRONG_HUSHED: return no(hushedText());
			default: return TRUE;
		}
	if (inCircle(good))
	{
		if (where && UAStrong_hushed(player, *where))
			return no(hushedText());
		if (good == UASHOP_SMOKE)
			return TRUE;
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (good == UASHOP_REPAIR ? wantsRepair(obj, player, where) : isGun(good) ? wantsDronegun(obj, player, where) : wantsTourniquet(obj, player, where))
				return TRUE;
		if (isGun(good))
			return no(where ? UA_T(L"\u0422\u0443\u0442 \u043d\u0435\u043c\u0430\u0454 \u0431\u0456\u0439\u0446\u0456\u0432 \u0434\u043b\u044f \u0440\u0443\u0448\u043d\u0438\u0446\u0456", L"No soldiers here for the gun") : UA_T(L"\u041d\u0435\u043c\u0430\u0454 \u0431\u0456\u0439\u0446\u0456\u0432 \u0431\u0435\u0437 \u0440\u0443\u0448\u043d\u0438\u0446\u0456", L"Every soldier who can has a gun"));
		if (good == UASHOP_TOURNIQUET)
			return no(where ? UA_T(L"\u0422\u0443\u0442 \u043d\u0435\u043c\u0430\u0454 \u043f\u043e\u0440\u0430\u043d\u0435\u043d\u0438\u0445", L"Nobody is wounded here") : UA_T(L"\u0423\u0441\u044f \u043f\u0456\u0445\u043e\u0442\u0430 \u0437\u0434\u043e\u0440\u043e\u0432\u0430", L"All infantry is healthy"));
		return no(where ? UA_T(L"\u0422\u0443\u0442 \u043d\u0435\u043c\u0430 \u0447\u043e\u0433\u043e \u043b\u0430\u0433\u043e\u0434\u0438\u0442\u0438", L"Nothing to repair here") : UA_T(L"\u0423\u0441\u0456 \u043c\u0430\u0448\u0438\u043d\u0438 \u0446\u0456\u043b\u0456", L"All vehicles are whole"));
	}
	return TRUE;
}

Bool UAShop_canMine( const Player *player, const Object *building )
{
	return building && building->isKindOf(KINDOF_STRUCTURE) && UAHud_side(building->getControllingPlayer()) == UAHud_side(player) && UAHud_side(player) != 0 && stands(building) && wantsMines(building);
}

//-------------------------------------------------------------------------------------------------
Int UAShop_goods( const Player *player, Int out[UASHOP_OWN] )
{
	Int n = 0;
	for (Int i = 0; player && player->getPlayerTemplate() && i < COUNT && n < UASHOP_OWN; ++i)
		if (isArmy(player, GOODS[i].army) && upgradeOf(i))
			out[n++] = i;
	return n;
}

UAShopState UAShop_state( const Player *player, Int good, Int *framesLeft )
{
	if (framesLeft)
		*framesLeft = 0;
	if (!shopper(player))
		return UASHOP_NOTHING;
	const Int money = (Int)player->getMoney()->countMoney();
	if (good == UASHOP_MINES)
		return money >= UASHOP_MINES_PRICE ? UASHOP_FOR_SALE : UASHOP_POOR;
	if (good == UASHOP_PONTOON)
	{
		const UnsignedInt frame = TheGameLogic->getFrame(), ready = UAPontoon_readyAt();
		if (UAPontoon_has(UAHud_side(player)))
			return UASHOP_BOUGHT;
		if (frame >= ready)
			return money >= UASHOP_PONTOON_PRICE ? UASHOP_FOR_SALE : UASHOP_POOR;
		if (framesLeft)
			*framesLeft = (Int)(ready - frame);
		return UASHOP_WAIT;
	}
	if (UAOrder_is(good))
		return UAOrder_state(player, good, framesLeft);
	if (inCircle(good))
	{
		const UnsignedInt frame = TheGameLogic->getFrame(), again = (good == UASHOP_REPAIR ? s_repairAgain : good == UASHOP_SMOKE ? s_smokeAgain : good == UASHOP_DRONEGUN ? s_dronegunAgain : good == UASHOP_JAMGUN ? s_jamgunAgain : s_tourniquetAgain)[player->getPlayerIndex()];
		if (frame >= again)
			return money >= UAShop_price(player, good) ? UASHOP_FOR_SALE : UASHOP_POOR;
		if (framesLeft)
			*framesLeft = (Int)(again - frame);
		return UASHOP_WAIT;
	}
	if (UAStrong_is(good))
	{
		Int own[UASTRONG_OWN];
		const Int n = UAStrong_goods(player, own);
		if (std::find(own, own + n, good) == own + n)
			return UASHOP_NOTHING;
		const UnsignedInt frame = TheGameLogic->getFrame(), ready = UAStrong_readyAt(player, good);
		if (frame >= ready)
			return money >= UAStrong_price(good) ? UASHOP_FOR_SALE : UASHOP_POOR;
		if (framesLeft)
			*framesLeft = (Int)(ready - frame);
		return UASHOP_WAIT;
	}
	if (UAGun_is(good))
	{
		if (!UAGun_sold(player))
			return UASHOP_NOTHING;
		const Int coming = UAGun_coming(player, framesLeft);
		if (coming == good)
			return UASHOP_COMING;
		if (framesLeft)
			*framesLeft = 0;
		if (UAGun_of(player) == good)
			return UASHOP_BOUGHT;
		if (coming)
			return UASHOP_BUSY;
		if (!gunBuilding(player))
			return UASHOP_BUILDING;
		return money >= UAGUN_PRICE ? UASHOP_FOR_SALE : UASHOP_POOR;
	}
	const UpgradeTemplate *u = good >= 0 && good < COUNT && isArmy(player, GOODS[good].army) ? upgradeOf(good) : nullptr;
	if (!u)
		return UASHOP_NOTHING;
	if (player->hasUpgradeComplete(u))
		return UASHOP_BOUGHT;
	const Order& o = s_orders[player->getPlayerIndex()];
	if (o.good == good)
	{
		if (framesLeft)
			*framesLeft = max(1, (Int)(o.due - TheGameLogic->getFrame()));
		return UASHOP_COMING;
	}
	const UpgradeTemplate *before = findUpgrade(GOODS[good].after);
	if (before && !player->hasUpgradeComplete(before))
		return UASHOP_AFTER;
	if (!s_built[player->getPlayerIndex()][good])
		return UASHOP_BUILDING;
	if (o.good >= 0)
		return UASHOP_BUSY;
	return money >= UAShop_price(player, good) ? UASHOP_FOR_SALE : UASHOP_POOR;
}

Int UAShop_circles( UAFieldCircle out[], Int most )
{
	Int n = 0;
	const UnsignedInt frame = TheGameLogic->getFrame();
	for (Int i = 0; i < MAX_PLAYER_COUNT && n < most; ++i)
		if (s_came[i].until > frame && s_came[i].until <= frame + CIRCLE_SHOWS && playerAt(i))
			out[n++] = UAFieldCircle{ s_came[i].at, UASHOP_REPAIR_RADIUS, UAHud_side(playerAt(i)) };
	return n;
}

Int UAShop_again( Int good )
{
	return good == UASHOP_REPAIR ? (Int)REPAIR_AGAIN : good == UASHOP_SMOKE ? (Int)SMOKE_AGAIN : good == UASHOP_TOURNIQUET ? (Int)TOURNIQUET_AGAIN : isGun(good) ? (Int)DRONEGUN_AGAIN : UAStrong_is(good) ? (Int)UAStrong_again(good) : 0;
}

Int UAShop_price( const Player *player, Int good )
{
	if (good == UASHOP_MINES)
		return UASHOP_MINES_PRICE;
	if (good == UASHOP_REPAIR)
		return UASHOP_REPAIR_PRICE;
	if (good == UASHOP_SMOKE)
		return UASHOP_SMOKE_PRICE;
	if (good == UASHOP_TOURNIQUET)
		return UASHOP_TOURNIQUET_PRICE;
	if (good == UASHOP_DRONEGUN)
		return UASHOP_DRONEGUN_PRICE;
	if (good == UASHOP_JAMGUN)
		return UASHOP_JAMGUN_PRICE;
	if (good == UASHOP_PONTOON)
		return UASHOP_PONTOON_PRICE;
	if (UAStrong_is(good))
		return UAStrong_price(good);
	if (UAOrder_is(good))
		return UAOrder_price(good);
	if (UAGun_is(good))
		return UAGUN_PRICE;
	if (UAEscort_is(good))
		return UAEscort_price(UAEscort_kind(good));
	const UpgradeTemplate *u = upgradeOf(good);
	return !u ? 0 : GOODS[good].price > 0 ? GOODS[good].price : u->calcCostToBuild(const_cast<Player *>(player));
}

const CommandButton *UAShop_button( Int good )
{
	if (good < 0 || good >= COUNT || !TheControlBar)
		return nullptr;
	const CommandButton *b = TheControlBar->findCommandButton(GOODS[good].button);
	return b ? b : TheControlBar->findCommandButton(UANames_ours(GOODS[good].button));
}

Bool UAShop_strong( Int good )
{
	if (UAStrong_is(good) || good == UASHOP_PONTOON)
		return TRUE;
	if (good < 0 || good >= COUNT)
		return FALSE;
	switch (GOODS[good].text)
	{
		case UA_FAR: case US_CREWS: case NT_50: case IL_EXPORT: case RF_TANKS: case CN_NATION: case KP_NUKE: case IN_GUARD: return TRUE;
		default: return FALSE;
	}
}

const char *UAShop_picture( Int good )
{
	const char *const STRONG[] = { "UA_ShopEvacuate", "UA_ShopIron", "UA_ShopSwarm", "UA_ShopDome", "UA_ShopHush" };
	if (UAStrong_is(good))
		return STRONG[good - UASTRONG_FIRST];
	if (UAOrder_is(good))
		return UAOrder_picture(good);
	if (UAGun_is(good))
		return good == UAGUN_LONG ? "UA_ShopLongGun" : "UA_ShopBurstGun";
	return good == UASHOP_MINES ? "UA_ShopMines" : good == UASHOP_REPAIR ? "UA_ShopRepair" : good == UASHOP_SMOKE ? "UA_ShopSmoke" : good == UASHOP_PONTOON ? "UA_ShopPontoon" : good == UASHOP_TOURNIQUET ? "UA_ShopTourniquet" : good == UASHOP_DRONEGUN ? "UA_ShopDroneGun" : good == UASHOP_JAMGUN ? "UA_ShopJamGun" : good >= 0 && good < COUNT ? GOODS[good].picture : nullptr;
}

const Image *UAShop_image( Int good )
{
	const char *name = UAShop_picture(good);
	if (!name || !TheMappedImageCollection)
		return nullptr;
	const Image *second = TheMappedImageCollection->findImageByName(AsciiString((std::string(name) + "2").c_str()));	// drawn anew for tiles without names
	return second ? second : TheMappedImageCollection->findImageByName(name);
}

namespace
{
	/// names are short: they stand under a picture; the arrow of a picture says «for all your troops»
	const wchar_t *textOf( Int text, Bool words )
	{
		switch (text)
		{
			case UASHOP_MINES: return !words ? UA_T(L"\u041c\u0456\u043d\u0438", L"Mines")
				: UA_T(L"\u041a\u0456\u043b\u044c\u0446\u0435 \u043c\u0456\u043d \u043d\u0430\u0432\u043a\u043e\u043b\u043e \u0432\u0430\u0448\u043e\u0457 \u0431\u0443\u0434\u0456\u0432\u043b\u0456 \u0430\u0431\u043e \u0431\u0443\u0434\u0456\u0432\u043b\u0456 \u0434\u0440\u0443\u0433\u0430. \u041e\u0431\u0435\u0440\u0456\u0442\u044c \u0457\u0457 \u043d\u0430 \u043a\u0430\u0440\u0442\u0456.", L"A ring of mines around your building or a friend\u2019s. Pick it on the map.");
			case UASHOP_REPAIR: return !words ? UA_T(L"\u0420\u0435\u043c\u043e\u043d\u0442", L"Repair")
				: UA_T(L"\u0414\u043e \u0448\u0435\u0441\u0442\u0438 \u043c\u0430\u0448\u0438\u043d \u0443 \u043a\u043e\u043b\u0456, \u0432\u0430\u0448\u0438\u0445 \u0456 \u0434\u0440\u0443\u0437\u0456\u0432, \u043e\u0434\u0440\u0430\u0437\u0443 \u043e\u0442\u0440\u0438\u043c\u0443\u044e\u0442\u044c \u0442\u0440\u0435\u0442\u0438\u043d\u0443 \u0437\u0434\u043e\u0440\u043e\u0432\u02bc\u044f.", L"Up to six vehicles in the circle, yours and friends\u2019, get a third of their health back at once.");
			case UASHOP_SMOKE: return !words ? UA_T(L"\u0414\u0438\u043c", L"Smoke")
				: UA_T(L"12 \u0441\u0435\u043a\u0443\u043d\u0434 \u0432\u0456\u0439\u0441\u044c\u043a\u0430 \u0432 \u043a\u043e\u043b\u0456, \u0432\u0430\u0448\u0456 \u0439 \u0434\u0440\u0443\u0437\u0456\u0432, \u043e\u0442\u0440\u0438\u043c\u0443\u044e\u0442\u044c \u043d\u0430 25% \u043c\u0435\u043d\u0448\u0435 \u0448\u043a\u043e\u0434\u0438.", L"For 12 seconds troops in the circle, yours and friends\u2019, take 25% less damage.");
			case UASHOP_TOURNIQUET: return !words ? UA_T(L"\u0422\u0443\u0440\u043d\u0456\u043a\u0435\u0442\u0438", L"Tourniquets")
				: UA_T(L"\u0414\u043e \u0434\u0435\u0441\u044f\u0442\u0438 \u0431\u0456\u0439\u0446\u0456\u0432 \u0443 \u043a\u043e\u043b\u0456, \u0432\u0430\u0448\u0438\u0445 \u0456 \u0434\u0440\u0443\u0437\u0456\u0432, \u0437\u0430 15 \u0441\u0435\u043a\u0443\u043d\u0434 \u043e\u0442\u0440\u0438\u043c\u0443\u044e\u0442\u044c \u043f\u043e\u043b\u043e\u0432\u0438\u043d\u0443 \u0437\u0434\u043e\u0440\u043e\u0432\u02bc\u044f. \u041b\u0435\u0436\u0430\u0447\u0456 \u043f\u043e\u0440\u0430\u043d\u0435\u043d\u0456 \u043f\u0456\u0434\u0432\u043e\u0434\u044f\u0442\u044c\u0441\u044f \u043e\u0434\u0440\u0430\u0437\u0443.", L"Up to ten soldiers in the circle, yours and friends\u2019, get half of their health back over 15 seconds. The wounded on the ground get up at once.");
			case UASHOP_DRONEGUN: return !words ? UA_T(L"\u0420\u0443\u0448\u043d\u0438\u0446\u044f \u043f\u0440\u043e\u0442\u0438 \u0434\u0440\u043e\u043d\u0456\u0432", L"Anti-drone gun")
				: UA_T(L"\u0414\u0432\u043e\u0454 \u0431\u0456\u0439\u0446\u0456\u0432 \u0443 \u043a\u043e\u043b\u0456, \u0432\u0430\u0448\u0438\u0445 \u0430\u0431\u043e \u0434\u0440\u0443\u0437\u0456\u0432, \u043e\u0442\u0440\u0438\u043c\u0443\u044e\u0442\u044c \u0440\u0443\u0448\u043d\u0438\u0446\u0456. \u041a\u043e\u043b\u0438 FPV \u043f\u0456\u0434\u043b\u0456\u0442\u0430\u0454 \u0431\u043b\u0438\u0437\u044c\u043a\u043e, \u043a\u043e\u0436\u0435\u043d \u0437\u0431\u0438\u0432\u0430\u0454 \u0439\u043e\u0433\u043e \u0437 \u0448\u0430\u043d\u0441\u043e\u043c 40%, \u0434\u0432\u043e\u0454 \u0440\u0430\u0437\u043e\u043c 64%. \u0421\u0442\u0440\u0456\u043b\u044f\u044e\u0442\u044c \u0441\u0430\u043c\u0456, \u043a\u043e\u043b\u0438 \u043d\u0435 \u0439\u0434\u0443\u0442\u044c.", L"Two soldiers in the circle, yours or friends\u2019, get a gun. When an FPV drone comes close, each brings it down with a chance of 40%, two together 64%. They fire by themselves while not walking.");
			case UASHOP_JAMGUN: return !words ? UA_T(L"\u0420\u0415\u0411-\u0440\u0443\u0448\u043d\u0438\u0446\u044f", L"Jammer rifle")
				: UA_T(L"\u041e\u0434\u0438\u043d \u0431\u043e\u0454\u0446\u044c \u0443 \u043a\u043e\u043b\u0456, \u0432\u0430\u0448 \u0430\u0431\u043e \u0434\u0440\u0443\u0433\u0430, \u043e\u0442\u0440\u0438\u043c\u0443\u0454 \u0420\u0415\u0411-\u0440\u0443\u0448\u043d\u0438\u0446\u044e. \u0413\u043b\u0443\u0448\u0438\u0442\u044c FPV \u0437 \u0448\u0430\u043d\u0441\u043e\u043c 60%, \u0443\u0434\u0432\u0456\u0447\u0456 \u0434\u0430\u043b\u0456 \u0437\u0430 \u0434\u0440\u043e\u0431\u043e\u0432\u0438\u043a, \u0456 \u043f\u0435\u0440\u0435\u0437\u0430\u0440\u044f\u0434\u0436\u0430\u0454\u0442\u044c\u0441\u044f 10 \u0441\u0435\u043a\u0443\u043d\u0434. \u0417\u0430\u0433\u043b\u0443\u0448\u0435\u043d\u0438\u0439 \u0434\u0440\u043e\u043d \u043f\u0430\u0434\u0430\u0454 \u0439 \u0432\u0438\u0431\u0443\u0445\u0430\u0454 \u0442\u0430\u043c, \u0434\u0435 \u0432\u043f\u0430\u0432: \u0441\u0442\u0435\u0440\u0435\u0436\u0456\u0442\u044c\u0441\u044f, \u044f\u043a\u0449\u043e \u0432\u0456\u043d \u043d\u0430\u0434 \u0432\u0430\u043c\u0438. \u0413\u043b\u0443\u0448\u0438\u0442\u044c \u0441\u0430\u043c, \u043a\u043e\u043b\u0438 \u043d\u0435 \u0439\u0434\u0435.", L"One soldier in the circle, yours or a friend\u2019s, gets a jammer rifle. It jams FPV drones with a chance of 60%, twice as far as the shotgun, and recharges for 10 seconds. A jammed drone falls and blows up where it lands: beware when it is above you. He jams by himself while not walking.");
			case UASHOP_PONTOON: return !words ? UA_T(L"\u041f\u0435\u0440\u0435\u043f\u0440\u0430\u0432\u0430", L"Pontoon")
				: UA_T(L"\u041f\u043e\u043d\u0442\u043e\u043d\u043d\u0438\u0439 \u043c\u0456\u0441\u0442 \u0431\u0443\u0434\u044c-\u0434\u0435 \u043d\u0430 \u0440\u0456\u0447\u0446\u0456, \u0434\u0435 \u0431\u0435\u0440\u0435\u0433\u0438 \u043d\u0435 \u0441\u0442\u0440\u0456\u043c\u043a\u0456. \u0407\u0445\u0430\u0442\u0438 \u043c\u043e\u0436\u0443\u0442\u044c \u0443\u0441\u0456, \u0456 \u0432\u043e\u0440\u043e\u0433 \u0442\u0435\u0436, \u0449\u043e\u0439\u043d\u043e \u0439\u043e\u0433\u043e \u043f\u043e\u0431\u0430\u0447\u0438\u0442\u044c. \u041e\u0434\u0438\u043d \u043d\u0430 \u0432\u0430\u0448\u0443 \u0441\u0442\u043e\u0440\u043e\u043d\u0443.", L"A floating bridge anywhere on the river between gentle banks. Anyone may cross, the enemy too once they have seen it. One for your side.");
			case UASTRONG_EVACUATE: return !words ? UA_T(L"\u0415\u0432\u0430\u043a\u0443\u0430\u0446\u0456\u044f", L"Evacuation")
				: UA_T(L"\u0417\u0430 3 \u0441\u0435\u043a\u0443\u043d\u0434\u0438 \u043f\u043e\u0432\u0435\u0440\u0442\u0430\u0454 \u043d\u0430 \u0431\u0430\u0437\u0443 \u0434\u043e \u0448\u0435\u0441\u0442\u0438 \u043f\u043e\u0431\u0438\u0442\u0438\u0445 \u043c\u0430\u0448\u0438\u043d, \u0432\u0430\u0448\u0438\u0445 \u0456 \u0434\u0440\u0443\u0437\u0456\u0432, \u0456 \u043b\u0430\u0433\u043e\u0434\u0438\u0442\u044c \u0457\u0445. \u0412\u043e\u0440\u043e\u0433 \u0431\u0430\u0447\u0438\u0442\u044c \u043a\u043e\u043b\u043e.", L"In 3 seconds brings up to six damaged vehicles, yours and friends\u2019, home and repairs them. The enemy sees the circle.");
			case UASTRONG_IRON: return !words ? UA_T(L"\u0417\u0430\u043b\u0456\u0437\u043d\u0438\u0439 \u043d\u0430\u043a\u0430\u0437", L"Iron order")
				: UA_T(L"\u0412\u0456\u0439\u0441\u044c\u043a\u0430 \u0434\u0440\u0443\u0433\u0430 \u0432 \u043a\u043e\u043b\u0456 \u043d\u0435 \u0433\u0438\u043d\u0443\u0442\u044c, \u0430\u043b\u0435 \u0439 \u043d\u0435 \u0440\u0443\u0445\u0430\u044e\u0442\u044c\u0441\u044f. \u041d\u0430 \u0432\u0430\u0448\u0456 \u043d\u0435 \u0434\u0456\u0454.", L"A friend\u2019s troops in the circle do not die, but do not move either. Does not work on your own.");
			case UASTRONG_SWARM: return !words ? UA_T(L"\u041d\u0430\u043b\u0456\u0442 FPV", L"FPV raid")
				: UA_T(L"12 \u0434\u0440\u043e\u043d\u0456\u0432 \u043b\u0435\u0442\u044f\u0442\u044c \u0434\u043e\u0440\u043e\u0433\u043e\u044e \u0432\u0456\u0434 \u0432\u0430\u0448\u0438\u0445 \u0432\u043e\u0440\u0456\u0442 \u0456 \u0431\u02bc\u044e\u0442\u044c \u0432\u043e\u0440\u043e\u0436\u0443 \u0442\u0435\u0445\u043d\u0456\u043a\u0443. \u0407\u0445 \u0441\u043f\u0438\u043d\u044f\u044e\u0442\u044c \u0441\u0456\u0442\u043a\u0438, \u0420\u0415\u0411 \u0456 \u0437\u0435\u043d\u0456\u0442\u043a\u0438.", L"12 drones fly down the road from your gate and hit enemy vehicles. Nets, jammers and anti-air stop them.");
			case UASTRONG_NET: return !words ? UA_T(L"\u041d\u0435\u0431\u0435\u0441\u043d\u0430 \u0441\u0456\u0442\u043a\u0430", L"Sky net")
				: UA_T(L"\u0417\u0431\u0438\u0432\u0430\u0454 \u0432\u043e\u0440\u043e\u0436\u0456 \u0440\u0430\u043a\u0435\u0442\u0438 \u0439 \u0434\u0440\u043e\u043d\u0438 \u043d\u0430\u0434 \u043a\u043e\u043b\u043e\u043c. \u0421\u043d\u0430\u0440\u044f\u0434\u0438 \u0439 \u043a\u0443\u043b\u0456 \u043f\u0440\u043e\u043b\u0456\u0442\u0430\u044e\u0442\u044c.", L"Shoots down enemy missiles and drones above the circle. Shells and bullets pass.");
			case UASTRONG_HUSH: return !words ? UA_T(L"\u0420\u0430\u0434\u0456\u043e\u0442\u0438\u0448\u0430", L"Radio silence")
				: UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u0443 \u043a\u043e\u043b\u0456 \u043d\u0435 \u043c\u0430\u0454 \u0437\u0434\u0456\u0431\u043d\u043e\u0441\u0442\u0435\u0439, \u0434\u0438\u043c\u0443 \u0439 \u0440\u0435\u043c\u043e\u043d\u0442\u0443. \u0423\u0441\u0456 \u0434\u0440\u043e\u043d\u0438 \u0432 \u043a\u043e\u043b\u0456 \u043f\u0430\u0434\u0430\u044e\u0442\u044c, \u0432\u0430\u0448\u0456 \u0442\u0435\u0436.", L"The enemy in the circle has no abilities, smoke or repair. All drones in it fall, yours too.");
			case UAGUN_LONG: return !words ? UA_T(L"\u0414\u043e\u0432\u0433\u0430 \u0433\u0430\u0440\u043c\u0430\u0442\u0430", L"Long gun")
				: UA_T(L"\u0423\u0441\u0456 \u0432\u0430\u0448\u0456 \u0422-64 \u0431\u02bc\u044e\u0442\u044c \u0442\u0435\u0445\u043d\u0456\u043a\u0443 \u043d\u0430 25% \u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0435.", L"All your T-64s hit vehicles 25% harder.");
			case UAGUN_BURST: return !words ? UA_T(L"\u0424\u0443\u0433\u0430\u0441\u043d\u0430 \u0433\u0430\u0440\u043c\u0430\u0442\u0430", L"High-explosive gun")
				: UA_T(L"\u0423\u0441\u0456 \u0432\u0430\u0448\u0456 \u0422-64 \u043a\u043e\u0441\u044f\u0442\u044c \u043f\u0456\u0445\u043e\u0442\u0443 \u0439 \u043b\u0430\u043c\u0430\u044e\u0442\u044c \u043e\u043a\u043e\u043f\u0438, \u0430\u043b\u0435 \u043f\u0440\u043e\u0442\u0438 \u0442\u0430\u043d\u043a\u0456\u0432 \u0443\u0434\u0432\u0456\u0447\u0456 \u0441\u043b\u0430\u0431\u0448\u0456.", L"All your T-64s mow down infantry and break trenches, but are half as strong against tanks.");
			case CAPTURE: return !words ? UA_T(L"\u0412\u0438\u0448\u043a\u0438 \u0439 \u0440\u0430\u0434\u0430\u0440", L"Derricks, radar")
				: UA_T(L"\u041f\u0456\u0445\u043e\u0442\u0430 \u0432\u0447\u0438\u0442\u044c\u0441\u044f \u0437\u0430\u0445\u043e\u043f\u043b\u044e\u0432\u0430\u0442\u0438 \u0432\u0438\u0448\u043a\u0438, \u0441\u0442\u0430\u0440\u0438\u0439 \u0440\u0430\u0434\u0430\u0440, \u0433\u0430\u0440\u043c\u0430\u0442\u0443 \u0439 \u0432\u043e\u0440\u043e\u0436\u0456 \u0431\u0443\u0434\u0456\u0432\u043b\u0456.", L"Infantry learns to capture derricks, the old radar, the gun and enemy buildings.");
			case UA_FPV: return !words ? UA_T(L"FPV-\u0434\u0440\u043e\u043d\u0438", L"FPV drones")
				: UA_T(L"\u0417\u0430\u0432\u043e\u0434 \u0434\u0440\u043e\u043d\u0456\u0432 \u0437\u0430\u0440\u043e\u0431\u043b\u044f\u0454 \u0449\u0435 225 $ \u0437\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0443 \u0439 \u043c\u043e\u0436\u0435 \u0437\u0431\u0438\u0440\u0430\u0442\u0438 \u00ab\u0412\u0438\u0440\u0456\u0439\u00bb.", L"The drone factory earns 225 $ more a minute and can build the Vyriy.");
			case UA_NIGHT: return !words ? UA_T(L"\u041d\u0456\u0447\u043d\u0456 \u0431\u043e\u043c\u0431\u0435\u0440\u0438", L"Night bombers")
				: UA_T(L"\u0417\u0430\u0432\u043e\u0434 \u0434\u0440\u043e\u043d\u0456\u0432 \u0437\u0430\u0440\u043e\u0431\u043b\u044f\u0454 \u0449\u0435 350 $ \u0437\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0443 \u0439 \u043c\u043e\u0436\u0435 \u0437\u0431\u0438\u0440\u0430\u0442\u0438 \u00ab\u0412\u0430\u043c\u043f\u0456\u0440\u00bb.", L"The drone factory earns 350 $ more a minute and can build the Vampire.");
			case UA_FAR: return !words ? UA_T(L"\u0414\u0430\u043b\u044c\u043d\u0456 \u0434\u0440\u043e\u043d\u0438", L"Strike drones")
				: UA_T(L"\u0417\u0430\u0432\u043e\u0434 \u0434\u0440\u043e\u043d\u0456\u0432 \u0437\u0430\u0440\u043e\u0431\u043b\u044f\u0454 \u0449\u0435 550 $ \u0437\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0443 \u0439 \u043c\u043e\u0436\u0435 \u0437\u0431\u0438\u0440\u0430\u0442\u0438 \u00ab\u0421\u0442\u043e\u0440\u043c\u0431\u0435\u0440\u0434\u00bb.", L"The drone factory earns 550 $ more a minute and can build the Stormbird.");
			case UA_ROCKET: return !words ? UA_T(L"\u0420\u0430\u043a\u0435\u0442\u0438", L"Missiles")
				: UA_T(L"\u0411\u041c\u041f \u0456 \u043c\u0430\u0448\u0438\u043d\u0438 \u0441\u0443\u043f\u0440\u043e\u0432\u043e\u0434\u0443 \u0441\u0442\u0440\u0456\u043b\u044f\u044e\u0442\u044c \u0449\u0435 \u0439 \u043f\u0440\u043e\u0442\u0438\u0442\u0430\u043d\u043a\u043e\u0432\u043e\u044e \u0440\u0430\u043a\u0435\u0442\u043e\u044e, \u0430 \u041c\u0456-24 \u0437\u0430\u043b\u043f\u043e\u043c \u0440\u0430\u043a\u0435\u0442.", L"IFVs and escort vehicles also fire an anti-tank missile, and the Mi-24 a salvo of rockets.");
			case UA_CHARGE: return !words ? UA_T(L"FPV \u043f\u0440\u043e\u0442\u0438 \u0442\u0435\u0445\u043d\u0456\u043a\u0438", L"Anti-tank FPV")
				: UA_T(L"\u0414\u0440\u043e\u043d\u0438 FPV-\u043e\u043f\u0435\u0440\u0430\u0442\u043e\u0440\u0430 \u043d\u0435\u0441\u0443\u0442\u044c \u0449\u0435 \u0439 \u0437\u0430\u0440\u044f\u0434 \u043f\u0440\u043e\u0442\u0438 \u0431\u0440\u043e\u043d\u0456: \u043d\u0435\u0431\u0435\u0437\u043f\u0435\u0447\u043d\u0456 \u0434\u043b\u044f \u0442\u0430\u043d\u043a\u0456\u0432, \u0430 \u043d\u0435 \u043b\u0438\u0448\u0435 \u0434\u043b\u044f \u043f\u0456\u0445\u043e\u0442\u0438.", L"The FPV operator\u2019s drones also carry a charge against armour: a danger to tanks, not only to infantry.");
			case US_SUPPLY: return !words ? UA_T(L"\u041f\u043e\u0441\u0442\u0430\u0447\u0430\u043d\u043d\u044f", L"Supply")
				: UA_T(L"\u041a\u043e\u0436\u0435\u043d \u0440\u0435\u0439\u0441 \u043f\u043e\u0441\u0442\u0430\u0447\u0430\u043d\u043d\u044f \u043f\u0440\u0438\u043d\u043e\u0441\u0438\u0442\u044c \u043d\u0430 10% \u0431\u0456\u043b\u044c\u0448\u0435 \u0433\u0440\u043e\u0448\u0435\u0439.", L"Every supply trip brings in 10% more money.");
			case US_CREWS: return !words ? UA_T(L"\u0415\u043b\u0456\u0442\u0430", L"Elite")
				: UA_T(L"\u0422\u0430\u043d\u043a\u0438 \u043e\u0442\u0440\u0438\u043c\u0443\u044e\u0442\u044c \u043d\u0430 25% \u0431\u0456\u043b\u044c\u0448\u0435 \u043c\u0456\u0446\u043d\u043e\u0441\u0442\u0456, \u0430 \u0432\u0441\u0456 \u0432\u0456\u0439\u0441\u044c\u043a\u0430 \u0432\u0434\u0432\u0456\u0447\u0456 \u0448\u0432\u0438\u0434\u0448\u0435 \u043d\u0430\u0431\u0438\u0440\u0430\u044e\u0442\u044c \u0434\u043e\u0441\u0432\u0456\u0434.", L"Tanks get 25% more health, and all troops gain experience twice as fast.");
			case US_TOW: return !words ? UA_T(L"\u0420\u0430\u043a\u0435\u0442\u0438 TOW", L"TOW missiles")
				: UA_T(L"\u00ab\u0425\u0430\u043c\u0432\u0456\u00bb \u0441\u0442\u0440\u0456\u043b\u044f\u044e\u0442\u044c \u0440\u0430\u043a\u0435\u0442\u0430\u043c\u0438 \u043f\u043e \u0442\u0435\u0445\u043d\u0456\u0446\u0456 \u0439 \u043b\u0456\u0442\u0430\u043a\u0430\u0445.", L"Humvees fire missiles at vehicles and planes.");
			case US_AIR: return !words ? UA_T(L"\u0422\u043e\u0447\u043d\u0456 \u0443\u0434\u0430\u0440\u0438", L"Air strikes")
				: UA_T(L"\u0420\u0430\u043a\u0435\u0442\u0438 \u043b\u0456\u0442\u0430\u043a\u0456\u0432 \u0431\u02bc\u044e\u0442\u044c \u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0435 \u0439 \u0434\u0456\u0441\u0442\u0430\u044e\u0442\u044c \u043f\u0456\u0445\u043e\u0442\u0443 \u0432 \u0431\u0443\u0434\u0456\u0432\u043b\u044f\u0445. \u0423\u0434\u0430\u0440\u043d\u0456 \u0432\u0435\u0440\u0442\u043e\u043b\u044c\u043e\u0442\u0438 \u0434\u0430\u044e\u0442\u044c \u0437\u0430\u043b\u043f.", L"Aircraft missiles hit harder and reach infantry in buildings. Attack helicopters fire a salvo.");
			case NT_35: return !words ? UA_T(L"\u0412\u043d\u0435\u0441\u043a\u0438 3,5%", L"Pledge 3.5%")
				: UA_T(L"\u041a\u0440\u0430\u0457\u043d\u0438 \u0434\u0430\u044e\u0442\u044c 350 $ \u0437\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0443 \u0456 \u0449\u0435 87 $ \u0437\u0430 \u043a\u043e\u0436\u043d\u0443 \u0442\u043e\u0447\u043a\u0443, \u0432\u0430\u0448\u0443 \u0430\u0431\u043e \u0434\u0440\u0443\u0437\u0456\u0432.", L"The countries give 350 $ a minute and 87 $ more for each point of yours or your friends.");
			case NT_50: return !words ? UA_T(L"\u0412\u043d\u0435\u0441\u043a\u0438 5%", L"Pledge 5%")
				: UA_T(L"\u041a\u0440\u0430\u0457\u043d\u0438 \u0434\u0430\u044e\u0442\u044c 500 $ \u0437\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0443 \u0456 \u0449\u0435 125 $ \u0437\u0430 \u043a\u043e\u0436\u043d\u0443 \u0442\u043e\u0447\u043a\u0443, \u0432\u0430\u0448\u0443 \u0430\u0431\u043e \u0434\u0440\u0443\u0437\u0456\u0432.", L"The countries give 500 $ a minute and 125 $ more for each point of yours or your friends.");
			case NT_ENGINE: return !words ? UA_T(L"\u0414\u0432\u0438\u0433\u0443\u043d\u0438", L"Engines")
				: UA_T(L"\u0423\u0441\u044f \u043a\u043e\u043b\u0456\u0441\u043d\u0430 \u0442\u0435\u0445\u043d\u0456\u043a\u0430 \u0457\u0437\u0434\u0438\u0442\u044c \u0448\u0432\u0438\u0434\u0448\u0435.", L"All wheeled vehicles drive faster.");
			case NT_SHELL: return !words ? UA_T(L"\u0422\u043e\u0447\u043d\u0430 \u0437\u0431\u0440\u043e\u044f", L"Precision")
				: UA_T(L"\u0421\u043d\u0430\u0440\u044f\u0434\u0438 CAESAR \u0432\u043b\u0443\u0447\u0430\u044e\u0442\u044c \u0456 \u0432 \u0440\u0443\u0445\u043e\u043c\u0435, \u0440\u0430\u043a\u0435\u0442\u0438 \u043b\u0456\u0442\u0430\u043a\u0456\u0432 \u0431\u02bc\u044e\u0442\u044c \u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0435, \u0430 \u0433\u0435\u043b\u0456\u043a\u043e\u043f\u0442\u0435\u0440 \u043e\u0442\u0440\u0438\u043c\u0443\u0454 \u0440\u0430\u043a\u0435\u0442\u043d\u0456 \u0431\u043b\u043e\u043a\u0438.", L"CAESAR shells also hit moving targets, aircraft missiles hit harder, and the helicopter gets rocket pods.");
			case IL_EXPORT: return !words ? UA_T(L"\u0415\u043a\u0441\u043f\u043e\u0440\u0442 \u0437\u0431\u0440\u043e\u0457", L"Arms export")
				: UA_T(L"\u0421\u0432\u0456\u0442 \u043a\u0443\u043f\u0443\u0454 \u0432\u0430\u0448\u0443 \u0437\u0431\u0440\u043e\u044e: \u0432\u0456\u0434 250 \u0434\u043e 1100 $ \u0437\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0443. \u0427\u0438\u043c \u0431\u0456\u043b\u044c\u0448\u0435 \u0432\u043e\u0440\u043e\u0436\u043e\u0457 \u0442\u0435\u0445\u043d\u0456\u043a\u0438 \u0437\u043d\u0438\u0449\u0438\u043b\u0438, \u0442\u0438\u043c \u0431\u0456\u043b\u044c\u0448\u0435 \u043f\u043b\u0430\u0442\u044f\u0442\u044c.", L"The world buys your weapons: 250 to 1100 $ a minute. The more enemy vehicles you destroy, the more it pays.");
			case IL_BODY: return !words ? UA_T(L"\u0411\u0440\u043e\u043d\u0435\u0436\u0438\u043b\u0435\u0442\u0438", L"Body armour")
				: UA_T(L"\u041f\u0456\u0445\u043e\u0442\u0443 \u0432\u0430\u0436\u0447\u0435 \u0432\u0431\u0438\u0442\u0438 \u043a\u0443\u043b\u044f\u043c\u0438, \u0432\u043e\u0433\u043d\u0435\u043c \u0456 \u0441\u043d\u0430\u0439\u043f\u0435\u0440\u0430\u043c.", L"Infantry is harder to kill with bullets, fire and snipers.");
			case IL_MACHBET: return !words ? UA_T(L"\u0420\u0430\u043a\u0435\u0442\u0438 \u00ab\u041c\u0430\u0445\u0431\u0435\u0442\u0430\u00bb", L"Machbet missiles")
				: UA_T(L"\u00ab\u041c\u0430\u0445\u0431\u0435\u0442\u00bb \u0437\u0431\u0438\u0432\u0430\u0454 \u043b\u0456\u0442\u0430\u043a\u0438 \u0440\u0430\u043a\u0435\u0442\u0430\u043c\u0438.", L"The Machbet shoots planes down with missiles.");
			case RF_TANKS: return !words ? UA_T(L"\u0411\u0440\u043e\u043d\u044f \u0442\u0430\u043d\u043a\u0456\u0432", L"Tank armour")
				: UA_T(L"\u0422\u0430\u043d\u043a\u0438 \u043e\u0442\u0440\u0438\u043c\u0443\u044e\u0442\u044c \u0431\u0456\u043b\u044c\u0448\u0435 \u0437\u0434\u043e\u0440\u043e\u0432\u02bc\u044f, \u0431\u0440\u043e\u043d\u044e \u043f\u0440\u043e\u0442\u0438 \u0440\u0430\u043a\u0435\u0442 \u0456 \u0441\u0456\u0442\u043a\u0443 \u043d\u0430 \u0431\u0430\u0448\u0442\u0456.", L"Tanks get more health, armour against missiles and a cage on the turret.");
			case RF_TUNGUSKA: return !words ? UA_T(L"\u0420\u0430\u043a\u0435\u0442\u0438 \u00ab\u041f\u0430\u043d\u0446\u0438\u0440\u0430\u00bb", L"Pantsir missiles")
				: UA_T(L"\u00ab\u041f\u0430\u043d\u0446\u0438\u0440\u00bb \u043f\u0443\u0441\u043a\u0430\u0454 \u043f\u043e \u043b\u0456\u0442\u0430\u043a\u0430\u0445 \u0431\u0456\u043b\u044c\u0448\u0435 \u0440\u0430\u043a\u0435\u0442.", L"The Pantsir fires more missiles at planes.");
			case RF_GRENADES: return !words ? UA_T(L"\u0417\u0431\u0440\u043e\u044f \u043c\u0430\u0448\u0438\u043d", L"Vehicle weapons")
				: UA_T(L"\u0411\u0422\u0420 \u043e\u0442\u0440\u0438\u043c\u0443\u0454 \u0433\u0440\u0430\u043d\u0430\u0442\u043e\u043c\u0435\u0442 \u043f\u0440\u043e\u0442\u0438 \u043f\u0456\u0445\u043e\u0442\u0438, \u0411\u041c\u041f \u043f\u0440\u043e\u0442\u0438\u0442\u0430\u043d\u043a\u043e\u0432\u0443 \u0440\u0430\u043a\u0435\u0442\u0443, \u0430 \u041a\u0430-52\u041c \u0437\u0430\u043b\u043f \u0440\u0430\u043a\u0435\u0442.", L"The APC gets a grenade launcher against infantry, the IFV an anti-tank missile, the Ka-52M a salvo of rockets.");
			case CN_NATION: return !words ? UA_T(L"\u0417\u043b\u0430\u0433\u043e\u0434\u0436\u0435\u043d\u0456\u0441\u0442\u044c", L"Unit cohesion")
				: UA_T(L"\u041f\u0456\u0445\u043e\u0442\u0430 \u0439 \u0442\u0430\u043d\u043a\u0438, \u0449\u043e \u0432\u043e\u044e\u044e\u0442\u044c \u0440\u0430\u0437\u043e\u043c, \u0431\u02bc\u044e\u0442\u044c \u043d\u0430 25% \u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0435, \u0430 \u0433\u0443\u0447\u043d\u043e\u043c\u043e\u0432\u0446\u0456 \u0434\u043e\u043f\u043e\u043c\u0430\u0433\u0430\u044e\u0442\u044c \u0431\u0456\u043b\u044c\u0448\u0435.", L"Infantry and tanks fighting together hit 25% harder, and loudspeakers help more.");
			case CN_MODERN: return !words ? UA_T(L"\u0421\u0443\u0447\u0430\u0441\u043d\u0430 \u0430\u0440\u043c\u0456\u044f", L"Modern army")
				: UA_T(L"\u0423\u0441\u044f \u0430\u0440\u043c\u0456\u044f, \u043d\u0430\u044f\u0432\u043d\u0430 \u0439 \u043c\u0430\u0439\u0431\u0443\u0442\u043d\u044f, \u0441\u0442\u0430\u0454 \u0441\u0443\u0447\u0430\u0441\u043d\u0456\u0448\u043e\u044e: ZTZ-99A, PLZ-05A, DF-17, J-20A.", L"The whole army, present and future, becomes more modern: ZTZ-99A, PLZ-05A, DF-17, J-20A.");
			case CN_NAPALM: return !words ? UA_T(L"\u0427\u043e\u0440\u043d\u0438\u0439 \u043d\u0430\u043f\u0430\u043b\u043c", L"Black napalm")
				: UA_T(L"\u0423\u0441\u044f \u0432\u043e\u0433\u043d\u044f\u043d\u0430 \u0437\u0431\u0440\u043e\u044f \u0437\u0430\u0432\u0434\u0430\u0454 \u043d\u0430 25% \u0431\u0456\u043b\u044c\u0448\u0435 \u0448\u043a\u043e\u0434\u0438.", L"All fire weapons do 25% more damage.");
			case CN_HACK: return !words ? UA_T(L"\u0417\u043b\u0430\u043c \u0441\u0443\u043f\u0443\u0442\u043d\u0438\u043a\u0430", L"Satellite hack")
				: UA_T(L"\u0427\u0430\u0441 \u0432\u0456\u0434 \u0447\u0430\u0441\u0443 \u043f\u043e\u043a\u0430\u0437\u0443\u0454 \u0437\u0435\u043c\u043b\u044e \u043d\u0430\u0432\u043a\u043e\u043b\u043e \u0432\u0441\u0456\u0445 \u0432\u043e\u0440\u043e\u0433\u0456\u0432.", L"From time to time shows the ground around all enemies.");
			case IN_FLEET: return !words ? UA_T(L"\u0422\u0456\u043d\u044c\u043e\u0432\u0438\u0439 \u0444\u043b\u043e\u0442", L"Shadow fleet")
				: UA_T(L"\u041a\u043e\u0436\u0435\u043d \u043d\u0430\u0444\u0442\u043e\u0432\u0438\u0439 \u0446\u0435\u043d\u0442\u0440 \u0434\u0430\u0454 700 $ \u0437\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0443 \u0437\u0430\u043c\u0456\u0441\u0442\u044c 500.", L"Each oil centre pays 700 $ a minute instead of 500.");
			case IN_LINE: return !words ? UA_T(L"\u0421\u0435\u0440\u0456\u0439\u043d\u0456 \u00ab\u0428\u0430\u0445\u0435\u0434\u0438\u00bb", L"Mass-made Shaheds")
				: UA_T(L"\u041f\u0443\u0441\u043a\u043e\u0432\u0430 \u00ab\u0428\u0430\u0445\u0435\u0434\u0456\u0432\u00bb \u0433\u043e\u0442\u043e\u0432\u0430 \u0434\u043e \u043d\u043e\u0432\u043e\u0433\u043e \u0437\u0430\u043b\u043f\u0443 \u0437\u0430 26 \u0441\u0435\u043a\u0443\u043d\u0434 \u0437\u0430\u043c\u0456\u0441\u0442\u044c 40.", L"The Shahed launcher is ready for a new salvo in 26 seconds instead of 40.");
			case IN_ROCKETS: return !words ? UA_T(L"\u041f\u043e\u0441\u0438\u043b\u0435\u043d\u0456 \u0440\u0430\u043a\u0435\u0442\u0438", L"Enhanced missiles")
				: UA_T(L"\u0420\u0430\u043a\u0435\u0442\u0438 \u043f\u0456\u0445\u043e\u0442\u0438 \u0439 \u043c\u0430\u0448\u0438\u043d \u0437\u0430\u0432\u0434\u0430\u044e\u0442\u044c \u043d\u0430 25% \u0431\u0456\u043b\u044c\u0448\u0435 \u0448\u043a\u043e\u0434\u0438. \u0411\u041c\u041f \u043e\u0442\u0440\u0438\u043c\u0443\u0454 \u043f\u0440\u043e\u0442\u0438\u0442\u0430\u043d\u043a\u043e\u0432\u0443 \u0440\u0430\u043a\u0435\u0442\u0443, \u0430 \u041c\u0456-24 \u0440\u0430\u043a\u0435\u0442\u043d\u0456 \u0431\u043b\u043e\u043a\u0438.", L"Missiles of infantry and vehicles do 25% more damage. The IFV gets an anti-tank missile, the Mi-24 rocket pods.");
			case IN_GUARD: return !words ? UA_T(L"\u0413\u0432\u0430\u0440\u0434\u0456\u044f", L"The Guard")
				: UA_T(L"\u0411\u0456\u0439\u0446\u0456 \u041a\u0412\u0406\u0420 \u043d\u0435\u0432\u0438\u0434\u0438\u043c\u0456, \u043f\u043e\u043a\u0438 \u043d\u0435 \u0441\u0442\u0440\u0456\u043b\u044f\u044e\u0442\u044c, \u0430 \u0442\u0430\u043d\u043a\u0438 \u043e\u0442\u0440\u0438\u043c\u0443\u044e\u0442\u044c \u043d\u0430 25% \u0431\u0456\u043b\u044c\u0448\u0435 \u043c\u0456\u0446\u043d\u043e\u0441\u0442\u0456.", L"IRGC fighters stay unseen while they do not shoot, and tanks get 25% more health.");
			case KP_CONTRACT: return !words ? UA_T(L"\u041a\u043e\u043d\u0442\u0440\u0430\u043a\u0442", L"Contract")
				: UA_T(L"\u041a\u043e\u0436\u0435\u043d \u0437\u0430\u0432\u043e\u0434 \u0442\u0435\u0445\u043d\u0456\u043a\u0438 \u0434\u0430\u0454 250 $ \u0437\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0443, \u0440\u0430\u0445\u0443\u044e\u0442\u044c \u0434\u043e \u0447\u043e\u0442\u0438\u0440\u044c\u043e\u0445.", L"Each war factory pays 250 $ a minute, up to four count.");
			case KP_URANIUM: return !words ? UA_T(L"\u0423\u0440\u0430\u043d\u043e\u0432\u0456 \u0441\u043d\u0430\u0440\u044f\u0434\u0438", L"Uranium shells")
				: UA_T(L"\u00ab\u0427\u0445\u043e\u043d\u043c\u0430-2\u00bb \u0437\u0430\u0432\u0434\u0430\u0454 \u043d\u0430 25% \u0431\u0456\u043b\u044c\u0448\u0435 \u0448\u043a\u043e\u0434\u0438.", L"The Chonma-2 does 25% more damage.");
			case KP_NUKE: return !words ? UA_T(L"\u0411\u043e\u0454\u0433\u043e\u043b\u043e\u0432\u043a\u0430", L"Warhead")
				: UA_T(L"\u0421\u043d\u0430\u0440\u044f\u0434\u0438 \u00ab\u041a\u043e\u043a\u0441\u0430\u043d\u0430\u00bb \u043d\u0435\u0441\u0443\u0442\u044c \u043c\u0430\u043b\u0438\u0439 \u044f\u0434\u0435\u0440\u043d\u0438\u0439 \u0437\u0430\u0440\u044f\u0434: \u0431\u02bc\u044e\u0442\u044c \u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0435, \u0448\u0438\u0440\u0448\u0435 \u0439 \u043b\u0438\u0448\u0430\u044e\u0442\u044c \u0440\u0430\u0434\u0456\u0430\u0446\u0456\u044e.", L"Koksan shells carry a small nuclear charge: they hit harder and wider and leave radiation.");
			case KP_MISSILES: return !words ? UA_T(L"\u0417\u0435\u043d\u0456\u0442\u043d\u0456 \u0440\u0430\u043a\u0435\u0442\u0438", L"Anti-air missiles")
				: UA_T(L"\u0417\u0435\u043d\u0456\u0442\u043d\u0456 \u0440\u0430\u043a\u0435\u0442\u0438 \u00ab\u0427\u0445\u043e\u043d\u043c\u0438-2\u00bb \u0456 \u041c1973 \u043b\u0435\u0442\u044f\u0442\u044c \u0434\u0430\u043b\u0456 \u0439 \u0447\u0430\u0441\u0442\u0456\u0448\u0435.", L"The anti-air missiles of the Chonma-2 and M1973 fly farther and more often.");
		}
		return L"";
	}
}

UnicodeString UAShop_name( Int good ) { return UAOrder_is(good) ? UAOrder_name(good) : UnicodeString(textOf(good >= UASHOP_MINES ? good : GOODS[good].text, FALSE)); }
UnicodeString UAShop_words( Int good ) { return UAOrder_is(good) ? UAOrder_words(good) : UnicodeString(textOf(good >= UASHOP_MINES ? good : GOODS[good].text, TRUE)); }

//-------------------------------------------------------------------------------------------------
namespace
{
	/// a part of this machine waits for the upgrade or has had it
	Bool touches( const Object *obj, const UpgradeTemplate *upgrade )
	{
		UpgradeMaskType all = obj->getObjectCompletedUpgradeMask(), without, none;
		if (obj->getControllingPlayer())
			all.set(obj->getControllingPlayer()->getCompletedUpgradeMask());
		without = all;
		without.clear(upgrade->getUpgradeMask());
		all.set(upgrade->getUpgradeMask());
		for (BehaviorModule **m = const_cast<Object *>(obj)->getBehaviorModules(); *m; ++m)
			if (const UpgradeModuleInterface *part = (*m)->getUpgrade())
				// a part without a trigger of its own says yes to everything, also to nothing
				if ((part->testUpgradeConditions(upgrade->getUpgradeMask()) && !part->testUpgradeConditions(none)) || (part->testUpgradeConditions(all) && !part->testUpgradeConditions(without)))
					return TRUE;
		return FALSE;
	}

	/// the good of this army that brings the upgrade, -1 = none
	Int goodOf( const UpgradeTemplate *upgrade, const char *army )
	{
		for (Int i = 0; i < COUNT; ++i)
		{
			if (stricmp(GOODS[i].army, army) != 0)
				continue;
			if (upgradeOf(i) == upgrade)
				return i;
			for (const char *more : GOODS[i].more)
				if (more && findUpgrade(more) == upgrade)
					return i;
		}
		return -1;
	}

	Bool isFree( const UpgradeTemplate *upgrade, const char *army )
	{
		for (const auto& f : FREE)
			if (stricmp(f.army, army) == 0 && findUpgrade(f.upgrade) == upgrade)
				return TRUE;
		return FALSE;
	}

	// the troops carry other names of sides than the armies
	const struct { const char *army, *sides[2]; } SIDES[] =
	{
		{ USA, { "America", "" } }, { NATO, { "BlueDragons", NATO } }, { UKRAINE, { "Ukraine", UKRAINE } }, { ISRAEL, { "Israel", ISRAEL } },
		{ CHINA, { "China", "" } }, { KOREA, { "NorthKorea", KOREA } }, { RUSSIA, { "Russia", RUSSIA } }, { IRAN, { "BaathIraq", IRAN } },
	};

	Bool isOf( const ThingTemplate *thing, const char *army )
	{
		for (const auto& s : SIDES)
			if (stricmp(s.army, army) == 0)
				return thing->getDefaultOwningSide().compareNoCase(s.sides[0]) == 0 || (*s.sides[1] && thing->getDefaultOwningSide().compareNoCase(s.sides[1]) == 0);
		return FALSE;
	}

	Bool sells( const AsciiString& commands, const UpgradeTemplate *upgrade )
	{
		const CommandSet *set = commands.isEmpty() ? nullptr : TheControlBar->findCommandSet(commands);
		for (Int i = 0; set && i < MAX_COMMANDS_PER_SET; ++i)
			if (const CommandButton *b = set->getCommandButton(i))
				if (b->getUpgradeTemplate() == upgrade)
					return TRUE;
		return FALSE;
	}

	/// a machine buys it for itself, or a building of its army sells it
	Bool canBeBought( const Object *obj, const UpgradeTemplate *upgrade, const char *army )
	{
		if (UAShop_hides(upgrade) || !TheControlBar)
			return FALSE;
		if (upgrade->getUpgradeType() == UPGRADE_TYPE_OBJECT)
			return sells(obj->getCommandSetString(), upgrade);
		static std::map<std::pair<const UpgradeTemplate *, std::string>, Bool> s_known;
		const auto key = std::make_pair(upgrade, std::string(army));
		const auto it = s_known.find(key);
		if (it != s_known.end())
			return it->second;
		Bool sold = FALSE;
		for (const ThingTemplate *t = TheThingFactory->firstTemplate(); t && !sold; t = t->friend_getNextTemplate())
			sold = t->isKindOf(KINDOF_STRUCTURE) && isOf(t, army) && sells(t->friend_getCommandSetString(), upgrade);
		return s_known[key] = sold;
	}

	void addSign( std::vector<UAUpgradeSign>& list, const UpgradeTemplate *upgrade, Int good, Bool has )
	{
		for (const UAUpgradeSign& s : list)
			if (good >= 0 ? s.good == good : s.upgrade == upgrade)
				return;
		list.push_back(UAUpgradeSign{ upgrade, good, has });
	}

	void signsOf( const Object *obj, const ThingTemplate *looks, const Player *player, const char *army, std::vector<UAUpgradeSign>& list )
	{
		const auto has = [&]( const UpgradeTemplate *u ) { return obj->hasUpgrade(u) || (player && player->hasUpgradeComplete(u)); };
		for (Int i = 0; i < MAX_UPGRADE_CAMEO_UPGRADES; ++i)
		{
			const UpgradeTemplate *u = looks->getUpgradeCameoName(i).isEmpty() ? nullptr : TheUpgradeCenter->findUpgrade(looks->getUpgradeCameoName(i));
			if (!u)
				continue;
			const Int good = goodOf(u, army);
			if (good >= 0)
				addSign(list, upgradeOf(good), good, has(upgradeOf(good)));
			else if (has(u) || isFree(u, army) || (!sells(obj->getCommandSetString(), u) && canBeBought(obj, u, army)))		// nobody can buy the others on this map, or the machine has a button for it
				addSign(list, u, -1, has(u));
		}
		if (looks != obj->getTemplate())
			return;
		for (Int i = 0; i < COUNT; ++i)
		{
			const UpgradeTemplate *u = stricmp(GOODS[i].army, army) == 0 ? upgradeOf(i) : nullptr;
			Bool works = u && touches(obj, u);
			for (const char *more : GOODS[i].more)
				if (const UpgradeTemplate *m = u && !works ? findUpgrade(more) : nullptr)
					works = touches(obj, m);
			if (works)
				addSign(list, u, i, has(u));
		}
		if (const Int gun = UAGun_on(obj))
			addSign(list, nullptr, gun, TRUE);
		// more than there are places: what it has goes first
		if (list.size() > (size_t)(UAEscort_fits(obj) ? UASHOP_SIGNS - UAESCORT_SLOTS : UASHOP_SIGNS))
			std::stable_sort(list.begin(), list.end(), []( const UAUpgradeSign& a, const UAUpgradeSign& b ) { return a.has && !b.has; });
	}
}

Int UAShop_signs( const Object *obj, const ThingTemplate *looks, const Player *player, UAUpgradeSign out[UASHOP_SIGNS] )
{
	if (!s_on || !obj || !looks || !player || !player->getPlayerTemplate())
		return -1;
	std::vector<UAUpgradeSign> list;
	signsOf(obj, looks, player, player->getPlayerTemplate()->getSide().str(), list);
	// the last places of the row are for the drones of the machine
	const Int n = min((Int)list.size(), UAEscort_fits(obj) ? UASHOP_SIGNS - UAESCORT_SLOTS : (Int)UASHOP_SIGNS);
	std::copy(list.begin(), list.begin() + n, out);
	return n;
}

const Image *UAShop_signImage( const UAUpgradeSign& sign )
{
	const Image *image = sign.good >= 0 ? UAShop_image(sign.good) : nullptr;
	return image || !sign.upgrade ? image : sign.upgrade->getButtonImage();
}


Object *UAShop_seller( const Player *player, const UpgradeTemplate *upgrade )
{
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (obj->getControllingPlayer() == player && obj->isKindOf(KINDOF_STRUCTURE) && stands(obj) && sells(obj->getCommandSetString(), upgrade))
			return obj;
	return nullptr;
}

namespace
{
	/// price, place and what is missing, for the hint of a dim sign
	UnicodeString howToBuy( const UAUpgradeSign& sign, const Player *me )
	{
		UnicodeString t, building;
		if (sign.good < 0)
		{
			const Int price = sign.upgrade->calcCostToBuild(const_cast<Player *>(me));
			if (const_cast<Player *>(me)->hasUpgradeInProduction(sign.upgrade))
				return UnicodeString(UA_T(L"\u0423\u0436\u0435 \u0432\u0438\u0433\u043e\u0442\u043e\u0432\u043b\u044f\u044e\u0442\u044c.", L"It is being made."));
			for (const ThingTemplate *thing = TheThingFactory->firstTemplate(); thing && building.isEmpty(); thing = thing->friend_getNextTemplate())
				if (thing->isKindOf(KINDOF_STRUCTURE) && isOf(thing, me->getPlayerTemplate()->getSide().str()) && sells(thing->friend_getCommandSetString(), sign.upgrade))
					building = thing->getDisplayName();
			if (!UAShop_seller(me, sign.upgrade))
				t.format(UA_T(L"\u0426\u0456\u043d\u0430 %d $. \u0421\u043f\u0435\u0440\u0448\u0443 \u043f\u043e\u0442\u0440\u0456\u0431\u043d\u043e: %ls", L"Price %d $. Needed first: %ls"), price, building.str());
			else
				t.format(UA_T(L"\u0426\u0456\u043d\u0430 %d $. \u041d\u0430\u0442\u0438\u0441\u043d\u0456\u0442\u044c: \u043f\u043e\u043a\u0430\u0436\u0435, \u0434\u0435 \u043a\u0443\u043f\u0438\u0442\u0438 (%ls)", L"Price %d $. Click to see where it is sold (%ls)"), price, building.str());
			return t;
		}
		const Int price = UAShop_price(me, sign.good);
		const wchar_t *page = UA_T(L"\u041d\u0430\u0442\u0438\u0441\u043d\u0456\u0442\u044c: \u043c\u0430\u0433\u0430\u0437\u0438\u043d", L"Click: shop");
		switch (UAShop_state(me, sign.good))
		{
			case UASHOP_FOR_SALE: t.format(UA_T(L"\u0426\u0456\u043d\u0430 %d $. %ls", L"Price %d $. %ls"), price, page); break;
			case UASHOP_POOR: t.format(UA_T(L"\u0411\u0440\u0430\u043a\u0443\u0454 \u0433\u0440\u043e\u0448\u0435\u0439: %d $. %ls", L"Not enough money: %d $. %ls"), price, page); break;
			case UASHOP_COMING: return UnicodeString(UA_T(L"\u0423\u0436\u0435 \u0457\u0434\u0435.", L"It is on its way."));
			case UASHOP_BUSY: t.format(UA_T(L"\u0426\u0456\u043d\u0430 %d $. \u0417\u0430\u0447\u0435\u043a\u0430\u0439\u0442\u0435: \u043f\u043e\u043f\u0435\u0440\u0435\u0434\u043d\u044f \u043f\u043e\u043a\u0443\u043f\u043a\u0430 \u0449\u0435 \u0432 \u0434\u043e\u0440\u043e\u0437\u0456. %ls", L"Price %d $. Wait: your last purchase is still on its way. %ls"), price, page); break;
			case UASHOP_AFTER: case UASHOP_BUILDING: t.format(UA_T(L"\u0426\u0456\u043d\u0430 %d $. \u0421\u043f\u0435\u0440\u0448\u0443 \u043f\u043e\u0442\u0440\u0456\u0431\u043d\u043e: %ls. %ls", L"Price %d $. Needed first: %ls. %ls"), price, UAShop_missing(sign.good).str(), page); break;
			default: t = UnicodeString(page); break;
		}
		return t;
	}
}

UnicodeString UAShop_signHint( const UAUpgradeSign& sign, const Player *buyer )
{
	UnicodeString t = sign.good >= 0 ? UAShop_name(sign.good) : TheGameText->fetch(sign.upgrade->getDisplayNameLabel());
	t.concat(sign.has ? L"\n" : UA_T(L"\n\u0429\u0435 \u043d\u0435 \u043a\u0443\u043f\u043b\u0435\u043d\u043e. ", L"\nNot bought yet. "));
	if (sign.good >= 0)
		t.concat(UAShop_words(sign.good));
	else if (sign.has)
		t.concat(UA_T(L"\u0412\u0436\u0435 \u0454, \u0434\u0456\u0454 \u043f\u043e\u0441\u0442\u0456\u0439\u043d\u043e", L"Fitted, works all the time"));
	if (!sign.has && buyer)
	{
		t.concat(L"\n");
		t.concat(howToBuy(sign, buyer));
	}
	return t;
}

void UAShop_dumpSigns()
{
	for (const auto& a : SIDES)
	{
		const char *army = a.army;
		std::vector<Bool> seen(COUNT, FALSE);
		for (const ThingTemplate *t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate())
		{
			if (!isOf(t, army) || t->getName().startsWith("RzSk_") || t->getBuildable() == BSTATUS_NO || !(t->isKindOf(KINDOF_VEHICLE) || t->isKindOf(KINDOF_INFANTRY) || t->isKindOf(KINDOF_AIRCRAFT) || t->isKindOf(KINDOF_STRUCTURE)))
				continue;
			Object *obj = TheThingFactory->newObject(t, ThePlayerList->getNeutralPlayer()->getDefaultTeam());
			std::vector<UAUpgradeSign> list;
			signsOf(obj, t, nullptr, army, list);
			fprintf(stderr, "[ARMOUR] %s %s %s %d, health %.0f\n", army, t->getName().str(), t->isKindOf(KINDOF_STRUCTURE) ? "building" : t->isKindOf(KINDOF_INFANTRY) ? "man" : t->isKindOf(KINDOF_AIRCRAFT) ? "aircraft" : "machine", UAHud_armour(obj), obj->getBodyModule() ? obj->getBodyModule()->getMaxHealth() : 0.0f);
			TheGameLogic->destroyObject(obj);
			if (list.empty())
				continue;
			fprintf(stderr, "[SIGNS] %s %s%s:", army, t->getName().str(), list.size() > UASHOP_SIGNS ? " TOO MANY" : "");
			for (const UAUpgradeSign& s : list)
			{
				if (s.good >= 0 && s.good < COUNT)
					seen[s.good] = TRUE;
				Bool listed = FALSE;
				for (Int i = 0; i < MAX_UPGRADE_CAMEO_UPGRADES; ++i)
					listed = listed || (s.upgrade && t->getUpgradeCameoName(i) == s.upgrade->getUpgradeName());
				fprintf(stderr, " %s%s%s%s", s.good >= 0 ? "*" : "", s.upgrade ? s.upgrade->getUpgradeName().str() : "gun", listed ? "" : "(new)", UAShop_signImage(s) ? "" : "(NO PICTURE)");
			}
			fprintf(stderr, "\n");
		}
		// the same thing twice: an upgrade both in the row and on a button, or sold in two places
		std::map<std::string, std::string> places;
		for (const ThingTemplate *t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate())
		{
			const CommandSet *set = !isOf(t, army) || t->getName().startsWith("RzSk_") || t->friend_getCommandSetString().isEmpty() ? nullptr : TheControlBar->findCommandSet(t->friend_getCommandSetString());
			for (Int i = 0; set && i < MAX_COMMANDS_PER_SET; ++i)
			{
				const CommandButton *b = set->getCommandButton(i);
				if (!b)
					continue;
				const GUICommandType kind = b->getCommandType();
				if (kind == GUI_COMMAND_PLAYER_UPGRADE || kind == GUI_COMMAND_OBJECT_UPGRADE)
					places[std::string("upgrade ") + b->getUpgradeTemplate()->getUpgradeName().str()] += std::string(" ") + t->getName().str();
				else if (kind == GUI_COMMAND_UNIT_BUILD && b->getThingTemplate())
					places[std::string("unit ") + b->getThingTemplate()->getName().str()] += std::string(" ") + t->getName().str();
				else if (t->isKindOf(KINDOF_STRUCTURE) && b->getSpecialPowerTemplate())			// a building shows only what concerns itself, orders for the map are sold in the shop
					places[std::string("power ") + b->getSpecialPowerTemplate()->getName().str() + (b->getOptions() & NEED_TARGET_POS ? " (a place)" : "") + (b->getOptions() & NEED_SPECIAL_POWER_SCIENCE ? " (stars)" : "")] += std::string(" ") + t->getName().str();
			}
		}
		for (const auto& p : places)
			if (p.first[0] == 'p' || (p.first[1] == 'p' || p.second.find(' ', 1) != std::string::npos))
				fprintf(stderr, "[BUTTONS] %s %s:%s\n", army, p.first.c_str(), p.second.c_str());
		for (Int i = 0; i < COUNT; ++i)
			if (stricmp(GOODS[i].army, army) == 0 && !seen[i])
				fprintf(stderr, "[SIGNS] %s: nothing shows %s\n", army, upgradeOf(i) ? upgradeOf(i)->getUpgradeName().str() : GOODS[i].button);
	}
}

UnicodeString UAShop_missing( Int good )
{
	const Player *me = ThePlayerList->getLocalPlayer();
	if (UAGun_is(good) && UAGun_building(me))
	{
		const ThingTemplate *factory = findBuilding(UAGun_building(me));
		return factory ? factory->getDisplayName() : UnicodeString::TheEmptyString;
	}
	const ThingTemplate *home = UAOrder_is(good) ? findBuilding(UAOrder_building(good)) : nullptr;
	if (home)
		return home->getDisplayName();
	if (good < 0 || good >= COUNT)
		return UnicodeString::TheEmptyString;
	const UpgradeTemplate *before = findUpgrade(GOODS[good].after);
	if (before && !me->hasUpgradeComplete(before))
		for (Int i = 0; i < COUNT; ++i)
			if (upgradeOf(i) == before)
				return UAShop_name(i);
	const ThingTemplate *building = findBuilding(GOODS[good].building);
	return building ? building->getDisplayName() : UnicodeString::TheEmptyString;
}

//-------------------------------------------------------------------------------------------------
Int UAShop_find( const Player *player, const char *upgrade )
{
	for (Int i = 0; player && player->getPlayerTemplate() && i < COUNT; ++i)
		if (isArmy(player, GOODS[i].army) && upgradeOf(i) && (upgradeOf(i)->getUpgradeName() == upgrade || upgradeOf(i)->getUpgradeName() == UANames_ours(upgrade)))
			return i;
	return -1;
}

std::vector<const UpgradeTemplate *> UAShop_gives( Int good )
{
	std::vector<const UpgradeTemplate *> out;
	for (const UpgradeTemplate *u : { upgradeOf(good), findUpgrade(GOODS[good].more[0]), findUpgrade(GOODS[good].more[1]), findUpgrade(GOODS[good].more[2]) })
		if (u)
			out.push_back(u);
	return out;
}

void UAShop_dump()
{
	Int bad = 0;
	for (Int i = 0; i < COUNT; ++i)
	{
		const Good& g = GOODS[i];
		Bool more = TRUE;
		for (const char *m : g.more)
			more = more && (!m || findUpgrade(m));
		if (UAShop_button(i) && upgradeOf(i) && more && findBuilding(g.building) && (!g.after || findUpgrade(g.after)))
			continue;
		++bad;
		fprintf(stderr, "[SHOP] MISSING for %s: %s, %s\n", g.army, g.button, g.building);
	}
	fprintf(stderr, "[SHOP] %d goods, %d with something missing, %d upgrades hidden\n", COUNT, bad, (Int)s_hidden.size());
}
