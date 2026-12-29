// UA build, Rubizh map: the command tablet (UATablet.cpp), opened with the button beside the minimap. A large map with the troops that
// the own side sees; what a player draws on it his friends see at once, on their tablets and on the minimap, for a minute.
// Only the look: strokes travel as hidden lines of the chat to the friends alone, so they also work while the match is paused, and the
// game logic knows nothing of them.
#pragma once

#include "Lib/BaseType.h"

#include <vector>

class Object;
class UnicodeString;

enum UATabletTool { UATABLET_LINE, UATABLET_ARROW, UATABLET_STRIKE, UATABLET_HOLD, UATABLET_DANGER, UATABLET_ERASE, UATABLET_TOOLS };
struct UATabletStroke
{
	UATabletTool tool;					///< an arrow is drawn in pieces: lines, and an arrow at the end
	Int player;									///< index of who drew it
	UnsignedInt color, since;		///< since: ms
	std::vector<Coord2D> at;		///< on the map; one point = a mark
};

void UATablet_show( Bool open );
Bool UATablet_isShown();
Int UATablet_left();								///< its left edge in pixels; closed: the right edge of the screen
/// drawings of friends that came while it was closed and were not looked at; color: of the last friend
Int UATablet_news( UnsignedInt *color );
/// for some seconds after such a drawing: where it is, for the minimap; part: 0 .. 1 of that time
Bool UATablet_ping( Coord2D *at, UnsignedInt *color, Real *part );
Bool UATablet_key( UnsignedByte key, UnsignedByte state, Bool held );	///< TRUE = used
Bool UATablet_chat( const WideChar *text, const UnicodeString& from );	///< a hidden line of the chat; TRUE = it was one of ours
const std::vector<UATabletStroke>& UATablet_strokes();		///< for the minimap
Real UATablet_strength( const UATabletStroke& stroke );		///< 1 while fresh, 0 at its end
Bool UATablet_hasRadar();										///< else no troops of the enemy are shown
Bool UATablet_sees( const Object *obj );									///< who sits at this screen sees this troop now
void UATablet_sign( const IRegion2D& r, UnsignedInt color );	///< a small tablet, for the button
void UATablet_place( UATabletTool tool, const Coord2D *at, Int count );	///< draws for the own player; for the self-test too
void UATablet_reset();
