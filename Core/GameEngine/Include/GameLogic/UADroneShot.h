// UA build, Rubizh map: soldiers with a rifle or a machine gun, and guns against aircraft, fire at an ordinary FPV drone that comes near.
// They hit seldom; a drone that is hit blows up in the air and does no harm. All numbers: the top of UADroneShot.cpp.
// Lancet, Shahed and swarms are not meant: only what the weapons of the game reach by themselves.
// A soldier with the shotgun of the shop (UASHOP_DRONEGUN) hits far more often. One with the jammer rifle (UASHOP_JAMGUN) cuts the radio of the drone
// from twice as far: it falls and goes off on what lies below, whosoever that is. Neither changes his weapon nor his orders, both are lost with him.
// Game logic, the same on every computer: uses the dice of the game logic. Only who has a gun and what falls and where drones flew is saved, the rest is over in seconds.
#pragma once

#include "Lib/BaseType.h"

class Object;
class ThingTemplate;
class Xfer;

enum { UADRONESHOT_SHOTGUN = 40, UADRONESHOT_JAMMER = 60 };			///< percent, for one man with the gun and one flight past him
enum { UADRONESHOT_NOTHING, UADRONESHOT_GUN, UADRONESHOT_JAMGUN, UADRONESHOT_GUNS };		///< what a man carries; saved

void UADroneShot_logicUpdate();
Bool UADroneShot_isFpv( const ThingTemplate *kind );		///< an ordinary FPV drone, flown by hand into its target

Bool UADroneShot_mayCarry( const Object *man );					///< a soldier with a rifle or a machine gun, on his feet, without such a gun
void UADroneShot_arm( const Object *man, Int gun );
Int UADroneShot_gun( ObjectID man );									///< UADRONESHOT_GUN, UADRONESHOT_JAMGUN or 0
Int UADroneShot_percent( Int gun );
Bool UADroneShot_faced( Int side );											///< FPV drones flew against this side in the last minutes: bots buy
Int UADroneShot_visits( Int side, const Coord3D& where, Real radius );		///< so many drones flew against this side near this place in the last minutes
Bool UADroneShot_aims( ObjectID man );									///< he has just fired at a drone: the gun is in his hands, picture only
void UADroneShot_reset();
void UADroneShot_xfer( Xfer *xfer, Bool jammers );

// ---- self-test
void UADroneShot_chance( Int percent );									///< for soldiers and guns in this run, -1 = as in the game
void UADroneShot_print();
