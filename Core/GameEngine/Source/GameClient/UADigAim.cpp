// UA build, Rubizh map: the player draws a trench. See UADigAim.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/UnicodeString.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Mouse.h"
#include "GameClient/UABorders.h"
#include "GameClient/UADigAim.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UARange.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/UADig.h"

namespace
{
	const Real HAND = 6.0f;							///< the pointer has to go so far for the next point
	const Real CLICK = UADigLink::LEAST;			///< a shorter line is no trench yet: it counts as a click
	const UnsignedInt THINK = 100, WAIT = 4000;		///< ms between two looks for a place at the pointer; ms a sent order is shown until the match has it
	const Real SNAP = 26.0f;						///< as in UADig.cpp
	const Real WIDE = 14.0f, EDGE = 5.0f;

	std::vector<Coord3D> s_drawn;
	Bool s_held = FALSE;
	Int s_men = 0;
	Real s_most = 0.0f;
	UADigField s_field;
	UADigPlan s_plan;
	UnsignedInt s_planned = 0;
	size_t s_points = 0;
	UADigPlan s_here;								///< what a click would give
	Coord2D s_hereAt;
	Int s_hereMen = 0;
	UnsignedInt s_hereTime = 0;
	std::vector<UADigLink> s_sent;					///< ordered, on its way through the network
	UnsignedInt s_sentTime = 0;

	Real apart( const Coord3D& a, const Coord3D& b ) { return sqrtf(sqr(a.x - b.x) + sqr(a.y - b.y)); }

	Bool ground( const ICoord2D& mouse, Coord3D *at ) { return TheTacticalView && TheTacticalView->screenToTerrain(&mouse, at); }

	Real drawnLength()
	{
		Real sum = 0.0f;
		for (size_t i = 1; i < s_drawn.size(); ++i)
			sum += apart(s_drawn[i - 1], s_drawn[i]);
		return sum;
	}

	/// the corners that matter: what lies nearer than off to the straight line between two others is left out
	void corners( const std::vector<Coord3D>& all, size_t from, size_t to, Real off, std::vector<Coord3D>& out )
	{
		Real most = off;
		size_t which = 0;
		const Real size = max(0.01f, apart(all[from], all[to]));
		for (size_t i = from + 1; i < to; ++i)
		{
			const Real away = size < 1.0f ? apart(all[from], all[i]) : fabsf((all[i].x - all[from].x) * (all[to].y - all[from].y) - (all[i].y - all[from].y) * (all[to].x - all[from].x)) / size;
			if (away > most)
			{
				most = away;
				which = i;
			}
		}
		if (which)
		{
			corners(all, from, which, off, out);
			corners(all, which, to, off, out);
		}
		else
			out.push_back(all[to]);
	}

	std::vector<Coord3D> sent()
	{
		std::vector<Coord3D> out;
		for (Real off = 1.5f; out.empty() || out.size() > UADIG_CORNERS; off *= 1.6f)
		{
			out.assign(1, s_drawn.front());
			corners(s_drawn, 0, s_drawn.size() - 1, off, out);
		}
		return out;
	}

	void plan()
	{
		const Player *me = ThePlayerList->getLocalPlayer();
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (!me || s_drawn.size() < 2 || (s_points == s_drawn.size() && s_planned == frame / 10 + 1))
			return;
		s_points = s_drawn.size();
		s_planned = frame / 10 + 1;
		// exactly what the match will do with the corners that are sent
		std::vector<Coord2D> line;
		Coord2D centre;
		centre.x = centre.y = 0.0f;
		const std::vector<Coord3D> all = sent();
		for (const Coord3D& c : all)
		{
			Coord2D p;
			p.x = c.x;
			p.y = c.y;
			line.push_back(p);
			centre.x += c.x / all.size();
			centre.y += c.y / all.size();
		}
		s_men = UADigAim_men();
		s_most = UADig_reach(me, s_men);
		UADigLine_field(me, centre, 600.0f, &s_field);
		UADigLine_plan(s_field, line, UADigLine_front(me, centre), s_most, SNAP, &s_plan);
	}

	/// what a click at this place gives: the same search as in the match
	void look( const Coord3D& at, Bool now )
	{
		const Player *me = ThePlayerList->getLocalPlayer();
		const UnsignedInt time = timeGetTime();
		if (!me || (!now && s_hereTime != 0 && time - s_hereTime < THINK))
			return;
		s_hereTime = max(1u, (unsigned)time);
		s_hereMen = UADigAim_men();
		s_hereAt.x = at.x;
		s_hereAt.y = at.y;
		UADig_near(me, s_hereAt, s_hereMen, &s_here);
	}

	void send( const std::vector<Coord3D>& corners, const std::vector<UADigLink>& links )
	{
		UADigAim_order(corners);
		s_sent = links;
		s_sentTime = timeGetTime();
	}

	UABorderLine::Point point( Real x, Real y ) { return { x, y, UARange_ground(x, y) }; }

	/// a band round a piece of the line
	void band( std::vector<UABorderLine>& lines, const std::vector<Coord2D>& line, UABorderLine::Colour colour, Real strong )
	{
		if (line.size() < 2)
			return;
		lines.emplace_back();
		UABorderLine& l = lines.back();
		l.colour = colour;
		l.strong = strong;
		const auto side = [&]( Real sign, size_t i )
		{
			const Coord2D &a = line[i ? i - 1 : 0], &b = line[min(i + 1, line.size() - 1)];
			const Real size = max(0.01f, sqrtf(sqr(b.x - a.x) + sqr(b.y - a.y))), nx = (b.y - a.y) / size * sign, ny = -(b.x - a.x) / size * sign;
			l.at.push_back(point(line[i].x + nx * WIDE, line[i].y + ny * WIDE));
			l.inner.push_back(point(line[i].x + nx * (WIDE - EDGE), line[i].y + ny * (WIDE - EDGE)));
		};
		for (size_t i = 0; i < line.size(); ++i)
			side(1.0f, i);
		for (size_t i = line.size(); i-- > 0; )
			side(-1.0f, i);
	}

	void whole( std::vector<UABorderLine>& lines, const UADigLink& link, Real strong )
	{
		std::vector<Coord2D> line;
		for (Int i = 0; i <= 12; ++i)
		{
			Coord2D p;
			link.at(i / 12.0f, &p, nullptr);
			line.push_back(p);
		}
		band(lines, line, UABorderLine::FREE, strong);
	}

	/// a man's place: a short stroke towards the enemy
	void places( std::vector<UABorderLine>& lines, const UADigLink& link, Real strong )
	{
		for (Int i = 0; i < link.places(); ++i)
		{
			const Coord3D at = link.stand(i);
			const Real turn = link.look(i), c = cosf(turn), s = sinf(turn);
			lines.emplace_back();
			UABorderLine& l = lines.back();
			l.closed = false;
			l.colour = UABorderLine::FREE;
			l.strong = strong;
			for (Int k = 0; k < 4; ++k)
				l.at.push_back(point(at.x + c * (WIDE + 2.0f + 3.0f * k), at.y + s * (WIDE + 2.0f + 3.0f * k)));
		}
	}
}

Int UADigAim_men()
{
	Int n = 0;
	const DrawableList *all = TheInGameUI ? TheInGameUI->getAllSelectedLocalDrawables() : nullptr;
	if (all)
		for (const Drawable *d : *all)
			n += d && d->getObject() && UADig_fits(d->getObject()) ? 1 : 0;
	return n;
}

void UADigAim_order( const std::vector<Coord3D>& corners )
{
	GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_UA_SHOP);
	msg->appendIntegerArgument(UADIG_ORDER);
	msg->appendObjectIDArgument(INVALID_ID);
	Coord3D nowhere;
	nowhere.zero();
	if (corners.empty())
		msg->appendLocationArgument(nowhere);
	for (const Coord3D& c : corners)
		msg->appendLocationArgument(c);
}

void UADigAim_drop()
{
	s_drawn.clear();
	s_held = FALSE;
	s_points = 0;
	s_plan = UADigPlan();
	s_field = UADigField();
	s_here = UADigPlan();
	s_hereTime = 0;
}

void UADigAim_press( const ICoord2D& mouse )
{
	UADigAim_drop();
	Coord3D at;
	if (!ground(mouse, &at))
		return;
	s_drawn.push_back(at);
	s_held = TRUE;
}

Bool UADigAim_release( const ICoord2D& mouse )
{
	if (!s_held)
		return FALSE;
	Coord3D at;
	if (ground(mouse, &at) && apart(at, s_drawn.back()) > 1.0f)
		s_drawn.push_back(at);
	if (drawnLength() < CLICK)
	{
		const Coord3D place = s_drawn.front();
		look(place, TRUE);
		const Bool may = !s_here.links.empty();
		if (may)
			send(std::vector<Coord3D>(1, place), s_here.links);
		UADigAim_drop();
		return may;
	}
	s_planned = 0;
	plan();
	const Bool fits = !s_plan.links.empty();
	if (fits)
		send(sent(), s_plan.links);
	UADigAim_drop();
	return fits;
}

void UADigAim_lines( std::vector<UABorderLine>& lines )
{
	if (!UADig_on())
		return;
	// where the own men are on their way to
	std::vector<UADigView> all;
	UADig_views(all);
	const Player *me = ThePlayerList->getLocalPlayer();
	for (const UADigView& v : all)
		if (me && v.player == me->getPlayerIndex() && v.grown < 0.5f)
		{
			whole(lines, *v.link, 0.85f * (1.0f - 2.0f * v.grown));
			for (const UADigLink& link : s_sent)
				if (sqr(link.middle.x - v.link->middle.x) + sqr(link.middle.y - v.link->middle.y) < 4.0f)
				{
					s_sent.clear();		// the match has it now
					break;
				}
		}
	if (!s_sent.empty() && timeGetTime() - s_sentTime > WAIT)
		s_sent.clear();
	for (const UADigLink& link : s_sent)
		whole(lines, link, 0.85f);

	if (!UAHud_aimsDig() || !TheMouse || !TheMouse->getMouseStatus())
		return;
	Coord3D at;
	const Bool there = ground(TheMouse->getMouseStatus()->pos, &at);
	if (s_held && there && apart(at, s_drawn.back()) > HAND && s_drawn.size() < 400)
		s_drawn.push_back(at);
	const Bool drawn = s_held && drawnLength() >= CLICK;
	if (drawn)
		plan();
	else if (s_held)
		look(s_drawn.front(), FALSE);
	else if (there)
		look(at, FALSE);
	else
		return;
	const UADigPlan& shown = drawn ? s_plan : s_here;
	for (size_t from = 0; from < shown.steps.size(); )
	{
		size_t to = from;
		const Bool fine = shown.steps[from].no == UADIG_FINE;
		std::vector<Coord2D> line;
		while (to < shown.steps.size() && (shown.steps[to].no == UADIG_FINE) == fine)
			line.push_back(shown.steps[to++].at);
		if (line.size() == 1 && to < shown.steps.size())
			line.push_back(shown.steps[to].at);
		band(lines, line, fine ? UABorderLine::FREE : UABorderLine::SHUT, 1.0f);
		from = to;
	}
	for (const UADigLink& link : shown.links)
		places(lines, link, 0.9f);
}

Bool UADigAim_words( UnicodeString *words )
{
	const Int men = UADigAim_men();
	const Player *me = ThePlayerList->getLocalPlayer();
	if (me && UADig_room(me) == 0)
	{
		*words = UnicodeString(UADig_why(UADIG_NO_MORE));
		return TRUE;
	}
	if (!s_held || drawnLength() < CLICK)
	{
		if (s_hereTime != 0 && s_here.links.empty())
		{
			*words = UnicodeString(UADig_why(s_here.why == UADIG_FINE ? UADIG_NO_PLACE : s_here.why));
			return TRUE;
		}
		*words = UnicodeString(UA_T(L"\u0422\u044f\u0433\u043d\u0438 \u043c\u0438\u0448\u043a\u043e\u044e \u043b\u0456\u043d\u0456\u044e \u043e\u043a\u043e\u043f\u0443. \u041a\u043b\u0430\u0446: \u043c\u0430\u043b\u0438\u0439 \u043e\u043a\u043e\u043f \u0442\u0443\u0442", L"Drag the line of the trench. A click: a small trench here"));
		return FALSE;
	}
	if (s_plan.links.empty())
	{
		*words = UnicodeString(s_plan.why != UADIG_FINE ? UADig_why(s_plan.why) : UA_T(L"\u0417\u0430\u043a\u043e\u0440\u043e\u0442\u043a\u043e: \u0442\u044f\u0433\u043d\u0438 \u0434\u0430\u043b\u0456", L"Too short: drag on"));
		return s_plan.why != UADIG_FINE;
	}
	Int places = 0;
	for (const UADigLink& link : s_plan.links)
		places += link.places();
	const Bool end = s_plan.good >= s_most - 4.0f;
	words->format(end ? UA_T(L"\u0411\u0456\u0439\u0446\u0456\u0432 \u0443 \u043b\u0456\u043d\u0456\u0457: %d \u0437 %d, \u0434\u043e\u0432\u0448\u043e\u0457 \u043d\u0435 \u0432\u0438\u0439\u0434\u0435", L"Men in the line: %d of %d, no longer than this")
		: UA_T(L"\u0411\u0456\u0439\u0446\u0456\u0432 \u0443 \u043b\u0456\u043d\u0456\u0457: %d \u0437 %d", L"Men in the line: %d of %d"), min(places, men), men);
	return FALSE;
}
