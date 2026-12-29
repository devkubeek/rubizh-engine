// UA build: small motions of the buildings of a base: cranes, vents, coolers, nets and windsocks in the wind. Only drawing.
#pragma once

#include "Lib/BaseType.h"

class RenderObjClass;
struct UABaseLife;			///< what one building remembers

/// works: FALSE = no power, damaged or switched off; it slows down, stands, and starts again by itself. A model without such bones costs a comparison of names.
/// seconds: real time since the last picture; seed: neighbours of one kind do not move in step
void UABaseLife_move( UABaseLife *&life, RenderObjClass *model, Bool works, Real seconds, UnsignedInt seed );
void UABaseLife_free( UABaseLife *&life );
