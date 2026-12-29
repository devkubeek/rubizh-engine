#pragma once

// UA build: the language of the texts, Ukrainian or English. It is read at the start (UASettings_load) and can
// change in the settings outside of a match (UASettings_applyLanguage): windows are made again, names of units follow (UALabelText),
// pictures with letters exchange with their English twins. So never keep a text: no static with UA_T or a fetched label.
// Only what is drawn on this computer depends on it: never compare such a text, never send it to other players and never
// use it in the logic of the match. So friends with different languages play together.
//
// A text in the code:   UA_T(L"<Ukrainian as \u04xx>", L"<English>")   gives the one to show.
//   - the same placeholders (%d, %ls) in the same order in both;
//   - English is often longer: leave room;
//   - not in a table outside of a function: it would be filled before the language is known.
// Texts with a label (windows, units): Ukrainian in generals.csf, English in generals_en.csf, see tools/language.

/// TRUE = English. Only UASettings.cpp writes it.
inline bool &UALang_englishFlag()
{
	static bool s_english = false;
	return s_english;
}

inline bool UALang_english() { return UALang_englishFlag(); }

inline const wchar_t *UA_T( const wchar_t *ukrainian, const wchar_t *english )
{
	return UALang_englishFlag() ? english : ukrainian;
}
