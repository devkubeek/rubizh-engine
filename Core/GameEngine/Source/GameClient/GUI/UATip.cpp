// UA build: numbers of a hint, see UATip.h. Display only: nothing here may roll dice of the match or change an object.
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/GameAudio.h"
#include "Common/GameUtility.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/ControlBar.h"
#include "GameClient/GameText.h"
#include "GameClient/Image.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UAPlaces.h"
#include "GameClient/UASupplySign.h"
#include "GameClient/UATip.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/Module/AutoDepositUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/UAEscort.h"
#include "GameLogic/UAExp.h"
#include "GameLogic/UAField.h"
#include "GameLogic/UAGhost.h"
#include "GameLogic/UAGun.h"
#include "GameLogic/UAShop.h"
#include "GameLogic/UAOrders.h"
#include "GameLogic/UAPontoon.h"
#include "GameLogic/UAStrong.h"
#include "GameLogic/Weapon.h"

#include <algorithm>
#include <string>

namespace
{
	enum
	{
		NO_RANGE = 5000,		///< weapons that reach the whole map
		AT_THE_TARGET = 30,		///< bombers and drones that strike have to be over the target: no range to speak of
		SALVO_MOST = 60,		///< more shots than this are a stream, not a salvo
		KILLS_ALWAYS = 5000,	///< knives and charges: a number only to be sure
		NO_HEALTH = 50000,		///< carriers of a squad that nothing can hit
		NO_RADIUS = 50			///< mark of an order without an area
	};

	/// strikes that the engine flies itself: their blow is a weapon that no object carries
	const struct { const char *power, *hit; Int count; } STRIKES[] =
	{
		{ "IN_SuperweaponKhorramshahr", "IN_BombletHit", 64 },
		{ "RF_SuperweaponOreshnik", "RF_OreshnikHit", 36 },
		{ "RF_OrderGlide", "RF_GlideHit", 3 },
		{ "AM_OrderDragon", "AM_DragonHit", 6 },
	};

	void add( UATipRows& rows, const char *sign, Bool said, const wchar_t *label, const UnicodeString& value, Bool wide = FALSE )
	{
		UATipRow row;
		row.label = UnicodeString(label);
		row.value = value;
		row.wide = wide;
		row.sign = sign;
		row.said = said;
		rows.push_back(row);
	}

	UnicodeString number( Int n )
	{
		UnicodeString t;
		t.format(L"%d", n);
		return t;
	}

	/// "2.5 s", "40 s", "1:30"; Ukrainian writes a comma
	UnicodeString seconds( Real s )
	{
		UnicodeString t;
		const Int tenths = (Int)(s * 10.0f + 0.5f);
		if (tenths >= 600)
			t.format(L"%d:%02d", (tenths + 5) / 600, (tenths + 5) / 10 % 60);
		else if (tenths >= 100 || tenths % 10 == 0)
			t.format(UA_T(L"%d \u0441", L"%d s"), (tenths + 5) / 10);
		else
			t.format(UA_T(L"%d,%d \u0441", L"%d.%d s"), tenths / 10, tenths % 10);
		return t;
	}

	const ThingTemplate *bodyOf( const ThingTemplate *thing )
	{
		const ThingTemplate *body = thing->getBuildVariations().empty() ? nullptr : TheThingFactory->findTemplate(thing->getBuildVariations()[0], FALSE);
		return (const ThingTemplate *)(body ? body : thing)->getFinalOverride();
	}

	/// damage, range and reload of one weapon; the second one only if it brings another kind of damage
	void addWeapon( UATipRows& rows, const WeaponTemplate *w, Bool alone )
	{
		WeaponBonus none;
		const wchar_t *kind = UATip_damageName(w->getDamageType());
		const Int hurt = REAL_TO_INT(w->getPrimaryDamage(none) + 0.5f), reach = REAL_TO_INT(w->getUnmodifiedAttackRange() + 0.5f), clip = w->getClipSize();
		const Real pause = w->uaShotSeconds();
		UnicodeString t;
		const Bool salvo = clip > 1 && clip <= SALVO_MOST && w->uaClipSeconds() > pause * 1.5f;
		if (salvo)
			t.format(UA_T(L"%d \u00d7 %d, %ls", L"%d \u00d7 %d, %ls"), hurt, clip, kind);
		else if (clip != 1 && pause > 0.0f && pause < 0.45f)
			t.format(UA_T(L"%d \u0437\u0430 \u0441, %ls", L"%d a second, %ls"), (Int)(hurt / pause + 0.5f), kind);
		else
			t.format(L"%d, %ls", hurt, kind);
		add(rows, "Damage", FALSE, UA_T(L"\u0428\u043a\u043e\u0434\u0430", L"Damage"), t, TRUE);
		if (reach >= AT_THE_TARGET && reach < NO_RANGE)
			add(rows, "Range", FALSE, UA_T(L"\u0414\u0430\u043b\u044c\u043d\u0456\u0441\u0442\u044c", L"Range"), number(reach));
		// of a salvo a player wants to know when the next one comes: its shots, the reload and the aiming together
		const Real aiming = w->getPrefireType() == PREFIRE_PER_CLIP ? (Real)w->getPreAttackDelay(none) / LOGICFRAMES_PER_SECOND : 0.0f;
		const Real reload = salvo ? (clip - 1) * pause + w->uaClipSeconds() + aiming : max(w->uaClipSeconds(), pause);
		const Real least = reach >= AT_THE_TARGET ? 0.45f : 1.5f;		// a drone that strikes once has nothing to reload
		if (alone && reload >= least && reload < 600.0f && w->getAutoReloadsClip())
			add(rows, salvo ? "Salvo" : "Reload", salvo, salvo ? UA_T(L"\u0417\u0430\u043b\u043f \u043a\u043e\u0436\u043d\u0456", L"Salvo every") : UA_T(L"\u041f\u0435\u0440\u0435\u0437\u0430\u0440\u044f\u0434\u043a\u0430", L"Reload"), seconds(reload));
	}

	void addWeapons( UATipRows& rows, const ThingTemplate *body )
	{
		WeaponSetFlags plain;
		WeaponBonus none;
		const WeaponTemplateSet *set = body->findWeaponTemplateSet(plain);
		std::vector<const WeaponTemplate *> shown;
		Int mask = 0;
		for (Int slot = 0; set && slot < WEAPONSLOT_COUNT; ++slot)
		{
			const WeaponTemplate *w = set->getNth((WeaponSlotType)slot);
			// a machine gun may do one point a shot, ten times a second
			const Bool gun = w && w->getDamageType() == DAMAGE_SMALL_ARMS && w->uaShotSeconds() > 0.0f && w->uaShotSeconds() < 0.2f;
			if (!w || (w->getPrimaryDamage(none) < 1.5f && !gun) || w->getPrimaryDamage(none) >= KILLS_ALWAYS || !UATip_damageName(w->getDamageType()))
				continue;		// markers and lasers for aiming do one point or nothing
			mask |= w->getAntiMask();
			const Bool same = std::any_of(shown.begin(), shown.end(), [w]( const WeaponTemplate *o ) { return o->getDamageType() == w->getDamageType(); });
			if (!same && shown.size() < 2)
				shown.push_back(w);
		}
		for (const WeaponTemplate *w : shown)
			addWeapon(rows, w, shown.size() == 1);
		const Bool ground = (mask & (WEAPON_ANTI_GROUND)) != 0, air = (mask & (WEAPON_ANTI_AIRBORNE_VEHICLE | WEAPON_ANTI_AIRBORNE_INFANTRY)) != 0;
		if (!shown.empty() && (ground || air))
			add(rows, "Targets", FALSE, UA_T(L"\u0426\u0456\u043b\u0456", L"Targets"), UnicodeString(ground && air ? UA_T(L"\u0437\u0435\u043c\u043b\u044f \u0439 \u043f\u043e\u0432\u0456\u0442\u0440\u044f", L"ground and air") : air ? UA_T(L"\u043f\u043e\u0432\u0456\u0442\u0440\u044f", L"air") : UA_T(L"\u0437\u0435\u043c\u043b\u044f", L"ground")));
	}

	void addThing( UATipRows& rows, const ThingTemplate *thing, Player *player )
	{
		const ThingTemplate *body = bodyOf(thing);
		const Bool structure = body->isKindOf(KINDOF_STRUCTURE);
		Real health = 0.0f, speed = 0.0f;
		const ModuleInfo& modules = body->getBehaviorModuleInfo();
		for (Int i = 0; i < modules.getCount(); ++i)
		{
			if (const ActiveBodyModuleData *data = dynamic_cast<const ActiveBodyModuleData *>(modules.getNthData(i)))
				health = data->m_maxHealth;
			else if (const AIUpdateModuleData *ai = dynamic_cast<const AIUpdateModuleData *>(modules.getNthData(i)))
				if (const LocomotorTemplateVector *ways = ai->findLocomotorTemplateVector(LOCOMOTORSET_NORMAL))
					for (const LocomotorTemplate *way : *ways)
						if (way)
							speed = max(speed, ((const LocomotorTemplate *)way->getFinalOverride())->uaSpeedASecond());
		}
		if (health >= 2.0f && health < NO_HEALTH)
			add(rows, "Health", FALSE, UA_T(L"\u0417\u0434\u043e\u0440\u043e\u0432\u02bc\u044f", L"Health"), number(REAL_TO_INT(health + 0.5f)));
		if (!structure && speed > 0.0f)
			add(rows, "Speed", FALSE, UA_T(L"\u0428\u0432\u0438\u0434\u043a\u0456\u0441\u0442\u044c", L"Speed"), number(REAL_TO_INT(speed + 0.5f)));
		addWeapons(rows, body);
		const Int energy = thing->getEnergyProduction();
		if (energy != 0)
		{
			UnicodeString t;
			t.format(energy > 0 ? L"+%d" : L"%d", energy);
			add(rows, "Power", FALSE, UA_T(L"\u0415\u043d\u0435\u0440\u0433\u0456\u044f", L"Power"), t);
		}
		if (player)
			add(rows, "Build", FALSE, UA_T(L"\u0411\u0443\u0434\u0443\u0454\u0442\u044c\u0441\u044f", L"Build time"), seconds((Real)UAGhost_frames(thing, player) / LOGICFRAMES_PER_SECOND));
		const UnsignedInt most = thing->getMaxSimultaneousOfType();
		if (most > 0 && most < 50)
		{
			UnicodeString t;
			t.format(UA_T(L"\u0434\u043e %d", L"%d"), (Int)most);
			add(rows, "Most", TRUE, UA_T(L"\u0412\u043e\u0434\u043d\u043e\u0447\u0430\u0441", L"At most"), t);
		}
	}

	void addPower( UATipRows& rows, const SpecialPowerTemplate *power )
	{
		WeaponBonus none;
		for (const auto& s : STRIKES)
			if (power->getName() == s.power)
				if (const WeaponTemplate *w = TheWeaponStore->findWeaponTemplate(s.hit))
				{
					UnicodeString t;
					t.format(L"%d \u00d7 %d", REAL_TO_INT(w->getPrimaryDamage(none) + 0.5f), s.count);
					add(rows, "Damage", FALSE, UA_T(L"\u0428\u043a\u043e\u0434\u0430", L"Damage"), t);
				}
		if (power->getRadiusCursorRadius() > NO_RADIUS && power->getRadiusCursorRadius() < 1000.0f)
			add(rows, "Radius", TRUE, UA_T(L"\u0420\u0430\u0434\u0456\u0443\u0441", L"Radius"), number(REAL_TO_INT(power->getRadiusCursorRadius() + 0.5f)));
		if (power->getReloadTime() > 0)
			add(rows, "Reload", FALSE, UA_T(L"\u041f\u0435\u0440\u0435\u0437\u0430\u0440\u044f\u0434\u043a\u0430", L"Cooldown"), seconds((Real)power->getReloadTime() / LOGICFRAMES_PER_SECOND));
	}
}

const wchar_t *UATip_damageName( DamageType type )
{
	switch (type)
	{
		case DAMAGE_SMALL_ARMS: case DAMAGE_GATTLING: case DAMAGE_COMANCHE_VULCAN: return UA_T(L"\u043a\u0443\u043b\u0456", L"bullets");
		case DAMAGE_ARMOR_PIERCING: case DAMAGE_PENALTY: return UA_T(L"\u0441\u043d\u0430\u0440\u044f\u0434\u0438", L"shells");
		case DAMAGE_INFANTRY_MISSILE: case DAMAGE_JET_MISSILES: case DAMAGE_STEALTHJET_MISSILES: return UA_T(L"\u0440\u0430\u043a\u0435\u0442\u0438", L"rockets");
		case DAMAGE_EXPLOSION: case DAMAGE_AURORA_BOMB: case DAMAGE_LAND_MINE: return UA_T(L"\u0432\u0438\u0431\u0443\u0445\u0438", L"blasts");
		case DAMAGE_FLAME: case DAMAGE_MOLOTOV_COCKTAIL: return UA_T(L"\u0432\u043e\u0433\u043e\u043d\u044c", L"fire");
		case DAMAGE_POISON: return UA_T(L"\u043e\u0442\u0440\u0443\u0442\u0430", L"poison");
		case DAMAGE_RADIATION: return UA_T(L"\u0440\u0430\u0434\u0456\u0430\u0446\u0456\u044f", L"radiation");
		case DAMAGE_LASER: case DAMAGE_PARTICLE_BEAM: case DAMAGE_MICROWAVE: return UA_T(L"\u043b\u0430\u0437\u0435\u0440", L"laser");
		case DAMAGE_SNIPER: return UA_T(L"\u0441\u043d\u0430\u0439\u043f\u0435\u0440", L"sniper");
		case DAMAGE_MELEE: return UA_T(L"\u0437\u0431\u043b\u0438\u0437\u044c\u043a\u0430", L"melee");
		default: return nullptr;
	}
}

const Image *UATip_sign( const char *sign, Int fits, Int *size )
{
	static const Int SIZES[] = { 48, 40, 32, 28, 24, 22, 20, 18, 16, 14 };		// as in stats.py
	if (!sign || !TheMappedImageCollection)
		return nullptr;
	for (Int s : SIZES)
		if (s <= fits || s == 14)
		{
			AsciiString name;
			name.format("UA_St%s_%d", sign, s);
			*size = s + 2;			// with its clear edge
			return TheMappedImageCollection->findImageByName(name);
		}
	return nullptr;
}

UATipRows UATip_ofButton( const CommandButton *button, Player *player )
{
	UATipRows rows;
	if (!button)
		return rows;
	switch (button->getCommandType())
	{
		case GUI_COMMAND_DOZER_CONSTRUCT: case GUI_COMMAND_UNIT_BUILD:
			if (button->getThingTemplate())
				addThing(rows, button->getThingTemplate(), player);
			break;
		case GUI_COMMAND_PLAYER_UPGRADE: case GUI_COMMAND_OBJECT_UPGRADE:
			if (button->getUpgradeTemplate() && player && button->getUpgradeTemplate()->calcTimeToBuild(player) >= LOGICFRAMES_PER_SECOND)
				add(rows, "Takes", TRUE, UA_T(L"\u0413\u043e\u0442\u0443\u0454\u0442\u044c\u0441\u044f", L"Takes"), seconds((Real)button->getUpgradeTemplate()->calcTimeToBuild(player) / LOGICFRAMES_PER_SECOND));
			break;
		case GUI_COMMAND_SPECIAL_POWER: case GUI_COMMAND_SPECIAL_POWER_FROM_SHORTCUT:
		case GUI_COMMAND_SPECIAL_POWER_CONSTRUCT: case GUI_COMMAND_SPECIAL_POWER_CONSTRUCT_FROM_SHORTCUT:
			if (button->getSpecialPowerTemplate())
				addPower(rows, button->getSpecialPowerTemplate());
			break;
		default:
			break;
	}
	return rows;
}

UATipRows UATip_ofGood( Int good, Player *player )
{
	UATipRows rows;
	const Real second = (Real)LOGICFRAMES_PER_SECOND;
	if (UAStrong_is(good))
	{
		if (UAStrong_lasts(good) > 0)
			add(rows, "Lasts", TRUE, UA_T(L"\u0414\u0456\u0454", L"Lasts"), seconds(UAStrong_lasts(good) / second));
		add(rows, "Radius", TRUE, UA_T(L"\u0420\u0430\u0434\u0456\u0443\u0441", L"Radius"), number(REAL_TO_INT(UAStrong_radius(good) + 0.5f)));
	}
	else if (UAOrder_is(good) && UAOrder_power(good))
		addPower(rows, UAOrder_power(good));
	else if (UAGun_is(good))
		add(rows, "Takes", TRUE, UA_T(L"\u0413\u043e\u0442\u0443\u0454\u0442\u044c\u0441\u044f", L"Takes"), seconds(UAGUN_REFIT / second));
	else if (good == UASHOP_PONTOON)
		add(rows, "Takes", TRUE, UA_T(L"\u0413\u043e\u0442\u0443\u0454\u0442\u044c\u0441\u044f", L"Takes"), seconds(UAPONTOON_LAYING / second));
	else if (good == UASHOP_REPAIR)
		add(rows, "Radius", TRUE, UA_T(L"\u0420\u0430\u0434\u0456\u0443\u0441", L"Radius"), number(REAL_TO_INT(UASHOP_REPAIR_RADIUS + 0.5f)));
	else if (good == UASHOP_TOURNIQUET)
		add(rows, "Radius", TRUE, UA_T(L"\u0420\u0430\u0434\u0456\u0443\u0441", L"Radius"), number(REAL_TO_INT(UASHOP_TOURNIQUET_RADIUS + 0.5f)));
	else if (good == UASHOP_DRONEGUN || good == UASHOP_JAMGUN)
		add(rows, "Radius", TRUE, UA_T(L"\u0420\u0430\u0434\u0456\u0443\u0441", L"Radius"), number(REAL_TO_INT(UASHOP_DRONEGUN_RADIUS + 0.5f)));
	else if (good == UASHOP_SMOKE)
		add(rows, "Radius", TRUE, UA_T(L"\u0420\u0430\u0434\u0456\u0443\u0441", L"Radius"), number(REAL_TO_INT(UAFIELD_SMOKE_RADIUS + 0.5f)));
	else if (UAEscort_is(good))
	{
		if (const ThingTemplate *drone = UAEscort_drone(player, UAEscort_kind(good)))
			addThing(rows, drone, nullptr);
	}
	else if (good < UASHOP_MINES)
		add(rows, "Takes", TRUE, UA_T(L"\u041f\u0440\u0438\u0431\u0443\u0434\u0435 \u0437\u0430", L"Arrives in"), seconds(30.0f));
	if (UAShop_again(good) > 0)
		add(rows, "Reload", FALSE, UA_T(L"\u041f\u0435\u0440\u0435\u0437\u0430\u0440\u044f\u0434\u043a\u0430", L"Cooldown"), seconds(UAShop_again(good) / second));
	return rows;
}

namespace
{
	/// money of the owner a minute and at once
	Bool payOf( const Object *obj, Int *atOnce, Int *aMinute )
	{
		const ModuleInfo& modules = obj->getTemplate()->getBehaviorModuleInfo();
		for (Int i = 0; i < modules.getCount(); ++i)
			if (const AutoDepositUpdateModuleData *data = dynamic_cast<const AutoDepositUpdateModuleData *>(modules.getNthData(i)))
				if (data->m_depositFrame > 0)
				{
					*atOnce = data->m_initialCaptureBonus;
					*aMinute = (Int)(data->m_depositAmount * 60 * LOGICFRAMES_PER_SECOND / data->m_depositFrame);
					return TRUE;
				}
		return FALSE;
	}
}

/// Buildings of the map that anybody may capture. Their names are short; whose they are now and what they are good for stands under the pointer.
UnicodeString UATip_ofObject( const Object *obj )
{
	UnicodeString t;
	const AsciiString name = obj ? obj->getTemplate()->getName() : AsciiString::TheEmptyString;
	const Player *me = rts::getObservedOrLocalPlayer(), *owner = UAPlaces_owner(obj);
	const Int side = UAHud_side(owner), kind = name == "UA_CornerGun" ? (Int)UAPLACE_GUN : name == "UA_CornerEye" ? (Int)UAPLACE_RADAR : UAPlaces_kind(obj);
	const Bool ours = side != 0 && side == UAHud_side(me), his = ours && owner == me;
	Int atOnce = 0, aMinute = 0;
	if (kind == UAPLACE_OIL && payOf(obj, &atOnce, &aMinute))
	{
		if (his)
			t.format(UA_T(L"\u0412\u0430\u0448\u0430: \u043f\u0440\u0438\u043d\u043e\u0441\u0438\u0442\u044c %d $ \u0449\u043e\u0445\u0432\u0438\u043b\u0438\u043d\u0438.", L"Yours: it brings $ %d a minute."), aMinute);
		else if (ours)
			t.format(UA_T(L"\u0412\u0435\u0436\u0430 \u0434\u0440\u0443\u0433\u0430: \u043f\u0440\u0438\u043d\u043e\u0441\u0438\u0442\u044c \u0439\u043e\u043c\u0443 %d $ \u0449\u043e\u0445\u0432\u0438\u043b\u0438\u043d\u0438.", L"Your friend's: it brings him $ %d a minute."), aMinute);
		else if (side != 0)
			t.format(UA_T(L"\u0412\u043e\u0440\u043e\u0436\u0430. \u0412\u0456\u0434\u0431\u0438\u0439\u0442\u0435 \u043f\u0456\u0445\u043e\u0442\u043e\u044e: %d $ \u043e\u0434\u0440\u0430\u0437\u0443 \u0439 %d $ \u0449\u043e\u0445\u0432\u0438\u043b\u0438\u043d\u0438.", L"The enemy's. Take it with infantry: $ %d at once and $ %d a minute."), atOnce, aMinute);
		else
			t.format(UA_T(L"\u0417\u0430\u0445\u043e\u043f\u0456\u0442\u044c \u043f\u0456\u0445\u043e\u0442\u043e\u044e: %d $ \u043e\u0434\u0440\u0430\u0437\u0443 \u0439 %d $ \u0449\u043e\u0445\u0432\u0438\u043b\u0438\u043d\u0438.", L"Capture it with infantry: $ %d at once and $ %d a minute."), atOnce, aMinute);
	}
	else if (kind == UAPLACE_GUN)
		t = ours ? UA_T(L"\u041d\u0430\u0448\u0430: \u0441\u0430\u043c\u0430 \u043e\u0431\u0441\u0442\u0440\u0456\u043b\u044e\u0454 \u043d\u0430\u0439\u0431\u043b\u0438\u0436\u0447\u0438\u0439 \u0432\u043e\u0440\u043e\u0436\u0438\u0439 \u043e\u043a\u043e\u043f.", L"Ours: it shells the nearest enemy trench by itself.")
			: side != 0 ? UA_T(L"\u0412\u043e\u0440\u043e\u0436\u0430: \u043e\u0431\u0441\u0442\u0440\u0456\u043b\u044e\u0454 \u043d\u0430\u0448\u0456 \u043e\u043a\u043e\u043f\u0438. \u0412\u0456\u0434\u0431\u0438\u0439\u0442\u0435 \u043f\u0456\u0445\u043e\u0442\u043e\u044e.", L"The enemy's: it shells our trenches. Take it with infantry.")
			: UA_T(L"\u0417\u0430\u0445\u043e\u043f\u0456\u0442\u044c \u043f\u0456\u0445\u043e\u0442\u043e\u044e: \u0441\u0430\u043c\u0430 \u043e\u0431\u0441\u0442\u0440\u0456\u043b\u044e\u0454 \u043d\u0430\u0439\u0431\u043b\u0438\u0436\u0447\u0438\u0439 \u0432\u043e\u0440\u043e\u0436\u0438\u0439 \u043e\u043a\u043e\u043f.", L"Capture it with infantry: it shells the nearest enemy trench by itself.");
	else if (kind == UAPLACE_RADAR)
		t = ours ? UA_T(L"\u041d\u0430\u0448: \u043f\u043e\u043a\u0430\u0437\u0443\u0454 \u0441\u0443\u0441\u0456\u0434\u043d\u044e \u0434\u043e\u0440\u043e\u0433\u0443.", L"Ours: it shows the next road.")
			: side != 0 ? UA_T(L"\u0412\u043e\u0440\u043e\u0436\u0438\u0439: \u0432\u043e\u0440\u043e\u0433 \u0431\u0430\u0447\u0438\u0442\u044c \u0441\u0443\u0441\u0456\u0434\u043d\u044e \u0434\u043e\u0440\u043e\u0433\u0443. \u0412\u0456\u0434\u0431\u0438\u0439\u0442\u0435 \u043f\u0456\u0445\u043e\u0442\u043e\u044e.", L"The enemy's: he sees the next road. Take it with infantry.")
			: UA_T(L"\u0417\u0430\u0445\u043e\u043f\u0456\u0442\u044c \u043f\u0456\u0445\u043e\u0442\u043e\u044e: \u0432\u0430\u0448\u0430 \u0441\u0442\u043e\u0440\u043e\u043d\u0430 \u0431\u0430\u0447\u0438\u0442\u0438\u043c\u0435 \u0441\u0443\u0441\u0456\u0434\u043d\u044e \u0434\u043e\u0440\u043e\u0433\u0443.", L"Capture it with infantry: your side sees the next road.");
	else if (kind == UAPLACE_SHOP)
		t = ours ? UA_T(L"\u041d\u0430\u0448\u0430: \u0440\u0435\u043c\u043e\u043d\u0442\u0443\u0454 \u0442\u0435\u0445\u043d\u0456\u043a\u0443 \u0439 \u043b\u0456\u043a\u0443\u0454 \u043f\u0456\u0445\u043e\u0442\u0443 \u043f\u043e\u0440\u0443\u0447.", L"Ours: it repairs vehicles and heals infantry nearby.")
			: side != 0 ? UA_T(L"\u0412\u043e\u0440\u043e\u0436\u0430: \u0440\u0435\u043c\u043e\u043d\u0442\u0443\u0454 \u0432\u043e\u0440\u043e\u0433\u0430. \u0412\u0456\u0434\u0431\u0438\u0439\u0442\u0435 \u043f\u0456\u0445\u043e\u0442\u043e\u044e.", L"The enemy's: it repairs the enemy. Take it with infantry.")
			: UA_T(L"\u0417\u0430\u0445\u043e\u043f\u0456\u0442\u044c \u043f\u0456\u0445\u043e\u0442\u043e\u044e: \u0440\u0435\u043c\u043e\u043d\u0442\u0443\u0454 \u0442\u0435\u0445\u043d\u0456\u043a\u0443 \u0439 \u043b\u0456\u043a\u0443\u0454 \u043f\u0456\u0445\u043e\u0442\u0443 \u043f\u043e\u0440\u0443\u0447, \u0443\u0441\u0456\u0439 \u0432\u0430\u0448\u0456\u0439 \u0441\u0442\u043e\u0440\u043e\u043d\u0456.", L"Capture it with infantry: repairs vehicles and heals infantry nearby, for your whole side.");
	else if (kind == UAPLACE_OTHER)
		t = ours ? UA_T(L"\u041d\u0430\u0448\u0430.", L"Ours.") : side != 0 ? UA_T(L"\u0412\u043e\u0440\u043e\u0436\u0430. \u0412\u0456\u0434\u0431\u0438\u0439\u0442\u0435 \u043f\u0456\u0445\u043e\u0442\u043e\u044e.", L"The enemy's. Take it with infantry.") : UA_T(L"\u0417\u0430\u0445\u043e\u043f\u0456\u0442\u044c \u043f\u0456\u0445\u043e\u0442\u043e\u044e.", L"Capture it with infantry.");
	else if (obj && obj->isKindOf(KINDOF_SUPPLY_SOURCE))
		t = UASupplySign_tip(obj);
	if (kind != UAPLACE_NONE && ours)
		return t;				// nothing more to earn there
	const Int exp = UASupplySign_isEmpty(obj) ? 0 : UAExp_ofPlace(obj);				// levels of the armies
	if (exp > 0)
	{
		UnicodeString more;
		more.format(obj->isKindOf(KINDOF_SUPPLY_SOURCE) ? UA_T(L"\u041a\u043e\u0436\u0435\u043d \u043f\u0440\u0438\u0432\u0435\u0437\u0435\u043d\u0438\u0439 \u044f\u0449\u0438\u043a: +%d \u0434\u043e\u0441\u0432\u0456\u0434\u0443.", L"Every box brought home: +%d XP.")
			: obj->isKindOf(KINDOF_CRATE) ? UA_T(L"\u0425\u0442\u043e \u043f\u0456\u0434\u0431\u0435\u0440\u0435: +%d \u0434\u043e\u0441\u0432\u0456\u0434\u0443.", L"For whoever picks it up: +%d XP.") : UA_T(L"\u0417\u0430 \u0437\u0430\u0445\u043e\u043f\u043b\u0435\u043d\u043d\u044f: +%d \u0434\u043e\u0441\u0432\u0456\u0434\u0443.", L"For the capture: +%d XP."), exp);
		if (!t.isEmpty())
			t.concat(L"\n");
		t.concat(more);
	}
	return t;
}

/// UTF-8, because the log is read as such whatever the locale of the computer
std::string UATip_utf8( const UnicodeString& text )
{
	std::string out;
	for (Int i = 0; i < text.getLength(); ++i)
	{
		const UnsignedInt c = (UnsignedInt)text.getCharAt(i);
		if (c < 0x80)
			out += (char)c;
		else if (c < 0x800)
		{
			out += (char)(0xC0 | (c >> 6));
			out += (char)(0x80 | (c & 0x3F));
		}
		else
		{
			out += (char)(0xE0 | ((c >> 12) & 0x0F));
			out += (char)(0x80 | ((c >> 6) & 0x3F));
			out += (char)(0x80 | (c & 0x3F));
		}
	}
	return out;
}

void UATip_dump()
{
	Player *me = ThePlayerList->getLocalPlayer();
	for (const CommandButton *b = TheControlBar->getCommandButtons(); b; b = b->getNext())
	{
		const UATipRows rows = UATip_ofButton(b, me);
		if (rows.empty())
			continue;
		fprintf(stderr, "[TIP] %s", b->getName().str());
		for (const UATipRow& row : rows)
			fprintf(stderr, " | %s %s", UATip_utf8(row.label).c_str(), UATip_utf8(row.value).c_str());
		fprintf(stderr, "\n");
	}
}
