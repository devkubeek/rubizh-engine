// UA build, Rubizh map: plots of the base. See UAPlots.h.
// Nothing is kept between two questions: who has a seat is read from the players of the match, so a match that was loaded or joined
// again gives the same answer. A player who has left keeps his plot; only a seat that was empty from the start gives it to the others.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/UABase.h"
#include "GameLogic/UAPlots.h"

namespace
{
	// All in the numbers of the West base, the East one is its mirror. Seats: 0 north, 1 in the middle by the wall, 2 south.
	// The road from the north gate past the junction to the south gate is the border of seat 1. West of it lies a strip that is his
	// too; its edges were chosen so that everybody has the same room for buildings, the yards outside the wall counted by half
	// (three players: 671, 663, 660 places; two: 1096 and 1079, 1081 and 1077, 1061 and 1135).
	enum { SEATS = 3, NORTH = 1, MIDDLE = 2, SOUTH = 4 };
	enum { SPINE = 5 };
	const Real ROAD[SPINE][2] = { { 573.2f, 3049.5f }, { 429.9f, 2845.7f }, { 542.4f, 2256.2f }, { 526.1f, 1709.3f }, { 701.5f, 1534.3f } };
	enum { ACROSS = 4 };
	const Real HQ_ROAD[ACROSS][2] = { { 0.0f, 2256.2f }, { 542.4f, 2256.2f }, { 729.6f, 2287.0f }, { 972.8f, 2304.6f } };
	const Real HALF_ROAD = 32.0f, FAR_OFF = 1e6f;

	Bool rubizh() { return TheScriptEngine && ThePlayerList && TheScriptEngine->getCounter("RzA6Clock") != nullptr; }

	/// seat of this player, -1 = none
	Int seatOf( const Player *who )
	{
		Player *p = const_cast<Player *>(who);
		if (!p || p->isPlayerObserver() || !p->getPlayerTemplate() || !p->getPlayerTemplate()->isPlayableSide())
			return -1;
		const Int seat = p->getMpStartIndex();
		return seat >= 0 && seat < 2 * SEATS ? seat : -1;
	}

	/// the seats of this side that somebody had when the match began
	Int seats( Bool east )
	{
		Int all = 0;
		for (Int k = 0; k < ThePlayerList->getPlayerCount(); ++k)
		{
			const Int seat = seatOf(ThePlayerList->getNthPlayer(k));
			if (seat >= 0 && (seat >= SEATS) == (east != FALSE))
				all |= 1 << (seat % SEATS);
		}
		return all;
	}

	/// the strip west of the road that goes to the seat in the middle
	void strip( Int all, Real *low, Real *high )
	{
		*low = all == (NORTH | MIDDLE) ? -FAR_OFF : all == (MIDDLE | SOUTH) ? 2560.0f : 2040.0f;
		*high = all == (NORTH | MIDDLE) ? 1820.0f : all == (MIDDLE | SOUTH) ? FAR_OFF : 2256.2f;
	}

	Real along( Real at, Real a0, Real b0, Real a1, Real b1 ) { return b0 + (b1 - b0) * (at - a0) / (a1 - a0); }

	/// the road from the north to the south gate at this height
	Real spine( Real y )
	{
		Int i = 0;
		while (i < SPINE - 2 && y < ROAD[i + 1][1])
			++i;
		return along(y, ROAD[i][1], ROAD[i][0], ROAD[i + 1][1], ROAD[i + 1][0]);
	}

	/// the road from the headquarters to the middle gate
	Real across( Real x )
	{
		Int i = 0;
		while (i < ACROSS - 2 && x > HQ_ROAD[i + 1][0])
			++i;
		return along(x, HQ_ROAD[i][0], HQ_ROAD[i][1], HQ_ROAD[i + 1][0], HQ_ROAD[i + 1][1]);
	}

	Int plot( Real x, Real y, Int all )
	{
		if (all == (NORTH | SOUTH))
			return y > across(x) ? 0 : 2;
		Real low, high;
		strip(all, &low, &high);
		return x > spine(y) || (y > low && y < high) ? 1 : y >= high ? 0 : 2;
	}

	Real toPiece( Real x, Real y, const Real a[2], const Real b[2] )
	{
		const Real vx = b[0] - a[0], vy = b[1] - a[1], t = max(0.0f, min(1.0f, ((x - a[0]) * vx + (y - a[1]) * vy) / (vx * vx + vy * vy)));
		return sqrtf(sqr(x - a[0] - t * vx) + sqr(y - a[1] - t * vy));
	}

	/// on a road that is the border of two plots
	Bool shared( Real x, Real y )
	{
		for (Int i = 0; i + 1 < SPINE; ++i)
			if (toPiece(x, y, ROAD[i], ROAD[i + 1]) < HALF_ROAD)
				return TRUE;
		for (Int i = 0; i + 1 < ACROSS; ++i)
			if (toPiece(x, y, HQ_ROAD[i], HQ_ROAD[i + 1]) < HALF_ROAD)
				return TRUE;
		return FALSE;
	}

	void toWest( Real *x, Real *y, Bool east )
	{
		if (!east)
			return;
		*x = UABase::MAP_SIDE - *x;
		*y = UABase::MAP_SIDE - *y;
	}

	/// all = seats(east); the same answer as UAPlots_seat, for many places in a row
	Int seatAt( Real x, Real y, Bool east, Int all )
	{
		if ((all & (all - 1)) == 0 || !(UABase::inside(x, y, east) || UABase::yard(x, y, east)))
			return -1;
		toWest(&x, &y, east);
		return plot(x, y, all) + (east ? SEATS : 0);
	}

	Player *ownerOf( Int seat )
	{
		for (Int k = 0; seat >= 0 && k < ThePlayerList->getPlayerCount(); ++k)
			if (seatOf(ThePlayerList->getNthPlayer(k)) == seat)
				return ThePlayerList->getNthPlayer(k);
		return nullptr;
	}

	Bool isBot( const Player *p ) { return p && const_cast<Player *>(p)->getPlayerType() == PLAYER_COMPUTER; }

	/// The plot in the middle has no yard outside the wall, and a bot there finds no room for its airfield: bots share their yards
	Bool sharedYard( const Player *who, const Player *owner, Real x, Real y, Bool east )
	{
		return isBot(who) && isBot(owner) && UABase::yard(x, y, east);
	}
}

Int UAPlots_seat( Real x, Real y )
{
	const Bool east = UABase::east(x);
	return rubizh() ? seatAt(x, y, east, seats(east)) : -1;
}

Player *UAPlots_owner( Real x, Real y )
{
	return ownerOf(UAPlots_seat(x, y));
}

Bool UAPlots_foreign( const Player *who, const Coord3D& at )
{
	const Int mine = seatOf(who);
	if (mine < 0 || !rubizh() || (mine >= SEATS) != (UABase::east(at.x) != FALSE))
		return FALSE;
	const Int seat = UAPlots_seat(at.x, at.y);
	return seat >= 0 && seat != mine && !sharedYard(who, ownerOf(seat), at.x, at.y, UABase::east(at.x));
}

Bool UAPlots_taken( const Player *who, const ThingTemplate *plan, const Coord3D& at, Real angle, Player **whose )
{
	const Int mine = seatOf(who);
	const Bool east = UABase::east(at.x);
	if (mine < 0 || !plan || !plan->isKindOf(KINDOF_STRUCTURE) || !rubizh() || (mine >= SEATS) != (east != FALSE))
		return FALSE;
	const Int all = seats(east);
	const GeometryInfo& geo = plan->getTemplateGeometryInfo();
	const Bool box = geo.getGeomType() == GEOMETRY_BOX;
	const Real major = geo.getMajorRadius(), minor = box ? geo.getMinorRadius() : major, c = (Real)Cos(angle), s = (Real)Sin(angle);
	static const Real U[9] = { 0, 1, 1, 0, -1, -1, -1, 0, 1 }, V[9] = { 0, 0, 1, 1, 1, 0, -1, -1, -1 };
	for (Int i = 0; i < 9; ++i)
	{
		const Real in = !box && U[i] != 0.0f && V[i] != 0.0f ? 0.7071f : 1.0f, u = U[i] * major * in, v = V[i] * minor * in;
		const Real x = at.x + u * c - v * s, y = at.y + u * s + v * c;
		const Int seat = seatAt(x, y, east, all);
		if (seat < 0 || seat == mine)
			continue;
		Real wx = x, wy = y;
		toWest(&wx, &wy, east);
		if (i > 0 && shared(wx, wy))
			continue;				// a corner may reach over the road, the middle not
		Player *owner = ownerOf(seat);
		if (sharedYard(who, owner, x, y, east))
			continue;
		if (whose)
			*whose = owner;
		return TRUE;
	}
	return FALSE;
}

void UAPlots_borders( const Player *who, std::vector<std::vector<Coord2D> >& rows )
{
	rows.clear();
	const Int mine = seatOf(who);
	if (mine < 0 || !rubizh())
		return;
	const Bool east = mine >= SEATS;
	const Int all = seats(east);
	if ((all & (all - 1)) == 0)
		return;
	const auto add = [&]( std::vector<Coord2D>& row, Real x, Real y )
	{
		toWest(&x, &y, east);
		Coord2D c;
		c.x = x;
		c.y = y;
		row.push_back(c);
	};
	if (all == (NORTH | SOUTH))
	{
		rows.push_back(std::vector<Coord2D>());
		for (Int i = 0; i < ACROSS; ++i)
			add(rows.back(), max(130.0f, HQ_ROAD[i][0]), HQ_ROAD[i][1]);		// from the headquarters on
		return;
	}
	Real low, high;
	strip(all, &low, &high);
	const Real EDGE = 45.0f;		// the end of the ground at the edge of the map
	if (high < FAR_OFF)					// the plot in the north: along its lower edge, then up the road
	{
		rows.push_back(std::vector<Coord2D>());
		add(rows.back(), high > 2200.0f ? 130.0f : EDGE, high);
		add(rows.back(), spine(high), high);
		for (Int i = SPINE - 1; i >= 0; --i)
			if (ROAD[i][1] > high + 1.0f)
				add(rows.back(), ROAD[i][0], ROAD[i][1]);
	}
	if (low > -FAR_OFF)					// the plot in the south
	{
		rows.push_back(std::vector<Coord2D>());
		add(rows.back(), EDGE, low);
		add(rows.back(), spine(low), low);
		for (Int i = 0; i < SPINE; ++i)
			if (ROAD[i][1] < low - 1.0f)
				add(rows.back(), ROAD[i][0], ROAD[i][1]);
	}
}
