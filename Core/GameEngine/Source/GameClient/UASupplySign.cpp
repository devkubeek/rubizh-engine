// UA build: the state of a dock with supplies at the first glance (UASupplySign.h)

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/MiscAudio.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/Radar.h"
#include "Common/GameUtility.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UASupplySign.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/UASupplyDrop.h"

#include <algorithm>
#include <map>
#include <unordered_map>

namespace
{
	enum { LOOK_MS = 200, REFUSED_MS = 900, TEXTS = 32 };
	enum { PLATE = 0x0a0e08, EDGE = 0x56624a, AMBER = 0xf2b53a, WORDS = 0xefece2, SECOND = 0xb9c0ab, DANGER = 0xe0604e, NOBODY = 0x787c6e };

	struct Dock
	{
		Coord3D at;
		Real high;				///< of the thing itself
		Int seen;				///< boxes that this player saw there last
		Int full;				///< boxes at the start of the match
		Bool grey;
		Bool here;				///< still stands, or was not seen to be gone
	};
	std::map<ObjectID, Dock> s_docks;
	std::unordered_map<ObjectID, ObjectID> s_trips;		///< carrier, the dock it works at
	std::vector<UASupplyMark> s_marks;
	UnsignedInt s_lookMs = 0, s_refusedMs = 0, s_frame = 0;
	ObjectID s_refused = INVALID_ID, s_under = INVALID_ID;
	DisplayString *s_texts[TEXTS] = {};
	Int s_used = 0;

	Color paint( Int rgb, Int alpha = 255 ) { return GameMakeColor(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255, alpha); }
	Int P( Real v ) { return max(1, (Int)(v * UAHud_scale() + 0.5f)); }

	Int moneyIn( const Dock& d ) { return d.seen * (Int)ThePlayerList->getLocalPlayer()->getSupplyBoxValue(); }

	SupplyWarehouseDockUpdate *stockOf( const Object *obj )
	{
		static const NameKeyType key = NAMEKEY("SupplyWarehouseDockUpdate");
		return obj && obj->isKindOf(KINDOF_SUPPLY_SOURCE) ? (SupplyWarehouseDockUpdate *)obj->findUpdateModule(key) : nullptr;
	}

	const SupplyTruckAIInterface *carrierOf( const Object *obj )
	{
		const AIUpdateInterface *ai = obj && !obj->isKindOf(KINDOF_STRUCTURE) ? obj->getAI() : nullptr;
		return ai ? ai->getSupplyTruckAIInterface() : nullptr;
	}

	Bool inSight( const Object *obj, const Player *viewer )
	{
		return !viewer->isPlayerActive() || obj->getShroudedStatus(viewer->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR;
	}

	/// what the docks hold and who works at them, as far as this player can see
	void look()
	{
		const Player *viewer = rts::getObservedOrLocalPlayer();
		for (std::pair<const ObjectID, Dock>& d : s_docks)
			if (!TheGameLogic->findObjectByID(d.first))
				d.second.here = FALSE;
		for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (const SupplyWarehouseDockUpdate *stock = stockOf(obj))
			{
				const std::pair<std::map<ObjectID, Dock>::iterator, bool> found = s_docks.insert(std::make_pair(obj->getID(), Dock()));
				Dock& d = found.first->second;
				if (found.second)
				{
					const Int start = stock->uaStartingBoxes();
					d.at = *obj->getPosition();
					d.high = obj->getGeometryInfo().getMaxHeightAbovePosition();
					// a loaded match tells no more than a new one: full until it is seen
					d.seen = d.full = max(1, start);
					d.grey = FALSE;
				}
				d.here = TRUE;
				if (inSight(obj, viewer))
					d.seen = stock->getBoxesStored();
				else			// the drop is no secret
					d.seen = max(d.seen, UASupplyDrop_known(obj));
				d.full = max(d.full, d.seen);
				if (d.grey != (d.seen == 0) && obj->getDrawable())
				{
					static const RGBColor dull = { -0.16f, -0.17f, -0.15f };		// a yard where nothing is left
					d.grey = d.seen == 0;
					obj->getDrawable()->colorTint(d.grey ? &dull : nullptr);
				}
				continue;
			}
			const SupplyTruckAIInterface *carrier = obj->isKindOf(KINDOF_HARVESTER) ? carrierOf(obj) : nullptr;
			if (!carrier)
				continue;
			// a carrier belongs to the dock of its last trip, also on the way home
			if (obj->isEffectivelyDead() || !carrier->isCurrentlyFerryingSupplies())
				s_trips.erase(obj->getID());
			else if (const Object *goal = ((AIUpdateInterface *)obj->getAI())->getGoalObject())
				if (stockOf(goal))
					s_trips[obj->getID()] = goal->getID();
		}
		s_marks.clear();
		for (const std::pair<const ObjectID, Dock>& d : s_docks)
			if (d.second.here)
				s_marks.push_back({ d.second.at, d.second.seen == 0 });
	}

	/// what is selected, as far as docks are concerned
	struct Chosen
	{
		Int all = 0, carriers = 0, able = 0, loaded = 0;
	};
	Chosen chosen()
	{
		Chosen c;
		if (!TheInGameUI || !TheInGameUI->areSelectedObjectsControllable())
			return c;
		for (const Drawable *draw : *TheInGameUI->getAllSelectedDrawables())
		{
			const Object *obj = draw ? draw->getObject() : nullptr;
			if (!obj || obj->isKindOf(KINDOF_STRUCTURE))
				continue;
			++c.all;
			const SupplyTruckAIInterface *carrier = carrierOf(obj);
			if (!carrier)
				continue;
			++c.carriers;
			c.able += carrier->isAvailableForSupplying() ? 1 : 0;
			c.loaded += carrier->getMaxBoxes() > 0 && carrier->getNumberBoxes() >= carrier->getMaxBoxes() ? 1 : 0;
		}
		return c;
	}

	enum Dockable { NOTHING, TAKE, EMPTY, THEIRS, BUSY, LOADED, SOME, NOT_CARRIER };
	Dockable stateFor( const Object *dock, const Chosen& c )
	{
		const std::map<ObjectID, Dock>::const_iterator d = dock ? s_docks.find(dock->getID()) : s_docks.end();
		if (d == s_docks.end() || c.all == 0)
			return NOTHING;
		if (c.carriers == 0)
			return NOT_CARRIER;
		if (d->second.seen == 0)
			return EMPTY;
		if (ThePlayerList->getLocalPlayer()->getRelationship(dock->getTeam()) == ENEMIES)
			return THEIRS;
		if (c.able == 0)
			return BUSY;
		if (c.carriers < c.all)
			return SOME;
		return c.loaded == c.carriers ? LOADED : TAKE;
	}

	const Object *hovered()
	{
		return s_under != INVALID_ID && TheGameLogic ? TheGameLogic->findObjectByID(s_under) : nullptr;
	}

	DisplayString *write( const UnicodeString& t, const char *face, Real size, Int *w, Int *h )
	{
		*w = *h = 0;
		if (s_used >= TEXTS)
			return nullptr;
		DisplayString *&d = s_texts[s_used++];
		if (!d)
			d = TheDisplayStringManager->newDisplayString();
		GameFont *font = TheWindowManager->winFindFont(face, max(8, (Int)(size * 0.75f * UAHud_scale() + 0.5f)), FALSE);
		if (font && d->getFont() != font)
			d->setFont(font);
		if (d->getText().compare(t) != 0)
			d->setText(t);
		d->getSize(w, h);
		return d;
	}

	/// a crate: planks and a band. Of an empty dock only the outline is left
	void crate( Int x, Int y, Int size, Bool empty )
	{
		const Int line = max(1, size / 10);
		if (empty)
		{
			TheDisplay->drawOpenRect(x, y, size, size, (Real)line, paint(NOBODY));
			TheDisplay->drawLine(x + line, y + size - line, x + size - line, y + line, (Real)line, paint(NOBODY));
			return;
		}
		TheDisplay->drawFillRect(x, y, size, size, paint(AMBER));
		TheDisplay->drawFillRect(x + line, y + size * 32 / 100, size - 2 * line, line, paint(0x5a3f10));
		TheDisplay->drawFillRect(x + line, y + size * 62 / 100, size - 2 * line, line, paint(0x5a3f10));
		TheDisplay->drawFillRect(x + size * 42 / 100, y, max(2, size * 16 / 100), size, paint(0x5a3f10));
	}

	/// who carries from there: his own first, then friends by name, then the enemies that can be seen now
	UnicodeString carriers( ObjectID dock )
	{
		const Player *viewer = rts::getObservedOrLocalPlayer();
		Int mine = 0, foes = 0;
		std::map<Int, Int> friends;
		for (const std::pair<const ObjectID, ObjectID>& trip : s_trips)
		{
			const Object *obj = trip.second == dock ? TheGameLogic->findObjectByID(trip.first) : nullptr;
			const Player *owner = obj && !obj->isEffectivelyDead() ? obj->getControllingPlayer() : nullptr;
			if (!owner)
				continue;
			if (owner == viewer)
				++mine;
			else if (!viewer->isPlayerActive() || viewer->getRelationship(obj->getTeam()) == ALLIES)
				++friends[owner->getPlayerIndex()];
			else if (inSight(obj, viewer) && (!obj->testStatus(OBJECT_STATUS_STEALTHED) || obj->testStatus(OBJECT_STATUS_DETECTED)))
				++foes;
		}
		UnicodeString all, one;
		auto add = [&all]( const UnicodeString& t ) { if (!all.isEmpty()) all.concat(L", "); all.concat(t); };
		if (mine)
		{
			one.format(UA_T(L"\u0442\u0432\u043e\u0457 %d", L"yours %d"), mine);
			add(one);
		}
		for (const std::pair<const Int, Int>& f : friends)
		{
			one = ThePlayerList->getNthPlayer(f.first)->getPlayerDisplayName();
			UnicodeString n;
			n.format(L" %d", f.second);
			one.concat(n);
			add(one);
		}
		if (foes)
		{
			one.format(UA_T(L"\u0432\u043e\u0440\u043e\u0433 %d", L"enemy %d"), foes);
			add(one);
		}
		return all;
	}

	/// main: the pointer is on it, so it is a little larger and stays on the screen
	void plate( ObjectID id, const Dock& d, Bool main, UnsignedInt ms )
	{
		Coord3D top = d.at;
		top.z += d.high + 14.0f;
		ICoord2D p;
		if (!TheTacticalView->worldToScreen(&top, &p))
			return;
		const Bool empty = d.seen == 0;
		UnicodeString sum;
		if (empty)
		{
			sum = UA_T(L"\u041f\u043e\u0440\u043e\u0436\u043d\u044c\u043e", L"Empty");
			const Int left = (Int)((UASupplyDrop_left(TheGameLogic->findObjectByID(id)) + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND);
			if (left > 0)
			{
				UnicodeString when;
				when.format(L"  %d:%02d", left / 60, left % 60);
				sum.concat(when);
			}
		}
		else
			sum.format(L"%d $", moneyIn(d));
		Int sw, sh;
		DisplayString *text = write(sum, "UAInterBold", main ? 27.0f : 22.0f, &sw, &sh);
		if (!text)
			return;
		const Int pad = P(9.0f), gap = P(7.0f), icon = P(main ? 22.0f : 18.0f), bar = P(main ? 7.0f : 5.0f), line = max(sh, icon);
		const Int w = max(icon + gap + sw, empty ? 0 : P(main ? 120.0f : 92.0f)) + 2 * pad, h = line + (empty ? 0 : gap / 2 + bar) + pad;
		Int x = p.x - w / 2, y = p.y - h;
		if (main)
		{
			x = max(P(4.0f), min(x, (Int)TheDisplay->getWidth() - w - P(4.0f)));
			y = max(P(110.0f), y);
		}
		const Bool refused = s_refused == id && ms - s_refusedMs < REFUSED_MS;
		const Int rim = P(refused ? 3.0f : 1.4f);
		TheDisplay->drawFillRect(x - rim, y - rim, w + 2 * rim, h + 2 * rim, paint(refused ? DANGER : EDGE, refused ? 255 : 230));
		TheDisplay->drawFillRect(x, y, w, h, paint(PLATE, 224));
		y += pad / 2;
		crate(x + pad, y + (line - icon) / 2, icon, empty);
		text->draw(x + pad + icon + gap, y + (line - sh) / 2, paint(empty ? SECOND : WORDS), GameMakeColor(0, 0, 0, 0));
		if (empty)
			return;
		y += line + gap / 2;
		const Int all = w - 2 * pad;
		TheDisplay->drawFillRect(x + pad, y, all, bar, paint(0x2b3224));
		TheDisplay->drawFillRect(x + pad, y, max(P(3.0f), all * d.seen / d.full), bar, paint(d.seen * 5 <= d.full ? DANGER : AMBER));
	}
}

Bool UASupplySign_isEmpty( const Object *dock )
{
	const std::map<ObjectID, Dock>::const_iterator d = dock ? s_docks.find(dock->getID()) : s_docks.end();
	return d != s_docks.end() && d->second.seen == 0;
}

UnicodeString UASupplySign_tip( const Object *dock )
{
	UnicodeString t, line;
	const std::map<ObjectID, Dock>::const_iterator d = dock ? s_docks.find(dock->getID()) : s_docks.end();
	if (d == s_docks.end())
		return t;
	const Int left = (Int)((UASupplyDrop_left(dock) + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND);
	if (d->second.seen == 0 && left == 0)
		t = UA_T(L"\u041f\u043e\u0440\u043e\u0436\u043d\u044c\u043e, \u0431\u0440\u0430\u0442\u0438 \u0442\u0443\u0442 \u0431\u0456\u043b\u044c\u0448\u0435 \u043d\u0456\u0447\u043e\u0433\u043e.", L"Empty, nothing more to take here.");
	else if (d->second.seen == 0)
		t = UA_T(L"\u041f\u043e\u0440\u043e\u0436\u043d\u044c\u043e.", L"Empty.");
	else
	{
		t.format(UA_T(L"\u041b\u0438\u0448\u0438\u043b\u043e\u0441\u044f %d $: %d \u0437 %d \u044f\u0449\u0438\u043a\u0456\u0432.", L"Left: %d $, %d of %d crates."), moneyIn(d->second), d->second.seen, d->second.full);
		const UnicodeString who = carriers(d->first);
		if (who.isEmpty())
			line = UA_T(L"\u0417\u0430\u0440\u0430\u0437 \u0437\u0432\u0456\u0434\u0441\u0438 \u043d\u0456\u0445\u0442\u043e \u043d\u0435 \u0432\u043e\u0437\u0438\u0442\u044c.", L"Nobody carries from here now.");
		else
			line.format(UA_T(L"\u0412\u043e\u0437\u044f\u0442\u044c \u0437\u0432\u0456\u0434\u0441\u0438: %ls.", L"Carrying from here: %ls."), who.str());
		t.concat(L"\n");
		t.concat(line);
	}
	if (left > 0)
	{
		line.format(UA_T(L"\u041d\u043e\u0432\u0456 \u044f\u0449\u0438\u043a\u0438 \u0447\u0435\u0440\u0435\u0437 %d:%02d.", L"New crates in %d:%02d."), left / 60, left % 60);
		t.concat(L"\n");
		t.concat(line);
	}
	return t;
}

void UASupplySign_draw()
{
	if (!UAHud_on() || !TheGameLogic || !TheGameLogic->isInGame() || !TheGameLogic->getDrawIconUI() || !ThePlayerList || !TheWindowManager || !TheDisplayStringManager)
		return;
	if (TheGameLogic->getFrame() < s_frame)		// another match
		UASupplySign_reset();
	s_frame = TheGameLogic->getFrame();
	const UnsignedInt ms = timeGetTime();
	if (ms - s_lookMs >= LOOK_MS)
	{
		s_lookMs = ms;
		look();
	}
	UASupplyDrop_draw();
	const Object *under = hovered();
	const Bool carrying = chosen().carriers > 0;
	if (!under && !carrying && ms - s_refusedMs >= REFUSED_MS)
		return;
	s_used = 0;
	TheDisplay->beginBatch();
	const ObjectID main = under ? under->getID() : INVALID_ID;
	for (const std::pair<const ObjectID, Dock>& d : s_docks)
		if (d.second.here && d.first != main && (carrying || (d.first == s_refused && ms - s_refusedMs < REFUSED_MS)))
			plate(d.first, d.second, FALSE, ms);
	const std::map<ObjectID, Dock>::const_iterator d = s_docks.find(main);
	if (d != s_docks.end())
		plate(d->first, d->second, TRUE, ms);
	TheDisplay->endBatch();
}

void UASupplySign_under( const Object *obj ) { s_under = stockOf(obj) ? obj->getID() : INVALID_ID; }

void UASupplySign_reset()
{
	s_docks.clear();
	s_trips.clear();
	s_marks.clear();
	s_refused = s_under = INVALID_ID;
	s_lookMs = s_refusedMs = 0;
	if (TheDisplayStringManager)
		for (DisplayString *&d : s_texts)
			if (d)
			{
				TheDisplayStringManager->freeDisplayString(d);
				d = nullptr;
			}
}

const std::vector<UASupplyMark>& UASupplySign_marks() { return s_marks; }

const wchar_t *UASupplySign_word()
{
	if (!TheInGameUI || TheInGameUI->getGUICommand() || TheInGameUI->isInForceAttackMode() || TheInGameUI->isInForceMoveToMode())
		return nullptr;
	const Object *dock = hovered();
	switch (dock ? stateFor(dock, chosen()) : NOTHING)
	{
		case TAKE:			return UA_T(L"\u0417\u0430\u0431\u0440\u0430\u0442\u0438 \u044f\u0449\u0438\u043a\u0438", L"Take crates");
		case EMPTY:			return UA_T(L"\u041f\u043e\u0440\u043e\u0436\u043d\u044c\u043e", L"Empty");
		case THEIRS:		return UA_T(L"\u0427\u0443\u0436\u0438\u0439 \u0441\u043a\u043b\u0430\u0434", L"Not yours");
		case BUSY:			return UA_T(L"\u0421\u043f\u0435\u0440\u0448\u0443 \u0432\u0438\u0441\u0430\u0434\u0438 \u043b\u044e\u0434\u0435\u0439", L"Unload the men first");
		case LOADED:		return UA_T(L"\u0412\u0436\u0435 \u043f\u043e\u0432\u043d\u0438\u0439", L"Already full");
		case SOME:			return UA_T(L"\u041d\u0435 \u0432\u0441\u0456 \u0432\u043e\u0437\u044f\u0442\u044c \u044f\u0449\u0438\u043a\u0438", L"Not all of them carry crates");
		case NOT_CARRIER:	return UA_T(L"\u041d\u0435 \u0432\u043e\u0437\u0438\u0442\u044c \u044f\u0449\u0438\u043a\u0438", L"Doesn't carry crates");
		default:			return nullptr;
	}
}

Bool UASupplySign_refuses( const Object *dock )
{
	if (!UAHud_on() || !stockOf(dock) || TheInGameUI->isInForceAttackMode() || TheInGameUI->isInForceMoveToMode())
		return FALSE;
	const Chosen c = chosen();
	if (c.carriers == 0 || c.carriers < c.all)			// the others may well go and stand there
		return FALSE;
	const Dockable state = stateFor(dock, c);
	return state == EMPTY || state == THEIRS || state == BUSY;
}

void UASupplySign_refuse( const Object *dock )
{
	const UnsignedInt ms = timeGetTime();
	const Bool again = s_refused == dock->getID() && ms - s_refusedMs < 3000;		// an impatient hand gets the red edge, not the same line ten times
	const Dockable state = stateFor(dock, chosen());
	s_refused = dock->getID();
	s_refusedMs = ms;
	TheAudio->addAudioEvent(&TheAudio->getMiscAudio()->m_noCanDoSound);
	if (again)
		return;
	if (state != EMPTY)
	{
		UAFeed_say(UAFEED_MONEY, FALSE, UnicodeString(state == BUSY ? UA_T(L"\u0423\u0441\u0435\u0440\u0435\u0434\u0438\u043d\u0456 \u043b\u044e\u0434\u0438: \u0432\u0438\u0441\u0430\u0434\u0438 \u0457\u0445, \u0442\u043e\u0434\u0456 \u0432\u0456\u0437\u044c\u043c\u0435 \u044f\u0449\u0438\u043a\u0438", L"There are men inside: unload them, then it takes crates")
			: UA_T(L"\u0426\u0435 \u0447\u0443\u0436\u0438\u0439 \u0441\u043a\u043b\u0430\u0434, \u0437\u0432\u0456\u0434\u0441\u0438 \u043d\u0435 \u0432\u0456\u0437\u044c\u043c\u0435\u0448", L"This dock is not yours, nothing to take here")));
		return;
	}
	const Dock *best = nullptr;
	Real least = 0.0f;
	for (const std::pair<const ObjectID, Dock>& d : s_docks)
	{
		if (!d.second.here || d.second.seen == 0)
			continue;
		const Real way = sqr(d.second.at.x - dock->getPosition()->x) + sqr(d.second.at.y - dock->getPosition()->y);
		if (!best || way < least)
		{
			best = &d.second;
			least = way;
		}
	}
	if (best && TheRadar)
		TheRadar->createEvent(&best->at, RADAR_EVENT_INFORMATION);
	UAFeed_say(UAFEED_MONEY, FALSE, UnicodeString(best ? UA_T(L"\u0421\u043a\u043b\u0430\u0434 \u043f\u043e\u0440\u043e\u0436\u043d\u0456\u0439. \u041d\u0430\u0439\u0431\u043b\u0438\u0436\u0447\u0438\u0439 \u0437 \u044f\u0449\u0438\u043a\u0430\u043c\u0438 \u0431\u043b\u0438\u043c\u0430\u0454 \u043d\u0430 \u043c\u0456\u043d\u0456\u043a\u0430\u0440\u0442\u0456", L"This dock is empty. The nearest one with crates blinks on the minimap")
		: UA_T(L"\u0421\u043a\u043b\u0430\u0434 \u043f\u043e\u0440\u043e\u0436\u043d\u0456\u0439, \u0456\u043d\u0448\u0438\u0445 \u0437 \u044f\u0449\u0438\u043a\u0430\u043c\u0438 \u043d\u0435 \u043b\u0438\u0448\u0438\u043b\u043e\u0441\u044f", L"This dock is empty and no other has crates left")));
}
