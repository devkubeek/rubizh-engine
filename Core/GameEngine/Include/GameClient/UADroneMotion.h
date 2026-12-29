// UA build, Rubizh map: how drones lean in the air. A multicopter flies by leaning: nose down to go, back to brake, to the side in a
// turn, and it never stands quite still. One with wings banks in a turn and follows its climb or dive with the nose.
// Only the picture: read from where the drone is, kept in its Drawable, never given back to the game, so it cannot part a network match.
// The whole model turns round the middle of its body. Which drones and how heavy: the table in UADroneMotion.cpp.
#pragma once

#include "Common/AsciiString.h"

class Drawable;
struct UADroneMotion;

/// what the motors do in this flight, for the hum that this player hears: read from the same speed and pull as the lean, so that ear and eye agree
struct UADroneSound
{
	Real pitch;			///< 1 = the recording as it is
	Real loud;			///< 0 = the motors stand, about 0.85 hovering, more when it pulls
	Coord3D vel;		///< units a second
};
/// FALSE: not one of the drones of the table. The first call for a drone in a step of the game reckons it, seen or not
Bool UADroneMotion_sound( Drawable *draw, UADroneSound *sound );
/// a drone that stands on the ground with its motors off; its hum need not be asked for
Bool UADroneMotion_rests( const Drawable *draw );

/// what to turn the picture by at this step of the game: pitch > 0 = nose down, roll > 0 = left side down (radians), z up. FALSE: not one of the drones
Bool UADroneMotion_step( const Drawable *draw, UADroneMotion *&motion, UnsignedInt born, Real *pitch, Real *roll, Real *z );
/// the last leap of a one-way drone onto its target, in the world, between two steps of the game (phase 0..1). FALSE: none
Bool UADroneMotion_leap( const UADroneMotion *motion, Real phase, Coord3D *by );
/// how high above the origin of the model it turns
Real UADroneMotion_middle( const UADroneMotion *motion );
void UADroneMotion_free( UADroneMotion *&motion );
/// self-test: the greatest leans of each drone that was drawn since the last call
AsciiString UADroneMotion_report();
