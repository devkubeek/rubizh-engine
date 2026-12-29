// UA build: the shepherd dog beside the command table. A live model, UA_Dog.w3d, whose skin and tufts of hair are bent by UA_Dog.bin;
// both are made by tools/armory/table/dogmodel.py and dogvest.py. Metres, he looks to -y, his feet are at 0.
#pragma once

#include "Lib/BaseType.h"

class RenderObjClass;

const Real UADOG_TALL = 0.98f;
/// a new model, or null when its files are not in the game
RenderObjClass *uaDogMake();
/// he sits as in this second of his film, which goes round and round
void uaDogMove( RenderObjClass *dog, Real seconds );
/// forgets his film
void uaDogRelease();
