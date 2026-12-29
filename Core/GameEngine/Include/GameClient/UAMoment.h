#pragma once

// UA build: the moments outside of the fight. The start of the game (three shots like a trailer, then the name) and the end of a
// match on our map: the camera of the match flies to the headquarters that falls (UAFall.cpp), a steel plate with the word closes the picture
// and the battle goes on behind its letters; paint of the side that has won covers it, the word becomes the title of the summary and the
// paint its ground (GUI/UASummary.cpp). Everything here is only drawn: nothing is random for the game and no rule is touched.

/// the pictures are there: without them the game starts and ends as before
Bool UAMoment_hasIntro();
void UAMoment_startIntro();
Bool UAMoment_introRuns();					///< until the name has been seen; it stays while the menu loads
void UAMoment_introOver();					///< the menu begins to load: keep the name until it is there

Bool UAMoment_alone();						///< there is no menu and no world to be drawn, only this picture

/// the headquarters of a side (1 West, 2 East) is lost: the end begins. Nothing for somebody who only watches
void UAMoment_fall( Int loser );
/// for the world: TRUE from the fall to the end of the match, with the second of it
Bool UAMoment_falls( Real *second, Int *loser );
Real UAMoment_flown();						///< seconds since then for the camera: a click makes the rest go faster, but not the camera
Bool UAMoment_shut();						///< the plate covers everything, the interface too
Bool UAMoment_end();						///< TRUE: ours is shown, no window with victory or defeat is needed
Bool UAMoment_holds();						///< the match waits with its end until the player goes on
void UAMoment_over();						///< the table is there
void UAMoment_newMatch();
Int UAMoment_result();						///< of the finale of this match: 1 won, -1 lost, 0 there was none
void UAMoment_gaveUp( Bool won );			///< the battle is over although both headquarters stand: a side has given up. The same end, but nothing falls
Bool UAMoment_stands();						///< it is such an end
Bool UAMoment_gaveUpLast();					///< the last end was such a one
UnsignedInt UAMoment_fallFrame();		///< when the headquarters fell, 0 = there was no finale: the battle is over from then on
Bool UAMoment_backdrop();					///< the painted metal behind the summary, dark. FALSE: this match had no finale
Bool UAMoment_title( Real *width );		///< the word of the plate as the title of the summary, drawn here; its width on the page of 1280. FALSE: no finale

/// the main screen after a battle (GUI/UAFront.cpp): the same picture without an end, with soldiers that walk. side: 1 West, 2 East.
/// calm: nothing moves
Bool UAMoment_menuHas( Bool won, Int side );
void UAMoment_menu( Bool won, Int side, Bool calm );
/// How bright a photo of a battle is. In the middle of a flash or in thick dust it shows nothing: such a one is worse than none
struct UAPhotoLight
{
	Int count = 0, white = 0;
	Real sum = 0.0f, squares = 0.0f;

	void add( Int red, Int green, Int blue )
	{
		const Int light = (red * 77 + green * 151 + blue * 28) >> 8;
		++count;
		white += light >= 225;
		sum += light;
		squares += (Real)(light * light);
	}
	Bool good() const
	{
		if (count == 0)
			return FALSE;
		const Real mean = sum / count, spread = squares / count - mean * mean;
		return mean > 14.0f && mean < 185.0f && white * 5 < count * 2 && spread > 64.0f;
	}
};

/// a JPEG of the player on the display; the last one stays in memory. FALSE: there is none, or nothing can be seen on it
Bool UAMoment_photo( const char *path, Int x0, Int y0, Int x1, Int y1 );
void UAMoment_photoOver();					///< the menu closes, or the display goes: out of the memory

void UAMoment_loading( Int percent );		///< of the load screen below
/// over everything; loadScreen: that one is below
void UAMoment_draw( Bool loadScreen );
Bool UAMoment_covers();						///< the picture of the start hides everything below it

/// a key or a mouse button went down. TRUE = it was meant for us
Bool UAMoment_press();

/// for tests: one moment at a fixed second. kind: 0 start, 1 victory West, 2 victory East, 3 defeat West, 4 defeat East, -1 = off
void UAMoment_test( Int kind, Real second );
