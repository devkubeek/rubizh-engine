// UA build, Rubizh map: bridges with health, see UABridgeHoles.h.
// Game logic: runs the same way on every computer; the health is the one of the bridge object, so it is saved. The rest is not:
// a damaged bridge begins its repair anew after a match is loaded. The plate and the click at the end are drawing only.
// Needs the rules of tools/super/holes.py: without them GenericBridge has an ImmortalBody of 1 and nothing happens but the holes.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <vector>

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#include "Common/ScoreKeeper.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/UAGuide.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UASound.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UABaseHold.h"
#include "GameLogic/UABridgeHoles.h"
#include "GameLogic/UAPontoon.h"

namespace
{
	const Bool ON = TRUE;
	const Bool FALLS = TRUE;																///< FALSE: holes only, whatever hits it
	const UnsignedInt SECOND = LOGICFRAMES_PER_SECOND;
	const Real BLOW = 0.7f;																	///< share of the health that one superweapon takes: a second one soon after brings it down, after 54 s it only makes new holes
	const UnsignedInt MEND_HOLES = 90 * SECOND;							///< the holes close one by one; LifetimeUpdate of UA_BridgeHole is a little longer (tools/super/holes.py)
	const UnsignedInt MEND_FALLEN = 150 * SECOND;
	const UnsignedInt MEND_FALLEN_MIDDLE = 90 * SECOND;			///< the way round the middle bridge is almost four times as long; with the pontoon it may take as long as the others
	const UnsignedInt SPARED = 180 * SECOND;								///< whole again: nothing breaks it for so long
	const UnsignedInt WARNED = 4 * SECOND;									///< a strike that comes later than this is announced
	const Real SHARE = 0.5f, SHARE_MORE = 0.08f;						///< speed of vehicles over the holes, and what each closed one gives back
	const char *const HOLE = "UA_BridgeHole";
	enum { HOLES = 5, COLUMNS = 5, SLABS = 2 * COLUMNS };
	// of the models UA_TwBr1 to 3: their ends along the bridge, and half of the gap that the ruin has between them (tools/super/holes.py)
	const Real MODEL_FROM = -105.3f, MODEL_LONG = 210.1f, MODEL_GAP = 62.0f, MODEL_WIDE = 43.5f;
	const Real PULL = 130.0f;																///< how fast things fall, units per second twice

	struct Broken { ObjectID bridge; PathfindLayerEnum layer; UnsignedInt since, whole; Bool fallen, mended; std::vector<ObjectID> holes; Int closed; Real step, part; };
	/// what stood on the bridge and goes down with its slab
	struct Sinking { ObjectID id; UnsignedInt begin, wet; Coord3D at; Real angle, roll, pitch; Bool bursts; };
	struct Blow { ObjectID bridge; Coord3D at; UnsignedInt launched; Bool landed, done; };			///< a strike that covers a bridge: counts once, however many warheads it has
	std::vector<Broken> s_broken;
	std::vector<Blow> s_blows;
	std::vector<Sinking> s_sinking;
	Bool s_ours = FALSE;																		///< the damage comes from here
	UnsignedInt s_last = 0;

	Bridge *bridgeOf( ObjectID id )
	{
		for (Bridge *b = TheTerrainLogic->getFirstBridge(); b; b = b->getNext())
			if (b->peekBridgeInfo()->bridgeObjectID == id)
				return b;
		return nullptr;
	}

	/// a pontoon bridge has a health of its own and sinks for good
	Bool isPontoon( Bridge *bridge ) { return UAPontoon_is(TheGameLogic->findObjectByID(bridge->peekBridgeInfo()->bridgeObjectID)); }

	/// how far along the bridge the place lies, 0..1, and how far beside its middle line
	void along( const BridgeInfo& b, const Coord3D& at, Real *part, Real *beside )
	{
		const Real dx = b.to.x - b.from.x, dy = b.to.y - b.from.y, square = max(1.0f, dx * dx + dy * dy);
		*part = max(0.0f, min(1.0f, ((at.x - b.from.x) * dx + (at.y - b.from.y) * dy) / square));
		*beside = sqrtf(sqr(at.x - b.from.x - dx * *part) + sqr(at.y - b.from.y - dy * *part));
	}

	Bool isMiddle( const BridgeInfo& b )
	{
		Region3D map;
		TheTerrainLogic->getExtent(&map);
		return sqr((b.from.x + b.to.x - map.lo.x - map.hi.x) / 2) + sqr((b.from.y + b.to.y - map.lo.y - map.hi.y) / 2) < sqr(300.0f);
	}

	Broken *brokenOf( ObjectID id )
	{
		for (Broken& b : s_broken)
			if (b.bridge == id)
				return &b;
		return nullptr;
	}

	void puff( const char *name, const Coord3D& at )
	{
		if (const ParticleSystemTemplate *t = TheParticleSystemManager->findTemplate(name))
			if (ParticleSystem *system = TheParticleSystemManager->createParticleSystem(t))
				system->setPosition(&at);
	}

	void sound( const char *name, const Coord3D& at )
	{
		AudioEventRTS event(name, &at);
		TheAudio->addAudioEvent(&event);
	}

	/// the middle of a slab at rest, and its place along the bridge
	Real slabAt( const BridgeInfo& b, Int slab, Coord3D *out )
	{
		const Real part = (((slab / 2) + 0.5f) * 2 * MODEL_GAP / COLUMNS - MODEL_GAP - MODEL_FROM) / MODEL_LONG, side = (slab % 2 ? 0.5f : -0.5f) * MODEL_WIDE;
		const Real dx = b.to.x - b.from.x, dy = b.to.y - b.from.y, length = max(1.0f, sqrtf(dx * dx + dy * dy));
		out->x = b.from.x + dx * part - dy / length * side;
		out->y = b.from.y + dy * part + dx / length * side;
		out->z = b.from.z + (b.to.z - b.from.z) * part;
		return part;
	}

	/// frames from the blow until the slab lets go: the nearest first
	Int slabFalls( Real blow, Int slab )
	{
		const Real part = (((slab / 2) + 0.5f) * 2 * MODEL_GAP / COLUMNS - MODEL_GAP - MODEL_FROM) / MODEL_LONG;
		return 5 + (Int)(fabsf(part - blow) * MODEL_LONG * 0.45f) + (slab * 7) % 5;
	}

	/// all that is on the falling part of the bridge goes down with its slab; the rest the engine kills together with the bridge
	void takeAlong( const Broken& broken, const Bridge *bridge )
	{
		const BridgeInfo& b = *bridge->peekBridgeInfo();
		const UnsignedInt now = TheGameLogic->getFrame();
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->getLayer() != broken.layer || obj->isEffectivelyDead() || !(obj->isKindOf(KINDOF_VEHICLE) || obj->isKindOf(KINDOF_INFANTRY)))
				continue;
			const Coord3D at = *obj->getPosition();
			Real part, beside;
			along(b, at, &part, &beside);
			const Real x = part * MODEL_LONG + MODEL_FROM;
			if (fabsf(x) >= MODEL_GAP)
				continue;
			const Real across = (at.y - b.from.y) * (b.to.x - b.from.x) - (at.x - b.from.x) * (b.to.y - b.from.y);
			const Int slab = min((Int)SLABS - 1, 2 * (Int)((x + MODEL_GAP) * COLUMNS / (2 * MODEL_GAP)) + (across > 0.0f ? 1 : 0));
			const Bool vehicle = obj->isKindOf(KINDOF_VEHICLE);
			Sinking s;
			s.id = obj->getID();
			s.begin = now + slabFalls(broken.part, slab);
			s.wet = 0;
			s.at = at;
			s.angle = obj->getOrientation();
			s.roll = GameLogicRandomValueReal(-0.7f, 0.7f);
			s.pitch = GameLogicRandomValueReal(0.25f, 0.8f) * (GameLogicRandomValue(0, 1) ? 1.0f : -1.0f);
			s.bursts = vehicle && GameLogicRandomValue(0, 99) < 55;
			obj->setLayer(LAYER_GROUND);
			s_sinking.push_back(s);
		}
	}

	void sink()
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		for (size_t i = 0; i < s_sinking.size(); )
		{
			Sinking& s = s_sinking[i];
			Object *obj = TheGameLogic->findObjectByID(s.id);
			Bool over = !obj || obj->isEffectivelyDead();
			if (!over)
			{
				Real water = 0.0f, ground = 0.0f;
				const Bool river = TheTerrainLogic->isUnderwater(s.at.x, s.at.y, &water, &ground);
				if (!river)
					water = ground = TheTerrainLogic->getGroundHeight(s.at.x, s.at.y);
				const Real t = now > s.begin ? (Real)(now - s.begin) / SECOND : 0.0f, under = s.wet ? (Real)(now - s.wet) / SECOND : 0.0f;
				const Real turned = min(t, 0.75f) + under * 0.25f, z = s.wet ? water - 13.0f * under : max(water, s.at.z - PULL * t * t / 2);
				Matrix3D m(TRUE);
				m.Set_Translation(Vector3(s.at.x, s.at.y, z));
				m.Rotate_Z(Sin(s.angle), Cos(s.angle));
				m.Rotate_Y(Sin(s.pitch * turned), Cos(s.pitch * turned));
				m.Rotate_X(Sin(s.roll * turned), Cos(s.roll * turned));
				obj->setTransformMatrix(&m);
				obj->setDisabledUntil(DISABLED_FREEFALL, now + 3);
				if (PhysicsBehavior *physics = obj->getPhysics())
					physics->resetDynamicPhysics();
				if (!s.wet && z <= water)
				{
					s.wet = now;
					const Coord3D top = { s.at.x, s.at.y, water + 1.0f };
					if (river)
					{
						puff("UA_BridgeSplash", top);
						puff("UA_BridgeFoam", top);
						sound("WaveRandomSplash", top);
					}
					if (s.bursts || !river)
					{
						obj->kill();
						over = TRUE;
					}
				}
				else if (s.wet && now >= s.wet + 2 * SECOND)		// went down quietly
				{
					if (ContainModuleInterface *contain = obj->getContain())
						contain->killAllContained();
					if (Player *player = obj->getControllingPlayer())
						player->getScoreKeeper()->addObjectLost(obj);
					TheGameLogic->destroyObject(obj);
					over = TRUE;
				}
			}
			if (over)
				s_sinking.erase(s_sinking.begin() + i);
			else
				++i;
		}
	}

	/// five holes round the place of the blow, to the left and to the right by turns, so that a way between them stays
	void makeHoles( Broken& broken, Bridge *bridge, const Coord3D& blow )
	{
		static const Real PLACES[HOLES][3] = { { 0.0f, 0.22f, 0.0f }, { -34.0f, -0.24f, 1.1f }, { 36.0f, -0.20f, 2.6f }, { -70.0f, 0.18f, 4.0f }, { 74.0f, 0.25f, 5.2f } };	// along, beside in widths, turned
		const BridgeInfo& b = *bridge->peekBridgeInfo();
		const Real dx = b.to.x - b.from.x, dy = b.to.y - b.from.y, length = max(1.0f, sqrtf(dx * dx + dy * dy));
		Real part, beside;
		along(b, blow, &part, &beside);
		const Real middle = max(90.0f, min(length - 90.0f, part * length));
		const ThingTemplate *plan = TheThingFactory->findTemplate(HOLE, FALSE);
		for (Int i = 0; plan && i < HOLES; ++i)
		{
			const Real way = middle + PLACES[i][0], side = PLACES[i][1] * b.bridgeWidth;
			if (way < 15.0f || way > length - 15.0f)
				continue;
			Object *hole = TheThingFactory->newObject(plan, ThePlayerList->getNeutralPlayer()->getDefaultTeam());
			if (!hole)
				continue;
			Coord3D at;
			at.x = b.from.x + (dx * way - dy * side) / length;
			at.y = b.from.y + (dy * way + dx * side) / length;
			at.z = b.from.z;
			at.z = bridge->getBridgeHeight(&at, nullptr) + 0.3f;
			hole->setLayer(broken.layer);
			hole->setPosition(&at);
			hole->setOrientation(PLACES[i][2]);
			broken.holes.push_back(hole->getID());
			puff("UA_BridgeDust", at);
			if (i == 0)
				UASound_at("UA_BridgeHole", at, "BuildingDestroyStone");
		}
	}

	void takeHoles( Broken& broken )
	{
		for (ObjectID id : broken.holes)
			if (Object *hole = TheGameLogic->findObjectByID(id))
				TheGameLogic->destroyObject(hole);
		broken.holes.clear();
	}

	/// a superweapon has come down on the bridge
	void strike( const Blow& blow )
	{
		Bridge *bridge = bridgeOf(blow.bridge);
		Object *obj = TheGameLogic->findObjectByID(blow.bridge);
		Broken *b = brokenOf(blow.bridge);
		if (!bridge || !obj || (b && (b->fallen || b->mended)))
			return;
		const UnsignedInt now = TheGameLogic->getFrame();
		const BodyModuleInterface *body = obj->getBodyModule();
		const Bool falls = FALLS && body->getHealth() <= body->getMaxHealth() * BLOW;
		if (!b)
		{
			s_broken.push_back(Broken{ blow.bridge, bridge->getLayer(), now, now, FALSE, FALSE, {}, 0, 0.0f, 0.5f });
			b = &s_broken.back();
		}
		b->since = now;
		b->fallen = falls;
		b->whole = now + (!falls ? MEND_HOLES : isMiddle(*bridge->peekBridgeInfo()) ? MEND_FALLEN_MIDDLE : MEND_FALLEN);
		b->closed = 0;
		Real beside;
		along(*bridge->peekBridgeInfo(), blow.at, &b->part, &beside);
		takeHoles(*b);
		DamageInfo damage;
		damage.in.m_damageType = DAMAGE_UNRESISTABLE;
		damage.in.m_deathType = DEATH_NORMAL;
		damage.in.m_sourceID = INVALID_ID;
		damage.in.m_amount = falls ? body->getHealth() + 1.0f : min(body->getMaxHealth() * BLOW, body->getHealth() - 1.0f);
		if (falls)
			takeAlong(*b, bridge);
		s_ours = TRUE;
		if (damage.in.m_amount > 0.0f)
			obj->attemptDamage(&damage);
		s_ours = FALSE;
		b->step = (body->getMaxHealth() - body->getHealth()) / HOLES;
		if (!falls)
			makeHoles(*b, bridge, blow.at);
		UAFeed_say(UAFEED_BAD, TRUE, UnicodeString(falls ? UA_T(L"\u041c\u0456\u0441\u0442 \u0443\u043f\u0430\u0432: \u0448\u0443\u043a\u0430\u0439 \u0456\u043d\u0448\u0438\u0439 \u0448\u043b\u044f\u0445", L"The bridge has fallen: find another way") : UA_T(L"\u041c\u0456\u0441\u0442 \u043f\u0440\u043e\u0431\u0438\u0442\u043e: \u0442\u0435\u0445\u043d\u0456\u043a\u0430 \u0457\u0434\u0435 \u043f\u043e\u0432\u0456\u043b\u044c\u043d\u0456\u0448\u0435", L"The bridge has holes: vehicles cross slowly")));
		if (UASelfTest_on())
			fprintf(stderr, "[BRIDGE] %s, %.0f of %.0f left, frame %d, layer %d\n", falls ? "fallen" : "holes", body->getHealth(), body->getMaxHealth(), (Int)now, (Int)b->layer);
	}

	/// strikes on their way to a bridge: announced once
	void lookOut()
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		for (const UAStrike& s : UABaseHold_strikes())
		{
			if (!s.heavy || now > s.ends)
				continue;
			for (Bridge *bridge = TheTerrainLogic->getFirstBridge(); bridge; bridge = bridge->getNext())
			{
				const BridgeInfo& info = *bridge->peekBridgeInfo();
				if (isPontoon(bridge))
					continue;
				if (std::any_of(s_blows.begin(), s_blows.end(), [&]( const Blow& b ) { return b.bridge == info.bridgeObjectID && b.launched == s.launched && b.at.x == s.at.x && b.at.y == s.at.y; }))
					continue;
				Real part, beside;
				along(info, s.at, &part, &beside);
				if (beside > s.radius)
					continue;
				s_blows.push_back(Blow{ info.bridgeObjectID, s.at, s.launched, FALSE, FALSE });
				const Broken *b = brokenOf(info.bridgeObjectID);
				if (s.hits > now + WARNED && !(b && (b->fallen || b->mended)))
					UAFeed_say(UAFEED_BAD, TRUE, UnicodeString(UA_T(L"\u0423 \u043c\u0456\u0441\u0442 \u043b\u0435\u0442\u0438\u0442\u044c \u0441\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u044f: \u0437\u0432\u0456\u043b\u044c\u043d\u0438 \u0439\u043e\u0433\u043e", L"A superweapon is coming at the bridge: clear it")));
			}
		}
	}
}

namespace { void forgetSlabs(); }

Real UABridgeHoles_share( const Object *bridge )
{
	if (s_ours)
		return 1.0f;
	const UnsignedInt now = TheGameLogic->getFrame();
	if (ON)
		for (const UAStrike& s : UABaseHold_strikes())
			if (s.heavy && now + SECOND >= s.hits && now <= s.ends)
				for (Blow& b : s_blows)
					if (!b.done && b.bridge == bridge->getID() && b.launched == s.launched && b.at.x == s.at.x && b.at.y == s.at.y)
						b.landed = TRUE;		// the harm comes with the next update: nothing is made or killed in the middle of a blast
	return 0.0f;
}

Real UABridgeHoles_speed( const Object *obj )
{
	if (s_broken.empty() || obj->getLayer() == LAYER_GROUND || !obj->isKindOf(KINDOF_VEHICLE) || obj->isKindOf(KINDOF_AIRCRAFT))
		return 1.0f;
	for (const Broken& b : s_broken)
		if (!b.mended && !b.fallen && b.layer == obj->getLayer())
			return SHARE + SHARE_MORE * b.closed;
	return 1.0f;
}

/// a blow on the river bed does not reach what stands on the bridge above, so every strike aims at this height
Real UABridge_top( Real x, Real y )
{
	Coord3D at;
	at.set(x, y, 0.0f);
	Real top = TheTerrainLogic->getGroundHeight(x, y);
	for (Bridge *bridge = TheTerrainLogic->getFirstBridge(); bridge; bridge = bridge->getNext())
		if (bridge->peekBridgeInfo()->curDamageState != BODY_RUBBLE && bridge->isPointOnBridge(&at))
			top = max(top, bridge->getBridgeHeight(&at, nullptr));
	return top;
}

ObjectID UABridgeHoles_near( const Coord3D& at, Real reach, Coord3D *deck )
{
	ObjectID best = INVALID_ID;
	for (Bridge *bridge = TheTerrainLogic->getFirstBridge(); bridge; bridge = bridge->getNext())
	{
		const BridgeInfo& info = *bridge->peekBridgeInfo();
		const Object *obj = TheGameLogic->findObjectByID(info.bridgeObjectID);
		const Broken *b = brokenOf(info.bridgeObjectID);
		if (!ON || !obj || obj->isEffectivelyDead() || info.curDamageState == BODY_RUBBLE || (b && (b->fallen || b->mended)) || (isPontoon(bridge) && UAPontoon_left(obj) > 0))
			continue;
		Real part, beside;
		along(info, at, &part, &beside);
		if (beside >= reach)
			continue;
		reach = beside;
		best = info.bridgeObjectID;
		part = max(0.2f, min(0.8f, part));
		deck->x = info.from.x + (info.to.x - info.from.x) * part;
		deck->y = info.from.y + (info.to.y - info.from.y) * part;
		deck->z = info.from.z + (info.to.z - info.from.z) * part;
	}
	return best;
}

void UABridgeHoles_charge( ObjectID id, const Coord3D& at )
{
	Bridge *bridge = bridgeOf(id);
	Object *obj = TheGameLogic->findObjectByID(id);
	if (!ON || !bridge || !obj || obj->isEffectivelyDead())
		return;
	puff("UA_BridgeDust", at);
	UASound_at("UA_BridgeHole", at, "BuildingDestroyStone");
	if (!isPontoon(bridge))
	{
		strike(Blow{ id, at, TheGameLogic->getFrame(), TRUE, TRUE });
		return;
	}
	DamageInfo damage;
	damage.in.m_damageType = DAMAGE_UNRESISTABLE;
	damage.in.m_deathType = DEATH_NORMAL;
	damage.in.m_sourceID = INVALID_ID;
	damage.in.m_amount = obj->getBodyModule()->getMaxHealth() + 1.0f;
	obj->attemptDamage(&damage);
}

void UABridgeHoles_logicUpdate()
{
	if (!ON)
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame != s_last + 1)										// another match or a loaded one
	{
		s_broken.clear();
		s_blows.clear();
		s_sinking.clear();
		forgetSlabs();
		for (Bridge *bridge = TheTerrainLogic->getFirstBridge(); bridge; bridge = bridge->getNext())
		{
			const BridgeInfo& info = *bridge->peekBridgeInfo();
			const Object *obj = TheGameLogic->findObjectByID(info.bridgeObjectID);
			if (!obj || UAPontoon_is(obj) || obj->getBodyModule()->getHealth() >= obj->getBodyModule()->getMaxHealth())
				continue;
			const Bool fallen = obj->getBodyModule()->getDamageState() == BODY_RUBBLE;
			s_broken.push_back(Broken{ info.bridgeObjectID, bridge->getLayer(), frame, frame + (!fallen ? MEND_HOLES : isMiddle(info) ? MEND_FALLEN_MIDDLE : MEND_FALLEN), fallen, FALSE, {}, 0,
				(obj->getBodyModule()->getMaxHealth() - obj->getBodyModule()->getHealth()) / HOLES, 0.5f });
		}
	}
	if (frame == 20 && UASelfTest_on())				// so that a script knows where to strike
		for (Bridge *bridge = TheTerrainLogic->getFirstBridge(); bridge; bridge = bridge->getNext())
			fprintf(stderr, "[BRIDGE] from %.0f %.0f to %.0f %.0f\n", bridge->peekBridgeInfo()->from.x, bridge->peekBridgeInfo()->from.y, bridge->peekBridgeInfo()->to.x, bridge->peekBridgeInfo()->to.y);
	s_last = frame;
	if (!UABaseHold_strikes().empty())
		lookOut();
	for (size_t i = 0; i < s_blows.size(); ++i)
		if (s_blows[i].landed && !s_blows[i].done)
		{
			s_blows[i].done = TRUE;
			const Blow blow = s_blows[i];
			strike(blow);
		}
	sink();
	for (size_t i = 0; i < s_broken.size(); )
	{
		Broken& b = s_broken[i];
		if (!b.mended && !b.fallen && b.closed + 1 < HOLES && frame >= b.since + (b.closed + 1) * ((b.whole - b.since) / HOLES))		// one hole after the other, each gives its health back
		{
			++b.closed;
			if (!b.holes.empty())
			{
				if (Object *hole = TheGameLogic->findObjectByID(b.holes.back()))
				{
					puff("UA_BridgeDust", *hole->getPosition());
					UASound_at("UA_BridgeMend", *hole->getPosition());
					TheGameLogic->destroyObject(hole);
				}
				b.holes.pop_back();
			}
			if (Object *obj = TheGameLogic->findObjectByID(b.bridge))
				obj->attemptHealing(b.step, obj);
		}
		if (!b.mended && frame >= b.whole)
		{
			b.mended = TRUE;
			b.fallen = FALSE;
			takeHoles(b);
			if (Object *obj = TheGameLogic->findObjectByID(b.bridge))
				obj->attemptHealing(obj->getBodyModule()->getMaxHealth(), obj);
			if (const Bridge *bridge = bridgeOf(b.bridge))
			{
				Coord3D middle = bridge->peekBridgeInfo()->from;
				middle.add(bridge->peekBridgeInfo()->to);
				middle.scale(0.5f);
				UASound_at("UA_BridgeWhole", middle);
			}
			UAFeed_say(UAFEED_GOOD, FALSE, UnicodeString(UA_T(L"\u041c\u0456\u0441\u0442 \u0437\u043d\u043e\u0432\u0443 \u0446\u0456\u043b\u0438\u0439", L"The bridge is whole again")));
			if (UASelfTest_on())
				fprintf(stderr, "[BRIDGE] whole, frame %d\n", (Int)frame);
		}
		if (b.mended && frame >= b.whole + SPARED)
			s_broken.erase(s_broken.begin() + i);
		else
			++i;
	}
}

// ---- drawing only ----------------------------------------------------------------------------

namespace
{
	struct Slab { DrawableID id; Int stage; };								///< stage: 0 at rest, 1 falls, 2 in the water, 3 comes back, 4 lies again
	Slab s_slabs[SLABS];
	ObjectID s_slabsOf = INVALID_ID;
	UnsignedInt s_slabsSince = 0, s_slabFrame = 0, s_slabMs = 0;

	void forgetSlabs() { s_slabsOf = INVALID_ID; }						// the drawables went with their match

	Drawable *slabDrawable( const Slab& slab )
	{
		Drawable *d = TheGameClient->findDrawableByID(slab.id);
		return d && strncmp(d->getTemplate()->getName().str(), "UA_BrSlab", 9) == 0 ? d : nullptr;
	}

	void clearSlabs()
	{
		if (s_slabsOf != INVALID_ID)
			for (Slab& slab : s_slabs)
				if (Drawable *d = slabDrawable(slab))
					TheGameClient->destroyDrawable(d);
		s_slabsOf = INVALID_ID;
	}

	/// the deck lies on the ruin in ten slabs from the first moment: they fall one by one, and come back one by one, from both banks to the middle
	void moveSlabs( const Broken& b, const Bridge *bridge )
	{
		const BridgeInfo& info = *bridge->peekBridgeInfo();
		const UnsignedInt frame = TheGameLogic->getFrame(), ms = timeGetTime();
		if (s_slabsOf != b.bridge || s_slabsSince != b.since)
		{
			clearSlabs();
			const AsciiString name = const_cast<Bridge *>(bridge)->getBridgeTemplateName();
			const Int kind = name.compare("UABridgeSteel") == 0 ? 2 : name.compare("UABridgeArmy") == 0 ? 3 : 1;
			for (Int i = 0; i < SLABS; ++i)
			{
				AsciiString model;
				model.format("UA_BrSlab%d%d", kind, i);
				const ThingTemplate *plan = TheThingFactory->findTemplate(model, FALSE);
				Drawable *d = plan ? TheThingFactory->newDrawable(plan, DRAWABLE_STATUS_NO_SAVE) : nullptr;
				s_slabs[i].id = d ? d->getID() : INVALID_DRAWABLE_ID;
				s_slabs[i].stage = 0;
			}
			s_slabsOf = b.bridge;
			s_slabsSince = b.since;
			Coord3D middle;
			slabAt(info, COLUMNS, &middle);
			sound("BuildingCollapse2", middle);
			TheTacticalView->shake(&middle, View::SHAKE_STRONG);
		}
		if (frame != s_slabFrame)
		{
			s_slabFrame = frame;
			s_slabMs = ms;
		}
		const Real age = (Real)(frame - b.since) + min(1.0f, (ms - s_slabMs) * SECOND / 1000.0f);			// in frames, smooth between two of them
		const Real angle = atan2f(info.to.y - info.from.y, info.to.x - info.from.x), stretch = sqrtf(sqr(info.to.x - info.from.x) + sqr(info.to.y - info.from.y)) / MODEL_LONG;
		const Real begins = 6.0f * SECOND, work = max(1.0f, (Real)(b.whole - b.since) - begins - 2.0f * SECOND);
		for (Int i = 0; i < SLABS; ++i)
		{
			Slab& slab = s_slabs[i];
			Drawable *d = slabDrawable(slab);
			if (!d)
				continue;
			Coord3D at;
			slabAt(info, i, &at);
			const Int column = i / 2, fromBank = min(column, COLUMNS - 1 - column);
			const Int order = 4 * fromBank + (column > COLUMNS / 2 ? 2 : 0) + i % 2;			// 0..9
			const Real placed = begins + work * (order + 1) / SLABS, lowers = 2.5f * SECOND;
			const Real t = (age - slabFalls(b.part, i)) / SECOND;
			const Real sway = (i * 37 % 11 - 5) / 5.0f, tip = (i % 2 ? 1.0f : -1.0f) * (0.5f + (i * 23 % 7) / 14.0f);
			Real z = 0.0f, roll = 0.0f, pitch = 0.0f, water = 0.0f, ground = 0.0f;
			Bool seen = TRUE;
			if (!TheTerrainLogic->isUnderwater(at.x, at.y, &water, &ground))
				water = TheTerrainLogic->getGroundHeight(at.x, at.y);
			if (age >= placed)
			{
				if (slab.stage == 3)
				{
					puff("UA_BridgeDust", at);
					UASound_at("UA_BridgeMend", at, "BuildingDestroyStone");
				}
				slab.stage = 4;
			}
			else if (age >= placed - lowers)
			{
				const Real left = (placed - age) / lowers, soft = left * left * (3.0f - 2.0f * left);
				z = 48.0f * soft;
				roll = 0.05f * sinf(age * 0.11f + i) * soft;
				pitch = 0.04f * sinf(age * 0.08f + 2 * i) * soft;
				slab.stage = 3;
			}
			else if (t <= 0.0f)
			{
				if (slab.stage == 0)
					z = -0.25f * fabsf(sinf(age * 2.1f + i));			// trembles
			}
			else
			{
				if (slab.stage == 0)
				{
					slab.stage = 1;
					puff("UA_BridgeDust", at);
				}
				z = -PULL * t * t / 2;
				roll = tip * 1.1f * t;
				pitch = sway * 0.9f * t;
				if (at.z + z <= water)
				{
					const Real falling = sqrtf(max(0.0f, 2 * (at.z - water) / PULL));
					if (slab.stage == 1)
					{
						slab.stage = 2;
						const Coord3D top = { at.x, at.y, water + 1.0f };
						puff("UA_BridgeSplash", top);
						puff("UA_BridgeFoam", top);
						sound("WaveRandomSplash", top);
					}
					z = water - at.z - 30.0f * (t - falling);			// slower in the water
					roll = tip * (1.1f * falling + 0.3f * (t - falling));
					pitch = sway * (0.9f * falling + 0.3f * (t - falling));
					seen = t - falling < 1.6f;
				}
			}
			d->setDrawableHidden(!seen);
			if (!seen)
				continue;
			Matrix3D m(TRUE);
			m.Set_Translation(Vector3(at.x, at.y, at.z + z));
			m.Rotate_Z(angle);
			m.Rotate_Y(pitch);
			m.Rotate_X(roll);
			for (Int row = 0; row < 3; ++row)
				m[row][0] *= stretch;
			d->setTransformMatrix(&m);
		}
	}

	const UnsignedInt SHOWN = 6000;										///< milliseconds after a click
	ObjectID s_clicked = INVALID_ID;
	UnsignedInt s_clickedAt = 0;
	DisplayString *s_text[6] = {};

	Color shade( Int hex, Int alpha = 255 ) { return GameMakeColor((hex >> 16) & 255, (hex >> 8) & 255, hex & 255, alpha); }

	DisplayString *text( Int slot, const UnicodeString& t, const char *face, Real size )
	{
		DisplayString *&d = s_text[slot];
		if (!d)
			d = TheDisplayStringManager->newDisplayString();
		GameFont *font = TheWindowManager->winFindFont(face, max(8, (Int)(size * 0.75f * UAHud_scale() + 0.5f)), FALSE);
		if (font && d->getFont() != font)
			d->setFont(font);
		if (d->getText().compare(t) != 0)
			d->setText(t);
		return d;
	}

	void plate( Int slot, const Bridge *bridge, const Object *obj, const Broken *broken )
	{
		const BridgeInfo& b = *bridge->peekBridgeInfo();
		Coord3D middle;
		middle.x = (b.from.x + b.to.x) / 2;
		middle.y = (b.from.y + b.to.y) / 2;
		middle.z = (b.from.z + b.to.z) / 2 + 26.0f;
		ICoord2D at;
		if (!TheTacticalView->worldToScreen(&middle, &at))
			return;
		const BodyModuleInterface *body = obj->getBodyModule();
		const UnsignedInt frame = TheGameLogic->getFrame();
		UnicodeString first, second;
		Real health = body->getHealth();
		if (broken && broken->fallen)						// the body stays at nothing until the bridge can carry again; the plate shows how far the work is
			health = body->getMaxHealth() * min(1.0f, (Real)(frame - broken->since) / max(1u, (unsigned)(broken->whole - broken->since)));
		first.format(UA_T(L"\u041c\u0456\u0441\u0442  %d / %d", L"Bridge  %d / %d"), (Int)(health + 0.5f), (Int)(body->getMaxHealth() + 0.5f));
		const Real part = max(0.0f, min(1.0f, health / max(1.0f, body->getMaxHealth())));
		Int hue = 0x9fc65c;
		if (broken)
		{
			const UnsignedInt until = broken->mended ? broken->whole + SPARED : broken->whole;
			const Int left = until > frame ? (Int)((until - frame + SECOND - 1) / SECOND) : 0;
			second.format(broken->mended ? UA_T(L"\u0417\u0430\u0445\u0438\u0449\u0435\u043d\u0438\u0439 \u0449\u0435 %d:%02d", L"Protected for %d:%02d") : UA_T(L"\u0420\u0435\u043c\u043e\u043d\u0442 %d:%02d", L"Repaired in %d:%02d"), left / 60, left % 60);
			hue = broken->mended ? 0x6aa2ff : broken->fallen ? 0xf0563f : 0xf2b53a;
		}
		else
			second = UA_T(L"\u0422\u0435\u0445\u043d\u0456\u043a\u0443 \u043d\u0430 \u043d\u044c\u043e\u043c\u0443 \u0431\u02bc\u0454 \u0432\u0441\u0435, \u0441\u0430\u043c \u043c\u0456\u0441\u0442 \u043b\u0430\u043c\u0430\u0454 \u043b\u0438\u0448\u0435 \u0441\u0443\u043f\u0435\u0440\u0437\u0431\u0440\u043e\u044f", L"Vehicles on it can be hit, the bridge itself only by superweapons");
		DisplayString *t1 = text(slot * 2, first, "UAInterBold", 20.0f), *t2 = text(slot * 2 + 1, second, "UAInterBold", 16.0f);
		Int w1, h1, w2, h2;
		t1->getSize(&w1, &h1);
		t2->getSize(&w2, &h2);
		const Real k = UAHud_scale();
		const Int gap = max(4, (Int)(9 * k)), bar = max(4, (Int)(7 * k)), w = max(max(w1, w2), (Int)(170 * k)) + 2 * gap, h = h1 + bar + h2 + 3 * gap, x = at.x - w / 2, y = at.y - h;
		if (y <= UAHud_topEnd())
			return;
		TheDisplay->drawFillRect(x, y, w, h, shade(0x0a0e08, 225));
		TheDisplay->drawFillRect(x, y, max(2, (Int)(3 * k)), h, shade(hue));
		const Int top = y + gap / 2 + h1 + gap / 2, full = w - 2 * gap;
		TheDisplay->drawFillRect(x + gap, top, full, bar, shade(0x3a4030));
		if (part > 0.0f)
			TheDisplay->drawFillRect(x + gap, top, max(1, (Int)(full * part)), bar, shade(hue));
		t1->draw(x + gap, y + gap / 2, shade(0xefece2), shade(0, 0));
		t2->draw(x + gap, top + bar + gap / 2, shade(hue), shade(0, 0));
	}
}

/// the click aims a power or sends troops: it is not a question about the bridge
static Bool isOrder()
{
	if (TheInGameUI->getGUICommand())
		return TRUE;
	const DrawableList *chosen = TheInGameUI->getAllSelectedDrawables();
	return std::any_of(chosen->begin(), chosen->end(), []( const Drawable *d ) { return d->getObject() && d->getObject()->isLocallyControlled() && !d->getObject()->isKindOf(KINDOF_IMMOBILE); });
}

void UABridgeHoles_click( const ICoord2D *mouse )
{
	Coord3D at;
	if (TheInGameUI && isOrder())
	{
		s_clicked = INVALID_ID;
		return;
	}
	if (!ON || !TheTerrainLogic || !TheTacticalView || !TheTacticalView->screenToTerrain(mouse, &at))
		return;
	for (Bridge *bridge = TheTerrainLogic->getFirstBridge(); bridge; bridge = bridge->getNext())
	{
		Real part, beside;
		along(*bridge->peekBridgeInfo(), at, &part, &beside);
		if (beside <= bridge->peekBridgeInfo()->bridgeWidth * 0.6f && !isPontoon(bridge))
		{
			s_clicked = bridge->peekBridgeInfo()->bridgeObjectID;
			s_clickedAt = timeGetTime();
			return;
		}
	}
}

void UABridgeHoles_draw()
{
	if (!ON || !TheTerrainLogic || !TheTacticalView || !TheDisplayStringManager || !TheWindowManager || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() || UAGuide_isOpen())
		return;
	const Bool clicked = s_clicked != INVALID_ID && timeGetTime() - s_clickedAt < SHOWN;
	if (!clicked && s_broken.empty())
		return;
	Int slot = 0;
	for (const Bridge *bridge = TheTerrainLogic->getFirstBridge(); bridge && slot < 3; bridge = const_cast<Bridge *>(bridge)->getNext())
	{
		const ObjectID id = bridge->peekBridgeInfo()->bridgeObjectID;
		const Broken *broken = brokenOf(id);
		if (!(broken && !broken->mended) && !(clicked && id == s_clicked))
			continue;
		if (const Object *obj = TheGameLogic->findObjectByID(id))
			plate(slot++, bridge, obj, broken);
	}
}

void UABridgeHoles_drawWorld()
{
	if (!ON || !TheTerrainLogic || !TheGameClient || !TheTacticalView || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
		return;
	for (const Broken& b : s_broken)											// one at a time: a second bridge that falls meanwhile only shows its ruin
		if (b.fallen && (s_slabsOf == INVALID_ID || s_slabsOf == b.bridge || !brokenOf(s_slabsOf) || !brokenOf(s_slabsOf)->fallen))
		{
			if (const Bridge *bridge = bridgeOf(b.bridge))
				moveSlabs(b, bridge);
			return;
		}
	clearSlabs();
}
