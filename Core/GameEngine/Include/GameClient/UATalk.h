// UA build: talking to the friends of a match while a key is held (G, see UASettings.h, UAACTION_TALK).
// The voice never touches the match: it has its own port, its own thread and its own sound device. It goes to friends only, an enemy's
// computer is not sent a single packet. The microphone runs while the key is held and is stopped after it.
//
// UATalk.cpp           who is a friend, the key, the settings, the plates of those who speak
// UATalkDriver.cpp     (Core/Drivers/Audio/Miniaudio) microphone, Opus, packets, loudspeaker; there is none without that audio driver
#pragma once

#include "Lib/BaseType.h"
#include "Common/UnicodeString.h"

#include <string>
#include <vector>

class OptionPreferences;

// all by slot of the match (TheGameInfo) and for this computer only
Bool UATalk_takesPart();									///< FALSE = no human friend here, or the voice is off in the settings
Bool UATalk_canHear( Int slot );					///< a human friend who is still in the match
Bool UATalk_speaks( Int slot );						///< now; the own slot too, while the key is held
Bool UATalk_isMuted( Int slot );
void UATalk_mute( Int slot, Bool on );		///< until the end of the match; the chat is GameSlot::mute()

void UATalk_update();											///< once a picture, in the menus too
void UATalk_draw();												///< the plates of those who speak
Bool UATalk_key( UnsignedByte key, UnsignedByte state );	///< TRUE = used
Bool UATalk_ownsLetter( char letter );		///< no button may promise this letter now
Real UATalk_duck();												///< 0..1, how loud the game may be while somebody speaks

// settings: UATalk = yes | no, UATalkVolume = 0..100, UATalkMic = name of the microphone (none = that of the system)
void UATalk_load( const OptionPreferences& pref );
Bool UATalk_on();
Int UATalk_volume();
const std::vector<UnicodeString>& UATalk_microphones( Bool look );	///< the first is that of the system; look = ask the system again
Int UATalk_microphone();									///< place in that list
void UATalk_set( OptionPreferences& pref, Bool on, Int volume, Int microphone );

// the page of the settings: hold the key, speak, let go, and hear yourself
enum UATalkTest { UATALKTEST_IDLE, UATALKTEST_LISTENS, UATALKTEST_PLAYS };
void UATalk_page( Bool open, Int volume = 0, Int microphone = 0 );	///< each picture while the page is there
void UATalk_pageHold( Bool on );
UATalkTest UATalk_pageState( Real *level );	///< level 0..1 of the microphone
const WideChar *UATalk_trouble();					///< what is wrong with the microphone, null = nothing

void UATalk_pretend( Int trouble, Bool on );		///< self-test: UATalkDriver::Trouble to show, -1 = the true one; voice on or off

/// what the audio driver does. Every call comes from the thread of the game and returns at once
class UATalkDriver
{
public:
	enum { SPEAKERS = 8, PORT = 8090 };			///< SPEAKERS = MAX_SLOTS
	enum Trouble { FINE, NO_MICROPHONE, SILENT_MICROPHONE, REFUSED, OLD_APP, ASKS };
	struct Plan
	{
		Bool match = FALSE, page = FALSE, hold = FALSE;
		UnsignedInt localIP = 0;
		UnsignedInt friends[SPEAKERS] = {};		///< addresses, 0 = none
		Bool muted[SPEAKERS] = {};
		Real volume = 1.0f;										///< master volume included
		std::wstring microphone;								///< empty = that of the system. No engine string: those lock each other out between threads (threads_compat.h)
	};
	virtual ~UATalkDriver() {}
	virtual void plan( const Plan& p ) = 0;
	virtual Bool speaks( Int slot ) = 0;
	virtual Real level() = 0;								///< of the own microphone
	virtual UATalkTest test() = 0;
	virtual Trouble trouble() = 0;
	virtual void microphones( std::vector<UnicodeString>& names ) = 0;
};
extern UATalkDriver *TheUATalkDriver;			///< made and deleted by the audio manager
UATalkDriver *UATalkDriver_create();		// by the audio backend
