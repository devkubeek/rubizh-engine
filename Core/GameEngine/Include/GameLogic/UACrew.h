// UA build, Rubizh map: machines without a crew. The sniper of Ukraine kills the driver: the machine stays whole, stands empty and belongs to
// nobody. Whoever seats a soldier in it first owns it, the enemy too. Tanks (400 health and more) lose their crew only at the second
// shot within UACREW_AGAIN. If soldiers ride inside, one of them dies at the wheel and the machine keeps its side. Builders, robots,
// superweapons on wheels and all that flies cannot lose their crew.
// Bots send a soldier to an empty machine near them, look for the sniper, and drive light machines out of her reach.
// The empty state itself is the one of the stock game (DISABLED_UNMANNED), so it is saved; the first hits on heavy machines are not.
#pragma once

#include "Lib/BaseType.h"

#include <vector>

class Object;
class Player;

const UnsignedInt UACREW_AGAIN = 45 * LOGICFRAMES_PER_SECOND;			///< so long the crew of a heavy machine stays wounded

// ---- game logic, the same on every computer
void UACrew_logicUpdate();
Bool UACrew_shot( Object *machine, Object *shooter );			///< a shot at the driver has come; TRUE = the machine is empty now
void UACrew_taken( Object *machine, Object *man );				///< he has just got in; he is gone after this

// ---- questions, they change nothing
Bool UACrew_on();
Bool UACrew_canLose( const Object *machine );							///< a shot at the driver makes sense
Bool UACrew_empty( const Object *machine );
Bool UACrew_busy( ObjectID man );													///< a soldier of a bot who runs to a machine, or a machine that flees: the bot gives him nothing else to do
Int UACrew_wounded( const Object *machine );								///< frames until the crew of a heavy machine is well again, 0 = it is well

// ---- drawing only: what the player at this computer may know
struct UACrewSign { ObjectID id; Coord3D at; UnsignedInt colour; };		///< colour: white, or his own when one of his men is on the way
const std::vector<UACrewSign>& UACrew_signs();
void UACrew_draw();																				///< the steering wheel above empty machines, and the sign of the scouts above their target
