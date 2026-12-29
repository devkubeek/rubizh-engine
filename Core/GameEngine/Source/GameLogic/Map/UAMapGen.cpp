// UA build: maps of the sandbox made from a number, see UAMapGen.h.
// Order: hills, river, bridges, roads that look for flat ground, town, fields with tree lines, forest, mountains round it all.
// Units here: cells (10 units of the world); heights in steps of the height map (0.625 units).

#ifndef UAMAPGEN_ALONE
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#endif

#include "GameLogic/UAMapGen.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <queue>
#include <string>

#ifdef __clang__
#pragma STDC FP_CONTRACT OFF		// a Mac would round differently and could put a house elsewhere
#endif

namespace
{
	const int BORDER = 40;					///< cells round the played square, as on the Rubizh map
	const float TURN = 3.14159265f;
	const float BANK = 35.0f;				///< height of the ground at a bridge
	const float BRIDGE_HALF = 13.0f;		///< the bridges of our map are 260 units long
	const float WET_HALF = 9.5f;			///< half the width of the river
	const int WATER_Z = 2;

	typedef std::vector<char> Bytes;

	float mix( float a, float b, float t ) { return a + (b - a) * t; }
	float step( float from, float to, float x )
	{
		const float t = std::min(1.0f, std::max(0.0f, (x - from) / (to - from)));
		return t * t * (3.0f - 2.0f * t);
	}

	struct Point { float x, y; };
	float gapOf( const Point& a, const Point& b ) { return std::hypot(a.x - b.x, a.y - b.y); }
	typedef std::vector<Point> Line;

	class Dice
	{
	public:
		explicit Dice( unsigned number ) : m_state(number * 2654435761u + 0x9E3779B9u) { for (int i = 0; i < 8; ++i) next(); }
		uint32_t next()
		{
			m_state += 0x9E3779B97F4A7C15ull;
			uint64_t z = m_state;
			z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
			z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
			return (uint32_t)((z ^ (z >> 31)) >> 32);
		}
		float real() { return (float)(next() >> 8) / 16777216.0f; }
		float real( float from, float to ) { return from + (to - from) * real(); }
		int whole( int count ) { return (int)(next() % (uint32_t)count); }
	private:
		uint64_t m_state;
	};

	/// a value for every point of the height map
	struct Grid
	{
		Grid( int side, float value ) : n(side), v((size_t)side * side, value) {}
		int n;
		std::vector<float> v;
		float& at( int x, int y ) { return v[(size_t)y * n + x]; }
		float at( int x, int y ) const { return v[(size_t)y * n + x]; }
		/// x, y in cells of the played square
		float cell( float x, float y ) const
		{
			const int i = std::min(n - 1, std::max(0, (int)std::lround(x) + BORDER)), j = std::min(n - 1, std::max(0, (int)std::lround(y) + BORDER));
			return at(i, j);
		}
	};

	/// smooth noise, -1 to 1, one wave about "size" cells
	Grid noise( Dice& dice, int side, float size, int octaves )
	{
		Grid out(side, 0.0f);
		float total = 0.0f, weight = 1.0f;
		for (int o = 0; o < octaves; ++o, weight *= 0.5f, size *= 0.5f)
		{
			const int knots = (int)(side / size) + 3;
			std::vector<float> grid((size_t)knots * knots);
			for (float& g : grid)
				g = dice.real(-1.0f, 1.0f);
			for (int y = 0; y < side; ++y)
			{
				const float fy = y / size;
				const int j = (int)fy;
				const float ty = step(0.0f, 1.0f, fy - j);
				for (int x = 0; x < side; ++x)
				{
					const float fx = x / size;
					const int i = (int)fx;
					const float tx = step(0.0f, 1.0f, fx - i);
					const float *a = &grid[(size_t)j * knots + i], *b = a + knots;
					out.at(x, y) += weight * mix(mix(a[0], a[1], tx), mix(b[0], b[1], tx), ty);
				}
			}
			total += weight;
		}
		for (float& v : out.v)
			v = v / total * 1.6f;
		return out;
	}

	/// distance of every cell to the nearest point, no more than "most"; "which" gets the number of that point
	Grid distance( const Line& points, int side, float most, std::vector<int> *which = nullptr )
	{
		Grid out(side, most);
		if (which)
			which->assign(out.v.size(), -1);
		const int r = (int)most + 1;
		for (size_t k = 0; k < points.size(); ++k)
		{
			const float px = points[k].x + BORDER, py = points[k].y + BORDER;
			for (int y = std::max(0, (int)py - r); y <= std::min(side - 1, (int)py + r); ++y)
				for (int x = std::max(0, (int)px - r); x <= std::min(side - 1, (int)px + r); ++x)
				{
					const float d = std::hypot(x - px, y - py);
					if (d < out.at(x, y))
					{
						out.at(x, y) = d;
						if (which)
							(*which)[(size_t)y * side + x] = (int)k;
					}
				}
		}
		return out;
	}

	/// points at an even distance along a line
	Line even( const Line& line, float gap )
	{
		Line out;
		float left = 0.0f;
		for (size_t i = 0; i + 1 < line.size(); ++i)
		{
			const float d = gapOf(line[i], line[i + 1]);
			for (; left < d; left += gap)
				out.push_back({ mix(line[i].x, line[i + 1].x, left / d), mix(line[i].y, line[i + 1].y, left / d) });
			left -= d;
		}
		if (!line.empty())
		{
			if (out.size() > 1 && gapOf(out.back(), line.back()) < gap * 0.5f)
				out.pop_back();
			out.push_back(line.back());
		}
		return out;
	}

	/// corners cut off again and again: every turn becomes too small to be seen as a joint
	Line rounded( Line line )
	{
		for (int turn = 0; turn < 4 && line.size() > 2; ++turn)
		{
			Line next(1, line.front());
			for (size_t i = 0; i + 1 < line.size(); ++i)
			{
				const Point& a = line[i], & b = line[i + 1];
				const float cut = turn == 0 ? std::min(0.25f, 14.0f / std::max(gapOf(a, b), 0.001f)) : 0.25f;
				next.push_back({ mix(a.x, b.x, cut), mix(a.y, b.y, cut) });
				next.push_back({ mix(b.x, a.x, cut), mix(b.y, a.y, cut) });
			}
			next.push_back(line.back());
			line = next;
		}
		return line;
	}

	/// the ground kinds, those that lie higher in the list fade over the others
	enum Ground { CLIFF_BIG, CLIFF, MUD, EARTH, GRAVEL, PLOUGHED, TRACK, WOOD_FLOOR, PALE, THIN, MEADOW, FRESH, GRASS, SLABS_OLD, SLABS, PAVING, ASPHALT_OLD, ASPHALT, GROUND_COUNT };
	const char *const GROUND_NAMES[GROUND_COUNT] = { "CliffLargeType8", "CliffMediumType4", "DirtMediumType2", "DirtMediumType14", "RocksType3", "DirtMediumType5",
		"DirtMediumType1", "GrassMediumType14", "GrassMediumType27", "GrassMediumType26", "GrassMediumType12", "GrassMediumType13", "GrassMediumType22", "ConcreteType4",
		"ConcreteMediumType1", "ConcreteType2", "AsphaltType3", "AsphaltType1" };

	struct House { const char *name; float deep, wide; };	///< half its depth and half its width; the front looks along its angle
	const House TOWN_HOUSES[] = { { "UA_TwBlockS", 1.3f, 4.2f }, { "UA_TwShop", 1.6f, 2.2f }, { "UA_TwOldA", 1.4f, 2.7f }, { "UA_TwBlock5", 1.3f, 4.2f }, { "UA_TwFood", 1.6f, 2.2f },
		{ "UA_TwOldB", 1.4f, 2.7f }, { "UA_TwPharm", 1.6f, 2.2f }, { "UA_TwBlockHit", 1.5f, 4.8f }, { "UA_TwPost", 1.6f, 2.2f }, { "UA_TwOldC", 1.4f, 2.7f } };
	const House HUTS[] = { { "UA_TwHut", 1.2f, 1.5f }, { "UA_TwHutD", 1.2f, 1.5f }, { "UA_TwHutB", 1.2f, 1.5f }, { "UA_TwHutE", 1.2f, 1.5f }, { "UA_TwBarn", 1.4f, 2.0f }, { "UA_TwHutC", 1.2f, 1.5f },
		{ "UA_TwHutF", 1.2f, 1.5f } };
	const char *const TALL[] = { "UA_TallPine", "UA_TallPine", "UA_TallPine2", "UA_TallPine3", "UA_TallSpruce", "UA_TallSpruce2", "UA_TallOak", "UA_TallOak", "UA_TallBirch", "UA_TallBirch", "UA_TallMaple", "UA_TallLinden" };
	const char *const MIDDLE[] = { "UA_MidPine", "UA_MidPine", "UA_MidSpruce", "UA_MidBirch", "UA_MidBirch", "UA_MidLinden", "UA_MidMaple", "UA_MidOak" };
	const char *const HEDGE[] = { "UA_MidOak", "UA_MidMaple", "UA_MidLinden", "UA_TallOak", "UA_TallBirch", "UA_BushHazel", "UA_BushKalyna", "UA_TallPoplar" };
	const char *const YARD_TREES[] = { "UA_Apple", "UA_MidLinden", "UA_Apple", "UA_BushKalyna", "UA_MidBirch" };
	const char *const CARS[] = { "UA_TwCarA", "UA_TwCarC", "UA_TwVan", "UA_TwWreck", "UA_TwCarB" };
	const char *const WORKS[] = { "UA_TwPlant", "UA_TwElev", "UA_TwContA", "UA_TwOilT", "UA_TwContB", "UA_TwGasT", "UA_TwContC", "UA_TwFuel" };
	const char *const ROCKS[] = { "UA_TwRocks1", "UA_TwRocks2", "UA_TwRocks3", "UA_TwRocks4", "UA_TwRocks5" };

	template <class T, size_t COUNT> const T& one( Dice& dice, const T (&list)[COUNT] ) { return list[dice.whole((int)COUNT)]; }

	void put( Bytes& out, const void *data, size_t size ) { out.insert(out.end(), (const char *)data, (const char *)data + size); }
	void putInt( Bytes& out, int32_t v ) { put(out, &v, 4); }
	void putShort( Bytes& out, uint16_t v ) { put(out, &v, 2); }
	void putReal( Bytes& out, float v ) { put(out, &v, 4); }
	void putText( Bytes& out, const std::string& s ) { putShort(out, (uint16_t)s.size()); put(out, s.data(), s.size()); }

	struct Reader
	{
		const char *d;
		size_t n, p;
		bool has( size_t more ) const { return p + more <= n; }
		int32_t whole() { int32_t v = 0; if (has(4)) memcpy(&v, d + p, 4); p += 4; return v; }
		uint16_t half() { uint16_t v = 0; if (has(2)) memcpy(&v, d + p, 2); p += 2; return v; }
		std::string text() { const size_t l = half(); std::string s; if (has(l)) s.assign(d + p, l); p += l; return s; }
	};

	class Maker
	{
	public:
		Maker( const UAMapChoice& c ) : m_choice(c), m_dice(c.number), m_size(UAMapGen_cells(c.size)), m_side(m_size + 2 * BORDER), m_height(m_side, 0.0f), m_water(m_side, 60.0f),
			m_road(m_side, 40.0f), m_track(m_side, 40.0f), m_town(m_side, 0.0f), m_shore(m_side, 0.0f), m_centre(), m_kind((size_t)m_side * m_side, GRASS) {}

		void design();
		bool make( const char *from, size_t length, Bytes& out );
		void plan( int side, std::vector<unsigned>& out ) const;

	private:
		struct Chunk { uint32_t id; uint16_t version; const char *data; int32_t size; };
		struct Place { Point at; float angle, deep, wide; };

		void hills();
		void river();
		void roads();
		void town();
		void works();
		void fields();
		void mountains();
		void ground();
		void woods();
		void life();

		Line way( const Point& a, const Point& b, const Grid& cost ) const;
		void addRoad( const Line& line );
		void addStreet( const Line& line );
		void layRoad( const Line& line, const char *kind );
		bool isFree( const Point& p, float road, float water = 15.0f ) const;
		float houseGap( const Point& p ) const;
		bool build( const House& h, const Point& at, float angle, float gap, float road );
		void yard( const Point& at, float angle, int k );
		void add( const std::string& name, const Point& at, float angle = 0.0f, int flags = 0, const char *owner = "teamPlyrCivilian" );
		bool inside( const Point& p, float edge ) const { return p.x > edge && p.y > edge && p.x < m_size - edge && p.y < m_size - edge; }
		Point turned( float x, float y ) const { return m_across ? Point{ y, x } : Point{ x, y }; }

		uint32_t id( const char *name );
		void key( Bytes& out, const char *name, int type );
		Bytes heights() const;
		bool tiles( const Chunk& old, Bytes& out ) const;
		Bytes areas( const Chunk& old ) const;
		void keepStarts( const Chunk& old );

		UAMapChoice m_choice;
		Dice m_dice;
		int m_size, m_side;
		bool m_across = false;					///< the river runs from West to East, not from South to North
		Grid m_height, m_water, m_road, m_track, m_town;
		Grid m_shore;							///< where the bank is wide and bare (1) or green down to the water (-1)
		Point m_centre;
		float m_scale = 1.0f;					///< size of this map to that of the old one
		float m_radius = 0.0f;					///< of the town
		Line m_stream;
		struct Bridge { Point at, along; };		///< "along" is the way over it
		std::vector<Bridge> m_bridges;
		std::vector<Line> m_roads, m_streets;
		std::vector<Place> m_places;
		std::vector<unsigned char> m_kind;
		std::map<std::string, uint32_t> m_ids;
		uint32_t m_lastId = 0;
		struct Mark { Point at; char what; };	///< for the plan: house, tree or bridge
		std::vector<Mark> m_marks;
		Bytes m_objects;
		int m_count = 0;
	};

	void Maker::hills()
	{
		static const float HIGH[3] = { 5.0f, 24.0f, 46.0f };
		const float high = HIGH[m_choice.hills];
		const Grid big = noise(m_dice, m_side, 85.0f, 3), fine = noise(m_dice, m_side, 16.0f, 2);
		for (size_t i = 0; i < m_height.v.size(); ++i)
			m_height.v[i] = std::max(16.0f + fine.v[i], 48.0f + big.v[i] * high + fine.v[i] * (1.5f + high * 0.05f));
	}

	void Maker::river()
	{
		m_across = m_dice.whole(3) == 0;			// mostly it parts West and East
		if (m_choice.river == 0)
			return;
		const float middle = m_size * m_dice.real(0.42f, 0.58f);
		float swing[3], phase[3];
		for (int k = 0; k < 3; ++k)
		{
			swing[k] = m_size * m_dice.real(0.03f, 0.09f) / (k + 1);
			phase[k] = m_dice.real(0.0f, 2.0f * TURN);
		}
		for (float t = -BORDER - 12.0f; t <= m_size + BORDER + 12.0f; t += 0.7f)
		{
			float x = middle;
			for (int k = 0; k < 3; ++k)
				x += swing[k] * std::sin(2.0f * TURN * (k + 1) * t / 300.0f + phase[k]);
			m_stream.push_back(turned(x, t));
		}
		m_water = distance(m_stream, m_side, 60.0f);
		const int bridges = m_size < 240 ? 1 : 2;
		for (int k = 0; k < bridges; ++k)
		{
			const float t = bridges == 1 ? m_dice.real(0.4f, 0.6f) : (k == 0 ? m_dice.real(0.22f, 0.34f) : m_dice.real(0.66f, 0.78f));
			const size_t i = (size_t)((t * m_size + BORDER + 12.0f) / 0.7f);
			const Point a = m_stream[i - 12], b = m_stream[i + 12];
			const float d = gapOf(a, b);
			Point along = { (b.y - a.y) / d, (a.x - b.x) / d };			// across the water
			if ((m_across ? along.y : along.x) < 0.0f)
				along = { -along.x, -along.y };
			m_bridges.push_back({ m_stream[i], along });
		}
		const Grid ripple = noise(m_dice, m_side, 9.0f, 2);
		m_shore = noise(m_dice, m_side, 26.0f, 3);
		for (float& s : m_shore.v)
			s = std::min(1.0f, std::max(-1.0f, s * 1.3f));
		for (int y = 0; y < m_side; ++y)
			for (int x = 0; x < m_side; ++x)
			{
				const float d = m_water.at(x, y);
				float& h = m_height.at(x, y);
				h = mix(h, BANK + ripple.at(x, y), step(46.0f, 15.0f, d));
				float wet = WET_HALF + ripple.at(x, y) * 0.6f + m_shore.at(x, y) * 1.2f, dry = 14.8f + ripple.at(x, y) * 0.6f + m_shore.at(x, y) * 2.6f;
				for (const Bridge& b : m_bridges)							// firm banks at a bridge
				{
					const float w = step(16.0f, 7.0f, std::hypot(x - BORDER - b.at.x, y - BORDER - b.at.y) - 8.0f);
					wet = mix(wet, WET_HALF - 0.5f, w);
					dry = mix(dry, BRIDGE_HALF - 1.0f, w);
				}
				h = mix(0.0f, h, step(wet, dry, d));
			}
	}

	/// the cheapest way over the ground
	Line Maker::way( const Point& a, const Point& b, const Grid& cost ) const
	{
		const int STEP = 4, n = m_size / STEP + 1;
		const auto knot = [&]( const Point& p ) { return std::min(n - 1, std::max(0, (int)std::lround(p.y / STEP))) * n + std::min(n - 1, std::max(0, (int)std::lround(p.x / STEP))); };
		const int from = knot(a), to = knot(b);
		std::vector<float> best((size_t)n * n, 1.0e12f);
		std::vector<int> came((size_t)n * n, -1);
		typedef std::pair<float, int> Next;
		std::priority_queue<Next, std::vector<Next>, std::greater<Next> > todo;
		best[from] = 0.0f;
		todo.push(Next(0.0f, from));
		while (!todo.empty())
		{
			const Next now = todo.top();
			todo.pop();
			if (now.second == to)
				break;
			if (now.first > best[now.second])
				continue;
			const int x = now.second % n, y = now.second / n;
			for (int j = -1; j <= 1; ++j)
				for (int i = -1; i <= 1; ++i)
				{
					const int u = x + i, v = y + j;
					if ((i == 0 && j == 0) || u < 0 || v < 0 || u >= n || v >= n)
						continue;
					const float d = now.first + cost.cell((float)(u * STEP), (float)(v * STEP)) * (i && j ? 1.414f : 1.0f);
					if (d < best[v * n + u])
					{
						best[v * n + u] = d;
						came[v * n + u] = now.second;
						todo.push(Next(d, v * n + u));
					}
				}
		}
		Line line;
		for (int k = to; k >= 0; k = came[k])
			line.push_back({ (float)(k % n * STEP), (float)(k / n * STEP) });
		std::reverse(line.begin(), line.end());
		line.front() = a;
		line.back() = b;
		for (int turn = 0; turn < 8; ++turn)
			for (size_t i = 1; i + 1 < line.size(); ++i)
				line[i] = { (line[i - 1].x + 2.0f * line[i].x + line[i + 1].x) / 4.0f, (line[i - 1].y + 2.0f * line[i].y + line[i + 1].y) / 4.0f };
		return line;
	}

	void Maker::addRoad( const Line& line ) { if (line.size() > 1) m_roads.push_back(even(line, 5.0f)); }
	void Maker::addStreet( const Line& line ) { if (line.size() > 1) m_streets.push_back(even(line, 5.0f)); }

	void Maker::roads()
	{
		static const float RADIUS[3] = { 0.0f, 38.0f, 62.0f };
		const float n = (float)m_size;
		m_radius = RADIUS[m_choice.town] * (0.75f + 0.25f * m_size / 280.0f);
		// the town lies on the near side of the river, or in the middle
		const Point centre = m_choice.river ? turned(n * m_dice.real(0.20f, 0.25f), n * m_dice.real(0.4f, 0.6f)) : Point{ n * m_dice.real(0.4f, 0.6f), n * m_dice.real(0.4f, 0.6f) };
		m_centre = centre;
		const Grid rough = noise(m_dice, m_side, 22.0f, 2);
		Grid cost(m_side, 1.0f);
		for (int y = 1; y < m_side; ++y)
			for (int x = 1; x < m_side; ++x)
			{
				const float slope = std::hypot(m_height.at(x, y) - m_height.at(x - 1, y), m_height.at(x, y) - m_height.at(x, y - 1));
				cost.at(x, y) = 1.6f + rough.at(x, y) * 0.6f + slope * 1.5f + (m_water.at(x, y) < 20.0f ? 200.0f : m_water.at(x, y) < 28.0f ? 4.0f : 0.0f);
			}
		const auto out = [&]( const Point& p, const Point& last )			// goes on beyond the edge of the map
		{
			Line line = way(p, last, cost);
			const float w = m_size * 0.5f, dx = std::fabs(last.x - w), dy = std::fabs(last.y - w);
			line.push_back(dx > dy ? Point{ last.x < w ? -14.0f : n + 14.0f, last.y } : Point{ last.x, last.y < w ? -14.0f : n + 14.0f });
			return line;
		};
		addRoad(rounded(out(centre, turned(0.0f, n * m_dice.real(0.3f, 0.7f)))));
		if (m_bridges.empty())
		{
			addRoad(rounded(out(centre, turned(n, n * m_dice.real(0.25f, 0.75f)))));
			addRoad(rounded(out(centre, turned(n * m_dice.real(0.3f, 0.7f), 0.0f))));
			addRoad(rounded(out(centre, turned(n * m_dice.real(0.3f, 0.7f), n))));
		}
		for (size_t k = 0; k < m_bridges.size(); ++k)
		{
			const Bridge& b = m_bridges[k];
			const auto at = [&]( float t ) { return Point{ b.at.x + b.along.x * t, b.at.y + b.along.y * t }; };
			Line line = way(centre, at(-34.0f), cost);
			line.push_back(at(-24.0f));
			line.push_back(at(-BRIDGE_HALF + 1.4f));
			addRoad(rounded(line));
			const float y = m_bridges.size() == 1 ? m_dice.real(0.3f, 0.7f) : k == 0 ? m_dice.real(0.12f, 0.4f) : m_dice.real(0.6f, 0.88f);
			line = out(at(34.0f), turned(n, n * y));
			line.insert(line.begin(), at(24.0f));
			line.insert(line.begin(), at(BRIDGE_HALF - 1.4f));
			addRoad(rounded(line));
		}
		if (m_choice.town > 0)
		{
			// side streets, square to the roads of the town, and one round its middle
			std::vector<Line> found;
			for (const Line& road : m_roads)
				for (size_t i = 3; i + 1 < road.size(); i += 4)
				{
					const float d = gapOf(road[i], centre);
					if (d > m_radius * 0.85f || d < 12.0f)
						continue;
					const Point go = { (road[i + 1].x - road[i - 1].x), (road[i + 1].y - road[i - 1].y) };
					const float l = std::max(0.001f, std::hypot(go.x, go.y));
					for (int hand = -1; hand <= 1; hand += 2)
					{
						Line street(1, road[i]);
						for (float t = 3.0f; t < m_radius * 0.62f; t += 3.0f)
						{
							const Point p = { road[i].x - go.y / l * hand * t, road[i].y + go.x / l * hand * t };
							bool meets = !inside(p, 8.0f) || m_water.cell(p.x, p.y) < 20.0f;
							for (const Line& other : m_roads)
								for (const Point& q : other)
									meets |= t > 13.0f && gapOf(p, q) < 12.0f;
							for (const Line& other : found)
								for (const Point& q : other)
									meets |= gapOf(p, q) < 11.0f;
							if (meets)
								break;
							street.push_back(p);
						}
						if (street.size() > 5)
							found.push_back(street);
					}
				}
			for (const Line& street : found)
				addStreet(street);
		}
		Line dots, lanes;
		std::vector<float> level;
		for (const Line& road : m_roads)
			for (const Point& p : even(road, 1.0f))
				dots.push_back(p);
		for (const Line& street : m_streets)
			for (const Point& p : even(street, 1.0f))
				lanes.push_back(p);
		m_road = distance(dots, m_side, 40.0f);
		m_track = distance(lanes, m_side, 40.0f);
		// the town stands on calmer ground
		if (m_radius > 0.0f)
		{
			const float calm = m_height.cell(centre.x, centre.y);
			for (int y = 0; y < m_side; ++y)
				for (int x = 0; x < m_side; ++x)
				{
					const float d = std::hypot(x - BORDER - centre.x, y - BORDER - centre.y), in = step(m_radius * 1.45f, m_radius * 0.8f, d) * step(16.0f, 34.0f, m_water.at(x, y));
					m_town.at(x, y) = in;
					m_height.at(x, y) = mix(m_height.at(x, y), mix(calm, m_height.at(x, y), 0.25f), in);
				}
		}
		// a road runs level from side to side and climbs softly
		dots.insert(dots.end(), lanes.begin(), lanes.end());
		std::vector<int> which;
		const Grid close = distance(dots, m_side, 11.0f, &which);
		level.resize(dots.size());
		for (size_t k = 0; k < dots.size(); ++k)
		{
			float sum = 0.0f, count = 0.0f;
			for (int j = -7; j <= 7; ++j)
				if ((int)k + j >= 0 && k + j < dots.size() && gapOf(dots[k], dots[k + j]) < 9.0f)
				{
					sum += m_water.cell(dots[k + j].x, dots[k + j].y) < 15.0f ? BANK : m_height.cell(dots[k + j].x, dots[k + j].y);
					count += 1.0f;
				}
			level[k] = sum / count;
		}
		for (size_t i = 0; i < m_height.v.size(); ++i)
			if (which[i] >= 0 && m_water.v[i] > WET_HALF + 2.0f)
				m_height.v[i] = mix(m_height.v[i], level[which[i]], step(10.0f, 4.5f, close.v[i]) * step(WET_HALF + 2.0f, BRIDGE_HALF, m_water.v[i]));
	}

	bool Maker::isFree( const Point& p, float road, float water ) const
	{
		if (!inside(p, 4.0f) || m_water.cell(p.x, p.y) < water || m_road.cell(p.x, p.y) < road || m_track.cell(p.x, p.y) < road * 0.8f)
			return false;
		return std::fabs(m_height.cell(p.x + 1.5f, p.y) - m_height.cell(p.x - 1.5f, p.y)) + std::fabs(m_height.cell(p.x, p.y + 1.5f) - m_height.cell(p.x, p.y - 1.5f)) < 13.0f;
	}

	float Maker::houseGap( const Point& p ) const
	{
		float least = 1.0e6f;
		for (const Place& h : m_places)
		{
			const float c = std::cos(h.angle), s = std::sin(h.angle), x = p.x - h.at.x, y = p.y - h.at.y;
			least = std::min(least, std::hypot(std::max(0.0f, std::fabs(x * c + y * s) - h.deep), std::max(0.0f, std::fabs(y * c - x * s) - h.wide)));
		}
		return least;
	}

	bool Maker::build( const House& h, const Point& at, float angle, float gap, float road )
	{
		const float c = std::cos(angle), s = std::sin(angle);
		for (int i = -1; i <= 1; ++i)
			for (int j = -2; j <= 2; ++j)
			{
				const Point p = { at.x + i * h.deep * c - j * 0.5f * h.wide * s, at.y + i * h.deep * s + j * 0.5f * h.wide * c };
				if (!isFree(p, road) || houseGap(p) < gap)
					return false;
			}
		m_places.push_back({ at, angle, h.deep, h.wide });
		add(h.name, at, angle);
		return true;
	}

	/// a fence with a gate to the street, boards at the back
	void Maker::yard( const Point& at, float angle, int k )
	{
		static const char *const GATES[] = { "UA_TwGateL", "UA_TwGateD", "UA_TwFenceB", "UA_TwFenceG" };
		const char *side = k % 2 ? "UA_TwFenceB" : "UA_TwFenceG";
		const struct { float u, v, turn; const char *name; } PARTS[] = { { 3.1f, 0.0f, 0.0f, GATES[k % 4] }, { 1.1f, 2.05f, 0.5f, side }, { 1.1f, -2.05f, 0.5f, side }, { -2.9f, 2.05f, 0.5f, "UA_TwFence" },
			{ -2.9f, -2.05f, 0.5f, "UA_TwFence" }, { -4.9f, 0.0f, 0.0f, "UA_TwFence" } };
		const float c = std::cos(angle), s = std::sin(angle);
		for (const auto& p : PARTS)
			add(p.name, { at.x + p.u * c - p.v * s, at.y + p.u * s + p.v * c }, angle + p.turn * TURN);
	}

	void Maker::town()
	{
		if (m_choice.town == 0)
			return;
		std::vector<Line> lines = m_roads;
		const size_t main = lines.size();
		lines.insert(lines.end(), m_streets.begin(), m_streets.end());
		int built = 0, cars = 0;
		const int most = m_choice.town == 1 ? 26 : 62;
		for (size_t l = 0; l < lines.size(); ++l)
			for (int hand = -1; hand <= 1; hand += 2)
			{
				const Line line = even(lines[l], 1.0f);
				float lamp = 6.0f, car = m_dice.real(3.0f, 9.0f);
				for (size_t i = 1; i + 1 < line.size(); ++i)
				{
					const float d = gapOf(line[i], m_centre), dx = line[i + 1].x - line[i].x, dy = line[i + 1].y - line[i].y, len = std::max(0.001f, std::hypot(dx, dy));
					if (d > m_radius * 1.1f)
						continue;
					const float nx = -dy / len * hand, ny = dx / len * hand, angle = std::atan2(-ny, -nx), half = l < main ? 4.6f : 3.0f;
					const bool core = d < m_radius * 0.45f;
					const auto off = [&]( float t ) { return Point{ line[i].x + nx * t, line[i].y + ny * t }; };
					if (built < most)
					{
						const House& h = core ? TOWN_HOUSES[built % (sizeof(TOWN_HOUSES) / sizeof(House))] : HUTS[built % (sizeof(HUTS) / sizeof(House))];
						const Point at = off(half + h.deep + (core ? 1.0f : 3.2f));
						if (build(h, at, angle, core ? 2.4f : 4.4f, half - 0.4f))
						{
							++built;
							if (!core)
								yard(at, angle, built);
							if (!core && built % 4 == 0)
								add("UA_TwCrop", { at.x + nx * 7.5f, at.y + ny * 7.5f }, angle);
							else if (built % 3 == 0)
								add(one(m_dice, YARD_TREES), { at.x + nx * (h.deep + 2.2f), at.y + ny * (h.deep + 2.2f) }, m_dice.real(-3.0f, 3.0f));
						}
					}
					lamp += 1.0f;
					if (hand == 1 && lamp > 14.0f && d < m_radius && houseGap(off(half + 0.7f)) > 0.7f)
					{
						lamp = 0.0f;
						add("UA_RzLamp", off(half + 0.7f), angle);
					}
					car -= 1.0f;
					if (car < 0.0f && cars < 14 && houseGap(off(half - 0.6f)) > 1.0f)
					{
						car = m_dice.real(9.0f, 24.0f);
						add(CARS[cars++ % 5], off(half - 0.6f), std::atan2(dy, dx) + (hand < 0 ? TURN : 0.0f));
					}
				}
			}
		// what a town has once
		const House once[] = { { "UA_TwChurch", 2.8f, 1.4f }, { "UA_TwWater", 1.5f, 1.5f }, { "UA_TwPlay", 1.2f, 1.2f }, { "UA_TwCellar", 1.1f, 1.4f }, { "UA_TwWell", 0.8f, 0.8f } };
		for (const House& h : once)
			for (int k = 0; k < 400; ++k)
			{
				const float t = m_dice.real(0.0f, 2.0f * TURN), r = m_radius * std::sqrt(m_dice.real()) * 0.9f;
				if (build(h, { m_centre.x + r * std::cos(t), m_centre.y + r * std::sin(t) }, m_dice.real(-3.0f, 3.0f), 2.2f, 6.0f))
					break;
			}
		for (int k = 0; k < built / 3; ++k)
		{
			const float t = m_dice.real(0.0f, 2.0f * TURN), r = m_radius * std::sqrt(m_dice.real());
			const Point p = { m_centre.x + r * std::cos(t), m_centre.y + r * std::sin(t) };
			if (isFree(p, 5.5f) && houseGap(p) > 1.8f)
				add(k % 4 ? "UA_TwCrater" : "UA_TwHeap", p, m_dice.real(-3.0f, 3.0f));
		}
	}

	/// a paved yard with works beside a road, outside of the town
	void Maker::works()
	{
		const House yardSize = { "", 11.0f, 17.0f };
		for (int k = 0; k < 600; ++k)
		{
			const Line& road = m_roads[m_dice.whole((int)m_roads.size())];
			if (road.size() < 8)
				continue;
			const size_t i = 2 + m_dice.whole((int)road.size() - 4);
			const float dx = road[i + 1].x - road[i - 1].x, dy = road[i + 1].y - road[i - 1].y, len = std::max(0.001f, std::hypot(dx, dy)), hand = m_dice.whole(2) ? 1.0f : -1.0f;
			const float nx = -dy / len * hand, ny = dx / len * hand, angle = std::atan2(-ny, -nx);
			const Point at = { road[i].x + nx * 16.5f, road[i].y + ny * 16.5f };
			if (gapOf(at, m_centre) < m_radius * 1.05f + 18.0f || !inside(at, 26.0f))
				continue;
			bool good = true;
			const float c = std::cos(angle), s = std::sin(angle);
			for (int u = -3; u <= 3 && good; ++u)
				for (int v = -4; v <= 4 && good; ++v)
				{
					const Point p = { at.x + (u * 3.7f) * c - (v * 4.3f) * s, at.y + (u * 3.7f) * s + (v * 4.3f) * c };
					good = m_water.cell(p.x, p.y) > 24.0f && m_road.cell(p.x, p.y) > 3.0f && m_track.cell(p.x, p.y) > 6.0f;
				}
			if (!good)
				continue;
			const float level = m_height.cell(road[i].x, road[i].y);
			for (int y = (int)at.y - 30; y <= (int)at.y + 30; ++y)
				for (int x = (int)at.x - 30; x <= (int)at.x + 30; ++x)
				{
					const float px = x - at.x, py = y - at.y, u = std::fabs(px * c + py * s) - yardSize.deep, v = std::fabs(py * c - px * s) - yardSize.wide, d = std::hypot(std::max(0.0f, u), std::max(0.0f, v));
					if (x < -BORDER || y < -BORDER || x >= m_size + BORDER || y >= m_size + BORDER || m_road.cell((float)x, (float)y) < 4.0f)
						continue;
					float& h = m_height.at(x + BORDER, y + BORDER);
					h = mix(h, level, step(10.0f, 1.0f, d));
					if (d <= 0.0f)
						m_kind[(size_t)(y + BORDER) * m_side + x + BORDER] = m_dice.whole(9) ? SLABS : SLABS_OLD;
				}
			const int first = m_dice.whole(8);
			for (int j = 0; j < 6; ++j)								// the works stand along the edge, the middle stays open
			{
				const float u = j < 4 ? -7.0f : 5.5f, v = j < 4 ? -12.6f + j * 8.4f : (j == 4 ? -13.0f : 13.0f);
				add(WORKS[(first + j) % 8], { at.x + u * c - v * s, at.y + u * s + v * c }, angle + (j % 2 ? 0.0f : TURN * 0.5f));
			}
			add("UA_TwFlood", { at.x + 9.0f * c + 15.0f * s, at.y + 9.0f * s - 15.0f * c }, angle);
			m_places.push_back({ at, angle, yardSize.deep + 1.0f, yardSize.wide + 1.0f });
			return;
		}
	}

	void Maker::mountains()
	{
		const Grid big = noise(m_dice, m_side, 34.0f, 3), ridge = noise(m_dice, m_side, 15.0f, 3), edge = noise(m_dice, m_side, 18.0f, 2);
		for (int y = 0; y < m_side; ++y)
			for (int x = 0; x < m_side; ++x)
			{
				const float in = (float)std::min(std::min(x, y), std::min(m_side - 1 - x, m_side - 1 - y)) - BORDER;		// below nothing: outside
				const float behind = 1.0f - in + edge.at(x, y) * 5.0f;
				if (behind <= 0.0f)
					continue;
				const float peak = std::max(0.0f, 1.1f - 2.2f * std::fabs(ridge.at(x, y))) * (0.5f + 0.5f * step(-0.6f, 0.8f, big.at(x, y)));
				float top = 58.0f + 34.0f * step(0.0f, 12.0f, behind) + 120.0f * peak * step(2.0f, 20.0f, behind);
				if (y < BORDER)													// low in the south: the camera looks over them
					top = std::min(top, 80.0f + 0.2f * (top - 80.0f));
				// valleys for the river and the roads, closed a long way out
				const float open = std::min(step(15.0f, 30.0f, m_water.at(x, y)), std::max(step(6.0f, 19.0f, m_road.at(x, y)), step(16.0f, 34.0f, behind) * 0.8f));
				float& h = m_height.at(x, y);
				h = std::min(252.0f, h + top * step(0.0f, 6.0f, behind) * open);
			}
	}

	void Maker::ground()
	{
		const Grid wide = noise(m_dice, m_side, 40.0f, 3), middle = noise(m_dice, m_side, 17.0f, 3), fine = noise(m_dice, m_side, 7.0f, 2);
		for (int y = 0; y < m_side; ++y)
			for (int x = 0; x < m_side; ++x)
			{
				const size_t i = (size_t)y * m_side + x;
				if (m_kind[i] != GRASS)
					continue;
				unsigned char& k = m_kind[i];
				const float w = m_water.v[i];
				if (middle.v[i] > 0.45f) k = PALE;
				if (wide.v[i] < -0.4f) k = MEADOW;
				if (fine.v[i] > 0.85f) k = EARTH;
				if (m_town.v[i] > 0.6f) k = fine.v[i] > 0.25f ? EARTH : middle.v[i] > 0.3f ? THIN : MEADOW;
				const float bare = 14.5f + m_shore.v[i] * 7.0f + middle.v[i] * 2.5f + fine.v[i] * 1.5f;
				if (w < bare) k = fine.v[i] > 0.3f ? GRAVEL : EARTH;
				else if (w < bare + 3.0f) k = THIN;
				if (w < 12.0f + m_shore.v[i] * 2.0f) k = MUD;
				if (m_road.v[i] < 6.0f + fine.v[i] && w > 13.0f) k = EARTH;
				if (m_track.v[i] < 4.0f + fine.v[i]) k = EARTH;
			}
	}

	void Maker::fields()
	{
		const float turn = m_dice.real(-0.5f, 0.5f), c = std::cos(turn), s = std::sin(turn), LONG = 58.0f, WIDE = 40.0f;
		const Grid gaps = noise(m_dice, m_side, 24.0f, 2);
		static const unsigned char CROPS[] = { PLOUGHED, PALE, GRASS, THIN, FRESH, PALE, GRASS, PLOUGHED };
		unsigned char crop[97];
		for (unsigned char& k : crop)
			k = CROPS[m_dice.whole(8)];
		for (int y = BORDER; y < m_side - BORDER; ++y)
			for (int x = BORDER; x < m_side - BORDER; ++x)
			{
				const size_t i = (size_t)y * m_side + x;
				if (m_town.v[i] > 0.25f || m_water.v[i] < 21.0f + m_shore.v[i] * 5.0f || m_road.v[i] < 7.0f)
					continue;
				const Point p = { (float)x - BORDER, (float)y - BORDER };
				const float u = p.x * c + p.y * s + 1000.0f, v = p.y * c - p.x * s + 1000.0f, a = std::fmod(u, LONG), b = std::fmod(v, WIDE);
				const float edge = std::min(std::min(a, LONG - a), std::min(b, WIDE - b));
				const int number = ((int)(u / LONG) * 7 + (int)(v / WIDE) * 13) % 97;
				if (m_kind[i] == SLABS || m_kind[i] == SLABS_OLD)
					continue;
				if (edge > 2.0f && crop[number] != GRASS)
					m_kind[i] = crop[number];
				if (edge < 0.8f && gaps.v[i] > -0.25f && m_dice.real() < 0.30f && inside(p, 4.0f) && houseGap(p) > 3.0f)
					add(one(m_dice, HEDGE), { p.x + m_dice.real(-0.4f, 0.4f), p.y + m_dice.real(-0.4f, 0.4f) }, m_dice.real(-3.0f, 3.0f));
			}
	}

	void Maker::woods()
	{
		static const float LINE[3] = { 0.62f, 0.22f, -0.12f };
		const Grid wood = noise(m_dice, m_side, 48.0f, 3);
		int trees = 0;
		const int CELL = 3, MOST = 4200;
		for (int y = BORDER - 9; y < m_side - BORDER + 9; y += CELL)
			for (int x = BORDER - 9; x < m_side - BORDER + 9; x += CELL)
			{
				const Point p = { x - BORDER + m_dice.real(0.0f, 3.0f), y - BORDER + m_dice.real(0.0f, 3.0f) };
				const float luck = m_dice.real(), over = wood.cell(p.x, p.y) - LINE[m_choice.forest], town = m_town.cell(p.x, p.y);
				const bool rim = !inside(p, 3.0f), free = m_water.cell(p.x, p.y) > 16.5f + m_shore.cell(p.x, p.y) * 3.0f && m_road.cell(p.x, p.y) > 7.5f && m_track.cell(p.x, p.y) > 6.0f && houseGap(p) > (town < 0.3f ? 3.0f : 1.8f);
				if (!free || trees >= MOST)
					continue;
				if (town >= 0.3f)								// gardens between the houses
				{
					if (luck < 0.13f)
						add(one(m_dice, YARD_TREES), p, m_dice.real(-3.0f, 3.0f));
					else if (luck < 0.15f)
						add("UA_TwCrop", p, m_dice.real(-3.0f, 3.0f));
					continue;
				}
				if (over > 0.0f || (rim && luck < 0.45f))
				{
					for (int j = 0; j < CELL && over > 0.0f; ++j)
						for (int i = 0; i < CELL; ++i)
							m_kind[(size_t)(y + j) * m_side + x + i] = WOOD_FLOOR;
					if (luck < 0.72f)
					{
						add(over < 0.10f || luck > 0.55f ? one(m_dice, MIDDLE) : one(m_dice, TALL), p, m_dice.real(-3.0f, 3.0f));
						++trees;
					}
					else if (luck < 0.86f)
						add("UA_BushHazel", p, m_dice.real(-3.0f, 3.0f));
				}
				else if (luck < 0.006f)
					add(m_dice.whole(2) ? "UA_BigOak" : "UA_BigBirch", p, m_dice.real(-3.0f, 3.0f));
				else if (luck < 0.018f)
					add("UA_BushKalyna", p, m_dice.real(-3.0f, 3.0f));
			}
	}

	/// the small things that make a place look used
	void Maker::life()
	{
		for (int k = 0; k < m_size / 5; ++k)
		{
			const Point p = { m_dice.real(6.0f, m_size - 6.0f), m_dice.real(6.0f, m_size - 6.0f) };
			if (!isFree(p, 9.0f, 18.0f) || houseGap(p) < 4.0f)
				continue;
			add(k % 3 ? one(m_dice, ROCKS) : "UA_TwCrater", p, m_dice.real(-3.0f, 3.0f));
		}
		for (size_t i = 0; i < m_stream.size(); i += 9)				// reeds at the water
			for (int hand = -1; hand <= 1; hand += 2)
			{
				if (i + 1 >= m_stream.size() || m_dice.real() > 0.55f)
					continue;
				const Point a = m_stream[i], b = m_stream[i + 1];
				const float d = gapOf(a, b), r = 11.4f + m_dice.real(0.0f, 1.4f);
				const Point p = { a.x - (b.y - a.y) / d * r * hand, a.y + (b.x - a.x) / d * r * hand };
				bool bridge = !inside(p, 2.0f) || m_water.cell(p.x, p.y) < 10.4f;
				for (const Bridge& q : m_bridges)
					bridge |= gapOf(p, q.at) < 22.0f;
				if (!bridge)
					add(m_dice.whole(6) ? "UA_Reed" : "UA_TallWillow", p, m_dice.real(-3.0f, 3.0f));
			}
	}

	void Maker::layRoad( const Line& line, const char *kind )
	{
		for (size_t i = 0; i + 1 < line.size(); ++i)
		{
			add(kind, line[i], 0.0f, 2 | (i == 0 ? 128 : 0), "team");
			add(kind, line[i + 1], 0.0f, 4 | (i + 2 == line.size() ? 128 : 0), "team");
		}
	}

	uint32_t Maker::id( const char *name )
	{
		const auto found = m_ids.find(name);
		return found != m_ids.end() ? found->second : m_ids[name] = ++m_lastId;
	}
	void Maker::key( Bytes& out, const char *name, int type ) { putInt(out, (int32_t)(id(name) << 8 | type)); }

	void Maker::add( const std::string& name, const Point& at, float angle, int flags, const char *owner )
	{
		if (name.compare(0, 5, "UA_Tw") == 0 && name.compare(5, 5, "Fence") != 0 && name.compare(5, 4, "Gate") != 0 && name.compare(5, 5, "Rocks") != 0 && name.compare(5, 6, "Crater") != 0)
			m_marks.push_back({ at, 'h' });
		else if (name.compare(0, 6, "UA_Tal") == 0 || name.compare(0, 6, "UA_Mid") == 0)
			m_marks.push_back({ at, 't' });
		Bytes b;
		putReal(b, at.x * 10.0f);
		putReal(b, at.y * 10.0f);
		putReal(b, 0.0f);
		putReal(b, std::remainder(angle, 2.0f * TURN));
		putInt(b, flags);
		putText(b, name);
		static const struct { const char *name; char on; } SWITCHES[] = { { "objectEnabled", 1 }, { "objectIndestructible", 0 }, { "objectUnsellable", 0 }, { "objectPowered", 1 }, { "objectRecruitableAI", 1 }, { "objectTargetable", 0 } };
		putShort(b, 10);
		key(b, "objectInitialHealth", 1);
		putInt(b, 100);
		for (const auto& s : SWITCHES)
		{
			key(b, s.name, 0);
			b.push_back(s.on);
		}
		key(b, "originalOwner", 3);
		putText(b, owner);
		key(b, "uniqueID", 3);
		putText(b, name + " " + std::to_string(++m_count));
		key(b, "objectLayer", 3);
		putText(b, "");
		putInt(m_objects, (int32_t)id("Object"));
		putShort(m_objects, 3);
		putInt(m_objects, (int32_t)b.size());
		put(m_objects, b.data(), b.size());
	}

	/// the places where the players begin, moved with the smaller map: by the area round them the scripts tell West from East
	void Maker::keepStarts( const Chunk& old )
	{
		Reader r = { old.data, (size_t)old.size, 0 };
		while (r.has(10))
		{
			const size_t start = r.p;
			r.whole();
			r.half();
			const size_t size = (size_t)r.whole();
			if (!r.has(size) || size < 24)
				return;
			const std::string all(old.data + r.p, size);
			const size_t at = all.find("Player_");
			if (all.find("*Waypoints/Waypoint") == 22 && at != std::string::npos && all.compare(at + 8, 6, "_Start") == 0)
			{
				Bytes copy(old.data + start, old.data + r.p + size);
				for (int k = 10; k <= 14; k += 4)
				{
					float v = 0.0f;
					memcpy(&v, &copy[k], 4);
					v *= m_scale;
					memcpy(&copy[k], &v, 4);
				}
				put(m_objects, copy.data(), copy.size());
			}
			r.p += size;
		}
	}

	Bytes Maker::heights() const
	{
		Bytes out;
		putInt(out, m_side);
		putInt(out, m_side);
		putInt(out, BORDER);
		putInt(out, 1);
		putInt(out, m_size);
		putInt(out, m_size);
		putInt(out, m_side * m_side);
		for (float h : m_height.v)
			out.push_back((char)(unsigned char)std::min(255.0f, std::max(0.0f, std::floor(h + 0.5f))));
		return out;
	}

	/// which picture lies on which cell and how neighbours fade into each other; the list of pictures stays the one of the old map
	bool Maker::tiles( const Chunk& old, Bytes& out ) const
	{
		Reader r = { old.data, (size_t)old.size, 0 };
		const int cells = r.whole();
		// the old map is a square with the same border
		const int oldSide = (int)std::lround(std::sqrt((double)cells));
		r.p += (size_t)cells * 8 + (size_t)((oldSide + 7) / 8) * oldSide;
		const int bitmaps = r.whole();
		r.whole();
		r.whole();
		const int classes = r.whole();
		if (!r.has(4) || classes < 1 || classes > 200)
			return false;
		struct Picture { int first, wide; } pictures[GROUND_COUNT] = {};
		const size_t listStart = r.p;
		for (int i = 0; i < classes; ++i)
		{
			const int first = r.whole(), count = r.whole(), wide = r.whole();
			r.whole();
			const std::string name = r.text();
			if (count == 0 || name.size() < 5)
				continue;
			for (int k = 0; k < GROUND_COUNT; ++k)
				if (name.compare(4, std::string::npos, GROUND_NAMES[k]) == 0 && (pictures[k].wide == 0 || name[3] == 'z'))
					pictures[k] = { first, wide };
		}
		const size_t listEnd = r.p;
		if (r.whole() != 0 || r.whole() != 0)
			return false;
		for (const Picture& p : pictures)
			if (p.wide == 0)
				return false;

		const int n = m_side;
		const auto tile = [&]( int kind, int x, int y )
		{
			const Picture& p = pictures[kind];
			return ((p.first + x / 2 % p.wide + p.wide * (y / 2 % p.wide)) << 2) + 2 * (y & 1) + (x & 1);
		};
		const auto high = [&]( int x, int y ) { return std::floor(std::min(255.0f, std::max(0.0f, m_height.at(std::min(n - 1, x), std::min(n - 1, y)))) + 0.5f); };
		std::vector<unsigned char> kind = m_kind, cliff((size_t)((n + 7) / 8) * n, 0);
		for (int y = 0; y < n - 1; ++y)
			for (int x = 0; x < n - 1; ++x)
			{
				const float a = high(x, y), b = high(x + 1, y), c = high(x, y + 1), d = high(x + 1, y + 1), rise = std::max(std::max(a, b), std::max(c, d)) - std::min(std::min(a, b), std::min(c, d));
				if (rise * 0.625f > 9.8f)
					cliff[(size_t)y * ((n + 7) / 8) + x / 8] |= 1 << (x & 7);
				if (m_water.at(x, y) < 18.0f)
					continue;
				if (rise > 13.0f)
					kind[(size_t)y * n + x] = rise > 20.0f ? CLIFF_BIG : CLIFF;
				else if (rise > 8.0f && m_road.at(x, y) > 6.0f)
					kind[(size_t)y * n + x] = EARTH;
			}
		// lonely cells take the ground round them
		for (int y = 1; y < n - 1; ++y)
			for (int x = 1; x < n - 1; ++x)
			{
				const unsigned char me = kind[(size_t)y * n + x];
				int same = 0, votes[GROUND_COUNT] = {};
				for (int j = -1; j <= 1; ++j)
					for (int i = -1; i <= 1; ++i)
						if (i || j)
						{
							same += kind[(size_t)(y + j) * n + x + i] == me;
							++votes[kind[(size_t)(y + j) * n + x + i]];
						}
				if (same <= 2)
					kind[(size_t)y * n + x] = (unsigned char)(std::max_element(votes, votes + GROUND_COUNT) - votes);
			}
		std::vector<int16_t> under((size_t)n * n), over((size_t)n * n, 0);
		struct Fade { int tile; char side[6]; };
		std::vector<Fade> fades(1);
		std::map<std::pair<int, int>, int> known;
		for (int y = 0; y < n; ++y)
			for (int x = 0; x < n; ++x)
			{
				const int me = kind[(size_t)y * n + x];
				under[(size_t)y * n + x] = (int16_t)tile(me, x, y);
				const auto at = [&]( int i, int j ) { return (int)kind[(size_t)std::min(n - 1, std::max(0, y + j)) * n + std::min(n - 1, std::max(0, x + i))]; };
				int best = me;
				for (int j = -1; j <= 1; ++j)
					for (int i = -1; i <= 1; ++i)
						best = std::max(best, at(i, j));
				if (best == me)
					continue;
				const bool right = at(1, 0) == best, left = at(-1, 0) == best, top = at(0, 1) == best, down = at(0, -1) == best;
				// horizontal, vertical, right diagonal, left diagonal, inverted, long
				static const char SIDES[12][6] = { { 0, 0, 1, 0, 0, 1 }, { 0, 0, 1, 0, 1, 1 }, { 0, 0, 0, 1, 0, 1 }, { 0, 0, 0, 1, 1, 1 }, { 1, 0, 0, 0, 0, 0 }, { 1, 0, 0, 0, 1, 0 },
					{ 0, 1, 0, 0, 0, 0 }, { 0, 1, 0, 0, 1, 0 }, { 0, 0, 1, 0, 0, 0 }, { 0, 0, 1, 0, 1, 0 }, { 0, 0, 0, 1, 0, 0 }, { 0, 0, 0, 1, 1, 0 } };
				const int side = right && top ? 0 : right && down ? 1 : left && top ? 2 : left && down ? 3 : right ? 4 : left ? 5 : top ? 6 : down ? 7
					: at(1, 1) == best ? 8 : at(1, -1) == best ? 9 : at(-1, 1) == best ? 10 : 11;
				const std::pair<int, int> what(tile(best, x, y), side);
				const auto found = known.find(what);
				int number = found == known.end() ? 0 : found->second;
				if (number == 0 && fades.size() < 15900)
				{
					Fade f;
					f.tile = what.first;
					memcpy(f.side, SIDES[side], 6);
					number = known[what] = (int)fades.size();
					fades.push_back(f);
				}
				over[(size_t)y * n + x] = (int16_t)number;
			}
		putInt(out, n * n);
		put(out, under.data(), under.size() * 2);
		put(out, over.data(), over.size() * 2);
		out.insert(out.end(), (size_t)n * n * 4, 0);
		put(out, cliff.data(), cliff.size());
		putInt(out, bitmaps);
		putInt(out, (int)fades.size());
		putInt(out, 1);
		putInt(out, classes);
		put(out, old.data + listStart, listEnd - listStart);
		putInt(out, 0);
		putInt(out, 0);
		for (size_t i = 1; i < fades.size(); ++i)
		{
			putInt(out, fades[i].tile);
			put(out, fades[i].side, 6);
			putInt(out, -1);
			putInt(out, 0x7ADA0000);
		}
		return true;
	}

	/// the water, and the areas of the old map the scripts ask for by name
	Bytes Maker::areas( const Chunk& old ) const
	{
		Bytes kept;
		int count = 0;
		Reader r = { old.data, (size_t)old.size, 0 };
		for (int left = r.whole(); left > 0 && r.has(18); --left)
		{
			const size_t start = r.p;
			r.text();
			r.text();
			r.whole();
			const bool water = r.has(1) && old.data[r.p] != 0;
			r.p += 2;
			r.whole();
			const int corners = r.whole();
			const size_t first = r.p;
			r.p += (size_t)std::max(0, corners) * 12;
			if (!water && r.has(0))
			{
				put(kept, old.data + start, first - start);
				for (size_t at = first; at < r.p; at += 4)
				{
					int32_t v = 0;
					memcpy(&v, old.data + at, 4);
					putInt(kept, (int)std::lround(v * m_scale));
				}
				++count;
			}
		}
		const size_t GAP = 14;
		for (size_t i = 0; i + 1 < m_stream.size(); i += GAP, ++count)
		{
			Point edge[4];
			for (int k = 0; k < 2; ++k)
			{
				const size_t j = std::min(i + k * GAP, m_stream.size() - 1), a = j < 6 ? 0 : j - 6, b = std::min(m_stream.size() - 1, j + 6);
				const float d = std::max(0.001f, gapOf(m_stream[a], m_stream[b])), nx = -(m_stream[b].y - m_stream[a].y) / d * 16.0f, ny = (m_stream[b].x - m_stream[a].x) / d * 16.0f;
				edge[k ? 3 : 0] = { m_stream[j].x - nx, m_stream[j].y - ny };
				edge[k ? 2 : 1] = { m_stream[j].x + nx, m_stream[j].y + ny };
			}
			putText(kept, "River" + std::to_string(i / GAP));
			putText(kept, "");
			putInt(kept, 1000 + count);
			kept.push_back(1);
			kept.push_back(0);
			putInt(kept, 0);
			putInt(kept, 4);
			for (const Point& p : edge)
			{
				putInt(kept, (int)std::lround(p.x * 10.0f));
				putInt(kept, (int)std::lround(p.y * 10.0f));
				putInt(kept, WATER_Z);
			}
		}
		Bytes out;
		putInt(out, count);
		put(out, kept.data(), kept.size());
		return out;
	}

	void Maker::design()
	{
		hills();
		river();
		roads();
		works();
		town();
		fields();
		woods();
		ground();
		mountains();
		life();
		for (const Line& line : m_roads)
			layRoad(line, "UA_RzRoadWest");
		for (const Line& line : m_streets)
			layRoad(line, "UA_RzTrackWest");
		static const char *const BRIDGES[2] = { "UABridgeConcrete", "UABridgeSteel" }, *const RAMPS[2] = { "UA_BrRamp1", "UA_BrRamp2" };
		for (size_t k = 0; k < m_bridges.size(); ++k)
		{
			const Bridge& b = m_bridges[k];
			const float angle = std::atan2(b.along.y, b.along.x);
			for (int end = -1; end <= 1; end += 2)
			{
				const Point p = { b.at.x + b.along.x * BRIDGE_HALF * end, b.at.y + b.along.y * BRIDGE_HALF * end };
				add(BRIDGES[k % 2], p, 0.0f, end < 0 ? 16 : 32, "team");
			}
			for (int end = -1; end <= 1; end += 2)
				add(RAMPS[k % 2], { b.at.x + b.along.x * BRIDGE_HALF * end, b.at.y + b.along.y * BRIDGE_HALF * end }, end < 0 ? angle + TURN : angle);
		}
	}

	void Maker::plan( int side, std::vector<unsigned>& out ) const
	{
		static const unsigned COLOURS[GROUND_COUNT] = { 0x787062, 0x787062, 0x54463A, 0x76644A, 0x807A6E, 0x624E36, 0x6A5C46, 0x40502C, 0x9C8E52, 0x7E824C, 0x64703E, 0x70863E, 0x646E3E, 0x96948C, 0x96948C, 0x96948C, 0x5A5A5C, 0x5A5A5C };
		out.assign((size_t)side * side, 0);
		const float cell = (float)m_size / side;
		for (int y = 0; y < side; ++y)
			for (int x = 0; x < side; ++x)
			{
				const float px = (x + 0.5f) * cell, py = (y + 0.5f) * cell;
				const int i = std::min(m_side - 1, (int)px + BORDER), j = std::min(m_side - 1, (int)py + BORDER);
				unsigned c = COLOURS[m_kind[(size_t)j * m_side + i]];
				bool bridge = false;
				for (const Bridge& b : m_bridges)
				{
					const float dx = px - b.at.x, dy = py - b.at.y;
					bridge |= std::fabs(dx * b.along.x + dy * b.along.y) < BRIDGE_HALF && std::fabs(dy * b.along.x - dx * b.along.y) < 3.2f;
				}
				const float light = std::min(1.35f, std::max(0.6f, 1.0f + (m_height.cell(px - 2.0f, py + 2.0f) - m_height.cell(px + 2.0f, py - 2.0f)) * -0.035f));
				if (bridge) c = 0xD8D2C0;
				else if (m_water.at(i, j) < WET_HALF + 1.0f) c = 0x2E4A54;
				else if (m_road.at(i, j) < 3.6f || m_track.at(i, j) < 2.6f) c = 0xA09478;
				else
				{
					unsigned lit = 0;
					for (int shift = 0; shift < 24; shift += 8)
						lit |= (unsigned)std::min(255.0f, (c >> shift & 255) * light) << shift;
					c = lit;
				}
				out[(size_t)y * side + x] = c;
			}
		for (int turn = 0; turn < 2; ++turn)			// houses over trees
			for (const Mark& m : m_marks)
			{
				const int x = (int)(m.at.x / cell), y = (int)(m.at.y / cell);
				if ((m.what == 'h') == (turn == 1) && x >= 0 && y >= 0 && x < side && y < side)
					out[(size_t)y * side + x] = m.what == 'h' ? 0xC05C44 : 0x2C3E20;
			}
		for (unsigned& c : out)
			c |= 0xFF000000u;
	}

	bool Maker::make( const char *from, size_t length, Bytes& out )
	{
		Reader r = { from, length, 0 };
		if (length < 8 || memcmp(from, "CkMp", 4) != 0)
			return false;
		r.p = 4;
		for (int left = r.whole(); left > 0 && r.has(5); --left)
		{
			const size_t l = (unsigned char)from[r.p++];
			if (!r.has(l + 4))
				return false;
			const std::string name(from + r.p, l);
			r.p += l;
			m_ids[name] = (uint32_t)r.whole();
			m_lastId = std::max(m_lastId, m_ids[name]);
		}
		std::vector<Chunk> chunks;
		while (r.has(10))
		{
			Chunk c;
			c.id = (uint32_t)r.whole();
			c.version = r.half();
			c.size = r.whole();
			c.data = from + r.p;
			if (c.size < 0 || !r.has((size_t)c.size))
				return false;
			r.p += (size_t)c.size;
			chunks.push_back(c);
		}

		for (const Chunk& c : chunks)
			if (c.id == id("HeightMapData") && c.size > 24)
			{
				Reader head = { c.data, (size_t)c.size, 16 };
				m_scale = (float)m_size / std::max(1, head.whole());
			}
		design();

		Bytes body;
		int made = 0;
		for (const Chunk& c : chunks)
		{
			Bytes fresh;
			bool replaced = true;
			if (c.id == id("HeightMapData")) fresh = heights();
			else if (c.id == id("BlendTileData")) { if (!tiles(c, fresh)) return false; }
			else if (c.id == id("ObjectsList")) { keepStarts(c); fresh = m_objects; }
			else if (c.id == id("PolygonTriggers")) fresh = areas(c);
			else if (c.id == id("WaypointsList")) putInt(fresh, 0);
			else replaced = false;
			made += replaced;
			putInt(body, (int32_t)c.id);
			putShort(body, c.version);
			putInt(body, replaced ? (int32_t)fresh.size() : c.size);
			put(body, replaced ? fresh.data() : c.data, replaced ? fresh.size() : (size_t)c.size);
		}
		out.clear();
		out.reserve(body.size() + 65536);
		put(out, "CkMp", 4);
		putInt(out, (int32_t)m_ids.size());
		for (const auto& n : m_ids)
		{
			out.push_back((char)n.first.size());
			put(out, n.first.data(), n.first.size());
			putInt(out, (int32_t)n.second);
		}
		put(out, body.data(), body.size());
		return made >= 4;
	}
}

//-------------------------------------------------------------------------------------------------
int UAMapGen_cells( int size )
{
	static const int CELLS[3] = { 200, 280, 360 };
	return CELLS[std::min(2, std::max(0, size))];
}

bool UAMapGen_make( const char *from, size_t length, const UAMapChoice& choice, std::vector<char>& out )
{
	return Maker(choice).make(from, length, out);
}

void UAMapGen_plan( const UAMapChoice& choice, int side, std::vector<unsigned>& colours )
{
	Maker maker(choice);
	maker.design();
	maker.plan(side, colours);
}
