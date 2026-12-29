// UA build: orders on their way in a match over the network (see UAQueue.h). Seen on one computer only, the match knows nothing of it.
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "GameClient/UAQueue.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/UAGhost.h"
#include "GameNetwork/NetworkInterface.h"

#include <vector>

namespace
{
	struct Order
	{
		ObjectID factory;
		const ThingTemplate *what;
		ProductionID id;
		Int cost;
		UnsignedInt asked, due;			// frames: pressed, carried out at the latest
	};
	std::vector<Order> s_orders;

	enum { SPARE_FRAMES = 6 };			// the wait of the orders may just have grown

	/// forgets what has come, was refused or belongs to a match that is over
	void tidy()
	{
		if (s_orders.empty())
			return;
		if (!TheGameLogic || !TheNetwork)
		{
			s_orders.clear();
			return;
		}
		const UnsignedInt now = TheGameLogic->getFrame();
		for (size_t i = s_orders.size(); i-- > 0; )
		{
			const Order &o = s_orders[i];
			Object *factory = TheGameLogic->findObjectByID(o.factory);
			ProductionUpdateInterface *pu = factory ? factory->getProductionUpdateInterface() : nullptr;
			Bool gone = !pu || now < o.asked || now > o.due;
			for (const ProductionEntry *e = pu ? pu->firstProduction() : nullptr; e && !gone; e = pu->nextProduction(e))
				gone = e->getProductionType() == PRODUCTION_UNIT && e->getProductionID() == o.id;
			if (gone)
				s_orders.erase(s_orders.begin() + i);
		}
	}
}

void UAQueue_ask( const Object *factory, const ThingTemplate *what, ProductionID id )
{
	if (!TheNetwork || !TheGameLogic || !factory || !what)
		return;
	tidy();
	const UnsignedInt now = TheGameLogic->getFrame();
	Order o = { factory->getID(), what, id, UAGhost_cost(what, factory->getControllingPlayer()), now, (UnsignedInt)TheNetwork->getExecutionFrame() + SPARE_FRAMES };
	s_orders.push_back(o);
}

Int UAQueue_waiting( const Object *factory )
{
	tidy();
	Int n = 0;
	for (const Order &o : s_orders)
		n += factory && o.factory == factory->getID();
	return n;
}

const ThingTemplate *UAQueue_get( const Object *factory, Int index )
{
	for (const Order &o : s_orders)
		if (factory && o.factory == factory->getID() && index-- == 0)
			return o.what;
	return nullptr;
}

Int UAQueue_cost()
{
	tidy();
	Int sum = 0;
	for (const Order &o : s_orders)
		sum += o.cost;
	return sum;
}

UnsignedInt UAQueue_look( const Object *factory )
{
	UnsignedInt look = 17;
	ProductionUpdateInterface *pu = factory ? const_cast<Object *>(factory)->getProductionUpdateInterface() : nullptr;
	for (const ProductionEntry *e = pu ? pu->firstProduction() : nullptr; e; e = pu->nextProduction(e))
		look = look * 31 + (e->getProductionType() == PRODUCTION_UNIT ? 2 * (UnsignedInt)e->getProductionID() : 2 * (UnsignedInt)e->getProductionUpgrade()->getUpgradeNameKey() + 1);
	return look * 31 + UAQueue_waiting(factory);
}
