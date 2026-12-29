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

// FILE: ControlBarPopupDescription.cpp /////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//
//                       Electronic Arts Pacific.
//
//                       Confidential Information
//                Copyright (C) 2002 - All Rights Reserved
//
//-----------------------------------------------------------------------------
//
//	created:	Sep 2002
//
//	Filename: 	ControlBarPopupDescription.cpp
//
//	author:		Chris Huybregts
//
//	purpose:
//
//-----------------------------------------------------------------------------
///////////////////////////////////////////////////////////////////////////////

//-----------------------------------------------------------------------------
// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------
#include <stdio.h>

//-----------------------------------------------------------------------------
// USER INCLUDES //////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// DEFINES ////////////////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////
//-----------------------------------------------------------------------------


// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/BuildAssistant.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ProductionPrerequisite.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/AnimateWindowManager.h"
#include "GameClient/DisconnectMenu.h"
#include "GameClient/GameWindow.h"
#include "GameClient/Gadget.h"
#include "GameClient/GadgetTextEntry.h"
#include "GameClient/GadgetPushButton.h"
#include "GameClient/GadgetStaticText.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameText.h"
#include "GameClient/GameFont.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ControlBar.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UATip.h"
#include "Common/SpecialPower.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/DozerAIUpdate.h"
#include "GameLogic/Module/OverchargeBehavior.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/SpecialAbilityUpdate.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/UAAlliance.h"
#include "GameLogic/UALevels.h"
#include "GameLogic/UAShop.h"
#include "GameLogic/UASpecOps.h"
#include "GameLogic/UACyber.h"
#include "GameLogic/UATrade.h"
#include "GameLogic/UAGhost.h"

#include "GameNetwork/NetworkInterface.h"

static WindowLayout *theLayout = nullptr;
static GameWindow *theWindow = nullptr;
static AnimateWindowManager *theAnimateWindowManager = nullptr;
static GameWindow *prevWindow = nullptr;
static Bool useAnimation = FALSE;
void ControlBarPopupDescriptionUpdateFunc( WindowLayout *layout, void *param )
{
	if(TheScriptEngine->isGameEnding())
		TheControlBar->hideBuildTooltipLayout();

	if(theAnimateWindowManager && !TheControlBar->getShowBuildTooltipLayout() && !theAnimateWindowManager->isReversed())
		theAnimateWindowManager->reverseAnimateWindow();
	else if(!TheControlBar->getShowBuildTooltipLayout() && (!TheGlobalData->m_animateWindows || !useAnimation))
		TheControlBar->deleteBuildTooltipLayout();


	if ( useAnimation && theAnimateWindowManager && TheGlobalData->m_animateWindows)
	{
		Bool wasFinished = theAnimateWindowManager->isFinished();
		theAnimateWindowManager->update();
		if (theAnimateWindowManager->isFinished() && !wasFinished && theAnimateWindowManager->isReversed())
		{
			delete theAnimateWindowManager;
			theAnimateWindowManager = nullptr;
			TheControlBar->deleteBuildTooltipLayout();
		}
	}

}

// ---------------------------------------------------------------------------------------

void ControlBar::showBuildTooltipLayout( GameWindow *cmdButton )
{
	if (TheInGameUI->areTooltipsDisabled() 	|| TheScriptEngine->isGameEnding())
	{
		return;
	}

	Bool passedWaitTime = FALSE;
	static Bool isInitialized = FALSE;
	static UnsignedInt beginWaitTime;
	if(prevWindow == cmdButton)
	{
		m_showBuildToolTipLayout = TRUE;
		if(!isInitialized &&  beginWaitTime + (UAHud_on() ? 90 : cmdButton->getTooltipDelay()) < timeGetTime())
		{
			//DEBUG_LOG(("%d beginwaittime, %d tooltipdelay, %dtimegettime", beginWaitTime, cmdButton->getTooltipDelay(), timeGetTime()));
			passedWaitTime = TRUE;
		}

		if(!passedWaitTime)
			return;
	}
	else if( !m_buildToolTipLayout->isHidden() )
	{
		if(useAnimation && TheGlobalData->m_animateWindows && !theAnimateWindowManager->isReversed())
			theAnimateWindowManager->reverseAnimateWindow();
		else if( useAnimation && TheGlobalData->m_animateWindows && theAnimateWindowManager->isReversed())
		{
			return;
		}
		else
		{
//			m_buildToolTipLayout->destroyWindows();
//			deleteInstance(m_buildToolTipLayout);
//			m_buildToolTipLayout = nullptr;
			m_buildToolTipLayout->hide(TRUE);
			prevWindow = nullptr;
		}
		return;
	}


	// will only get here the firsttime through the function through this window
	if(!passedWaitTime)
	{
		prevWindow = cmdButton;
		beginWaitTime = timeGetTime();
		isInitialized = FALSE;
		return;
	}
	isInitialized = TRUE;

	if(!cmdButton)
	{
		return;
	}
	if(BitIsSet(cmdButton->winGetStyle(), GWS_PUSH_BUTTON))
	{
		const CommandButton *commandButton = (const CommandButton *)GadgetButtonGetData(cmdButton);

		if(!commandButton)
		{
			return;
		}

		// note that, in this branch, ENABLE_SOLO_PLAY is ***NEVER*** defined...
		// this is so that we have a multiplayer build that cannot possibly be hacked
		// to work as a solo game!
		if (TheGameLogic->isInReplayGame())
			return;

		if (TheInGameUI->isQuitMenuVisible())
			return;

		if (TheDisconnectMenu && TheDisconnectMenu->isScreenVisible())
			return;

		//	if (m_buildToolTipLayout)
		//	{
		//		m_buildToolTipLayout->destroyWindows();
		//		deleteInstance(m_buildToolTipLayout);
		//
		//	}

		m_showBuildToolTipLayout = TRUE;

		populateBuildTooltipLayout(commandButton);
	}
	else
	{
		// we're a generic window
		if(!BitIsSet(cmdButton->winGetStyle(), GWS_USER_WINDOW) && !BitIsSet(cmdButton->winGetStyle(), GWS_STATIC_TEXT))
			return;
		populateBuildTooltipLayout(nullptr, cmdButton);
	}
	m_buildToolTipLayout->hide(FALSE);

	if (useAnimation && TheGlobalData->m_animateWindows)
	{
		theAnimateWindowManager = NEW AnimateWindowManager;
		theAnimateWindowManager->reset();
		theAnimateWindowManager->registerGameWindow( m_buildToolTipLayout->getFirstWindow(), WIN_ANIMATION_SLIDE_RIGHT_FAST, TRUE, 200 );
	}


}


void ControlBar::repopulateBuildTooltipLayout()
{
	if(!m_buildToolTipLayout)
	{
		return;
	}
	if(!prevWindow)
	{
		return;
	}
	if(m_buildToolTipLayout->isHidden())
	{
		return;
	}
	if(!BitIsSet(prevWindow->winGetStyle(), GWS_PUSH_BUTTON))
	{
		return;
	}
	const CommandButton *commandButton = (const CommandButton *)GadgetButtonGetData(prevWindow);
	populateBuildTooltipLayout(commandButton);
}

// UA build: the reasons for a grey button that the original kept to itself
static void uaMissing( const CommandButton *button, const Player *player, UnicodeString& need )
{
	UnicodeString line;
	const Drawable *draw = TheInGameUI->getFirstSelectedDrawable();
	const Object *obj = draw ? draw->getObject() : nullptr;
	const UpgradeTemplate *upgrade = button->getUpgradeTemplate();
	if( obj && upgrade && BitIsSet( button->getOptions(), NEED_UPGRADE ) && !(upgrade->getUpgradeType() == UPGRADE_TYPE_PLAYER ? player->hasUpgradeComplete( upgrade ) : obj->hasUpgrade( upgrade )) )
	{
		line.format( TheGameText->fetch( "CONTROLBAR:Requirements" ).str(), TheGameText->fetch( upgrade->getDisplayNameLabel() ).str() );
		if( UAShop_hides( upgrade ) )
			line.concat( UA_T(L" (\u043c\u0430\u0433\u0430\u0437\u0438\u043d)", L" (shop)") );
	}
	else if( button->getThingTemplate() && !UALevels_mayBuild( player, button->getThingTemplate() ) )
		line.format( UA_T(L"\u041f\u043e\u0442\u0440\u0435\u0431\u0443\u0454: \u0440\u0456\u0432\u0435\u043d\u044c %d", L"Requires: level %d"), (Int)UALEVELS_CROWN );
	else if( obj && button->getCommandType() == GUI_COMMAND_DOZER_CONSTRUCT && obj->getAIUpdateInterface() )
	{
		const DozerAIInterface *dozer = const_cast<Object *>(obj)->getAIUpdateInterface()->getDozerAIInterface();
		if( dozer && const_cast<DozerAIInterface *>(dozer)->isTaskPending( DOZER_TASK_BUILD ) )
			line = UA_T(L"\u0411\u0443\u0434\u0456\u0432\u0435\u043b\u044c\u043d\u0438\u043a \u0443\u0436\u0435 \u0437\u0430\u0439\u043d\u044f\u0442\u0438\u0439", L"The builder is busy");
	}
	if( line.isEmpty() && obj )
	{
		const GUICommandType kind = button->getCommandType();
		const SpecialPowerModuleInterface *power = button->getSpecialPowerTemplate() ? obj->getSpecialPowerModule( button->getSpecialPowerTemplate() ) : nullptr;
		if( kind != GUI_COMMAND_SELL && kind != GUI_COMMAND_SET_RALLY_POINT && kind != GUI_COMMAND_STOP && kind != GUI_COMMAND_EVACUATE && kind != GUI_COMMAND_EXIT_CONTAINER && obj->isDisabled() )
		{
			if( !obj->isDisabledByType( DISABLED_UNDERPOWERED ) )
				line = UA_T(L"\u0422\u0438\u043c\u0447\u0430\u0441\u043e\u0432\u043e \u0432\u0438\u043c\u043a\u043d\u0435\u043d\u043e", L"Switched off for a while");
			else if( !BitIsSet( button->getOptions(), IGNORES_UNDERPOWERED ) )
				line = UA_T(L"\u041d\u0435 \u0432\u0438\u0441\u0442\u0430\u0447\u0430\u0454 \u0435\u043d\u0435\u0440\u0433\u0456\u0457: \u0437\u0431\u0443\u0434\u0443\u0439\u0442\u0435 \u0435\u043b\u0435\u043a\u0442\u0440\u043e\u0441\u0442\u0430\u043d\u0446\u0456\u044e", L"Not enough energy: build a power plant");
		}
		else if( power && !power->isReady() )
		{
			const Int left = 1 + (Int)((1.0f - power->getPercentReady()) * button->getSpecialPowerTemplate()->getReloadTime() / LOGICFRAMES_PER_SECOND);
			line.format( UA_T(L"\u0411\u0443\u0434\u0435 \u0433\u043e\u0442\u043e\u0432\u0435 \u0447\u0435\u0440\u0435\u0437: %d:%02d", L"Ready in: %d:%02d"), left / 60, left % 60 );
		}
		else if( power && button->getSpecialPowerTemplate()->getSpecialPowerType() == SPECIAL_REMOTE_CHARGES && !BitIsSet( button->getOptions(), COMMAND_OPTION_NEED_OBJECT_TARGET )
			&& const_cast<Object *>(obj)->findSpecialAbilityUpdate( SPECIAL_REMOTE_CHARGES ) && const_cast<Object *>(obj)->findSpecialAbilityUpdate( SPECIAL_REMOTE_CHARGES )->isPowerCurrentlyInUse( button ) )
			line = UA_T(L"\u0421\u043f\u0435\u0440\u0448\u0443 \u043f\u043e\u0441\u0442\u0430\u0432 \u0437\u0430\u0440\u044f\u0434 \u0437 \u043f\u0443\u043b\u044c\u0442\u043e\u043c \u043d\u0430 \u0432\u043e\u0440\u043e\u0436\u0443 \u0442\u0435\u0445\u043d\u0456\u043a\u0443 \u0447\u0438 \u0431\u0443\u0434\u0456\u0432\u043b\u044e", L"First set a remote charge on an enemy vehicle or building");
	}
	if( line.isEmpty() && obj && button->getCommandType() == GUI_COMMAND_UA_MINE )
	{
		Int left = 0;
		const Int ready = UASpecOps_minesReady( obj, &left );
		if( ready == 0 )
			line.format( UA_T(L"\u041d\u0430\u0441\u0442\u0443\u043f\u043d\u0430 \u043c\u0456\u043d\u0430 \u0447\u0435\u0440\u0435\u0437 %d \u0441", L"Next mine in %d s"), left / LOGICFRAMES_PER_SECOND + 1 );
		else if( ready == 1 && left <= 0 )
			line = UA_T(L"\u0411\u0456\u043b\u044c\u0448\u0435 \u043c\u0456\u043d \u043d\u0435 \u043c\u043e\u0436\u043d\u0430: 6 \u043d\u0430 \u0441\u0430\u043f\u0435\u0440\u0430", L"No more mines: 6 for each sapper");
	}
	else if( line.isEmpty() && obj && button->getCommandType() == GUI_COMMAND_UA_CHARGE )
	{
		if( const Int wait = UASpecOps_chargeWait( player ) )
			line.format( UA_T(L"\u0411\u0443\u0434\u0435 \u0433\u043e\u0442\u043e\u0432\u0435 \u0447\u0435\u0440\u0435\u0437: %d:%02d", L"Ready in: %d:%02d"), wait / LOGICFRAMES_PER_SECOND / 60, wait / LOGICFRAMES_PER_SECOND % 60 );
		else if( !UASpecOps_atCrossing( obj ) )
			line = UA_T(L"\u041f\u0456\u0434\u0432\u0435\u0434\u0438 \u0441\u0430\u043f\u0435\u0440\u0430 \u0432\u043f\u0440\u0438\u0442\u0443\u043b \u0434\u043e \u0446\u0456\u043b\u043e\u0433\u043e \u043c\u043e\u0441\u0442\u0443 \u0430\u0431\u043e \u043f\u043e\u043d\u0442\u043e\u043d\u0430", L"Bring the sapper right up to a standing bridge or pontoon");
		else if( const_cast<Player *>(player)->getMoney()->countMoney() < UASPEC_PRICE )
			line = UA_T(L"\u041d\u0435 \u0432\u0438\u0441\u0442\u0430\u0447\u0430\u0454 \u0433\u0440\u043e\u0448\u0435\u0439: \u043f\u043e\u0442\u0440\u0456\u0431\u043d\u043e 1000 $", L"Not enough money: $1000 needed");
	}
	need.trim();
	if( !need.isEmpty() && !line.isEmpty() )
		need.concat( L"\n" );
	need.concat( line );
}

void ControlBar::populateBuildTooltipLayout( const CommandButton *commandButton, GameWindow *tooltipWin)
{
	if(!m_buildToolTipLayout)
	{
		return;
	}

	Player *player = ThePlayerList->getLocalPlayer();
	UnicodeString name, cost, descrip, uaNeed;
	UnicodeString& why = UAHud_on() ? uaNeed : descrip;		// UA build: what is missing has its own colour, not one text with the description
	UnicodeString requiresFormat = UnicodeString::TheEmptyString, requiresList;
	Bool firstRequirement = true;
	const ProductionPrerequisite *prereq;
	Bool fireScienceButton = false;
	UnsignedInt costToBuild = 0;

	if(commandButton)
	{
		const ThingTemplate *thingTemplate = commandButton->getThingTemplate();
		const UpgradeTemplate *upgradeTemplate = commandButton->getUpgradeTemplate();

		ScienceType	st = SCIENCE_INVALID;
		if( commandButton->getCommandType() != GUI_COMMAND_PLAYER_UPGRADE &&
				commandButton->getCommandType() != GUI_COMMAND_OBJECT_UPGRADE )
		{
			if( commandButton->getScienceVec().size() > 1 )
			{
				for(size_t j = 0; j < commandButton->getScienceVec().size(); ++j)
				{
					st = commandButton->getScienceVec()[ j ];

					if( commandButton->getCommandType() != GUI_COMMAND_PURCHASE_SCIENCE )
					{
						if( !player->hasScience( st ) && j > 0 )
						{
							//If we're not looking at a command button that purchases a science, then
							//it means we are looking at a command button that can USE the science. This
							//means we want to get the description for the previous science -- the one
							//we can use, not purchase!
							st = commandButton->getScienceVec()[ j - 1 ];
						}

						//Now that we got the science for the button that executes the science, we need
						//to generate a simpler help text!
						fireScienceButton = TRUE;

						break;
					}
					else if( !player->hasScience( st ) )
					{
						//Purchase science case. The first science we run into that we don't have, that's the
						//one we'll want to show!
						break;
					}
				}
			}
			else if(commandButton->getScienceVec().size() == 1 )
			{
				st = commandButton->getScienceVec()[ 0 ];
				if( commandButton->getCommandType() != GUI_COMMAND_PURCHASE_SCIENCE )
				{
					//Now that we got the science for the button that executes the science, we need
					//to generate a simpler help text!
					fireScienceButton = TRUE;
				}
			}
		}

		if( commandButton->getDescriptionLabel().isNotEmpty() )
		{
			descrip = UAGhost_is(commandButton->getThingTemplate()) ? UAGhost_words() : TheGameText->fetch(commandButton->getDescriptionLabel());

			Drawable *draw = TheInGameUI->getFirstSelectedDrawable();
			Object *selectedObject = draw ? draw->getObject() : nullptr;
			if( selectedObject )
			{
				//Special case: Append status of overcharge on China power plant.
				if( commandButton->getCommandType() == GUI_COMMAND_TOGGLE_OVERCHARGE )
				{
					{
						OverchargeBehaviorInterface *obi;
						for( BehaviorModule **bmi = selectedObject->getBehaviorModules(); *bmi; ++bmi )
						{
							obi = (*bmi)->getOverchargeBehaviorInterface();
							if( obi )
							{
								descrip.concat( L"\n" );
								if( obi->isOverchargeActive() )
									descrip.concat( TheGameText->fetch( "TOOLTIP:TooltipNukeReactorOverChargeIsOn" ) );
								else
									descrip.concat( TheGameText->fetch( "TOOLTIP:TooltipNukeReactorOverChargeIsOff" ) );
							}
						}
					}
				}

				//Special case: When building units & buildings, the CanMakeType determines reasons for not being able to buy stuff.
				else if( thingTemplate )
				{
					CanMakeType makeType = TheBuildAssistant->canMakeUnit( selectedObject, commandButton->getThingTemplate() );
					switch( makeType )
					{
						case CANMAKE_NO_MONEY:
							why.concat( L"\n\n" );
							why.concat( TheGameText->fetch( "TOOLTIP:TooltipNotEnoughMoneyToBuild" ) );
							break;
						case CANMAKE_QUEUE_FULL:
							why.concat( L"\n\n" );
							why.concat( TheGameText->fetch( "TOOLTIP:TooltipCannotPurchaseBecauseQueueFull" ) );
							break;
						case CANMAKE_PARKING_PLACES_FULL:
							why.concat( L"\n\n" );
							why.concat( TheGameText->fetch( "TOOLTIP:TooltipCannotBuildUnitBecauseParkingFull" ) );
							break;
						case CANMAKE_MAXED_OUT_FOR_PLAYER:
							why.concat( L"\n\n" );
							if ( UAHud_on() && thingTemplate->isKindOf( KINDOF_COMMANDCENTER ) )
							{
								why.concat( UA_T(L"\u0428\u0442\u0430\u0431 \u0443\u0436\u0435 \u0454: \u0432\u0456\u043d \u043e\u0434\u0438\u043d \u043d\u0430 \u0433\u0440\u0430\u0432\u0446\u044f. \u041d\u043e\u0432\u0438\u0439 \u043c\u043e\u0436\u043d\u0430 \u0431\u0443\u0434\u0435 \u0437\u0431\u0443\u0434\u0443\u0432\u0430\u0442\u0438, \u044f\u043a\u0449\u043e \u0446\u0435\u0439 \u0437\u043d\u0438\u0449\u0430\u0442\u044c.", L"You already have a headquarters: one for each player. A new one can be built when this one is lost.") );
							}
							else if ( thingTemplate->isKindOf( KINDOF_STRUCTURE ) )
							{
								bool exists;
								UnicodeString text = TheGameText->fetch("TOOLTIP:TooltipCannotBuildBuildingBecauseMaximumNumber", &exists);
								if (!exists)
								{
									// TheSuperHackers @info The prior string does not exist in Generals.
									text = TheGameText->fetch("TOOLTIP:TooltipCannotBuildUnitBecauseMaximumNumber");
								}
								why.concat(text);
							}
							else
							{
								why.concat( UAHud_on() ? UnicodeString(UA_T(L"\u0411\u0456\u043b\u044c\u0448\u0435 \u043d\u0435 \u043c\u043e\u0436\u043d\u0430: \u0434\u043e\u0441\u044f\u0433\u043d\u0443\u0442\u043e \u043b\u0456\u043c\u0456\u0442\u0443", L"No more of these: the limit is reached")) : TheGameText->fetch( "TOOLTIP:TooltipCannotBuildUnitBecauseMaximumNumber" ) );
							}
							break;
						//case CANMAKE_NO_PREREQ:
						//	why.concat( L"\n\n" );
						//	why.concat( TheGameText->fetch( "TOOLTIP:TooltipCannotBuildDueToPrerequisites" ) );
						//	break;
					}
				}

				//Special case: When building upgrades
				else if( upgradeTemplate && !player->hasUpgradeInProduction( upgradeTemplate ) )
				{
					if( commandButton->getCommandType() == GUI_COMMAND_PLAYER_UPGRADE ||
						  commandButton->getCommandType() == GUI_COMMAND_OBJECT_UPGRADE )
					{
						ProductionUpdateInterface *pui = selectedObject->getProductionUpdateInterface();
						if( pui && pui->getProductionCount() == MAX_BUILD_QUEUE_BUTTONS )
						{
							why.concat( L"\n\n" );
							why.concat( TheGameText->fetch( "TOOLTIP:TooltipCannotPurchaseBecauseQueueFull" ) );
						}
						else if( !TheUpgradeCenter->canAffordUpgrade( ThePlayerList->getLocalPlayer(), upgradeTemplate, FALSE ) )
						{
							why.concat( L"\n\n" );
							why.concat( TheGameText->fetch( "TOOLTIP:TooltipNotEnoughMoneyToBuild" ) );
						}
					}
				}

			}

		}

		name = TheGameText->fetch(commandButton->getTextLabel().str());

		if( thingTemplate && commandButton->getCommandType() != GUI_COMMAND_PURCHASE_SCIENCE )
		{
			//We are either looking at building a unit or a structure that may or may not have any
			//prerequisites.

			//Format the cost only when we have to pay for it.
			costToBuild = UAGhost_cost( thingTemplate, player );
			if( costToBuild > 0 )
			{
				cost.format( TheGameText->fetch("TOOLTIP:Cost"), costToBuild );
			}

			// ask each prerequisite to give us a list of the non satisfied prerequisites
			for( Int i=0; i<thingTemplate->getPrereqCount(); i++ )
			{
				prereq = thingTemplate->getNthPrereq(i);
				requiresList = prereq->getRequiresList(player);

				if( requiresList != UnicodeString::TheEmptyString )
				{
					// make sure to put in 'returns' to space things correctly
					if (firstRequirement)
						firstRequirement = false;
					else
						requiresFormat.concat(L", ");
				}
				requiresFormat.concat(requiresList);
			}
			if( !requiresFormat.isEmpty() )
			{
				UnicodeString requireFormat = TheGameText->fetch("CONTROLBAR:Requirements");
				requiresFormat.format(requireFormat.str(), requiresFormat.str());
				if(!why.isEmpty())
					why.concat(L"\n");
				why.concat(requiresFormat);

			}
		}
		else if( upgradeTemplate )
		{
			//We are looking at an upgrade purchase icon. Maybe we already purchased it?

			Bool hasUpgradeAlready = player->hasUpgradeComplete( upgradeTemplate );
			Bool hasConflictingUpgrade = FALSE;
			Bool missingScience = FALSE;
			Bool playerUpgradeButton = commandButton->getCommandType() == GUI_COMMAND_PLAYER_UPGRADE;
			Bool objectUpgradeButton = commandButton->getCommandType() == GUI_COMMAND_OBJECT_UPGRADE;

			if( !hasUpgradeAlready )
			{
				//Check if the first selected object has the specified upgrade.
				Drawable *draw = TheInGameUI->getFirstSelectedDrawable();
				if( draw )
				{
					Object *object = draw->getObject();
					if( object )
					{
						hasUpgradeAlready = object->hasUpgrade( upgradeTemplate );
						if( objectUpgradeButton )
						{
							hasConflictingUpgrade = !object->affectedByUpgrade( upgradeTemplate );
						}
					}
				}
			}
			if( hasConflictingUpgrade && !hasUpgradeAlready )
			{
				if( commandButton->getConflictingLabel().isNotEmpty() )
				{
					descrip = TheGameText->fetch( commandButton->getConflictingLabel() );
				}
				else
				{
					descrip = TheGameText->fetch( "TOOLTIP:HasConflictingUpgradeDefault" );
				}
			}
			else if( hasUpgradeAlready && ( playerUpgradeButton || objectUpgradeButton ) )
			{
				//See if we can fetch the "already upgraded" text for this upgrade. If not.... use the default "fill me in".
				if( commandButton->getPurchasedLabel().isNotEmpty() )
				{
					descrip = TheGameText->fetch( commandButton->getPurchasedLabel() );
				}
				else
				{
					descrip = TheGameText->fetch( "TOOLTIP:AlreadyUpgradedDefault" );
				}
			}
			else if( !hasUpgradeAlready )
			{

				//Do we have a prerequisite science?
				for( size_t i = 0; i < commandButton->getScienceVec().size(); i++ )
				{
					ScienceType st = commandButton->getScienceVec()[ i ];
					if( !player->hasScience( st ) )
					{
						missingScience = TRUE;
						break;
					}
				}

				//Determine the cost of the upgrade.
				costToBuild = upgradeTemplate->calcCostToBuild( player );
				if( costToBuild > 0 )
				{
					cost.format( TheGameText->fetch("TOOLTIP:Cost"), costToBuild );
				}

				if( missingScience )
				{
					if( !why.isEmpty() )
						why.concat(L"\n");
					requiresFormat.format( TheGameText->fetch( "CONTROLBAR:Requirements" ).str(), TheGameText->fetch( "CONTROLBAR:GeneralsPromotion" ).str() );
					why.concat( requiresFormat );
				}
			}
		}
		else if( st != SCIENCE_INVALID && !fireScienceButton )
		{
			TheScienceStore->getNameAndDescription(st, name, descrip);

			costToBuild = TheScienceStore->getSciencePurchaseCost( st );
			if( costToBuild > 0 )
			{
				cost.format( TheGameText->fetch("TOOLTIP:ScienceCost"), costToBuild );
			}

			// ask each prerequisite to give us a list of the non satisfied prerequisites
			if( thingTemplate )
			{
				for( Int i=0; i<thingTemplate->getPrereqCount(); i++ )
				{
					prereq = thingTemplate->getNthPrereq(i);
					requiresList = prereq->getRequiresList(player);

					if( requiresList != UnicodeString::TheEmptyString )
					{
						// make sure to put in 'returns' to space things correctly
						if (firstRequirement)
							firstRequirement = false;
						else
							requiresFormat.concat(L", ");
					}
					requiresFormat.concat(requiresList);
				}
				if( !requiresFormat.isEmpty() )
				{
					UnicodeString requireFormat = TheGameText->fetch("CONTROLBAR:Requirements");
					requiresFormat.format(requireFormat.str(), requiresFormat.str());
					if(!descrip.isEmpty())
						descrip.concat(L"\n");
					descrip.concat(requiresFormat);
				}
			}

		}
		if( UAHud_on() )
			uaMissing( commandButton, player, uaNeed );
		UAAlliance_describe( commandButton, descrip );
		UACyber_describe( commandButton, descrip );
		UATrade_describe( commandButton, descrip );
	}
	else if(tooltipWin)
	{

		if( tooltipWin == TheWindowManager->winGetWindowFromId(m_buildToolTipLayout->getFirstWindow(), TheNameKeyGenerator->nameToKey("ControlBar.wnd:MoneyDisplay")))
		{
			name = TheGameText->fetch("CONTROLBAR:Money");
			descrip = TheGameText->fetch("CONTROLBAR:MoneyDescription");
		}
		else if(tooltipWin == TheWindowManager->winGetWindowFromId(m_buildToolTipLayout->getFirstWindow(), TheNameKeyGenerator->nameToKey("ControlBar.wnd:PowerWindow")) )
		{
			name = TheGameText->fetch("CONTROLBAR:Power");
			descrip = TheGameText->fetch("CONTROLBAR:PowerDescription");

			Player* playerToDisplay = getCurrentlyViewedPlayer();

			if( playerToDisplay && playerToDisplay->getEnergy() )
			{
				Energy *energy = playerToDisplay->getEnergy();
				descrip.format(descrip, energy->getProduction(), energy->getConsumption());
			}
			else
			{
				descrip.format(descrip, 0, 0);
			}
		}
		else if(tooltipWin == TheWindowManager->winGetWindowFromId(m_buildToolTipLayout->getFirstWindow(), TheNameKeyGenerator->nameToKey("ControlBar.wnd:GeneralsExp")) )
		{
			name = TheGameText->fetch("CONTROLBAR:GeneralsExp");
			descrip = TheGameText->fetch("CONTROLBAR:GeneralsExpDescription");
		}
		else
		{
			DEBUG_CRASH(("ControlBar::populateBuildTooltipLayout We attempted to call the popup tooltip on a game window that has yet to be hand coded in as this fuction was/is designed for only buttons but has been hacked to work with GameWindows."));
			return;
		}

	}
	// UA build: our own neat plate with the same words
	if (UAHud_on())
	{
		const UnsignedInt goods = commandButton ? UAShop_powerCost(commandButton->getSpecialPowerTemplate()) : 0;
		if (goods > 0 || (costToBuild > 0 && !(commandButton && commandButton->getCommandType() == GUI_COMMAND_PURCHASE_SCIENCE)))
			cost.format(L"$ %d", (Int)(goods > 0 ? goods : costToBuild));
		else if (costToBuild == 0)
			cost.clear();
		UAHud_tip(m_buildToolTipLayout->getFirstWindow(), prevWindow, name, cost, descrip, uaNeed, UATip_ofButton(commandButton, player));
		m_buildToolTipLayout->hide(FALSE);
		return;
	}
	GameWindow *win = TheWindowManager->winGetWindowFromId(m_buildToolTipLayout->getFirstWindow(), TheNameKeyGenerator->nameToKey("ControlBarPopupDescription.wnd:StaticTextName"));
	if(win)
	{
		TheControlBar->overrideTooltipGadgetFont(win);
		GadgetStaticTextSetText(win, name);
	}

	win = TheWindowManager->winGetWindowFromId(m_buildToolTipLayout->getFirstWindow(), TheNameKeyGenerator->nameToKey("ControlBarPopupDescription.wnd:StaticTextCost"));
	if(win)
	{
		TheControlBar->overrideTooltipGadgetFont(win);
		if( costToBuild > 0 )
		{
			win->winHide( FALSE );
			GadgetStaticTextSetText(win, cost);
		}
		else
		{
			win->winHide( TRUE );
		}
	}

	win = TheWindowManager->winGetWindowFromId(m_buildToolTipLayout->getFirstWindow(), TheNameKeyGenerator->nameToKey("ControlBarPopupDescription.wnd:StaticTextDescription"));
	if(win)
	{
		static NameKeyType winNamekey	= TheNameKeyGenerator->nameToKey( "ControlBar.wnd:BackgroundMarker" );
		static ICoord2D lastOffset = { 0, 0 };

		ICoord2D size, newSize, pos;
		Int diffSize;

		// GeneralsX @bugfix w1semannn 07/06/2026 Fix tooltip height clipping with Unicode fonts (Issue #153)
		// Use overrideTooltipGadgetFont to set Arial Unicode MS and get the correct font for measurement
		GameFont *tooltipFont = TheControlBar->overrideTooltipGadgetFont(win);
		if (!tooltipFont)
			tooltipFont = win->winGetFont();

		DisplayString *tempDString = TheDisplayStringManager->newDisplayString();
		win->winGetSize(&size.x, &size.y);
		tempDString->setFont(tooltipFont);
		tempDString->setWordWrap(size.x - 10);
		tempDString->setText(descrip);
		tempDString->getSize(&newSize.x, &newSize.y);
		TheDisplayStringManager->freeDisplayString(tempDString);
		tempDString = nullptr;
		diffSize = newSize.y - size.y;
 		GameWindow *parent = m_buildToolTipLayout->getFirstWindow();
 		if(!parent)
 			return;

 		parent->winGetSize(&size.x, &size.y);
 		if(size.y + diffSize < 102) {
			diffSize = 102 - size.y;
		}

		parent->winSetSize(size.x, size.y + diffSize);
 		parent->winGetPosition(&pos.x, &pos.y);
//		if(size.y + diffSize < 102)
//		{
//
//			parent->winSetPosition(pos.x, pos.y -  (102 - (newSize.y + size.y + diffSize) ));
//		}
//		else

//		heightChange = controlBarPos.y - m_defaultControlBarPosition.y;

		GameWindow *marker =  TheWindowManager->winGetWindowFromId(nullptr,winNamekey);
		static ICoord2D basePos;
		if(!marker)
		{
			return;
		}
		getBackgroundMarkerPos(&basePos.x, &basePos.y);
		ICoord2D curPos, offset;
		marker->winGetScreenPosition(&curPos.x,&curPos.y);

		offset.x = curPos.x - basePos.x;
		offset.y = curPos.y - basePos.y;

		parent->winSetPosition(pos.x, (pos.y - diffSize) + (offset.y - lastOffset.y));

		lastOffset.x = offset.x;
		lastOffset.y = offset.y;

		win->winGetSize(&size.x, &size.y);
 		win->winSetSize(size.x, size.y + diffSize);

		GadgetStaticTextSetText(win, descrip);

		if (UAHud_on())
			UAHud_placePopup(parent, prevWindow);
	}
	m_buildToolTipLayout->hide(FALSE);
}

// ------------------------------------------------------------------------------------------------
// ------------------------------------------------------------------------------------------------
void ControlBar::hideBuildTooltipLayout()
{
	if(theAnimateWindowManager && theAnimateWindowManager->isReversed())
		return;
	if(useAnimation && theAnimateWindowManager && TheGlobalData->m_animateWindows)
		theAnimateWindowManager->reverseAnimateWindow();
	else
		deleteBuildTooltipLayout();

}

void ControlBar::deleteBuildTooltipLayout()
{
	m_showBuildToolTipLayout = FALSE;
	prevWindow= nullptr;
	m_buildToolTipLayout->hide(TRUE);
//	if(!m_buildToolTipLayout)
//		return;
//
//	m_buildToolTipLayout->destroyWindows();
//	deleteInstance(m_buildToolTipLayout);
//	m_buildToolTipLayout = nullptr;

	delete theAnimateWindowManager;
	theAnimateWindowManager = nullptr;

}

//-------------------------------------------------------------------------------------------------
Bool ControlBar::uaHintArea( IRegion2D *area ) const
{
	GameWindow *win = m_buildToolTipLayout && !m_buildToolTipLayout->isHidden() ? m_buildToolTipLayout->getFirstWindow() : nullptr;
	if (!win)
		return FALSE;
	Int w = 0, h = 0;
	win->winGetScreenPosition(&area->lo.x, &area->lo.y);
	win->winGetSize(&w, &h);
	area->hi.x = area->lo.x + w;
	area->hi.y = area->lo.y + h;
	return TRUE;
}
