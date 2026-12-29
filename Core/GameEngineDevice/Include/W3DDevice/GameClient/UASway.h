// UA build: what a vehicle does when it starts, brakes, turns or fires: the hull rocks on its springs and the aerials whip after it. Only drawing.
#pragma once

#include "Lib/BaseType.h"

class RenderObjClass;
class Matrix3D;
class Vector3;
struct UASway;			///< what one vehicle remembers

/// before the model gets its place: push = acceleration in the frame of the vehicle (x ahead, y left), units a second a second. May turn the place itself where the model has no hull of its own
void UASway_rock( UASway *&sway, RenderObjClass *model, Matrix3D& place, const Vector3& push, Real seconds );
/// the ground turned or lifted the vehicle: what its tracks gained at once in pitch, roll (radians a second, as drawn) and height (units a second);
/// the hull follows later
void UASway_jolt( UASway *sway, Real pitch, Real roll, Real rise );
/// a big gun fired: back = where the vehicle is pushed to, in its own frame; strength 0..1
void UASway_shot( UASway *&sway, const Vector3& back, Real strength );
/// after the turret has its place; close = FALSE: too far away to see an aerial, it stands
void UASway_whips( UASway *sway, RenderObjClass *model, Bool close, Real seconds );
/// doors and ramps of a troop carrier swing to open or shut
void UASway_doors( UASway *sway, RenderObjClass *model, Bool open, Real seconds );
void UASway_free( UASway *&sway );
