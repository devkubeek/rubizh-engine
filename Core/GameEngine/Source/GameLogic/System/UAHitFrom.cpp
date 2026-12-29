// UA build, Rubizh map: the direction of shots out of the dark, see UAHitFrom.h.
// The first part is game logic: only whole numbers for the direction, everything in the same order on every computer.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <algorithm>
#include <map>
#include <vector>

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/UABorders.h"
#include "GameClient/UAHud.h"
#include "GameClient/UARange.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UACover.h"
#include "GameLogic/UAHitFrom.h"
#include "GameLogic/UAOtaman.h"
#include "GameLogic/UASight.h"
#include "GameLogic/Weapon.h"

namespace
{
	enum { SECTORS = 16, MOST = 48, LOOKERS = 4, LOOKERS_LEAST = 3 };
	const UnsignedInt SECOND = LOGICFRAMES_PER_SECOND;
	const UnsignedInt KEEP = 4 * SECOND;				// the sign stays so long after the last hit
	const UnsignedInt AGAIN = 12 * SECOND;				// a bot answers one direction at one place not more often
	const Real SAME_PLACE = 90.0f;						// hits on neighbours from one side are one sign
	const Real NOT_NEAR = 50.0f;						// a shot from so near needs no arrow
	const Real CALL = 260.0f;							// who stands so near the victim goes to look
	const Real LOOK_WAY = 260.0f, LOOK_LEAST = 110.0f, BACK_WAY = 170.0f, STEP = 20.0f;
	const Real LONG_ARM = 300.0f;						// artillery never goes to look

	const ICoord2D WAY[SECTORS] = { { 1000, 0 }, { 924, 383 }, { 707, 707 }, { 383, 924 }, { 0, 1000 }, { -383, 924 }, { -707, 707 }, { -924, 383 },
		{ -1000, 0 }, { -924, -383 }, { -707, -707 }, { -383, -924 }, { 0, -1000 }, { 383, -924 }, { 707, -707 }, { 924, -383 } };

	struct Answer { UnsignedInt until; Coord3D home; Bool goesHome; };
	std::vector<UAHitFrom> s_hits;
	std::map<ObjectID, Answer> s_busy;
	UnsignedInt s_lastFrame = 0;

	Int sectorOf( const Coord3D& from, const Coord3D& to )
	{
		const Int dx = REAL_TO_INT(to.x - from.x), dy = REAL_TO_INT(to.y - from.y);
		Int best = 0, most = WAY[0].x * dx + WAY[0].y * dy;
		for (Int i = 1; i < SECTORS; ++i)
		{
			const Int v = WAY[i].x * dx + WAY[i].y * dy;
			if (v > most)
			{
				most = v;
				best = i;
			}
		}
		return best;
	}

	Real gap2( const Coord3D& a, const Coord3D& b ) { return sqr(a.x - b.x) + sqr(a.y - b.y); }

	Bool isBot( const Player *p ) { return p && p->getPlayerType() == PLAYER_COMPUTER && p->uaGetAI() && UAHud_side(p) != 0; }

	/// a hit by gun, shell or missile; fire on the ground, gas and the like come from nowhere
	Bool isShot( DamageType type )
	{
		switch (type)
		{
			case DAMAGE_EXPLOSION: case DAMAGE_ARMOR_PIERCING: case DAMAGE_SMALL_ARMS: case DAMAGE_GATTLING: case DAMAGE_LASER: case DAMAGE_SNIPER:
			case DAMAGE_INFANTRY_MISSILE: case DAMAGE_JET_MISSILES: case DAMAGE_STEALTHJET_MISSILES: case DAMAGE_COMANCHE_VULCAN:
			case DAMAGE_KILLPILOT:
				return TRUE;
			default:
				return FALSE;
		}
	}

	/// the last dry and flat place on the way there
	Real clearWay( const Coord3D& from, const ICoord2D& way, Real most )
	{
		Region3D all;
		TheTerrainLogic->getExtent(&all);
		Real good = 0.0f;
		for (Real d = STEP; d <= most; d += STEP)
		{
			const Real x = from.x + way.x * d / 1000.0f, y = from.y + way.y * d / 1000.0f;
			if (x < all.lo.x + 30.0f || y < all.lo.y + 30.0f || x > all.hi.x - 30.0f || y > all.hi.y - 30.0f
				|| TheTerrainLogic->isUnderwater(x, y) || TheTerrainLogic->isCliffCell(x, y))
				break;
			good = d;
		}
		return good;
	}

	Coord3D along( const Coord3D& from, const ICoord2D& way, Real d )
	{
		Coord3D p;
		p.x = from.x + way.x * d / 1000.0f;
		p.y = from.y + way.y * d / 1000.0f;
		p.z = TheTerrainLogic->getGroundHeight(p.x, p.y);
		return p;
	}

	/// may be sent: it stands or drives and shoots at nobody. Bots that are led by the scripts lend only those that stand
	Bool isFree( const Object *obj, Player *p )
	{
		const AIUpdateInterface *ai = obj->getAIUpdateInterface();
		if (!ai || !obj->isMobile() || obj->isContained() || obj->isEffectivelyDead() || !obj->isKindOf(KINDOF_CAN_ATTACK) || UASight_flies(obj) || obj->isKindOf(KINDOF_AIRCRAFT)
			|| obj->isKindOf(KINDOF_DOZER) || obj->isKindOf(KINDOF_HARVESTER) || obj->isKindOf(KINDOF_MONEY_HACKER) || obj->isKindOf(KINDOF_FS_SUPERWEAPON)
			|| obj->testStatus(OBJECT_STATUS_IS_USING_ABILITY) || UAHitFrom_busy(obj->getID()) || UACover_busy(obj->getID()))
			return FALSE;
		return UAOtaman::leads(*p->uaGetAI()) ? !ai->isAttacking() : ai->isIdle();
	}

	Bool isWhole( const Object *obj )
	{
		const BodyModuleInterface *b = obj->getBodyModule();
		return b && b->getHealth() >= 0.45f * b->getMaxHealth();
	}

	Bool longArm( const Object *obj )
	{
		const Weapon *w = obj->getCurrentWeapon();
		return !w || w->getAttackRange(obj) >= LONG_ARM;
	}

	void send( Object *obj, Player *p, const Coord3D& to, Bool fight, UnsignedInt frames )
	{
		// «Отаман» gives new orders by himself, the units of the other bots go back where they stood
		const Answer a = { TheGameLogic->getFrame() + frames, *obj->getPosition(), !UAOtaman::leads(*p->uaGetAI()) };
		s_busy[obj->getID()] = a;
		if (fight)
			obj->getAIUpdateInterface()->aiAttackMoveToPosition(&to, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		else
			obj->getAIUpdateInterface()->aiMoveToPosition(&to, CMD_FROM_AI);
	}

	void answer( UAHitFrom& hit )
	{
		Player *p = ThePlayerList->getNthPlayer(hit.player);
		if (!isBot(p))
			return;
		std::vector<Object *> near_;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (obj->getControllingPlayer() == p && gap2(*obj->getPosition(), hit.at) < sqr(CALL) && isFree(obj, p) && isWhole(obj) && !longArm(obj))
				near_.push_back(obj);
		const ICoord2D& way = WAY[hit.sector];
		const Real far_ = clearWay(hit.at, way, LOOK_WAY);
		if ((Int)near_.size() >= LOOKERS_LEAST && far_ >= LOOK_LEAST)
		{
			// the nearest ones; equal distances keep the order of the list
			std::stable_sort(near_.begin(), near_.end(), [&]( const Object *a, const Object *b ) { return gap2(*a->getPosition(), hit.at) < gap2(*b->getPosition(), hit.at); });
			const ICoord2D aside = WAY[(hit.sector + SECTORS / 4) % SECTORS];
			for (Int i = 0; i < (Int)near_.size() && i < LOOKERS; ++i)
				send(near_[i], p, along(along(hit.at, way, far_), aside, (i % 2 ? 22.0f : -22.0f) * (Real)(i / 2 + 1)), TRUE, 8 * SECOND);
			if (UASelfTest_on())
				fprintf(stderr, "[UAHITFROM] frame %u player %d: %d go to look, direction %d, %.0f far\n", TheGameLogic->getFrame(), hit.player, min((Int)near_.size(), (Int)LOOKERS), hit.sector, far_);
			hit.answered = TheGameLogic->getFrame();
			return;
		}
		Object *victim = TheGameLogic->findObjectByID(hit.victim);
		if (!victim || victim->getControllingPlayer() != p || !isFree(victim, p))
			return;
		// away from there; if that is no way, to one of the sides
		static const Int TURN[] = { 8, 6, 10, 4, 12 };
		for (Int t : TURN)
		{
			const ICoord2D& back = WAY[(hit.sector + t) % SECTORS];
			const Real d = clearWay(*victim->getPosition(), back, BACK_WAY);
			if (d < 0.5f * BACK_WAY)
				continue;
			send(victim, p, along(*victim->getPosition(), back, d), FALSE, 6 * SECOND);
			if (UASelfTest_on())
				fprintf(stderr, "[UAHITFROM] frame %u player %d: %s draws back, shot from direction %d, %d near, %.0f far\n", TheGameLogic->getFrame(), hit.player, victim->getTemplate()->getName().str(), hit.sector, (Int)near_.size(), far_);
			hit.answered = TheGameLogic->getFrame();
			return;
		}
	}
}

const ICoord2D& UAHitFrom_way( Int sector ) { return WAY[sector & (SECTORS - 1)]; }

Bool UAHitFrom_busy( ObjectID unit )
{
	const auto it = s_busy.find(unit);
	return it != s_busy.end() && it->second.until > TheGameLogic->getFrame();
}

void UAHitFrom_hit( const Object *victim, const Object *damager, const DamageInfoInput& in )
{
	if (!damager || !victim || !isShot(in.m_damageType) || damager->getRelationship(victim) != ENEMIES)
		return;
	const Player *p = victim->getControllingPlayer();
	if (!p || UAHud_side(p) == 0 || UASight_flies(damager) || damager->isKindOf(KINDOF_AIRCRAFT) || damager->isKindOf(KINDOF_FS_SUPERWEAPON)
		|| !(victim->isKindOf(KINDOF_INFANTRY) || victim->isKindOf(KINDOF_VEHICLE) || victim->isKindOf(KINDOF_STRUCTURE)))
		return;
	while (damager->getContainedBy())			// a man in a house: the house is what one sees
		damager = damager->getContainedBy();
	const Coord3D at = *victim->getPosition(), from = *damager->getPosition();
	if (gap2(at, from) < sqr(NOT_NEAR))
		return;
	const Bool hides = damager->testStatus(OBJECT_STATUS_STEALTHED) && !damager->testStatus(OBJECT_STATUS_DETECTED);
	if (!hides && damager->getShroudedStatus(p->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR)
		return;
	const Int sector = sectorOf(at, from), player = p->getPlayerIndex();
	const UnsignedInt now = TheGameLogic->getFrame();
	for (UAHitFrom& h : s_hits)
		if (h.player == player && h.sector == sector && (h.victim == victim->getID() || gap2(h.at, at) < sqr(SAME_PLACE)))
		{
			h.frame = now;
			if (h.victim == victim->getID())
				h.at = at;
			return;
		}
	if (s_hits.size() >= MOST)
		s_hits.erase(s_hits.begin());
	const UAHitFrom h = { victim->getID(), at, player, sector, now, 0 };
	s_hits.push_back(h);
}

void UAHitFrom_logicUpdate()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < s_lastFrame || now < 3)
	{
		s_hits.clear();
		s_busy.clear();
	}
	s_lastFrame = now;
	if (now % 10 != 7 || (s_hits.empty() && s_busy.empty()))
		return;
	for (size_t i = 0; i < s_hits.size(); )
	{
		UAHitFrom& h = s_hits[i];
		if (h.answered && now - h.answered > AGAIN)
			h.answered = 0;			// still under fire from there: once more
		if (now - h.frame > KEEP && !h.answered)
			s_hits.erase(s_hits.begin() + i);
		else
			++i;
	}
	for (auto it = s_busy.begin(); it != s_busy.end(); )
	{
		if (it->second.until > now)
		{
			++it;
			continue;
		}
		Object *obj = TheGameLogic->findObjectByID(it->first);
		AIUpdateInterface *ai = obj && !obj->isEffectivelyDead() ? obj->getAIUpdateInterface() : nullptr;
		if (it->second.goesHome && ai && !ai->isAttacking())
			ai->aiMoveToPosition(&it->second.home, CMD_FROM_AI);
		it = s_busy.erase(it);
	}
	for (UAHitFrom& h : s_hits)
		if (!h.answered)
			answer(h);
}

//-------------------------------------------------------------------------------------------------
// from here on only the picture
const std::vector<UAHitFrom>& UAHitFrom_known() { return s_hits; }

Real UAHitFrom_strength( const UAHitFrom& hit )
{
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!me || hit.player != me->getPlayerIndex())
		return 0.0f;
	const UnsignedInt age = TheGameLogic->getFrame() - hit.frame;
	return age >= KEEP ? 0.0f : min(1.0f, (Real)(KEEP - age) / (1.2f * SECOND));
}

void UAHitFrom_lines( std::vector<UABorderLine>& lines )
{
	enum { ARC = 13 };
	for (const UAHitFrom& h : s_hits)
	{
		const Real strong = UAHitFrom_strength(h);
		if (strong <= 0.0f)
			continue;
		// it goes along with the unit
		const Object *victim = TheGameLogic->findObjectByID(h.victim);
		const Coord3D mid = victim && !victim->isEffectivelyDead() ? *victim->getPosition() : h.at;
		const Real body = victim ? min(90.0f, victim->getGeometryInfo().getBoundingCircleRadius()) : 12.0f, reach = body + 24.0f;
		const Real a = 2.0f * PI * h.sector / SECTORS;
		const auto point = []( Real x, Real y ) { const UABorderLine::Point p = { x, y, UARange_ground(x, y) }; return p; };
		UABorderLine arc;
		arc.closed = false;
		arc.colour = UABorderLine::SHUT;
		arc.strong = 1.3f * strong;
		for (Int i = 0; i < ARC; ++i)
		{
			const Real b = a + (i - (ARC - 1) / 2) * (1.15f / ARC), c = cosf(b), s = sinf(b);
			arc.at.push_back(point(mid.x + c * reach, mid.y + s * reach));
			arc.inner.push_back(point(mid.x + c * (reach - 20.0f), mid.y + s * (reach - 20.0f)));
		}
		lines.push_back(arc);
		// two arrow heads outside run towards the shooter
		const Real run = (Real)(timeGetTime() % 900) / 900.0f, c = cosf(a), s = sinf(a);
		for (Int k = 0; k < 2; ++k)
		{
			UABorderLine head;
			head.closed = false;
			head.colour = UABorderLine::SHUT;
			head.strong = strong * (1.0f - 0.65f * fabsf(run - 0.25f - 0.5f * k) * 2.0f);
			const Real tip = reach + 22.0f + 14.0f * k, wing = 14.0f;
			head.at.push_back(point(mid.x + c * (tip - wing) - s * wing, mid.y + s * (tip - wing) + c * wing));
			head.at.push_back(point(mid.x + c * tip, mid.y + s * tip));
			head.at.push_back(point(mid.x + c * (tip - wing) + s * wing, mid.y + s * (tip - wing) - c * wing));
			lines.push_back(head);
		}
	}
}
