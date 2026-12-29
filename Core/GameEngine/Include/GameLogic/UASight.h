// UA build, Rubizh map: woods, hills and rocks close the view (UASight.cpp), as in Dota. Woods hide what stands deeper than the first
// trees, nobody looks up onto a height from below. Whatever flies sees everything and is seen by everybody. Trees fall under heavy
// vehicles and for new buildings, then the view is open there. A switch of the lobby, the same for all players of the match.
#pragma once

#include "Lib/BaseType.h"
#include "Common/GameType.h"

#include <vector>

class GeometryInfo;
class Object;
class ThingTemplate;
class UASightGrid;
class Xfer;

/// which squares of the circle of a look are seen, one bit each in the order in which the circle is drawn. Empty = all of them
typedef std::vector<UnsignedInt> UASightBits;

// ---- game logic, the same on every computer
void UASight_reset();													///< no match: the fog of war works as in the stock game
void UASight_newGame( Bool wanted, Bool trees );						///< the ground and the map are loaded, the objects are not there yet
Bool UASight_on();
Bool UASight_isBlocked( const Object *viewer );							///< FALSE = sees over everything: aircraft, drones, radar scans
Int UASight_eye( const Object *viewer );								///< height of the eyes over the ground, for UASight_square
Bool UASight_square( const Coord3D *from, Int eye, Real midX, Real midY, Real size, Int clear = 0 );	///< clear: see UASightGrid::sees; is this square of the fog seen from there
Bool UASight_flies( const Object *obj );								///< it is over the trees, they do not hide it
Bool UASight_hides( const Object *viewer, const Object *target );		///< the woods or the ground hide the target from this one and from his side
UnsignedInt UASight_memory();											///< frames a place stays seen after the last look at it
void UASight_moved( const Object *unit );								///< heavy vehicles push trees over
void UASight_built( const Coord3D *pos, const GeometryInfo& geom, Real angle );
void UASight_logicUpdate();												///< those near fallen trees look around again
void UASight_xfer( Xfer *xfer );
Int UASight_eyeOfBuilding( const ThingTemplate *plan );					///< the same before it is built
Int UASight_eyeOfUnits();												///< the same for soldiers and vehicles on the ground
const UASightGrid& UASight_grid();										///< only to look at, for the picture: UASightView.h. Empty = no such map
Int UASight_treeCount();
Int UASight_treesNear( const Coord3D& at, Real reach );					///< standing ones
Int UASight_growth( const Coord3D& at, Real reach );					///< how well a machine is hidden there: a bush or reed counts 2, a standing tree 1
void UASight_trees( const Coord3D& at, Real reach, std::vector<Coord3D>& out );	///< the standing ones, always in the same order
Bool UASight_woodNear( const Coord3D& at, Real reach, Real close, Coord3D *wood );	///< the nearest place between two trees that stand so close
Bool UASight_treeFallen( Int i, Coord3D *at );
void UASight_count( Int squares, Int closed, Real ms );					///< for the self-test only
void UASight_print();
