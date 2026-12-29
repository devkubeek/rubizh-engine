// UA build, Rubizh map: what the cards of the levels do (UALevels.h). Game logic, the same on every computer.
#pragma once

#include "Lib/BaseType.h"

class AIUpdateInterface;
class Object;
class Player;
class UnicodeString;

/// in the order of the table in UALevels.cpp: three for each army
enum UALevelCard
{
	UACARD_COUNTER, UACARD_GARRISON, UACARD_INFORMER,
	UACARD_WARTHOG, UACARD_GUNSHIP, UACARD_LEAFLETS,
	UACARD_BRIMSTONE, UACARD_ALLIES, UACARD_AWACS,
	UACARD_STEALTH, UACARD_RESERVE, UACARD_ORDER,
	UACARD_ROCKETS, UACARD_BMD, UACARD_CABLE,
	UACARD_CARPET, UACARD_COLUMN, UACARD_WALL,
	UACARD_FATEH, UACARD_HATCH, UACARD_MAGNET,
	UACARD_BARRAGE, UACARD_BIPLANE, UACARD_QUAKE,
};

void UACards_logicUpdate();
/// FALSE = nothing has started, the card stays ready; why = one sentence for the player
Bool UACards_use( Player *player, Int card, Int grade, const Coord3D& where, UnicodeString *why );
/// a card that goes to a trench of the own side: all of them for the map, chosen = the one that a click at where takes, -1 = none
Int UACards_trenches( const Player *player, Int card, const Coord3D& where, Coord3D out[], Int most, Int *chosen );
Bool UACards_sees( const Player *player, const Object *obj );	///< in his sight and not hidden
/// for the panel, changes nothing: FALSE = it would do nothing there, why = the reason. where = nullptr: is there any place at all.
/// Tells only what this player can see; in the fog a card may be tried.
Bool UACards_mayUse( const Player *player, Int card, Int grade, const Coord3D *where, UnicodeString *why );
Bool UACards_botWants( Player *player, Int card, Int grade, Coord3D *where );
Real UACards_radius( Int card, Int grade );							///< 0 = works at once, without a place
UnsignedInt UACards_again( Int card );									///< frames
void UACards_killed( const Object *victim );						///< the reservists remember what was lost
Real UACards_speed( const Object *obj );								///< share of the normal speed: the fast column
Bool UACards_offRadar( const Object *obj );							///< the small map of this computer does not show it: its side has cut the line
