// UA build, Rubizh map: shots out of the dark. Who fires from a wood or from behind a hill stays unseen; the one who is hit learns
// only the direction, one of sixteen, never the place. The player sees it as an arc beside his unit and a line on the small map,
// his bots know the same and no more: they send a few machines that way or draw back.
#pragma once

#include "Common/GameType.h"

#include <vector>

struct DamageInfoInput;
class Object;
struct UABorderLine;

/// what a player knows of one hit
struct UAHitFrom
{
	ObjectID victim;
	Coord3D at;					///< the victim, at the last hit
	Int player, sector;			///< whose victim; see UAHitFrom_way
	UnsignedInt frame;			///< of the last hit
	UnsignedInt answered;		///< a bot has done something about it in this frame, 0 = not yet
};

// ---- game logic, the same on every computer
void UAHitFrom_hit( const Object *victim, const Object *damager, const DamageInfoInput& in );	///< it has lost health to him
void UAHitFrom_logicUpdate();											///< once per logic frame
Bool UAHitFrom_busy( ObjectID unit );									///< it looks for the shooter or draws back: no other orders for these seconds
const ICoord2D& UAHitFrom_way( Int sector );							///< a vector of length 1000

// ---- only the picture on this computer
const std::vector<UAHitFrom>& UAHitFrom_known();
Real UAHitFrom_strength( const UAHitFrom& hit );						///< 0..1, how visible the sign is now; 0 for those of others
void UAHitFrom_lines( std::vector<UABorderLine>& lines );
