// UA build: see UAProfile.h

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "GameClient/UAArmory.h"
#include "GameClient/UADiorama.h"
#include "GameClient/UAHistory.h"
#include "GameClient/UALang.h"
#include "GameClient/UAProfile.h"
#include "GameClient/UASkin.h"

#include <stdio.h>
#include <string.h>

namespace
{
	/// what the history does not keep: everything since this file is there
	struct Record { Int killed = 0, razed = 0, best = 0, streak = 0, bestStreak = 0, longest = 0, seconds = 0, earned = 0; };		// earned: thousands
	Record s_record;
	UAProfile s_profile;
	Bool s_read = FALSE, s_testing = FALSE;

	AsciiString path()
	{
		AsciiString file = TheGlobalData->getPath_UserData();
		file.concat("UA_Profile.txt");
		return file;
	}

	Int within( Int n, Int low, Int high ) { return max(low, min(high, n)); }

	void clean( UAProfile& p )
	{
		p.army = within(p.army, -1, UASKIN_ARMIES - 1);
		p.pose = within(p.pose, 0, UAPOSE_COUNT - 1);
		p.gear &= UAWEAR_GLASSES | UAWEAR_GOGGLES | UAWEAR_NIGHT | UAWEAR_HELMET;
		p.line = within(p.line, 0, UAPROFILE_LINES - 1);
		p.things &= UATHING_DOG | UATHING_THERMOS | UATHING_CASES | UATHING_DRONE;
		p.weather = within(p.weather, 0, UADIO_COUNT - 1);
		for (Int& w : p.widgets)
			w = w > UAWIDGET_NONE && w < UAWIDGET_COUNT ? w : UAWIDGET_NONE;
	}

	void read()
	{
		if (s_read)
			return;
		s_read = TRUE;
		FILE *file = fopen(path().str(), "rb");
		if (!file)
			return;
		char row[256];
		while (fgets(row, sizeof(row), file))
		{
			UAProfile& p = s_profile;
			Record& r = s_record;
			Int *w = p.widgets;
			sscanf(row, "soldier %d %d %d %d", &p.army, &p.pose, &p.gear, &p.line);
			sscanf(row, "hangar %d %d", &p.weather, &p.things);
			sscanf(row, "widgets %d %d %d %d %d %d", w, w + 1, w + 2, w + 3, w + 4, w + 5);
			sscanf(row, "record %d %d %d %d %d %d %d %d", &r.killed, &r.razed, &r.best, &r.streak, &r.bestStreak, &r.longest, &r.seconds, &r.earned);
		}
		fclose(file);
		clean(s_profile);
	}

	void write()
	{
		if (s_testing)
			return;
		// into a second file first: a game that ends in this moment does not lose the record of a year
		const AsciiString name = path();
		AsciiString fresh = name;
		fresh.concat(".new");
		FILE *file = fopen(fresh.str(), "wb");
		if (!file)
			return;
		const UAProfile& p = s_profile;
		const Record& r = s_record;
		const Int *w = p.widgets;
		fprintf(file, "soldier %d %d %d %d\n", p.army, p.pose, p.gear, p.line);
		fprintf(file, "hangar %d %d\n", p.weather, p.things);
		fprintf(file, "widgets %d %d %d %d %d %d\n", w[0], w[1], w[2], w[3], w[4], w[5]);
		const Bool whole = fprintf(file, "record %d %d %d %d %d %d %d %d\n", r.killed, r.razed, r.best, r.streak, r.bestStreak, r.longest, r.seconds, r.earned) > 0;
		if (fclose(file) == 0 && whole)
		{
			remove(name.str());					// Windows does not rename onto a file that is there
			rename(fresh.str(), name.str());
		}
	}

	void battles( Int& ended, Int& won )
	{
		ended = won = 0;
		for (Int i = 0; i < UAArmory_armies(); ++i)
		{
			Int e = 0, w = 0;
			UASkin_record(UAArmory_faction(i), e, w);
			ended += e;
			won += w;
		}
		if (s_testing)
		{
			ended = 19;
			won = 12;
		}
	}

	/// 1 battle, 2 battles, 5 battles: Ukrainian has three forms
	const WideChar *form( Int n, const WideChar *one, const WideChar *few, const WideChar *many )
	{
		const Int d = n % 10, t = n % 100;
		return d == 1 && t != 11 ? one : d >= 2 && d <= 4 && (t < 12 || t > 14) ? few : many;
	}
}

const UAProfile& UAProfile_get()
{
	read();
	return s_profile;
}

void UAProfile_set( const UAProfile& profile )
{
	read();
	s_profile = profile;
	clean(s_profile);
	write();
}

UnicodeString UAProfile_line( Int line )
{
	static const WideChar *const LINES[UAPROFILE_LINES][2] = {
		{ L"", L"" }, { L"\u041a\u043e\u043c\u0430\u043d\u0434\u0438\u0440 \u0420\u0443\u0431\u0435\u0436\u0443", L"Rubizh commander" }, { L"\u041d\u0456\u0447\u043d\u0438\u0439 \u0441\u043d\u0430\u0439\u043f\u0435\u0440", L"Night sniper" }, { L"\u0417\u0430\u0432\u0436\u0434\u0438 \u0437 \u0434\u0440\u043e\u043d\u043e\u043c", L"Never without a drone" }, { L"\u0422\u0440\u0438\u043c\u0430\u044e \u043c\u0456\u0441\u0442", L"Holding the bridge" },
		{ L"\u041a\u0456\u0442 \u0443 \u0448\u0442\u0430\u0431\u0456", L"The cat of the staff" }, { L"\u0421\u043f\u0435\u0440\u0448\u0443 \u0447\u0430\u0439", L"Tea first" }, { L"\u0422\u0430\u043d\u043a \u043f\u0440\u043e\u0433\u0440\u0456\u0432\u0441\u044f", L"The tank is warm" }, { L"\u0411\u0435\u0437 \u043f\u0430\u043d\u0456\u043a\u0438", L"No panic" } };
	const Int n = within(line, 0, UAPROFILE_LINES - 1);
	return UnicodeString(UA_T(LINES[n][0], LINES[n][1]));
}

Int UAProfile_code( Int look, Int army )
{
	const UAProfile& p = UAProfile_get();
	return (look & 7) | ((p.army >= 0 ? p.army : army) & 15) << 3 | (p.pose & 3) << 7 | (p.gear & 15) << 9 | (p.line & 31) << 13;
}

void UAProfile_decode( Int code, Int& look, UAProfile& profile )
{
	look = within(code & 7, 0, UASKIN_COUNT - 1);
	profile = UAProfile();
	profile.army = max(0, code >> 3 & 15);
	profile.pose = code >> 7 & 3;
	profile.gear = code >> 9 & 15;
	profile.line = code >> 13 & 31;
	clean(profile);
}

void UAProfile_battle( const UABattle& battle )
{
	read();
	const UABattleRow *me = nullptr;
	for (const UABattleRow& row : battle.rows)
		if (row.own)
			me = &row;
	if (!me || battle.won == 0)
		return;
	Record& r = s_record;
	r.killed += max(0, me->killed);
	r.razed += max(0, me->razed);
	r.best = max(r.best, me->killed);
	r.streak = battle.won > 0 ? r.streak + 1 : 0;
	r.bestStreak = max(r.bestStreak, r.streak);
	r.longest = max(r.longest, battle.seconds);
	r.seconds += max(0, battle.seconds);
	r.earned += max(0, me->earned) / 1000;
	write();
}

UnicodeString UAProfile_value( Int widget )
{
	read();
	const Record& r = s_record;
	Int ended = 0, won = 0;
	battles(ended, won);
	UnicodeString s;
	switch (widget)
	{
		case UAWIDGET_BATTLES: s.format(L"%d", ended); break;
		case UAWIDGET_WINS: s.format(L"%d", won); break;
		case UAWIDGET_SHARE: ended ? s.format(L"%d%%", (won * 100 + ended / 2) / ended) : s.format(L"0%%"); break;
		case UAWIDGET_KILLED: s.format(L"%d", r.killed); break;
		case UAWIDGET_STREAK: s.format(L"%d", r.bestStreak); break;
		case UAWIDGET_BEST: s.format(L"%d", r.best); break;
		case UAWIDGET_RAZED: s.format(L"%d", r.razed); break;
		case UAWIDGET_LONGEST: s.format(L"%d:%02d", r.longest / 60, r.longest % 60); break;
		case UAWIDGET_EARNED: s.format(UA_T(L"%d \u0442\u0438\u0441.", L"%dk"), r.earned); break;
		case UAWIDGET_HOURS: s.format(UA_T(L"%d \u0433\u043e\u0434", L"%d h"), (r.seconds + 1800) / 3600); break;
		case UAWIDGET_ARMY: s = UAArmory_name(UAArmory_homeArmy()); break;
		case UAWIDGET_LAST:
		{
			const std::vector<UABattle>& all = UAHistory_all();
			s = all.empty() ? UnicodeString(L"-") : UnicodeString(all.front().won > 0 ? UA_T(L"\u041f\u0435\u0440\u0435\u043c\u043e\u0433\u0430", L"Victory") : all.front().won < 0 ? UA_T(L"\u041f\u043e\u0440\u0430\u0437\u043a\u0430", L"Defeat") : UA_T(L"\u0411\u0435\u0437 \u043a\u0456\u043d\u0446\u044f", L"Unfinished"));
			break;
		}
		default: break;
	}
	return s;
}

UnicodeString UAProfile_name( Int widget )
{
	Int ended = 0, won = 0;
	battles(ended, won);
	switch (widget)
	{
		case UAWIDGET_BATTLES: return UnicodeString(UA_T(form(ended, L"\u0431\u0456\u0439", L"\u0431\u043e\u0457", L"\u0431\u043e\u0457\u0432"), ended == 1 ? L"battle" : L"battles"));
		case UAWIDGET_WINS: return UnicodeString(UA_T(form(won, L"\u043f\u0435\u0440\u0435\u043c\u043e\u0433\u0430", L"\u043f\u0435\u0440\u0435\u043c\u043e\u0433\u0438", L"\u043f\u0435\u0440\u0435\u043c\u043e\u0433"), won == 1 ? L"win" : L"wins"));
		case UAWIDGET_SHARE: return UnicodeString(UA_T(L"\u0432\u0438\u0433\u0440\u0430\u043d\u043e", L"won"));
		case UAWIDGET_KILLED: return UnicodeString(UA_T(L"\u0437\u043d\u0438\u0449\u0435\u043d\u043e", L"destroyed"));
		case UAWIDGET_STREAK: return UnicodeString(UA_T(L"\u043f\u0435\u0440\u0435\u043c\u043e\u0433 \u043f\u043e\u0441\u043f\u0456\u043b\u044c", L"wins in a row"));
		case UAWIDGET_BEST: return UnicodeString(UA_T(L"\u043d\u0430\u0439\u0431\u0456\u043b\u044c\u0448\u0435 \u0437\u0430 \u0431\u0456\u0439", L"best battle"));
		case UAWIDGET_RAZED: return UnicodeString(UA_T(L"\u0431\u0443\u0434\u0456\u0432\u0435\u043b\u044c \u0437\u043d\u0435\u0441\u0435\u043d\u043e", L"buildings razed"));
		case UAWIDGET_LONGEST: return UnicodeString(UA_T(L"\u043d\u0430\u0439\u0434\u043e\u0432\u0448\u0438\u0439 \u0431\u0456\u0439", L"longest battle"));
		case UAWIDGET_EARNED: return UnicodeString(UA_T(L"\u0437\u0430\u0440\u043e\u0431\u043b\u0435\u043d\u043e", L"earned"));
		case UAWIDGET_HOURS: return UnicodeString(UA_T(L"\u0443 \u0431\u043e\u044f\u0445", L"in battle"));
		case UAWIDGET_ARMY: return UnicodeString(UA_T(L"\u0443\u043b\u044e\u0431\u043b\u0435\u043d\u0430 \u0430\u0440\u043c\u0456\u044f", L"favourite army"));
		case UAWIDGET_LAST: return UnicodeString(UA_T(L"\u043e\u0441\u0442\u0430\u043d\u043d\u0456\u0439 \u0431\u0456\u0439", L"last battle"));
		default: return UnicodeString::TheEmptyString;
	}
}

void UAProfile_test()
{
	read();
	s_testing = TRUE;
	s_record.killed = 214;
	s_record.razed = 37;
	s_record.best = 31;
	s_record.bestStreak = 5;
	s_record.longest = 1873;
	s_record.seconds = 26400;
	s_record.earned = 486;
}
