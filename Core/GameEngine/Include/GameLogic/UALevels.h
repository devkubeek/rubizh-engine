// UA build, Rubizh map: levels of the armies. The five ranks of a match (rank.ini) are the levels. Each army has three cards of
// its own: a strike, a support and a trick. Levels 1 to 4 let a player take a card or strengthen one (three grades), level 5
// allows the superweapon. Machines that the star used to unlock are there from the start.
// ONE SWITCH: the science UA_Levels in the rules (tools/levels/levels.py). Without it nothing here works and the star with its
// points is as it was.
// Game logic, the same on every computer: orders come as MSG_UA_SHOP with UALEVELS_TAKE + card and UALEVELS_USE + card.
#pragma once

#include "Lib/BaseType.h"

class Object;
class Player;
class ThingTemplate;
class UnicodeString;

enum { UALEVELS_CARDS = 3, UALEVELS_GRADES = 3, UALEVELS_CHOICES = 4, UALEVELS_CROWN = 5, UALEVELS_ALL = 24 };
enum { UALEVELS_TAKE = 3000, UALEVELS_USE = 3100 };			///< goods of UAShop.h, plus the card

// ---- game logic
void UALevels_logicUpdate();
Bool UALevels_on();
inline Bool UALevels_is( Int good ) { return good >= UALEVELS_TAKE && good < UALEVELS_USE + UALEVELS_ALL; }
void UALevels_order( Player *player, Int good, const Coord3D& where );		///< everything is checked here
Bool UALevels_mayBuild( const Player *player, const ThingTemplate *what );	///< a superweapon waits for the fifth level
void UALevels_deed( Player *player, Int points );														///< more than kills: a trench, help for a friend

Int UALevels_needs( Int level, Int rules );																	///< points of this level; rules = those of rank.ini, for the star

// ---- questions of the panel, they change nothing
Int UALevels_card( const Player *player, Int place );												///< card of his army, -1 = he has none
Int UALevels_level( const Player *player );																	///< 1 to 5
Real UALevels_part( const Player *player );																	///< way to the next level, 0 to 1
Int UALevels_grade( const Player *player, Int card );												///< 0 = not taken
Int UALevels_free( const Player *player );																	///< choices that wait
Int UALevels_wait( const Player *player, Int card );												///< frames until it may be used, 0 = now, -1 = not taken
UnicodeString UALevels_name( Int card );
UnicodeString UALevels_words( Int card );
UnicodeString UALevels_more( Int card, Int grade );													///< what this grade adds, grade 2 or 3
const char *UALevels_picture( Int card );
