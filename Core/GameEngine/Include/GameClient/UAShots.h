#pragma once

// UA build: how a shot looks: flash and smoke at the muzzle, a thin fast tracer, and what the bullet does where it ends (earth, armour, wall,
// water). The effect lists of the rules say when and in which colour, the device draws it (W3DDisplay.cpp, UAEarth.cpp). Only the look: hits and
// damage are decided long before.

#include "Lib/BaseType.h"

struct UAShots
{
	/// a bullet flies from the muzzle to this point. shown: its tracer is one that burns. FALSE: not drawn here, the old tracer takes its place
	Bool (*bullet)( const Coord3D *from, const Coord3D *to, const RGBColor& colour, Bool shown );
	/// a gun of a tank or a howitzer fires; along: where the barrel points
	void (*gun)( const Coord3D *from, const Coord3D *along );
	/// an effect with a ball of fire that burns no mark into the ground goes off here. Asked of the effect and not of its particles: a slow
	/// computer leaves most of those out, and the explosion must not go with them
	void (*blast)( const Coord3D *at );
	/// a fence (straw FALSE) or hay flies apart, away from the blast. half: of its box, turned by angle
	void (*burst)( Bool straw, const Coord3D *at, Real angle, Real halfX, Real halfY, Real height, const Coord3D *blast );
};
extern UAShots g_uaShots;		///< set by the device, empty without one

/// the name of the effect list that plays now, empty outside of one
const char *UAFXList_playing();
/// UA build: the weapon whose effect plays while this stands, only for the size of its explosion. radius 0: none is known
struct UAFXWeapon
{
	UAFXWeapon( Real radius, Real damage, const Coord3D *at );	///< at: where it goes off, null for a shot that only leaves its barrel
	~UAFXWeapon();
	static Bool find( const Coord3D &at, Real *radius, Real *damage );	///< what went off here in the last half second
	static Real s_radius, s_damage;
	static Bool s_leaves;		///< a shot only leaves its barrel
};
