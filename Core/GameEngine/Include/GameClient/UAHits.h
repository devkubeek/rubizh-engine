// UA build, Rubizh map: health and armour that change before one's eyes. Numbers of what the chosen machines lose and get back float
// beside their health bars, small hits together in one number; the health in the panel runs to its new value. Drawing only, asked of
// what the player sees anyway: the game does not know about it.
#pragma once

#include "Lib/BaseType.h"

class Object;
class OptionPreferences;

/// every picture, for each chosen thing whose health bar is drawn: right end, left end and middle of the bar on the screen
void UAHits_add( const Object *obj, Int left, Int right, Int y );
/// once a picture, after the health bars
void UAHits_draw();
/// the setting "UAHitNumbers"
Bool UAHits_on();
void UAHits_setOn( Bool on, OptionPreferences *pref );
void UAHits_reset();

/// the health of the one chosen thing as the panel shows it now, and what it gets back in a second (0 = nothing)
struct UAHealthShown { Real now, back; };
UAHealthShown UAHits_health( const Object *obj );

/// a number of the panel for this thing: it runs to a new value and lights up for a moment. The slot is any small number
enum { UAPULSES = 4 };
struct UAPulse { Int value, more; Real light; Bool better; };		///< as shown now; light 1 = just changed, 0 = quiet
UAPulse UAHits_pulse( Int slot, const Object *obj, Int value, Int more );
