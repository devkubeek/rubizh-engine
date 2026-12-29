// UA build: sounds of our own things (UASound.h).

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/Player.h"
#include "GameClient/UASound.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"

#include <vector>

namespace
{
	struct Later { const char *name; Coord3D at; UnsignedInt frame; };
	std::vector<Later> s_later;

	const char *known( const char *name, const char *stock )
	{
		if (!TheAudio)
			return nullptr;
		return TheAudio->findAudioEventInfo(AsciiString(name)) ? name : stock;
	}

	/// the picture of a building changes at about these parts of the work: slab, frame, walls, roof (tools/stages)
	struct Stage { Real percent; const char *name; };
	const Stage STAGES[] = { { 2.0f, "UA_StageSlab" }, { 28.0f, "UA_StageFrame" }, { 55.0f, "UA_StageWalls" }, { 80.0f, "UA_StageRoof" }, { 100.0f, "UA_StageDone" } };
}

void UASound_at( const char *name, const Coord3D& at, const char *stock )
{
	if (const char *which = known(name, stock))
	{
		AudioEventRTS event(AsciiString(which), &at);
		TheAudio->addAudioEvent(&event);
	}
}

void UASound_ui( const char *name, const char *stock )
{
	if (const char *which = known(name, stock))
	{
		AudioEventRTS event{AsciiString(which)};
		TheAudio->addAudioEvent(&event);
	}
}

void UASound_mine( const Player *player, const char *name, const char *stock )
{
	if (player && player->isLocalPlayer())
		UASound_ui(name, stock);
}

void UASound_later( const char *name, const Coord3D& at, UnsignedInt frame )
{
	s_later.push_back(Later{ name, at, frame });
}

void UASound_built( const Object *building, Real before, Real now )
{
	if (!building->isKindOf(KINDOF_STRUCTURE))
		return;
	for (const Stage& s : STAGES)
		if (before < s.percent && now >= s.percent)
			UASound_at(s.name, *building->getPosition());
}

void UASound_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0;
	if (frame != s_last + 1 && frame != s_last)		// another match or a loaded one
		s_later.clear();
	s_last = frame;
	for (size_t i = 0; i < s_later.size(); )
	{
		if (frame < s_later[i].frame)
		{
			++i;
			continue;
		}
		UASound_at(s_later[i].name, s_later[i].at);
		s_later.erase(s_later.begin() + i);
	}
}
