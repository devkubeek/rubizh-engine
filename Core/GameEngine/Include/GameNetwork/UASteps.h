// UA build: a match over the network keeps its pace when one computer draws slowly.
// Every computer runs the same steps of the battle, 30 a second. A picture used to bring one step at most, so the computer with
// the fewest pictures a second slowed the battle down for everybody. Now it does several steps for one picture, as long as that
// costs little beside the drawing, and tells the others the pace it can really hold.
#pragma once

#include "Lib/BaseType.h"

enum { UASTEPS_MOST = 4 };						///< steps of the battle for one picture

void UASteps_reset();							///< a match begins
void UASteps_picture( Real restMs, Real stepMs, Int steps );	///< what a turn of the engine took: drawing and the rest, all steps together
Int UASteps_allowed();							///< steps that the next picture may bring, 1 on a computer that is busy with the battle itself
Int UASteps_pace( Int pictures );				///< steps a second that this computer can hold, 30 at most; pictures: drawn a second, used until something is measured
Int UASteps_held();								///< the same for the table of the players, 0 = not measured yet
Int UASteps_packetWaitMs();						///< orders and signs of life wait no longer than this for others to share their packet
void UASteps_state( Int pace, Int runAhead );	///< what the match runs with now, for the log
