#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/file.h"
#include "Common/FileSystem.h"
#include "GameClient/UALang.h"

#include <string>
#include <string_view>
#include <unordered_map>

namespace
{
	const struct { const char *code, *pictures; const wchar_t *name; } LANGUAGES[UALANG_COUNT] =
	{
		{ "uk", "", L"\u0423\u043a\u0440\u0430\u0457\u043d\u0441\u044c\u043a\u0430" },
		{ "en", "_En", L"English" },
		{ "de", "_De", L"Deutsch" },
		{ "fr", "_Fr", L"Fran\u00e7ais" },
		{ "pl", "_Pl", L"Polski" },
		{ "es", "_Es", L"Espa\u00f1ol" },
		{ "pt", "_Pt", L"Portugu\u00eas (Brasil)" },
		{ "tr", "_Tr", L"T\u00fcrk\u00e7e" },
	};

	/// found without making a string of what is asked for: UA_T runs many times in every picture
	struct Hash
	{
		using is_transparent = void;
		size_t operator()( std::wstring_view text ) const { return std::hash<std::wstring_view>()(text); }
	};
	typedef std::unordered_map<std::wstring, std::wstring, Hash, std::equal_to<>> Table;
	Table s_tables[UALANG_COUNT];		// never emptied, so texts given away stay
	bool s_read[UALANG_COUNT];

	AsciiString fileOf( Int language )
	{
		AsciiString name;
		name.format("Data\\Lang\\%s.txt", LANGUAGES[language].code);
		return name;
	}

	/// UTF-8, "\n" of two letters is a new line; no language here needs more than 16 bits for a letter
	std::wstring wide( const char *from, const char *to )
	{
		std::wstring out;
		while (from < to)
		{
			const unsigned char c = (unsigned char)*from++;
			if (c == '\\' && from < to && *from == 'n')
			{
				out += L'\n';
				++from;
			}
			else if (c < 0x80)
				out += (wchar_t)c;
			else if (c < 0xe0 && from < to)
				out += (wchar_t)((c & 0x1f) << 6 | (*from++ & 0x3f));
			else if (c < 0xf0 && from + 1 < to)
			{
				out += (wchar_t)((c & 0x0f) << 12 | (from[0] & 0x3f) << 6 | (from[1] & 0x3f));
				from += 2;
			}
		}
		return out;
	}

	void read( Int language )
	{
		if (s_read[language] || !TheFileSystem)
			return;
		s_read[language] = true;
		File *file = TheFileSystem->openFile(fileOf(language).str(), File::READ | File::BINARY);
		if (!file)
			return;
		const Int size = file->size();
		char *all = file->readEntireAndClose();
		if (!all)
			return;
		for (const char *line = all, *end = all + size; line < end; )
		{
			const char *stop = line, *middle = nullptr;
			for (; stop < end && *stop != '\n'; ++stop)
				if (*stop == '\t' && !middle)
					middle = stop;
			const char *last = stop > line && stop[-1] == '\r' ? stop - 1 : stop;
			if (middle && middle > line && middle + 1 < last && *line != '#')
				s_tables[language].emplace(wide(line, middle), wide(middle + 1, last));
			line = stop + 1;
		}
		delete [] all;
	}
}

const char *UALang_code( Int language ) { return LANGUAGES[language].code; }
const char *UALang_pictures( Int language ) { return LANGUAGES[language].pictures; }
const wchar_t *UALang_name( Int language ) { return LANGUAGES[language].name; }

Bool UALang_there( Int language )
{
	return language <= UALANG_EN || (TheFileSystem && TheFileSystem->doesFileExist(fileOf(language).str()));
}

Int UALang_listed( Int place )
{
	for (Int i = 0; i < UALANG_COUNT; ++i)
		if (UALang_there(i) && place-- == 0)
			return i;
	return -1;
}

Int UALang_byCode( const char *code )
{
	for (Int i = 0; i < UALANG_COUNT; ++i)
		if (stricmp(code, LANGUAGES[i].code) == 0)
			return UALang_there(i) ? i : -1;
	return -1;
}

const wchar_t *UALang_from( const wchar_t *english )
{
	const Int language = UALang_flag();
	if (language <= UALANG_EN || !english || !*english)
		return english;
	read(language);
	Table &table = s_tables[language];
	const std::wstring_view text(english);
	Table::const_iterator found = table.find(text);
	if (found != table.end())
		return found->second.c_str();

	// "Barracks (&B)": the file has the words alone, the key stays the same in every language
	const size_t key = text.size() > 4 && text[text.size() - 1] == L')' ? text.rfind(L"(&") : std::wstring_view::npos;
	if (key == std::wstring_view::npos || key + 4 != text.size())
		return english;
	size_t words = key;
	while (words > 0 && text[words - 1] == L' ')
		--words;
	found = table.find(text.substr(0, words));
	if (found == table.end())
		return english;
	std::wstring whole = found->second;
	whole += text.substr(words);
	return table.emplace(std::wstring(text), whole).first->second.c_str();
}
