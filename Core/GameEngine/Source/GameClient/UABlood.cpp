// UA build: marks of blood on the ground, see UABlood.h; drawn by UABloodDraw.cpp.
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include <map>

#include "Common/OptionPreferences.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/ClientRandomValue.h"
#include "GameClient/UABlood.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UABlast.h"
#include "GameLogic/UAMud.h"
#include "GameLogic/UARescue.h"
#include "GameLogic/UAMenSize.h"
#include "WWMath/wwmath.h"

static const Int SECOND = LOGICFRAMES_PER_SECOND;
static const size_t MOST = 700;											///< the oldest go first
static const Int STAYS = 75 * SECOND, GOES = 25 * SECOND;
static const Int TRAIL_PALES = 60 * SECOND;						///< thin blood dries: a trail loses its strength all the time
static const Real TRAIL_COMES = 40.0f, UNDER = 5.5f * UAMEN_SIZE;				///< it soaks through while he still lies over it: from his feet to the wound
static const Real ON_ROAD = 0.85f;
static std::deque<UABloodMark> s_marks;
static Bool s_shown = TRUE;

/// only where this player sees it happen, and only on dry ground
static Bool seen( const Object *man )
{
	static UnsignedInt s_last = 0;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame < s_last)
		s_marks.clear();																// a new match
	s_last = frame;
	if (!s_shown || !man->isKindOf(KINDOF_INFANTRY) || man->isKindOf(KINDOF_DRONE) || man->isContained() || man->getLayer() != LAYER_GROUND || !ThePlayerList->getLocalPlayer())
		return FALSE;
	const Coord3D *at = man->getPosition();
	return man->getShroudedStatus(ThePlayerList->getLocalPlayer()->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR && !TheTerrainLogic->isUnderwater(at->x, at->y);
}

static void lay( const Coord3D& at, Real c, Real s, Real along, Real across, UABloodKind kind, Int picture, Real most, Real comes = 0.0f )
{
	UABloodMark m;
	m.kind = kind;
	m.picture = picture;
	m.comes = comes;
	m.most = UAMud_soft(at.x, at.y) ? most : most * (kind == UABLOOD_TRAIL ? ON_ROAD : 0.8f);
	m.born = TheGameLogic->getFrame();
	for (Int j = 0; j < UABLOOD_GRID; ++j)
		for (Int i = 0; i < UABLOOD_GRID; ++i)
		{
			const Real u = ((Real)i / (UABLOOD_GRID - 1) - 0.5f) * across, v = ((Real)j / (UABLOOD_GRID - 1) - 0.5f) * along;
			const Int k = j * UABLOOD_GRID + i;
			m.x[k] = at.x + v * c - u * s;
			m.y[k] = at.y + v * s + u * c;
			m.z[k] = TheTerrainLogic->getGroundHeight(m.x[k], m.y[k]);
		}
	while (s_marks.size() >= MOST)
		s_marks.pop_front();
	s_marks.push_back(m);
}

void UABlood_add( const Object *man, UABloodKind kind, Real size )
{
	if (!seen(man))
		return;
	Coord3D at = *man->getPosition();
	const Real turn = GameClientRandomValueReal(-PI, PI), full = (kind == UABLOOD_POOL ? 7.0f : 8.5f) * UAMEN_SIZE * size * GameClientRandomValueReal(0.8f, 1.15f);
	if (kind != UABLOOD_POOL)
	{
		at.x += GameClientRandomValueReal(-2.0f, 2.0f);
		at.y += GameClientRandomValueReal(-2.0f, 2.0f);
	}
	lay(at, WWMath::Cos(turn), WWMath::Sin(turn), full, full * GameClientRandomValueReal(0.75f, 1.0f), kind, kind, 1.0f);
}

void UABlood_trail( const Object *man, const Coord3D& from, const Coord3D& to, Real share )
{
	const Real dx = to.x - from.x, dy = to.y - from.y, d = WWMath::Sqrt(dx * dx + dy * dy);
	if (d < 0.5f || !seen(man))
		return;
	// torn smears of different length and width, now and then none: cloth and earth take most of it
	static Int s_picture = 0;
	const Bool runs = share < 0.0f;											// on his feet: less, and not so wide
	share = fabs(share);
	{
		const Real part = GameClientRandomValueReal(0.0f, 1.0f), aside = GameClientRandomValueReal(-1.0f, 1.0f), turn = GameClientRandomValueReal(-0.22f, 0.22f);
		const Real c = WWMath::Cos(turn), s = WWMath::Sin(turn), wx = dx / d, wy = dy / d, forth = GameClientRandomValue(0, 1) ? 1.0f : -1.0f;
		Coord3D at;
		at.set(from.x + dx * part + wx * (runs ? 0.0f : UNDER) - wy * aside, from.y + dy * part + wy * (runs ? 0.0f : UNDER) + wx * aside, 0.0f);
		s_picture = (s_picture + GameClientRandomValue(1, UABLOOD_TRAILS - 1)) % UABLOOD_TRAILS;
		lay(at, (wx * c - wy * s) * forth, (wy * c + wx * s) * forth, GameClientRandomValueReal(7.0f, 12.0f), runs ? GameClientRandomValueReal(5.0f, 7.5f) : GameClientRandomValueReal(7.0f, 10.0f), UABLOOD_TRAIL,
			UABLOOD_TRAIL + s_picture, share * GameClientRandomValueReal(0.7f, 1.0f), runs ? 12.0f : TRAIL_COMES);
	}
}

void UABlood_walk()
{
	static const Real LITTLE = 0.25f, EVERY = 3.0f;			// share of his health; units of his way
	static std::map<ObjectID, Coord3D> s_from;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame % 5 != 0 || !s_shown)
		return;
	if (frame < 10)
		s_from.clear();
	std::map<ObjectID, Coord3D> now;
	for (const Object *man = TheGameLogic->getFirstObject(); man; man = man->getNextObject())
	{
		if (!man->isKindOf(KINDOF_INFANTRY) || man->isEffectivelyDead())
			continue;
		const BodyModuleInterface *body = man->getBodyModule();
		if (!body || body->getHealth() > LITTLE * body->getMaxHealth() || UARescue_lies(man->getID()) || UABlast_flies(man->getID()))
			continue;
		const Coord3D here = *man->getPosition();
		const auto it = s_from.find(man->getID());
		const Real way = it == s_from.end() ? 0.0f : sqr(here.x - it->second.x) + sqr(here.y - it->second.y);
		if (it != s_from.end() && way < sqr(EVERY))
		{
			now[man->getID()] = it->second;
			continue;
		}
		if (way > 0.0f && way < sqr(40.0f))
		{
			UABlood_trail(man, it->second, here, -1.0f);
			if (GameClientRandomValue(0, 2) == 0)
				UABlood_add(man, UABLOOD_DROPS, 1.2f);
		}
		now[man->getID()] = here;
	}
	s_from.swap(now);
}

const std::deque<UABloodMark>& UABlood_marks() { return s_marks; }

static Real softly( Real x ) { x = min(1.0f, max(0.0f, x)); return x * x * (3.0f - 2.0f * x); }

Real UABlood_strength( const UABloodMark& mark, Real frame )
{
	const Real age = frame - (Real)mark.born;
	if (age < 0.0f || age > STAYS + GOES)
		return 0.0f;
	if (mark.kind == UABLOOD_TRAIL)
		return mark.most * softly(age / mark.comes) * max(0.0f, 1.0f - age / TRAIL_PALES);
	const Real comes = mark.kind == UABLOOD_POOL ? 3.0f * SECOND : 14.0f;		// a pool grows
	return mark.most * softly(age / comes) * min(1.0f, (STAYS + GOES - age) / GOES);
}

Bool UABlood_on() { return s_shown; }

void UABlood_load( const OptionPreferences &pref )
{
	const OptionPreferences::const_iterator it = pref.find("UABlood");
	s_shown = it == pref.end() || it->second.compareNoCase("no") != 0;
}

void UABlood_set( Bool on )
{
	s_shown = on;
	if (!on)
		s_marks.clear();
}
