// UA build, Rubizh map: the flag of the side that holds a trench, West or East (UAFlags.cpp).
// Only for the picture: it reads UATrench.h, nothing in the game knows about it.
#pragma once

class CameraClass;

/// after the models: it leaves depth, so light and shadows of the picture fall on it too
void UAFlags_draw( CameraClass &camera );
void UAFlags_release();
