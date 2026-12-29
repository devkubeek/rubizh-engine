// UA build: new crates for the docks of the bases (UASupplyDrop.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GameUtility.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UASupplyDrop.h"

#include <algorithm>
#include <vector>

namespace
{
	const Int SECOND = LOGICFRAMES_PER_SECOND;
	enum { LOADS = 8, SIDES = 2 };				///< so many parachutes for a dock, each with the same share of the boxes
	const Int LEG = 8 * SECOND;					///< from one dock to the next, on both halves alike: nobody gets his crates earlier
	const Int BETWEEN = 12, LEAVES = 3;			///< frames from one landing to the next, from one load out of the ramp to the next
	const Int FALLS = 6 * SECOND, FADES = 2 * SECOND, WARNS = 60 * SECOND;
	const Real HEIGHT = 125.0f, RAMP = 32.0f, UNDER = 14.0f;		///< of the plane over the dock; the loads leave so far behind its middle and below it
	const Real OUTSIDE = 1500.0f;				///< before the first dock and after the last
	const char *const LOAD = "UA_SupplyLoad", *const CANOPY = "UsCrateParachute";
	const char *const PLANE_OF[SIDES] = { "UA_SupplyPlaneW", "UA_SupplyPlaneE" };

	/// the docks of one half in the order of the flight: the West from the south to the north, the East the other way, as the map is turned
	struct Stop { ObjectID id; Coord3D at; };
	std::vector<Stop> s_routes[SIDES];
	Int s_period = 0;							///< frames, the same for all docks
	UnsignedInt s_last = 0;
	Bool s_known = FALSE;

	SupplyWarehouseDockUpdate *stockOf( const Object *obj )
	{
		static const NameKeyType key = NAMEKEY("SupplyWarehouseDockUpdate");
		return obj && obj->isKindOf(KINDOF_SUPPLY_SOURCE) ? (SupplyWarehouseDockUpdate *)obj->findUpdateModule(key) : nullptr;
	}

	Int most( const SupplyWarehouseDockUpdate *stock ) { return stock->uaStartingBoxes() * stock->uaRefillPart() / 100; }

	void find()
	{
		s_known = TRUE;
		s_period = 0;
		for (std::vector<Stop>& route : s_routes)
			route.clear();
		Region3D map;
		TheTerrainLogic->getExtent(&map);
		const Real middle = (map.lo.x + map.hi.x) * 0.5f;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			const SupplyWarehouseDockUpdate *stock = stockOf(obj);
			if (!stock || stock->uaRefillSeconds() < 60 || stock->uaRefillPart() <= 0)
				continue;
			s_period = max(s_period, stock->uaRefillSeconds() * SECOND);
			s_routes[obj->getPosition()->x < middle ? 0 : 1].push_back({ obj->getID(), *obj->getPosition() });
		}
		for (Int side = 0; side < SIDES; ++side)
			std::sort(s_routes[side].begin(), s_routes[side].end(), [side]( const Stop& a, const Stop& b )
				{ return a.at.y != b.at.y ? (side == 0 ? a.at.y < b.at.y : a.at.y > b.at.y) : a.id < b.id; });
	}

	/// Frames since the first load of the last drop came down at a dock with this place in its route; before the first drop the frames still count up to it
	Int since( Int place ) { const Int t = (Int)TheGameLogic->getFrame() - place * LEG; return t < 0 ? t + s_period : t % s_period; }
	Bool hadOne( Int place ) { return (Int)TheGameLogic->getFrame() - place * LEG >= s_period; }

	Int placeOf( const Object *dock )
	{
		if (dock && s_period > 0)
			for (const std::vector<Stop>& route : s_routes)
				for (size_t i = 0; i < route.size(); ++i)
					if (route[i].id == dock->getID())
						return (Int)i;
		return -1;
	}

	// from here on only what is seen

	struct Load
	{
		ObjectID dock;
		Int number;
		DrawableID box, canopy;
		Bool landed;
	};
	std::vector<Load> s_loads;
	struct Plane { DrawableID id; AudioHandle sound; } s_planes[SIDES] = { { INVALID_DRAWABLE_ID, 0 }, { INVALID_DRAWABLE_ID, 0 } };
	UnsignedInt s_drawFrame = 0, s_drawMs = 0;

	Drawable *drawableOf( DrawableID id ) { return id != INVALID_DRAWABLE_ID && TheGameClient ? TheGameClient->findDrawableByID(id) : nullptr; }

	void drop( DrawableID& id )
	{
		if (Drawable *draw = drawableOf(id))
			TheGameClient->destroyDrawable(draw);
		id = INVALID_DRAWABLE_ID;
	}

	void drop( Plane& plane )
	{
		if (plane.sound && TheAudio)
			TheAudio->removeAudioEvent(plane.sound);
		plane.sound = 0;
		drop(plane.id);
	}

	DrawableID make( const char *name )
	{
		const ThingTemplate *plan = TheThingFactory->findTemplate(name, FALSE);
		Drawable *draw = plan ? TheThingFactory->newDrawable(plan, (DrawableStatusBits)(DRAWABLE_STATUS_SHADOWS | DRAWABLE_STATUS_NO_SAVE)) : nullptr;
		return draw ? draw->getID() : INVALID_DRAWABLE_ID;
	}

	void puff( const char *name, const Coord3D& at )
	{
		if (const ParticleSystemTemplate *t = TheParticleSystemManager->findTemplate(name))
			if (ParticleSystem *system = TheParticleSystemManager->createParticleSystem(t))
				system->setPosition(&at);
	}

	/// a point of the route, also those outside before the first dock and after the last
	Coord3D stop( const std::vector<Stop>& route, Int i )
	{
		const Int last = (Int)route.size() - 1;
		if (i >= 0 && i <= last)
			return route[i].at;
		const Coord3D end = route[i < 0 ? 0 : last].at;
		Coord3D next = last > 0 ? route[i < 0 ? 1 : last - 1].at : end;
		if (last == 0)
			next.y += i < 0 ? 100.0f : -100.0f;
		const Real x = end.x - next.x, y = end.y - next.y, far_ = OUTSIDE * (i < 0 ? -i : i - last) / max(1.0f, (Real)hypot(x, y));
		Coord3D at = { end.x + x * far_, end.y + y * far_, end.z };
		return at;
	}

	/// where the plane is; when: frames from the moment of the first dock. A smooth line through all docks
	Coord3D flight( const std::vector<Stop>& route, Real when )
	{
		const Real u = (when + FALLS - LOADS * LEAVES / 2) / LEG;		// 0 = over the first dock, halfway through its loads
		const Int i = (Int)floorf(u);
		const Real t = u - i;
		const Coord3D a = stop(route, i - 1), b = stop(route, i), c = stop(route, i + 1), d = stop(route, i + 2);
		auto line = [t]( Real a, Real b, Real c, Real d ) { return 0.5f * (2.0f * b + (c - a) * t + (2.0f * a - 5.0f * b + 4.0f * c - d) * t * t + (3.0f * b - a - 3.0f * c + d) * t * t * t); };
		Coord3D at = { line(a.x, b.x, c.x, d.x), line(a.y, b.y, c.y, d.y), b.z + (c.z - b.z) * t * t * (3.0f - 2.0f * t) + HEIGHT };
		return at;
	}

	void drawPlane( Int side, Real when )
	{
		const std::vector<Stop>& route = s_routes[side];
		Plane& plane = s_planes[side];
		const Real enters = -(Real)(FALLS + LEG), leaves = (Real)((Int)route.size() * LEG - FALLS);
		if (route.empty() || when < enters || when > leaves)
		{
			drop(plane);
			return;
		}
		if (!drawableOf(plane.id))
		{
			plane.id = make(PLANE_OF[side]);
			if (plane.id == INVALID_DRAWABLE_ID)
				return;
			AudioEventRTS engines("C130AmbientLoop", plane.id);
			plane.sound = TheAudio->addAudioEvent(&engines);
		}
		const Coord3D at = flight(route, when), before = flight(route, when - 6.0f), after = flight(route, when + 6.0f);
		const Real from = atan2f(at.y - before.y, at.x - before.x), to = atan2f(after.y - at.y, after.x - at.x), turn = stdAngleDiff(to, from);
		Matrix3D m(TRUE);
		m.Set_Translation(Vector3(at.x, at.y, at.z));
		m.Rotate_Z(from + turn * 0.5f);
		m.Rotate_X(max(-0.5f, min(0.5f, -turn * 6.0f)));		// leans into the bend
		drawableOf(plane.id)->setTransformMatrix(&m);
	}

	/// on the yard: two rows, one on each side of the way through its middle
	Coord3D spotOf( const Object *dock, Int number )
	{
		const Real along = -36.0f + 24.0f * (number / 2), across = number % 2 ? 24.0f : -24.0f, c = Cos(dock->getOrientation()), s = Sin(dock->getOrientation());
		Coord3D at = { dock->getPosition()->x + along * c - across * s, dock->getPosition()->y + along * s + across * c, dock->getPosition()->z + 1.0f };
		return at;
	}

	/// age: frames since the first load has come down here; moment: the same for the first dock of the route
	void drawLoads( Int side, const Object *dock, Real age, Real moment, Bool seen )
	{
		const SupplyWarehouseDockUpdate *stock = stockOf(dock);
		for (Int i = 0; i < LOADS; ++i)
		{
			const Real own = age - (Real)(i * BETWEEN), falls = (Real)(FALLS + i * (BETWEEN - LEAVES)), way = 1.0f + own / falls;		// 0 leaves the plane, 1 is down
			std::vector<Load>::iterator load = s_loads.begin();
			while (load != s_loads.end() && (load->dock != dock->getID() || load->number != i))
				++load;
			if (!seen || way < 0.0f || own > (Real)FADES)
			{
				if (load != s_loads.end())
				{
					drop(load->box);
					drop(load->canopy);
					s_loads.erase(load);
				}
				continue;
			}
			if (load == s_loads.end())
			{
				if (own > 0.0f || stock->getBoxesStored() >= most(stock))			// a full dock needs nothing, and none begins on the ground
					continue;
				s_loads.push_back({ dock->getID(), i, make(LOAD), make(CANOPY), FALSE });
				load = s_loads.end() - 1;
				if (i % 3 == 0)
				{
					AudioEventRTS open("ParachuteOpen", dock->getPosition());
					TheAudio->addAudioEvent(&open);
				}
			}
			const Coord3D spot = spotOf(dock, i);
			Coord3D at = spot;
			Real opens = 1.0f;
			if (own < 0.0f)
			{
				const Real left = moment - age + (Real)(i * BETWEEN) - falls;		// when it left the plane, on the clock of the plane
				const Coord3D a = flight(s_routes[side], left), b = flight(s_routes[side], left + 1.0f);
				const Real speed = max(0.01f, (Real)hypot(b.x - a.x, b.y - a.y)), drift = sqr(1.0f - way), sway = 4.0f * min(1.0f, 4.0f * way) * min(1.0f, -own / 40.0f);
				at.x += (a.x - (b.x - a.x) / speed * RAMP - spot.x) * drift + sway * sinf(own * 0.045f + i * 1.7f);
				at.y += (a.y - (b.y - a.y) / speed * RAMP - spot.y) * drift + sway * cosf(own * 0.037f + i * 2.3f);
				at.z += (a.z - UNDER - spot.z) * (1.0f - way);
				opens = min(1.0f, max(0.05f, way * falls / 20.0f - 0.2f));
			}
			else if (!load->landed)
			{
				load->landed = TRUE;
				puff("UA_BuildingDustSmall", spot);
				drop(load->box);			// the pallets of the yard take its place
			}
			if (Drawable *box = drawableOf(load->box))
			{
				box->setPosition(&at);
				box->setOrientation(dock->getOrientation() + i * 0.7f);
			}
			if (Drawable *canopy = drawableOf(load->canopy))
			{
				const Real gone = own > 0.0f ? own / FADES : 0.0f;		// sinks together
				at.z += 6.0f * (1.0f - gone);
				canopy->setPosition(&at);
				canopy->setOrientation(i * 0.9f);
				canopy->setInstanceScale(max(0.05f, opens * (1.0f - gone)));
			}
		}
	}
}

void UASupplyDrop_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame < s_last)			// another match
		UASupplyDrop_reset();
	s_last = frame;
	if (!s_known && frame > (UnsignedInt)SECOND)
		find();
	if (s_period == 0)
		return;
	for (const std::vector<Stop>& route : s_routes)
		for (size_t i = 0; i < route.size(); ++i)
		{
			const Int passed = since((Int)i), number = passed / BETWEEN;
			if (!hadOne((Int)i) || passed % BETWEEN != 0 || number >= LOADS)
				continue;
			SupplyWarehouseDockUpdate *stock = stockOf(TheGameLogic->findObjectByID(route[i].id));
			if (!stock)
				continue;
			// one load lies on the ground; what is taken away meanwhile makes no difference to the size of the next one
			const Int all = most(stock), share = all * (number + 1) / LOADS - all * number / LOADS;
			if (stock->getBoxesStored() < all)
				stock->uaAddBoxes(min(share, all - stock->getBoxesStored()));
		}

	const Int left = s_period - since(0);
	if (left == WARNS && s_period > 4 * WARNS)
		UAFeed_say(UAFEED_MONEY, FALSE, UnicodeString(UA_T(L"\u0427\u0435\u0440\u0435\u0437 \u0445\u0432\u0438\u043b\u0438\u043d\u0443 \u043d\u0430 \u0441\u043a\u043b\u0430\u0434\u0438 \u0441\u043a\u0438\u043d\u0443\u0442\u044c \u043d\u043e\u0432\u0456 \u044f\u0449\u0438\u043a\u0438", L"In a minute new crates will be dropped on the docks")));
	else if (left == FALLS + LEG / 2)
		UAFeed_say(UAFEED_MONEY, TRUE, UnicodeString(UAHud_side(ThePlayerList->getLocalPlayer()) == 2
			? UA_T(L"\u0422\u0440\u0430\u043d\u0441\u043f\u043e\u0440\u0442\u043d\u0438\u043a \u0441\u043a\u0438\u0434\u0430\u0454 \u044f\u0449\u0438\u043a\u0438 \u043d\u0430 \u0432\u0430\u0448\u0456 \u0441\u043a\u043b\u0430\u0434\u0438", L"A transport plane drops crates on your docks")
			: UA_T(L"\u00ab\u041c\u0440\u0456\u044f\u00bb \u0441\u043a\u0438\u0434\u0430\u0454 \u044f\u0449\u0438\u043a\u0438 \u043d\u0430 \u0432\u0430\u0448\u0456 \u0441\u043a\u043b\u0430\u0434\u0438", L"The Mriya drops crates on your docks")));
}

UnsignedInt UASupplyDrop_left( const Object *dock )
{
	const Int place = placeOf(dock);
	return place >= 0 ? (UnsignedInt)(hadOne(place) || (Int)TheGameLogic->getFrame() >= place * LEG ? s_period - since(place) : s_period + place * LEG - (Int)TheGameLogic->getFrame()) : 0;
}

Int UASupplyDrop_known( const Object *dock )
{
	const Int place = placeOf(dock), number = place >= 0 && hadOne(place) ? since(place) / BETWEEN : LOADS;
	return number < LOADS ? most(stockOf(dock)) * (number + 1) / LOADS : 0;
}

void UASupplyDrop_draw()
{
	if (!TheGameLogic || !TheGameLogic->isInGame() || !TheThingFactory || !ThePlayerList || s_period == 0)
		return;
	const UnsignedInt frame = TheGameLogic->getFrame(), ms = timeGetTime();
	if (frame != s_drawFrame)
	{
		s_drawFrame = frame;
		s_drawMs = ms;
	}
	const Real part = TheGameLogic->isGamePaused() ? 0.0f : min(1.0f, (ms - s_drawMs) * SECOND / 1000.0f);
	const Player *viewer = rts::getObservedOrLocalPlayer();
	// frames since the last moment, less than nothing before the next one
	auto age = [part]( Int place )
	{
		const Int t = since(place);
		return (Real)(t > s_period / 2 ? t - s_period : hadOne(place) ? t : t - s_period) + part;
	};
	for (Int side = 0; side < SIDES; ++side)
	{
		// on the clock of the first dock; the last docks are served when its next turn is far away
		const Real moment = age(0);
		drawPlane(side, moment);
		for (size_t i = 0; i < s_routes[side].size(); ++i)
			if (const Object *dock = TheGameLogic->findObjectByID(s_routes[side][i].id))
				drawLoads(side, dock, age((Int)i), age((Int)i) + (Real)((Int)i * LEG),
					!viewer->isPlayerActive() || dock->getShroudedStatus(viewer->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR);
	}
}

void UASupplyDrop_reset()
{
	for (Load& l : s_loads)
	{
		drop(l.box);
		drop(l.canopy);
	}
	s_loads.clear();
	for (Plane& plane : s_planes)
		drop(plane);
	for (std::vector<Stop>& route : s_routes)
		route.clear();
	s_known = FALSE;
	s_period = 0;
	s_last = 0;
}
