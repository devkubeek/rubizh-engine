// UA build, Rubizh map: groups on keys, with tiles (UAUnits.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/ActionManager.h"
#include "Common/OptionPreferences.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/Diplomacy.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/MetaEvent.h"
#include "GameClient/Mouse.h"
#include "GameClient/UABars.h"
#include "GameClient/UACamera.h"
#include "GameClient/UAGuide.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAHudLayout.h"
#include "GameClient/UALang.h"
#include "GameClient/UAPortrait.h"
#include "GameClient/UASettings.h"
#include "GameClient/UASound.h"
#include "GameClient/UAUnits.h"
#include "GameClient/UAWeather.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/Squad.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UATactics.h"

#include <algorithm>
#include <map>
#include <vector>

namespace
{
	enum { UNIT = 4, NUMBERS = UAGROUPS, SHOWN = 5 };	// tanks in a group that forms by itself; places; places that are always there
	const Real NEAR_HOME = 350.0f;						// world: a new tank fills up a unit that stands this close
	const Real HURT = 0.6f, DYING = 0.3f;

	const Color INK = GameMakeColor(239, 236, 226, 255), NOTE = GameMakeColor(185, 192, 171, 255), AMBER = GameMakeColor(242, 181, 58, 255);
	const Color DARK = GameMakeColor(23, 20, 10, 255), PLATE = GameMakeColor(10, 14, 8, 222), OVER = GameMakeColor(30, 38, 24, 236), EDGE = GameMakeColor(86, 98, 74, 255);
	const Color GOOD = GameMakeColor(159, 198, 92, 255), RED = GameMakeColor(240, 86, 63, 255), SHADE = GameMakeColor(0, 0, 0, 190), HOLE = GameMakeColor(20, 24, 15, 235);

	/// what a number stands for now: a unit that formed by itself, or the player's own group
	struct Unit
	{
		std::vector<ObjectID> men;
		UnsignedInt sentMs;							// the order for this list is on its way, until then the engine still has the old one
		Bool own;											// Ctrl + number: the engine keeps its list
		Real health;										// of the last look, to see that it is under fire
		UnsignedInt born, hitMs;
		Unit() : sentMs(0), own(FALSE), health(0.0f), born(0), hitMs(0) {}
	};
	Unit s_units[NUMBERS + 1];
	std::map<ObjectID, Int> s_numbers;
	std::vector<ObjectID> s_loose;						// tanks that wait for a fourth
	UnsignedInt s_lookMs = 0, s_frame = 0, s_pictures = 0;		// pictures drawn
	Bool s_auto = FALSE, s_loaded = FALSE;

	// what was drawn last, for the mouse
	enum HitKind { HIT_UNIT, HIT_NEW, HIT_JOIN, HIT_FREE, HIT_ALL, HIT_KIND, HIT_MAN, HIT_REPAIR, HIT_FACE, HIT_NOTHING };
	struct Hit { IRegion2D r; Int kind, value; };
	std::vector<Hit> s_hits, s_panelHits, s_places;
	Int s_left = 0, s_right = 0;							///< ends of the row in the middle, 0 = no row
	std::vector<std::pair<IRegion2D, UnsignedInt>> s_blocks;		// places of others that are no windows, and when they were drawn
	UnsignedInt s_hitsMs = 0, s_panelMs = 0;
	Hit s_down;
	Bool s_isDown = FALSE, s_isSecond = FALSE, s_rightDown = FALSE;
	ICoord2D s_downAt = { 0, 0 };
	Int s_carried = 0;									// the group whose tile hangs at the mouse
	IRegion2D s_carriedRect, s_row;
	Int s_lastNumber = 0;
	UnsignedInt s_lastMs = 0;

	// the portrait: pressed twice the camera rides to what is selected, held it stays with it
	const UnsignedInt FACE_HOLD = 300;					// ms: from here on a press is a hold
	const Real RIDE_TIME = 0.17f, RIDE_MOST = 1.5f;		// s: spring of the ride, there after about 0.4 s, however far it is; a place the camera may not reach ends it
	Bool s_onFace = FALSE, s_rides = FALSE;
	UnsignedInt s_faceMs = 0;
	Real s_rideTime = 0.0f;								// by the clock of the camera, or a slow picture would end it on the way
	ObjectID s_rideMan = INVALID_ID;					// the pack is counted round this one, so that the camera does not hop between two packs
	Coord2D s_rideSpeed = { 0.0f, 0.0f };

	enum { TEXTS = 110, TILE_TEXTS = 40, PER_TILE = 6, TEXT_ALL = 100, TEXT_DROP = 101 };
	DisplayString *s_texts[TEXTS] = {};

	Bool inside( const IRegion2D& r, const ICoord2D& p ) { return p.x >= r.lo.x && p.x < r.hi.x && p.y >= r.lo.y && p.y < r.hi.y; }
	Bool isUnder( const IRegion2D& r ) { return TheMouse && inside(r, TheMouse->getMouseStatus()->pos); }
	Int px( Real v ) { return max(1, (Int)(v * UAHud_barScale() + 0.5f)); }

	/// align: 0 = from the left edge, 1 = in the middle of x
	void write( Int slot, const UnicodeString& t, Real size, Int x, Int middleY, Color color, Int align, Bool heavy = FALSE )
	{
		if (slot >= TEXTS || !TheDisplayStringManager || !TheWindowManager)
			return;
		DisplayString *&d = s_texts[slot];
		if (!d)
			d = TheDisplayStringManager->newDisplayString();
		GameFont *font = TheWindowManager->winFindFont(heavy ? "UAOswald" : "UAInterBold", max(8, (Int)(0.75f * UAHud_letters(size) + 0.5f)), FALSE);
		if (font && d->getFont() != font)
			d->setFont(font);
		if (d->getText().compare(t) != 0)
			d->setText(t);
		Int w = 0, h = 0;
		d->getSize(&w, &h);
		d->draw(align ? x - w / 2 : x, middleY - h / 2, color, color == DARK ? 0 : SHADE);
	}

	Object *alive( ObjectID id )
	{
		Object *o = TheGameLogic->findObjectByID(id);
		return o && !o->isEffectivelyDead() ? o : nullptr;
	}

	Real healthOf( const Object *o )
	{
		const BodyModuleInterface *body = o->getBodyModule();
		return body && body->getMaxHealth() > 0.0f ? clamp(0.0f, body->getHealth() / body->getMaxHealth(), 1.0f) : 1.0f;
	}

	void gather( Object *obj, void *list )
	{
		if (obj && !obj->isEffectivelyDead() && obj->isSelectable() && !obj->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && UABars_troopOf(obj) == UATROOP_TANK)
			((std::vector<Object *> *)list)->push_back(obj);
	}

	Bool closeTo( const Unit& u, const Object *o )
	{
		for (size_t i = 0; i < u.men.size(); ++i)
			if (const Object *m = alive(u.men[i]))
			{
				const Real dx = m->getPosition()->x - o->getPosition()->x, dy = m->getPosition()->y - o->getPosition()->y;
				if (dx * dx + dy * dy < NEAR_HOME * NEAR_HOME)
					return TRUE;
			}
		return FALSE;
	}

	Int freeNumber()
	{
		for (Int n = 1; n <= NUMBERS; ++n)
			if (s_units[n].men.empty())
				return n;
		return 0;
	}

	/// five times a second: who died, which groups the player made, are there four new tanks
	void look( Player *me, UnsignedInt ms )
	{
		// the player's own groups come first; a unit that had this number moves to a free one
		Unit moved[NUMBERS + 1];
		Int movedCount = 0;
		std::map<ObjectID, Int> numbers;
		for (Int n = 1; n <= NUMBERS; ++n)
		{
			Squad *squad = me->getHotkeySquad(n);
			std::vector<ObjectID> men;
			if (squad)
			{
				const VecObjectPtr& all = squad->getAllObjects();		// also those who ride in a carrier or sit in a house now
				for (size_t i = 0; i < all.size(); ++i)
					if (all[i]->getControllingPlayer() == me && !all[i]->isEffectivelyDead())
						men.push_back(all[i]->getID());
			}
			Unit& u = s_units[n];
			if (u.sentMs)
			{
				std::vector<ObjectID> wanted;
				for (size_t i = 0; i < u.men.size(); ++i)
					if (const Object *o = alive(u.men[i]))
						if (o->getControllingPlayer() == me)
							wanted.push_back(u.men[i]);
				std::vector<ObjectID> a = wanted, b = men;
				std::sort(a.begin(), a.end());
				std::sort(b.begin(), b.end());
				if (a == b || ms - u.sentMs > 3000)
					u.sentMs = 0;
				else
					men.swap(wanted);
			}
			if (!men.empty())
			{
				if (!u.own && !u.men.empty())
					moved[movedCount++] = u;
				if (!u.own)
				{
					u = Unit();
					u.own = TRUE;
					u.born = ms;
				}
				u.men.swap(men);
				for (size_t i = 0; i < u.men.size(); ++i)
					numbers[u.men[i]] = n;
			}
			else if (u.own)
				u = Unit();
		}
		for (Int i = 0; i < movedCount; ++i)
			if (const Int n = freeNumber())
				s_units[n] = moved[i];
		for (Int n = 1; n <= NUMBERS; ++n)
		{
			Unit& u = s_units[n];
			if (u.own)
				continue;
			size_t kept = 0;
			for (size_t i = 0; i < u.men.size(); ++i)
			{
				const Object *o = alive(u.men[i]);
				if (o && s_auto && o->getControllingPlayer() == me && !numbers.count(u.men[i]))
				{
					numbers[u.men[i]] = n;
					u.men[kept++] = u.men[i];
				}
			}
			u.men.resize(kept);
			if (!kept)
				u = Unit();
		}

		s_loose.clear();
		if (s_auto)
		{
			std::vector<Object *> tanks;
			me->iterateObjects(gather, &tanks);
			// the order they were built in
			std::sort(tanks.begin(), tanks.end(), [](const Object *a, const Object *b) { return a->getID() < b->getID(); });
			for (size_t i = 0; i < tanks.size(); ++i)
			{
				const ObjectID id = tanks[i]->getID();
				if (numbers.count(id) || me->getSquadNumberForObject(tanks[i]) != NO_HOTKEY_SQUAD)
					continue;
				Int home = 0;
				for (Int n = 1; n <= NUMBERS && !home; ++n)
					if (!s_units[n].own && !s_units[n].men.empty() && s_units[n].men.size() < UNIT && closeTo(s_units[n], tanks[i]))
						home = n;
				if (home)
				{
					s_units[home].men.push_back(id);
					numbers[id] = home;
					continue;
				}
				s_loose.push_back(id);
				const Int n = s_loose.size() == UNIT ? freeNumber() : 0;
				if (n)
				{
					s_units[n] = Unit();
					s_units[n].men.swap(s_loose);
					s_units[n].born = ms;
					for (size_t m = 0; m < s_units[n].men.size(); ++m)
						numbers[s_units[n].men[m]] = n;
				}
			}
		}
		s_numbers.swap(numbers);

		for (Int n = 1; n <= NUMBERS; ++n)
		{
			Unit& u = s_units[n];
			Real sum = 0.0f;
			for (size_t i = 0; i < u.men.size(); ++i)
				if (const Object *o = alive(u.men[i]))
					sum += healthOf(o);
			// a lost machine counts as hit, a new one hides a hit for a fifth of a second
			if (sum < u.health - 0.004f)
				u.hitMs = ms;
			u.health = sum;
		}
	}

	Player *owner()
	{
		Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
		return me && me->isPlayerActive() && UAHud_fixedCamera() ? me : nullptr;
	}

	Bool canTake( const Object *o )
	{
		return o && o->getDrawable() && o->isSelectable() && !o->isContained() && o->isLocallyControlled();
	}

	/// a rider is reached through its carrier
	Object *shownAs( Object *o )
	{
		return o && o->isContained() && o->getContainedBy() && o->getContainedBy()->isLocallyControlled() ? o->getContainedBy() : o;
	}

	/// the same orders as after a click or a frame on the ground
	void take( const std::vector<ObjectID>& men, Bool add )
	{
		std::vector<Object *> list, houses;
		for (size_t i = 0; i < men.size(); ++i)
			if (Object *o = shownAs(alive(men[i])))
				if (canTake(o))
				{
					std::vector<Object *>& to = o->isKindOf(KINDOF_STRUCTURE) ? houses : list;
					if (std::find(to.begin(), to.end(), o) == to.end())
						to.push_back(o);
				}
		// a building and troops never stand in one selection
		if (list.empty() && !houses.empty())
		{
			list.push_back(houses[0]);
			add = FALSE;
		}
		if (list.empty())
			return;
		const Drawable *first = TheInGameUI->getFirstSelectedDrawable();
		if (first && first->isKindOf(KINDOF_STRUCTURE))
			add = FALSE;
		if (!add)
			TheInGameUI->deselectAllDrawables();
		GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
		msg->appendBooleanArgument(!add);
		for (size_t i = 0; i < list.size(); ++i)
		{
			msg->appendObjectIDArgument(list[i]->getID());
			TheInGameUI->selectDrawable(list[i]->getDrawable());
		}
	}

	void stopRide()
	{
		s_rides = FALSE;
		s_rideSpeed.x = s_rideSpeed.y = 0.0f;
		s_rideMan = INVALID_ID;
	}

	void lookAt( const std::vector<ObjectID>& men )
	{
		stopRide();
		// the machine that has most others round it, so that one far away does not pull the camera into a field
		const Object *best = nullptr;
		Int most = -1;
		for (size_t i = 0; i < men.size(); ++i)
		{
			const Object *a = alive(men[i]);
			Int count = 0;
			for (size_t j = 0; a && j < men.size(); ++j)
				if (const Object *b = alive(men[j]))
				{
					const Real dx = a->getPosition()->x - b->getPosition()->x, dy = a->getPosition()->y - b->getPosition()->y;
					count += dx * dx + dy * dy < 250.0f * 250.0f ? 1 : 0;
				}
			if (a && count > most)
			{
				most = count;
				best = a;
			}
		}
		if (best)
			UACamera_go(best->getPosition());
	}

	void pressed( Int number, Bool add, Bool twice = FALSE )
	{
		const UnsignedInt ms = timeGetTime();
		if (twice || (number == s_lastNumber && ms - s_lastMs < 450 && !add))
			lookAt(s_units[number].men);
		take(s_units[number].men, add);
		UASound_ui("UA_GroupPick");
		s_lastNumber = number;
		s_lastMs = ms;
	}

	std::vector<ObjectID> selected()
	{
		std::vector<ObjectID> out;
		const DrawableList *all = TheInGameUI->getAllSelectedDrawables();
		for (DrawableListCIt it = all->begin(); it != all->end(); ++it)
			if (const Object *o = *it ? (*it)->getObject() : nullptr)
				if (!o->isEffectivelyDead())
					out.push_back(o->getID());
		return out;
	}

	/// may this player know where it is now: nothing that fog or cover hides
	Bool isShown( const Object *o )
	{
		const Player *me = ThePlayerList->getLocalPlayer();
		if (!me || o->getControllingPlayer() == me)
			return TRUE;
		const Drawable *d = o->getDrawable();
		return d && (o->getContainedBy() || !d->isDrawableEffectivelyHidden())
			&& (o->isKindOf(KINDOF_STRUCTURE) || o->getShroudedStatus(me->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR);
	}

	/// the middle of what is selected: of the largest pack in it, so that one far away does not pull the camera into a field
	Bool rideTarget( Coord3D *out )
	{
		const Real NEAR_BY = 250.0f;
		std::vector<Coord3D> at;
		std::vector<ObjectID> ids;
		for (const ObjectID id : selected())
			if (const Object *o = alive(id))
				if (isShown(o))
				{
					at.push_back(*(o->getContainedBy() ? o->getContainedBy() : o)->getPosition());
					ids.push_back(id);
				}
		if (at.empty())
			return FALSE;
		size_t best = at.size();
		for (size_t i = 0; i < ids.size(); ++i)
			if (ids[i] == s_rideMan)
				best = i;
		Int most = 0;
		for (size_t i = 0; best == at.size() || (s_rideMan == INVALID_ID && i < at.size()); ++i)
		{
			Int count = 0;
			for (const Coord3D& b : at)
				count += sqr(at[i].x - b.x) + sqr(at[i].y - b.y) < NEAR_BY * NEAR_BY ? 1 : 0;
			if (count > most)
			{
				most = count;
				best = i;
			}
			if (i + 1 == at.size())
				break;
		}
		s_rideMan = ids[best];
		Coord3D sum = { 0.0f, 0.0f, 0.0f };
		Real n = 0.0f;
		for (const Coord3D& b : at)
			if (sqr(at[best].x - b.x) + sqr(at[best].y - b.y) < NEAR_BY * NEAR_BY)
			{
				sum.x += b.x; sum.y += b.y; sum.z += b.z;
				n += 1.0f;
			}
		out->x = sum.x / n; out->y = sum.y / n; out->z = sum.z / n;
		// something in the air: the ground behind it in the picture, then it is in the middle itself
		const Coord3D look = TheTacticalView->get3DCameraDirection();
		const Real high = out->z - TheTerrainLogic->getGroundHeight(out->x, out->y);
		if (high > 10.0f && look.z < -0.1f)
		{
			out->x += look.x * high / -look.z;
			out->y += look.y * high / -look.z;
		}
		return TRUE;
	}

	void startRide()
	{
		stopRide();
		UACamera_stopGo();
		s_rides = TRUE;
		s_rideTime = 0.0f;
	}

	/// is this place the portrait of something that is selected
	Bool isFace( const ICoord2D& mouse )
	{
		IRegion2D r;
		return TheInGameUI && TheInGameUI->getSelectCount() > 0 && UAHud_place(UAR_Portrait, &r) && inside(r, mouse);
	}

	/// the closest place that mends this machine
	Object *padFor( const Object *man )
	{
		Object *best = nullptr;
		Real nearest = 0.0f;
		if (!man->isKindOf(KINDOF_VEHICLE) || man->isKindOf(KINDOF_AIRCRAFT))
			return nullptr;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (!o->isKindOf(KINDOF_REPAIR_PAD) || o->isEffectivelyDead() || o->getControllingPlayer() != man->getControllingPlayer()
				|| !TheActionManager->canGetRepairedAt(man, o, CMD_FROM_PLAYER))
				continue;
			const Real dx = o->getPosition()->x - man->getPosition()->x, dy = o->getPosition()->y - man->getPosition()->y, d = dx * dx + dy * dy;
			if (!best || d < nearest)
			{
				best = o;
				nearest = d;
			}
		}
		return best;
	}

	/// the damaged ones go to be mended, the others stay selected
	void repair()
	{
		const std::vector<ObjectID> all = selected();
		std::vector<ObjectID> hurt, rest;
		Object *pad = nullptr;
		for (size_t i = 0; i < all.size(); ++i)
		{
			const Object *o = alive(all[i]);
			Object *p = o && healthOf(o) < HURT && canTake(o) ? padFor(o) : nullptr;
			if (p && !pad)
				pad = p;
			(p ? hurt : rest).push_back(all[i]);
		}
		if (!pad)
			return;
		take(hurt, FALSE);
		TheMessageStream->appendMessage(GameMessage::MSG_GET_REPAIRED)->appendObjectIDArgument(pad->getID());
		pickAndPlayUnitVoiceResponse(TheInGameUI->getAllSelectedDrawables(), GameMessage::MSG_GET_REPAIRED);
		take(rest, FALSE);
	}

	/// these are the group with this number from now on; each of them leaves the group it was in. Nobody = the place gets free
	void assign( Int number, const std::vector<ObjectID>& men )
	{
		const UnsignedInt ms = timeGetTime();
		GameMessage *msg = TheMessageStream->appendMessage((GameMessage::Type)(GameMessage::MSG_CREATE_TEAM0 + number));
		for (size_t i = 0; i < men.size(); ++i)
			msg->appendObjectIDArgument(men[i]);
		for (Int n = 1; n <= NUMBERS; ++n)
		{
			Unit& u = s_units[n];
			if (n == number)
				continue;
			const size_t before = u.men.size();
			u.men.erase(std::remove_if(u.men.begin(), u.men.end(), [&men](ObjectID id) { return std::find(men.begin(), men.end(), id) != men.end(); }), u.men.end());
			if (u.men.size() != before && u.own)
				u.sentMs = ms;
		}
		Unit& u = s_units[number];
		u = Unit();
		u.men = men;
		u.own = TRUE;
		u.sentMs = ms;
		u.born = ms;
		s_lookMs = 0;
		UASound_ui(men.empty() ? "UA_GroupFree" : "UA_GroupSet");
	}

	/// a group goes to another key; the one that was there comes back in exchange
	void exchange( Int from, Int to )
	{
		const Unit a = s_units[from], b = s_units[to];
		if (from == to || a.men.empty())
			return;
		assign(to, a.men);
		if (!b.men.empty())
			assign(from, b.men);
		s_units[to].hitMs = a.hitMs;
		s_units[from].hitMs = b.hitMs;
	}

	/// what is selected becomes the group with this number, or joins it
	Bool form( Int number, Bool join )
	{
		std::vector<ObjectID> men;
		if (join)
			men = s_units[number].men;
		const std::vector<ObjectID> all = selected();
		Bool some = FALSE;
		for (size_t i = 0; i < all.size(); ++i)
			if (canTake(alive(all[i])) && std::find(men.begin(), men.end(), all[i]) == men.end())
			{
				men.push_back(all[i]);
				some = TRUE;
			}
		if (some)
			assign(number, men);
		return some;
	}

	/// is this one of a group of the player's that is selected as a whole, and nothing else with it: then it can be sent out of the group. 0 = no
	Int wholeGroupOf( ObjectID id )
	{
		const Int n = UAUnits_numberOf(id);
		if (!n || !s_units[n].own)
			return 0;
		const std::vector<ObjectID> all = selected(), &men = s_units[n].men;
		if (std::find(men.begin(), men.end(), id) == men.end())
			return 0;
		for (const ObjectID one : all)
			if (std::find(men.begin(), men.end(), one) == men.end())
				return 0;
		for (const ObjectID man : men)
			if (canTake(alive(man)) && std::find(all.begin(), all.end(), man) == all.end())
				return 0;
		return n;
	}

	/// "4 x T-64BV, 6 x Rifleman"
	UnicodeString listOf( const std::vector<ObjectID>& men )
	{
		std::vector< std::pair<const ThingTemplate *, Int> > kinds;
		for (size_t i = 0; i < men.size(); ++i)
			if (const Object *o = alive(men[i]))
			{
				size_t k = 0;
				while (k < kinds.size() && !kinds[k].first->isEquivalentTo(o->getTemplate()))
					++k;
				if (k == kinds.size())
					kinds.push_back(std::make_pair(o->getTemplate(), 0));
				++kinds[k].second;
			}
		std::stable_sort(kinds.begin(), kinds.end(), [](const std::pair<const ThingTemplate *, Int>& a, const std::pair<const ThingTemplate *, Int>& b) { return a.second > b.second; });
		UnicodeString t, one;
		for (size_t k = 0; k < kinds.size() && k < 5; ++k)
		{
			one.format(L"%ls%d \u00d7 %ls", k ? L", " : L"", kinds[k].second, kinds[k].first->getDisplayName().str());
			t.concat(one);
		}
		if (kinds.size() > 5)
			t.concat(L"\u2026");
		return t;
	}

	void hit( std::vector<Hit>& list, const IRegion2D& r, HitKind kind, Int value )
	{
		Hit h;
		h.r = r;
		h.kind = kind;
		h.value = value;
		list.push_back(h);
	}

	/// the cross of a tile comes a moment after the mouse, so that a quick click on the tile, or a second one after the row has moved, never meets it
	Bool crossShows( Int n, const IRegion2D& tile, const IRegion2D& cross, UnsignedInt ms )
	{
		static Int s_tile = 0;
		static UnsignedInt s_since = 0, s_last = 0;		// the last picture, not the time: a slow computer may need half a second for one
		if (s_carried || s_isDown || (!isUnder(tile) && !(s_tile == n && s_pictures - s_last <= 1 && isUnder(cross))))
			return s_isDown && s_down.kind == HIT_FREE && s_down.value == n;
		if (s_tile != n || s_pictures - s_last > 1)
			s_since = ms;
		s_tile = n;
		s_last = s_pictures;
		return ms - s_since >= 200;
	}

	/// only when the mouse rests there, the row lies on the way to the panel
	void rested( const IRegion2D& r, const UnicodeString& t, UnsignedInt ms )
	{
		static Int s_x = -1;
		static UnsignedInt s_since = 0, s_last = 0;
		if (r.lo.x != s_x || s_pictures - s_last > 1)
			s_since = ms;
		s_x = r.lo.x;
		s_last = s_pictures;
		if (ms - s_since >= 500)
			UAHud_hint(r, t);
	}

	Bool isAway( const ICoord2D& p );
	Int placeNear( const ICoord2D& p );
	Bool isTarget( Int n ) { return s_carried && TheMouse && !isAway(TheMouse->getMouseStatus()->pos) && placeNear(TheMouse->getMouseStatus()->pos) == n; }

	void drawPlus( Int cx, Int cy, Int arm, Int thick, Color c )
	{
		TheDisplay->drawFillRect(cx - arm, cy - thick / 2, 2 * arm, thick, c);
		TheDisplay->drawFillRect(cx - thick / 2, cy - arm, thick, 2 * arm, c);
	}

	/// the key at the left end of a tile: this is what one presses
	void drawKey( const IRegion2D& r, Int n, Int wide, Color back, Color ink )
	{
		const Int rim = px(4.0f);
		TheDisplay->drawFillRect(r.lo.x + rim, r.lo.y + rim, wide, r.hi.y - r.lo.y - 2 * rim, back);
		const UnicodeString t = UASettings_groupKeyName(UASettings_groupKey(n), TRUE);
		write(TILE_TEXTS + n * PER_TILE, t, t.getLength() > 1 ? 17.0f : 27.0f, r.lo.x + rim + wide / 2, (r.lo.y + r.hi.y) / 2, ink, 1, TRUE);
	}

	/// a place without a group
	void drawPlace( const IRegion2D& r, Int n, Bool canMake, UnsignedInt ms )
	{
		const Bool target = isTarget(n), over = s_carried ? target : isUnder(r);
		const Int w = r.hi.x - r.lo.x, h = r.hi.y - r.lo.y;
		const Color edge = over && (target || canMake) ? AMBER : EDGE;
		TheDisplay->drawFillRect(r.lo.x, r.lo.y, w, h, GameMakeColor(10, 14, 8, over ? 215 : 150));
		TheDisplay->drawOpenRect(r.lo.x, r.lo.y, w, h, (Real)max(1, px(over && (target || canMake) ? 3.0f : 1.5f)), edge);
		const UnicodeString t = UASettings_groupKeyName(UASettings_groupKey(n), TRUE);
		const Bool plus = canMake && !s_carried;
		write(TILE_TEXTS + n * PER_TILE, t, t.getLength() > 1 ? 17.0f : 25.0f, (r.lo.x + r.hi.x) / 2, r.lo.y + (plus ? h * 3 / 10 : h / 2), over && (plus || target) ? AMBER : NOTE, 1, TRUE);
		if (plus)
			drawPlus((r.lo.x + r.hi.x) / 2, r.lo.y + h * 7 / 10, px(8.0f), max(2, px(3.5f)), over ? AMBER : INK);
		if (over && !s_carried)
		{
			UnicodeString hint;
			const UnicodeString key = UASettings_groupKeyName(UASettings_groupKey(n), FALSE);
			if (canMake)
				hint.format(UA_T(L"\u0417\u0440\u043e\u0431\u0438\u0442\u0438 \u0433\u0440\u0443\u043f\u0443 \u0437 \u0432\u0438\u0431\u0440\u0430\u043d\u0438\u0445 \u0432\u0456\u0439\u0441\u044c\u043a\n\u041a\u043b\u0456\u043a \u0430\u0431\u043e Ctrl + %ls", L"Make a group of the selected troops\nClick or Ctrl + %ls"), key.str());
			else
				hint.format(UA_T(L"\u0412\u0456\u043b\u044c\u043d\u0435 \u043c\u0456\u0441\u0446\u0435 \u0434\u043b\u044f \u0433\u0440\u0443\u043f\u0438\n\u0412\u0438\u0431\u0435\u0440\u0456\u0442\u044c \u0432\u0456\u0439\u0441\u044c\u043a\u0430 \u0439 \u043d\u0430\u0442\u0438\u0441\u043d\u0456\u0442\u044c Ctrl + %ls", L"A free place for a group\nSelect troops and press Ctrl + %ls"), key.str());
			rested(r, hint, ms);
		}
	}

	/// joins = something without a group is selected and could come into this one
	void drawTile( const IRegion2D& r, Int n, Bool joins, UnsignedInt ms )
	{
		const Unit& u = s_units[n];
		const Int w = r.hi.x - r.lo.x, h = r.hi.y - r.lo.y, bar = px(6.0f), rim = px(4.0f);
		Int tactics[UATACTIC_KINDS] = {};
		Int dying = 0, hurt = 0, sum = 0, chosen = 0, counts[UATROOP_COUNT] = {}, kinds = 0;
		std::map<const ThingTemplate *, Int> things;
		const ThingTemplate *main = nullptr;
		for (size_t i = 0; i < u.men.size(); ++i)
			if (Object *o = alive(u.men[i]))
			{
				const Real part = healthOf(o);
				++sum;
				dying += part < DYING ? 1 : 0;
				hurt += part >= DYING && part < HURT ? 1 : 0;
				const Object *seen = shownAs(o);
				chosen += seen->getDrawable() && seen->getDrawable()->isSelected() ? 1 : 0;
				const Int way = UATactics_on() ? UATactics_of(o) : (Int)UATACTIC_NONE;
				if (way != UATACTIC_NONE)
					++tactics[way];
				const Int t = UABars_troopOf(o);
				if (t != UATROOP_NONE)
					kinds += counts[t]++ == 0 ? 1 : 0;
				if (++things[o->getTemplate()] > (main ? things[main] : 0))
					main = o->getTemplate();
			}
		if (!sum)
			return;
		const Bool carried = s_carried == n, all = chosen == sum, over = isUnder(r) && !s_carried, fresh = ms - u.born < 900, fire = u.hitMs && ms - u.hitMs < 2500;
		const Bool blink = (ms / 260) % 2 == 0, target = !carried && isTarget(n);
		UAHud_plate(all || over || carried || target || (fresh && blink) ? "UA_HTileOn" : "UA_HTile", r);
		if (fire)			// it breathes: several groups under fire at once were a flicker
			TheDisplay->drawOpenRect(r.lo.x, r.lo.y, w, h, (Real)px(3.0f), GameMakeColor(240, 86, 63, 165 + (Int)(90.0f * sinf(ms % 1200u / 1200.0f * 2.0f * PI))));
		if (target)
			TheDisplay->drawOpenRect(r.lo.x, r.lo.y, w, h, (Real)px(3.0f), AMBER);

		const Int key = px(26.0f), by = r.hi.y - rim - bar, inner = by - px(3.0f) - r.lo.y - rim;
		drawKey(r, n, key, all ? AMBER : GameMakeColor(66, 70, 62, 255), all ? DARK : INK);

		// the picture of what there is most of, then the kinds with their numbers; three kinds and more need its place
		Int x = r.lo.x + rim + key + px(4.0f);
		const Int right = r.hi.x - rim - px(2.0f);
		const Image *image = main ? UAHud_sideImage(main->getButtonImage()) : nullptr;
		if (image && kinds <= 2 && right - x >= inner + px(38.0f))
		{
			TheDisplay->drawImage(UAHud_square(image, inner, inner), x, r.lo.y + rim, x + inner, r.lo.y + rim + inner);
			x += inner + px(5.0f);
		}
		std::vector<Int> order;
		for (Int t = 0; t < UATROOP_COUNT; ++t)
			if (counts[t])
				order.push_back(t);
		std::stable_sort(order.begin(), order.end(), [&counts](Int a, Int b) { return counts[a] > counts[b]; });
		UnicodeString t;
		if (order.size() <= 1)
		{
			t.format(L"%d", sum);
			const Int sign = px(image ? 22.0f : 26.0f), cy = r.lo.y + rim + inner / 2;
			if (!order.empty() && right - x > px(54.0f))
			{
				UABars_sign(order[0], x, cy - sign / 2, sign, INK);
				x += sign + px(4.0f);
			}
			write(TILE_TEXTS + n * PER_TILE + 1, t, 30.0f, (x + right) / 2, cy, INK, 1, TRUE);
		}
		else
		{
			const Int columns = order.size() > 2 && right - x >= px(80.0f) ? 2 : 1, cells = min((Int)order.size(), 2 * columns);
			const Int cw = (right - x) / columns, ch = inner / 2, sign = min(px(20.0f), ch - px(2.0f));
			for (Int c = 0; c < cells; ++c)
			{
				const Int cx = x + (c % columns) * cw, cy = r.lo.y + rim + (c / columns) * ch + ch / 2;
				if (c == cells - 1 && (Int)order.size() > cells)		// the last place stands for the rest
				{
					Int rest = 0;
					for (size_t i = c; i < order.size(); ++i)
						rest += counts[order[i]];
					t.format(L"+%d", rest);
					write(TILE_TEXTS + n * PER_TILE + 1 + c, t, 20.0f, cx + px(4.0f), cy, NOTE, 0, TRUE);
					break;
				}
				UABars_sign(order[c], cx, cy - sign / 2, sign, INK);
				t.format(L"%d", counts[order[c]]);
				write(TILE_TEXTS + n * PER_TILE + 1 + c, t, 21.0f, cx + sign + px(4.0f), cy, INK, 0, TRUE);
			}
		}

		// the tactic of its infantry: a sign under the key, all three look different without a colour
		const Int way = tactics[UATACTIC_ASSAULT] ? (Int)UATACTIC_ASSAULT : tactics[UATACTIC_HOLD] > tactics[UATACTIC_CAREFUL] ? (Int)UATACTIC_HOLD : tactics[UATACTIC_CAREFUL] ? (Int)UATACTIC_CAREFUL : (Int)UATACTIC_NONE;
		if (way != UATACTIC_NONE)
		{
			static const char *const SIGNS[UATACTIC_KINDS] = { "UA_TacHoldS", "UA_TacCarefulS", "UA_TacAssaultS" };
			if (const Image *sign = TheMappedImageCollection->findImageByName(SIGNS[way]))
			{
				const Int size = px(26.0f), sx = r.lo.x - size / 3, sy = r.lo.y - size / 3;
				TheDisplay->drawFillRect(sx - 1, sy - 1, size + 2, size + 2, DARK);
				TheDisplay->drawImage(sign, sx, sy, sx + size, sy + size);
			}
		}

		// shares of the sound, the damaged and the nearly lost, as on the plates in the field
		const Int bx = r.lo.x + rim + key + px(3.0f), bw = right - bx;
		const Int red = dying ? max(px(5.0f), bw * dying / sum) : 0, yellow = hurt ? max(px(5.0f), bw * hurt / sum) : 0;
		TheDisplay->drawFillRect(bx, by, max(0, bw - red - yellow), bar, GOOD);
		if (yellow)
			TheDisplay->drawFillRect(bx + bw - red - yellow, by, yellow, bar, AMBER);
		if (red)
			TheDisplay->drawFillRect(bx + bw - red, by, red, bar, RED);

		if (carried)
			return;
		IRegion2D plus;
		plus.hi.x = r.hi.x + px(3.0f);
		plus.lo.x = plus.hi.x - px(24.0f);
		plus.lo.y = r.lo.y - px(9.0f);
		plus.hi.y = plus.lo.y + px(24.0f);
		hit(s_hits, r, HIT_UNIT, n);
		if (joins && !s_carried)
		{
			const Bool on = isUnder(plus);
			UAHud_plate(on ? "UA_HKeyHi" : "UA_HKey", plus);
			drawPlus((plus.lo.x + plus.hi.x) / 2, (plus.lo.y + plus.hi.y) / 2, px(6.0f), max(2, px(3.0f)), AMBER);
			hit(s_hits, plus, HIT_JOIN, n);			// over the tile, so it comes later
			if (on)
			{
				rested(plus, UnicodeString(UA_T(L"\u0414\u043e\u0434\u0430\u0442\u0438 \u0432\u0438\u0431\u0440\u0430\u043d\u0438\u0445 \u0434\u043e \u0446\u0456\u0454\u0457 \u0433\u0440\u0443\u043f\u0438", L"Add the selected to this group")), ms);
				return;
			}
		}
		// the cross that dissolves the group: in the corner, or beside the plus
		IRegion2D cross;
		cross.hi.x = r.hi.x + px(11.0f) - (joins ? px(36.0f) : 0);
		cross.lo.x = cross.hi.x - px(30.0f);
		cross.lo.y = r.lo.y - px(19.0f);
		cross.hi.y = cross.lo.y + px(30.0f);
		const Bool crossed = crossShows(n, r, cross, ms);
		if (crossed)
		{
			const Bool on = isUnder(cross);
			UAHud_plate(on ? "UA_HRedHi" : "UA_HRed", cross);
			const Real cx = 0.5f * (cross.lo.x + cross.hi.x), cy = 0.5f * (cross.lo.y + cross.hi.y), arm = (Real)px(6.5f), thick = max(2.0f, (Real)px(3.0f));
			TheDisplay->drawLine((Int)(cx - arm), (Int)(cy - arm), (Int)(cx + arm), (Int)(cy + arm), thick, INK);
			TheDisplay->drawLine((Int)(cx - arm), (Int)(cy + arm), (Int)(cx + arm), (Int)(cy - arm), thick, INK);
			hit(s_hits, cross, HIT_FREE, n);
			if (on)
			{
				rested(cross, UnicodeString(UA_T(L"\u0420\u043e\u0437\u043f\u0443\u0441\u0442\u0438\u0442\u0438 \u0433\u0440\u0443\u043f\u0443\n\u0412\u0456\u0439\u0441\u044c\u043a\u0430 \u0437\u0430\u043b\u0438\u0448\u0430\u044e\u0442\u044c\u0441\u044f, \u043a\u043b\u0430\u0432\u0456\u0448\u0430 \u0437\u0432\u0456\u043b\u044c\u043d\u044f\u0454\u0442\u044c\u0441\u044f", L"Dissolve the group\nThe troops stay, the key gets free")), ms);
				return;
			}
		}
		else if (dying && !joins)
			UABars_warning(r.hi.x - px(14.0f), r.lo.y - px(6.0f), px(18.0f), (ms / 450) % 2 ? RED : GameMakeColor(255, 140, 116, 255));

		if (over && !s_carried)
		{
			UnicodeString hint = listOf(u.men), more;
			if (dying + hurt)
			{
				more.format(UA_T(L"\n\u041f\u043e\u0448\u043a\u043e\u0434\u0436\u0435\u043d\u0438\u0445: %d", L"\nDamaged: %d"), dying + hurt);
				hint.concat(more);
			}
			hint.concat(UA_T(L"\n\u041a\u043b\u0456\u043a: \u0432\u0438\u0431\u0440\u0430\u0442\u0438. \u0414\u0432\u0456\u0447\u0456: \u043a\u0430\u043c\u0435\u0440\u0430 \u0434\u043e \u043d\u0438\u0445\n\u041f\u043e\u0442\u044f\u0433\u043d\u0443\u0442\u0438: \u0456\u043d\u0448\u0430 \u043a\u043b\u0430\u0432\u0456\u0448\u0430. \u0425\u0440\u0435\u0441\u0442\u0438\u043a: \u0440\u043e\u0437\u043f\u0443\u0441\u0442\u0438\u0442\u0438\n\u041f\u0440\u0438\u0431\u0440\u0430\u0442\u0438 \u043e\u0434\u043d\u043e\u0433\u043e: \u0432\u0438\u0431\u0440\u0430\u0442\u0438 \u0433\u0440\u0443\u043f\u0443 \u0439 Shift + \u043a\u043b\u0456\u043a", L"\nClick: select. Twice: camera to them\nDrag: another key. Cross: dissolve\nSend one out: select the group, Shift + click"));
			IRegion2D above = r;
			above.lo.y -= px(18.0f);				// the cross stands out of the tile
			rested(above, hint, ms);
		}
	}

	/// every fighting unit at once, the same as its key
	void drawAll( const IRegion2D& r, UnsignedInt ms )
	{
		const Bool over = isUnder(r) && !s_carried;
		UAHud_plate(over ? "UA_HKeyHi" : "UA_HKey", r);
		const AsciiString name = TheMetaMap ? TheMetaMap->uaKeyName(GameMessage::MSG_META_SELECT_ALL) : AsciiString::TheEmptyString;
		UnicodeString key;
		key.translate(name);
		write(TEXT_ALL, UnicodeString(UA_T(L"\u0423\u0421\u0406", L"ALL")), 22.0f, (r.lo.x + r.hi.x) / 2, r.lo.y + (r.hi.y - r.lo.y) * (key.isEmpty() ? 5 : 3) / 10, over ? AMBER : INK, 1, TRUE);
		if (!key.isEmpty())
			write(TEXT_ALL + 2, key, 20.0f, (r.lo.x + r.hi.x) / 2, r.lo.y + (r.hi.y - r.lo.y) * 7 / 10, NOTE, 1, TRUE);
		hit(s_hits, r, HIT_ALL, 0);
		if (over)
			rested(r, UnicodeString(UA_T(L"\u0412\u0438\u0431\u0440\u0430\u0442\u0438 \u0432\u0441\u0435 \u0432\u0456\u0439\u0441\u044c\u043a\u043e", L"Select the whole army")), ms);
	}

	/// the place a carried tile would go to: the nearest one, nobody has to hit it exactly. 0 = none
	Int placeNear( const ICoord2D& p )
	{
		Int best = 0, gap = 0;
		for (size_t i = 0; i < s_places.size(); ++i)
		{
			const IRegion2D& r = s_places[i].r;
			const Int d = (p.x < r.lo.x ? r.lo.x - p.x : p.x >= r.hi.x ? p.x - r.hi.x + 1 : 0) + (p.y < r.lo.y ? r.lo.y - p.y : p.y >= r.hi.y ? p.y - r.hi.y + 1 : 0);
			if (!best || d < gap)
			{
				best = s_places[i].value;
				gap = d;
			}
		}
		return best;
	}

	/// far enough from the row that letting go there means "no group any more"
	Bool isAway( const ICoord2D& p )
	{
		const Int far_ = px(46.0f);
		return p.x < s_row.lo.x - far_ || p.x > s_row.hi.x + far_ || p.y < s_row.lo.y - far_ || p.y > s_row.hi.y + far_;
	}
}

/// does the row in the middle need this place on the line of the effects
Bool UAUnits_needs( Int right )
{
	return s_left > 0 && right > s_left;
}

void UAUnits_draw()
{
	++s_pictures;
	s_hits.clear();
	UAHud_nextHints();
	Player *me = owner();
	if (!me || !TheInGameUI || !TheGameLogic || TheInGameUI->isQuitMenuVisible() || UADiplomacy_isShown() || UAGuide_isOpen())		// the tiles come after all windows and would lie on the menu
		return;
	const UnsignedInt ms = timeGetTime();
	if (TheGameLogic->getFrame() < s_frame)			// another match
		UAUnits_reset();
	s_frame = TheGameLogic->getFrame();
	UAUnits_auto();
	if (ms - s_lookMs >= 200)
	{
		s_lookMs = ms;
		look(me, ms);
	}

	IRegion2D row;
	if (!UAHud_place(UAR_Units, &row))
		return;
	s_hitsMs = ms;
	s_row = row;

	// what is selected: can it become a group, can it join one
	const std::vector<ObjectID> all = selected();
	Int mine = 0, number = -1;
	Bool same = TRUE, loose = TRUE;
	for (size_t i = 0; i < all.size(); ++i)
	{
		const Object *o = alive(all[i]);
		if (!canTake(o) || o->isKindOf(KINDOF_STRUCTURE))
			continue;
		++mine;
		const Int its = UAUnits_numberOf(all[i]);
		same = same && (number < 0 || its == number);
		loose = loose && its == 0;
		number = its;
	}
	const Bool canMake = mine > 0 && (!same || number == 0), joins = mine > 0 && loose;

	// only the groups there are; a free key shows itself when troops are chosen for it, all of them while a tile is on its way
	if (s_carried && s_units[s_carried].men.empty())		// lost while it hung at the mouse
		s_carried = 0;
	std::vector<Int> shown;
	Int used = 0, last = SHOWN;
	for (Int n = 1; n <= NUMBERS; ++n)
		if (!s_units[n].men.empty())
			last = max(last, n);
	Bool offered = FALSE;
	for (Int n = 1; n <= NUMBERS; ++n)
	{
		const Bool full = !s_units[n].men.empty();
		used += full ? 1 : 0;
		if (full || (s_carried && n <= last) || (canMake && !offered))
			shown.push_back(n);
		offered = offered || !full;
	}
	s_places.clear();
	s_left = s_right = 0;
	if (shown.empty())
		return;
	const Real k = UAHud_barScale();
	const Int gap = px(6.0f), empty = px(46.0f), everybody = used ? px(62.0f) : 0, free_ = (Int)shown.size() - used;
	std::vector<IRegion2D> rects;
	IRegion2D r = row, allRect = row;
	// in the middle above the panel
	const Int w = min(px(128.0f), (row.hi.x - row.lo.x - everybody - free_ * (empty + gap)) / max(1, used) - gap);
	const Int whole = used * (w + gap) + free_ * (empty + gap) + (everybody ? everybody : -gap);
	Int x = (Int)(row.lo.x + 376.0f * k) - whole / 2;
	s_left = x;
	for (size_t i = 0; i < shown.size(); ++i)
	{
		r.lo.x = x;
		r.hi.x = x + (s_units[shown[i]].men.empty() ? empty : w);
		x = r.hi.x + gap;
		rects.push_back(r);
	}
	allRect.lo.x = x;
	allRect.hi.x = x + everybody;
	s_right = allRect.hi.x;
	IRegion2D hint;										// the hint of a button lies over the row: nothing is drawn under it, the tiles come after all windows
	const Bool hinted = TheControlBar && TheControlBar->uaHintArea(&hint);
	const auto covered = [&]( const IRegion2D& q ) { return UAHud_underHint(q) || (hinted && hint.hi.y > q.lo.y && hint.lo.y < q.hi.y && q.hi.x > hint.lo.x && q.lo.x < hint.hi.x); };
	s_row = rects[0];
	for (size_t i = 0; i < shown.size(); ++i)
	{
		const Int n = shown[i];
		r = rects[i];
		s_row.lo.x = min(s_row.lo.x, r.lo.x);
		s_row.lo.y = min(s_row.lo.y, r.lo.y);
		s_row.hi.x = max(s_row.hi.x, r.hi.x);
		s_row.hi.y = max(s_row.hi.y, r.hi.y);
		hit(s_places, r, HIT_UNIT, n);
		if (covered(r))
			continue;
		if (!s_units[n].men.empty() && s_carried != n)
			drawTile(r, n, joins, ms);
		else
		{
			drawPlace(r, n, canMake, ms);
			hit(s_hits, r, HIT_NEW, n);
		}
	}
	if (used && !covered(allRect))
		drawAll(allRect, ms);

	if (s_carried && TheMouse)
	{
		const ICoord2D at = TheMouse->getMouseStatus()->pos;
		const Bool away = isAway(at);
		r = s_carriedRect;
		const Int cw = r.hi.x - r.lo.x, ch = r.hi.y - r.lo.y;
		r.lo.x += at.x - s_downAt.x;
		r.lo.y += at.y - s_downAt.y - px(10.0f);
		r.hi.x = r.lo.x + cw;
		r.hi.y = r.lo.y + ch;
		drawTile(r, s_carried, FALSE, ms);
		if (away)
		{
			TheDisplay->drawOpenRect(r.lo.x, r.lo.y, cw, ch, (Real)px(3.0f), RED);
			write(TEXT_DROP, UnicodeString(UA_T(L"\u0420\u043e\u0437\u043f\u0443\u0441\u0442\u0438\u0442\u0438 \u0433\u0440\u0443\u043f\u0443", L"Dissolve the group")), 22.0f, (r.lo.x + r.hi.x) / 2, r.lo.y - px(16.0f), GameMakeColor(255, 150, 130, 255), 1, TRUE);
		}
	}
}

/// the one that stands for the whole group in its portrait: the strongest, that is the most expensive; of the same kind always the same one
static std::vector<const ThingTemplate *> s_piles;		///< the pictures on the panel now, in their order

static const Object *leaderOf( const std::vector<ObjectID>& all )
{
	const Object *best = nullptr;
	Int most = -1;
	for (size_t i = 0; i < all.size(); ++i)
	{
		const Object *o = alive(all[i]);
		const Drawable *draw = o ? o->getDrawable() : nullptr;
		if (!draw || draw->isDrawableEffectivelyHidden())
			continue;
		const Int cost = best && o->getTemplate() == best->getTemplate() ? most : o->getTemplate()->calcCostToBuild(o->getControllingPlayer());
		if (cost > most || (cost == most && o->getID() < best->getID()))
		{
			best = o;
			most = cost;
		}
	}
	return best;
}

void UAUnits_drawSelection( const IRegion2D& portrait, const IRegion2D& health )
{
	s_panelHits.clear();
	s_panelMs = timeGetTime();
	std::vector<ObjectID> all = selected();
	if (all.empty())
		return;

	// what is in it: a picture for each kind of machine or soldier, the same ones on one pile
	struct Pile { const ThingTemplate *what; Int count, bad; };
	std::vector<Pile> piles;
	struct Man { ObjectID id; Real part, trail; Int state, pile; };
	std::vector<Man> men;
	for (size_t i = 0; i < all.size(); ++i)
	{
		const Object *o = alive(all[i]);
		if (!o)
			continue;
		Man m;
		m.id = all[i];
		m.part = healthOf(o);
		m.trail = UABars_trail(o);
		m.state = m.part < DYING ? 0 : m.part < HURT ? 1 : 2;
		m.pile = 0;
		while (m.pile < (Int)piles.size() && piles[m.pile].what != o->getTemplate())
			++m.pile;
		if (m.pile == (Int)piles.size())
			piles.push_back({ o->getTemplate(), 0, 0 });
		++piles[m.pile].count;
		piles[m.pile].bad += m.state == 0 ? 1 : 0;
		men.push_back(m);
	}
	// each machine by itself, the worst first: an average would hide the one that is about to be lost
	std::stable_sort(men.begin(), men.end(), [](const Man& a, const Man& b) { return a.state != b.state ? a.state < b.state : a.pile != b.pile ? a.pile < b.pile : a.id < b.id; });
	const Int kinds = (Int)piles.size();
	Int broken = 0;
	for (size_t i = 0; i < men.size() && men[i].state < 2; ++i)
	{
		const Object *o = alive(men[i].id);
		broken += o && canTake(o) && padFor(o) ? 1 : 0;
	}
	const Real cut = 4.5f * UAHud_barScale();		// both windows of the metal have cut corners
	TheDisplay->uaCutCorners(portrait, cut);
	TheDisplay->drawFillRect(portrait.lo.x, portrait.lo.y, portrait.hi.x - portrait.lo.x, portrait.hi.y - portrait.lo.y, GameMakeColor(13, 15, 14, 255));
	TheDisplay->uaCutCorners(portrait, 0.0f);
	IRegion2D top = portrait;
	if (broken)
		top.hi.y -= px(37.0f);
	// the leader of the group lives in the picture, the kinds lie in small squares over its lower edge; more than one row of them needs the whole place
	const Object *leader = kinds <= 4 && g_uaPortraitDraw && UALook_on(UALOOK_PORTRAIT) ? leaderOf(all) : nullptr;
	TheDisplay->uaCutCorners(portrait, cut);
	const Bool living = leader && g_uaPortraitDraw(leader, top);
	TheDisplay->uaCutCorners(portrait, 0.0f);
	if (broken)
	{
		IRegion2D r = portrait;
		r.lo.x += px(6.0f); r.hi.x -= px(6.0f); r.hi.y -= px(5.0f); r.lo.y = r.hi.y - px(29.0f);
		const Bool over = isUnder(r);
		UAHud_plate(over ? "UA_HRedHi" : "UA_HRed", r);
		UnicodeString t;
		t.format(UA_T(L"%d \u0423 \u0420\u0415\u041c\u041e\u041d\u0422", L"REPAIR %d"), broken);
		write(36, t, 19.0f, (r.lo.x + r.hi.x) / 2, (r.lo.y + r.hi.y) / 2, GameMakeColor(255, 238, 224, 255), 1, TRUE);
		hit(s_panelHits, r, HIT_REPAIR, 0);
		if (over)
			UAHud_hint(r, UnicodeString(UA_T(L"\u041f\u043e\u0448\u043a\u043e\u0434\u0436\u0435\u043d\u0456 \u0457\u0434\u0443\u0442\u044c \u0443 \u0440\u0435\u043c\u043e\u043d\u0442, \u0440\u0435\u0448\u0442\u0430 \u043b\u0438\u0448\u0430\u0454\u0442\u044c\u0441\u044f \u0437 \u0442\u043e\u0431\u043e\u044e", L"The damaged go to be repaired, the others stay with you")));
	}
	std::vector<Int> order;
	for (Int i = 0; i < kinds; ++i)
		order.push_back(i);
	std::stable_sort(order.begin(), order.end(), [&piles](Int a, Int b) { return piles[a].count > piles[b].count; });
	s_piles.clear();
	enum { MOST = 8 };									// more kinds than that: the last place counts the rest
	const Int cells = min(kinds, (Int)MOST), gap = px(3.0f);
	const Int columns = cells < 2 ? 1 : living ? (cells > 3 ? 4 : 3) : cells > 6 ? 4 : cells > 4 ? 3 : cells > 1 ? 2 : 1, rows = (cells + columns - 1) / columns;
	const Int cw = (top.hi.x - top.lo.x - gap * (columns + 1)) / columns, ch = living ? min(cw * 3 / 4, (top.hi.y - top.lo.y) * 2 / 5) : (top.hi.y - top.lo.y - gap * (rows + 1)) / rows;
	const Int from = living ? top.hi.y - rows * (ch + gap) : portrait.lo.y + gap;
	for (Int place = 0; place < cells; ++place)
	{
		const Pile& pile = piles[order[place]];
		const Bool rest = place == MOST - 1 && kinds > MOST, alone = kinds == 1;
		IRegion2D r;
		r.lo.x = portrait.lo.x + gap + (place % columns) * (cw + gap);
		r.lo.y = from + (place / columns) * (ch + gap);
		r.hi.x = r.lo.x + cw;
		r.hi.y = r.lo.y + ch;
		const Bool over = isUnder(r) && !alone && !rest;
		UnicodeString n;
		if (rest)
		{
			Int others = 0;
			for (Int i = place; i < kinds; ++i)
				others += piles[order[i]].count;
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, cw, ch, GameMakeColor(10, 12, 11, 220));
			TheDisplay->drawOpenRect(r.lo.x, r.lo.y, cw, ch, 1.0f, EDGE);
			n.format(L"+%d", others);
			write(24 + place, n, 20.0f, (r.lo.x + r.hi.x) / 2, (r.lo.y + r.hi.y) / 2, INK, 1, TRUE);
			break;
		}
		if (!alone || !living)							// one kind that lives in the picture needs only its number
		{
			TheDisplay->uaCutCorners(portrait, cut);
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, cw, ch, HOLE);
			if (const Image *image = UAHud_sideImage(pile.what->getButtonImage()))
				TheDisplay->drawImage(UAHud_square(image, cw, ch), r.lo.x, r.lo.y, r.hi.x, r.hi.y);
			else
				UABars_sign(UABars_troopOf(alive(all[0])), r.lo.x + (cw - ch) / 2, r.lo.y, ch, INK);
			if (!alone)
				TheDisplay->drawOpenRect(r.lo.x, r.lo.y, cw, ch, over || pile.bad ? 2.0f : 1.0f, over ? AMBER : pile.bad ? RED : GameMakeColor(10, 12, 8, 255));
			TheDisplay->uaCutCorners(portrait, 0.0f);
		}
		if (pile.count > 1)
		{
			n.format(alone ? L"\u00d7%d" : L"%d", pile.count);
			const Int high = alone ? px(30.0f) : px(19.0f), broad = (alone ? px(24.0f) : px(6.0f)) + (alone ? px(14.0f) : px(11.0f)) * (pile.count > 9 ? 2 : 1);
			TheDisplay->drawFillRect(r.hi.x - broad - 1, r.hi.y - high - 1, broad, high, GameMakeColor(10, 12, 8, 215));
			write(24 + place, n, alone ? 26.0f : 18.0f, r.hi.x - broad / 2 - 1, r.hi.y - high / 2 - 1, pile.bad ? GameMakeColor(255, 150, 130, 255) : INK, 1, TRUE);
		}
		if (alone)
			break;
		s_piles.push_back(pile.what);
		hit(s_panelHits, r, HIT_KIND, place);
		if (over)
		{
			UnicodeString t = pile.what->getDisplayName();
			t.concat(UA_T(L"\n\u041b\u0438\u0448\u0438\u0442\u0438 \u0432\u0438\u0431\u0440\u0430\u043d\u0438\u043c\u0438 \u0442\u0456\u043b\u044c\u043a\u0438 \u0446\u0438\u0445", L"\nKeep only these selected"));
			IRegion2D above = r;							// the hint must not lie on the other pictures
			above.lo.y = portrait.lo.y;
			UAHud_hint(above, t);
		}
	}

	IRegion2D bar = health;
	const Int count = (Int)men.size(), wide = bar.hi.x - bar.lo.x, tall = bar.hi.y - bar.lo.y;
	const Real step = max((Real)px(7.0f), (Real)wide / max(1, count));
	const Int space = step > px(16.0f) ? px(4.0f) : 1;
	const UnsignedInt ms = timeGetTime();
	const Color grey = GameMakeColor(UABARS_TRAIL >> 16, (UABARS_TRAIL >> 8) & 255, UABARS_TRAIL & 255, 255);
	for (Int i = 0; i < count && (i + 1) * step <= wide + 1; ++i)
	{
		IRegion2D r;
		r.lo.x = bar.lo.x + (Int)(i * step);
		r.hi.x = bar.lo.x + (Int)((i + 1) * step) - space;
		r.lo.y = bar.lo.y;
		r.hi.y = bar.hi.y;
		const Bool over = isUnder(r);
		const IRegion2D whole = r;
		TheDisplay->uaCutCorners(health, cut);
		if (kinds > 1 && r.hi.x - r.lo.x >= px(76.0f))	// room for whose health it is
			if (const Image *image = UAHud_sideImage(piles[men[i].pile].what->getButtonImage()))
			{
				const Int broad = tall * 5 / 4;
				TheDisplay->drawImage(UAHud_square(image, broad, tall), r.lo.x, r.lo.y, r.lo.x + broad, r.hi.y);
				r.lo.x += broad + 1;
			}
		const Int w = r.hi.x - r.lo.x;
		TheDisplay->drawFillRect(r.lo.x, r.lo.y, w, tall, HOLE);
		Color c = men[i].state == 2 ? GOOD : men[i].state == 1 ? AMBER : RED;
		if (men[i].state == 0 && (ms / 450) % 2 == 0)
			c = GameMakeColor(255, 140, 116, 255);
		// from the left while there is room, as every bar of health; from below when there are too many of them
		if (w >= px(14.0f))
		{
			const Int full = max(px(3.0f), (Int)(w * men[i].part + 0.5f));
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, full, tall, c);
			const Int lost = min(w, (Int)(w * men[i].trail + 0.5f)) - full;
			if (lost > 0)
				TheDisplay->drawFillRect(r.lo.x + full, r.lo.y, lost, tall, grey);
			TheDisplay->drawFillRect(r.lo.x, r.lo.y, full + max(0, lost), tall / 3, GameMakeColor(255, 255, 255, 44));
		}
		else
		{
			const Int high = max(px(3.0f), (Int)(tall * men[i].part + 0.5f));
			TheDisplay->drawFillRect(r.lo.x, r.hi.y - high, w, high, c);
			const Int lost = min(tall, (Int)(tall * men[i].trail + 0.5f)) - high;
			if (lost > 0)
				TheDisplay->drawFillRect(r.lo.x, r.hi.y - high - lost, w, lost, grey);
		}
		const Int shields = UABars_shields(alive(men[i].id));
		if (shields & UASHIELD_NET)
			UABars_net(r.lo.x, r.lo.y, w, max(2, px(5.0f)), alive(men[i].id)->uaCageLeft());
		if (over)
			TheDisplay->drawOpenRect(whole.lo.x, whole.lo.y, whole.hi.x - whole.lo.x, tall, 2.0f, INK);
		TheDisplay->uaCutCorners(health, 0.0f);
		const Int sign = px(16.0f);
		if (w >= 2 * sign + px(16.0f))			// room for the signs: at the right end
		{
			Int x = r.hi.x - sign - px(6.0f);
			for (Int shield : { UASHIELD_JAMMER, UASHIELD_NET })
				if (shields & shield)
				{
					TheDisplay->drawFillRect(x - px(3.0f), r.hi.y - sign - px(9.0f), sign + px(6.0f), sign + px(6.0f), GameMakeColor(10, 12, 8, 150));		// the bar may be full
					UABars_shieldSign(shield, x, r.hi.y - sign - px(6.0f), sign);
					x -= sign + px(7.0f);
				}
		}
		hit(s_panelHits, whole, HIT_MAN, (Int)men[i].id);
		if (over)
			if (const Object *o = alive(men[i].id))
			{
				UnicodeString t = o->getTemplate()->getDisplayName(), more;
				more.format(L"  %d / %d", (Int)ceilf(o->getBodyModule()->getHealth()), (Int)ceilf(o->getBodyModule()->getMaxHealth()));
				t.concat(more);
				if (count > 1 && wholeGroupOf(men[i].id))
					t.concat(UA_T(L"\nShift + \u043a\u043b\u0456\u043a: \u043f\u0440\u0438\u0431\u0440\u0430\u0442\u0438 \u0437 \u0433\u0440\u0443\u043f\u0438", L"\nShift + click: send out of the group"));
				UAHud_hint(r, t);
			}
	}
}

void UAUnits_block( const IRegion2D& r )
{
	const UnsignedInt ms = timeGetTime();
	s_blocks.erase(std::remove_if(s_blocks.begin(), s_blocks.end(), [ms]( const std::pair<IRegion2D, UnsignedInt>& b ) { return ms - b.second > 300; }), s_blocks.end());
	for (std::pair<IRegion2D, UnsignedInt>& b : s_blocks)
		if (memcmp(&b.first, &r, sizeof(r)) == 0)
		{
			b.second = ms;
			return;
		}
	s_blocks.push_back(std::make_pair(r, ms));
}

Bool UAUnits_mouse( Int msg, const ICoord2D& mouse )
{
	const UnsignedInt ms = timeGetTime();
	Hit h;
	h.kind = -1;
	h.value = 0;
	if (TheInGameUI && !TheInGameUI->isQuitMenuVisible() && TheInGameUI->getInputEnabled())
	{
		for (size_t i = 0; i < s_hits.size() && ms - s_hitsMs < 700; ++i)
			if (inside(s_hits[i].r, mouse))
				h = s_hits[i];
		for (size_t i = 0; i < s_panelHits.size() && ms - s_panelMs < 700; ++i)
			if (inside(s_panelHits[i].r, mouse))
				h = s_panelHits[i];
		for (const std::pair<IRegion2D, UnsignedInt>& b : s_blocks)
			if (ms - b.second < 300 && inside(b.first, mouse))
				h.kind = HIT_NOTHING;
	}
	const Bool ready = TheInGameUI && !TheInGameUI->isQuitMenuVisible() && TheInGameUI->getInputEnabled();
	if (ready && h.kind < 0 && isFace(mouse))
		h.kind = HIT_FACE;
	switch (msg)
	{
		case GWM_LEFT_DOWN:
		case GWM_LEFT_DOUBLE_CLICK:
		{
			stopRide();
			s_onFace = h.kind == HIT_FACE || (h.kind == HIT_KIND && isFace(mouse));
			// not every system tells of a double click, so the time counts too
			if (s_onFace && (msg == GWM_LEFT_DOUBLE_CLICK || ms - s_faceMs < 450))
				startRide();
			s_faceMs = s_onFace ? ms : 0;
			s_isDown = h.kind >= 0;
			s_isSecond = msg == GWM_LEFT_DOUBLE_CLICK;
			s_down = h;
			s_downAt = mouse;
			s_carried = 0;
			return s_isDown;
		}
		case GWM_NONE:
		case GWM_LEFT_DRAG:
			if (s_isDown && !s_carried && s_down.kind == HIT_UNIT && owner() && abs(mouse.x - s_downAt.x) + abs(mouse.y - s_downAt.y) > px(12.0f))
			{
				s_carried = s_down.value;
				s_carriedRect = s_down.r;
			}
			return s_isDown;
		case GWM_RIGHT_DOWN:
		case GWM_RIGHT_DOUBLE_CLICK:
			if (s_carried)											// thought better of it
			{
				s_carried = 0;
				s_isDown = FALSE;
				s_rightDown = TRUE;
				return TRUE;
			}
			s_rightDown = h.kind >= 0;
			return s_rightDown;
		case GWM_RIGHT_UP:
		{
			const Bool was = s_rightDown;
			s_rightDown = FALSE;
			return was;
		}
		case GWM_LEFT_UP:
			break;
		default:
			return FALSE;
	}
	const Bool held = s_onFace && ms - s_faceMs >= FACE_HOLD;
	s_onFace = FALSE;
	if (!s_isDown)
		return FALSE;
	s_isDown = FALSE;
	if (held)											// it was a look, not a choice of one kind
		return TRUE;
	if (const Int from = s_carried)
	{
		s_carried = 0;
		if (!owner())
			return TRUE;
		if (isAway(mouse))
			assign(from, std::vector<ObjectID>());
		else if (const Int to = placeNear(mouse))
			exchange(from, to);
		return TRUE;
	}
	if (h.kind != s_down.kind || h.value != s_down.value || !owner())
		return TRUE;
	const Bool add = TheInGameUI->isInPreferSelectionMode();
	switch (h.kind)
	{
		case HIT_UNIT:
			pressed(h.value, add, s_isSecond);
			break;
		case HIT_NEW:
			form(h.value, FALSE);
			break;
		case HIT_JOIN:
			form(h.value, TRUE);
			break;
		case HIT_FREE:
			assign(h.value, std::vector<ObjectID>());
			break;
		case HIT_ALL:
			TheMessageStream->appendMessage(GameMessage::MSG_META_SELECT_ALL);
			break;
		case HIT_KIND:
		{
			const std::vector<ObjectID> all = selected();
			std::vector<ObjectID> some;
			for (size_t i = 0; i < all.size(); ++i)
				if (const Object *o = alive(all[i]))
				{
					if (h.value < (Int)s_piles.size() && o->getTemplate() == s_piles[h.value])
						some.push_back(all[i]);
				}
			take(some, FALSE);
			break;
		}
		case HIT_MAN:
			if (add)											// Shift, as on the field: this one goes out of the selection and of its group
			{
				const Object *o = alive((ObjectID)h.value);
				if (o && o->getDrawable() && TheInGameUI->getSelectCount() > 1)
				{
					UAUnits_leave((ObjectID)h.value);
					TheMessageStream->appendMessage(GameMessage::MSG_REMOVE_FROM_SELECTED_GROUP)->appendObjectIDArgument(o->getID());
					TheInGameUI->deselectDrawable(o->getDrawable());
				}
				break;
			}
			take(std::vector<ObjectID>(1, (ObjectID)h.value), FALSE);
			break;
		case HIT_REPAIR:
			repair();
			break;
	}
	return TRUE;
}

void UAUnits_leave( ObjectID id )
{
	const Int n = owner() ? wholeGroupOf(id) : 0;
	if (!n)
		return;
	std::vector<ObjectID> rest = s_units[n].men;
	rest.erase(std::remove(rest.begin(), rest.end(), id), rest.end());
	assign(n, rest);
	s_numbers.erase(id);
}

Bool UAUnits_rides()
{
	return s_rides;
}

void UAUnits_ride( Bool taken )
{
	if (taken || !TheInGameUI || !TheTacticalView || !TheGameLogic || !TheGameLogic->isInGame() || !TheInGameUI->getInputEnabled() || TheInGameUI->isQuitMenuVisible())
	{
		stopRide();
		s_onFace = FALSE;
		return;
	}
	const UnsignedInt ms = timeGetTime();
	if (s_onFace && TheMouse->getMouseStatus()->leftState == MBS_Up)		// the release got lost with the window
		s_onFace = FALSE;
	const Bool held = s_onFace && ms - s_faceMs >= FACE_HOLD;
	if (held && !s_rides)
		startRide();
	if (!s_rides)
		return;
	Coord3D to;
	if (!rideTarget(&to))
	{
		stopRide();
		return;
	}
	if (!UACamera::s_on)
	{
		TheTacticalView->userLookAt(&to);
		if (!held)
			stopRide();
		return;
	}
	Coord3D pos = TheTacticalView->getPosition();
	const Real dt = UACamera::frameTime();
	s_rideTime += dt;
	pos.x = UACamera::spring(pos.x, to.x, s_rideSpeed.x, RIDE_TIME, dt);
	pos.y = UACamera::spring(pos.y, to.y, s_rideSpeed.y, RIDE_TIME, dt);
	const Bool there = sqr(pos.x - to.x) + sqr(pos.y - to.y) < 1.0f;
	const Bool mine = TheTacticalView->userSetPosition(pos);
	TheTacticalView->forceRedraw();						// a new place alone is not drawn over flat ground
	if (!mine || (!s_onFace && (there || s_rideTime > RIDE_MOST)))
		stopRide();
}

Bool UAUnits_key( Int number, Bool add )
{
	if (number < 1 || number > NUMBERS || !owner())
		return FALSE;
	if (!s_units[number].men.empty())			// an empty place takes nothing away from what is selected
		pressed(number, add);
	return TRUE;
}

Bool UAUnits_look( Int number )
{
	if (number < 1 || number > NUMBERS || !owner())
		return FALSE;
	lookAt(s_units[number].men);
	return TRUE;
}

Bool UAUnits_form( Int number )
{
	if (number < 1 || number > NUMBERS || !owner())
		return FALSE;
	form(number, FALSE);
	return TRUE;
}

Int UAUnits_mapKey( Int key )
{
	static const Int DIGITS[NUMBERS + 1] = { KEY_0, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9 };
	if (!owner())
		return key;
	for (Int n = 1; n <= NUMBERS; ++n)
		if (UASettings_groupKey(n) == key)
			return DIGITS[n];
	for (Int n = 0; n <= NUMBERS; ++n)
		if (DIGITS[n] == key)
			return KEY_NONE;
	return key;
}

void UAUnits_mates( const Object *obj, std::list<Drawable *> *add )
{
	const Int n = obj && owner() ? UAUnits_numberOf(obj->getID()) : 0;
	if (!n || s_units[n].own)
		return;
	for (size_t i = 0; i < s_units[n].men.size(); ++i)
	{
		const Object *o = alive(s_units[n].men[i]);
		if (o && o != obj && canTake(o))
			add->push_back(o->getDrawable());
	}
}

Int UAUnits_numberOf( ObjectID id )
{
	const std::map<ObjectID, Int>::const_iterator it = s_numbers.find(id);
	return it == s_numbers.end() ? 0 : it->second;
}

void UAUnits_reset()
{
	stopRide();
	s_onFace = FALSE;
	for (Int n = 0; n <= NUMBERS; ++n)
		s_units[n] = Unit();
	s_numbers.clear();
	s_loose.clear();
	s_hits.clear();
	s_panelHits.clear();
	s_isDown = s_rightDown = FALSE;
	s_carried = 0;
	s_places.clear();
	s_lastNumber = 0;
	s_frame = 0;
	if (TheDisplayStringManager)
		for (Int i = 0; i < TEXTS; ++i)
			if (s_texts[i])
			{
				TheDisplayStringManager->freeDisplayString(s_texts[i]);
				s_texts[i] = nullptr;
			}
}

Bool UAUnits_auto()
{
	if (!s_loaded)
	{
		s_loaded = TRUE;
		OptionPreferences pref;
		const OptionPreferences::const_iterator it = pref.find("UAPlatoons");
		s_auto = it != pref.end() && it->second.compareNoCase("yes") == 0;
	}
	return s_auto;
}

void UAUnits_setAuto( Bool on, OptionPreferences *pref )
{
	s_loaded = TRUE;
	s_auto = on;
	if (pref)
		(*pref)["UAPlatoons"] = on ? "yes" : "no";
}
