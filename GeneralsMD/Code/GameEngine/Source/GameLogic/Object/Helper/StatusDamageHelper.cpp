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

// FILE: StatusDamageHelper.h ////////////////////////////////////////////////////////////////////////
// Author: Graham Smallwood, June 2003
// Desc:   Object helper - Clears Status conditions on a timer.
///////////////////////////////////////////////////////////////////////////////////////////////////

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"
#include "Common/Xfer.h"

#include "GameLogic/Module/StatusDamageHelper.h"

#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
StatusDamageHelper::StatusDamageHelper( Thing *thing, const ModuleData *modData ) : ObjectHelper( thing, modData )
{
	for( Int kind = 0; kind < UA_KINDS; ++kind )
	{
		m_statusToHeal[kind] = OBJECT_STATUS_NONE;
		m_frameToHeal[kind] = 0;
	}

	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
StatusDamageHelper::~StatusDamageHelper()
{

}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
UpdateSleepTime StatusDamageHelper::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	for( Int kind = 0; kind < UA_KINDS; ++kind )
		if( m_frameToHeal[kind] <= now )
			clearStatusCondition(kind);
	return sleepTime();
}

// ------------------------------------------------------------------------------------------------
/** Until the first of the held statuses ends */
// ------------------------------------------------------------------------------------------------
UpdateSleepTime StatusDamageHelper::sleepTime() const
{
	const UnsignedInt now = TheGameLogic->getFrame();
	UnsignedInt first = 0;
	for( Int kind = 0; kind < UA_KINDS; ++kind )
		if( m_statusToHeal[kind] != OBJECT_STATUS_NONE && (first == 0 || m_frameToHeal[kind] < first) )
			first = m_frameToHeal[kind];
	if( first == 0 )
		return UPDATE_SLEEP_FOREVER;
	return UPDATE_SLEEP(first > now ? first - now : 1);
}

UnsignedInt StatusDamageHelper::uaEnds( ObjectStatusTypes status ) const
{
	for( Int kind = 0; kind < UA_KINDS; ++kind )
		if( m_statusToHeal[kind] == status )
			return m_frameToHeal[kind];
	return 0;
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void StatusDamageHelper::clearStatusCondition( Int kind )
{
	if( m_statusToHeal[kind] != OBJECT_STATUS_NONE )
	{
		getObject()->clearStatus( MAKE_OBJECT_STATUS_MASK(m_statusToHeal[kind]) );
		m_statusToHeal[kind] = OBJECT_STATUS_NONE;
		m_frameToHeal[kind] = 0;
	}
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void StatusDamageHelper::doStatusDamage( ObjectStatusTypes status, Real duration )
{
	Int durationAsInt = REAL_TO_INT_FLOOR(duration);

	const Int kind = status == OBJECT_STATUS_MARKED || status == OBJECT_STATUS_FAERIE_FIRE ? UA_MARK : UA_OTHER;

	// Rubizh: the weaker mark of a scout drone never pushes out the Faerie Fire of the Avenger, only one mark works at a time
	if( status == OBJECT_STATUS_MARKED && m_statusToHeal[kind] == OBJECT_STATUS_FAERIE_FIRE && getObject()->testStatus(OBJECT_STATUS_FAERIE_FIRE) )
		return;

	// Clear a different status of the same kind.  Re-getting the same status will just reset the timer
	if( m_statusToHeal[kind] != status )
		clearStatusCondition(kind);

	getObject()->setStatus( MAKE_OBJECT_STATUS_MASK(status) );
	m_statusToHeal[kind] = status;
	m_frameToHeal[kind] = TheGameLogic->getFrame() + durationAsInt;

	setWakeFrame( getObject(), sleepTime() );
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void StatusDamageHelper::crc( Xfer *xfer )
{

	// object helper crc
	ObjectHelper::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info;
	* 1: Initial version
	* 2: UA build: a mark and another status beside each other */
// ------------------------------------------------------------------------------------------------
void StatusDamageHelper::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// object helper base class
	ObjectHelper::xfer( xfer );

	// a save of version 1 has one status; it goes to the second place, a lone mark there still ends in time
	for( Int kind = version >= 2 ? 0 : (Int)UA_OTHER; kind < UA_KINDS; ++kind )
	{
		xfer->xferUser( &m_statusToHeal[kind], sizeof(ObjectStatusTypes) );// an enum
		xfer->xferUnsignedInt( &m_frameToHeal[kind] );
	}

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void StatusDamageHelper::loadPostProcess()
{

	// object helper base class
	ObjectHelper::loadPostProcess();

}

