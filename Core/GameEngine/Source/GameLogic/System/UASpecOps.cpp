// UA build, Rubizh map: the sniper, the scouts, the special forces and the sapper of Ukraine, see UASpecOps.h.
// Game logic: runs the same way on every computer, no random numbers.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <map>
#include <vector>

#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UASound.h"
#include "GameClient/UAWeather.h"
#include "GameLogic/AI.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UABase.h"
#include "GameLogic/UABridgeHoles.h"
#include "GameLogic/UACoalition.h"
#include "GameLogic/UACrew.h"
#include "GameLogic/UAJammer.h"
#include "GameLogic/UASight.h"
#include "GameLogic/UASpecOps.h"
#include "GameLogic/Weapon.h"

namespace
{
	const Int SECOND = LOGICFRAMES_PER_SECOND;
	enum Kind { SNIPER, RECON, SSO, SAPPER, KINDS };
	const char *const NAMES[KINDS] = { "UA_Sniper", "UA_Recon", "UA_SSO", "UA_Sapper" };
	const char *const MINE = "UA_SapperMine";
	const ThingTemplate *s_kinds[KINDS] = {}, *s_mine = nullptr;
	Bool s_on = FALSE;

	const Int LOOK_EVERY = 5;
	const Real FOUND_BY_MEN = 55.0f, FOUND_BY_DRONES = 190.0f;	///< so near the enemy sees the hidden ones
	const UnsignedInt FOUND_FOR = SECOND;
	const Real WOOD = 38.0f;													///< two trees that near hide her; a lone tree does not, as in UASight
	const Real HILL_ROUND = 130.0f, HILL_HIGHER = 9.0f;		///< a height: five of eight places round her lie so much lower
	const Real MARK_REACH = 420.0f;
	const UnsignedInt MARK_STAYS = 2 * SECOND;
	const Real SMELLS = 150.0f, CLEAR_REACH = 36.0f, WORK_REACH = 125.0f;	///< mines: found, taken away from there, gone to by himself
	const Int LAY_WORK = 3 * SECOND, CLEAR_WORK = 3 * SECOND;
	const Real MINES_APART = 24.0f;
	const Real CHARGE_REACH = 110.0f;
	const Int BOT_EVERY = 3 * SECOND;
	const Real BOT_HIDE = 190.0f;

	struct Sapper { UnsignedInt next; Int laying, clearing; ObjectID mine; Coord3D at; };
	std::map<ObjectID, Sapper> s_sappers;
	std::vector<UASpecMark> s_marks;
	struct Charge { ObjectID bridge; Coord3D at; Int owner; UnsignedInt due; };
	std::vector<Charge> s_charges;
	UnsignedInt s_chargeNext[MAX_PLAYER_COUNT] = {};
	UnsignedInt s_last = 0;

	Real gap2( const Coord3D& a, const Coord3D& b ) { return sqr(a.x - b.x) + sqr(a.y - b.y); }

	Bool is( const Object *obj, Kind kind ) { return s_kinds[kind] && obj->getTemplate()->isEquivalentTo(s_kinds[kind]); }

	Bool lives( const Object *obj ) { return !obj->isEffectivelyDead() && !obj->isDestroyed(); }

	void tell( const Player *player, const WideChar *words )
	{
		if (player->isLocalPlayer())
			UAFeed_say(UAFEED_NOTE, FALSE, UnicodeString(words));
	}

	void tellOver( const Player *player, const Object *obj, const WideChar *words, Color colour )
	{
		if (!player->isLocalPlayer() || !TheInGameUI)
			return;
		Coord3D pos = *obj->getPosition();
		pos.z += 20.0f;
		TheInGameUI->addFloatingText(UnicodeString(words), &pos, colour);
	}

	void remember()
	{
		s_sappers.clear();
		s_marks.clear();
		s_charges.clear();
		for (UnsignedInt& next : s_chargeNext)
			next = 0;
		for (Int i = 0; i < KINDS; ++i)
			s_kinds[i] = TheThingFactory->findTemplate(NAMES[i], FALSE);
		s_mine = TheThingFactory->findTemplate(MINE, FALSE);
		s_on = UACrew_on() && s_kinds[SNIPER] != nullptr;
	}

	Bool onHeight( const Coord3D& at )
	{
		static const Real ROUND[8][2] = { { 1.0f, 0.0f }, { 0.7071f, 0.7071f }, { 0.0f, 1.0f }, { -0.7071f, 0.7071f }, { -1.0f, 0.0f }, { -0.7071f, -0.7071f }, { 0.0f, -1.0f }, { 0.7071f, -0.7071f } };
		const Real here = TheTerrainLogic->getGroundHeight(at.x, at.y);
		Region3D map;
		TheTerrainLogic->getExtent(&map);
		Int lower = 0;
		for (const auto& r : ROUND)
		{
			const Real x = at.x + r[0] * HILL_ROUND, y = at.y + r[1] * HILL_ROUND;
			if (x > map.lo.x && y > map.lo.y && x < map.hi.x && y < map.hi.y && here - TheTerrainLogic->getGroundHeight(x, y) > HILL_HIGHER)
				++lower;
		}
		return lower >= 5;
	}

	Bool hidingPlace( const Coord3D& at )
	{
		if (UABase::inside(at.x, at.y, UABase::east(at.x)))
			return FALSE;
		return !UASight_on() || UASight_treesNear(at, WOOD) >= 2 || onHeight(at);			// a match without the sight of Rubizh knows no woods: any field will do
	}

	/// the hidden soldiers: her status, and who of the enemy has found them
	void hide( const std::vector<Object *>& hidden )
	{
		for (Object *obj : hidden)
		{
			const AIUpdateInterface *ai = obj->getAIUpdateInterface();
			if (is(obj, SNIPER))
			{
				const Bool covered = !obj->isContained() && ai && !ai->isMoving() && hidingPlace(*obj->getPosition());
				if (covered != obj->testStatus(OBJECT_STATUS_RIDER6))
				{
					obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_RIDER6), covered);
					if (covered)
						obj->setModelConditionState(MODELCONDITION_PRONE);
					else
						obj->clearModelConditionState(MODELCONDITION_PRONE);
					if (UASelfTest_on())
						fprintf(stderr, "[SPEC] sniper %d of player %d %s, frame %u\n", (Int)obj->getID(), obj->getControllingPlayer()->getPlayerIndex(), covered ? "goes under cover" : "is out of her cover", TheGameLogic->getFrame());
				}
			}
			if (!obj->testStatus(OBJECT_STATUS_STEALTHED) || obj->isContained() || !obj->getStealth())
				continue;
			const Int side = UAHud_sideOfObject(obj);
			for (const Object *foe = TheGameLogic->getFirstObject(); foe; foe = foe->getNextObject())
			{
				const Bool drone = foe->isKindOf(KINDOF_DRONE) || UAJammer_isDrone(foe->getTemplate());
				if (!drone && !foe->isKindOf(KINDOF_INFANTRY))
					continue;
				if (gap2(*foe->getPosition(), *obj->getPosition()) < sqr(drone ? FOUND_BY_DRONES : FOUND_BY_MEN) && lives(foe) && !foe->isContained() && side != 0 && UAHud_sideOfObject(foe) == 3 - side)
				{
					obj->getStealth()->markAsDetected(FOUND_FOR);
					break;
				}
			}
		}
	}

	/// what is worth the shells: a gun in a building before a tank before a soldier, the dearest first
	Real worth( const Object *foe )
	{
		if (foe->isKindOf(KINDOF_AIRCRAFT) || foe->isKindOf(KINDOF_DRONE) || foe->isKindOf(KINDOF_MINE) || foe->isKindOf(KINDOF_UNATTACKABLE) || foe->isKindOf(KINDOF_PROJECTILE))
			return 0.0f;
		const Real cost = (Real)foe->getTemplate()->calcCostToBuild(foe->getControllingPlayer());
		if (foe->isKindOf(KINDOF_VEHICLE))
			return UACrew_empty(foe) ? 0.0f : 500.0f + cost;
		if (foe->isKindOf(KINDOF_STRUCTURE))
			return foe->isKindOf(KINDOF_CAN_ATTACK) ? 400.0f + min(cost, 1500.0f) : 0.0f;
		return foe->isKindOf(KINDOF_INFANTRY) ? 50.0f + 0.2f * cost : 0.0f;
	}

	void mark( const std::vector<Object *>& scouts )
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		for (Object *scout : scouts)
		{
			const AIUpdateInterface *ai = scout->getAIUpdateInterface();
			if (scout->isContained() || !ai || ai->isMoving())
				continue;
			const Int side = UAHud_side(scout->getControllingPlayer()), me = scout->getControllingPlayer()->getPlayerIndex();
			if (side == 0)
				continue;
			UASpecMark *mine = nullptr;
			for (UASpecMark& m : s_marks)
				if (m.scout == scout->getID())
					mine = &m;
			Object *best = nullptr;
			Real most = 0.0f;
			for (Object *foe = TheGameLogic->getFirstObject(); foe; foe = foe->getNextObject())
			{
				if (gap2(*foe->getPosition(), *scout->getPosition()) > sqr(MARK_REACH) || !lives(foe) || foe->isContained() || !foe->getControllingPlayer() || UAHud_sideOfObject(foe) != 3 - side)
					continue;
				Real w = worth(foe);
				if (w <= most * 0.5f || foe->getShroudedStatus(me) > OBJECTSHROUD_PARTIAL_CLEAR || (foe->testStatus(OBJECT_STATUS_STEALTHED) && !foe->testStatus(OBJECT_STATUS_DETECTED)))
					continue;
				Bool taken = FALSE;
				for (const UASpecMark& m : s_marks)
					taken = taken || (m.side == side && m.scout != scout->getID() && m.target == foe->getID());
				if (taken)
					continue;								// two pairs mark two targets
				if (mine && mine->target == foe->getID())
					w *= 1.5f;							// he does not jump from one to another
				if (w > most)
				{
					most = w;
					best = foe;
				}
			}
			if (!best)
				continue;
			if (!mine)
			{
				s_marks.push_back(UASpecMark{ INVALID_ID, scout->getID(), side, 0 });
				mine = &s_marks.back();
			}
			if (mine->target != best->getID() && UASelfTest_on())
				fprintf(stderr, "[SPEC] scout %d marks %s of player %d, frame %u\n", (Int)scout->getID(), best->getTemplate()->getName().str(), best->getControllingPlayer()->getPlayerIndex(), now);
			mine->target = best->getID();
			mine->until = now + MARK_STAYS;
		}
		for (size_t i = 0; i < s_marks.size(); )
			if (s_marks[i].until <= now || !TheGameLogic->findObjectByID(s_marks[i].target))
				s_marks.erase(s_marks.begin() + i);
			else
				++i;
	}

	Bool foesMine( const Object *mine, Int side )
	{
		return (mine->isKindOf(KINDOF_MINE) || mine->isKindOf(KINDOF_DEMOTRAP) || mine->isKindOf(KINDOF_BOOBY_TRAP)) && lives(mine) && UAHud_sideOfObject(mine) == 3 - side;
	}

	Int countMines( Int player, ObjectID sapper )
	{
		Int n = 0;
		for (const Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->isKindOf(KINDOF_MINE) && o->getTemplate()->isEquivalentTo(s_mine) && lives(o) && o->getControllingPlayer() && o->getControllingPlayer()->getPlayerIndex() == player
				&& (sapper == INVALID_ID || o->getProducerID() == sapper))
				++n;
		return n;
	}

	enum MineWord { MINE_OK, MINE_WAIT, MINE_MANY, MINE_PLACE };
	MineWord mayLay( const Object *sapper )
	{
		if (!s_mine)
			return MINE_PLACE;
		const auto it = s_sappers.find(sapper->getID());
		if (it != s_sappers.end() && (it->second.laying > 0 || it->second.next > TheGameLogic->getFrame()))
			return MINE_WAIT;
		const Coord3D& at = *sapper->getPosition();
		const Int player = sapper->getControllingPlayer()->getPlayerIndex();
		if (countMines(player, sapper->getID()) >= UASPEC_MINES || countMines(player, INVALID_ID) >= UASPEC_MINES_ALL)
			return MINE_MANY;
		if (sapper->getLayer() != LAYER_GROUND || UABase::inside(at.x, at.y, UABase::east(at.x)) || TheTerrainLogic->isUnderwater(at.x, at.y))
			return MINE_PLACE;
		for (const Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->isKindOf(KINDOF_MINE) && gap2(*o->getPosition(), at) < sqr(MINES_APART) && lives(o))
				return MINE_PLACE;
		return MINE_OK;
	}

	/// he kneels down to lay a mine, or sweeps the ground
	enum Pose { STANDS, LAYS, SWEEPS };
	void work( Object *sapper, Pose pose )
	{
		sapper->clearModelConditionFlags(MAKE_MODELCONDITION_MASK2(MODELCONDITION_UNPACKING, MODELCONDITION_PACKING));
		if (pose != STANDS)
			sapper->setModelConditionState(pose == LAYS ? MODELCONDITION_UNPACKING : MODELCONDITION_PACKING);
	}

	void startLaying( Object *sapper, CommandSourceType source )
	{
		Sapper& s = s_sappers[sapper->getID()];
		s.clearing = 0;
		s.laying = LAY_WORK;
		s.at = *sapper->getPosition();
		sapper->getAIUpdateInterface()->aiIdle(source);
		work(sapper, LAYS);
	}

	void sapperWorks( Object *sapper )
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		Sapper& s = s_sappers[sapper->getID()];
		AIUpdateInterface *ai = sapper->getAIUpdateInterface();
		if (!ai || sapper->isContained())
			return;
		if (s.laying > 0)
		{
			if (ai->isMoving() || gap2(s.at, *sapper->getPosition()) > sqr(6.0f))			// another order came first
			{
				s.laying = 0;
				work(sapper, STANDS);
				return;
			}
			if (--s.laying > 0)
				return;
			work(sapper, STANDS);
			if (Object *mine = TheThingFactory->newObject(s_mine, sapper->getControllingPlayer()->getDefaultTeam()))
			{
				Coord3D at = s.at;
				at.x += WWMath::Cosf(sapper->getOrientation()) * 8.0f;
				at.y += WWMath::Sinf(sapper->getOrientation()) * 8.0f;
				at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
				mine->setProducer(sapper);
				mine->setPosition(&at);
				UASound_at("UA_DigIn", at, "UA_StageSlab");
				if (UASelfTest_on())
					fprintf(stderr, "[SPEC] sapper %d of player %d has laid a mine at %.0f %.0f, frame %u\n", (Int)sapper->getID(), sapper->getControllingPlayer()->getPlayerIndex(), at.x, at.y, now);
			}
			s.next = now + UASPEC_MINE_EVERY;
			return;
		}
		if (s.clearing > 0)
		{
			Object *mine = TheGameLogic->findObjectByID(s.mine);
			if (!mine || ai->isMoving() || gap2(*mine->getPosition(), *sapper->getPosition()) > sqr(CLEAR_REACH))
			{
				s.clearing = 0;
				work(sapper, STANDS);
				return;
			}
			if (--s.clearing > 0)
				return;
			work(sapper, STANDS);
			if (UASelfTest_on())
				fprintf(stderr, "[SPEC] sapper %d has cleared %s, frame %u\n", (Int)sapper->getID(), mine->getTemplate()->getName().str(), now);
			tellOver(sapper->getControllingPlayer(), mine, UA_T(L"\u0420\u043e\u0437\u043c\u0456\u043d\u043e\u0432\u0430\u043d\u043e", L"Cleared"), GameMakeColor(140, 214, 104, 255));
			TheGameLogic->destroyObject(mine);			// taken away, it does not go off
			return;
		}
		if ((now + sapper->getID()) % 10 != 0)
			return;
		const Int side = UAHud_sideOfObject(sapper);
		if (side == 0)
			return;
		Object *best = nullptr;
		Real nearest = sqr(SMELLS);
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (!foesMine(o, side) || gap2(*o->getPosition(), *sapper->getPosition()) >= sqr(SMELLS))
				continue;
			if (o->getStealth())
				o->getStealth()->markAsDetected(2 * SECOND);
			if (gap2(*o->getPosition(), *sapper->getPosition()) < nearest)
			{
				nearest = gap2(*o->getPosition(), *sapper->getPosition());
				best = o;
			}
		}
		if (!best || !ai->isIdle())
			return;
		if (nearest <= sqr(CLEAR_REACH))
		{
			s.mine = best->getID();
			s.clearing = CLEAR_WORK;
			work(sapper, SWEEPS);
		}
		else if (nearest < sqr(WORK_REACH))
		{
			const Real part = (CLEAR_REACH - 12.0f) / WWMath::Sqrtf(nearest);
			const Coord3D m = *best->getPosition(), a = *sapper->getPosition();
			Coord3D to;
			to.set(m.x + (a.x - m.x) * part, m.y + (a.y - m.y) * part, 0.0f);
			to.z = TheTerrainLogic->getGroundHeight(to.x, to.y);
			ai->aiMoveToPosition(&to, CMD_FROM_AI);
		}
	}

	/// the clock over the crossing: everybody may see it and run
	void burn()
	{
		const UnsignedInt now = TheGameLogic->getFrame();
		for (size_t i = 0; i < s_charges.size(); )
		{
			const Charge c = s_charges[i];
			if (now < c.due)
			{
				if ((c.due - now) % SECOND == 0 && TheInGameUI)
				{
					UnicodeString t;
					t.format(L"%d", (Int)((c.due - now) / SECOND));
					Coord3D at = c.at;
					at.z += 14.0f;
					TheInGameUI->addFloatingText(t, &at, GameMakeColor(255, 96, 72, 255));
				}
				++i;
				continue;
			}
			s_charges.erase(s_charges.begin() + i);
			if (UASelfTest_on())
				fprintf(stderr, "[SPEC] the charge of player %d goes off, frame %u\n", c.owner, now);
			UABridgeHoles_charge(c.bridge, c.at);
		}
	}

	/// bots: a sniper without work goes under the trees, a sapper mines the place where he waits
	void bots( const std::vector<Object *>& ours )
	{
		for (Object *obj : ours)
		{
			AIUpdateInterface *ai = obj->getAIUpdateInterface();
			const Player *p = obj->getControllingPlayer();
			if (!ai || !ai->isIdle() || obj->isContained() || p->getPlayerType() != PLAYER_COMPUTER || UAHud_side(p) == 0)
				continue;
			const Coord3D& at = *obj->getPosition();
			if (UABase::inside(at.x, at.y, UABase::east(at.x)))
				continue;
			if (is(obj, SNIPER) && !hidingPlace(at))
			{
				Coord3D wood;
				if (UASight_woodNear(at, BOT_HIDE, WOOD, &wood))
				{
					wood.z = TheTerrainLogic->getGroundHeight(wood.x, wood.y);
					ai->aiMoveToPosition(&wood, CMD_FROM_AI);
				}
			}
			else if (is(obj, SAPPER) && s_sappers[obj->getID()].clearing == 0 && mayLay(obj) == MINE_OK)
				startLaying(obj, CMD_FROM_AI);
		}
	}

	Bool fromArtillery( const DamageInfoInput& in )
	{
		const Object *from = TheGameLogic->findObjectByID(in.m_sourceID);
		if (!from)
			return FALSE;
		const Weapon *gun = from->getCurrentWeapon();
		return UAWeather_isArtillery(from->getTemplate()) || UAJammer_isDrone(from->getTemplate()) || (gun && UAJammer_isDrone(gun->getTemplate()->getProjectileTemplate()));
	}
}

//-------------------------------------------------------------------------------------------------
void UASpecOps_logicUpdate()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now != s_last + 1 || now < 5 || (!s_on && now % SECOND == 0))
		remember();
	s_last = now;
	if (!s_on)
		return;
	burn();
	const Bool look = now % LOOK_EVERY == 0, bot = now % BOT_EVERY == 17;
	if (!look && !bot && s_sappers.empty())
		return;
	std::vector<Object *> hidden, scouts, sappers, all;
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!obj->isKindOf(KINDOF_INFANTRY) || !lives(obj) || !obj->getControllingPlayer())
			continue;
		const Bool sapper = is(obj, SAPPER), scout = is(obj, RECON);
		if (sapper)
			sappers.push_back(obj);
		else if (scout || is(obj, SNIPER) || is(obj, SSO))
			hidden.push_back(obj);
		else
			continue;
		if (scout)
			scouts.push_back(obj);
		all.push_back(obj);
	}
	if (look)
	{
		hide(hidden);
		if (now % (2 * LOOK_EVERY) == 0)
			mark(scouts);
	}
	for (auto it = s_sappers.begin(); it != s_sappers.end(); )
		it = TheGameLogic->findObjectByID(it->first) ? std::next(it) : s_sappers.erase(it);
	for (Object *sapper : sappers)
		sapperWorks(sapper);
	if (bot)
		bots(all);
}

void UASpecOps_order( Player *player, AIGroup *group, Int what )
{
	if (!s_on || !player || !group)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	std::vector<Object *> sappers;
	const VecObjectID ids = group->getAllIDs();
	for (ObjectID id : ids)
	{
		Object *obj = TheGameLogic->findObjectByID(id);
		if (obj && obj->getControllingPlayer() == player && is(obj, SAPPER) && lives(obj) && !obj->isContained() && obj->getAIUpdateInterface())
			sappers.push_back(obj);
	}
	if (sappers.empty())
		return;

	if (what == UASPEC_MINE)
	{
		MineWord why = MINE_OK;
		Int begun = 0;
		for (Object *sapper : sappers)
		{
			const MineWord w = mayLay(sapper);
			if (w == MINE_OK)
			{
				startLaying(sapper, CMD_FROM_PLAYER);
				++begun;
			}
			else
				why = w;
		}
		if (begun)
			return;
		if (why == MINE_WAIT)
			tell(player, UA_T(L"\u041d\u0430\u0441\u0442\u0443\u043f\u043d\u0430 \u043c\u0456\u043d\u0430 \u0449\u0435 \u043d\u0435 \u0433\u043e\u0442\u043e\u0432\u0430: \u043e\u0434\u043d\u0430 \u043d\u0430 20 \u0441\u0435\u043a\u0443\u043d\u0434", L"The next mine is not ready: one in 20 seconds"));
		else if (why == MINE_MANY)
			tell(player, UA_T(L"\u0411\u0456\u043b\u044c\u0448\u0435 \u043c\u0456\u043d \u043d\u0435 \u043c\u043e\u0436\u043d\u0430: 6 \u043d\u0430 \u0441\u0430\u043f\u0435\u0440\u0430", L"No more mines: 6 for each sapper"));
		else
			tell(player, UA_T(L"\u0422\u0443\u0442 \u043c\u0456\u043d\u0443 \u043d\u0435 \u043f\u043e\u0441\u0442\u0430\u0432\u0438\u0442\u0438: \u043f\u043e\u0442\u0440\u0456\u0431\u043d\u0430 \u0432\u0456\u043b\u044c\u043d\u0430 \u0437\u0435\u043c\u043b\u044f \u043f\u043e\u0437\u0430 \u0431\u0430\u0437\u043e\u044e", L"No mine here: free ground outside the bases is needed"));
		return;
	}

	// the charge under a crossing
	const Int me = player->getPlayerIndex();
	if (now < s_chargeNext[me])
	{
		UnicodeString t;
		t.format(UA_T(L"\u041d\u0430\u0441\u0442\u0443\u043f\u043d\u0438\u0439 \u0437\u0430\u0440\u044f\u0434 \u0437\u0430 %d \u0441", L"The next charge in %d s"), (Int)((s_chargeNext[me] - now) / SECOND) + 1);
		tell(player, t.str());
		return;
	}
	for (Object *sapper : sappers)
	{
		Coord3D at;
		const ObjectID bridge = UABridgeHoles_near(*sapper->getPosition(), CHARGE_REACH, &at);
		if (bridge == INVALID_ID)
			continue;
		if (player->getMoney()->countMoney() < UASPEC_PRICE)
		{
			if (player->isLocalPlayer() && TheInGameUI)
				TheInGameUI->message("GUI:NotEnoughMoneyToBuild");
			return;
		}
		player->getMoney()->withdraw(UASPEC_PRICE);
		s_chargeNext[me] = now + UASPEC_CHARGE_EVERY;
		s_charges.push_back(Charge{ bridge, at, me, now + UASPEC_FUSE * SECOND });
		UASound_at("UA_DigIn", at, "UA_StageSlab");
		UAFeed_say(UAFEED_BAD, TRUE, UnicodeString(UA_T(L"\u041f\u0435\u0440\u0435\u043f\u0440\u0430\u0432\u0443 \u0437\u0430\u043c\u0456\u043d\u043e\u0432\u0430\u043d\u043e: \u0432\u0438\u0431\u0443\u0445 \u0437\u0430 10 \u0441\u0435\u043a\u0443\u043d\u0434", L"The crossing is mined: it blows up in 10 seconds")));
		if (UASelfTest_on())
			fprintf(stderr, "[SPEC] player %d charges a crossing at %.0f %.0f, frame %u\n", me, at.x, at.y, now);
		return;
	}
	tell(player, UA_T(L"\u041f\u0456\u0434\u0432\u0435\u0434\u0438 \u0441\u0430\u043f\u0435\u0440\u0430 \u0434\u043e \u0446\u0456\u043b\u043e\u0433\u043e \u043c\u043e\u0441\u0442\u0443 \u0430\u0431\u043e \u043f\u043e\u043d\u0442\u043e\u043d\u0430", L"Bring the sapper to a standing bridge or pontoon"));
}

Real UASpecOps_damage( const Object *victim, const DamageInfoInput& in, Real amount )
{
	if (s_marks.empty() || amount <= 0.0f || in.m_damageType == DAMAGE_HEALING || in.m_damageType == DAMAGE_STATUS || in.m_damageType == DAMAGE_KILLPILOT)
		return amount;
	const Int by = UASpecOps_markedBy(victim);
	const Object *source = by ? TheGameLogic->findObjectByID(in.m_sourceID) : nullptr;
	if (!source || UAHud_sideOfObject(source) != by || !fromArtillery(in))
		return amount;
	// marks do not add up, the stronger one counts
	if (victim->testStatus(OBJECT_STATUS_FAERIE_FIRE) || victim->testStatus(OBJECT_STATUS_MARKED))
		return amount;
	Real other = 1.0f;
	UACoalitionMark list[UACOALITION_FRIENDS + 1];
	const Int count = UACoalition_marks(by, list);
	for (Int i = 0; i < count; ++i)
		if (list[i].target == victim)
			other = UACOALITION_MARK_BONUS;
	return amount * max(1.0f, (1.0f + UASPEC_MORE / 100.0f) / other);
}

Bool UASpecOps_passesMine( const Object *mine, const Object *who )
{
	if (!s_on || !who->isKindOf(KINDOF_INFANTRY))
		return FALSE;
	return is(who, SAPPER) || (s_mine && mine->getTemplate()->isEquivalentTo(s_mine));		// his own mines wait for vehicles
}

//-------------------------------------------------------------------------------------------------
Bool UASpecOps_on() { return s_on && TheGameLogic && TheGameLogic->getFrame() > 0; }
Bool UASpecOps_isSSO( const Object *obj ) { return s_on && is(obj, SSO); }

Bool UASpecOps_isPrecious( const Object *obj )
{
	for (Int i = 0; s_on && i < KINDS; ++i)
		if (is(obj, (Kind)i))
			return TRUE;
	return FALSE;
}

Bool UASpecOps_covered( const Object *sniper ) { return sniper->testStatus(OBJECT_STATUS_RIDER6) && UASpecOps_isPrecious(sniper); }

const std::vector<UASpecMark>& UASpecOps_marks() { return s_marks; }

Int UASpecOps_markedBy( const Object *obj )
{
	for (const UASpecMark& m : s_marks)
		if (m.target == obj->getID())
			return m.side;
	return 0;
}

Int UASpecOps_minesReady( const Object *sapper, Int *left )
{
	*left = 0;
	if (!s_on || !is(sapper, SAPPER) || !s_mine)
		return -1;
	const auto it = s_sappers.find(sapper->getID());
	const UnsignedInt now = TheGameLogic->getFrame();
	if (it != s_sappers.end() && it->second.next > now)
	{
		*left = (Int)(it->second.next - now);
		return 0;
	}
	*left = max(0, UASPEC_MINES - countMines(sapper->getControllingPlayer()->getPlayerIndex(), sapper->getID()));
	return 1;
}

Bool UASpecOps_atCrossing( const Object *sapper )
{
	Coord3D at;
	return UABridgeHoles_near(*sapper->getPosition(), CHARGE_REACH, &at) != INVALID_ID;
}

Int UASpecOps_chargeWait( const Player *player )
{
	const UnsignedInt next = s_chargeNext[player->getPlayerIndex()], now = TheGameLogic->getFrame();
	return next > now ? (Int)(next - now) : 0;
}
