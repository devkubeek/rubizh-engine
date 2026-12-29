// UA build: how many steps of the battle a picture may bring in a match over the network (see UASteps.h).
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameNetwork/UADirect.h"
#include "GameNetwork/UALead.h"
#include "GameNetwork/UASteps.h"
#include "GameLogic/GameLogic.h"

namespace
{
	const Real SMOOTH = 0.05f;					// share of the newest picture in the averages
	const Real SLOWER = 1.5f;					// a picture may take this much longer because of its steps
	const UnsignedInt LOG_EVERY_MS = 10000;

	Real s_rest = 0.0f, s_step = 0.0f;			// ms: drawing and the rest of a picture, one step
	Int s_pictures = 0;
	Bool s_measured = FALSE;

	Int s_pace = 0, s_runAhead = 0;
	UnsignedInt s_logAt = 0, s_logFrame = 0;
	Int s_logPictures = 0;
	Real s_worst = 0.0f;

	/// for tests: the way it was before
	Bool off() { static const Bool s_off = getenv("UA_STEPS_OFF") != nullptr; return s_off; }

	void log( UnsignedInt now )
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (s_logAt != 0 && frame >= s_logFrame && now > s_logAt)
		{
			char more[200];
			UALead_log(more, sizeof(more));
			const Real seconds = (now - s_logAt) * 0.001f;
			fprintf(stderr, "[NET] frame %u: %.1f steps and %.1f pictures a second, wanted %d, orders wait %d steps, picture %.1f ms and step %.1f ms here, longest turn %.0f ms; %s\n",
				frame, (frame - s_logFrame) / seconds, s_logPictures / seconds, s_pace, UALead_steps() ? UALead_steps() : s_runAhead, s_rest, s_step, s_worst, more);
			fflush(stderr);
		}
		s_logAt = now;
		s_logFrame = frame;
		s_logPictures = 0;
		s_worst = 0.0f;
	}
}

void UASteps_reset()
{
	s_rest = s_step = s_worst = 0.0f;
	s_pictures = s_pace = s_runAhead = s_logPictures = 0;
	s_measured = FALSE;
	s_logAt = 0;
}

void UASteps_picture( Real restMs, Real stepMs, Int steps )
{
	++s_logPictures;
	s_worst = max(s_worst, restMs + stepMs);
	// a single long wait, for example for a file, says nothing about the pace
	restMs = min(restMs, 500.0f);
	const Real share = s_pictures < 20 ? 1.0f / (s_pictures + 1) : SMOOTH;
	s_rest += (restMs - s_rest) * share;
	if (steps > 0)
	{
		s_step += (min(stepMs / steps, 500.0f) - s_step) * (s_measured ? SMOOTH : 1.0f);
		s_measured = TRUE;
	}
	++s_pictures;

	const UnsignedInt now = timeGetTime();
	if (s_logAt == 0 || now - s_logAt >= LOG_EVERY_MS)
		log(now);
}

Int UASteps_allowed()
{
	if (off() || !s_measured || s_pictures < 20)
		return 1;
	const Real most = SLOWER * (s_rest + s_step);
	Int n = 1;
	while (n < UASTEPS_MOST && s_rest + (n + 1) * s_step <= most)
		++n;
	return n;
}

Int UASteps_pace( Int pictures )
{
	if (off() || !s_measured || s_pictures < 20)
		return pictures;
	const Int n = UASteps_allowed();
	const Real turn = max(1.0f, s_rest + n * s_step);
	// never less than the pictures alone would say: on a fast computer the cap of the pictures is not the cost
	return clamp(1, max(pictures, (Int)(n * 1000.0f / turn)), 1000);
}

Int UASteps_held()
{
	if (!s_measured || s_pictures < 20)
		return 0;
	const Int n = UASteps_allowed();
	return clamp(1, (Int)(n * 1000.0f / max(1.0f, s_rest + n * s_step)), 255);
}

// The server of the matches counts messages, so there are at most 15 a second from a guest and 30 from the host
Int UASteps_packetWaitMs() { return off() ? 500 : UADirect_all() ? 10 : UALead_steps() ? 30 : 66; }

void UASteps_state( Int pace, Int runAhead )
{
	s_pace = pace;
	s_runAhead = runAhead;
}
