// UA build: the headquarters falls, and everybody sees it.
//
// For the rules the building is gone in the moment it has no health left. Here a picture of it stays. The camera of the match flies to
// it, without a cut and with the same look from above, more and more explodes, it breaks down and burns as a ruin until the plate has
// covered the picture. It is a model in the scene and not an object of the match, so nothing can be different for the players of a
// network match.

#include "W3DDevice/GameClient/UAFall.h"

#include "GameClient/FXList.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAMoment.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/View.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/UAEarth.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DView.h"
#include "WW3D2/rendobj.h"

#include <math.h>

void uaEarthFlies( const Coord3D &pos, Real radius, Int kind );		// W3DDisplay.cpp

namespace
{
	const char *const MODEL = "UA_RzHQ_D";
	const Real ARRIVES = 1.70f;									///< seconds from the end of the match: the camera is there
	const Real BREAKS = 2.35f, LIES = 4.0f;			///< seconds, too: it begins to go down, it is down
	const Real RUIN = 0.34f;										///< so much of its height is gone in the end

	struct Place { Bool known; Matrix3D at; Real high, wide; };
	Place s_place[2];							// West, East
	UnsignedInt s_looked = 0;
	RenderObjClass *s_model = nullptr;
	Bool s_runs = FALSE;
	Int s_next = 0, s_late = 0;
	Bool s_filming = FALSE;					///< the camera is ours; how it was before:
	Coord3D s_was = { 0.0f, 0.0f, 0.0f };
	Vector3 s_eye(0.0f, 0.0f, 0.0f), s_at(0.0f, 0.0f, 0.0f);
	Vector3 s_from(0.0f, 0.0f, 0.0f);		///< level, from the headquarters to where the camera looks from, length 1

	/// What goes off, when and where: parts of the width and of the height, z 0 = the ground before it. radius: of the great explosions, as of a
	/// weapon; the small ones come from the effects of a building. Its larger effects are so bright that nobody sees it fall
	struct Blow { Real second, x, y, z, radius; Int kind; const char *effect; };
	const Blow BLOWS[] =
	{
		// small ones while the camera comes; the photo of the battle is taken before the first great one
		{ 1.15f, 0.30f, -0.18f, 0.60f, 0.0f, 0, "FX_StructureTinyDeath" },
		{ 1.80f, 0.10f, -0.25f, 0.0f, 48.0f, UABLAST_BOMB, "FX_StructureTinyDeath" },
		{ 2.25f, 0.0f, 0.10f, 0.45f, 75.0f, UABLAST_BOMB, "FX_StructureSmallDeath" },
		{ 2.70f, -0.32f, 0.34f, 0.30f, 0.0f, 0, "FX_StructureTinyDeath" },
		{ 3.05f, 0.25f, 0.45f, 0.0f, 26.0f, UABLAST_MACHINE, "FX_StructureTinyDeath" },
		{ 3.55f, 0.05f, -0.30f, 0.0f, 34.0f, UABLAST_BOMB, "FX_StructureTinyDeath" },
	};
	const Int GREAT = 2;

	void forget()
	{
		if (s_model)
		{
			if (W3DDisplay::m_3DScene)
				W3DDisplay::m_3DScene->Remove_Render_Object(s_model);
			REF_PTR_RELEASE(s_model);
		}
		s_runs = FALSE;
		s_next = s_late = 0;
		if (s_filming)
		{
			s_filming = FALSE;
			W3DView_uaFilm(FALSE, s_eye, s_at);
			if (TheTacticalView)
				TheTacticalView->lookAt(&s_was);
		}
	}

	/// both stand from the first second of a match to its end, so to look now and then is enough
	void look()
	{
		static const char *const NAME[2] = { "RzHQW", "RzHQE" };
		const UnsignedInt now = TheGameLogic->getFrame();
		if (now < s_looked)
			s_place[0].known = s_place[1].known = FALSE;		// another match
		else if (now - s_looked < LOGICFRAMES_PER_SECOND && s_looked != 0)
			return;
		s_looked = now;
		for (Int i = 0; i < 2; ++i)
		{
			const Object *obj = s_place[i].known || !TheScriptEngine ? nullptr : TheScriptEngine->getUnitNamed(AsciiString(NAME[i]));
			const Drawable *shown = obj ? obj->getDrawable() : nullptr;
			if (!shown)
				continue;
			s_place[i].at = *shown->getTransformMatrix();
			s_place[i].high = max(20.0f, obj->getGeometryInfo().getMaxHeightAbovePosition());
			s_place[i].wide = max(20.0f, obj->getGeometryInfo().getMajorRadius());
			s_place[i].known = TRUE;
		}
	}

	/// The match is decided: the picture shows the ground round the place without the fog of war. The match itself knows nothing of it
	void lift( const Coord3D& at )
	{
		const Real REACH = 1300.0f;
		Int x0, y0, x1, y1;
		ThePartitionManager->worldToCell(at.x - REACH, at.y - REACH, &x0, &y0);
		ThePartitionManager->worldToCell(at.x + REACH, at.y + REACH, &x1, &y1);
		x0 = max(0, x0); y0 = max(0, y0);
		x1 = min(ThePartitionManager->getCellCountX() - 1, x1); y1 = min(ThePartitionManager->getCellCountY() - 1, y1);
		for (Int y = y0; y <= y1; ++y)
			for (Int x = x0; x <= x1; ++x)
				TheDisplay->setShroudLevel(x, y, CELLSHROUD_CLEAR);
	}

	void begin( const Place& p )
	{
		forget();
		s_runs = TRUE;
		Coord3D at;
		at.set(p.at.Get_X_Translation(), p.at.Get_Y_Translation(), p.at.Get_Z_Translation());
		lift(at);
		if (!UAMoment_stands() && W3DDisplay::m_assetManager && W3DDisplay::m_3DScene)
		{
			s_model = W3DDisplay::m_assetManager->Create_Render_Obj(MODEL, 1.0f, 0);
			if (s_model)
			{
				s_model->Set_Transform(p.at);
				W3DDisplay::m_3DScene->Add_Render_Object(s_model);
			}
		}
		s_filming = FALSE;
		if (TheTacticalView)
			TheTacticalView->lockUserControlUntilFrame(TheGameLogic->getFrame() + 3600 * LOGICFRAMES_PER_SECOND);
	}

	Real smoother( Real v ) { v = min(1.0f, max(0.0f, v)); return v * v * v * (v * (6.0f * v - 15.0f) + 10.0f); }

	/// The view of the player goes to the headquarters: the same direction, the same slope, no cut. On the way it comes to the height from which the
	/// building fills a good part of the picture; there it still comes nearer, very slowly
	void film( Real t, const Place& p )
	{
		const Real HEIGHT = 330.0f, NEARER = 0.10f;
		const Vector3 house = p.at.Get_Translation() + Vector3(0.0f, 0.0f, p.high * 0.35f);
		if (!s_filming)
		{
			s_filming = TRUE;
			s_was = TheTacticalView->getPosition();
			W3DView_uaNow(&s_eye, &s_at);
			Vector3 back = s_eye - s_at;
			back.Z = 0.0f;
			const Real length = back.Length();
			s_from = length > 1.0f ? back / length : Vector3(0.0f, -1.0f, 0.0f);
			if (UASelfTest_on())
				fprintf(stderr, "[SELFTEST] FILM eye %.0f %.0f %.0f at %.0f %.0f %.0f high %.0f wide %.0f\n", s_eye.X, s_eye.Y, s_eye.Z, s_at.X, s_at.Y, s_at.Z, p.high, p.wide);
		}
		const Real way = smoother(t / ARRIVES), nearer = 1.0f - NEARER * smoother((t - 0.7f * ARRIVES) / 6.0f);
		const Vector3 look = s_eye - s_at;
		const Vector3 there = look * (HEIGHT / max(50.0f, look.Z)) * nearer;
		const Vector3 at = s_at + (house - s_at) * way;
		// from far away it rises on its way, so the land does not rush past
		const Vector3 far_(house.X - s_at.X, house.Y - s_at.Y, 0.0f);
		const Real rise = 1.0f + min(0.55f, far_.Length() / 7000.0f) * sinf(way * PI) * sinf(way * PI);
		W3DView_uaFilm(TRUE, at + (look + (there - look) * way) * rise, at);
		// for what is drawn round the view
		const Coord3D ground = { at.X, at.Y, 0.0f };
		TheTacticalView->lookAt(&ground);
	}
}

void uaMoveFall()
{
	if (!TheGameLogic || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() || !UAHud_on())
	{
		if (s_runs)
			forget();
		return;
	}
	look();
	Real t = 0.0f;
	Int loser = 0;
	if (!UAMoment_falls(&t, &loser))
	{
		if (s_runs)
		{
			forget();
			if (TheTacticalView)
				TheTacticalView->lockUserControlUntilFrame(0);
		}
		return;
	}
	const Place& p = s_place[loser == 2 ? 1 : 0];
	if (!p.known)
		return;
	if (!s_runs)
		begin(p);
	else if (TheGameLogic->getFrame() % 8 == 0)		// the match goes on drawing its fog
	{
		const Coord3D at = { p.at.Get_X_Translation(), p.at.Get_Y_Translation(), p.at.Get_Z_Translation() };
		lift(at);
	}
	if (TheTacticalView)
		film(UAMoment_flown(), p);
	if (UAMoment_stands())
		return;

	const Vector3 base = p.at.Get_Translation();
	const Vector3 towards = s_from * p.wide;
	for (; s_next < (Int)ARRAY_SIZE(BLOWS) && t >= BLOWS[s_next].second; ++s_next)
	{
		const Blow& b = BLOWS[s_next];
		if (t > b.second + 0.8f && s_next != GREAT)
			continue;			// the player has skipped it
		Coord3D at;
		// before the building, seen from the camera: a ball of fire that stands in a wall is cut off by it
		const Real before = b.z > 0.0f ? 0.35f : 0.95f;
		at.set(base.X + b.x * p.wide + before * towards.X, base.Y + b.y * p.wide + before * towards.Y, 0.0f);
		at.z = b.z > 0.0f ? base.Z + b.z * p.high : TheTerrainLogic->getGroundHeight(at.x, at.y) + 2.0f;
		if (TheFXListStore)
		{
			FXList::s_uaSeen = TRUE;
			FXList::doFXPos(TheFXListStore->findFXList(b.effect), &at);
			FXList::s_uaSeen = FALSE;
		}
		if (b.radius > 0.0f)
			uaEarthFlies(at, b.radius, b.kind);
		if (TheTacticalView && b.radius > 0.0f)
			TheTacticalView->shake(&at, s_next == GREAT ? View::SHAKE_STRONG : View::SHAKE_NORMAL);
		if (s_next == GREAT)
		{
			// the ruin goes on burning for as long as somebody looks
			static const struct { Real x, y, z, size; } FIRES[] = { { 0.11f, 0.42f, 0.30f, 2.8f }, { 0.45f, -0.55f, 0.04f, 1.8f }, { -0.35f, 0.62f, 0.04f, 1.9f }, { 0.15f, -0.05f, 0.22f, 2.6f } };
			for (Int n = 0; n < (Int)ARRAY_SIZE(FIRES); ++n)
			{
				Coord3D fire;
				fire.set(base.X + FIRES[n].x * p.wide, base.Y + FIRES[n].y * p.wide, base.Z + FIRES[n].z * p.high);
				uaPlumeAt(n, fire, FIRES[n].size, 90.0f);
			}
		}
	}

	// what was stored in it goes on going off, now here and now there, for as long as somebody looks
	const Int late = t < LIES + 1.4f ? 0 : 1 + (Int)((t - LIES - 1.4f) / 1.9f);
	if (late > s_late)
	{
		s_late = late;
		static const struct { Real x, y; } PLACES[] = { { -0.2f, 0.7f }, { 0.1f, -0.8f }, { 0.0f, 0.15f }, { 0.2f, 1.1f }, { -0.1f, -0.35f } };
		Coord3D at;
		at.set(base.X + PLACES[late % 5].x * p.wide + 0.7f * towards.X, base.Y + PLACES[late % 5].y * p.wide + 0.7f * towards.Y, base.Z + 0.08f * p.high);
		if (TheFXListStore)
		{
			FXList::s_uaSeen = TRUE;
			FXList::doFXPos(TheFXListStore->findFXList(late % 3 == 1 ? "FX_StructureSmallDeath" : "FX_StructureTinyDeath"), &at);
			FXList::s_uaSeen = FALSE;
		}
	}

	if (!s_model)
		return;
	// it trembles a little, leans to one side and goes down; it neither starts nor stops with a jerk
	const Real way = smoother((t - BREAKS) / (LIES - BREAKS));
	const Real sunk = way * RUIN, tremble = 0.35f * smoother((t - 1.8f) / 0.5f) * (1.0f - smoother((t - 3.2f) / 0.8f));
	Matrix3D m(p.at);
	m.Set_Translation(Vector3(base.X + tremble * sinf(t * 61.0f), base.Y + tremble * sinf(t * 53.0f + 1.0f), base.Z - sunk * p.high * 1.05f));
	m.Rotate_X(0.07f * way * way);
	m.Rotate_Y(-0.045f * way);
	s_model->Set_Transform(m);
}
