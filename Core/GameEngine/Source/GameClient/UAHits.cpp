// UA build, Rubizh map: health and armour that change before one's eyes (UAHits.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/OptionPreferences.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAHits.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAMoney.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"

#include <algorithm>
#include <unordered_map>

namespace
{
	const UnsignedInt JOIN = 700, STAYS = 900, GOES = 380, COMES = 150;	// milliseconds: a pause that ends a row of hits, how long the number stands and goes
	enum { MOST = 14, LOST = 0, BACK = 1 };
	enum { RED = 0xff8a70, GREEN = 0x9be870 };

	/// one number that grows while the hits, or the repair, go on
	struct Sum { Real sum; UnsignedInt born, last; DisplayString *text; };
	struct Seen
	{
		Real health, most;
		UnsignedInt ms;
		Int left, right, y;
		Sum sums[2];
	};
	std::unordered_map<ObjectID, Seen> s_seen;
	Int s_on = -1;			// not read yet

	// the panel
	ObjectID s_of = INVALID_ID;
	Real s_shown = 0.0f, s_last = 0.0f, s_most = 0.0f, s_back = 0.0f, s_gained = 0.0f;
	UnsignedInt s_ms = 0, s_since = 0;

	struct Pulse { ObjectID of; Int value, more; Real shown; UnsignedInt ms, changed; Bool better; };
	Pulse s_pulses[UAPULSES] = {};

	void drop( Sum& s )
	{
		if (s.text && TheDisplayStringManager)
			TheDisplayStringManager->freeDisplayString(s.text);
		s.text = nullptr;
		s.sum = 0.0f;
	}
}

Bool UAHits_on()
{
	if (s_on < 0)
	{
		OptionPreferences pref;
		const OptionPreferences::const_iterator it = pref.find("UAHitNumbers");
		s_on = it != pref.end() && it->second.compareNoCase("no") == 0 ? 0 : 1;
	}
	return s_on != 0;
}

void UAHits_setOn( Bool on, OptionPreferences *pref )
{
	s_on = on ? 1 : 0;
	if (pref)
		(*pref)["UAHitNumbers"] = on ? "yes" : "no";
	if (!on)
		UAHits_reset();
}

void UAHits_add( const Object *obj, Int left, Int right, Int y )
{
	const BodyModuleInterface *body = obj ? obj->getBodyModule() : nullptr;
	if (!body || !UAHits_on())
		return;
	const UnsignedInt ms = timeGetTime();
	const Real health = body->getHealth(), most = body->getMaxHealth();
	const std::pair<std::unordered_map<ObjectID, Seen>::iterator, bool> found = s_seen.insert(std::make_pair(obj->getID(), Seen()));
	Seen& s = found.first->second;
	// what was not looked at for a moment starts anew: nothing out of sight is told. More health by a level is no repair
	if (!found.second && ms - s.ms < 400 && fabsf(s.most - most) < 0.5f && fabsf(health - s.health) > 0.01f)
	{
		Sum& sum = s.sums[health < s.health ? LOST : BACK];
		if (sum.sum > 0.0f && ms - sum.last > JOIN)
			sum.sum = 0.0f;
		if (sum.sum <= 0.0f)
			sum.born = ms;
		sum.sum += fabsf(health - s.health);
		sum.last = ms;
	}
	s.health = health; s.most = most; s.ms = ms;
	s.left = left; s.right = right; s.y = y;
}

void UAHits_draw()
{
	const UnsignedInt ms = timeGetTime();
	struct Shown { Seen *seen; Int kind; Real share; };
	Shown list[256];
	Int count = 0;
	for (std::unordered_map<ObjectID, Seen>::iterator it = s_seen.begin(); it != s_seen.end();)
	{
		Seen& s = it->second;
		if (ms - s.ms > 400)				// no longer chosen, gone or out of sight
		{
			drop(s.sums[LOST]);
			drop(s.sums[BACK]);
			it = s_seen.erase(it);
			continue;
		}
		for (Int kind = 0; kind < 2; ++kind)
		{
			Sum& sum = s.sums[kind];
			if (sum.sum <= 0.0f)
				continue;
			if (ms - sum.last > STAYS + GOES)
				drop(sum);
			else if (sum.sum >= 1.0f && sum.sum >= s.most * 0.015f && count < 256)		// scratches are told only by the bar
			{
				list[count].seen = &s;
				list[count].kind = kind;
				list[count++].share = sum.sum / max(1.0f, s.most);
			}
		}
		++it;
	}
	if (!count)
		return;
	// of a large pack only the hardest blows, so that the battle stays readable
	std::sort(list, list + count, [](const Shown& a, const Shown& b) { return a.share > b.share; });
	const Real k = UAHud_scale();
	UnicodeString t;
	for (Int i = 0; i < min(count, (Int)MOST); ++i)
	{
		const Seen& s = *list[i].seen;
		Sum& sum = list[i].seen->sums[list[i].kind];
		const Bool lost = list[i].kind == LOST;
		const Real age = (Real)(ms - sum.born), quiet = (Real)(ms - sum.last), in = min(1.0f, age / COMES);
		const Real out = quiet > STAYS ? max(0.0f, 1.0f - (quiet - STAYS) / GOES) : 1.0f;
		const Int alpha = (Int)(255 * in * out);
		if (alpha < 6)
			continue;
		const Real size = (list[i].share > 0.25f ? 25.0f : list[i].share > 0.1f ? 21.0f : 18.0f) * (lost && age < 90.0f ? 1.2f : 1.0f) * k;
		t.format(lost ? L"\u2013%d" : L"+%d", (Int)(sum.sum + 0.5f));
		const Int wide = UAFloat_measure(sum.text, t, size);
		// the loss at the right end of the bar, what comes back at the left one: neither lies on the bar, its plates or the money above
		const Real up = (4.0f * in + 9.0f * min(1.0f, quiet / STAYS)) * k;
		UAFloat_write(sum.text, lost ? s.right + 9.0f * k : s.left - 9.0f * k - wide, s.y - up, lost ? RED : GREEN, alpha, lost ? 0.35f * max(0.0f, 1.0f - quiet / 300.0f) : 0.25f);
	}
}

UAHealthShown UAHits_health( const Object *obj )
{
	UAHealthShown out = { 0.0f, 0.0f };
	const BodyModuleInterface *body = obj ? obj->getBodyModule() : nullptr;
	if (!body)
		return out;
	const UnsignedInt ms = timeGetTime();
	const Real now = body->getHealth(), most = body->getMaxHealth();
	if (s_of != obj->getID() || ms - s_ms > 1000 || fabsf(most - s_most) > 0.5f)
	{
		s_of = obj->getID();
		s_shown = s_last = now;
		s_most = most;
		s_back = s_gained = 0.0f;
		s_ms = s_since = ms;
	}
	const Real dt = (ms - s_ms) / 1000.0f;
	s_ms = ms;
	if (now - s_last < most * 0.04f)			// a repair at one stroke is told over the battle, it does not go on
		s_gained += max(0.0f, now - s_last);
	s_last = now;
	// what comes back in a second, over the last second
	if (ms - s_since >= 1000)
	{
		s_back = s_gained * 1000.0f / (ms - s_since);
		s_gained = 0.0f;
		s_since = ms;
	}
	// most of the way in a fifth of a second, the end of it calmly
	const Real away = now - s_shown, step = max(fabsf(away) * min(1.0f, 9.0f * dt), most * 0.04f * dt);
	s_shown = fabsf(away) <= step ? now : s_shown + (away > 0.0f ? step : -step);
	out.now = s_shown;
	out.back = s_back;
	return out;
}

UAPulse UAHits_pulse( Int slot, const Object *obj, Int value, Int more )
{
	const Real LIGHT = 900.0f;
	Pulse& p = s_pulses[slot];
	const UnsignedInt ms = timeGetTime();
	if (p.of != obj->getID() || ms - p.ms > 1000)
	{
		p.of = obj->getID();
		p.value = value; p.more = more;
		p.shown = (Real)value;
		p.changed = ms - 10000;
	}
	else if (value != p.value || more != p.more)
	{
		p.better = value + more >= p.value + p.more;
		p.value = value; p.more = more;
		p.changed = ms;
	}
	const Real dt = (ms - p.ms) / 1000.0f, away = value - p.shown;
	p.shown = fabsf(away) < 0.5f ? (Real)value : p.shown + away * min(1.0f, 11.0f * dt);
	p.ms = ms;
	UAPulse out;
	out.value = (Int)floorf(p.shown + 0.5f);
	out.more = more;
	out.better = p.better;
	const Real quiet = (Real)(ms - p.changed);
	out.light = quiet < LIGHT ? 1.0f - quiet / LIGHT : 0.0f;
	return out;
}

void UAHits_reset()
{
	for (std::unordered_map<ObjectID, Seen>::iterator it = s_seen.begin(); it != s_seen.end(); ++it)
	{
		drop(it->second.sums[LOST]);
		drop(it->second.sums[BACK]);
	}
	s_seen.clear();
	s_of = INVALID_ID;
	for (Pulse& p : s_pulses)
		p.of = INVALID_ID;
}
