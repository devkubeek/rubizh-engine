// UA build: every army of Rubizh speaks its own language (UAVoice.cpp).
#pragma once

#include "Lib/BaseType.h"

class AudioEventRTS;
#include "Common/AsciiString.h"

Bool UAVoice_own( const AudioEventRTS *asked, AudioEventRTS *own );	///< TRUE = this is said instead, by a voice of the army that owns the unit
Bool UAVoice_englishFile( AsciiString *path );	///< TRUE = the English twin of a Ukrainian recording is played instead, path is changed

/// While one lives, no English twins: a length the match reckons with must be the same for all players, whatever voice they chose.
struct UAVoice_sameForAll
{
	UAVoice_sameForAll();
	~UAVoice_sameForAll();
};
void UAVoice_said( const AudioEventRTS *own );						///< remember the line, so that it is not said twice in a row
