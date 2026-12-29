#pragma once

// UA build: one machine of an army on a small field of its own, in a chosen weather. The screen "Armies" (UAArmory.cpp) says what
// stands there, the device draws it (W3DDevice/GameClient/UADiorama.cpp). It belongs to the menu and knows nothing of a match.

#include "Lib/BaseType.h"

class ThingTemplate;

enum UADioramaWeather
{
	UADIO_DAY,
	UADIO_EVENING,
	UADIO_NIGHT,
	UADIO_RAIN,
	UADIO_FOG,
	UADIO_COUNT
};

/// a machine of a friend, parked in the hall beside the own one
struct UADioramaGuest
{
	const ThingTemplate *thing = nullptr;		///< null = nobody
	const char *model = nullptr;				///< as in UADiorama
	Int color = 0;
	Bool flies = FALSE;						///< an aircraft: it stands on its wheels, deeper in the hall
};
enum { UADIO_GUESTS = 2 };

/// a soldier at the command table of the main screen
struct UADioramaMan
{
	const ThingTemplate *thing = nullptr;		///< null = nobody
	const char *model = nullptr;				///< as in UADiorama
	Int color = 0;
	Int pose = 0;								///< UAPOSE_TABLE and so on; one that is not made for him shows him with his weapon in his hands
	Int gear = 0;								///< UAWEAR_GLASSES and so on
	Bool comes = FALSE;					///< a friend who has just joined: he walks up to the table
};
enum { UADIO_MEN = 3 };						///< the first stands in the middle, the second at his right hand (at the left for us), the third at the other side
enum { UAPOSE_TABLE, UAPOSE_FREE, UAPOSE_BACK, UAPOSE_ARMED, UAPOSE_COUNT };		///< leans on the table, hands behind his back, weapon on his back, weapon in his hands
/// what stands about the table, chosen by the player; bits, they are kept in a file
enum { UATHING_DOG = 2, UATHING_THERMOS = 8, UATHING_CASES = 16, UATHING_DRONE = 32 };

/// every field has a value from the start: a page that forgets a new one shows nothing there, and nothing is read from chance
struct UADiorama
{
	const ThingTemplate *thing = nullptr;		///< null: nothing is shown and everything is given back
	UADioramaWeather weather = UADIO_DAY;
	Real yaw = 0.0f, pitch = 0.0f;				///< radians: the machine turns, the camera goes up
	Real bank = 0.0f;				///< radians: how far a flat wing leans in the sky, so that its shape is seen
	Real zoom = 1.0f;						///< 1 = the whole machine
	Int color = 0;						///< of the army, 0xAARRGGBB
	Bool flies = FALSE, house = FALSE;				///< what flies is shown high in the sky
	const char *model = nullptr, *animation = nullptr;	///< the map gives this thing another body than the rules; null = as in the rules
	Bool calm = FALSE;						///< nothing sways
	Bool wheels = FALSE;					///< an aircraft stands on its wheels in the hall; flies is FALSE then
	Int look = 0;						///< 0 = as it leaves the factory, more = as it looks once bought better, see g_uaDioramaLooks
	Bool drone = FALSE;						///< its lamps come only from its model
	const ThingTemplate *man = nullptr;		///< a soldier: the same as thing = he stands alone in the hall, else he leans at that machine. null = nobody
	const char *manModel = nullptr, *manAnimation = nullptr;
	const ThingTemplate *behind = nullptr;	///< a machine parked behind the soldier who stands alone; null = none
	const char *behindModel = nullptr;
	Bool manNear = FALSE;					///< the camera is with him and not with the machine; zoom: 1 = all of him, more = his face
	Int gear = 0;						///< what the soldier wears besides, UAWEAR_GLASSES and so on
	UADioramaGuest guests[UADIO_GUESTS];	///< only on the main screen: they roll in when they come
	Bool table = FALSE;					///< the command table in the hangar: thing is parked behind it in the half dark, men stand round it
	UADioramaMan men[UADIO_MEN];
	Int things = 0;						///< UATHING_THERMOS and so on
	Color ground = 0, groundHigh = 0;		///< a tile: the colours it lies on, below and above
};

/// over the whole display, below what is drawn later. FALSE: there is no model
typedef Bool (*UADioramaDraw)( const UADiorama& what );
const Int UADIORAMA_DARK = 0x0a0c09;		///< what stands there until the hall is ready
extern UADioramaDraw g_uaDioramaDraw;		///< set by the device, null without one

/// where the name of a friend goes, over his machine, in points of the display; FALSE: it is not there yet
typedef Bool (*UADioramaGuestAt)( Int guest, Int& x, Int& y );
extern UADioramaGuestAt g_uaDioramaGuestAt;
/// the same for a soldier at the table: the middle over his helmet
extern UADioramaGuestAt g_uaDioramaManAt;
/// TRUE: there are pictures of the table in the game
typedef Bool (*UADioramaTable)();
extern UADioramaTable g_uaDioramaTable;

/// the detailed models this machine has, the plain one first; returns how many, at most UADIO_LOOKS
enum { UADIO_LOOKS = 4 };
typedef Int (*UADioramaLooks)( const ThingTemplate *thing, AsciiString models[UADIO_LOOKS] );
extern UADioramaLooks g_uaDioramaLooks;

/// things a detailed soldier can put on; each is a model of its own on his bones. Glasses and goggles both cover the eyes
enum { UAWEAR_GLASSES = 1, UAWEAR_GOGGLES = 2, UAWEAR_NIGHT = 4, UAWEAR_HELMET = 8 };
/// what there is for this soldier while he wears that; model: the body of the map, null = as in the rules
typedef Int (*UADioramaGear)( const ThingTemplate *man, const char *model, Int worn );
extern UADioramaGear g_uaDioramaGear;

/// the same machine small and still in a rectangle of the display, over what is drawn already; tile: 0..3, each with a colour of its own
typedef void (*UADioramaTile)( const UADiorama& what, Int tile, Int x, Int y, Int w, Int h );
extern UADioramaTile g_uaDioramaTile;
