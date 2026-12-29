// UA build, Rubizh map: a superweapon is on its way: a circle on the ground and the seconds that are left (UAStrikes.cpp).
// Only a picture on this computer; what is coming is known to the game logic (UABaseHold.h).
#pragma once

#include <vector>

#include "GameClient/Eva.h"
#include "Lib/BaseType.h"

class Object;
class SpecialPowerTemplate;

struct Coord3D;
struct UABorderLine;
struct UAStrike;

void UAStrikes_launched( const UAStrike& strike );					///< words in the list of events, a mark on the small map
void UAStrikes_seen( const Coord3D& at, Int side );					///< a cargo plane of this side came in here: a sound and a dot on the small map for its enemies
void UAStrikes_lines( std::vector<UABorderLine>& lines );			///< the circles, for every picture
void UAStrikes_drawWords();
void UAStrikes_fired( const Object *from, const SpecialPowerTemplate *power );	///< the announcer names the weapon that an enemy or a friend has fired
void UAStrikes_built( const Object *weapon );						///< a superweapon of the enemy is ready built: the list of events says which one
Bool UAStrikes_ownWords( EvaMessage message );						///< TRUE = the announcer keeps quiet about this superweapon, our map has its own words
bool UAStrikes_atHome();											///< one is coming to the base of this player and the screens are down
