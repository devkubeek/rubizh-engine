#pragma once

#include "Common/INI.h"
#include "GameClient/GameText.h"
#include "GameClient/UALang.h"

// UA build: a text of an INI file that remembers its label, so that it follows the language of the settings.
// Reads like a UnicodeString. Fills a field with { "DisplayName", UALabelText::parse, nullptr, offsetof(...) }.
class UALabelText
{
public:
	const UnicodeString &get() const
	{
		if (m_english != UALang_english())
		{
			m_english = UALang_english();
			Bool there = FALSE;
			const UnicodeString now = m_label.isEmpty() || !TheGameText ? UnicodeString::TheEmptyString : TheGameText->fetch(m_label, &there);
			if (there)		// a label of a map file may be gone, then the old text stays
				m_text = now;
		}
		return m_text;
	}
	operator const UnicodeString &() const { return get(); }

	/// a text without a label, the same in both languages
	void set( const UnicodeString &text ) { m_label.clear(); m_text = text; m_english = UALang_english(); }
	void clear() { set(UnicodeString::TheEmptyString); }

	static void parse( INI *ini, void * /*instance*/, void *store, const void * /*userData*/ )
	{
		UALabelText *to = (UALabelText *)store;
		to->m_label = ini->getNextToken();
		to->m_text = TheGameText->fetch(to->m_label);
		to->m_english = UALang_english();
		if (to->m_text.isEmpty())
			throw INI_INVALID_DATA;
	}

private:
	AsciiString m_label;
	mutable UnicodeString m_text;
	mutable Bool m_english = FALSE;
};
