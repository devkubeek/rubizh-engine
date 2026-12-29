#pragma once
// UA build: how much memory the game takes, for the log. One line a minute from the first picture on, so that the log of a player shows
// whether a long evening makes it grow; on Windows also the line about a crash (UACrash.h).
#include <cstdio>
#if defined(_WIN32)
	#include <windows.h>
	#include <psapi.h>
#elif defined(__APPLE__)
	#include <mach/mach.h>
#else
	#include <unistd.h>
#endif

struct UAMemoryNow
{
	int mb = 0;				///< of this program: private memory on Windows, the footprint on a Mac, resident elsewhere
	int most = 0;			///< the most so far, 0 = not known
	int left = 0;			///< still free on this computer, 0 = not known
	int whole = 0;		///< memory of this computer, 0 = not known
};

/// Allocates nothing, so it may be called after a crash
inline UAMemoryNow UAMemory_now()
{
	UAMemoryNow now;
#if defined(_WIN32)
	PROCESS_MEMORY_COUNTERS_EX used = {};
	used.cb = sizeof(used);
	if (K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&used, sizeof(used)))
	{
		now.mb = (int)(used.PrivateUsage >> 20);
		now.most = (int)(used.PeakPagefileUsage >> 20);
	}
	MEMORYSTATUSEX all = {};
	all.dwLength = sizeof(all);
	if (GlobalMemoryStatusEx(&all))
	{
		now.left = (int)(all.ullAvailPhys >> 20);
		now.whole = (int)(all.ullTotalPhys >> 20);
	}
#elif defined(__APPLE__)
	task_vm_info_data_t used;
	mach_msg_type_number_t words = TASK_VM_INFO_COUNT;
	if (task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&used, &words) == KERN_SUCCESS)
	{
		now.mb = (int)(used.phys_footprint >> 20);
		now.most = (int)(used.ledger_phys_footprint_peak >> 20);
	}
#elif defined(__linux__)
	if (FILE *f = fopen("/proc/self/statm", "r"))
	{
		long whole = 0, here = 0;
		if (fscanf(f, "%ld %ld", &whole, &here) == 2)
			now.mb = (int)(here * (sysconf(_SC_PAGESIZE) / 1024) / 1024);
		fclose(f);
	}
#endif
	return now;
}

inline void UAMemory_print(const char *what)
{
	const UAMemoryNow m = UAMemory_now();
	fprintf(stderr, "[MEMORY] %s: %d MB, most so far %d MB; free on this computer %d of %d MB\n", what, m.mb, m.most, m.left, m.whole);
}
