// UA build: the Ghost of Kyiv is not a second kind of MiG-29 on the airfield but a refit of one MiG-29, bought on the plane itself.
// The order runs through the production queue of the jet, so price, clock, cancelling and money back are those of any order. Once it is
// ready, the jet becomes the Ghost on its parking place: same place, group, rank and share of health. In the air it waits for the landing.
#pragma once

class Object;
class Player;
class ThingTemplate;
class UnicodeString;
class AsciiString;

enum { UAGHOST_PRICE = 300 };							///< a MiG-29 costs 1200, the Ghost was 1500
enum UAGhostState { UAGHOST_NOT_MINE, UAGHOST_WAITS, UAGHOST_DONE };

void UAGhost_logicUpdate();									///< gives the MiG-29 its panel with the button; bots order it by themselves
Bool UAGhost_is( const ThingTemplate *what );					///< on the Rubizh map
Bool UAGhost_isPanel( const AsciiString& commandSet );		///< the only panel that sells it
Int UAGhost_cost( const ThingTemplate *what, const Player *player );		///< price of a new unit, that of the refit for the Ghost
Int UAGhost_frames( const ThingTemplate *what, const Player *player );
UAGhostState UAGhost_finish( Object *jet, const ThingTemplate *what );	///< the order is ready: change the plane if it stands on its parking place
UnicodeString UAGhost_words();
