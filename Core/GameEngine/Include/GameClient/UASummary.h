#pragma once

// UA build: the summary after a battle (GUI/UASummary.cpp): how the front moved, what everybody did, the best soldier or machine.
// While a match runs it is only watched: nothing here is read by the rules, so it may differ from computer to computer.

#include "Lib/BaseType.h"

class Object;
struct UABattle;

void UASummary_update();														///< in every picture of a match
void UASummary_killed( const Object *killer, const Object *victim );	///< an enemy was destroyed
void UASummary_died( const Object *victim );

/// how many units of this player enemies have destroyed; guns: how many of them fell to trenches and guns, which belong to no player
Int UASummary_lost( const Player *who, Int *guns );
/// what the end of the match says under the word: destroyed and lost by the side of this player
void UASummary_side( Int *killed, Int *lost );
/// the best of the side of this player, and how many enemies it has destroyed. FALSE: nobody has destroyed anything
Bool UASummary_best( UnicodeString *name, Int *kills );

/// the match is over: what was watched is kept for the screen
void UASummary_take( const UABattle& battle );
/// all of the screen but its buttons. low: where they, or the chat of a local network, begin
void UASummary_title( Bool won, Real *x, Real *y, Real *w, Real *h, Real *width = nullptr );	///< where the word of the end of a match stands, in pixels; its width on the page of 1280
void UASummary_draw( const UABattle& battle, Real low );
