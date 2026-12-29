// UA build, Rubizh map: levels of the armies, see UALevels.h. What the cards do is in UACards.cpp.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/Science.h"
#include "Common/ThingTemplate.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/UACards.h"
#include "GameLogic/UACoalition.h"
#include "GameLogic/UAExp.h"
#include "GameLogic/UALevels.h"

namespace
{
	const UnsignedInt SECOND = LOGICFRAMES_PER_SECOND;
	const UnsignedInt FIRST_CHOICE = 60 * SECOND;						///< before that a newcomer still looks for the barracks
	const Int NEEDS[UALEVELS_CROWN] = { 0, 300, 1500, 3500, 7000 };	///< about minutes 4, 9, 14, 20 (tools/levels/EXPERIENCE.md)
	const char *const SWITCH = "UA_Levels";									///< a science of the rules

	const char *const ARMIES[UALEVELS_ALL / UALEVELS_CARDS] =
	{
		"GLAToxinGeneral", "America", "AmericaAirForceGeneral", "AmericaSuperWeaponGeneral",		// Ukraine, USA, NATO, Israel
		"ChinaTankGeneral", "China", "GLADemolitionGeneral", "ChinaNukeGeneral",								// Russia, China, Iran, North Korea
	};

	struct Words { const char *picture; const wchar_t *name[2], *text[2], *second[2], *third[2]; };
	const Words WORDS[UALEVELS_ALL] =
	{
		{ "UA_CardCounter", { L"\u041a\u043e\u043d\u0442\u0440\u0431\u0430\u0442\u0430\u0440\u0435\u044f", L"Counter-battery" }, { L"\u0421\u043d\u0430\u0440\u044f\u0434\u0438 \u0441\u0430\u043c\u0456 \u043b\u0435\u0442\u044f\u0442\u044c \u0443 \u0432\u043e\u0440\u043e\u0436\u0456 \u0433\u0430\u0440\u043c\u0430\u0442\u0438 \u0439 \u043f\u0443\u0441\u043a\u043e\u0432\u0456, \u0449\u043e \u0441\u0442\u043e\u044f\u0442\u044c \u0443 \u043a\u043e\u043b\u0456.", L"Shells find the enemy guns and launchers standing in the circle by themselves." }, { L"\u0431\u0456\u043b\u044c\u0448\u0435 \u0441\u043d\u0430\u0440\u044f\u0434\u0456\u0432", L"more shells" }, { L"\u0449\u0435 \u0431\u0456\u043b\u044c\u0448\u0435 \u0441\u043d\u0430\u0440\u044f\u0434\u0456\u0432", L"even more shells" } },
		{ "UA_CardGarrison", { L"\u0422\u0435\u0440\u043e\u0431\u043e\u0440\u043e\u043d\u0430", L"Territorial defence" }, { L"\u0414\u043e \u0432\u0430\u0448\u043e\u0433\u043e \u043e\u043a\u043e\u043f\u0443 \u043e\u0434\u0440\u0430\u0437\u0443 \u0441\u0442\u0430\u0454 \u0437\u0430\u0433\u0456\u043d \u0456\u0437 \u043a\u0443\u043b\u0435\u043c\u0435\u0442\u0430\u043c\u0438 \u0439 Javelin.", L"A squad with machine guns and Javelins takes up your trench at once." }, { L"\u0431\u0456\u043b\u044c\u0448\u0438\u0439 \u0437\u0430\u0433\u0456\u043d", L"a larger squad" }, { L"\u0449\u0435 \u0439 \u043c\u0456\u043d\u043e\u043c\u0435\u0442", L"a mortar too" } },
		{ "UA_CardInformer", { L"\u0454\u0412\u043e\u0440\u043e\u0433", L"Informer" }, { L"\u041b\u044e\u0434\u0438 \u043f\u043e\u0432\u0456\u0434\u043e\u043c\u043b\u044f\u044e\u0442\u044c, \u0434\u0435 \u0432\u043e\u0440\u043e\u0433: \u043d\u0430 \u043a\u0430\u0440\u0442\u0456 \u0432\u0438\u0434\u043d\u043e \u0439\u043e\u0433\u043e \u0433\u0430\u0440\u043c\u0430\u0442\u0438 \u0439 \u041f\u041f\u041e.", L"People report where the enemy is: the map shows its guns and air defence." }, { L"\u0432\u0438\u0434\u043d\u043e \u0434\u043e\u0432\u0448\u0435", L"visible for longer" }, { L"\u0432\u0438\u0434\u043d\u043e \u0432\u0441\u044e \u0442\u0435\u0445\u043d\u0456\u043a\u0443", L"all vehicles are visible" } },
		{ "UA_CardWarthog", { L"\u0428\u0442\u0443\u0440\u043c\u043e\u0432\u0438\u043a A-10", L"A-10 attack plane" }, { L"\u041b\u0456\u0442\u0430\u043a \u0431\u02bc\u0454 \u0437 \u0433\u0430\u0440\u043c\u0430\u0442\u0438 \u0439 \u0440\u0430\u043a\u0435\u0442\u0430\u043c\u0438 \u0432\u0437\u0434\u043e\u0432\u0436 \u0434\u043e\u0440\u043e\u0433\u0438. \u041d\u0430\u0439\u043a\u0440\u0430\u0449\u0435 \u043f\u0440\u043e\u0442\u0438 \u043a\u043e\u043b\u043e\u043d\u0438 \u043c\u0430\u0448\u0438\u043d.", L"The plane strafes the road with its gun and rockets. Best against a column of vehicles." }, { L"\u0434\u0432\u0430 \u043b\u0456\u0442\u0430\u043a\u0438", L"two planes" }, { L"\u0442\u0440\u0438 \u043b\u0456\u0442\u0430\u043a\u0438", L"three planes" } },
		{ "UA_CardGunship", { L"\u0413\u0430\u043d\u0448\u0438\u043f AC-130", L"AC-130 gunship" }, { L"\u041b\u0456\u0442\u0430\u043a \u043a\u0440\u0443\u0436\u043b\u044f\u0454 \u043d\u0430\u0434 \u0431\u043e\u0454\u043c \u0456 \u0431\u02bc\u0454 \u043f\u043e \u0432\u043e\u0440\u043e\u0433\u0430\u0445 \u0443\u043d\u0438\u0437\u0443. \u041e\u0434\u043d\u0430 \u0437\u0435\u043d\u0456\u0442\u043a\u0430 \u0439\u043e\u0433\u043e \u0437\u0431\u0438\u0432\u0430\u0454.", L"The aircraft circles over the fight and fires at enemies below. One air defence gun brings it down." }, { L"\u043a\u0440\u0443\u0436\u043b\u044f\u0454 \u0434\u043e\u0432\u0448\u0435", L"circles for longer" }, { L"\u043c\u0456\u0446\u043d\u0456\u0448\u0438\u0439 \u043b\u0456\u0442\u0430\u043a", L"a tougher aircraft" } },
		{ "UA_CardLeaflets", { L"\u041b\u0438\u0441\u0442\u0456\u0432\u043a\u0438", L"Leaflets" }, { L"\u0412\u043e\u0440\u043e\u0436\u0430 \u043f\u0456\u0445\u043e\u0442\u0430 \u0432 \u043a\u043e\u043b\u0456 \u043a\u0438\u0434\u0430\u0454 \u0437\u0431\u0440\u043e\u044e \u0439 \u043d\u0430 \u044f\u043a\u0438\u0439\u0441\u044c \u0447\u0430\u0441 \u043f\u0435\u0440\u0435\u0441\u0442\u0430\u0454 \u0432\u043e\u044e\u0432\u0430\u0442\u0438.", L"Enemy infantry in the circle lays down its arms and stops fighting for a while." }, { L"\u0434\u0432\u0430 \u043b\u0456\u0442\u0430\u043a\u0438, \u0448\u0438\u0440\u0448\u0435 \u043a\u043e\u043b\u043e", L"two planes, a wider circle" }, { L"\u0442\u0440\u0438 \u043b\u0456\u0442\u0430\u043a\u0438", L"three planes" } },
		{ "UA_CardBrimstone", { L"Brimstone", L"Brimstone" }, { L"\u0414\u0432\u0456 \u0440\u0430\u043a\u0435\u0442\u0438 \u043d\u0430\u0437\u0434\u043e\u0433\u0430\u043d\u044f\u044e\u0442\u044c \u0432\u043e\u0440\u043e\u0436\u0456 \u043c\u0430\u0448\u0438\u043d\u0438 \u0432 \u043a\u043e\u043b\u0456, \u043d\u0430\u0432\u0456\u0442\u044c \u044f\u043a\u0449\u043e \u0442\u0456 \u0442\u0456\u043a\u0430\u044e\u0442\u044c.", L"Two missiles catch enemy vehicles in the circle even if they drive away." }, { L"\u0442\u0440\u0438 \u0440\u0430\u043a\u0435\u0442\u0438", L"three missiles" }, { L"\u0447\u043e\u0442\u0438\u0440\u0438 \u0440\u0430\u043a\u0435\u0442\u0438", L"four missiles" } },
		{ "UA_CardAllies", { L"\u0421\u0442\u0430\u0442\u0442\u044f 5", L"Article 5" }, { L"\u0421\u043e\u044e\u0437\u043d\u0438\u043a\u0438 \u0441\u043a\u0438\u0434\u0430\u044e\u0442\u044c \u043d\u0430 \u0434\u043e\u043f\u043e\u043c\u043e\u0433\u0443 \u0437\u0430\u0433\u0456\u043d \u043f\u0456\u0445\u043e\u0442\u0438 \u0437 \u0440\u0430\u043a\u0435\u0442\u0430\u043c\u0438.", L"Allies drop a squad with missiles to help you." }, { L"\u0449\u0435 \u0439 \u0434\u0432\u0456 \u043c\u0430\u0448\u0438\u043d\u0438", L"two vehicles too" }, { L"\u0431\u0456\u043b\u044c\u0448\u0438\u0439 \u0437\u0430\u0433\u0456\u043d", L"a larger squad" } },
		{ "UA_CardAwacs", { L"AWACS", L"AWACS" }, { L"\u041b\u0456\u0442\u0430\u043a-\u0440\u0430\u0434\u0430\u0440 \u043a\u0440\u0443\u0436\u043b\u044f\u0454 \u043d\u0430\u0434 \u043a\u043e\u043b\u043e\u043c, \u0456 \u0440\u0430\u043a\u0435\u0442\u0438 \u0437\u0431\u0438\u0432\u0430\u044e\u0442\u044c \u0442\u0430\u043c \u0443\u0441\u0435 \u0432\u043e\u0440\u043e\u0436\u0435, \u0449\u043e \u043b\u0435\u0442\u0438\u0442\u044c.", L"A radar plane circles, and missiles bring down everything hostile that flies there." }, { L"\u043b\u0456\u0442\u0430\u0454 \u0434\u043e\u0432\u0448\u0435", L"stays longer" }, { L"\u0440\u0430\u043a\u0435\u0442\u0438 \u0447\u0430\u0441\u0442\u0456\u0448\u0435", L"missiles more often" } },
		{ "UA_CardStealth", { L"\u041d\u0435\u0432\u0438\u0434\u0438\u043c\u0438\u0439 \u0443\u0434\u0430\u0440", L"Unseen strike" }, { L"F-35 \u0441\u043a\u0438\u0434\u0430\u0454 \u0432\u0430\u0436\u043a\u0443 \u0431\u043e\u043c\u0431\u0443 \u043d\u0430 \u043e\u0434\u043d\u0443 \u0431\u0443\u0434\u0456\u0432\u043b\u044e. \u041f\u041f\u041e \u0439\u043e\u0433\u043e \u043d\u0435 \u0431\u0430\u0447\u0438\u0442\u044c.", L"An F-35 drops a heavy bomb on one building. Air defence does not see it." }, { L"\u0434\u0432\u0430 \u043b\u0456\u0442\u0430\u043a\u0438", L"two planes" }, { L"\u0442\u0440\u0438 \u043b\u0456\u0442\u0430\u043a\u0438", L"three planes" } },
		{ "UA_CardReserve", { L"\u0420\u0435\u0437\u0435\u0440\u0432\u0456\u0441\u0442\u0438", L"Reservists" }, { L"\u041d\u0430\u0439\u0434\u043e\u0440\u043e\u0436\u0447\u0430 \u043c\u0430\u0448\u0438\u043d\u0430, \u0432\u0442\u0440\u0430\u0447\u0435\u043d\u0430 \u0437\u0430 \u043e\u0441\u0442\u0430\u043d\u043d\u044e \u0445\u0432\u0438\u043b\u0438\u043d\u0443, \u043f\u043e\u0432\u0435\u0440\u0442\u0430\u0454\u0442\u044c\u0441\u044f \u043d\u0430 \u0431\u0430\u0437\u0443.", L"The dearest vehicle you lost in the last minute is back at the base." }, { L"\u0434\u0432\u0456 \u043c\u0430\u0448\u0438\u043d\u0438", L"two vehicles" }, { L"\u0442\u0440\u0438 \u043c\u0430\u0448\u0438\u043d\u0438", L"three vehicles" } },
		{ "UA_CardOrder", { L"\u0424\u0430\u043b\u044c\u0448\u0438\u0432\u0438\u0439 \u043d\u0430\u043a\u0430\u0437", L"False order" }, { L"\u0412\u043e\u0440\u043e\u0436\u0456 \u043c\u0430\u0448\u0438\u043d\u0438 \u0432 \u043a\u043e\u043b\u0456 \u0447\u043e\u0442\u0438\u0440\u0438 \u0441\u0435\u043a\u0443\u043d\u0434\u0438 \u0457\u0434\u0443\u0442\u044c \u043d\u0430\u0437\u0430\u0434, \u0434\u043e \u0441\u0432\u043e\u0454\u0457 \u0431\u0430\u0437\u0438.", L"Enemy vehicles in the circle drive back towards their base for four seconds." }, { L"\u0448\u0438\u0440\u0448\u0435 \u043a\u043e\u043b\u043e", L"a wider circle" }, { L"\u0449\u0435 \u0448\u0438\u0440\u0448\u0435 \u043a\u043e\u043b\u043e", L"an even wider circle" } },
		{ "UA_CardRockets", { L"\u041d\u0430\u043b\u0456\u0442 \u0421\u0443-25", L"Su-25 raid" }, { L"\u041b\u0456\u0442\u0430\u043a \u0437\u0430\u0441\u0438\u043f\u0430\u0454 \u043c\u0456\u0441\u0446\u0435 \u0440\u0430\u043a\u0435\u0442\u0430\u043c\u0438. \u041d\u0430\u0439\u043a\u0440\u0430\u0449\u0435 \u043f\u0440\u043e\u0442\u0438 \u043f\u0456\u0445\u043e\u0442\u0438.", L"A plane covers the place with rockets. Best against infantry." }, { L"\u0434\u0432\u0430 \u043b\u0456\u0442\u0430\u043a\u0438", L"two planes" }, { L"\u0442\u0440\u0438 \u043b\u0456\u0442\u0430\u043a\u0438", L"three planes" } },
		{ "UA_CardBmd", { L"\u0411\u041c\u0414 \u0437 \u043f\u0430\u0440\u0430\u0448\u0443\u0442\u043e\u043c", L"BMD by parachute" }, { L"\u041b\u0456\u0442\u0430\u043a \u0441\u043a\u0438\u0434\u0430\u0454 \u0431\u043e\u0439\u043e\u0432\u0443 \u043c\u0430\u0448\u0438\u043d\u0443 \u0434\u0435\u0441\u0430\u043d\u0442\u0443 \u043f\u0440\u043e\u0441\u0442\u043e \u0432 \u0431\u0456\u0439.", L"A plane drops an airborne fighting vehicle right into the battle." }, { L"\u0434\u0432\u0456 \u043c\u0430\u0448\u0438\u043d\u0438", L"two vehicles" }, { L"\u0447\u043e\u0442\u0438\u0440\u0438 \u043c\u0430\u0448\u0438\u043d\u0438", L"four vehicles" } },
		{ "UA_CardCable", { L"\u041e\u0431\u0440\u0438\u0432 \u0437\u0432\u02bc\u044f\u0437\u043a\u0443", L"Cut line" }, { L"\u0412\u043e\u0440\u043e\u0433\u0438 \u043f\u0456\u0432 \u0445\u0432\u0438\u043b\u0438\u043d\u0438 \u043d\u0435 \u0431\u0430\u0447\u0430\u0442\u044c \u0432\u0430\u0448\u0438\u0445 \u0432\u0456\u0439\u0441\u044c\u043a \u043d\u0430 \u043c\u0456\u043d\u0456\u043a\u0430\u0440\u0442\u0456.", L"For half a minute the enemies do not see your troops on the minimap." }, { L"\u0434\u0456\u0454 \u0434\u043e\u0432\u0448\u0435", L"lasts longer" }, { L"\u0432\u0456\u0439\u0441\u044c\u043a \u0441\u043e\u044e\u0437\u043d\u0438\u043a\u0456\u0432 \u0442\u0435\u0436", L"troops of your allies too" } },
		{ "UA_CardCarpet", { L"\u041d\u0430\u043b\u0456\u0442 H-6K", L"H-6K raid" }, { L"\u0411\u043e\u043c\u0431\u0430\u0440\u0434\u0443\u0432\u0430\u043b\u044c\u043d\u0438\u043a \u043a\u043b\u0430\u0434\u0435 \u0432\u0430\u0436\u043a\u0456 \u0431\u043e\u043c\u0431\u0438 \u0434\u043e\u0432\u0433\u043e\u044e \u0441\u043c\u0443\u0433\u043e\u044e. \u041d\u0430\u0439\u043a\u0440\u0430\u0449\u0435 \u043f\u0440\u043e\u0442\u0438 \u0431\u0443\u0434\u0456\u0432\u0435\u043b\u044c.", L"The bomber lays heavy bombs in a long strip. Best against buildings." }, { L"\u0434\u0432\u0430 \u043b\u0456\u0442\u0430\u043a\u0438", L"two planes" }, { L"\u0442\u0440\u0438 \u043b\u0456\u0442\u0430\u043a\u0438", L"three planes" } },
		{ "UA_CardDrum", { L"\u0428\u0432\u0438\u0434\u043a\u0430 \u043a\u043e\u043b\u043e\u043d\u0430", L"Fast column" }, { L"\u0412\u0430\u0448\u0456 \u043c\u0430\u0448\u0438\u043d\u0438 \u0432 \u043a\u043e\u043b\u0456 \u043f\u0456\u0432 \u0445\u0432\u0438\u043b\u0438\u043d\u0438 \u0457\u0434\u0443\u0442\u044c \u0437\u043d\u0430\u0447\u043d\u043e \u0448\u0432\u0438\u0434\u0448\u0435.", L"Your vehicles in the circle drive much faster for half a minute." }, { L"\u0448\u0438\u0440\u0448\u0435 \u043a\u043e\u043b\u043e", L"a wider circle" }, { L"\u0434\u0456\u0454 \u0434\u043e\u0432\u0448\u0435", L"lasts longer" } },
		{ "UA_CardWall", { L"\u0421\u0442\u0456\u043d\u0430", L"Wall" }, { L"\u041f\u043e\u043f\u0435\u0440\u0435\u043a \u0434\u043e\u0440\u043e\u0433\u0438 \u0432\u0438\u0440\u043e\u0441\u0442\u0430\u0454 \u0431\u0435\u0442\u043e\u043d\u043d\u0430 \u0441\u0442\u0456\u043d\u0430. \u0407\u0457 \u0442\u0440\u0435\u0431\u0430 \u0440\u043e\u0437\u0431\u0438\u0442\u0438 \u0430\u0431\u043e \u043e\u0431\u02bc\u0457\u0445\u0430\u0442\u0438.", L"A concrete wall rises across the road. It has to be broken or driven round." }, { L"\u0434\u043e\u0432\u0448\u0430 \u0441\u0442\u0456\u043d\u0430", L"a longer wall" }, { L"\u043c\u0456\u0446\u043d\u0456\u0448\u0430 \u0441\u0442\u0456\u043d\u0430", L"a tougher wall" } },
		{ "UA_CardFateh", { L"\u0424\u0430\u0442\u0435\u0445", L"Fateh" }, { L"\u0420\u0430\u043a\u0435\u0442\u0430 \u043f\u0430\u0434\u0430\u0454 \u043c\u0430\u0439\u0436\u0435 \u043e\u0434\u0440\u0430\u0437\u0443: \u043d\u0430 \u0432\u0442\u0435\u0447\u0443 \u0454 \u0434\u0432\u0456 \u0441\u0435\u043a\u0443\u043d\u0434\u0438.", L"The missile lands almost at once: there are two seconds to get away." }, { L"\u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0438\u0439 \u0432\u0438\u0431\u0443\u0445", L"a stronger blast" }, { L"\u0434\u0432\u0456 \u0440\u0430\u043a\u0435\u0442\u0438", L"two missiles" } },
		{ "UA_CardHatch", { L"\u0417\u0430\u0433\u043e\u043d\u0438 \u043f\u0440\u043e\u043a\u0441\u0456", L"Proxies" }, { L"\u0423 \u0432\u0438\u0431\u0440\u0430\u043d\u043e\u043c\u0443 \u043c\u0456\u0441\u0446\u0456 \u0437-\u043f\u0456\u0434 \u0437\u0435\u043c\u043b\u0456 \u0432\u0438\u0445\u043e\u0434\u0438\u0442\u044c \u0437\u0430\u0433\u0456\u043d \u0456\u0437 \u0433\u0440\u0430\u043d\u0430\u0442\u043e\u043c\u0435\u0442\u0430\u043c\u0438.", L"A squad with rocket launchers comes out of the ground where you choose." }, { L"\u0431\u0456\u043b\u044c\u0448\u0438\u0439 \u0437\u0430\u0433\u0456\u043d", L"a larger squad" }, { L"\u0449\u0435 \u0431\u0456\u043b\u044c\u0448\u0438\u0439 \u0437\u0430\u0433\u0456\u043d", L"an even larger squad" } },
		{ "UA_CardMagnet", { L"\u0427\u0443\u0436\u0456 \u0434\u0440\u043e\u043d\u0438", L"Their drones" }, { L"\u0412\u043e\u0440\u043e\u0436\u0456 \u0434\u0440\u043e\u043d\u0438 \u0432 \u043a\u043e\u043b\u0456 \u043f\u0435\u0440\u0435\u0445\u043e\u0434\u044f\u0442\u044c \u0434\u043e \u0432\u0430\u0441.", L"Enemy drones in the circle change to your side." }, { L"\u0448\u0438\u0440\u0448\u0435 \u043a\u043e\u043b\u043e", L"a wider circle" }, { L"\u0449\u0435 \u0439 \u043d\u0430\u0437\u0435\u043c\u043d\u0456 \u0440\u043e\u0431\u043e\u0442\u0438", L"ground robots too" } },
		{ "UA_CardBarrage", { L"\u0412\u043e\u0433\u043d\u044f\u043d\u0438\u0439 \u0432\u0430\u043b", L"Creeping barrage" }, { L"\u0421\u043d\u0430\u0440\u044f\u0434\u0438 \u0439\u0434\u0443\u0442\u044c \u0443\u043f\u0435\u0440\u0435\u0434 \u0441\u043c\u0443\u0433\u0430 \u0437\u0430 \u0441\u043c\u0443\u0433\u043e\u044e. \u041d\u0430\u0441\u0442\u0443\u043f\u0430\u0439\u0442\u0435 \u043f\u0440\u043e\u0441\u0442\u043e \u0437\u0430 \u043d\u0438\u043c\u0438.", L"Shells walk forward strip by strip. Attack right behind them." }, { L"\u0434\u043e\u0432\u0448\u0438\u0439 \u0432\u0430\u043b", L"a longer barrage" }, { L"\u0433\u0443\u0441\u0442\u0456\u0448\u0438\u0439 \u0432\u043e\u0433\u043e\u043d\u044c", L"denser fire" } },
		{ "UA_CardBiplane", { L"\u0422\u0438\u0445\u0438\u0439 \u0410\u043d-2", L"Silent An-2" }, { L"\u0421\u0442\u0430\u0440\u0438\u0439 \u0431\u0456\u043f\u043b\u0430\u043d \u0442\u0438\u0445\u043e \u0441\u043a\u0438\u0434\u0430\u0454 \u0437\u0430\u0433\u0456\u043d. \u041f\u041f\u041e \u0439\u043e\u0433\u043e \u043d\u0435 \u0431\u0430\u0447\u0438\u0442\u044c.", L"An old biplane drops a squad in silence. Air defence does not see it." }, { L"\u0434\u0432\u0430 \u0431\u0456\u043f\u043b\u0430\u043d\u0438", L"two biplanes" }, { L"\u0442\u0440\u0438 \u0431\u0456\u043f\u043b\u0430\u043d\u0438", L"three biplanes" } },
		{ "UA_CardQuake", { L"\u041f\u0456\u0434\u0437\u0435\u043c\u043d\u0438\u0439 \u0432\u0438\u0431\u0443\u0445", L"Underground blast" }, { L"\u0417\u0435\u043c\u043b\u044f \u0437\u0434\u0440\u0438\u0433\u0430\u0454\u0442\u044c\u0441\u044f: \u0432\u043e\u0440\u043e\u0436\u0456 \u043c\u0430\u0448\u0438\u043d\u0438 \u0432 \u043a\u043e\u043b\u0456 \u043a\u0456\u043b\u044c\u043a\u0430 \u0441\u0435\u043a\u0443\u043d\u0434 \u0441\u0442\u043e\u044f\u0442\u044c.", L"The ground shakes: enemy vehicles in the circle stand still for a few seconds." }, { L"\u0448\u0438\u0440\u0448\u0435 \u043a\u043e\u043b\u043e", L"a wider circle" }, { L"\u0441\u0442\u043e\u044f\u0442\u044c \u0434\u043e\u0432\u0448\u0435", L"they stand for longer" } },
	};

	struct State { Int grade[UALEVELS_CARDS]; UnsignedInt ready[UALEVELS_CARDS]; Int level; };
	State s_state[MAX_PLAYER_COUNT] = {};
	Bool s_on = FALSE;

	const wchar_t *said( const wchar_t *const both[2] ) { return UA_T(both[0], both[1]); }

	Int armyOf( const Player *player )
	{
		if (player && player->getPlayerTemplate())
			for (Int i = 0; i < (Int)ARRAY_SIZE(ARMIES); ++i)
				if (player->getPlayerTemplate()->getSide().compareNoCase(ARMIES[i]) == 0)
					return i;
		return -1;
	}

	Bool owns( const Player *player, Int card ) { return UALevels_on() && card >= 0 && card < UALEVELS_ALL && armyOf(player) == card / UALEVELS_CARDS; }

	/// a saved game keeps the flags of the scripts, so the cards are written there
	AsciiString flagName( Int player, Int place, Int grade )
	{
		AsciiString name;
		name.format("UACard%d_%d_%d", player, place, grade);
		return name;
	}

	void take( Player *player, Int card )
	{
		if (!owns(player, card) || UALevels_free(player) <= 0)
			return;
		const Int index = player->getPlayerIndex(), place = card % UALEVELS_CARDS;
		Int& grade = s_state[index].grade[place];
		if (grade >= UALEVELS_GRADES)
			return;
		++grade;
		TheScriptEngine->uaSetFlag(flagName(index, place, grade), TRUE);
		if (UASelfTest_on())
			fprintf(stderr, "[LEVELS] player %d level %d takes %s grade %d, frame %u\n", index, UALevels_level(player), WORDS[card].picture, grade, TheGameLogic->getFrame());
	}

	/// everybody reads who used what: the answer to it must be possible
	void tell( const Player *player, Int card )
	{
		const Int mine = UAHud_side(ThePlayerList->getLocalPlayer());
		UnicodeString t;
		t.format(L"%ls: %ls", UACoalition_name(player).str(), UALevels_name(card).str());
		UAFeed_say(mine == 0 || mine == UAHud_side(player) ? UAFEED_GOOD : UAFEED_BAD, TRUE, t);
	}

	void use( Player *player, Int card, const Coord3D& where )
	{
		if (!owns(player, card) || UALevels_wait(player, card) != 0)
			return;
		const Int index = player->getPlayerIndex(), place = card % UALEVELS_CARDS, grade = s_state[index].grade[place];
		UnicodeString why;
		const Bool done = UACards_use(player, card, grade, where, &why);
		if (UASelfTest_on())
			fprintf(stderr, "[LEVELS] player %d uses %s grade %d at %.0f %.0f: %s, frame %u\n", index, WORDS[card].picture, grade, where.x, where.y, done ? "done" : "nothing", TheGameLogic->getFrame());
		if (done)
		{
			s_state[index].ready[place] = TheGameLogic->getFrame() + UACards_again(card);
			tell(player, card);
		}
		else if (player == ThePlayerList->getLocalPlayer() && !why.isEmpty())
			UAFeed_say(UAFEED_BAD, TRUE, why);
	}

	/// two different cards first, then the first one is made stronger; which one is the first differs from bot to bot
	void botTakes( Player *player )
	{
		const Int *grade = s_state[player->getPlayerIndex()].grade;
		const Int taken = grade[0] + grade[1] + grade[2], first = (Int)((GetGameLogicRandomSeed() / 7 + player->getPlayerIndex()) % UALEVELS_CARDS);
		const Int place = taken == 1 ? (first + 1) % UALEVELS_CARDS : first;
		take(player, armyOf(player) * UALEVELS_CARDS + place);
	}

	void botUses( Player *player )
	{
		for (Int place = 0; place < UALEVELS_CARDS; ++place)
		{
			const Int card = armyOf(player) * UALEVELS_CARDS + place;
			Coord3D where;
			where.zero();
			if (UALevels_wait(player, card) == 0 && UACards_botWants(player, card, UALevels_grade(player, card), &where))
			{
				use(player, card, where);
				return;																	// one at a time
			}
		}
	}

	void watchLevel( Player *player )
	{
		State& s = s_state[player->getPlayerIndex()];
		const Int level = player->getRankLevel();
		if (level == s.level)
			return;
		const Bool grew = s.level > 0 && level > s.level;
		s.level = level;
		if (UASelfTest_on())
			fprintf(stderr, "[LEVELS] player %d reaches level %d, frame %u\n", player->getPlayerIndex(), level, TheGameLogic->getFrame());
		if (!grew || player != ThePlayerList->getLocalPlayer())
			return;
		UnicodeString t;
		t.format(level >= UALEVELS_CROWN ? UA_T(L"\u0420\u0456\u0432\u0435\u043d\u044c %d: \u043c\u043e\u0436\u043d\u0430 \u0431\u0443\u0434\u0443\u0432\u0430\u0442\u0438 \u0441\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u044e", L"Level %d: you may build the superweapon") : UA_T(L"\u0420\u0456\u0432\u0435\u043d\u044c %d: \u043e\u0431\u0435\u0440\u0456\u0442\u044c \u043a\u0430\u0440\u0442\u043a\u0443", L"Level %d: choose a card"), level);
		UAFeed_say(UAFEED_GOOD, TRUE, t);
	}
}

//-------------------------------------------------------------------------------------------------
Bool UALevels_on() { return s_on && TheGameLogic && TheGameLogic->getFrame() > 0; }		// before the first frame the answer would come from the last match

void UALevels_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	const Bool jumped = frame != s_last + 1;		// another match or a loaded one
	s_last = frame;
	if (jumped || frame < 5)
	{
		s_on = TheScriptEngine && ThePlayerList && TheScienceStore && TheScriptEngine->getCounter("RzA6Clock") && TheScienceStore->isValidScience(TheScienceStore->getScienceFromInternalName(SWITCH));
		for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
		{
			s_state[i] = State();
			for (Int place = 0; s_on && place < UALEVELS_CARDS; ++place)
				for (Int grade = 1; grade <= UALEVELS_GRADES; ++grade)
					if (TheScriptEngine->uaGetFlag(flagName(i, place, grade)))
						s_state[i].grade[place] = grade;
		}
		for (Int i = 0; s_on && i < ThePlayerList->getPlayerCount(); ++i)
			ThePlayerList->getNthPlayer(i)->uaLevelBounds();
	}
	if (s_on)
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *p = ThePlayerList->getNthPlayer(i);
			if (!p || armyOf(p) < 0 || UAHud_side(p) == 0 || !p->isPlayerActive())
				continue;
			watchLevel(p);
			if (p->getPlayerType() != PLAYER_COMPUTER || frame % (3 * SECOND) != (UnsignedInt)(11 + 7 * i) % (3 * SECOND))
				continue;
			if (UALevels_free(p) > 0)
				botTakes(p);
			else
				botUses(p);
		}
	UAExp_logicUpdate();
	UACards_logicUpdate();
}

Int UALevels_needs( Int level, Int rules ) { return UALevels_on() && level >= 1 && level <= UALEVELS_CROWN ? NEEDS[level - 1] : rules; }

void UALevels_order( Player *player, Int good, const Coord3D& where )
{
	if (!UALevels_on() || !player || !player->isPlayerActive() || UAHud_side(player) == 0)
		return;
	if (good >= UALEVELS_USE)
		use(player, good - UALEVELS_USE, where);
	else
		take(player, good - UALEVELS_TAKE);
}

Bool UALevels_mayBuild( const Player *player, const ThingTemplate *what )
{
	if (!UALevels_on() || armyOf(player) < 0 || player->getRankLevel() >= UALEVELS_CROWN)
		return TRUE;
	return !what->isKindOf(KINDOF_FS_SUPERWEAPON) && what->getName() != "UA_Flamingo";
}

void UALevels_deed( Player *player, Int points )
{
	if (UALevels_on() && player && points > 0)
		player->addSkillPoints(points);
}

//-------------------------------------------------------------------------------------------------
Int UALevels_card( const Player *player, Int place )
{
	const Int army = UALevels_on() ? armyOf(player) : -1;
	return army < 0 || place < 0 || place >= UALEVELS_CARDS ? -1 : army * UALEVELS_CARDS + place;
}

Int UALevels_level( const Player *player ) { return player ? min((Int)player->getRankLevel(), (Int)UALEVELS_CROWN) : 1; }

Real UALevels_part( const Player *player )
{
	const Int from = player->getSkillPointsLevelDown(), need = player->getSkillPointsLevelUp() - from;
	return UALevels_level(player) >= UALEVELS_CROWN || need <= 0 ? 1.0f : max(0.0f, min(1.0f, (Real)(player->getSkillPoints() - from) / need));
}

Int UALevels_grade( const Player *player, Int card ) { return owns(player, card) ? s_state[player->getPlayerIndex()].grade[card % UALEVELS_CARDS] : 0; }

Int UALevels_free( const Player *player )
{
	if (!UALevels_on() || armyOf(player) < 0 || TheGameLogic->getFrame() < FIRST_CHOICE)
		return 0;
	const Int *grade = s_state[player->getPlayerIndex()].grade;
	return max(0, min(UALevels_level(player), (Int)UALEVELS_CHOICES) - grade[0] - grade[1] - grade[2]);
}

Int UALevels_wait( const Player *player, Int card )
{
	if (UALevels_grade(player, card) == 0)
		return -1;
	const UnsignedInt ready = s_state[player->getPlayerIndex()].ready[card % UALEVELS_CARDS], frame = TheGameLogic->getFrame();
	return ready > frame ? (Int)(ready - frame) : 0;
}

UnicodeString UALevels_name( Int card ) { return UnicodeString(said(WORDS[card].name)); }
UnicodeString UALevels_words( Int card ) { return UnicodeString(said(WORDS[card].text)); }
UnicodeString UALevels_more( Int card, Int grade ) { return UnicodeString(grade < 2 ? L"" : said(grade == 2 ? WORDS[card].second : WORDS[card].third)); }
const char *UALevels_picture( Int card ) { return WORDS[card].picture; }
