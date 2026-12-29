// UA build, Rubizh map: the green fields where a gun may stand out on the map, shown while its place is being chosen. The rules are in
// GameLogic/UAGunField.h; roads, rocks, water, slopes and buildings are left out of the fields here, so what is green can be built on.
// Only a picture on this computer.
#pragma once

#include <vector>
#include "GameClient/UABorders.h"

struct UAGunView
{
	struct Corner { float x, y, z, v; };	///< v: 0..1 how green
	struct Cell { Corner at[4]; };
	std::vector<Cell> cells;				///< empty = nothing to draw
	float power = 0.0f;						///< 0..1, comes and goes softly
};

const UAGunView& UAGunView_update();		///< call once for every picture
void UAGunView_lines( std::vector<UABorderLine>& out );
