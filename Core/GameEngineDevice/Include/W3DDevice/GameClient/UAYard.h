// UA build: the yard of the screen "Armies" where buildings stand. The camera walks round it, so it is a place with all its sides: the ground as two
// pictures from above, the things on it as one mesh with their light in a picture, and two rings that were seen from the middle: what stands tall round
// the yard, and the land with the sky behind it. All of it was reckoned beforehand (tools/armory/yard). UAHall.cpp hands over what concerns the yard.
#pragma once

#include "W3DDevice/GameClient/UAHall.h"

Bool uaYardThere();
Bool uaYardReady( Int weather );
void uaYardKeep( Int weather, Int other, Int wanted );
void uaYardRelease();
void uaYardCamera( Vector3& eye, Vector3& target );				///< from the side that is seen first
Vector3 uaYardSun( Bool evening );
const std::vector<UAHallBar>& uaYardBars( Bool evening );
IDirect3DBaseTexture8 *uaYardRound( Int weather );

/// one weather that goes over into another one: gone is the part of the new one
struct UAYardAir { Int before, now; Real gone; };
void uaYardMirrored( const UAYardAir& air, const UAHallView& view );	///< first: what the puddles show
void uaYardDraw( const UAYardAir& air, const UAHallView& view );		///< the yard itself, water lets through what is there already. Leaves the depth
void uaYardShade( const UAYardAir& air, const UAHallView& view );		///< the ground loses the sun where something above it was marked in the depth
void uaYardDim( Real much );											///< darker at the left, where the texts are, and under the row of pictures
