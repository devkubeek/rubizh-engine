// UA build: see UAPlaces.h. Display only: nothing here may roll dice of the match or change an object.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GameUtility.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UAPlaces.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/UACoalition.h"

#include <map>
#include <vector>

namespace
{
	enum { NOBODY = -1, FRESH = 3, AGAIN = 20 * 30 };		// frames: a capture without news is over; a second warning about the same place

	struct Known
	{
		ObjectID id;
		Int kind;
		Coord3D at;
		Real angle, reach;
		Int owner[MAX_PLAYER_COUNT];		///< index of the owner as each player knows it
	};
	struct Work
	{
		Int taker;								///< index of the player
		UnsignedInt left, total, frame, warned;
	};
	std::vector<Known> s_places;
	std::map<ObjectID, Work> s_work;
	UnsignedInt s_frame = 0;

	std::vector<UAPlace> s_shown;
	std::vector<UACapture> s_captures;

	Player *playerOf( Int index ) { return index == NOBODY ? nullptr : ThePlayerList->getNthPlayer(index); }

	/// index of a player with a side, else nobody: the houses of the map belong to a player of the map
	Int indexOf( const Player *p ) { return p && UAHud_side(p) != 0 ? p->getPlayerIndex() : NOBODY; }

	const Player *viewer() { return rts::getObservedOrLocalPlayer(); }
	Bool seesAll( const Player *p ) { return !p || !p->isPlayerActive() || UAHud_side(p) == 0; }
	Bool sees( Int player, const Coord3D& at ) { return ThePartitionManager->getShroudStatusForPlayer(player, &at) == CELLSHROUD_CLEAR; }
	Bool isPublic( Int kind ) { return kind == UAPLACE_RADAR || kind == UAPLACE_GUN || kind == UAPLACE_SHOP; }	///< the scripts of the map say it to both sides

	Bool on() { return UAHud_fixedCamera() && TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() && ThePlayerList && ThePartitionManager; }

	Known *find( ObjectID id )
	{
		for (Known& p : s_places)
			if (p.id == id)
				return &p;
		return nullptr;
	}

	const Work *workOn( ObjectID id )
	{
		const std::map<ObjectID, Work>::const_iterator it = s_work.find(id);
		return it != s_work.end() && TheGameLogic->getFrame() <= it->second.frame + FRESH ? &it->second : nullptr;
	}

	Real doneOf( const Work& w ) { return w.total > 0 ? clamp(0.0f, 1.0f - (Real)w.left / w.total, 1.0f) : 0.0f; }

	/// may he know that this one is working there
	Bool tells( const Player *me, const Object *target, const Work& w )
	{
		if (seesAll(me))
			return TRUE;
		const Int mine = UAHud_side(me);
		return UAHud_side(playerOf(w.taker)) == mine || UAHud_side(target->getControllingPlayer()) == mine || sees(me->getPlayerIndex(), *target->getPosition());
	}

	void look()
	{
		for (const Object *o = TheGameLogic->getFirstObject(); o && s_places.size() < UAPLACES_MOST; o = o->getNextObject())
		{
			const Int kind = UAPlaces_kind(o);
			if (kind == UAPLACE_NONE || o->isEffectivelyDead() || find(o->getID()))
				continue;
			Known p;
			p.id = o->getID();
			p.kind = kind;
			p.at = *o->getPosition();
			p.angle = o->getOrientation();
			p.reach = o->getGeometryInfo().getMajorRadius();
			for (Int& owner : p.owner)
				owner = NOBODY;
			s_places.push_back(p);
		}
	}

	/// "your oil derrick" is what a click tells; here it is the object of a sentence
	const wchar_t *objectOf( Int kind )
	{
		switch (kind)
		{
			case UAPLACE_OIL:		return UA_T(L"\u043d\u0430\u0444\u0442\u043e\u0432\u0443 \u0432\u0438\u0448\u043a\u0443", L"oil derrick");
			case UAPLACE_RADAR:	return UA_T(L"\u0441\u0442\u0430\u0440\u0438\u0439 \u0440\u0430\u0434\u0430\u0440", L"old radar");
			case UAPLACE_GUN:		return UA_T(L"\u0441\u0442\u0430\u0440\u0443 \u0433\u0430\u0440\u043c\u0430\u0442\u0443", L"old gun");
			case UAPLACE_SHOP:	return UA_T(L"\u043c\u0430\u0439\u0441\u0442\u0435\u0440\u043d\u044e", L"workshop");
			default:						return UA_T(L"\u0431\u0443\u0434\u0456\u0432\u043b\u044e", L"building");
		}
	}
}

Int UAPlaces_kind( const Object *obj )
{
	if (!obj || !obj->isKindOf(KINDOF_STRUCTURE) || !obj->isKindOf(KINDOF_CAPTURABLE))
		return UAPLACE_NONE;
	const AsciiString& name = obj->getTemplate()->getName();
	return name == "UA_TwDerrick" ? UAPLACE_OIL : name == "UA_CornerRadar" ? UAPLACE_RADAR : name == "UA_CornerPost" ? UAPLACE_GUN : name == "UA_FordShop" ? UAPLACE_SHOP
		: obj->isKindOf(KINDOF_TECH_BUILDING) ? UAPLACE_OTHER : UAPLACE_NONE;
}

Bool UAPlaces_warns( const Object *obj ) { return on() && UAPlaces_kind(obj) != UAPLACE_NONE; }

void UAPlaces_logicUpdate()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (now < s_frame || !on())				// another match
	{
		s_places.clear();
		s_work.clear();
	}
	s_frame = now;
	if (!on())
		return;
	if (now % LOGICFRAMES_PER_SECOND == 0 || s_places.empty())
		look();
	if (now % 5 != 0)
		return;
	for (Known& p : s_places)
	{
		const Object *o = TheGameLogic->findObjectByID(p.id);
		if (!o)
			continue;
		const Int owner = indexOf(o->getControllingPlayer());
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			if (p.owner[i] != owner && (isPublic(p.kind) || sees(i, p.at)))
				p.owner[i] = owner;
	}
}

void UAPlaces_capturing( const Object *target, const Object *man, UnsignedInt left, UnsignedInt total )
{
	const Player *taker = man ? man->getControllingPlayer() : nullptr;
	if (!target || !taker || !on())
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	const std::pair<std::map<ObjectID, Work>::iterator, bool> found = s_work.insert(std::make_pair(target->getID(), Work()));
	Work& w = found.first->second;
	const Bool begins = found.second || now > w.frame + FRESH || w.taker != taker->getPlayerIndex();
	if (found.second)
		w.warned = 0;
	// several men at once: the one who is nearest to the end counts
	if (!begins && w.frame == now && w.left <= left)
		return;
	w.taker = taker->getPlayerIndex();
	w.left = left;
	w.total = total;
	w.frame = now;

	const Int kind = UAPlaces_kind(target);
	const Player *me = viewer(), *owner = target->getControllingPlayer();
	if (!begins || kind == UAPLACE_NONE || seesAll(me) || UAHud_side(owner) != UAHud_side(me) || UAHud_side(taker) == UAHud_side(me) || (w.warned && now < w.warned + AGAIN))
		return;
	w.warned = now;
	UnicodeString t;
	if (owner == me)
		t.format(UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u0437\u0430\u0445\u043e\u043f\u043b\u044e\u0454 %ls", L"The enemy is capturing your %ls"), objectOf(kind));
	else
		t.format(UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u0437\u0430\u0445\u043e\u043f\u043b\u044e\u0454 %ls, \u0432\u043b\u0430\u0441\u043d\u0438\u043a: %ls", L"The enemy is capturing the %ls of %ls"), objectOf(kind), UACoalition_name(owner).str());
	UAFeed_say(UAFEED_BAD, owner == me, t);
}

void UAPlaces_captured( const Object *obj, const Player *from, const Player *to )
{
	if (!obj || !on())
		return;
	s_work.erase(obj->getID());
	const Int kind = UAPlaces_kind(obj), was = UAHud_side(from), is = UAHud_side(to);
	Known *p = find(obj->getID());
	if (p)
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			const Int side = UAHud_side(ThePlayerList->getNthPlayer(i));
			if (side != 0 && (side == was || side == is))
				p->owner[i] = indexOf(to);
		}
	// what the map says to everybody is not said twice
	const Player *me = viewer();
	if (kind == UAPLACE_NONE || isPublic(kind) || is == 0 || from == to || !me)
		return;
	const Int mine = UAHud_side(me);
	const Bool all = seesAll(me);
	if (!all && mine != was && mine != is && !sees(me->getPlayerIndex(), *obj->getPosition()))
		return;
	UnicodeString t;
	const UnicodeString who = UACoalition_name(to);
	if (to == me)
		t.format(UA_T(L"\u0412\u0438 \u0437\u0430\u0445\u043e\u043f\u0438\u043b\u0438 %ls", L"You captured the %ls"), objectOf(kind));
	else if (from == me)
		t.format(UA_T(L"\u0412\u0442\u0440\u0430\u0447\u0435\u043d\u043e %ls, \u0442\u0435\u043f\u0435\u0440 \u0442\u0430\u043c %ls", L"You lost the %ls to %ls"), objectOf(kind), who.str());
	else
		t.format(UA_T(L"\u0417\u0430\u0445\u043e\u043f\u043b\u0435\u043d\u043e %ls: %ls", L"The %ls was captured: %ls"), objectOf(kind), who.str());
	UAFeed_say(all ? UAFEED_NOTE : mine == is ? UAFEED_GOOD : UAFEED_BAD, from == me || to == me, t);
}

const Player *UAPlaces_owner( const Object *place )
{
	const Player *me = viewer();
	const Known *p = place ? find(place->getID()) : nullptr;
	if (!p || seesAll(me))
		return place ? playerOf(indexOf(place->getControllingPlayer())) : nullptr;
	return playerOf(p->owner[me->getPlayerIndex()]);
}

const Object *UAPlaces_inFog( const Coord3D& ground )
{
	const Player *me = viewer();
	if (!on() || !me)
		return nullptr;
	for (const Known& p : s_places)
	{
		// a tall one covers the ground behind it, and the camera never turns
		const Real dx = ground.x - p.at.x, up = ground.y - p.at.y, dy = up - clamp(0.0f, up, 1.3f * p.reach), far2 = (p.reach + 6.0f) * (p.reach + 6.0f);
		if (dx * dx + dy * dy <= far2 && ThePartitionManager->getShroudStatusForPlayer(me->getPlayerIndex(), &p.at) == CELLSHROUD_FOGGED)
			return TheGameLogic->findObjectByID(p.id);
	}
	return nullptr;
}

Int UAPlaces_all( const UAPlace **out )
{
	s_shown.clear();
	const Player *me = viewer();
	if (on() && me)
		for (const Known& p : s_places)
		{
			const Object *o = TheGameLogic->findObjectByID(p.id);
			UAPlace s;
			s.id = p.id;
			s.kind = p.kind;
			s.at = p.at;
			s.angle = p.angle;
			s.reach = p.reach;
			s.owner = o ? UAPlaces_owner(o) : nullptr;
			s.holder = UAHud_side(s.owner);
			s.own = s.owner == me && !seesAll(me);
			const Work *w = o ? workOn(p.id) : nullptr;
			const Bool told = w && tells(me, o, *w);
			s.taker = told ? UAHud_side(playerOf(w->taker)) : 0;
			s.done = told ? doneOf(*w) : 0.0f;
			s_shown.push_back(s);
		}
	*out = s_shown.empty() ? nullptr : &s_shown[0];
	return (Int)s_shown.size();
}

Int UAPlaces_captures( const UACapture **out )
{
	s_captures.clear();
	const Player *me = viewer();
	if (on() && me)
		for (std::map<ObjectID, Work>::const_iterator it = s_work.begin(); it != s_work.end(); ++it)
		{
			const Work *w = workOn(it->first);
			const Object *o = w ? TheGameLogic->findObjectByID(it->first) : nullptr;
			if (!o || !tells(me, o, *w))
				continue;
			UACapture c;
			c.at = *o->getPosition();
			c.holder = UAHud_side(o->getControllingPlayer());
			c.taker = UAHud_side(playerOf(w->taker));
			c.left = (Int)((w->left + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND);
			c.done = doneOf(*w);
			s_captures.push_back(c);
		}
	*out = s_captures.empty() ? nullptr : &s_captures[0];
	return (Int)s_captures.size();
}

UnicodeString UAPlaces_words( const UACapture& c )
{
	const Player *me = viewer();
	if (seesAll(me))
		return UnicodeString(c.taker == 1 ? UA_T(L"\u0417\u0430\u0445\u0456\u0434 \u0437\u0430\u0445\u043e\u043f\u043b\u044e\u0454", L"The West captures it") : UA_T(L"\u0421\u0445\u0456\u0434 \u0437\u0430\u0445\u043e\u043f\u043b\u044e\u0454", L"The East captures it"));
	const Int mine = UAHud_side(me);
	return UnicodeString(c.taker == mine ? UA_T(L"\u0417\u0430\u0445\u043e\u043f\u043b\u044e\u0454\u043c\u043e", L"Capturing") : c.holder == mine ? UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u0437\u0430\u0445\u043e\u043f\u043b\u044e\u0454 \u043d\u0430\u0448\u0435", L"The enemy is taking ours") : UA_T(L"\u0412\u043e\u0440\u043e\u0433 \u0437\u0430\u0445\u043e\u043f\u043b\u044e\u0454", L"The enemy is capturing it"));
}

void UAPlaces_dump()
{
	const UAPlace *all = nullptr;
	const Int n = UAPlaces_all(&all);
	for (Int i = 0; i < n; ++i)
	{
		const Object *o = TheGameLogic->findObjectByID(all[i].id);
		fprintf(stderr, "[PLACES] %u %s kind %d at %.0f %.0f reach %.0f: known side %d%s, true side %d, taken by %d, %.0f percent\n", TheGameLogic->getFrame(), o ? o->getTemplate()->getName().str() : "gone",
			all[i].kind, all[i].at.x, all[i].at.y, all[i].reach, all[i].holder, all[i].own ? " (his own)" : "", o ? UAHud_sideOfObject(o) : 0, all[i].taker, all[i].done * 100.0f);
	}
	fflush(stderr);
}
