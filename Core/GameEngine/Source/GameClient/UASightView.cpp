// UA build, Rubizh map: what would be seen from a place that is being chosen, see UASightView.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/DiscreteCircle.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Mouse.h"
#include "GameClient/UARange.h"
#include "GameClient/UASightView.h"
#include "GameClient/UAWeather.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UASight.h"
#include "GameLogic/UASightGrid.h"

namespace
{
	const Real FADE_IN = 0.15f, FADE_OUT = 0.18f;					// seconds
	const Real LONGEST = 600.0f;
	const Real GLIDE = 14.0f;										// a second: squares open and close softly while the pointer moves
	const UnsignedInt LOOK_EVERY = 10;								// logic frames between two looks for fallen trees

	UASightView s_view;
	UASightGrid s_known;				///< the woods as this player knows them
	std::vector<Bool> s_gone;			///< trees he has seen lying
	std::vector<Real> s_ground;			///< height of every point of the net, below NOWHERE = not asked yet
	const Real NOWHERE = -9000.0f;
	Int s_groundWide = 0, s_groundHigh = 0;
	struct Square { Real seen, shut, wantSeen, wantShut; };
	std::vector<Square> s_squares;		///< the squares of the fog of war
	Int s_w = 0, s_h = 0;
	Real s_power = 0.0f, s_range = 0.0f;
	Coord3D s_at;						///< the last question
	Int s_eye = 0;
	Bool s_over = FALSE, s_asked = FALSE;
	UnsignedInt s_ms = 0, s_frame = 0, s_looked = 0;
	Int s_player = -1;

	void forget()
	{
		s_known.reset(0, 0);
		s_gone.clear();
		s_ground.clear();
		s_squares.clear();
		s_view.wide = 0;
		s_view.power = 0.0f;
		s_power = 0.0f;
		s_asked = FALSE;
		s_looked = 0;
	}

	void begin()
	{
		s_known = UASight_grid();
		s_gone.assign(UASight_treeCount(), FALSE);
		// the grid of the game has lost the fallen ones already: put them back until he sees the place
		for (Int i = 0; i < (Int)s_gone.size(); ++i)
		{
			Coord3D at;
			if (UASight_treeFallen(i, &at))
				s_known.tree(REAL_TO_INT(at.x), REAL_TO_INT(at.y), 1);
		}
		s_groundWide = s_known.width() + 1;
		s_groundHigh = s_known.height() + 1;
		s_ground.assign((size_t)s_groundWide * s_groundHigh, NOWHERE - 1.0f);
		s_w = ThePartitionManager->getCellCountX();
		s_h = ThePartitionManager->getCellCountY();
		const Square none = { 0.0f, 0.0f, 0.0f, 0.0f };
		s_squares.assign((size_t)s_w * s_h, none);
	}

	void lookAtTrees( Int player )
	{
		for (Int i = 0; i < (Int)s_gone.size(); ++i)
		{
			Coord3D at;
			if (s_gone[i] || !UASight_treeFallen(i, &at) || ThePartitionManager->getShroudStatusForPlayer(player, &at) != CELLSHROUD_CLEAR)
				continue;
			s_gone[i] = TRUE;
			s_known.tree(REAL_TO_INT(at.x), REAL_TO_INT(at.y), -1);
		}
	}

	Real heightAt( Int ix, Int iy )
	{
		Real& z = s_ground[(size_t)iy * s_groundWide + ix];
		if (z < NOWHERE)
			z = UARange_ground((Real)(ix * UASightView::STEP), (Real)(iy * UASightView::STEP));
		return z;
	}

	/// the drones the player calls to a place: from the shop, from the panel and from the headquarters. They fly and see over everything
	Bool drone( Coord3D *at, Real *range )
	{
		const CommandButton *button = TheInGameUI->getGUICommand();
		const SpecialPowerTemplate *power = button ? button->getSpecialPowerTemplate() : nullptr;
		if (!power || !BitIsSet(button->getOptions(), NEED_TARGET_POS)
			|| (power->getSpecialPowerType() != SPECIAL_SPY_DRONE && power->getName() != "SpecialPowerUADroneSentry") || !TheMouse || !TheMouse->getMouseStatus())
			return FALSE;
		const ICoord2D mouse = TheMouse->getMouseStatus()->pos;
		*range = power->getRadiusCursorRadius();
		return !(TheWindowManager && TheWindowManager->getWindowUnderCursor(mouse.x, mouse.y)) && TheTacticalView->screenToTerrain(&mouse, at);		// not over panels
	}

	struct Pass { const Coord3D *from; Int eye, cellX, cellY; Bool open; Real size; };
	void lineOfSquares( Int x1, Int x2, Int y, void *what )
	{
		const Pass& p = *(const Pass *)what;
		if (y < 0 || y >= s_h)
			return;
		for (Int x = max(0, x1); x <= min(s_w - 1, x2); ++x)
		{
			Square& s = s_squares[(size_t)y * s_w + x];
			// the same question as in PartitionManager::doSight
			const Bool seen = p.open || (abs(x - p.cellX) <= 1 && abs(y - p.cellY) <= 1)
				|| s_known.seesSquare(REAL_TO_INT(p.from->x), REAL_TO_INT(p.from->y), p.eye, REAL_TO_INT((x + 0.5f) * p.size), REAL_TO_INT((y + 0.5f) * p.size), REAL_TO_INT(p.size));
			s.wantSeen = seen ? 1.0f : 0.0f;
			s.wantShut = seen ? 0.0f : 1.0f;
		}
	}

	/// a soft field out of the squares: the weights of a cubic B-spline, as the fog of war has them
	void weights( Real t, Real *w )
	{
		const Real u = 1.0f - t;
		w[0] = u * u * u / 6.0f;
		w[1] = (3.0f * t * t * t - 6.0f * t * t + 4.0f) / 6.0f;
		w[3] = t * t * t / 6.0f;
		w[2] = 1.0f - w[0] - w[1] - w[3];
	}
	Real edge( Real v )
	{
		const Real t = min(1.0f, max(0.0f, (v - 0.25f) / 0.5f));
		return t * t * (3.0f - 2.0f * t);
	}

	void weave( const Coord3D& at, Real size )
	{
		const Real half = s_range + 1.5f * size;
		const Int step = UASightView::STEP;
		const Int firstX = max(0, (Int)REAL_TO_INT_FLOOR((at.x - half) / step)), firstY = max(0, (Int)REAL_TO_INT_FLOOR((at.y - half) / step));
		const Int n = min(2 * (Int)REAL_TO_INT_CEIL(half / step) + 1, min(s_groundWide - firstX, s_groundHigh - firstY));
		s_view.wide = max(0, n);
		if (s_view.wide < 2)
		{
			s_view.wide = 0;
			return;
		}
		s_view.x = (Real)(firstX * step);
		s_view.y = (Real)(firstY * step);
		s_view.net.resize((size_t)n * n);
		for (Int j = 0; j < n; ++j)
		{
			const Real cy = (firstY + j) * step / size - 0.5f;
			const Int by = (Int)REAL_TO_INT_FLOOR(cy);
			Real wy[4];
			weights(cy - by, wy);
			for (Int i = 0; i < n; ++i)
			{
				const Real cx = (firstX + i) * step / size - 0.5f;
				const Int bx = (Int)REAL_TO_INT_FLOOR(cx);
				Real wx[4], seen = 0.0f, shut = 0.0f;
				weights(cx - bx, wx);
				for (Int b = 0; b < 4; ++b)
					for (Int a = 0; a < 4; ++a)
					{
						const Square& s = s_squares[(size_t)max(0, min(s_h - 1, by - 1 + b)) * s_w + max(0, min(s_w - 1, bx - 1 + a))];
						seen += wx[a] * wy[b] * s.seen;
						shut += wx[a] * wy[b] * s.shut;
					}
				UASightView::Point& p = s_view.net[(size_t)j * n + i];
				p.seen = edge(seen);
				p.shut = edge(shut);
				p.z = heightAt(firstX + i, firstY + j);
			}
		}
	}
}

void UASightView_ask( const Coord3D& at, float range, int eye, bool over )
{
	s_at = at;
	s_range = min(LONGEST, range);
	s_eye = eye;
	s_over = over;
	s_asked = range > 0.0f;
}

void UASightView_askBuilding( const Coord3D& at, const ThingTemplate *plan )
{
	const Real clear = plan->friend_calcShroudClearingRange();
	UASightView_ask(at, clear == -1.0f ? plan->friend_calcVisionRange() : clear, UASight_eyeOfBuilding(plan), false);
}

const UASightView& UASightView_update()
{
	const UnsignedInt ms = timeGetTime();
	const Real passed = min(0.1f, (ms - s_ms) / 1000.0f);
	s_ms = ms;
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!me || !UAWeather_active() || !TheTerrainLogic || !ThePartitionManager || TheGameLogic->isInShellGame() || UASight_grid().empty())
	{
		if (!s_squares.empty())
			forget();
		return s_view;
	}
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (s_squares.empty() || frame < s_frame || me->getPlayerIndex() != s_player || s_gone.size() != (size_t)UASight_treeCount())	// a new match, a loaded one, another player to watch
	{
		forget();
		begin();
		s_player = me->getPlayerIndex();
	}
	s_frame = frame;
	if (frame >= s_looked + LOOK_EVERY || s_looked == 0)		// all the time, or it would not know what he has seen before
	{
		s_looked = max(1u, frame);
		lookAtTrees(s_player);
	}

	Coord3D at;
	Real range;
	if (drone(&at, &range))
		UASightView_ask(at, range, UASight_eyeOfUnits(), true);
	const Bool shown = s_asked;
	s_asked = FALSE;
	s_power = shown ? min(1.0f, s_power + passed / FADE_IN) : max(0.0f, s_power - passed / FADE_OUT);
	s_view.power = s_power * s_power * (3.0f - 2.0f * s_power);
	if (s_power <= 0.0f)
	{
		s_view.wide = 0;
		return s_view;
	}
	if (!shown)
		return s_view;				// the last picture fades

	at = s_at;
	const Real size = ThePartitionManager->getCellSize();
	Int cx, cy;
	ThePartitionManager->worldToCell(at.x, at.y, &cx, &cy);
	for (Square& s : s_squares)
		s.wantSeen = s.wantShut = 0.0f;
	Pass pass = { &at, s_eye, cx, cy, !UASight_on() || s_over, size };
	DiscreteCircle circle(cx, cy, max(1, ThePartitionManager->worldToCellDist(s_range)));
	circle.drawCircle(lineOfSquares, &pass);
	const Real k = s_view.wide == 0 ? 1.0f : 1.0f - expf(-GLIDE * passed);		// it begins as it is and glides from then on
	for (Square& s : s_squares)
	{
		s.seen += (s.wantSeen - s.seen) * k;
		s.shut += (s.wantShut - s.shut) * k;
	}
	weave(at, size);
	return s_view;
}
