#pragma once

// UA build: settings of the engine that the page of options reads and writes. Every "set" acts at once and puts the
// value into the preferences it is given; writing the file (pref.write()) stays with the page.
// The size of the picture is in UAScreen.h.

#include "Common/AsciiString.h"
#include "Common/UnicodeString.h"

class OptionPreferences;

enum
{
	UALIMIT_MIN = 30,
	UALIMIT_MAX = 240,
	UALIMIT_DEFAULT = 120,
	UALIMIT_NONE = 1000		///< any number above UALIMIT_MAX means the same
};

/// all of them from Options.ini, once at the start before the screen and the sound are opened
void UASettings_load();

/// "UAFrameLimit": pictures a second, 0 in the file is "no limit". The game itself keeps its 30 steps a second.
Int UASettings_frameLimit();
void UASettings_setFrameLimit( OptionPreferences &pref, Int fps );

/// "UAVSync": yes or no. Some drivers of Windows cannot switch it, and it is not switched during a match: grey the box then.
Bool UASettings_canSwitchVSync();
Bool UASettings_vsync();
void UASettings_setVSync( OptionPreferences &pref, Bool on );

/// "UAMasterVolume": 0 to 100 percent, over music, effects, voices, menu and films
Int UASettings_masterVolume();
void UASettings_setMasterVolume( OptionPreferences &pref, Int percent );

/// "UAGrassAmount": 0 to 100 percent of the tufts, seen within half a second
Int UASettings_grassAmount();
void UASettings_setGrassAmount( OptionPreferences &pref, Int percent );

/// "UALean": 0 to 100 percent, how far the picture floats towards the place of an order (UACamera.h), 0 = not at all
enum { UALEAN_DEFAULT = 50 };
Int UASettings_lean();
void UASettings_setLean( OptionPreferences &pref, Int percent );

/// "UABreath": 0 to 100 percent, how much the camera floats by itself in a match (UACamera.h), 0 = not at all
enum { UABREATH_DEFAULT = 50 };
Int UASettings_breath();
void UASettings_setBreath( OptionPreferences &pref, Int percent );

/// "UALanguage": uk, en, de and so on, the language of the texts (UALanguage in UALang.h)
Int UASettings_nextLanguage();
void UASettings_setNextLanguage( OptionPreferences &pref, Int language );
/// "VoiceLanguage": uk or en, at once, UALang_englishVoice(). Without a choice the voices follow the texts: Ukrainian or English.
void UASettings_setEnglishVoice( OptionPreferences &pref, Bool english );
/// texts and pictures follow the choice; TRUE = something changed and the windows must be made again. Not during a match.
Bool UASettings_applyLanguage();

/// "UAWasd": off, always or capslock. W A S D then move the camera in a match instead of giving orders.
enum UAWasdMode { UAWASD_OFF = 0, UAWASD_ALWAYS, UAWASD_CAPSLOCK };
UAWasdMode UASettings_wasd();
void UASettings_setWasd( OptionPreferences &pref, UAWasdMode mode );
/// for the keyboard: the key the game is to see. "state" is the KEY_STATE_ bits of the event.
UnsignedByte UASettings_mapKey( UnsignedByte key, UnsignedShort state );

/// "UAPauseKey": name of the second pause key without "KEY_", e.g. F9. Without it F9 or UAKeys.ini stays.
AsciiString UASettings_pauseKey();
/// FALSE if there is no key of that name
Bool UASettings_setPauseKey( OptionPreferences &pref, const char *name );
/// once, after the key map is read
void UASettings_applyPauseKey();

/// "UASignalKey": what opens the wheel of quick signals. The usual way is Y;
/// a chosen key (a KEY_ code) or the pressed mouse wheel takes its place. With the wheel chosen it no longer pulls the map.
enum { UASIGNALKEY_USUAL = 0, UASIGNALKEY_WHEEL = 0x100 };
Int UASettings_signalKey();
void UASettings_setSignalKey( OptionPreferences &pref, Int key );
/// for the page: "[", "Num 5", "mouse wheel"
UnicodeString UASettings_signalKeyName( Int key );
/// why this key cannot be the one, in the language of the game; null = it can
const WideChar *UASettings_signalKeyRefusal( Int key );

/// "UAGroupKeys": the keys of the groups 1 to 9 (UAUnits.h), names with commas. As they come: the digits.
enum { UAGROUPS = 9 };
Int UASettings_groupKey( Int group );
void UASettings_setGroupKeys( OptionPreferences &pref, const Int keys[UAGROUPS] );
Int UASettings_groupKeyUsual( Int group );
/// brief = for a narrow tile: "N5", "M4"
UnicodeString UASettings_groupKeyName( Int key, Bool brief );
/// why this key cannot be one of a group; null = it can
const WideChar *UASettings_groupKeyRefusal( Int key );

/// single orders with a key of the player's choice, one name in Options.ini each ("UAWorkerKey").
/// One more: a line here, one in s_actions (UASettings.cpp), a row in UAOptionsPage.cpp and somebody who asks for the key.
enum UAActionKey { UAACTION_WORKER = 0, UAACTION_TALK, UAACTION_COUNT };
/// KEY_NONE = it has no key, for example because the wheel of signals or a group took it
Int UASettings_actionKey( Int action );
Int UASettings_actionKeyUsual( Int action );
void UASettings_setActionKey( OptionPreferences &pref, Int action, Int key );
// names and refusals are those of the groups

/// Keys of the buttons beside the panel. They are not chosen: whatever the player gives such a key to (signals, a group, the panel, an order) has it.
enum UASideKey { UASIDE_SHOP = 0, UASIDE_LEVEL, UASIDE_FRIENDS, UASIDE_GLYPH, UASIDE_NIGHT, UASIDE_TABLET, UASIDE_BEACON, UASIDE_COUNT };
Int UASettings_sideKey( UASideKey which );

/// "UAQuickCast": an ability called by its key goes at once where the mouse is, off by default
Bool UASettings_quickCast();
void UASettings_setQuickCast( OptionPreferences &pref, Bool on );

/// "UAPanelKeys": the keys of the fourteen buttons of the panel, by their place: 0 is the upper left, 1 below it, 2 the next column.
/// Two ready sets or fourteen names with commas. None of the sets touches a key that something else has, with the camera on WASD either.
enum { UAPANEL_PLACES = 14 };
enum UAPanelSet { UAPANEL_ZXCV = 0, UAPANEL_QWERTY, UAPANEL_OWN };
Int UASettings_panelSet();
/// KEY_NONE = this button has no key
Int UASettings_panelKey( Int place );
void UASettings_panelKeysOwn( Int keys[UAPANEL_PLACES] );
void UASettings_setPanelKeys( OptionPreferences &pref, Int set, const Int own[UAPANEL_PLACES] );
/// for the page: what a set comes to; "own" counts with UAPANEL_OWN only
void UASettings_panelKeysOf( Int set, const Int own[UAPANEL_PLACES], Bool cameraOnLetters, Int keys[UAPANEL_PLACES] );
/// why this key cannot be one of the panel; null = it can. Whether something else has it by choice is asked elsewhere.
const WideChar *UASettings_panelKeyRefusal( Int key, Bool cameraOnLetters );
/// Whole army, same kind, aircraft and scatter lie on letters that the panel may take. F2 to F5 do the same at any time.
/// 0 = this key has no stand-in, or a group has it
Int UASettings_standIn( Int letter );
/// for the key map: F2 to F5 as the letter they stand for
Int UASettings_mapStandIn( Int key );

/// how loud 100 percent is: 1.0 is what the game was before. Half of the amplitude is 6 dB less.
const Real UA_FULL_VOLUME = 0.5f;

/// for the sound drivers: what everything is multiplied with
Real UASettings_masterGain();

/// "UASpeedLog = yes": UASpeed.txt next to Options.ini says how long the pictures of a match take, for a player to send.
/// Card, size of the picture and times; no names, no paths, nothing goes over the network. Called once a picture.
void UASettings_speedLogPicture( Int width, Int height );
