// UA build, Rubizh map: the outline of the pontoon at the pointer. See UAPontoonAim.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/Mouse.h"
#include "GameClient/UABorders.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAPontoonAim.h"
#include "GameClient/UARange.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UAPontoon.h"

namespace
{
	const Real HALF = 28.0f, DECK = 6.0f, ROW = 20.0f;
	const Int ROWS_A_PICTURE = 6;									///< the river is looked through bit by bit, so no picture has to wait

	std::vector<UABorderLine> s_reach;
	Real s_row = -1.0f;														///< next height of the map, -1 = begin
	Bool s_fitted = FALSE;

	UAPontoonLine s_line;
	UAPontoonResult s_result = UAPONTOON_FAR;
	Coord3D s_asked;
	UnsignedInt s_when = 0;

	UABorderLine::Point point( Real x, Real y )
	{
		return { x, y, max(DECK, UARange_ground(x, y)) };
	}

	void lookOn()
	{
		Region3D map;
		TheTerrainLogic->getExtent(&map);
		if (s_row < 0.0f)
		{
			s_reach.clear();
			s_fitted = FALSE;
			s_row = ROW;
		}
		for (Int i = 0; i < ROWS_A_PICTURE && s_row < map.hi.y - ROW; ++i, s_row += ROW)
		{
			Coord3D middle;
			const Bool fits = UAPontoon_row(s_row, middle);
			if (fits)
			{
				if (!s_fitted)
				{
					s_reach.emplace_back();
					s_reach.back().closed = false;
					s_reach.back().colour = UABorderLine::FREE;
					s_reach.back().strong = 0.55f;
				}
				s_reach.back().at.push_back(point(middle.x, middle.y));
			}
			s_fitted = fits;
		}
	}

	/// a box from one end to the other, with a breath of colour inside
	UABorderLine outline( Real ax, Real ay, Real bx, Real by )
	{
		UABorderLine line;
		const Real length = max(1.0f, sqrtf(sqr(bx - ax) + sqr(by - ay))), dx = (bx - ax) / length, dy = (by - ay) / length;
		const Coord2D corner[5] = { { 0.0f, -HALF }, { length, -HALF }, { length, HALF }, { 0.0f, HALF }, { 0.0f, -HALF } };
		for (Int side = 0; side < 4; ++side)
		{
			const Coord2D &p = corner[side], &q = corner[side + 1];
			const Int steps = side % 2 ? 7 : max(2, (Int)(length / 8.0f));
			for (Int i = 0; i < steps; ++i)
			{
				const Real along = p.x + (q.x - p.x) * i / steps, aside = p.y + (q.y - p.y) * i / steps;
				const Real in = min(length - 14.0f, max(14.0f, along)), mid = min(HALF - 14.0f, max(14.0f - HALF, aside));
				line.at.push_back(point(ax + dx * along - dy * aside, ay + dy * along + dx * aside));
				line.inner.push_back(point(ax + dx * in - dy * mid, ay + dy * in + dx * mid));
			}
		}
		return line;
	}
}

void UAPontoonAim_lines( std::vector<UABorderLine>& lines )
{
	if (!UAHud_aimsPontoon() || !TheMouse || !TheMouse->getMouseStatus() || !TheTacticalView)
	{
		s_row = -1.0f;
		s_when = 0;
		return;
	}
	lookOn();
	for (const UABorderLine& l : s_reach)
	{
		if (l.at.size() < 2)
			continue;
		// the middle of the river jumps from row to row
		lines.push_back(l);
		std::vector<UABorderLine::Point>& p = lines.back().at;
		for (Int pass = 0; pass < 4; ++pass)
			for (size_t i = 1; i + 1 < p.size(); ++i)
				p[i].x = 0.25f * (p[i - 1].x + p[i + 1].x) + 0.5f * p[i].x;
	}

	Coord3D at;
	if (!TheTacticalView->screenToTerrain(&TheMouse->getMouseStatus()->pos, &at))
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (s_when == 0 || fabsf(at.x - s_asked.x) > 4.0f || fabsf(at.y - s_asked.y) > 4.0f || frame > s_when + LOGICFRAMES_PER_SECOND)
	{
		s_result = UAPontoon_find(at, s_line);
		s_asked = at;
		s_when = max(1u, frame);
	}
	const Bool fits = s_result == UAPONTOON_DONE;
	lines.push_back(fits ? outline(s_line.wx, s_line.wy, s_line.ex, s_line.ey) : outline(at.x - 110.0f, at.y, at.x + 110.0f, at.y));
	lines.back().colour = fits ? UABorderLine::FREE : UABorderLine::SHUT;
}
