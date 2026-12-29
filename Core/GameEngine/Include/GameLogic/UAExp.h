// UA build, Rubizh map: experience of the armies (UALevels.h). It is earned by deeds, in a fight and by farming, never by time:
// a kill (its price and its danger), crates brought home (more for those from the forest), a dropped crate, a place of the map
// captured, a trench or a gate, help for a friend. And what a level gives: every vehicle of the player hits harder and has more health.
// Works only while UALevels_on(). Game logic, the same on every computer. All amounts stand in UAExp.cpp and nowhere else.
#pragma once

#include "Lib/BaseType.h"
#include "GameLogic/Damage.h"

class Object;
class Player;

// ---- what earns
void UAExp_killed( const Object *killer, const Object *victim );
void UAExp_helped( Player *friendOf, const Object *victim );								///< paid for help with this kill, right after UAExp_killed
void UAExp_loaded( const Object *truck, const Object *pile );								///< one box taken
void UAExp_delivered( const Object *truck, Player *player );
void UAExp_crate( const Object *crate, const Object *finder );
void UAExp_captured( const Object *place, Player *player );
void UAExp_trench( Int side, const Coord3D& at );														///< taken by this side
void UAExp_raid( Player *player, Int money );																	///< hackers of North Korea
void UAExp_logicUpdate();

// ---- what a level gives to a vehicle
Real UAExp_damage( const Object *target, const DamageInfoInput& hit, Real amount );
Real UAExp_hitShare( const Object *obj );																		///< 1 = as in the rules
Int UAExp_hitPercent( Int level );																					///< more damage at this level
Int UAExp_healthPercent( Int level );

// ---- for hints
Int UAExp_ofPlace( const Object *place );																		///< for bringing one box of this pile, for capturing this place; 0 = nothing
Int UAExp_ofKill( const Object *victim, const Player *hunter );
Int UAExp_works( const Player *player );																			///< for the table of the players: trenches and places taken, kills of friends helped with
void UAExp_print();																													///< self-test: what every player has earned and with what
