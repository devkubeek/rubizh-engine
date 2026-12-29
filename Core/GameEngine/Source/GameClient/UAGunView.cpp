// UA build, Rubizh map: the green fields for guns, see UAGunView.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <map>
#include <vector>

#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/UAGunView.h"
#include "GameClient/UAHud.h"
#include "GameClient/UARange.h"
#include "GameClient/UAWeather.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UAGunField.h"
#include "GameLogic/UATraffic.h"

namespace
{
	const Int STEP = 20;					///< world units between two points
	const Int ROWS_A_PICTURE = 40;			///< a whole look takes six pictures
	const UnsignedInt AGAIN = 1200;			///< ms between two looks: the front moves, others build
	const Real FADE = 0.16f;				///< seconds
	const Int SMALLEST = 7;					///< points; a smaller spot is not worth a field
	const Real EDGE = 0.55f;				///< where the line runs between a free point (1) and a closed one (0)

	struct Ground { Real z; Byte known, bad; };
	struct Solid { Coord3D at; Real cs, sn, major, minor; };

	std::vector<Ground> s_ground;
	Int s_w = 0, s_h = 0;
	const ThingTemplate *s_plan = nullptr;	///< the picture and the look that is going on are for this one
	UAGunRule s_rule;
	std::vector<Solid> s_solids;
	std::vector<Byte> s_free;
	Int s_row = -1;							///< the look goes on from here; -1 = none is going on
	UnsignedInt s_looked = 0, s_ms = 0, s_frame = 0;
	Real s_power = 0.0f, s_wide = 0.0f;
	UAGunView s_view;
	std::vector<UABorderLine> s_lines;

	const Ground& ground( Int i, Int j )
	{
		Ground& g = s_ground[(size_t)j * s_w + i];
		if (!g.known)
		{
			const Real x = (Real)(i * STEP), y = (Real)(j * STEP);
			g.known = 1;
			g.z = UARange_ground(x, y);
			const PathfindCell *cell = TheAI->pathfinder()->getCell(LAYER_GROUND, (Int)REAL_TO_INT_FLOOR(x / PATHFIND_CELL_SIZE_F), (Int)REAL_TO_INT_FLOOR(y / PATHFIND_CELL_SIZE_F));
			g.bad = !cell || cell->getType() == PathfindCell::CELL_WATER || cell->getType() == PathfindCell::CELL_CLIFF || cell->getType() == PathfindCell::CELL_IMPASSABLE;
		}
		return g;
	}

	void begin( const ThingTemplate *plan, Int side )
	{
		s_plan = plan;
		s_wide = plan->getTemplateGeometryInfo().getBoundingCircleRadius();
		UAGunField_rule(plan, side, &s_rule);
		s_solids.clear();
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->isEffectivelyDead() || !(obj->isKindOf(KINDOF_STRUCTURE) || obj->isKindOf(KINDOF_IMMOBILE)) || obj->isKindOf(KINDOF_SHRUBBERY))
				continue;
			const GeometryInfo& g = obj->getGeometryInfo();
			const Real more = UATraffic_border(obj), major = g.getMajorRadius(), minor = g.getGeomType() == GEOMETRY_BOX ? g.getMinorRadius() : major;
			if (major < 4.0f && more == 0.0f)
				continue;
			const Real angle = obj->getOrientation();
			s_solids.push_back(Solid{ *obj->getPosition(), cosf(angle), sinf(angle), major + more, minor + more });
		}
		s_free.assign((size_t)s_w * s_h, 0);
		s_row = 0;
	}

	Bool freeAt( Int i, Int j, Int player )
	{
		Coord3D at;
		at.set((Real)(i * STEP), (Real)(j * STEP), 0.0f);
		if (UAGunField_home(at.x, at.y, s_rule.side) || s_rule.at(at) != UAGUN_FREE)
			return FALSE;
		const Int r = max(1, (Int)REAL_TO_INT(s_wide * 0.75f / STEP));
		if (i < r + 2 || j < r + 2 || i >= s_w - r - 2 || j >= s_h - r - 2)
			return FALSE;
		Real lo = 1e9f, hi = -1e9f;
		for (Int b = -r; b <= r; b += r)
			for (Int a = -r; a <= r; a += r)
			{
				const Ground& g = ground(i + a, j + b);
				if (g.bad)
					return FALSE;
				lo = min(lo, g.z);
				hi = max(hi, g.z);
			}
		if (hi - lo > TheGlobalData->m_allowedHeightVariationForBuilding)
			return FALSE;
		for (const Solid& s : s_solids)
		{
			const Real dx = at.x - s.at.x, dy = at.y - s.at.y;
			if (fabsf(dx * s.cs + dy * s.sn) < s.major + s_wide * 0.8f && fabsf(dy * s.cs - dx * s.sn) < s.minor + s_wide * 0.8f)
				return FALSE;
		}
		return ThePartitionManager->getShroudStatusForPlayer(player, &at) == CELLSHROUD_CLEAR;
	}

	/// spots that are too small go
	void dropSmall()
	{
		std::vector<Byte> done(s_free.size(), 0);
		std::vector<Int> spot;
		for (Int k = 0; k < (Int)s_free.size(); ++k)
		{
			if (!s_free[k] || done[k])
				continue;
			spot.assign(1, k);
			done[k] = 1;
			for (size_t q = 0; q < spot.size(); ++q)
				for (Int to : { spot[q] - 1, spot[q] + 1, spot[q] - s_w, spot[q] + s_w })		// never at the edge of the map, see freeAt
					if (s_free[to] && !done[to])
					{
						done[to] = 1;
						spot.push_back(to);
					}
			if ((Int)spot.size() < SMALLEST)
				for (Int at : spot)
					s_free[at] = 0;
		}
	}

	/// the finished look becomes the picture: soft cells and a line round every field
	void weave()
	{
		dropSmall();
		std::vector<Real> v(s_free.size(), 0.0f);
		for (Int j = 1; j + 1 < s_h; ++j)
			for (Int i = 1; i + 1 < s_w; ++i)
			{
				const Byte *f = &s_free[(size_t)j * s_w + i];
				const Int sum = 4 * f[0] + 2 * (f[-1] + f[1] + f[-s_w] + f[s_w]) + f[-s_w - 1] + f[-s_w + 1] + f[s_w - 1] + f[s_w + 1];
				v[(size_t)j * s_w + i] = sum / 16.0f;
			}

		s_view.cells.clear();
		s_lines.clear();
		// marching squares; a point of the line is named by the edge of the net it lies on: node * 2 + (0 along x, 1 along y)
		struct Joint { Real x, y; Int to[2]; Int n; };
		std::map<Int, Joint> joints;
		for (Int j = 0; j + 1 < s_h; ++j)
			for (Int i = 0; i + 1 < s_w; ++i)
			{
				const Int k = j * s_w + i;
				const Real c[4] = { v[k], v[k + 1], v[k + s_w], v[k + s_w + 1] };
				if (c[0] + c[1] + c[2] + c[3] <= 0.0f)
					continue;
				UAGunView::Cell cell;
				for (Int q = 0; q < 4; ++q)
				{
					const Int a = i + (q & 1), b = j + (q >> 1);
					const Real t = min(1.0f, max(0.0f, (c[q] - 0.3f) / 0.4f));
					cell.at[q].x = (Real)(a * STEP);
					cell.at[q].y = (Real)(b * STEP);
					cell.at[q].z = ground(a, b).z;
					cell.at[q].v = t * t * (3.0f - 2.0f * t);
				}
				s_view.cells.push_back(cell);

				const Bool in[4] = { c[0] > EDGE, c[1] > EDGE, c[2] > EDGE, c[3] > EDGE };
				Int cut[4], n = 0;
				const auto edge = [&]( Int p, Int q, Int name )
				{
					if (in[p] == in[q])
						return;
					const Real t = (EDGE - c[p]) / (c[q] - c[p]);
					const Real x = (Real)STEP * (i + (p & 1) + ((q & 1) - (p & 1)) * t), y = (Real)STEP * (j + (p >> 1) + ((q >> 1) - (p >> 1)) * t);
					joints.insert(std::make_pair(name, Joint{ x, y, { -1, -1 }, 0 }));
					cut[n++] = name;
				};
				edge(0, 1, k * 2);					// round the cell, so that neighbours in the list belong together
				edge(1, 3, (k + 1) * 2 + 1);
				edge(3, 2, (k + s_w) * 2);
				edge(2, 0, k * 2 + 1);
				const auto join = [&]( Int a, Int b )
				{
					Joint& p = joints[a];
					Joint& q = joints[b];
					if (p.n < 2 && q.n < 2)
					{
						p.to[p.n++] = b;
						q.to[q.n++] = a;
					}
				};
				if (n == 2)
					join(cut[0], cut[1]);
				else if (n == 4)					// two corners that touch: each has its own line
				{
					const Int first = in[0] ? 3 : 0;
					join(cut[first], cut[(first + 1) % 4]);
					join(cut[(first + 2) % 4], cut[(first + 3) % 4]);
				}
			}

		while (!joints.empty())
		{
			std::vector<UABorderLine::Point> way;
			Int at = joints.begin()->first;
			while (at >= 0)
			{
				const std::map<Int, Joint>::iterator it = joints.find(at);
				if (it == joints.end())
					break;
				const Joint joint = it->second;
				joints.erase(it);
				way.push_back(UABorderLine::Point{ joint.x, joint.y, 0.0f });
				at = joint.n > 0 && joints.count(joint.to[0]) ? joint.to[0] : joint.n > 1 && joints.count(joint.to[1]) ? joint.to[1] : -1;
			}
			const size_t n = way.size();
			if (n < 6)
				continue;
			UABorderLine line;
			line.colour = UABorderLine::FREE;
			for (size_t i = 0; i < n; ++i)			// no corners of the net
			{
				const UABorderLine::Point &a = way[(i + n - 1) % n], &b = way[i], &c = way[(i + 1) % n];
				const Real x = 0.25f * a.x + 0.5f * b.x + 0.25f * c.x, y = 0.25f * a.y + 0.5f * b.y + 0.25f * c.y;
				line.at.push_back(UABorderLine::Point{ x, y, UARange_ground(x, y) });
			}
			s_lines.push_back(line);
		}
	}

	void forget()
	{
		s_plan = nullptr;
		s_ground.clear();
		s_view.cells.clear();
		s_lines.clear();
		s_power = s_view.power = 0.0f;
		s_row = -1;
		s_looked = 0;
	}
}

const UAGunView& UAGunView_update()
{
	const UnsignedInt ms = timeGetTime();
	const Real passed = min(0.1f, (ms - s_ms) / 1000.0f);
	s_ms = ms;
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!me || !UAWeather_active() || !TheTerrainLogic || !ThePartitionManager || TheGameLogic->isInShellGame() || TheGameLogic->getFrame() < s_frame)
	{
		if (!s_ground.empty())
			forget();
		s_frame = 0;
		return s_view;
	}
	s_frame = TheGameLogic->getFrame();

	Coord3D at;
	const ThingTemplate *plan = UABorders_active() ? UABorders_plan(&at) : nullptr;
	const Int side = UAHud_side(me);
	const Bool wanted = plan && side != 0 && UAGunField_rules(plan) && UAGunField_count(me) < UAGunField_most(me) && UAGunField_wait(me) == 0;
	if (wanted)
	{
		if (s_ground.empty())
		{
			Region3D all;
			TheTerrainLogic->getExtent(&all);
			s_w = (Int)REAL_TO_INT_FLOOR(all.hi.x / STEP) + 1;
			s_h = (Int)REAL_TO_INT_FLOOR(all.hi.y / STEP) + 1;
			s_ground.assign((size_t)s_w * s_h, Ground{ 0.0f, 0, 0 });
		}
		if (plan != s_plan)
		{
			s_view.cells.clear();
			s_lines.clear();
			s_power = 0.0f;
			begin(plan, side);
		}
		else if (s_row < 0 && ms - s_looked > AGAIN)
			begin(plan, side);
		if (s_row >= 0)
		{
			const Int to = min(s_h, s_row + ROWS_A_PICTURE);
			for (; s_row < to; ++s_row)
				for (Int i = 0; i < s_w; ++i)
					s_free[(size_t)s_row * s_w + i] = freeAt(i, s_row, me->getPlayerIndex()) ? 1 : 0;
			if (s_row >= s_h)
			{
				weave();
				s_row = -1;
				s_looked = ms;
			}
		}
	}
	const Bool shown = wanted && !s_view.cells.empty();
	s_power = shown ? min(1.0f, s_power + passed / FADE) : max(0.0f, s_power - passed / FADE);
	s_view.power = s_power * s_power * (3.0f - 2.0f * s_power);
	if (!wanted && s_power <= 0.0f)
	{
		s_view.cells.clear();
		s_lines.clear();
		s_plan = nullptr;
		s_row = -1;
	}
	return s_view;
}

void UAGunView_lines( std::vector<UABorderLine>& out )
{
	if (s_power <= 0.0f)
		return;
	for (const UABorderLine& line : s_lines)
	{
		out.push_back(line);
		out.back().strong = 0.75f * s_view.power;
	}
}
