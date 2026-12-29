// UA build: the bodies of men thrown by an explosion follow a simple simulation of trunk, arms, legs and rifle (UADoll.h). Picture only.
#pragma once

#include "Lib/BaseType.h"

class Matrix3D;
class Object;
class RenderObjClass;

/// before the model is put at root for this picture; FALSE = his usual clip counts (or his model has not the bones of our soldiers)
Bool UALimbs_show( const Object *obj, RenderObjClass *model, const Matrix3D& root );
