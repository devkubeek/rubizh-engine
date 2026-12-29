// UA build, Rubizh map: fences and hay fly apart from explosions. The fences of the map are only drawn, the logic knows them from the map file;
// each has two halves that break one by one. Hay beside the roads (UA_Lane7, UA_Lane8) holds more. What is left is an ordinary object of the
// rules, UA_Ruin1L to UA_Ruin3X and UA_Ruin7, UA_Ruin8 (tools/tactics/ruins.py), so a saved game brings it along and the map is mended by it
// after loading. Without these rules nothing breaks. Behind what is gone nobody hides any more (UACover_broken).
// Game logic, the same on every computer: follows from the explosions, no random numbers. How much a thing has suffered is not saved.
// The one switch: UABREAK_ON. All other numbers: the top of UABreak.cpp.
#pragma once

#include "Lib/BaseType.h"

const Bool UABREAK_ON = TRUE;

/// a weapon goes off here (WeaponTemplate::dealDamageInternal)
void UABreak_blast( const Coord3D *at, Real radius, Real damage, Int damageType );
void UABreak_logicUpdate();
void UABreak_print();				///< self-test
