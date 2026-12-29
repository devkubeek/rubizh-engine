// UA build: which cell of the panel belongs to what, see UAPanelOrder.h
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/ThingTemplate.h"
#include "GameClient/UAPanelOrder.h"
#include <cstring>

namespace
{
	struct Home { const char *name; Int cell; };

	// buildings whose role the rules do not tell by a flag, or tell in another way
	const Home BUILDINGS[] =
	{
		{ "Ukraine_NewsTent", UABUILD_SECOND }, { "Ukraine_DonationBin", UABUILD_INCOME }, { "KN_FireBase", UABUILD_GUN }, { "UA_Okop", UABUILD_TRENCH },
		{ "AmericaFireBase", UABUILD_GUN }, { "AmericaPatriotBattery", UABUILD_AIR_DEFENCE },
		{ "AirF_AmericaFireBase", UABUILD_AIR_DEFENCE }, { "AirF_AmericaPatriotBattery", UABUILD_GUN }, { "AirF_AmericaSupplyCenter", UABUILD_SUPPLY },
		{ "SupW_AmericaStrategyCenter", UABUILD_SCIENCE }, { "SupW_AmericaPatriotBattery", UABUILD_AIR_DEFENCE }, { "SupW_AmericaFireBase", UABUILD_TRENCH }, { "DF_FieldHospital", UABUILD_SECOND },
		{ "ChinaBunker", UABUILD_TRENCH }, { "CnRotaryGun", UABUILD_AIR_DEFENCE },
		{ "NorthKorea_TurretBunker", UABUILD_TRENCH }, { "NorthKorea_SAM", UABUILD_AIR_DEFENCE }, { "NorthKorea_ResearchCenter", UABUILD_SUPERWEAPON },
		{ "RU_ResearchCenter", UABUILD_SCIENCE }, { "RU_MissileFactory", UABUILD_SECOND }, { "RURocketTrench", UABUILD_GUN }, { "RUTurretDefense", UABUILD_TRENCH },
		{ "BaathIraqOilSupply", UABUILD_INCOME }, { "BaathIraqStingerSite", UABUILD_AIR_DEFENCE }, { "BaathIraqbunker", UABUILD_TRENCH }
	};
	// a third kind of defence: the free cell of its group
	const char *const EXTRA_DEFENCE[] = { "UkraineStealthOutpost", "DF_Tunnel", "ChinaSpeakerTower", "NorthKorea_SpeakerTower" };

	enum { RIFLES, ANTI_TANK, ANTI_AIR, SCOUTS, SNIPER, ELITE, HEAVY_ARMS, DRONE_CREW, ENGINEER, MEDIC, HERO, OTHER_CREW };
	enum { TANK, SECOND_TANK, FIGHTING_VEHICLE, CARRIER, AIR_DEFENCE, LIGHT_VEHICLE, HOWITZER, ROCKETS, ROBOT, SUPPORT, JAMMER, OTHER_VEHICLE };
	enum { FIGHTER, SECOND_FIGHTER, STRIKE_JET, BOMBER, HELICOPTER, SECOND_HELICOPTER, HIDDEN_JET, OTHER_AIRCRAFT, SCOUT_DRONE, STRIKE_DRONE, OTHER_DRONE };

	const Home UNITS[] =
	{
		// Ukraine
		{ "Ukraine_Soldier", RIFLES }, { "Ukraine_JavelinMissile", ANTI_TANK }, { "Ukraine_StingerMissile", ANTI_AIR }, { "UA_Recon", SCOUTS }, { "UA_Sniper", SNIPER }, { "UA_SSO", ELITE },
		{ "UA_MortarCrew", HEAVY_ARMS }, { "UA_FpvPilot", DRONE_CREW }, { "UA_Sapper", ENGINEER }, { "UA_InterceptorCrew", OTHER_CREW },
		{ "Ukraine_T64", TANK }, { "Ukraine_BMP2", FIGHTING_VEHICLE }, { "Ukraine_TroopCrawler", CARRIER }, { "UA_UgvFlak", AIR_DEFENCE }, { "UA_L200Technical", LIGHT_VEHICLE },
		{ "KN_Gvozdika", HOWITZER }, { "UkraineHimars", ROCKETS }, { "Ukraine_Radar", SUPPORT }, { "KN_DozerB", OTHER_VEHICLE },
		{ "UkJetMig29", FIGHTER }, { "UkJetSu27", SECOND_FIGHTER }, { "UA_F16", STRIKE_JET }, { "UkMi24", HELICOPTER }, { "UkGhostOFKyiv", HIDDEN_JET }, { "UA_Bayraktar", STRIKE_DRONE },
		// USA
		{ "AmericaInfantryRanger", RIFLES }, { "AmericaInfantryMissileDefender", ANTI_TANK }, { "UsManScout", SNIPER }, { "UsManLeadSaboteur", HERO },
		{ "AmericaTankCrusader", TANK }, { "UsVM1A2", SECOND_TANK }, { "AmericaVehicleHumvee", LIGHT_VEHICLE }, { "UsTankAirGuard", AIR_DEFENCE }, { "UsTankGuardTank", HOWITZER },
		{ "AmericaVehicleTomahawk", ROCKETS }, { "UsVPostDrone", ROBOT }, { "UsVMedic", SUPPORT }, { "UsTankHeatRay", JAMMER },
		{ "UsJetEagle", FIGHTER }, { "UsJetDashBomber", BOMBER }, { "AmericaVehicleComanche", HELICOPTER }, { "UsJetHiddenFighter", HIDDEN_JET }, { "AM_Fury", OTHER_AIRCRAFT }, { "AM_Marker", SCOUT_DRONE },
		{ "AM_Reaper", STRIKE_DRONE },
		// NATO
		{ "AirFUsManRifles", RIFLES }, { "AirFUsManRocketRocketeer", ANTI_TANK }, { "AirFUsManLeadSaboteur", HERO }, { "NT_Hornet", DRONE_CREW },
		{ "BDM60", TANK }, { "BD_Type10Tank", SECOND_TANK }, { "BDAAV", FIGHTING_VEHICLE }, { "BDWhiteTiger", CARRIER }, { "BD_Avenger", AIR_DEFENCE }, { "BDType16", LIGHT_VEHICLE }, { "BDK9Thunder", HOWITZER },
		{ "BD_BalisticMissileLauncher", ROCKETS }, { "NT_Themis", ROBOT }, { "AirFUsTankHeatRay", JAMMER },
		{ "BDF5TigerII", FIGHTER }, { "BDF15J", SECOND_FIGHTER }, { "BDF16", STRIKE_JET }, { "AirFUsVRaidHeli", HELICOPTER }, { "BDNinja", SECOND_HELICOPTER }, { "NT_Link", SCOUT_DRONE }, { "NT_Vector", STRIKE_DRONE },
		// Israel
		{ "IsRecruit", RIFLES }, { "IsRocketMan", ANTI_TANK },
		{ "IsMerkavaII", TANK }, { "DF_MerkavaTank", SECOND_TANK }, { "IsNamer", CARRIER }, { "IsMachbet", AIR_DEFENCE }, { "IsM113Wire", LIGHT_VEHICLE }, { "IsRoundBarrels", HOWITZER }, { "IL_Jaguar", ROBOT },
		{ "IsHeavyRadar", SUPPORT }, { "IsCollectorV", OTHER_VEHICLE },
		{ "IsFalcon", FIGHTER }, { "IsEagle", SECOND_FIGHTER }, { "IsSoufa", STRIKE_JET }, { "DF_Apache", HELICOPTER }, { "IL_Hermes", SCOUT_DRONE }, { "IL_Harop", STRIKE_DRONE }, { "IL_Rooster", OTHER_DRONE },
		// China
		{ "CnManConscripts", RIFLES }, { "CnManTankStriker", ANTI_TANK }, { "CN_RobotWolf", DRONE_CREW }, { "ChinaInfantryHacker", ENGINEER }, { "CnManDarkHacker", HERO },
		{ "ChinaTankBattleMaster", TANK }, { "CN_ZBD04A", FIGHTING_VEHICLE }, { "CnVSquadCarrier", CARRIER }, { "ChinaTankGattling", AIR_DEFENCE }, { "CnVATGMTruck", LIGHT_VEHICLE },
		{ "ChinaVehicleInfernoCannon", HOWITZER }, { "CnVAtomLauncher", ROCKETS }, { "CnVRadioPost", SUPPORT }, { "CnTankECM", JAMMER }, { "CnVQN506", OTHER_VEHICLE },
		{ "CnJetMIG", FIGHTER }, { "CN_JetJ16", SECOND_FIGHTER }, { "CnVHeavyHeli", HELICOPTER }, { "CN_GJ11", HIDDEN_JET }, { "CN_WingLoong", SCOUT_DRONE }, { "CN_JiuTian", STRIKE_DRONE }, { "CN_Blowfish", OTHER_DRONE },
		// North Korea
		{ "NKpRecruitCore", RIFLES }, { "NKpTankStriker", ANTI_TANK }, { "NKpSecretAgent", SCOUTS }, { "NKpGunner", ELITE }, { "NKRecoillessRifle", HEAVY_ARMS }, { "NorthKorea_Hacker", ENGINEER }, { "NKpOfficer", HERO },
		{ "NorthKorea_Chonmaho", TANK }, { "NKpTO55", SECOND_TANK }, { "NKpSquadCarrier", FIGHTING_VEHICLE }, { "NKpType63", CARRIER }, { "NorthKorea_ZSU57_2", AIR_DEFENCE }, { "NKpPT76", LIGHT_VEHICLE },
		{ "KP_Koksan", HOWITZER }, { "NKpRocketLauncher", ROCKETS }, { "NKpAtomLauncher", OTHER_VEHICLE },
		{ "NKpJ6", FIGHTER }, { "NKpHeavyHeli", HELICOPTER }, { "KP_Paju", SCOUT_DRONE }, { "KP_Saetbyol", STRIKE_DRONE }, { "KP_Target", OTHER_DRONE },
		// Russia
		{ "Russia_Soldier", RIFLES }, { "RuRPGTrooper", ANTI_TANK }, { "RF_FpvCrew", DRONE_CREW },
		{ "RUT80", TANK }, { "RUT90A", TANK }, { "RU_T72", TANK }, { "RUBMP2", FIGHTING_VEHICLE }, { "RUBTRBus", CARRIER }, { "RU_Tunguska", AIR_DEFENCE }, { "RUBMOT", LIGHT_VEHICLE }, { "RU_Gvozdika", HOWITZER },
		{ "RU_GradRocketLauncher", ROCKETS }, { "RF_Uran", ROBOT }, { "RURadarVan", SUPPORT }, { "RUEMCTruck", JAMMER }, { "Tank_ChinaInfantryHacker", OTHER_VEHICLE },
		{ "RUS300", AIR_DEFENCE }, { "RU_Burantino", HOWITZER }, { "RU_Smerch", ROCKETS }, { "RF_Lancet", ROBOT }, { "RUAtomLauncher", OTHER_VEHICLE },
		{ "RuJetMig29", FIGHTER }, { "RuJetSu27", SECOND_FIGHTER }, { "RuJetSu34", STRIKE_JET }, { "RuJetSU24", BOMBER }, { "RUMi24", HELICOPTER }, { "RUSu57Hidden", HIDDEN_JET }, { "RF_Orlan", SCOUT_DRONE },
		// Iran
		{ "IrSoldier", RIFLES }, { "IrRPG", ANTI_TANK }, { "IrRepublicanWatch", ELITE }, { "IrRepublicanWatchRPG", HEAVY_ARMS }, { "IN_FpvCrew", DRONE_CREW }, { "IrZafir", HERO },
		{ "IrT55", TANK }, { "Baath_LionOfBabylon", SECOND_TANK }, { "IrBMP1", FIGHTING_VEHICLE }, { "IrSquadBus", CARRIER }, { "Baath_Shilka", AIR_DEFENCE }, { "IrKub", LIGHT_VEHICLE }, { "Baath_Orkan", ROCKETS },
		{ "IN_ShahedTruck", ROBOT }, { "IrRadar", SUPPORT }, { "IN_Decoy", JAMMER }, { "IrBallisticLauncher", OTHER_VEHICLE },
		{ "IrMig21", FIGHTER }, { "IrJetMig29", SECOND_FIGHTER }, { "IrSu25", STRIKE_JET }, { "ARMi24", HELICOPTER }, { "IN_Mohajer", SCOUT_DRONE }, { "IN_Ababil", STRIKE_DRONE }
	};

	template <size_t N> Int homeOf( const Home (&list)[N], const char *name )
	{
		for (const Home& h : list)
			if (strcmp(h.name, name) == 0)
				return h.cell;
		return -1;
	}
}

UAPanelHome UAPanelOrder_building( const ThingTemplate *t )
{
	const char *name = t->getName().str();
	const Int known = homeOf(BUILDINGS, name);
	if (known >= 0)
		return { known, FALSE };
	for (const char *extra : EXTRA_DEFENCE)
		if (strcmp(extra, name) == 0)
			return { UABUILD_GUN, TRUE };
	// the special ones first: some of them carry a second flag
	static const struct { KindOfType kind; Int cell; } KINDS[] =
	{
		{ KINDOF_COMMANDCENTER, UABUILD_HEADQUARTERS }, { KINDOF_FS_SUPERWEAPON, UABUILD_SUPERWEAPON }, { KINDOF_FS_SUPPLY_CENTER, UABUILD_SUPPLY }, { KINDOF_FS_POWER, UABUILD_POWER },
		{ KINDOF_FS_BARRACKS, UABUILD_BARRACKS }, { KINDOF_FS_WARFACTORY, UABUILD_FACTORY }, { KINDOF_FS_AIRFIELD, UABUILD_AIRFIELD },
		{ KINDOF_FS_ADVANCED_TECH, UABUILD_SCIENCE }, { KINDOF_FS_STRATEGY_CENTER, UABUILD_SCIENCE },
		{ KINDOF_FS_SUPPLY_DROPZONE, UABUILD_INCOME }, { KINDOF_FS_INTERNET_CENTER, UABUILD_INCOME }, { KINDOF_FS_BLACK_MARKET, UABUILD_INCOME }
	};
	for (const auto& k : KINDS)
		if (t->isKindOf(k.kind))
			return { k.cell, FALSE };
	if (t->isKindOf(KINDOF_FS_BASE_DEFENSE) || t->isKindOf(KINDOF_DEMOTRAP))
		return { t->isKindOf(KINDOF_GARRISONABLE_UNTIL_DESTROYED) ? UABUILD_TRENCH : UABUILD_GUN, TRUE };
	return { UABUILD_SECOND, TRUE };
}

UAPanelHome UAPanelOrder_unit( const ThingTemplate *t )
{
	const char *name = t->getName().str();
	const Int known = homeOf(UNITS, name);
	if (known >= 0)
		return { known, FALSE };
	if (t->isKindOf(KINDOF_INFANTRY))
		return { strstr(name, "Medic") ? MEDIC : OTHER_CREW, !strstr(name, "Medic") };
	return { -1, TRUE };
}

UAPanelGroup UAPanelOrder_group( const ThingTemplate *building )
{
	switch (UAPanelOrder_building(building).cell)
	{
		case UABUILD_POWER: case UABUILD_SUPPLY: case UABUILD_INCOME:
			return UAGROUP_ECONOMY;
		case UABUILD_BARRACKS: case UABUILD_AIRFIELD: case UABUILD_FACTORY: case UABUILD_SECOND:
			return UAGROUP_WORKS;
		case UABUILD_GUN: case UABUILD_TRENCH: case UABUILD_AIR_DEFENCE:
			return UAGROUP_DEFENCE;
		case UABUILD_SCIENCE: case UABUILD_SUPERWEAPON: case UABUILD_HEADQUARTERS:
			return UAGROUP_SPECIAL;
	}
	return UAGROUP_NONE;
}
