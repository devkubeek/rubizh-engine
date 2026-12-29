// UA build: the docks of the bases get new crates by parachute. RefillSeconds and RefillPart of SupplyWarehouseDockUpdate say when and how much.
// The moment follows from the number of the frame alone, so it is the same for every dock, both sides and every computer.
#pragma once

#include "Lib/BaseType.h"

class Object;

void UASupplyDrop_logicUpdate();
/// frames until the first crates of the next drop are on the ground, 0 = this dock gets none
UnsignedInt UASupplyDrop_left( const Object *dock );
/// boxes that everybody knows to be there at least: the drop is announced to all. 0 = none is known
Int UASupplyDrop_known( const Object *dock );
/// the falling crates, drawing only, once a picture
void UASupplyDrop_draw();
void UASupplyDrop_reset();
