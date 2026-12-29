#pragma once

// UA build, Rubizh map: the video report of a strike. When a one-way drone of the player (or, for a dear target, of a friend) comes to its
// target, a small window shows the last two seconds from its camera, the lost signal, and then the last picture once more, disturbed, with the result.
// It is only a picture of this player: it reads the match and never changes it.
// UAReport.cpp chooses the drone, keeps the time and draws the window; the device draws the world for it (W3DDevice/GameClient/UAReportView.cpp).

#include "Lib/BaseType.h"
#include "Common/GameType.h"

class Object;
struct DamageInfoInput;

/// what the camera of the report sees at this moment
struct UAReportShot
{
	Bool world;						///< draw the world anew; FALSE: the last picture stands still, only the noise goes on
	Coord3D eye, look;
	Real roll;						///< radians
	Real wide;						///< tangent of half the angle of view, across
	Real bad;							///< 0..1 how bad the signal is: torn lines, noise
	Real snow;						///< 0..1 how much of the picture is lost in noise
	Coord3D target;				///< no tree may stand between it and the camera
	Real round;						///< how large the target is
	ObjectID own;					///< the drone itself is not in its picture
	Bool drone;						///< from the drone that strikes: more of a lens than the one that watches
};

typedef Bool (*UAReportDraw)( const IRegion2D& place );
extern UAReportDraw g_uaReportDraw;			///< set by the device: the last picture into this rectangle; FALSE: there is none

void UAReport_update();								///< every picture, from the bar
void UAReport_forget();								///< the match is over
Bool UAReport_size( Real *wide, Real *high );	///< of the window in units of the bar; FALSE: nothing to show
void UAReport_draw( const IRegion2D& r );
void UAReport_click( const IRegion2D& r, const ICoord2D& mouse );
Bool UAReport_place( IRegion2D *out );				///< for the device: the window on the screen, set by the bar
void UAReport_setPlace( const IRegion2D& r );
Bool UAReport_ground( Coord3D *middle );			///< for the device: a report comes, the land round this place will be seen
Bool UAReport_shot( UAReportShot *shot );			///< for the device: FALSE = nothing to draw

void UAReport_hit( const Object *victim, const Object *damager, const DamageInfoInput& in, Real lost, Bool dead );
void UAReport_jammed( const Object *flier );
