// UA build: a bot stands in for a player who is away. See UATakeover.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/UAOtaman.h"
#include "GameLogic/UATakeover.h"
#include "GameLogic/VictoryConditions.h"
#include "GameNetwork/UAReturn.h"

namespace
{
	Bool s_away[MAX_PLAYER_COUNT] = {}, s_left[MAX_PLAYER_COUNT] = {};
	const UnsignedInt BEGINS_AFTER = 5 * LOGICFRAMES_PER_SECOND;	// more than any computer can be ahead of another
	UnsignedInt s_due[MAX_PLAYER_COUNT] = {};
	Int s_hostedBy[MAX_PLAYER_COUNT];				///< whose computer brings the orders of a returned player, -1 = his own connection

	void tell( Player *player, const wchar_t *ukrainian, const wchar_t *english )
	{
		const Int i = player->getPlayerIndex();
		fprintf(stderr, "[UA_TAKEOVER] player %d %s, frame %u\n", i, s_left[i] ? "has left, a bot leads" : s_away[i] ? "away, a bot leads" : "is back", TheGameLogic->getFrame());
		fflush(stderr);
		if (TheInGameUI)
			TheInGameUI->message(UnicodeString(UA_T(ukrainian, english)), player->getPlayerDisplayName().str());
	}

	void append( GameMessage *to, GameMessageArgumentDataType type, const GameMessageArgumentType& a )
	{
		switch (type)
		{
			case ARGUMENTDATATYPE_INTEGER: to->appendIntegerArgument(a.integer); break;
			case ARGUMENTDATATYPE_REAL: to->appendRealArgument(a.real); break;
			case ARGUMENTDATATYPE_BOOLEAN: to->appendBooleanArgument(a.boolean); break;
			case ARGUMENTDATATYPE_OBJECTID: to->appendObjectIDArgument(a.objectID); break;
			case ARGUMENTDATATYPE_DRAWABLEID: to->appendDrawableIDArgument(a.drawableID); break;
			case ARGUMENTDATATYPE_TEAMID: to->appendTeamIDArgument(a.teamID); break;
			case ARGUMENTDATATYPE_LOCATION: to->appendLocationArgument(a.location); break;
			case ARGUMENTDATATYPE_PIXEL: to->appendPixelArgument(a.pixel); break;
			case ARGUMENTDATATYPE_PIXELREGION: to->appendPixelRegionArgument(a.pixelRegion); break;
			case ARGUMENTDATATYPE_TIMESTAMP: to->appendTimestampArgument(a.timestamp); break;
			case ARGUMENTDATATYPE_WIDECHAR: to->appendWideCharArgument(a.wChar); break;
			default: break;
		}
	}
}

void UATakeover_newGame()
{
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
	{
		s_away[i] = s_left[i] = FALSE;
		s_hostedBy[i] = -1;
		s_due[i] = 0;
	}
}

Bool UATakeover_leads( const Player *player )
{
	return player && player->getPlayerType() == PLAYER_COMPUTER && s_away[player->getPlayerIndex()];
}

Bool UATakeover_hosted( const Player *player )
{
	return player && s_hostedBy[player->getPlayerIndex()] >= 0;
}

static Bool canLead( Player *player )
{
	return player->getPlayerType() == PLAYER_HUMAN && UAHud_side(player) != 0 && UAOtaman::home(player)
		&& !(TheVictoryConditions && TheVictoryConditions->hasSinglePlayerBeenDefeated(player));
}

Bool UATakeover_soon( Player *player )
{
	if (!player || UATakeover_leads(player))
		return player != nullptr;
	if (!canLead(player))
		return FALSE;
	UnsignedInt& due = s_due[player->getPlayerIndex()];
	if (due == 0)
		due = TheGameLogic->getFrame() + BEGINS_AFTER;
	return TRUE;
}

void UATakeover_tick()
{
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
		if (s_due[i] != 0 && TheGameLogic->getFrame() >= s_due[i])
			UATakeover_begin(ThePlayerList->getNthPlayer(i), FALSE);
}

UnsignedInt UATakeover_due( Int player ) { return s_due[player]; }
void UATakeover_setDue( Int player, UnsignedInt frame ) { s_due[player] = frame; }

Bool UATakeover_begin( Player *player, Bool forGood )
{
	if (!player)
		return FALSE;
	const Int i = player->getPlayerIndex();
	s_due[i] = 0;
	if (UATakeover_leads(player))
	{
		if (forGood && !s_left[i])
		{
			s_left[i] = TRUE;
			UAReturn_away(player, TRUE);
		}
		return TRUE;
	}
	if (!canLead(player))
		return FALSE;

	player->setPlayerType(PLAYER_COMPUTER, TRUE);
	AIPlayer *ai = player->uaGetAI();
	ai->setAIDifficulty(DIFFICULTY_NORMAL);
	ai->setMaverickAI(TRUE);
	// The base as it stands becomes the list of buildings. Not the version of AISkirmishPlayer: that one lays out a whole new base.
	ai->AIPlayer::newMap();
	s_away[i] = TRUE;
	s_left[i] = forGood;
	s_hostedBy[i] = -1;
	if (forGood)
		tell(player, L"%ls \u0432\u0438\u0439\u0448\u043e\u0432 \u0437 \u0431\u043e\u044e. \u0410\u0440\u043c\u0456\u0454\u044e \u043a\u0435\u0440\u0443\u0454 \u0431\u043e\u0442", L"%ls has left the battle. A bot leads the army");
	else
		tell(player, L"%ls \u0431\u0435\u0437 \u0437\u0432\u02bc\u044f\u0437\u043a\u0443. \u0410\u0440\u043c\u0456\u0454\u044e \u043a\u0435\u0440\u0443\u0454 \u0431\u043e\u0442, \u043d\u0430 \u043f\u043e\u0432\u0435\u0440\u043d\u0435\u043d\u043d\u044f 5 \u0445\u0432\u0438\u043b\u0438\u043d", L"%ls has lost the connection. A bot leads the army, 5 minutes to return");
	UAReturn_away(player, forGood);
	return TRUE;
}

void UATakeover_hostGone( Player *host )
{
	for (Int i = 0; host && i < MAX_PLAYER_COUNT; ++i)
		if (s_hostedBy[i] == host->getPlayerIndex())
			UATakeover_begin(ThePlayerList->getNthPlayer(i), FALSE);
}

GameMessage *UATakeover_wrap( Int player, Int type )
{
	GameMessage *msg = newInstance(GameMessage)(GameMessage::MSG_UA_SEAT);
	msg->appendIntegerArgument(type);
	msg->appendIntegerArgument(player);
	return msg;
}

GameMessage *UATakeover_seat( const GameMessage *msg )
{
	if (msg->getArgumentCount() < 2 || msg->getArgumentDataType(0) != ARGUMENTDATATYPE_INTEGER || msg->getArgumentDataType(1) != ARGUMENTDATATYPE_INTEGER)
		return nullptr;
	const Int what = msg->getArgument(0)->integer, i = msg->getArgument(1)->integer;
	Player *player = i >= 0 && i < MAX_PLAYER_COUNT ? ThePlayerList->getNthPlayer(i) : nullptr;
	if (!player)
		return nullptr;
	switch (what)
	{
		case UATAKEOVER_BACK:
			if (!UATakeover_leads(player) || s_left[i])
				return nullptr;
			player->setPlayerType(PLAYER_HUMAN, FALSE);
			player->setCanBuildUnits(TRUE);
			s_away[i] = FALSE;
			s_hostedBy[i] = msg->getPlayerIndex();
			tell(player, L"%ls \u0437\u043d\u043e\u0432\u0443 \u0432 \u0431\u043e\u044e", L"%ls is back in the battle");
			UAReturn_seated(player);
			return nullptr;
		case UATAKEOVER_AWAY:
			if (s_hostedBy[i] == msg->getPlayerIndex())
				UATakeover_begin(player, FALSE);
			return nullptr;
		case UATAKEOVER_ORDER:
		{
			if (s_hostedBy[i] != msg->getPlayerIndex() || msg->getArgumentCount() < 3 || msg->getArgumentDataType(2) != ARGUMENTDATATYPE_INTEGER)
				return nullptr;
			const Int type = msg->getArgument(2)->integer;
			if (type <= GameMessage::MSG_BEGIN_NETWORK_MESSAGES || type >= GameMessage::MSG_BEGIN_DEBUG_NETWORK_MESSAGES || type == GameMessage::MSG_LOGIC_CRC || type == GameMessage::MSG_UA_SEAT)
				return nullptr;
			GameMessage *order = newInstance(GameMessage)((GameMessage::Type)type);
			order->friend_setPlayerIndex(i);
			for (Int a = 3; a < msg->getArgumentCount(); ++a)
				append(order, msg->getArgumentDataType(a), *msg->getArgument(a));
			return order;
		}
		default:
			return nullptr;
	}
}
