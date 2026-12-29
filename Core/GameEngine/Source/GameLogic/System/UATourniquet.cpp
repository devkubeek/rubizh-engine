// UA build, Rubizh map: tourniquets, see UATourniquet.h.
// Game logic: runs the same way on every computer, no random numbers.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <map>

#include "Common/Xfer.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/UARescue.h"
#include "GameLogic/UATourniquet.h"

namespace
{
	const UnsignedInt PORTION = 5;							///< frames between two portions
	const UnsignedInt CLOSES = 16, OPENS = 12;	///< frames, drawing only

	struct Worn
	{
		UnsignedInt put, since, until;						///< on his leg since; the time runs since; it is over
		Real left;																///< health that it still gives
	};
	std::map<ObjectID, Worn> s_worn;
}

//-------------------------------------------------------------------------------------------------
Bool UATourniquet_put( Object *man, Real share, UnsignedInt frames, Bool tightened )
{
	const BodyModuleInterface *body = man && !man->isEffectivelyDead() && man->isKindOf(KINDOF_INFANTRY) ? man->getBodyModule() : nullptr;
	if (!body || frames < PORTION || share <= 0.0f || body->getHealth() >= body->getMaxHealth())
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	const Real gives = min(share * body->getMaxHealth(), body->getMaxHealth() - body->getHealth());
	const auto it = s_worn.find(man->getID());
	if (it == s_worn.end())
		s_worn[man->getID()] = Worn{ tightened && now > CLOSES ? now - CLOSES : now, now, now + frames, gives };
	else
	{
		it->second.since = now;
		it->second.until = now + frames;
		it->second.left = max(it->second.left, gives);
	}
	if (UASelfTest_on())
		fprintf(stderr, "[TOURNIQUET] frame %u %d gets %.1f in %u frames, has %.1f of %.0f\n", now, (Int)man->getID(), s_worn[man->getID()].left, frames, body->getHealth(), body->getMaxHealth());
	return TRUE;
}

void UATourniquet_logicUpdate()
{
	if (s_worn.empty())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (auto it = s_worn.begin(); it != s_worn.end(); )
	{
		Worn& w = it->second;
		Object *man = TheGameLogic->findObjectByID(it->first);
		if (!man || man->isEffectivelyDead())
		{
			it = s_worn.erase(it);
			continue;
		}
		if (now > w.since && (now - w.since) % PORTION == 0 || now >= w.until)
		{
			// what is left goes evenly into the portions that are left, the last one takes the rest
			const UnsignedInt portions = now >= w.until ? 1 : (w.until - now) / PORTION + 1;
			const Real gives = w.left / portions;
			w.left -= gives;
			if (gives > 0.0f)
				man->attemptHealing(gives, nullptr);
		}
		if (now >= w.until)
		{
			if (UASelfTest_on())
				fprintf(stderr, "[TOURNIQUET] frame %u %d is done with %.1f of %.0f\n", now, (Int)it->first, man->getBodyModule()->getHealth(), man->getBodyModule()->getMaxHealth());
			it = s_worn.erase(it);
		}
		else
			++it;
	}
}

void UATourniquet_reset() { s_worn.clear(); }

void UATourniquet_xfer( Xfer *xfer )
{
	Int count = (Int)s_worn.size();
	xfer->xferInt(&count);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		s_worn.clear();
		for (Int i = 0; i < count; ++i)
		{
			ObjectID id = INVALID_ID;
			Worn w = {};
			xfer->xferObjectID(&id);
			xfer->xferUnsignedInt(&w.put);
			xfer->xferUnsignedInt(&w.since);
			xfer->xferUnsignedInt(&w.until);
			xfer->xferReal(&w.left);
			s_worn[id] = w;
		}
		return;
	}
	for (auto& worn : s_worn)
	{
		ObjectID id = worn.first;
		xfer->xferObjectID(&id);
		xfer->xferUnsignedInt(&worn.second.put);
		xfer->xferUnsignedInt(&worn.second.since);
		xfer->xferUnsignedInt(&worn.second.until);
		xfer->xferReal(&worn.second.left);
	}
}

//-------------------------------------------------------------------------------------------------
Bool UATourniquet_any() { return !s_worn.empty(); }

UnsignedInt UATourniquet_left( ObjectID man, UnsignedInt *whole )
{
	if (s_worn.empty())
		return 0;
	const auto it = s_worn.find(man);
	const UnsignedInt now = TheGameLogic->getFrame();
	if (it == s_worn.end() || now >= it->second.until)
		return 0;
	if (whole)
		*whole = it->second.until - it->second.since;
	return it->second.until - now;
}

Bool UATourniquet_look( const Object *man, UATourniquetLook *look )
{
	// the comrade who kneels at his side puts it on, the stick turns with his hand
	if (UARescue_tightens(man->getID(), &look->tight, &look->turn))
		return TRUE;
	const auto it = s_worn.empty() ? s_worn.end() : s_worn.find(man->getID());
	if (it == s_worn.end())
		return FALSE;
	const UnsignedInt now = TheGameLogic->getFrame();
	look->tight = min(min(1.0f, (Real)(now - it->second.put) / CLOSES), it->second.until > now ? (Real)(it->second.until - now) / OPENS : 0.0f);
	look->turn = 2.0f * look->tight;
	return TRUE;
}
