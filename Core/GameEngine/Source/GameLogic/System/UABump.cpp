// UA build, Rubizh map: craters and trenches under wheels and tracks, see UABump.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <vector>

#include "GameLogic/GameLogic.h"
#include "GameLogic/UABump.h"
#include "GameLogic/UADig.h"

namespace
{
	const Real SCORCH = 0.42f;					///< of the radius of a burnt mark: inside is the hole
	const Real RIM = 1.6f;							///< of the hole: there the thrown up earth ends
	const Real DEEP = 0.22f, STEP = 0.5f;	///< of the hole, and units: the edge
	const Real DEEPEST = 2.4f;					///< units
	const Real BROAD = 2.0f;						///< a wheel or track is no point: it finds a hole so far beside it
	const Real HEAP = 0.45f;						///< height of the rim, of the depth
	const Real LEAST = 2.6f;						///< a hole smaller than this is not felt
	const Real GOES = 15.0f;						///< seconds a crater that does not stay takes to go
	const Int MOST = 512;								///< as many as are drawn (W3DScorch.h); then the oldest goes

	const Int SIDE = 128;								///< cells of the map each way
	const Real CELL = 40.0f;						///< units

	struct Mark { Real x, y, hole, deep; UnsignedInt ends; };		///< ends: frame of the logic, 0 = it stays
	std::vector<Mark> s_marks;
	Int s_next = 0;
	std::vector<Short> s_cells[SIDE * SIDE];

	Int cellOf( Real at )
	{
		const Int c = REAL_TO_INT_FLOOR(at / CELL);
		return c < 0 ? 0 : c >= SIDE ? SIDE - 1 : c;
	}

	void enter( Int which, Bool in )
	{
		const Mark& m = s_marks[which];
		const Real reach = m.hole * RIM;
		for (Int j = cellOf(m.y - reach); j <= cellOf(m.y + reach); ++j)
			for (Int i = cellOf(m.x - reach); i <= cellOf(m.x + reach); ++i)
			{
				std::vector<Short>& cell = s_cells[j * SIDE + i];
				if (in)
					cell.push_back((Short)which);
				else
					cell.erase(std::remove(cell.begin(), cell.end(), (Short)which), cell.end());
			}
	}

	Real soft( Real t ) { return t * t * (3.0f - 2.0f * t); }
}

void UABump_clear()
{
	if (s_marks.empty())
		return;
	s_marks.clear();
	s_next = 0;
	for (std::vector<Short>& cell : s_cells)
		cell.clear();
}

void UABump_scorch( Real x, Real y, Real radius, Int type )
{
	if (type >= SCORCH_1 && type <= SCORCH_4)
		UABump_hole(x, y, radius * SCORCH, 0.0f);
}

void UABump_hole( Real x, Real y, Real hole, Real seconds )
{
	if (hole < LEAST)
		return;
	Mark m = { x, y, hole + BROAD, hole * DEEP + STEP, seconds > 0.0f && TheGameLogic ? TheGameLogic->getFrame() + (UnsignedInt)(seconds * LOGICFRAMES_PER_SECOND) : 0 };
	if (m.deep > DEEPEST)
		m.deep = DEEPEST;
	Int which = (Int)s_marks.size();
	if (which < MOST)
		s_marks.push_back(m);
	else
	{
		which = s_next;
		s_next = (s_next + 1) % MOST;
		enter(which, FALSE);
		s_marks[which] = m;
	}
	enter(which, TRUE);
}

Real UABump_height( Real x, Real y )
{
	// marks lie over each other: the deepest hole counts, not all of them together
	Real hole = 0.0f, rim = 0.0f;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (const Short which : s_cells[cellOf(y) * SIDE + cellOf(x)])
	{
		const Mark& m = s_marks[which];
		const Real far2 = sqr(x - m.x) + sqr(y - m.y);
		if (far2 >= sqr(m.hole * RIM))
			continue;
		if (m.ends && now >= m.ends)
			continue;
		const Real left = m.ends ? min(1.0f, (m.ends - now) / (GOES * LOGICFRAMES_PER_SECOND)) : 1.0f;
		const Real t = WWMath::Sqrt(far2) / m.hole;
		const Real h = left * m.deep * (t < 1.0f ? -1.0f + (1.0f + HEAP) * soft(t) : HEAP * (1.0f - soft((t - 1.0f) / (RIM - 1.0f))));
		hole = min(hole, h);
		rim = max(rim, h);
	}
	const Real dug = UADig_height(x, y);
	return dug > 0.0f ? dug : hole < 0.0f ? hole : rim;
}
