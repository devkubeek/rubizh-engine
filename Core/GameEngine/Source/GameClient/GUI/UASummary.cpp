// UA build: the summary after a battle, see UASummary.h

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/ScoreKeeper.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/Image.h"
#include "GameClient/UABars.h"
#include "GameClient/UAHistory.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UAMoment.h"
#include "GameClient/UAMoney.h"
#include "GameClient/UAScenes.h"
#include "GameClient/UASummary.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UATrench.h"

#include <algorithm>
#include <map>
#include <vector>

namespace
{
	using namespace uakit;

	enum { CELLS = 24 };
	const UnsignedInt EVERY = 4 * LOGICFRAMES_PER_SECOND;
	enum { WEST = 0x4e8af0, EAST = 0xde4a38, WEST_TEXT = 0xa9c9ff, EAST_TEXT = 0xffb39c };

	struct Sample { UnsignedInt frame; Real west; };					///< share of the ground that the West holds
	struct Turn { UnsignedInt frame; Int place, side; };			///< a trench has got another holder: 0 upper, 1 middle, 2 lower
	struct Fighter { const ThingTemplate *kind; Int player, kills; UnsignedInt died; };

	std::vector<Sample> s_front;
	std::vector<Turn> s_turns;
	std::vector<Int> s_holders;
	std::map<ObjectID, Fighter> s_fighters;
	UnsignedInt s_looked = 0, s_seen = 0;
	Bool s_begun = FALSE;

	// kept for the screen: by then the players and the objects of the match are gone
	struct Best { const Image *picture = nullptr; UnicodeString name, owner; Int kills = 0; UnsignedInt died = 0; Bool own = FALSE; } s_best;
	struct Other { UnicodeString name; Int kills; };
	std::vector<Other> s_others;		///< the second and the third
	UnsignedInt s_end = 0;

	void forget()
	{
		s_front.clear();
		s_turns.clear();
		s_holders.clear();
		s_fighters.clear();
		s_best = Best();
		s_others.clear();
		s_begun = FALSE;
	}

	/// a smaller number than before: another match, or an older save of this one
	void sameMatch()
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		if (now < s_seen)
			forget();
		s_seen = now;
	}

	Bool sameSide( const Player *a, const Player *b )
	{
		if (!a || !b)
			return FALSE;
		const Int side = UAHud_side(a);
		return a == b || (side ? side == UAHud_side(b) : a->getRelationship(b->getDefaultTeam()) == ALLIES);
	}

	/// Every place of the ground belongs to the side that has something nearer to it: a base, a trench or troops. The trenches count once more
	/// by themselves: one of three in a row hardly moves the middle between the sides, but it is what everybody fights for
	Real westShare()
	{
		struct Source { Real x, y, more, count; };
		static std::vector<Source> s_from[2], s_crowds[2];
		Region3D world;
		TheTerrainLogic->getExtent(&world);
		const Real wide = world.hi.x - world.lo.x, high = world.hi.y - world.lo.y;
		for (Int i = 0; i < 2; ++i)
		{
			s_from[i].clear();
			s_crowds[i].clear();
			for (Real y : { 0.28f, 0.5f, 0.72f })
				s_from[i].push_back({ world.lo.x + wide * (i ? 0.93f : 0.07f), world.lo.y + high * y, 0.0f, 0.0f });
		}
		const UATrenchPlace *places = nullptr;
		const Int count = UATrench_all(&places);
		for (Int i = 0; i < count; ++i)
			if (places[i].holder == 1 || places[i].holder == 2)
				s_from[places[i].holder - 1].push_back({ places[i].at.x, places[i].at.y, 0.0f, 0.0f });
		const Real TOGETHER = 240.0f, FEW = 420.0f, MANY = 8.0f;		// one scout does not turn the map
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			const Int side = UAHud_sideOfObject(obj);
			if ((side != 1 && side != 2) || obj->isEffectivelyDead() || obj->getContainedBy())
				continue;
			const Int troop = UABars_troopOf(obj);
			if (troop == UATROOP_NONE || troop == UATROOP_AIRCRAFT || troop == UATROOP_DRONE)
				continue;
			const Coord3D *at = obj->getPosition();
			std::vector<Source>& all = s_crowds[side - 1];
			Source *best = nullptr;
			for (Source& c : all)
				if (fabsf(c.x - at->x) < TOGETHER && fabsf(c.y - at->y) < TOGETHER)
				{
					best = &c;
					break;
				}
			if (!best)
			{
				all.push_back({ at->x, at->y, 0.0f, 0.0f });
				best = &all.back();
			}
			best->x += (at->x - best->x) / (best->count + 1.0f);
			best->y += (at->y - best->y) / (best->count + 1.0f);
			best->count += 1.0f;
		}
		for (Int i = 0; i < 2; ++i)
			for (Source c : s_crowds[i])
			{
				c.more = FEW * max(0.0f, 1.0f - c.count / MANY);
				s_from[i].push_back(c);
			}
		Int west = 0;
		for (Int y = 0; y < CELLS; ++y)
			for (Int x = 0; x < CELLS; ++x)
			{
				const Real wx = world.lo.x + wide * (x + 0.5f) / CELLS, wy = world.lo.y + high * (y + 0.5f) / CELLS;
				Real nearest[2] = { 1e9f, 1e9f };
				for (Int i = 0; i < 2; ++i)
					for (const Source& s : s_from[i])
						nearest[i] = min(nearest[i], sqrtf((s.x - wx) * (s.x - wx) + (s.y - wy) * (s.y - wy)) + s.more);
				west += nearest[0] < nearest[1];
			}
		Int held[2] = { 0, 0 };
		for (Int i = 0; i < count; ++i)
			if (places[i].holder == 1 || places[i].holder == 2)
				++held[places[i].holder - 1];
		const Real ground = (Real)west / (CELLS * CELLS);
		return held[0] + held[1] == 0 ? ground : 0.5f * ground + 0.5f * held[0] / (held[0] + held[1]);
	}

	void watchTrenches( UnsignedInt now )
	{
		const UATrenchPlace *places = nullptr;
		const Int count = UATrench_all(&places);
		if ((Int)s_holders.size() != count)
		{
			s_holders.clear();
			for (Int i = 0; i < count; ++i)
				s_holders.push_back(places[i].holder);
			return;
		}
		Region3D world;
		TheTerrainLogic->getExtent(&world);
		for (Int i = 0; i < count; ++i)
		{
			const Int was = s_holders[i], is = places[i].holder;
			if (was == is)
				continue;
			s_holders[i] = is;
			const Real v = (places[i].at.y - world.lo.y) / max(1.0f, world.hi.y - world.lo.y);
			const Int gains = is ? is : was ? 3 - was : 0;			// a ruin is a gain of the other side
			if (gains)
				s_turns.push_back({ now, v > 0.62f ? 0 : v < 0.38f ? 2 : 1, gains });
		}
	}

	const Fighter *bestOf( const Player *me )
	{
		const Fighter *best = nullptr;
		for (const std::pair<const ObjectID, Fighter>& f : s_fighters)
		{
			const Player *owner = ThePlayerList->getNthPlayer(f.second.player);
			if (!sameSide(me, owner))
				continue;
			// as good as another one: the own one
			if (!best || f.second.kills > best->kills || (f.second.kills == best->kills && owner == me && ThePlayerList->getNthPlayer(best->player) != me))
				best = &f.second;
		}
		return best;
	}

	UnicodeString clock( UnsignedInt frame )
	{
		const Int s = frame / LOGICFRAMES_PER_SECOND;
		UnicodeString t;
		t.format(L"%d:%02d", s / 60, s % 60);
		return t;
	}

	/// a line that has never moved says nothing
	Bool moved()
	{
		Real least = 1.0f, most = 0.0f;
		for (const auto& f : s_front)
		{
			least = min(least, f.west);
			most = max(most, f.west);
		}
		return !s_turns.empty() || most - least > 0.03f;
	}

	/// most of a match is fought in the middle third of the map, so that third gets most of the height; both ends stay where they are
	Real shown( Real west )
	{
		const Real d = (west - 0.5f) * 2.0f;
		return 0.5f + 0.5f * (d < 0.0f ? -1.0f : 1.0f) * powf(min(1.0f, fabsf(d)), 0.55f);
	}

	void drawFront( Real x, Real y, Real w, Real h )
	{
		text("sumfront", UnicodeString(UA_T(L"\u042f\u043a \u0440\u0443\u0445\u0430\u0432\u0441\u044f \u0444\u0440\u043e\u043d\u0442", L"How the front moved")), TITLE, 20.0f, x, y - 58.0f, 400.0f, 28.0f, -1, rgb(TEXT));
		const Real whole = (Real)max(1u, s_end);
		// a strip for every step: West from below, East from above, the line between them
		const Int steps = max(60, px(w) / 2);
		size_t n = 0;
		Real before = -1.0f;
		const Int x0 = left() + px(x), top_ = top() + px(y), wide = px(w), high = px(h), line = max(2, px(2.0f));
		for (Int i = 0; i < steps; ++i)
		{
			const Real frame = whole * (i + 0.5f) / steps;
			while (n + 1 < s_front.size() && (Real)s_front[n + 1].frame <= frame)
				++n;
			Real v = s_front[n].west;
			if (n + 1 < s_front.size() && frame > (Real)s_front[n].frame)
				v += (s_front[n + 1].west - v) * (frame - s_front[n].frame) / max(1.0f, (Real)(s_front[n + 1].frame - s_front[n].frame));
			const Int a = x0 + wide * i / steps, b = x0 + wide * (i + 1) / steps, at = top_ + (Int)(high * (1.0f - shown(v)));
			TheDisplay->drawFillRect(a, top_, b - a, at - top_, rgb(EAST, 165));
			TheDisplay->drawFillRect(a, at, b - a, top_ + high - at, rgb(WEST, 190));
			const Int from = before < 0.0f ? at : min(at, (Int)before), to = before < 0.0f ? at : max(at, (Int)before);
			TheDisplay->drawFillRect(a, from - line / 2, b - a, to - from + line, rgb(0xffe1a0));
			before = (Real)at;
		}
		// The trenches that changed hands: as many as have room for their names. The last ones decided the match, so they go first
		const wchar_t *const NAMES[3] = { UA_T(L"\u0412\u0435\u0440\u0445\u043d\u0456\u0439 \u043e\u043a\u043e\u043f", L"Upper trench"), UA_T(L"\u041e\u043a\u043e\u043f \u0443 \u0446\u0435\u043d\u0442\u0440\u0456", L"Middle trench"), UA_T(L"\u041d\u0438\u0436\u043d\u0456\u0439 \u043e\u043a\u043e\u043f", L"Lower trench") };
		const Real ROOM = 138.0f;
		std::vector<Real> used;
		for (Int i = (Int)s_turns.size() - 1; i >= 0 && used.size() < 6; --i)
		{
			const Turn& t = s_turns[i];
			const Real at = x + w * min(1.0f, t.frame / whole);
			Bool free_ = TRUE;
			for (Real u : used)
				free_ = free_ && fabsf(u - at) >= ROOM;
			if (!free_)
				continue;
			char key[2][16];
			snprintf(key[0], sizeof(key[0]), "sumturn%d", (Int)used.size());
			snprintf(key[1], sizeof(key[1]), "sumwhen%d", (Int)used.size());
			used.push_back(at);
			fill(at - 1.0f, y, 2.0f, h, rgb(AMBER, 200));
			const Real label = max(x, min(x + w - ROOM, at - ROOM * 0.5f));
			const Int align = label > at - ROOM * 0.5f + 0.5f ? -1 : label < at - ROOM * 0.5f - 0.5f ? 1 : 0;
			text(key[0], UnicodeString(NAMES[t.place]), BODY, 16.0f, label, y - 25.0f, ROOM, 22.0f, align, rgb(t.side == 1 ? WEST_TEXT : EAST_TEXT));
			text(key[1], clock(t.frame), BODY, 16.0f, label, y + h + 3.0f, ROOM, 22.0f, align, rgb(TEXT));
		}
	}

	/// who has done nothing at all gets no line; when nobody has destroyed anything the lines show the money
	Bool hasLine( const UABattleRow& r )
	{
		return r.own || r.killed || r.lost || r.razed || r.earned;
	}

	/// lines of the longer side
	Int linesOf( const UABattle& battle )
	{
		Int n[2] = { battle.guns[0] > 0, battle.guns[1] > 0 };
		for (const UABattleRow& r : battle.rows)
			n[r.side ? 1 : 0] += hasLine(r);
		return max(n[0], n[1]);
	}

	void drawPlayers( const UABattle& battle, Real x, Real y, Real w, Real low )
	{
		const std::vector<UABattleRow>& rows = battle.rows;
		std::vector<const UABattleRow *> sides[2];
		Int killed[2] = { battle.guns[0], battle.guns[1] }, earned[2] = { 0, 0 };
		for (const UABattleRow& r : rows)
		{
			const Int s = r.side ? 1 : 0;
			killed[s] += r.killed;
			earned[s] += r.earned;
			if (hasLine(r))
				sides[s].push_back(&r);
		}
		// last on each side: what no player has destroyed, so that the lines add up to the score
		static UABattleRow s_guns[2];
		for (Int s = 0; s < 2; ++s)
			if (battle.guns[s] > 0)
			{
				s_guns[s] = UABattleRow();
				s_guns[s].side = s;
				s_guns[s].killed = battle.guns[s];
				s_guns[s].name = UA_T(L"\u041e\u043a\u043e\u043f\u0438 \u0439 \u0433\u0430\u0440\u043c\u0430\u0442\u0438 \u0431\u0430\u0437\u0438", L"Trenches and base guns");
				sides[s].push_back(&s_guns[s]);
			}
		const Bool byMoney = killed[0] + killed[1] == 0;
		if (byMoney && earned[0] + earned[1] == 0)
			return;
		const Int most = max(1, [&] { Int m = 0; for (const std::vector<const UABattleRow *>& side : sides) for (const UABattleRow *r : side) m = max(m, byMoney ? r->earned : r->killed); return m; }());
		text("sumwho", UnicodeString(byMoney ? UA_T(L"\u0425\u0442\u043e \u0441\u043a\u0456\u043b\u044c\u043a\u0438 \u0437\u0430\u0440\u043e\u0431\u0438\u0432", L"Who earned how much") : UA_T(L"\u0425\u0442\u043e \u0441\u043a\u0456\u043b\u044c\u043a\u0438 \u0437\u043d\u0438\u0449\u0438\u0432", L"Who destroyed how much")), TITLE, 20.0f, x, y, 340.0f, 30.0f, -1, rgb(TEXT));
		const Real mid = x + w * 0.5f, NAME_W = 250.0f, half = w * 0.5f - NAME_W - 6.0f;
		auto sum = []( Int v, const wchar_t *sign )
		{
			UnicodeString t;
			if (v >= 1000)
				t.format(L"%ls%d %03d", sign, v / 1000, v % 1000);
			else
				t.format(L"%ls%d", sign, v);
			return t;
		};
		if (!byMoney)
		{
			UnicodeString a, b;
			a.format(L"%d", killed[0]);
			b.format(L"%d", killed[1]);
			text("sumwest", a, TITLE, 30.0f, mid - 130.0f, y - 6.0f, 116.0f, 38.0f, 1, rgb(WEST_TEXT));
			text("sumeast", b, TITLE, 30.0f, mid + 14.0f, y - 6.0f, 116.0f, 38.0f, -1, rgb(EAST_TEXT));
			text("sumcolon", UnicodeString(L":"), TITLE, 24.0f, mid - 10.0f, y - 6.0f, 20.0f, 36.0f, 0, rgb(TEXT));
		}
		const Real first = y + 42.0f;
		const size_t lines = max(sides[0].size(), sides[1].size());
		if (lines == 0)
			return;
		const Real rowH = min(104.0f, (low - 8.0f - first) / lines), body = min(rowH, 62.0f), barH = min(48.0f, body - 8.0f);
		const Bool large = rowH >= 62.0f;		// few lines: they fill the page
		const Bool two = rowH >= 44.0f;
		for (Int s = 0; s < 2; ++s)
			for (size_t i = 0; i < sides[s].size(); ++i)
			{
				const UABattleRow& r = *sides[s][i];
				const Real ry = first + rowH * i, by = ry + (body - barH) * 0.5f;
				char key[3][16];
				for (Int k = 0; k < 3; ++k)
					snprintf(key[k], sizeof(key[k]), "sum%c%d%d", "nvd"[k], s, (Int)i);
				const Int value = byMoney ? r.earned : r.killed;
				const wchar_t *sign = UAMoney_sign(battle.rubizh && r.side ? 2 : 1);
				if (value > 0)
				{
					const Real long_ = max(3.0f, half * value / most), bx = s ? mid + 3.0f : mid - 3.0f - long_;
					if (r.own)
						fill(bx - 2.0f, by - 2.0f, long_ + 4.0f, barH + 4.0f, rgb(BRIGHT));
					fill(bx, by, long_, barH, rgb(s ? EAST : WEST));
					const UnicodeString v = sum(value, byMoney ? sign : L"");
					const Real need = byMoney ? 92.0f : 54.0f;		// beside a bar that is too short for it
					if (long_ >= need)
						text(key[1], v, TITLE, 22.0f, s ? bx + 10.0f : bx, by, long_ - 10.0f, barH, s ? -1 : 1, rgb(TEXT));
					else
						text(key[1], v, TITLE, 22.0f, s ? bx + long_ + 8.0f : bx - 108.0f, by, 100.0f, barH, s ? -1 : 1, rgb(TEXT));
				}
				const Real fx = s ? x + w - FLAG_W : x;
				const Real beside = flag(r.army, fx, ry + (body - FLAG_H) * 0.5f) ? FLAG_W + 12.0f : 0.0f;
				const Real tx = s ? x + w - NAME_W : x + beside, tw = NAME_W - beside;
				UnicodeString more;
				if (two)
				{
					if (byMoney)
						more = r.army;
					else if (r.lost > 0 && r.earned > 0)
						more.format(UA_T(L"\u0432\u0442\u0440\u0430\u0442\u0438\u0432 %d, %ls", L"lost %d, %ls"), r.lost, sum(r.earned, sign).str());
					else if (r.lost > 0)
						more.format(UA_T(L"\u0432\u0442\u0440\u0430\u0442\u0438\u0432 %d", L"lost %d"), r.lost);
					else if (r.earned > 0)
						more.format(UA_T(L"\u0437\u0430\u0440\u043e\u0431\u0438\u0432 %ls", L"earned %ls"), sum(r.earned, sign).str());
					text(key[2], more, BODY, large ? 18.0f : 16.0f, tx, ry + (large ? 32.0f : 26.0f), tw, 24.0f, s ? 1 : -1, rgb(0xd6dac9));
				}
				text(key[0], r.name, STRONG, large ? 21.0f : 18.0f, tx, !two ? ry : more.isEmpty() ? ry + (body - 30.0f) * 0.5f : ry + 1.0f, tw, !two ? rowH : large ? 30.0f : 25.0f, s ? 1 : -1, r.own ? rgb(BRIGHT) : rgb(TEXT));
			}
	}

	void drawBest( Real x, Real y, Real w, Real low )
	{
		const Real h = low - y - 8.0f, texts = h > 440.0f ? 168.0f + (s_others.empty() ? 0.0f : 34.0f + 26.0f * s_others.size()) : 176.0f, picH = max(w * 0.45f, min(w * 0.86f, h - texts));
		fill(x, y, w, h, rgb(0x0a0e08, 224));
		if (s_best.picture)
		{
			// the whole width, its middle: portraits are not all of one shape
			const Real iw = (Real)max(1, s_best.picture->getImageWidth()), ih = (Real)max(1, s_best.picture->getImageHeight()), dh = max(picH, w * ih / iw), dw = dh * iw / ih;
			IRegion2D clip;
			clip.lo.x = left() + px(x); clip.lo.y = top() + px(y); clip.hi.x = left() + px(x + w); clip.hi.y = top() + px(y + picH);
			TheDisplay->setClipRegion(&clip);
			const Int ix = left() + px(x + (w - dw) * 0.5f), iy = top() + px(y + (picH - dh) * 0.5f);
			TheDisplay->drawImage(s_best.picture, ix, iy, ix + px(dw), iy + px(dh));
			TheDisplay->enableClipping(FALSE);
		}
		const Real tx = x + 20.0f, tw = w - 40.0f;
		Real ty = y + picH + 14.0f;
		text("sumbest", UnicodeString(UA_T(L"\u041d\u0430\u0439\u043a\u0440\u0430\u0449\u0438\u0439 \u0443 \u0431\u043e\u044e", L"Best in the battle")), BODY, 16.0f, tx, ty, tw, 22.0f, -1, rgb(BRIGHT));
		text("sumbestname", s_best.name, TITLE, 28.0f, tx, ty + 22.0f, tw, 40.0f, -1, rgb(TEXT));
		UnicodeString line;
		line.format(UA_T(L"\u0417\u043d\u0438\u0449\u0435\u043d\u043e: %d", L"Destroyed: %d"), s_best.kills);
		text("sumbestkills", line, STRONG, 20.0f, tx, ty + 66.0f, tw, 28.0f, -1, rgb(TEXT));
		if (s_best.died)
			line.format(UA_T(L"\u0412\u0442\u0440\u0430\u0447\u0435\u043d\u043e \u043e %ls", L"Lost at %ls"), clock(s_best.died).str());
		else
			line = UA_T(L"\u0423 \u0441\u0442\u0440\u043e\u044e \u0434\u043e \u043a\u0456\u043d\u0446\u044f", L"Still fighting at the end");
		if (!s_best.own && !s_best.owner.isEmpty())
		{
			line.concat(L", ");
			line.concat(s_best.owner);
		}
		text("sumbestfate", line, BODY, 16.0f, tx, ty + 98.0f, tw, 24.0f, -1, rgb(0xd6dac9));
		if (h <= 440.0f || s_others.empty())
			return;
		text("sumothers", UnicodeString(UA_T(L"\u0429\u0435 \u0434\u043e\u0431\u0440\u0435 \u0431\u0438\u043b\u0438\u0441\u044f", L"Also fought well")), BODY, 16.0f, tx, ty + 134.0f, tw, 22.0f, -1, rgb(BRIGHT));
		for (Int i = 0; i < (Int)s_others.size(); ++i)
		{
			char key[2][16];
			snprintf(key[0], sizeof(key[0]), "sumother%d", i);
			snprintf(key[1], sizeof(key[1]), "sumotherk%d", i);
			UnicodeString kills;
			kills.format(L"%d", s_others[i].kills);
			text(key[0], s_others[i].name, STRONG, 18.0f, tx, ty + 158.0f + 26.0f * i, tw - 50.0f, 24.0f, -1, rgb(TEXT));
			text(key[1], kills, STRONG, 18.0f, tx + tw - 50.0f, ty + 158.0f + 26.0f * i, 50.0f, 24.0f, 1, rgb(TEXT));
		}
	}
}

void UASummary_update()
{
	if (!TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() || !TheTerrainLogic || !UAHud_on() || !UAHud_fixedCamera() || UAMoment_end())
		return;
	sameMatch();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (s_begun && now < s_looked + EVERY)
		return;
	s_looked = now;
	watchTrenches(now);
	const Real west = westShare(), last = s_front.empty() ? west : s_front.back().west;
	s_front.push_back({ now, s_begun ? last + (west - last) * 0.35f : west });		// it moves, it does not jump
	s_begun = TRUE;
}

void UASummary_killed( const Object *killer, const Object *victim )
{
	if (!TheGameLogic || !killer || !victim || UABars_troopOf(killer) == UATROOP_NONE || !killer->getControllingPlayer())
		return;
	// the same things as in the score (ScoreKeeper::addObjectDestroyed), or a tank would destroy more than its player
	if (!TheGameLogic->isScoringEnabled() || victim->isKindOf(KINDOF_STRUCTURE) || !(victim->isKindOf(KINDOF_INFANTRY) || victim->isKindOf(KINDOF_VEHICLE))
			|| !(victim->isKindOf(KINDOF_SCORE) || victim->isKindOf(KINDOF_SCORE_DESTROY)) || victim->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return;
	sameMatch();
	Fighter& f = s_fighters[killer->getID()];
	if (f.kills == 0)
	{
		f.kind = killer->getTemplate();
		f.died = 0;
	}
	f.player = killer->getControllingPlayer()->getPlayerIndex();
	++f.kills;
}

void UASummary_died( const Object *victim )
{
	const std::map<ObjectID, Fighter>::iterator f = victim ? s_fighters.find(victim->getID()) : s_fighters.end();
	if (f != s_fighters.end())
		f->second.died = max(1u, TheGameLogic->getFrame());
}

Int UASummary_lost( const Player *who, Int *guns )
{
	Int all = 0;
	*guns = 0;
	for (Int i = 0; who && i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (!p || p == who)
			continue;
		const Int n = p->getScoreKeeper()->uaUnitsDestroyedOf(who->getPlayerIndex());
		all += n;
		if (!p->isPlayableSide() || p->isPlayerObserver())
			*guns += n;
	}
	return all;
}

void UASummary_side( Int *killed, Int *lost )
{
	*killed = *lost = 0;
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	for (Int i = 0; me && i < ThePlayerList->getPlayerCount(); ++i)
	{
		const Player *p = ThePlayerList->getNthPlayer(i);
		Int guns = 0;
		if (p && p->isPlayableSide() && !p->isPlayerObserver())
			*(sameSide(me, p) ? lost : killed) += UASummary_lost(p, &guns);
	}
}

Bool UASummary_best( UnicodeString *name, Int *kills )
{
	const Fighter *best = ThePlayerList && ThePlayerList->getLocalPlayer() ? bestOf(ThePlayerList->getLocalPlayer()) : nullptr;
	if (!best || !best->kind)
		return FALSE;
	*name = best->kind->getDisplayName();
	*kills = best->kills;
	return TRUE;
}

void UASummary_take( const UABattle& battle )
{
	const UnsignedInt now = TheGameLogic->getFrame();
	s_end = UAMoment_fallFrame() ? UAMoment_fallFrame() : now;
	if (now < s_seen)			// what was watched belongs to another match
		forget();
	s_best = Best();
	s_others.clear();
	const Player *me = ThePlayerList->getLocalPlayer();
	const Fighter *best = me ? bestOf(me) : nullptr;
	if (best && best->kind)
	{
		Player *owner = ThePlayerList->getNthPlayer(best->player);
		s_best.picture = best->kind->getSelectedPortraitImage() ? best->kind->getSelectedPortraitImage() : best->kind->getButtonImage();
		s_best.name = best->kind->getDisplayName();
		s_best.owner = owner ? owner->getPlayerDisplayName() : UnicodeString();
		s_best.own = owner == me;
		s_best.kills = best->kills;
		s_best.died = best->died;
		std::vector<const Fighter *> more;
		for (const std::pair<const ObjectID, Fighter>& f : s_fighters)
			if (&f.second != best && f.second.kind && sameSide(me, ThePlayerList->getNthPlayer(f.second.player)))
				more.push_back(&f.second);
		std::stable_sort(more.begin(), more.end(), []( const Fighter *a, const Fighter *b ) { return a->kills > b->kills; });
		for (Int i = 0; i < min(2, (Int)more.size()); ++i)
			s_others.push_back({ more[i]->kind->getDisplayName(), more[i]->kills });
	}
	// the side whose headquarters has fallen holds nothing any more
	if (const Int result = UAMoment_result())
		if (const Int side = UAHud_side(me))
			if (!s_front.empty() && UAMoment_fallFrame() && !UAMoment_gaveUpLast())
				s_front.push_back({ s_end, (side == 1) == (result > 0) ? 1.0f : 0.0f });
	s_seen = 0xffffffffu;			// the next match begins anew
}

void UASummary_title( Bool won, Real *x, Real *y, Real *w, Real *h, Real *width )
{
	const Real wide = won ? 394.0f : 344.0f;
	*x = (Real)(left() + px(48.0f));
	*y = (Real)(top() + px(25.0f));
	*w = (Real)px(wide);
	*h = (Real)px(81.0f);
	if (width)
		*width = wide;
}

void UASummary_draw( const UABattle& battle, Real low )
{
	const Image *word = battle.won && TheMappedImageCollection ? TheMappedImageCollection->findImageByName(AsciiString(battle.won > 0 ? "UA_Victory" : "UA_Defeat")) : nullptr;
	const Real X = 48.0f;
	Real after = X + 300.0f, painted = 0.0f;
	if (battle.won && UAMoment_title(&painted))
		after = X + painted + 30.0f;
	else if (word)
	{
		// the picture has room for the shadow round the word; the word itself (its left and right edge of 1024) stands on the edge of the page
		// one pair for each language in the order of UALang.h, printed by tools/language/pictures.py
		static const Int EDGES[2][UALANG_COUNT][2] = { { { 156, 880 }, { 236, 800 }, { 145, 868 }, { 239, 791 }, { 195, 828 }, { 192, 835 }, { 192, 830 }, { 139, 884 } },
			{ { 104, 930 }, { 178, 848 }, { 108, 913 }, { 188, 837 }, { 50, 966 }, { 182, 841 }, { 228, 795 }, { 155, 868 } } };
		const Int *edge = EDGES[battle.won > 0 ? 1 : 0][UALang_now()];
		const Real h = 122.0f, w = h * word->getImageWidth() / max(1, word->getImageHeight()), k = w / 1024.0f;
		const Int x0 = left() + px(X - edge[0] * k), y0 = top() + px(3.0f);
		TheDisplay->drawImage(word, x0, y0, x0 + px(w), y0 + px(h));
		after = X + (edge[1] - edge[0]) * k + 30.0f;
	}
	else
		after = X + text("scoretitle", UnicodeString(battle.won > 0 ? UA_T(L"\u041f\u0415\u0420\u0415\u041c\u041e\u0413\u0410", L"VICTORY") : battle.won < 0 ? UA_T(L"\u041f\u041e\u0420\u0410\u0417\u041a\u0410", L"DEFEAT") : UA_T(L"\u0411\u0406\u0419 \u0417\u0410\u0412\u0415\u0420\u0428\u0415\u041d\u041e", L"BATTLE OVER")),
			TITLE, 46.0f, X, 30.0f, 560.0f, 58.0f, -1, battle.won < 0 ? rgb(0xffb39c) : rgb(BRIGHT), TRUE) + 28.0f;
	text("scoretime", clock(battle.seconds * LOGICFRAMES_PER_SECOND), TITLE, 36.0f, after, 26.0f, 200.0f, 44.0f, -1, rgb(TEXT));
	Int count[2] = { 0, 0 };
	for (const UABattleRow& r : battle.rows)
		++count[r.side ? 1 : 0];
	UnicodeString line;
	if (battle.rubizh)
		line.format(UA_T(L"\u0420\u0443\u0431\u0456\u0436, %d \u043d\u0430 %d", L"Rubizh, %d against %d"), count[0], count[1]);
	else
		line.format(UA_T(L"%d \u043d\u0430 %d", L"%d against %d"), count[0], count[1]);
	text("scoremap", line, BODY, 16.0f, after, 68.0f, 320.0f, 22.0f, -1, rgb(0xd6dac9));

	const Bool hero = s_best.kills > 0, front = battle.rubizh && s_front.size() >= 3 && s_end > 0 && moved();
	const Real CARD = 330.0f, w = hero ? 1280.0f - 2.0f * X - CARD - 36.0f : 1280.0f - 2.0f * X;
	const Bool tight = low < 560.0f;		// the chat of a local network is below
	Real y = 122.0f;
	if (front)
	{
		// what the lines of the players do not need, the front gets
		const Real gap = tight ? 26.0f : 44.0f, h = tight ? 44.0f : min(200.0f, max(76.0f, low - 8.0f - y - 58.0f - gap - 42.0f - 92.0f * linesOf(battle)));
		drawFront(X, y + 58.0f, w, h);
		y += 58.0f + h + gap;
	}
	drawPlayers(battle, X, y, w, low);
	if (hero)
		drawBest(1280.0f - X - CARD, 122.0f, CARD, low);
}
