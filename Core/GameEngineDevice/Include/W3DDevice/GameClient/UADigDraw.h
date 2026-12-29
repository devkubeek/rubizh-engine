// UA build, Rubizh map: how a dug trench looks. The model UA_Foxhole has a bone for each ring of earth, see tools/dig/model.py. Drawing only.
#pragma once

class Object;
class RenderObjClass;

/// for every picture of a trench: the rings go onto the drawn line and grow out of the ground
void UADigDraw_shape( const Object *trench, RenderObjClass *model );
/// for every picture of a man who digs; frame = of his clip. The earth flies when the spade throws it
void UADigDraw_throw( const Object *man, float before, float frame );
