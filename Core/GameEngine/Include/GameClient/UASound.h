// UA build: sounds of the things that are ours alone (pontoon, bridges, stages of a building, strikes, drones, shop, groups, chat, signals).
// Only for the ears: nothing of the match depends on them. Sounds that are older than the engine lack these events: then it plays the
// stock event named beside it, or stays silent. The events: tools/sounds/make_events3.py, all described in kb/sounds.md.
#pragma once

#include "Lib/BaseType.h"

class Object;
class Player;

void UASound_at( const char *name, const Coord3D& at, const char *stock = nullptr );		///< in the world; whoever has no sight there does not hear it
void UASound_ui( const char *name, const char *stock = nullptr );										///< for this computer
void UASound_mine( const Player *player, const char *name, const char *stock = nullptr );	///< for the computer of this player
void UASound_later( const char *name, const Coord3D& at, UnsignedInt frame );					///< in the world, at this frame of the match
void UASound_built( const Object *building, Real before, Real now );									///< a building goes up: percent before and after this frame
void UASound_logicUpdate();																													///< once per logic frame
