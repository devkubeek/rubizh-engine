// UA build, Rubizh map: the player gives his infantry a tactic, see UATacticsAim.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/UnicodeString.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Mouse.h"
#include "GameClient/UABorders.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UARange.h"
#include "GameClient/UATacticsAim.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/UAAmbush.h"
#include "GameLogic/UATactics.h"

namespace
{
	const Real DRAG = 30.0f;													///< so far beside the way to the enemy the pointer chooses the side
	const UnsignedInt THINK = 150, SHOWN = 1600;			///< ms between two looks for the better side; the sent order stays on the ground
	const Real WIDE = 4.0f;

	Bool s_held = FALSE;
	Coord3D s_at;																			///< where the button went down
	ObjectID s_target = INVALID_ID;
	Int s_best = 1;
	UnsignedInt s_thought = 0, s_sentTime = 0;
	std::vector<Coord3D> s_sent;

	Bool ground( const ICoord2D& mouse, Coord3D *at ) { return TheTacticalView && TheTacticalView->screenToTerrain(&mouse, at); }

	std::vector<Object *> men()
	{
		std::vector<Object *> out;
		const DrawableList *all = TheInGameUI ? TheInGameUI->getAllSelectedLocalDrawables() : nullptr;
		if (all)
			for (const Drawable *d : *all)
				if (d && d->getObject() && UATactics_fits(d->getObject()))
					out.push_back(const_cast<Object *>(d->getObject()));
		return out;
	}

	Bool middle( Coord3D *at )
	{
		const std::vector<Object *> all = men();
		at->zero();
		for (const Object *m : all)
		{
			at->x += m->getPosition()->x / all.size();
			at->y += m->getPosition()->y / all.size();
		}
		return !all.empty();
	}

	/// the enemy under the pointer
	ObjectID enemyAt( const ICoord2D& mouse )
	{
		const Drawable *d = TheTacticalView->pickDrawable(&mouse, FALSE, PICK_TYPE_SELECTABLE);
		const Object *obj = d ? d->getObject() : nullptr;
		const Player *me = ThePlayerList->getLocalPlayer();
		return obj && me && UAHud_side(me) != 0 && UAHud_sideOfObject(obj) == 3 - UAHud_side(me) && !obj->isEffectivelyDead() ? obj->getID() : INVALID_ID;
	}

	/// which way round the drag means, seen from the squad; 0 = the squad chooses
	Int dragged( const Coord3D& from, const Coord3D& pointer )
	{
		const Real dx = s_at.x - from.x, dy = s_at.y - from.y, d = max(1.0f, sqrtf(dx * dx + dy * dy));
		const Real across = ((pointer.y - s_at.y) * dx - (pointer.x - s_at.x) * dy) / d;
		return !s_held || fabsf(across) < DRAG ? 0 : across > 0.0f ? 1 : -1;
	}

	UABorderLine::Point point( Real x, Real y ) { return { x, y, UARange_ground(x, y) }; }

	/// an arrow on the ground along these points
	void arrow( std::vector<UABorderLine>& lines, const std::vector<Coord3D>& way, UABorderLine::Colour colour, Real strong )
	{
		std::vector<Coord2D> fine;
		for (size_t i = 1; i < way.size(); ++i)
		{
			// a round line through the corners
			const Coord3D &a = way[i > 1 ? i - 2 : 0], &b = way[i - 1], &c = way[i], &d = way[min(i + 1, way.size() - 1)];
			for (Int k = 0; k < 10; ++k)
			{
				const Real t = k / 10.0f;
				Coord2D p;
				p.x = 0.5f * (2.0f * b.x + t * (c.x - a.x + t * (2.0f * a.x - 5.0f * b.x + 4.0f * c.x - d.x + t * (3.0f * b.x - a.x - 3.0f * c.x + d.x))));
				p.y = 0.5f * (2.0f * b.y + t * (c.y - a.y + t * (2.0f * a.y - 5.0f * b.y + 4.0f * c.y - d.y + t * (3.0f * b.y - a.y - 3.0f * c.y + d.y))));
				fine.push_back(p);
			}
		}
		if (fine.size() < 4)
			return;
		Coord2D last;
		last.x = way.back().x;
		last.y = way.back().y;
		fine.push_back(last);
		lines.emplace_back();
		UABorderLine& l = lines.back();
		l.colour = colour;
		l.strong = strong;
		std::vector<UABorderLine::Point> left, right;
		for (size_t i = 0; i < fine.size(); ++i)
		{
			const Coord2D &a = fine[i ? i - 1 : 0], &b = fine[min(i + 1, fine.size() - 1)];
			const Real size = max(0.01f, sqrtf(sqr(b.x - a.x) + sqr(b.y - a.y))), nx = -(b.y - a.y) / size, ny = (b.x - a.x) / size;
			const size_t rest = fine.size() - 1 - i;
			const Real w = rest == 0 ? 0.3f : rest < 4 ? 3.2f * WIDE * rest / 3.0f : WIDE;
			left.push_back(point(fine[i].x + nx * w, fine[i].y + ny * w));
			right.push_back(point(fine[i].x - nx * w, fine[i].y - ny * w));
		}
		l.at = left;
		l.at.insert(l.at.end(), right.rbegin(), right.rend());
	}

	void ring( std::vector<UABorderLine>& lines, const Coord3D& at, Real radius, UABorderLine::Colour colour, Real strong )
	{
		lines.emplace_back();
		UABorderLine& l = lines.back();
		l.colour = colour;
		l.strong = strong;
		for (Int i = 0; i < 36; ++i)
			l.at.push_back(point(at.x + radius * cosf(i * PI / 18.0f), at.y + radius * sinf(i * PI / 18.0f)));
	}
}

Int UATacticsAim_men() { return (Int)men().size(); }

Int UATacticsAim_now()
{
	// machines alone: the button is lit when all of them have the order
	const DrawableList *all = men().empty() && TheInGameUI ? TheInGameUI->getAllSelectedLocalDrawables() : nullptr;
	if (all)
	{
		Bool any = FALSE;
		for (const Drawable *d : *all)
			if (d && d->getObject() && UAAmbush_fits(d->getObject()))
			{
				any = TRUE;
				if (!UAAmbush_holds(d->getObject()))
					return UATACTIC_NONE;
			}
		return any ? (Int)UATACTIC_HOLD : (Int)UATACTIC_NONE;
	}
	Int kind = UATACTIC_NONE;
	for (const Object *m : men())
	{
		const Int k = UATactics_of(m);
		if (kind != UATACTIC_NONE && k != kind)
			return UATACTIC_NONE;
		kind = k;
	}
	return kind;
}

void UATacticsAim_order( Int kind, ObjectID target, const Coord3D *at, Int side )
{
	GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_UA_SHOP);
	Coord3D nowhere;
	nowhere.zero();
	msg->appendIntegerArgument(UATACTIC_ORDER + kind);
	msg->appendObjectIDArgument(target);
	msg->appendLocationArgument(at ? *at : nowhere);
	msg->appendIntegerArgument(side);
}

void UATacticsAim_drop()
{
	s_held = FALSE;
	s_target = INVALID_ID;
	s_thought = 0;
}

void UATacticsAim_press( const ICoord2D& mouse )
{
	UATacticsAim_drop();
	if (!ground(mouse, &s_at))
		return;
	s_target = enemyAt(mouse);
	if (const Object *foe = TheGameLogic->findObjectByID(s_target))
		s_at = *foe->getPosition();
	s_held = TRUE;
}

Bool UATacticsAim_release( const ICoord2D& mouse )
{
	Coord3D pointer, from;
	if (!s_held || !middle(&from) || !ground(mouse, &pointer))
		return FALSE;
	const Int side = dragged(from, pointer);
	UATacticsAim_order(UATACTIC_ASSAULT, s_target, &s_at, side);
	UATactics_ways(from, s_at, side ? side : UATactics_bestSide(from, s_at), s_sent);
	s_sentTime = timeGetTime();
	UATacticsAim_drop();
	return TRUE;
}

void UATacticsAim_lines( std::vector<UABorderLine>& lines )
{
	if (!UATactics_on())
		return;
	const UnsignedInt now = timeGetTime();
	if (!s_sent.empty())
	{
		if (now - s_sentTime > SHOWN)
			s_sent.clear();
		else
			arrow(lines, s_sent, UABorderLine::FREE, 0.9f * (1.0f - (Real)(now - s_sentTime) / SHOWN));
	}
	if (!UAHud_aimsAssault() || !TheMouse || !TheMouse->getMouseStatus())
		return;
	Coord3D at, from;
	const ICoord2D mouse = TheMouse->getMouseStatus()->pos;
	if (!ground(mouse, &at) || !middle(&from))
		return;
	ObjectID target = s_held ? s_target : enemyAt(mouse);
	const Object *foe = TheGameLogic->findObjectByID(target);
	const Coord3D goal = s_held ? s_at : foe ? *foe->getPosition() : at;
	Int side = dragged(from, at);
	if (side == 0)
	{
		if (s_thought == 0 || now - s_thought > THINK)
		{
			s_thought = max(1u, (unsigned)now);
			s_best = UATactics_bestSide(from, goal);
		}
		side = s_best;
	}
	std::vector<Coord3D> way;
	UATactics_ways(from, goal, -side, way);
	arrow(lines, way, UABorderLine::PLAIN, 0.35f);							// the other way, if he drags there
	UATactics_ways(from, goal, side, way);
	arrow(lines, way, UABorderLine::FREE, 1.0f);
	ring(lines, goal, foe ? max(18.0f, foe->getGeometryInfo().getBoundingCircleRadius() + 6.0f) : 16.0f, foe ? UABorderLine::SHUT : UABorderLine::TIGHT, 1.0f);
}

void UATacticsAim_words( UnicodeString *words )
{
	*words = UnicodeString(s_held ? UA_T(L"\u0422\u044f\u0433\u043d\u0438 \u0432\u0431\u0456\u043a: \u0437\u0432\u0456\u0434\u0442\u0438 \u043e\u0431\u0456\u0439\u0434\u0443\u0442\u044c", L"Drag aside: they will go round that way")
		: UA_T(L"\u041a\u043b\u0430\u0446\u043d\u0438 \u043d\u0430 \u0432\u043e\u0440\u043e\u0433\u0430. \u041f\u043e\u0442\u044f\u0433\u043d\u0438 \u0432\u0431\u0456\u043a: \u0437 \u0446\u044c\u043e\u0433\u043e \u0431\u043e\u043a\u0443 \u043e\u0431\u0456\u0439\u0434\u0443\u0442\u044c", L"Click the enemy. Drag aside: they go round on that side"));
}
