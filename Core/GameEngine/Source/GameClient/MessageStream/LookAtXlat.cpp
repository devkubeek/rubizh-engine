/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// LookAtXlat.cpp
// Translate raw input events into camera movement commands
// Author: Michael S. Booth, April 2001

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/FramePacer.h"
#include "Common/GameType.h"
#include "Common/GameEngine.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Recorder.h"
#include "Common/StatsCollector.h"
#include "Common/OptionPreferences.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameClient/UACamera.h"
#include "GameClient/UASettings.h"
#include "GameClient/UAHud.h"
#include "GameClient/UASignal.h"
#include "GameClient/UAUnits.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "Common/Radar.h"
#include "GameClient/Display.h"
#include "GameClient/GameText.h"
#include "GameClient/Mouse.h"
#include "GameClient/Shell.h"
#include "GameClient/GameClient.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/Keyboard.h"
#include "GameClient/View.h"
#include "GameClient/Drawable.h"
#include "GameClient/LookAtXlat.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/TerrainLogic.h"

#include "Common/GlobalData.h"			// for camera pitch angle only

LookAtTranslator *TheLookAtTranslator = nullptr;

//-----------------------------------------------------------------------------
// UA build: the way to a place the player asked for, see UACamera.h
static Bool s_goes = FALSE;
static Coord3D s_goTo, s_goLast;
static Coord2D s_goSpeed;
static Real s_goTime = 0.0f;
static Bool s_leans = FALSE;				// the way is a lean towards an order, not a jump
static Bool s_leant = FALSE;				// the camera stands where a lean has left it
static Coord3D s_leanFrom;					// where the player had put the camera before the first lean

void UACamera_stopGo()
{
	s_goes = s_leans = s_leant = FALSE;
}

void UACamera_go( const Coord3D *to )
{
	s_goes = s_leans = s_leant = FALSE;
	UACamera::s_zoomAt = FALSE;
	if (!to || !TheTacticalView)
		return;
	// things in the air, a camera tied to something and the menu keep the stock jump
	if (!UACamera::s_on || !TheGameLogic || !TheGameLogic->isInGame() || (TheShell && TheShell->isShellActive())
		|| TheTacticalView->getCameraLock() != INVALID_ID || TheInGameUI->isCameraTrackingDrawable()
		|| to->z > TheTerrainLogic->getGroundHeight(to->x, to->y) + PATHFIND_CELL_SIZE_F)
	{
		TheTacticalView->userLookAt(to);
		return;
	}

	Coord3D pos = TheTacticalView->getPosition();
	Coord2D way;
	way.x = to->x - pos.x;
	way.y = to->y - pos.y;
	const Real length = way.length();
	if (length < 1.0f)
		return;
	// The picture answers in the first frame: a long way begins at its full speed and only slows down.
	Real start = 0.5f;
	if (length > UACamera::GO_WAY)
	{
		start = 1.0f;
		way.x *= UACamera::GO_WAY / length;
		way.y *= UACamera::GO_WAY / length;
		pos.x = to->x - way.x;
		pos.y = to->y - way.y;
		if (!TheTacticalView->userSetPosition(pos))
			return;
		TheTacticalView->userResetPivotToGround();
	}
	s_goSpeed.x = way.x * start * 2.0f / UACamera::GO_TIME;
	s_goSpeed.y = way.y * start * 2.0f / UACamera::GO_TIME;
	s_goTo = *to;
	s_goLast = TheTacticalView->getPosition();
	s_goTime = 0.0f;
	s_goes = TRUE;
}

/// a frame, a building or an ability is being aimed: the ground under the mouse has to stand still
static Bool isAiming()
{
	return TheInGameUI->isSelecting() || TheInGameUI->getPendingPlaceType() != nullptr || TheInGameUI->isPlacementAnchored()
		|| TheInGameUI->getGUICommand() != nullptr;
}

void UACamera_lean( const ICoord2D &click )
{
	const Real strength = UACamera::LEAN_MOST * UASettings_lean() / 100.0f;
	if (strength <= 0.0f || !UACamera::s_on || !TheTacticalView || !TheGameLogic || !TheGameLogic->isInGame() || (TheShell && TheShell->isShellActive())
		|| TheTacticalView->getCameraLock() != INVALID_ID || TheInGameUI->isCameraTrackingDrawable() || TheInGameUI->isScrolling() || (s_goes && !s_leans) || UAUnits_rides() || isAiming())
		return;

	// The point of the ground that comes into the middle: a small part of the way from the middle of the screen to the click.
	// Taken from the picture, so it is right for every angle and height of the camera.
	const ICoord2D middle = { TheTacticalView->getWidth() / 2, TheTacticalView->getHeight() / 2 };
	ICoord2D part;
	part.x = middle.x + REAL_TO_INT((click.x - middle.x) * 2.0f * strength);
	part.y = middle.y + REAL_TO_INT((click.y - middle.y) * 2.0f * strength);
	const Coord3D pos = TheTacticalView->getPosition();
	Coord3D from, to;
	if (TheTacticalView->screenToWorldAtZ(&middle, &from, pos.z) == PlaneClass::NO_INTERSECTION
		|| TheTacticalView->screenToWorldAtZ(&part, &to, pos.z) == PlaneClass::NO_INTERSECTION)
		return;

	// Several orders lean from the same place. When the player has moved the camera since, that is the new place.
	if (!s_leant || fabsf(pos.x - s_goLast.x) > 1.0f || fabsf(pos.y - s_goLast.y) > 1.0f)
		s_leanFrom = pos;
	if (!s_goes)
		s_goSpeed.x = s_goSpeed.y = 0.0f;
	s_goTo = pos;
	s_goTo.x = s_leanFrom.x + to.x - from.x;
	s_goTo.y = s_leanFrom.y + to.y - from.y;
	s_goLast = pos;
	s_goTime = 0.0f;
	s_goes = s_leans = s_leant = TRUE;
}

static void goOn( Bool taken )
{
	if (taken)
		s_leant = FALSE;
	if (!s_goes)
		return;
	Coord3D pos = TheTacticalView->getPosition();
	// somebody else has put the camera elsewhere; the ground under it and the border of the map move it only a little
	const Bool moved = fabsf(pos.x - s_goLast.x) > 150.0f || fabsf(pos.y - s_goLast.y) > 150.0f;
	if (taken || moved || !TheGameLogic->isInGame() || TheTacticalView->getCameraLock() != INVALID_ID || (s_leans && isAiming()))
	{
		s_goes = FALSE;
		return;
	}
	const Real dt = UACamera::frameTime();
	const Real time = s_leans ? UACamera::LEAN_TIME : UACamera::GO_TIME;
	s_goTime += dt;
	pos.x = UACamera::spring(pos.x, s_goTo.x, s_goSpeed.x, time, dt);
	pos.y = UACamera::spring(pos.y, s_goTo.y, s_goSpeed.y, time, dt);
	UACamera::s_held = TRUE;
	const Bool mine = TheTacticalView->userSetPosition(pos);
	TheTacticalView->forceRedraw();
	s_goLast = pos;
	const Real there = s_leans ? 0.05f : 0.5f;
	if (!mine || s_goTime > (s_leans ? 2.0f : 1.0f) || (fabsf(pos.x - s_goTo.x) < there && fabsf(pos.y - s_goTo.y) < there))
		s_goes = FALSE;
}

enum
{
	DIR_UP = 0,
	DIR_DOWN,
	DIR_LEFT,
	DIR_RIGHT
};

static Bool scrollDir[4] = { false, false, false, false };

// TheSuperHackers @tweak Introduces the SCROLL_MULTIPLIER for all scrolling to
//
//  1. bring the RMB scroll speed back to how it was at 30 FPS in the retail game version
//  2. increase the upper limit of the Scroll Factor when set from the Options Menu (0.20 to 2.90 instead of 0.10 to 1.45)
//  3. increase the scroll speed for Edge/Key scrolling to better fit the high speeds of RMB scrolling
//
// The multiplier of 2 was logically chosen because originally the Scroll Factor did practically not affect the RMB scroll speed
// and because the default Scroll Factor is/was 0.5, it needs to be doubled to get to a neutral 1x multiplier.

constexpr const Real SCROLL_MULTIPLIER = 2.0f;
constexpr const Real SCROLL_AMT = 100.0f * SCROLL_MULTIPLIER;

static const Int edgeScrollSize = 3;

static Mouse::MouseCursor prevCursor = Mouse::ARROW;

//-----------------------------------------------------------------------------
void LookAtTranslator::setScrolling(ScrollType scrollType)
{
	if (!TheInGameUI->getInputEnabled())
		return;

	prevCursor = TheMouse->getMouseCursor();
	m_isScrolling = true;
	TheInGameUI->setScrolling( TRUE );
	TheTacticalView->setMouseLock( TRUE );
	m_scrollType = scrollType;
	if(TheStatsCollector)
		TheStatsCollector->startScrollTime();
}

//-----------------------------------------------------------------------------
void LookAtTranslator::stopScrolling()
{
	m_isScrolling = false;
	TheInGameUI->setScrolling( FALSE );
	TheTacticalView->setMouseLock( FALSE );
	TheMouse->setCursor(prevCursor);
	m_scrollType = SCROLL_NONE;

	// increment the stats if we have a stats collector
	if(TheStatsCollector)
		TheStatsCollector->endScrollTime();

}

//-----------------------------------------------------------------------------
Bool LookAtTranslator::canScrollAtScreenEdge() const
{
	if (!TheMouse->isCursorCaptured())
		return false;

#ifdef _WIN32
	if (TheDisplay->getWindowed())
	{
		if ((m_screenEdgeScrollMode & ScreenEdgeScrollMode_EnabledInWindowedApp) == 0)
			return false;
	}
	else
	{
		if ((m_screenEdgeScrollMode & ScreenEdgeScrollMode_EnabledInFullscreenApp) == 0)
			return false;
	}
#endif

	return true;
}

//-----------------------------------------------------------------------------
LookAtTranslator::LookAtTranslator() :
	m_uaPull(UAPULL_NO),
	m_isScrolling(false),
	m_isRotating(false),
	m_isPitching(false),
	m_isPitchingToDefault(false),
	m_isChangingFOV(false),
	m_middleButtonDownTimeMsec(0),
	m_lastPlaneID(INVALID_DRAWABLE_ID),
	m_lastMouseMoveTimeMsec(0),
	m_scrollType(SCROLL_NONE),
	m_scrollStopTime(UACamera::SCROLL_STOP)
{
	m_scrollSpeed.x = m_scrollSpeed.y = 0.0f;
	m_uaPullSpeed.x = m_uaPullSpeed.y = 0.0f;
	m_anchor.x = m_anchor.y = 0;
	m_currentPos.x = m_currentPos.y = 0;
	m_originalAnchor.x = m_originalAnchor.y = 0;

	OptionPreferences prefs;
	m_screenEdgeScrollMode = prefs.getScreenEdgeScrollMode();
	UACamera::s_on = prefs.getSmoothCamera();

	DEBUG_ASSERTCRASH(!TheLookAtTranslator, ("Already have a LookAtTranslator - why do you need two?"));
	TheLookAtTranslator = this;
}

//-----------------------------------------------------------------------------
LookAtTranslator::~LookAtTranslator()
{
	if (TheLookAtTranslator == this)
		TheLookAtTranslator = nullptr;
}

const ICoord2D* LookAtTranslator::getRMBScrollAnchor()
{
	if (m_isScrolling && (m_scrollType == SCROLL_RMB || m_scrollType == SCROLL_COMMAND_LMB))
	{
		return &m_anchor;
	}
	return nullptr;
}

// GeneralsX @feature fbraz3 20/11/2026 Command+Left-Click-Drag map panning on macOS
Bool LookAtTranslator::canStartCommandDragScrollForBatch(Bool ignoreSelecting) const
{
	return TheGlobalData->m_useCommandDragScroll
		&& TheKeyboard
		&& TheKeyboard->isCommand()
		&& (!TheShell || !TheShell->isShellActive())
		&& TheInGameUI
		&& TheInGameUI->getInputEnabled()
		&& (ignoreSelecting || !TheInGameUI->isSelecting())
		&& !TheInGameUI->getGUICommand()
		&& TheInGameUI->getPendingPlaceType() == nullptr
		&& (!m_isScrolling || m_scrollType == SCROLL_COMMAND_LMB);
}

Bool LookAtTranslator::canStartCommandDragScroll() const
{
	return canStartCommandDragScrollForBatch() && !m_isScrolling;
}

Bool LookAtTranslator::isCommandDragScrollActive() const
{
	return m_isScrolling && m_scrollType == SCROLL_COMMAND_LMB;
}

Bool LookAtTranslator::hasMouseMovedRecently()
{
	const UnsignedInt now = timeGetTime();
	const UnsignedInt lastMove = m_lastMouseMoveTimeMsec;

	const UnsignedInt elapsedMsec = now - lastMove;

	return elapsedMsec <= MSEC_PER_SECOND;
}

void LookAtTranslator::setCurrentPos( const ICoord2D& pos )
{
	m_currentPos = pos;
}

void LookAtTranslator::setScreenEdgeScrollMode(ScreenEdgeScrollMode mode)
{
	m_screenEdgeScrollMode = mode;
}

//-----------------------------------------------------------------------------
// UA build: hold the mouse wheel and the map goes with the hand, like in Dota. A short press on the Rubizh map says "look here" to
// the friends, elsewhere it sets the camera straight as before. On maps where the camera may turn, Alt and the wheel turn it.
Bool LookAtTranslator::uaPull( Int gwm, const ICoord2D& mouse )
{
	switch (gwm)
	{
		case GWM_MIDDLE_DOWN: case GWM_MIDDLE_DOUBLE_CLICK:
		{
			if (!TheInGameUI || !TheInGameUI->getInputEnabled() || TheInGameUI->isQuitMenuVisible() || (TheShell && TheShell->isShellActive())
				|| (!UAHud_fixedCamera() && TheKeyboard && TheKeyboard->isAlt()))
				return FALSE;
			GameWindow *window = TheWindowManager->getWindowUnderCursor(mouse.x, mouse.y);
			if (window && !TheRadar->isRadarWindow(window))
				return FALSE;
			m_uaPull = UAPULL_PRESSED;
			m_uaPullSpeed.x = m_uaPullSpeed.y = 0.0f;
			m_middleButtonDownTimeMsec = timeGetTime();
			m_originalAnchor = mouse;
			if (window || !TheTacticalView->screenToTerrain(&mouse, &m_uaGrip))
				m_uaGrip.z = -1.0e6f;		// on the minimap there is nothing to pull
			return TRUE;
		}
		case GWM_MIDDLE_UP:
		{
			if (m_uaPull == UAPULL_NO)
				return FALSE;
			const Bool tap = m_uaPull == UAPULL_PRESSED && timeGetTime() - m_middleButtonDownTimeMsec < 250;
			m_uaPull = UAPULL_NO;
			if (tap && UAHud_fixedCamera())
				UASignal_tap(mouse);
			else if (tap)
			{
				TheTacticalView->userResetPivotToGround();
				TheTacticalView->userSetAngleToDefault();
				TheTacticalView->userSetPitchToDefault();
				TheTacticalView->userSetZoomToDefault();
			}
			return TRUE;
		}
		default:
			return FALSE;
	}
}

void LookAtTranslator::uaMove( Real dx, Real dy )
{
	Coord3D pos = TheTacticalView->getPosition();
	pos.x += dx;
	pos.y += dy;
	UACamera::s_held = TRUE;
	TheTacticalView->userSetPosition(pos);
	TheTacticalView->forceRedraw();		// a new place alone is not drawn over flat ground
}

// The map was let go while the hand still moved: it rolls on for a moment.
void LookAtTranslator::uaCoast()
{
	if (m_uaPullSpeed.x == 0.0f && m_uaPullSpeed.y == 0.0f)
		return;
	const Real speed = m_uaPullSpeed.length();
	if (!UACamera::s_on || m_isScrolling || s_goes || !TheInGameUI->getInputEnabled() || speed < 40.0f)
	{
		m_uaPullSpeed.x = m_uaPullSpeed.y = 0.0f;
		return;
	}
	if (speed > UACamera::COAST_MOST)
	{
		m_uaPullSpeed.x *= UACamera::COAST_MOST / speed;
		m_uaPullSpeed.y *= UACamera::COAST_MOST / speed;
	}
	const Real dt = UACamera::frameTime();
	const Real dx = UACamera::glide(m_uaPullSpeed.x, 0.0f, UACamera::COAST_TIME, dt);
	const Real dy = UACamera::glide(m_uaPullSpeed.y, 0.0f, UACamera::COAST_TIME, dt);
	uaMove(dx, dy);
}

void LookAtTranslator::uaPullUpdate()
{
	if (m_uaPull == UAPULL_NO)
	{
		uaCoast();
		return;
	}
	const MouseIO *io = TheMouse->getMouseStatus();
	if (!TheInGameUI->getInputEnabled() || TheInGameUI->isQuitMenuVisible() || io->middleState == MBS_Up)		// the release got lost with the window
	{
		m_uaPull = UAPULL_NO;
		return;
	}
	if (m_uaPull == UAPULL_PRESSED)
	{
		if (m_uaGrip.z < -1.0e5f || (abs(io->pos.x - m_originalAnchor.x) <= 5 && abs(io->pos.y - m_originalAnchor.y) <= 5))
			return;
		m_uaPull = UAPULL_MOVES;
		TheTacticalView->screenToWorldAtZ(&io->pos, &m_uaGrip, m_uaGrip.z);		// taken here, or the first pixels would be a jerk
	}
	stopGliding();
	Coord3D now;
	if (TheTacticalView->screenToWorldAtZ(&io->pos, &now, m_uaGrip.z) == PlaneClass::NO_INTERSECTION)
		return;
	const Real dx = m_uaGrip.x - now.x, dy = m_uaGrip.y - now.y;
	// speed of the hand over the last moments: a hand that stood still before the release leaves nothing to roll on
	const Real dt = UACamera::frameTime();
	UACamera::glide(m_uaPullSpeed.x, dx / dt, 0.04f, dt);
	UACamera::glide(m_uaPullSpeed.y, dy / dt, 0.04f, dt);
	if (fabsf(dx) < 0.01f && fabsf(dy) < 0.01f)
		return;
	m_lastMouseMoveTimeMsec = timeGetTime();
	uaMove(dx, dy);
}

//-----------------------------------------------------------------------------
/**
 * The LookAt Translator is responsible for camera movements. It is directly responsible for
 * right mouse button scrolling, and CTRL-<F key> bookmarking. It also responds to certain
 * LOOKAT message on the message stream.
 */
GameMessageDisposition LookAtTranslator::translateGameMessage(const GameMessage *msg)
{
	GameMessageDisposition disp = KEEP_MESSAGE;

	GameMessage::Type t = msg->getType();
	switch (t)
	{
		//-----------------------------------------------------------------------------
		case GameMessage::MSG_RAW_KEY_DOWN:
		case GameMessage::MSG_RAW_KEY_UP:
		{
			// get key and state from args
			UnsignedByte key		= msg->getArgument( 0 )->integer;
			UnsignedByte state	= msg->getArgument( 1 )->integer;
			Bool isPressed = !(BitIsSet( state, KEY_STATE_UP ));

			if (TheShell && TheShell->isShellActive())
				break;

			switch (key)
			{
			case KEY_UP:
				scrollDir[DIR_UP] = isPressed;
				break;
			case KEY_DOWN:
				scrollDir[DIR_DOWN] = isPressed;
				break;
			case KEY_LEFT:
				scrollDir[DIR_LEFT] = isPressed;
				break;
			case KEY_RIGHT:
				scrollDir[DIR_RIGHT] = isPressed;
				break;
			}

			if (TheInGameUI->isSelecting() || (m_isScrolling && m_scrollType != SCROLL_KEY))
				break;

			// see if we need to start/stop scrolling
			Int numDirs = 0;
			for (Int i=0; i<4; ++i)
			{
				if (scrollDir[i])
					numDirs++;
			}

			if (numDirs && !m_isScrolling)
			{
				setScrolling( SCROLL_KEY );
			}
			else if (!numDirs && m_isScrolling)
			{
				stopScrolling();
			}
			break;
		}

		//-----------------------------------------------------------------------------
		case GameMessage::MSG_RAW_MOUSE_LEFT_DOUBLE_CLICK:
		case GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_DOWN:
		{
			if (canStartCommandDragScroll())
			{
				m_lastMouseMoveTimeMsec = timeGetTime();
				m_anchor = msg->getArgument( 0 )->pixel;
				m_currentPos = msg->getArgument( 0 )->pixel;
				setScrolling(SCROLL_COMMAND_LMB);
				disp = DESTROY_MESSAGE;
			}
			break;
		}

		//-----------------------------------------------------------------------------
		case GameMessage::MSG_RAW_MOUSE_LEFT_BUTTON_UP:
		{
			if (m_scrollType == SCROLL_COMMAND_LMB)
			{
				m_lastMouseMoveTimeMsec = timeGetTime();
				stopScrolling();
				disp = DESTROY_MESSAGE;
			}
			break;
		}

		//-----------------------------------------------------------------------------
		case GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_DOWN:
		{
			m_lastMouseMoveTimeMsec = timeGetTime();

			m_anchor = msg->getArgument( 0 )->pixel;
			m_currentPos = msg->getArgument( 0 )->pixel;

			const Bool userWantsRMBScroll = !TheGlobalData->m_useAlternateMouse || TheGlobalData->m_useRightMouseScrollWithAlternateMouse;

			if (userWantsRMBScroll && !TheInGameUI->isSelecting() && !m_isScrolling)
			{
				setScrolling(SCROLL_RMB);
			}
			break;
		}

		//-----------------------------------------------------------------------------
		case GameMessage::MSG_RAW_MOUSE_RIGHT_BUTTON_UP:
		{
			m_lastMouseMoveTimeMsec = timeGetTime();

			if (m_scrollType == SCROLL_RMB)
			{
				stopScrolling();
			}
			break;
		}

		//-----------------------------------------------------------------------------
		case GameMessage::MSG_RAW_MOUSE_MIDDLE_BUTTON_DOWN:
		{
			const UnsignedInt now = timeGetTime();
			m_lastMouseMoveTimeMsec = now;
			m_middleButtonDownTimeMsec = now;

			m_isRotating = !UAHud_fixedCamera();	// UA build: on the Rubizh map everybody looks from the same side
			m_anchor = msg->getArgument( 0 )->pixel;
			m_anchorAngle = TheTacticalView->getAngle();
			m_originalAnchor = msg->getArgument( 0 )->pixel;
			m_currentPos = msg->getArgument( 0 )->pixel;
			break;
		}

		//-----------------------------------------------------------------------------
		case GameMessage::MSG_RAW_MOUSE_MIDDLE_BUTTON_UP:
		{
			const UnsignedInt now = timeGetTime();
			m_lastMouseMoveTimeMsec = now;

			const UnsignedInt CLICK_DURATION_MSEC = 167;
			const UnsignedInt PIXEL_OFFSET = 5;

			m_isRotating = false;
			Int dx = m_currentPos.x-m_originalAnchor.x;
			if (dx<0) dx = -dx;
			Int dy = m_currentPos.y-m_originalAnchor.y;
			Bool didMove = dx>PIXEL_OFFSET || dy>PIXEL_OFFSET;

			const UnsignedInt elapsedMsec = now - m_middleButtonDownTimeMsec;

			// if middle button is "clicked", reset to "home" orientation
			if (!didMove && elapsedMsec < CLICK_DURATION_MSEC)
			{
				TheTacticalView->userResetPivotToGround();
				TheTacticalView->userSetAngleToDefault();
				TheTacticalView->userSetPitchToDefault();
				TheTacticalView->userSetZoomToDefault();
			}

			break;
		}

		//-----------------------------------------------------------------------------
		case GameMessage::MSG_RAW_MOUSE_POSITION:
		{
			if (m_currentPos.x != msg->getArgument( 0 )->pixel.x || m_currentPos.y != msg->getArgument( 0 )->pixel.y)
				m_lastMouseMoveTimeMsec = timeGetTime();

			m_currentPos = msg->getArgument( 0 )->pixel;

			UnsignedInt height = TheDisplay->getHeight();
			UnsignedInt width  = TheDisplay->getWidth();

			if (TheInGameUI->getInputEnabled() == FALSE) {
				// We don't care how we're scrolling, just stop.
				if (m_isScrolling)
					stopScrolling();
				break;
			}

			if (canScrollAtScreenEdge() && m_uaPull != UAPULL_MOVES)
			{
				if (m_isScrolling)
				{
					if ( m_scrollType == SCROLL_SCREENEDGE && (m_currentPos.x >= edgeScrollSize && m_currentPos.y >= edgeScrollSize && m_currentPos.y < height-edgeScrollSize && m_currentPos.x < width-edgeScrollSize) )
					{
						stopScrolling();
					}
				}
				else
				{
					if ( m_currentPos.x < edgeScrollSize || m_currentPos.y < edgeScrollSize || m_currentPos.y >= height-edgeScrollSize || m_currentPos.x >= width-edgeScrollSize )
					{
						setScrolling(SCROLL_SCREENEDGE);
					}
				}
			}

			// rotate the view
			if (m_isRotating)
			{
				const Real FACTOR = 0.01f;
				const Real angle = FACTOR * (m_currentPos.x - m_originalAnchor.x);
				Real targetAngle = m_anchorAngle + angle;

				// TheSuperHackers @tweak Stubbjax 13/11/2025 Snap angle to nearest 45 degrees
				// while using force attack mode for convenience.
				if (TheInGameUI->isInForceAttackMode())
				{
					const Real snapRadians = DEG_TO_RADF(45);
					targetAngle = WWMath::Roundf(targetAngle / snapRadians) * snapRadians;
				}

				TheTacticalView->userSetAngle(targetAngle);
				m_anchor = msg->getArgument( 0 )->pixel;
			}

			// rotate the view up/down
			if (m_isPitching && !UAHud_fixedCamera())
			{
				constexpr const Real Scale = 0.01f;
				const Real angle = Scale * (m_currentPos.y - m_anchor.y);
				TheTacticalView->userSetPitch( TheTacticalView->getPitch() - angle );
				m_anchor = msg->getArgument( 0 )->pixel;
			}

#if defined(RTS_DEBUG)
			if (m_isPitchingToDefault)
			{
				constexpr const Real Scale = 0.01f;
				const Real angle = Scale * (m_currentPos.y - m_anchor.y);
				TheTacticalView->userSetDefaultPitch( TheTacticalView->getDefaultPitch() - angle );
				TheTacticalView->userSetPitchToDefault();
				m_anchor = msg->getArgument( 0 )->pixel;
			}

			// adjust the field of view
			if (m_isChangingFOV)
			{
				constexpr const Real Scale = 0.01f;
				const Real angle = Scale * (m_currentPos.y - m_anchor.y);
				TheTacticalView->userSetFieldOfView( TheTacticalView->getFieldOfView() + angle );
				m_anchor = msg->getArgument( 0 )->pixel;
			}
#endif
			break;
		}

		//-----------------------------------------------------------------------------
		case GameMessage::MSG_RAW_MOUSE_WHEEL:
		{
			m_lastMouseMoveTimeMsec = timeGetTime();

			const Real spin = msg->getArgument( 1 )->real;
			// GeneralsX @feature Gabriel Petry 28/09/2026 Apply the configurable mouse scroll speed factor.
			// GeneralsX @tweak grege117 20/11/2026 Scale the wheel step with the current zoom range so
			// the full min-to-max travel takes about WheelZoomStepCount notches regardless of the
			// configured MaxCameraHeight. MouseScrollSpeedFactor still acts as a speed multiplier.
			const Real zoomRange = TheTacticalView->getMaxHeightAboveGround() - TheTacticalView->getMinHeightAboveGround();
			const Int wheelSteps = TheGlobalData->m_wheelZoomStepCount > 0
				? TheGlobalData->m_wheelZoomStepCount : (Int)View::WheelZoomStepCount;
			const Real zoomStep = (zoomRange > 0.0f ? zoomRange / (Real)wheelSteps : View::ZoomHeightPerSecond)
				* TheGlobalData->m_mouseScrollFactor;
			Real zoom = -spin * zoomStep;
			if (UACamera::s_on && zoomRange > 0.0f && TheTacticalView->getMinHeightAboveGround() > 1.0f)
			{
				// UA build: every notch is the same share of the height, or the last ones above the ground would leap
				if (s_leans)
					UACamera_stopGo();
				const Real height = TheTacticalView->getHeightAboveGround();
				const Real usual = TheTacticalView->getUsualHeightAboveGround();
				const Real notch = logf(TheTacticalView->getMinHeightAboveGround() / usual)
					/ (Real)(wheelSteps + UACamera::WHEEL_STEPS_MORE);
				zoom = height * (expf(notch * spin * TheGlobalData->m_mouseScrollFactor) - 1.0f);
				// the wheel does not run past the standard height: it stops there once, the next notch goes on
				if ((height - usual) * (height + zoom - usual) < 0.0f && fabs(height - usual) > 1.0f)
					zoom = usual - height;

				Coord3D at;
				const Coord3D &pos = TheTacticalView->getPosition();
				UACamera::s_zoomAt = UACamera::ZOOM_TO_POINTER && m_uaPull == UAPULL_NO
					&& TheTacticalView->screenToWorldAtZ(&m_currentPos, &at, pos.z) != PlaneClass::NO_INTERSECTION
					&& sqr(at.x - pos.x) + sqr(at.y - pos.y) < sqr(2000.0f);
				UACamera::s_zoomX = at.x;
				UACamera::s_zoomY = at.y;
			}
			TheTacticalView->userZoom(zoom);

			break;
		}

		//-----------------------------------------------------------------------------
		case GameMessage::MSG_META_OPTIONS:
		{
			// stop the scrolling
			stopScrolling();
			// let the message drop through, cause we need to process this message for
			// selection as well.
			break;
		}

		//-----------------------------------------------------------------------------
		case GameMessage::MSG_FRAME_TICK:
		{
			Coord2D offset = {0, 0};

			// UA build: nothing glides on when the camera was taken from the player
			if (!TheInGameUI->getInputEnabled() || TheInGameUI->isCameraTrackingDrawable() || (TheShell && TheShell->isShellActive()))
				stopGliding();

			UACamera::s_held = FALSE;
			UACamera::s_still = isAiming() || TheGameLogic->isGamePaused();
			uaPullUpdate();
			goOn(m_isScrolling || m_uaPull == UAPULL_MOVES || !TheInGameUI->getInputEnabled() || TheInGameUI->isCameraTrackingDrawable());
			UAUnits_ride((s_goes && !s_leans) || m_isScrolling || m_uaPull == UAPULL_MOVES || TheInGameUI->isCameraTrackingDrawable() || (TheShell && TheShell->isShellActive()));

			if (m_isScrolling && !TheInGameUI->isScrolling())
			{
				stopGliding();
				// If we've been forced to stop scrolling (script action?)
				TheInGameUI->setScrollAmount(offset);
				TheTacticalView->scrollBy(&offset);
				stopScrolling();
			}
			else if (m_isScrolling)
			{
				// Scroll the view
				// TheSuperHackers @bugfix Mauller 07/06/2025 The camera scrolling is now decoupled from the render update.
				// UA build: the smooth camera wants the speed in 1/30 s here, scrollSmoothly() turns it into the way of this frame.
				const Real fpsRatio = UACamera::s_on ? 1.0f : TheFramePacer->getBaseOverUpdateFpsRatio();

				switch (m_scrollType)
				{
				case SCROLL_RMB:
				case SCROLL_COMMAND_LMB:
					{
						if (TheInGameUI->shouldMoveRMBScrollAnchor())
						{
							Int maxX = TheDisplay->getWidth()/2;
							Int maxY = TheDisplay->getHeight()/2;

							if (m_currentPos.x + maxX < m_anchor.x)
								m_anchor.x = m_currentPos.x + maxX;
							else if (m_currentPos.x - maxX > m_anchor.x)
								m_anchor.x = m_currentPos.x - maxX;

							if (m_currentPos.y + maxY < m_anchor.y)
								m_anchor.y = m_currentPos.y + maxY;
							else if (m_currentPos.y - maxY > m_anchor.y)
								m_anchor.y = m_currentPos.y - maxY;
						}

						// TheSuperHackers @fix Mauller 16/06/2025 fix RMB scrolling to allow it to scale with the user adjusted scroll factor
						Coord2D vec;
						vec.x = (m_currentPos.x - m_anchor.x);
						vec.y = (m_currentPos.y - m_anchor.y);
						// TheSuperHackers @info calculate the length of the vector to obtain the movement speed before the vector is normalized
						float vecLength = vec.length();
						vec.normalize();
						offset.x = TheGlobalData->m_horizontalScrollSpeedFactor * fpsRatio * vecLength * vec.x * SCROLL_MULTIPLIER * TheGlobalData->m_keyboardScrollFactor;
						offset.y = TheGlobalData->m_verticalScrollSpeedFactor * fpsRatio * vecLength * vec.y * SCROLL_MULTIPLIER * TheGlobalData->m_keyboardScrollFactor;
					}
					break;
				case SCROLL_KEY:
					{
						if (scrollDir[DIR_UP])
						{
							offset.y -= TheGlobalData->m_verticalScrollSpeedFactor * fpsRatio * SCROLL_AMT * TheGlobalData->m_keyboardScrollFactor;
						}
						if (scrollDir[DIR_DOWN])
						{
							offset.y += TheGlobalData->m_verticalScrollSpeedFactor * fpsRatio * SCROLL_AMT * TheGlobalData->m_keyboardScrollFactor;
						}
						if (scrollDir[DIR_LEFT])
						{
							offset.x -= TheGlobalData->m_horizontalScrollSpeedFactor * fpsRatio * SCROLL_AMT * TheGlobalData->m_keyboardScrollFactor;
						}
						if (scrollDir[DIR_RIGHT])
						{
							offset.x += TheGlobalData->m_horizontalScrollSpeedFactor * fpsRatio * SCROLL_AMT * TheGlobalData->m_keyboardScrollFactor;
						}
					}
					break;
				case SCROLL_SCREENEDGE:
					{
						UnsignedInt height = TheDisplay->getHeight();
						UnsignedInt width  = TheDisplay->getWidth();
						if (m_currentPos.y < edgeScrollSize)
						{
							offset.y -= TheGlobalData->m_verticalScrollSpeedFactor * fpsRatio * SCROLL_AMT * TheGlobalData->m_keyboardScrollFactor;
						}
						if (m_currentPos.y >= height-edgeScrollSize)
						{
							offset.y += TheGlobalData->m_verticalScrollSpeedFactor * fpsRatio * SCROLL_AMT * TheGlobalData->m_keyboardScrollFactor;
						}
						if (m_currentPos.x < edgeScrollSize)
						{
							offset.x -= TheGlobalData->m_horizontalScrollSpeedFactor * fpsRatio * SCROLL_AMT * TheGlobalData->m_keyboardScrollFactor;
						}
						if (m_currentPos.x >= width-edgeScrollSize)
						{
							offset.x += TheGlobalData->m_horizontalScrollSpeedFactor * fpsRatio * SCROLL_AMT * TheGlobalData->m_keyboardScrollFactor;
						}
					}
					break;
				}

				TheInGameUI->setScrollAmount(offset);

				if (UACamera::s_on)
				{
					const Bool isDrag = m_scrollType == SCROLL_RMB || m_scrollType == SCROLL_COMMAND_LMB;
					if (!isDrag && offset.x != 0.0f && offset.y != 0.0f)
					{
						// two keys at once must not be faster than one
						offset.x *= 0.70710678f;
						offset.y *= 0.70710678f;
					}
					// close to the ground the same speed would look several times faster, from far above slower
					const Real usual = TheTacticalView->getUsualHeightAboveGround();
					if (usual > 0.0f)
					{
						const Real share = std::clamp(TheTacticalView->getHeightAboveGround() / usual, 0.0f, 2.0f);
						const Real slower = UACamera::SLOWEST_SCROLL + (1.0f - UACamera::SLOWEST_SCROLL) * share;
						offset.x *= slower;
						offset.y *= slower;
					}
					m_scrollStopTime = isDrag ? UACamera::SCROLL_DRAG : UACamera::SCROLL_STOP;
					const Bool slowsDown = offset.lengthSqr() < m_scrollSpeed.lengthSqr();
					scrollSmoothly( offset, isDrag || slowsDown ? m_scrollStopTime : m_scrollType == SCROLL_SCREENEDGE ? UACamera::SCROLL_START_EDGE : UACamera::SCROLL_START );
				}
				else
				{
					TheTacticalView->userScrollBy( &offset );
				}
			}
			else if (m_scrollSpeed.x != 0.0f || m_scrollSpeed.y != 0.0f)
			{
				// UA build: the key is up, the camera rolls out
				TheInGameUI->setScrollAmount(offset);
				scrollSmoothly( offset, m_scrollStopTime );
			}
			else
			{
				//not scrolling so reset amount
				TheInGameUI->setScrollAmount(offset);
				TheTacticalView->scrollBy(&offset);
			}

			//if (TheGlobalData->m_saveCameraInReplay /*&& TheRecorder->getMode() != RECORDERMODETYPE_PLAYBACK *//**/&& (TheGameLogic->isInSinglePlayerGame() || TheGameLogic->isInSkirmishGame())/**/)
			//if (TheGlobalData->m_saveCameraInReplay && (TheGameLogic->isInMultiplayerGame() || TheGameLogic->isInSinglePlayerGame() || TheGameLogic->isInSkirmishGame()))
			if (TheGlobalData->m_saveCameraInReplay && (TheGameLogic->isInSinglePlayerGame() || TheGameLogic->isInSkirmishGame()))
			{
				ViewLocation currentView;
				TheTacticalView->getLocation(&currentView);
				GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_SET_REPLAY_CAMERA );
				msg->appendLocationArgument( currentView.getPosition() );
				msg->appendRealArgument( currentView.getAngle() );
				msg->appendRealArgument( currentView.getPitch() );
				msg->appendRealArgument( currentView.getZoom() );
				msg->appendIntegerArgument( (Int)TheMouse->getMouseCursor() );
				msg->appendPixelArgument( m_currentPos );
				// TheSuperHackers @tweak Save 3D camera position and direction to recover optimal playback precision
				msg->appendLocationArgument( TheTacticalView->get3DCameraPosition() );
				msg->appendLocationArgument( TheTacticalView->get3DCameraDirection() );
			}
			break;
		}

		// ------------------------------------------------------------------------
#if defined(RTS_DEBUG)
		case GameMessage::MSG_META_DEMO_BEGIN_ADJUST_PITCH:
		{
			DEBUG_ASSERTCRASH(!m_isPitching, ("hmm, mismatched m_isPitching"));
			m_isPitching = true;
			m_anchor = m_currentPos;
			disp = DESTROY_MESSAGE;
			break;
		}
#endif // #if defined(RTS_DEBUG)

		// ------------------------------------------------------------------------
#if defined(RTS_DEBUG)
		case GameMessage::MSG_META_DEMO_END_ADJUST_PITCH:
		{
			DEBUG_ASSERTCRASH(m_isPitching, ("hmm, mismatched m_isPitching"));
			m_isPitching = false;
			disp = DESTROY_MESSAGE;
			break;
		}
#endif // #if defined(RTS_DEBUG)

		// ------------------------------------------------------------------------
#if defined(RTS_DEBUG)
		case GameMessage::MSG_META_DEMO_BEGIN_ADJUST_DEFAULTPITCH:
		{
			DEBUG_ASSERTCRASH(!m_isPitchingToDefault, ("hmm, mismatched m_isPitchingToDefault"));
			m_isPitchingToDefault = true;
			m_anchor = m_currentPos;
			disp = DESTROY_MESSAGE;
			break;
		}
#endif // #if defined(RTS_DEBUG)

		// ------------------------------------------------------------------------
#if defined(RTS_DEBUG)
		case GameMessage::MSG_META_DEMO_END_ADJUST_DEFAULTPITCH:
		{
			DEBUG_ASSERTCRASH(m_isPitchingToDefault, ("hmm, mismatched m_isPitchingToDefault"));
			m_isPitchingToDefault = false;
			disp = DESTROY_MESSAGE;
			break;
		}
#endif // #if defined(RTS_DEBUG)

		// ------------------------------------------------------------------------
#if defined(RTS_DEBUG)
		case GameMessage::MSG_META_DEMO_DESHROUD:
		{
			ThePartitionManager->revealMapForPlayerPermanently( ThePlayerList->getLocalPlayer()->getPlayerIndex() );
			break;
		}
#endif // #if defined(RTS_DEBUG)

		// ------------------------------------------------------------------------
#if defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
		case GameMessage::MSG_CHEAT_DESHROUD:
		{
			if (!TheGameLogic->isInMultiplayerGame())
			{
				ThePartitionManager->revealMapForPlayerPermanently( ThePlayerList->getLocalPlayer()->getPlayerIndex() );
			}
			break;
		}
#endif // #if defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)

		// ------------------------------------------------------------------------
#if defined(RTS_DEBUG)
		case GameMessage::MSG_META_DEMO_ENSHROUD:
		{
			// Need to first undo the permanent Look laid down by DEMO_DESHROUD, then blast a shroud dollop.
			ThePartitionManager->undoRevealMapForPlayerPermanently( ThePlayerList->getLocalPlayer()->getPlayerIndex() );
			ThePartitionManager->shroudMapForPlayer( ThePlayerList->getLocalPlayer()->getPlayerIndex() );
			break;
		}
#endif // #if defined(RTS_DEBUG)

		// ------------------------------------------------------------------------
#if defined(RTS_DEBUG)
		case GameMessage::MSG_META_DEMO_BEGIN_ADJUST_FOV:
		{
			//DEBUG_ASSERTCRASH(!m_isChangingFOV, ("hmm, mismatched m_isChangingFOV"));
			m_isChangingFOV = true;
			m_anchor = m_currentPos;
			disp = DESTROY_MESSAGE;
			break;
		}
#endif // #if defined(RTS_DEBUG)

		// ------------------------------------------------------------------------
#if defined(RTS_DEBUG)
		case GameMessage::MSG_META_DEMO_END_ADJUST_FOV:
		{
		//	DEBUG_ASSERTCRASH(m_isChangingFOV, ("hmm, mismatched m_isChangingFOV"));
			m_isChangingFOV = false;
			disp = DESTROY_MESSAGE;
			break;
		}
#endif // #if defined(RTS_DEBUG)

		//-----------------------------------------------------------------------------------------
		case GameMessage::MSG_META_SAVE_VIEW1:
		case GameMessage::MSG_META_SAVE_VIEW2:
		case GameMessage::MSG_META_SAVE_VIEW3:
		case GameMessage::MSG_META_SAVE_VIEW4:
		case GameMessage::MSG_META_SAVE_VIEW5:
		case GameMessage::MSG_META_SAVE_VIEW6:
		case GameMessage::MSG_META_SAVE_VIEW7:
		case GameMessage::MSG_META_SAVE_VIEW8:
		{
			Int slot = t - GameMessage::MSG_META_SAVE_VIEW1 + 1;
			if ( slot > 0 && slot <= MAX_VIEW_LOCS )
			{
				TheTacticalView->getLocation( &m_viewLocation[slot-1] );
				UnicodeString msg;
				msg.format( TheGameText->fetch( "GUI:BookmarkXSet" ), slot );
				TheInGameUI->message( msg );
			}
			disp = DESTROY_MESSAGE;
			break;
		}

		//-----------------------------------------------------------------------------------------
		case GameMessage::MSG_META_VIEW_VIEW1:
		case GameMessage::MSG_META_VIEW_VIEW2:
		case GameMessage::MSG_META_VIEW_VIEW3:
		case GameMessage::MSG_META_VIEW_VIEW4:
		case GameMessage::MSG_META_VIEW_VIEW5:
		case GameMessage::MSG_META_VIEW_VIEW6:
		case GameMessage::MSG_META_VIEW_VIEW7:
		case GameMessage::MSG_META_VIEW_VIEW8:
		{
			Int slot = t - GameMessage::MSG_META_VIEW_VIEW1 + 1;
			if ( slot > 0 && slot <= MAX_VIEW_LOCS )
			{
				stopGliding();
				UACamera_stopGo();
				UACamera::s_zoomAt = FALSE;
				TheTacticalView->userSetLocation( &m_viewLocation[slot-1] );
			}
			disp = DESTROY_MESSAGE;
			break;
		}

		//-----------------------------------------------------------------------------
#if defined(RTS_DEBUG)
		case GameMessage::MSG_META_DEMO_LOCK_CAMERA_TO_PLANES:
		{
			Drawable *first = nullptr;

			if (m_lastPlaneID)
				first = TheGameClient->findDrawableByID( m_lastPlaneID );

			if (first == nullptr)
				first = TheGameClient->firstDrawable();

			if (first)
			{
				Drawable *d = first;
				Bool done = false;

				while(!done)
				{
					// get next Drawable, wrapping around to head of list if necessary
					d = d->getNextDrawable();
					if (d == nullptr)
						d = TheGameClient->firstDrawable();

					// if we've found an airborne object, lock onto it
// "isAboveTerrain" only indicates that we are currently in the air, but that
// could be the case if we are a buggy jumping a hill, or a unit being paradropped.
// the right thing would be to look at the locomotors.
// so this isn't really right, but will suffice for demo purposes.
					if (d->getObject() && d->getObject()->isAboveTerrain() )
					{
						Bool doLock = true;

						// but don't lock onto projectiles
						ProjectileUpdateInterface* pui = nullptr;
						for (BehaviorModule** u = d->getObject()->getBehaviorModules(); *u; ++u)
						{
							if ((pui = (*u)->getProjectileUpdateInterface()) != nullptr)
							{
								doLock = false;
								break;
							}
						}

						if (doLock)
						{
							TheTacticalView->userSetCameraLock( d->getObject()->getID() );
							m_lastPlaneID = d->getID();
							done = true;
							break;
						}
					}

					// if we're back to the first, quit
					if (d == first)
						break;
				}
			}

			disp = DESTROY_MESSAGE;
			break;
		}
#endif // #if defined(RTS_DEBUG)

	}

	return disp;

}

//-----------------------------------------------------------------------------
// UA build: target is the wanted scroll amount per 1/30 s, time says how fast the camera takes that speed.
void LookAtTranslator::scrollSmoothly( const Coord2D &target, Real time )
{
	constexpr const Real STANDS = 0.5f;		// full speed of the keys is about 100

	const Real dt = UACamera::frameTime();
	Coord2D way;
	way.x = UACamera::glide(m_scrollSpeed.x, target.x * BaseFps, time, dt);
	way.y = UACamera::glide(m_scrollSpeed.y, target.y * BaseFps, time, dt);

	if (target.x == 0.0f && target.y == 0.0f && m_scrollSpeed.length() < STANDS * BaseFps)
		stopGliding();

	if (!TheTacticalView->userScrollBy( &way ))
		stopGliding();
}

//-----------------------------------------------------------------------------
void LookAtTranslator::stopGliding()
{
	m_scrollSpeed.x = m_scrollSpeed.y = 0.0f;
}

void LookAtTranslator::resetModes()
{
	stopGliding();
	m_uaPullSpeed.x = m_uaPullSpeed.y = 0.0f;
	UACamera_stopGo();
	m_isScrolling = FALSE;
	m_isRotating = FALSE;
	m_isPitching = FALSE;
	m_isPitchingToDefault = FALSE;
	m_isChangingFOV = FALSE;
}
