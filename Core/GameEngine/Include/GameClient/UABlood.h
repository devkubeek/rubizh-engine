// UA build: blood on the ground where a man is hit, where he falls and where a wounded one is dragged. Only a picture: nothing of the match
// reads it. Few and dark, it fades after a while. "UABlood = no" in Options.ini or the box in the settings switches it off.
#pragma once

#include "Lib/BaseType.h"
#include "Common/GameType.h"

#include <deque>

class Object;
class OptionPreferences;

enum UABloodKind { UABLOOD_DROPS, UABLOOD_SPLASH, UABLOOD_POOL, UABLOOD_TRAIL };
enum { UABLOOD_GRID = 4 };								///< points along one side of a mark, each on the ground
enum { UABLOOD_TRAILS = 5, UABLOOD_PICTURES = UABLOOD_TRAIL + UABLOOD_TRAILS };		///< a trail is made of torn smears, no two next to each other alike

struct UABloodMark
{
	Real x[UABLOOD_GRID * UABLOOD_GRID], y[UABLOOD_GRID * UABLOOD_GRID], z[UABLOOD_GRID * UABLOOD_GRID];
	UABloodKind kind;
	Int picture;															///< 0 to UABLOOD_PICTURES - 1
	Real most;																///< 0 to 1: little is left of it on a hard road
	Real comes;																	///< frames until a trail is seen in full
	UnsignedInt born;												///< logic frame
};

void UABlood_add( const Object *man, UABloodKind kind, Real size );		///< size 1 = as large as a grown pool, about half a man
void UABlood_trail( const Object *man, const Coord3D& from, const Coord3D& to, Real share );		///< every few units of his way; share 1 = dragged on his back
void UABlood_walk();																								///< each logic frame: who has very little health left bleeds on his way

const std::deque<UABloodMark>& UABlood_marks();			///< empty while it is switched off
Real UABlood_strength( const UABloodMark& mark, Real frame );		///< 0 to 1: it comes, stays and goes

Bool UABlood_on();
void UABlood_load( const OptionPreferences &pref );
void UABlood_set( Bool on );
