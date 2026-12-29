#pragma once

// UA build: the language of the texts and, apart from it, the one of the voices. Read at the start (UASettings_load); the settings
// change it outside of a match (UASettings_applyLanguage): windows are made again, names of units follow (UALabelText),
// pictures with letters exchange with their twins. So never keep a text: no static with UA_T or a fetched label.
// Only what is seen or heard on this computer depends on it: never compare such a text, never send it to other players and never
// use it in the logic of the match. So friends with different languages play together.
//
// A text in the code:   UA_T(L"<Ukrainian as \u04xx>", L"<English>")   gives the one to show.
//   - the same placeholders (%d, %ls) in the same order in both;
//   - English is often longer: leave room;
//   - not in a table outside of a function: it would be filled before the language is known.
// Texts with a label (windows, units): Ukrainian in generals.csf, English in generals_en.csf, see tools/language.
// Every other language is one file, Data\Lang\<code>.txt, a line is English, TAB, translation: the English text is the key of both kinds.
// What it lacks is shown in English.

enum UALanguage
{
	UALANG_UK,
	UALANG_EN,
	UALANG_DE,
	UALANG_FR,
	UALANG_PL,
	UALANG_ES,
	UALANG_PT,		///< as in Brazil
	UALANG_TR,
	UALANG_COUNT
};

/// what Options.ini and the files call it: "uk", "en", "de"
const char *UALang_code( Int language );
/// the end of the names of its pictures: "_De"; empty for Ukrainian
const char *UALang_pictures( Int language );
/// its own name for itself
const wchar_t *UALang_name( Int language );
/// -1 = no such language here: unknown code or no file in the package
Int UALang_byCode( const char *code );
/// is there anything to show it with
Bool UALang_there( Int language );
/// the languages to choose from: the one at this place of the list, -1 = the list is over
Int UALang_listed( Int place );

/// Only UASettings.cpp writes these two.
inline Int &UALang_flag()
{
	static Int s_language = UALANG_UK;
	return s_language;
}
inline Bool &UALang_voiceFlag()
{
	static Bool s_english = FALSE;
	return s_english;
}

inline Int UALang_now() { return UALang_flag(); }
/// anything but Ukrainian: sizes and pictures made for English serve all the others
inline bool UALang_english() { return UALang_flag() != UALANG_UK; }
/// the voices, Ukrainian or English, whatever the texts are. Can change during a match: ask when a line starts
inline Bool UALang_englishVoice() { return UALang_voiceFlag(); }

/// The English text in the present language, or itself. What it gives stays valid to the end of the program.
const wchar_t *UALang_from( const wchar_t *english );

inline const wchar_t *UA_T( const wchar_t *ukrainian, const wchar_t *english )
{
	const Int language = UALang_flag();
	return language == UALANG_UK ? ukrainian : language == UALANG_EN ? english : UALang_from(english);
}
