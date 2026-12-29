// UA build, Rubizh map: signs of what helps and hurts the selected troops (UAEffects.h). Pictures: tools/front/effects.py

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAEffects.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAUnits.h"
#include "GameClient/UALang.h"
#include "GameClient/UAWeather.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/FlammableUpdate.h"
#include "GameLogic/Module/PoisonedBehavior.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/UAAirfield.h"
#include "GameLogic/UAAmbush.h"
#include "GameLogic/UABaseHold.h"
#include "GameLogic/UABlackout.h"
#include "GameLogic/UABridgeHoles.h"
#include "GameLogic/UACoalition.h"
#include "GameLogic/UACrew.h"
#include "GameLogic/UACover.h"
#include "GameLogic/UARescue.h"
#include "GameLogic/UADig.h"
#include "GameLogic/UADrive.h"
#include "GameLogic/UAField.h"
#include "GameLogic/UAGate.h"
#include "GameLogic/UAMud.h"
#include "GameLogic/UAPontoon.h"
#include "GameLogic/UASpecOps.h"
#include "GameLogic/UAStrong.h"
#include "GameLogic/UATourniquet.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/UAExp.h"
#include "GameLogic/UAInfantry.h"

#include <vector>

namespace
{
	/// in the order of the row, from the left end, above the portrait. Only what passes: a net, a jammer or a rank stay and have their places on the bar
	enum Kind
	{
		FX_SPIRIT, FX_GROWN, FX_STRAP, FX_REPAIR, FX_DIG, FX_SMOKE, FX_HIDE, FX_DARK, FX_DOME, FX_IRON, FX_GLYPH, FX_GUARD, FX_LIFT,
		FX_FIRE, FX_POISON, FX_BREACH, FX_ENGINE, FX_MUD, FX_BACK, FX_BRIDGE, FX_PONTOON, FX_LIT, FX_MARK, FX_HUSH, FX_OFF, FX_COUNT, FX_BAD = FX_FIRE
	};
	const char *const PICTURES[] =
	{
		"UA_HFxSpirit", "UA_HFxSpirit", "UA_HFxStrap", "UA_HFxRepair", "UA_HFxDig", "UA_HFxSmoke", "UA_HFxHide", "UA_HFxDark", "UA_HFxDome", "UA_HFxIron", "UA_HFxGlyph", "UA_HFxGuard", "UA_HFxLift",
		"UA_HFxFire", "UA_HFxPoison", "UA_HFxBreach", "UA_HFxEngine", "UA_HFxMud", "UA_HFxBack", "UA_HFxBridge", "UA_HFxPontoon", "UA_HFxLit", "UA_HFxMark", "UA_HFxHush", "UA_HFxOff"
	};
	static_assert(ARRAY_SIZE(PICTURES) == FX_COUNT, "a picture for each sign");

	inline Bool isGold( Int kind ) { return kind == FX_GLYPH || kind == FX_GUARD; }		///< the great covers of a whole side

	const UnsignedInt LOOK_MS = 150;
	const UnsignedInt REPAIR_SHOWS = 2 * LOGICFRAMES_PER_SECOND;			///< a repair comes in portions
	const Int LONGEST = 600 * LOGICFRAMES_PER_SECOND;							///< a longer time means "until something changes"

	struct Effect
	{
		Int count;									///< machines that have it
		Int left, whole;							///< frames, 0 = no clock
		Int slower;									///< percent, for what slows down
		UnicodeString name, words;
		Effect() : count(0), left(0), whole(0), slower(0) {}
	};
	Effect s_found[FX_COUNT];
	Int s_all = 0;									///< machines in the selection
	UnsignedInt s_lookMs = 0;
	ObjectID s_first = INVALID_ID;
	Int s_selected = 0;

	Int percent( Real part ) { return REAL_TO_INT(part * 100.0f + (part < 0.0f ? -0.5f : 0.5f)); }

	/// frames < 0: it has no end that is known
	Effect& add( Kind kind, const UnicodeString& name, const UnicodeString& words, Int left = 0 )
	{
		Effect& e = s_found[kind];
		if (left < 0 || left > LONGEST)
			left = 0;
		if (e.count++ == 0 || left > e.left)			// of several machines the one that has it longest speaks
		{
			e.name = name;
			e.words = words;
			e.left = left;
		}
		return e;
	}
	Effect& add( Kind kind, const WideChar *name, const WideChar *words, Int left = 0 ) { return add(kind, UnicodeString(name), UnicodeString(words), left); }

	void slower( Kind kind, const WideChar *name, const WideChar *why, Real share )
	{
		const Int lost = percent(1.0f - share);
		if (lost <= 0)
			return;
		UnicodeString t;
		t.format(why, lost);
		Effect& e = s_found[kind];
		const Bool worse = e.count > 0 && lost > e.slower;
		add(kind, UnicodeString(name), t);
		if (worse || e.count == 1)
		{
			e.words = t;
			e.slower = lost;
		}
	}

	void comma( UnicodeString& t, const UnicodeString& more )
	{
		if (!t.isEmpty())
			t.concat(L", ");
		t.concat(more);
	}

	/// "damage +10%, fires 20% faster, ..." of these conditions, with the numbers of the rules and those of its own gun
	UnicodeString bonusWords( const Object *obj, WeaponBonusConditionFlags flags )
	{
		WeaponBonus bonus;
		if (TheGlobalData->m_weaponBonusSet)
			TheGlobalData->m_weaponBonusSet->appendBonuses(flags, bonus);
		const Weapon *gun = obj->getCurrentWeapon();
		if (const WeaponBonusSet *extra = gun ? gun->getTemplate()->getExtraBonus() : nullptr)
			extra->appendBonuses(flags, bonus);
		UnicodeString t, one;
		const struct { WeaponBonus::Field field; const WideChar *words; } PARTS[] =
		{
			{ WeaponBonus::DAMAGE, UA_T(L"\u0448\u043a\u043e\u0434\u0430 %+d%%", L"damage %+d%%") },
			{ WeaponBonus::RATE_OF_FIRE, UA_T(L"\u0447\u0430\u0441\u0442\u043e\u0442\u0430 \u0432\u043e\u0433\u043d\u044e %+d%%", L"rate of fire %+d%%") },
			{ WeaponBonus::RANGE, UA_T(L"\u0434\u0430\u043b\u044c\u043d\u0456\u0441\u0442\u044c %+d%%", L"range %+d%%") },
		};
		for (const auto& p : PARTS)
			if (const Int more = percent(bonus.getField(p.field) - 1.0f))
			{
				one.format(p.words, more);
				comma(t, one);
			}
		return t;
	}

	inline WeaponBonusConditionFlags bit( Int condition ) { return (WeaponBonusConditionFlags)1 << condition; }

	/// a drone of NATO works like a loudspeaker for the rules, but it is a radio link
	Bool underLink( const Object *obj )
	{
		const Int side = UAHud_sideOfObject(obj);
		for (const Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->isKindOf(KINDOF_AIRCRAFT) && o->getTemplate()->getName() == "NT_Link" && UAHud_sideOfObject(o) == side && !o->isEffectivelyDead()
				&& sqr(o->getPosition()->x - obj->getPosition()->x) + sqr(o->getPosition()->y - obj->getPosition()->y) < sqr(150.0f))
				return TRUE;
		return FALSE;
	}

	/// frames until then, 0 = it is over
	Int until( UnsignedInt frame ) { return frame > TheGameLogic->getFrame() ? (Int)(frame - TheGameLogic->getFrame()) : 0; }

	/// a building beside it gives the cover again every few seconds: it lasts, so a clock that jumps back would only confuse
	Bool renewed( const Object *obj, UnsignedInt ends )
	{
		static ObjectID s_of = INVALID_ID;
		static UnsignedInt s_ends = 0, s_again = 0;
		const UnsignedInt now = TheGameLogic->getFrame();
		if (s_of != obj->getID() || s_again > now)
			s_again = 0;
		else if (ends > s_ends + 1 && s_ends > now)
			s_again = now;
		s_of = obj->getID();
		s_ends = ends;
		return s_again != 0 && now - s_again < 4 * LOGICFRAMES_PER_SECOND;
	}

	/// help from others round it: loudspeakers, a close group, a general's order
	void spirit( const Object *obj )
	{
		const struct { WeaponBonusConditionType is; const WideChar *name; } FROM[] =
		{
			{ WEAPONBONUSCONDITION_HORDE, UA_T(L"\u0441\u0442\u043e\u044f\u0442\u044c \u0440\u0430\u0437\u043e\u043c", L"a close group") },
			{ WEAPONBONUSCONDITION_NATIONALISM, UA_T(L"\u043f\u0430\u0442\u0440\u0456\u043e\u0442\u0438\u0437\u043c", L"patriotism") },
			{ WEAPONBONUSCONDITION_FANATICISM, UA_T(L"\u0437\u0430\u0432\u0437\u044f\u0442\u0442\u044f", L"zeal") },
			{ WEAPONBONUSCONDITION_ENTHUSIASTIC, UA_T(L"\u0433\u0443\u0447\u043d\u043e\u043c\u043e\u0432\u0446\u0456 \u043f\u043e\u0440\u0443\u0447", L"loudspeakers near") },
			{ WEAPONBONUSCONDITION_SUBLIMINAL, UA_T(L"\u0441\u0438\u043b\u044c\u043d\u0456 \u0433\u0443\u0447\u043d\u043e\u043c\u043e\u0432\u0446\u0456", L"strong loudspeakers") },
			{ WEAPONBONUSCONDITION_FRENZY_ONE, UA_T(L"\u043d\u0430\u043a\u0430\u0437 \u0433\u0435\u043d\u0435\u0440\u0430\u043b\u0430", L"the general\u2019s order") },
			{ WEAPONBONUSCONDITION_FRENZY_TWO, UA_T(L"\u043d\u0430\u043a\u0430\u0437 \u0433\u0435\u043d\u0435\u0440\u0430\u043b\u0430", L"the general\u2019s order") },
			{ WEAPONBONUSCONDITION_FRENZY_THREE, UA_T(L"\u043d\u0430\u043a\u0430\u0437 \u0433\u0435\u043d\u0435\u0440\u0430\u043b\u0430", L"the general\u2019s order") },
			{ WEAPONBONUSCONDITION_BATTLEPLAN_BOMBARDMENT, UA_T(L"\u043f\u043b\u0430\u043d \u0431\u043e\u044e", L"battle plan") },
			{ WEAPONBONUSCONDITION_BATTLEPLAN_SEARCHANDDESTROY, UA_T(L"\u043f\u043b\u0430\u043d \u0431\u043e\u044e", L"battle plan") },
		};
		WeaponBonusConditionFlags flags = 0;
		UnicodeString why;
		for (const auto& f : FROM)
			if (obj->testWeaponBonusCondition(f.is))
			{
				flags |= bit(f.is);
				comma(why, UnicodeString(f.is == WEAPONBONUSCONDITION_ENTHUSIASTIC && underLink(obj) ? UA_T(L"\u0434\u0440\u043e\u043d \u0437\u0432\u02bc\u044f\u0437\u043a\u0443 \u043f\u043e\u0440\u0443\u0447", L"a link drone near") : f.name));
			}
		UnicodeString words = flags ? bonusWords(obj, flags) : UnicodeString::TheEmptyString;
		if (const Int less = percent(1.0f - obj->getBodyModule()->getDamageScalar()))		// the plan "hold the line"
		{
			UnicodeString one;
			one.format(UA_T(L"\u043e\u0442\u0440\u0438\u043c\u0443\u0454 \u043d\u0430 %d%% \u043c\u0435\u043d\u0448\u0435 \u0448\u043a\u043e\u0434\u0438", L"takes %d%% less damage"), less);
			comma(words, one);
			if (!flags)
				why = UnicodeString(UA_T(L"\u043f\u043b\u0430\u043d \u0431\u043e\u044e", L"battle plan"));
		}
		if (words.isEmpty())
			return;
		words.concat(UA_T(L"\n\u0427\u043e\u043c\u0443: ", L"\nWhy: "));
		words.concat(why);
		add(FX_SPIRIT, UnicodeString(UA_T(L"\u0411\u043e\u0439\u043e\u0432\u0438\u0439 \u0434\u0443\u0445", L"Fighting spirit")), words, until(obj->uaBonusEnds()));		// only the order of a general has an end
	}

	/// does not drive, does not shoot
	void switchedOff( const Object *obj )
	{
		const struct { DisabledType type; const WideChar *name, *words; } OFF[] =
		{
			{ DISABLED_UNMANNED, UA_T(L"\u0411\u0435\u0437 \u0435\u043a\u0456\u043f\u0430\u0436\u0443", L"No crew"), UA_T(L"\u0421\u0442\u043e\u0457\u0442\u044c, \u0434\u043e\u043a\u0438 \u0445\u0442\u043e\u0441\u044c \u043d\u0435 \u0441\u044f\u0434\u0435 \u0432\u0441\u0435\u0440\u0435\u0434\u0438\u043d\u0443. \u041c\u043e\u0436\u0435 \u0439 \u0432\u043e\u0440\u043e\u0433", L"Stands until somebody gets in. It may be the enemy") },
			{ DISABLED_EMP, UA_T(L"\u0415\u043b\u0435\u043a\u0442\u0440\u043e\u043d\u0456\u043a\u0443 \u0432\u0438\u043c\u043a\u043d\u0435\u043d\u043e", L"Electronics are off"), UA_T(L"\u041d\u0435 \u0457\u0434\u0435 \u0439 \u043d\u0435 \u0441\u0442\u0440\u0456\u043b\u044f\u0454", L"Does not move or fire") },
			{ DISABLED_HACKED, UA_T(L"\u0417\u043b\u0430\u043c\u0430\u043d\u043e \u0445\u0430\u043a\u0435\u0440\u0430\u043c\u0438", L"Hacked"), UA_T(L"\u041d\u0435 \u043f\u0440\u0430\u0446\u044e\u0454", L"Does not work") },
			{ DISABLED_SUBDUED, UA_T(L"\u0417\u0430\u0433\u043b\u0443\u0448\u0435\u043d\u043e", L"Subdued"), UA_T(L"\u041d\u0435 \u0457\u0434\u0435 \u0439 \u043d\u0435 \u0441\u0442\u0440\u0456\u043b\u044f\u0454, \u0434\u043e\u043a\u0438 \u043f\u043e \u043d\u0456\u0439 \u0431\u02bc\u044e\u0442\u044c \u043f\u0435\u0440\u0435\u0448\u043a\u043e\u0434\u0430\u043c\u0438", L"Does not move or fire while the beam is on it") },
			{ DISABLED_PARALYZED, UA_T(L"\u0417\u043d\u0435\u0440\u0443\u0445\u043e\u043c\u043b\u0435\u043d\u043e", L"Paralysed"), UA_T(L"\u041d\u0435 \u0457\u0434\u0435 \u0439 \u043d\u0435 \u0441\u0442\u0440\u0456\u043b\u044f\u0454", L"Does not move or fire") },
			{ DISABLED_UNDERPOWERED, UA_T(L"\u0411\u0440\u0430\u043a\u0443\u0454 \u0435\u043d\u0435\u0440\u0433\u0456\u0457", L"No power"), UA_T(L"\u041d\u0435 \u043f\u0440\u0430\u0446\u044e\u0454. \u0417\u0431\u0443\u0434\u0443\u0439\u0442\u0435 \u0435\u043b\u0435\u043a\u0442\u0440\u043e\u0441\u0442\u0430\u043d\u0446\u0456\u044e", L"Does not work. Build a power plant") },
		};
		const DisabledMaskType mask = obj->getDisabledFlags();
		const Bool house = obj->isKindOf(KINDOF_STRUCTURE);
		for (const auto& o : OFF)
			if (mask.test(o.type) && !(o.type == DISABLED_PARALYZED && UAStrong_ironLeft(obj)))		// the iron order says it itself
			{
				const UnsignedInt until = obj->getDisabledUntil(o.type), now = TheGameLogic->getFrame();
				add(FX_OFF, UnicodeString(o.name), UnicodeString(house && o.type != DISABLED_UNDERPOWERED ? UA_T(L"\u0411\u0443\u0434\u0456\u0432\u043b\u044f \u043d\u0435 \u043f\u0440\u0430\u0446\u044e\u0454", L"The building does not work") : o.words), until > now && until - now < (UnsignedInt)LONGEST ? (Int)(until - now) : 0);
				return;
			}
	}

	void speed( const Object *obj )
	{
		const AIUpdateInterface *ai = obj->getAIUpdateInterface();
		const Locomotor *drive = ai ? ai->getCurLocomotor() : nullptr;
		if (!drive)
			return;
		const Bool onFoot = obj->isKindOf(KINDOF_INFANTRY);
		const Real sound = drive->getMaxSpeedForCondition(BODY_PRISTINE);
		if (sound > 0.0f)
			slower(FX_ENGINE, onFoot ? UA_T(L"\u041f\u043e\u0440\u0430\u043d\u0435\u043d\u043d\u044f", L"Wounded") : UA_T(L"\u041f\u043e\u0448\u043a\u043e\u0434\u0436\u0435\u043d\u0438\u0439 \u0445\u0456\u0434", L"Damaged engine"),
				onFoot ? UA_T(L"\u0406\u0434\u0435 \u043d\u0430 %d%% \u043f\u043e\u0432\u0456\u043b\u044c\u043d\u0456\u0448\u0435, \u0434\u043e\u043a\u0438 \u043d\u0435 \u0432\u0438\u043b\u0456\u043a\u0443\u0454\u0448", L"Walks %d%% slower until healed") : UA_T(L"\u0407\u0434\u0435 \u043d\u0430 %d%% \u043f\u043e\u0432\u0456\u043b\u044c\u043d\u0456\u0448\u0435, \u0434\u043e\u043a\u0438 \u043d\u0435 \u043f\u043e\u043b\u0430\u0433\u043e\u0434\u0438\u0448", L"Moves %d%% slower until it is repaired"),
				drive->getMaxSpeedForCondition(obj->getBodyModule()->getDamageState()) / sound);
		Real now = 1.0f, usual = 1.0f;
		UAMud_speed(obj, drive->getAppearance(), &now, &usual);
		slower(FX_MUD, UA_T(L"\u0411\u043e\u043b\u043e\u0442\u043e", L"Mud"), UA_T(L"\u0414\u043e\u0449: \u043d\u0430 \u0437\u0435\u043c\u043b\u0456 \u0439 \u0442\u0440\u0430\u0432\u0456 \u0457\u0434\u0435 \u043d\u0430 %d%% \u043f\u043e\u0432\u0456\u043b\u044c\u043d\u0456\u0448\u0435. \u041d\u0430 \u0434\u043e\u0440\u043e\u0437\u0456 \u0446\u044c\u043e\u0433\u043e \u043d\u0435\u043c\u0430\u0454", L"Rain: on earth and grass it is %d%% slower. Not on a road"), usual);
		slower(FX_MUD, UA_T(L"\u0414\u043e\u0449", L"Rain"), UA_T(L"\u041f\u0456\u0445\u043e\u0442\u0430 \u0439\u0434\u0435 \u043d\u0430 %d%% \u043f\u043e\u0432\u0456\u043b\u044c\u043d\u0456\u0448\u0435", L"Infantry walks %d%% slower"), UAWeather_speed(drive->getAppearance()));
		slower(FX_BACK, UA_T(L"\u0417\u0430\u0434\u043d\u0456\u0439 \u0445\u0456\u0434", L"Backing off"), UA_T(L"\u0412\u0456\u0434\u0445\u043e\u0434\u0438\u0442\u044c \u043b\u043e\u0431\u043e\u043c \u0434\u043e \u0432\u043e\u0440\u043e\u0433\u0430, \u043d\u0430 %d%% \u043f\u043e\u0432\u0456\u043b\u044c\u043d\u0456\u0448\u0435", L"Keeps its front to the enemy, %d%% slower"), UADrive_speed(ai));
		slower(FX_BRIDGE, UA_T(L"\u041f\u0440\u043e\u0431\u0438\u0442\u0438\u0439 \u043c\u0456\u0441\u0442", L"Broken bridge"), UA_T(L"\u0427\u0435\u0440\u0435\u0437 \u043f\u0440\u043e\u0431\u043e\u0457\u043d\u0438 \u0457\u0434\u0435 \u043d\u0430 %d%% \u043f\u043e\u0432\u0456\u043b\u044c\u043d\u0456\u0448\u0435", L"The holes make it %d%% slower"), UABridgeHoles_speed(obj));
		slower(FX_PONTOON, UA_T(L"\u041f\u043e\u043d\u0442\u043e\u043d", L"Pontoon"), UA_T(L"\u041d\u0430 \u043f\u0435\u0440\u0435\u043f\u0440\u0430\u0432\u0456 \u0457\u0434\u0435 \u043d\u0430 %d%% \u043f\u043e\u0432\u0456\u043b\u044c\u043d\u0456\u0448\u0435", L"On the floating bridge it is %d%% slower"), UAPontoon_speed(obj));
	}

	/// trenches, gates and headquarters: weaker for a while, safe behind the gates
	void defences( const Object *obj )
	{
		Int left = 0;
		UnicodeString t;
		const Real takes = UAAirfield_weak(obj, &left), share = UAGate_share(obj);
		if (takes > 1.0f)
		{
			t.format(UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u0443\u0437\u044f\u0432 \u0430\u0435\u0440\u043e\u043f\u043e\u0440\u0442. \u041e\u0442\u0440\u0438\u043c\u0443\u0454 \u043d\u0430 %d%% \u0431\u0456\u043b\u044c\u0448\u0435 \u0448\u043a\u043e\u0434\u0438", L"The enemy took the airfield. Takes %d%% more damage"), percent(takes - 1.0f));
			add(FX_BREACH, UnicodeString(UA_T(L"\u0421\u043b\u0430\u0431\u0448\u0430 \u043e\u0431\u043e\u0440\u043e\u043d\u0430", L"Weaker defence")), t, left);
		}
		if (share <= 0.0f)
			add(FX_GUARD, UA_T(L"\u0417\u0430 \u0431\u0440\u0430\u043c\u0430\u043c\u0438", L"Behind the gates"), UA_T(L"\u0428\u0442\u0430\u0431 \u043d\u0435\u0432\u0440\u0430\u0437\u043b\u0438\u0432\u0438\u0439, \u0434\u043e\u043a\u0438 \u0441\u0442\u043e\u044f\u0442\u044c \u0443\u0441\u0456 \u0431\u0440\u0430\u043c\u0438, \u0456 \u0437\u0430\u0432\u0436\u0434\u0438 \u0434\u043e 12-\u0457 \u0445\u0432\u0438\u043b\u0438\u043d\u0438", L"The headquarters cannot be hurt while all gates stand, and never before minute 12"));
		else if (share < 1.0f)
			add(FX_GUARD, UA_T(L"\u0417\u0430 \u0431\u0440\u0430\u043c\u0430\u043c\u0438", L"Behind the gates"), UA_T(L"\u041f\u043e\u043b\u043e\u0432\u0438\u043d\u0430 \u0448\u043a\u043e\u0434\u0438, \u0434\u043e\u043a\u0438 \u043f\u0440\u043e\u043b\u043e\u043c\u043b\u0435\u043d\u043e \u043b\u0438\u0448\u0435 \u043e\u0434\u043d\u0443 \u043b\u0456\u043d\u0456\u044e", L"Half the damage while only one lane is open"));
	}

	void lookAt( const Object *obj )
	{
		UnicodeString t;
		spirit(obj);
		if (const Int more = percent(UAInfantry_hitShare(obj) - 1.0f))
		{
			t.format(UA_T(L"+%d%% \u0437\u0434\u043e\u0440\u043e\u0432\u02bc\u044f \u0439 \u0448\u043a\u043e\u0434\u0438, \u0430 \u043f\u043e \u043e\u043a\u043e\u043f\u0430\u0445, \u0431\u0440\u0430\u043c\u0430\u0445 \u0456 \u0448\u0442\u0430\u0431\u0443 \u0448\u043a\u043e\u0434\u0430 \u0432 %.1f \u0440\u0430\u0437\u0430 \u0431\u0456\u043b\u044c\u0448\u0430, \u0457\u0445\u043d\u0456 \u0433\u0430\u0440\u043c\u0430\u0442\u0438 \u0440\u0430\u043d\u044f\u0442\u044c \u0441\u043b\u0430\u0431\u0448\u0435. \u0413\u0443\u0441\u0435\u043d\u0438\u0446\u0456 \u0432\u0436\u0435 \u0440\u0430\u043d\u044f\u0442\u044c, \u0430 \u043d\u0435 \u0432\u0431\u0438\u0432\u0430\u044e\u0442\u044c \u043e\u0434\u0440\u0430\u0437\u0443. \u0417 16-\u0457 \u0445\u0432\u0438\u043b\u0438\u043d\u0438 \u043f\u0456\u0445\u043e\u0442\u0430 \u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0430\u0454 \u0449\u043e\u0445\u0432\u0438\u043b\u0438\u043d\u0438", L"+%d%% health and damage, and %.1f times the damage to trenches, gates and headquarters, whose guns hurt less. Being run over wounds instead of killing. Infantry grows every minute from minute 16"), more, UAInfantry_fortShare());
			add(FX_GROWN, UnicodeString(UA_T(L"\u0417\u0430\u0433\u0430\u0440\u0442\u043e\u0432\u0430\u043d\u0430 \u043f\u0456\u0445\u043e\u0442\u0430", L"Hardened infantry")), t);
		}

		const UnsignedInt frame = TheGameLogic->getFrame();
		const BodyModuleInterface *body = obj->getBodyModule();
		const UnsignedInt *healed = body->getLastHealingTimestamp();
		UnsignedInt strapWhole = 0;
		const UnsignedInt strapLeft = UATourniquet_left(obj->getID(), &strapWhole);
		if (strapLeft)
		{
			Effect& e = add(FX_STRAP, UA_T(L"\u0422\u0443\u0440\u043d\u0456\u043a\u0435\u0442", L"Tourniquet"), UA_T(L"\u041a\u0440\u043e\u0432 \u0437\u0443\u043f\u0438\u043d\u0435\u043d\u043e, \u0437\u0434\u043e\u0440\u043e\u0432\u02bc\u044f \u043f\u043e\u0442\u0440\u043e\u0445\u0443 \u043f\u043e\u0432\u0435\u0440\u0442\u0430\u0454\u0442\u044c\u0441\u044f", L"The bleeding is stopped, health comes back little by little"), (Int)strapLeft);
			e.whole = max(e.whole, (Int)strapWhole);
		}
		else if (healed && *healed != 0 && *healed <= frame && frame - *healed < REPAIR_SHOWS && body->getHealth() < body->getMaxHealth())
			add(FX_REPAIR, obj->isKindOf(KINDOF_INFANTRY) ? UA_T(L"\u041b\u0456\u043a\u0443\u0432\u0430\u043d\u043d\u044f", L"Healing") : UA_T(L"\u0420\u0435\u043c\u043e\u043d\u0442", L"Repair"), UA_T(L"\u041c\u0456\u0446\u043d\u0456\u0441\u0442\u044c \u0432\u0456\u0434\u043d\u043e\u0432\u043b\u044e\u0454\u0442\u044c\u0441\u044f", L"Health is coming back"));

		if (UARescue_lies(obj->getID()))
			add(FX_REPAIR, UA_T(L"\u041f\u043e\u0440\u0430\u043d\u0435\u043d\u0438\u0439", L"Wounded"), UA_T(L"\u041f\u0456\u0434\u0432\u0435\u0434\u0435\u0442\u044c\u0441\u044f, \u044f\u043a\u0449\u043e \u0442\u043e\u0432\u0430\u0440\u0438\u0448 \u0432\u0441\u0442\u0438\u0433\u043d\u0435 \u0434\u043e \u043d\u044c\u043e\u0433\u043e", L"He gets up if a comrade reaches him in time"));
		if (UADig_holds(obj))
		{
			t.format(UA_T(L"\u041d\u0430 %d%% \u043c\u0435\u043d\u0448\u0435 \u0448\u043a\u043e\u0434\u0438 \u0432\u0456\u0434 \u043a\u0443\u043b\u044c, \u0441\u043d\u0430\u0440\u044f\u0434\u0456\u0432 \u0456 \u0440\u0430\u043a\u0435\u0442. \u0412\u0456\u0434 \u0434\u0440\u043e\u043d\u0456\u0432, \u043c\u0456\u043d\u043e\u043c\u0435\u0442\u0430 \u0439 \u0432\u043e\u0433\u043d\u044e \u043d\u0435 \u0440\u044f\u0442\u0443\u0454. \u0412\u0438\u043b\u0430\u0437\u0438\u0442\u0438 \u0442\u0440\u0435\u0431\u0430 \u0447\u0430\u0441", L"%d%% less damage from bullets, shells and rockets. No help against drones, mortars and fire. Climbing out takes time"), UADIG_LESS);
			add(FX_DIG, UnicodeString(UA_T(L"\u0412 \u043e\u043a\u043e\u043f\u0456", L"Dug in")), t);
		}
		else if (const Int left = UADig_left(obj))
			add(FX_DIG, UA_T(L"\u041e\u043a\u043e\u043f\u0443\u0454\u0442\u044c\u0441\u044f", L"Digging in"), UA_T(L"\u0417\u0430\u0445\u0438\u0441\u0442\u0443 \u043d\u0435\u043c\u0430\u0454, \u0434\u043e\u043a\u0438 \u0442\u0440\u0430\u043d\u0448\u0435\u044f \u043d\u0435 \u0433\u043e\u0442\u043e\u0432\u0430", L"No cover until the trench is ready"), left);
		else if (UACover_holds(obj))
		{
			t.format(UA_T(L"\u041d\u0430 %d%% \u043c\u0435\u043d\u0448\u0435 \u0448\u043a\u043e\u0434\u0438 \u0432\u0456\u0434 \u043a\u0443\u043b\u044c, \u0441\u043d\u0430\u0440\u044f\u0434\u0456\u0432 \u0456 \u0440\u0430\u043a\u0435\u0442 \u0437 \u0431\u043e\u043a\u0443 \u0443\u043a\u0440\u0438\u0442\u0442\u044f. \u0411\u043e\u0454\u0446\u044c \u0437\u0430\u043b\u0456\u0433 \u0441\u0430\u043c, \u0442\u0432\u0456\u0439 \u043d\u0430\u043a\u0430\u0437 \u0434\u043b\u044f \u043d\u044c\u043e\u0433\u043e \u0433\u043e\u043b\u043e\u0432\u043d\u0456\u0448\u0438\u0439", L"%d%% less damage from bullets, shells and rockets that come from behind the cover. He took it by himself, your order comes first"), UACOVER_LESS);
			add(FX_DIG, UnicodeString(UA_T(L"\u0417\u0430 \u0443\u043a\u0440\u0438\u0442\u0442\u044f\u043c", L"In cover")), t);
		}
		if (const Int left = UAField_framesLeft(obj))
		{
			t.format(UA_T(L"\u041d\u0430 %d%% \u043c\u0435\u043d\u0448\u0435 \u0448\u043a\u043e\u0434\u0438, \u0434\u043e\u043a\u0438 \u0432 \u0434\u0438\u043c\u0443", L"%d%% less damage while in the smoke"), percent(1.0f - UAFIELD_THROUGH));
			add(FX_SMOKE, UnicodeString(UA_T(L"\u0414\u0438\u043c\u043e\u0432\u0430 \u0437\u0430\u0432\u0456\u0441\u0430", L"Smoke screen")), t, left);
		}
		// smoke grenades and some buildings give the status to everything around, buildings too: it hides only what has the module for it
		if (const StealthUpdate *stealth = obj->getStealth())
		{
			const Int left = max(stealth->uaHiddenBy(OBJECT_STATUS_RIDER7) ? until(obj->uaStatusEnds(OBJECT_STATUS_RIDER7)) : 0, stealth->uaHiddenBy(OBJECT_STATUS_RIDER8) ? until(obj->uaStatusEnds(OBJECT_STATUS_RIDER8)) : 0);
			if (left > 0)
				add(FX_HIDE, UA_T(L"\u041c\u0430\u0441\u043a\u0443\u0432\u0430\u043d\u043d\u044f", L"Hidden"), stealth->uaShotReveals()
					? UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u0432\u0430\u0441 \u043d\u0435 \u0431\u0430\u0447\u0438\u0442\u044c, \u043f\u043e\u043a\u0438 \u0432\u0438 \u043d\u0435 \u0441\u0442\u0440\u0456\u043b\u044f\u0454\u0442\u0435. \u0417\u043d\u0430\u0439\u0442\u0438 \u043c\u043e\u0436\u0443\u0442\u044c \u043b\u0438\u0448\u0435 \u0440\u043e\u0437\u0432\u0456\u0434\u043a\u0430 \u0439 \u0440\u0430\u0434\u0430\u0440\u0438", L"The enemy cannot see you until you fire. Only scouts and radars can find you")
					: UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u0432\u0430\u0441 \u043d\u0435 \u0431\u0430\u0447\u0438\u0442\u044c, \u043d\u0430\u0432\u0456\u0442\u044c \u043a\u043e\u043b\u0438 \u0432\u0438 \u0441\u0442\u0440\u0456\u043b\u044f\u0454\u0442\u0435. \u0417\u043d\u0430\u0439\u0442\u0438 \u043c\u043e\u0436\u0443\u0442\u044c \u043b\u0438\u0448\u0435 \u0440\u043e\u0437\u0432\u0456\u0434\u043a\u0430 \u0439 \u0440\u0430\u0434\u0430\u0440\u0438", L"The enemy cannot see you, even when you fire. Only scouts and radars can find you"), renewed(obj, frame + left) ? 0 : left);
		}
		if (UASpecOps_isPrecious(obj) && obj->testStatus(OBJECT_STATUS_STEALTHED))
			add(FX_HIDE, UA_T(L"\u041c\u0430\u0441\u043a\u0443\u0432\u0430\u043d\u043d\u044f", L"Hidden"), obj->testStatus(OBJECT_STATUS_DETECTED)
				? UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u043f\u043e\u0440\u0443\u0447 \u0456 \u0431\u0430\u0447\u0438\u0442\u044c \u0432\u0430\u0441", L"An enemy is near and sees you")
				: UASpecOps_covered(obj) ? UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u0432\u0430\u0441 \u043d\u0435 \u0431\u0430\u0447\u0438\u0442\u044c, \u0434\u043e\u043a\u0438 \u0432\u0438 \u043d\u0435 \u0440\u0443\u0445\u0430\u0454\u0442\u0435\u0441\u044c \u0456 \u043d\u0435 \u0441\u0442\u0440\u0456\u043b\u044f\u0454\u0442\u0435. \u0417\u043d\u0430\u0439\u0442\u0438 \u043c\u043e\u0436\u0443\u0442\u044c \u043f\u0456\u0445\u043e\u0442\u0430 \u0432\u043f\u0440\u0438\u0442\u0443\u043b, \u0440\u043e\u0437\u0432\u0456\u0434\u043d\u0438\u043a\u0438 \u0439 \u0434\u0440\u043e\u043d\u0438", L"The enemy does not see you while you stand still and hold fire. Infantry beside you, scouts and drones can find you")
				: UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u0432\u0430\u0441 \u043d\u0435 \u0431\u0430\u0447\u0438\u0442\u044c, \u0434\u043e\u043a\u0438 \u0432\u0438 \u043d\u0435 \u0441\u0442\u0440\u0456\u043b\u044f\u0454\u0442\u0435. \u0417\u043d\u0430\u0439\u0442\u0438 \u043c\u043e\u0436\u0443\u0442\u044c \u043f\u0456\u0445\u043e\u0442\u0430 \u0432\u043f\u0440\u0438\u0442\u0443\u043b, \u0440\u043e\u0437\u0432\u0456\u0434\u043d\u0438\u043a\u0438 \u0439 \u0434\u0440\u043e\u043d\u0438", L"The enemy does not see you until you fire. Infantry beside you, scouts and drones can find you"));
		// a machine in ambush: the words say what is wrong, too
		switch (UAAmbush_state(obj))
		{
			case UAAMBUSH_HIDDEN:
				add(FX_HIDE, UA_T(L"\u0417\u0430\u0441\u0456\u0434\u043a\u0430", L"Ambush"), UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u0432\u0430\u0441 \u043d\u0435 \u0431\u0430\u0447\u0438\u0442\u044c. \u041f\u0435\u0440\u0448\u0435 \u0432\u043b\u0443\u0447\u0430\u043d\u043d\u044f \u0432 \u0442\u0435\u0445\u043d\u0456\u043a\u0443 \u043d\u0430 50% \u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0435. \u0417\u043d\u0430\u0439\u0442\u0438 \u043c\u043e\u0436\u0443\u0442\u044c \u043f\u0456\u0445\u043e\u0442\u0430 \u0439 \u0442\u0435\u0445\u043d\u0456\u043a\u0430 \u0432\u043f\u0440\u0438\u0442\u0443\u043b, \u0434\u0440\u043e\u043d\u0438, \u0430\u0432\u0456\u0430\u0446\u0456\u044f \u0442\u0430 \u0432\u0435\u0436\u0456, \u0430 \u0449\u0435 \u0441\u043f\u0430\u043b\u0430\u0445\u0438 \u043f\u0456\u0441\u043b\u044f 6 \u0441\u0435\u043a\u0443\u043d\u0434 \u0441\u0442\u0440\u0456\u043b\u044c\u0431\u0438", L"The enemy does not see you. The first hit on a machine is 50% stronger. Infantry and machines beside you, drones, aircraft and towers can find you, and so do the flashes after 6 seconds of fire"));
				break;
			case UAAMBUSH_SEEN:
				add(FX_HIDE, UA_T(L"\u0417\u0430\u0441\u0456\u0434\u043a\u0443 \u0432\u0438\u0434\u043d\u043e", L"Ambush is seen"), UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u043f\u043e\u0440\u0443\u0447 \u0430\u0431\u043e \u0437\u0433\u043e\u0440\u0438, \u0447\u0438 \u0432\u0430\u0441 \u0432\u0438\u0434\u0430\u043b\u0438 \u0441\u043f\u0430\u043b\u0430\u0445\u0438. \u0421\u0445\u043e\u0432\u0430\u0454\u0442\u0435\u0441\u044c \u0437\u043d\u043e\u0432\u0443 \u043f\u0456\u0441\u043b\u044f 6 \u0441\u0435\u043a\u0443\u043d\u0434 \u0442\u0438\u0448\u0456 \u0430\u0431\u043e \u0432 \u0456\u043d\u0448\u043e\u043c\u0443 \u043c\u0456\u0441\u0446\u0456", L"The enemy is near or above, or your flashes gave you away. You are hidden again after 6 quiet seconds or in another place"));
				break;
			case UAAMBUSH_OPEN:
				add(FX_HIDE, UA_T(L"\u041d\u0435\u043c\u0430\u0454 \u043a\u0443\u0449\u0456\u0432", L"No growth"), UA_T(L"\u0422\u0443\u0442 \u0437\u0430\u0441\u0456\u0434\u043a\u0430 \u043d\u0435 \u0445\u043e\u0432\u0430\u0454. \u041f\u043e\u0441\u0442\u0430\u0432\u0442\u0435 \u043c\u0430\u0448\u0438\u043d\u0443 \u043c\u0456\u0436 \u043a\u0443\u0449\u0430\u043c\u0438 \u0447\u0438 \u0434\u0435\u0440\u0435\u0432\u0430\u043c\u0438", L"The ambush does not hide here. Put the machine among bushes or trees"));
				break;
			default:
				break;
		}
		if (UASpecOps_markedBy(obj) != 0)
		{
			t.format(UA_T(L"\u0420\u043e\u0437\u0432\u0456\u0434\u043d\u0438\u043a\u0438 \u0431\u0430\u0447\u0430\u0442\u044c \u0446\u044e \u0446\u0456\u043b\u044c: \u0430\u0440\u0442\u0438\u043b\u0435\u0440\u0456\u044f, \u043c\u0456\u043d\u043e\u043c\u0435\u0442\u0438 \u0439 \u043c\u0430\u043b\u0456 \u0434\u0440\u043e\u043d\u0438 \u0431\u02bc\u044e\u0442\u044c \u043d\u0430 %d%% \u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0435", L"Scouts watch this target: artillery, mortars and small drones hit it %d%% harder"), (Int)UASPEC_MORE);
			add(FX_MARK, UnicodeString(UA_T(L"\u041f\u043e\u0437\u043d\u0430\u0447\u0435\u043d\u0430 \u0440\u043e\u0437\u0432\u0456\u0434\u043a\u043e\u044e", L"Marked by scouts")), t);
		}
		if (const Int left = UACrew_wounded(obj))
			add(FX_ENGINE, UA_T(L"\u0415\u043a\u0456\u043f\u0430\u0436 \u043f\u043e\u0440\u0430\u043d\u0435\u043d\u043e", L"Crew wounded"), UA_T(L"\u0429\u0435 \u043e\u0434\u0438\u043d \u043f\u043e\u0441\u0442\u0440\u0456\u043b \u0441\u043d\u0430\u0439\u043f\u0435\u0440\u043a\u0438, \u0456 \u043c\u0430\u0448\u0438\u043d\u0430 \u0441\u0442\u0430\u043d\u0435 \u043f\u043e\u0440\u043e\u0436\u043d\u044c\u043e\u044e", L"One more shot of the sniper and the machine stands empty"), left);
		Int mines = 0;
		const Int ready = UASpecOps_minesReady(obj, &mines);
		if (ready == 0)
			add(FX_DIG, UA_T(L"\u041c\u0456\u043d\u0430 \u0433\u043e\u0442\u0443\u0454\u0442\u044c\u0441\u044f", L"Mine in work"), UA_T(L"\u041e\u0434\u043d\u0430 \u043c\u0456\u043d\u0430 \u043d\u0430 20 \u0441\u0435\u043a\u0443\u043d\u0434", L"One mine in 20 seconds"), mines);
		else if (ready == 1)
		{
			t.format(UA_T(L"\u041c\u0456\u043d\u0430 \u0433\u043e\u0442\u043e\u0432\u0430. \u0429\u0435 \u043c\u043e\u0436\u043d\u0430 \u043f\u043e\u0441\u0442\u0430\u0432\u0438\u0442\u0438: %d", L"A mine is ready. More to lay: %d"), mines);
			add(FX_DIG, UnicodeString(UA_T(L"\u041c\u0456\u043d\u0438", L"Mines")), t);
		}
		if (const Int left = UABlackout_hides(obj))
			add(FX_DARK, UA_T(L"\u041d\u0456\u0447\u043d\u0435 \u043c\u0430\u0441\u043a\u0443\u0432\u0430\u043d\u043d\u044f", L"Night blackout"), UA_T(L"\u041f\u043e\u043b\u043e\u0432\u0438\u043d\u0430 \u0432\u043e\u0440\u043e\u0436\u0438\u0445 \u043f\u043e\u0441\u0442\u0440\u0456\u043b\u0456\u0432 \u043b\u0435\u0442\u0438\u0442\u044c \u043c\u0438\u043c\u043e", L"Half of the enemy\u2019s shots miss"), left);
		if (const Int left = UAStrong_netLeft(obj))
			add(FX_DOME, UA_T(L"\u041d\u0435\u0431\u0435\u0441\u043d\u0430 \u0441\u0456\u0442\u043a\u0430", L"Sky net"), UA_T(L"\u0417\u0431\u0438\u0432\u0430\u0454 \u0432\u043e\u0440\u043e\u0436\u0456 \u0440\u0430\u043a\u0435\u0442\u0438 \u0439 \u0434\u0440\u043e\u043d\u0438 \u043d\u0430\u0434 \u043a\u043e\u043b\u043e\u043c. \u0421\u043d\u0430\u0440\u044f\u0434\u0438 \u0439 \u043a\u0443\u043b\u0456 \u043f\u0440\u043e\u043b\u0456\u0442\u0430\u044e\u0442\u044c", L"Shoots down enemy missiles and drones above the circle. Shells and bullets pass"), left);
		if (const Int left = UAStrong_liftLeft(obj))
			add(FX_LIFT, UA_T(L"\u0415\u0432\u0430\u043a\u0443\u0430\u0446\u0456\u044f", L"Evacuation"), UA_T(L"\u0421\u0442\u043e\u0457\u0442\u044c, \u0430 \u0442\u043e\u0434\u0456 \u043f\u043e\u0432\u0435\u0440\u043d\u0435\u0442\u044c\u0441\u044f \u043d\u0430 \u0431\u0430\u0437\u0443 \u0446\u0456\u043b\u043e\u044e", L"Stands still, then comes home repaired"), left);
		if (const Int left = UAStrong_ironLeft(obj))
			add(FX_IRON, UA_T(L"\u0417\u0430\u043b\u0456\u0437\u043d\u0438\u0439 \u043d\u0430\u043a\u0430\u0437", L"Iron order"), UA_T(L"\u041d\u0435 \u0433\u0438\u043d\u0435, \u0430\u043b\u0435 \u0439 \u043d\u0435 \u0440\u0443\u0445\u0430\u0454\u0442\u044c\u0441\u044f", L"Cannot die, but cannot move either"), left);
		const Bool fort = obj->getTemplate()->getName().startsWith("UA_RubizhFort") || obj->getTemplate()->getName().startsWith("UA_RubizhGateFort");
		if (const Int left = obj->isKindOf(KINDOF_STRUCTURE) ? UABaseHold_holds(obj) : 0)
			add(FX_GLYPH, UA_T(L"\u0422\u0440\u0438\u043c\u0430\u0442\u0438 \u0440\u0443\u0431\u0456\u0436!", L"Hold the line!"), fort ? UA_T(L"\u0429\u0438\u0442\u0438 \u0442\u0440\u0438\u043c\u0430\u044e\u0442\u044c \u0431\u0443\u0434\u044c-\u044f\u043a\u0438\u0439 \u0443\u0434\u0430\u0440", L"The shields stop every blow") : UA_T(L"\u0429\u0438\u0442\u0438 \u0442\u0440\u0438\u043c\u0430\u044e\u0442\u044c \u0443\u0441\u0435, \u043a\u0440\u0456\u043c \u0441\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u0457", L"The shields stop everything but superweapons"), left);
		if (obj->isKindOf(KINDOF_STRUCTURE))
			defences(obj);
		static const NameKeyType FIRE = NAMEKEY("FlammableUpdate"), POISON = NAMEKEY("PoisonedBehavior");
		const FlammableUpdate *fire = static_cast<const FlammableUpdate *>(obj->findUpdateModule(FIRE));
		if (const Int left = fire ? until(fire->uaEnds()) : 0)
			add(FX_FIRE, UA_T(L"\u0413\u043e\u0440\u0438\u0442\u044c", L"On fire"), UA_T(L"\u0412\u0442\u0440\u0430\u0447\u0430\u0454 \u043c\u0456\u0446\u043d\u0456\u0441\u0442\u044c, \u0434\u043e\u043a\u0438 \u043d\u0435 \u0437\u0433\u0430\u0441\u043d\u0435", L"Loses health until the fire is out"), left);
		const PoisonedBehavior *poison = static_cast<const PoisonedBehavior *>(obj->findUpdateModule(POISON));
		if (const Int left = poison ? until(poison->uaEnds()) : 0)
			add(FX_POISON, UA_T(L"\u041e\u0442\u0440\u0443\u0454\u043d\u043d\u044f", L"Poisoned"), UA_T(L"\u0412\u0442\u0440\u0430\u0447\u0430\u0454 \u0437\u0434\u043e\u0440\u043e\u0432\u02bc\u044f. \u041b\u0456\u043a\u0443\u0432\u0430\u043d\u043d\u044f \u043e\u0434\u0440\u0430\u0437\u0443 \u0437\u043d\u0456\u043c\u0430\u0454 \u043e\u0442\u0440\u0443\u0442\u0443", L"Loses health. Healing ends it at once"), left);

		if (!obj->isKindOf(KINDOF_STRUCTURE))
			speed(obj);
		if (UAStrong_hushed(obj))
			add(FX_HUSH, UA_T(L"\u0420\u0430\u0434\u0456\u043e\u0442\u0438\u0448\u0430", L"Radio silence"), UA_T(L"\u0422\u0443\u0442 \u043d\u0435\u043c\u0430\u0454 \u0437\u0434\u0456\u0431\u043d\u043e\u0441\u0442\u0435\u0439, \u0434\u0438\u043c\u0443 \u0439 \u0440\u0435\u043c\u043e\u043d\u0442\u0443. \u0412\u0438\u0432\u0435\u0434\u0456\u0442\u044c \u0432\u0456\u0439\u0441\u044c\u043a\u0430 \u0437 \u043a\u043e\u043b\u0430", L"No abilities, smoke or repair here. Leave the circle"));
		const Bool faerie = obj->testStatus(OBJECT_STATUS_FAERIE_FIRE);
		if (faerie || obj->testStatus(OBJECT_STATUS_MARKED))
		{
			WeaponBonus bonus;
			TheGlobalData->m_weaponBonusSet->appendBonuses(bit(faerie ? WEAPONBONUSCONDITION_TARGET_FAERIE_FIRE : WEAPONBONUSCONDITION_TARGET_MARKED), bonus);
			t.format(UA_T(L"\u041b\u0430\u0437\u0435\u0440 \u043d\u0430\u0432\u043e\u0434\u0438\u0442\u044c \u043d\u0430 \u0446\u0456\u043b\u044c: \u043f\u043e \u043d\u0456\u0439 \u0441\u0442\u0440\u0456\u043b\u044f\u044e\u0442\u044c \u043d\u0430 %d%% \u0447\u0430\u0441\u0442\u0456\u0448\u0435", L"A laser shows the target: it is shot at %d%% more often"), percent(bonus.getField(WeaponBonus::RATE_OF_FIRE) - 1.0f));
			add(FX_LIT, UnicodeString(UA_T(L"\u041f\u0456\u0434\u0441\u0432\u0456\u0447\u0435\u043d\u043e", L"Lit up")), t);
		}
		switchedOff(obj);
	}

	/// who carries a mark of the other side: the numbers of the marks are few, so they are gone through once
	void marks( const std::vector<const Object *>& all )
	{
		for (Int side = 1; side <= 2; ++side)
		{
			UACoalitionMark list[UACOALITION_FRIENDS + 1];
			const Int count = UACoalition_marks(side, list);
			for (Int i = 0; i < count; ++i)
				for (const Object *obj : all)
					if (obj == list[i].target)
					{
						UnicodeString t;
						t.format(UA_T(L"\u0423\u0441\u0456 \u0432\u043e\u0440\u043e\u0433\u0438 \u0431\u0430\u0447\u0430\u0442\u044c \u0446\u044e \u0446\u0456\u043b\u044c \u0456 \u0431\u02bc\u044e\u0442\u044c \u0457\u0457 \u043d\u0430 %d%% \u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0435", L"Every enemy sees this target and hits it %d%% harder"), percent(UACOALITION_MARK_BONUS - 1.0f));
						add(FX_MARK, UnicodeString(UA_T(L"\u041f\u043e\u0437\u043d\u0430\u0447\u0435\u043d\u0430 \u0446\u0456\u043b\u044c", L"Marked target")), t, list[i].framesLeft);
					}
		}
	}

	/// only what the player at this computer may know
	Bool mayKnow( const Object *obj, const Player *me )
	{
		if (obj->isEffectivelyDead() || !obj->getBodyModule() || obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			return FALSE;
		const Int side = UAHud_sideOfObject(obj);
		if (obj->getControllingPlayer() == me || (side != 0 && side == UAHud_side(me)))
			return TRUE;
		return obj->getShroudedStatus(me->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR && !(obj->testStatus(OBJECT_STATUS_DISGUISED) && !obj->testStatus(OBJECT_STATUS_DETECTED));
	}

	void look( const Player *me )
	{
		Int wholes[FX_COUNT];
		for (Int i = 0; i < FX_COUNT; ++i)
			wholes[i] = s_found[i].whole;
		for (Effect& e : s_found)
			e = Effect();
		std::vector<const Object *> all;
		for (const Drawable *draw : *TheInGameUI->getAllSelectedDrawables())
			if (const Object *obj = draw ? draw->getObject() : nullptr)
				if (mayKnow(obj, me))
					all.push_back(obj);
		s_all = (Int)all.size();
		for (const Object *obj : all)
			lookAt(obj);
		marks(all);
		// the clock starts full with what was left when the sign came
		for (Int i = 0; i < FX_COUNT; ++i)
		{
			Effect& e = s_found[i];
			e.whole = e.left ? max(e.whole ? e.whole : wholes[i], e.left) : 0;
		}
	}

	const Image *picture( Int kind )
	{
		static const Image *s_images[FX_COUNT] = {};
		if (!s_images[kind] && TheMappedImageCollection)
			s_images[kind] = TheMappedImageCollection->findImageByName(PICTURES[kind]);
		return s_images[kind];
	}

	void number( Int slot, Int n, const IRegion2D& r )
	{
		static DisplayString *s_texts[FX_COUNT] = {};
		if (!s_texts[slot])
			s_texts[slot] = TheDisplayStringManager->newDisplayString();
		DisplayString *d = s_texts[slot];
		GameFont *font = TheWindowManager->winFindFont("UAOswald", max(8, (Int)(0.75f * UAHud_letters(15.0f) + 0.5f)), FALSE);
		if (font && d->getFont() != font)
			d->setFont(font);
		UnicodeString t;
		t.format(L"%d", n);
		if (d->getText().compare(t) != 0)
			d->setText(t);
		Int w = 0, h = 0;
		d->getSize(&w, &h);
		// inside the frame, which has to stay whole
		const Real k = UAHud_barScale();
		const Int in = max(2, (Int)(3.2f * k + 0.5f)), pad = max(1, (Int)(2.0f * k + 0.5f)), x = r.hi.x - in - pad - w, y = r.hi.y - in - h + pad;
		TheDisplay->drawFillRect(x - pad, y + pad, r.hi.x - in - x + pad, r.hi.y - in - y - pad, GameMakeColor(10, 12, 9, 215));
		d->draw(x, y, GameMakeColor(239, 236, 226, 255), 0);
	}

	/// the frame, green for what helps, red for what hurts, gold for the glyph and the gates. Without an end it stays whole. It starts at the middle of the upper edge and runs out clockwise with the time
	void frame( const IRegion2D& r, Real thick, Int kind, Real left )
	{
		const Real in = 0.5f * thick, x0 = r.lo.x + in, y0 = r.lo.y + in, x1 = r.hi.x - in, y1 = r.hi.y - in, cut = 7.0f / 48.0f * (r.hi.x - r.lo.x), mid = 0.5f * (x0 + x1);
		const Coord2D way[] = { { mid, y0 }, { x1 - cut, y0 }, { x1, y0 + cut }, { x1, y1 - cut }, { x1 - cut, y1 }, { x0 + cut, y1 }, { x0, y1 - cut }, { x0, y0 + cut }, { x0 + cut, y0 }, { mid, y0 } };
		const Int parts = (Int)ARRAY_SIZE(way) - 1;
		Real length[ARRAY_SIZE(way)], all = 0.0f;
		for (Int i = 0; i < parts; ++i)
			all += length[i] = sqrtf(sqr(way[i + 1].x - way[i].x) + sqr(way[i + 1].y - way[i].y));
		const Color lit = isGold(kind) ? GameMakeColor(255, 196, 72, 255) : kind >= FX_BAD ? GameMakeColor(240, 86, 58, 255) : GameMakeColor(132, 214, 88, 255), spent = GameMakeColor(48, 51, 46, 255);
		auto piece = [&]( Coord2D a, Coord2D b, Color c, Bool joins )
		{
			const Real l = max(0.01f, sqrtf(sqr(b.x - a.x) + sqr(b.y - a.y))), more = joins ? 0.22f * thick / l : 0.0f;		// a little longer, so that the corners close
			TheDisplay->drawLine((Int)(a.x - (b.x - a.x) * more + 0.5f), (Int)(a.y - (b.y - a.y) * more + 0.5f), (Int)(b.x + (b.x - a.x) * more + 0.5f), (Int)(b.y + (b.y - a.y) * more + 0.5f), thick, c);
		};
		Real gone = (1.0f - left) * all;
		for (Int i = 0; i < parts; ++i)
		{
			const Real here = clamp(0.0f, gone, length[i]), part = here / length[i];
			const Coord2D at = { way[i].x + (way[i + 1].x - way[i].x) * part, way[i].y + (way[i + 1].y - way[i].y) * part };
			if (here > 0.0f)
				piece(way[i], at, spent, part >= 1.0f);
			if (part < 1.0f)
				piece(at, way[i + 1], lit, TRUE);
			gone -= here;
		}
	}
}

UAShotChange UAEffects_shot( const Object *obj, const Weapon *gun )
{
	const Int PASSING[] =
	{
		WEAPONBONUSCONDITION_HORDE, WEAPONBONUSCONDITION_NATIONALISM, WEAPONBONUSCONDITION_FANATICISM, WEAPONBONUSCONDITION_ENTHUSIASTIC, WEAPONBONUSCONDITION_SUBLIMINAL,
		WEAPONBONUSCONDITION_FRENZY_ONE, WEAPONBONUSCONDITION_FRENZY_TWO, WEAPONBONUSCONDITION_FRENZY_THREE, WEAPONBONUSCONDITION_BATTLEPLAN_BOMBARDMENT,
		WEAPONBONUSCONDITION_BATTLEPLAN_HOLDTHELINE, WEAPONBONUSCONDITION_BATTLEPLAN_SEARCHANDDESTROY, WEAPONBONUSCONDITION_TARGET_FAERIE_FIRE, WEAPONBONUSCONDITION_TARGET_MARKED
	};
	WeaponBonusConditionFlags passing = 0;
	for (Int p : PASSING)
		passing |= bit(p);
	WeaponBonus now, normal;
	gun->uaBonus(obj, now);
	// the bonuses add up, so those that pass can be taken out again
	WeaponBonus part;
	const WeaponBonusConditionFlags flags = obj->getWeaponBonusCondition() & passing;
	if (TheGlobalData->m_weaponBonusSet)
		TheGlobalData->m_weaponBonusSet->appendBonuses(flags, part);
	if (const WeaponBonusSet *extra = gun->getTemplate()->getExtraBonus())
		extra->appendBonuses(flags, part);
	for (Int f = 0; f < WeaponBonus::FIELD_COUNT; ++f)
		normal.setField((WeaponBonus::Field)f, now.getField((WeaponBonus::Field)f) - part.getField((WeaponBonus::Field)f) + 1.0f);

	UAShotChange c;
	c.normal = REAL_TO_INT(gun->getTemplate()->getPrimaryDamage(normal) * UAExp_hitShare(obj) * UAInfantry_hitShare(obj) + 0.5f);
	c.more = REAL_TO_INT(gun->getTemplate()->getPrimaryDamage(now) * UAExp_hitShare(obj) * UAInfantry_hitShare(obj) + 0.5f) - c.normal;
	Real rate = now.getField(WeaponBonus::RATE_OF_FIRE) / max(0.01f, normal.getField(WeaponBonus::RATE_OF_FIRE));
	AIUpdateInterface *ai = const_cast<Object *>(obj)->getAIUpdateInterface();
	if (ai && ai->getWhichTurretForWeaponSlot(gun->getWeaponSlot(), nullptr) != TURRET_INVALID)
		rate *= UADrive_loading(ai);
	c.rate = percent(rate - 1.0f);
	const DisabledType STOPS[] = { DISABLED_UNMANNED, DISABLED_EMP, DISABLED_HACKED, DISABLED_SUBDUED, DISABLED_PARALYZED, DISABLED_UNDERPOWERED };
	const DisabledMaskType mask = obj->getDisabledFlags();
	for (DisabledType d : STOPS)
		if (mask.test(d) && !(d == DISABLED_PARALYZED && UAStrong_ironLeft(obj)))		// the iron order leaves the gun
		{
			c.more = -c.normal;
			c.rate = 0;
		}
	return c;
}

Real UAEffects_taken( const Object *obj )
{
	Int left = 0;
	Real share = obj->getBodyModule()->getDamageScalar() * UAAirfield_weak(obj, &left) * UAGate_share(obj);
	if (UAField_framesLeft(obj))
		share *= UAFIELD_THROUGH;
	if (UADig_holds(obj))
		share = min(share, share * (1.0f - UADIG_LESS / 100.0f) / (UAField_framesLeft(obj) ? UAFIELD_THROUGH : 1.0f));
	if (obj->isKindOf(KINDOF_STRUCTURE) && UABaseHold_holds(obj))
		share = 0.0f;
	Bool marked = FALSE;
	for (Int side = 1; side <= 2; ++side)
	{
		UACoalitionMark list[UACOALITION_FRIENDS + 1];
		const Int count = UACoalition_marks(side, list);
		for (Int i = 0; i < count; ++i)
			marked = marked || list[i].target == obj;
	}
	return marked ? share * UACOALITION_MARK_BONUS : share;
}

Bool UAEffects_draw( const IRegion2D& row, IRegion2D *out )
{
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	const Int selected = TheInGameUI->getSelectCount();
	if (!me || selected <= 0)
	{
		s_selected = 0;
		return FALSE;
	}
	const Drawable *draw = TheInGameUI->getFirstSelectedDrawable();
	const ObjectID first = draw && draw->getObject() ? draw->getObject()->getID() : INVALID_ID;
	const UnsignedInt ms = timeGetTime();
	if (first != s_first || selected != s_selected || ms - s_lookMs >= LOOK_MS)
	{
		if (first != s_first || selected != s_selected)
			for (Effect& e : s_found)
				e = Effect();
		s_first = first;
		s_selected = selected;
		s_lookMs = ms;
		look(me);
	}
	const Real k = UAHud_barScale();
	const Int size = max(18, (Int)(46.0f * k + 0.5f)), gap = max(2, (Int)(5.0f * k + 0.5f));
	IRegion2D r;
	r.lo.x = row.lo.x;
	r.hi.y = row.hi.y;
	Int signs = 0;
	for (Int i = 0; i < FX_COUNT; ++i)
		signs += s_found[i].count > 0 && picture(i) ? 1 : 0;
	if (UAUnits_needs(r.lo.x + signs * (size + gap) + gap))		// the groups stand in the middle of this line: too many signs go above them
		r.hi.y -= (Int)(82.0f * k);
	r.lo.y = r.hi.y - size;
	*out = r;
	Bool any = FALSE;
	for (Int i = 0; i < FX_COUNT; ++i)
	{
		const Effect& e = s_found[i];
		const Image *image = e.count > 0 ? picture(i) : nullptr;
		if (!image)
			continue;
		r.hi.x = r.lo.x + size;
		out->hi.x = r.hi.x;
		any = TRUE;
		const Int rim = (Int)(size * 4.0f / 48.0f + 0.5f);				// clear pixels of the picture round the field, for its shadow
		TheDisplay->drawImage(image, r.lo.x - rim, r.lo.y - rim, r.hi.x + rim, r.hi.y + rim);
		frame(r, max(2.0f, 3.2f * k), i, e.whole > 0 ? clamp(0.0f, (Real)e.left / e.whole, 1.0f) : 1.0f);
		if (s_all > 1)
			number(i, e.count, r);

		UnicodeString hint = e.name, more;
		if (e.left > 0)
		{
			more.format(UA_T(L", \u0449\u0435 %d \u0441", L", %d s left"), (e.left + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND);
			hint.concat(more);
		}
		if (s_all > 1)
		{
			more.format(UA_T(L" (%d \u0437 %d)", L" (%d of %d)"), e.count, s_all);
			hint.concat(more);
		}
		hint.concat(L"\n");
		hint.concat(e.words);
		UAHud_hint(r, hint, isGold(i) ? GameMakeColor(142, 98, 22, 245) : i >= FX_BAD ? GameMakeColor(150, 52, 38, 245) : GameMakeColor(62, 110, 48, 245));
		r.lo.x = r.hi.x + gap;
	}
	return any;
}

void UAEffects_print()
{
	const Player *me = ThePlayerList->getLocalPlayer();
	look(me);
	const Drawable *draw = TheInGameUI->getFirstSelectedDrawable();
	const Object *obj = draw ? draw->getObject() : nullptr;
	fprintf(stderr, "[EFFECTS] frame %u, %d selected, %s", TheGameLogic->getFrame(), s_all, obj ? obj->getTemplate()->getName().str() : "-");
	for (Int i = 0; i < FX_COUNT; ++i)
		if (s_found[i].count)
			fprintf(stderr, " | %c%s x%d %d/%d%s", i >= FX_BAD ? '-' : '+', PICTURES[i] + 6, s_found[i].count, s_found[i].left, s_found[i].whole, picture(i) ? "" : " NO PICTURE");
	if (const Weapon *gun = obj ? obj->getWeaponInWeaponSlot(PRIMARY_WEAPON) : nullptr)
	{
		const UAShotChange c = UAEffects_shot(obj, gun);
		fprintf(stderr, " | shot %d%+d, rate %+d%%", c.normal, c.more, c.rate);
	}
	if (obj && obj->getBodyModule())
		fprintf(stderr, " | takes %.2f", UAEffects_taken(obj));
	fprintf(stderr, "\n");
}
