// UA build: the numbers under a description, taken from the rules, so that no text has to repeat them: health, damage,
// range, reload, speed, time of building. For everything that has a button or stands in the shop, in every army.
#pragma once

#include "Common/UnicodeString.h"
#include "GameLogic/Damage.h"

#include <string>
#include <vector>

class CommandButton;
class Player;

/// wide = never shares its line; sign = UA_St<sign>_<size> (tools/front/stats.py); said = the sign alone would not be understood, the word stays
struct UATipRow { UnicodeString label, value; Bool wide; const char *sign; Bool said; };
typedef std::vector<UATipRow> UATipRows;

/// the sign in the largest size that is drawn pixel for pixel and fits; nullptr where the pictures are missing
const class Image *UATip_sign( const char *sign, Int fits, Int *size );
UATipRows UATip_ofButton( const CommandButton *button, Player *player );
UATipRows UATip_ofGood( Int good, Player *player );							///< a good of UAShop.h
const wchar_t *UATip_damageName( DamageType type );							///< "bullets", "rockets"; nullptr = takes no health
/// what a building of the map that anybody may capture is good for; empty for the rest
UnicodeString UATip_ofObject( const class Object *obj );
std::string UATip_utf8( const UnicodeString& text );												///< for the log
void UATip_dump();																							///< self-test: the numbers of every button of the rules
