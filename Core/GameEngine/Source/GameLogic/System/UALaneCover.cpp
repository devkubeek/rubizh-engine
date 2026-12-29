// UA build, Rubizh map: things beside the roads that hide infantry, see UALaneCover.h.
// Game logic: runs the same way on every computer, no random numbers.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UABase.h"
#include "GameLogic/UALaneCover.h"
#include "GameLogic/UAMud.h"
#include "GameLogic/UASight.h"
#include "GameLogic/UATrench.h"
#include "WWMath/wwmath.h"

namespace
{
	enum { KINDS = 8, HALF = 11 };
	/// west half: the place, the way of the road there, two things. The other half is this one turned round
	const struct { Real x, y, wayX, wayY; Int first, second; } PLACES[HALF] =
	{
		{ 656.6f, 3588.9f, 0.217f, 0.976f, 1, 2 },
		{ 991.9f, 3793.7f, 0.633f, 0.774f, 7, 8 },
		{ 1261.9f, 4245.0f, 0.815f, 0.579f, 5, 6 },
		{ 1867.9f, 4209.2f, 0.998f, 0.067f, 3, 4 },
		{ 957.1f, 2216.6f, 0.987f, 0.158f, 5, 6 },
		{ 1439.3f, 2440.6f, 0.919f, -0.394f, 1, 2 },
		{ 1826.5f, 2160.4f, 0.981f, 0.196f, 3, 4 },
		{ 992.8f, 1227.7f, 0.309f, -0.951f, 7, 8 },
		{ 943.5f, 910.6f, 0.756f, -0.654f, 1, 2 },
		{ 1433.1f, 724.6f, 0.756f, -0.654f, 5, 6 },
		{ 1720.6f, 294.1f, 0.819f, -0.573f, 3, 4 },
	};
	const Real APART = 17.0f, STAGGER = 9.0f;				///< the two stand side by side across the road, one a little ahead
	/// round the middle, the best first: no road and no building; no tree, whose crown would hide the thing. The last one takes the place with the fewest trees
	enum { PASSES = 4 };
	const Real CLEAR[PASSES][2] = { { 48.0f, 60.0f }, { 34.0f, 60.0f }, { 23.0f, 60.0f }, { 23.0f, 23.0f } };
	const Real LEVEL = 7.0f;								///< difference of height
	const Real FARTHEST = 130.0f, RING = 13.0f;

	Real flat2( const Coord3D& a, const Coord3D& b ) { return sqr(a.x - b.x) + sqr(a.y - b.y); }

	std::vector<Coord3D> s_places;

	Bool isFree( Real x, Real y, Real clear, Real trees )
	{
		static const Real ROUND[9][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 0.7071f, 0.7071f }, { 0.0f, 1.0f }, { -0.7071f, 0.7071f }, { -1.0f, 0.0f }, { -0.7071f, -0.7071f }, { 0.0f, -1.0f }, { 0.7071f, -0.7071f } };
		const Bool east = UABase::east(x);
		if (UABase::inside(x, y, east) || UABase::yard(x, y, east))
			return FALSE;
		const Real height = TheTerrainLogic->getGroundHeight(x, y);
		Coord3D at;
		at.set(x, y, height);
		if (UASight_treesNear(at, trees) > 0 || TheTerrainLogic->getHighestLayerForDestination(&at) != LAYER_GROUND)
			return FALSE;
		for (const auto& r : ROUND)
		{
			const Real px = x + r[0] * clear, py = y + r[1] * clear;
			if (!UAMud_soft(px, py) || TheTerrainLogic->isCliffCell(px, py) || TheTerrainLogic->isUnderwater(px, py) || fabsf(TheTerrainLogic->getGroundHeight(px, py) - height) > LEVEL)
				return FALSE;
		}
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->isKindOf(KINDOF_IMMOBILE) && !obj->isKindOf(KINDOF_BRIDGE) && !obj->isDestroyed() && flat2(*obj->getPosition(), at) < sqr(clear + 12.0f + min(120.0f, obj->getGeometryInfo().getBoundingCircleRadius())))
				return FALSE;
		const UATrenchPlace *trenches = nullptr;
		const Int n = UATrench_places(&trenches);
		for (Int i = 0; i < n; ++i)
			if (flat2(trenches[i].at, at) < sqr(UATRENCH_REACH))
				return FALSE;
		return TRUE;
	}

	Int treesAt( Real x, Real y )
	{
		Coord3D at;
		at.set(x, y, TheTerrainLogic->getGroundHeight(x, y));
		return UASight_treesNear(at, 60.0f);
	}

	void put( const ThingTemplate *kind, Real x, Real y, Real angle )
	{
		Object *obj = TheThingFactory->newObject(kind, ThePlayerList->getNeutralPlayer()->getDefaultTeam());
		if (!obj)
			return;
		Coord3D at;
		at.set(x, y, TheTerrainLogic->getGroundHeight(x, y));
		obj->setPosition(&at);
		obj->setOrientation(normalizeAngle(angle));
		TheAI->pathfinder()->addObjectToPathfindMap(obj);
	}

	void build( const ThingTemplate *const (&kinds)[KINDS] )
	{
		Region3D map;
		TheTerrainLogic->getExtent(&map);
		const Real w = map.lo.x + map.hi.x, h = map.lo.y + map.hi.y;
		for (const auto& p : PLACES)
		{
			Bool found = FALSE;
			Real x = 0.0f, y = 0.0f;
			Int fewest = 0;
			for (Int pass = 0; pass < PASSES && !found; ++pass)
			{
				const Bool last = pass == PASSES - 1;
				for (Real far_ = 0.0f; far_ <= FARTHEST && (last || !found); far_ += RING)
				{
					const Int steps = far_ < 1.0f ? 1 : 12;
					for (Int k = 0; k < steps && (last || !found); ++k)
					{
						const Real turn = k * (2.0f * PI / 12.0f);
						const Real tx = p.x + far_ * WWMath::Cosf(turn), ty = p.y + far_ * WWMath::Sinf(turn);
						if (!isFree(tx, ty, CLEAR[pass][0], CLEAR[pass][1]) || !isFree(w - tx, h - ty, CLEAR[pass][0], CLEAR[pass][1]))
							continue;
						const Int trees = last ? treesAt(tx, ty) + treesAt(w - tx, h - ty) : 0;
						if (found && trees >= fewest)
							continue;
						found = TRUE;
						fewest = trees;
						x = tx;
						y = ty;
					}
				}
			}
			if (found && UASelfTest_on())
				fprintf(stderr, "[LANECOVER] %.0f %.0f, trees within 60: %d and %d\n", x, y, treesAt(x, y), treesAt(w - x, h - y));
			if (!found)
			{
				fprintf(stderr, "[LANECOVER] no room near %.0f %.0f\n", p.x, p.y);
				continue;
			}
			for (Int side = 0; side < 2; ++side)
			{
				const Real s = side ? -1.0f : 1.0f, cx = side ? w - x : x, cy = side ? h - y : y;
				const Real angle = WWMath::Atan2f(p.wayX * s, -p.wayY * s);			// the long side lies across the road
				for (Int i = 0; i < 2; ++i)
				{
					const Real a = i ? -APART : APART, b = i ? -STAGGER : STAGGER;
					put(kinds[(i ? p.second : p.first) - 1], cx + s * (-p.wayY * a + p.wayX * b), cy + s * (p.wayX * a + p.wayY * b), angle + (i ? 0.22f : -0.12f));
				}
				Coord3D at;
				at.set(cx, cy, TheTerrainLogic->getGroundHeight(cx, cy));
				s_places.push_back(at);
			}
		}
		fprintf(stderr, "[LANECOVER] %d places\n", (Int)s_places.size());
	}
}

void UALaneCover_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	static Bool s_done = FALSE;
	if (frame != s_last + 1 || frame < 5)			// another match or a loaded one
	{
		if (s_done && UASelfTest_on())
			fprintf(stderr, "[LANECOVER] looks again at frame %u after %u\n", frame, s_last);
		s_done = FALSE;
		s_places.clear();
	}
	s_last = frame;
	if (s_done || frame % 5 != 0 || !TheScriptEngine || !TheScriptEngine->getCounter("RzA6Clock"))
		return;
	s_done = TRUE;
	const ThingTemplate *kinds[KINDS];
	for (Int i = 0; i < KINDS; ++i)
	{
		AsciiString name;
		name.format("UA_Lane%d", i + 1);
		kinds[i] = TheThingFactory->findTemplate(name, FALSE);
		if (!kinds[i])
			return;
	}
	std::vector<Coord3D> alone;									// a saved game has them already, some in ruins (UABreak.cpp): the two that stand together make a place
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		const AsciiString& name = obj->getTemplate()->getName();
		if (!name.startsWith("UA_Lane") && name != "UA_Ruin7" && name != "UA_Ruin8")
			continue;
		Coord3D at = *obj->getPosition();
		size_t i = 0;
		while (i < alone.size() && flat2(alone[i], at) > sqr(3.0f * APART))
			++i;
		if (i == alone.size())
		{
			alone.push_back(at);
			continue;
		}
		at.x = 0.5f * (at.x + alone[i].x);
		at.y = 0.5f * (at.y + alone[i].y);
		s_places.push_back(at);
		alone.erase(alone.begin() + i);
	}
	if (s_places.empty())
		build(kinds);
}

void UALaneCover_places( std::vector<Coord3D>& out ) { out = s_places; }

void UALaneCover_print()
{
	for (size_t i = 0; i < s_places.size(); ++i)
		fprintf(stderr, "[LANECOVER] %d at %.0f %.0f\n", (Int)i, s_places[i].x, s_places[i].y);
}
