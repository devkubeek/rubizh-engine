// UA build: how long the orders of a match wait.
// Every computer runs a step only when it has the orders of everybody for it, so an order is given for a step some way ahead: the lead.
// It used to be one number for all, worked out from the way there AND back of the slowest player and a second long at the start.
// Now each player has a lead of his own, just long enough: the others tell him how early his steps come to them. One who has a long way
// or a computer that hangs for a moment waits a little longer for his own orders and nobody else does.
// The clocks of all run side by side: who is ahead of the others goes a little slower, or his steps would seem late without need.
#pragma once

#include "Lib/BaseType.h"

void UALead_reset( Int first );										///< a match begins; the first steps of it are empty for all
Int UALead_steps();													///< the own lead; 0 = the old common number is used (UA_LEAD_OFF=1)
void UALead_wanted( UnsignedInt frame );							///< the clock says it is time for this step
void UALead_arrived( Int slot, UnsignedInt frame );					///< all about this step has come from him
void UALead_sent( UnsignedInt frame );								///< own orders for this step are closed and leave
void UALead_done( UnsignedInt frame );								///< the step runs now
void UALead_update( UnsignedInt frame, Real part );					///< part: how much of the time of the next step is over
Real UALead_pull();													///< the next step takes this much longer (or shorter), 0.05 = 5 %
void UALead_hear( const unsigned char *note, UnsignedInt size, UnsignedInt sender );	///< from the thread of the network
void UALead_log( char *text, UnsignedInt size );					///< for the line [NET]
