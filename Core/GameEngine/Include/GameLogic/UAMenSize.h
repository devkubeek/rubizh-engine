// UA build: how much larger men and machines are in a match than their models are made. These are the numbers: 1.0 = as made, 1.08 = 8 % larger.
// Only the look: body, weapon in the hands, flash, steps, shadow, ring, bar of health, distance between the two bodies of a rescue. What hits
// him, where he fits through and how fast he goes stays as it is. The screen «Армії» and the portraits show the models as they are made.
// It must be the same on all computers of a match: a rocket leaves the tube where the larger man holds it.
#pragma once

#include "Common/KindOf.h"
#include "Lib/BaseType.h"

const Real UAMEN_SIZE = 1.0584f;			///< Kubeek 29 Dec 2026: 2 % less than the 1.08 before
const Real UAMACHINE_SIZE = 1.03f;		///< everything that drives or flies, and its wreck; not the drones

/// Object, Drawable or ThingTemplate; robots on the ground are infantry for some rules, but no men
template <class T> inline Real UAMen_size( const T *what ) { return what && what->isKindOf(KINDOF_INFANTRY) && !what->isKindOf(KINDOF_DRONE) ? UAMEN_SIZE : 1.0f; }

/// the same for whatever is drawn. Places of bones that the rules ask for are those of the model as it is made: who draws something there multiplies them.
template <class T> inline Real UADrawn_size( const T *what )
{
	return what && !what->isKindOf(KINDOF_DRONE) && !what->isKindOf(KINDOF_INFANTRY) && (what->isKindOf(KINDOF_VEHICLE) || what->isKindOf(KINDOF_HULK)) ? UAMACHINE_SIZE : UAMen_size(what);
}
