// UA build, Rubizh map: bridges have health that only superweapons take (UABridgeHoles.cpp). The first one leaves holes: vehicles cross
// slowly. A second one soon after brings the bridge down with all that stands on it: slabs, vehicles and soldiers drop into the water. It
// mends itself hole by hole or slab by slab, and nothing harms it for a while after that. To take it out again: ON = FALSE there; FALLS = FALSE leaves the holes only.
#pragma once

#include "Lib/BaseType.h"

class Object;

Real UABridgeHoles_share( const Object *bridge );			///< the part of a hit on a bridge that comes through: none, but a superweapon is noted
Real UABridgeHoles_speed( const Object *obj );				///< share of the normal speed
Real UABridge_top( Real x, Real y );											///< height of what a strike meets there: the deck of a standing bridge, else the ground
ObjectID UABridgeHoles_near( const Coord3D& at, Real reach, Coord3D *deck );	///< the standing bridge or pontoon that can be blown up from there, none: INVALID_ID; deck: the place of it that is nearest
void UABridgeHoles_charge( ObjectID bridge, const Coord3D& at );	///< the charge of a sapper goes off: like one superweapon
void UABridgeHoles_logicUpdate();									///< once per logic frame
// drawing only
void UABridgeHoles_click( const ICoord2D *mouse );		///< the player has clicked there: a bridge shows its health
void UABridgeHoles_drawWorld();										///< every picture: the slabs of a fallen bridge, down and back again
void UABridgeHoles_draw();												///< every picture: the plate with health and time of the repair
