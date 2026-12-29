// UA build: the page of settings by categories, drawn by code over the stock options screen (with the mod only).
// The page only holds the choices; OptionsMenu.cpp reads and applies them.
#pragma once

#include "Lib/BaseType.h"
#include "Common/UnicodeString.h"

class GameWindow;

/// the page waits for a key to choose and takes this one; from WindowXlat, before anything else sees it
Bool UAOptionsPage_key( Int key, Bool down );

struct UAOptionsValues
{
	enum { LOOKS = 20 };
	Int detail, antiAlias, resolution, frameLimit, brightness, grass;
	Int master, music, effects, voices;
	Int wasd, scroll, pauseKey, signalKey;
	Int language;		///< place in the list of UALang_listed
	Int voice;			///< 0 Ukrainian, 1 English
	Int look[LOOKS];	///< by UALOOK_*
	Int vsync, cursorInside, soundInBackground, edgeScroll, alternateMouse, rightScroll, retaliation, doubleClick, moneyPerMinute, keepReplays, hints, platoons, counter, barsHurt, hitNumbers, killLog, blood;
	Int hudSize;			///< percent
	Int lean;				///< percent, how far the picture floats towards an order
	Int breath;				///< percent, how much the camera floats by itself
	Int ownOutline;			///< percent, the line round the own troops
	Int quickCast;			///< abilities by key without the confirming click
	Int panelSet;			///< UAPanelSet
	Int panelOwn[14];		///< the own set, UAPANEL_PLACES
	Int groupKeys[9];		///< KEY_ codes of the groups 1 to 9
	Int talk, talkVolume, talkMic;	///< the voice between friends; place of the microphone in UATalk_microphones
	enum { ACTIONS = 2 };	///< UAACTION_COUNT
	Int actionKeys[ACTIONS];	///< by UAActionKey; KEY_NONE = none
};

struct UAOptionsSetup
{
	const UnicodeString *resolutions;
	Int resolutionCount;
	Int scrollMin, scrollMax;
	Bool inMatch;			///< details and resolution cannot be changed
	Bool canSwitchVSync;
	UnicodeString version;
};

/// what the page asks OptionsMenu.cpp to do; after apply and cancel the screen is gone
struct UAOptionsActions
{
	void (*apply)( const UAOptionsValues &v );
	void (*cancel)();
	void (*defaults)( UAOptionsValues &v );
};

/// "parent" is the whole screen of the options; its other children are hidden
void UAOptionsPage_open( GameWindow *parent, const UAOptionsValues &values, const UAOptionsSetup &setup, const UAOptionsActions &actions );

/// the names of the pause key in the order of UAOptionsValues::pauseKey
extern const char *const UA_PAUSE_KEYS[];
extern const Int UA_PAUSE_KEY_COUNT;
