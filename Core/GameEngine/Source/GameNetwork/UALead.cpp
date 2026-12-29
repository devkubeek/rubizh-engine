// UA build: see UALead.h.
// Note to one player, four a second, rides with the packets of the game (port UADIRECT_PORT):
//   u8 2 | u32 own clock | u32 last clock heard from you | u16 ms since then | u32 own step * 256 | s16 ms that your latest step came early | u8 lead
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameNetwork/UALead.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/UADirect.h"
#include "GameNetwork/UARelay.h"

#include <algorithm>
#include <chrono>
#include <mutex>
#include <vector>

namespace
{
	enum { NOTE_EVERY = 250, NOTE = 18, NOTHING = 0x7FFF, KEPT = 256 };	// ms, bytes
	enum { WINDOWS = 40, ENOUGH = 8, CALM = 12 };	///< notes kept: ten seconds. A lead goes down only after three calm ones
	enum { LEAST = 2, MOST = 40 };
	enum { SPIKE = 130, GAPS = 10 };
	const Int STEP_MS = 1000 / LOGICFRAMES_PER_SECOND;
	const Int TOO_EARLY = STEP_MS + 12;				///< ms: so much is spare that one step less still leaves something

	struct Mate
	{
		UnsignedInt ip = 0;
		UnsignedInt came[KEPT] = {}, cameFrame[KEPT] = {};
		Int worst = NOTHING;						///< how early his latest step came here since the last note
		UnsignedInt clock = 0, clockAt = 0;
		Bool heard = FALSE;
		Int way = -1;								///< there and back
		Real ahead = 0.0f;							///< own step minus his, by now
		Bool placed = FALSE;
		std::vector<Int> early;						///< what he said about ours, newest last
	};

	struct Note { UnsignedInt sender, at; unsigned char text[NOTE]; };

	Mate s_mates[MAX_SLOTS];
	Int s_lead = 0;
	UnsignedInt s_deafUntil = 0, s_noteAt = 0, s_calmFrom = 0;
	Real s_pull = 0.0f;
	Int s_gaps[GAPS] = {};								///< the longest time between two pictures in each of the last ten seconds
	UnsignedInt s_lastUpdate = 0;
	UnsignedInt s_wantedAt[KEPT], s_wantedFrame[KEPT], s_sentAt[KEPT], s_sentFrame[KEPT];

	// for the log
	Int s_stops = 0, s_stopMs = 0, s_worstStop = 0, s_orders = 0, s_orderMs = 0;

	std::mutex s_mutex;
	std::vector<Note> s_mail;

	Bool off() { static const Bool s_off = getenv("UA_LEAD_OFF") != nullptr; return s_off || !UARelay_enabled(); }

	UnsignedInt nowMs()
	{
		const UnsignedInt ms = (UnsignedInt)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
		return ms ? ms : 1;
	}

	void put( unsigned char *&p, UnsignedInt v, Int bytes ) { while (bytes--) *p++ = (unsigned char)(v >> (8 * bytes)); }
	UnsignedInt get( const unsigned char *&p, Int bytes ) { UnsignedInt v = 0; while (bytes--) v = v << 8 | *p++; return v; }

	void change( Int lead, UnsignedInt now )
	{
		lead = clamp((Int)LEAST, lead, (Int)MOST);
		if (lead == s_lead)
			return;
		Int way = 0;
		for (Mate& m : s_mates)
		{
			way = max(way, m.way);
			for (Int& e : m.early)					// what was said counts for the new lead too
				e += (lead - s_lead) * STEP_MS;
		}
		s_lead = lead;
		// what they say next is still about the steps that left before
		s_deafUntil = now + way + lead * STEP_MS + NOTE_EVERY;
	}

	/// Two late notes of forty are let go: a longer lead would be felt at every order. For the same reason it never covers more than
	/// SPIKE beyond the usual, a stream that waits for a lost packet is that late; only own hitches are covered whole, the others
	/// shall not stand still because of this computer.
	Int needOf( const Mate& m )
	{
		std::vector<Int> v = m.early;
		std::sort(v.begin(), v.end());
		const Int least = v[v.size() >= WINDOWS / 2 ? 2 : v.size() >= ENOUGH ? 1 : 0];
		Int gap = 0;
		for (Int g : s_gaps)
			gap = max(gap, g);
		return max(least, v[v.size() / 2] - max((Int)SPIKE, gap));
	}

	void read( const Note& n, UnsignedInt frame, Real part )
	{
		for (Mate& m : s_mates)
		{
			if (m.ip == 0 || m.ip != n.sender)
				continue;
			const unsigned char *p = n.text + 1;
			const UnsignedInt clock = get(p, 4), echo = get(p, 4), held = get(p, 2), step = get(p, 4);
			const Int early = (short)get(p, 2);
			if (m.heard && (Int)(clock - m.clock) <= 0)		// overtaken
				return;
			m.clock = clock;
			m.clockAt = n.at;
			m.heard = TRUE;
			if (echo != 0)
			{
				const Int way = (Int)(n.at - echo - held);
				if (way >= 0 && way < 10000)
					m.way = m.way < 0 ? way : way < m.way ? way : m.way + (way - m.way + 7) / 8;		// the shortest says it best
			}
			if (m.way >= 0)
			{
				const Real his = step / 256.0f + (nowMs() - n.at + m.way * 0.5f) / STEP_MS;
				const Real ahead = frame + part - his;
				m.ahead = m.placed ? m.ahead + (ahead - m.ahead) * 0.25f : ahead;
				m.placed = TRUE;
			}
			if (early != NOTHING && (Int)(n.at - s_deafUntil) >= 0)
			{
				m.early.push_back(early);
				if (m.early.size() > WINDOWS)
					m.early.erase(m.early.begin());
			}
			return;
		}
	}

	void decide( UnsignedInt now )
	{
		Int need = NOTHING, calm = WINDOWS;
		for (const Mate& m : s_mates)
			if (m.ip != 0)
			{
				if (m.early.empty())
					return;
				// steps that are late because this computer is behind the others: a longer lead would only let them run further away
				const Int behind = m.placed && m.ahead < -1.0f ? (Int)(-m.ahead * STEP_MS) : 0;
				need = min(need, needOf(m) + behind);
				calm = min(calm, (Int)m.early.size());
			}
		if (need == NOTHING)
			return;
		if (need < 0)
			change(s_lead + min((-need + STEP_MS - 1) / STEP_MS, 6), now);
		else if (need > TOO_EARLY && calm >= CALM && now - s_calmFrom > 1000)
		{
			s_calmFrom = now;
			change(s_lead - (need > 4 * TOO_EARLY ? 2 : 1), now);
		}
	}
}

void UALead_reset( Int first )
{
	for (Mate& m : s_mates)
		m = Mate();
	{
		std::lock_guard<std::mutex> lock(s_mutex);
		s_mail.clear();
	}
	memset(s_wantedFrame, 0xFF, sizeof(s_wantedFrame));	// no step yet: 0 would be taken for the first one
	memset(s_sentFrame, 0xFF, sizeof(s_sentFrame));
	s_pull = 0.0f;
	s_noteAt = s_calmFrom = s_lastUpdate = 0;
	memset(s_gaps, 0, sizeof(s_gaps));
	s_deafUntil = nowMs();
	s_stops = s_stopMs = s_worstStop = s_orders = s_orderMs = 0;
	s_lead = off() ? 0 : first;
}

Int UALead_steps() { return s_lead; }

void UALead_wanted( UnsignedInt frame )
{
	const Int i = frame % KEPT;
	if (s_wantedFrame[i] == frame)
		return;
	s_wantedFrame[i] = frame;
	s_wantedAt[i] = nowMs();
}

void UALead_arrived( Int slot, UnsignedInt frame )
{
	if (slot < 0 || slot >= MAX_SLOTS || s_mates[slot].cameFrame[frame % KEPT] == frame)
		return;
	s_mates[slot].cameFrame[frame % KEPT] = frame;
	s_mates[slot].came[frame % KEPT] = nowMs();
}

void UALead_sent( UnsignedInt frame )
{
	s_sentFrame[frame % KEPT] = frame;
	s_sentAt[frame % KEPT] = nowMs();
}

void UALead_done( UnsignedInt frame )
{
	const UnsignedInt now = nowMs(), i = frame % KEPT;
	if (s_wantedFrame[i] == frame)
	{
		const Int late = (Int)(now - s_wantedAt[i]);
		if (late > STEP_MS)							// shorter ones are not seen
		{
			++s_stops;
			s_stopMs += late;
			s_worstStop = max(s_worstStop, late);
		}
		for (Mate& m : s_mates)
			if (m.ip != 0 && m.cameFrame[i] == frame)
				m.worst = min(m.worst, (Int)(s_wantedAt[i] - m.came[i]));
	}
	if (s_sentFrame[i] == frame)
	{
		++s_orders;
		s_orderMs += (Int)(now - s_sentAt[i]);
	}
}

void UALead_update( UnsignedInt frame, Real part )
{
	if (off() || !TheGameInfo || !TheNetwork)
		return;
	const UnsignedInt now = nowMs();
	static UnsignedInt s_second = 0;
	if (s_second != now / 1000)
	{
		s_second = now / 1000;
		s_gaps[s_second % GAPS] = 0;
	}
	if (s_lastUpdate)
		s_gaps[s_second % GAPS] = max(s_gaps[s_second % GAPS], (Int)min(now - s_lastUpdate, 1000u));
	s_lastUpdate = now;
	std::vector<Note> mail;
	{
		std::lock_guard<std::mutex> lock(s_mutex);
		mail.swap(s_mail);
	}
	for (const Note& n : mail)
		read(n, frame, part);

	Int people = 0;
	Real ahead = 0.0f;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		const GameSlot *slot = TheGameInfo->getConstSlot(i);
		Mate& m = s_mates[i];
		const UnsignedInt ip = slot && slot->isHuman() && slot->getIP() != UARelay_virtualIP() && TheNetwork->isPlayerConnected(i) ? slot->getIP() : 0;
		if (ip != m.ip)
		{
			m = Mate();
			m.ip = ip;
		}
		if (ip != 0 && m.placed && now - m.clockAt < 2000)
		{
			++people;
			ahead += m.ahead;
		}
	}
	if (now - s_noteAt < NOTE_EVERY)
		return;
	s_noteAt = now;
	decide(now);

	// the others come nearer by themselves too, so half of the way is enough
	ahead = people ? ahead / (people + 1) : 0.0f;
	s_pull = fabsf(ahead) < 0.1f ? 0.0f : ahead > 1.5f ? min(ahead * 0.06f, 0.5f) : clamp(-0.08f, ahead * 0.06f, 0.08f);
	for (Mate& m : s_mates)
	{
		if (m.ip == 0)
			continue;
		unsigned char text[NOTE], *p = text;
		put(p, 2, 1);
		put(p, now, 4);
		put(p, m.heard ? m.clock : 0, 4);
		put(p, m.heard ? min(now - m.clockAt, 65535u) : 0, 2);
		put(p, (UnsignedInt)((frame + part) * 256.0), 4);
		put(p, (UnsignedInt)(m.worst == NOTHING ? NOTHING : clamp(-5000, m.worst, 5000)) & 0xFFFF, 2);
		put(p, s_lead, 1);
		m.worst = NOTHING;
		UARelay_ride(text, NOTE, m.ip, UADIRECT_PORT, UADIRECT_PORT);
	}
}

Real UALead_pull() { return s_pull; }

void UALead_hear( const unsigned char *note, UnsignedInt size, UnsignedInt sender )
{
	if (size != NOTE || note[0] != 2)
		return;
	Note n;
	n.sender = sender;
	n.at = nowMs();
	memcpy(n.text, note, NOTE);
	std::lock_guard<std::mutex> lock(s_mutex);
	if (s_mail.size() < 256)
		s_mail.push_back(n);
}

void UALead_log( char *text, UnsignedInt size )
{
	Real ahead = 0.0f;
	Int way = -1;
	for (const Mate& m : s_mates)
		if (m.ip != 0 && m.placed)
		{
			ahead = m.ahead;
			way = max(way, m.way);
		}
	snprintf(text, size, "an order %d ms, stopped %d times for %d ms, longest %d, ahead of others %.1f steps, way %d ms",
		s_orders ? s_orderMs / s_orders : 0, s_stops, s_stopMs, s_worstStop, ahead, way);
	s_stops = s_stopMs = s_worstStop = s_orders = s_orderMs = 0;
}
