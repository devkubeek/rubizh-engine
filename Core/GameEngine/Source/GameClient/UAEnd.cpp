// UA build: the way out of a match, see UAEnd.h.
//
// In a network match nobody leaves at once: the order to leave is carried out some frames later, and these frames come only when the
// others have sent theirs. If they are gone, silent or pausing, the painted picture of the end stayed on the screen, and the screen
// "waiting for players" was hidden behind it. Three limits, each for what the one before it can't help:
//   LET_GO   the match still runs: do not wait for the others any more, say good-bye and leave the network
//   BY_FORCE and so long after that it still runs: clear it here, whatever the frames are waiting for
//   STANDS   the thread of the game itself does not come back (a driver, a file): a second thread writes where, at last ends the program

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/UAEnd.h"

#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdlib>
#include <thread>

#include "Common/MessageStream.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/ScriptEngine.h"
#include "GameNetwork/NetworkInterface.h"

namespace
{
	// ms after the player has asked. The usual way takes under 1 s, on a slow computer it needs its frames: as long as they come, it may take MOST
	const UnsignedInt LET_GO = 6000, NO_FRAME = 3000, MOST = 15000, BY_FORCE = 4000;
	const Int STANDS = 8, STANDS_LONG = 20, GIVES_UP = 90;	// s without a round of the engine

	UnsignedInt s_began = 0, s_asked = 0, s_told = 0, s_frame = 0, s_frameAt = 0, s_letGoAt = 0;
	Bool s_letGo = FALSE;

	std::atomic<bool> s_watched{ false }, s_leaving{ false };
	std::atomic<unsigned> s_rounds{ 0 };
	char s_last[200] = "";		// written by the game, read by the second thread only when the game stands

	Bool inMatch() { return TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame(); }

#if defined(_WIN32) && defined(_M_X64)
	HANDLE s_game = nullptr;		// the thread of the game

	/// where the thread of the game stands: files and offsets, to be looked up in the symbols of this build
	void whereItStands()
	{
		if (!s_game || SuspendThread(s_game) == (DWORD)-1)
			return;
		DWORD64 at[32];
		Int n = 0;
		CONTEXT c = {};
		c.ContextFlags = CONTEXT_FULL;
		if (GetThreadContext(s_game, &c))
		{
			while (n < (Int)ARRAY_SIZE(at) && c.Rip != 0)
			{
				at[n++] = c.Rip;
				DWORD64 base = 0, frame = 0;
				void *data = nullptr;
				if (PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &base, nullptr))
					RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &data, &frame, nullptr);
				else if (n == 1 && c.Rsp != 0)		// a function that calls nobody
				{
					c.Rip = *(DWORD64 *)c.Rsp;
					c.Rsp += 8;
				}
				else
					break;
			}
		}
		ResumeThread(s_game);
		// only now: names and the log need locks that the other thread may hold
		for (Int i = 0; i < n; ++i)
		{
			HMODULE module = nullptr;
			char path[MAX_PATH] = "?";
			if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)at[i], &module))
				GetModuleFileNameA(module, path, sizeof(path));
			const char *leaf = strrchr(path, '\\');		// no folders, there may be a name of a person in them
			fprintf(stderr, "[END]   %s+0x%llx\n", leaf ? leaf + 1 : path, (unsigned long long)(at[i] - (DWORD64)module));
		}
		fflush(stderr);
	}
#else
	void whereItStands() { }
#endif

	void watch()
	{
		unsigned seen = 0;
		Int stood = 0;
		for (;;)
		{
			// its own seconds: a computer that has slept has not stood
			std::this_thread::sleep_for(std::chrono::seconds(1));
			const unsigned now = s_rounds;
			if (!s_watched || now != seen)
			{
				seen = now;
				stood = 0;
				continue;
			}
			++stood;
			if (stood == STANDS || stood == STANDS_LONG || stood == GIVES_UP)
			{
				fprintf(stderr, "[END] THE GAME HAS NOT MOVED FOR %d s, its last step: %s\n", stood, s_last);
				fflush(stderr);
				if (stood != GIVES_UP)
					whereItStands();
			}
			if (stood >= GIVES_UP && s_leaving)
			{
				fprintf(stderr, "[END] nothing helps, the program ends\n");
				fflush(stderr);
				_Exit(3);
			}
		}
	}

	void watched( Bool on )
	{
		static Bool s_started = FALSE;
		++s_rounds;
		s_watched = on != FALSE;
		if (!on || s_started)
			return;
		s_started = TRUE;
#if defined(_WIN32) && defined(_M_X64)
		DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &s_game, 0, FALSE, DUPLICATE_SAME_ACCESS);
#endif
		std::thread(watch).detach();
	}
}

void UAEnd_step( const char *format, ... )
{
	char text[sizeof(s_last)];
	va_list args;
	va_start(args, format);
	vsnprintf(text, sizeof(text), format, args);
	va_end(args);
	memcpy(s_last, text, sizeof(text));
	const UnsignedInt now = timeGetTime();
	fprintf(stderr, "[END] %u ms, frame %u: %s\n", s_began ? now - s_began : 0, TheGameLogic ? TheGameLogic->getFrame() : 0, text);
	fflush(stderr);
}

void UAEnd_begins()
{
	s_began = max(1u, (UnsignedInt)timeGetTime());
	s_asked = 0;
	s_letGo = FALSE;
	s_leaving = false;
	watched(TRUE);
}

void UAEnd_leaves()
{
	s_asked = s_told = max(1u, (UnsignedInt)timeGetTime());
	s_letGo = FALSE;
	s_leaving = true;
	watched(TRUE);
	UAEnd_step("the player leaves the match, %s", TheNetwork ? TheNetwork->uaLeaveState().str() : "no network");
}

void UAEnd_tick()
{
	++s_rounds;
	if (s_asked == 0 || !inMatch())
		return;
	const UnsignedInt now = timeGetTime(), waited = now - s_asked;
	if (now - s_told > 2000)
	{
		s_told = now;
		UAEnd_step("still in the match after %u ms, %s", waited, TheNetwork ? TheNetwork->uaLeaveState().str() : "no network");
	}
	if (TheGameLogic->getFrame() != s_frame)
	{
		s_frame = TheGameLogic->getFrame();
		s_frameAt = now;
	}
	if (!s_letGo && waited > LET_GO && (waited > MOST || now - s_frameAt > NO_FRAME))
	{
		s_letGo = TRUE;
		s_letGoAt = now;
		UAEnd_step("does not wait for the others any more");
		if (TheNetwork)
			TheNetwork->uaLetGo();
		else
			TheGameLogic->exitGame();
	}
	else if (s_letGo && now - s_letGoAt > BY_FORCE)
	{
		s_asked = 0;
		UAEnd_step("clears the match by force");
		TheGameLogic->setGamePaused(FALSE);
		TheScriptEngine->forceUnfreezeTime();
		TheScriptEngine->doUnfreezeTime();
		TheCommandList->reset();		// the order to leave may lie there; it would come a second time
		TheGameLogic->clearGameData();
	}
}

void UAEnd_over()
{
	if (s_began != 0)
		UAEnd_step("over");
	s_began = s_asked = 0;
	s_leaving = false;
	s_letGo = FALSE;
	watched(FALSE);
}
