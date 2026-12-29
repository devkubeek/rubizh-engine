// UA build: where troops have been sent, see UAWays.h.
#include "PreRTS.h"

#include <unordered_map>

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/Drawable.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Keyboard.h"
#include "GameClient/UABars.h"
#include "GameClient/UABorders.h"
#include "GameClient/UATablet.h"
#include "GameClient/UAWays.h"
#include "GameLogic/AIStateMachine.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/Pathfinder/Path.h"
#include "GameLogic/Pathfinder/PathNode.h"

float UARange_ground( float x, float y );

namespace
{
	const Real TOGETHER = 320.0f, SAME_GOAL = 260.0f, SHORTEST = 45.0f, STEP = 24.0f, FADE = 0.16f;

	struct Party
	{
		const Object *first;
		Int player, count;
		Bool attack;
		Coord2D from, goal, sum, goals;
		ObjectID target;
	};
	std::vector<Party> s_squads;
	std::unordered_map<ObjectID, Coord2D> s_seenAt;		// a target that went out of sight stays where it was seen last
	std::vector<UAWay> s_ways;
	Real s_power = 0.0f;
	UnsignedInt s_ms = 0, s_frame = 0;

	Coord2D flat( const Coord3D& at )
	{
		Coord2D p;
		p.x = at.x;
		p.y = at.y;
		return p;
	}
	Real apart( const Coord2D& a, const Coord2D& b ) { return hypotf(a.x - b.x, a.y - b.y); }

	/// FALSE: it has no order, or not one that a player gave
	Bool orderOf( const Object *obj, Bool own, Coord2D *goal, Bool *attack, ObjectID *target )
	{
		AIUpdateInterface *ai = const_cast<Object *>(obj)->getAIUpdateInterface();
		if (!ai || ai->getLastCommandSource() != CMD_FROM_PLAYER)
			return FALSE;
		*target = INVALID_ID;
		*attack = FALSE;
		Bool atThing = FALSE;
		switch (ai->getCurrentStateID())
		{
			case AI_MOVE_TO: case AI_MOVE_AND_EVACUATE: case AI_MOVE_AND_EVACUATE_AND_EXIT: case AI_MOVE_AND_TIGHTEN:
				break;
			case AI_FOLLOW_PATH:		// a route laid with Alt, or a column: the goal of the machine is only the next point of it
			{
				const Coord3D *last = nullptr;
				for (Int i = max(0, ai->friend_getCurrentGoalPathIndex()); const Coord3D *p = ai->friend_getGoalPathPosition(i); ++i)
					last = p;
				if (!last)
					return FALSE;
				*goal = flat(*last);
				return TRUE;
			}
			case AI_ATTACK_MOVE_TO: case AI_ATTACK_POSITION:
				*attack = TRUE;
				break;
			case AI_ATTACK_OBJECT: case AI_FORCE_ATTACK_OBJECT: case AI_ATTACK_AND_FOLLOW_OBJECT:
				*attack = atThing = TRUE;
				break;
			case AI_ENTER: case AI_GET_REPAIRED:
				atThing = TRUE;
				break;
			case AI_DOCK:
				if (obj->isKindOf(KINDOF_HARVESTER))		// goes to and fro by itself
					return FALSE;
				atThing = TRUE;
				break;
			default:
				return FALSE;
		}
		if (!atThing)
		{
			*goal = flat(*ai->getGoalPosition());
			return goal->x > 1.0f || goal->y > 1.0f;
		}
		const Object *thing = ai->getGoalObject();
		if (!thing || thing->isEffectivelyDead())
			return FALSE;
		*target = thing->getID();
		const std::unordered_map<ObjectID, Coord2D>::iterator known = s_seenAt.find(*target);
		if (!*attack || UATablet_sees(thing))
		{
			*goal = flat(*thing->getPosition());
			if (*attack)
				s_seenAt[*target] = *goal;
			return TRUE;
		}
		if (known == s_seenAt.end())
			return FALSE;
		*goal = known->second;
		return TRUE;
	}

	/// the way that the first one drives, from the middle of the squad on
	void wayOf( const Party& q, std::vector<Coord2D>& out )
	{
		out.clear();
		out.push_back(q.from);
		AIUpdateInterface *ai = const_cast<Object *>(q.first)->getAIUpdateInterface();
		Path *path = q.first->isKindOf(KINDOF_AIRCRAFT) ? nullptr : ai->getPath();
		std::vector<Coord2D> nodes;
		for (const PathNode *n = path ? path->getFirstNode() : nullptr; n && nodes.size() < 200; n = n->getNextOptimized())
			nodes.push_back(flat(*n->getPosition()));
		if (ai->getCurrentStateID() == AI_FOLLOW_PATH)
		{
			if (nodes.empty())
				nodes.push_back(q.from);
			for (Int i = max(0, ai->friend_getCurrentGoalPathIndex()); const Coord3D *p = ai->friend_getGoalPathPosition(i); ++i)
				nodes.push_back(flat(*p));
		}
		// what it has behind it is left out
		size_t next = 1;
		Real nearest = 1e9f;
		for (size_t i = 0; i + 1 < nodes.size(); ++i)
		{
			const Real dx = nodes[i + 1].x - nodes[i].x, dy = nodes[i + 1].y - nodes[i].y, len2 = max(1.0f, dx * dx + dy * dy);
			const Real t = clamp(0.0f, ((q.from.x - nodes[i].x) * dx + (q.from.y - nodes[i].y) * dy) / len2, 1.0f);
			Coord2D p;
			p.x = nodes[i].x + dx * t;
			p.y = nodes[i].y + dy * t;
			const Real d = apart(p, q.from);
			if (d < nearest)
			{
				nearest = d;
				next = i + 1;
			}
		}
		for (size_t i = next; i + 1 < nodes.size(); ++i)
			if (apart(nodes[i], out.back()) > 30.0f && apart(nodes[i], q.goal) > 60.0f)
				out.push_back(nodes[i]);
		out.push_back(q.goal);
		// corners are cut twice, or the line looks like a broken wire
		for (Int round = 0; round < 2 && out.size() > 2; ++round)
		{
			std::vector<Coord2D> soft;
			soft.push_back(out.front());
			for (size_t i = 0; i + 1 < out.size(); ++i)
			{
				const Coord2D &a = out[i], &b = out[i + 1];
				const Real cut = min(0.25f, 70.0f / max(1.0f, apart(a, b)));
				Coord2D p;
				if (i)
				{
					p.x = a.x + (b.x - a.x) * cut;
					p.y = a.y + (b.y - a.y) * cut;
					soft.push_back(p);
				}
				if (i + 2 < out.size())
				{
					p.x = b.x + (a.x - b.x) * cut;
					p.y = b.y + (a.y - b.y) * cut;
					soft.push_back(p);
				}
			}
			soft.push_back(out.back());
			out.swap(soft);
		}
	}

	UABorderLine::Point onGround( Real x, Real y )
	{
		const UABorderLine::Point p = { x, y, UARange_ground(x, y) };
		return p;
	}

	void mark( std::vector<UABorderLine>& lines, const UAWay& w, UABorderLine::Colour colour, Real strong )
	{
		const Coord2D end = w.at.back();
		UABorderLine ring;
		ring.colour = colour;
		ring.strong = strong;
		const Real size = w.attack ? 17.0f : 11.0f;
		const Int parts = 20;
		for (Int i = 0; i < parts; ++i)
			ring.at.push_back(onGround(end.x + size * cosf(2.0f * PI * i / parts), end.y + size * sinf(2.0f * PI * i / parts)));
		lines.push_back(ring);
		for (Int i = 0; i < 4 && w.attack; ++i)		// a sight
		{
			const Real c = cosf(0.5f * PI * i), s = sinf(0.5f * PI * i);
			UABorderLine tick;
			tick.colour = colour;
			tick.strong = strong;
			tick.closed = false;
			tick.at.push_back(onGround(end.x + c * size * 0.55f, end.y + s * size * 0.55f));
			tick.at.push_back(onGround(end.x + c * size * 1.5f, end.y + s * size * 1.5f));
			lines.push_back(tick);
		}
	}
}

void UAWays_find( std::vector<UAWay>& out, Bool friends, Bool onlySelected )
{
	out.clear();
	Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (!me || !TheGameLogic || !me->isPlayerActive() || me->isPlayerObserver())
		return;
	if (TheGameLogic->getFrame() < s_frame)		// another match
		s_seenAt.clear();
	s_frame = TheGameLogic->getFrame();
	s_squads.clear();
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		const Player *owner = obj->getControllingPlayer();
		const Bool own = owner == me;
		if (!own && (!friends || !owner || owner->getPlayerType() != PLAYER_HUMAN || !owner->getDefaultTeam() || me->getRelationship(owner->getDefaultTeam()) != ALLIES))
			continue;
		if (obj->isEffectivelyDead() || obj->getContainedBy() || UABars_troopOf(obj) == UATROOP_NONE)
			continue;
		if (onlySelected && (!obj->getDrawable() || !obj->getDrawable()->isSelected()))
			continue;
		Party q = {};
		if (!orderOf(obj, own, &q.goal, &q.attack, &q.target))
			continue;
		q.first = obj;
		q.player = owner->getPlayerIndex();
		q.from = flat(*obj->getPosition());
		Party *mine = nullptr;
		for (Party& s : s_squads)
			if (s.player == q.player && s.attack == q.attack && s.target == q.target && apart(s.goal, q.goal) < SAME_GOAL && apart(s.from, q.from) < TOGETHER)
			{
				mine = &s;
				break;
			}
		if (!mine)
		{
			s_squads.push_back(q);
			mine = &s_squads.back();
		}
		++mine->count;
		mine->sum.x += q.from.x;
		mine->sum.y += q.from.y;
		mine->goals.x += q.goal.x;
		mine->goals.y += q.goal.y;
	}
	for (Party& q : s_squads)
	{
		q.from.x = q.sum.x / q.count;
		q.from.y = q.sum.y / q.count;
		q.goal.x = q.goals.x / q.count;
		q.goal.y = q.goals.y / q.count;
		if (apart(q.from, q.goal) < SHORTEST)
			continue;
		out.push_back(UAWay());
		UAWay& w = out.back();
		w.player = q.player;
		w.attack = q.attack;
		w.count = q.count;
		wayOf(q, w.at);
	}
}

void UAWays_lines( std::vector<UABorderLine>& lines )
{
	const UnsignedInt ms = timeGetTime();
	const Real passed = min(0.1f, (ms - s_ms) * 0.001f);
	s_ms = ms;
	GameWindow *focus = TheWindowManager ? TheWindowManager->winGetFocus() : nullptr;
	const Bool typing = focus && BitIsSet(focus->winGetStyle(), GWS_ENTRY_FIELD);
	const Bool held = TheKeyboard && TheKeyboard->isAlt() && !typing;
	s_power = held ? min(1.0f, s_power + passed / FADE) : max(0.0f, s_power - passed / FADE);
	for (Int pass = 0; pass < 2; ++pass)		// all of them faintly, the selected ones clearly over them
	{
		if (pass == 0 && s_power <= 0.0f)
			continue;
		UAWays_find(s_ways, FALSE, pass == 1);
		const Real strong = pass ? 0.9f : 0.55f * s_power;
		for (const UAWay& w : s_ways)
		{
			const UABorderLine::Colour colour = w.attack ? UABorderLine::TIGHT : UABorderLine::FREE;		// red belongs to the enemy, his reach is red under Alt too
			UABorderLine line;
			line.closed = false;
			line.dashed = w.attack;
			line.colour = colour;
			line.strong = strong;
			// even steps, so that the line lies on the ground and the dashes are alike; it ends at the mark
			Real length = 0.0f;
			for (size_t i = 0; i + 1 < w.at.size(); ++i)
				length += apart(w.at[i], w.at[i + 1]);
			length -= w.attack ? 17.0f : 11.0f;
			// steps are counted from the goal: the dashes stand still while the squad drives
			Real skip = fmodf(length, 2.0f * STEP), walked = 0.0f;
			line.at.push_back(onGround(w.at[0].x, w.at[0].y));
			Real wanted = skip > 1.0f ? skip : STEP;
			for (size_t i = 0; i + 1 < w.at.size(); ++i)
			{
				const Real piece = apart(w.at[i], w.at[i + 1]);
				while (wanted <= min(walked + piece, length) + 0.01f && piece > 0.0f)
				{
					const Real t = (wanted - walked) / piece;
					line.at.push_back(onGround(w.at[i].x + (w.at[i + 1].x - w.at[i].x) * t, w.at[i].y + (w.at[i + 1].y - w.at[i].y) * t));
					wanted += STEP;
				}
				walked += piece;
			}
			lines.push_back(line);
			mark(lines, w, colour, strong);
		}
	}
}
