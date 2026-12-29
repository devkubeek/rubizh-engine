// UA build, Rubizh map: health bars and plates above troops (UABars.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GameUtility.h"
#include "Common/OptionPreferences.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Keyboard.h"
#include "GameClient/UABars.h"
#include "GameClient/UAHits.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UAPlaces.h"
#include "GameClient/UAUnits.h"
#include "GameClient/View.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/UATourniquet.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/UAAmbush.h"
#include "GameLogic/UACrew.h"
#include "GameLogic/UAGun.h"
#include "GameLogic/UATrench.h"

#include <algorithm>
#include <map>
#include <unordered_map>
#include <vector>

namespace
{
	enum Side { MINE, FRIEND, ENEMY, NOBODY };		// NOBODY: only the bar of a building
	enum { GROUP_FROM = 4 };							// so many troops together get a plate
	const Real REACH = 190.0f, KEEP = 240.0f;			// world: joins a group, stays in it
	const Real HURT = 0.6f, DYING = 0.3f;

	struct Bar { Int x, y, w; Real health, trail; Side side; Bool building, bright; Int number, of, shields; Real net, most; Int armour; ObjectID id; Int troop; Bool quiet; Real strap; Int ambush; };
	struct Man { ObjectID id; Coord3D pos; Int y; Side side; Int troop; Real health; Int unit, gun; };
	struct Group
	{
		Side side;
		Coord3D middle;								// follows its men softly
		Real sumX, sumY, sumZ;
		Int count, hurt, dying, troops[UATROOP_COUNT];
		Int guns[UAGUN_KINDS];						// tanks with a gun of the shop
		Int unit;									// number of the own unit whose plate this is, 0 = whoever stands together
		Int screenX, topY;
		Bool alive;
	};

	const Real STAYS = 0.35f, RUNS = 3.0f, RUNS_LEAST = 0.15f;	// the lost piece: seconds it stands, then a share of itself and at least so much of the bar in a second
	struct Trail { Real health, shown; UnsignedInt seenMs, hitMs; };
	std::unordered_map<ObjectID, Trail> s_trails;

	std::vector<Bar> s_bars;
	std::vector<Man> s_men;
	std::vector<Group> s_groups;
	std::unordered_map<ObjectID, Int> s_groupOf;		// of the last look
	std::unordered_map<const ThingTemplate *, Int> s_troops;
	UnsignedInt s_ms = 0, s_lookMs = 0, s_frame = 0;
	struct Armour { Int stops; UnsignedInt ms; };
	std::unordered_map<ObjectID, Armour> s_armour;		// asked anew twice a second
	Int s_always = -1;								// not read yet

	enum { TEXTS = 48 };
	DisplayString *s_texts[TEXTS] = {};
	Int s_used = 0;

	Color fade( Int hex, Int alpha = 255 ) { return GameMakeColor((hex >> 16) & 255, (hex >> 8) & 255, hex & 255, alpha); }

	DisplayString *write( const UnicodeString& t, const char *face, Real size )
	{
		if (s_used >= TEXTS || !TheDisplayStringManager || !TheWindowManager)
			return nullptr;
		DisplayString *&d = s_texts[s_used++];
		if (!d)
			d = TheDisplayStringManager->newDisplayString();
		GameFont *font = TheWindowManager->winFindFont(face, max(8, (Int)(size * 0.75f * UAHud_scale() + 0.5f)), FALSE);
		if (font && d->getFont() != font)
			d->setFont(font);
		if (d->getText().compare(t) != 0)
			d->setText(t);
		return d;
	}

	Bool allShown()
	{
		GameWindow *focus = TheWindowManager ? TheWindowManager->winGetFocus() : nullptr;
		const Bool typing = focus && BitIsSet(focus->winGetStyle(), GWS_ENTRY_FIELD);
		return TheKeyboard && TheKeyboard->isAlt() && !typing;
	}

	Color colourOf( Side side, Real health, UnsignedInt ms )
	{
		if (side == FRIEND)
			return fade(0x6aa2ff);
		if (side == ENEMY)
			return fade(0xf0563f);
		if (side == NOBODY)
			return fade(0xb9c0ab);
		if (health >= HURT)
			return fade(0x9fc65c);
		if (health >= DYING)
			return fade(0xf2b53a);
		// soft blinking, about once a second
		const Real wave = 0.5f + 0.5f * sinf((ms % 900) / 900.0f * 2.0f * PI);
		return GameMakeColor(255, 104 + (Int)(70 * wave), 74 + (Int)(56 * wave), 255);
	}

	/// steps of armour, 0 (none) to 4 (under the glyph); lorries, light machines, middle tanks (39 to 42 percent), heavy tanks (from 44)
	enum { ARMOUR_STEPS = 4 };
	Int armourStep( Int stops ) { return stops < 10 ? 0 : stops < 28 ? 1 : stops < 43 ? 2 : stops < 60 ? 3 : 4; }

	Int armourOf( const Object *obj )
	{
		const UnsignedInt ms = timeGetTime();
		if (s_armour.size() > 2000)
			s_armour.clear();
		const std::pair<std::unordered_map<ObjectID, Armour>::iterator, bool> found = s_armour.insert(std::make_pair(obj->getID(), Armour()));
		Armour &a = found.first->second;
		if (found.second || ms - a.ms > 500)
		{
			a.stops = UAHud_armour(obj);
			a.ms = ms;
		}
		return a.stops;
	}

	Int mix( Int a, Int b, Real t )
	{
		Int out = 0;
		for (Int s = 0; s <= 16; s += 8)
			out |= (Int)(((a >> s) & 255) + (((b >> s) & 255) - ((a >> s) & 255)) * t + 0.5f) << s;
		return out;
	}

	Int hueOf( Side side, Real health, UnsignedInt ms )
	{
		if (side == FRIEND)
			return 0x5b9bff;
		if (side == ENEMY)
			return 0xee4a34;
		if (side == NOBODY)
			return 0xb9c0ab;
		if (health >= HURT)
			return 0x8fcf4a;
		if (health >= DYING)
			return 0xf5b534;
		return mix(0xff6a48, 0xffb09a, 0.5f + 0.5f * sinf((ms % 900) / 900.0f * 2.0f * PI));
	}

	/// a strip with light from above
	void strip( Int x, Int y, Int w, Int h, Int hue )
	{
		if (w <= 0)
			return;
		const Int light = max(1, h / 4);
		TheDisplay->drawFillRect(x, y, w, h, fade(hue));
		TheDisplay->drawFillRect(x, y, w, light, fade(mix(hue, 0xffffff, 0.45f)));
		if (h >= 4)
			TheDisplay->drawFillRect(x, y + h - light, w, light, fade(mix(hue, 0x000000, 0.35f)));
	}

	void healthStrip( const Bar &b, Int x, Int y, Int w, Int h, UnsignedInt ms )
	{
		const Int full = max(1, (Int)(w * b.health + 0.5f));
		strip(x, y, full, h, hueOf(b.side, b.health, ms));
		if (b.trail > b.health)
			TheDisplay->drawFillRect(x + full, y, min(w, max(full + 1, (Int)(w * b.trail + 0.5f))) - full, h, fade(UABARS_TRAIL));
	}

	void barNumbers( const Bar &b, Int bottom )
	{
		if (b.of <= 0)
			return;
		UnicodeString t;
		t.format(L"%d / %d", b.number, b.of);
		if (DisplayString *d = write(t, "UAInterBold", 19.0f))
		{
			Int tw = 0, th = 0;
			d->getSize(&tw, &th);
			d->draw(b.x - tw / 2, bottom - th, fade(0xefece2), GameMakeColor(0, 0, 0, 255));
		}
	}

	void jammerAt( const Bar &b, Int x, Int middle, Real k )
	{
		if (!(b.shields & UASHIELD_JAMMER))
			return;
		if (b.quiet)
		{
			const Int small_ = max(8, (Int)(10.0f * k + 0.5f));
			UABars_shieldSign(UASHIELD_JAMMER, x, middle - small_ / 2, small_);
			return;
		}
		const Int sign = max(9, (Int)(14.0f * k + 0.5f)), edge = max(1, (Int)(2.0f * k + 0.5f));
		TheDisplay->drawFillRect(x, middle - sign / 2 - edge, sign + 2 * edge, sign + 2 * edge, fade(0x0a0c08, 200));
		UABars_shieldSign(UASHIELD_JAMMER, x + edge, middle - sign / 2, sign);
	}

	/// a tourniquet works: its loop and stick (UA_HSmStrap, tools/front/effects.py) in a thin ring that runs out clockwise with the time
	void strapAt( const Bar &b, Int x, Int middle, Real k )
	{
		const Real r = max(7.5f, (b.bright ? 11.0f : 9.0f) * k), cx = x + r, cy = (Real)middle, thick = max(1.5f, 1.7f * k);
		for (Int i = -(Int)(r + thick); i <= (Int)(r + thick); ++i)					// a dark disc under it
		{
			const Int half = (Int)WWMath::Sqrt(max(0.0f, sqr(r + thick) - (Real)(i * i)));
			TheDisplay->drawFillRect((Int)cx - half, (Int)cy + i, 2 * half, 1, fade(0x0a0c08, 205));
		}
		enum { STEPS = 32 };
		const Real gone = (1.0f - b.strap) * STEPS;
		const auto rim = [&]( Real at, Int hex, Int alpha, Real next )
		{
			const Real u = 2.0f * PI * at / STEPS, v = 2.0f * PI * next / STEPS;
			TheDisplay->drawLine((Int)(cx + r * sinf(u) + 0.5f), (Int)(cy - r * cosf(u) + 0.5f), (Int)(cx + r * sinf(v) + 0.5f), (Int)(cy - r * cosf(v) + 0.5f), thick, fade(hex, alpha));
		};
		for (Int i = 0; i < STEPS; ++i)
		{
			if (i < gone)
				rim((Real)i, 0x5b5f52, 150, min((Real)(i + 1), gone));
			if (i + 1 > gone)
				rim(max((Real)i, gone), 0x9fd86c, 255, (Real)(i + 1));
		}
		static const Image *s_strap = nullptr;
		if (!s_strap && TheMappedImageCollection)
			s_strap = TheMappedImageCollection->findImageByName("UA_HSmStrap");
		const Int half = (Int)(r * 0.84f + 0.5f);
		if (s_strap)
			TheDisplay->drawImage(s_strap, (Int)cx - half, (Int)cy - half, (Int)cx + half, (Int)cy + half, fade(0xffffff));
	}

	/// an own machine in ambush: green frame = nobody sees it, red = it is seen, grey = there is no growth around it or it is on its way
	void ambushAt( const Bar &b, Int right, Int middle, Real k )
	{
		static const Image *s_sign = nullptr;
		if (!s_sign && TheMappedImageCollection)
			s_sign = TheMappedImageCollection->findImageByName("UA_TacHoldS");
		if (!s_sign)
			return;
		const Int size = max(12, (Int)((b.bright ? 20.0f : 17.0f) * k + 0.5f)), edge = max(1, (Int)(2.0f * k + 0.5f)), x = right - size - 2 * edge, y = middle - size / 2 - edge;
		TheDisplay->drawFillRect(x, y, size + 2 * edge, size + 2 * edge, fade(b.ambush == UAAMBUSH_HIDDEN ? 0x9fd86c : b.ambush == UAAMBUSH_SEEN ? 0xee4a34 : 0x8a8f80, 255));
		TheDisplay->drawFillRect(x + edge, y + edge, size, size, fade(0x0a0c08, 255));
		TheDisplay->drawImage(s_sign, x + edge, y + edge, x + edge + size, y + edge + size, fade(b.ambush == UAAMBUSH_HIDDEN || b.ambush == UAAMBUSH_SEEN ? 0xffffff : 0x9a9a9a));
	}

	/// thin notches count the health, each fifth is thick; so few that they stay apart
	void notches( const Bar &b, Int x, Int y, Int w, Int h, Int line )
	{
		Real each = b.building ? 500.0f : 50.0f;
		while (each / b.most * w < (b.quiet ? 6.0f : 5.0f) * UAHud_scale())
			each *= 2.0f;
		Int n = 1;
		for (Real at = each; at < b.most * 0.985f; at += each, ++n)
			TheDisplay->drawFillRect(x + (Int)(w * at / b.most), y, line, n % 5 == 0 ? h : h * 6 / 10, fade(0x0a0c08, n % 5 == 0 ? 235 : 150));
	}

	/// two lines (chosen by Kubeek, 28 December). Over the health lie plates of steel, one for each step of armour, and the net as a fine
	/// grid behind them. The health has notches as in Dota. The ends say whose it is: an enemy is sharp, a friend stands between posts.
	/// A whole machine that nobody looks at has it thin and without notches, so that a large battle stays clear
	void drawBar( const Bar &b, UnsignedInt ms )
	{
		const Real k = UAHud_scale();
		const Int line = max(1, (Int)(1.0f * k + 0.5f)), h = b.quiet ? max(2, (Int)(3.0f * k + 0.5f)) : max(4, (Int)((b.building ? 7.0f : 6.0f) * k + 0.5f));
		const Int steps = armourStep(b.armour), net = b.shields & UASHIELD_NET ? 1 : 0;
		const Int steel = steps || net ? b.quiet ? max(3, (Int)(4.0f * k + 0.5f)) : max(4, (Int)(6.0f * k + 0.5f)) : 0;	// high enough to count the plates from the usual height of the camera
		const Int w = b.w, x = b.x - w / 2, y = b.y - h, top = y - (steel ? steel + line : 0);
		const Int alpha = b.quiet ? 165 : b.bright ? 255 : 225;
		TheDisplay->drawFillRect(x - line, y - line, w + 2 * line, h + 2 * line, fade(0x0a0c08, alpha));
		const Int point = (h + 2 * line) / 2;
		if (b.side == ENEMY)			// sharp ends
			for (Int i = 0; i < h + 2 * line; ++i)
			{
				const Int out = point - abs(i - point);
				TheDisplay->drawFillRect(x - line - out, y - line + i, out, 1, fade(0xee4a34));
				TheDisplay->drawFillRect(x + w + line, y - line + i, out, 1, fade(0xee4a34));
			}
		else if (b.side == FRIEND)		// two posts
			for (Int right = 0; right < 2; ++right)
				TheDisplay->drawFillRect(right ? x + w + line : x - 3 * line, y - 2 * line, 2 * line, h + 4 * line, fade(0xb8d3ff));
		healthStrip(b, x, y, w, h, ms);
		if (!b.quiet)
			notches(b, x, y, w, h, line);
		if (steel)
		{
			const Int gap = max(1, (Int)(1.5f * k + 0.5f)), one = (w - ARMOUR_STEPS * gap) / (ARMOUR_STEPS + 1), long_ = steps * (one + gap);
			TheDisplay->drawFillRect(x - line, top - line, long_ + line, steel + line, fade(0x0a0c08, alpha));
			for (Int i = 0; i < steps; ++i)
				strip(x + i * (one + gap), top, one, steel, 0xb9c6cc);
			if (net)						// a fine grid that wears off
			{
				const Int from = x + long_, wide = x + w - from;
				TheDisplay->drawFillRect(from, top - line, wide + line, steel + line, fade(0x0a0c08, alpha));
				UABars_net(from, top, wide, steel, b.net);
			}
		}
		jammerAt(b, x + w + (b.side == MINE ? 3 : 7) * line, (top + b.y) / 2, k);
		if (b.ambush != UAAMBUSH_NONE)
			ambushAt(b, x - (b.side == MINE ? 3 : 7) * line, (top + b.y) / 2, k);
		if (b.strap > 0.0f)
			strapAt(b, x + w + (b.side == MINE ? 5 : 9) * line, (top + b.y) / 2, k);
		barNumbers(b, top - 3 * line);
	}

	/// self-test: every state beside each other, best looked at in 3840 x 2160
	Bool s_sheet = FALSE;
	void drawSheet()
	{
		struct State { Real health, trail; Side side; Int troop, armour, shields; Real net; Bool building, quiet; Real most; };
		static const State STATES[] =
		{
			{ 1.0f, 1.0f, MINE, UATROOP_INFANTRY, 0, 0, 0.0f, FALSE, TRUE, 180.0f },
			{ 1.0f, 1.0f, MINE, UATROOP_TANK, 21, 0, 0.0f, FALSE, TRUE, 460.0f },
			{ 0.55f, 0.75f, MINE, UATROOP_TANK, 21, 0, 0.0f, FALSE, FALSE, 460.0f },
			{ 0.2f, 0.2f, MINE, UATROOP_TANK, 21, 0, 0.0f, FALSE, FALSE, 460.0f },
			{ 0.8f, 0.8f, MINE, UATROOP_TANK, 21, 3, 0.6f, FALSE, FALSE, 460.0f },
			{ 0.8f, 0.8f, MINE, UATROOP_TANK, 35, 0, 0.0f, FALSE, FALSE, 644.0f },
			{ 0.8f, 0.8f, MINE, UATROOP_TANK, 70, 0, 0.0f, FALSE, FALSE, 644.0f },
			{ 1.0f, 1.0f, ENEMY, UATROOP_TANK, 18, 0, 0.0f, FALSE, TRUE, 400.0f },
			{ 0.6f, 0.7f, ENEMY, UATROOP_TANK, 31, 1, 1.0f, FALSE, FALSE, 500.0f },
			{ 0.7f, 0.7f, FRIEND, UATROOP_TANK, 18, 0, 0.0f, FALSE, FALSE, 480.0f },
			{ 0.7f, 0.8f, MINE, UATROOP_NONE, 30, 0, 0.0f, TRUE, FALSE, 5000.0f },
		};
		const Int n = (Int)ARRAY_SIZE(STATES), wide = TheDisplay->getWidth(), high = TheDisplay->getHeight();
		const Real k = UAHud_scale();
		TheDisplay->drawFillRect(0, 0, wide, high, fade(0x5a5f3c));
		for (Int i = 0; i < n; ++i)
		{
			const State &t = STATES[i];
			Bar b = {};
			b.x = (2 * i + 1) * wide / (2 * n);
			b.y = high * 3 / 10;
			b.w = (Int)((t.building ? 110.0f : t.troop == UATROOP_INFANTRY ? 21.0f : t.quiet ? 48.0f : 60.0f) * k);
			b.health = t.health; b.trail = t.trail; b.side = t.side; b.troop = t.troop; b.armour = t.armour; b.shields = t.shields; b.net = t.net; b.building = t.building; b.quiet = t.quiet; b.most = t.most;
			drawBar(b, 0);
		}
	}

	/// who stands with whom. Ten times a second is enough, and a man leaves his group later than he joins it, so nothing flickers
	void look()
	{
		std::unordered_map<ObjectID, Int> now;
		for (size_t i = 0; i < s_groups.size(); ++i)
			s_groups[i].alive = FALSE;
		for (size_t m = 0; m < s_men.size(); ++m)
		{
			const Man &man = s_men[m];
			Int best = -1;
			Real nearest = REACH * REACH;
			const std::unordered_map<ObjectID, Int>::const_iterator old = s_groupOf.find(man.id);
			for (size_t i = 0; i < s_groups.size(); ++i)
			{
				const Group &g = s_groups[i];
				if (g.side != man.side || g.unit != man.unit)
					continue;
				const Real dx = g.middle.x - man.pos.x, dy = g.middle.y - man.pos.y, d = dx * dx + dy * dy;
				if (old != s_groupOf.end() && old->second == (Int)i && d < KEEP * KEEP)
				{
					best = (Int)i;
					break;
				}
				if (d < nearest)
				{
					nearest = d;
					best = (Int)i;
				}
			}
			if (best < 0)
			{
				Group g = {};
				g.side = man.side;
				g.unit = man.unit;
				g.middle = man.pos;
				best = (Int)s_groups.size();
				s_groups.push_back(g);
			}
			s_groups[best].alive = TRUE;
			now[man.id] = best;
		}
		s_groupOf.swap(now);

		// the middle of a group is the middle of its men; two that grew together become one
		for (size_t i = 0; i < s_groups.size(); ++i)
			for (size_t j = i + 1; j < s_groups.size(); ++j)
			{
				Group &a = s_groups[i], &b = s_groups[j];
				if (!a.alive || !b.alive || a.side != b.side || a.unit != b.unit)
					continue;
				const Real dx = a.middle.x - b.middle.x, dy = a.middle.y - b.middle.y;
				if (dx * dx + dy * dy > 0.36f * REACH * REACH)
					continue;
				b.alive = FALSE;
				for (std::unordered_map<ObjectID, Int>::iterator it = s_groupOf.begin(); it != s_groupOf.end(); ++it)
					if (it->second == (Int)j)
						it->second = (Int)i;
			}
		std::vector<Int> place(s_groups.size(), -1);
		size_t kept = 0;
		for (size_t i = 0; i < s_groups.size(); ++i)
			if (s_groups[i].alive)
			{
				place[i] = (Int)kept;
				s_groups[kept++] = s_groups[i];
			}
		s_groups.resize(kept);
		for (std::unordered_map<ObjectID, Int>::iterator it = s_groupOf.begin(); it != s_groupOf.end(); ++it)
			it->second = place[it->second];
	}

	void count( Real dt )
	{
		for (size_t i = 0; i < s_groups.size(); ++i)
		{
			Group &g = s_groups[i];
			g.sumX = g.sumY = g.sumZ = 0.0f;
			g.count = g.hurt = g.dying = 0;
			g.topY = 100000;
			memset(g.troops, 0, sizeof(g.troops));
			memset(g.guns, 0, sizeof(g.guns));
		}
		for (size_t m = 0; m < s_men.size(); ++m)
		{
			const std::unordered_map<ObjectID, Int>::const_iterator it = s_groupOf.find(s_men[m].id);
			if (it == s_groupOf.end())
				continue;
			Group &g = s_groups[it->second];
			++g.count;
			++g.troops[s_men[m].troop];
			if (s_men[m].gun)
				++g.guns[s_men[m].gun - UAGUN_FIRST];
			g.sumX += s_men[m].pos.x;
			g.sumY += s_men[m].pos.y;
			g.sumZ += s_men[m].pos.z;
			g.topY = min(g.topY, s_men[m].y);
			if (s_men[m].health < DYING)
				++g.dying;
			else if (s_men[m].health < HURT)
				++g.hurt;
		}
		const Real soft = 1.0f - expf(-dt / 0.15f);
		for (size_t i = 0; i < s_groups.size(); ++i)
		{
			Group &g = s_groups[i];
			if (!g.count)
				continue;
			g.middle.x += (g.sumX / g.count - g.middle.x) * soft;
			g.middle.y += (g.sumY / g.count - g.middle.y) * soft;
			g.middle.z += (g.sumZ / g.count - g.middle.z) * soft;
		}
	}

	struct Plate { Int x, y, w, h; const Group *g; };

	/// a plate over a place that is being taken: what happens there, the time, how much is done. Not busy: only what can be done there
	void placePlate( const ICoord2D& at, const UnicodeString& words, const UnicodeString& number, Int hue, Bool busy, Bool stopped, Real done, UnsignedInt ms )
	{
		const Real k = UAHud_scale();
		auto P = [k](Real v) { return max(1, (Int)(v * k + 0.5f)); };
		const Real wave = 0.5f + 0.5f * sinf((ms % 1000) / 1000.0f * 2.0f * PI);
		DisplayString *a = write(words, "UAInterBold", busy ? 19.0f : 17.0f), *b = write(number, "UAInterBold", busy ? 32.0f : 19.0f);
		if (!a || !b)
			return;
		Int aw = 0, ah = 0, bw = 0, bh = 0;
		a->getSize(&aw, &ah);
		b->getSize(&bw, &bh);
		const Int sign = P(busy ? 32.0f : 26.0f), gap = P(9.0f), line = busy ? P(8.0f) : 0, row = max(max(ah, bh), sign);
		const Int w = gap + sign + gap + aw + gap + bw + gap, h = row + P(8.0f) + (busy ? line + P(6.0f) : 0);
		const Int x = at.x - w / 2, y = at.y - h / 2;
		if (y <= UAHud_topEnd())
			return;
		TheDisplay->drawFillRect(x, y, w, h, fade(0x0a0e08, 225));
		TheDisplay->drawOpenRect(x, y, w, h, busy ? 2.0f : 1.0f, fade(hue, stopped ? 150 + (Int)(105 * wave) : 235));
		const Int middle = y + P(4.0f) + row / 2;
		if (stopped)
			UABars_warning(x + gap, middle - sign / 2 + P(3.0f), sign - P(6.0f), fade(hue));
		else
			UABars_sign(UATROOP_INFANTRY, x + gap, middle - sign / 2, sign, fade(hue));
		a->draw(x + gap + sign + gap, middle - ah / 2, fade(0xefece2), 0);
		b->draw(x + w - gap - bw, middle - bh / 2, fade(hue), 0);
		if (busy)
		{
			const Int full = w - 2 * gap, ly = y + h - line - P(6.0f);
			TheDisplay->drawFillRect(x + gap, ly, full, line, fade(0x3a4030));
			TheDisplay->drawFillRect(x + gap, ly, max(1, (Int)(full * clamp(0.0f, done, 1.0f))), line, fade(hue));
		}
	}

	/// under a trench that has fallen: that infantry can take it, how long it still takes, or that an enemy stops it
	void drawTrench( const UATrenchPlace &t, UnsignedInt ms )
	{
		ICoord2D at;
		if (t.holder != 0 || !ThePlayerList || !ThePartitionManager || TheTacticalView->worldToScreenTriReturn(&t.at, &at) != View::WTS_INSIDE_FRUSTUM)
			return;
		const Player *me = ThePlayerList->getLocalPlayer();
		const Int mySide = UAHud_side(me);
		const Bool ours = t.taker != 0 && t.taker == mySide;
		// who takes it in the fog is not given away
		const Bool theirs = t.taker != 0 && !ours && ThePartitionManager->getShroudStatusForPlayer(me->getPlayerIndex(), &t.at) == CELLSHROUD_CLEAR;
		const Bool stopped = (ours || theirs) && t.blocked;
		UnicodeString words, number;
		if (stopped && ours)
			words = UA_T(L"\u041f\u0440\u043e\u0436\u0435\u043d\u0438 \u0432\u043e\u0440\u043e\u0433\u0430", L"Drive the enemy off");
		else if (ours)
			words = t.first == mySide ? UA_T(L"\u041f\u043e\u0432\u0435\u0440\u0442\u0430\u0454\u043c\u043e \u043e\u043a\u043e\u043f", L"Taking it back") : UA_T(L"\u0417\u0430\u0431\u0438\u0440\u0430\u0454\u043c\u043e \u043e\u043a\u043e\u043f", L"Taking the trench");
		else if (theirs)
			words = UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u0437\u0430\u0431\u0438\u0440\u0430\u0454 \u043e\u043a\u043e\u043f", L"The enemy is taking it");
		else
			words = t.first == mySide ? UA_T(L"\u041f\u043e\u0432\u0435\u0440\u043d\u0438 \u043f\u0456\u0445\u043e\u0442\u043e\u044e", L"Take it back with infantry") : UA_T(L"\u0417\u0430\u0431\u0435\u0440\u0438 \u043f\u0456\u0445\u043e\u0442\u043e\u044e", L"Take it with infantry");
		if (ours || theirs)
			number.format(L"%d", max(1, t.left));
		else
			number.format(UA_T(L"%d \u0441", L"%d s"), t.first == mySide ? UATRENCH_TAKE_BACK : UATRENCH_TAKE);
		placePlate(at, words, number, theirs || stopped ? 0xf0563f : ours ? 0x9fc65c : 0xf2b53a, ours || theirs, stopped, t.done, ms);
	}

	/// infantry captures a building: the plate stands below it, so that the building stays in sight
	void drawCapture( const UACapture &c, UnsignedInt ms )
	{
		ICoord2D at;
		if (TheTacticalView->worldToScreenTriReturn(&c.at, &at) != View::WTS_INSIDE_FRUSTUM)
			return;
		at.y += (Int)(46.0f * UAHud_scale());
		const Int mine = UAHud_side(rts::getObservedOrLocalPlayer());
		UnicodeString number;
		number.format(L"%d", max(1, c.left));
		placePlate(at, UAPlaces_words(c), number, mine == 0 ? c.taker == 1 ? 0x6aa2ff : 0xf0563f : c.taker == mine ? 0x9fc65c : 0xf0563f, TRUE, FALSE, c.done, ms);
	}

	/// the gun of the shop: a long shell with a sharp nose goes through armour, a short round one bursts
	void gunSign( Int gun, Int x, Int y, Int size, Color body, Color tip )
	{
		const Bool sharp = gun == UAGUN_LONG;
		const Int middle = y + size / 2, half = max(2, sharp ? size * 13 / 100 : size * 31 / 100);
		const Int x0 = x + (sharp ? 0 : size * 10 / 100), x1 = x + size * (sharp ? 58 : 55) / 100, nose = x + size * (sharp ? 100 : 96) / 100;
		TheDisplay->drawFillRect(x0, middle - half, x1 - x0, 2 * half, body);
		for (Int i = x1; i < nose; ++i)
		{
			const Real u = (Real)(i - x1) / (nose - x1);
			const Int h = max(1, (Int)(half * (sharp ? 1.0f - u : sqrtf(1.0f - u * u)) + 0.5f));
			TheDisplay->drawFillRect(i, middle - h, 1, 2 * h, tip);
		}
		if (sharp)		// the fins of the dart
			TheDisplay->drawFillRect(x0, middle - 2 * half, max(2, size / 8), 4 * half, body);
		else			// the driving band
			TheDisplay->drawFillRect(x0 + max(1, size / 12), middle - half - 1, max(1, size / 12), 2 * half + 2, tip);
	}

	void drawPlate( const Plate &p, UnsignedInt ms )
	{
		static const Int EDGE[3] = { 0xf2b53a, 0x6aa2ff, 0xf0563f }, WORDS[3] = { 0xefece2, 0xcfe0ff, 0xffd2c6 };
		const Group &g = *p.g;
		const Real k = UAHud_scale();
		auto P = [k](Real v) { return max(1, (Int)(v * k + 0.5f)); };
		const Int cut = g.side == ENEMY ? P(7.0f) : 0, bar = P(4.0f);
		const Color ink = fade(0x0a0e08, 215), edge = fade(EDGE[g.side], g.side == MINE ? 235 : 215);

		// an enemy has cut corners, own troops a thick left edge
		if (cut)
		{
			for (Int i = 0; i < cut; ++i)
			{
				TheDisplay->drawFillRect(p.x + cut - i, p.y + i, p.w - 2 * (cut - i), 1, ink);
				TheDisplay->drawFillRect(p.x + cut - i, p.y + p.h - 1 - i, p.w - 2 * (cut - i), 1, ink);
			}
			TheDisplay->drawFillRect(p.x, p.y + cut, p.w, p.h - 2 * cut, ink);
			const Int x1 = p.x + p.w - 1, y1 = p.y + p.h - 1;
			TheDisplay->drawLine(p.x + cut, p.y, x1 - cut, p.y, 1.0f, edge);
			TheDisplay->drawLine(p.x + cut, y1, x1 - cut, y1, 1.0f, edge);
			TheDisplay->drawLine(p.x, p.y + cut, p.x, y1 - cut, 1.0f, edge);
			TheDisplay->drawLine(x1, p.y + cut, x1, y1 - cut, 1.0f, edge);
			TheDisplay->drawLine(p.x, p.y + cut, p.x + cut, p.y, 1.0f, edge);
			TheDisplay->drawLine(x1 - cut, p.y, x1, p.y + cut, 1.0f, edge);
			TheDisplay->drawLine(p.x, y1 - cut, p.x + cut, y1, 1.0f, edge);
			TheDisplay->drawLine(x1 - cut, y1, x1, y1 - cut, 1.0f, edge);
		}
		else
		{
			TheDisplay->drawFillRect(p.x, p.y, p.w, p.h, ink);
			if (g.side == MINE)
				TheDisplay->drawFillRect(p.x, p.y, P(3.0f), p.h, edge);
			else
				TheDisplay->drawOpenRect(p.x, p.y, p.w, p.h, 1.0f, edge);
		}

		Int x = p.x + P(10.0f);
		const Int sign = P(25.0f), row = p.h - bar - P(4.0f);
		if (g.unit)
		{
			const Int w = P(20.0f);
			TheDisplay->drawFillRect(p.x, p.y, w, p.h, edge);
			UnicodeString t;
			t.format(L"%d", g.unit);
			if (DisplayString *d = write(t, "UAInterBold", 22.0f))
			{
				Int tw = 0, th = 0;
				d->getSize(&tw, &th);
				d->draw(p.x + (w - tw) / 2, p.y + (p.h - th) / 2, fade(0x17140a), 0);
			}
			x = p.x + w + P(7.0f);
		}
		for (Int t = 0; t < UATROOP_COUNT; ++t)
		{
			if (!g.troops[t])
				continue;
			UABars_sign(t, x, p.y + P(1.0f) + (row - sign) / 2, sign, fade(WORDS[g.side]));
			x += sign + P(4.0f);
			UnicodeString n;
			n.format(L"%d", g.troops[t]);
			Int tw = 0, th = 0;
			if (DisplayString *d = write(n, "UAInterBold", 23.0f))
			{
				d->getSize(&tw, &th);
				d->draw(x, p.y + P(1.0f) + (row - th) / 2, fade(WORDS[g.side]), GameMakeColor(0, 0, 0, 200));
			}
			x += tw + P(10.0f);
			for (Int i = 0; t == UATROOP_TANK && i < UAGUN_KINDS; ++i)
				if (g.guns[i])
				{
					gunSign(UAGUN_FIRST + i, x - P(3.0f), p.y + P(1.0f) + (row - sign) / 2, sign, fade(WORDS[g.side]), fade(0xf2b53a));
					x += sign + P(7.0f);
				}
		}

		// a sign besides the colour: somebody here is nearly lost
		if (g.dying)
			UABars_warning(x - P(2.0f), p.y + P(1.0f) + (row - P(20.0f)) / 2, P(20.0f), g.side == MINE ? colourOf(MINE, 0.0f, ms) : fade(0xff5a40));

		// not an average, which would hide the dying one: the shares of the sound, the damaged and the nearly lost
		const Int bx = g.unit ? p.x + P(26.0f) : p.x + cut + P(6.0f), bw = p.x + p.w - cut - P(6.0f) - bx, by = p.y + p.h - bar - P(4.0f);
		const Int red = g.dying ? max(P(4.0f), bw * g.dying / g.count) : 0, yellow = g.hurt ? max(P(4.0f), bw * g.hurt / g.count) : 0;
		const Int good = max(0, bw - red - yellow);
		TheDisplay->drawFillRect(bx, by, good, bar, g.side == MINE ? fade(0x9fc65c) : g.side == FRIEND ? fade(0x6aa2ff) : fade(0xb9a49c));
		if (yellow)
			TheDisplay->drawFillRect(bx + good, by, min(yellow, bw - good), bar, fade(0xf2b53a));
		if (red)
			TheDisplay->drawFillRect(bx + bw - red, by, red, bar, g.side == MINE ? colourOf(MINE, 0.0f, ms) : fade(0xff5a40));
	}
}

/// Range of its farthest weapon. Some tanks and cars carry an empty one against aircraft, only to turn towards them
static Real longestReach( const Object *obj )
{
	Real most = 0.0f;
	for (Int i = PRIMARY_WEAPON; i < WEAPONSLOT_COUNT; ++i)
		if (const Weapon *weapon = obj->getWeaponInWeaponSlot((WeaponSlotType)i))
			if (weapon->getPrimaryDamage(obj) >= 1.0f || (weapon->getAntiMask() & WEAPON_ANTI_GROUND))
				most = max(most, weapon->getAttackRange(obj));
	return most;
}

Int UABars_troopOf( const Object *obj )
{
	const ThingTemplate *t = obj->getTemplate();
	const std::unordered_map<const ThingTemplate *, Int>::const_iterator known = s_troops.find(t);
	if (known != s_troops.end())
		return known->second;
	Int troop = UATROOP_NONE;
	const char *name = t->getName().str();
	if (t->isKindOf(KINDOF_STRUCTURE) || t->isKindOf(KINDOF_PROJECTILE) || t->isKindOf(KINDOF_MINE) || t->isKindOf(KINDOF_IGNORED_IN_GUI))
		troop = UATROOP_NONE;
	else if (t->isKindOf(KINDOF_DRONE) || strstr(name, "Drone") || strstr(name, "FPV"))
		troop = UATROOP_DRONE;
	else if (t->isKindOf(KINDOF_AIRCRAFT))
		troop = UATROOP_AIRCRAFT;
	else if (t->isKindOf(KINDOF_INFANTRY))
		troop = UATROOP_INFANTRY;
	else if (t->isKindOf(KINDOF_VEHICLE))
	{
		if (t->isKindOf(KINDOF_DOZER) || t->isKindOf(KINDOF_HARVESTER))
			troop = UATROOP_VEHICLE;
		else if (longestReach(obj) >= 280.0f && !strstr(name, "Humvee"))		// its missiles against aircraft do not make it artillery
			troop = UATROOP_ARTILLERY;
		else
		{
			// pickups and trucks crush trees too, but they have wheels on springs; a few tanks drive on "wheels" without them
			const AIUpdateInterface *ai = obj->getAIUpdateInterface();
			const Locomotor *drive = ai ? ai->getCurLocomotor() : nullptr;
			const Bool wheels = drive && drive->getAppearance() == LOCO_WHEELS_FOUR && drive->hasSuspension();
			troop = obj->getCrusherLevel() >= 2 && !wheels ? UATROOP_TANK : UATROOP_VEHICLE;
		}
	}
	s_troops[t] = troop;
	return troop;
}

Int UABars_troopOfType( const ThingTemplate *t )
{
	const std::unordered_map<const ThingTemplate *, Int>::const_iterator known = s_troops.find(t);
	if (known != s_troops.end())
		return known->second;
	return t->isKindOf(KINDOF_DRONE) ? UATROOP_DRONE : t->isKindOf(KINDOF_AIRCRAFT) ? UATROOP_AIRCRAFT : t->isKindOf(KINDOF_INFANTRY) ? UATROOP_INFANTRY
		: t->isKindOf(KINDOF_VEHICLE) ? UATROOP_VEHICLE : UATROOP_NONE;
}

void UABars_sign( Int troop, Int x, Int y, Int size, Int color )
{
	static const char *const NAMES[UATROOP_COUNT] = { "UA_TrInfantry", "UA_TrTank", "UA_TrVehicle", "UA_TrArtillery", "UA_TrDrone", "UA_TrAircraft" };
	static const Image *s_images[UATROOP_COUNT] = {};
	if (troop < 0 || troop >= UATROOP_COUNT || !TheMappedImageCollection)
		return;
	if (!s_images[troop])
		s_images[troop] = TheMappedImageCollection->findImageByName(NAMES[troop]);
	if (s_images[troop])
		TheDisplay->drawImage(s_images[troop], x, y, x + size, y + size, color);
	else
		TheDisplay->drawOpenRect(x + size / 4, y + size / 4, size / 2, size / 2, 2.0f, color);
}

void UABars_warning( Int x, Int y, Int size, Int color )
{
	const Int dark = GameMakeColor(10, 12, 8, 255), thick = max(2, size / 8);
	for (Int i = 0; i < size; ++i)
	{
		const Int half = max(1, (i + 1) * size / (2 * size));
		TheDisplay->drawFillRect(x + size / 2 - half, y + i, 2 * half, 1, color);
	}
	TheDisplay->drawFillRect(x + size / 2 - thick / 2, y + size * 35 / 100, thick, size * 32 / 100, dark);
	TheDisplay->drawFillRect(x + size / 2 - thick / 2, y + size * 76 / 100, thick, max(2, size / 9), dark);
}

Real UABars_trail( const Object *obj )
{
	const BodyModuleInterface *body = obj ? obj->getBodyModule() : nullptr;
	if (!body || body->getMaxHealth() <= 0.0f)
		return 0.0f;
	const Real health = clamp(0.0f, body->getHealth() / body->getMaxHealth(), 1.0f);
	const UnsignedInt ms = timeGetTime();
	if (s_trails.size() > 2000)
		for (std::unordered_map<ObjectID, Trail>::iterator it = s_trails.begin(); it != s_trails.end(); )
			it = ms - it->second.seenMs > 1000 ? s_trails.erase(it) : std::next(it);
	const std::pair<std::unordered_map<ObjectID, Trail>::iterator, bool> found = s_trails.insert(std::make_pair(obj->getID(), Trail()));
	Trail &t = found.first->second;
	if (found.second || ms - t.seenMs > 1000)
	{
		t.health = t.shown = health;
		t.seenMs = t.hitMs = ms;
		return health;
	}
	const Real dt = (ms - t.seenMs) / 1000.0f;
	t.seenMs = ms;
	if (health < t.health && t.shown <= t.health)		// the first hit of a row starts the wait, the next ones do not hold it up
		t.hitMs = ms;
	else if (ms - t.hitMs >= (UnsignedInt)(STAYS * 1000.0f))
		t.shown -= max(RUNS_LEAST, (t.shown - health) * RUNS) * dt;
	t.health = health;
	t.shown = max(t.shown, health);
	return t.shown;
}

Int UABars_shields( const Object *obj )
{
	return obj && !obj->isKindOf(KINDOF_STRUCTURE) ? (obj->uaHasCage() ? UASHIELD_NET : 0) | (obj->uaHasJammer() ? UASHIELD_JAMMER : 0) : 0;
}

void UABars_net( Int x, Int y, Int w, Int h, Real left )
{
	const Int line = max(1, (Int)(UAHud_scale() + 0.5f)), full = max(2 * line, (Int)(w * clamp(0.0f, left, 1.0f) + 0.5f));
	TheDisplay->drawFillRect(x, y, w, h, fade(0x0a0c08, 225));
	for (Int i = 0; i < full; i += 3 * line)
		TheDisplay->drawFillRect(x + i, y, line, h, fade(UASHIELD_THREAD));
	TheDisplay->drawFillRect(x, y + (h - line) / 2, full, line, fade(UASHIELD_THREAD));
}

void UABars_shieldSign( Int shield, Int x, Int y, Int size )
{
	const Int thick = max(1, (size + 4) / 9);
	if (shield == UASHIELD_NET)				// a piece of net
	{
		const Color c = fade(UASHIELD_THREAD);
		for (Int i = 0; i < 4; ++i)
		{
			const Int at = (size - thick) * i / 3;
			TheDisplay->drawFillRect(x + at, y, thick, size, c);
			TheDisplay->drawFillRect(x, y + at, size, thick, c);
		}
		return;
	}
	// a mast that sends to both sides
	const Color c = fade(UASHIELD_BLUE);
	const Real cx = x + 0.5f * size, cy = y + 0.36f * size;
	const Int dot = max(2, size / 5);
	TheDisplay->drawFillRect((Int)(cx - 0.5f * thick + 0.5f), (Int)cy, thick, y + size - (Int)cy, c);
	TheDisplay->drawFillRect((Int)(cx - 0.5f * dot + 0.5f), (Int)(cy - 0.5f * dot + 0.5f), dot, dot, c);
	enum { STEPS = 6 };
	for (Int ring = 0; ring < 2; ++ring)
		for (Int side = -1; side <= 1; side += 2)
		{
			const Real radius = size * (ring ? 0.48f : 0.27f);
			for (Int i = 0; i < STEPS; ++i)
			{
				const Real a = (-0.8f + 1.6f * i / STEPS), b = (-0.8f + 1.6f * (i + 1) / STEPS);
				TheDisplay->drawLine((Int)(cx + side * radius * cosf(a) + 0.5f), (Int)(cy + radius * sinf(a) + 0.5f),
					(Int)(cx + side * radius * cosf(b) + 0.5f), (Int)(cy + radius * sinf(b) + 0.5f), (Real)thick, c);
			}
		}
}

Int UABars_top( const IRegion2D *region )
{
	return UAHud_fixedCamera() ? region->hi.y - (Int)(40.0f * UAHud_scale()) : region->lo.y;
}

Bool UABars_add( const Drawable *draw, const IRegion2D *region )
{
	const Object *obj = draw ? draw->getObject() : nullptr;
	if (!obj || !region || !UAHud_fixedCamera() || !TheInGameUI || !ThePlayerList)
		return FALSE;
	const Player *me = ThePlayerList->getLocalPlayer(), *owner = obj->getControllingPlayer();
	const BodyModuleInterface *body = obj->getBodyModule();
	if (!me || !owner || !body || body->getMaxHealth() <= 0.0f)
		return FALSE;
	// what is being built or stands still for another reason keeps its own blue bar
	if (obj->isEffectivelyDead() || obj->isKindOf(KINDOF_FORCEATTACKABLE) || !obj->isSelectable())
		return TRUE;
	if (obj->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return FALSE;
	// nothing hidden may be given away. Who is disguised looks like a friend, so it gets no bar of an enemy
	if (draw->getStealthLook() == STEALTHLOOK_INVISIBLE)
		return TRUE;

	Int mySide = UAHud_side(me);
	if (!mySide)
		mySide = 1;		// who only watches: the West is "ours"
	const Int its = UAHud_sideOfObject(obj);
	const Bool pointed = TheInGameUI->getMousedOverDrawableID() == draw->getID(), selected = draw->isSelected();
	if (!its && !pointed && !selected)
		return TRUE;
	Side side = owner == me ? MINE : its == mySide ? FRIEND : !its && obj->isKindOf(KINDOF_STRUCTURE) ? NOBODY : ENEMY;
	Bool disguised = FALSE;
	if (side == ENEMY && obj->testStatus(OBJECT_STATUS_DISGUISED) && !obj->testStatus(OBJECT_STATUS_DETECTED))
	{
		// where everybody has a bar, one without it gives itself away: it carries the one of whom it plays
		const StealthUpdate *stealth = obj->getStealth();
		const Player *plays = stealth && UABars_always() ? ThePlayerList->getNthPlayer(stealth->getDisguisedPlayerIndex()) : nullptr;
		if (!plays)
			return TRUE;
		side = plays == me ? MINE : UAHud_side(plays) == mySide ? FRIEND : ENEMY;
		disguised = TRUE;
	}

	const Real health = clamp(0.0f, body->getHealth() / body->getMaxHealth(), 1.0f);
	const Bool building = obj->isKindOf(KINDOF_STRUCTURE);
	const Real k = UAHud_scale();
	const Int x = (region->lo.x + region->hi.x) / 2, y = region->hi.y;
	if (x < -100 || y < -100 || x > TheDisplay->getWidth() + 100 || y > TheDisplay->getHeight() + 100)
		return TRUE;
	const Int troop = UABars_troopOf(obj);
	UnsignedInt strapWhole = 0;
	const UnsignedInt strapLeft = disguised ? 0 : UATourniquet_left(obj->getID(), &strapWhole);
	const Bool quiet = !pointed && !selected && health >= 0.995f && !allShown() && !strapLeft;
	const Real trail = UABars_trail(obj);		// asked for a whole one too, or its first hit would leave no grey piece
	if (!quiet || (UABars_always() && troop != UATROOP_NONE && !obj->isContained()))
	{
		Bar b;
		b.id = obj->getID();
		b.troop = troop;
		b.quiet = quiet;
		b.x = x;
		b.y = y;
		const Real wide = (region->hi.x - region->lo.x) / k;
		b.w = (Int)(clamp(building ? 70.0f : 34.0f, wide * 0.62f, building ? 150.0f : 64.0f) * k);
		if (quiet)
			b.w = (Int)((troop == UATROOP_INFANTRY ? 17.0f : clamp(22.0f, wide * 0.55f, 54.0f)) * k);
		b.w = b.w * 5 / 4;
		b.health = health;
		b.trail = trail;
		b.side = side;
		b.building = building;
		b.bright = pointed || selected;
		b.number = (Int)ceilf(body->getHealth());
		b.shields = UABars_shields(obj);
		b.net = obj->uaCageLeft();
		b.strap = strapLeft ? (Real)strapLeft / strapWhole : 0.0f;
		b.ambush = b.side == ENEMY ? (Int)UAAMBUSH_NONE : (Int)UAAmbush_state(obj);
		b.most = body->getMaxHealth();
		b.armour = armourOf(obj);
		b.of = pointed ? (Int)ceilf(body->getMaxHealth()) : 0;
		s_bars.push_back(b);
		if (selected && !disguised)
			UAHits_add(obj, b.x - b.w / 2, b.x + b.w / 2 + (b.shields & UASHIELD_JAMMER ? (Int)(20.0f * k) : b.strap > 0.0f ? (Int)(26.0f * k) : 0), b.y);
	}
	if (troop != UATROOP_NONE && !obj->isContained() && !disguised)
	{
		Man m;
		m.id = obj->getID();
		m.pos = *draw->getPosition();
		m.y = region->lo.y;
		m.side = side;
		m.troop = troop;
		m.health = health;
		m.gun = troop == UATROOP_TANK ? UAGun_on(obj) : 0;
		m.unit = side == MINE ? UAUnits_numberOf(m.id) : 0;
		s_men.push_back(m);
	}
	return TRUE;
}

Bool UABars_always()
{
	if (s_always < 0)
	{
		OptionPreferences pref;
		const OptionPreferences::const_iterator it = pref.find("UAHealthBars");
		s_always = it != pref.end() && it->second.compareNoCase("hurt") == 0 ? 0 : 1;
	}
	return s_always != 0;
}

void UABars_setAlways( Bool on, OptionPreferences *pref )
{
	s_always = on ? 1 : 0;
	if (pref)
		(*pref)["UAHealthBars"] = on ? "always" : "hurt";
}

void UABars_showSheet( Bool on ) { s_sheet = on; }

void UABars_draw()
{
	const UATrenchPlace *trenches = nullptr;
	const Int places = UATrench_places(&trenches);
	const UACapture *captures = nullptr;
	const Int captured = UAPlaces_captures(&captures);
	if (s_bars.empty() && s_men.empty() && places == 0 && captured == 0 && UACrew_signs().empty())
		return;
	const UnsignedInt ms = timeGetTime();
	const Real dt = s_ms ? min(0.2f, (ms - s_ms) / 1000.0f) : 0.0f, k = UAHud_scale();
	s_ms = ms;
	s_used = 0;
	if (TheGameLogic->getFrame() < s_frame)		// another match
		UABars_reset();
	s_frame = TheGameLogic->getFrame();
	if (ms - s_lookMs >= 100)
	{
		s_lookMs = ms;
		look();
	}
	count(dt);

	TheDisplay->beginBatch();
	for (Int i = 0; i < places; ++i)
		drawTrench(trenches[i], ms);
	// close to the ground each machine speaks for itself; plates belong to the view from above
	const Bool close = TheTacticalView->getHeightAboveGround() < 0.62f * TheTacticalView->getUsualHeightAboveGround();
	std::vector<Plate> plates;
	auto P = [k](Real v) { return max(1, (Int)(v * k + 0.5f)); };
	for (size_t i = 0; i < s_groups.size() && !close; ++i)
	{
		const Group &g = s_groups[i];
		ICoord2D at;
		if (g.count < (g.unit ? 2 : (Int)GROUP_FROM) || !TheTacticalView->worldToScreen(&g.middle, &at))
			continue;
		Plate p;
		p.g = &g;
		p.w = P(10.0f);
		if (g.unit)
			p.w += P(17.0f);
		for (Int t = 0; t < UATROOP_COUNT; ++t)
			if (g.troops[t])
				p.w += P(25.0f) + P(4.0f) + P(g.troops[t] > 9 ? 28.0f : 14.0f) + P(10.0f);
		for (Int i = 0; i < UAGUN_KINDS; ++i)
			if (g.guns[i])
				p.w += P(25.0f) + P(7.0f);
		if (g.dying)
			p.w += P(24.0f);
		p.h = P(40.0f);
		p.x = at.x - p.w / 2;
		p.y = g.topY - p.h - P(16.0f);
		plates.push_back(p);
	}
	// none over another: the lower ones keep their place, the others go up
	std::sort(plates.begin(), plates.end(), [](const Plate &a, const Plate &b) { return a.y != b.y ? a.y > b.y : a.x < b.x; });
	for (size_t i = 0; i < plates.size(); ++i)
	{
		for (Int again = 0; again < 8; ++again)
		{
			Bool moved = FALSE;
			for (size_t j = 0; j < i; ++j)
				if (plates[i].x < plates[j].x + plates[j].w + P(4.0f) && plates[j].x < plates[i].x + plates[i].w + P(4.0f)
					&& plates[i].y < plates[j].y + plates[j].h + P(4.0f) && plates[j].y < plates[i].y + plates[i].h + P(4.0f))
				{
					plates[i].y = plates[j].y - plates[i].h - P(4.0f);
					moved = TRUE;
				}
			if (!moved)
				break;
		}
	}
	plates.erase(std::remove_if(plates.begin(), plates.end(), [](const Plate &p) { return p.y <= UAHud_topEnd(); }), plates.end());

	// soldiers that stand close share one bar, always that of the same man, so it does not jump from one to another
	std::vector<const Bar *> men;
	for (const Bar &b : s_bars)
		if (b.quiet && b.troop == UATROOP_INFANTRY)
			men.push_back(&b);
		else if (b.quiet)
			drawBar(b, ms);
	std::sort(men.begin(), men.end(), [](const Bar *a, const Bar *b) { return a->id < b->id; });
	size_t shown = 0;
	for (const Bar *b : men)
	{
		Bool room = TRUE;
		for (size_t i = 0; room && i < shown; ++i)
			room = men[i]->side != b->side || abs(men[i]->x - b->x) > b->w + P(5.0f) || abs(men[i]->y - b->y) > P(14.0f);
		if (!room)
			continue;
		drawBar(*b, ms);
		men[shown++] = b;
	}
	for (const Bar &b : s_bars)
		if (!b.quiet)
			drawBar(b, ms);
	UACrew_draw();								// the steering wheel over machines without a crew
	for (const Plate &p : plates)
		drawPlate(p, ms);
	for (Int i = 0; i < captured; ++i)		// over the bars: the soldier at work stands just there
		drawCapture(captures[i], ms);
	if (s_sheet)
		drawSheet();
	TheDisplay->endBatch();
	s_bars.clear();
	s_men.clear();
}

void UABars_reset()
{
	s_groups.clear();
	s_groupOf.clear();
	s_troops.clear();
	if (TheDisplayStringManager)
		for (Int i = 0; i < TEXTS; ++i)
			if (s_texts[i])
			{
				TheDisplayStringManager->freeDisplayString(s_texts[i]);
				s_texts[i] = nullptr;
			}
}
