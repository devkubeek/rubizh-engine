// UA build: smooth movement of the camera. The player's scrolling starts and stops softly, the height over hills and
// the wheel zoom follow a spring without jumps, and all of it runs on an even clock made from the drawn frames.
// Only the picture at this computer: nothing here may be read by the game logic.
//
// Options.ini: SmoothCamera = no brings the stock movement back (also "smoothcam 0" in the self-test).

#pragma once

#include <algorithm>
#include <math.h>

namespace UACamera
{
	// Seconds. The scroll times say how long it takes to cover 63% of the change of speed.
	constexpr const Real SCROLL_START = 0.07f;		// keys
	constexpr const Real SCROLL_START_EDGE = 0.12f;	// screen edge: the mouse often gets there by chance
	constexpr const Real SCROLL_STOP = 0.12f;			// longer than the start: the key answers at once, the camera rolls out
	constexpr const Real SCROLL_DRAG = 0.045f;		// right button: the hand already gives a soft speed
	constexpr const Real ZOOM_TIME = 0.16f;				// springs: about twice this time to arrive
	constexpr const Real GROUND_TIME = 0.35f;			// height of the ground, camera at rest
	constexpr const Real GROUND_TIME_MOVING = 0.55f;
	constexpr const Real COAST_TIME = 0.12f;			// the map let go on the move rolls on
	constexpr const Real COAST_MOST = 4000.0f;		// units a second
	constexpr const Real GO_TIME = 0.15f;					// spring of a jump to a squad or a place on the minimap, there in about 0.4 s
	constexpr const Real GO_WAY = 700.0f;					// a longer jump skips all but the last bit, about one screen
	constexpr const Real LEAN_TIME = 0.32f;				// spring of the lean towards an order: soft start, at rest after about 0.8 s
	constexpr const Real LEAN_MOST = 0.03f;				// share of the screen for an order at its edge with the setting at 100 (UASettings_lean, half of it by default)
	constexpr const Real BREATH_MOST = 0.010f;		// slow float of a camera at rest, share of its height, with the setting at 100 (UASettings_breath)
	constexpr const Real BREATH_NEARER = 0.005f;	// and how much it comes nearer and goes back
	constexpr const Real SLOWEST_SCROLL = 0.4f;		// share of the scroll speed right above the ground
	constexpr const Int WHEEL_STEPS_MORE = 2;			// notches on top of WheelZoomStepCount: every notch is the same share of the height
	constexpr const Bool ZOOM_TO_POINTER = TRUE;	// the place under the mouse stays there while the wheel zooms
	constexpr const Real EDGE_TIME = 0.10f;				// back into the map when the zoom moved its border

	// The Rubizh map: one height over the ground for everybody, whatever the screen or the options say. A match starts at
	// the standard height and a click of the wheel brings it back; the wheel goes closer and further away. The limits of the
	// view are CLOSEST_HEIGHT and FARTHEST_HEIGHT: for no view from afar set FARTHEST_HEIGHT = STANDARD_HEIGHT.
	constexpr const Real STANDARD_HEIGHT = 560.0f;		// was about 505 on a 16:9 screen with the default option
	constexpr const Real CLOSEST_HEIGHT = 130.0f;
	constexpr const Real FARTHEST_HEIGHT = 1.5f * STANDARD_HEIGHT;

	inline Bool s_on = TRUE;
	inline Bool s_held = FALSE;						// the camera is being pulled or is on its way: the border of the map is hard
	inline Bool s_zoomAt = FALSE;					// the zoom that runs now keeps this place under the mouse
	inline Real s_zoomX = 0.0f, s_zoomY = 0.0f;
	inline Real s_frame = 1.0f / 60.0f;		// way of the clock in this frame
	inline Real s_beat = 1.0f / 60.0f;		// what one picture usually stays on the screen
	inline Real s_mean = 1.0f / 60.0f, s_behind = 0.0f;
	inline Int s_sinceLong = 100;				// pictures since the last one that took much longer than a beat
	constexpr const Real SLOW = 1.0f / 28.0f;

	/// Once per drawn frame. The program turns unevenly (at 60 pictures a second 9 ms, then 24), but the screen shows the
	/// pictures on its beat, because some of them wait in a row. Moving by the raw time, or by its short average, makes the
	/// ground tremble. So the clock goes on by one even beat, and by whole beats more when the real time has run away from it,
	/// which is when the screen has really shown a picture twice. In the long run it loses nothing.
	inline void tick( Real updateTime )
	{
		s_mean += (std::min(updateTime, 3.0f * s_beat) - s_mean) * 0.06f;
		if (s_mean < 0.72f * s_beat || s_mean > 1.6f * s_beat)
		{
			s_beat = std::clamp(s_mean, 0.0005f, 0.1f);		// another rate, for example 60 after 120
			s_behind = 0.0f;
		}
		const Bool stall = updateTime > 8.0f * s_beat && updateTime > 0.1f;
		if (stall || s_beat > SLOW)
		{
			// The camera does not leap over a stall. And a computer that draws this slowly has no pictures waiting in a row.
			const Real t = std::clamp(updateTime, 0.5f * s_frame, 2.0f * s_frame);
			s_frame = std::clamp(s_frame + (t - s_frame) * 0.2f, 0.0005f, 0.1f);
			s_beat += s_beat > SLOW ? s_mean - s_beat : 0.0f;
			s_behind = 0.0f;
			return;
		}
		s_behind += updateTime - s_beat;
		s_sinceLong = updateTime > 1.4f * s_beat ? 0 : s_sinceLong + 1;
		// No long picture, but the time runs away: the pictures have only become a little slower. The beat follows, nothing leaps.
		const Bool drifts = s_sinceLong > 6;
		if (drifts)
			s_beat += (s_mean - s_beat) * 0.05f;
		const Real missed = !drifts && s_behind > 0.9f * s_beat ? floorf(s_behind / s_beat + 0.1f) : 0.0f;
		s_behind -= missed * s_beat;
		const Real part = s_behind * 0.04f;
		s_behind -= part;
		s_frame = std::clamp(s_beat * (1.0f + missed) + part, 0.0005f, 0.25f);
		s_beat = std::clamp(s_beat + s_behind * 0.0012f, 0.0005f, 0.1f);
	}

	inline Real frameTime() { return s_frame; }

	inline Bool s_still = FALSE;				// something is being aimed: the breath holds where it is
	inline Real s_breathTime = 0.0f, s_breathPace = 0.0f;

	/// The camera breathes: x, y in units of the ground, nearer as a share of the distance. Several slow waves of different
	/// length, so it never looks like a pendulum. Holding the breath stops the waves softly and lets nothing jump back.
	inline void breathe( Real strength, Real height, Real &x, Real &y, Real &nearer )
	{
		s_breathPace += ((s_still ? 0.0f : 1.0f) - s_breathPace) * (1.0f - expf(-s_frame / (s_still ? 0.08f : 0.6f)));
		s_breathTime += s_frame * s_breathPace;
		if (s_breathTime > 3600.0f)
			s_breathTime -= 3600.0f;		// every wave below fits a whole number of times into an hour
		const Real t = s_breathTime * 6.2831853f, most = strength * BREATH_MOST * height;
		x = most * (0.7f * sinf(t / 12.0f) + 0.3f * sinf(t / 7.2f));
		y = most * (0.6f * sinf(t / 9.0f) + 0.4f * sinf(t / 6.25f));
		nearer = strength * BREATH_NEARER * sinf(t / 8.0f);
	}

	/// Speed goes to its target; returns the way made in this frame. Exact, so it is the same at any frame rate.
	inline Real glide( Real &speed, Real target, Real time, Real dt )
	{
		const Real left = expf(-dt / time);
		const Real way = target * dt + (speed - target) * time * (1.0f - left);
		speed = target + (speed - target) * left;
		return way;
	}

	/// Critically damped spring: value goes to target, its speed never jumps. Exact for a target that stands still.
	inline Real spring( Real value, Real target, Real &speed, Real time, Real dt )
	{
		const Real w = 2.0f / time;
		const Real left = expf(-w * dt);
		const Real off = value - target;
		const Real k = speed + w * off;
		speed = (speed - w * k * dt) * left;
		return target + (off + k * dt) * left;
	}
}

/// The player asks to see a place (squad, minimap, last event): the camera glides there. Any other movement ends it.
void UACamera_go( const Coord3D *to );
void UACamera_stopGo();

/// An order was given at this point of the screen: the picture floats a little towards it. Measured from where the player last
/// put the camera, so orders one after another do not add up. Call it after the place of the order is worked out.
void UACamera_lean( const ICoord2D &click );
