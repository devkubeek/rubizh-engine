// UA build, Rubizh map: while the player chooses a place for a drone or for a building that shoots, the ground shows what would be
// seen from there, as a ward of Dota does before it is set: bright = seen, dark = closed by woods and hills. The rules are those of
// the game (UASightGrid.h), on the same squares. Only a picture on this computer; it tells nothing about enemies, nor about trees
// that fell unseen.
#pragma once

#include <vector>

struct UASightView
{
	enum { STEP = 10 };					///< world units between two points of the net
	int wide = 0;						///< points along one side, 0 = nothing to draw
	float x = 0.0f, y = 0.0f;			///< the first point
	struct Point { float z, seen, shut; };		///< ground; 0..1 seen from there; 0..1 in reach but closed
	std::vector<Point> net;				///< wide * wide
	float power = 0.0f;					///< 0..1
};

class ThingTemplate;
struct Coord3D;

/// Show the sight from this place: ask again in every picture while the place is being chosen, before UASightView_update; it fades by
/// itself when nobody asks. eye = height of the eyes as in UASight.h; over = it sees over woods and hills, as aircraft do
void UASightView_ask( const Coord3D& at, float range, int eye, bool over );
/// the same for a building of this kind: range and height of the eyes are those it will have
void UASightView_askBuilding( const Coord3D& at, const ThingTemplate *plan );

/// Call once for every picture
const UASightView& UASightView_update();
