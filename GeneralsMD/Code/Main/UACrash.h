#pragma once
// UA build, Windows: a crash says in last_run.log where it was, as places in the program that tools/crash.sh turns into names. The small dump
// in CrashDumps says more, but players find the log first. No memory is taken here and no symbols are loaded: after a crash little can be trusted.
#include "Common/UAMemory.h"

inline void UACrash_place(const char *what, DWORD64 at)
{
	HMODULE module = nullptr;
	char path[MAX_PATH] = "?";
	if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(uintptr_t)at, &module))
		GetModuleFileNameA(module, path, sizeof(path) - 1);
	const char *name = path;
	for (const char *c = path; *c; ++c)
		if (*c == '\\' || *c == '/')
			name = c + 1;
	fprintf(stderr, "[CRASH] %s %s+0x%llx\n", what, name, (unsigned long long)(at - (DWORD64)(uintptr_t)module));
	fflush(stderr);
}

inline void UACrash_print(const EXCEPTION_POINTERS *e)
{
	const EXCEPTION_RECORD *r = e->ExceptionRecord;
	const UAMemoryNow m = UAMemory_now();
	fprintf(stderr, "[CRASH] code 0x%08lx, memory %d MB, most %d MB, free %d of %d MB\n", (unsigned long)r->ExceptionCode, m.mb, m.most, m.left, m.whole);
	if (r->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r->NumberParameters >= 2)
		fprintf(stderr, "[CRASH] %s address 0x%llx\n", r->ExceptionInformation[0] ? "wrote to" : "read from", (unsigned long long)r->ExceptionInformation[1]);
	UACrash_place("at", (DWORD64)(uintptr_t)r->ExceptionAddress);
#if defined(_M_X64) || defined(__x86_64__)
	if (r->ExceptionCode == EXCEPTION_STACK_OVERFLOW)
		return;
	CONTEXT c = *e->ContextRecord;
	for (int i = 0; i < 24 && c.Rip; ++i)
	{
		DWORD64 base = 0;
		PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
		if (f)
		{
			void *handler = nullptr;
			DWORD64 frame = 0;
			RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &handler, &frame, nullptr);
		}
		else if (!IsBadReadPtr((const void *)(uintptr_t)c.Rsp, 8))		// a function without a frame, or a jump to nowhere
		{
			c.Rip = *(const DWORD64 *)(uintptr_t)c.Rsp;
			c.Rsp += 8;
		}
		else
			break;
		if (c.Rip)
			UACrash_place("from", c.Rip);
	}
#endif
}
