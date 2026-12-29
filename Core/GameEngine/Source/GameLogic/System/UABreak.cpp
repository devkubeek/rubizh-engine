// UA build, Rubizh map: fences and hay fly apart from explosions, see UABreak.h.
// Game logic: runs the same way on every computer, no random numbers.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/MapObject.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/TerrainVisual.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UAShots.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UABreak.h"
#include "GameLogic/UACover.h"
#include "WWMath/wwmath.h"

#include <algorithm>

namespace
{
	const Real FENCE_HOLDS = 45.0f, BALES_HOLD = 260.0f, STACK_HOLDS = 180.0f;		///< damage of explosions: a fence one shell beside it, hay some of them
	const Real LEAST_RADIUS = 5.0f, LEAST_DAMAGE = 20.0f;		///< a smaller charge shakes only the leaves
	const Real WIDER = 4.0f;									///< the radius of the rules is where men are hurt, a shell of a tank has 5; planks fly from farther
	const Real AT_THE_RIM = 0.25f;							///< share of the damage at the edge of the radius
	const Real HALF = 20.0f, THICK = 1.0f, TALL = 7.0f;		///< of a fence, it stands along its y axis
	const Int LOOK_FOR = 900;									///< frames in which the hay is looked for, it is put there at the start
	const char *const FENCES[] = { "UA_TwFence", "UA_TwFenceB", "UA_TwFenceG" };

	struct Fence
	{
		Int kind;
		Coord3D at;
		Real angle, c, s;
		Real hurt[2];														///< 0: the half at +y, 1: at -y
		Bool gone[2];
		ObjectID ruin;
	};
	struct Hay { ObjectID id; Bool bales; Real hurt; };
	struct Burst { Coord3D at; Real radius, damage; };
	std::vector<Fence> s_fences;
	std::vector<Hay> s_hay;
	std::vector<Burst> s_bursts;							///< since the last look
	Bool s_on = FALSE;
	Int s_broken = 0;

	const ThingTemplate *ruinOf( Int kind, const char *tail )
	{
		AsciiString name;
		name.format("UA_Ruin%d%s", kind, tail);
		return TheThingFactory->findTemplate(name, FALSE);
	}

	ObjectID leave( const ThingTemplate *kind, const Coord3D& at, Real angle )
	{
		Object *obj = kind ? TheThingFactory->newObject(kind, ThePlayerList->getNeutralPlayer()->getDefaultTeam()) : nullptr;
		if (!obj)
			return INVALID_ID;
		Coord3D place = at;
		place.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
		obj->setPosition(&place);
		obj->setOrientation(angle);
		return obj->getID();
	}

	/// how much of an explosion comes to a box; x, y: from its middle, in its axes
	Real share( Real x, Real y, Real halfX, Real halfY, Real radius )
	{
		const Real dx = max(0.0f, fabsf(x) - halfX), dy = max(0.0f, fabsf(y) - halfY), d = WWMath::Sqrtf(dx * dx + dy * dy);
		return d >= radius ? 0.0f : 1.0f - (1.0f - AT_THE_RIM) * d / radius;
	}

	/// the picture and the cover of a fence follow its halves
	void strip( const Fence& f )
	{
		Coord3D at = f.at;
		if (TheTerrainVisual)
			TheTerrainVisual->uaRemoveProp(&at, FENCES[f.kind]);
		UACover_broken(f.at, f.gone[0] && f.gone[1] ? 0 : f.gone[0] ? 1 : -1);
	}

	void hitFence( Fence& f, const Burst& b )
	{
		const Real dx = b.at.x - f.at.x, dy = b.at.y - f.at.y;
		if (dx * dx + dy * dy > sqr(b.radius + HALF + 2.0f) || (f.gone[0] && f.gone[1]))
			return;
		const Real x = f.c * dx + f.s * dy, y = f.c * dy - f.s * dx;
		Bool breaks[2] = { FALSE, FALSE };
		for (Int i = 0; i < 2; ++i)
		{
			if (f.gone[i])
				continue;
			f.hurt[i] += b.damage * share(x, y - (i ? -0.5f : 0.5f) * HALF, THICK, 0.5f * HALF, b.radius);
			breaks[i] = f.hurt[i] >= FENCE_HOLDS;
		}
		if (!breaks[0] && !breaks[1])
			return;
		const Bool was = f.gone[0] || f.gone[1];
		const ThingTemplate *kind = ruinOf(f.kind + 1, (f.gone[0] || breaks[0]) && (f.gone[1] || breaks[1]) ? "X" : f.gone[0] || breaks[0] ? "L" : "R");
		if (!kind)
			return;
		if (was)
		{
			Object *old = TheGameLogic->findObjectByID(f.ruin);
			if (old)
				TheGameLogic->destroyObject(old);
		}
		for (Int i = 0; i < 2; ++i)
			if (breaks[i])
			{
				f.gone[i] = TRUE;
				++s_broken;
				if (g_uaShots.burst)
				{
					const Real k = (i ? -0.5f : 0.5f) * HALF;
					Coord3D at;
					at.set(f.at.x - f.s * k, f.at.y + f.c * k, 0.0f);
					at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
					g_uaShots.burst(FALSE, &at, f.angle, 0.4f, 0.5f * HALF, TALL, &b.at);
				}
			}
		strip(f);
		f.ruin = leave(kind, f.at, f.angle);
		if (UASelfTest_on())
			fprintf(stderr, "[BREAK] frame %u fence %.0f %.0f, halves %d %d\n", TheGameLogic->getFrame(), f.at.x, f.at.y, f.gone[0], f.gone[1]);
	}

	/// TRUE = it is gone
	Bool hitHay( Hay& h, const Burst& b )
	{
		Object *obj = TheGameLogic->findObjectByID(h.id);
		if (!obj || obj->isDestroyed())
			return TRUE;
		const Coord3D at = *obj->getPosition();
		const Real dx = b.at.x - at.x, dy = b.at.y - at.y, angle = obj->getOrientation();
		const GeometryInfo& g = obj->getGeometryInfo();
		const Real c = WWMath::Cosf(angle), s = WWMath::Sinf(angle);
		h.hurt += b.damage * share(c * dx + s * dy, c * dy - s * dx, g.getMajorRadius(), g.getMinorRadius(), b.radius);
		if (h.hurt < (h.bales ? BALES_HOLD : STACK_HOLDS))
			return FALSE;
		const ThingTemplate *kind = ruinOf(h.bales ? 7 : 8, "");
		if (!kind)
			return FALSE;
		if (g_uaShots.burst)
			g_uaShots.burst(TRUE, &at, angle, g.getMajorRadius(), g.getMinorRadius(), g.getMaxHeightAbovePosition(), &b.at);
		TheAI->pathfinder()->removeObjectFromPathfindMap(obj);
		TheGameLogic->destroyObject(obj);
		leave(kind, at, angle);
		++s_broken;
		if (UASelfTest_on())
			fprintf(stderr, "[BREAK] frame %u hay %.0f %.0f\n", TheGameLogic->getFrame(), at.x, at.y);
		return TRUE;
	}

	/// the fences of the map file, and which of them a saved game left broken
	void begin()
	{
		s_fences.clear();
		s_hay.clear();
		s_bursts.clear();
		s_broken = 0;
		for (MapObject *o = MapObject::getFirstMapObject(); o; o = o->getNext())
			for (Int i = 0; i < 3; ++i)
				if (o->getThingTemplate() && o->getThingTemplate()->getName() == FENCES[i])
				{
					Fence f;
					f.kind = i;
					f.at = *o->getLocation();
					f.angle = o->getAngle();
					f.c = WWMath::Cosf(f.angle);
					f.s = WWMath::Sinf(f.angle);
					f.hurt[0] = f.hurt[1] = 0.0f;
					f.gone[0] = f.gone[1] = FALSE;
					f.ruin = INVALID_ID;
					s_fences.push_back(f);
				}
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			const char *name = obj->getTemplate()->getName().str();
			if (strncmp(name, "UA_Ruin", 7) || name[7] < '1' || name[7] > '3' || obj->isDestroyed())
				continue;
			for (Fence& f : s_fences)
				if (f.kind == name[7] - '1' && fabsf(f.at.x - obj->getPosition()->x) < 1.0f && fabsf(f.at.y - obj->getPosition()->y) < 1.0f)
				{
					f.gone[0] = name[8] != 'R';
					f.gone[1] = name[8] != 'L';
					f.ruin = obj->getID();
					strip(f);
					break;
				}
		}
	}

	void findHay()
	{
		for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			const char *name = obj->getTemplate()->getName().str();
			if ((!strcmp(name, "UA_Lane7") || !strcmp(name, "UA_Lane8")) && !obj->isDestroyed()
					&& std::none_of(s_hay.begin(), s_hay.end(), [&]( const Hay& h ) { return h.id == obj->getID(); }))
				s_hay.push_back(Hay{ obj->getID(), name[7] == '7', 0.0f });
		}
	}
}

void UABreak_blast( const Coord3D *at, Real radius, Real damage, Int damageType )
{
	if (!UABREAK_ON || !s_on || !at || radius < LEAST_RADIUS || damage < LEAST_DAMAGE)
		return;
	switch (damageType)
	{
		case DAMAGE_EXPLOSION: case DAMAGE_ARMOR_PIERCING: case DAMAGE_INFANTRY_MISSILE: case DAMAGE_JET_MISSILES: case DAMAGE_STEALTHJET_MISSILES: case DAMAGE_AURORA_BOMB:
		case DAMAGE_LAND_MINE: break;
		default: return;
	}
	if (at->z - TheTerrainLogic->getGroundHeight(at->x, at->y) < radius + 10.0f)
		s_bursts.push_back(Burst{ *at, radius + WIDER, damage });
}

void UABreak_logicUpdate()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	static UnsignedInt s_last = 0, s_since = 0;
	if (frame != s_last + 1 || frame < 5)			// another match or a loaded one
	{
		s_on = FALSE;
		s_since = frame;
	}
	s_last = frame;
	if (!UABREAK_ON)
		return;
	if (!s_on)
	{
		if (frame < 5 || !TheScriptEngine || !TheScriptEngine->getCounter("RzA6Clock"))
			return;
		s_on = TRUE;
		begin();
	}
	if (frame % 30 == 0 && frame - s_since < (UnsignedInt)LOOK_FOR)
		findHay();
	if (s_bursts.empty())
		return;
	std::vector<Burst> bursts;
	bursts.swap(s_bursts);
	for (const Burst& b : bursts)
	{
		for (Fence& f : s_fences)
			hitFence(f, b);
		for (size_t i = 0; i < s_hay.size(); )
			if (hitHay(s_hay[i], b))
				s_hay.erase(s_hay.begin() + i);
			else
				++i;
	}
}

void UABreak_print()
{
	fprintf(stderr, "[BREAK] %d fences, %d hay, %d broken\n", (Int)s_fences.size(), (Int)s_hay.size(), s_broken);
	for (const Fence& f : s_fences)
		fprintf(stderr, "[BREAK] fence %.0f %.0f turned %.2f, hurt %.0f %.0f, gone %d %d\n", f.at.x, f.at.y, f.angle, f.hurt[0], f.hurt[1], f.gone[0], f.gone[1]);
}
