// UA build: our own in-game interface (minimap, defence button, unit block, money, shop), see UAHud.cpp.
// It works only with a mod that has the pictures of tools/front/hud.py (UA_HLeft and so on); without it the stock control bar stays.
#pragma once

#include "Lib/BaseType.h"
#include "GameClient/Color.h"
#include "Common/UnicodeString.h"

#include <vector>

class CommandButton;
class GameWindow;
class Image;
class Object;
class SpecialPowerTemplate;

Bool UAHud_on();
enum { UAHUD_SIZE_MIN = 75, UAHUD_SIZE_MAX = 125 };
class OptionPreferences;
Int UAHud_size();												///< the player's size of the bar in percent, 100 = as it comes
void UAHud_setSize( Int percent, OptionPreferences *pref );	///< moves the bar at once; pref = nullptr: only a look at it
Real UAHud_barScale();							///< screen pixels per unit of the bar: 0.8 at 1920x1080
Real UAHud_letters( Real px );						///< screen pixels for a letter of px units of the bar
Real UAHud_scale();									///< the same for what stands over the field: 0.88 at 1920x1080
/// The ground of every hint in a match: painted steel with cut corners and a soft shadow. r: the whole hint in pixels; head: height of
/// the coloured head, 0 = none (usual: 36 units of the bar); paint: its colour. Texts begin 12 units inside the edge
void UAHud_hintPlate( const IRegion2D& r, Int head, Color paint );
void UAHud_nextHints();														///< once a picture, before the group tiles
Bool UAHud_underHint( const IRegion2D& r );				///< a hint of the last picture lies over it: a tile there is not drawn, or its end sticks out
Color UAHud_hintPaint( Int side );				///< 1 West, 2 East, 0 = steel, for all that has no side

/// words about a thing on the map, beside the pointer; TheMouse says when
struct UAThingTip
{
	UnicodeString name, owner, words;
	Int side = 0;							///< 1 West, 2 East, 0 = nobody's
	Color colour = 0;					///< of the owner where there are no sides, 0 = none
	std::vector<const class ThingTemplate *> answers;		///< what beats it
};
void UAHud_setThingTip( const UAThingTip& tip );
void UAHud_drawThingTip( const ICoord2D& mouse );
/// the word that says what a click does, on a small plate to the right of the cursor
void UAHud_drawCursorWord( const ICoord2D& mouse, const wchar_t *word );
/// a click did nothing: the reason stands under the pointer for a moment
void UAHud_refused( const wchar_t *why );
void UAHud_plate( const char *name, const IRegion2D& r );	///< metal of any size: UA_HPanel, UA_HKey, UA_HGold, UA_HRed, UA_HTile and their Hi, On, Off
void UAHud_forget();								///< the control bar windows are about to be made anew
void UAHud_reset();									///< a game ended
void UAHud_update();
void UAHud_drawBack();
void UAHud_drawFront();
void UAHud_drawLabels();

/// Rubizh map: the blue (West) or red (East) version of a picture: <name>_W, <name>_E. The side is that of the object,
/// or of the player at the screen. <name>_UA is the picture of the Ukrainian army. The picture itself when there is no such version.
const Image *UAHud_sideImage( const Image *image, const Object *owner = nullptr );
Int UAHud_side( const class Player *p );				///< Rubizh map: 1 = West, 2 = East, 0 = no sides here
Bool UAHud_fixedCamera();							///< Rubizh map: the camera cannot be turned, zoom only
Int UAHud_sideOfObject( const Object *obj );		///< the same for the owner of an object, creeps too
Bool UAHud_isElite( const Object *obj );				///< the black guard of the airfield
void UAHud_hint( const IRegion2D& r, const UnicodeString& t, Color paint = 0 );	///< name to show when the mouse is over this place
void UAHud_worldClick( const ICoord2D& mouse );			///< a click on the map: the airfield shows its prizes
void UAHud_drawPower( GameWindow *window );
void UAHud_drawPortrait( GameWindow *window );
Bool UAHud_drawLiving( GameWindow *window, const IRegion2D& place );	///< the living portrait instead of the picture of what is selected; FALSE: this window or this thing keeps its picture
void UAHud_panelDraw( GameWindow *window, class WinInstanceData *instData );
void UAHud_placePopup( GameWindow *popup, GameWindow *button );
void UAHud_tip( GameWindow *popup, GameWindow *button, const UnicodeString& name, const UnicodeString& cost, const UnicodeString& words, const UnicodeString& need, const std::vector<struct UATipRow>& rows );	///< need = why it cannot be had now
const Image *UAHud_square( const Image *image, Int w, Int h );		///< the middle of a wide picture for a square place
void UAHud_shortcutPlace( GameWindow *plate, GameWindow *button );	///< a power of the side column: its plate and the picture in it
void UAHud_shortcutColumn( GameWindow *column, GameWindow *lowest );	///< keeps the column above the plate at the lower right
void UAHud_shortcutDraw( GameWindow *window, class WinInstanceData *instData );
Real UAHud_cornerCut( GameWindow *window );		///< pixels a button loses at each corner to fit its frame
void UAHud_squareWindow( GameWindow *window, const Image *image );
Bool UAHud_place( const struct UAHudRect& r, IRegion2D *out );	///< a rectangle of the plan 1920 x 1080 on the screen
Bool UAHud_topBar( Int cx );				///< draws the plate of the match bar at the top
void UAHud_topRect( const struct UAHudRect& r, IRegion2D *out );

// for the guide (UAGuide.cpp): where a thing of the interface is now, in pixels; FALSE = it is not there
enum UAHudSpot { UASPOT_RADAR, UASPOT_GLYPH, UASPOT_POWER, UASPOT_MONEY, UASPOT_STAR, UASPOT_WORKER, UASPOT_SHOP, UASPOT_STAFF };
Bool UAHud_spot( UAHudSpot what, IRegion2D *out );
Bool UAHud_buildSpot( const class ThingTemplate *building, IRegion2D *out );	///< the button that builds it, when a builder is selected
Bool UAHud_glyphReady();
Int UAHud_rightFree();								///< down to here nothing of the bar stands at the right edge, in pixels
Bool UAHud_sidePanel();								///< the shop or the staff is open on the right
Int UAHud_topEnd();										///< lower edge of all that the match bar draws at the top
Int UAHud_rightTop();									///< upper edge of the plate at the lower right corner

// the staff, help between friends (UACoalition.h)
Bool UAHud_staffMouse( Int msg, const ICoord2D& mouse );	///< a mouse event that no window took; TRUE = used
Bool UAHud_staffEscape();							///< TRUE = a place was being chosen, now it is not
Bool UAHud_panelKey( UnsignedByte key, UnsignedByte state, Bool repeat );	///< a key of the buttons of the selection, by their place (UASettings_panelKey); TRUE = used
Bool UAHud_sideKey( UnsignedByte key, UnsignedByte state );	///< shop, level, friends, defence, night, tablet, beacon, Alt + digit = a strike; TRUE = used
Bool UAHud_workerKey( UnsignedByte key, UnsignedByte state );	///< the player's key for the next idle builder (UASettings.h); TRUE = used
Bool UAHud_staffKey();									///< J: agrees to the strike of a friend; FALSE = nobody asks
void UAHud_staffHelp( const class Player *whom );	///< opens the panel "Friends" with this friend chosen
void UAHud_plateWide( const char *name, const IRegion2D& r );	///< the same metal wider than its picture
void UAHud_staffShow( Bool open );			///< self-test
Bool UAHud_aimsOrder();									///< the player looks for a place for the order of his army, see UAOrders.h
Bool UAHud_aimsPontoon();								///< the player looks for a place on the river
void UAHud_aimDig();										///< the button "Dig in", see UADigAim.h
Bool UAHud_aimsDig();
void UAHud_aimAssault();								///< the button "Assault", see UATacticsAim.h
Bool UAHud_aimsAssault();
Int UAHud_aimPlaces( Coord3D out[], Int most, Int *chosen );	///< the places that a card may be sent to while it is aimed, chosen = the one that a click takes
Int UAHud_armour( const class Object *obj );				///< what its armour with the effects of the moment stops of a hit, in percent, without the net of the shop
Bool UAHud_aims();											///< a click on the map now chooses a place or a target for a good of the shop, a card, a mark
Bool UAHud_aimRefused();								///< what the player aims would do nothing there: the circle is red and a few words beside it say why
Real UAHud_aimCircle( Coord3D *at );			///< the circle under the mouse for a good of the shop, 0 = none
void UAHud_escortOrder( Int kind, Bool all );	///< a drone of UAEscort.h for the selected machines, or for all of the first one's type
void UAHud_shopShow( Bool open );	///< self-test
void UAHud_levelsShow( Bool open );								///< self-test: the window where a card is chosen

/// the object that carries out a "from shortcut" power: shop goods come from the player's shop
Object *UAShortcut_findObject( const CommandButton *command );

/// price of a shop power, 0 for all others (OCLSpecialPower.cpp takes the money)
UnsignedInt UAShop_powerCost( const SpecialPowerTemplate *power );
