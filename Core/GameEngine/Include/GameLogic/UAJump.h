// UA build, Rubizh map: machines fly off the ground. One rule for everybody, no list of machines and no special places: whoever is fast
// enough leaves the ground where it falls away under the wheels, with the speed that the slope gave, and comes down as a thrown stone.
// The way of the flight is reckoned before the start, so nobody jumps into water, a cliff or a house. The higher the fall, the more it
// hurts; small jumps are free and a jump alone never destroys a machine.
// A fast machine of a player also takes a shorter way over something small (a ditch, a trench) if its flight clears it.
// Speed and flight are game logic, the same on every computer; the look (nose, springs) is in Drawable.cpp.
#pragma once

#include "Lib/BaseType.h"

class Object;
class Path;
class PhysicsBehavior;

/// wheels, tracks and motorcycles, by LocomotorAppearance
Bool UAJump_drives( Int appearance );
/// The machine drives on the ground towards goal: does it take off in this frame? TRUE = it flies now
Bool UAJump_leaps( Object *obj, PhysicsBehavior *physics, const Coord3D& goal, Real wayLeft );
/// It touches the ground with this speed up or down (per frame): the harm and a little speed lost
void UAJump_lands( Object *obj, PhysicsBehavior *physics, Real fallSpeed );
/// A new way was found: cut off the bends that a jump saves
void UAJump_shorten( Object *obj, Path *path, Real topSpeed );

void UAJump_newGame();
void UAJump_print();		///< for the self-test: what jumped, how high, what it cost
