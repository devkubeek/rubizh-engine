// UA build: a building that goes up in stages (tools/stages) and the crane on its plot. Only drawing.
#pragma once

#include <vector>

#include "Lib/BaseType.h"

class HAnimClass;
class RenderObjClass;

struct UAStages						///< what one building under construction remembers
{
	const RenderObjClass *model = nullptr;	///< these numbers belong to it
	UnsignedInt at = 0;				///< time of the last picture, milliseconds
	Real percent = 0.0f;			///< of the work in the picture; follows that of the rules, which moves in steps
	Real pace = 0.0f;					///< percent a second, now
	Real turn = 0.0f, reach = 0.0f;				///< the crane now: way of the jib (radians), place of the trolley on it
	Real turnFrom = 0.0f, reachFrom = 0.0f, turnBy = 0.0f, reachBy = 0.0f;		///< the present move
	Real done = 0.0f, takes = 0.0f;				///< seconds of it that are over, and all of them; takes 0 = the crane stands
	Real rest = 0.0f;					///< seconds it still stands over its place

	enum Kind { STAYS, GONE, SINKS, GOODS };
	struct Piece { Int bone; Kind kind; Real when; };		///< when: of the sale, 0 to 1
	std::vector<Piece> sale;			///< of a building that is being sold
};

/// Shows the model `percent` ready at the time `now` (milliseconds of the drawing, stands still in a pause).
void UAStages_show( UAStages& stages, RenderObjClass *model, HAnimClass *work, Real percent, UnsignedInt now );

/// A building that is sold: no crane. Roof, walls and frame sink one after another from the top, the slab stays with the goods on it until the end.
/// height: of the building
void UAStages_sell( UAStages& stages, RenderObjClass *model, HAnimClass *work, Real percent, Real height, UnsignedInt now );
