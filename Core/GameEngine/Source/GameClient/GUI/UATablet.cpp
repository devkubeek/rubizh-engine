// UA build, Rubizh map: the command tablet. See UATablet.h.
// The body is one picture (tools/front/tablet.py), the map another one (tools/front/tabletmap.py); everything else is drawn here.
// Places are pixels of a 1920 x 1080 screen inside the body, U() makes them pixels of this one.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/UACamera.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Radar.h"
#include "Common/Team.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Keyboard.h"
#include "GameClient/Mouse.h"
#include "GameClient/UABars.h"
#include "GameClient/UABoard.h"
#include "GameClient/UAChat.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UALines.h"
#include "GameClient/UAMapSigns.h"
#include "GameClient/UAPlaces.h"
#include "GameClient/UAScenes.h"
#include "GameClient/UATablet.h"
#include "GameClient/UADigMap.h"
#include "GameClient/UAWays.h"
#include "GameClient/UATabletFront.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/UADig.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UACoalition.h"
#include "GameLogic/UATrench.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/UAPause.h"
#include "GameLogic/UATakeover.h"
#include "GameNetwork/UAReturn.h"

#include <algorithm>

namespace
{
	const Real BODY_WIDE = 1190.0f, BODY_HIGH = 780.0f, MAP_X = 67.0f, MAP_Y = 41.0f, MAP = 698.0f, SIDE_X = 784.0f, SIDE_WIDE = 326.0f;		// SCREEN in tablet.py
	const UnsignedInt LIFE = 60000, FADES = 6000, MARK_GAP = 250, TELL_GAP = 8000, PING = 3500;		// ms
	enum { PIECE = 16, MOST_STROKES = 220, FOG = 116, GROUND = 46, SQUARES = 8 };
	const Real STEP = 45.0f, TOGETHER = 250.0f;		// world: between two points, of one group
	const WideChar *const COMMAND = L"\x7fUAPLAN ";

	const Color WORDS = GameMakeColor(239, 236, 226, 255), SECOND = GameMakeColor(150, 170, 156, 255), GOLD = GameMakeColor(255, 198, 90, 255), GREEN = GameMakeColor(140, 214, 104, 255);
	const Color BLACK = GameMakeColor(9, 12, 9, 235), ENEMY = GameMakeColor(255, 96, 74, 255), KEYS = GameMakeColor(27, 37, 34, 255), KEY_EDGE = GameMakeColor(62, 79, 72, 255);

	const UATabletTool ORDER[UATABLET_TOOLS] = { UATABLET_ARROW, UATABLET_LINE, UATABLET_STRIKE, UATABLET_HOLD, UATABLET_DANGER, UATABLET_ERASE };
	const WideChar *nameOf( UATabletTool tool )
	{
		switch (tool)
		{
			case UATABLET_ARROW: return UA_T(L"\u0421\u0442\u0440\u0456\u043b\u043a\u0430", L"Arrow");
			case UATABLET_LINE: return UA_T(L"\u041b\u0456\u043d\u0456\u044f", L"Line");
			case UATABLET_STRIKE: return UA_T(L"\u0423\u0434\u0430\u0440", L"Strike");
			case UATABLET_HOLD: return UA_T(L"\u0422\u0440\u0438\u043c\u0430\u0442\u0438", L"Hold");
			case UATABLET_DANGER: return UA_T(L"\u041d\u0435\u0431\u0435\u0437\u043f\u0435\u043a\u0430", L"Danger");
			default: return UA_T(L"\u0421\u0442\u0435\u0440\u0442\u0438 \u0441\u0432\u043e\u0454", L"Erase mine");
		}
	}

	/// lines on a field of 24 x 24
	struct Line { Real x0, y0, x1, y1; };
	const std::vector<Line> SIGNS[UATABLET_TOOLS] = {
		{ { 4, 20, 6, 14 }, { 6, 14, 17, 3 }, { 17, 3, 21, 7 }, { 21, 7, 10, 18 }, { 10, 18, 4, 20 } },
		{ { 4, 20, 20, 4 }, { 10, 4, 20, 4 }, { 20, 4, 20, 14 } },
		{ { 8, 5, 16, 5 }, { 16, 5, 19, 8 }, { 19, 8, 19, 16 }, { 19, 16, 16, 19 }, { 16, 19, 8, 19 }, { 8, 19, 5, 16 }, { 5, 16, 5, 8 }, { 5, 8, 8, 5 }, { 12, 2, 12, 9 }, { 12, 15, 12, 22 }, { 2, 12, 9, 12 }, { 15, 12, 22, 12 } },
		{ { 12, 2, 20, 5 }, { 20, 5, 20, 12 }, { 20, 12, 17, 18 }, { 17, 18, 12, 22 }, { 12, 22, 7, 18 }, { 7, 18, 4, 12 }, { 4, 12, 4, 5 }, { 4, 5, 12, 2 } },
		{ { 12, 3, 22, 20 }, { 22, 20, 2, 20 }, { 2, 20, 12, 3 }, { 12, 9, 12, 14 }, { 12, 16.5f, 12, 18 } },
		{ { 8, 20, 3, 15 }, { 3, 15, 14, 4 }, { 14, 4, 21, 11 }, { 21, 11, 12, 20 }, { 8, 20, 20, 20 }, { 8, 9, 15, 16 } } };

	enum { TXT_CLOCK = 1, TXT_LINK, TXT_TITLE, TXT_TOOL = 10, TXT_NUMBER = 20, TXT_DRAW = 30, TXT_FRIEND = 32, TXT_DID = 40, TXT_NOTE = 50, TXT_CLOSE = 54, TXT_ASK, TXT_LETTER = 60, TXT_DIGIT = 70, TXT_WHO = 80, TXT_GROUP = 100 };

	GameWindow *s_window = nullptr;
	UALines s_lines;
	Real s_unit = 1.0f;
	ICoord2D s_corner = { 0, 0 };
	IRegion2D s_map = { { 0, 0 }, { 0, 0 } }, s_keys[UATABLET_TOOLS], s_close = { { 0, 0 }, { 0, 0 } };
	Region3D s_world;

	UATabletTool s_tool = UATABLET_ARROW;
	std::vector<UATabletStroke> s_strokes;
	std::vector<Coord2D> s_drawing;			///< the piece under the pointer, not sent yet
	Bool s_pressed = FALSE;
	UnsignedInt s_markMs = 0, s_openedMs = 0;
	// what a friend drew while the tablet was closed
	Int s_news = 0, s_newsPlayer = -1;
	Coord2D s_newsAt = { 0.0f, 0.0f };
	UnsignedInt s_newsMs = 0, s_told[MAX_PLAYER_COUNT] = { 0 }, s_drew[MAX_PLAYER_COUNT] = { 0 };

	struct Group
	{
		Int owner;												///< index of the player, -1 = the enemies
		Coord2D middle, shown, sum;
		Int count, signs[UAMAPSIGNS_MOST];		///< how many of each sign
		UnsignedInt color;
		IRegion2D plate;
	};
	std::vector<Group> s_groups;
	struct Shade { Int x, y, wide, alpha; };
	std::vector<Shade> s_fog;						///< squares of the map that the own side does not see now
	UnsignedInt s_lookMs = 0;

	Int U( Real v ) { return (Int)(v * s_unit + 0.5f); }
	IRegion2D box( Real x, Real y, Real wide, Real high )
	{
		const IRegion2D r = { { s_corner.x + U(x), s_corner.y + U(y) }, { s_corner.x + U(x + wide), s_corner.y + U(y + high) } };
		return r;
	}
	Bool isIn( const IRegion2D& r, const ICoord2D& p ) { return p.x >= r.lo.x && p.x < r.hi.x && p.y >= r.lo.y && p.y < r.hi.y; }
	ICoord2D pointer() { return TheMouse->getMouseStatus()->pos; }
	void fill( const IRegion2D& r, Color c ) { TheDisplay->drawFillRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, c); }
	void frame( const IRegion2D& r, Color c ) { TheDisplay->drawOpenRect(r.lo.x, r.lo.y, r.hi.x - r.lo.x, r.hi.y - r.lo.y, max(1.0f, 1.3f * s_unit), c); }
	Color faded( Color c, Real part )
	{
		UnsignedByte r, g, b, a;
		GameGetColorComponents(c, &r, &g, &b, &a);
		return GameMakeColor(r, g, b, (Int)(a * part));
	}
	Int text( Int place, const UnicodeString& t, Real size, UALines::Face face, const IRegion2D& r, Int align, Color c )
	{
		return s_lines.draw(place, t, max(size * s_unit, min(size, 12.5f)), face, r, align, c);
	}

	void sign( UATabletTool tool, Real x, Real y, Real size, Color c )		// (x, y) is its middle, all in pixels
	{
		const Real k = size / 24.0f, wide = max(1.4f, 2.2f * k);
		for (const Line& l : SIGNS[tool])
			TheDisplay->drawLine((Int)floorf(x + (l.x0 - 12) * k + 0.5f), (Int)floorf(y + (l.y0 - 12) * k + 0.5f), (Int)floorf(x + (l.x1 - 12) * k + 0.5f), (Int)floorf(y + (l.y1 - 12) * k + 0.5f), wide, c);
	}

	Coord2D onScreen( const Coord2D& at )
	{
		Coord2D p;
		p.x = s_map.lo.x + (at.x - s_world.lo.x) / (s_world.hi.x - s_world.lo.x) * (s_map.hi.x - s_map.lo.x);
		p.y = s_map.hi.y - (at.y - s_world.lo.y) / (s_world.hi.y - s_world.lo.y) * (s_map.hi.y - s_map.lo.y);
		return p;
	}
	Coord2D onMap( const ICoord2D& p )
	{
		Coord2D at;
		at.x = s_world.lo.x + clamp(0.0f, (Real)(p.x - s_map.lo.x) / (s_map.hi.x - s_map.lo.x), 1.0f) * (s_world.hi.x - s_world.lo.x);
		at.y = s_world.lo.y + clamp(0.0f, (Real)(s_map.hi.y - p.y) / (s_map.hi.y - s_map.lo.y), 1.0f) * (s_world.hi.y - s_world.lo.y);
		return at;
	}

	Player *me() { return ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr; }
	Bool plays() { const Player *p = me(); return p && p->isPlayerActive() && !p->isPlayerObserver() && !TheGameLogic->isInReplayGame(); }
	Bool isFriend( const Player *p )
	{
		Player *mine = me();
		return p && mine && (p == mine || (p->getDefaultTeam() && mine->getRelationship(p->getDefaultTeam()) == ALLIES));
	}

	// ---- strokes
	void prune()
	{
		const UnsignedInt now = timeGetTime();
		s_strokes.erase(std::remove_if(s_strokes.begin(), s_strokes.end(), [now]( const UATabletStroke& s ) { return now - s.since >= LIFE; }), s_strokes.end());
	}

	void add( const Player *from, UATabletTool tool, const std::vector<Coord2D>& at )
	{
		const Int player = from->getPlayerIndex();
		if (tool == UATABLET_ERASE)
		{
			s_strokes.erase(std::remove_if(s_strokes.begin(), s_strokes.end(), [player]( const UATabletStroke& s ) { return s.player == player; }), s_strokes.end());
			return;
		}
		if ((Int)s_strokes.size() >= MOST_STROKES)
			s_strokes.erase(s_strokes.begin());
		UATabletStroke s;
		s.tool = tool;
		s.player = player;
		s.color = UADraw_playerColor(from);
		s.since = timeGetTime();
		s.at = at;
		s_strokes.push_back(s);
		if (from == me())
			return;
		// the pieces of one long line follow each other at once and are one drawing
		const Bool another = s.since - s_drew[player] > 900 || !s_drew[player];
		s_drew[player] = s.since;
		if (UATablet_isShown() || !another)
			return;
		s_news = min(9, s_news + 1);
		s_newsPlayer = player;
		s_newsAt = at[0];
		if (s_told[player] && s.since - s_told[player] < TELL_GAP)
			return;
		s_told[player] = s_newsMs = s.since;
		UAChat_plan(from);
		if (TheAudio)
		{
			AudioEventRTS sound("UA_MapPing");
			sound.setVolume(0.6f);
			TheAudio->addAudioEvent(&sound);
		}
	}

	/// what is under the pointer goes out; the line goes on from its last point while the button is held
	void sendPiece( Bool end )
	{
		if (s_drawing.size() < 2)
			return;
		UATablet_place(end && s_tool == UATABLET_ARROW ? UATABLET_ARROW : UATABLET_LINE, &s_drawing[0], (Int)s_drawing.size());
		const Coord2D last = s_drawing.back();
		s_drawing.assign(1, last);
	}

	void followPointer()
	{
		if (!s_pressed)
			return;
		const Coord2D at = onMap(pointer());
		const Real dx = at.x - s_drawing.back().x, dy = at.y - s_drawing.back().y;
		const Bool up = TheMouse->getMouseStatus()->leftState == MBS_Up;
		if (dx * dx + dy * dy >= STEP * STEP || (up && dx * dx + dy * dy > 100.0f))
		{
			s_drawing.push_back(at);
			if ((Int)s_drawing.size() >= PIECE && !up)
			{
				// the end of an arrow needs a few points for its direction, so they stay here
				std::vector<Coord2D> rest(s_drawing.end() - 4, s_drawing.end());
				s_drawing.resize(s_drawing.size() - 3);
				sendPiece(FALSE);
				s_drawing = rest;
			}
		}
		if (up)
		{
			sendPiece(TRUE);
			s_drawing.clear();
			s_pressed = FALSE;
		}
	}

	void drawPath( const std::vector<Coord2D>& at, Bool arrow, Real wide, Color c )
	{
		if (at.size() < 2)
			return;
		std::vector<Coord2D> p;
		for (size_t i = 0; i + 1 < at.size(); ++i)		// a smooth line through all points
		{
			const Coord2D a = onScreen(at[i ? i - 1 : 0]), b = onScreen(at[i]), d = onScreen(at[i + 1]), e = onScreen(at[min(i + 2, at.size() - 1)]);
			for (Int s = 0; s < 5; ++s)
			{
				const Real t = s / 5.0f, t2 = t * t, t3 = t2 * t;
				Coord2D q;
				q.x = 0.5f * (2 * b.x + (d.x - a.x) * t + (2 * a.x - 5 * b.x + 4 * d.x - e.x) * t2 + (3 * b.x - a.x - 3 * d.x + e.x) * t3);
				q.y = 0.5f * (2 * b.y + (d.y - a.y) * t + (2 * a.y - 5 * b.y + 4 * d.y - e.y) * t2 + (3 * b.y - a.y - 3 * d.y + e.y) * t3);
				p.push_back(q);
			}
		}
		p.push_back(onScreen(at.back()));
		ICoord2D tip = { 0, 0 }, left = tip, right = tip;
		if (arrow)
		{
			// its direction is that of the last piece as long as the head itself; the line ends inside the head
			const Coord2D end = p.back();
			const Real size = wide * 3.6f;
			size_t from = p.size() - 1;
			while (from > 0 && hypotf(end.x - p[from].x, end.y - p[from].y) < size)
				--from;
			const Real length = max(1.0f, (Real)hypotf(end.x - p[from].x, end.y - p[from].y)), x = (end.x - p[from].x) / length, y = (end.y - p[from].y) / length;
			tip.x = (Int)end.x; tip.y = (Int)end.y;
			left.x = (Int)(end.x - x * size - y * size * 0.62f); left.y = (Int)(end.y - y * size + x * size * 0.62f);
			right.x = (Int)(end.x - x * size + y * size * 0.62f); right.y = (Int)(end.y - y * size - x * size * 0.62f);
			while (p.size() > 1 && hypotf(end.x - p.back().x, end.y - p.back().y) < size * 0.7f)
				p.pop_back();
			Coord2D neck;
			neck.x = end.x - x * size * 0.7f; neck.y = end.y - y * size * 0.7f;
			p.push_back(neck);
		}
		for (size_t i = 0; i + 1 < p.size(); ++i)
			TheDisplay->drawLine((Int)(p[i].x + 0.5f), (Int)(p[i].y + 0.5f), (Int)(p[i + 1].x + 0.5f), (Int)(p[i + 1].y + 0.5f), wide, c);
		if (arrow)
			TheDisplay->uaDrawTriangle(tip, left, right, c);
	}

	void disc( Real x, Real y, Real size, Color ground, Color edge )
	{
		enum { PARTS = 24 };
		ICoord2D middle = { (Int)x, (Int)y }, last = { 0, 0 };
		std::vector<ICoord2D> rim;
		for (Int i = 0; i <= PARTS; ++i)
		{
			const Real a = 2.0f * PI * i / PARTS;
			const ICoord2D p = { (Int)floorf(x + cosf(a) * size + 0.5f), (Int)floorf(y + sinf(a) * size + 0.5f) };
			if (i)
				TheDisplay->uaDrawTriangle(middle, last, p, ground);
			last = p;
			rim.push_back(p);
		}
		for (Int i = 0; i < PARTS; ++i)
			TheDisplay->drawLine(rim[i].x, rim[i].y, rim[i + 1].x, rim[i + 1].y, max(1.5f, 2.8f * s_unit), edge);
	}

	void ring( const Coord2D& p, Real part, Color c )
	{
		enum { PARTS = 32 };
		const Real wave = fmodf(part * 3.0f, 1.0f), size = (26.0f + 46.0f * wave) * s_unit;
		for (Int i = 0; i < PARTS; ++i)
		{
			const Real a = 2.0f * PI * i / PARTS, b = 2.0f * PI * (i + 1) / PARTS;
			TheDisplay->drawLine((Int)(p.x + cosf(a) * size), (Int)(p.y + sinf(a) * size), (Int)(p.x + cosf(b) * size), (Int)(p.y + sinf(b) * size), max(2.0f, 3.5f * s_unit), faded(c, 1.0f - wave));
		}
	}

	void drawStrokes()
	{
		const Real wide = max(3.0f, 5.5f * s_unit);
		Int named = 0;
		const auto each = [&]( const UATabletStroke& s, Bool own )
		{
			const Real strong = own ? 1.0f : UATablet_strength(s);
			const Color c = faded((Color)s.color, strong);
			if (s.at.size() > 1)
			{
				drawPath(s.at, s.tool == UATABLET_ARROW, wide + 3.0f, GameMakeColor(0, 0, 0, (Int)(130 * strong)));
				drawPath(s.at, s.tool == UATABLET_ARROW, wide, c);
			}
			else if (!s.at.empty())
			{
				const Coord2D p = onScreen(s.at[0]);
				disc(p.x, p.y, 21.0f * s_unit, faded(BLACK, strong), c);
				sign(s.tool, p.x, p.y, 25.0f * s_unit, c);
			}
		};
		for (const UATabletStroke& s : s_strokes)
			each(s, FALSE);
		if (s_drawing.size() > 1)
		{
			UATabletStroke s;
			s.tool = s_tool;
			s.color = UADraw_playerColor(me());
			s.since = 0;
			s.at = s_drawing;
			each(s, TRUE);
		}
		// the name of a friend stands at the newest thing that he drew
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			const UATabletStroke *newest = nullptr;
			for (const UATabletStroke& s : s_strokes)
				if (s.player == i && ThePlayerList->getNthPlayer(i) != me())
					newest = &s;
			if (!newest || named >= 6)
				continue;
			const Coord2D p = onScreen(newest->at[0]);
			const IRegion2D r = { { (Int)p.x + U(-90), (Int)p.y - U(46) }, { (Int)p.x + U(90), (Int)p.y - U(22) } };
			text(TXT_WHO + named++, UACoalition_name(ThePlayerList->getNthPlayer(i)), 16, UALines::BOLD, r, 0, faded((Color)newest->color, UATablet_strength(*newest)));
		}
	}

	// ---- troops and what is seen
	void lookAround()
	{
		const UnsignedInt now = timeGetTime();
		if (now - s_lookMs < 300 && s_lookMs)
			return;
		s_lookMs = now ? now : 1;
		Player *mine = me();
		const Bool radar = UATablet_hasRadar();
		for (Group& g : s_groups)
		{
			g.count = 0;
			g.sum.x = g.sum.y = 0.0f;
			memset(g.signs, 0, sizeof(g.signs));
		}
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			const Player *owner = obj->getControllingPlayer();
			const Int side = UAHud_sideOfObject(obj);
			if (side == 0 || !owner || obj->isEffectivelyDead() || obj->getContainedBy() || obj->isKindOf(KINDOF_HARVESTER) || obj->isKindOf(KINDOF_DOZER))
				continue;
			const Int troop = UABars_troopOf(obj);
			if (troop == UATROOP_NONE)
				continue;
			const Bool own = isFriend(owner);
			if (!own && (!radar || !UATablet_sees(obj)))
				continue;
			const Int index = own ? owner->getPlayerIndex() : -1;
			const Real x = obj->getPosition()->x, y = obj->getPosition()->y;
			Group *best = nullptr;
			Real nearest = TOGETHER * TOGETHER;
			for (Group& g : s_groups)
			{
				const Real dx = g.middle.x - x, dy = g.middle.y - y, d = dx * dx + dy * dy;
				if (g.owner == index && d < nearest)
				{
					nearest = d;
					best = &g;
				}
			}
			if (!best)
			{
				Group g = {};
				g.owner = index;
				g.middle.x = g.shown.x = x;
				g.middle.y = g.shown.y = y;
				g.color = own ? UADraw_playerColor(owner) : (UnsignedInt)GameMakeColor(255, 255, 255, 255) & (0xff000000u | (UATabletFront_side() == 1 ? UATABLET_EAST : UATABLET_WEST));
				s_groups.push_back(g);
				best = &s_groups.back();
			}
			++best->count;
			++best->signs[UAMapSigns_of(obj, troop)];
			best->sum.x += x;
			best->sum.y += y;
		}
		s_groups.erase(std::remove_if(s_groups.begin(), s_groups.end(), []( const Group& g ) { return g.count == 0; }), s_groups.end());
		for (Group& g : s_groups)
		{
			g.middle.x = g.sum.x / g.count;
			g.middle.y = g.sum.y / g.count;
		}
		// two that grew together are one
		for (size_t i = 0; i < s_groups.size(); ++i)
			for (size_t j = i + 1; j < s_groups.size(); )
			{
				Group &a = s_groups[i], &b = s_groups[j];
				if (a.owner != b.owner || hypotf(a.middle.x - b.middle.x, a.middle.y - b.middle.y) > 0.6f * TOGETHER)
				{
					++j;
					continue;
				}
				a.middle.x = (a.middle.x * a.count + b.middle.x * b.count) / (a.count + b.count);
				a.middle.y = (a.middle.y * a.count + b.middle.y * b.count) / (a.count + b.count);
				a.count += b.count;
				for (Int t = 0; t < UAMAPSIGNS_MOST; ++t)
					a.signs[t] += b.signs[t];
				s_groups.erase(s_groups.begin() + j);
			}

		// what is not seen is darker; asked in large squares, drawn soft in small ones
		static Real s_dark[GROUND + 1][GROUND + 1];
		const Bool all = !plays();
		for (Int y = 0; y <= GROUND; ++y)
			for (Int x = 0; x <= GROUND; ++x)
			{
				Coord3D at;
				at.x = s_world.lo.x + (s_world.hi.x - s_world.lo.x) * clamp(0.004f, (Real)x / GROUND, 0.996f);
				at.y = s_world.lo.y + (s_world.hi.y - s_world.lo.y) * clamp(0.004f, (Real)y / GROUND, 0.996f);
				at.z = 0.0f;
				s_dark[y][x] = all || ThePartitionManager->getShroudStatusForPlayer(mine->getPlayerIndex(), &at) == CELLSHROUD_CLEAR ? 0.0f : 1.0f;
			}
		s_fog.clear();
		for (Int y = 0; y < FOG; ++y)
		{
			Shade run = { 0, y, 0, -1 };
			for (Int x = 0; x <= FOG; ++x)
			{
				Int alpha = -1;
				if (x < FOG)
				{
					const Real fx = (x + 0.5f) * GROUND / FOG, fy = (y + 0.5f) * GROUND / FOG;
					const Int ix = (Int)fx, iy = (Int)fy;
					const Real tx = fx - ix, ty = fy - iy;
					const Real dark = (s_dark[iy][ix] * (1 - tx) + s_dark[iy][ix + 1] * tx) * (1 - ty) + (s_dark[iy + 1][ix] * (1 - tx) + s_dark[iy + 1][ix + 1] * tx) * ty;
					alpha = 18 * (Int)(dark * 6.0f + 0.5f);
				}
				if (alpha == run.alpha)
				{
					++run.wide;
					continue;
				}
				if (run.alpha > 0)
					s_fog.push_back(run);
				run.x = x;
				run.wide = 1;
				run.alpha = alpha;
			}
		}
	}

	void drawGround()
	{
		static const Image *s_ground = nullptr;
		if (!s_ground && !(s_ground = TheMappedImageCollection->findImageByName("UA_TabletMap")))
			s_ground = TheMappedImageCollection->findImageByName("UA_MapShot");
		if (s_ground)
			TheDisplay->drawImage(s_ground, s_map.lo.x, s_map.lo.y, s_map.hi.x, s_map.hi.y);
		const Int wide = s_map.hi.x - s_map.lo.x, high = s_map.hi.y - s_map.lo.y;
		TheDisplay->beginBatch();
		for (const Shade& f : s_fog)
		{
			const Int x0 = s_map.lo.x + wide * f.x / FOG, x1 = s_map.lo.x + wide * (f.x + f.wide) / FOG, y0 = s_map.hi.y - high * (f.y + 1) / FOG, y1 = s_map.hi.y - high * f.y / FOG;
			TheDisplay->drawFillRect(x0, y0, x1 - x0, y1 - y0, GameMakeColor(4, 7, 5, f.alpha * 55 / 100));
		}
		TheDisplay->endBatch();
		UATabletFront_draw(s_map, s_world, s_unit);
		TheDisplay->beginBatch();
		for (Int i = 1; i < SQUARES; ++i)
		{
			TheDisplay->drawFillRect(s_map.lo.x + wide * i / SQUARES, s_map.lo.y, 1, high, GameMakeColor(207, 224, 192, 34));
			TheDisplay->drawFillRect(s_map.lo.x, s_map.lo.y + high * i / SQUARES, wide, 1, GameMakeColor(207, 224, 192, 34));
		}
		TheDisplay->endBatch();
		for (Int i = 0; i < SQUARES; ++i)		// "strike at F3"
		{
			UnicodeString t;
			t.format(L"%lc", L'A' + i);
			IRegion2D r = { { s_map.lo.x + wide * i / SQUARES, s_map.lo.y + U(2) }, { s_map.lo.x + wide * (i + 1) / SQUARES, s_map.lo.y + U(20) } };
			text(TXT_LETTER + i, t, 13, UALines::PLAIN, r, 0, GameMakeColor(207, 224, 192, 170));
			t.format(L"%d", i + 1);
			r.lo.x = s_map.lo.x + U(6);
			r.hi.x = r.lo.x + U(30);
			r.lo.y = s_map.lo.y + high * i / SQUARES;
			r.hi.y = s_map.lo.y + high * (i + 1) / SQUARES;
			text(TXT_DIGIT + i, t, 13, UALines::PLAIN, r, -1, GameMakeColor(207, 224, 192, 170));
		}
		UATabletFront_drawPlaces(s_map, s_world, s_unit);
	}

	/// the orders under way: a line for a squad in the colour of its owner; broken and with a sight at its end = to fight
	void drawWays()
	{
		static std::vector<UAWay> s_ways;
		UAWays_find(s_ways, TRUE, FALSE);
		TheDisplay->beginBatch();
		for (const UAWay& w : s_ways)
		{
			const Player *owner = ThePlayerList->getNthPlayer(w.player);
			const Color c = faded((Color)UADraw_playerColor(owner), owner == me() ? 0.95f : 0.6f);
			const Real wide = max(1.4f, 2.4f * s_unit), dash = 9.0f * s_unit;
			std::vector<Coord2D> p;
			for (const Coord2D& at : w.at)
				p.push_back(onScreen(at));
			const Coord2D end = p.back();
			for (Int pass = 0; pass < 2; ++pass)		// a dark edge under it
			{
				const Color colour = pass ? c : faded(BLACK, 0.55f);
				const Real thick = pass ? wide : wide + 2.0f;
				Real left = 0.0f;
				Bool on = TRUE;
				for (size_t i = p.size() - 1; i > 0; --i)		// from the goal, so that the dashes stand still
				{
					const Real length = hypotf(p[i - 1].x - p[i].x, p[i - 1].y - p[i].y);
					for (Real t = 0.0f; t < length; )
					{
						const Real step = w.attack ? min(length - t, dash - left) : length;
						if (on && length > 0.0f)
						{
							const Real a = t / length, b = (t + step) / length;
							TheDisplay->drawLine((Int)(p[i].x + (p[i - 1].x - p[i].x) * a + 0.5f), (Int)(p[i].y + (p[i - 1].y - p[i].y) * a + 0.5f),
								(Int)(p[i].x + (p[i - 1].x - p[i].x) * b + 0.5f), (Int)(p[i].y + (p[i - 1].y - p[i].y) * b + 0.5f), thick, colour);
						}
						t += step;
						left += step;
						if (w.attack && left >= dash - 0.01f)
						{
							left = 0.0f;
							on = !on;
						}
						if (step <= 0.0f)
							break;
					}
				}
			}
			if (w.attack)
				sign(UATABLET_STRIKE, end.x, end.y, 20.0f * s_unit, c);
			else
			{
				// its direction is that of the last piece as long as the head
				size_t from = p.size() - 1;
				const Real size = 11.0f * s_unit;
				while (from > 0 && hypotf(end.x - p[from].x, end.y - p[from].y) < size)
					--from;
				const Real length = max(1.0f, (Real)hypotf(end.x - p[from].x, end.y - p[from].y)), x = (end.x - p[from].x) / length, y = (end.y - p[from].y) / length;
				const ICoord2D tip = { (Int)(end.x + x * size * 0.4f), (Int)(end.y + y * size * 0.4f) };
				const ICoord2D one = { (Int)(end.x - x * size - y * size * 0.6f), (Int)(end.y - y * size + x * size * 0.6f) }, other = { (Int)(end.x - x * size + y * size * 0.6f), (Int)(end.y - y * size - x * size * 0.6f) };
				TheDisplay->uaDrawTriangle(tip, one, other, c);
			}
		}
		TheDisplay->endBatch();
	}

	/// the kinds of its troops, the most numerous first, three at most
	Int kindsOf( const Group& g, Int *kinds )
	{
		Int found[3] = { -1, -1, -1 }, n = 0;
		for (Int sign = 0; sign < UAMAPSIGNS_MOST; ++sign)
		{
			if (g.signs[sign] == 0)
				continue;
			Int at = n;
			while (at > 0 && g.signs[found[at - 1]] < g.signs[sign])
				--at;
			if (at >= 3)
				continue;
			n = min(3, n + 1);
			for (Int i = n - 1; i > at; --i)
				found[i] = found[i - 1];
			found[at] = sign;
		}
		for (Int i = 0; kinds && i < 3; ++i)
			kinds[i] = found[i];
		return n;
	}

	void drawGroups( Real dt )
	{
		const Real soft = 1.0f - expf(-dt / 0.35f);
		const Int part = U(37), high = U(23);		// a part for each kind of troops
		static std::vector<IRegion2D> taken;		// the plates leave the lines of the trenches free
		taken.clear();
		if (UADig_on())
			UADigMap_draw(s_map, s_world, max(2.0f, 4.2f * s_unit), 46.0f * s_unit, &taken);
		const UAPlace *places = nullptr;
		for (Int i = UAPlaces_all(&places) - 1; i >= 0; --i)		// and what is to be captured
		{
			Coord2D at;
			at.x = places[i].at.x;
			at.y = places[i].at.y;
			const Coord2D p = onScreen(at);
			const IRegion2D r = { { (Int)p.x - U(12), (Int)p.y - U(12) }, { (Int)p.x + U(12), (Int)p.y + U(12) } };
			taken.push_back(r);
		}
		for (Group& g : s_groups)
		{
			g.shown.x += (g.middle.x - g.shown.x) * soft;
			g.shown.y += (g.middle.y - g.shown.y) * soft;
			const Coord2D p = onScreen(g.shown);
			const Int wide = part * kindsOf(g, nullptr) + U(3);
			IRegion2D r = { { (Int)p.x - wide / 2, (Int)p.y - high / 2 }, { 0, 0 } };
			r.lo.x = max(s_map.lo.x + 2, min(s_map.hi.x - wide - 2, r.lo.x));
			for (Int tries = 0; tries < 6; ++tries)		// plates do not cover each other
			{
				const IRegion2D *other = nullptr;
				for (const IRegion2D& t : taken)
					if (r.lo.x < t.hi.x && r.lo.x + wide > t.lo.x && r.lo.y < t.hi.y && r.lo.y + high > t.lo.y)
						other = &t;
				if (!other)
					break;
				r.lo.y = other->hi.y + 2;
			}
			r.lo.y = max(s_map.lo.y + 2, min(s_map.hi.y - high - 2, r.lo.y));
			r.hi.x = r.lo.x + wide;
			r.hi.y = r.lo.y + high;
			taken.push_back(r);
			g.plate = r;
		}
		Int id = TXT_GROUP;
		for (const Group& g : s_groups)
		{
			fill(g.plate, BLACK);
			frame(g.plate, (Color)g.color);
			Int kinds[3];
			const Int n = kindsOf(g, kinds), size = max(12, U(15));
			for (Int i = 0; i < n; ++i)
			{
				const Int x = g.plate.lo.x + U(3) + part * i, count = g.signs[kinds[i]];
				UAMapSigns_draw(UAMapSigns_group(kinds[i], count), x + U(3) + size / 2, (g.plate.lo.y + g.plate.hi.y) / 2, size, (Color)g.color);
				const IRegion2D r = { { x + U(3) + size, g.plate.lo.y }, { x + part, g.plate.hi.y } };
				UnicodeString t;
				t.format(L"%d", count);
				text(id++, t, 14, UALines::BOLD, r, 0, WORDS);
			}
		}
	}

	// ---- the right side of the screen
	void drawSide()
	{
		const ICoord2D mouse = pointer();
		static const AsciiString CLOCK("RzA6Clock");
		const TCounter *clock = TheScriptEngine ? TheScriptEngine->getCounter(CLOCK) : nullptr;
		const Int seconds = max(0, clock ? clock->value : (Int)TheGameLogic->getFrame()) / LOGICFRAMES_PER_SECOND;
		UnicodeString t;
		t.format(L"%d:%02d", seconds / 60, seconds % 60);
		IRegion2D r = box(SIDE_X, 48, SIDE_WIDE, 26);
		const Int wide = text(TXT_CLOCK, t, 15, UALines::BOLD, r, -1, SECOND);
		Int friends = 0;
		for (Int i = 0; TheGameInfo && i < MAX_SLOTS; ++i)
		{
			const GameSlot *seat = TheGameInfo->getConstSlot(i);
			const Player *p = seat && seat->isHuman() ? ThePlayerList->getPlayerFromSlotIndex(i) : nullptr;
			friends += p && p != me() && isFriend(p) && (!TheNetwork || TheNetwork->isPlayerConnected(i) || UATakeover_hosted(p));
		}
		const Bool radar = UATablet_hasRadar();
		if (!radar)
			t = UA_T(L"\u0411\u0435\u0437 \u0440\u0430\u0434\u0430\u0440\u0430: \u0432\u043e\u0440\u043e\u0433\u0430 \u043d\u0435 \u0432\u0438\u0434\u043d\u043e", L"No radar: the enemy is not shown");
		else if (friends)
			t.format(UA_T(L"\u041d\u0430 \u0437\u0432\u02bc\u044f\u0437\u043a\u0443 \u0441\u043e\u044e\u0437\u043d\u0438\u043a\u0456\u0432: %d", L"Friends connected: %d"), friends);
		else
			t = UA_T(L"\u0416\u0438\u0432\u0438\u0445 \u0441\u043e\u044e\u0437\u043d\u0438\u043a\u0456\u0432 \u043d\u0435\u043c\u0430\u0454", L"No human friends");
		r.lo.x += wide + U(14);
		const Color link = !radar ? ENEMY : friends ? GREEN : SECOND;
		TheDisplay->drawFillRect(r.lo.x, (r.lo.y + r.hi.y) / 2 - U(4), U(8), U(8), link);
		r.lo.x += U(16);
		text(TXT_LINK, t, 15, UALines::PLAIN, r, -1, link);
		text(TXT_TITLE, UnicodeString(UA_T(L"\u041f\u041b\u0410\u041d \u0411\u041e\u042e", L"BATTLE PLAN")), 28, UALines::TITLE, box(SIDE_X, 78, SIDE_WIDE, 40), -1, GOLD);

		const Color own = (Color)UADraw_playerColor(me());
		const Bool may = plays();
		for (Int i = 0; i < UATABLET_TOOLS; ++i)
		{
			r = s_keys[i] = box(SIDE_X, 126.0f + i * 50, SIDE_WIDE, 44);
			const Bool chosen = may && s_tool == ORDER[i], lit = may && isIn(r, mouse);
			fill(r, lit ? GameMakeColor(38, 54, 49, 255) : KEYS);
			frame(r, chosen ? own : lit ? SECOND : KEY_EDGE);
			if (chosen)
				fill(r, faded(own, 0.16f));
			const Color c = chosen ? own : may ? WORDS : faded(SECOND, 0.6f);
			sign(ORDER[i], r.lo.x + 26.0f * s_unit, 0.5f * (r.lo.y + r.hi.y), 23.0f * s_unit, c);
			r.lo.x += U(48);
			r.hi.x -= U(14);
			text(TXT_TOOL + i, UnicodeString(nameOf(ORDER[i])), 17, UALines::PLAIN, r, -1, c);
			t.format(L"%d", i + 1);
			text(TXT_NUMBER + i, t, 15, UALines::TITLE, r, 1, SECOND);
		}

		// who draws and what he did last
		text(TXT_DRAW, UnicodeString(UA_T(L"\u041c\u0410\u041b\u042e\u042e\u0422\u042c", L"DRAWING")), 17, UALines::TITLE, box(SIDE_X, 438, SIDE_WIDE, 30), -1, SECOND);
		Real y = 470.0f;
		for (Int i = 0, n = 0; TheGameInfo && i < MAX_SLOTS && n < 4; ++i)
		{
			const GameSlot *seat = TheGameInfo->getConstSlot(i);
			const Player *p = seat && seat->isHuman() ? ThePlayerList->getPlayerFromSlotIndex(i) : nullptr;
			if (!p || !isFriend(p) || p->isPlayerObserver())
				continue;
			const Color c = (Color)UADraw_playerColor(p);
			r = box(SIDE_X, y, SIDE_WIDE, 32);
			TheDisplay->drawFillRect(r.lo.x, (r.lo.y + r.hi.y) / 2 - U(6), U(13), U(13), c);
			const UATabletStroke *last = nullptr;
			for (const UATabletStroke& s : s_strokes)
				if (s.player == p->getPlayerIndex())
					last = &s;
			const Int did = last ? text(TXT_DID + n, UnicodeString(nameOf(last->tool)), 14, UALines::PLAIN, r, 1, SECOND) : 0;
			r.lo.x += U(24);
			r.hi.x -= did + U(10);
			text(TXT_FRIEND + n, seat->getName(), 17, UALines::BOLD, r, -1, c);
			++n;
			y += 33.0f;
		}

		text(TXT_NOTE, UnicodeString(UA_T(L"\u0412\u0438\u0434\u043d\u043e \u043b\u0438\u0448\u0435 \u0441\u043e\u044e\u0437\u043d\u0438\u043a\u0430\u043c, 1 \u0445\u0432", L"Only friends see it, for a minute")), 15, UALines::BOLD, box(SIDE_X, 632, SIDE_WIDE, 24), -1, GREEN);
		text(TXT_NOTE + 1, UnicodeString(UA_T(L"\u041f\u0440\u0430\u0432\u0430 \u043a\u043d\u043e\u043f\u043a\u0430: \u043a\u0430\u043c\u0435\u0440\u0430 \u043b\u0435\u0442\u0438\u0442\u044c \u0442\u0443\u0434\u0438", L"Right button: the camera goes there")), 14, UALines::PLAIN, box(SIDE_X, 656, SIDE_WIDE, 22), -1, SECOND);
		s_close = box(SIDE_X, 690, SIDE_WIDE, 44);
		const Bool lit = isIn(s_close, mouse);
		fill(s_close, lit ? GameMakeColor(52, 68, 62, 255) : GameMakeColor(38, 50, 46, 255));
		frame(s_close, lit ? GOLD : GameMakeColor(91, 111, 102, 255));
		text(TXT_CLOSE, UnicodeString(UA_T(L"\u0417\u0410\u041a\u0420\u0418\u0422\u0418", L"CLOSE")), 19, UALines::TITLE, s_close, 0, lit ? GOLD : WORDS);
		// what the colours mean, while the pointer is over the sign
		const IRegion2D ask = box(SIDE_X + SIDE_WIDE - 34, 82, 34, 32);
		const Bool asked = isIn(ask, mouse);
		fill(ask, asked ? GameMakeColor(52, 68, 62, 255) : KEYS);
		frame(ask, asked ? GOLD : KEY_EDGE);
		text(TXT_ASK, UnicodeString(L"?"), 19, UALines::BOLD, ask, 0, asked ? GOLD : SECOND);
		if (asked)
			UATabletFront_drawLegend(box(SIDE_X, 122, SIDE_WIDE, 306), s_unit);
	}

	void layout()
	{
		const Int wide = TheDisplay->getWidth(), high = TheDisplay->getHeight(), top = UAHud_topEnd() + (Int)(high * 0.006f);
		s_unit = min(min(wide / 1920.0f, high / 1080.0f), (high * 0.985f - top) / BODY_HIGH);
		s_corner.x = (wide - U(BODY_WIDE)) / 2;
		s_corner.y = top;
		s_map = box(MAP_X, MAP_Y, MAP, MAP);
		TheTerrainLogic->getExtent(&s_world);
	}

	void draw( GameWindow *window, WinInstanceData * )
	{
		if (!ThePlayerList || !me() || !TheMouse || !TheGameLogic || !TheGameLogic->isInGame() || !TheTerrainLogic || !ThePartitionManager)
			return;
		static UnsignedInt s_ms = 0;
		const UnsignedInt now = timeGetTime();
		const Real dt = min(0.2f, (now - s_ms) * 0.001f);
		s_ms = now;
		layout();
		window->winSetPosition(s_corner.x, s_corner.y);
		window->winSetSize(U(BODY_WIDE), U(BODY_HIGH));
		s_news = 0;
		prune();
		followPointer();
		lookAround();
		const IRegion2D body = box(0, 0, BODY_WIDE, BODY_HIGH);
		if (const Image *image = TheMappedImageCollection->findImageByName("UA_Tablet"))
			TheDisplay->drawImage(image, body.lo.x, body.lo.y, body.hi.x, body.hi.y);
		else
			UAHud_plateWide("UA_HPanel", body);
		drawGround();
		drawWays();
		drawGroups(dt);
		drawStrokes();
		if (s_newsPlayer >= 0 && now - s_openedMs < PING)		// opened because of a friend: his place is shown
			ring(onScreen(s_newsAt), (now - s_openedMs) / (Real)PING, (Color)UADraw_playerColor(ThePlayerList->getNthPlayer(s_newsPlayer)));
		drawSide();
	}

	void choose( UATabletTool tool )
	{
		if (!plays())
			return;
		uakit::click();
		if (tool == UATABLET_ERASE)
			UATablet_place(UATABLET_ERASE, nullptr, 0);
		else
			s_tool = tool;
	}

	WindowMsgHandledType input( GameWindow *, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		const ICoord2D mouse = pointer();
		switch (msg)
		{
			case GWM_LEFT_DOWN: case GWM_LEFT_DOUBLE_CLICK:
				if (isIn(s_map, mouse) && plays())
				{
					const Coord2D at = onMap(mouse);
					if (s_tool == UATABLET_ARROW || s_tool == UATABLET_LINE)
					{
						s_pressed = TRUE;
						s_drawing.assign(1, at);
					}
					else if (timeGetTime() - s_markMs > MARK_GAP)
					{
						s_markMs = timeGetTime();
						UATablet_place(s_tool, &at, 1);
					}
				}
				return MSG_HANDLED;
			case GWM_LEFT_UP:
				if (s_pressed)
					return MSG_HANDLED;		// followPointer ends it
				for (Int i = 0; i < UATABLET_TOOLS; ++i)
					if (isIn(s_keys[i], mouse))
						choose(ORDER[i]);
				if (isIn(s_close, mouse))
				{
					uakit::click();
					UATablet_show(FALSE);
				}
				return MSG_HANDLED;
			case GWM_RIGHT_DOWN:
				if (isIn(s_map, mouse) && TheTacticalView)
				{
					const Coord2D at = onMap(mouse);
					Coord3D where;
					where.x = at.x;
					where.y = at.y;
					where.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
					UACamera_go(&where);
				}
				return MSG_HANDLED;
			case GWM_LEFT_DRAG: case GWM_RIGHT_UP: case GWM_RIGHT_DRAG: case GWM_RIGHT_DOUBLE_CLICK: case GWM_WHEEL_UP: case GWM_WHEEL_DOWN:
				return MSG_HANDLED;		// no order goes through to the battle
			default:
				return MSG_IGNORED;
		}
	}

	WindowMsgHandledType system( GameWindow *, UnsignedInt msg, WindowMsgData, WindowMsgData )
	{
		return msg == GWM_CREATE || msg == GWM_DESTROY ? MSG_HANDLED : MSG_IGNORED;
	}
}

//-------------------------------------------------------------------------------------------------
Bool UATablet_isShown() { return s_window && !s_window->winIsHidden(); }
Int UATablet_left() { return UATablet_isShown() ? s_corner.x : (Int)TheDisplay->getWidth(); }
Int UATablet_news( UnsignedInt *color )
{
	if (color && s_news && s_newsPlayer >= 0)
		*color = UADraw_playerColor(ThePlayerList->getNthPlayer(s_newsPlayer));
	return s_news;
}

Bool UATablet_ping( Coord2D *at, UnsignedInt *color, Real *part )
{
	const UnsignedInt age = timeGetTime() - s_newsMs;
	if (!s_news || !s_newsMs || age >= PING || s_newsPlayer < 0)
		return FALSE;
	*at = s_newsAt;
	*color = UADraw_playerColor(ThePlayerList->getNthPlayer(s_newsPlayer));
	*part = age / (Real)PING;
	return TRUE;
}

void UATablet_show( Bool open )
{
	if (!open)
	{
		if (s_pressed)
			sendPiece(TRUE);
		s_pressed = FALSE;
		s_drawing.clear();
		if (UATablet_isShown())
			s_window->winHide(TRUE);
		return;
	}
	if (!UAHud_on() || !UAHud_fixedCamera() || !TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() || !TheTerrainLogic)
		return;
	if (!s_window)
	{
		s_window = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED | WIN_STATUS_NO_FOCUS, 0, 0, 10, 10, system, nullptr);
		if (!s_window)
			return;
		s_window->winSetInputFunc(input);
		s_window->winSetDrawFunc(draw);
	}
	UABoard_show(FALSE);
	layout();
	s_lookMs = 0;
	if (s_news)
		s_openedMs = timeGetTime();
	else
		s_newsPlayer = -1;
	s_window->winSetPosition(s_corner.x, s_corner.y);
	s_window->winSetSize(U(BODY_WIDE), U(BODY_HIGH));
	s_window->winHide(FALSE);
	s_window->winBringToTop();
}

Bool UATablet_key( UnsignedByte key, UnsignedByte state, Bool held )
{
	if (!UATablet_isShown() || !BitIsSet(state, KEY_STATE_DOWN) || IsInGameChatActive())
		return FALSE;
	if (key == KEY_ESC)
	{
		UATablet_show(FALSE);
		return TRUE;
	}
	if (key < KEY_1 || key >= KEY_1 + UATABLET_TOOLS || (TheKeyboard && (TheKeyboard->isCtrl() || TheKeyboard->isAlt())))
		return FALSE;
	if (!held)
		choose(ORDER[key - KEY_1]);
	return TRUE;
}

void UATablet_place( UATabletTool tool, const Coord2D *at, Int count )
{
	const Player *mine = me();
	if (!mine || !TheGameLogic || !plays())
		return;
	std::vector<Coord2D> points(at, at + min(count, (Int)PIECE));
	if (!TheNetwork && (!UAReturn_live() || UAReturn_isAlone()))
	{
		add(mine, tool, points);
		return;
	}
	UnicodeString text, part;
	text.format(L"%ls%d;", COMMAND, (Int)tool);
	for (const Coord2D& p : points)
	{
		part.format(L"%d,%d;", (Int)(p.x * 0.1f + 0.5f), (Int)(p.y * 0.1f + 0.5f));
		text.concat(part);
	}
	Int friends = 0;		// nothing goes to the computers of the enemies; it comes back to this one too
	for (Int i = 0; i < MAX_SLOTS; ++i)
		if (isFriend(ThePlayerList->getPlayerFromSlotIndex(i)))
			friends |= 1 << i;
	UAReturn_sendLine(text, friends);
}

Bool UATablet_chat( const WideChar *text, const UnicodeString& from )
{
	const size_t length = wcslen(COMMAND);
	if (wcsncmp(text, COMMAND, length) != 0)
		return FALSE;
	const Player *sender = nullptr;
	for (Int i = 0; ThePlayerList && i < ThePlayerList->getPlayerCount(); ++i)
		if (ThePlayerList->getNthPlayer(i)->getPlayerDisplayName() == from)
			sender = ThePlayerList->getNthPlayer(i);
	if (!sender || !isFriend(sender))
		return TRUE;
	if (sender != me() && TheGameInfo)		// who is muted does not draw here either
		for (Int i = 0; i < MAX_SLOTS; ++i)
			if (TheGameInfo->getConstSlot(i) && TheGameInfo->getConstSlot(i)->isMuted() && ThePlayerList->getPlayerFromSlotIndex(i) == sender)
				return TRUE;
	const WideChar *c = text + length;
	WideChar *end = nullptr;
	const long tool = wcstol(c, &end, 10);
	if (end == c || tool < 0 || tool >= UATABLET_TOOLS)
		return TRUE;
	std::vector<Coord2D> points;
	for (c = *end == L';' ? end + 1 : end; *c && (Int)points.size() < PIECE; c = *end == L';' ? end + 1 : end)
	{
		const long x = wcstol(c, &end, 10);
		if (end == c || *end != L',')
			break;
		c = end + 1;
		const long y = wcstol(c, &end, 10);
		if (end == c)
			break;
		Coord2D p;
		p.x = x * 10.0f;
		p.y = y * 10.0f;
		points.push_back(p);
	}
	const Bool path = tool == UATABLET_LINE || tool == UATABLET_ARROW;
	if (tool == UATABLET_ERASE || (path ? points.size() > 1 : points.size() == 1))
		add(sender, (UATabletTool)tool, points);
	return TRUE;
}

const std::vector<UATabletStroke>& UATablet_strokes()
{
	prune();
	return s_strokes;
}

Real UATablet_strength( const UATabletStroke& stroke )
{
	const UnsignedInt age = timeGetTime() - stroke.since;
	return age >= LIFE ? 0.0f : age < LIFE - FADES ? 1.0f : (LIFE - age) / (Real)FADES;
}

Bool UATablet_hasRadar() { return TheRadar && ((me() && TheRadar->isRadarForced(me()->getPlayerIndex())) || (me() && me()->hasRadar()) || !plays()); }

Bool UATablet_sees( const Object *obj )
{
	const Player *viewer = me();
	if (!viewer || obj->isEffectivelyDead() || obj->getContainedBy())
		return FALSE;
	if (!viewer->isPlayerActive())
		return TRUE;		// who only watches sees everything
	return obj->getShroudedStatus(viewer->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR && !obj->testStatus(OBJECT_STATUS_DISGUISED)
		&& (!obj->testStatus(OBJECT_STATUS_STEALTHED) || obj->testStatus(OBJECT_STATUS_DETECTED));
}

void UATablet_sign( const IRegion2D& r, UnsignedInt color )
{
	static const Line TABLET[] = { { 3, 4, 21, 4 }, { 21, 4, 22, 5 }, { 22, 5, 22, 19 }, { 22, 19, 21, 20 }, { 21, 20, 3, 20 }, { 3, 20, 2, 19 }, { 2, 19, 2, 5 }, { 2, 5, 3, 4 },
		{ 6, 15.5f, 10, 11.5f }, { 10, 11.5f, 12.5f, 13.5f }, { 12.5f, 13.5f, 18, 8.5f }, { 14.5f, 8.5f, 18, 8.5f }, { 18, 8.5f, 18, 12 } };
	const Real k = min(r.hi.x - r.lo.x, r.hi.y - r.lo.y) * 0.68f / 24.0f, x = 0.5f * (r.lo.x + r.hi.x), y = 0.5f * (r.lo.y + r.hi.y), wide = max(1.4f, 2.2f * k);
	for (Int pass = 0; pass < 2; ++pass)
		for (const Line& l : TABLET)
			TheDisplay->drawLine((Int)floorf(x + (l.x0 - 12) * k + 0.5f), (Int)floorf(y + (l.y0 - 12) * k + 0.5f) + 1 - pass, (Int)floorf(x + (l.x1 - 12) * k + 0.5f), (Int)floorf(y + (l.y1 - 12) * k + 0.5f) + 1 - pass,
				pass ? wide : wide + 1.5f, pass ? (Color)color : GameMakeColor(0, 0, 0, 150));
}

void UATablet_reset()
{
	if (s_window)
		TheWindowManager->winDestroy(s_window);
	s_window = nullptr;
	UATabletFront_reset();
	s_lines.clear();
	s_strokes.clear();
	s_drawing.clear();
	s_groups.clear();
	s_fog.clear();
	s_pressed = FALSE;
	s_news = 0;
	s_newsPlayer = -1;
	s_newsMs = 0;
	memset(s_told, 0, sizeof(s_told));
	memset(s_drew, 0, sizeof(s_drew));
	s_tool = UATABLET_ARROW;
}
