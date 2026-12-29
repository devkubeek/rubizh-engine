// UA build, Rubizh map: ground machines have weight. The rules gave nearly all of them "Acceleration = 1000": full speed, a dead stop and
// a full turn of the hull within one frame. Here they gather speed, brake, and begin and end a turn softly, a slow heavy one more so
// than a quick light one. An order is still carried out from the very next frame, and top speeds stay as they are.
// Machines whose rules already name a real acceleration keep it.
// Two parts: how it moves (game logic, the same on every computer) and how the hull of a tracked machine leans on its springs (only the picture).
// All numbers: the top of UARide.cpp.
#pragma once

#include "Lib/BaseType.h"

class DrawableLocoInfo;
class Drawable;
class Object;

/// a ground vehicle of one of the armies of Rubizh
Bool UARide_on( const Object *obj );

/// 0 = light, 1 = heavy, told by the top speed of the rules (units a frame)
Real UARide_weight( Real topSpeed );
/// both in units a frame for each frame; rules = the number of the rules
Real UARide_pull( Real rules, Real topSpeed );
Real UARide_brakes( Real rules, Real topSpeed );
/// tracks only, radians a frame
Real UARide_turnRate( Real rules, Real topSpeed );
/// the part of the wanted turn that is made in this frame; now = how fast it turned in the last one, afterwards in this one
Real UARide_turn( Real wanted, Real most, Real topSpeed, Real &now );

/// what the picture of a tracked machine remembers from step to step
struct UARideLean
{
	Coord3D at = { 0.0f, 0.0f, 0.0f };
	UnsignedInt frame = 0;					///< of the last step, 0 = none yet
	Real speed = 0.0f, pull = 0.0f, side = 0.0f, turn = 0.0f, angle = 0.0f, way = 0.0f, lift = 0.0f;	///< units and seconds, radians
	Real stand = 0.0f;							///< wheels only: how far the ground under the four of them lies above that under the middle
	Real bumpPitch = 0.0f, bumpPitchRate = 0.0f, bumpRoll = 0.0f, bumpRollRate = 0.0f;	///< wheels only: what craters add
};
/// one step of the game: the hull on its springs. onGround: nothing is under the tracks but the ground
void UARide_lean( const Drawable *draw, const Object *obj, Real topSpeed, Bool onGround, DrawableLocoInfo *info );
/// the same for wheels, whose springs are those of the rules: only what craters and trenches add. goal = the ground, without the springs
void UARide_bumps( const Drawable *draw, const Object *obj, UARideLean *ride, Real *goalPitch, Real *goalRoll );
/// how a machine rests on the ground under its four wheels, craters not counted
struct UAStand
{
	Real pitch, roll, lift;
	Real length, width;			///< from the middle to the wheels
	Real under[2][2];				///< the ground under each wheel, craters too, above that under the middle; [front, rear][left, right]
};
void UARide_stand( const Drawable *draw, const Object *obj, UAStand *stand );
extern Bool UARide_onWheels;		///< self-test, word "stand": 0 = the slope of the one point under the middle, as before
/// share of the recoil of the rules that goes into these softer springs
Real UARide_kick( const Object *obj );
