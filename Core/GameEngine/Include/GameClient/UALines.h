// UA build: lines of text of a window that is drawn anew in every picture. Each place in it has a number, its string is made once.
#pragma once

#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/GameWindowManager.h"

#include <map>

class UALines
{
public:
	enum Face { PLAIN, BOLD, TITLE };

	/// one line in the middle of the height of r; size: pixels on this screen; align -1 left, 0 middle, 1 right. Too long: it loses its end.
	/// Returns its width
	Int draw( Int place, const UnicodeString& t, Real size, Face face, const IRegion2D& r, Int align, Color c, Color shade = GameMakeColor(0, 0, 0, 220) )
	{
		Line& l = m_lines[place];
		if (!l.string)
			l.string = TheDisplayStringManager->newDisplayString();
		const Int points = max(8, (Int)(0.75f * size + 0.5f)), room = r.hi.x - r.lo.x;
		GameFont *font = TheWindowManager->winFindFont(face == TITLE ? "UAOswald" : face == BOLD ? "UAInterBold" : "UAInter", points, FALSE);
		if (!font)
			return 0;
		if (l.string->getFont() != font || l.room != room || l.asked.compare(t) != 0)
		{
			l.asked = t;
			l.room = room;
			l.string->setFont(font);
			l.string->setText(t);
			UnicodeString part;
			for (Int n = t.getLength() - 1; n > 1 && l.string->getWidth() > room; --n)
			{
				part.format(L"%.*ls.", n, t.str());
				l.string->setText(part);
			}
		}
		Int w, h;
		l.string->getSize(&w, &h);
		l.string->draw(align < 0 ? r.lo.x : align > 0 ? r.hi.x - w : (r.lo.x + r.hi.x - w) / 2, (r.lo.y + r.hi.y - h) / 2, c, shade);
		return w;
	}

	void clear()
	{
		for (auto& l : m_lines)
			if (l.second.string)
				TheDisplayStringManager->freeDisplayString(l.second.string);
		m_lines.clear();
	}

private:
	struct Line { DisplayString *string = nullptr; UnicodeString asked; Int room = -1; };
	std::map<Int, Line> m_lines;
};
