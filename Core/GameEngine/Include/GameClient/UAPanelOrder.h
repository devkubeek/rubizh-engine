// UA build: one order for the buttons of all eight armies. The rules of each army list their buildings and machines in another order; here every
// role has its own cell, so energy, barracks or air defence stand in the same place and under the same key whichever army is played.
// Only where a button is drawn: neither the rules nor the match know about it.
// Cells count by columns: 0 is the upper one of the first column, 1 the lower one, 2 the upper one of the second and so on up to 13.
#pragma once

#include "Common/GameType.h"

class ThingTemplate;

enum UAPanelGroup { UAGROUP_NONE, UAGROUP_ECONOMY, UAGROUP_WORKS, UAGROUP_DEFENCE, UAGROUP_SPECIAL };

enum UABuildCell
{
	UABUILD_POWER, UABUILD_SUPPLY, UABUILD_INCOME, UABUILD_ORDER,		///< the last one is for orders of the builder, clearing mines
	UABUILD_BARRACKS, UABUILD_AIRFIELD, UABUILD_FACTORY, UABUILD_SECOND,	///< the last one: second works of an army (drones, missiles, hospital)
	UABUILD_GUN, UABUILD_TRENCH, UABUILD_AIR_DEFENCE, UABUILD_SCIENCE,
	UABUILD_SUPERWEAPON, UABUILD_HEADQUARTERS
};

struct UAPanelHome
{
	Int cell;		///< -1 = nobody told, any free one
	Bool late;		///< takes its cell only if nobody else has it for a home
};

UAPanelHome UAPanelOrder_building( const ThingTemplate *t );		///< on the panel of a builder
UAPanelHome UAPanelOrder_unit( const ThingTemplate *t );				///< in barracks, vehicle works and airfields
UAPanelGroup UAPanelOrder_group( const ThingTemplate *building );
