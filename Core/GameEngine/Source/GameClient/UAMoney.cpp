// UA build: dollar and yuan, and the earnings over the battle (UAMoney.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GameUtility.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAMoney.h"
#include "GameClient/UALang.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/PartitionManager.h"

#include <vector>

namespace
{
	enum { DOLLAR = '$', YUAN = 0xa5, ALWAYS_DOLLAR = 0xff04 };	// the last: a sum of the West that stays so for every viewer

	Int s_lobby = 0;		// the side of his seat while he sits in a room
	Int s_side = 0;
	UnsignedInt s_version = 1, s_asked = 0;

	Bool digit( WideChar c ) { return c >= '0' && c <= '9'; }
	Bool blank( WideChar c ) { return c == ' ' || c == 0xa0; }
	Bool gap( WideChar c ) { return c == ' ' || c == 0xa0 || c == '+' || c == '-'; }

	/// "$ 600", "+$20", "350 $", or the sign alone; "A$AP" is a name
	Bool isMoney( const WideChar *t, Int n, Int at )
	{
		Int a = at - 1, b = at + 1;
		while (a >= 0 && gap(t[a])) --a;
		while (b < n && gap(t[b])) ++b;
		return (b < n && digit(t[b])) || (a >= 0 && digit(t[a])) || (a < 0 && b >= n);
	}

	// ---- earnings over the battle ---------------------------------------------------------------------------------------------
	enum Whose { MINE, FRIEND };
	const UnsignedInt JOIN = 1100, LONGEST = 3600, COMES = 200, GOES = 480;		// milliseconds
	UnsignedInt s_stays = 1500;												// the self-test holds them longer, for pictures
	const Real NEAR_BY = 70.0f;													// world: what falls so close is one sum
	enum { MOST = 40 };

	struct Earn
	{
		Coord3D at;
		Int money, points, whose;
		UnicodeString word;
		Color color;
		UnsignedInt born, last;						// the first and the latest that came to it
		DisplayString *text[2];						// the money, the experience
	};
	std::vector<Earn> s_earns;
	Int s_as = 0;			// self-test: 1 or 2 = the sums of this side

	void drop( Earn& e )
	{
		for (DisplayString *&t : e.text)
			if (t)
			{
				TheDisplayStringManager->freeDisplayString(t);
				t = nullptr;
			}
	}

	enum { GOLD = 0xffd040, PALE = 0xcfe3f2, LOSS = 0xff7f66 };

	Color paint( Int rgb, Int alpha ) { return GameMakeColor(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255, alpha); }

	void add( Int money, Int points, const UnicodeString& word, const Coord3D& at, Int whose, Color color )
	{
		if (!TheGameLogic || !TheGameLogic->getDrawIconUI())
			return;
		const UnsignedInt now = timeGetTime();
		for (Earn& e : s_earns)
			if (word.isEmpty() && e.word.isEmpty() && e.whose == whose && now - e.last < JOIN && now - e.born < LONGEST - 1500
				&& (money == 0 || e.money == 0 || (money > 0) == (e.money > 0)) && sqr(e.at.x - at.x) + sqr(e.at.y - at.y) < sqr(NEAR_BY))
			{
				e.money += money;
				e.points += points;
				e.last = now;
				return;
			}
		if (s_earns.size() >= MOST)
		{
			drop(s_earns.front());
			s_earns.erase(s_earns.begin());
		}
		Earn e;
		e.at = at;
		e.money = money; e.points = points; e.whose = whose;
		e.word = word; e.color = color;
		e.born = e.last = now;
		e.text[0] = e.text[1] = nullptr;
		s_earns.push_back(e);
	}

	/// a line with a dark outline, readable over snow, fire and night. y is its middle
	Int measure( DisplayString *&s, const UnicodeString& t, const char *face, Real size )
	{
		if (!s)
			s = TheDisplayStringManager->newDisplayString();
		if (GameFont *font = TheWindowManager->winFindFont(face, max(8, (Int)(0.75f * size + 0.5f)), FALSE))
			s->setFont(font);
		s->setText(t);
		Int w = 0;
		s->getSize(&w, nullptr);
		return w;
	}

	/// letters with a dark outline and a soft light of their own colour round it (0..1)
	void write( DisplayString *s, Real x, Real y, Int rgb, Int alpha, Real light )
	{
		Int w, h;
		s->getSize(&w, &h);
		const Int px = (Int)(x + 0.5f), py = (Int)(y - h * 0.5f + 0.5f), o = max(1, (Int)(1.9f * UAHud_scale() + 0.5f));
		const Color dark = GameMakeColor(12, 9, 4, alpha * 9 / 10), none = GameMakeColor(0, 0, 0, 0);
		if (light > 0.02f)
			for (Int ring = 3; ring >= 1; --ring)			// from the widest to the narrowest
			{
				const Int far_ = o + (Int)(ring * 1.6f * UAHud_scale() + 0.5f), side = far_ * 7 / 10;
				const Color c = paint(rgb, (Int)(alpha * light * 0.24f / ring + 0.5f));
				s->draw(px - far_, py, c, c, 2 * far_, 0);
				s->draw(px, py - far_, c, c, 0, 2 * far_);
				s->draw(px - side, py - side, c, c, 2 * side, 2 * side);
				s->draw(px - side, py + side, c, c, 2 * side, -2 * side);
			}
		const Int d = max(1, o * 7 / 10);
		s->draw(px - o, py, dark, dark, 2 * o, 0);
		s->draw(px, py - o, dark, dark, 0, 2 * o);
		s->draw(px - d, py - d, dark, dark, 2 * d, 2 * d);
		s->draw(px - d, py + d, dark, dark, 2 * d, -2 * d);
		s->draw(px, py + o, dark, none, 0, 0);				// a little heavier below, as if it stood in front of the ground
		s->draw(px, py, paint(rgb, alpha), none, 0, 0);
	}

	/// a sum bursts: short golden sparks fly out and fall. They follow from the place alone, nothing is random
	void sparks( Real x, Real y, Real wide, UnsignedInt age, UnsignedInt seed, Int alpha, Int many )
	{
		const Real FLIES = 760.0f, t = age / FLIES, k = UAHud_scale();
		if (t >= 1.0f)
			return;
		for (Int i = 0; i < many; ++i)
		{
			const Real a = (seed % 97) * 0.13f + i * 2.399f, fast = (0.55f + ((i * 37 + seed) % 10) * 0.05f) * k;
			auto at = [&]( Real t ) -> ICoord2D
			{
				const Real out = 1.0f - (1.0f - t) * (1.0f - t);
				return { (Int)(x + cosf(a) * (wide * 0.4f + 92.0f * fast * out)), (Int)(y + sinf(a) * 58.0f * fast * out + 34.0f * k * t * t) };
			};
			const ICoord2D now = at(t), before = at(max(0.0f, t - 0.09f));
			TheDisplay->drawLine(before.x, before.y, now.x, now.y, max(1.0f, (3.6f - 2.0f * t) * k), paint(i % 3 ? GOLD : 0xfff3c4, (Int)(alpha * (1.0f - t * t))));
		}
	}

	const Image *picture( const char *name ) { return TheMappedImageCollection ? TheMappedImageCollection->findImageByName(name) : nullptr; }

	/// larger sums have larger letters
	Real sizeOf( Int money )
	{
		const Int m = abs(money);
		return m < 100 ? 22.0f : m < 400 ? 27.0f : m < 1000 ? 32.0f : m < 3000 ? 39.0f : 46.0f;
	}

}

const wchar_t *UAMoney_sign( Int side ) { return side == 2 ? L"\u00a5" : side == 1 ? L"\uff04" : L"$"; }

void UAMoney_lobby( Int side )
{
	s_lobby = side;
}

Int UAMoney_side()
{
	const UnsignedInt now = timeGetTime();
	if (now - s_asked < 100 && s_asked != 0)
		return s_side;
	s_asked = now ? now : 1;
	Int side = s_lobby;
	if (TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() && ThePlayerList)
	{
		const Player *p = TheControlBar ? TheControlBar->getObservedPlayer() : nullptr;
		if (!p && TheControlBar)
			p = TheControlBar->getObserverLookAtPlayer();
		if (!p)
			p = ThePlayerList->getLocalPlayer();
		side = UAHud_side(p);
	}
	if (side != s_side)
	{
		if ((side == 2) != (s_side == 2))
			++s_version;
		s_side = side;
	}
	return s_side;
}

UnsignedInt UAMoney_version()
{
	UAMoney_side();
	return s_version;
}

UnicodeString UAMoney_shown( const UnicodeString& text )
{
	const WideChar *t = text.str();
	Int n = 0;
	Bool change = FALSE;
	for (; t[n]; ++n)
		change = change || t[n] == DOLLAR || t[n] == YUAN || t[n] == ALWAYS_DOLLAR || t[n] == 0x2bc || t[n] == 0x2212;
	if (!change)
		return text;
	const Bool east = UAMoney_side() == 2;
	std::vector<WideChar> out;
	out.reserve(n + 1);
	for (Int i = 0; i < n; ++i)
	{
		WideChar c = t[i];
		if (c == 0x2bc)						// the Ukrainian apostrophe: the fonts have the same shape at 2019
			c = 0x2019;
		else if (c == 0x2212)				// minus
			c = 0x2013;
		const Bool sign = c == DOLLAR || c == YUAN || c == ALWAYS_DOLLAR, money = sign && isMoney(t, n, i);
		if (c == ALWAYS_DOLLAR || (c == DOLLAR && money && east))
			c = c == DOLLAR ? YUAN : DOLLAR;
		if (!money)
		{
			out.push_back(c);
			continue;
		}
		// the sign always stands right before the number, whatever the text says: "350 $" and "$ 350" are "$350"
		Int end = (Int)out.size();
		while (end > 0 && blank(out[end - 1]))
			--end;
		if (end > 0 && digit(out[end - 1]))
		{
			Int from = end;
			while (from > 0 && (digit(out[from - 1]) || (from > 1 && (out[from - 1] == '.' || out[from - 1] == ',') && digit(out[from - 2]))
					|| (from > 1 && blank(out[from - 1]) && digit(out[from - 2]) && end - from >= 3 && digit(out[from]) && digit(out[from + 1]) && digit(out[from + 2]) && (end - from == 3 || blank(out[from + 3])))))
				--from;
			out.resize(end);
			out.insert(out.begin() + from, c);
			continue;
		}
		out.push_back(c);
		Int next = i + 1;
		while (next < n && blank(t[next]))
			++next;
		if (next < n && digit(t[next]))
			i = next - 1;
	}
	out.push_back(0);
	return UnicodeString(out.data());
}

void UAMoney_note( Int side, Real x, Real y, Real high, Int alpha )
{
	if (const Image *image = picture(side == 2 ? "UA_MoNoteE" : "UA_MoNoteW"))
	{
		const Real half = high * 0.5f, wide = half * image->getImageWidth() / max(1, image->getImageHeight());
		TheDisplay->drawImage(image, (Int)(x - wide + 0.5f), (Int)(y - half + 0.5f), (Int)(x + wide + 0.5f), (Int)(y + half + 0.5f), GameMakeColor(255, 255, 255, alpha));
	}
}

Bool UAEarn_text( const UnicodeString& text, const Coord3D& at, Color color )
{
	if (!UAHud_on() || text.isEmpty())
		return FALSE;
	const Player *me = rts::getObservedOrLocalPlayer_Safe();
	// a sum: a sign, a dollar, digits and nothing else
	const WideChar *t = text.str();
	Int sum = 0, digits = 0, dollars = 0;
	Bool minus = FALSE, other = FALSE;
	for (; *t; ++t)
		if (digit(*t) && ++digits < 9)
			sum = sum * 10 + (*t - '0');
		else if (*t == DOLLAR)
			++dollars;
		else if (*t == '-')
			minus = TRUE;
		else if (*t != '+' && *t != ' ')
			other = TRUE;
	if (other || digits == 0 || dollars != 1)
	{
		add(0, 0, text, at, MINE, color);
		return TRUE;
	}
	if (sum == 0)
		return TRUE;
	// the old calls paint a sum in the colour of its player: a friend's is second, an enemy's is no business of ours
	Int whose = MINE;
	if (me && ThePlayerList && (color & 0xffffff) != (me->getPlayerColor() & 0xffffff))
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			const Player *p = ThePlayerList->getNthPlayer(i);
			if (p && p != me && UAHud_side(p) != 0 && (p->getPlayerColor() & 0xffffff) == (color & 0xffffff))
			{
				if (UAHud_side(p) != UAHud_side(me))
					return TRUE;
				whose = FRIEND;
			}
		}
	add(minus ? -sum : sum, 0, UnicodeString::TheEmptyString, at, whose, 0);
	return TRUE;
}

void UAEarn_experience( Int points, const Coord3D& at ) { add(0, points, UnicodeString::TheEmptyString, at, MINE, 0); }

void UAEarn_test( Int side, Bool hold )
{
	s_as = side;
	s_stays = hold ? 60000 : 1500;
	UAEarn_reset();
}

void UAEarn_reset()
{
	if (TheDisplayStringManager)
		for (Earn& e : s_earns)
			drop(e);
	s_earns.clear();
}

void UAEarn_draw()
{
	if (s_earns.empty() || !TheDisplay || !TheTacticalView || !TheWindowManager || !ThePartitionManager)
		return;
	const UnsignedInt now = timeGetTime();
	for (size_t i = 0; i < s_earns.size();)
		if (now - s_earns[i].last > s_stays + GOES || !TheGameLogic->isInGame())
		{
			drop(s_earns[i]);
			s_earns.erase(s_earns.begin() + i);
		}
		else
			++i;

	const Real k = UAHud_scale();
	const Int viewer = rts::getObservedOrLocalPlayer()->getPlayerIndex(), side = s_as ? s_as : UAMoney_side();
	std::vector<IRegion2D> taken;
	for (Earn& e : s_earns)
	{
		Int cx, cy;
		ICoord2D p;
		ThePartitionManager->worldToCell(e.at.x, e.at.y, &cx, &cy);
		if (!TheTacticalView->worldToScreen(&e.at, &p) || ThePartitionManager->getShroudStatusForPlayer(viewer, cx, cy) != CELLSHROUD_CLEAR)
			continue;
		// jumps out, rises quickly and then ever slower, goes while it still rises
		const Real age = (Real)(now - e.born), quiet = (Real)(now - e.last);
		const Real in = min(1.0f, age / COMES), ease = 1.0f - (1.0f - in) * (1.0f - in), out = quiet > s_stays ? max(0.0f, 1.0f - (quiet - s_stays) / GOES) : 1.0f;
		const Real fresh = quiet < 420.0f ? 1.0f - quiet / 420.0f : 0.0f;		// something was added: it lights up
		const Int alpha = (Int)(255 * min(min(1.0f, age / 70.0f), out) * (e.whose == FRIEND ? 0.62f : 1.0f));
		if (alpha <= 4)
			continue;
		const Real way = min(1.0f, age / 2200.0f);
		const Real rise = (44.0f + 14.0f * ease + 40.0f * (1.0f - (1.0f - way) * (1.0f - way))) * k;
		const Real less = e.whose == FRIEND ? 0.8f : 1.0f;

		// how large it is
		// it jumps in larger than it stays, again whenever something is added
		const Real jump = s_stays > 1500 || quiet > 210.0f ? 1.0f : quiet > 150.0f ? 1.08f : quiet > 50.0f ? 1.3f : 1.16f;
		const Real size = (e.word.isEmpty() ? sizeOf(e.money) * jump : 18.0f) * less * k, second = 14.0f * less * k;
		UnicodeString t;
		Int w0 = 0, w1 = 0;
		if (e.money)
		{
			t.format(L"%ls%ls%d", e.money > 0 ? L"+" : L"\u2013", UAMoney_sign(side), abs(e.money));
			w0 = measure(e.text[0], t, "UANumber", size);
		}
		else if (!e.word.isEmpty())
			w0 = measure(e.text[0], e.word, "UAInterBold", size);
		if (e.points)
		{
			t.format(UA_T(L"+%d \u0434\u043e\u0441\u0432.", L"+%d XP"), e.points);
			w1 = measure(e.text[1], t, "UAInterBold", second);
		}
		const Real wide = (Real)max(w0, w1);
		const Real highOne = w0 ? size * 1.12f : 0.0f, highTwo = w1 ? second * 1.25f : 0.0f, high = highOne + highTwo;

		// two places on one spot: the later one stands above
		IRegion2D r;
		r.lo.x = (Int)(p.x - wide * 0.5f); r.hi.x = (Int)(p.x + wide * 0.5f);
		r.hi.y = (Int)(p.y - rise); r.lo.y = r.hi.y - (Int)high;
		for (Int tries = 0; tries < 6; ++tries)
		{
			Bool free = TRUE;
			for (const IRegion2D& o : taken)
				if (r.lo.x < o.hi.x && r.hi.x > o.lo.x && r.lo.y < o.hi.y && r.hi.y > o.lo.y)
				{
					const Int up = r.hi.y - o.lo.y + 2;
					r.lo.y -= up; r.hi.y -= up;
					free = FALSE;
				}
			if (free)
				break;
		}
		taken.push_back(r);

		const Int gold = e.money < 0 ? LOSS : 0xff0000 | (Int)(0xd0 + (0xfa - 0xd0) * fresh) << 8 | (Int)(0x40 + (0xdc - 0x40) * fresh);		// from hot to gold
		if (w0)
		{
			Int colour = gold;
			if (!e.word.isEmpty())
			{
				colour = e.color & 0xffffff;
				colour = colour == 0x00ff00 ? 0x9fd67e : colour == 0xff0000 ? LOSS : colour == 0xffff00 ? GOLD : colour;
			}
			const Bool sum = e.word.isEmpty() && e.money > 0 && e.whose == MINE;
			if (sum && e.money >= 100)
				sparks(p.x, r.lo.y + highOne * 0.5f, (Real)w0, now - e.born, e.born, alpha, e.money >= 1000 ? 16 : e.money >= 400 ? 11 : 7);
			write(e.text[0], p.x - w0 * 0.5f, r.lo.y + highOne * 0.5f, colour, alpha, sum ? 0.55f + 0.45f * max(0.0f, 1.0f - quiet / 500.0f) : 0.0f);
		}
		if (w1)
			write(e.text[1], p.x - w1 * 0.5f, r.lo.y + highOne + highTwo * 0.5f, PALE, alpha * 3 / 4, 0.0f);
	}
}

Int UAFloat_measure( DisplayString *&s, const UnicodeString& t, Real size ) { return measure(s, t, "UANumber", size); }
void UAFloat_write( DisplayString *s, Real x, Real y, Int rgb, Int alpha, Real light ) { write(s, x, y, rgb, alpha, light); }
