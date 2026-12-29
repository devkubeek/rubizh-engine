// UA build, Rubizh map: a tourniquet on the leg of a soldier. It works for a while and gives his health back little by little, in even portions.
// The same one for the medic, for a comrade without any training and for the shop (UARescue_heal in UARescue.h).
// A second one adds nothing: it only starts the time anew. A new wound does not end it. It is gone when its time is over.
// Game logic, the same on every computer: no random numbers. Saved with the game (PartitionManager::xfer).
// Seen as a strap on the thigh (UATourniquetDraw.cpp, model tools/cover/tourniquet.py), a sign with a ring beside the health bar (UABars.cpp)
// and a sign with words over the panel (UAEffects.cpp).
#pragma once

#include "Lib/BaseType.h"
#include "Common/GameType.h"

class Object;
class Xfer;

const UnsignedInt UATOURNIQUET_FRAMES = 15 * LOGICFRAMES_PER_SECOND;

// ---- game logic
Bool UATourniquet_put( Object *man, Real share, UnsignedInt frames, Bool tightened = FALSE );	///< gives back this share of his whole health in so many frames; FALSE = nothing to heal. tightened: a comrade has put it on already
void UATourniquet_logicUpdate();
void UATourniquet_reset();
void UATourniquet_xfer( Xfer *xfer );

// ---- questions, they change nothing
Bool UATourniquet_any();
UnsignedInt UATourniquet_left( ObjectID man, UnsignedInt *whole = nullptr );		///< frames until it is taken off, 0 = he wears none

// ---- drawing only
struct UATourniquetLook { Real tight, turn; };									///< 0 loose to 1 tight; rounds of the stick
Bool UATourniquet_look( const Object *man, UATourniquetLook *look );
