// UA build: see UATable.h. Everything flat is thrown onto the picture here and drawn past the renderer, in points of the target.

#include "W3DDevice/GameClient/UATable.h"
#include "W3DDevice/GameClient/UAHall.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"

#include "Common/FileSystem.h"
#include "Common/file.h"
#include "GameClient/UADiorama.h"
#include "GameClient/UALang.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/shader.h"
#include "WW3D2/texture.h"

#include <initializer_list>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

namespace
{
	const Real METRE = 6.3f, TURN = -7.0f * 3.14159265f / 180.0f, MIDDLE_X = -6.0f, MIDDLE_Y = -50.0f;		// as in tools/menu/table/plate.py
	const Real MAP_WIDE = 2.14f, MAP_DEEP = 1.4545f, MAP_HIGH = 0.944f;
	enum { MAP_X = 2048, MAP_Y = 1392, MARKS_X = 1024, MARKS_Y = 512 };		// points of the drawing tools/menu/table/live.html, places on the map are given in them

	struct Point { Real x, y, z, rhw; DWORD color; Real u, v; };
	enum { FORMAT = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1 };

	/// throws places of the world onto the target
	struct Throw
	{
		const UAHallView& view;
		Vector3 eye, right, up, back;
		Real left, top, wide, high, deep;
		Throw( const UAHallView& v, LPDIRECT3DDEVICE8 dev ) : view(v)
		{
			D3DVIEWPORT8 port = {};
			dev->GetViewport(&port);
			left = (Real)port.X - 0.5f;
			top = (Real)port.Y - 0.5f;
			wide = (Real)port.Width;
			high = (Real)port.Height;
			eye = v.camera.Get_Translation();
			right = v.camera.Get_X_Vector();
			up = v.camera.Get_Y_Vector();
			back = v.camera.Get_Z_Vector();
			deep = v.far_ / (v.far_ - v.close_);
		}
		Point operator()( const Vector3& at, DWORD color, Real u, Real w ) const
		{
			const Vector3 d = at - eye;
			const Real away = max(view.close_, -Vector3::Dot_Product(d, back));
			return { left + wide * (0.5f + 0.5f * Vector3::Dot_Product(d, right) / (away * view.tanX)), top + high * (0.5f - 0.5f * Vector3::Dot_Product(d, up) / (away * view.tanY)), deep * (away - view.close_) / away, 1.0f / away, color, u, w };
		}
	};

	/// states of the device for flat things, given back at the end
	class Flat
	{
		struct State { D3DRENDERSTATETYPE state; DWORD value, kept; };
		struct Stage { DWORD stage; D3DTEXTURESTAGESTATETYPE state; DWORD value, kept; };
		LPDIRECT3DDEVICE8 m_dev;
		std::vector<State> m_states;
		std::vector<Stage> m_stages;
	public:
		Flat( LPDIRECT3DDEVICE8 dev, Bool depth, Bool blend, Bool add ) : m_dev(dev)
		{
			Renderer::Apply_Render_State_Changes();
			m_states = {
				{ D3DRS_LIGHTING, FALSE }, { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_FOGENABLE, FALSE }, { D3DRS_ALPHATESTENABLE, FALSE }, { D3DRS_ZENABLE, (DWORD)(depth ? TRUE : FALSE) }, { D3DRS_ZWRITEENABLE, (DWORD)(depth ? TRUE : FALSE) },
				{ D3DRS_ZFUNC, D3DCMP_LESSEQUAL }, { D3DRS_ALPHABLENDENABLE, (DWORD)(blend ? TRUE : FALSE) }, { D3DRS_SRCBLEND, D3DBLEND_SRCALPHA }, { D3DRS_DESTBLEND, (DWORD)(add ? D3DBLEND_ONE : D3DBLEND_INVSRCALPHA) } };
			m_stages = {
				{ 0, D3DTSS_COLOROP, D3DTOP_MODULATE }, { 0, D3DTSS_COLORARG1, D3DTA_TEXTURE }, { 0, D3DTSS_COLORARG2, D3DTA_DIFFUSE }, { 0, D3DTSS_ALPHAOP, D3DTOP_MODULATE }, { 0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE }, { 0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE },
				{ 0, D3DTSS_TEXCOORDINDEX, 0 }, { 0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE }, { 0, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP }, { 0, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP }, { 0, D3DTSS_MINFILTER, D3DTEXF_ANISOTROPIC }, { 0, D3DTSS_MAXANISOTROPY, 8 }, { 0, D3DTSS_MAGFILTER, D3DTEXF_LINEAR }, { 0, D3DTSS_MIPFILTER, D3DTEXF_LINEAR },
				{ 1, D3DTSS_COLOROP, D3DTOP_DISABLE }, { 1, D3DTSS_ALPHAOP, D3DTOP_DISABLE } };
			for (State& s : m_states)
			{
				dev->GetRenderState(s.state, &s.kept);
				dev->SetRenderState(s.state, s.value);
			}
			for (Stage& s : m_stages)
			{
				dev->GetTextureStageState(s.stage, s.state, &s.kept);
				dev->SetTextureStageState(s.stage, s.state, s.value);
			}
			dev->SetPixelShader(0);
			dev->SetVertexShader(FORMAT);
			dev->SetTexture(1, nullptr);
		}
		void draw( IDirect3DBaseTexture8 *texture, const std::vector<Point>& points )
		{
			m_dev->SetTexture(0, texture);
			if (points.size() >= 3)
				m_dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, (UINT)points.size() / 3, points.data(), sizeof(Point));
		}
		~Flat()
		{
			for (const Stage& s : m_stages)
				m_dev->SetTextureStageState(s.stage, s.state, s.kept);
			for (const State& s : m_states)
				m_dev->SetRenderState(s.state, s.kept);
			m_dev->SetTexture(0, nullptr);
			m_dev->SetStreamSource(0, nullptr, 0);
			Renderer::Invalidate_Cached_Render_States();
			ShaderClass::Invalidate();
		}
	};

	void quad( std::vector<Point>& to, const Point& a, const Point& b, const Point& c, const Point& d )		// round its edge
	{
		for (const Point *p : { &a, &b, &c, &a, &c, &d })
			to.push_back(*p);
	}

	DWORD shade( DWORD color, Real alpha ) { return (color & 0xffffff) | ((DWORD)(min(1.0f, max(0.0f, alpha)) * 255.0f + 0.5f) << 24); }

	/// a place on the map, in points of its drawing
	/// the drawing shows the real map but for a strip above and below; down: from its upper edge, 0..1
	Real row( Real down ) { return (down - 0.02f) / 0.96f; }

	Vector3 onMap( Real x, Real y ) { return uaTableAt((x / MAP_X - 0.5f) * MAP_WIDE, (0.5f - y / MAP_Y) * MAP_DEEP, MAP_HIGH + 0.001f); }

	struct Marks
	{
		const Throw& throw_;
		std::vector<Point> points;
		/// a part of the picture of marks, turned round its middle
		void put( Real x, Real y, Real u, Real v, Real w, Real h, DWORD color, Real alpha, Real turn = 0.0f, Real size = 1.0f )
		{
			const Real c = cosf(turn) * 0.5f * size, s = sinf(turn) * 0.5f * size;
			auto corner = [&]( Real i, Real j ) { return throw_(onMap(x + (i * w * c - j * h * s), y + (i * w * s + j * h * c)), shade(color, alpha), (u + (0.5f + 0.5f * i) * w) / MARKS_X, (v + (0.5f + 0.5f * j) * h) / MARKS_Y); };
			quad(points, corner(-1, -1), corner(1, -1), corner(1, 1), corner(-1, 1));
		}
	};

	TextureClass *texture( TextureClass *& kept, const char *name )
	{
		if (!kept && W3DDisplay::m_assetManager)
			kept = W3DDisplay::m_assetManager->Get_Texture(name);
		if (kept && !kept->Is_Initialized())
			kept->Init();
		return kept;
	}
	TextureClass *s_map = nullptr, *s_marks = nullptr;
	Int s_mapLanguage = UALANG_UK;

	// ---- things from pictures

	struct Piece { Int bit; Bool before; Real x0, y0, x1, y1, u0, v0, u1, v1; };		// on the picture of the hangar and on the sheet, both 0..1
	std::vector<Piece> s_things;
	Bool s_thingsRead = FALSE;
	IDirect3DTexture8 *s_sheets[UADIO_COUNT] = {};
	Bool s_sheetAsked[UADIO_COUNT] = {};

	void readThings()
	{
		if (s_thingsRead)
			return;
		s_thingsRead = TRUE;
		File *file = TheFileSystem ? TheFileSystem->openFile("Art\\Hall\\UA_TableThings.txt", File::READ | File::BINARY) : nullptr;
		if (!file)
			return;
		std::string all((size_t)max(0, file->size()), ' ');
		if (!all.empty())
			all.resize(max(0, file->read(&all[0], (Int)all.size())));
		file->close();
		static const struct { const char *name; Int bit; Bool before; } NAMES[] = { { "thermos", UATHING_THERMOS, TRUE }, { "cases", UATHING_CASES, TRUE }, { "drone", UATHING_DRONE, TRUE } };
		for (size_t at = 0; at < all.size(); )
		{
			size_t end = all.find('\n', at);
			if (end == std::string::npos)
				end = all.size();
			char name[32] = "";
			Piece t = {};
			if (sscanf(all.substr(at, end - at).c_str(), "%31s %f %f %f %f %f %f %f %f", name, &t.x0, &t.y0, &t.x1, &t.y1, &t.u0, &t.v0, &t.u1, &t.v1) == 9)
				for (const auto& n : NAMES)
					if (!strcmp(n.name, name))
					{
						t.bit = n.bit;
						t.before = n.before;
						s_things.push_back(t);
					}
			at = end + 1;
		}
	}
}

Real uaTableMetre() { return METRE; }
Real uaTableTurn() { return TURN; }
Vector3 uaTableAt( Real x, Real y, Real z )
{
	return Vector3(MIDDLE_X + (x * cosf(TURN) - y * sinf(TURN)) * METRE, MIDDLE_Y + (x * sinf(TURN) + y * cosf(TURN)) * METRE, z * METRE);
}

/// the map in its own colours, without blue and red over the halves: whenever the art has it
Bool uaTablePlain()
{
	static const Bool s_plain = TheFileSystem && TheFileSystem->doesFileExist("Art/Textures/UA_TablePlain.dds") && TheFileSystem->doesFileExist("Art/Textures/UA_TablePlainEn.dds");
	return s_plain;
}

void uaTableMap( const UAHallView& view, Real seconds )
{
	LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
	if (!dev)
		return;
	const Int language = UALang_now();
	static AsciiString s_name;
	if (s_name.isEmpty() || s_mapLanguage != language)
	{
		REF_PTR_RELEASE(s_map);
		s_mapLanguage = language;
		const char *const what = uaTablePlain() ? "UA_TablePlain" : "UA_TableMap", *const end = UALang_pictures(language);
		AsciiString file;
		file.format("Art/Textures/%s%s.dds", what, *end ? end + 1 : end);
		// a language without a map of its own has the English one
		s_name.format("%s%s.tga", what, language == UALANG_UK ? "" : TheFileSystem->doesFileExist(file.str()) ? end + 1 : "En");
	}
	TextureClass *map = texture(s_map, s_name.str()), *marks = texture(s_marks, "UA_TableMarks.tga");
	const Throw onto(view, dev);
	{
		// the table in the depth only: whoever stands behind it is seen from the waist up
		Flat flat(dev, TRUE, FALSE, FALSE);
		dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
		std::vector<Point> top;
		const Real x = UATABLE_WIDE * 0.5f, y = UATABLE_DEEP * 0.5f, z = UATABLE_HIGH - 0.012f;		// a little lower: the hands lie on it
		quad(top, onto(uaTableAt(-x, y, z), 0, 0, 0), onto(uaTableAt(x, y, z), 0, 0, 0), onto(uaTableAt(x, -y, z), 0, 0, 0), onto(uaTableAt(-x, -y, z), 0, 0, 0));
		flat.draw(nullptr, top);
		dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xf);
	}
	if (!map || !map->Is_Initialized() || !map->Peek_D3D_Base_Texture())
		return;
	{
		Flat flat(dev, FALSE, FALSE, FALSE);
		std::vector<Point> all;
		const DWORD lit = 0xffffffff;
		quad(all, onto(onMap(0, 0), lit, 0, 0), onto(onMap(MAP_X, 0), lit, 1, 0), onto(onMap(MAP_X, MAP_Y), lit, 1, 1), onto(onMap(0, MAP_Y), lit, 0, 1));
		flat.draw(map->Peek_D3D_Base_Texture(), all);
	}
	if (!marks || !marks->Is_Initialized() || !marks->Peek_D3D_Base_Texture())
		return;
	const DWORD WHITE = 0xffffff, BLUE = 0x5aa0ff, RED = 0xff5a44;
	const Real turn = 6.2831853f, slow = 0.5f - 0.5f * cosf(seconds * turn / 14.0f), other = 0.5f - 0.5f * cosf(seconds * turn / 19.0f + 1.0f);
	auto way = []( Real a, Real b, Real t ) { return a + (b - a) * t; };
	{
		Marks add = { onto };
		add.put(0.119f * MAP_X, row(0.861f) * MAP_Y, 5, 5, 390, 390, WHITE, 1.0f, fmodf(seconds * turn / 7.0f, turn));			// the radar goes round
		// a light runs along the front
		const Real run = fmodf(seconds / 9.0f, 1.0f);
		static const Real LINE[][2] = { { 0.533f, row(0.02f) }, { 0.538f, row(0.115f) }, { 0.535f, row(0.20f) }, { 0.548f, row(0.235f) }, { 0.565f, row(0.28f) }, { 0.567f, row(0.33f) }, { 0.541f, row(0.40f) }, { 0.504f, row(0.496f) }, { 0.471f, row(0.60f) }, { 0.468f, row(0.69f) }, { 0.465f, row(0.81f) }, { 0.468f, row(0.91f) }, { 0.480f, row(0.98f) } };
		const Int steps = ARRAY_SIZE(LINE) - 1, n = min(steps - 1, (Int)(run * steps));
		const Real part = run * steps - n;
		add.put(way(LINE[n][0], LINE[n + 1][0], part) * MAP_X, way(LINE[n][1], LINE[n + 1][1], part) * MAP_Y, 825, 5, 190, 190, 0xffd9a0, 0.55f * sinf(run * 3.14159f));
		Flat flat(dev, FALSE, TRUE, TRUE);
		flat.draw(marks->Peek_D3D_Base_Texture(), add.points);
	}
	Marks over = { onto };
	// orders: dashes creep along a bow to the head of the arrow
	static const struct { Real x0, y0, x1, y1, x2, y2; DWORD color; } ARROWS[] = {
		{ 0.290f, row(0.470f), 0.350f, row(0.500f), 0.435f, row(0.510f), BLUE }, { 0.440f, row(0.200f), 0.480f, row(0.170f), 0.518f, row(0.200f), BLUE },
		{ 0.722f, row(0.450f), 0.680f, row(0.475f), 0.632f, row(0.430f), RED }, { 0.583f, row(0.740f), 0.540f, row(0.765f), 0.490f, row(0.740f), RED } };
	for (const auto& a : ARROWS)
	{
		const Real dx = (a.x2 - a.x0) * MAP_X, dy = (a.y2 - a.y0) * MAP_Y, step = 46.0f / max(1.0f, sqrtf(dx * dx + dy * dy));
		auto bow = [&]( Real t, Real& x, Real& y, Real& way_ )
		{
			const Real i = 1.0f - t;
			x = (i * i * a.x0 + 2 * i * t * a.x1 + t * t * a.x2) * MAP_X;
			y = (i * i * a.y0 + 2 * i * t * a.y1 + t * t * a.y2) * MAP_Y;
			way_ = atan2f((i * (a.y1 - a.y0) + t * (a.y2 - a.y1)) * MAP_Y, (i * (a.x1 - a.x0) + t * (a.x2 - a.x1)) * MAP_X);
		};
		Real x, y, w;
		for (Real t = fmodf(seconds * 0.55f, 1.0f) * step; t < 1.0f - step * 0.4f; t += step)
		{
			bow(t, x, y, w);
			over.put(x, y, 430, 140, 60, 20, a.color, min(1.0f, min(t, 1.0f - t) * 8.0f + 0.25f), w, 0.46f);
		}
		bow(1.0f, x, y, w);
		over.put(x, y, 555, 120, 60, 60, a.color, 1.0f, w, 0.72f);
	}
	// a target is marked again and again
	const Real ring = fmodf(seconds / 2.6f, 1.0f);
	over.put(0.605f * MAP_X, row(0.425f) * MAP_Y, 648, 128, 184, 184, WHITE, 1.0f - ring, 0.0f, 0.42f + 0.62f * ring);
	over.put(way(0.470f, 0.610f, slow) * MAP_X, way(0.300f, 0.200f, slow) * MAP_Y, 420, 17, 100, 86, WHITE, 1.0f);
	over.put(way(0.880f, 0.740f, other) * MAP_X, way(0.800f, 0.930f, other) * MAP_Y, 550, 17, 100, 86, WHITE, 1.0f);
	over.put(way(0.100f, 0.220f, other) * MAP_X, way(0.350f, 0.320f, other) * MAP_Y, 680, 17, 100, 86, WHITE, 1.0f);
	Flat flat(dev, FALSE, TRUE, FALSE);
	flat.draw(marks->Peek_D3D_Base_Texture(), over.points);
}

void uaTableThings( const UAHallView& view, Int weather, Real cover, Int things, Bool before, Real seconds )
{
	LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
	readThings();
	Bool any = FALSE;
	for (const Piece& t : s_things)
		any |= (things & t.bit) && t.before == before;
	if (!dev || !any || weather < 0 || weather >= UADIO_COUNT || cover <= 0.0f)
		return;
	if (!s_sheets[weather] && !s_sheetAsked[weather])
	{
		s_sheetAsked[weather] = TRUE;
		static const char *const NAMES[UADIO_COUNT] = { "Day", "Evening", "Night", "Rain", "Fog" };
		s_sheets[weather] = uaHallSheet((std::string("Art\\Hall\\UA_Table") + NAMES[weather] + "Things.jpg").c_str(), "Art\\Hall\\UA_TableThingsMask.jpg");
	}
	if (!s_sheets[weather])
		return;
	D3DVIEWPORT8 port = {};
	dev->GetViewport(&port);
	Real tanX = 1.0f, tanY = 1.0f;
	uaHallWide(tanX, tanY);
	std::vector<Point> all;
	const DWORD color = shade(0xffffff, cover);
	for (const Piece& t : s_things)
	{
		if (!(things & t.bit) || t.before != before)
			continue;
		auto corner = [&]( Real x, Real y, Real u, Real v )
		{
			return Point{ port.X - 0.5f + port.Width * (0.5f + (x - 0.5f) * tanX / view.tanX), port.Y - 0.5f + port.Height * (0.5f + (y - 0.5f) * tanY / view.tanY), 0.0f, 1.0f, color, u, v };
		};
		quad(all, corner(t.x0, t.y0, t.u0, t.v0), corner(t.x1, t.y0, t.u1, t.v0), corner(t.x1, t.y1, t.u1, t.v1), corner(t.x0, t.y1, t.u0, t.v1));
	}
	Flat flat(dev, FALSE, TRUE, FALSE);
	flat.draw(s_sheets[weather], all);
}

void uaTableRelease()
{
	REF_PTR_RELEASE(s_map);
	REF_PTR_RELEASE(s_marks);
	for (Int i = 0; i < UADIO_COUNT; ++i)
	{
		if (s_sheets[i])
			s_sheets[i]->Release();
		s_sheets[i] = nullptr;
		s_sheetAsked[i] = FALSE;
	}
}
