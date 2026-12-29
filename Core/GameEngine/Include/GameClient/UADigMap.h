// UA build, Rubizh map: the trenches that infantry has dug, as lines on the minimap and on the command tablet, teeth towards the enemy.
// A picture on this computer only. It shows the trenches of the own side, and of the enemy those that were seen.
#pragma once

#include <vector>
#include "Lib/BaseType.h"

struct UADigView;

void UADigMap_known( std::vector<UADigView>& all, Bool nowOnly );		///< nowOnly: of the enemy only what is seen at this moment
/// least: a shorter line is drawn this long, in pixels; covered: the places on the screen that the lines take
void UADigMap_draw( const IRegion2D& map, const Region3D& world, Real thick, Real least, std::vector<IRegion2D> *covered = nullptr );
void UADigMap_sample( Real x, Real y, Real size, Int side );				///< one short line for a legend
