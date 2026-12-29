// UA build, Rubizh map: guns out on the map. Outside its own base a player may build defences only on the fields of his side: around
// every lane trench it holds (a taken one too), before its standing gate towers and around the corners and workshops it has captured.
// So the fields go with the front. Never on a road of the waves, nor where the gun would reach a trench or a gate of the enemy.
// UAGUN_MOST a player at a time; after one is lost the next may be begun UAGUN_WAIT later. In the base nothing changes, and other
// buildings are not touched. The picture of the fields is UAGunView.h.
#pragma once

#include "Lib/BaseType.h"

class Object;
class Player;
class ThingTemplate;

enum { UAGUN_MOST = 2, UAGUN_MOST_BOT = 1 };								///< guns of one player outside the base
const UnsignedInt UAGUN_WAIT = 60 * LOGICFRAMES_PER_SECOND;
const UnsignedInt UAGUN_BOT_FROM = 5 * 60 * LOGICFRAMES_PER_SECOND;

enum UAGunWhy { UAGUN_FREE, UAGUN_FAR, UAGUN_ENEMY, UAGUN_ROAD, UAGUN_FULL, UAGUN_SOON };
struct UAGunPlace { Coord3D at; Real reach; };							///< a round field

// ---- game logic, the same on every computer
void UAGunField_logicUpdate();
UAGunWhy UAGunField_check( const ThingTemplate *plan, const Coord3D& at, const Player *player );	///< FREE also for all that this rule does not touch

// ---- questions, they change nothing
Bool UAGunField_rules( const ThingTemplate *plan );					///< our map, and a defence that has to stand on a field
Real UAGunField_reach( const ThingTemplate *plan );					///< how far it shoots at the ground, from its middle
Bool UAGunField_home( Real x, Real y, Int side );						///< in the base of that side or on its yards
Bool UAGunField_outside( const Object *obj );								///< a defence of a player that stands out on the map
Int UAGunField_places( Int side, UAGunPlace out[], Int most );
Int UAGunField_most( const Player *player );									///< how many he may have: a bot fewer than a person
Int UAGunField_count( const Player *player );
Int UAGunField_wait( const Player *player );								///< seconds until the next one may be begun, 0 = now

/// Where the guns of a side may stand now, without the limit of a player: made once, then asked for as many places as you like
struct UAGunRule
{
	enum { MOST = 40 };
	UAGunPlace open[MOST], shut[MOST];		///< fields of the own side; too near to the enemy
	Int opens = 0, shuts = 0, side = 0;
	Real road = 0.0f;						///< that far from the roads of the waves
	UAGunWhy at( const Coord3D& at ) const;	///< UAGUN_FREE, _FAR, _ENEMY or _ROAD
};
void UAGunField_rule( const ThingTemplate *plan, Int side, UAGunRule *out );
