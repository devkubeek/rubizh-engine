// UA build: see UAYard.h.

#include "W3DDevice/GameClient/UAYard.h"

#include "Common/FileSystem.h"
#include "Common/file.h"
#include "GameClient/Color.h"
#include "GameClient/UADiorama.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/shader.h"

#include <algorithm>
#include <atomic>
#include <functional>
#include <string>
#include <string.h>
#include <thread>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "../../../../GameEngine/Source/GameClient/stb_image.h"

namespace
{
	const char *const NAMES[UADIO_COUNT] = { "Day", "Evening", "Night", "Rain", "Fog" };
	enum { NEAR_, FAR_, THINGS, LAND, TALL, NEAR_SHADE, FAR_SHADE, ROUND, PICTURES };
	const char *const KINDS[PICTURES] = { "Near", "Far", "Things", "Land", "Tall", "NearShade", "FarShade", "Round" };
	enum { WET_NEAR, WET_FAR, MASKS };			// the same in every weather
	const char *const MASK_KINDS[MASKS] = { "WetNear", "WetFar" };
	enum { SUNS = 2, GRID = 224, RING = 512, SPOKES = 128 };
	const Real SHADE_REACH = 104.0f;						// the ground up to the foot of the first tall thing

	struct Level { Int w, h; std::vector<BYTE> bytes; };
	/// packed into blocks with smaller ones of itself (ground and things: they turn and are seen flat), or plain (sky, soft edges)
	struct Picture
	{
		std::vector<char> file;
		std::vector<Level> levels;
		Bool blocks = FALSE;
		IDirect3DTexture8 *texture = nullptr;
	};
	struct Weather
	{
		Picture pictures[PICTURES];
		std::thread reader;
		std::atomic<bool> read;
		Bool asked = FALSE, ready = FALSE;
		Weather() : read(false) {}
	};
	Weather s_weathers[UADIO_COUNT];
	Picture s_masks[MASKS];
	std::vector<BYTE> s_where;								// the edges of what stands tall
	Int s_whereWide = 0, s_whereHigh = 0;

	struct Point { Real x, y, z, u, v; };
	struct Head
	{
		char mark[4];
		Real middle[2], eye[3], target[3], high;			// high: of the eye of the rings
		Real low, top;										// what the rings show, as a slope
		Real nearHalf, farHalf, landAway;
		struct { Real r, g, b, from, to; } air[UADIO_COUNT];
		Int points, corners;
	} s_head;
	std::vector<Point> s_points;
	std::vector<DWORD> s_corners;
	/// parts of the buffers
	struct Piece { UINT first = 0, count = 0; };
	Piece s_ground[2], s_groundShade[2], s_things, s_land, s_tall;
	Vector3 s_sun[SUNS];
	std::vector<UAHallBar> s_bars[SUNS];
	IDirect3DVertexBuffer8 *s_pointBuffer = nullptr;
	IDirect3DIndexBuffer8 *s_cornerBuffer = nullptr;
	Int s_there = -1;

	std::string fileOf( const char *what ) { return std::string("Art\\Hall\\UA_Yard") + what; }

	std::vector<char> readFile( const std::string& name )
	{
		std::vector<char> all;
		if (!TheFileSystem || !TheFileSystem->doesFileExist(name.c_str()))
			return all;
		File *file = TheFileSystem->openFile(name.c_str(), File::READ | File::BINARY);
		if (!file)
			return all;
		all.resize(max(0, file->size()));
		if (!all.empty())
			all.resize(max(0, file->read(all.data(), (Int)all.size())));
		file->close();
		return all;
	}

	void readBars( const char *at, Real wide, std::vector<UAHallBar>& bars )
	{
		const Real cell = 2.0f * wide / GRID;
		bars.clear();
		for (Int k = 0; k < GRID; ++k, at += GRID)
			for (Int i = 0; i < GRID;)
			{
				const Int from = i;
				while (i < GRID && !at[i])
					++i;
				if (i > from)
					bars.push_back({ from * cell - wide, k * cell - wide, i * cell - wide, (k + 1) * cell - wide });
				while (i < GRID && at[i])
					++i;
			}
	}

	/// two rows of points round the middle between two circles, or between two heights
	Piece band( Int around, const std::function<Point ( Int, Bool )>& point )
	{
		Piece piece;
		piece.first = (UINT)s_corners.size();
		const DWORD base = (DWORD)s_points.size();
		for (Int i = 0; i <= around; ++i)
			for (Int k = 0; k < 2; ++k)
				s_points.push_back(point(i, k == 1));
		for (Int i = 0; i < around; ++i)
			for (DWORD v : { 0, 1, 2, 2, 1, 3 })
				s_corners.push_back(base + 2 * i + v);
		piece.count = (UINT)s_corners.size() - piece.first;
		return piece;
	}

	void makeGround()
	{
		const Real reach[2] = { s_head.nearHalf - 0.5f, s_head.farHalf - 0.5f };
		Real inner = 0.0f;
		for (Int part = 0; part < 2; ++part)
		{
			const Real half = part ? s_head.farHalf : s_head.nearHalf;
			s_ground[part].first = s_groundShade[part].first = (UINT)s_corners.size();
			while (inner < reach[part] - 0.01f)
			{
				Real outer = min(reach[part], inner + 4.0f);
				if (part && inner < SHADE_REACH && outer > SHADE_REACH)
					outer = SHADE_REACH;
				band(SPOKES, [&]( Int i, Bool out )
				{
					const Real a = i * 2.0f * (Real)PI / SPOKES, r = out ? outer : inner, x = r * cosf(a), y = r * sinf(a);
					return Point{ s_head.middle[0] + x, s_head.middle[1] + y, 0.0f, 0.5f + 0.5f * x / half, 0.5f - 0.5f * y / half };
				});
				inner = outer;
				if (inner <= SHADE_REACH)
					s_groundShade[part].count = (UINT)s_corners.size() - s_groundShade[part].first;
			}
			s_ground[part].count = (UINT)s_corners.size() - s_ground[part].first;
		}
	}

	Bool readShape()
	{
		const std::vector<char> all = readFile(fileOf(".bin"));
		if (all.size() < sizeof(s_head))
			return FALSE;
		memcpy(&s_head, all.data(), sizeof(s_head));
		if (memcmp(s_head.mark, "YARD", 4) != 0 || s_head.points < 0 || s_head.corners < 0 || s_head.points > 1000000 || s_head.corners > 3000000)
			return FALSE;
		const size_t need = sizeof(s_head) + RING * sizeof(Real) + s_head.points * sizeof(Point) + s_head.corners * sizeof(DWORD) + SUNS * (16 + GRID * GRID);
		if (all.size() < need)
			return FALSE;
		const char *at = all.data() + sizeof(s_head);
		Real ring[RING];
		memcpy(ring, at, sizeof(ring));
		at += sizeof(ring);
		s_points.resize(s_head.points);
		memcpy(s_points.data(), at, s_head.points * sizeof(Point));
		at += s_head.points * sizeof(Point);
		s_corners.resize(s_head.corners);
		memcpy(s_corners.data(), at, s_head.corners * sizeof(DWORD));
		at += s_head.corners * sizeof(DWORD);
		for (DWORD c : s_corners)
			if (c >= (DWORD)s_head.points)
				return FALSE;
		s_things.first = 0;
		s_things.count = (UINT)s_corners.size();
		makeGround();
		// the pictures of the rings begin behind the viewer and go round to the right
		auto standing = [&]( Real u, Real away, Bool up )
		{
			const Real a = (u * 2.0f - 1.0f) * (Real)PI;
			return Point{ s_head.middle[0] + away * sinf(a), s_head.middle[1] + away * cosf(a), s_head.high + away * (up ? s_head.top : s_head.low), u, up ? 0.0f : 1.0f };
		};
		s_land = band(RING, [&]( Int i, Bool up ) { return standing((Real)i / RING, s_head.landAway, up); });
		s_tall = band(RING, [&]( Int i, Bool up ) { return standing((Real)i / RING, ring[i % RING], up); });
		for (Int s = 0; s < SUNS; ++s)
		{
			Real sun[4];
			memcpy(sun, at, 16);
			s_sun[s].Set(sun[0], sun[1], sun[2]);
			readBars(at + 16, sun[3], s_bars[s]);
			at += 16 + GRID * GRID;
		}
		return TRUE;
	}

	/// sixteen points as two colours and what lies between them: the ends of the box that holds them, drawn in a little
	void packBlock( const BYTE *from, Int pitch, BYTE *to )
	{
		Int low[3] = { 255, 255, 255 }, high[3] = { 0, 0, 0 }, sum[3] = { 0, 0, 0 };
		for (Int y = 0; y < 4; ++y)
			for (Int x = 0; x < 4; ++x)
				for (Int c = 0; c < 3; ++c)
				{
					const Int v = from[y * pitch + x * 4 + c];
					low[c] = min(low[c], v);
					high[c] = max(high[c], v);
					sum[c] += v;
				}
		// blue or red may fall while green climbs
		Int along[3] = { 0, 0, 0 };
		for (Int y = 0; y < 4; ++y)
			for (Int x = 0; x < 4; ++x)
			{
				const BYTE *p = from + y * pitch + x * 4;
				for (Int c = 0; c < 3; c += 2)
					along[c] += (p[c] * 16 - sum[c]) * (p[1] * 16 - sum[1]) / 256;
			}
		Int a[3], b[3];
		for (Int c = 0; c < 3; ++c)
		{
			const Int in = (high[c] - low[c]) / 16;
			a[c] = high[c] - in;
			b[c] = low[c] + in;
			if (c != 1 && along[c] < 0)
				std::swap(a[c], b[c]);
		}
		auto five = []( const Int *v ) { return (WORD)(((v[2] * 31 + 127) / 255) << 11 | ((v[1] * 63 + 127) / 255) << 5 | ((v[0] * 31 + 127) / 255)); };
		WORD first = five(a), second = five(b);
		if (first < second)
			std::swap(first, second);
		DWORD which = 0;
		if (first != second)
		{
			Int colors[4][3];
			auto wide = []( WORD v, Int *out ) { out[2] = (v >> 11) * 255 / 31; out[1] = ((v >> 5) & 63) * 255 / 63; out[0] = (v & 31) * 255 / 31; };
			wide(first, colors[0]);
			wide(second, colors[1]);
			for (Int c = 0; c < 3; ++c)
			{
				colors[2][c] = (2 * colors[0][c] + colors[1][c]) / 3;
				colors[3][c] = (colors[0][c] + 2 * colors[1][c]) / 3;
			}
			for (Int n = 0; n < 16; ++n)
			{
				const BYTE *p = from + (n / 4) * pitch + (n % 4) * 4;
				Int best = 0, least = 1 << 30;
				for (Int k = 0; k < 4; ++k)
				{
					const Int r = p[2] - colors[k][2], g = p[1] - colors[k][1], bl = p[0] - colors[k][0], far2 = r * r + 2 * g * g + bl * bl;
					if (far2 < least)
					{
						least = far2;
						best = k;
					}
				}
				which |= (DWORD)best << (2 * n);
			}
		}
		memcpy(to, &first, 2);
		memcpy(to + 2, &second, 2);
		memcpy(to + 4, &which, 4);
	}

	/// a file as the levels of a texture. This runs beside the game
	void decode( Picture& p, Bool blocks, const std::vector<BYTE> *where, Int whereWide, Int whereHigh )
	{
		if (p.file.empty())
			return;
		int w = 0, h = 0, has = 0;
		stbi_uc *in = stbi_load_from_memory((const stbi_uc *)p.file.data(), (int)p.file.size(), &w, &h, &has, 4);
		std::vector<char>().swap(p.file);
		if (!in)
			return;
		for (Int n = 0; n < w * h; ++n)
			std::swap(in[n * 4], in[n * 4 + 2]);
		if (where && whereWide == w && whereHigh == h)
			for (Int n = 0; n < w * h; ++n)
				in[n * 4 + 3] = (*where)[n];
		p.blocks = blocks && w % 4 == 0 && h % 4 == 0;
		if (!p.blocks)
		{
			p.levels.push_back({ w, h, std::vector<BYTE>(in, in + (size_t)w * h * 4) });
			stbi_image_free(in);
			return;
		}
		std::vector<BYTE> points(in, in + (size_t)w * h * 4), half;
		stbi_image_free(in);
		for (;;)
		{
			p.levels.push_back({ w, h, std::vector<BYTE>((size_t)w * h / 2) });
			BYTE *to = p.levels.back().bytes.data();
			for (Int y = 0; y < h; y += 4)
				for (Int x = 0; x < w; x += 4, to += 8)
					packBlock(points.data() + ((size_t)y * w + x) * 4, w * 4, to);
			if (w % 8 != 0 || h % 8 != 0 || w < 16 || h < 16)
				break;
			half.resize((size_t)w * h);
			for (Int y = 0; y < h / 2; ++y)
				for (Int x = 0; x < w / 2; ++x)
					for (Int c = 0; c < 4; ++c)
					{
						const BYTE *q = points.data() + ((size_t)y * 2 * w + x * 2) * 4 + c;
						half[((size_t)y * (w / 2) + x) * 4 + c] = (BYTE)((q[0] + q[4] + q[w * 4] + q[w * 4 + 4] + 2) / 4);
					}
			points.swap(half);
			w /= 2;
			h /= 2;
		}
	}

	void make( Picture& p )
	{
		if (p.levels.empty())
			return;
		if (SUCCEEDED(DX8Wrapper::_Get_D3D_Device8()->CreateTexture(p.levels[0].w, p.levels[0].h, (UINT)p.levels.size(), 0, p.blocks ? D3DFMT_DXT1 : D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &p.texture)) && p.texture)
			for (size_t n = 0; n < p.levels.size(); ++n)
			{
				const Level& l = p.levels[n];
				const Int row = p.blocks ? l.w * 2 : l.w * 4, rows = p.blocks ? l.h / 4 : l.h;
				D3DLOCKED_RECT lock;
				if (FAILED(p.texture->LockRect((UINT)n, &lock, nullptr, 0)))
					continue;
				for (Int y = 0; y < rows; ++y)
					memcpy((BYTE *)lock.pBits + y * lock.Pitch, l.bytes.data() + (size_t)y * row, row);
				p.texture->UnlockRect((UINT)n);
			}
		std::vector<Level>().swap(p.levels);
	}

	void drop( Picture& p )
	{
		if (p.texture)
			p.texture->Release();
		p.texture = nullptr;
		std::vector<char>().swap(p.file);
		std::vector<Level>().swap(p.levels);
	}

	void drop( Weather& w )
	{
		if (w.reader.joinable())
			w.reader.join();
		for (Picture& p : w.pictures)
			drop(p);
		w.read = false;
		w.asked = w.ready = FALSE;
	}

	Bool makeBuffers( LPDIRECT3DDEVICE8 dev )
	{
		if (s_pointBuffer && s_cornerBuffer)
			return TRUE;
		BYTE *to = nullptr;
		const UINT points = (UINT)(s_points.size() * sizeof(Point)), corners = (UINT)(s_corners.size() * sizeof(DWORD));
		if (!s_pointBuffer && (FAILED(dev->CreateVertexBuffer(points, D3DUSAGE_WRITEONLY, D3DFVF_XYZ | D3DFVF_TEX1, D3DPOOL_MANAGED, &s_pointBuffer)) || FAILED(s_pointBuffer->Lock(0, 0, &to, 0))))
			return FALSE;
		if (to)
		{
			memcpy(to, s_points.data(), points);
			s_pointBuffer->Unlock();
		}
		if (FAILED(dev->CreateIndexBuffer(corners, D3DUSAGE_WRITEONLY, D3DFMT_INDEX32, D3DPOOL_MANAGED, &s_cornerBuffer)) || FAILED(s_cornerBuffer->Lock(0, 0, &to, 0)))
			return FALSE;
		memcpy(to, s_corners.data(), corners);
		s_cornerBuffer->Unlock();
		return TRUE;
	}

	DWORD asWord( Real v ) { DWORD w; memcpy(&w, &v, 4); return w; }

	/// the device as the yard wants it, and as it was when this goes
	class Brush
	{
	public:
		Brush( const UAHallView& view ) : m_dev(DX8Wrapper::_Get_D3D_Device8())
		{
			Renderer::Apply_Render_State_Changes();
			for (Int n = 0; n < STATES; ++n)
				m_dev->GetRenderState(state(n), &m_states[n]);
			for (Int s = 0; s < 2; ++s)
				for (Int n = 0; n < STAGES; ++n)
					m_dev->GetTextureStageState(s, stage(n), &m_stages[s][n]);
			for (Int n = 0; n < 3; ++n)
				m_dev->GetTransform(turn(n), &m_turns[n]);
			const Vector3 eye = view.camera.Get_Translation(), right = view.camera.Get_X_Vector(), up = view.camera.Get_Y_Vector(), back = view.camera.Get_Z_Vector();
			D3DMATRIX look = {}, lens = {};
			for (Int r = 0; r < 3; ++r)
			{
				look.m[r][0] = right[r];
				look.m[r][1] = up[r];
				look.m[r][2] = -back[r];
			}
			look.m[3][0] = -Vector3::Dot_Product(right, eye);
			look.m[3][1] = -Vector3::Dot_Product(up, eye);
			look.m[3][2] = Vector3::Dot_Product(back, eye);
			look.m[3][3] = 1.0f;
			lens.m[0][0] = 1.0f / view.tanX;
			lens.m[1][1] = 1.0f / view.tanY;
			lens.m[2][2] = view.far_ / (view.far_ - view.close_);
			lens.m[2][3] = 1.0f;
			lens.m[3][2] = -lens.m[2][2] * view.close_;
			m_dev->SetTransform(D3DTS_VIEW, &look);
			m_dev->SetTransform(D3DTS_PROJECTION, &lens);
			mirrored(FALSE);
			D3DCAPS8 caps;
			const DWORD sharp = SUCCEEDED(m_dev->GetDeviceCaps(&caps)) && (caps.TextureFilterCaps & D3DPTFILTERCAPS_MINFANISOTROPIC) ? D3DTEXF_ANISOTROPIC : D3DTEXF_LINEAR;
			for (Int s = 0; s < 2; ++s)
			{
				m_dev->SetTextureStageState(s, D3DTSS_TEXCOORDINDEX, 0);
				m_dev->SetTextureStageState(s, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
				m_dev->SetTextureStageState(s, D3DTSS_ADDRESSU, D3DTADDRESS_CLAMP);
				m_dev->SetTextureStageState(s, D3DTSS_ADDRESSV, D3DTADDRESS_CLAMP);
				m_dev->SetTextureStageState(s, D3DTSS_MAGFILTER, D3DTEXF_LINEAR);
				m_dev->SetTextureStageState(s, D3DTSS_MINFILTER, sharp);
				m_dev->SetTextureStageState(s, D3DTSS_MIPFILTER, D3DTEXF_LINEAR);
				m_dev->SetTextureStageState(s, D3DTSS_MAXANISOTROPY, 8);
			}
			m_dev->SetRenderState(D3DRS_LIGHTING, FALSE);
			m_dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
			m_dev->SetRenderState(D3DRS_ZENABLE, TRUE);
			m_dev->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
			m_dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
			m_dev->SetRenderState(D3DRS_FOGTABLEMODE, D3DFOG_NONE);
			m_dev->SetRenderState(D3DRS_FOGVERTEXMODE, D3DFOG_LINEAR);
			m_dev->SetRenderState(D3DRS_RANGEFOGENABLE, FALSE);
			m_dev->SetPixelShader(0);
			m_dev->SetVertexShader(D3DFVF_XYZ | D3DFVF_TEX1);
			m_dev->SetStreamSource(0, s_pointBuffer, sizeof(Point));
			m_dev->SetIndices(s_cornerBuffer, 0);
		}
		~Brush()
		{
			for (Int n = 0; n < 3; ++n)
				m_dev->SetTransform(turn(n), &m_turns[n]);
			for (Int s = 0; s < 2; ++s)
				for (Int n = 0; n < STAGES; ++n)
					m_dev->SetTextureStageState(s, stage(n), m_stages[s][n]);
			for (Int n = 0; n < STATES; ++n)
				m_dev->SetRenderState(state(n), m_states[n]);
			m_dev->SetTexture(0, nullptr);
			m_dev->SetTexture(1, nullptr);
			m_dev->SetStreamSource(0, nullptr, 0);
			m_dev->SetIndices(nullptr, 0);
			Renderer::Invalidate_Cached_Render_States();
			ShaderClass::Invalidate();
		}
		void mirrored( Bool under )
		{
			const D3DMATRIX world = { { { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, under ? -1.0f : 1.0f, 0, 0, 0, 0, 1 } } };
			m_dev->SetTransform(D3DTS_WORLD, &world);
		}
		void depth( Bool write, D3DCMPFUNC how = D3DCMP_LESSEQUAL )
		{
			m_dev->SetRenderState(D3DRS_ZWRITEENABLE, write);
			m_dev->SetRenderState(D3DRS_ZFUNC, how);
		}
		void air( Int weather, Bool white )
		{
			const auto& a = s_head.air[weather];
			auto byte = []( Real v ) { return (DWORD)(min(1.0f, max(0.0f, v)) * 255.0f + 0.5f); };
			m_dev->SetRenderState(D3DRS_FOGENABLE, TRUE);
			m_dev->SetRenderState(D3DRS_FOGCOLOR, white ? 0xffffff : byte(a.r) << 16 | byte(a.g) << 8 | byte(a.b));
			m_dev->SetRenderState(D3DRS_FOGSTART, asWord(a.from));
			m_dev->SetRenderState(D3DRS_FOGEND, asWord(a.to));
		}
		void clear() { m_dev->SetRenderState(D3DRS_FOGENABLE, FALSE); }
		void blend( Bool on, D3DBLEND from = D3DBLEND_SRCALPHA, D3DBLEND to = D3DBLEND_INVSRCALPHA )
		{
			m_dev->SetRenderState(D3DRS_ALPHABLENDENABLE, on);
			m_dev->SetRenderState(D3DRS_SRCBLEND, from);
			m_dev->SetRenderState(D3DRS_DESTBLEND, to);
		}
		void cover( Real much ) { m_dev->SetRenderState(D3DRS_TEXTUREFACTOR, (DWORD)(min(1.0f, max(0.0f, much)) * 255.0f + 0.5f) * 0x01010101u); }
		void mix( Int s, DWORD colorOp, DWORD color1, DWORD color2, DWORD alphaOp, DWORD alpha1, DWORD alpha2 )
		{
			const DWORD all[] = { colorOp, color1, color2, alphaOp, alpha1, alpha2 };
			const D3DTEXTURESTAGESTATETYPE which[] = { D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_COLORARG2, D3DTSS_ALPHAOP, D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2 };
			for (Int n = 0; n < 6; ++n)
				m_dev->SetTextureStageState(s, which[n], all[n]);
		}
		void only( Int s ) { mix(s, D3DTOP_DISABLE, D3DTA_TEXTURE, D3DTA_CURRENT, D3DTOP_DISABLE, D3DTA_TEXTURE, D3DTA_CURRENT); }
		void draw( const Piece& piece, IDirect3DTexture8 *picture, IDirect3DTexture8 *mask = nullptr )
		{
			if (!picture || piece.count == 0)
				return;
			m_dev->SetTexture(0, picture);
			m_dev->SetTexture(1, mask);
			m_dev->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, (UINT)s_points.size(), piece.first, piece.count / 3);
		}
		LPDIRECT3DDEVICE8 device() { return m_dev; }
	private:
		enum { STATES = 18, STAGES = 14 };
		static D3DRENDERSTATETYPE state( Int n )
		{
			static const D3DRENDERSTATETYPE all[STATES] = { D3DRS_LIGHTING, D3DRS_CULLMODE, D3DRS_ZENABLE, D3DRS_ZFUNC, D3DRS_ZWRITEENABLE, D3DRS_ALPHATESTENABLE, D3DRS_ALPHAREF, D3DRS_ALPHAFUNC, D3DRS_ALPHABLENDENABLE,
				D3DRS_SRCBLEND, D3DRS_DESTBLEND, D3DRS_TEXTUREFACTOR, D3DRS_FOGENABLE, D3DRS_FOGCOLOR, D3DRS_FOGSTART, D3DRS_FOGEND, D3DRS_FOGVERTEXMODE, D3DRS_COLORWRITEENABLE };
			return all[n];
		}
		static D3DTEXTURESTAGESTATETYPE stage( Int n )
		{
			static const D3DTEXTURESTAGESTATETYPE all[STAGES] = { D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_COLORARG2, D3DTSS_ALPHAOP, D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2, D3DTSS_TEXCOORDINDEX, D3DTSS_TEXTURETRANSFORMFLAGS,
				D3DTSS_ADDRESSU, D3DTSS_ADDRESSV, D3DTSS_MAGFILTER, D3DTSS_MINFILTER, D3DTSS_MIPFILTER, D3DTSS_MAXANISOTROPY };
			return all[n];
		}
		static D3DTRANSFORMSTATETYPE turn( Int n ) { return n == 0 ? D3DTS_WORLD : n == 1 ? D3DTS_VIEW : D3DTS_PROJECTION; }
		LPDIRECT3DDEVICE8 m_dev;
		DWORD m_states[STATES], m_stages[2][STAGES];
		D3DMATRIX m_turns[3];
	};

	/// the land, what stands tall before it and the things of the yard. cover: this much of it over what is there
	void drawStanding( Brush& b, Int weather, Real cover, Bool depth )
	{
		const Picture *const p = s_weathers[weather].pictures;
		const Bool solid = cover >= 1.0f;
		b.cover(cover);
		b.only(1);
		b.clear();
		b.depth(depth);
		b.blend(!solid);
		b.mix(0, D3DTOP_SELECTARG1, D3DTA_TEXTURE, D3DTA_TFACTOR, D3DTOP_SELECTARG1, D3DTA_TFACTOR, D3DTA_TFACTOR);
		b.draw(s_land, p[LAND].texture);
		b.depth(FALSE);
		b.blend(TRUE, D3DBLEND_ONE, D3DBLEND_INVSRCALPHA);			// light that hangs in the air is in it too: colour where nothing is solid
		b.mix(0, D3DTOP_MODULATE, D3DTA_TEXTURE, D3DTA_TFACTOR, D3DTOP_MODULATE, D3DTA_TEXTURE, D3DTA_TFACTOR);
		b.draw(s_tall, p[TALL].texture);
		if (depth && solid)
		{
			LPDIRECT3DDEVICE8 dev = b.device();
			b.depth(TRUE);
			dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0);
			dev->SetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
			dev->SetRenderState(D3DRS_ALPHAREF, 128);
			dev->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
			b.draw(s_tall, p[TALL].texture);
			dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
			dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xf);
		}
	}

	void drawThings( Brush& b, Int weather, Real cover, Bool depth )
	{
		b.cover(cover);
		b.only(1);
		b.depth(depth);
		b.air(weather, FALSE);
		b.blend(cover < 1.0f);
		b.mix(0, D3DTOP_SELECTARG1, D3DTA_TEXTURE, D3DTA_TFACTOR, D3DTOP_SELECTARG1, D3DTA_TFACTOR, D3DTA_TFACTOR);
		b.draw(s_things, s_weathers[weather].pictures[THINGS].texture);
	}

	Bool begin()
	{
		LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
		return dev && uaYardThere() && makeBuffers(dev);
	}

	/// first the old weather as a whole, then so much of the new one
	void both( const UAYardAir& air, const std::function<void ( Int, Real )>& draw )
	{
		draw(air.before, 1.0f);
		if (air.now != air.before && air.gone > 0.0f)
			draw(air.now, air.gone);
	}
}

Bool uaYardThere()
{
	if (s_there < 0)
		s_there = TheFileSystem && TheFileSystem->doesFileExist(fileOf("DayNear.jpg").c_str()) && readShape();
	return s_there == 1;
}

void uaYardCamera( Vector3& eye, Vector3& target )
{
	eye.Set(s_head.eye[0], s_head.eye[1], s_head.eye[2]);
	target.Set(s_head.target[0], s_head.target[1], s_head.target[2]);
}

Vector3 uaYardSun( Bool evening ) { return s_sun[evening ? 1 : 0]; }
const std::vector<UAHallBar>& uaYardBars( Bool evening ) { return s_bars[evening ? 1 : 0]; }
IDirect3DBaseTexture8 *uaYardRound( Int weather ) { return s_weathers[weather].pictures[ROUND].texture; }

Bool uaYardReady( Int weather )
{
	if (!uaYardThere() || weather < 0 || weather >= UADIO_COUNT)
		return TRUE;
	Weather& w = s_weathers[weather];
	if (w.ready)
		return TRUE;
	if (!w.asked)
	{
		w.asked = TRUE;
		if (s_where.empty())
		{
			const std::vector<char> file = readFile(fileOf("TallWhere.jpg"));
			int has = 0;
			if (stbi_uc *in = file.empty() ? nullptr : stbi_load_from_memory((const stbi_uc *)file.data(), (int)file.size(), &s_whereWide, &s_whereHigh, &has, 1))
			{
				s_where.assign(in, in + (size_t)s_whereWide * s_whereHigh);
				stbi_image_free(in);
			}
		}
		for (Int i = 0; i < 2; ++i)
			if (!s_masks[i].texture)
			{
				// how much of the ground hides what is mirrored in it, as the alpha of a white picture
				const std::vector<char> file = readFile(fileOf(MASK_KINDS[i]) + ".jpg");
				int wide = 0, high = 0, has = 0;
				if (stbi_uc *in = file.empty() ? nullptr : stbi_load_from_memory((const stbi_uc *)file.data(), (int)file.size(), &wide, &high, &has, 1))
				{
					Level level = { wide, high, std::vector<BYTE>((size_t)wide * high * 4, 255) };
					for (Int n = 0; n < wide * high; ++n)
						level.bytes[n * 4 + 3] = (BYTE)(255 - in[n] * 7 / 10);
					stbi_image_free(in);
					s_masks[i].levels.push_back(level);
					make(s_masks[i]);
				}
			}
		for (Int i = 0; i < PICTURES; ++i)
			w.pictures[i].file = readFile(fileOf(NAMES[weather]) + KINDS[i] + ".jpg");
		w.reader = std::thread([&w]()
		{
			for (Int i = 0; i < PICTURES; ++i)
				decode(w.pictures[i], i == NEAR_ || i == FAR_ || i == THINGS, i == TALL ? &s_where : nullptr, s_whereWide, s_whereHigh);
			w.read = true;
		});
	}
	if (!w.read)
		return FALSE;
	if (w.reader.joinable())
		w.reader.join();
	for (Picture& p : w.pictures)
		if (!p.levels.empty())
		{
			make(p);				// one a frame: all of them at once are felt as a jerk
			return FALSE;
		}
	w.ready = TRUE;
	return TRUE;
}

void uaYardMirrored( const UAYardAir& air, const UAHallView& view )
{
	if (!begin())
		return;
	Brush b(view);
	b.mirrored(TRUE);
	both(air, [&]( Int weather, Real cover )
	{
		drawStanding(b, weather, cover, TRUE);
		drawThings(b, weather, cover, TRUE);
	});
}

void uaYardDraw( const UAYardAir& air, const UAHallView& view )
{
	if (!begin())
		return;
	Brush b(view);
	both(air, [&]( Int weather, Real cover )
	{
		const Picture *const p = s_weathers[weather].pictures;
		// the ground first, it hides the feet of the rings
		b.cover(cover);
		b.depth(TRUE);
		b.air(weather, FALSE);
		b.blend(TRUE);
		b.mix(0, D3DTOP_SELECTARG1, D3DTA_TEXTURE, D3DTA_TFACTOR, D3DTOP_SELECTARG1, D3DTA_TFACTOR, D3DTA_TFACTOR);
		b.mix(1, D3DTOP_SELECTARG1, D3DTA_CURRENT, D3DTA_TEXTURE, D3DTOP_MODULATE, D3DTA_TEXTURE, D3DTA_CURRENT);
		b.draw(s_ground[0], p[NEAR_].texture, s_masks[WET_NEAR].texture);
		b.draw(s_ground[1], p[FAR_].texture, s_masks[WET_FAR].texture);
		drawStanding(b, weather, cover, TRUE);
		drawThings(b, weather, cover, TRUE);
	});
}

void uaYardShade( const UAYardAir& air, const UAHallView& view )
{
	if (!begin())
		return;
	Brush b(view);
	b.only(1);
	const Bool two = air.now != air.before;
	for (Int n = 0; n < (two ? 2 : 1); ++n)
	{
		const Int weather = n ? air.now : air.before;
		const Picture *const p = s_weathers[weather].pictures;
		b.cover(two ? (n ? air.gone : 1.0f - air.gone) : 1.0f);
		b.depth(FALSE, D3DCMP_GREATER);
		b.air(weather, TRUE);
		b.blend(TRUE, D3DBLEND_ZERO, D3DBLEND_SRCCOLOR);
		b.mix(0, D3DTOP_BLENDFACTORALPHA, D3DTA_TEXTURE, D3DTA_DIFFUSE, D3DTOP_SELECTARG1, D3DTA_TFACTOR, D3DTA_TFACTOR);		// nothing is known of a diffuse colour here: white
		b.draw(s_groundShade[0], p[NEAR_SHADE].texture);
		b.draw(s_groundShade[1], p[FAR_SHADE].texture);
	}
	// the ground behind the things was darkened through them
	both(air, [&]( Int weather, Real cover ) { drawThings(b, weather, cover, TRUE); });
}

void uaYardDim( Real much )
{
	LPDIRECT3DDEVICE8 dev = DX8Wrapper::_Get_D3D_Device8();
	D3DVIEWPORT8 port;
	if (!dev || much <= 0.0f || FAILED(dev->GetViewport(&port)))
		return;
	enum { ACROSS = 24, DOWN = 16 };
	struct Corner { Real x, y, z, w; DWORD color; };
	static std::vector<Corner> s_grid;
	s_grid.clear();
	auto soft = []( Real v, Real a, Real b ) { const Real t = min(1.0f, max(0.0f, (v - a) / (b - a))); return t * t * (3.0f - 2.0f * t); };
	auto corner = [&]( Int i, Int k )
	{
		const Real x = (Real)i / ACROSS, y = (Real)k / DOWN;
		const Real side = 0.70f + 0.30f * soft(x, 0.08f, 0.40f), low = 1.0f - 0.32f * soft(y, 0.60f, 0.84f);
		const DWORD c = (DWORD)((1.0f - much * (1.0f - side * low)) * 255.0f + 0.5f);
		return Corner{ port.X + x * port.Width - 0.5f, port.Y + y * port.Height - 0.5f, 0.0f, 1.0f, 0xff000000u | c << 16 | c << 8 | c };
	};
	for (Int k = 0; k < DOWN; ++k)
		for (Int i = 0; i < ACROSS; ++i)
		{
			const Corner a = corner(i, k), b = corner(i + 1, k), c = corner(i, k + 1), d = corner(i + 1, k + 1);
			for (const Corner& p : { a, b, c, c, b, d })
				s_grid.push_back(p);
		}
	Renderer::Apply_Render_State_Changes();
	struct State { D3DRENDERSTATETYPE state; DWORD value, kept; } states[] =
	{
		{ D3DRS_LIGHTING, FALSE }, { D3DRS_CULLMODE, D3DCULL_NONE }, { D3DRS_FOGENABLE, FALSE }, { D3DRS_ALPHATESTENABLE, FALSE }, { D3DRS_ZENABLE, FALSE }, { D3DRS_ZWRITEENABLE, FALSE },
		{ D3DRS_ALPHABLENDENABLE, TRUE }, { D3DRS_SRCBLEND, D3DBLEND_ZERO }, { D3DRS_DESTBLEND, D3DBLEND_SRCCOLOR },
	};
	struct Stage { D3DTEXTURESTAGESTATETYPE state; DWORD value, kept; } stages[] = { { D3DTSS_COLOROP, D3DTOP_SELECTARG1 }, { D3DTSS_COLORARG1, D3DTA_DIFFUSE }, { D3DTSS_ALPHAOP, D3DTOP_SELECTARG1 }, { D3DTSS_ALPHAARG1, D3DTA_DIFFUSE } };
	for (State& s : states)
	{
		dev->GetRenderState(s.state, &s.kept);
		dev->SetRenderState(s.state, s.value);
	}
	for (Stage& s : stages)
	{
		dev->GetTextureStageState(0, s.state, &s.kept);
		dev->SetTextureStageState(0, s.state, s.value);
	}
	DWORD next = 0;
	dev->GetTextureStageState(1, D3DTSS_COLOROP, &next);
	dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
	dev->SetTexture(0, nullptr);
	dev->SetPixelShader(0);
	dev->SetVertexShader(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
	dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, (UINT)s_grid.size() / 3, s_grid.data(), sizeof(Corner));
	dev->SetTextureStageState(1, D3DTSS_COLOROP, next);
	for (const Stage& s : stages)
		dev->SetTextureStageState(0, s.state, s.kept);
	for (const State& s : states)
		dev->SetRenderState(s.state, s.kept);
	Renderer::Invalidate_Cached_Render_States();
	ShaderClass::Invalidate();
}

void uaYardKeep( Int weather, Int other, Int wanted )
{
	for (Int i = 0; i < UADIO_COUNT; ++i)
		if (i != weather && i != other && i != wanted && s_weathers[i].asked && (s_weathers[i].ready || s_weathers[i].read))
			drop(s_weathers[i]);
}

void uaYardRelease()
{
	for (Weather& w : s_weathers)
		drop(w);
	for (Picture& p : s_masks)
		drop(p);
	std::vector<BYTE>().swap(s_where);
	if (s_pointBuffer)
		s_pointBuffer->Release();
	if (s_cornerBuffer)
		s_cornerBuffer->Release();
	s_pointBuffer = nullptr;
	s_cornerBuffer = nullptr;
}
