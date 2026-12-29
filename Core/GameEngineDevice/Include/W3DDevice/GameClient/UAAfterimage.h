// UA build: a model that is replaced or taken away does not go in one picture. First the new one comes over the old one, then the old one goes;
// what is taken away only goes. Only drawing.
#pragma once

#include "Lib/BaseType.h"
#include "Common/GameType.h"

class Matrix3D;
class Vector3;
class RenderObjClass;

enum { UA_IMAGE_THING = 1, UA_IMAGE_VEHICLE, UA_IMAGE_TROOP };		///< kind: which light it stood in

/// keeps the model for a moment. follow: the thing it belonged to, INVALID_DRAWABLE_ID when that one is gone. place: where that thing stands now.
void UAAfterimage_keep( RenderObjClass *model, DrawableID follow, const Matrix3D &place, Int kind, UnsignedInt milliseconds );
/// model comes in the place of old (which may be gone already, it is only compared)
void UAAfterimage_replacedBy( const RenderObjClass *old, RenderObjClass *model, DrawableID follow );
/// how much is there of a model that comes (0 to 1), 1 for all others
Real UAAfterimage_comes( const RenderObjClass *model );
/// puts the next one in its place and says how much of it is left (0 to 1); nullptr after the last. Start with at = 0. toViewer: the old one stands
/// a little further back, so that where both have the same wall the new one is seen.
RenderObjClass *UAAfterimage_next( Int &at, const Vector3 &toViewer, Real &opacity, Int &kind );
void UAAfterimage_clear();
