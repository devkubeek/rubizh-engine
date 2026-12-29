// UA build: do two players have the same files of the match? The models of the armies screen may differ or be missing.
#pragma once

#include "Lib/BaseType.h"

/// Number of the set of files a match uses, the same on Mac and Windows; 0 = a build without a list (tests).
/// tools/ship/ship.py writes the list, Data\UAFiles.txt. A missing or changed archive gives a number nobody else has.
UnsignedInt UABattleFiles_id();
