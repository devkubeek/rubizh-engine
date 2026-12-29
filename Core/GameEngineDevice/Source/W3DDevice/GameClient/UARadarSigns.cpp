// UA build: see UARadarSigns.h

#include <algorithm>
#include <unordered_map>
#include <vector>

#include "Common/GameUtility.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/Image.h"
#include "GameClient/UABars.h"
#include "GameClient/UAHud.h"
#include "GameClient/UALines.h"
#include <string>
#include "GameClient/UAMapSigns.h"
#include "GameClient/UAPlaces.h"
#include "GameClient/UAScenes.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"
#include "W3DDevice/GameClient/UARadarShapes.h"
#include "W3DDevice/GameClient/UARadarSigns.h"
#include "WW3D2/texture.h"

namespace
{
	static_assert((Int)uaradar::INFANTRY == UATROOP_INFANTRY && (Int)uaradar::TANK == UATROOP_TANK && (Int)uaradar::VEHICLE == UATROOP_VEHICLE
		&& (Int)uaradar::ARTILLERY == UATROOP_ARTILLERY && (Int)uaradar::DRONE == UATROOP_DRONE && (Int)uaradar::AIRCRAFT == UATROOP_AIRCRAFT, "the shapes follow UATroop");

	static_assert((Int)uaradar::OIL == uaradar::TROOPS + UAPLACE_OIL && (Int)uaradar::BUILDING == uaradar::TROOPS + UAPLACE_OTHER, "the shapes follow UAPlaceKind");
	static_assert((Int)uaradar::SHAPES <= (Int)UAMAPSIGNS_MOST, "UAMapSigns.h promises room for all signs");

	//---------------------------------------------------------------------------------------------- the pictures
	enum { SHAPE, RIM, SHADE, LAYERS };				///< the sign itself, one line wider, two lines wider
	enum { SMALL, LARGE, SIZES };

	/// All signs in one texture, painted for the size of this screen, so they are drawn pixel for pixel
	class Sheet
	{
	public:
		Bool fit( Int little, Int big, Int line )
		{
			if (m_texture && little == m_size[SMALL] && big == m_size[LARGE] && line == m_line)
				return TRUE;
			m_size[SMALL] = little;
			m_size[LARGE] = big;
			m_line = line;
			const Int cell = max(little, big) + 2 * edge();
			Int wide = 64, high = 64;
			while (wide < cell * uaradar::SHAPES)
				wide *= 2;
			while (high < cell * LAYERS * SIZES)
				high *= 2;
			REF_PTR_RELEASE(m_texture);
			m_texture = MSGNEW("TextureClass") TextureClass(wide, high, WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_1);
			SurfaceClass *surface = m_texture ? m_texture->Get_Surface_Level() : nullptr;
			if (!surface)
			{
				REF_PTR_RELEASE(m_texture);
				return FALSE;
			}
			std::vector<UnsignedInt> all(wide * high, 0x00ffffffu);
			for (Int s = 0; s < SIZES; ++s)
				for (Int l = 0; l < LAYERS; ++l)
					for (Int k = 0; k < uaradar::SHAPES; ++k)
					{
						const Int side = m_size[s] + 2 * edge(), x0 = k * cell, y0 = (s * LAYERS + l) * cell;
						const std::vector<unsigned char> dots = uaradar::paint(k, m_size[s], edge(), (float)(l * line));
						for (Int y = 0; y < side; ++y)
							for (Int x = 0; x < side; ++x)
								all[(y0 + y) * wide + x0 + x] = ((UnsignedInt)dots[y * side + x] << 24) | 0xffffffu;
						Image *&image = m_images[s][l][k];
						if (!image)
						{
							image = newInstance(Image);
							image->setStatus(IMAGE_STATUS_RAW_TEXTURE);
						}
						image->setRawTextureData(m_texture);
						image->setTextureWidth(wide);
						image->setTextureHeight(high);
						ICoord2D size = { side, side };
						image->setImageSize(&size);
						Region2D uv;
						uv.lo.x = (Real)x0 / wide;
						uv.lo.y = (Real)y0 / high;
						uv.hi.x = (Real)(x0 + side) / wide;
						uv.hi.y = (Real)(y0 + side) / high;
						image->setUV(&uv);
					}
			int pitch;
			char *bits = (char *)surface->Lock(&pitch);
			if (bits)
			{
				for (Int y = 0; y < high; ++y)
					memcpy(bits + y * pitch, &all[y * wide], wide * sizeof(UnsignedInt));
				surface->Unlock();
			}
			REF_PTR_RELEASE(surface);
			if (!bits)
				REF_PTR_RELEASE(m_texture);
			return m_texture != nullptr;
		}

		Int size( Int which ) const { return m_size[which]; }
		void draw( Int which, Int layer, Int shape, Int x, Int y, Color color ) const
		{
			const Int side = m_size[which] + 2 * edge(), at = side / 2;
			TheDisplay->drawImage(m_images[which][layer][shape], x - at, y - at, x - at + side, y - at + side, color);
		}

	private:
		Int edge() const { return 2 * m_line + 1; }
		TextureClass *m_texture = nullptr;
		Image *m_images[SIZES][LAYERS][uaradar::SHAPES] = {};
		Int m_size[SIZES] = {}, m_line = 0;
	};
	Sheet s_sheet, s_placeSheet, s_tabletSheet, s_tabletPlaces;

	/// a place that infantry captures, on its plate
	void drawPlace( const Sheet& sheet, const UAPlace& p, Int x, Int y )
	{
		const Int mine = UAHud_side(rts::getObservedOrLocalPlayer());
		// a capture that he may see: the plate changes between the old and the new side
		const Bool taken = p.taker != 0 && p.taker != p.holder;
		const Int side = taken && timeGetTime() % 700 < 350 ? p.taker : p.holder;
		const Int shape = side != 0 && mine != 0 && side != mine ? uaradar::POINTED : uaradar::ROUND;
		sheet.draw(LARGE, p.own ? SHADE : RIM, shape, x, y, GameMakeColor(10, 12, 10, 240));
		if (p.own && side != 0)
			sheet.draw(LARGE, RIM, shape, x, y, GameMakeColor(250, 250, 240, 255));
		sheet.draw(LARGE, SHAPE, shape, x, y, side == 1 ? GameMakeColor(58, 118, 226, 255) : side == 2 ? GameMakeColor(214, 62, 44, 255) : GameMakeColor(112, 116, 104, 255));
		sheet.draw(SMALL, SHAPE, uaradar::TROOPS + p.kind, x, y, side != 0 ? GameMakeColor(255, 255, 250, 255) : GameMakeColor(226, 228, 216, 255));
	}

	/// it reaches further into the air than on the ground, so aircraft are what it is for
	Bool isAirDefence( const Object *obj )
	{
		const Int AIR = WEAPON_ANTI_AIRBORNE_VEHICLE | WEAPON_ANTI_AIRBORNE_INFANTRY;
		Real air = 0.0f, ground = 0.0f;
		for (Int i = PRIMARY_WEAPON; i < WEAPONSLOT_COUNT; ++i)
			if (const Weapon *weapon = obj->getWeaponInWeaponSlot((WeaponSlotType)i))
				if (weapon->getPrimaryDamage(obj) >= 1.0f)
				{
					if (weapon->getAntiMask() & AIR)
						air = max(air, weapon->getAttackRange(obj));
					if (weapon->getAntiMask() & WEAPON_ANTI_GROUND)
						ground = max(ground, weapon->getAttackRange(obj));
				}
		return air > 1.25f * ground;
	}

	//---------------------------------------------------------------------------------------------- the groups
	struct Mark
	{
		ObjectID id;
		Int troop;
		Real x, y;
		Bool own, faint;
		Color color;
	};
	struct Group
	{
		Mark first;								///< the one that leads it: it lends the group its name from picture to picture
		Int count, faint;
		Real sumX, sumY, x, y;
	};
	struct Shown
	{
		Real x, y;									///< where its sign stood, as shares of the map
		UnsignedInt ms;
	};
	std::vector<Mark> s_marks;
	std::unordered_map<ObjectID, ObjectID> s_leaders;	///< of each thing in the last picture
	std::unordered_map<ObjectID, Shown> s_shown;		///< of each leader

	Bool sameKind( const Mark& a, const Mark& b ) { return a.troop == b.troop && a.own == b.own && a.color == b.color; }
	Real apart( const Mark& a, const Mark& b ) { return sqrtf((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }

	Color withAlpha( Color color, Int alpha )
	{
		UnsignedByte r, g, b, a;
		GameGetColorComponents(color, &r, &g, &b, &a);
		return GameMakeColor(r, g, b, alpha);
	}

	/// Who led in the last picture leads again and who followed stays longer than he would need to join, or signs would
	/// split and join all the time while troops drive
	void makeGroups( std::vector<Group>& groups, Real reach )
	{
		std::unordered_map<ObjectID, size_t> leads;
		const auto open = [&]( const Mark& t )
		{
			leads[t.id] = groups.size();
			const Group g = { t, 1, t.faint ? 1 : 0, t.x, t.y, 0.0f, 0.0f };
			groups.push_back(g);
		};
		const auto nearest = [&]( const Mark& t, Real most )
		{
			Int best = -1;
			for (size_t i = 0; i < groups.size(); ++i)
				if (sameKind(groups[i].first, t) && apart(groups[i].first, t) < most)
				{
					most = apart(groups[i].first, t);
					best = (Int)i;
				}
			return best;
		};
		for (const Mark& t : s_marks)
		{
			const auto old = s_leaders.find(t.id);
			if (old != s_leaders.end() && old->second == t.id && nearest(t, reach * 0.7f) < 0)
				open(t);
		}
		std::unordered_map<ObjectID, ObjectID> leaders;
		for (const Mark& t : s_marks)
		{
			if (leads.count(t.id))
			{
				leaders[t.id] = t.id;
				continue;
			}
			Int into = -1;
			const auto old = s_leaders.find(t.id);
			const auto lead = old == s_leaders.end() ? leads.end() : leads.find(old->second);
			if (lead != leads.end() && sameKind(groups[lead->second].first, t) && apart(groups[lead->second].first, t) < reach * 1.35f)
				into = (Int)lead->second;
			else
				into = nearest(t, reach);
			if (into < 0)
			{
				open(t);
				leaders[t.id] = t.id;
				continue;
			}
			Group& g = groups[into];
			++g.count;
			g.faint += t.faint ? 1 : 0;
			g.sumX += t.x;
			g.sumY += t.y;
			leaders[t.id] = g.first.id;
		}
		s_leaders.swap(leaders);
		for (Group& g : groups)
		{
			g.x = g.sumX / g.count;
			g.y = g.sumY / g.count;
		}
	}

	/// signs that cover each other step aside, never further than the size of one: the place has to stay true
	void moveApart( std::vector<Group>& groups, Real side, Real ownSide )
	{
		const Real most = side;
		for (Int round = 0; round < 6; ++round)
			for (size_t i = 0; i < groups.size(); ++i)
				for (size_t j = i + 1; j < groups.size(); ++j)
				{
					Group &a = groups[i], &b = groups[j];
					const Real room = ((a.first.own ? ownSide : side) + (b.first.own ? ownSide : side)) * 0.5f;
					Real dx = b.x - a.x, dy = b.y - a.y, far_ = sqrtf(dx * dx + dy * dy);
					if (far_ >= room)
						continue;
					if (far_ < 0.01f)
					{
						dx = 1.0f;
						dy = 0.0f;
						far_ = 1.0f;
					}
					const Real push = (room - min(far_, room)) * 0.5f / far_;
					a.x -= dx * push;
					a.y -= dy * push;
					b.x += dx * push;
					b.y += dy * push;
				}
		for (Group& g : groups)
		{
			const Real x = g.sumX / g.count, y = g.sumY / g.count, away = sqrtf((g.x - x) * (g.x - x) + (g.y - y) * (g.y - y));
			if (away > most)
			{
				g.x = x + (g.x - x) * most / away;
				g.y = y + (g.y - y) * most / away;
			}
		}
	}

	/// signs glide to their place instead of jumping when somebody joins or leaves
	void glide( std::vector<Group>& groups, Int left, Int top, Int width, Int height, Real side )
	{
		const UnsignedInt ms = timeGetTime();
		std::unordered_map<ObjectID, Shown> shown;
		for (Group& g : groups)
		{
			const auto old = s_shown.find(g.first.id);
			if (old != s_shown.end() && ms - old->second.ms < 500)
			{
				const Real x = left + old->second.x * width, y = top + old->second.y * height;
				if (fabsf(x - g.x) + fabsf(y - g.y) < side * 3.0f)
				{
					const Real part = 1.0f - expf(-(Real)(ms - old->second.ms) / 120.0f);
					g.x = x + (g.x - x) * part;
					g.y = y + (g.y - y) * part;
				}
			}
			const Shown now = { (g.x - left) / width, (g.y - top) / height, ms };
			shown[g.first.id] = now;
		}
		s_shown.swap(shown);
	}

	/// how many, at the lower right of the sign, in points of whole pixels: letters of this size would be mud
	void drawNumber( Int n, Int x, Int y, Int dot )
	{
		static const UnsignedByte ROWS[10][5] = { { 7, 5, 5, 5, 7 }, { 2, 6, 2, 2, 7 }, { 7, 1, 7, 4, 7 }, { 7, 1, 7, 1, 7 }, { 5, 5, 7, 1, 1 },
			{ 7, 4, 7, 1, 7 }, { 7, 4, 7, 5, 7 }, { 7, 1, 1, 2, 2 }, { 7, 5, 7, 5, 7 }, { 7, 5, 7, 1, 7 } };
		n = min(n, 99);
		const Int digits = n > 9 ? 2 : 1, wide = (digits * 4 - 1) * dot;
		TheDisplay->drawFillRect(x - dot, y - dot, wide + 2 * dot, 7 * dot, GameMakeColor(10, 12, 10, 235));
		for (Int d = 0; d < digits; ++d)
		{
			const Int digit = digits == 2 && d == 0 ? n / 10 : n % 10;
			for (Int row = 0; row < 5; ++row)
				for (Int col = 0; col < 3; ++col)
					if (ROWS[digit][row] & (4 >> col))
						TheDisplay->drawFillRect(x + (d * 4 + col) * dot, y + row * dot, dot, dot, uakit::rgb(uakit::TEXT));
		}
	}
}

Int UAMapSigns_of( const Object *obj, Int troop )
{
	if (!obj || troop == UATROOP_NONE || troop == UATROOP_INFANTRY || troop == UATROOP_DRONE)
		return troop;
	static std::unordered_map<const ThingTemplate *, Int> s_signs;
	const ThingTemplate *t = obj->getTemplate();
	const std::unordered_map<const ThingTemplate *, Int>::const_iterator known = s_signs.find(t);
	if (known != s_signs.end())
		return known->second;
	Int sign = troop;
	if (t->isKindOf(KINDOF_DOZER) || t->isKindOf(KINDOF_HARVESTER))
		sign = uaradar::TRUCK;
	else if (troop == UATROOP_AIRCRAFT)
	{
		const AIUpdateInterface *ai = obj->getAIUpdateInterface();
		const Locomotor *drive = ai ? ai->getCurLocomotor() : nullptr;
		if (!drive)
			return troop;		// not ready yet: asked again
		if (drive->getAppearance() == LOCO_HOVER)
			sign = uaradar::HELICOPTER;
	}
	else if (isAirDefence(obj))
		sign = uaradar::AIRDEFENCE;
	s_signs[t] = sign;
	return sign;
}

Int UAMapSigns_group( Int sign, Int count ) { return sign == uaradar::INFANTRY && count > 1 ? uaradar::SQUAD : sign; }

void UAMapSigns_draw( Int sign, Int x, Int y, Int size, Color color )
{
	if (sign >= 0 && sign < uaradar::SHAPES && s_tabletSheet.fit(size, size, 1))
		s_tabletSheet.draw(LARGE, SHAPE, sign, x, y, color);
}

void UAMapSigns_place( const UAPlace& place, Int x, Int y, Int size )
{
	if (s_tabletPlaces.fit(size * 6 / 10, size, max(1, size / 16)))
		drawPlace(s_tabletPlaces, place, x, y);
}

const Player *UARadarSigns_ownerOf( const Object *obj, const Player *viewer )
{
	const Player *owner = obj->getControllingPlayer();
	if (obj->testStatus(OBJECT_STATUS_DISGUISED) && !obj->testStatus(OBJECT_STATUS_DETECTED) && owner && viewer && viewer->isPlayerActive()
		&& owner->getRelationship(viewer->getDefaultTeam()) != ALLIES)
	{
		const StealthUpdate *stealth = obj->getStealth();
		if (const Player *plays = stealth && stealth->isDisguised() ? ThePlayerList->getNthPlayer(stealth->getDisguisedPlayerIndex()) : nullptr)
			return plays;
	}
	return owner;
}

Int UARadarSigns_troopOf( const Object *obj, const Player *viewer )
{
	if (!obj || obj->isEffectivelyDead() || obj->isKindOf(KINDOF_STRUCTURE))
		return UATROOP_NONE;
	if (UARadarSigns_ownerOf(obj, viewer) != obj->getControllingPlayer())
		if (const ThingTemplate *plays = obj->getStealth()->getDisguisedTemplate())
			return UABars_troopOfType(plays);
	const Int troop = UABars_troopOf(obj);
	if (troop == UATROOP_DRONE)		// one that flies with its machine: the sign of the machine is there
	{
		const Object *from = TheGameLogic->findObjectByID(obj->getProducerID());
		if (from && from->isKindOf(KINDOF_VEHICLE) && !from->isEffectivelyDead())
			return UATROOP_NONE;
	}
	return troop;
}

void UARadarSigns_begin()
{
	s_marks.clear();
}

void UARadarSigns_add( const Object *obj, Int troop, Real x, Real y, Bool own, Bool faint, Color color )
{
	const Mark t = { obj->getID(), troop, x, y, own, faint, color };
	s_marks.push_back(t);
}

void UARadarSigns_draw( Int left, Int top, Int width, Int height )
{
	const Int line = max(1, height / 300);
	const Int little = max(10, REAL_TO_INT(height * 0.04f + 0.5f)), big = max(11, REAL_TO_INT(height * 0.043f + 0.5f));
	if (width <= 0 || height <= 0 || !s_sheet.fit(little, big, line))
		return;
	// the list of the radar changes its order; the same things have to make the same groups
	std::sort(s_marks.begin(), s_marks.end(), []( const Mark& a, const Mark& b ) { return a.id < b.id; });

	std::vector<Group> groups;
	makeGroups(groups, little * 0.95f);
	moveApart(groups, (Real)little, big + 2.0f * line);
	glide(groups, left, top, width, height, (Real)little);

	// what the player commands lies on top
	for (Int own = 0; own < 2; ++own)
		for (const Group& g : groups)
		{
			if ((g.first.own ? 1 : 0) != own)
				continue;
			const Int shape = UAMapSigns_group(g.first.troop, g.count), which = shape != uaradar::TRUCK && (own || g.count > 2) ? LARGE : SMALL, half = s_sheet.size(which) / 2 + line;
			const Int x = max(left + half, min(left + width - half, REAL_TO_INT(g.x + 0.5f)));
			const Int y = max(top + half, min(top + height - half, REAL_TO_INT(g.y + 0.5f)));
			const Int alpha = g.faint == g.count ? 160 : 255;
			s_sheet.draw(which, own ? SHADE : RIM, shape, x, y, GameMakeColor(8, 10, 8, alpha * 9 / 10));
			if (own)
				s_sheet.draw(which, RIM, shape, x, y, GameMakeColor(250, 250, 240, alpha));
			s_sheet.draw(which, SHAPE, shape, x, y, withAlpha(g.first.color, alpha));
		}
	// the numbers last, or the next sign would cover them
	for (const Group& g : groups)
		if (g.first.own && g.count > 1)
		{
			const Int half = s_sheet.size(LARGE) / 2 + line;
			const Int x = max(left + half, min(left + width - half, REAL_TO_INT(g.x + 0.5f)));
			const Int y = max(top + half, min(top + height - half, REAL_TO_INT(g.y + 0.5f)));
			drawNumber(g.count, x + half - 2 * line, y + half - 4 * line, line);
		}
}

void UARadarSigns_places( Int left, Int top, Int width, Int height, Real mapWide, Real mapHigh )
{
	const UAPlace *places = nullptr;
	const Int n = UAPlaces_all(&places), line = max(1, height / 300);
	const Int glyph = max(9, REAL_TO_INT(height * 0.036f + 0.5f)), plate = max(15, REAL_TO_INT(height * 0.062f + 0.5f));
	if (n == 0 || width <= 0 || height <= 0 || mapWide <= 0.0f || mapHigh <= 0.0f || !s_placeSheet.fit(glyph, plate, line))
		return;
	for (Int i = 0; i < n; ++i)
	{
		const UAPlace& p = places[i];
		const Int half = plate / 2 + 2 * line;
		const Int x = max(left + half, min(left + width - half, left + REAL_TO_INT(p.at.x / mapWide * width + 0.5f)));
		const Int y = max(top + half, min(top + height - half, top + REAL_TO_INT((1.0f - p.at.y / mapHigh) * height + 0.5f)));
		drawPlace(s_placeSheet, p, x, y);
	}
}

void UARadarSigns_names( Int left, Int top, Int width, Int height, Real mapWide, Real mapHigh )
{
	static UALines s_lines;
	const UAPlaceName *names = nullptr;
	const Int n = UATabletFront_names(&names), half = width / 4, high = max(6, height / 40);
	for (Int i = 0; i < n && mapWide > 0.0f && mapHigh > 0.0f; ++i)
	{
		if (names[i].captured)
			continue;
		const UAPlaceName& name = names[i];
		const Real mapX = name.sx > 0.0f ? name.sx : name.x, mapY = name.sx > 0.0f ? name.sy : name.y;
		const Int x = left + REAL_TO_INT(mapX / mapWide * width), from = name.align < 0 ? x : max(left, min(left + width - 2 * half, x - half));
		const std::wstring all(name.brief);
		const size_t gap = all.find(L' ');
		const Int lines = gap == std::wstring::npos ? 1 : 2, step = REAL_TO_INT(height * 0.037f + 0.5f), reach = high + (lines - 1) * step / 2;
		const Int y = max(top + reach, min(top + height - reach, top + REAL_TO_INT((1.0f - mapY / mapHigh) * height)));
		for (Int k = 0; k < lines; ++k)
		{
			const std::wstring word = lines == 1 ? all : k == 0 ? all.substr(0, gap) : all.substr(gap + 1);
			const Int middle = y + (2 * k + 1 - lines) * step / 2;
			const IRegion2D r = { { from, middle - high }, { from + 2 * half, middle + high } };
			s_lines.draw(2 * i + k, UnicodeString(word.c_str()), height * 0.034f, UALines::PLAIN, r, name.align, GameMakeColor(204, 208, 194, 215), GameMakeColor(0, 0, 0, 200));
		}
	}
}
