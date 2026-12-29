#pragma once

// UA build: how a player shows himself on the main screen: his soldier at the command table, what stands in the hangar, and the figures
// (widgets) he has chosen from his record. All of it is only to the eye. It lies in UA_Profile.txt beside Options.ini, and so does the
// record of all battles, which the history (UAHistory.h) forgets after three days. The group sees the soldier through one number,
// UAProfile_code().

#include "Lib/BaseType.h"
#include "Common/UnicodeString.h"

struct UABattle;

enum { UAPROFILE_PLACES = 6, UAPROFILE_LINES = 9 };		// places for widgets on the main screen; words under the name

enum UAWidget
{
	UAWIDGET_NONE, UAWIDGET_BATTLES, UAWIDGET_SHARE, UAWIDGET_KILLED, UAWIDGET_WINS, UAWIDGET_STREAK, UAWIDGET_BEST, UAWIDGET_RAZED, UAWIDGET_LONGEST, UAWIDGET_EARNED, UAWIDGET_HOURS, UAWIDGET_ARMY, UAWIDGET_LAST, UAWIDGET_COUNT
};

struct UAProfile
{
	Int army = -1;					///< whose uniform he wears, -1 = of the army he plays most
	Int pose = 0;						///< UAPOSE_TABLE and so on, UADiorama.h
	Int gear = 0;						///< UAWEAR_GLASSES and so on
	Int line = 0;						///< words under his name, 0 = none
	Int weather = 2;				///< behind the gate, UADioramaWeather
	Int things = 8 | 2;				///< UATHING_THERMOS and so on
	Int widgets[UAPROFILE_PLACES] = { UAWIDGET_BATTLES, UAWIDGET_SHARE, UAWIDGET_KILLED, UAWIDGET_NONE, UAWIDGET_NONE, UAWIDGET_NONE };
};

const UAProfile& UAProfile_get();
void UAProfile_set( const UAProfile& profile );				///< kept at once
UnicodeString UAProfile_line( Int line );							///< the words, empty for 0

/// what the others see of him, in one number; the paint of his machine lies in it too
Int UAProfile_code( Int look, Int army );
void UAProfile_decode( Int code, Int& look, UAProfile& profile );

/// a battle on Rubizh was fought to its end
void UAProfile_battle( const UABattle& battle );
UnicodeString UAProfile_value( Int widget );					///< the figure
UnicodeString UAProfile_name( Int widget );						///< its word, for this figure

void UAProfile_test();																///< self-test: a record that looks lived in, nothing is kept
