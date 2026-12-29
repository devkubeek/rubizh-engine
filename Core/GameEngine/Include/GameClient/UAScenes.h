#pragma once

// UA build: the living pictures behind the menus. A scene is a few pictures at different distances (sky, smoke, far land,
// soldiers, grass). The camera stands still, whatever the pointer does: smoke, fire, light, wind and people are what moves.
// Everything runs by the clock on the wall and touches nothing of the match.
//
// To swap a scene, give the mod other pictures under the same names, or change its table in UAScenes.cpp.

#include "Lib/BaseType.h"
#include "GameClient/Color.h"
#include "Common/UnicodeString.h"
#include "GameClient/UAFront.h"

enum UASceneKind
{
	UASCENE_DAWN,			///< the main screen: field at sunrise
	UASCENE_BUNKER,		///< game with friends: map table under a lamp
	UASCENE_FRONT,		///< load screen: West against East
	UASCENE_COUNT
};

/// TRUE: the mod has the pictures of that scene
Bool UAScene_has( UASceneKind scene );

/// over the whole display. light: 0..1, for the load screen the part that is done, else 1. FALSE: no pictures, nothing drawn
Bool UAScene_draw( UASceneKind scene, Real light = 1.0f );

/// A column of smoke that really rises (tools/front/art/column.py). (x, y): its foot on the screen, height in pixels, lean: how far
/// the wind carries its top, in heights, below 0 to the left; phase tells several columns apart. FALSE: the mod has no such pictures
Bool UAScene_smoke( Real x, Real y, Real height, Real lean, Real phase, Real t, Color color );

/// a dark veil, denser to the left (or right), so that texts can be read. strength 0..1, width as part of the display
void UAScene_veil( Real strength, Real width, Bool fromRight = FALSE );

/// "UACalmMenu" of Options.ini: the scenes stand still
Bool UAScene_calm();
void UAScene_setCalm( Bool calm );

// ------------------------------------------------------------------------------------------------
// Drawing for our screens in the units of their design, 1280 x 720 in the middle of the display
namespace uakit
{
	enum FontKind { BODY, STRONG, TITLE };
	enum { INK = 0x17140a, TEXT = 0xefece2, MUTED = 0xb9c0ab, AMBER = 0xf2b53a, BRIGHT = 0xffc65a, RED = 0xe0604e };

	Real scale();
	Int left();
	Int top();
	Int px( Real v );
	Color rgb( Int hex, Int alpha = 255 );

	/// one line of text in a box; align -1 left, 0 middle, 1 right. Returns its width in units. key: any name that is used once
	Real text( const char *key, const UnicodeString& string, FontKind kind, Real size, Real x, Real y, Real w, Real h, Int align, Color color, Bool shadow = FALSE );
	/// The one golden button of a page: capitals, as large as they fit. Everywhere in the same place, UAPAGE_MAIN in UAFront.h; the
	/// dark buttons beside it are written like a sentence
	UnicodeString capitals( const UnicodeString& string );
	Real mainSize( const UnicodeString& string, Real w, Real h );
	void mainText( const char *key, const UnicodeString& string, Real x, Real y, Real w, Real h, Color color );
	void fill( Real x, Real y, Real w, Real h, Color color );
	void frame( Real x, Real y, Real w, Real h, Color color );

	// The metal of every thing that answers the pointer (tools/front/keys.py). on: 0..1 out of glow(); without its texture all of
	// it is drawn flat. Nothing in a menu has a line of one pixel round it.
	enum PlateKind { DARK, GOLD, SHUT };
	/// a button with its body. Returns how far it is pressed down, in units: the words on it go down with it
	Real plate( Real x, Real y, Real w, Real h, Real on, PlateKind kind = DARK, Int alpha = 255 );
	/// the worn rim of a tile, a picture, a field or a panel; it warms up under the pointer, the chosen one is of brass
	void edge( Real x, Real y, Real w, Real h, Real on = 0.0f, Bool chosen = FALSE, Int alpha = 255 );
	/// a dark ground with that rim
	void panel( Real x, Real y, Real w, Real h, Color color, Real on = 0.0f, Bool chosen = FALSE );
	/// the light of a row or a tab, over its ground: from the left, gone at the right; the chosen one has the amber mark too
	void rowLight( Real x, Real y, Real w, Real h, Real on, Bool chosen = FALSE );
	/// TRUE while the left button is held down on it
	Bool isPressed( Real x, Real y, Real w, Real h );

	/// The sign of an army: its flag of 3 to 2, tools/front/flags.py. army: the name of its template (FactionChina) or its name as a
	/// player reads it, in either language. 30 x 20 units, large 48 x 32; (x, y) is its corner. FALSE: not one of the eight, or no picture
	enum { FLAG_W = 30, FLAG_H = 20, FLAG_LARGE_W = 48, FLAG_LARGE_H = 32 };
	Bool flag( const AsciiString& army, Real x, Real y, Bool large = FALSE, Color color = 0xffffffff );
	Bool flag( const UnicodeString& army, Real x, Real y, Bool large = FALSE, Color color = 0xffffffff );
	/// the same flag in the interface of a match, whose size the player sets: in pixels, in the middle of the box, as large as fits
	Bool flagIn( const AsciiString& army, const IRegion2D& box, Color color = 0xffffffff );
	/// the top of a page: the bar with the entries, section is lit; inside: string is a page in this section and is named under the bar.
	/// In a match there is no bar, there it is the title
	void title( const UnicodeString& string, UAFrontEntry section, Bool inside = FALSE );
	/// TRUE while the pointer of the mouse is inside
	Bool isOver( Real x, Real y, Real w, Real h );
	/// 0..1, slides within about 0.12 s towards "on"; for soft light on buttons
	Real glow( const char *key, Bool on );
	/// the sound of a press that does something, or of one on a locked thing
	void click( Bool locked = FALSE );
	/// before the display strings go: when the last screen that used the kit is closed
	void release();
}
