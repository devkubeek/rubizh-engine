// UA build, Rubizh map: the front on the command tablet. See UATabletFront.h.
// The ground is a field of 65 x 65 points: half the difference of the distances to the nearest thing of the East and of the West, so 0 is the
// middle between them. Things are the trenches with their holder (everybody knows them), the bases and the troops: own ones, and of the
// enemy only what is seen. A few machines count less than a trench, so one scout does not turn the map.
// It is worked out about 1.5 times a second into rectangles and lines, a picture only hands those over.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/Display.h"
#include "GameClient/Mouse.h"
#include "GameClient/UABars.h"
#include "GameClient/UADigMap.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UALines.h"
#include "GameClient/UAMapSigns.h"
#include "GameClient/UAPlaces.h"
#include "GameClient/UATablet.h"
#include "GameNetwork/UAPause.h"
#include "GameClient/UATabletFront.h"
#include "GameLogic/UASandbox.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UADig.h"
#include "GameLogic/UATrench.h"

#include <algorithm>
#include <vector>

namespace
{
	enum { CELLS = 64, LETTERS = CELLS + 1, EVERY = 20 };
	const UnsignedInt FRESH = 60 * LOGICFRAMES_PER_SECOND, CROSSED = 90 * LOGICFRAMES_PER_SECOND, OLD = 60 * LOGICFRAMES_PER_SECOND;
	const Real CALM = 42.0f, FIGHT = 85.0f, FIGHT_REACH = 520.0f;		// half the width of the grey zone, world units
	const Real FEW = 420.0f, MANY = 8.0f, TOGETHER = 240.0f;

	enum Kind { KIND_HQ, KIND_SUPER, KIND_AIRFIELD, KIND_FACTORY, KIND_BARRACKS, KIND_POWER, KIND_DEFENCE, KIND_MONEY, KIND_TECH, KINDS, KIND_NONE = -1 };
	struct Known
	{
		ObjectID id;
		Coord2D at;
		Int kind, side;
		UnsignedInt seen, gone;		///< frames; gone: the place was seen without it, 0 = as far as known it stands
	};
	std::vector<Known> s_known, s_own;

	struct Crowd { Coord2D at; Int side; Real count; };
	std::vector<Crowd> s_crowds;

	Real s_field[LETTERS][LETTERS], s_half[LETTERS][LETTERS], s_rough[LETTERS][LETTERS];		// > 0 West
	UnsignedByte s_held[LETTERS][LETTERS];			///< who held it last for certain
	UnsignedInt s_since[LETTERS][LETTERS];			///< frame when it changed hands, 0 = not in this match
	UnsignedInt s_looked = 0;
	Bool s_begun = FALSE;

	// ready to be drawn, in pixels of this map place
	struct Rect { Short x, y, wide, high; Color color; };
	struct Line { Short x0, y0, x1, y1; Color color; };
	std::vector<Rect> s_ground, s_lost;
	std::vector<Line> s_hatch, s_edge;
	IRegion2D s_builtFor = { { 0, 0 }, { 0, 0 } };
	UnsignedInt s_builtAt = 0;
	UALines s_lines;

	const Color DARK = GameMakeColor(9, 12, 9, 235), WORDS = GameMakeColor(239, 236, 226, 255), SAND = GameMakeColor(216, 207, 174, 255), GREY = GameMakeColor(146, 150, 142, 255);

	Color paint( Int side, Int alpha, Real lighter = 0.0f )
	{
		const Int c = side == 1 ? UATABLET_WEST : UATABLET_EAST;
		const auto part = [lighter]( Int v ) { return (Int)(v + (255 - v) * lighter); };
		return GameMakeColor(part((c >> 16) & 255), part((c >> 8) & 255), part(c & 255), alpha);
	}

	Coord2D place( const Coord2D& at, const IRegion2D& map, const Region3D& world )
	{
		Coord2D p;
		p.x = map.lo.x + (at.x - world.lo.x) / (world.hi.x - world.lo.x) * (map.hi.x - map.lo.x);
		p.y = map.hi.y - (at.y - world.lo.y) / (world.hi.y - world.lo.y) * (map.hi.y - map.lo.y);
		return p;
	}

	Player *me() { return ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr; }

	/// the map names them Rz, side, L for a trench of a lane or G for a gate gun
	char mapKind( const Object *obj )
	{
		const char *name = obj->getName().str();
		return name[0] == 'R' && name[1] == 'z' && (name[2] == 'W' || name[2] == 'E') ? name[3] : 0;
	}

	Int kindOf( const Object *obj )
	{
		if (!obj->isKindOf(KINDOF_STRUCTURE))
			return KIND_NONE;
		const char map = mapKind(obj);
		if (map == 'L') return KIND_NONE;		// trenches have a sign of their own
		if (map == 'G') return KIND_DEFENCE;
		if (obj->isKindOf(KINDOF_COMMANDCENTER)) return KIND_HQ;
		if (obj->isKindOf(KINDOF_FS_SUPERWEAPON)) return KIND_SUPER;
		if (obj->isKindOf(KINDOF_FS_AIRFIELD)) return KIND_AIRFIELD;
		if (obj->isKindOf(KINDOF_FS_WARFACTORY)) return KIND_FACTORY;
		if (obj->isKindOf(KINDOF_FS_BARRACKS)) return KIND_BARRACKS;
		if (obj->isKindOf(KINDOF_FS_POWER)) return KIND_POWER;
		if (obj->isKindOf(KINDOF_FS_BASE_DEFENSE) || obj->isKindOf(KINDOF_TECH_BASE_DEFENSE)) return KIND_DEFENCE;
		if (obj->isKindOf(KINDOF_FS_SUPPLY_CENTER) || obj->isKindOf(KINDOF_FS_SUPPLY_DROPZONE) || obj->isKindOf(KINDOF_FS_BLACK_MARKET) || obj->isKindOf(KINDOF_FS_INTERNET_CENTER)) return KIND_MONEY;
		if (obj->isKindOf(KINDOF_FS_FACTORY)) return KIND_FACTORY;
		return obj->isFactionStructure() ? KIND_TECH : KIND_NONE;
	}

	const WideChar *nameOf( Int kind )
	{
		switch (kind)
		{
			case KIND_HQ: return UA_T(L"\u0428\u0442\u0430\u0431", L"Headquarters");
			case KIND_SUPER: return UA_T(L"\u0421\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u044f", L"Superweapon");
			case KIND_AIRFIELD: return UA_T(L"\u0410\u0435\u0440\u043e\u0434\u0440\u043e\u043c", L"Airfield");
			case KIND_FACTORY: return UA_T(L"\u0417\u0430\u0432\u043e\u0434 \u0442\u0435\u0445\u043d\u0456\u043a\u0438", L"Vehicle plant");
			case KIND_BARRACKS: return UA_T(L"\u041a\u0430\u0437\u0430\u0440\u043c\u0430", L"Barracks");
			case KIND_POWER: return UA_T(L"\u0415\u043b\u0435\u043a\u0442\u0440\u043e\u0441\u0442\u0430\u043d\u0446\u0456\u044f", L"Power plant");
			case KIND_DEFENCE: return UA_T(L"\u041e\u0431\u043e\u0440\u043e\u043d\u0430", L"Defence");
			case KIND_MONEY: return UA_T(L"\u041f\u043e\u0441\u0442\u0430\u0447\u0430\u043d\u043d\u044f \u0456 \u0433\u0440\u043e\u0448\u0456", L"Supply and money");
			default: return UA_T(L"\u0411\u0443\u0434\u0456\u0432\u043b\u044f \u0442\u0435\u0445\u043d\u043e\u043b\u043e\u0433\u0456\u0439", L"Technology building");
		}
	}

	/// lines on a field of 24 x 24
	struct Stroke { Real x0, y0, x1, y1; };
	const std::vector<Stroke> SIGNS[KINDS] = {
		{ { 6, 22, 6, 3 }, { 6, 3, 19, 3 }, { 19, 3, 15.5f, 7.5f }, { 15.5f, 7.5f, 19, 12 }, { 19, 12, 6, 12 } },
		{ { 12, 12, 12, 2 }, { 12, 2, 19, 5 }, { 19, 5, 22, 11 }, { 12, 12, 21, 17 }, { 21, 17, 15.5f, 21.5f }, { 15.5f, 21.5f, 8.5f, 21.5f }, { 8.5f, 21.5f, 3, 17 }, { 3, 17, 12, 12 }, { 2, 11, 5, 5 }, { 22, 11, 12, 12 }, { 5, 5, 12, 12 }, { 2, 11, 12, 12 } },
		{ { 12, 2, 12, 21 }, { 12, 8, 22, 15 }, { 12, 8, 2, 15 }, { 12, 18, 16.5f, 21.5f }, { 12, 18, 7.5f, 21.5f } },
		{ { 3, 21, 3, 11 }, { 3, 11, 9, 15 }, { 9, 15, 9, 11 }, { 9, 11, 15, 15 }, { 15, 15, 15, 3 }, { 15, 3, 21, 3 }, { 21, 3, 21, 21 }, { 21, 21, 3, 21 } },
		{ { 9, 3, 15, 3 }, { 15, 3, 16.5f, 7 }, { 16.5f, 7, 14, 10.5f }, { 14, 10.5f, 10, 10.5f }, { 10, 10.5f, 7.5f, 7 }, { 7.5f, 7, 9, 3 }, { 4, 21, 6, 15 }, { 6, 15, 18, 15 }, { 18, 15, 20, 21 } },
		{ { 14, 2, 5, 14 }, { 5, 14, 11.5f, 14 }, { 11.5f, 14, 10, 22 }, { 10, 22, 19, 9.5f }, { 19, 9.5f, 12.5f, 9.5f }, { 12.5f, 9.5f, 14, 2 } },
		{ { 12, 2, 15, 7 }, { 15, 7, 15, 16 }, { 15, 16, 9, 16 }, { 9, 16, 9, 7 }, { 9, 7, 12, 2 }, { 9, 12, 5, 18 }, { 5, 18, 9, 16 }, { 15, 12, 19, 18 }, { 19, 18, 15, 16 }, { 12, 18, 12, 22 } },
		{ { 17.5f, 6, 14, 4 }, { 14, 4, 9, 4 }, { 9, 4, 6.5f, 7 }, { 6.5f, 7, 8, 10.5f }, { 8, 10.5f, 16, 13 }, { 16, 13, 17.5f, 17 }, { 17.5f, 17, 14.5f, 20 }, { 14.5f, 20, 9.5f, 20 }, { 9.5f, 20, 6, 18 }, { 12, 1, 12, 23 } },
		{ { 4, 21, 20, 21 }, { 12, 21, 12, 12 }, { 5, 4, 7, 11 }, { 7, 11, 13, 14 }, { 13, 14, 18, 13 }, { 5, 4, 18, 13 }, { 12, 9, 17, 4 } } };
	const std::vector<Stroke> TRENCH = { { 1, 8, 7, 8 }, { 7, 8, 7, 16 }, { 7, 16, 16, 16 }, { 16, 16, 16, 8 }, { 16, 8, 23, 8 } };

	void sign( const std::vector<Stroke>& lines, Real x, Real y, Real size, Color c, Real thick = 2.4f )		// (x, y) is its middle
	{
		const Real k = size / 24.0f, wide = max(1.3f, thick * k);
		for (const Stroke& l : lines)
			TheDisplay->drawLine((Int)floorf(x + (l.x0 - 12) * k + 0.5f), (Int)floorf(y + (l.y0 - 12) * k + 0.5f), (Int)floorf(x + (l.x1 - 12) * k + 0.5f), (Int)floorf(y + (l.y1 - 12) * k + 0.5f), wide, c);
	}

	// ---- what is known
	void look( Int side, UnsignedInt now )
	{
		const Bool all = !me()->isPlayerActive(), radar = UATablet_hasRadar();
		s_own.clear();
		s_crowds.clear();
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			const Int whose = UAHud_sideOfObject(obj);
			if (whose == 0 || obj->isEffectivelyDead())
				continue;
			const Coord3D *at = obj->getPosition();
			const Int kind = kindOf(obj);
			if (kind != KIND_NONE)
			{
				Known k;
				k.id = obj->getID();
				k.at.x = at->x;
				k.at.y = at->y;
				k.kind = kind;
				k.side = whose;
				k.seen = now;
				k.gone = 0;
				if (whose == side)
				{
					s_own.push_back(k);
					continue;
				}
				if (!all && !UATablet_sees(obj))
					continue;
				Known *old = nullptr;
				for (Known& o : s_known)
					if (o.id == k.id)
						old = &o;
				if (old)
					*old = k;
				else
					s_known.push_back(k);
				continue;
			}
			const Int troop = UABars_troopOf(obj);
			if (troop == UATROOP_NONE || troop == UATROOP_AIRCRAFT || troop == UATROOP_DRONE || obj->getContainedBy())
				continue;		// who flies holds no ground
			if (whose != side && !all && (!radar || !UATablet_sees(obj)))
				continue;
			Crowd *best = nullptr;
			for (Crowd& c : s_crowds)
				if (c.side == whose && fabsf(c.at.x - at->x) < TOGETHER && fabsf(c.at.y - at->y) < TOGETHER)
				{
					best = &c;
					break;
				}
			if (!best)
			{
				Crowd c;
				c.side = whose;
				c.count = 0.0f;
				c.at.x = at->x;
				c.at.y = at->y;
				s_crowds.push_back(c);
				best = &s_crowds.back();
			}
			best->at.x += (at->x - best->at.x) / (best->count + 1.0f);
			best->at.y += (at->y - best->at.y) / (best->count + 1.0f);
			best->count += troop == UATROOP_INFANTRY ? 0.6f : 1.0f;
		}
		// Where a building stood is seen again and it is not there: crossed out. Nobody is told that it fell while he did not look.
		for (Known& k : s_known)
		{
			if (k.gone || k.seen == now)
				continue;
			Coord3D at;
			at.x = k.at.x;
			at.y = k.at.y;
			at.z = 0.0f;
			if (!all && ThePartitionManager->getShroudStatusForPlayer(me()->getPlayerIndex(), &at) != CELLSHROUD_CLEAR)
				continue;
			const Object *obj = TheGameLogic->findObjectByID(k.id);
			if (!obj || obj->isEffectivelyDead())
				k.gone = now;
			else if (UAHud_sideOfObject(obj) == side)
				k.gone = 1;		// taken by the own side: an own building now
		}
		s_known.erase(std::remove_if(s_known.begin(), s_known.end(), [now]( const Known& k ) { return k.gone && now - k.gone > CROSSED; }), s_known.end());
	}

	void blur( Real (&f)[LETTERS][LETTERS] )
	{
		static Real t[LETTERS][LETTERS];
		for (Int y = 0; y < LETTERS; ++y)
			for (Int x = 0; x < LETTERS; ++x)
				t[y][x] = 0.25f * f[y][max(0, x - 1)] + 0.5f * f[y][x] + 0.25f * f[y][min((Int)CELLS, x + 1)];
		for (Int y = 0; y < LETTERS; ++y)
			for (Int x = 0; x < LETTERS; ++x)
				f[y][x] = 0.25f * t[max(0, y - 1)][x] + 0.5f * t[y][x] + 0.25f * t[min((Int)CELLS, y + 1)][x];
	}

	void weigh( const Region3D& world, UnsignedInt now )
	{
		struct Source { Real x, y, more; };
		static std::vector<Source> s_from[2], s_troops[2];
		const Real wide = world.hi.x - world.lo.x, high = world.hi.y - world.lo.y;
		for (Int i = 0; i < 2; ++i)
		{
			s_from[i].clear();
			s_troops[i].clear();
			for (Real y : { 0.28f, 0.5f, 0.72f })		// the bases
				s_from[i].push_back({ world.lo.x + wide * (i ? 0.93f : 0.07f), world.lo.y + high * y, 0.0f });
		}
		const UATrenchPlace *places = nullptr;
		const Int count = UATrench_all(&places);
		for (Int i = 0; i < count; ++i)
			if (places[i].holder == 1 || places[i].holder == 2)
				s_from[places[i].holder - 1].push_back({ places[i].at.x, places[i].at.y, 0.0f });
		for (const Crowd& c : s_crowds)
		{
			const Source s = { c.at.x, c.at.y, FEW * max(0.0f, 1.0f - c.count / MANY) };
			s_from[c.side - 1].push_back(s);
			s_troops[c.side - 1].push_back(s);
		}
		// a trench that men have dug and hold is a front of its own: it holds the ground on this map as the trenches of the map do. A picture only:
		// the front that earns money knows nothing of it
		static std::vector<UADigView> s_digs;
		UADigMap_known(s_digs, TRUE);
		for (const UADigView& v : s_digs)
			if (v.grown >= 1.0f && v.men >= 3)
				s_from[v.side - 1].push_back({ v.link->middle.x, v.link->middle.y, 0.0f });
		static Real field[LETTERS][LETTERS], half[LETTERS][LETTERS];
		for (Int y = 0; y < LETTERS; ++y)
			for (Int x = 0; x < LETTERS; ++x)
			{
				const Real wx = world.lo.x + wide * x / CELLS, wy = world.lo.y + high * y / CELLS;
				Real nearest[2] = { 1e6f, 1e6f }, troops[2] = { 1e6f, 1e6f };
				for (Int i = 0; i < 2; ++i)
				{
					for (const Source& s : s_from[i])
						nearest[i] = min(nearest[i], sqrtf((s.x - wx) * (s.x - wx) + (s.y - wy) * (s.y - wy)) + s.more);
					for (const Source& s : s_troops[i])
						troops[i] = min(troops[i], (s.x - wx) * (s.x - wx) + (s.y - wy) * (s.y - wy));
				}
				field[y][x] = 0.5f * (nearest[1] - nearest[0]) + s_rough[y][x];
				half[y][x] = CALM + FIGHT * max(0.0f, 1.0f - sqrtf(max(troops[0], troops[1])) / FIGHT_REACH);		// both are near: a fight
			}
		blur(field);
		blur(field);
		blur(half);
		const Real part = s_begun ? 1.0f - expf(-(Real)EVERY / LOGICFRAMES_PER_SECOND / 3.0f) : 1.0f;		// it moves, it does not jump
		for (Int y = 0; y < LETTERS; ++y)
			for (Int x = 0; x < LETTERS; ++x)
			{
				Real &f = s_field[y][x], &h = s_half[y][x];
				f += (field[y][x] - f) * part;
				h += (half[y][x] - h) * part;
				const Int holds = f > h ? 1 : f < -h ? 2 : 0;
				if (holds && holds != s_held[y][x])
				{
					s_since[y][x] = s_held[y][x] ? now : 0;
					s_held[y][x] = holds;
				}
			}
		s_begun = TRUE;
	}

	/// the field between its points
	Real between( const Real (&f)[LETTERS][LETTERS], Real x, Real y )
	{
		const Int ix = min((Int)x, CELLS - 1), iy = min((Int)y, CELLS - 1);
		const Real tx = x - ix, ty = y - iy;
		return (f[iy][ix] * (1 - tx) + f[iy][ix + 1] * tx) * (1 - ty) + (f[iy + 1][ix] * (1 - tx) + f[iy + 1][ix + 1] * tx) * ty;
	}

	/// the line where the field is "side" times half the width
	void contour( const IRegion2D& map, Int side, std::vector<Line>& edge )
	{
		const Real w = (Real)(map.hi.x - map.lo.x) / CELLS, h = (Real)(map.hi.y - map.lo.y) / CELLS, sense = side == 1 ? 1.0f : -1.0f;
		const auto value = [sense]( Int x, Int y ) { return s_field[y][x] * sense - s_half[y][x]; };
		for (Int y = 0; y < CELLS; ++y)
			for (Int x = 0; x < CELLS; ++x)
			{
				const Real v[4] = { value(x, y), value(x + 1, y), value(x + 1, y + 1), value(x, y + 1) };
				Coord2D cut[4];
				Int cuts = 0;
				for (Int i = 0; i < 4; ++i)
				{
					const Real a = v[i], b = v[(i + 1) & 3];
					if ((a > 0.0f) == (b > 0.0f))
						continue;
					const Real t = a / (a - b);
					const Real px[4] = { t, 1.0f, 1.0f - t, 0.0f }, py[4] = { 0.0f, t, 1.0f, 1.0f - t };
					cut[cuts].x = map.lo.x + (x + px[i]) * w;
					cut[cuts].y = map.hi.y - (y + py[i]) * h;
					++cuts;
				}
				for (Int i = 0; i + 1 < cuts; i += 2)
				{
					const Line l = { (Short)(cut[i].x + 0.5f), (Short)(cut[i].y + 0.5f), (Short)(cut[i + 1].x + 0.5f), (Short)(cut[i + 1].y + 0.5f), paint(side, 255) };
					if (l.x0 != l.x1 || l.y0 != l.y1)
						edge.push_back(l);
				}
			}
	}

	void build( const IRegion2D& map, Real unit, UnsignedInt now )
	{
		const Int wide = map.hi.x - map.lo.x, high = map.hi.y - map.lo.y, row = max(2, (Int)(3.0f * unit + 0.5f)), step = 2, own = UATabletFront_side();
		s_ground.clear();
		s_lost.clear();
		s_hatch.clear();
		s_edge.clear();
		// how fresh each point is, 0 .. 1
		static Real fresh[LETTERS][LETTERS];
		for (Int y = 0; y < LETTERS; ++y)
			for (Int x = 0; x < LETTERS; ++x)
				fresh[y][x] = s_since[y][x] && now - s_since[y][x] < FRESH ? 1.0f - (now - s_since[y][x]) / (Real)FRESH : 0.0f;

		// what lies at a place: side * 100 + distance to the front (0 .. 2) * 10 + freshness (0 .. 3); 0 = the grey zone
		const auto classOf = [&]( Real fx, Real fy )
		{
			const Real f = between(s_field, fx, fy), over = fabsf(f) - between(s_half, fx, fy);
			if (over <= 0.0f)
				return 0;
			return (f > 0.0f ? 100 : 200) + (over < 45.0f ? 0 : over < 110.0f ? 10 : 20) + (Int)(between(fresh, fx, fy) * 3.0f + 0.6f);
		};
		for (Int y = 0; y < high; y += row)
		{
			const Real fy = (high - y - 0.5f * row) / high * CELLS;
			Int from = 0, before = -1;
			for (Int x = 0; x <= wide + step - 1; x += step)
			{
				const Int now_ = x < wide ? classOf((x + 0.5f * step) / wide * CELLS, clamp(0.0f, fy, (Real)CELLS)) : -2;
				if (now_ == before)
					continue;
				if (before >= 0)
				{
					const Int side = before / 100, depth = before / 10 % 10, young = before % 10;
					Rect r = { (Short)(map.lo.x + from), (Short)(map.lo.y + y), (Short)(min(x, wide) - from), (Short)min(row, high - y), 0 };
					r.color = side == 0 ? GameMakeColor(12, 13, 9, 90) : paint(side, depth == 0 ? 104 : depth == 1 ? 76 : 56, young && side == own ? 0.18f * young : 0.0f);
					s_ground.push_back(r);
					if (young && side != own)		// just lost: it pulses, brighter than the ground of the enemy
					{
						r.color = paint(side, 40 * young, 0.12f);
						s_lost.push_back(r);
					}
				}
				from = x;
				before = now_;
			}
		}
		// the grey zone and what was just won are hatched, in two directions
		const Int gap = max(7, (Int)(11.0f * unit)), walk = 3;
		for (Int way = 0; way < 2; ++way)
			for (Int c = -high; c < wide + high; c += gap)
			{
				Int begun = -1, kind = 0;
				for (Int y = 0; y <= high + walk - 1; y += walk)
				{
					const Int x = way == 0 ? c + y : c - y;
					Int what = 0;
					if (y < high && x >= 0 && x < wide)
					{
						const Int k = classOf((Real)x / wide * CELLS, (Real)(high - y) / high * CELLS);
						what = way == 0 ? (k == 0 ? 1 : 0) : (k / 100 == own ? k % 10 : 0);
					}
					if (what == kind)
						continue;
					if (kind)
					{
						const Int x0 = way == 0 ? c + begun : c - begun;
						const Line l = { (Short)(map.lo.x + x0), (Short)(map.lo.y + begun), (Short)(map.lo.x + x), (Short)(map.lo.y + y), (Color)(way == 0 ? (SAND & 0x00ffffff) | (105u << 24) : paint(own, 60 * kind, 0.6f)) };
						s_hatch.push_back(l);
					}
					begun = y;
					kind = what;
				}
			}
		contour(map, 1, s_edge);
		contour(map, 2, s_edge);
		s_builtFor = map;
		s_builtAt = now;
	}

	void plate( const Known& k, const Coord2D& p, Real unit, Real scale, Real strong )
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		const Int half = max(8, (Int)(13.0f * unit * scale + 0.5f)), x = (Int)(p.x + 0.5f), y = (Int)(p.y + 0.5f);
		const Bool foe = k.side != UATabletFront_side();
		const auto see = [strong]( Color c ) -> Color { return (c & 0x00ffffff) | ((UnsignedInt)(((UnsignedInt)c >> 24) * strong) << 24); };
		TheDisplay->drawFillRect(x - half, y - half, 2 * half, 2 * half, see(DARK));
		const Color edge = see(k.gone ? GREY : paint(k.side, 255));
		const Real thick = max(1.2f, 2.0f * unit * scale);
		if (k.gone || now - k.seen < OLD)
			TheDisplay->drawOpenRect(x - half, y - half, 2 * half, 2 * half, thick, edge);
		else
			for (Int i = 0; i < 3; ++i)		// seen long ago: a broken frame
			{
				const Int a = -half + 2 * half * (3 * i) / 8, b = -half + 2 * half * (3 * i + 2) / 8;
				TheDisplay->drawLine(x + a, y - half, x + b, y - half, thick, edge);
				TheDisplay->drawLine(x + a, y + half, x + b, y + half, thick, edge);
				TheDisplay->drawLine(x - half, y + a, x - half, y + b, thick, edge);
				TheDisplay->drawLine(x + half, y + a, x + half, y + b, thick, edge);
			}
		sign(SIGNS[k.kind], (Real)x, (Real)y, half * 1.42f, see(k.gone ? GREY : foe ? WORDS : paint(k.side, 255, 0.65f)));
		if (k.gone)
		{
			const Int d = half - 1;
			TheDisplay->drawLine(x - d, y - d, x + d, y + d, thick, see(SAND));
			TheDisplay->drawLine(x + d, y - d, x - d, y + d, thick, see(SAND));
		}
	}

	void trench( Real x, Real y, Int holder, Real unit )
	{
		const Int wide = max(7, (Int)(11.0f * unit + 0.5f)), high = max(5, (Int)(7.5f * unit + 0.5f));
		TheDisplay->drawFillRect((Int)x - wide - 1, (Int)y - high - 1, 2 * wide + 2, 2 * high + 2, DARK);
		TheDisplay->drawFillRect((Int)x - wide, (Int)y - high, 2 * wide, 2 * high, holder == 1 || holder == 2 ? paint(holder, 255) : GameMakeColor(112, 116, 102, 255));
		sign(TRENCH, x, y - 0.5f, wide * 1.75f, GameMakeColor(10, 13, 10, 255), 3.2f);
	}
}

//-------------------------------------------------------------------------------------------------
Int UATabletFront_side()
{
	const Int side = UAHud_side(me());
	return side ? side : 1;
}

void UATabletFront_update()
{
	if (!TheGameLogic || !me() || !TheTerrainLogic || !ThePartitionManager || !UAHud_on() || !UAHud_fixedCamera())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < s_looked)
		UATabletFront_reset();		// another match
	if (now < s_looked + EVERY && s_begun)
		return;
	s_looked = now;
	if (!s_begun)
		for (Int y = 0; y < LETTERS; ++y)		// a line of nature is not smooth
			for (Int x = 0; x < LETTERS; ++x)
				s_rough[y][x] = 26.0f * (sinf(x * 0.61f + 1.7f * sinf(y * 0.37f)) + sinf(y * 0.83f + 1.3f * sinf(x * 0.29f)));
	Region3D world;
	TheTerrainLogic->getExtent(&world);
	look(UATabletFront_side(), now);
	weigh(world, now);
}

void UATabletFront_draw( const IRegion2D& map, const Region3D& world, Real unit )
{
	if (!s_begun)
		return;
	if (s_builtAt != s_looked || memcmp(&s_builtFor, &map, sizeof(map)) != 0)
		build(map, unit, s_looked);
	const Real beat = 0.62f + 0.38f * sinf(timeGetTime() % 1800 * (2.0f * PI / 1800.0f)), wide = max(2.0f, 3.6f * unit);
	TheDisplay->beginBatch();
	for (const Rect& r : s_ground)
		TheDisplay->drawFillRect(r.x, r.y, r.wide, r.high, r.color);
	for (const Rect& r : s_lost)
		TheDisplay->drawFillRect(r.x, r.y, r.wide, r.high, (r.color & 0x00ffffff) | ((UnsignedInt)(((UnsignedInt)r.color >> 24) * beat) << 24));
	for (const Line& l : s_hatch)
		TheDisplay->drawLine(l.x0, l.y0, l.x1, l.y1, max(1.0f, 1.7f * unit), l.color);
	for (const Line& l : s_edge)
		TheDisplay->drawLine(l.x0, l.y0, l.x1, l.y1, wide, l.color);
	TheDisplay->endBatch();
}

Int UATabletFront_names( const UAPlaceName **out )
{
	// the names of the places, for "I go to the top bridge"
	const UAPlaceName NAMES[] = {
		{ 2438.0f, 4191.0f, UA_T(L"\u0412\u0435\u0440\u0445\u043d\u0456\u0439 \u043c\u0456\u0441\u0442", L"Top bridge"), UA_T(L"\u0412\u0435\u0440\u0445\u043d\u0456\u0439 \u043c\u0456\u0441\u0442", L"Top bridge"), FALSE, 2334.0f, 4287.0f, 0 },
		{ 2530.0f, 2082.0f, UA_T(L"\u0426\u0435\u043d\u0442\u0440\u0430\u043b\u044c\u043d\u0438\u0439 \u043c\u0456\u0441\u0442", L"Middle bridge"), UA_T(L"\u0426\u0435\u043d\u0442\u0440\u0430\u043b\u044c\u043d\u0438\u0439 \u043c\u0456\u0441\u0442", L"Middle bridge"), FALSE, 2025.0f, 2055.0f, -1 },
		{ 2155.0f, 144.0f, UA_T(L"\u041d\u0438\u0436\u043d\u0456\u0439 \u043c\u0456\u0441\u0442", L"Lower bridge"), UA_T(L"\u041d\u0438\u0436\u043d\u0456\u0439 \u043c\u0456\u0441\u0442", L"Lower bridge"), FALSE, 2155.0f, 252.0f, 0 },
		{ 2537.0f, 2939.0f, UA_T(L"\u0410\u0435\u0440\u043e\u0434\u0440\u043e\u043c", L"Airfield"), UA_T(L"\u0410\u0435\u0440\u043e\u0434\u0440\u043e\u043c", L"Airfield"), FALSE },
		{ 1502.0f, 2873.0f, UA_T(L"\u0417\u0430\u0445\u0456\u0434\u043d\u0435 \u0441\u0435\u043b\u043e", L"West village"), UA_T(L"\u0421\u0435\u043b\u043e", L"Village"), FALSE },
		{ 3130.0f, 1726.0f, UA_T(L"\u0421\u0445\u0456\u0434\u043d\u0435 \u0441\u0435\u043b\u043e", L"East village"), UA_T(L"\u0421\u0435\u043b\u043e", L"Village"), FALSE },
		{ 1687.0f, 1476.0f, UA_T(L"\u0415\u043b\u0435\u0432\u0430\u0442\u043e\u0440", L"Grain silo"), UA_T(L"\u0415\u043b\u0435\u0432\u0430\u0442\u043e\u0440", L"Grain silo"), FALSE },
		{ 2174.0f, 3743.0f, UA_T(L"\u041c\u0430\u0439\u0441\u0442\u0435\u0440\u043d\u044f", L"Workshop"), nullptr, TRUE },
		{ 2425.0f, 632.0f, UA_T(L"\u041c\u0430\u0439\u0441\u0442\u0435\u0440\u043d\u044f", L"Workshop"), nullptr, TRUE },
		{ 546.0f, 500.0f, UA_T(L"\u0420\u0430\u0434\u0430\u0440", L"Radar"), nullptr, TRUE },
		{ 4053.0f, 3822.0f, UA_T(L"\u0420\u0430\u0434\u0430\u0440", L"Radar"), nullptr, TRUE },
	};
	enum { COUNT = sizeof(NAMES) / sizeof(NAMES[0]) };
	static UAPlaceName s_names[COUNT];		// filled anew: the language can change
	std::copy(NAMES, NAMES + COUNT, s_names);
	*out = s_names;
	return UASandbox_on() && UASandbox_mapMade() ? 0 : COUNT;		// a map made from a number has none of these places
}

void UATabletFront_drawThin( const IRegion2D& map )
{
	static std::vector<Rect> s_tint;
	static std::vector<Line> s_thin;
	static IRegion2D s_for = { { 0, 0 }, { 0, 0 } };
	static UnsignedInt s_at = 0;
	if (!s_begun)
		return;
	if (s_at != s_looked || memcmp(&s_for, &map, sizeof(map)) != 0)
	{
		s_at = s_looked;
		s_for = map;
		s_tint.clear();
		s_thin.clear();
		const Int wide = map.hi.x - map.lo.x, high = map.hi.y - map.lo.y;
		for (Int y = 0; y < CELLS; ++y)
			for (Int x = 0, from = 0, before = 0; x <= CELLS; ++x)
			{
				const Real f = x < CELLS ? between(s_field, x + 0.5f, y + 0.5f) : 0.0f;
				const Int side = x < CELLS && fabsf(f) > between(s_half, x + 0.5f, y + 0.5f) ? (f > 0.0f ? 1 : 2) : 0;
				if (side == before && x < CELLS)
					continue;
				if (before)
				{
					const Int x0 = map.lo.x + wide * from / CELLS, x1 = map.lo.x + wide * x / CELLS, y0 = map.hi.y - high * (y + 1) / CELLS, y1 = map.hi.y - high * y / CELLS;
					const Rect r = { (Short)x0, (Short)y0, (Short)(x1 - x0), (Short)(y1 - y0), paint(before, 11) };
					s_tint.push_back(r);
				}
				from = x;
				before = side;
			}
		contour(map, 1, s_thin);
		contour(map, 2, s_thin);
	}
	TheDisplay->beginBatch();
	for (const Rect& r : s_tint)
		TheDisplay->drawFillRect(r.x, r.y, r.wide, r.high, r.color);
	for (const Line& l : s_thin)
		TheDisplay->drawLine(l.x0, l.y0, l.x1, l.y1, max(1.0f, (map.hi.y - map.lo.y) / 230.0f), (l.color & 0x00ffffff) | (170u << 24));
	TheDisplay->endBatch();
}

void UATabletFront_drawPlaces( const IRegion2D& map, const Region3D& world, Real unit )
{
	const UAPlaceName *names = nullptr;
	const Int nameCount = UATabletFront_names(&names);
	Int named = 200;
	for (Int i = 0; i < nameCount; ++i)
	{
		const UAPlaceName& n = names[i];
		Coord2D at;
		at.x = n.x;
		at.y = n.y;
		const Coord2D p = place(at, map, world);
		const Int half = (Int)(110.0f * unit), high = (Int)max(8.0f, 9.0f * unit);
		const IRegion2D r = { { (Int)p.x - half, (Int)p.y - high }, { (Int)p.x + half, (Int)p.y + high } };
		s_lines.draw(named++, UnicodeString(n.name), max(11.0f, 13.0f * unit), UALines::PLAIN, r, 0, GameMakeColor(216, 219, 206, 230));
	}
	const UATrenchPlace *places = nullptr;
	const Int count = UATrench_all(&places);
	TheDisplay->beginBatch();		// words are no part of a batch: they come after it
	for (Int i = 0; i < count; ++i)
	{
		Coord2D at;
		at.x = places[i].at.x;
		at.y = places[i].at.y;
		const Coord2D p = place(at, map, world);
		trench(p.x, p.y, places[i].holder, unit);
	}
	const UAPlace *captured = nullptr;
	const Int capturedCount = UAPlaces_all(&captured);
	for (Int i = 0; i < capturedCount; ++i)
	{
		Coord2D at;
		at.x = captured[i].at.x;
		at.y = captured[i].at.y;
		const Coord2D p = place(at, map, world);
		UAMapSigns_place(captured[i], (Int)(p.x + 0.5f), (Int)(p.y + 0.5f), max(15, (Int)(23.0f * unit + 0.5f)));
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	const ICoord2D mouse = TheMouse->getMouseStatus()->pos;
	std::vector<IRegion2D> taken;
	struct Word { UnicodeString text; IRegion2D place; Int side; };
	std::vector<Word> words;
	// the great ones first: where there is no room, a small one waits
	const auto each = [&]( const std::vector<Known>& all, Real scale )
	{
		for (Int kind = 0; kind < KINDS; ++kind)
			for (const Known& k : all)
			{
				if (k.kind != kind || k.gone == 1)
					continue;
				const Coord2D p = place(k.at, map, world);
				const Int half = max(8, (Int)(13.0f * unit * scale + 0.5f)), room = half * 8 / 10;
				IRegion2D r = { { (Int)p.x - room, (Int)p.y - room }, { (Int)p.x + room, (Int)p.y + room } };
				Bool free = TRUE;
				for (const IRegion2D& t : taken)
					free = free && !(r.lo.x < t.hi.x && r.hi.x > t.lo.x && r.lo.y < t.hi.y && r.hi.y > t.lo.y);
				if (!free)
					continue;
				taken.push_back(r);
				const UnsignedInt age = k.gone ? now - k.gone : now - k.seen, minutes = age / LOGICFRAMES_PER_SECOND / 60;
				const Real strong = k.gone ? 0.85f : max(0.55f, 1.0f - 0.45f * age / (5.0f * 60.0f * LOGICFRAMES_PER_SECOND));
				plate(k, p, unit, scale, strong);
				UnicodeString t;
				if (!k.gone && age >= OLD && words.size() < 40)
				{
					t.format(UA_T(L"%d \u0445\u0432", L"%d min"), minutes);
					const IRegion2D under = { { (Int)p.x - half * 3, (Int)p.y + half }, { (Int)p.x + half * 3, (Int)p.y + half + (Int)max(12.0f, 15.0f * unit) } };
					words.push_back({ t, under, k.side });
				}
				if (mouse.x < r.lo.x || mouse.x >= r.hi.x || mouse.y < r.lo.y || mouse.y >= r.hi.y)
					continue;
				if (k.gone)
					t.format(UA_T(L"%ls: \u0437\u043d\u0438\u0449\u0435\u043d\u043e", L"%ls: destroyed"), nameOf(k.kind));
				else if (age >= OLD)
					t.format(UA_T(L"%ls: \u0431\u0430\u0447\u0438\u043b\u0438 %d \u0445\u0432 \u0442\u043e\u043c\u0443", L"%ls: seen %d min ago"), nameOf(k.kind), minutes);
				else
					t = nameOf(k.kind);
				UAHud_hint(r, t, UAHud_hintPaint(k.side));
			}
	};
	each(s_known, 1.0f);
	each(s_own, 0.72f);
	TheDisplay->endBatch();
	for (size_t i = 0; i < words.size(); ++i)
		s_lines.draw((Int)i, words[i].text, max(11.0f, 12.5f * unit), UALines::BOLD, words[i].place, 0, paint(words[i].side, 255, 0.7f));
}

void UATabletFront_drawLegend( const IRegion2D& r, Real unit )
{
	const auto U = [unit]( Real v ) { return (Int)(v * unit + 0.5f); };
	TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, GameMakeColor(11, 17, 14, 250));
	TheDisplay->drawOpenRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, max(1.0f, 1.3f * unit), GameMakeColor(91, 111, 102, 255));
	const Bool watches = UAHud_side(me()) == 0;
	const Int own = UATabletFront_side(), foe = 3 - own;
	const WideChar *const WHAT[] = {
		watches ? UA_T(L"\u0417\u0435\u043c\u043b\u044f \u0417\u0430\u0445\u043e\u0434\u0443", L"Ground of the West") : UA_T(L"\u041d\u0430\u0448\u0430 \u0437\u0435\u043c\u043b\u044f", L"Our ground"),
		watches ? UA_T(L"\u0417\u0435\u043c\u043b\u044f \u0421\u0445\u043e\u0434\u0443", L"Ground of the East") : UA_T(L"\u0417\u0435\u043c\u043b\u044f \u0432\u043e\u0440\u043e\u0433\u0430", L"Ground of the enemy"),
		UA_T(L"\u0421\u0456\u0440\u0430 \u0437\u043e\u043d\u0430, \u0439\u0434\u0435 \u0431\u0456\u0439", L"Grey zone, contested"),
		UA_T(L"\u0429\u043e\u0439\u043d\u043e \u0432\u0456\u0434\u0431\u0438\u0442\u043e", L"Just taken"),
		UA_T(L"\u0429\u043e\u0439\u043d\u043e \u0432\u0442\u0440\u0430\u0447\u0435\u043d\u043e, \u043f\u0443\u043b\u044c\u0441\u0443\u0454", L"Just lost, it pulses"),
		UA_T(L"\u041e\u043a\u043e\u043f, \u043a\u043e\u043b\u0456\u0440 \u0442\u043e\u0433\u043e, \u0445\u0442\u043e \u0442\u0440\u0438\u043c\u0430\u0454", L"Trench, colour of its holder"),
		UA_T(L"\u0412\u043e\u0440\u043e\u0436\u0430 \u0431\u0443\u0434\u0456\u0432\u043b\u044f, \u044f\u043a\u0443 \u0431\u0430\u0447\u0438\u043b\u0438", L"Enemy building that was seen"),
		UA_T(L"\u0411\u0430\u0447\u0438\u043b\u0438 \u0434\u0430\u0432\u043d\u043e", L"Seen long ago"),
		UA_T(L"\u0417\u043d\u0438\u0449\u0435\u043d\u043e", L"Destroyed"),
		UA_T(L"\u041f\u043e\u0441\u043b\u0430\u043d\u043e \u0442\u0443\u0434\u0438", L"Sent there"),
		UA_T(L"\u041f\u043e\u0441\u043b\u0430\u043d\u043e \u0432 \u0430\u0442\u0430\u043a\u0443", L"Sent to fight"),
		UA_T(L"\u041b\u0456\u043d\u0456\u044f, \u044f\u043a\u0443 \u0432\u0438\u0440\u0438\u043b\u0430 \u043f\u0456\u0445\u043e\u0442\u0430", L"Line dug by infantry") };
	const Int rows = sizeof(WHAT) / sizeof(WHAT[0]), high = (r.hi.y - r.lo.y - U(16)) / rows;
	const Real beat = 0.62f + 0.38f * sinf(timeGetTime() % 1800 * (2.0f * PI / 1800.0f));
	for (Int i = 0; i < rows; ++i)
	{
		const Int y = r.lo.y + U(8) + high * i + high / 2, x = r.lo.x + U(30), w = U(15), h = U(9);
		if (i < 5)
		{
			const Int side = i == 1 || i == 4 ? foe : own;
			TheDisplay->drawFillRect(x - w, y - h, 2 * w, 2 * h, i == 2 ? GameMakeColor(30, 31, 24, 255) : i == 3 ? paint(own, 150, 0.45f) : i == 4 ? paint(foe, 90 + (Int)(150 * beat), 0.12f) : paint(side, 90));
			if (i == 2 || i == 3)
				for (Int s = -w; s < w; s += U(8))
					TheDisplay->drawLine(x + s, i == 2 ? y - h : y + h, min(x + s + 2 * h, x + w), i == 2 ? y - h + min(2 * h, w - s) : y + h - min(2 * h, w - s), max(1.0f, 1.7f * unit), i == 2 ? SAND : paint(own, 230, 0.7f));
			TheDisplay->drawOpenRect(x - w, y - h, 2 * w, 2 * h, max(1.2f, 2.0f * unit), i == 2 ? GREY : paint(side, 255));
		}
		else if (i == 5)
			trench((Real)x, (Real)y, own, unit);
		else if (i == 11)
			UADigMap_sample((Real)x, (Real)y, 15.0f * unit, own);
		else if (i >= 9)		// as UATablet.cpp draws the orders
		{
			const Color c = (Color)UADraw_playerColor(me());
			const Real thick = max(1.4f, 2.4f * unit);
			for (Int s = -w; s < w - U(10); s += i == 9 ? 2 * w : U(8))
				TheDisplay->drawLine(x + s, y, i == 9 ? x + w - U(8) : x + s + U(5), y, thick, c);
			if (i == 9)
			{
				const ICoord2D tip = { x + w, y }, one = { x + w - U(10), y - U(6) }, other = { x + w - U(10), y + U(6) };
				TheDisplay->uaDrawTriangle(tip, one, other, c);
			}
			else
			{
				TheDisplay->drawLine(x + w - U(6), y - U(8), x + w - U(6), y + U(8), thick, c);
				TheDisplay->drawLine(x + w - U(14), y, x + w + U(2), y, thick, c);
				TheDisplay->drawOpenRect(x + w - U(11), y - U(5), U(10), U(10), thick, c);
			}
		}
		else
		{
			Known k = {};
			k.kind = i == 8 ? KIND_POWER : KIND_FACTORY;
			k.side = foe;
			k.seen = i == 7 ? 0 : TheGameLogic->getFrame();
			k.gone = i == 8 ? 2 : 0;
			Coord2D p;
			p.x = (Real)x;
			p.y = (Real)y;
			plate(k, p, unit, 0.9f, i == 7 ? 0.65f : 1.0f);
		}
		const IRegion2D place = { { r.lo.x + U(58), y - high / 2 }, { r.hi.x - U(8), y + high / 2 } };
		s_lines.draw(100 + i, UnicodeString(WHAT[i]), max(12.0f, 15.0f * unit), UALines::PLAIN, place, -1, WORDS);
	}
}

void UATabletFront_reset()
{
	s_known.clear();
	s_own.clear();
	s_crowds.clear();
	s_ground.clear();
	s_lost.clear();
	s_hatch.clear();
	s_edge.clear();
	s_lines.clear();
	memset(s_held, 0, sizeof(s_held));
	memset(s_since, 0, sizeof(s_since));
	s_begun = FALSE;
	s_looked = s_builtAt = 0;
	s_builtFor = IRegion2D();
}
