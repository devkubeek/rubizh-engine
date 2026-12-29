// UA build, Rubizh map: the buttons of the tactics (UATactics.h). HOLD and CAREFUL work at once. ASSAULT waits for a click on the enemy; the picture
// on the ground shows who goes where, and a drag from the enemy to one side takes the way round on that side.
// Drawing and the mouse of this player only; the order itself goes over the network.
#pragma once

#include <vector>

#include "Lib/BaseType.h"
#include "Common/GameType.h"

struct UABorderLine;

Int UATacticsAim_men();																	///< of the selection, who can be led
Int UATacticsAim_now();																	///< UATactic of all of them, NONE = they differ or there are none
void UATacticsAim_order( Int kind, ObjectID target = INVALID_ID, const Coord3D *at = nullptr, Int side = 0 );

void UATacticsAim_press( const ICoord2D& mouse );
Bool UATacticsAim_release( const ICoord2D& mouse );			///< TRUE = the order is given
void UATacticsAim_drop();
void UATacticsAim_lines( std::vector<UABorderLine>& lines );
void UATacticsAim_words( UnicodeString *words );
