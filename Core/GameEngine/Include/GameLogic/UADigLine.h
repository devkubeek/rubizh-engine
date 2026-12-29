// UA build, Rubizh map: the shape of a dug trench. The player draws a line, straight, broken or curved, and it is cut into links of up to
// UADigLink::MOST units with places for the men. The same code plans for the match (UADig.cpp) and for the outline at the pointer (UADigAim.cpp),
// so what is green there is what will be dug. It changes nothing and uses no random numbers.
#pragma once

#include <vector>

#include "Lib/BaseType.h"

class Player;

enum UADigNo { UADIG_FINE, UADIG_NO_ROAD, UADIG_NO_BASE, UADIG_NO_GATE, UADIG_NO_PLACE, UADIG_NO_TREE, UADIG_NO_MORE };

const Real UADIG_HALF = 11.0f;							///< half the width of the room in it
const Real UADIG_LIP = 6.8f;							///< the same as it is drawn (tools/dig/trench.py): here a man is over the edge
const Real UADIG_STEP = 12.0f;							///< from man to man

/// one link: a smooth curve through its knots. Who goes along it has the enemy on his right hand.
struct UADigLink
{
	enum { KNOTS = 9, PLACES = 5 };
	static constexpr Real LEAST = 36.0f, MOST = 60.0f;

	Coord2D knot[KNOTS + 2];									///< the first and the last lie beyond the ends: they give the direction there
	Real length;
	Coord2D middle;
	Real around;															///< nothing of it is farther from the middle

	void measure();
	void at( Real part, Coord2D *place, Coord2D *way ) const;		///< part 0 to 1; way = unit vector along it
	Coord3D stand( Int place ) const;					///< on the ground, for one man
	Real look( Int place ) const;							///< angle over the parapet
	Int places() const;
	Real aside( Real x, Real y, Real *along ) const;		///< distance from the line; along = 0 to length, below or above it beyond the ends
	Bool holds( Real x, Real y, Real more ) const;
};

/// what may not be near, gathered once for an order
struct UADigField
{
	struct Solid { Coord2D at; Real reach; UADigNo why; };
	struct Open { Coord2D at, way; const UADigLink *of; };			///< an end of a trench of the own side; way leads out of it
	std::vector<Solid> solids;
	std::vector<const UADigLink *> links;
	std::vector<Open> open;
	Region3D map;
};

struct UADigPlan
{
	struct Step { Coord2D at; UADigNo no; };
	std::vector<Step> steps;									///< every few units, as far as the men reach
	std::vector<UADigLink> links;
	Real good;																///< length that can be dug
	UADigNo why;															///< the first refusal
};

void UADigLine_field( const Player *player, const Coord2D& centre, Real reach, UADigField *field );
/// front = where the enemy is; snap = an open end of a trench as near as this is taken as the end of the line
void UADigLine_plan( const UADigField& field, std::vector<Coord2D> drawn, const Coord2D& front, Real most, Real snap, UADigPlan *plan );
/// towards the enemies that this player sees, else towards the other side; a unit vector
Coord2D UADigLine_front( const Player *player, const Coord2D& at );
/// how a line goes over the ground: height of its middle and the slope to the front
void UADigLine_ground( const Coord2D& at, const Coord2D& way, Real *height, Real *slope );
