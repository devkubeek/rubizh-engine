// UA build, Rubizh map: infantry digs in. The button "Dig in" of every fighting soldier, then the player draws the trench with the mouse: straight,
// broken or curved. It is as long as the chosen men can hold, UADigLine.h cuts it into links of up to UADIG_MEN men. A click without a line, the button
// twice, and the bots: a trench where they stand. Trenches of one side whose ends meet are one line.
// Who stands in it takes UADIG_LESS percent less damage from bullets, shells and rockets. It does not help against drones, mortars, fire, poison, very heavy
// hits, and a tank of the enemy that drives over a link breaks that link. The way out is slow. An empty link falls in after UADIG_EMPTY, unless men stand
// in the link next to it. It is not a building: it blocks no way, nobody can aim at it, it sees nothing and earns nothing.
// Not to be mixed up with the trenches of the map (UATrench.h) and the trench that is built (UA_Okop): none of those is touched here.
// Game logic, the same on every computer: the order comes as MSG_UA_SHOP with UADIG_ORDER for the selected group and the corners of the line.
// The shape of a link is kept in the name of its object, so the links are found again after loading.
#pragma once

#include <vector>

#include "Lib/BaseType.h"
#include "GameLogic/UADigLine.h"

class AIGroup;
class DamageInfoInput;
class Matrix3D;
class Object;
class Player;

enum { UADIG_ORDER = 1060 };															///< number of the good, see UAShop.h
enum { UADIG_MEN = UADigLink::PLACES, UADIG_MOST = 6, UADIG_LESS = 50 };	///< men in one link, links of one player, percent
enum { UADIG_CORNERS = 24 };															///< of a drawn line, more are not sent
const UnsignedInt UADIG_WORK = 6 * LOGICFRAMES_PER_SECOND, UADIG_EMPTY = 60 * LOGICFRAMES_PER_SECOND;

// ---- game logic
void UADig_logicUpdate();
void UADig_order( Player *player, AIGroup *group, const std::vector<Coord3D>& line );		///< line empty or at zero: here
Real UADig_damage( const Object *victim, const DamageInfoInput& in, Real amount );	///< what comes through; with the smoke of the shop the better of the two counts
Real UADig_speed( const Object *obj );										///< share of the normal speed: climbing out is slow

Bool UADig_shelter( Object *man, Real reach );						///< under fire: the nearest free place in a trench of his player becomes his, and he goes there

// ---- questions, they change nothing
Bool UADig_on();																					///< our map, and the rules have the trench
Bool UADig_fits( const Object *obj );											///< a soldier who can dig
Bool UADig_holds( const Object *obj );										///< he stands in a trench that is ready
Bool UADig_has( const Object *obj );												///< he has a place in a trench, or is on his way to one
Bool UADig_stops( const DamageInfoInput& in );						///< a hit from the side that earth, walls and trees weaken: no drones, mortars, fire
Int UADig_left( const Object *obj );											///< frames until the trench he digs is ready, 0 = he does not dig
Bool UADig_busy( const Object *obj );											///< he goes to his trench, digs it or has a place in it
Int UADig_room( const Player *player );										///< links this player may still dig; empty ones give way
Real UADig_reach( const Player *player, Int men );				///< the longest line for so many men, 0 = none
void UADig_near( const Player *player, const Coord2D& at, Int men, UADigPlan *plan );		///< the trench that a click there gives; no links: plan->why says the reason
void UADig_links( Int side, std::vector<const UADigLink *> *links, std::vector<UADigField::Open> *open );		///< all links, and the open ends of this side
const WideChar *UADig_why( UADigNo no );									///< why not there, in words

/// for maps and outlines
struct UADigView { const UADigLink *link; Int side, player, men; Real grown; ObjectID trench; };		///< trench INVALID_ID: the men are on their way
void UADig_views( std::vector<UADigView>& all );

// ---- drawing only
Real UADig_height( Real x, Real y );										///< of a trench there, as wheels and tracks feel it: its floor and heaps lie above the ground of the game; 0 = none
struct UADigEdge
{
	Real in, off;																						///< how far inside its edge, below 0 beside it; how far from its middle line
	Real grown;																							///< 0 to 1
	Coord2D out;																						///< across, to the side on which he is or which he leaves
	Bool his, climbing;																			///< he has a place in it; he climbs out
};
Bool UADig_edge( const Object *obj, Real x, Real y, UADigEdge *edge );		///< the trench there or within a few units; FALSE = none
enum { UADIG_RINGS = 17 };																///< bones along the model UA_TrenchLink
struct UADigShape
{
	Matrix3D *ring;																					///< UADIG_RINGS places in the world: x to the front, y along, z up
	Real grown[UADIG_RINGS];																///< 0 = nothing to be seen, 1 = done
	Bool open[2];																						///< nothing goes on at this end: the heap that closes it
	Int number;																							///< to make them differ
};
Bool UADig_shape( const Object *trench, UADigShape *shape );
