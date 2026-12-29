// UA build, Rubizh map: dug trenches on the minimap and on the tablet. See UADigMap.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/Display.h"
#include "GameClient/UADigMap.h"
#include "GameClient/UAHud.h"
#include "GameClient/UATablet.h"
#include "GameClient/UATabletFront.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/UADig.h"

namespace
{
	std::vector<ObjectID> s_seen;
	UnsignedInt s_frame = 0;

	Color colour( Int side, Int alpha )
	{
		const Int c = side == 1 ? UATABLET_WEST : UATABLET_EAST;
		const auto lighter = []( Int v ) { return v + (255 - v) * 35 / 100; };
		return GameMakeColor(lighter((c >> 16) & 255), lighter((c >> 8) & 255), lighter(c & 255), alpha);
	}

	void line( Real x0, Real y0, Real x1, Real y1, Real thick, Color c ) { TheDisplay->drawLine((Int)(x0 + 0.5f), (Int)(y0 + 0.5f), (Int)(x1 + 0.5f), (Int)(y1 + 0.5f), thick, c); }
}

void UADigMap_known( std::vector<UADigView>& all, Bool nowOnly )
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame < s_frame)						// another match
		s_seen.clear();
	s_frame = frame;
	UADig_views(all);
	const Player *me = ThePlayerList->getLocalPlayer();
	const Int side = me ? UAHud_side(me) : 0;
	all.erase(std::remove_if(all.begin(), all.end(), [&]( const UADigView& v )
	{
		if (v.trench == INVALID_ID)
			return true;
		if (v.side == side || side == 0)
			return false;
		const Object *trench = TheGameLogic->findObjectByID(v.trench);
		const Bool seen = trench && UATablet_sees(trench), before = std::find(s_seen.begin(), s_seen.end(), v.trench) != s_seen.end();
		if (seen && !before)
			s_seen.push_back(v.trench);
		return !(seen || (before && !nowOnly));
	}), all.end());
}

void UADigMap_draw( const IRegion2D& map, const Region3D& world, Real thick, Real least, std::vector<IRegion2D> *covered )
{
	static std::vector<UADigView> s_all;
	UADigMap_known(s_all, FALSE);
	if (covered)
		covered->clear();
	const Real kx = (map.hi.x - map.lo.x) / (world.hi.x - world.lo.x), ky = (map.hi.y - map.lo.y) / (world.hi.y - world.lo.y);
	const size_t count = s_all.size();
	std::vector<size_t> line_of(count);					// links that join are one line
	for (size_t i = 0; i < count; ++i)
		line_of[i] = i;
	for (size_t i = 0; i < count; ++i)
		for (size_t k = 0; k < i; ++k)
		{
			Bool joined = FALSE;
			for (Int e = 0; e < 4 && !joined && s_all[i].side == s_all[k].side; ++e)
			{
				Coord2D a, b, way;
				s_all[i].link->at(e & 1 ? 1.0f : 0.0f, &a, &way);
				s_all[k].link->at(e & 2 ? 1.0f : 0.0f, &b, &way);
				joined = hypotf(a.x - b.x, a.y - b.y) < 8.0f;
			}
			if (joined && line_of[i] != line_of[k])
			{
				const size_t old = line_of[i];
				for (size_t& l : line_of)
					if (l == old)
						l = line_of[k];
			}
		}
	enum { PARTS = 6 };
	for (size_t l = 0; l < count; ++l)
	{
		std::vector<Coord2D> at, way;						// of all its links, on the screen
		std::vector<const UADigView *> links;
		Coord2D lo = { 1e6f, 1e6f }, hi = { -1e6f, -1e6f };
		for (size_t i = 0; i < count; ++i)
			if (line_of[i] == l)
			{
				links.push_back(&s_all[i]);
				for (Int k = 0; k <= PARTS; ++k)
				{
					Coord2D p, w;
					s_all[i].link->at((Real)k / PARTS, &p, &w);
					p.x = map.lo.x + (p.x - world.lo.x) * kx;
					p.y = map.hi.y - (p.y - world.lo.y) * ky;
					at.push_back(p);
					way.push_back(w);
					lo.x = min(lo.x, p.x);
					lo.y = min(lo.y, p.y);
					hi.x = max(hi.x, p.x);
					hi.y = max(hi.y, p.y);
				}
			}
		if (links.empty())
			continue;
		// a trench is a few pixels long on a map of the whole country, so a short line is drawn as a larger sign of the same form
		const Real grow = max(1.0f, least * (0.75f + 0.25f * links.size()) / max(1.0f, hypotf(hi.x - lo.x, hi.y - lo.y)));
		const Coord2D middle = { (lo.x + hi.x) / 2, (lo.y + hi.y) / 2 };
		for (Coord2D& p : at)
		{
			p.x = middle.x + (p.x - middle.x) * grow;
			p.y = middle.y + (p.y - middle.y) * grow;
		}
		for (Int pass = 0; pass < 2; ++pass)			// first the dark edge
			for (size_t i = 0; i < links.size(); ++i)
			{
				const UADigView& v = *links[i];
				const Int alpha = v.grown < 1.0f ? 150 : 255;
				const Color c = pass ? colour(v.side, alpha) : GameMakeColor(8, 11, 8, alpha * 4 / 5);
				const Real wide = pass ? thick : thick + max(1.5f, thick * 0.9f);
				const Coord2D *p = &at[i * (PARTS + 1)], *w = &way[i * (PARTS + 1)];
				const Bool roomy = v.link->length * kx * grow > thick * 7.0f;		// three teeth or one
				for (Int k = 0; k <= PARTS; ++k)
				{
					if (k > 0)
						line(p[k - 1].x, p[k - 1].y, p[k].x, p[k].y, wide, c);
					if (roomy ? k % 2 == 1 : k == PARTS / 2)			// to the front; the screen is upside down against the map
						line(p[k].x, p[k].y, p[k].x + w[k].y * thick * 2.6f, p[k].y + w[k].x * thick * 2.6f, wide * 0.8f, c);
				}
			}
		if (covered)
		{
			const Real edge = thick * 2.0f;
			covered->push_back({ { (Int)(middle.x + (lo.x - middle.x) * grow - edge), (Int)(middle.y + (lo.y - middle.y) * grow - edge) },
				{ (Int)(middle.x + (hi.x - middle.x) * grow + edge), (Int)(middle.y + (hi.y - middle.y) * grow + edge) } });
		}
	}
}

void UADigMap_sample( Real x, Real y, Real size, Int side )
{
	const Real thick = max(2.0f, size * 0.16f);
	line(x - size, y + thick, x + size, y + thick, thick, colour(side, 255));
	for (Int i = -1; i <= 1; ++i)
		line(x + i * size * 0.6f, y + thick, x + i * size * 0.6f, y - thick * 1.6f, thick * 0.8f, colour(side, 255));
}
