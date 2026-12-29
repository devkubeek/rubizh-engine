// UA build, Rubizh map: how far the building at the pointer will shoot, see UAPlaceReach.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/UABorders.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UAPlaceReach.h"
#include "GameClient/UARange.h"
#include "GameClient/View.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"

namespace
{
	const Real MAP_WIDE = 3000.0f;		///< the launchers of the superweapons reach everywhere: no ring
	const Real SAME = 12.0f;			///< two rings closer than this are one
	const Real CLOSE = 20.0f;			///< a dead zone smaller than this lies within the building itself

	struct Reach { Real ground, air, dead; Bool empty; };

	/// Trenches and bunkers have no weapon of their own, the men in them shoot. The first two are built with their crew
	/// (ObjectCreationList UA_Garrison), into the others the player sends somebody: his usual soldier stands for them.
	struct Crew { const char *house, *man; Bool comes; };
	const Crew CREWS[] = {
		{ "UA_Okop", "UkraineRPGTrooper", TRUE },
		{ "UkraineStealthOutpost", "UkraineRPGTrooper", TRUE },
		{ "ChinaBunker", "CnManConscripts", FALSE },
		{ "BaathIraqbunker", "IrSoldier", FALSE },
		{ "SupW_AmericaFireBase", "IsMerkavaIV", FALSE },
	};

	/// The game measures from edge to edge, so the body of the shooter counts too, as in UARange.cpp
	void add( Reach& r, const ThingTemplate *shooter, WeaponBonusConditionFlags state )
	{
		WeaponSetFlags plain;
		plain.clear();
		const WeaponTemplateSet *set = shooter->findWeaponTemplateSet(plain);
		if (!set)
			return;
		WeaponBonus bonus;
		if (TheGlobalData->m_weaponBonusSet)
			TheGlobalData->m_weaponBonusSet->appendBonuses(state, bonus);
		const Real body = shooter->getTemplateGeometryInfo().getBoundingSphereRadius();
		for (Int slot = 0; slot < WEAPONSLOT_COUNT; ++slot)
		{
			const WeaponTemplate *w = set->getNth((WeaponSlotType)slot);
			// a weapon that is never chosen by itself waits for something else: help for a neighbour, a plan of the headquarters
			if (!w || w->isContactWeapon() || set->getNthCommandSourceMask((WeaponSlotType)slot) == 0)
				continue;
			const Real reach = w->getAttackRange(bonus);
			if (reach <= 0.0f || reach > MAP_WIDE)
				continue;
			if (w->getAntiMask() & WEAPON_ANTI_GROUND)
			{
				const Real dead = w->getMinimumAttackRange();
				r.dead = r.ground > 0.0f ? min(r.dead, dead > 0.0f ? dead + body : 0.0f) : dead > 0.0f ? dead + body : 0.0f;
				r.ground = max(r.ground, reach + body);
			}
			if (w->getAntiMask() & (WEAPON_ANTI_AIRBORNE_VEHICLE | WEAPON_ANTI_AIRBORNE_INFANTRY))
				r.air = max(r.air, reach + body);
		}
	}

	const Reach& reachOf( const ThingTemplate *plan )
	{
		static const ThingTemplate *s_plan = nullptr;
		static Reach s_reach;
		if (plan == s_plan)
			return s_reach;
		s_plan = plan;
		const Reach none = { 0.0f, 0.0f, 0.0f, FALSE };
		s_reach = none;
		add(s_reach, plan, 0);
		for (const Crew& c : CREWS)
			if (plan->getName().compareNoCase(c.house) == 0)
				if (const ThingTemplate *man = TheThingFactory->findTemplate(AsciiString(c.man), FALSE))
				{
					add(s_reach, man, 1 << WEAPONBONUSCONDITION_GARRISONED);
					s_reach.empty = !c.comes;
				}
		if (s_reach.dead - plan->getTemplateGeometryInfo().getBoundingSphereRadius() < CLOSE)
			s_reach.dead = 0.0f;
		return s_reach;
	}

	enum { TEXTS = 5, WITH_MEN = 4 };
	const WideChar *const WORDS[TEXTS][2] = {
		{ L"\u0414\u0456\u0441\u0442\u0430\u0454 \u043d\u0430\u0437\u0435\u043c\u043d\u0456 \u0446\u0456\u043b\u0456", L"Reaches ground targets" },
		{ L"\u0414\u0456\u0441\u0442\u0430\u0454 \u043f\u043e\u0432\u0456\u0442\u0440\u044f\u043d\u0456 \u0446\u0456\u043b\u0456", L"Reaches air targets" },
		{ L"\u0414\u0456\u0441\u0442\u0430\u0454 \u0437\u0435\u043c\u043b\u044e \u0439 \u043f\u043e\u0432\u0456\u0442\u0440\u044f", L"Reaches ground and air" },
		{ L"\u041d\u0430\u0434\u0442\u043e \u0431\u043b\u0438\u0437\u044c\u043a\u043e, \u043d\u0435 \u0432\u043b\u0443\u0447\u0438\u0442\u044c", L"Too close to be hit" },
		{ L"\u0417 \u0431\u0456\u0439\u0446\u044f\u043c\u0438 \u0432\u0441\u0435\u0440\u0435\u0434\u0438\u043d\u0456", L"With men inside" }
	};
	DisplayString *s_text[UAPLACE_RINGS] = {};

	DisplayString *text( Int slot, const UnicodeString& t )
	{
		if (!s_text[slot])
			s_text[slot] = TheDisplayStringManager->newDisplayString();
		const Int points = max(8, (Int)(20.0f * 0.75f * UAHud_scale() + 0.5f));
		GameFont *font = TheFontLibrary->getFont(AsciiString("UAInter"), points, FALSE);
		if (!font)
			font = TheFontLibrary->getFont(AsciiString("Arial"), points, FALSE);
		if (font && s_text[slot]->getFont() != font)
			s_text[slot]->setFont(font);
		if (s_text[slot]->getText().compare(t) != 0)
			s_text[slot]->setText(t);
		return s_text[slot];
	}
}

Int UAPlaceReach_rings( UAPlaceRing out[UAPLACE_RINGS], Coord3D *at )
{
	const ThingTemplate *plan = UABorders_plan(at);
	if (!plan)
		return 0;
	const Reach& r = reachOf(plan);
	Int n = 0;
	const auto ring = [&]( UAPlaceRing::What what, Real radius )
	{
		out[n].what = what;
		out[n].radius = radius;
		out[n++].dashed = r.empty;
	};
	if (r.ground > 0.0f && fabsf(r.ground - r.air) < SAME)
		ring(UAPlaceRing::BOTH, r.ground);
	else
	{
		if (r.air > r.ground)
			ring(UAPlaceRing::AIR, r.air);
		if (r.ground > 0.0f)
			ring(UAPlaceRing::GROUND, r.ground);
		if (r.air > 0.0f && r.air <= r.ground)
			ring(UAPlaceRing::AIR, r.air);
	}
	if (r.dead > 0.0f)
		ring(UAPlaceRing::DEAD, r.dead);
	return n;
}

void UAPlaceReach_drawWords()
{
	Coord3D at;
	UAPlaceRing rings[UAPLACE_RINGS];
	const Int n = UAPlaceReach_rings(rings, &at);
	if (n == 0 || !UAHud_on() || !TheTacticalView || !TheDisplay)
		return;
	const Real k = UAHud_scale();
	const Int wide = TheDisplay->getWidth(), top = (Int)(110 * k), floor_ = (Int)(TheDisplay->getHeight() - (1080.0f - 726.0f) * k);
	for (Int i = 0; i < n; ++i)
	{
		UnicodeString words(UA_T(WORDS[rings[i].what][0], WORDS[rings[i].what][1]));
		if (rings[i].dashed && i == 0)
		{
			words.concat(L". ");
			words.concat(UA_T(WORDS[WITH_MEN][0], WORDS[WITH_MEN][1]));
		}
		DisplayString *t = text(i, words);
		Int w = 0, h = 0;
		t->getSize(&w, &h);
		const Int pad = (Int)(7 * k), bar = max(2, (Int)(4 * k));
		w += 2 * pad + bar;
		h += (Int)(6 * k);
		// at the ring where it is highest in the picture; is that outside, the nearest place of the ring that is in it
		ICoord2D best = { 0, 0 };
		Bool found = FALSE;
		enum { TRIES = 48 };
		for (Int j = 0; j < TRIES; ++j)
		{
			const Real a = 2.0f * PI * j / TRIES;
			Coord3D p;
			p.x = at.x + cosf(a) * rings[i].radius;
			p.y = at.y + sinf(a) * rings[i].radius;
			p.z = UARange_ground(p.x, p.y);
			ICoord2D s;
			if (TheTacticalView->worldToScreenTriReturn(&p, &s) != View::WTS_INSIDE_FRUSTUM)
				continue;
			if (s.x - w / 2 < (Int)(12 * k) || s.x + w / 2 > wide - (Int)(12 * k) || s.y - h / 2 < top || s.y + h / 2 > floor_)
				continue;
			if (!found || s.y < best.y)
				best = s;
			found = TRUE;
		}
		if (!found)
			continue;
		static const Color EDGE[4] = { GameMakeColor(87, 219, 153, 255), GameMakeColor(70, 160, 255, 255), GameMakeColor(87, 219, 153, 255), GameMakeColor(242, 181, 58, 255) };
		const Int x = best.x - w / 2, y = best.y - h / 2;
		TheDisplay->drawFillRect(x, y, w, h, GameMakeColor(10, 14, 8, 200));
		TheDisplay->drawFillRect(x, y, bar, h, EDGE[rings[i].what]);
		t->draw(x + bar + pad, y + (Int)(3 * k), GameMakeColor(239, 236, 226, 255), GameMakeColor(0, 0, 0, 200));
	}
}
