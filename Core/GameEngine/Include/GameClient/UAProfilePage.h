#pragma once

// UA build: "Edit the profile" of the main screen: his soldier, the hangar and the figures of his record. The hangar stands behind it
// and shows every change at once. It is no window of its own: UAFront.cpp draws it and gives it the mouse and the keys.

#include "Lib/BaseType.h"

void UAProfilePage_open( Int tab = 0 );				///< 0 soldier, 1 hangar, 2 figures
void UAProfilePage_close();
Bool UAProfilePage_isOpen();
void UAProfilePage_draw();
Bool UAProfilePage_press();									///< the left button went up. TRUE: it was for the page
Bool UAProfilePage_key( UnsignedByte key, Bool down );		///< Escape
