// UA build, Rubizh map: the troops on the small map as signs: soldier, tank, vehicle, artillery, drone, aircraft. Troops of one
// owner and kind that stand together share one sign, signs that would cover each other move apart a little.
// Drawing only. The caller hands over just what its player may see; nothing else is looked at.
#pragma once

#include "Lib/BaseType.h"

class Object;
class Player;

/// whose it looks like for this player: a disguised enemy belongs to the one he plays
const Player *UARadarSigns_ownerOf( const Object *obj, const Player *viewer );
/// UATroop of the sign that this thing gets for this player, UATROOP_NONE = none, also for a small drone that flies with its machine. A disguised enemy has the sign of what he plays
Int UARadarSigns_troopOf( const Object *obj, const Player *viewer );

void UARadarSigns_begin();
/// x, y: pixels of the screen. own: what the player commands himself, with a white rim and a number. faint: hidden troops
void UARadarSigns_add( const Object *obj, Int troop, Real x, Real y, Bool own, Bool faint, Color color );
/// groups them and draws them inside this part of the screen
void UARadarSigns_draw( Int left, Int top, Int width, Int height );
/// the places that infantry captures, under the troops: a round plate = ours, on its point = the enemy's, dark = nobody's, white rim = his own
void UARadarSigns_places( Int left, Int top, Int width, Int height, Real mapWide, Real mapHigh );
/// quiet names of the places, under all signs
void UARadarSigns_names( Int left, Int top, Int width, Int height, Real mapWide, Real mapHigh );
