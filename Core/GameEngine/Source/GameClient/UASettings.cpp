#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/FramePacer.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/OptionPreferences.h"
#include "Common/UAMemory.h"
#include "Common/UASpike.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/Gadget.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/MetaEvent.h"
#include "GameClient/UALang.h"
#include "GameClient/UABlood.h"
#include "GameClient/UASettings.h"
#include "GameClient/UATalk.h"
#include "GameClient/Image.h"
#include "GameClient/MapUtil.h"
#include "GameLogic/GameLogic.h"
#include "GameNetwork/NetworkInterface.h"
#include "WW3D2/rddesc.h"
#include "WW3D2/ww3d.h"

#include <algorithm>
#include <thread>
#include <vector>

static Int s_masterVolume = 100;
static Int s_grassAmount = 100;
static Int s_lean = UALEAN_DEFAULT;
static Int s_breath = UABREATH_DEFAULT;
static UAWasdMode s_wasd = UAWASD_OFF;
static Int s_nextLanguage = UALANG_UK;
static Bool s_voiceChosen = FALSE;
static AsciiString s_pauseKey;
static Int s_signalKey = UASIGNALKEY_USUAL;
static const Int s_groupUsual[UAGROUPS] = { KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9 };
static Int s_groupKeys[UAGROUPS] = { KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9 };
struct UAActionKeyRec { const char *option; Int usual; Int key; };
static UAActionKeyRec s_actions[UAACTION_COUNT] =
{
	{ "UAWorkerKey", KEY_TICK, KEY_TICK },		// the next idle builder; left of the 1, under the left hand in every layout
	{ "UATalkKey", KEY_G, KEY_G },						// held: speak to the friends (UATalk.h)
};

static Bool s_quickCast = FALSE;
static Int s_panelSet = UAPANEL_ZXCV;
static Int s_panelOwn[UAPANEL_PLACES];

static Int uaPercent( const OptionPreferences &pref, const char *name )
{
	const OptionPreferences::const_iterator it = pref.find(name);
	return it == pref.end() ? 100 : clamp<Int>(0, atoi(it->second.str()), 100);
}

static Int uaSetPercent( OptionPreferences &pref, const char *name, Int percent )
{
	percent = clamp<Int>(0, percent, 100);
	AsciiString text;
	text.format("%d", percent);
	pref[name] = text;
	return percent;
}

static Bool uaInMatch()
{
	return TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
}

static Int uaValidLimit( Int fps )
{
	return fps <= 0 || fps > UALIMIT_MAX ? UALIMIT_NONE : max<Int>(UALIMIT_MIN, fps);
}

/// keys that never can be the one, whatever the key map says
static const WideChar *uaSignalKeyNever( Int key )
{
	static const Int CAMERA[] = { KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_W, KEY_A, KEY_S, KEY_D };
	static const Int LETTERS[] = { KEY_B, KEY_C, KEY_E, KEY_F, KEY_G, KEY_H, KEY_I, KEY_J, KEY_K, KEY_L, KEY_M, KEY_N, KEY_O, KEY_P, KEY_Q, KEY_R, KEY_T, KEY_U, KEY_V, KEY_X, KEY_Y, KEY_Z };
	static const Int GAME[] = { KEY_NONE, KEY_LOST, KEY_ESC, KEY_ENTER, KEY_KPENTER, KEY_BACKSPACE, KEY_SPACE, KEY_TAB, KEY_SYSREQ, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9, KEY_0,
		KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6, KEY_F7, KEY_F8, KEY_F9, KEY_F10, KEY_F11, KEY_F12 };
	static const Int HELD[] = { KEY_LCTRL, KEY_RCTRL, KEY_LSHIFT, KEY_RSHIFT, KEY_LALT, KEY_RALT, KEY_CAPS, KEY_NUM, KEY_SCROLL };
	for (const Int k : CAMERA)
		if (k == key)
			return UA_T(L"\u0426\u044f \u043a\u043b\u0430\u0432\u0456\u0448\u0430 \u0440\u0443\u0445\u0430\u0454 \u043a\u0430\u0440\u0442\u0443, \u043e\u0431\u0435\u0440\u0456\u0442\u044c \u0456\u043d\u0448\u0443", L"This key moves the map, choose another");
	for (const Int k : LETTERS)
		if (k == key)
			return UA_T(L"\u041b\u0456\u0442\u0435\u0440\u0438 \u0432\u0456\u0434\u0434\u0430\u044e\u0442\u044c \u043d\u0430\u043a\u0430\u0437\u0438, \u043e\u0431\u0435\u0440\u0456\u0442\u044c \u0456\u043d\u0448\u0443 \u043a\u043b\u0430\u0432\u0456\u0448\u0443", L"Letters give orders, choose another key");
	for (const Int k : GAME)
		if (k == key)
			return UA_T(L"\u0426\u044f \u043a\u043b\u0430\u0432\u0456\u0448\u0430 \u0432\u0436\u0435 \u0437\u0430\u0439\u043d\u044f\u0442\u0430 \u0433\u0440\u043e\u044e, \u043e\u0431\u0435\u0440\u0456\u0442\u044c \u0456\u043d\u0448\u0443", L"The game uses this key, choose another");
	for (const Int k : HELD)
		if (k == key)
			return UA_T(L"\u0426\u044f \u043a\u043b\u0430\u0432\u0456\u0448\u0430 \u043f\u0440\u0430\u0446\u044e\u0454 \u0440\u0430\u0437\u043e\u043c \u0437 \u0456\u043d\u0448\u0438\u043c\u0438, \u043e\u0431\u0435\u0440\u0456\u0442\u044c \u0456\u043d\u0448\u0443", L"This key works together with others, choose another");
	return nullptr;
}

/// keys are saved by name and not by number, the numbers differ between systems
static AsciiString uaKeyToName( Int key )
{
	if (key == KEY_MOUSE4) return "MOUSE4";
	if (key == KEY_MOUSE5) return "MOUSE5";
	if (key == KEY_102) return "102";
	for (const LookupListRec *rec = KeyNames; rec->name; rec++)
		if (rec->value == key)
			return rec->name + strlen("KEY_");
	return AsciiString::TheEmptyString;
}

static Int uaKeyFromName( const AsciiString &name )
{
	if (name.compareNoCase("MOUSE4") == 0) return KEY_MOUSE4;
	if (name.compareNoCase("MOUSE5") == 0) return KEY_MOUSE5;
	if (name.compareNoCase("102") == 0) return KEY_102;
	AsciiString full("KEY_");
	full.concat(name);
	for (const LookupListRec *rec = KeyNames; rec->name; rec++)
		if (stricmp(rec->name, full.str()) == 0)
			return rec->value;
	return KEY_NONE;
}

/// digits and F2 to F6 are free for the groups; the marked views of the old game on F2 to F6 give way
static const WideChar *uaGroupKeyNever( Int key )
{
	for (const Int k : s_groupUsual)
		if (k == key)
			return nullptr;
	if (key == KEY_0 || (key >= KEY_F2 && key <= KEY_F6))
		return nullptr;
	return uaSignalKeyNever(key);
}

/// nine names with commas; anything wrong or double gives the digits back
static void uaLoadGroupKeys( const AsciiString &saved )
{
	Int keys[UAGROUPS];
	AsciiString rest = saved, name;
	Bool good = TRUE;
	for (Int i = 0; i < UAGROUPS && good; ++i)
	{
		good = rest.nextToken(&name, ", ");
		keys[i] = good ? uaKeyFromName(name) : (Int)KEY_NONE;
		good = good && !uaGroupKeyNever(keys[i]);
		for (Int j = 0; j < i; ++j)
			good = good && keys[j] != keys[i];
	}
	for (Int i = 0; i < UAGROUPS; ++i)
		s_groupKeys[i] = good ? keys[i] : s_groupUsual[i];
}

/// after the wheel of signals and the groups: a key can have one meaning, and those came first
static void uaLoadActionKeys( const OptionPreferences &pref )
{
	for (Int i = 0; i < UAACTION_COUNT; ++i)
	{
		UAActionKeyRec &a = s_actions[i];
		const OptionPreferences::const_iterator it = pref.find(a.option);
		a.key = it == pref.end() ? a.usual : it->second.compareNoCase("none") == 0 ? (Int)KEY_NONE : uaKeyFromName(it->second);
		if (it != pref.end() && a.key != KEY_NONE && uaGroupKeyNever(a.key))
			a.key = a.usual;
		Bool taken = a.key == s_signalKey || std::find(s_groupKeys, s_groupKeys + UAGROUPS, a.key) != s_groupKeys + UAGROUPS;
		for (Int j = 0; j < i; ++j)
			taken = taken || s_actions[j].key == a.key;
		if (taken)
			a.key = KEY_NONE;
	}
}

void UASettings_panelKeysOf( Int set, const Int own[UAPANEL_PLACES], Bool cameraOnLetters, Int keys[UAPANEL_PLACES] )
{
	// by rows, as the hand sees them. Left out are Y (signals), G (voice), H (home), J (yes to a friend) and A, S, D (camera)
	static const Int ZXCV[2][UAPANEL_PLACES / 2] = { { KEY_Z, KEY_X, KEY_C, KEY_V, KEY_B, KEY_N, KEY_M }, { KEY_R, KEY_F, KEY_T, KEY_U, KEY_I, KEY_O, KEY_P } };
	static const Int QWERTY[2][UAPANEL_PLACES / 2] = { { KEY_Q, KEY_W, KEY_E, KEY_R, KEY_T, KEY_U, KEY_I }, { KEY_Z, KEY_X, KEY_C, KEY_V, KEY_B, KEY_N, KEY_M } };
	static const Int QERT[UAPANEL_PLACES / 2] = { KEY_Q, KEY_E, KEY_R, KEY_T, KEY_F, KEY_U, KEY_I };		// the same while W moves the camera
	for (Int i = 0; i < UAPANEL_PLACES; ++i)
	{
		const Int column = i / 2, row = i % 2;
		if (set == UAPANEL_OWN)
			keys[i] = own[i] != KEY_NONE && UASettings_panelKeyRefusal(own[i], cameraOnLetters) ? (Int)KEY_NONE : own[i];
		else if (set == UAPANEL_QWERTY)
			keys[i] = row == 0 && cameraOnLetters ? QERT[column] : QWERTY[row][column];
		else
			keys[i] = ZXCV[row][column];
	}
}

/// the name of a set, or fourteen names; anything wrong or double gives the usual set
static void uaLoadPanelKeys( const AsciiString &saved )
{
	s_panelSet = saved.compareNoCase("QWERTY") == 0 ? UAPANEL_QWERTY : UAPANEL_ZXCV;
	UASettings_panelKeysOf(s_panelSet, s_panelOwn, FALSE, s_panelOwn);
	if (!strchr(saved.str(), ','))
		return;
	Int keys[UAPANEL_PLACES];
	AsciiString rest = saved, name;
	for (Int i = 0; i < UAPANEL_PLACES; ++i)
	{
		if (!rest.nextToken(&name, ", "))
			return;
		keys[i] = uaKeyFromName(name);
		if (keys[i] != KEY_NONE && (UASettings_panelKeyRefusal(keys[i], FALSE) || std::find(keys, keys + i, keys[i]) != keys + i))
			return;
	}
	s_panelSet = UAPANEL_OWN;
	std::copy(keys, keys + UAPANEL_PLACES, s_panelOwn);
}

/// a saved name; one that is unknown or not allowed gives the usual way
static Int uaSignalKeyOf( const AsciiString &name )
{
	if (name.compareNoCase("MOUSE3") == 0) return UASIGNALKEY_WHEEL;
	const Int key = uaKeyFromName(name);
	return uaSignalKeyNever(key) ? (Int)UASIGNALKEY_USUAL : key;
}

void UASettings_load()
{
	OptionPreferences pref;

	// The choice in the game goes before SagePatch.ini, which the launcher writes. "No limit" is a large number and not
	// m_useFpsLimit = FALSE, because a new match and a change of details switch that one on again.
	OptionPreferences::const_iterator it = pref.find("UAFrameLimit");
	if (it != pref.end())
		TheWritableGlobalData->m_framesPerSecondLimit = uaValidLimit(atoi(it->second.str()));
	else if (!TheGlobalData->m_useFpsLimit)
		TheWritableGlobalData->m_framesPerSecondLimit = UALIMIT_NONE;
	TheWritableGlobalData->m_useFpsLimit = TRUE;

	it = pref.find("UAVSync");
	WW3D::Set_VSync(it == pref.end() || it->second.compareNoCase("no") != 0);

	s_masterVolume = uaPercent(pref, "UAMasterVolume");
	s_grassAmount = uaPercent(pref, "UAGrassAmount");
	s_lean = pref.find("UALean") == pref.end() ? (Int)UALEAN_DEFAULT : uaPercent(pref, "UALean");
	s_breath = pref.find("UABreath") == pref.end() ? (Int)UABREATH_DEFAULT : uaPercent(pref, "UABreath");
	if (getenv("UA_SELFTEST"))
		s_breath = 0;		// pictures of the same moment have to be equal; the word "breath" brings it back

	it = pref.find("UALanguage");
	s_nextLanguage = it == pref.end() ? (Int)UALANG_UK : UALang_byCode(it->second.str());
	if (s_nextLanguage < 0)
		s_nextLanguage = it->second.compareNoCase("uk") == 0 ? UALANG_UK : UALANG_EN;		// its file is gone
	UALang_flag() = s_nextLanguage;
	it = pref.find("VoiceLanguage");
	s_voiceChosen = it != pref.end();
	UALang_voiceFlag() = s_voiceChosen ? it->second.compareNoCase("en") == 0 : UALang_english();

	it = pref.find("UAWasd");
	if (it != pref.end())
		s_wasd = it->second.compareNoCase("always") == 0 ? UAWASD_ALWAYS
			: it->second.compareNoCase("capslock") == 0 ? UAWASD_CAPSLOCK : UAWASD_OFF;

	it = pref.find("UAPauseKey");
	if (it != pref.end())
		s_pauseKey = it->second;

	it = pref.find("UASignalKey");
	s_signalKey = it == pref.end() ? (Int)UASIGNALKEY_USUAL : uaSignalKeyOf(it->second);

	it = pref.find("UAGroupKeys");
	uaLoadGroupKeys(it == pref.end() ? AsciiString::TheEmptyString : it->second);

	uaLoadActionKeys(pref);
	it = pref.find("UAQuickCast");
	s_quickCast = it != pref.end() && it->second.compareNoCase("yes") == 0;

	it = pref.find("UAPanelKeys");
	uaLoadPanelKeys(it == pref.end() ? AsciiString::TheEmptyString : it->second);
	UATalk_load(pref);
	UABlood_load(pref);

	it = pref.find("UASpeedLog");
	if (it != pref.end() && it->second.compareNoCase("yes") == 0 && !UASpike::s_file)
	{
		AsciiString path = TheGlobalData->getPath_UserData();
		path.concat("UASpeed.txt");
		UASpike::s_file = fopen(path.str(), "w");
	}
}

/// The log says once a minute how much memory the game takes, and at the start and the end of every match
static void uaMemoryLog()
{
	static UASpike::Clock::time_point s_said;
	static Bool s_match = FALSE, s_first = TRUE;
	const Bool match = uaInMatch() && !TheGameLogic->isLoadingMap();
	const UASpike::Clock::time_point now = UASpike::Clock::now();
	if (!s_first && match == s_match && now - s_said < std::chrono::minutes(1))
		return;
	char what[64];
	if (match)
		snprintf(what, sizeof(what), "match, frame %u", TheGameLogic->getFrame());
	else
		snprintf(what, sizeof(what), s_match ? "after the match" : "menu");
	UAMemory_print(what);
	s_said = now;
	s_match = match;
	s_first = FALSE;
}

void UASettings_speedLogPicture( Int width, Int height )
{
	uaMemoryLog();
	if (!UASpike::s_file)
		return;
	static UASpike::Clock::time_point s_last, s_since;
	static std::vector<float> s_ms;
	static Bool s_running = FALSE;
	const UASpike::Clock::time_point now = UASpike::Clock::now();
	if (!uaInMatch() || TheGameLogic->isLoadingMap())
	{
		s_running = FALSE;
		return;
	}
	if (!s_running)
	{
		s_running = TRUE;
		s_last = s_since = now;
		s_ms.clear();
		fprintf(UASpike::s_file, "[SPEED] card %s, picture %d x %d, limit %d, vsync %d, processor threads %u\n",
			WW3D::Get_Render_Device_Desc().Get_Device_Name(), width, height, UASettings_frameLimit(), (Int)UASettings_vsync(),
			std::thread::hardware_concurrency());
		return;
	}
	s_ms.push_back(std::chrono::duration<float, std::milli>(now - s_last).count());
	s_last = now;
	const double seconds = std::chrono::duration<double>(now - s_since).count();
	if (seconds < 5.0)
		return;
	std::sort(s_ms.begin(), s_ms.end());
	const size_t n = s_ms.size();
	fprintf(UASpike::s_file, "[SPEED] step %u: %.1f pictures a second, middle %.1f ms, worst hundredth %.1f ms, worst %.1f ms\n",
		TheGameLogic->getFrame(), n / seconds, s_ms[n / 2], s_ms[n - 1 - n / 100], s_ms[n - 1]);
	fflush(UASpike::s_file);	// also there if the game crashes
	s_ms.clear();
	s_since = now;
	if (ftell(UASpike::s_file) > 8 * 1024 * 1024)	// some hours
	{
		fclose(UASpike::s_file);
		UASpike::s_file = nullptr;
	}
}

Int UASettings_nextLanguage()
{
	return s_nextLanguage;
}

void UASettings_setNextLanguage( OptionPreferences &pref, Int language )
{
	s_nextLanguage = language;
	pref["UALanguage"] = UALang_code(language);
}

void UASettings_setEnglishVoice( OptionPreferences &pref, Bool english )
{
	s_voiceChosen = TRUE;
	UALang_voiceFlag() = english;
	pref["VoiceLanguage"] = english ? "en" : "uk";
}

Bool UASettings_applyLanguage()
{
	if (UALang_now() == s_nextLanguage)
		return FALSE;
	UALang_flag() = s_nextLanguage;
	if (!s_voiceChosen)
		UALang_voiceFlag() = UALang_english();
	if (TheMappedImageCollection)
		TheMappedImageCollection->setLanguage(s_nextLanguage);
	if (TheMapCache)
		TheMapCache->refreshNames();
	return TRUE;
}

UAWasdMode UASettings_wasd()
{
	return s_wasd;
}

void UASettings_setWasd( OptionPreferences &pref, UAWasdMode mode )
{
	s_wasd = mode;
	pref["UAWasd"] = mode == UAWASD_ALWAYS ? "always" : mode == UAWASD_CAPSLOCK ? "capslock" : "off";
}

UnsignedByte UASettings_mapKey( UnsignedByte key, UnsignedShort state )
{
	static const UnsignedByte from[4] = { KEY_W, KEY_S, KEY_A, KEY_D };
	static const UnsignedByte to[4] = { KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT };
	static Bool held[4] = { false, false, false, false };	// pressed as an arrow, so it has to come up as one

	Int i = 0;
	while (i < 4 && from[i] != key)
		++i;
	if (i == 4)
		return key;

	if (BitIsSet(state, KEY_STATE_UP))
	{
		const Bool wasArrow = held[i];
		held[i] = false;
		return wasArrow ? to[i] : key;
	}

	if (!BitIsSet(state, KEY_STATE_AUTOREPEAT))
	{
		const Bool on = s_wasd == UAWASD_ALWAYS || (s_wasd == UAWASD_CAPSLOCK && BitIsSet(state, KEY_STATE_CAPSLOCK));
		const GameWindow *focus = TheWindowManager ? TheWindowManager->winGetFocus() : nullptr;
		const Bool typing = focus && BitIsSet(const_cast<GameWindow *>(focus)->winGetStyle(), GWS_ENTRY_FIELD);
		// with Ctrl or Alt it stays a command of the game
		held[i] = on && uaInMatch() && !typing && !(state & (KEY_STATE_CONTROL | KEY_STATE_ALT));
	}
	return held[i] ? to[i] : key;
}

AsciiString UASettings_pauseKey()
{
	return s_pauseKey.isEmpty() ? AsciiString("F9") : s_pauseKey;
}

Bool UASettings_setPauseKey( OptionPreferences &pref, const char *name )
{
	if (!TheMetaMap || !TheMetaMap->setPauseKey(name))
		return FALSE;
	s_pauseKey = name;
	pref["UAPauseKey"] = name;
	return TRUE;
}

void UASettings_applyPauseKey()
{
	if (TheMetaMap && s_pauseKey.isNotEmpty())
		TheMetaMap->setPauseKey(s_pauseKey.str());
}

Int UASettings_signalKey()
{
	return s_signalKey;
}

void UASettings_setSignalKey( OptionPreferences &pref, Int key )
{
	if (key == KEY_Y)
		key = UASIGNALKEY_USUAL;
	s_signalKey = key;
	AsciiString name("usual");
	if (key == UASIGNALKEY_WHEEL) name = "MOUSE3";
	else if (key != UASIGNALKEY_USUAL) name = uaKeyToName(key);
	pref["UASignalKey"] = name;
}

UnicodeString UASettings_signalKeyName( Int key )
{
	struct Named { Int key; const WideChar *name; };
	const Named NAMES[] =
	{
		{ UASIGNALKEY_USUAL, L"Y" }, { KEY_G, L"G" }, { UASIGNALKEY_WHEEL, UA_T(L"\u041a\u043e\u043b\u0456\u0449\u0430\u0442\u043a\u043e, \u0431\u0435\u0437 \u0440\u0443\u0445\u0443 \u043a\u0430\u0440\u0442\u0438", L"Mouse wheel, no map drag") },
		{ KEY_MOUSE4, UA_T(L"\u0411\u0456\u0447\u043d\u0430 \u043a\u043d\u043e\u043f\u043a\u0430 \u043c\u0438\u0448\u0456 1", L"Side mouse button 1") }, { KEY_MOUSE5, UA_T(L"\u0411\u0456\u0447\u043d\u0430 \u043a\u043d\u043e\u043f\u043a\u0430 \u043c\u0438\u0448\u0456 2", L"Side mouse button 2") },
		{ KEY_102, UA_T(L"\u041a\u043b\u0430\u0432\u0456\u0448\u0430 \u0431\u0456\u043b\u044f \u043b\u0456\u0432\u043e\u0433\u043e Shift", L"Key beside the left Shift") },
		{ KEY_TICK, UA_T(L"~  (\u043b\u0456\u0432\u043e\u0440\u0443\u0447 \u0432\u0456\u0434 1)", L"~  (left of 1)") }, { KEY_MINUS, L"-" }, { KEY_EQUAL, L"=" }, { KEY_BACKSLASH, L"\\" }, { KEY_SLASH, L"/" },
		{ KEY_LBRACKET, UA_T(L"[  (\u0425)", L"[") }, { KEY_RBRACKET, UA_T(L"]  (\u0407)", L"]") }, { KEY_SEMICOLON, UA_T(L";  (\u0416)", L";") },
		{ KEY_APOSTROPHE, UA_T(L"'  (\u0404)", L"'") }, { KEY_COMMA, UA_T(L",  (\u0411)", L",") }, { KEY_PERIOD, UA_T(L".  (\u042e)", L".") },
		{ KEY_INS, L"Insert" }, { KEY_DEL, L"Delete" }, { KEY_HOME, L"Home" }, { KEY_END, L"End" }, { KEY_PGUP, L"Page Up" }, { KEY_PGDN, L"Page Down" },
		{ KEY_KPSTAR, L"Num *" }, { KEY_KPMINUS, L"Num -" }, { KEY_KPPLUS, L"Num +" }, { KEY_KPSLASH, L"Num /" }, { KEY_KPDEL, L"Num ." }
	};
	for (const Named &n : NAMES)
		if (n.key == key)
			return UnicodeString(n.name);
	static const Int PAD[] = { KEY_KP0, KEY_KP1, KEY_KP2, KEY_KP3, KEY_KP4, KEY_KP5, KEY_KP6, KEY_KP7, KEY_KP8, KEY_KP9 };
	UnicodeString name;
	for (Int i = 0; i < 10; ++i)
		if (PAD[i] == key)
			name.format(L"Num %d", i);
	return name;
}

/// the key map of the game has this key without Ctrl, Shift or Alt
static Bool uaKeyIsMapped( Int key )
{
	for (const MetaMapRec *map = TheMetaMap ? TheMetaMap->getFirstMetaMapRec() : nullptr; map; map = map->m_next)
		if (map->m_key == key && map->m_modState == NONE)
			return TRUE;
	return FALSE;
}

const WideChar *UASettings_signalKeyRefusal( Int key )
{
	if (key == UASIGNALKEY_USUAL || key == UASIGNALKEY_WHEEL || key == KEY_Y)
		return nullptr;
	if (const WideChar *why = uaSignalKeyNever(key))
		return why;
	if (uaKeyIsMapped(key) || UASettings_signalKeyName(key).isEmpty())	// or a key of another land
		return uaSignalKeyNever(KEY_SPACE);
	return nullptr;
}

Int UASettings_groupKey( Int group )
{
	return group >= 1 && group <= UAGROUPS ? s_groupKeys[group - 1] : (Int)KEY_NONE;
}

Int UASettings_groupKeyUsual( Int group )
{
	return group >= 1 && group <= UAGROUPS ? s_groupUsual[group - 1] : (Int)KEY_NONE;
}

void UASettings_setGroupKeys( OptionPreferences &pref, const Int keys[UAGROUPS] )
{
	AsciiString all;
	for (Int i = 0; i < UAGROUPS; ++i)
	{
		s_groupKeys[i] = keys[i];
		if (i)
			all.concat(",");
		all.concat(uaKeyToName(keys[i]));
	}
	pref["UAGroupKeys"] = all;
}

UnicodeString UASettings_groupKeyName( Int key, Bool brief )
{
	static const Int FUNCTION[] = { KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6 }, PAD[] = { KEY_KP0, KEY_KP1, KEY_KP2, KEY_KP3, KEY_KP4, KEY_KP5, KEY_KP6, KEY_KP7, KEY_KP8, KEY_KP9 };
	UnicodeString name;
	if (key == KEY_0)
		return UnicodeString(L"0");
	const AsciiString letter = uaKeyToName(key);
	if (letter.getLength() == 1 && isalpha((UnsignedByte)letter.getCharAt(0)))
	{
		name.translate(letter);
		return name;
	}
	for (Int i = 0; i < UAGROUPS; ++i)
		if (s_groupUsual[i] == key)
		{
			name.format(L"%d", i + 1);
			return name;
		}
	for (Int i = 0; i < ARRAY_SIZE(FUNCTION); ++i)
		if (FUNCTION[i] == key)
		{
			name.format(L"F%d", i + 2);
			return name;
		}
	if (!brief)
		return UASettings_signalKeyName(key);
	if (key == KEY_MOUSE4 || key == KEY_MOUSE5)
	{
		name.format(UA_T(L"\u041c%d", L"M%d"), key == KEY_MOUSE4 ? 1 : 2);
		return name;
	}
	for (Int i = 0; i < 10; ++i)
		if (PAD[i] == key)
		{
			name.format(L"N%d", i);
			return name;
		}
	struct Named { Int key; const WideChar *name; };
	static const Named SHORT[] = { { KEY_TICK, L"~" }, { KEY_102, L"<" }, { KEY_INS, L"Ins" }, { KEY_DEL, L"Del" }, { KEY_HOME, L"Hm" }, { KEY_END, L"End" }, { KEY_PGUP, L"PU" }, { KEY_PGDN, L"PD" },
		{ KEY_LBRACKET, L"[" }, { KEY_RBRACKET, L"]" }, { KEY_SEMICOLON, L";" }, { KEY_APOSTROPHE, L"'" }, { KEY_COMMA, L"," }, { KEY_PERIOD, L"." },
		{ KEY_KPSTAR, L"N*" }, { KEY_KPMINUS, L"N-" }, { KEY_KPPLUS, L"N+" }, { KEY_KPSLASH, L"N/" }, { KEY_KPDEL, L"N." } };
	for (const Named &n : SHORT)
		if (n.key == key)
			return UnicodeString(n.name);
	return UASettings_signalKeyName(key);
}

const WideChar *UASettings_groupKeyRefusal( Int key )
{
	if (const WideChar *why = uaGroupKeyNever(key))
		return why;
	const Bool free_ = key == KEY_0 || (key >= KEY_F2 && key <= KEY_F6) || std::find(s_groupUsual, s_groupUsual + UAGROUPS, key) != s_groupUsual + UAGROUPS;
	if (!free_ && (uaKeyIsMapped(key) || UASettings_signalKeyName(key).isEmpty()))
		return uaSignalKeyNever(KEY_SPACE);
	return nullptr;
}

Int UASettings_actionKey( Int action )
{
	return action >= 0 && action < UAACTION_COUNT ? s_actions[action].key : (Int)KEY_NONE;
}

Int UASettings_actionKeyUsual( Int action )
{
	return action >= 0 && action < UAACTION_COUNT ? s_actions[action].usual : (Int)KEY_NONE;
}

void UASettings_setActionKey( OptionPreferences &pref, Int action, Int key )
{
	if (action < 0 || action >= UAACTION_COUNT)
		return;
	s_actions[action].key = key;
	pref[s_actions[action].option] = key == KEY_NONE ? AsciiString("none") : uaKeyToName(key);
}

Int UASettings_panelSet()
{
	return s_panelSet;
}

Int UASettings_panelKey( Int place )
{
	if (place < 0 || place >= UAPANEL_PLACES)
		return KEY_NONE;
	Int keys[UAPANEL_PLACES];
	UASettings_panelKeysOf(s_panelSet, s_panelOwn, s_wasd != UAWASD_OFF, keys);
	// a file changed by hand may give a key twice: then the others keep it
	const Int key = keys[place], signal = s_signalKey == UASIGNALKEY_USUAL ? (Int)KEY_Y : s_signalKey;
	if (key == signal || std::find(s_groupKeys, s_groupKeys + UAGROUPS, key) != s_groupKeys + UAGROUPS)
		return KEY_NONE;
	for (const UAActionKeyRec &a : s_actions)
		if (a.key == key)
			return KEY_NONE;
	return key;
}

Int UASettings_sideKey( UASideKey which )
{
	static const Int KEYS[UASIDE_COUNT] = { KEY_K, KEY_L, KEY_RBRACKET, KEY_0, KEY_MINUS, KEY_EQUAL, KEY_LBRACKET };
	if (which < 0 || which >= UASIDE_COUNT)
		return KEY_NONE;
	const Int key = KEYS[which];
	if (key == s_signalKey || std::find(s_groupKeys, s_groupKeys + UAGROUPS, key) != s_groupKeys + UAGROUPS)
		return KEY_NONE;
	for (const UAActionKeyRec &a : s_actions)
		if (a.key == key)
			return KEY_NONE;
	for (Int i = 0; i < UAPANEL_PLACES; ++i)
		if (UASettings_panelKey(i) == key)
			return KEY_NONE;
	return key;
}

Bool UASettings_quickCast()
{
	return s_quickCast;
}

void UASettings_setQuickCast( OptionPreferences &pref, Bool on )
{
	s_quickCast = on;
	pref["UAQuickCast"] = on ? "yes" : "no";
}

void UASettings_panelKeysOwn( Int keys[UAPANEL_PLACES] )
{
	std::copy(s_panelOwn, s_panelOwn + UAPANEL_PLACES, keys);
}

void UASettings_setPanelKeys( OptionPreferences &pref, Int set, const Int own[UAPANEL_PLACES] )
{
	s_panelSet = set;
	std::copy(own, own + UAPANEL_PLACES, s_panelOwn);
	AsciiString all(set == UAPANEL_QWERTY ? "QWERTY" : "ZXCV");
	if (set == UAPANEL_OWN)
	{
		all.clear();
		for (Int i = 0; i < UAPANEL_PLACES; ++i)
		{
			if (i)
				all.concat(",");
			all.concat(own[i] == KEY_NONE ? AsciiString("NONE") : uaKeyToName(own[i]));
		}
	}
	pref["UAPanelKeys"] = all;
}

const WideChar *UASettings_panelKeyRefusal( Int key, Bool cameraOnLetters )
{
	static const Int LETTERS[] = { KEY_B, KEY_C, KEY_E, KEY_F, KEY_G, KEY_I, KEY_K, KEY_L, KEY_M, KEY_N, KEY_O, KEY_P, KEY_Q, KEY_R, KEY_T, KEY_U, KEY_V, KEY_X, KEY_Y, KEY_Z };
	static const Int CAMERA[] = { KEY_W, KEY_A, KEY_S, KEY_D };
	if (std::find(std::begin(LETTERS), std::end(LETTERS), key) != std::end(LETTERS))
		return nullptr;
	if (std::find(std::begin(CAMERA), std::end(CAMERA), key) != std::end(CAMERA))
		return cameraOnLetters ? uaSignalKeyNever(key) : nullptr;
	if (key == KEY_H || key == KEY_J)			// home; yes to the joint strike of a friend
		return uaSignalKeyNever(KEY_SPACE);
	return UASettings_signalKeyRefusal(key);
}

struct UAStandIn { Int letter, key; };
static const UAStandIn s_standIns[] = { { KEY_Q, KEY_F2 }, { KEY_E, KEY_F3 }, { KEY_W, KEY_F4 }, { KEY_X, KEY_F5 } };

Int UASettings_standIn( Int letter )
{
	for (const UAStandIn &s : s_standIns)
		if (s.letter == letter)
			return std::find(s_groupKeys, s_groupKeys + UAGROUPS, s.key) == s_groupKeys + UAGROUPS ? s.key : 0;
	return 0;
}

Int UASettings_mapStandIn( Int key )
{
	for (const UAStandIn &s : s_standIns)
		if (s.key == key && UASettings_standIn(s.letter) == key)
			return s.letter;
	return key;
}

Int UASettings_frameLimit()
{
	return uaValidLimit(TheGlobalData->m_framesPerSecondLimit);
}

void UASettings_setFrameLimit( OptionPreferences &pref, Int fps )
{
	fps = uaValidLimit(fps);
	AsciiString text;
	text.format("%d", fps == UALIMIT_NONE ? 0 : fps);
	pref["UAFrameLimit"] = text;

	TheWritableGlobalData->m_framesPerSecondLimit = fps;
	TheWritableGlobalData->m_useFpsLimit = TRUE;
	TheFramePacer->setFramesPerSecondLimit(fps);
	// A match that began at the lowest limit ran one step of the game per picture. With more pictures it needs its own clock.
	if (uaInMatch() && !TheNetwork)
		TheFramePacer->configureGameLogicRate(TheFramePacer->getLogicTimeScaleFps());
}

Bool UASettings_canSwitchVSync()
{
	return !uaInMatch() && WW3D::Can_Switch_VSync();
}

Bool UASettings_vsync()
{
	return !WW3D::Can_Switch_VSync() || WW3D::Get_VSync();
}

void UASettings_setVSync( OptionPreferences &pref, Bool on )
{
	if (!UASettings_canSwitchVSync())
		return;
	pref["UAVSync"] = on ? "yes" : "no";
	WW3D::Set_VSync(on);
}

Int UASettings_masterVolume()
{
	return s_masterVolume;
}

void UASettings_setMasterVolume( OptionPreferences &pref, Int percent )
{
	s_masterVolume = uaSetPercent(pref, "UAMasterVolume", percent);
	if (TheAudio)
		TheAudio->applyMasterGain();
}

Int UASettings_grassAmount()
{
	return s_grassAmount;
}

void UASettings_setGrassAmount( OptionPreferences &pref, Int percent )
{
	s_grassAmount = uaSetPercent(pref, "UAGrassAmount", percent);
}

Int UASettings_lean()
{
	return s_lean;
}

void UASettings_setLean( OptionPreferences &pref, Int percent )
{
	s_lean = uaSetPercent(pref, "UALean", percent);
}

Int UASettings_breath()
{
	return s_breath;
}

void UASettings_setBreath( OptionPreferences &pref, Int percent )
{
	s_breath = uaSetPercent(pref, "UABreath", percent);
}

Real UASettings_masterGain()
{
	return UA_FULL_VOLUME * s_masterVolume / 100.0f;
}
