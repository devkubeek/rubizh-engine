// UA build: what beats the enemy under the pointer, from the army of the player at this computer. Worked out from the rules
// (damage against that armour, health, price, range), so a change of the balance changes the advice too. Drawing only: it reads
// templates, never the state of the match, and rolls no dice.
#pragma once

#include "Common/UnicodeString.h"

#include <vector>

class OptionPreferences;
class PlayerTemplate;
class ThingTemplate;

/// up to three things of that army, the best one first; empty if it has nothing worth naming
const std::vector<const ThingTemplate *>& UACounter_answers( const ThingTemplate *enemy, const PlayerTemplate *army );
/// the same as words: "Good against it: Javelin, Vyriy"
UnicodeString UACounter_line( const ThingTemplate *enemy, const PlayerTemplate *army );
/// "UACounter" in Options.ini, yes or no. Without a word of the player it is there for the first battles only ("UACounterBattles")
Bool UACounter_on();
/// what it would be without that word
Bool UACounter_isNewcomer();
/// a battle that this player fought is over
void UACounter_battleOver( Int seconds );
void UACounter_setOn( Bool on, OptionPreferences *pref );
/// a match ended: the next one may have other rules
void UACounter_reset();
/// self-test: the advice of every army against everything the others can make
void UACounter_dump();
