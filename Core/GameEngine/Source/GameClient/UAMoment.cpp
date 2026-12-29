// UAMoment.cpp - the start of the game, victory and defeat (see UAMoment.h). Pictures: tools/moments.

#include "PreRTS.h"

#include "GameClient/UAMoment.h"
#include "GameClient/UAEnd.h"
#include "GameClient/UAMusic.h"

#include "Common/AudioAffect.h"
#include "Common/AudioEventRTS.h"
#include "Common/FileSystem.h"
#include "Common/file.h"
#include "Common/FramePacer.h"
#include "Common/GameAudio.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/Color.h"
#include "GameClient/Display.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/Image.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Mouse.h"
#include "GameClient/UAFeed.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALang.h"
#include "GameClient/UAMen.h"
#include "GameClient/UAScenes.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UASummary.h"
#include "GameClient/VideoPlayer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/ScriptEngine.h"
#include "GameNetwork/NetworkInterface.h"

#include <time.h>
#include <vector>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "stb_image.h"

namespace
{
	enum Kind { NOTHING, INTRO, WAITS, LEAVES, FINALE, OPENS };	// WAITS: the name stays while the menu loads; OPENS: the painted plate becomes the summary
	Kind s_kind = NOTHING;
	UnsignedInt s_begin = 0;		///< clock at the start of the present kind
	Bool s_left = FALSE;			///< of the finale: the match has been told to end
	Bool s_won = FALSE;
	Int s_side = 0;					///< of the player: 1 West, 2 East
	Int s_testKind = -1;
	Real s_testSecond = 0.0f;
	Int s_percent = -1;
	Bool s_first = FALSE;			///< the first picture loads the others, the clock starts after it
	Bool s_short = FALSE;			///< of the start: the name alone
	Bool s_stands = FALSE;			///< nobody has taken the headquarters, a side gave up
	Bool s_result = FALSE;			///< there was a finale: its picture stands behind the table
	UnsignedInt s_sound = 0;

	// seconds of the start: three shots, black and silence, then one blow and the name
	const Real FILM_END = 3.9f, NAME = 4.3f, INTRO_END = 5.8f, LEAVE = 0.45f;
	// Seconds of the end: the camera flies to the headquarters, it falls (UAFall.cpp), nothing is said; then the plate closes the picture and the
	// battle goes on behind its letters. By itself or at a click the paint of the side that has won goes over it, in PAINTS seconds. When nothing
	// of the world is seen any more the match ends; then the word goes to its place in the title and the summary comes up on the paint
	const Real SHUT = 4.9f, CRACK = 0.7f, SLIPS = 1.5f, MAY_SKIP = 1.0f, STAYS = 2.0f, STAYS_LOST = 2.9f, PAINTS = 1.45f, OPENING = 2.45f, STILL = 2.8f;	// STILL: so long a building that stands is looked at
	Real s_now = 0.0f, s_flown = 0.0f;	///< seconds of the finale and of its camera; a picture that takes long does not make them jump
	Bool s_hurried = FALSE;
	Real s_rate = 1.0f;				///< a click makes the film run faster, up to the plate
	Real s_paintAt = 0.0f;			///< second of the finale
	Bool s_painted = FALSE;			///< the painted plate is kept on the graphics card
	UnsignedInt s_ticked = 0;
	UnsignedInt s_fallFrame = 0;
	UnicodeString s_fact;

	DisplayString *s_words[2] = { nullptr, nullptr };

	Real clamp01( Real v ) { return min(1.0f, max(0.0f, v)); }
	Real part( Real t, Real from, Real to ) { return clamp01((t - from) / (to - from)); }
	Real smooth( Real v ) { return v * v * (3.0f - 2.0f * v); }
	Real easeOut( Real v ) { const Real u = 1.0f - v; return 1.0f - u * u * u; }
	Real mix( Real a, Real b, Real v ) { return a + (b - a) * v; }
	/// the same "random" number for the same thing in every picture; never the random numbers of the game
	Real dice( Int n, Int what ) { const Real v = sinf((Real)n * 12.9898f + (Real)what * 78.233f) * 43758.547f; return v - floorf(v); }

	Color white( Real alpha ) { return GameMakeColor(255, 255, 255, (Int)(255.0f * clamp01(alpha))); }
	/// for added light the brightness is in the colour itself
	Color light( Int r, Int g, Int b, Real v )
	{
		v = clamp01(v);
		return GameMakeColor((Int)(r * v), (Int)(g * v), (Int)(b * v), 255);
	}

	const Image *picture( const char *name )
	{
		return TheMappedImageCollection ? TheMappedImageCollection->findImageByName(AsciiString(name)) : nullptr;
	}

	/// a picture by its middle and half size
	void put( const Image *image, Real x, Real y, Real halfW, Real halfH, Color c, Bool add )
	{
		if (image && halfW >= 0.5f && halfH >= 0.5f)
			TheDisplay->drawImage(image, (Int)floorf(x - halfW + 0.5f), (Int)floorf(y - halfH + 0.5f), (Int)floorf(x + halfW + 0.5f), (Int)floorf(y + halfH + 0.5f), c,
				add ? Display::DRAW_IMAGE_ADDITIVE : Display::DRAW_IMAGE_ALPHA);
	}

	void clipTo( Real x0, Real y0, Real x1, Real y1 )
	{
		IRegion2D clip;
		clip.lo.x = (Int)x0; clip.lo.y = (Int)y0; clip.hi.x = (Int)x1; clip.hi.y = (Int)y1;
		TheDisplay->setClipRegion(&clip);
	}
	void clipOff() { TheDisplay->enableClipping(FALSE); }

	/// a place of 1920 x 1080 on the screen: the picture is as high as the screen, the middle stays the middle
	struct Stage
	{
		Real w, h, k;
		Stage() : w((Real)TheDisplay->getWidth()), h((Real)TheDisplay->getHeight()) { k = min(h / 1080.0f, w / 1440.0f); }
		Real x( Real v ) const { return w * 0.5f + (v - 960.0f) * k; }
		Real y( Real v ) const { return h * 0.5f + (v - 540.0f) * k; }
	};

	void write( Int slot, const WideChar *text, const char *fontName, Real size, Real x, Real y, Color c, const Stage& at )
	{
		UnsignedByte r, g, b, a;
		GameGetColorComponents(c, &r, &g, &b, &a);
		if (a == 0 || !TheDisplayStringManager || !TheFontLibrary)
			return;
		DisplayString *&string = s_words[slot];
		if (!string)
			string = TheDisplayStringManager->newDisplayString();
		const Int points = max(8, (Int)(size * at.k * 0.75f + 0.5f));
		GameFont *font = TheFontLibrary->getFont(AsciiString(fontName), points, FALSE);
		if (!font)
			font = TheFontLibrary->getFont(AsciiString("Arial"), points, TRUE);
		if (font && string->getFont() != font)
			string->setFont(font);
		const UnicodeString words(text);
		if (string->getText().compare(words) != 0)
			string->setText(words);
		Int w = 0, h = 0;
		string->getSize(&w, &h);
		string->draw((Int)(at.x(x) - w * 0.5f), (Int)(at.y(y) - h * 0.5f), c, GameMakeColor(0, 0, 0, a));
	}

	/// sparks that fly from a place and fall
	void sparks( Int seed, Int count, Real x, Real y, Real age, Real speed, Real k )
	{
		const Image *spark = picture("UA_AnnE15");
		if (age <= 0.0f || age >= 1.2f)
			return;
		for (Int i = 0; i < count; ++i)
		{
			const Real a = (Real)i * 2.399963f + (Real)seed, life = 0.45f + 0.7f * dice(i, seed), old = age / life;
			if (old >= 1.0f)
				continue;
			const Real way = speed * (0.25f + dice(i, seed + 1)) * age * (1.0f - 0.35f * old), size = (3.5f + 4.0f * dice(i, seed + 2)) * k * (1.0f - 0.6f * old);
			put(spark, x + cosf(a) * way * k, y + (sinf(a) * way * 0.8f + 260.0f * age * age) * k, size * 1.6f, size, light(255, 186, 84, 1.0f - old), TRUE);
		}
	}

	//--------------------------------------------------------------------------------------------- the start
	/// a picture of three bytes a point into the memory of a video buffer
	void toBuffer( const UnsignedByte *rgb, Int w, Int h, UnsignedByte *out, VideoBuffer *buffer )
	{
		const Int pitch = buffer->pitch();
		for (Int y = 0; y < h; ++y)
		{
			const stbi_uc *in = rgb + y * w * 3;
			UnsignedByte *line = out + y * pitch;
			switch (buffer->format())
			{
				case VideoBuffer::TYPE_X8R8G8B8:
					for (Int x = 0; x < w; ++x, in += 3)
						((UnsignedInt *)line)[x] = 0xff000000u | in[0] << 16 | in[1] << 8 | in[2];
					break;
				case VideoBuffer::TYPE_R8G8B8:
					for (Int x = 0; x < w; ++x, in += 3, line += 3)
					{
						line[0] = in[2];
						line[1] = in[1];
						line[2] = in[0];
					}
					break;
				case VideoBuffer::TYPE_R5G6B5:
					for (Int x = 0; x < w; ++x, in += 3)
						((UnsignedShort *)line)[x] = (UnsignedShort)((in[0] >> 3) << 11 | (in[1] >> 2) << 5 | in[2] >> 3);
					break;
				case VideoBuffer::TYPE_X1R5G5B5:
					for (Int x = 0; x < w; ++x, in += 3)
						((UnsignedShort *)line)[x] = (UnsignedShort)(0x8000 | (in[0] >> 3) << 10 | (in[1] >> 3) << 5 | in[2] >> 3);
					break;
				default:
					break;
			}
		}
	}

	/// A short film: pictures (JPEG) one after the other in one file, made by tools/moments/film.py. There is no player for
	/// movies on every system, and these four seconds need none.
	class Film
	{
	public:
		~Film() { close(); }
		Bool open( const char *name )
		{
			close();
			File *file = TheFileSystem ? TheFileSystem->openFile(name, File::READ | File::BINARY) : nullptr;
			if (!file)
				return FALSE;
			const Int size = file->size();
			char *all = file->readEntireAndClose();
			if (!all)
				return FALSE;
			m_data.assign((const UnsignedByte *)all, (const UnsignedByte *)all + size);
			delete [] all;
			if (size < 20 || memcmp(m_data.data(), "UAF1", 4) != 0 || number(4) <= 0 || number(4) > 4096 || number(8) <= 0 || number(8) > 4096 || number(12) <= 0
				|| number(12) > 10000 || number(16) <= 0 || (size_t)size < 20 + ((size_t)number(12) + 1) * 4)
			{
				close();
				return FALSE;
			}
			m_shown = -1;
			return TRUE;
		}
		void close()
		{
			m_data.clear();
			m_data.shrink_to_fit();
			delete m_buffer;
			m_buffer = nullptr;
		}
		Bool isOpen() const { return !m_data.empty(); }
		/// the picture of a second in the middle of the screen, as wide as the screen
		void draw( Real second )
		{
			if (!isOpen())
				return;
			const Int w = number(4), h = number(8), count = number(12), n = max(0, min(count - 1, (Int)(second * number(16))));
			if (n != m_shown && !decode(n, w, h))
				return;
			const Real screenW = (Real)TheDisplay->getWidth(), screenH = (Real)TheDisplay->getHeight(), k = min(screenW / w, screenH / h);
			const Int halfW = (Int)(w * k * 0.5f + 0.5f), halfH = (Int)(h * k * 0.5f + 0.5f), cx = (Int)(screenW * 0.5f), cy = (Int)(screenH * 0.5f);
			TheDisplay->drawVideoBuffer(m_buffer, cx - halfW, cy - halfH, cx + halfW, cy + halfH);
		}

	private:
		Int number( size_t at ) const { Int v; memcpy(&v, &m_data[at], 4); return v; }		// little endian, as every system of ours
		Bool decode( Int n, Int w, Int h )
		{
			const Int from = number(20 + n * 4), to = number(24 + n * 4);
			if (from < 0 || to <= from || (size_t)to > m_data.size())
				return FALSE;
			if (!m_buffer)
			{
				m_buffer = TheDisplay->createVideoBuffer();
				if (!m_buffer || !m_buffer->allocate(w, h))
				{
					close();
					return FALSE;
				}
			}
			Int gotW = 0, gotH = 0, parts = 0;
			stbi_uc *rgb = stbi_load_from_memory(&m_data[from], to - from, &gotW, &gotH, &parts, 3);
			UnsignedByte *out = rgb && gotW == w && gotH == h ? (UnsignedByte *)m_buffer->lock() : nullptr;
			if (out)
			{
				toBuffer(rgb, w, h, out, m_buffer);
				m_buffer->unlock();
				m_shown = n;
			}
			stbi_image_free(rgb);
			return out != nullptr;
		}

		std::vector<UnsignedByte> m_data;		///< "UAF1", width, height, count, pictures in a second, count + 1 places, pictures
		VideoBuffer *m_buffer = nullptr;
		Int m_shown = -1;
	};
	Film s_film;
	const char *const FILM = "Data\\Movies\\UA_Start.uaf";

	const Real LOGO_W = 1000.0f, LOGO_H = LOGO_W * 439.0f / 1933.0f;

	/// The approved name, nothing added to it: quiet dark ground and light that goes slowly over the metal once. since: seconds from the blow
	void drawName( Real since, Real alpha, const Stage& at )
	{
		TheDisplay->drawFillRect(0, 0, (Int)at.w, (Int)at.h, GameMakeColor(6, 6, 6, (Int)(255 * alpha)));
		const Image *logo = picture("UA_Name");
		const Real x = at.x(960.0f), y = at.y(540.0f), halfW = LOGO_W * 0.5f * at.k, halfH = LOGO_H * 0.5f * at.k;
		put(logo, x, y, halfW, halfH, white(part(since, 0.0f, 0.10f) * alpha), FALSE);
		const Real run = part(since, 0.15f, 2.6f);
		if (alpha >= 1.0f && run > 0.0f && run < 1.0f)
		{
			const Real mid = x + mix(-1.3f, 1.3f, run) * halfW, strength = sinf(run * PI);
			for (Int i = 0; i < 8; ++i)
			{
				const Real half = halfW * (0.40f - 0.045f * i);
				clipTo(max(0.0f, mid - half), y - halfH, min(at.w, max(0.0f, mid + half)), y + halfH);
				put(logo, x, y, halfW, halfH, light(16, 14, 9, strength), TRUE);
			}
			clipOff();
		}
	}

	void drawIntro( Real t, const Stage& at )
	{
		if (t >= NAME)
		{
			drawName(t - NAME, 1.0f, at);
			return;
		}
		TheDisplay->drawFillRect(0, 0, (Int)at.w, (Int)at.h, GameMakeColor(0, 0, 0, 255));
		if (t < FILM_END)
			s_film.draw(t);
	}

	/// The whole start is for the first time of a day, later the name is enough. The day stands in a small file of the player
	Bool firstToday()
	{
		char today[16] = "", known[16] = "";
		const time_t now = time(nullptr);
		if (const tm *day = localtime(&now))
			strftime(today, sizeof(today), "%Y-%m-%d", day);
		AsciiString path = TheGlobalData->getPath_UserData();
		path.concat("UA_LastStart.txt");
		if (FILE *file = fopen(path.str(), "r"))
		{
			if (!fgets(known, sizeof(known), file))
				known[0] = 0;
			fclose(file);
		}
		if (strncmp(today, known, 10) == 0)
			return FALSE;
		if (FILE *file = fopen(path.str(), "w"))
		{
			fputs(today, file);
			fclose(file);
		}
		return TRUE;
	}

	/// what the menu still has to load, as a thin line under the name
	void drawProgress( Int percent, Real alpha, const Stage& at )
	{
		if (percent < 0)
			return;
		const Real y = 540.0f + LOGO_H * 0.5f + 96.0f, w = 420.0f;
		const Int h = max(2, (Int)(3.0f * at.k));
		TheDisplay->drawFillRect((Int)at.x(960.0f - w * 0.5f), (Int)at.y(y), (Int)(w * at.k), h, GameMakeColor(255, 255, 255, (Int)(30 * alpha)));
		TheDisplay->drawFillRect((Int)at.x(960.0f - w * 0.5f), (Int)at.y(y), (Int)(w * at.k * clamp01(percent / 100.0f)), h, GameMakeColor(242, 181, 58, (Int)(255 * alpha)));
	}

	//--------------------------------------------------------------------------------------------- the end of a match
	/// Grass right before the camera. It is one picture, cut into thin stripes that lean the more the higher they are
	void drawGrass( Real t, Real shiftX, Color c, const Stage& at )
	{
		const Image *grass = picture("UA_EndGrass");
		const Real h = at.h * 0.24f, w = h * 4.0f, bottom = at.h * 1.035f;
		const Int STRIPES = 20, COPIES = (Int)(at.w / w) + 3;
		for (Int i = 0; i < STRIPES; ++i)
		{
			const Real y0 = floorf(bottom - h * (i + 1) / STRIPES), y1 = floorf(bottom - h * i / STRIPES), high = (i + 0.5f) / STRIPES;
			if (y0 >= at.h)
				continue;
			clipTo(0.0f, max(0.0f, y0), at.w, min(at.h, y1));
			const Real lean = high * high * h * (0.10f * sinf(t * 1.3f) + 0.05f * sinf(t * 3.1f + 1.0f) + 0.06f);
			for (Int n = 0; n < COPIES; ++n)
				put(grass, at.w * 0.5f + shiftX + lean + w * (n - COPIES / 2), bottom - h * 0.5f, w * 0.5f, h * 0.5f, c, FALSE);
		}
		clipOff();
	}

	/// a grid over a picture whose grass gives way to the wind; what stands in it does not move. (x, y) middle, half size
	void drawField( const Image *image, Real t, Real x, Real y, Real halfW, Real halfH, Color c )
	{
		enum { COLS = 48, ROWS = 24 };
		static Coord2D s_points[(COLS + 1) * (ROWS + 1)];
		Coord2D *p = s_points;
		for (Int r = 0; r <= ROWS; ++r)
			for (Int n = 0; n <= COLS; ++n, ++p)
			{
				const Real u = (Real)n / COLS, v = (Real)r / ROWS;
				const Real grass = smooth(part(v, 0.72f, 0.86f)) * smooth(part(u, 0.42f, 0.50f));		// left of it is the road
				// gusts run over the field, each at its own pace
				const Real gust = 0.35f + 0.65f * powf(0.5f + 0.5f * sinf(u * 5.5f - t * 1.15f + v * 2.0f), 2.0f);
				const Real lean = grass * gust * (0.0032f + 0.0030f * sinf(u * 19.0f - t * 3.0f + v * 7.0f) + 0.0013f * sinf(u * 47.0f - t * 5.2f));
				p->x = x + (u * 2.0f - 1.0f + lean * 2.0f) * halfW;
				p->y = y + (v * 2.0f - 1.0f + lean * 0.7f) * halfH;
			}
		TheDisplay->drawImageMesh(image, COLS, ROWS, s_points, c);
	}

	/// a flame of sixteen steps, one goes over into the next. (x, y): its middle, half: half of its height
	/// haze: far away, only the red of it comes through; the full colours turn green in blue air
	void drawFire( Real t, Real x, Real y, Real half, Real strength, Bool haze = FALSE )
	{
		const Real v = t * 13.0f, over = v - floorf(v);
		for (Int i = 0; i < 2; ++i)
		{
			AsciiString name;
			name.format("UA_FFire_%02d", ((Int)floorf(v) + i) & 15);
			put(picture(name.str()), x, y, half * 0.86f, half, light(255, haze ? 132 : 255, haze ? 60 : 255, min(1.0f, strength * (i ? over : 1.0f - over))), TRUE);
		}
	}

	/// The pair of aircraft after a victory. They fly a real path in metres (tools/front/art/path.py holds the same numbers): low over
	/// the head of who looks, round to the sun and away to the front. Every step of it is a picture of the real model
	struct FlightPoint { Coord3D at, ahead, right; Real turn; };
	enum { FLIGHT_STEPS = 330 };
	const Real FLIGHT_STEP = 1.0f / 30.0f, FLIGHT_FOCAL = 32.0f / 36.0f, FLIGHT_PX = 2560.0f;

	const FlightPoint *flight( Int second )
	{
		static FlightPoint s_path[2][FLIGHT_STEPS];
		static Bool s_done = FALSE;
		if (!s_done)
		{
			s_done = TRUE;
			const Real SPEED = 185.0f, RAD = PI / 180.0f;
			Real x = -500.0f, y = 175.0f, z = 58.0f, head = 50.0f * RAD;
			for (Int i = 0; i < FLIGHT_STEPS; ++i)
			{
				const Real t = i * FLIGHT_STEP, turn = -22.0f * RAD * (smooth(part(t, 1.5f, 2.7f)) - smooth(part(t, 3.4f, 5.0f))), climb = mix(0.0f, 0.022f, smooth(part(t, 4.0f, 7.0f)));
				const Coord3D d = { sinf(head) * cosf(climb), cosf(head) * cosf(climb), sinf(climb) };
				// it leans so far that the turn presses the pilot into the seat
				const Real pull = turn * SPEED / 9.81f, flat = sqrtf(d.x * d.x + d.y * d.y);
				Coord3D up = { d.y / flat * pull, -d.x / flat * pull, 1.0f };
				const Real along = up.x * d.x + up.y * d.y + up.z * d.z;
				up.x -= d.x * along; up.y -= d.y * along; up.z -= d.z * along;
				up.normalize();
				const Coord3D right = { d.y * up.z - d.z * up.y, d.z * up.x - d.x * up.z, d.x * up.y - d.y * up.x };
				FlightPoint& a = s_path[0][i], &b = s_path[1][i];
				a.at.x = x; a.at.y = y; a.at.z = z;
				a.ahead = d; a.right = right; a.turn = fabsf(turn) / (22.0f * RAD);
				b = a;
				b.at.x += -26.0f * d.x - 18.0f * right.x - 5.0f * up.x;
				b.at.y += -26.0f * d.y - 18.0f * right.y - 5.0f * up.y;
				b.at.z += -26.0f * d.z - 18.0f * right.z - 5.0f * up.z;
				x += d.x * SPEED * FLIGHT_STEP; y += d.y * SPEED * FLIGHT_STEP; z += d.z * SPEED * FLIGHT_STEP;
				head += turn * FLIGHT_STEP;
			}
		}
		return s_path[second];
	}

	/// a place of the air on the screen: x, y, and in z how large a metre is there
	Coord3D flightOnScreen( const FlightPoint *path, Real step, Real ahead, Real right, Real cx, Real cy, Real width )
	{
		step = max(0.0f, min((Real)FLIGHT_STEPS - 1.001f, step));
		const Int n = (Int)step;
		const Real v = step - n, LEAN = -4.32f * PI / 180.0f;
		const FlightPoint& a = path[n], &b = path[n + 1];
		const Real x = mix(a.at.x, b.at.x, v) + a.ahead.x * ahead + a.right.x * right, y = mix(a.at.y, b.at.y, v) + a.ahead.y * ahead + a.right.y * right, z = mix(a.at.z, b.at.z, v) + a.ahead.z * ahead + a.right.z * right;
		const Real depth = max(20.0f, y * cosf(LEAN) + z * sinf(LEAN)), high = z * cosf(LEAN) - y * sinf(LEAN), metre = FLIGHT_FOCAL / depth * width;
		return { cx + x * metre, cy - high * metre, metre };
	}

	/// a thin white line in the air behind a wing or an engine, wider and weaker with its age
	void drawTrail( const FlightPoint *path, Real step, Real ahead, Real right, Real seconds, Real wide, Color c, Real cx, Real cy, Real width )
	{
		enum { PIECES = 28 };
		Coord2D points[(PIECES + 1) * 2];
		const Real length = min(seconds / FLIGHT_STEP, step);
		if (length < 2.0f)
			return;
		Coord3D before = flightOnScreen(path, step + 1.0f, ahead, right, cx, cy, width);
		for (Int i = 0; i <= PIECES; ++i)
		{
			const Real age = (Real)i / PIECES;
			const Coord3D p = flightOnScreen(path, step - length * age, ahead, right, cx, cy, width);
			Real dx = p.x - before.x, dy = p.y - before.y;
			const Real long_ = max(0.01f, sqrtf(dx * dx + dy * dy)), half = max(1.1f * width / 1920.0f, wide * (0.5f + 1.6f * age) * p.z);
			points[i].x = p.x - dy / long_ * half; points[i].y = p.y + dx / long_ * half;
			points[PIECES + 1 + i].x = p.x + dy / long_ * half; points[PIECES + 1 + i].y = p.y - dx / long_ * half;
			before = p;
		}
		TheDisplay->drawImageMesh(picture("UA_EndDust"), PIECES, 1, points, c);
	}

	/// (cx, cy): middle of the picture, width: the picture is so wide
	void drawFlight( Real seconds, Bool east, Real cx, Real cy, Real width )
	{
		const Real step = seconds / FLIGHT_STEP;
		if (step < 0.0f || step >= FLIGHT_STEPS - 1)
			return;
		const Image *halo = picture("UA_AnnE12");
		const Real seen = (1.0f - 0.45f * part(seconds, 3.0f, 8.0f)) * (1.0f - part(seconds, 8.2f, 10.6f));		// the haze takes them
		for (Int second = 1; second >= 0; --second)
		{
			const FlightPoint *path = flight(second);
			const FlightPoint& at = path[(Int)step];
			const Coord3D p = flightOnScreen(path, step, 0.0f, 0.0f, cx, cy, width);
			// the wings tear white lines out of the wet air as long as the turn is hard; behind the engines hangs a little smoke
			const Real tip = east ? 6.6f : 5.3f, engine = east ? -8.3f : -7.45f;
			if (at.turn > 0.05f)
				for (Int side = -1; side <= 1; side += 2)
					drawTrail(path, step, east ? -3.0f : -2.2f, tip * side, 0.42f, 0.22f, white(0.34f * at.turn * seen), cx, cy, width);
			drawTrail(path, step, engine, 0.0f, 1.1f, 0.62f, east ? GameMakeColor(60, 48, 50, (Int)(80 * seen)) : GameMakeColor(120, 98, 84, (Int)(64 * seen)), cx, cy, width);

			AsciiString name;
			name.format("UA_FJet%s%d_%03d", east ? "E" : "W", second, (Int)step);
			if (const Image *image = picture(name.str()))
			{
				// between the points of the screen too: far away it moves less than one in a picture
				const Real w = image->getImageWidth() * 0.5f / FLIGHT_PX * width, h = image->getImageHeight() * 0.5f / FLIGHT_PX * width;
				const Coord2D corners[4] = { { p.x - w, p.y - h }, { p.x + w, p.y - h }, { p.x - w, p.y + h }, { p.x + w, p.y + h } };
				TheDisplay->drawImageMesh(image, 1, 1, corners, white(seen));
			}

			// the fire in the engines, for who looks into them
			const Real far_ = sqrtf(at.at.x * at.at.x + at.at.y * at.at.y + at.at.z * at.at.z), into = (at.ahead.x * at.at.x + at.ahead.y * at.at.y + at.ahead.z * at.at.z) / far_, heat = smooth(part(into, 0.02f, 0.55f)) * seen;
			if (heat > 0.01f)
				for (Int n = 0; n < (east ? 2 : 1); ++n)
				{
					const Coord3D e = flightOnScreen(path, step, engine, east ? n * 2.0f - 1.0f : 0.0f, cx, cy, width);
					const Real size = max(5.0f * width / 1920.0f, 3.4f * e.z), flicker = 0.92f + 0.08f * sinf(seconds * 61.0f + second * 2.0f + n);
					put(halo, e.x, e.y, size, size, light(255, 138, 58, 0.85f * heat * flicker), TRUE);
					put(halo, e.x, e.y, size * 0.34f, size * 0.34f, light(255, 226, 184, 0.9f * heat * flicker), TRUE);
				}
		}
	}

	/// one pass a minute: rare enough to look up. The first comes soon after the screen has opened
	const Real FLIGHT_EVERY = 58.0f;
	Real flightSecond( Real t ) { const Real v = (t + 0.5f) / FLIGHT_EVERY; return (v - floorf(v)) * FLIGHT_EVERY; }

	/// where a drone is: it comes, stands in the air and looks round, goes on. Parts of the picture
	Coord2D dronePlace( Real age, Int turn, Bool right )
	{
		const Real stop = 0.30f + 0.34f * dice(turn, 5), came = 1.0f - powf(1.0f - part(age, 0.0f, 4.2f), 2.2f), gone = powf(part(age, 9.4f, 14.0f), 2.0f), x = mix(mix(-0.07f, stop, came), 1.09f, gone);
		// gusts push it and it comes back
		return { (right ? x : 1.0f - x) + 0.0030f * sinf(age * 1.7f + turn) + 0.0012f * sinf(age * 4.3f + turn * 2.0f), 0.19f + 0.16f * dice(turn, 2) + 0.05f * (1.0f - came) - 0.07f * gone + 0.0050f * sinf(age * 1.3f + turn * 3.0f) + 0.0016f * sinf(age * 5.1f) };
	}

	void drawDrone( Real age, Int turn, Bool right, Real cx, Real cy, Real width )
	{
		const Real D = 0.12f, height = width * 9.0f / 16.0f;
		const Coord2D a = dronePlace(age - D, turn, right), p = dronePlace(age, turn, right), b = dronePlace(age + D, turn, right);
		const Real speed = (b.x - a.x) / (2.0f * D), push = (b.x - 2.0f * p.x + a.x) / (D * D);
		// it leans to where it wants to go: into the way against the air, back to brake
		const Real lean = max(-0.42f, min(0.42f, speed * 1.1f + push * 1.3f));
		const Real toWay = 1.0f - smooth(part(age, 3.2f, 4.8f)) + smooth(part(age, 8.4f, 9.8f));
		const Real look = (right ? 0.0f : PI) + (1.0f - toWay) * (0.9f * sinf((age - 4.0f) * 0.75f) + 0.5f * sinf((age - 4.0f) * 0.31f + turn));
		const Int way = ((Int)floorf(look / (2.0f * PI) * 64.0f + 0.5f) % 64 + 64) % 64;
		AsciiString name;
		name.format("UA_FDrone_%02d%d", way, (Int)(dice((Int)(age * 60.0f), turn) * 3.0f) % 3);
		const Image *image = picture(name.str());
		if (!image)
			return;
		const Real size = (13.0f + 10.0f * dice(turn, 1)) * (1.0f + 0.10f * sinf(age * 0.5f)) * width / 1920.0f, x = cx + (p.x - 0.5f) * width, y = cy + (p.y - 0.5f) * height, co = cosf(lean), si = sinf(lean);
		Coord2D corners[4];
		for (Int n = 0; n < 4; ++n)
		{
			const Real px = n & 1 ? size : -size, py = (n & 2 ? size : -size) * 0.5f;
			corners[n].x = x + px * co - py * si;
			corners[n].y = y + px * si + py * co;
		}
		TheDisplay->drawImageMesh(image, 1, 1, corners, white(0.95f));
		const Real blink = expf(-(age * 0.8f - floorf(age * 0.8f)) * 7.0f);
		put(picture("UA_AnnE12"), x, y, size * 0.42f, size * 0.42f, light(255, 52, 34, 0.75f * blink), TRUE);
	}

	/// The picture of the end, without words. It has no end: every layer goes round in a time of its own, so it never looks the same.
	/// menu: as the ground of the main screen, with its own pictures (tools/front) in which the soldiers are not part of the picture: UAMen draws them
	void drawPicture( Real t, Bool won, Int side, const Stage& at, Bool menu = FALSE )
	{
		const Bool east = side == 2;
		const Image *halo = picture("UA_AnnE12"), *spark = picture("UA_AnnE15"), *cloud = picture("UA_EndDust");
		AsciiString name;
		TheDisplay->drawFillRect(0, 0, (Int)at.w, (Int)at.h, GameMakeColor(0, 0, 0, 255));

		// a hand holds this camera; behind the menu it stands still
		const Real cover = max(at.w / 1920.0f, at.h / 1080.0f), hand = menu ? 0.0f : 1.0f, moveX = hand * (5.0f * sinf(t * 0.43f) + 3.0f * sinf(t * 0.71f + 1.0f)), moveY = hand * 3.0f * sinf(t * 0.37f + 2.0f);
		const Real breathe = hand * 0.006f * sinf(t * 0.29f);
		const Real farK = cover * (menu ? 1.02f : 1.035f + breathe), nearK = cover * (menu ? 1.02f : 1.050f + breathe * 2.0f);
		const Real farX = at.w * 0.5f + moveX * 0.5f * cover, farY = at.h * 0.5f + moveY * 0.5f * cover, nearX = at.w * 0.5f + moveX * 1.5f * cover, nearY = at.h * 0.5f + moveY * 1.5f * cover - (menu ? 0.0f : 10.0f) * cover;
		const Real horizon = menu ? 0.40f : won ? 0.70f : 0.555f;
		const Real sunX = menu ? (east ? 0.60f : 0.56f) : (east ? 0.70f : 0.44f), sunY = menu ? (east ? 0.375f : 0.365f) : (east ? 0.60f : 0.47f);
		// clouds go over the sun: the light is never quite the same
		const Real sun = menu ? 0.5f + 0.34f * sinf(t * 0.23f) + 0.16f * sinf(t * 0.57f + 1.3f) : 1.0f, ground_ = menu ? mix(won ? 0.88f : 0.90f, 1.0f, sun) : 1.0f;
		const Int shade = (Int)(255.0f * ground_), sky = (Int)(255.0f * mix(0.94f, 1.0f, menu ? sun : 1.0f));

		name.format(menu ? "UA_F%s%sB" : "UA_%s%sB", won ? "Win" : "Lose", east ? "E" : "W");
		put(picture(name.str()), farX, farY, 960.0f * farK, 540.0f * farK, GameMakeColor(sky, sky, sky, 255), FALSE);
		#define FAR_X(v) (farX + ((v) - 0.5f) * 1920.0f * farK)
		#define FAR_Y(v) (farY + ((v) - 0.5f) * 1080.0f * farK)

		// far guns: a short light behind the horizon, sometimes two
		for (Int i = 0; i < 3; ++i)
		{
			const Real every = 5.3f + 2.9f * i, v = t / every + 0.31f * i, age = (v - floorf(v)) * every;
			const Int turn = i * 97 + (Int)floorf(v);
			const Real flash = expf(-age * 9.0f) + (dice(turn, 2) > 0.5f && age > 0.22f ? 0.7f * expf(-(age - 0.22f) * 8.0f) : 0.0f);
			if (flash > 0.02f)
				put(halo, FAR_X(0.06f + 0.88f * dice(turn, 1)), FAR_Y(horizon - 0.01f), 330.0f * farK, 130.0f * farK, light(255, 172, 104, flash * (won ? 0.34f : 0.5f)), TRUE);
		}
		// fires on the horizon
		for (Int f = 0; f < (won ? 2 : menu ? 3 : 4); ++f)
		{
			static const Real MENU_WIN[] = { 0.33f, 0.91f }, MENU_LOSS[] = { 0.10f, 0.28f, 0.62f }, END_WIN[] = { 0.13f, 0.86f }, END_LOSS[] = { 0.12f, 0.30f, 0.60f, 0.86f };
			const Real *atWin = menu ? MENU_WIN : END_WIN, *atLoss = menu ? MENU_LOSS : END_LOSS;
			const Real flicker = 0.17f + 0.05f * sinf(t * 7.3f + f * 2.1f) + 0.04f * sinf(t * 13.1f + f);
			put(halo, FAR_X(won ? atWin[f] : atLoss[f]), FAR_Y(horizon), 150.0f * farK, 90.0f * farK, light(255, 110, 40, flicker), TRUE);
		}
		if (menu)
		{
			if (won)
				put(halo, FAR_X(sunX), FAR_Y(sunY), 620.0f * farK, 420.0f * farK, east ? light(255, 96, 48, 0.10f + 0.16f * sun) : light(255, 176, 92, 0.06f + 0.22f * sun), TRUE);
			// far aircraft fly behind the smoke. A pair passes once in a while, for the side that has won; between two passes a small drone may
			// come: the own ones follow the column, those of the enemy come after the men
			if (won)
				drawFlight(flightSecond(t), east, farX, farY, 1920.0f * farK);
			const Real every = won ? FLIGHT_EVERY : 71.0f, turn = floorf(t / every), age = t - turn * every - (won ? 26.0f : 11.0f) - 9.0f * dice((Int)turn, 11);
			if (age > 0.0f && age < 14.0f)
				drawDrone(age, 7 * (Int)turn + 1, won == east, farX, farY, 1920.0f * farK);
			// the smoke over the fires: foot, height, lean, colour of the hour
			struct Column { Real u, height, lean, phase; };
			static const Column WIN[] = { { 0.72f, 0.20f, 0.20f, 0.61f }, { 0.33f, 0.29f, 0.16f, 0.0f }, { 0.91f, 0.42f, 0.24f, 0.43f } },
				LOSS[] = { { 0.28f, 0.22f, 0.34f, 0.61f }, { 0.62f, 0.27f, 0.32f, 0.29f }, { 0.10f, 0.38f, 0.36f, 0.0f } };
			for (Int f = 0; f < 3; ++f)
			{
				const Column& c = (won ? WIN : LOSS)[f];
				UAScene_smoke(FAR_X(c.u), FAR_Y(horizon + 0.012f), c.height * 1080.0f * farK, c.lean, c.phase, t,
					!won ? (east ? GameMakeColor(132, 112, 102, 236) : GameMakeColor(132, 116, 114, 236)) : east ? GameMakeColor(146, 100, 96, 232) : GameMakeColor(196, 162, 136, 224));
			}
		}
		else if (won)
			drawFlight(flightSecond(t), east, farX, farY, 1920.0f * farK);
		// smoke that rolls over the field behind the people
		for (Int i = 0; i < 12; ++i)
		{
			const Real life = 8.0f + 4.5f * dice(i, 1), v = t / life + dice(i, 2), age = v - floorf(v);
			const Int turn = i + 61 * (Int)floorf(v);
			const Real x = dice(turn, 3) * 1.2f - 0.25f + 0.22f * age, y = horizon + 0.015f - 0.05f * age - 0.02f * dice(turn, 4), size = (90.0f + 90.0f * dice(turn, 5)) * (0.8f + 0.7f * age);
			// each cloud rolls over as it goes
			const Real roll = (dice(turn, 6) - 0.2f) * 2.6f * age + dice(turn, 7) * 6.28f, w = size * 1.5f * farK, cx = FAR_X(x), cy = FAR_Y(y), co = cosf(roll), si = sinf(roll);
			Coord2D p[4];
			for (Int n = 0; n < 4; ++n)
			{
				const Real px = n & 1 ? w : -w, py = n & 2 ? w : -w;
				p[n].x = cx + (px * co - py * si) * 1.4f;
				p[n].y = cy + (px * si + py * co) * 0.62f;
			}
			// before the bright sun it would be a grey hole
			const Real seen = menu && won ? 0.7f * smooth(part(fabsf(cx - FAR_X(sunX)) / farK, 0.6f * w / farK, 0.6f * w / farK + 300.0f)) : 1.0f;
			TheDisplay->drawImageMesh(cloud, 1, 1, p, !won ? GameMakeColor(80, 74, 72, (Int)(120 * sinf(age * PI))) : east ? GameMakeColor(86, 74, 78, (Int)(105 * seen * sinf(age * PI)))
				: GameMakeColor(214, 168, 118, (Int)(84 * seen * sinf(age * PI))));
		}

		// the flames of the far wrecks stand before their smoke: smoke over yellow light looks green
		for (Int f = 0; menu && !won && f < 3; ++f)
		{
			static const Real at[] = { 0.10f, 0.28f, 0.62f };
			drawFire(t * (0.8f + 0.06f * f) + 1.7f * f, FAR_X(at[f] + 0.004f), FAR_Y(horizon - 0.012f), (24.0f + 6.0f * (f & 1)) * farK, 0.62f, TRUE);
		}

		name.format(menu ? "UA_F%s%sF" : "UA_%s%sF", won ? "Win" : "Lose", east ? "E" : "W");
		if (menu)
		{
			// all that was built stands in this picture, from the last tree to the grass
			put(picture(name.str()), nearX, nearY, 960.0f * nearK, 540.0f * nearK, GameMakeColor(shade, shade, shade, 255), FALSE);
			if (won)
				put(halo, FAR_X(sunX), FAR_Y(sunY), 760.0f * nearK, 480.0f * nearK, east ? light(255, 120, 60, 0.03f + 0.07f * sun) : light(255, 186, 104, 0.03f + 0.09f * sun), TRUE);
			else
			{
				// the machine that burns on the road
				UAScene_smoke(FAR_X(0.402f), FAR_Y(0.488f), 0.42f * 1080.0f * farK, 0.30f, 0.52f, t, east ? GameMakeColor(124, 106, 98, 220) : GameMakeColor(116, 110, 112, 220));
				drawFire(t * 0.93f + 0.8f, FAR_X(0.404f), FAR_Y(0.474f), 34.0f * farK, 0.80f, TRUE);
			}
			// dust and mist drift over the road where the column stands
			for (Int i = 0; i < 9; ++i)
			{
				const Real life = 9.0f + 5.0f * dice(i, 11), v = t / life + dice(i, 12), age = v - floorf(v);
				const Int turn = i + 47 * (Int)floorf(v);
				const Real size = (46.0f + 40.0f * dice(turn, 13)) * (0.8f + 0.6f * age) * farK, x = 0.30f + 0.30f * dice(turn, 14) + 0.10f * age, y = 0.466f + 0.018f * dice(turn, 15) - 0.012f * age;
				put(cloud, FAR_X(x), FAR_Y(y), size * 2.4f, size * 0.62f, !won ? GameMakeColor(112, 108, 108, (Int)(58 * sinf(age * PI))) : east ? GameMakeColor(150, 118, 112, (Int)(54 * sinf(age * PI))) : GameMakeColor(240, 196, 140, (Int)(58 * sinf(age * PI))), FALSE);
			}
			UAMen_draw(won ? (east ? UAMEN_VICTORY_EAST : UAMEN_VICTORY_WEST) : (east ? UAMEN_DEFEAT_EAST : UAMEN_DEFEAT_WEST), t, won ? flightSecond(t) : -1.0f, FLIGHT_EVERY,
				nearX - 960.0f * nearK, nearY - 540.0f * nearK, 1920.0f * nearK, 1080.0f * nearK, GameMakeColor(shade, shade, shade, 255));
			name.format("UA_F%s%sG", won ? "Win" : "Lose", east ? "E" : "W");
			drawField(picture(name.str()), t, nearX, nearY, 960.0f * nearK, 540.0f * nearK, GameMakeColor(shade, shade, shade, 255));
		}
		else
			put(picture(name.str()), nearX, nearY, 960.0f * nearK, 540.0f * nearK, white(1.0f), FALSE);

		if (won)
			for (Int i = 0; i < 70; ++i)	// embers in the wind
			{
				const Real life = 5.0f + 6.0f * dice(i, 1), v = t / life + dice(i, 2), age = v - floorf(v);
				const Real x = (dice(i + (Int)floorf(v) * 71, 3) * 1.2f - 0.2f + 0.18f * age + 0.02f * sinf(t * 1.1f + i)) * at.w, y = at.h * (1.02f - 0.80f * age), size = (1.6f + 2.6f * dice(i, 4)) * at.k;
				put(spark, x, y, size * 1.4f, size, light(255, east ? 140 : 180, east ? 70 : 96, (0.55f + 0.35f * sinf(t * 5.0f + i * 1.7f)) * sinf(age * PI)), TRUE);
			}
		else
		{
			// the wreck burns
			const Real fx = nearX + ((menu ? 0.821f : 0.878f) - 0.5f) * 1920.0f * nearK, fy = nearY + ((menu ? 0.442f : 0.54f) - 0.5f) * 1080.0f * nearK;
			const Real flicker = (menu ? 0.10f : 0.30f) + 0.09f * sinf(t * 9.1f) + 0.07f * sinf(t * 17.3f) + 0.04f * sinf(t * 31.0f);
			put(halo, fx, fy, 420.0f * nearK, 260.0f * nearK, light(255, menu ? 84 : 112, menu ? 24 : 36, flicker), TRUE);
			put(halo, fx - 260.0f * nearK, fy + 330.0f * nearK, 620.0f * nearK, 120.0f * nearK, light(255, 112, 36, flicker * 0.35f), TRUE);
			if (menu)
			{
				UAScene_smoke(fx - 14.0f * nearK, fy - 84.0f * nearK, 960.0f * nearK, 0.16f, 0.17f, t, east ? GameMakeColor(124, 100, 90, 244) : GameMakeColor(120, 104, 102, 244));
				drawFire(t, fx + 34.0f * nearK, fy - 66.0f * nearK, 122.0f * nearK, 0.62f + flicker * 0.5f);
			}
			else for (Int i = 0; i < 9; ++i)		// its smoke, from the tips of the flames up
			{
				const Real life = 6.5f, v = t / life + i / 9.0f, age = v - floorf(v), size = (64.0f + 190.0f * age) * nearK, cool = part(age, 0.05f, 0.40f);
				put(cloud, fx + (72.0f + 230.0f * age + 40.0f * (dice(i, 1) - 0.5f)) * nearK, fy - (215.0f + 430.0f * age) * nearK, size * 1.15f, size, GameMakeColor((Int)mix(104.0f, 38.0f, cool), (Int)mix(42.0f, 36.0f, cool), (Int)mix(24.0f, 37.0f, cool), (Int)(150 * part(age, 0.0f, 0.14f) * sinf(min(1.0f, age * 1.15f) * PI))), FALSE);
			}
			for (Int i = 0; i < 56; ++i)
			{
				const Real life = 1.8f + 2.0f * dice(i, 1), v = t / life + dice(i, 2), age = v - floorf(v);
				const Int turn = i + (Int)floorf(v) * 57;
				const Real x = fx + ((dice(turn, 3) - 0.5f) * 130.0f + (60.0f + 170.0f * dice(turn, 5)) * age) * nearK, y = fy - (40.0f + 430.0f * dice(turn, 4)) * age * nearK, size = (2.0f + 3.0f * dice(i, 6)) * at.k;
				put(spark, x, y, size * 1.5f, size, light(255, 150, 60, 1.0f - age), TRUE);
			}
			for (Int i = 0; i < 60; ++i)	// ash comes down
			{
				const Real life = 8.0f + 6.0f * dice(i, 1), v = t / life + dice(i, 2), age = v - floorf(v), size = (1.6f + 2.6f * dice(i, 4)) * at.k;
				const Real x = (dice(i + (Int)floorf(v) * 61, 3) * 1.25f - 0.15f - 0.10f * age + 0.012f * sinf(t * 1.6f + i)) * at.w;
				put(cloud, x, at.h * (1.1f * age - 0.05f), size * 2.0f, size * 1.4f, GameMakeColor(150, 146, 142, 150), FALSE);
			}
			for (Int i = 0; i < 170; ++i)	// rain
			{
				const Real depth = 0.45f + 0.55f * dice(i, 1), v = t * (1.5f + 1.1f * depth) + dice(i, 2), age = v - floorf(v);
				const Real x = (dice(i + (Int)floorf(v) * 171, 3) * 1.15f - 0.02f) * at.w - age * at.h * 0.14f, y = age * at.h * 1.1f - at.h * 0.06f, length_ = 62.0f * depth * at.k;
				TheDisplay->drawLine((Int)x, (Int)y, (Int)(x - length_ * 0.14f), (Int)(y + length_), max(1.0f, 1.3f * at.k * depth), GameMakeColor(176, 194, 214, (Int)(80 * depth)));
			}
		}
		// a ground for the words
		const Int steps = 72, top = (Int)(at.h * 0.58f);
		for (Int i = 0; i < steps; ++i)
		{
			const Int y0 = top + (Int)((at.h - top) * i / steps), y1 = top + (Int)((at.h - top) * (i + 1) / steps);
			TheDisplay->drawFillRect(0, y0, (Int)at.w, y1 - y0, GameMakeColor(4, 5, 6, (Int)((menu ? 160 : 178) * (Real)(i + 1) / steps)));
		}
		drawGrass(t, moveX * 4.0f * cover, !won ? GameMakeColor(74, 82, 92, 255) : east ? GameMakeColor(112, 84, 84, 255) : GameMakeColor(190, 152, 104, 255), at);
		#undef FAR_X
		#undef FAR_Y
	}

	/// The steel plate over the living picture, the battle goes on behind its letters (tools/moments/art/plates.py). The plate of a defeat is
	/// two pieces with a crack between two letters. grown: how much larger than in the end; cracked, open: 0..1; colour: of its metal
	const Real PLATE_W = 2560.0f, PLATE_H = 1440.0f, KEPT_WIN = 256.0f, KEPT_LOSE = 306.0f, STRIP = 200.0f;		// where the kept part begins
	void drawPlate( Bool won, Real grown, Real shakeX, Real shakeY, Real cracked, Real open, Color colour, const Stage& at, Display::DrawImageMode mode = Display::DRAW_IMAGE_ALPHA )
	{
		// wider or higher screens see more of the plate, never its end
		const Real k = max(at.k, max(at.w / (PLATE_W + 60.0f), at.h / (PLATE_H - 4.0f))) * grown;
		struct Piece { const char *name, *strip; Bool right; };
		static const Piece PIECES[2][2] = { { { "UA_PlateLoseA", "UA_PlateLoseL", FALSE }, { "UA_PlateLoseB", "UA_PlateLoseR", TRUE } }, { { "UA_PlateWin", "UA_PlateWinL", FALSE }, { "UA_PlateWin", "UA_PlateWinR", TRUE } } };
		for (Int i = 0; i < 2; ++i)
		{
			const Piece& p = PIECES[won ? 1 : 0][i];
			const Image *image = picture(p.name), *strip = picture(p.strip);
			if (!image)
				continue;
			const Real kept = won ? KEPT_WIN : KEPT_LOSE, side = p.right ? 1.0f : -1.0f;
			const Real x1 = PLATE_W - kept, wide = (Real)image->getImageWidth(), from = won ? kept : p.right ? x1 - wide : kept, to = from + wide;
			// the right piece of a broken plate has slipped: down, away and round a point of its own
			const Real turn = p.right && !won ? 0.040f * cracked : 0.0f, co = cosf(turn), si = sinf(turn), px = 1700.0f, py = 720.0f;
			const Real dx = (p.right && !won ? 24.0f * cracked : 0.0f) + side * open * PLATE_W * 0.56f, dy = p.right && !won ? 44.0f * cracked : 0.0f;
			auto put4 = [&]( const Image *what, Real u0, Real u1 )
			{
				Coord2D q[4];
				for (Int n = 0; n < 4; ++n)
				{
					const Real x = (n & 1 ? u1 : u0) - px, y = (n & 2 ? PLATE_H : 0.0f) - py;
					q[n].x = at.w * 0.5f + shakeX + (px + x * co - y * si + dx - PLATE_W * 0.5f) * k;
					q[n].y = at.h * 0.5f + shakeY + (py + x * si + y * co + dy - PLATE_H * 0.5f) * k;
				}
				TheDisplay->drawImageMesh(what, 1, 1, q, colour, mode);
			};
			if (won)
			{
				// one picture for both leaves: closed it is drawn once, whole; opening each leaf is clipped at its own edge
				if (open <= 0.0f && i == 0)
					put4(image, from, to);
				else if (open > 0.0f)
				{
					const Int edge = (Int)(at.w * 0.5f + shakeX + dx * k), y0 = (Int)(at.h * 0.5f + shakeY - PLATE_H * 0.5f * k), y1 = (Int)(at.h * 0.5f + shakeY + PLATE_H * 0.5f * k);
					clipTo(p.right ? (Real)max(0, edge) : 0.0f, 0.0f, p.right ? at.w : (Real)max(0, edge), at.h);
					if (p.right ? edge < (Int)at.w : edge > 0)
						TheDisplay->drawImage(image, (Int)(edge + (from - PLATE_W * 0.5f) * k), y0, (Int)(edge + (to - PLATE_W * 0.5f) * k), y1, colour, mode);
					clipOff();
				}
			}
			else
				put4(image, from, to);
			// beyond the picture the metal goes on, mirrored
			if (strip)
				p.right ? put4(strip, x1 + STRIP - 1.0f, x1 - 1.0f) : put4(strip, kept + 1.0f, kept - STRIP + 1.0f);
		}
	}

	/// a line of words of the plate, from the left edge of its letters
	void writeLeft( Int slot, const UnicodeString& text, const char *fontName, Real size, Real x, Real y, Color c, const Stage& at )
	{
		if (!s_words[slot])
			write(slot, L" ", fontName, size, 0.0f, 0.0f, GameMakeColor(0, 0, 0, 1), at);
		if (!s_words[slot] || !TheFontLibrary)
			return;
		if (GameFont *font = TheFontLibrary->getFont(AsciiString(fontName), max(8, (Int)(size * at.k * 0.75f + 0.5f)), FALSE))
			if (s_words[slot]->getFont() != font)
				s_words[slot]->setFont(font);
		if (s_words[slot]->getText().compare(text) != 0)
			s_words[slot]->setText(text);
		UnsignedByte r, g, b, a;
		GameGetColorComponents(c, &r, &g, &b, &a);
		if (a > 0)
			s_words[slot]->draw((Int)at.x(x), (Int)at.y(y), c, GameMakeColor(0, 0, 0, a));
	}

	void writeFacts( Real after, Bool won, Int side, Real alpha, const Stage& at );

	// ------------------------------------------------------------------------------------------------ the paint
	const Real WORD_X = 405.0f, WORD_Y = 380.0f, WORD_W = 1750.0f, WORD_H = 540.0f, WORD_SHEET = 1640.0f;		// of the letters in the plate; how wide the whole word is in UA_Words (tools/moments/packwords.py)
	struct Paint { Real bright[3], dark[3], letters[3]; };		// 0..255
	const Paint PAINT[2] = { { { 34.0f, 80.0f, 150.0f }, { 15.0f, 29.0f, 50.0f }, { 208.0f, 232.0f, 250.0f } }, { { 150.0f, 38.0f, 34.0f }, { 50.0f, 16.0f, 17.0f }, { 246.0f, 214.0f, 206.0f } } };

	Real smoother( Real v ) { return v * v * v * (v * (6.0f * v - 15.0f) + 10.0f); }
	const Paint& paint( Bool won, Int side ) { return PAINT[won == (side == 1) ? 0 : 1]; }		// of the side that has won
	Bool hasPaint() { return picture("UA_Paint") && picture("UA_WordWin") && picture("UA_WordLoseA") && picture("UA_WordLoseB"); }

	Color mixed( const Real *a, const Real *b, Real v, Real strength, Real alpha = 1.0f )
	{
		Int c[3];
		for (Int i = 0; i < 3; ++i)
			c[i] = (Int)min(255.0f, max(0.0f, mix(a[i], b[i], v) * strength));
		return GameMakeColor(c[0], c[1], c[2], (Int)(255.0f * clamp01(alpha)));
	}

	/// the painted metal over the whole screen or, with a clip region, a part of it. dark: 0 fresh, 1 ground of the summary
	void drawGround( const Paint& p, Real dark, Real alpha, const Stage& at, Real strength = 1.0f )
	{
		TheDisplay->drawImage(picture("UA_Paint"), 0, 0, (Int)at.w, (Int)at.h, mixed(p.bright, p.dark, dark, strength / 0.62f, alpha));
	}

	/// The word. gone: 0 in the plate, 1 it is the title; the two parts of a broken one come together on the way. dx, dy: units of the plate
	void drawWord( Bool won, Real slip, Real gone, Color c, Real dx, Real dy, const Stage& at )
	{
		const Real k = max(at.k, max(at.w / (PLATE_W + 60.0f), at.h / (PLATE_H - 4.0f)));
		Real tx = 0.0f, ty = 0.0f, tw = 0.0f, th = 0.0f;
		UASummary_title(won, &tx, &ty, &tw, &th);
		const Image *part_[2] = { picture(won ? "UA_WordWin" : "UA_WordLoseA"), won ? nullptr : picture("UA_WordLoseB") };
		if (!part_[0] || (!won && !part_[1]))
			return;
		const Real perPixel = WORD_W / WORD_SHEET, wideA = part_[0]->getImageWidth() * perPixel, wideB = part_[1] ? part_[1]->getImageWidth() * perPixel : 0.0f;
		const Real gap = 15.0f, unit = tw / (won ? wideA : wideA + gap + wideB);
		for (Int i = 0; i < 2; ++i)
		{
			if (!part_[i])
				continue;
			const Real wide = i ? wideB : wideA, x0 = i ? WORD_X + WORD_W - wideB : WORD_X;
			const Real turn = i ? 0.040f * slip : 0.0f, px = 1700.0f, py = 720.0f, mx = x0 + wide * 0.5f, my = WORD_Y + WORD_H * 0.5f;
			// its middle, size and turn in the plate and in the title
			const Real fx = at.w * 0.5f + (px + (mx - px) * cosf(turn) - (my - py) * sinf(turn) + (i ? 24.0f * slip : 0.0f) - PLATE_W * 0.5f) * k;
			const Real fy = at.h * 0.5f + (py + (mx - px) * sinf(turn) + (my - py) * cosf(turn) + (i ? 44.0f * slip : 0.0f) - PLATE_H * 0.5f) * k;
			const Real x = mix(fx, tx + ((i ? wideA + gap : 0.0f) + wide * 0.5f) * unit, gone) + dx * k, y = mix(fy, ty + th * 0.5f, gone) + dy * k;
			const Real halfW = mix(wide * k, wide * unit, gone) * 0.5f, halfH = mix(WORD_H * k, th, gone) * 0.5f, a = turn * (1.0f - gone), co = cosf(a), si = sinf(a);
			Coord2D q[4];
			for (Int n = 0; n < 4; ++n)
			{
				const Real u = n & 1 ? halfW : -halfW, v = n & 2 ? halfH : -halfH;
				q[n].x = x + u * co - v * si;
				q[n].y = y + u * si + v * co;
			}
			TheDisplay->drawImageMesh(part_[i], 1, 1, q, c);
		}
	}

	/// The plate as the paint leaves it: its relief stays, the letters are closed. Without the pale letters it is what they leave behind when they go
	void drawPainted( Bool won, Int side, const Stage& at )
	{
		const Paint& p = paint(won, side);
		drawGround(p, 0.0f, 1.0f, at, 0.42f);		// the crack stays dark
		static const Int ROUND[5][2] = { { -5, -5 }, { 5, -5 }, { -5, 5 }, { 5, 5 }, { 0, 0 } };
		for (Int i = 0; i < 5; ++i)
			drawWord(won, 1.0f, 0.0f, mixed(p.bright, p.bright, 0.0f, 1.12f), (Real)ROUND[i][0], (Real)ROUND[i][1], at);
		// the metal is dark: it is added to itself until it has the colour of the paint
		for (Int i = 0; i < 4; ++i)
		{
			Int c[3];
			for (Int n = 0; n < 3; ++n)
				c[n] = (Int)(255.0f * clamp01(p.bright[n] * 0.9f / 46.0f - i));
			if (i == 0 || c[0] + c[1] + c[2] > 0)
				drawPlate(won, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, GameMakeColor(c[0], c[1], c[2], 255), at, i ? Display::DRAW_IMAGE_ADDITIVE : Display::DRAW_IMAGE_ALPHA);
		}
		// the glowing rim of the letters is painted over as well
		for (Int i = 0; i < 4; ++i)
			drawWord(won, 1.0f, 0.0f, mixed(p.bright, p.bright, 0.0f, 1.05f, 0.45f), ROUND[i][0] * 1.5f, ROUND[i][1] * 1.5f, at);
	}

	/// what is under the finale in this moment must be the world. Afterwards place 0 is the painted plate, place 1 the same without the pale letters
	Bool keepPainted( Bool won, Int side, const Stage& at )
	{
		if (!hasPaint() || !TheDisplay->uaKeep(2))
			return FALSE;
		const Paint& p = paint(won, side);
		drawPainted(won, side, at);
		Bool good = TheDisplay->uaKeep(1);
		drawWord(won, 1.0f, 0.0f, mixed(p.letters, p.letters, 0.0f, 1.0f), 0.0f, 0.0f, at);
		good = TheDisplay->uaKeep(0) && good;
		TheDisplay->uaPutKept(2, 0, 0, (Int)at.w, (Int)at.h);
		return good;
	}

	/// -1..1, soft, the same in every picture
	Real wave( Real v, Int seed )
	{
		const Int n = (Int)floorf(v);
		return mix(dice(n, seed), dice(n + 1, seed), smooth(v - n)) * 2.0f - 1.0f;
	}

	/// Three strokes of a wide brush, from the side of the map of him who has won. t: seconds since they began
	void drawStrokes( Real t, Bool fromLeft, const Stage& at )
	{
		const Int ROWS = 270, w = (Int)at.w;
		static Int s_from[ROWS + 1], s_to[ROWS];
		for (Int i = 0; i <= ROWS; ++i)
			s_from[i] = (Int)(at.h * i / ROWS);
		for (Int i = 0; i < ROWS; ++i)
		{
			const Real v = (Real)i / ROWS * 3.0f + 0.03f * wave(i / 11.0f, 5), band = floorf(min(2.99f, max(0.0f, v))), across = v - band;
			const Real late = band * 0.17f + 0.05f + 0.045f * wave(i / 32.0f, 11) + 0.035f * wave(i / 9.0f, 12) + 0.018f * wave(i / 2.6f, 13) + 0.09f * (0.5f + 0.5f * cosf(across * 2.0f * PI));
			s_to[i] = (Int)(at.w * (t - late) / 0.90f);
		}
		// first what is quite covered, then the thin edge of the wet paint
		const Int EDGE = max(4, (Int)(at.w / 230.0f)), STEPS = 4;
		TheDisplay->beginBatch();
		for (Int s = 0; s <= STEPS; ++s)
			for (Int i = 0; i < ROWS; ++i)
			{
				const Int a = s == 0 ? 0 : s_to[i] + (s - 1) * EDGE, b = min(w, s == 0 ? s_to[i] : a + EDGE), a0 = max(0, a);
				if (b > a0)
					TheDisplay->uaPutKept(0, fromLeft ? a0 : w - b, s_from[i], fromLeft ? b : w - a0, s_from[i + 1], 1.0f - (Real)s / (STEPS + 1));
			}
		TheDisplay->endBatch();
	}

	/// t: seconds since the headquarters was lost; painted: since the paint began, below 0 = not yet
	void drawFinale( Real t, Real painted, Bool won, Int side, const Stage& at )
	{
		const Real after = t - SHUT;
		if (won)
		{
			// it comes down softly and settles once
			const Real come = part(after, -0.80f, 0.0f), rest = after > 0.0f ? expf(-after * 7.0f) * sinf(after * 16.0f) : 0.0f;
			if (come <= 0.0f)
				return;
			drawPlate(TRUE, 1.0f + 0.32f * (1.0f - smooth(come)) - 0.006f * rest, 0.0f, 0.0f, 0.0f, 0.0f, white(smooth(part(come, 0.0f, 0.72f))), at);
			const Real hit = after > -0.04f ? expf(-(after + 0.04f) * 4.0f) : 0.0f;
			for (Int i = 0; hit > 0.02f && i < 4; ++i)
				sparks(5 + i, 12, at.x(250.0f + 470.0f * i), at.y(470.0f), after, 620.0f, at.k);
		}
		else
		{
			// quiet and slow; then the metal gives way
			const Real come = part(after, -0.90f, 0.25f), breaks = after - CRACK;
			if (come <= 0.0f)
				return;
			const Real slip = 0.08f * smooth(part(breaks, 0.0f, 0.22f)) + 0.92f * smoother(part(breaks, 0.10f, SLIPS));
			drawPlate(FALSE, 1.0f + 0.07f * (1.0f - smooth(come)), 0.0f, 0.0f, slip, 0.0f, white(smooth(come)), at);
			// small pieces fall out of the crack
			for (Int i = 0; breaks > 0.0f && i < 34; ++i)
			{
				const Real age = breaks - 0.9f * dice(i, 1), size = (2.0f + 5.0f * dice(i, 2)) * at.k;
				if (age > 0.0f && age < 1.4f)
					TheDisplay->drawFillRect((Int)(at.x(1120.0f + 90.0f * (dice(i, 3) - 0.5f) + 60.0f * (dice(i, 4) - 0.5f) * age)), (Int)at.y(1000.0f * dice(i, 5) + 620.0f * age * age), (Int)size + 1, (Int)size + 1, GameMakeColor(74, 68, 62, 255));
			}
		}
		if (painted > 0.0f)
			drawStrokes(painted, won == (side == 1), at);
		writeFacts(after, won, side, 1.0f, at);
	}

	/// The match is gone and the summary is there, below: the word goes to its place, the paint gets dark, then the page comes up in four parts
	void drawOpening( Real t, Bool won, Int side, const Stage& at )
	{
		const Paint& p = paint(won, side);
		const Real gone = smoother(part(t, 0.15f, 1.55f)), dark = smooth(part(t, 0.15f, 1.35f));
		const Int w = (Int)at.w, h = (Int)at.h, x = (Int)(at.w * 0.5f + 0.197f * 1920.0f * at.k), y0 = (Int)at.y(556.0f), y1 = (Int)at.y(944.0f);
		const Int PARTS[4][4] = { { 0, 0, x, y0 }, { 0, y0, x, y1 }, { x, 0, w, y1 }, { 0, y1, w, h } };
		for (Int i = 0; i < 4; ++i)
		{
			const Real over = 1.0f - smooth(part(t, 1.10f + 0.16f * i, 1.80f + 0.16f * i));
			if (over <= 0.0f)
				continue;
			clipTo((Real)PARTS[i][0], (Real)PARTS[i][1], (Real)PARTS[i][2], (Real)PARTS[i][3]);
			drawGround(p, dark, over, at);
			clipOff();
		}
		const Real relief = 1.0f - smooth(part(t, 0.10f, 0.95f));
		if (relief > 0.0f)
			TheDisplay->uaPutKept(1, 0, 0, w, h, relief);
		// a shadow under it while it is on its way
		drawWord(won, 1.0f, gone, GameMakeColor(0, 0, 0, (Int)(120 * smooth(part(t, 0.10f, 0.5f)) * (1.0f - part(gone, 0.8f, 1.0f)))), 5.0f, 8.0f, at);
		drawWord(won, 1.0f, gone, mixed(p.letters, p.letters, 0.0f, 1.0f), 0.0f, 0.0f, at);
		writeFacts(100.0f, won, side, 1.0f - smooth(part(t, 0.0f, 0.40f)), at);
	}

	/// one or two facts below the word; after: seconds since the plate
	void writeFacts( Real after, Bool won, Int side, Real alpha, const Stage& at )
	{
		const Real told = won ? 0.55f : 1.0f;
		const Real x = 88.0f, y = won ? 826.0f : 840.0f;
		UnicodeString line;
		const Int minute = (Int)s_fallFrame / (60 * LOGICFRAMES_PER_SECOND) + 1;
		const Bool east = won == (side == 1);
		line.format(s_stands
			? (east ? UA_T(L"\u0421\u0445\u0456\u0434 \u0432\u0438\u0431\u0443\u0432 \u0437 \u0431\u043e\u044e \u043d\u0430 %d-\u0439 \u0445\u0432\u0438\u043b\u0438\u043d\u0456", L"The East left the battle in minute %d") : UA_T(L"\u0417\u0430\u0445\u0456\u0434 \u0432\u0438\u0431\u0443\u0432 \u0437 \u0431\u043e\u044e \u043d\u0430 %d-\u0439 \u0445\u0432\u0438\u043b\u0438\u043d\u0456", L"The West left the battle in minute %d"))
			: (east ? UA_T(L"\u0428\u0442\u0430\u0431 \u0421\u0445\u043e\u0434\u0443 \u0432\u043f\u0430\u0432 \u043d\u0430 %d-\u0439 \u0445\u0432\u0438\u043b\u0438\u043d\u0456", L"The headquarters of the East fell in minute %d") : UA_T(L"\u0428\u0442\u0430\u0431 \u0417\u0430\u0445\u043e\u0434\u0443 \u0432\u043f\u0430\u0432 \u043d\u0430 %d-\u0439 \u0445\u0432\u0438\u043b\u0438\u043d\u0456", L"The headquarters of the West fell in minute %d")), minute);
		writeLeft(0, line, "UAOswald", 38.0f, x, y, GameMakeColor(239, 236, 226, (Int)(255 * alpha * part(after, told, told + 0.4f))), at);
		if (!s_fact.isEmpty())
			writeLeft(1, s_fact, "UAInterBold", 28.0f, x, y + 62.0f, GameMakeColor(214, 218, 201, (Int)(255 * alpha * part(after, told + 0.35f, told + 0.75f))), at);
	}

	/// milliseconds. A self-test on a slow machine may take the frames of the match for it, to see every part of the finale
	UnsignedInt s_drawn = 0;		///< pictures of this program
	UnsignedInt uaClock()
	{
		static const Bool s_byFrames = UASelfTest_on() && getenv("UA_SELFTEST_STEADY") != nullptr;
		return s_byFrames && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() ? TheGameLogic->getFrame() * 1000 / LOGICFRAMES_PER_SECOND : timeGetTime();
	}

	Real seconds() { return s_kind == FINALE || s_kind == OPENS ? s_now : (Real)(uaClock() - s_begin) / 1000.0f; }

	/// Once in every picture. One that has taken long, because something was read from the disk, does not make the end jump: it goes on where it was
	void tick()
	{
		static const Bool s_byPictures = UASelfTest_on() && getenv("UA_SELFTEST_STEADY") != nullptr;
		const UnsignedInt now = timeGetTime();
		const Real passed = (Real)(now - s_ticked) / 1000.0f;
		const Real step = FramePacer::UA_Step > 0.0f ? FramePacer::UA_Step : s_byPictures ? 1.0f / LOGICFRAMES_PER_SECOND : passed > 0.12f ? 0.034f : passed;
		s_ticked = now;
		s_flown += step;
		s_now += step * s_rate;
		if (s_rate > 1.0f && s_now > SHUT - 0.8f)
			s_rate = 1.0f;
	}

	void begin( Kind kind )
	{
		s_kind = kind;
		s_begin = uaClock();
		s_ticked = timeGetTime();
		s_now = 0.0f;
		s_rate = 1.0f;
		s_hurried = FALSE;
		s_first = kind == INTRO;
	}

	/// silent while the sounds have no such event
	UnsignedInt sound( const char *name )
	{
		AudioEventRTS event{AsciiString(name)};
		return TheAudio && TheAudio->findAudioEventInfo(event.getEventName()) ? TheAudio->addAudioEvent(&event) : 0;
	}

	/// the pictures of the end are read from the disk while the building still stands, one in every picture
	void warm( Int n )
	{
		const char *const NAMES[] = { s_won ? "UA_PlateWin" : "UA_PlateLoseA", "UA_AnnE15", "UA_Paint", "UA_WordWin" };
		if (n < (Int)ARRAY_SIZE(NAMES))
			put(picture(NAMES[n]), 1.0f, 1.0f, 1.0f, 1.0f, GameMakeColor(255, 255, 255, 1), FALSE);
	}
	Int s_warmed = 0;

	/// What is heard in the finale and when, in seconds of it. The film sounds like the world, the plate like iron, and behind it the fire is dull
	struct Cue { Real second; const char *won, *lost; Bool falls; };		// falls: only when the building does
	const Cue CUES[] =
	{
		{ 1.80f, "UA_EndFilm", "UA_EndFilm", TRUE },		// all blows of UAFall.cpp from the first great one on, and the fall
		{ 1.95f, "UA_EndFire", "UA_EndFire", TRUE },
		{ SHUT - 0.95f, nullptr, "UA_PlateLose", FALSE },
		{ SHUT - 0.05f, "UA_PlateWin", nullptr, FALSE },
		{ SHUT + 0.02f, "UA_EndFireDull", nullptr, TRUE },
		{ SHUT + 0.25f, nullptr, "UA_EndFireDull", TRUE },
		{ SHUT + CRACK, nullptr, "UA_PlateCrack", FALSE },
	};
	Real s_heard = 0.0f;			///< up to here
	Bool s_sung = FALSE, s_brushed = FALSE;
	UnsignedInt s_filmSound = 0, s_fire = 0;

	void silence( UnsignedInt& handle )
	{
		if (handle != 0 && TheAudio)
			TheAudio->removeAudioEvent(handle);
		handle = 0;
	}
	void noFire()
	{
		silence(s_filmSound);
		silence(s_fire);
	}

	void hear( Real t )
	{
		for (Int i = 0; i < (Int)ARRAY_SIZE(CUES); ++i)
		{
			const Cue& c = CUES[i];
			const char *name = s_won ? c.won : c.lost;
			if (!name || c.second <= s_heard || c.second > t || t - c.second > 0.5f || (c.falls && s_stands))		// what a click has left out stays silent
				continue;
			const Bool fire = strncmp(name, "UA_EndFire", 10) == 0;
			if (fire)
				silence(s_fire);
			const UnsignedInt handle = sound(name);
			if (fire)
				s_fire = handle;
			else if (c.second < SHUT - 1.0f)
				s_filmSound = handle;
			else if (s_hurried)
				silence(s_filmSound);		// a click has cut the film short
		}
		s_heard = max(s_heard, t);
		if (s_paintAt > 0.0f && !s_brushed && t >= s_paintAt)
		{
			s_brushed = TRUE;
			sound("UA_Paint");
		}
		if (!s_sung && t > (s_won ? SHUT - 0.30f : SHUT + 0.50f))		// a track needs 0.3 s to begin
		{
			s_sung = TRUE;
			UAMusic_word(s_won);
		}
	}

	void battleSounds( Real volume )
	{
		static Real s_volume = 1.0f;
		if (TheAudio && fabsf(volume - s_volume) > 0.02f)
		{
			s_volume = volume;
			TheAudio->setVolume(volume, AudioAffect_Sound3D);
		}
	}

	/// while the announcer speaks, blasts and fire have half their volume, so that the end of the sentence is heard
	void giveWay( Bool speaks )
	{
		static Bool s_gives = FALSE;
		if (TheAudio && speaks != s_gives)
		{
			s_gives = speaks;
			TheAudio->uaSoundDuck(speaks ? 0.5f : 1.0f, speaks ? 0.15f : 0.4f);
		}
	}
	/// the end of a match silences everything at once; before it all goes away softly
	Bool s_quiet = FALSE;
	void quiet( Bool on )
	{
		if (!TheAudio || on == s_quiet)
			return;
		s_quiet = on;
		if (on)
			TheAudio->uaMusicEnds(0.45f);
		TheAudio->uaSoundDuck(on ? 0.0f : 1.0f, on ? 0.42f : 0.05f);
	}
	void battleSoundsBack()
	{
		quiet(FALSE);
		battleSounds(1.0f);
		giveWay(FALSE);
	}

	/// one more thing about the match under the word
	UnicodeString fact()
	{
		UnicodeString line, name;
		Int killed = 0, lost = 0, kills = 0;
		UASummary_side(&killed, &lost);
		if (!s_won && UASummary_best(&name, &kills))
			line.format(UA_T(L"\u041d\u0430\u0439\u043a\u0440\u0430\u0449\u0438\u0439 \u0443 \u0431\u043e\u044e: %ls, \u0437\u043d\u0438\u0449\u0435\u043d\u043e %d", L"Best in battle: %ls, destroyed %d"), name.str(), kills);
		else if (killed > 0)
			line.format(UA_T(L"\u0417\u043d\u0438\u0449\u0438\u043b\u0438 \u0440\u0430\u0437\u043e\u043c %d, \u0432\u0442\u0440\u0430\u0442\u0438\u043b\u0438 %d", L"Destroyed together %d, lost %d"), killed, lost);
		else
			line = UnicodeString(L" ");
		return line;
	}

	/// The player goes on: out of the match and to the summary
	void leaveMatch()
	{
		noFire();
		s_left = TRUE;
		// friends in a network match may still look at their picture; for them it is as if this player had left by the menu
		if (TheNetwork)
			TheMessageStream->appendMessage(GameMessage::MSG_SELF_DESTRUCT)->appendBooleanArgument(TRUE);
		TheGameLogic->exitGame();
		UAEnd_leaves();
	}
}

Bool UAMoment_hasIntro()
{
	return picture("UA_Name") != nullptr;
}

void UAMoment_startIntro()
{
	begin(INTRO);
}

Bool UAMoment_introRuns()
{
	return s_kind == INTRO && (s_first || seconds() < INTRO_END);
}

Bool UAMoment_alone()
{
	return s_kind == INTRO || (s_kind == FINALE && s_left);
}


void UAMoment_introOver()
{
	if (s_kind != INTRO)
		return;
	s_film.close();
	begin(WAITS);
}

void UAMoment_fall( Int loser )
{
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (s_kind == FINALE || !me || me->isPlayerObserver() || !TheScriptEngine || !picture("UA_PlateWin") || !picture("UA_PlateLoseA") || !picture("UA_Victory"))
		return;
	const Int side = UAHud_side(me);
	if (side != 1 && side != 2)
		return;
	s_won = side != loser;
	s_side = side;
	s_stands = FALSE;
	s_fallFrame = TheGameLogic->getFrame();
	s_fact.clear();
	UAMoment_photoOver();
	s_left = FALSE;
	s_result = TRUE;
	s_warmed = 0;
	s_heard = 0.0f;
	s_sung = s_brushed = FALSE;
	s_flown = s_paintAt = 0.0f;
	s_painted = FALSE;
	s_filmSound = s_fire = 0;
	begin(FINALE);
	UAMusic_hush();
	UAEnd_begins();
	UAEnd_step("the finale begins, %s, %s", s_won ? "victory" : "defeat", TheNetwork ? "network match" : "no network");
	if (UASelfTest_on())
		fprintf(stderr, "[SELFTEST] MOMENT frame %u the headquarters of side %d falls, won %d\n", TheGameLogic->getFrame(), loser, (int)s_won);
}

void UAMoment_gaveUp( Bool won )
{
	const Player *me = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	const Int side = me ? UAHud_side(me) : 0;
	if (UAMoment_end() || !UAHud_on() || (side != 1 && side != 2))
		return;
	UAMoment_fall(won ? 3 - side : side);
	s_stands = UAMoment_end();
}

Bool UAMoment_gaveUpLast() { return s_result && s_stands; }

Bool UAMoment_stands() { return s_kind == FINALE && s_stands; }

Bool UAMoment_falls( Real *second, Int *loser )
{
	if (s_kind != FINALE || s_left)
		return FALSE;
	*second = seconds();
	*loser = s_won ? 3 - s_side : s_side;
	return TRUE;
}

Real UAMoment_flown() { return s_flown; }

Bool UAMoment_shut() { return s_kind == FINALE && s_now > SHUT + 0.25f; }

Bool UAMoment_end()
{
	return s_kind == FINALE;
}

Bool UAMoment_holds()
{
	return s_kind == FINALE && !s_left;
}

void UAMoment_over()
{
	if (s_kind == FINALE)
	{
		const Bool parts = s_left;
		begin(parts ? OPENS : NOTHING);
		s_sung = FALSE;
	}
	battleSoundsBack();
}

void UAMoment_newMatch()
{
	s_kind = s_kind == FINALE || s_kind == OPENS ? NOTHING : s_kind;
	noFire();
	battleSoundsBack();
	s_result = FALSE;
	UAEnd_over();
}

UnsignedInt UAMoment_fallFrame() { return s_result ? s_fallFrame : 0; }

Int UAMoment_result() { return !s_result ? 0 : s_won ? 1 : -1; }

Bool UAMoment_backdrop()
{
	if (!s_result || !TheDisplay || !hasPaint())
		return FALSE;
	drawGround(paint(s_won, s_side), 1.0f, 1.0f, Stage());
	return TRUE;
}

Bool UAMoment_title( Real *width )
{
	if (!s_result || !TheDisplay || !hasPaint())
		return FALSE;
	Real x, y, w, h;
	UASummary_title(s_won, &x, &y, &w, &h, width);
	const Paint& p = paint(s_won, s_side);
	if (s_kind != OPENS)			// it is still on its way
		drawWord(s_won, 1.0f, 1.0f, mixed(p.letters, p.letters, 0.0f, 1.0f), 0.0f, 0.0f, Stage());
	return TRUE;
}

Bool UAMoment_menuHas( Bool won, Int side )
{
	AsciiString name;
	name.format("UA_F%s%sF", won ? "Win" : "Lose", side == 2 ? "E" : "W");
	return picture(name.str()) && picture("UA_EndDust") && picture("UA_EndGrass");
}

void UAMoment_menu( Bool won, Int side, Bool calm )
{
	// the clock of the scene begins with the screen, 4 s before a pass, so that he does not wait a minute for the first one
	static UnsignedInt s_from = 0, s_last = 0;
	const UnsignedInt now = timeGetTime();
	if (s_last == 0 || now - s_last > 20000)
		s_from = now - (UnsignedInt)((FLIGHT_EVERY - 4.5f) * 1000.0f);
	s_last = now;
	drawPicture(calm ? 14.0f : ((now - s_from) & 0xffffff) / 1000.0f, won, side, Stage(), TRUE);
}

static AsciiString s_photoPath;
static VideoBuffer *s_photo = nullptr;

void UAMoment_photoOver()
{
	delete s_photo;
	s_photo = nullptr;
	s_photoPath.clear();
}

Bool UAMoment_photo( const char *path, Int x0, Int y0, Int x1, Int y1 )
{
	if (s_photoPath.compare(path) != 0)
	{
		UAMoment_photoOver();
		s_photoPath = path;
		std::vector<UnsignedByte> data;
		if (FILE *file = fopen(path, "rb"))
		{
			UnsignedByte part_[16384];
			for (size_t n; (n = fread(part_, 1, sizeof(part_), file)) > 0 && data.size() < 4u << 20; )
				data.insert(data.end(), part_, part_ + n);
			fclose(file);
		}
		Int w = 0, h = 0, parts = 0;
		stbi_uc *rgb = data.empty() ? nullptr : stbi_load_from_memory(data.data(), (Int)data.size(), &w, &h, &parts, 3);
		UAPhotoLight light;
		for (Int y = 0; rgb && y < h; y += 9)
			for (Int x = 0; x < w; x += 9)
				light.add(rgb[(y * w + x) * 3], rgb[(y * w + x) * 3 + 1], rgb[(y * w + x) * 3 + 2]);
		if (rgb && w <= 2048 && h <= 2048 && light.good())
		{
			s_photo = TheDisplay->createVideoBuffer();
			UnsignedByte *out = s_photo && s_photo->allocate(w, h) ? (UnsignedByte *)s_photo->lock() : nullptr;
			if (out)
			{
				toBuffer(rgb, w, h, out, s_photo);
				s_photo->unlock();
			}
			else
			{
				delete s_photo;
				s_photo = nullptr;
			}
		}
		stbi_image_free(rgb);
	}
	if (!s_photo)
		return FALSE;
	TheDisplay->drawVideoBuffer(s_photo, x0, y0, x1, y1);
	return TRUE;
}

void UAMoment_loading( Int percent )
{
	s_percent = percent;
}

Bool UAMoment_covers()
{
	return s_kind == INTRO || s_kind == WAITS;
}

Bool UAMoment_press()
{
	if (s_kind == INTRO)
	{
		// at once to the name, not to a black screen
		if (seconds() < INTRO_END)
			s_begin = uaClock() - (UnsignedInt)(INTRO_END * 1000.0f);
		if (s_sound != 0 && TheAudio)
			TheAudio->removeAudioEvent(s_sound);
		s_sound = 0;
		return TRUE;
	}
	if (s_kind == FINALE && !s_left)
	{
		const Real t = seconds();
		if (t > MAY_SKIP && t < SHUT - 0.8f)		// a click of the battle does nothing; later ones go from step to step
		{
			s_rate = 5.0f;
			s_hurried = TRUE;
		}
		else if (t > SHUT + 0.5f && s_paintAt == 0.0f)
			s_paintAt = s_won ? t : max(t, SHUT + CRACK + SLIPS);
	}
	return s_kind == FINALE;
}

void UAMoment_draw( Bool loadScreen )
{
	if (!TheDisplay)
		return;
	++s_drawn;
	if (s_testKind >= 0)
	{
		const Stage at;
		if (s_testKind == 0)
		{
			if (!s_film.isOpen())
				s_film.open(FILM);
			drawIntro(s_testSecond, at);
		}
		else
			drawFinale(s_testSecond, -1.0f, s_testKind < 3, s_testKind % 2 ? 1 : 2, at);
		return;
	}
	if (s_kind == NOTHING)
		return;
	const Stage at;
	switch (s_kind)
	{
		case INTRO:
			if (s_first)
			{
				put(picture("UA_Name"), 1.0f, 1.0f, 1.0f, 1.0f, GameMakeColor(255, 255, 255, 1), FALSE);
				s_short = !firstToday() || !s_film.open(FILM);
				s_first = FALSE;
				s_begin = timeGetTime() - (s_short ? (UnsignedInt)(NAME * 1000.0f) : 0);
				s_sound = sound(s_short ? "UA_MomentLogo" : "UA_MomentIntro");
			}
			drawIntro(seconds(), at);
			break;
		case WAITS:
			if (loadScreen)
			{
				drawName(100.0f, 1.0f, at);
				drawProgress(s_percent, 1.0f, at);
			}
			else
				begin(LEAVES);
			break;
		case LEAVES:
		{
			const Real alpha = 1.0f - smooth(part(seconds(), 0.05f, LEAVE));
			if (alpha <= 0.0f)
			{
				s_kind = NOTHING;
				break;
			}
			drawName(100.0f, alpha, at);
			drawProgress(s_percent < 0 ? -1 : 100, alpha, at);
			break;
		}
		case FINALE:
		{
			tick();
			if (s_stands && !s_left && s_now > STILL && s_now < SHUT - 0.9f)
				s_now = SHUT - 0.9f;
			const Real t = seconds();
			const Bool inMatch = TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
			if (!inMatch && !s_left)
			{
				UAMoment_newMatch();		// the match ended in another way
				break;
			}
			if (s_left)
			{
				// the world is gone and the summary is not there yet: nothing changes in the picture
				if (!s_painted || !TheDisplay->uaPutKept(0, 0, 0, (Int)at.w, (Int)at.h))
					drawPlate(s_won, 1.0f, 0.0f, 0.0f, 1.0f, 0.0f, white(1.0f), at);
				writeFacts(100.0f, s_won, s_side, 1.0f, at);
				break;
			}
			if (t > 0.9f)
				warm(s_warmed++);
			if (t > SHUT - 1.0f)		// the battle goes on behind the plate: the numbers here and in the summary are the same to the end
				s_fact = fact();
			hear(t);
			giveWay(UAFeed_finaleSounds() && t < SHUT - 0.3f);
			battleSounds(1.0f - 0.45f * part(t, 0.0f, 1.0f) - 0.37f * part(t, SHUT - 0.2f, SHUT + 1.0f));
			if (s_paintAt == 0.0f && t > SHUT + (s_won ? STAYS : STAYS_LOST))
				s_paintAt = t;
			if (s_paintAt > 0.0f && t >= s_paintAt && !s_painted)
			{
				s_painted = keepPainted(s_won, s_side, at);
				UAEnd_step("the plate is painted, picture kept %d", (Int)s_painted);
			}
			drawFinale(t, s_painted ? t - s_paintAt : -1.0f, s_won, s_side, at);
			if (s_paintAt > 0.0f && t > s_paintAt + PAINTS - 0.42f)
				quiet(TRUE);
			if (s_paintAt > 0.0f && t > s_paintAt + PAINTS)
				leaveMatch();
			break;
		}
		case OPENS:
		{
			tick();
			const Real t = seconds();
			if (!s_sung && t > 0.05f)		// not earlier: the end of the match has silenced everything
			{
				s_sung = TRUE;
				sound("UA_TitleGoes");
			}
			if (t >= OPENING || !hasPaint())
			{
				s_kind = NOTHING;
				TheDisplay->uaDropKept();
			}
			else
				drawOpening(t, s_won, s_side, at);
			break;
		}
		default:
			break;
	}
}

void UAMoment_test( Int kind, Real second )
{
	s_testKind = kind;
	s_testSecond = second;
}
