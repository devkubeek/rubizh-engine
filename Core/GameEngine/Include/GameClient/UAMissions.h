// UA build: the training missions of the page "Training": what the page has to know of them. The page itself is drawn by UAGuide.cpp.
#pragma once

#include "Lib/BaseType.h"

class Object;

struct UAMission
{
	const wchar_t *name, *trains;		///< in the language chosen now; "trains" is a list in one line, at most 60 letters
	Int minutes;
	const char *picture;						///< mapped image, 16:9
};
struct UAMissionReward
{
	const wchar_t *name;
	const char *picture;						///< mapped image, 16:9
	Bool earned;
};

Int UAMission_count();
UAMission UAMission_get( Int i );
Bool UAMission_done( Int i );
void UAMission_start( Int i );		///< from the menu, the page is closed already
UAMissionReward UAMission_reward();

// ---- what the guide and the engine ask (the steps and the card of a mission are in UAGuide.cpp)
enum { UAMISSION_ORDERS, UAMISSION_BASE, UAMISSION_LINE, UAMISSION_SKY, UAMISSION_FRIEND, UAMISSION_FIRST, UAMISSIONS, UAMISSION_NONE = -1 };

void UAMission_next( Int i );				///< the next match that starts is this mission, or UAMISSION_NONE
void UAMission_begins();						///< a match is about to be made
void UAMission_ended();
Int UAMission_now();								///< the mission of this match
/// all but the first battle: its troops come from here, so there is no replay, no saved game and no score of it
Bool UAMission_isLesson();
Bool UAMission_botsRest();					///< the bots leave the player alone
void UAMission_pass( Int i );				///< kept in Options.ini, UAMissions
Int UAMission_passed();							///< how many

// ---- the troops of a lesson, made in the next frame of the game logic
enum UAMissionTroop { UATROOP_SQUAD, UATROOP_TANKS, UATROOP_POST, UATROOP_RAID, UATROOP_STORM, UATROOPS };
/// SQUAD: soldiers of the player; TANKS: his tanks; POST: weak enemies that stand; RAID: drones that dive at the tanks; STORM: enemies that attack "goal"
void UAMission_send( UAMissionTroop what, const Coord3D& at, const Coord3D& goal );
Bool UAMission_came( UAMissionTroop what );
Int UAMission_left( UAMissionTroop what );				///< how many of them live
Int UAMission_count( UAMissionTroop what, Bool (*test)( const Object *o ) );
Bool UAMission_middle( UAMissionTroop what, Coord3D *where );
void UAMission_logicUpdate();
