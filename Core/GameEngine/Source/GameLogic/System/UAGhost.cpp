// UA build: see UAGhost.h
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/UASound.h"
#include "GameLogic/UAGhost.h"

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/AI.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/JetAIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Squad.h"

namespace
{
	const char *const PANEL = "UA_PanelMiG29";
	const Int BOT_SPARE = 3000;						///< a bot refits only with this much left
	const Real PARKED = 6.0f;							///< this near to its place it stands

	Bool s_on = FALSE;
	const ThingTemplate *s_ghost = nullptr, *s_mig = nullptr;

	const CommandButton *buttonOf( const ThingTemplate *what )
	{
		for (const CommandButton *b = TheControlBar->getCommandButtons(); b; b = b->getNext())
			if (b->getCommandType() == GUI_COMMAND_UNIT_BUILD && b->getThingTemplate() && b->getThingTemplate()->isEquivalentTo(what))
				return b;
		return nullptr;
	}

	/// the panel of the MiG-29 is shared with other armies, so ours is a copy with one button more
	Bool makePanel()
	{
		if (TheControlBar->findCommandSet(PANEL))
			return TRUE;
		const CommandSet *old = TheControlBar->findCommandSet(s_mig->friend_getCommandSetString());
		const CommandButton *button = buttonOf(s_ghost);
		if (!old || !button)
			return FALSE;
		CommandSet *set = TheControlBar->uaNewCommandSet(PANEL);
		for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
			set->uaSetCommandButton(i, old->getCommandButton(i));
		set->uaSetCommandButton(0, button);
		return TRUE;
	}

	JetAIUpdate *jetOf( Object *obj )
	{
		static const NameKeyType key = TheNameKeyGenerator->nameToKey("JetAIUpdate");
		return (JetAIUpdate *)obj->findUpdateModule(key);
	}

	ParkingPlaceBehaviorInterface *parkingOf( const Object *airfield )
	{
		for (BehaviorModule **m = airfield ? airfield->getBehaviorModules() : nullptr; m && *m; ++m)
			if (ParkingPlaceBehaviorInterface *pp = (*m)->getParkingPlaceBehaviorInterface())
				return pp;
		return nullptr;
	}

	Bool stands( Object *jet, const Object *airfield, ParkingPlaceBehaviorInterface *pp )
	{
		const JetAIUpdate *ai = jetOf(jet);
		if (!ai || !pp || !ai->uaIsParkedAt(airfield) || ai->friend_isTakeoffOrLandingInProgress() || !pp->hasReservedSpace(jet->getID()))
			return FALSE;
		ParkingPlaceBehaviorInterface::PPInfo info;
		pp->calcPPInfo(jet->getID(), &info);
		const Real dx = info.parkingSpace.x - jet->getPosition()->x, dy = info.parkingSpace.y - jet->getPosition()->y;
		return dx * dx + dy * dy < PARKED * PARKED;
	}
}

void UAGhost_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	const Bool jumped = frame != s_last + 1;		// another match or a loaded one
	s_last = frame;
	const Bool rubizh = TheScriptEngine && ThePlayerList && TheScriptEngine->getCounter("RzA6Clock");
	if (!rubizh || jumped || !s_on)
	{
		s_ghost = rubizh ? TheThingFactory->findTemplate("UkGhostOFKyiv", FALSE) : nullptr;
		s_mig = rubizh ? TheThingFactory->findTemplate("UkJetMig29", FALSE) : nullptr;
		s_on = s_ghost && s_mig && TheControlBar && makePanel();
	}
	if (!s_on || (!jumped && frame % (LOGICFRAMES_PER_SECOND / 3) != 3))
		return;
	const Bool botsLook = frame % (5 * LOGICFRAMES_PER_SECOND) == 3;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!obj->isKindOf(KINDOF_AIRCRAFT) || obj->isEffectivelyDead() || !obj->getTemplate()->isEquivalentTo(s_mig))
			continue;
		if (obj->getCommandSetString().compare(PANEL) != 0)
		{
			obj->setCommandSetStringOverride(PANEL);
			if (obj->getDrawable() && obj->getDrawable()->isSelected())
				TheControlBar->markUIDirty();
		}
		Player *owner = obj->getControllingPlayer();
		ProductionUpdateInterface *pu = obj->getProductionUpdateInterface();
		if (botsLook && pu && owner && owner->getPlayerType() == PLAYER_COMPUTER && (Int)owner->getMoney()->countMoney() >= UAGHOST_PRICE + BOT_SPARE)
			pu->queueCreateUnit(s_ghost, pu->requestUniqueUnitID());		// it asks itself whether that is allowed
	}
}

Bool UAGhost_is( const ThingTemplate *what ) { return s_on && what && TheGameLogic->getFrame() > 0 && what->isEquivalentTo(s_ghost); }

Bool UAGhost_isPanel( const AsciiString& commandSet ) { return commandSet.compare(PANEL) == 0; }

Int UAGhost_cost( const ThingTemplate *what, const Player *player ) { return UAGhost_is(what) ? UAGHOST_PRICE : what->calcCostToBuild(player); }

Int UAGhost_frames( const ThingTemplate *what, const Player *player ) { return UAGhost_is(what) ? 10 * LOGICFRAMES_PER_SECOND : what->calcTimeToBuild(player); }

UAGhostState UAGhost_finish( Object *jet, const ThingTemplate *what )
{
	if (!UAGhost_is(what) || !jet->getTemplate()->isEquivalentTo(s_mig))
		return UAGHOST_NOT_MINE;
	Object *airfield = TheGameLogic->findObjectByID(jet->getProducerID());
	ParkingPlaceBehaviorInterface *pp = parkingOf(airfield);
	if (!stands(jet, airfield, pp))
		return UAGHOST_WAITS;

	ParkingPlaceBehaviorInterface::PPInfo info;
	pp->calcPPInfo(jet->getID(), &info);
	Player *owner = jet->getControllingPlayer();
	const Coord3D at = *jet->getPosition();
	const Real turned = jet->getOrientation();
	const Real health = jet->getBodyModule()->getHealth() / max(1.0f, jet->getBodyModule()->getMaxHealth());

	Object *ghost = TheThingFactory->newObject(what, jet->getTeam());
	ghost->setProducer(airfield);
	pp->uaPassSpace(jet->getID(), ghost->getID());
	TheAI->pathfinder()->removeObjectFromPathfindMap(jet);
	ghost->setPosition(&at);
	ghost->setOrientation(turned);
	TheAI->pathfinder()->addObjectToPathfindMap(ghost);
	owner->onUnitCreated(airfield, ghost);
	for (BehaviorModule **m = ghost->getBehaviorModules(); *m; ++m)
		if (CreateModuleInterface *create = (*m)->getCreate())
			create->onBuildComplete();
	ghost->getExperienceTracker()->setExperienceAndLevel(jet->getExperienceTracker()->getCurrentExperience(), FALSE);
	ghost->getBodyModule()->internalChangeHealth(ghost->getBodyModule()->getMaxHealth() * (health - 1.0f));
	if (AIUpdateInterface *ai = ghost->getAIUpdateInterface())
	{
		std::vector<Coord3D> path(1, info.parkingSpace);
		ai->aiFollowExitProductionPath(&path, airfield, CMD_FROM_AI);
	}
	for (Int i = 0; i < NUM_HOTKEY_SQUADS; ++i)
		if (Squad *squad = owner->getHotkeySquad(i))
			if (squad->isOnSquad(jet))
				squad->addObject(ghost);

	// what follows is seen on one computer only
	if (jet->getDrawable() && jet->getDrawable()->isSelected() && jet->isLocallyControlled())
	{
		GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP_NO_SOUND);
		msg->appendBooleanArgument(TheInGameUI->getSelectCount() <= 1);
		msg->appendObjectIDArgument(ghost->getID());
		TheInGameUI->selectDrawable(ghost->getDrawable());
	}
	if (owner->isLocalPlayer())
	{
		TheInGameUI->message(UnicodeString(UA_T(L"\u00ab\u041f\u0440\u0438\u0432\u0438\u0434 \u041a\u0438\u0454\u0432\u0430\u00bb \u0433\u043e\u0442\u043e\u0432\u0438\u0439", L"The Ghost of Kyiv is ready")));
		AudioEventRTS voice = *ghost->getTemplate()->getPerUnitSound("VoiceCreate");
		voice.setObjectID(ghost->getID());
		TheAudio->addAudioEvent(&voice);
	}
	if (UASelfTest_on())
		fprintf(stderr, "[GHOST] player %d, plane %d is now %d, frame %u, at %.1f %.1f, health %.0f, group kept %d\n", owner->getPlayerIndex(), (Int)jet->getID(), (Int)ghost->getID(),
			TheGameLogic->getFrame(), at.x, at.y, ghost->getBodyModule()->getHealth(), owner->getSquadNumberForObject(ghost));
	UASound_at("UA_RefitDone", at);
	TheGameLogic->destroyObject(jet);
	return UAGHOST_DONE;
}

UnicodeString UAGhost_words()
{
	return UnicodeString(UA_T(L"\u0426\u0435\u0439 \u041c\u0456\u0413-29 \u0441\u0442\u0430\u0454 \u00ab\u041f\u0440\u0438\u0432\u0438\u0434\u043e\u043c\u00bb \u043d\u0430 \u0441\u0432\u043e\u0454\u043c\u0443 \u0430\u0435\u0440\u043e\u0434\u0440\u043e\u043c\u0456: \u043d\u0435\u0432\u0438\u0434\u0438\u043c\u0438\u0439, \u043f\u043e\u043a\u0438 \u043d\u0435 \u0441\u0442\u0440\u0456\u043b\u044f\u0454, \u043c\u0456\u0446\u043d\u0456\u0448\u0438\u0439 \u0456 \u043c\u0430\u0454 \u0431\u0456\u043b\u044c\u0448\u0435 \u0440\u0430\u043a\u0435\u0442. \u041e\u0434\u0438\u043d \u043d\u0430 \u0433\u0440\u0430\u0432\u0446\u044f.",
		L"This MiG-29 becomes the Ghost on its airfield: unseen until it fires, more health and missiles. One per player."));
}
