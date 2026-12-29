// UA build, Rubizh map: health above troops and plates with numbers above groups of them. Drawing only, the game does not
// know about it. A bar stands above all troops: thin when they are whole, full when damaged, selected, pointed at or while Alt is held.
// With the setting "hurt" the thin ones are left out. Buildings have only the full one.
// A plate stands above a group of the same side that stands together: what it is made of, how many, and how many are badly hurt.
#pragma once

#include "Lib/BaseType.h"

class Drawable;
class OptionPreferences;
struct IRegion2D;

/// every picture, for each thing on the screen that its player may see, with the place of its health bar.
/// TRUE = its bar is drawn here and not by the caller
Bool UABars_add( const Drawable *draw, const IRegion2D *region );
/// the share of health a bar still shows in grey after a hit (0..1, never below what is left): the lost piece stays for a
/// moment and then runs out. Ask in every picture; what was not asked for a second starts anew, so nothing out of sight is told
Real UABars_trail( const class Object *obj );
enum { UABARS_TRAIL = 0xb4b9b0 };							///< its colour
/// the setting "UAHealthBars": always or hurt
Bool UABars_always();
void UABars_setAlways( Bool on, OptionPreferences *pref );
/// self-test: every state of the bars beside each other
void UABars_showSheet( Bool on );
/// once a picture, after all of them
void UABars_draw();
/// where the numbers over the health bar of a thing end; a label has to stay above it
Int UABars_top( const IRegion2D *region );
/// a match ended
void UABars_reset();

/// what a machine or soldier is, also for the tiles of the units
enum UATroop { UATROOP_INFANTRY, UATROOP_TANK, UATROOP_VEHICLE, UATROOP_ARTILLERY, UATROOP_DRONE, UATROOP_AIRCRAFT, UATROOP_COUNT, UATROOP_NONE = -1 };
Int UABars_troopOf( const class Object *obj );
/// the same for a type of which no thing may be at hand: what was not met yet and is not plain counts as a vehicle
Int UABars_troopOfType( const class ThingTemplate *t );
/// its sign, an outline in one colour; the side of the square in pixels
void UABars_sign( Int troop, Int x, Int y, Int size, Int color );
/// a triangle with an exclamation mark: somebody here is nearly lost
void UABars_warning( Int x, Int y, Int size, Int color );
/// what a machine got from the shop, the net takes a share of every hit until it is worn off, the jammer throws drones off course
enum UAShield { UASHIELD_NET = 1, UASHIELD_JAMMER = 2 };
enum { UASHIELD_THREAD = 0xf2e2a8, UASHIELD_BLUE = 0x8fd0ff };	///< their colours
Int UABars_shields( const class Object *obj );
/// the sign of one of them, side of the square in pixels
void UABars_shieldSign( Int shield, Int x, Int y, Int size );
/// the net as a fine grid along a health bar: as long as what is left of it (0..1)
void UABars_net( Int x, Int y, Int w, Int h, Real left );
