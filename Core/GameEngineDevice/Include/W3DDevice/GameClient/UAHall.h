// UA build: the repair hall of the screen "Armies". Its light was reckoned beforehand (tools/armory/hall): a picture for every weather, thrown
// from the place of the camera onto the shape of the hall, so the view may rise and sink a little. The machine in it is drawn as ever.
#pragma once

#include "Lib/BaseType.h"
#include "WWMath/matrix3d.h"
#include "WWMath/vector3.h"

#include <vector>

struct IDirect3DBaseTexture8;
struct IDirect3DTexture8;

enum UAHallPass
{
	UAHALL_WHOLE,		// everything, the first thing that is drawn
	UAHALL_OVER,		// once more over the mirrored machine: water lets it through
	UAHALL_SHADE,		// without the sun, only where something nearer than the floor was marked in the depth
	UAHALL_AIR,			// light in the dust, added
	UAHALL_AIR_BEFORE,	// the same only on the machine
	UAHALL_LAMPS		// used by uaHallLamps
};

struct UAHallView { Matrix3D camera; Real tanX, tanY, close_, far_, reach; };		// reach: how far from the middle of the floor the machine goes

/// everything below is about one place: the repair hall for what drives, the yard for buildings (tools/armory/yard, pictures UA_Yard* of the same kind)
/// table: the same hall seen from the command table of the main screen (UATable.h); its camera never moves
enum UAPlace { UAPLACE_HALL, UAPLACE_YARD, UAPLACE_TABLE, UAPLACE_COUNT };
void uaHallPlace( UAPlace place );
Bool uaHallThere( UAPlace place );
void uaHallLeave();						///< the other places leave the memory

/// FALSE: there are no pictures of a hall in the game
Bool uaHallThere();
/// asks for the pictures of a weather; one becomes a texture at each call. FALSE: not all of them are there yet
Bool uaHallReady( Int weather );
/// cover: how much of it, for going over from one weather into another
void uaHallDraw( UAHallPass pass, Int weather, Real cover, const UAHallView& view );
/// what the headlights of the machine throw on floor, walls and things: added. power is about the light on a wall ten metres before it
struct UAHallLamp { Vector3 at, way; Real r, g, b, power; };
void uaHallLamps( const std::vector<UAHallLamp>& lamps, Int weather, const UAHallView& view );
Bool uaHallHasSun( Int weather );
Vector3 uaHallSun( Int weather );
/// what roof and walls leave of the sun, across its way through the middle (0, 0, 8): bars that are dark, in its own directions right and up
struct UAHallBar { Real left, low, right, high; };
const std::vector<UAHallBar>& uaHallBars( Int weather );
IDirect3DBaseTexture8 *uaHallRound( Int weather );
/// the pictures of other weathers leave the memory. wanted: the one that is being read for
void uaHallKeep( Int weather, Int other, Int wanted );
void uaHallRelease();

/// how far the pictures of the place reach at one unit away, to the side and up
void uaHallWide( Real& tanX, Real& tanY );
/// a picture with another one as its alpha; null: not there
IDirect3DTexture8 *uaHallSheet( const char *colors, const char *mask );

void uaHallCamera( Vector3& eye, Vector3& target );		///< from where the pictures are right
