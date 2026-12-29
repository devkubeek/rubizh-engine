// UA build, Rubizh map: the infantry grows late in a match. See UAInfantry.h.
// Game logic: runs the same way on every computer.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/ThingTemplate.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/UAGunField.h"
#include "GameLogic/UAInfantry.h"
#include "GameLogic/UATrench.h"

namespace
{
	const Int STEPS = 10;						///< one a minute, the last one in minute 25
	const Int FORT_STEPS = 30;			///< against the defences it goes on until minute 35, after STEPS two a minute: equal sides would fight for ever
	const Real EACH = 0.04f;				///< of health and of damage. With a trench of its own (50 % less) a soldier lasts twice as long at most
	const Real FORT_EACH = 1.0f;		///< of damage to the defences
	const Real COVER_EACH = 0.4f;		///< the guns of the defences do 1 / (1 + this for each step) to a soldier: he has to get there first

	const Real CRUSHED = 0.4f;			///< of the health: what tracks cost a soldier by then, not his life. Around a headquarters most of them died that way
	const Int CRUSH_FRAMES = 15;		///< so often while he is under them

	const Real HQ_EACH = 0.15f;			///< machines hit a headquarters harder too, but only after STEPS: 4 times at minute 35

	enum { BY_MEN, BY_REST, MEN_LOST, NOTES };
	Real s_notes[3][NOTES] = {};		///< self-test, of a minute: what the defences of a side took from soldiers and from all others, and what they did to soldiers

	Int stepNow( Int most = STEPS )
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (frame < UATRENCH_LAST || !TheScriptEngine || !TheScriptEngine->getCounter("RubizhWave"))
			return 0;
		const Int minutes = 1 + (Int)((frame - UATRENCH_LAST) / (60 * LOGICFRAMES_PER_SECOND));
		return min(most, minutes + max(0, minutes - STEPS));
	}

	Bool grows( const Object *obj )
	{
		return obj && obj->isKindOf(KINDOF_INFANTRY) && !obj->isKindOf(KINDOF_PROJECTILE) && UAHud_sideOfObject(obj) != 0;
	}

	Bool isFort( const Object *obj )
	{
		const AsciiString& name = obj->getTemplate()->getName();
		return obj->isKindOf(KINDOF_STRUCTURE) && (name.startsWith("UA_RubizhFort") || name.startsWith("UA_RubizhGateFort") || name.startsWith("UA_RubizhPost") || name.startsWith("UA_RubizhHQ"));
	}

	/// strikes from far behind the line: storming the defences is not for him, so he does not get the growing share against them
	Bool standsOff( const Object *obj ) { return obj->getTemplate()->getName() == "UA_FpvPilot"; }
}

Real UAInfantry_fortShare() { return 1.0f + FORT_EACH * stepNow(FORT_STEPS); }

Real UAInfantry_hitShare( const Object *obj )
{
	const Int step = stepNow();
	return step > 0 && grows(obj) ? 1.0f + EACH * step : 1.0f;
}

Real UAInfantry_damage( const Object *victim, const DamageInfoInput& hit, Real amount )
{
	if (amount <= 0.0f || stepNow() == 0 || !IsHealthDamagingDamage(hit.m_damageType))
		return amount;
	const Object *source = TheGameLogic->findObjectByID(hit.m_sourceID);
	if (hit.m_damageType == DAMAGE_CRUSH && source && source->isKindOf(KINDOF_VEHICLE) && grows(victim) && victim->getBodyModule())
		return (TheGameLogic->getFrame() + victim->getID()) % CRUSH_FRAMES == 0 ? min(amount, victim->getBodyModule()->getMaxHealth() * CRUSHED) : 0.0f;
	if (source && source != victim && isFort(source) && grows(victim))
		return amount / (1.0f + COVER_EACH * stepNow(FORT_STEPS));
	if (source && source != victim && source->isKindOf(KINDOF_VEHICLE) && victim->getTemplate()->getName().startsWith("UA_RubizhHQ"))
		return amount * (1.0f + HQ_EACH * max(0, stepNow(FORT_STEPS) - STEPS));
	if (source == victim || !grows(source))
		return amount;
	return amount * ((isFort(victim) || UAGunField_outside(victim)) && !standsOff(source) ? UAInfantry_fortShare() : UAInfantry_hitShare(source));
}

void UAInfantry_note( const Object *victim, const Object *source, Real amount )
{
	if (!UASelfTest_on() || !source || amount <= 0.0f)
		return;
	if (isFort(victim))
		s_notes[UAHud_sideOfObject(victim)][grows(source) ? BY_MEN : BY_REST] += amount;
	else if (isFort(source) && grows(victim))
		s_notes[UAHud_sideOfObject(source)][MEN_LOST] += amount;
}

void UAInfantry_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (UASelfTest_on() && frame % (60 * LOGICFRAMES_PER_SECOND) == 0)
	{
		for (Int side = 1; side <= 2; ++side)
			fprintf(stderr, "[FORT] minute %u defences of %c: %.0f from soldiers, %.0f from others, did %.0f to soldiers\n", frame / (60 * LOGICFRAMES_PER_SECOND), side == 1 ? 'W' : 'E', s_notes[side][BY_MEN], s_notes[side][BY_REST], s_notes[side][MEN_LOST]);
		memset(s_notes, 0, sizeof(s_notes));
	}
	const Int step = stepNow();
	if (step == 0)
		return;
	if (frame == UATRENCH_LAST)
		UAFeed_say(UAFEED_NOTE, TRUE, UA_T(L"\u0428\u0456\u0441\u0442\u043d\u0430\u0434\u0446\u044f\u0442\u0430 \u0445\u0432\u0438\u043b\u0438\u043d\u0430: \u0437\u0440\u0443\u0439\u043d\u043e\u0432\u0430\u043d\u0456 \u043e\u043a\u043e\u043f\u0438 \u0432\u0436\u0435 \u043d\u0435 \u0432\u0456\u0434\u043d\u043e\u0432\u0438\u0442\u0438, \u0430 \u043f\u0456\u0445\u043e\u0442\u0430 \u043e\u0431\u043e\u0445 \u0441\u0442\u043e\u0440\u0456\u043d \u0449\u043e\u0445\u0432\u0438\u043b\u0438\u043d\u0438 \u0441\u0438\u043b\u044c\u043d\u0456\u0448\u0430\u0454", L"Minute sixteen: ruined trenches stay ruins now, and the infantry of both sides grows stronger every minute"));
	if (frame % 10 == 3)					// new soldiers too; the share of health that is left stays the same
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (grows(obj) && !obj->isEffectivelyDead())
				if (BodyModuleInterface *body = obj->getBodyModule())
					body->uaSetHealthShare(1.0f + EACH * step);
}
