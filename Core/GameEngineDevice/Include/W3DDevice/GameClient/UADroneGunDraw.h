// UA build: the gun against drones that a soldier has from the shop (GameLogic/UADroneShot.h). Only drawing.
#pragma once

#include "Lib/BaseType.h"

class Object;
class RenderObjClass;

/// hangs it on his back, and takes it into his hands while he fires at a drone. size: that of his model
void UADroneGunDraw_show( const Object *man, RenderObjClass *model, Real size );
