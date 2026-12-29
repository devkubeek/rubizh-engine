// UA build: the money of the two sides, and what a player has earned, shown over the battle. Drawing only: the game counts one kind
// of money, one dollar of the West is one yuan of the East.
#pragma once

#include "Common/UnicodeString.h"
#include "GameClient/Color.h"
#include "Lib/BaseType.h"

class DisplayString;
class Player;

/// the sign of a side, 1 West (or nobody) dollar, 2 East yuan. For texts outside of a match and about other players
const wchar_t *UAMoney_sign( Int side );		///< for the sum of one certain player: stays so whoever looks (0 = the sign of the viewer)
/// whose money stands on this screen: the side of the player here, in a replay of the one it follows; 0 outside of a match
Int UAMoney_side();
void UAMoney_lobby( Int side );		///< the room before a match: 1 = he sits in the West, 2 = in the East, 0 = he has left it
/// Every text on its way to the screen passes here once, so the texts of the rules and of the code keep one "$": beside a number it
/// becomes the sign of the side. It also gives our letters for two characters that our fonts do not have. The sign goes right before the number: "350 $" is shown as "$350".
UnicodeString UAMoney_shown( const UnicodeString& text );
/// grows when texts with money must be made anew
UnsignedInt UAMoney_version();
/// the banknote of a side, middle at x, y, so high in pixels
void UAMoney_note( Int side, Real x, Real y, Real high, Int alpha );

/// a sum over the battle: "+$200" from the old calls, or a word. TRUE: it is shown here
Bool UAEarn_text( const UnicodeString& text, const Coord3D& at, Color color );
/// experience of the player here
void UAEarn_experience( Int points, const Coord3D& at );
/// under the health bars, once a picture
void UAEarn_draw();
void UAEarn_reset();
/// self-test: which of the two looks
void UAEarn_test( Int side, Bool hold );		///< self-test: the sums of this side, 0 = of the viewer; hold = they stay, for pictures

/// the letters of these numbers for others that float over the battle: size in pixels at 1080; x is the left end, y the middle
Int UAFloat_measure( class DisplayString *&s, const UnicodeString& t, Real size );
void UAFloat_write( class DisplayString *s, Real x, Real y, Int rgb, Int alpha, Real light );
