// UA build: the strap on the thigh of a soldier while a tourniquet works (GameLogic/UATourniquet.h). Only drawing.
#pragma once

#include "Lib/BaseType.h"

class Object;
class RenderObjClass;

/// hangs the strap on the bone of his thigh, tightens it, turns its stick, takes it off when the time is over. size: that of his model
void UATourniquetDraw_show( const Object *man, RenderObjClass *model, Real size );
