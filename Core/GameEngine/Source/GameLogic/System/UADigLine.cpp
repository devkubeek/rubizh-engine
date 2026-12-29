// UA build, Rubizh map: the shape of a dug trench, see UADigLine.h.
// Called by the game logic: runs the same way on every computer.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>

#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "GameClient/UAHud.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UABase.h"
#include "GameLogic/UACover.h"
#include "GameLogic/UADig.h"
#include "GameLogic/UADigLine.h"
#include "GameLogic/UAMud.h"
#include "GameLogic/UASight.h"
#include "WWMath/wwmath.h"

namespace
{
	const Real FROM_GATE = 350.0f, FROM_FORT = 125.0f, APART = 44.0f, FROM_TREE = 15.0f;
	const Real UNEVEN = 1.6f, ACROSS = 0.32f, ALONG = 0.5f;					///< the middle over the edges; slopes
	const Real FINE_STEP = 3.0f;
	const size_t CHECK = 2;													///< the line is worked in steps of FINE_STEP, every CHECK-th is asked for the ground
	const Real TIGHT = 24.0f;																				///< smallest radius: the parapets of a sharper bend would run into each other
	const Real LOOP = 60.0f;

	Coord2D point( Real x, Real y ) { Coord2D p; p.x = x; p.y = y; return p; }
	Real apart( const Coord2D& a, const Coord2D& b ) { return WWMath::Sqrtf(sqr(a.x - b.x) + sqr(a.y - b.y)); }
	Coord2D unit( Real x, Real y )
	{
		const Real length = WWMath::Sqrtf(x * x + y * y);
		return length > 0.001f ? point(x / length, y / length) : point(1.0f, 0.0f);
	}

	/// the same line in equal steps
	std::vector<Coord2D> evenly( const std::vector<Coord2D>& line, Real step )
	{
		std::vector<Coord2D> out(1, line.front());
		Real left = step;
		for (size_t i = 1; i < line.size(); ++i)
		{
			Coord2D from = line[i - 1];
			Real way = apart(from, line[i]);
			while (way >= left)
			{
				const Real part = left / way;
				from = point(from.x + (line[i].x - from.x) * part, from.y + (line[i].y - from.y) * part);
				out.push_back(from);
				way -= left;
				left = step;
			}
			left -= way;
		}
		return out;
	}

	Real lengthOf( const std::vector<Coord2D>& line )
	{
		Real sum = 0.0f;
		for (size_t i = 1; i < line.size(); ++i)
			sum += apart(line[i - 1], line[i]);
		return sum;
	}

	/// bends sharper than TIGHT give way, the rest stays as it was drawn
	void smooth( std::vector<Coord2D>& line, size_t firstFree, size_t lastFree )
	{
		const Real most = FINE_STEP * FINE_STEP / TIGHT;							// how far the middle of three may stand off, times two
		for (Int pass = 0; pass < 160; ++pass)
		{
			Bool sharp = FALSE;
			const std::vector<Coord2D> was = line;
			for (size_t i = firstFree; i + firstFree < line.size() && i <= lastFree; ++i)
			{
				if (i == 0 || i + 1 >= line.size())
					continue;
				const Real x = was[i - 1].x + was[i + 1].x - 2.0f * was[i].x, y = was[i - 1].y + was[i + 1].y - 2.0f * was[i].y;
				if (x * x + y * y <= most * most)
					continue;
				sharp = TRUE;
				line[i].x += 0.25f * x;
				line[i].y += 0.25f * y;
			}
			if (!sharp)
				break;
		}
	}

	/// Things baked into the scenery of the map: concrete teeth, wire, wrecks, stones. No object of the rules tells of them, so a table does,
	/// tools/dig/solids.py; the file is part of the game, the same on every computer.
	struct Baked
	{
		Int cell = 0, w = 0, h = 0;
		std::vector<UnsignedByte> bits;
		Bool read = FALSE;

		void load()
		{
			read = TRUE;
			File *file = TheFileSystem->openFile("Data\\UA\\DigSolids.bin", File::READ | File::BINARY);
			if (!file)
				return;
			const Int size = file->size();
			char *all = file->readEntireAndClose();
			Int head[4] = { 0, 0, 0, 0 };
			if (all && size > (Int)sizeof(head))
				memcpy(head, all, sizeof(head));
			if (!memcmp(head, "UADS", 4) && head[1] > 0 && head[2] > 0 && head[3] > 0 && head[2] < 8192 && head[3] < 8192 && size >= (Int)sizeof(head) + (head[2] * head[3] + 7) / 8)
			{
				bits.assign((const UnsignedByte *)all + sizeof(head), (const UnsignedByte *)all + size);
				cell = head[1];
				w = head[2];
				h = head[3];
			}
			delete [] all;
		}

		Bool near_( const Coord2D& at, Real reach )
		{
			if (!read)
				load();
			AsciiString map = TheGlobalData->m_mapName;
			map.toLower();
			if (!cell || !strstr(map.str(), "ua rubizh 2"))
				return FALSE;
			const Int x0 = max(0, (Int)REAL_TO_INT_FLOOR((at.x - reach) / cell)), x1 = min(w - 1, (Int)REAL_TO_INT_FLOOR((at.x + reach) / cell));
			const Int y0 = max(0, (Int)REAL_TO_INT_FLOOR((at.y - reach) / cell)), y1 = min(h - 1, (Int)REAL_TO_INT_FLOOR((at.y + reach) / cell));
			for (Int y = y0; y <= y1; ++y)
				for (Int x = x0; x <= x1; ++x)
				{
					const Int i = y * w + x;
					if ((bits[i >> 3] >> (i & 7) & 1) && sqr((x + 0.5f) * cell - at.x) + sqr((y + 0.5f) * cell - at.y) < sqr(reach))
						return TRUE;
				}
			return FALSE;
		}
	};
	Baked s_baked;

	UADigNo ask( const UADigField& field, const Coord2D& at, const Coord2D& way, const UADigLink *joined )
	{
		if (at.x < field.map.lo.x + 60.0f || at.y < field.map.lo.y + 60.0f || at.x > field.map.hi.x - 60.0f || at.y > field.map.hi.y - 60.0f)
			return UADIG_NO_PLACE;
		const Bool east = UABase::east(at.x);
		if (UABase::inside(at.x, at.y, east) || UABase::yard(at.x, at.y, east))
			return UADIG_NO_BASE;
		for (const UADigField::Solid& s : field.solids)
			if (sqr(s.at.x - at.x) + sqr(s.at.y - at.y) < sqr(s.reach))
				return s.why;
		for (const UADigLink *l : field.links)
			if (l != joined && sqr(l->middle.x - at.x) + sqr(l->middle.y - at.y) < sqr(l->around + APART) && l->holds(at.x, at.y, APART - UADIG_HALF))
				return UADIG_NO_PLACE;
		if (s_baked.near_(at, UADIG_HALF + 2.0f))
			return UADIG_NO_PLACE;
		Real height[3];
		for (Int k = -1; k <= 1; ++k)
		{
			const Real x = at.x + way.y * UADIG_HALF * k, y = at.y - way.x * UADIG_HALF * k;
			if (!UAMud_soft(x, y))
				return UADIG_NO_ROAD;
			if (TheTerrainLogic->isCliffCell(x, y) || TheTerrainLogic->isUnderwater(x, y))
				return UADIG_NO_PLACE;
			height[k + 1] = TheTerrainLogic->getGroundHeight(x, y);
		}
		Coord3D place;
		place.set(at.x, at.y, height[1]);
		if (UASight_treesNear(place, FROM_TREE) > 0)
			return UADIG_NO_TREE;
		if (fabsf(height[2] - height[0]) > 2.0f * UADIG_HALF * ACROSS || fabsf(height[1] - 0.5f * (height[0] + height[2])) > UNEVEN)
			return UADIG_NO_PLACE;
		const Real ahead = TheTerrainLogic->getGroundHeight(at.x + way.x * 6.0f, at.y + way.y * 6.0f), behind = TheTerrainLogic->getGroundHeight(at.x - way.x * 6.0f, at.y - way.y * 6.0f);
		if (fabsf(ahead - behind) > 12.0f * ALONG)
			return UADIG_NO_PLACE;
		return TheTerrainLogic->getHighestLayerForDestination(&place) == LAYER_GROUND ? UADIG_FINE : UADIG_NO_PLACE;		// nor under a bridge
	}
}

//-------------------------------------------------------------------------------------------------
void UADigLink::at( Real part, Coord2D *place, Coord2D *way ) const
{
	const Real where = max(0.0f, min(1.0f, part)) * (KNOTS - 1);
	const Int i = min((Int)where, KNOTS - 2);
	const Real t = where - i;
	const Coord2D &a = knot[i], &b = knot[i + 1], &c = knot[i + 2], &d = knot[i + 3];
	const Coord2D k1 = point(0.5f * (c.x - a.x), 0.5f * (c.y - a.y)), k2 = point(a.x - 2.5f * b.x + 2.0f * c.x - 0.5f * d.x, a.y - 2.5f * b.y + 2.0f * c.y - 0.5f * d.y),
		k3 = point(1.5f * (b.x - c.x) + 0.5f * (d.x - a.x), 1.5f * (b.y - c.y) + 0.5f * (d.y - a.y));
	if (place)
		*place = point(b.x + t * (k1.x + t * (k2.x + t * k3.x)), b.y + t * (k1.y + t * (k2.y + t * k3.y)));
	if (way)
		*way = unit(k1.x + t * (2.0f * k2.x + t * 3.0f * k3.x), k1.y + t * (2.0f * k2.y + t * 3.0f * k3.y));
}

void UADigLink::measure()
{
	length = 0.0f;
	middle = knot[(KNOTS + 1) / 2];
	around = 0.0f;
	for (Int i = 1; i <= KNOTS; ++i)
	{
		around = max(around, apart(middle, knot[i]));
		if (i > 1)
			length += apart(knot[i - 1], knot[i]);
	}
}

Int UADigLink::places() const { return max(3, min((Int)PLACES, (Int)(length / UADIG_STEP + 0.5f))); }

Coord3D UADigLink::stand( Int place ) const
{
	Coord2D p;
	at((place + 0.5f) / places(), &p, nullptr);
	Coord3D out;
	out.set(p.x, p.y, TheTerrainLogic->getGroundHeight(p.x, p.y));
	return out;
}

Real UADigLink::look( Int place ) const
{
	Coord2D way;
	at((place + 0.5f) / places(), nullptr, &way);
	return WWMath::Atan2f(-way.x, way.y);
}

Real UADigLink::aside( Real x, Real y, Real *along ) const
{
	Real best = 1.0e10f, where = 0.0f, gone = 0.0f;
	for (Int i = 1; i < KNOTS; ++i)
	{
		const Coord2D &a = knot[i], &b = knot[i + 1];
		const Real size = max(0.01f, apart(a, b)), dx = (b.x - a.x) / size, dy = (b.y - a.y) / size;
		const Real u = (x - a.x) * dx + (y - a.y) * dy, v = fabsf((x - a.x) * dy - (y - a.y) * dx);
		const Real in = max(0.0f, min(size, u)), away = WWMath::Sqrtf(v * v + sqr(u - in));
		if (away < best)
		{
			best = away;
			// beyond an end of the whole line it goes on straight
			const Bool out = (i == 1 && u < 0.0f) || (i == KNOTS - 1 && u > size);
			where = gone + (out ? u : in);
			if (out)
				best = v;
		}
		gone += size;
	}
	if (along)
		*along = where;
	return best;
}

Bool UADigLink::holds( Real x, Real y, Real more ) const
{
	if (sqr(x - middle.x) + sqr(y - middle.y) > sqr(around + UADIG_HALF + more + 2.0f))
		return FALSE;
	Real along;
	return aside(x, y, &along) <= UADIG_HALF + more && along >= -more && along <= length + more;
}

//-------------------------------------------------------------------------------------------------
Coord2D UADigLine_front( const Player *player, const Coord2D& at )
{
	const Int side = UAHud_side(player);
	Real x = 0.0f, y = 0.0f;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		const Coord3D *p = obj->getPosition();
		if (sqr(p->x - at.x) + sqr(p->y - at.y) > sqr(450.0f) || !(obj->isKindOf(KINDOF_VEHICLE) || obj->isKindOf(KINDOF_INFANTRY) || obj->isKindOf(KINDOF_STRUCTURE)) || !obj->isKindOf(KINDOF_CAN_ATTACK)
			|| obj->isKindOf(KINDOF_AIRCRAFT) || obj->isEffectivelyDead() || UAHud_sideOfObject(obj) != 3 - side
			|| obj->getShroudedStatus(player->getPlayerIndex()) > OBJECTSHROUD_PARTIAL_CLEAR || (obj->testStatus(OBJECT_STATUS_STEALTHED) && !obj->testStatus(OBJECT_STATUS_DETECTED)))
			continue;
		const Real dx = p->x - at.x, dy = p->y - at.y, d2 = max(400.0f, dx * dx + dy * dy);
		x += dx / d2;
		y += dy / d2;
	}
	return fabsf(x) + fabsf(y) < 0.0005f ? point(side == 1 ? 1.0f : -1.0f, 0.0f) : unit(x, y);
}

void UADigLine_field( const Player *player, const Coord2D& centre, Real reach, UADigField *field )
{
	const Int side = UAHud_side(player);
	TheTerrainLogic->getExtent(&field->map);
	field->solids.clear();
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		const Coord3D *p = obj->getPosition();
		if (!(obj->isKindOf(KINDOF_STRUCTURE) || obj->isKindOf(KINDOF_CAN_SEE_THROUGH_STRUCTURE)) || obj->isEffectivelyDead() || obj->isDestroyed() || sqr(p->x - centre.x) + sqr(p->y - centre.y) > sqr(reach + FROM_GATE))
			continue;
		const AsciiString& name = obj->getTemplate()->getName();
		UADigField::Solid s = { point(p->x, p->y), obj->getGeometryInfo().getBoundingCircleRadius() + UADIG_HALF + 8.0f, UADIG_NO_PLACE };
		if (name.startsWith("UA_RubizhGateFort") && UAHud_sideOfObject(obj) != side)
		{
			s.reach = FROM_GATE;
			s.why = UADIG_NO_GATE;
		}
		else if (name.startsWith("UA_Rubizh"))
			s.reach = max(s.reach, FROM_FORT);
		field->solids.push_back(s);
	}
	// wrecks, heaps, rocks and fences that only the cover knows: circles along the long side of each
	std::vector<UACoverWall> walls;
	Coord3D here;
	here.set(centre.x, centre.y, 0.0f);
	UACover_scenery(here, reach + 40.0f, walls);
	for (const UACoverWall& o : walls)
	{
		const Bool deep = o.major >= o.minor;
		const Real wide = deep ? o.minor : o.major, more = max(o.major, o.minor) - wide;
		const Int n = 1 + (Int)REAL_TO_INT_CEIL(more / 4.0f);
		for (Int i = 0; i <= n; ++i)
		{
			const Real t = more * (2.0f * i / n - 1.0f);
			const UADigField::Solid s = { point(o.at.x + t * (deep ? o.c : -o.s), o.at.y + t * (deep ? o.s : o.c)), wide + UADIG_HALF + 1.0f, UADIG_NO_PLACE };
			field->solids.push_back(s);
		}
	}
	UADig_links(side, &field->links, &field->open);
}

void UADigLine_plan( const UADigField& field, std::vector<Coord2D> line, const Coord2D& front, Real most, Real snap, UADigPlan *plan )
{
	plan->steps.clear();
	plan->links.clear();
	plan->good = 0.0f;
	plan->why = UADIG_FINE;
	if (line.size() < 2 || most < UADigLink::LEAST - 0.5f)
		return;

	// the ends take hold of open ends that are there
	const UADigLink *joined[2] = { nullptr, nullptr };
	Coord2D out[2];
	for (Int e = 0; e < 2; ++e)
	{
		const Coord2D tip = e ? line.back() : line.front(), other = e ? line.front() : line.back(), in = unit(other.x - tip.x, other.y - tip.y);
		Real best = snap;
		for (const UADigField::Open& o : field.open)
		{
			const Real far_ = apart(o.at, tip);
			if (far_ < best && o.of != joined[0] && o.way.x * in.x + o.way.y * in.y > -0.2f && apart(o.at, other) > UADigLink::LEAST)
			{
				best = far_;
				joined[e] = o.of;
				out[e] = o.way;
				(e ? line.back() : line.front()) = o.at;
			}
		}
	}
	// it leaves the old trench straight on
	if (joined[0])
		line.insert(line.begin() + 1, point(line[0].x + out[0].x * 9.0f, line[0].y + out[0].y * 9.0f));
	if (joined[1])
		line.insert(line.end() - 1, point(line.back().x + out[1].x * 9.0f, line.back().y + out[1].y * 9.0f));

	line = evenly(line, FINE_STEP);
	const size_t n0 = line.size();
	if (n0 < 4)
		return;
	smooth(line, joined[0] ? 3 : 1, joined[1] ? n0 - 4 : n0 - 2);
	line = evenly(line, FINE_STEP);

	// every step: may one dig there? The men reach as far as the good ones go.
	std::vector<UADigNo> no;
	const Real whole = (line.size() - 1) * FINE_STEP;
	Real good = 0.0f;
	size_t last = 0;
	for (size_t i = 0; i < line.size(); ++i)
	{
		const Coord2D &a = line[i ? i - 1 : 0], &b = line[min(i + 1, line.size() - 1)];
		const Coord2D way = unit(b.x - a.x, b.y - a.y);
		UADigNo why = i % CHECK && !no.empty() ? no.back() : UADIG_FINE;
		if (i % CHECK == 0)
		{
			const Real gone = i * FINE_STEP;
			why = ask(field, line[i], way, gone < 50.0f ? joined[0] : whole - gone < 50.0f ? joined[1] : nullptr);
			for (size_t k = 0; why == UADIG_FINE && (i - k) * FINE_STEP > LOOP; k += 3)		// it may not run into itself
				if (apart(line[i], line[k]) < APART)
					why = UADIG_NO_PLACE;
		}
		if (why == UADIG_FINE && i > 0)
		{
			if (good + FINE_STEP > most + 0.5f)
				break;
			good += FINE_STEP;
		}
		no.push_back(why);
		last = i;
		if (why != UADIG_FINE && plan->why == UADIG_FINE)
			plan->why = why;
	}
	line.resize(last + 1);

	// who goes along it has the enemy on his right hand
	Real turn = 0.0f;
	for (size_t i = 1; i < line.size(); ++i)
		turn += (line[i].y - line[i - 1].y) * front.x - (line[i].x - line[i - 1].x) * front.y;
	if (turn < 0.0f)
	{
		std::reverse(line.begin(), line.end());
		std::reverse(no.begin(), no.end());
		std::swap(joined[0], joined[1]);
	}

	for (size_t from = 0; from < line.size(); )
	{
		if (no[from] != UADIG_FINE)
		{
			++from;
			continue;
		}
		size_t to = from;
		while (to + 1 < line.size() && no[to + 1] == UADIG_FINE)
			++to;
		const Real size = (to - from) * FINE_STEP;
		if (size < UADigLink::LEAST - 0.5f)
		{
			for (size_t i = from; i <= to; ++i)
				no[i] = UADIG_NO_PLACE;					// too short between two bad places
			if (plan->why == UADIG_FINE)
				plan->why = UADIG_NO_PLACE;
		}
		else
		{
			const Int links = max(1, (Int)((size + UADigLink::MOST - 3.1f) / UADigLink::MOST)), knots = links * (UADigLink::KNOTS - 1);
			const Real step = size / knots;
			std::vector<Coord2D> all;							// all knots of this piece, with one beyond each end
			for (Int k = 0; k <= knots; ++k)
			{
				const Real where = from + k * step / FINE_STEP;
				const size_t i = min((size_t)where, to - 1);
				const Real t = where - i;
				all.push_back(point(line[i].x + (line[i + 1].x - line[i].x) * t, line[i].y + (line[i + 1].y - line[i].y) * t));
			}
			const Coord2D a = point(2.0f * all[0].x - all[1].x, 2.0f * all[0].y - all[1].y), b = point(2.0f * all[knots].x - all[knots - 1].x, 2.0f * all[knots].y - all[knots - 1].y);
			all.insert(all.begin(), a);
			all.push_back(b);
			for (Int l = 0; l < links; ++l)
			{
				UADigLink link;
				for (Int k = 0; k < UADigLink::KNOTS + 2; ++k)
					link.knot[k] = all[l * (UADigLink::KNOTS - 1) + k];
				link.measure();
				plan->good += link.length;
				plan->links.push_back(link);
			}
		}
		from = to + 1;
	}
	for (size_t i = 0; i < line.size(); ++i)
		plan->steps.push_back(UADigPlan::Step{ line[i], no[i] });
}

void UADigLine_ground( const Coord2D& at, const Coord2D& way, Real *height, Real *slope )
{
	const Real x = way.y * UADIG_HALF, y = -way.x * UADIG_HALF;
	const Real front = TheTerrainLogic->getGroundHeight(at.x + x, at.y + y), back = TheTerrainLogic->getGroundHeight(at.x - x, at.y - y);
	*slope = (front - back) / (2.0f * UADIG_HALF);
	*height = max(TheTerrainLogic->getGroundHeight(at.x, at.y), 0.5f * (front + back));
}
