// UA build, Rubizh map: groups on keys. Nine places in a row above the middle plate, each with its key: Ctrl + key or a click on
// a free place makes a group of what is selected, the key selects it, twice moves the camera there, a tile is dragged to another
// key or out of the row. The lists are the hotkey squads of the engine, so only its usual orders go over the network.
// With the setting, every four tanks from the factory become a group by themselves.
#pragma once

#include "Lib/BaseType.h"
#include "Common/GameType.h"

class Drawable;
class Object;
class OptionPreferences;
struct IRegion2D;
struct ICoord2D;

/// once a picture, over the interface: the row of tiles. FALSE = nothing to show
Bool UAUnits_needs( Int right );			///< does the row of the groups reach left of this point
void UAUnits_draw();
/// more than one thing is selected: its kinds in the place of the portrait, each machine in the place of the health bar
void UAUnits_drawSelection( const IRegion2D& portrait, const IRegion2D& health );
/// a mouse event before the windows get it; TRUE = used
Bool UAUnits_mouse( Int msg, const ICoord2D& mouse );
/// once a frame, moves the camera of this player only: the portrait pressed twice brings it to what is selected, held it rides
/// along; taken = the player moves the camera in another way or has no control
void UAUnits_ride( Bool taken );
Bool UAUnits_rides();		///< the camera stays with what is selected right now
/// a place of the interface that is no window: for the moment a click there does not go to the map
void UAUnits_block( const IRegion2D& r );
/// the key of a place: selects the group, the second press looks at it; add = to what is selected. FALSE = not on this map
Bool UAUnits_key( Int number, Bool add );
/// the camera goes to the group; FALSE as above
Bool UAUnits_look( Int number );
/// Ctrl + key: what is selected is the group with this number now; FALSE as above
Bool UAUnits_form( Int number );
/// Shift + click takes this one out of the selection: if that was exactly its whole group, it leaves the group too. Call it before the selection changes
void UAUnits_leave( ObjectID id );
/// the player may have other keys for the places: gives the digit that stands for this key, KEY_NONE for a digit that has no place
Int UAUnits_mapKey( Int key );
/// the others of the unit of this machine that can be selected now; only for units that formed by themselves
void UAUnits_mates( const Object *obj, std::list<Drawable *> *add );
/// number of the unit or group of a thing of this player, 0 = none
Int UAUnits_numberOf( ObjectID id );
/// a match ended
void UAUnits_reset();

/// the setting: units form by themselves
Bool UAUnits_auto();
void UAUnits_setAuto( Bool on, OptionPreferences *pref );
