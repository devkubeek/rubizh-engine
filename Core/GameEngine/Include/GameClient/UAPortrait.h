#pragma once

// UA build: the living portrait. The large picture of the selected machine in the bar is the machine itself: its model of the match with
// everything bought for it, near, in the light and the weather of the battle. UAHud.cpp asks for it, the device draws it
// (W3DDevice/GameClient/UAPortrait.cpp). It only reads the match and never changes it.

#include "Lib/BaseType.h"

class Object;

/// draws it into this rectangle. FALSE: nothing was drawn, the picture of the button takes its place
typedef Bool (*UAPortraitDraw)( const Object *obj, const IRegion2D& place );
extern UAPortraitDraw g_uaPortraitDraw;		///< set by the device, null without one
