// UA build, Rubizh map: the log of what was destroyed, at the right edge: the picture of who did it, the picture of what is gone and the
// money for it. Own deeds have an amber mark, those of friends their colour and name, own losses a red one and no sum.
// Small things that follow each other share a line; a line goes by itself after a few seconds.
// Only the look: nothing here changes the match. It tells only what this player may know: what is destroyed out of sight is "a target
// in the fog", an unseen shooter is a question mark. Money comes from UABounty.
#pragma once

#include "Lib/BaseType.h"

class Object;
class OptionPreferences;
class Player;

/// player: who is paid, nullptr = nobody (a trench did it alone)
void UAKills_add( const Object *killer, const Object *victim, const Player *player, Int money );
void UAKills_helped( const Object *killer, const Object *victim, const Player *player, Int money );	///< a share for his part in it
void UAKills_draw();
void UAKills_below( Int y );	///< the clocks of the superweapons in the same corner end here (0 = there are none)
void UAKills_reset();
/// the setting "UAKillLog"
Bool UAKills_on();
void UAKills_setOn( Bool on, OptionPreferences *pref );
