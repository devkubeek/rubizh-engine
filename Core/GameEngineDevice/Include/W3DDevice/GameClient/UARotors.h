// UA build: rotors and propellers of aircraft, in a match, in the living portrait and on the screen «Армії». Only drawing.
#pragma once

#include "Lib/BaseType.h"

class RenderObjClass;
struct UARotors;			///< what one model remembers

/// run: 0 stands, 1 full speed; the way there takes the time a real one needs. Nothing happens to a model without rotors.
/// seconds: real time since the last picture
void UARotors_turn( UARotors *&rotors, RenderObjClass *model, Real run, Real seconds );
void UARotors_free( UARotors *&rotors );
/// the screen «Армії»: full speed, seconds since it was opened
void UARotors_show( RenderObjClass *model, Real seconds );
/// the same picture on a copy of the model
void UARotors_copy( const RenderObjClass *from, RenderObjClass *to );
