// UA build, Rubizh map: the order of an army in the shop, see UAOrders.h.
// Game logic: runs the same way on every computer. The panel is in UAHud.cpp.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerTemplate.h"
#include "Common/SpecialPower.h"
#include "GameClient/ControlBar.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UAOrders.h"
#include "GameLogic/UAShop.h"
#include "GameLogic/UASorties.h"
#include "GameLogic/UAStrong.h"
#include "GameLogic/UATrophy.h"
#include "GameLogic/UABridgeHoles.h"

namespace
{
	/// names stand under a picture, 14 letters at most
	struct Order { const char *army, *power, *building, *picture; const wchar_t *ua, *en, *uaWords, *enWords; };
	const Order ORDERS[UAORDER_KINDS] =
	{
		{ "GLAToxinGeneral", "UA_OrderTrophy", "KN_CommandCenter", "SW_IcoTrophy", L"\u0422\u0440\u0430\u043a\u0442\u043e\u0440", L"Tractor",
			L"\u0422\u0440\u0430\u043a\u0442\u043e\u0440 \u043f\u0440\u0438\u0442\u044f\u0433\u043d\u0435 \u043f\u0456\u0434\u0431\u0438\u0442\u0443 \u0432\u043e\u0440\u043e\u0436\u0443 \u043c\u0430\u0448\u0438\u043d\u0443 \u043d\u0430 \u0432\u0430\u0448\u0443 \u0431\u0430\u0437\u0443, \u0456 \u0432\u043e\u043d\u0430 \u0441\u0442\u0430\u043d\u0435 \u0432\u0430\u0448\u043e\u044e. \u0412\u043a\u0430\u0436\u0456\u0442\u044c \u043c\u0456\u0441\u0446\u0435 \u0437 \u043d\u0430\u043f\u0438\u0441\u043e\u043c \u00ab\u0422\u0440\u043e\u0444\u0435\u0439\u00bb. \u0414\u043e\u0440\u043e\u0433\u043e\u044e \u0457\u0445 \u043c\u043e\u0436\u0443\u0442\u044c \u0437\u043d\u0438\u0449\u0438\u0442\u0438.",
			L"A tractor tows a knocked out enemy vehicle to your base, and it becomes yours. Point at the word \"Trophy\". Both can be destroyed on the way." },
		{ "ChinaTankGeneral", "RF_OrderGlide", "RU_Airfield", "SW_IcoGlide", L"\u041a\u0410\u0411\u0438 \u0437 \u0421\u0443-34", L"Glide bombs",
			L"\u0421\u0443-34 \u0437\u0434\u0430\u043b\u0435\u043a\u0443 \u0441\u043a\u0438\u0434\u0430\u0454 \u0442\u0440\u0438 \u0432\u0430\u0436\u043a\u0456 \u041a\u0410\u0411\u0438. \u041d\u0438\u0449\u0438\u0442\u044c \u043e\u043a\u043e\u043f\u0438, \u0433\u0430\u0440\u043c\u0430\u0442\u0438 \u0439 \u0431\u0443\u0434\u0456\u0432\u043b\u0456. \u042f\u043a\u0449\u043e \u043b\u0456\u0442\u0430\u043a \u0437\u0456\u0431\u02bc\u044e\u0442\u044c \u0440\u0430\u043d\u0456\u0448\u0435, \u0431\u043e\u043c\u0431 \u043d\u0435 \u0431\u0443\u0434\u0435.",
			L"A Su-34 drops three heavy bombs from afar. Destroys trenches, guns and buildings. Shot down before that, it drops none." },
		{ "America", "AM_OrderDragon", "AmericaAirfield", "SW_IcoDragon", L"\u0420\u0430\u043a\u0435\u0442\u0438 \u0437 C-17", L"C-17 missiles",
			L"\u041b\u0456\u0442\u0430\u043a \u0441\u043a\u0438\u0434\u0430\u0454 6 \u043a\u0440\u0438\u043b\u0430\u0442\u0438\u0445 \u0440\u0430\u043a\u0435\u0442, \u043a\u043e\u0436\u043d\u0430 \u043b\u0435\u0442\u0438\u0442\u044c \u0443 \u043d\u0430\u0439\u0434\u043e\u0440\u043e\u0436\u0447\u0443 \u0446\u0456\u043b\u044c \u0443 \u043a\u043e\u043b\u0456. \u042f\u043a\u0449\u043e \u0439\u043e\u0433\u043e \u0437\u0456\u0431\u02bc\u044e\u0442\u044c \u0440\u0430\u043d\u0456\u0448\u0435, \u0440\u0430\u043a\u0435\u0442 \u043d\u0435 \u0431\u0443\u0434\u0435.",
			L"A plane drops 6 cruise missiles, each goes for the most valuable target in the circle. Shot down before that, it drops none." },
		{ "ChinaNukeGeneral", "KP_OrderRubbish", "NorthKorea_CommandCenter", "SW_IcoRubbish", L"\u0421\u043c\u0456\u0442\u0442\u0454\u0432\u0456 \u043a\u0443\u043b\u0456", L"Balloons",
			L"8 \u043a\u0443\u043b\u044c \u043f\u043b\u0438\u0432\u0443\u0442\u044c \u0434\u043e \u0432\u043e\u0440\u043e\u0436\u0438\u0445 \u0431\u0443\u0434\u0456\u0432\u0435\u043b\u044c \u0443 \u043a\u043e\u043b\u0456. \u041a\u0443\u0434\u0438 \u0432\u043f\u0430\u0434\u0435 \u043c\u0456\u0448\u043e\u043a \u0437\u0456 \u0441\u043c\u0456\u0442\u0442\u044f\u043c, \u0442\u0430 \u0431\u0443\u0434\u0456\u0432\u043b\u044f \u0441\u0442\u043e\u0457\u0442\u044c 20 \u0441\u0435\u043a\u0443\u043d\u0434.",
			L"8 balloons drift to enemy buildings in the circle. A building hit by a sack of rubbish stands still for 20 seconds." },
		{ "AmericaAirForceGeneral", "NT_OrderWall", "AirF_AmericaCommandCenter", "SW_IcoWall", L"\u0421\u0442\u0456\u043d\u0430 \u0434\u0440\u043e\u043d\u0456\u0432", L"Drone wall",
			L"8 \u043f\u0435\u0440\u0435\u0445\u043e\u043f\u043b\u044e\u0432\u0430\u0447\u0456\u0432 90 \u0441\u0435\u043a\u0443\u043d\u0434 \u0441\u0442\u043e\u044f\u0442\u044c \u0443 \u0440\u044f\u0434, \u043a\u043e\u0436\u0435\u043d \u0437\u0431\u0438\u0432\u0430\u0454 \u043e\u0434\u0438\u043d \u0432\u043e\u0440\u043e\u0436\u0438\u0439 \u0434\u0440\u043e\u043d. \u041b\u0456\u0442\u0430\u043a\u0456\u0432 \u0456 \u0440\u0430\u043a\u0435\u0442 \u043d\u0435 \u0441\u043f\u0438\u043d\u044f\u044e\u0442\u044c.",
			L"8 interceptors hang in a row for 90 seconds, each rams one enemy drone. They do not stop planes or missiles." },
	};

	const Order& orderOf( Int good ) { return ORDERS[good - UAORDER_FIRST]; }

	/// the power of the building that can start first; one that works wins over one that is switched off
	SpecialPowerModuleInterface *readiest( const Player *player, Int good, Bool *works )
	{
		SpecialPowerModuleInterface *best = nullptr;
		*works = FALSE;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getControllingPlayer() != player || !obj->isKindOf(KINDOF_STRUCTURE) || obj->isEffectivelyDead() || obj->isDestroyed()
				|| obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || obj->testStatus(OBJECT_STATUS_SOLD))
				continue;
			for (BehaviorModule **m = obj->getBehaviorModules(); *m; ++m)
			{
				SpecialPowerModuleInterface *power = (*m)->getSpecialPower();
				if (!power || !power->getSpecialPowerTemplate() || power->getSpecialPowerTemplate()->getName() != orderOf(good).power)
					continue;
				const Bool on = !obj->isDisabled() && !UAStrong_hushed(obj);
				if (!best || (on && !*works) || (on == *works && power->getReadyFrame() < best->getReadyFrame()))
				{
					best = power;
					*works = on;
				}
			}
		}
		return best;
	}
}

Int UAOrder_of( const Player *player )
{
	for (Int i = 0; player && player->getPlayerTemplate() && i < UAORDER_KINDS; ++i)
		if (player->getPlayerTemplate()->getSide().compareNoCase(ORDERS[i].army) == 0 && UAOrder_power(UAORDER_FIRST + i))
			return UAORDER_FIRST + i;
	return -1;
}

UAShopState UAOrder_state( const Player *player, Int good, Int *framesLeft )
{
	if (UAOrder_of(player) != good)
		return UASHOP_NOTHING;
	Bool works = FALSE;
	const SpecialPowerModuleInterface *power = readiest(player, good, &works);
	if (!power)
		return UASHOP_BUILDING;
	if (!works)
		return UASHOP_BUSY;
	if (!power->isReady())
	{
		if (framesLeft)
			*framesLeft = max(1, (Int)(power->getReadyFrame() - TheGameLogic->getFrame()));
		return UASHOP_WAIT;
	}
	return (Int)player->getMoney()->countMoney() >= UAOrder_price(good) ? UASHOP_FOR_SALE : UASHOP_POOR;
}

/// UASorties_launched and UATrophy_launched take the money; they also say why nothing starts, and the order stays ready then
void UAOrder_give( Player *player, Int good, const Coord3D& where )
{
	const UAShopState state = UAOrder_state(player, good, nullptr);
	if (UASelfTest_on())
		fprintf(stderr, "[SHOP] player %d gives %s at %.0f %.0f, state %d, frame %u\n", player->getPlayerIndex(), orderOf(good).power, where.x, where.y, (Int)state, TheGameLogic->getFrame());
	if (state != UASHOP_FOR_SALE && state != UASHOP_POOR)
		return;
	Bool works = FALSE;
	Coord3D at = where;
	at.z = UABridge_top(at.x, at.y);
	readiest(player, good, &works)->doSpecialPowerAtLocation(&at, INVALID_ANGLE, COMMAND_FIRED_BY_SCRIPT);
}

Int UAOrder_price( Int good )
{
	const SpecialPowerTemplate *power = UAOrder_power(good);
	return power ? max(UASorties_price(power), UATrophy_price(power)) : 0;
}

Real UAOrder_radius( Int good )
{
	const SpecialPowerTemplate *power = UAOrder_power(good);
	return power ? power->getRadiusCursorRadius() : 0.0f;
}

const SpecialPowerTemplate *UAOrder_power( Int good ) { return UAOrder_is(good) && TheSpecialPowerStore ? TheSpecialPowerStore->findSpecialPowerTemplate(orderOf(good).power) : nullptr; }
const char *UAOrder_picture( Int good ) { return orderOf(good).picture; }
const char *UAOrder_building( Int good ) { return orderOf(good).building; }
UnicodeString UAOrder_name( Int good ) { return UnicodeString(UA_T(orderOf(good).ua, orderOf(good).en)); }
UnicodeString UAOrder_words( Int good ) { return UnicodeString(UA_T(orderOf(good).uaWords, orderOf(good).enWords)); }
