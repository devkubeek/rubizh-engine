// UA build, Rubizh map: the player looks for a place for the pontoon bridge. Its outline goes with the pointer along the river,
// green where it fits, red where the banks are too steep; a line in the river shows every stretch where one fits.
#pragma once

#include <vector>

struct UABorderLine;

void UAPontoonAim_lines( std::vector<UABorderLine>& lines );			///< for every picture, adds nothing unless somebody looks for a place
