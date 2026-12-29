// UA build: the game tests itself. With UA_SELFTEST=<file> it starts without showing a window, plays our map with bots
// and carries out the lines of the file: look at places, switch night and rain, press things, save pictures, quit.
// Used by tools/gfx/selftest.sh on the developer's Mac before a new build goes out. Without the variable nothing here runs.

#include "Precompiled/PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/ActionManager.h"
#include "WWLib/UAUsed.h"
#include "Common/OptionPreferences.h"
#include "Common/FramePacer.h"
#include "Common/GameEngine.h"
#include "Common/NameKeyGenerator.h"
#include "Common/GameState.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/RandomValue.h"
#ifndef _WIN32
#include <dlfcn.h>
#endif
#include <deque>
#include "GameClient/UABlood.h"
#include "GameClient/FXList.h"
#include "GameClient/UADigAim.h"
#include "GameClient/UATacticsAim.h"
#include "GameLogic/UAHide.h"
#include "GameLogic/UASight.h"
#include "GameLogic/UAAmbush.h"
#include "GameLogic/UABreak.h"
#include "GameLogic/UALaneCover.h"
#include "GameLogic/UATactics.h"
#include "GameClient/UALobby.h"
#include "GameClient/UAMoney.h"
#include "GameClient/UABoard.h"
#include "GameClient/UATablet.h"
#include "GameNetwork/UADirect.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/UASandboxBar.h"
#include "GameClient/UAReplayBar.h"
#include "GameClient/UABars.h"
#include "GameClient/UASettings.h"
#include "GameClient/FXList.h"
#include "GameClient/UAShots.h"
#include "GameLogic/UABump.h"
#include "GameLogic/UADroneShot.h"
#include "GameLogic/UARide.h"
#include "GameLogic/Weapon.h"
#include "GameClient/Gadget.h"
#include "GameClient/UAAnnounce.h"
#include "GameClient/UAPlaces.h"
#include "GameClient/UADroneMotion.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/UAFeed.h"
#include "GameClient/ControlBar.h"
#include "Common/ProductionPrerequisite.h"
#include "GameClient/GameText.h"
#include "GameClient/Display.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GameClient.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Shell.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/UACamera.h"
#include "GameClient/UAArmory.h"
#include "GameClient/UAGuide.h"
#include "GameClient/UASkin.h"
#include "GameClient/UAHud.h"
#include "GameLogic/UAPontoon.h"
#include "GameLogic/TerrainLogic.h"
#include "GameClient/UASignal.h"
#include "GameClient/UATalk.h"
#include "GameClient/UAWatch.h"
#include "GameClient/UASelfTest.h"
#include "Common/UACard.h"
#include "WW3D2/dx8renderer.h"
#include "WW3D2/UALess.h"
#include "WW3D2/sortingrenderer.h"
#include "W3DDevice/GameClient/UAMemoryList.h"
#include "W3DDevice/GameClient/UARings.h"
#include "W3DDevice/GameClient/W3DPostProcess.h"
#include "GameClient/UAMusic.h"
#include "GameClient/UAWeather.h"
#include "GameClient/UAFront.h"
#include "GameClient/UAMoment.h"
#include "GameClient/UAMenu.h"
#include "GameClient/View.h"
#include "Common/PlayerTemplate.h"
#include "Common/ThingTemplate.h"
#include "GameNetwork/UAPause.h"
#include "GameNetwork/UAReturn.h"
#include "GameNetwork/UAFind.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameLogic/UACrew.h"
#include "GameLogic/UABlast.h"
#include "GameLogic/UACover.h"
#include "GameLogic/UARescue.h"
#include "GameLogic/UATourniquet.h"
#include "GameLogic/UADig.h"
#include "GameLogic/UASpecOps.h"
#include "GameLogic/UABridgeHoles.h"
#include "GameLogic/UAGunField.h"
#include "GameLogic/UATraffic.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/UACoalition.h"
#include "GameLogic/UAMud.h"
#include "GameLogic/UAJump.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/SupplyWarehouseDockUpdate.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/DockUpdate.h"
#include "GameLogic/Module/SupplyTruckAIUpdate.h"
#include "GameLogic/Object.h"
#include "Common/ThingFactory.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPlayer.h"
#include "GameLogic/UAOtaman.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Weapon.h"
#include "Common/SpecialPower.h"
#include "Common/Upgrade.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/UACage.h"
#include "GameLogic/UAEscort.h"
#include "GameLogic/UAJammer.h"
#include "GameLogic/UASalvo.h"
#include "GameLogic/UAOrders.h"
#include "GameLogic/UAShop.h"
#include "GameClient/UACounter.h"
#include "GameClient/UAEffects.h"
#include "GameClient/UATip.h"
#include "GameLogic/UAGun.h"
#include "GameLogic/UACards.h"
#include "GameLogic/UALevels.h"
#include "GameLogic/UAStrong.h"
#include "GameLogic/UAAirfield.h"
#include "GameLogic/UABlackout.h"
#include "GameLogic/UASuperReset.h"
#include "GameClient/TerrainVisual.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "WW3D2/rendobj.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include <chrono>
#include <thread>
#ifdef __APPLE__
#include <mach/mach.h>
#endif

extern void reallyDoStart();
Bool UASelfTest_hudHidden = FALSE;
extern Real g_uaAbove[4];		// W3DView.cpp
Int UASelfTest_sameStates = 0;
extern SDL_Window *TheSDL3Window;

extern Bool g_uaUnderLamp;
void uaEarthFlies( const Coord3D &pos, Real radius, Int kind );	// W3DDisplay.cpp
/// The clock of clouds, rain and grass during a film: the preloaded library of tools/film holds it, a picture takes seconds to draw
static void uaFilmClock( int on, double ms )
{
	typedef void (*Clock)( int, double );
#ifdef _WIN32
	static const Clock s_clock = nullptr;		// films are made on Linux
#else
	static const Clock s_clock = (Clock)dlsym(RTLD_DEFAULT, "ua_film_clock");
#endif
	if (s_clock)
		s_clock(on, ms);
}

namespace
{
	std::vector<std::string> s_lines;
	size_t s_next = 0;
	Int s_wait = 0, s_drawn = 0;
	UnsignedInt s_until = 0, s_speedFrame = 0;
	Bool s_replayWait = FALSE;
	Bool s_returning = FALSE;			// "returned"
	UnsignedInt s_restUntil = 0;		// "seconds"
	UnsignedInt s_rare = 0;		// "rare": while "until" waits, only one frame of so many is drawn (a computer without a graphics card draws two in a second)
	Int s_busy = 0, s_hang = 0, s_hangEvery = 1000;		// ms, "busy"
	Uint64 s_speedFrom = 0;
	Bool s_read = FALSE, s_starting = FALSE;
	std::string s_window;
	Int s_patience = 0, s_shots = 0, s_clip = 0, s_filmed = 0;
	std::deque<std::pair<Int, std::string> > s_during;
	Real s_glide[6] = {};				// "glide": x y zoom of the camera, and their step for each picture of a clip
	Real s_follow = 0.0f;
	struct FilmKey { Real at, v[6]; };		///< picture; angle, pitch, field of view, x, y, zoom
	std::vector<FilmKey> s_keys;
	std::string s_track;									///< the keys count from this machine or man
	Coord3D s_tracked = { 0.0f, 0.0f, 0.0f }, s_trackPace = { 0.0f, 0.0f, 0.0f };
	Bool s_trackFresh = TRUE;

	/// The camera of a film on a soft line through its keys: at rest at the first and the last one, no corner between them
	void filmCamera( Real picture, Real passed )
	{
		if (s_keys.empty())
			return;
		size_t i = 0;
		while (i + 2 < s_keys.size() && picture >= s_keys[i + 1].at)
			++i;
		Real v[6];
		if (s_keys.size() == 1)
			for (Int k = 0; k < 6; ++k)
				v[k] = s_keys[0].v[k];
		else
		{
			const FilmKey &a = s_keys[i], &b = s_keys[i + 1];
			const Real gap = b.at - a.at, t = max(0.0f, min(1.0f, (picture - a.at) / gap)), t2 = t * t, t3 = t2 * t;
			for (Int k = 0; k < 6; ++k)
			{
				const Real ma = i == 0 ? 0.0f : (b.v[k] - s_keys[i - 1].v[k]) / (b.at - s_keys[i - 1].at) * gap;
				const Real mb = i + 2 >= s_keys.size() ? 0.0f : (s_keys[i + 2].v[k] - a.v[k]) / (s_keys[i + 2].at - a.at) * gap;
				v[k] = (2 * t3 - 3 * t2 + 1) * a.v[k] + (t3 - 2 * t2 + t) * ma + (3 * t2 - 2 * t3) * b.v[k] + (t3 - t2) * mb;
			}
		}
		if (!s_track.empty())
		{
			for (Drawable *d = TheGameClient->firstDrawable(); d; d = d->getNextDrawable())
				if (d->getObject() && !d->getObject()->isEffectivelyDead() && strncmp(d->getTemplate()->getName().str(), s_track.c_str(), s_track.size()) == 0)
				{
					// a spring without a swing, 0.35 s: the ruts shake the tank, not the camera
					const Coord3D to = *d->getPosition();
					if (s_trackFresh)
					{
						s_tracked = to;
						s_trackPace.zero();
						s_trackFresh = FALSE;
					}
					const Real w = 1.0f / 0.35f;
					s_trackPace.x += ((to.x - s_tracked.x) * w * w - 2.0f * w * s_trackPace.x) * passed;
					s_trackPace.y += ((to.y - s_tracked.y) * w * w - 2.0f * w * s_trackPace.y) * passed;
					break;
				}
			s_tracked.x += s_trackPace.x * passed;
			s_tracked.y += s_trackPace.y * passed;
			v[3] += s_tracked.x;
			v[4] += s_tracked.y;
		}
		TheTacticalView->setAngle(v[0] * PI / 180.0f);
		TheTacticalView->setPitch(v[1] * PI / 180.0f);
		TheTacticalView->setFieldOfView(v[2] * PI / 180.0f);
		Coord3D at;
		at.set(v[3], v[4], 0.0f);
		TheTacticalView->lookAt(&at);
		TheTacticalView->setZoom(v[5]);
	}
	Real s_beside = 0.0f;					// "beside": zoom of a camera that goes along with my infantry in the clips
	Coord3D s_middle = { 0.0f, 0.0f, 0.0f };
	Bool s_join = FALSE, s_outOfStep = FALSE;
	struct Birth { const ThingTemplate *what; Player *owner; Real x, y; UnsignedInt frame; };
	struct Held { ObjectID id; Real last, lost; };
	std::vector<Held> s_held;					///< of "hold"
	struct Burst { const WeaponTemplate *weapon; Real x, y; UnsignedInt frame; };
	std::vector<Burst> s_bursts;	// "burst", when its frame has come
	struct Capture { Int slot; std::string who, name; UnsignedInt frame; };
	std::vector<Capture> s_captures;	// "capture 0 ...", when its frame has come
	UnsignedInt s_lastUntil = 0;
	std::vector<Birth> s_born;	// "spawn" and "foe", for the next frame of the match
	std::vector<std::pair<UnsignedInt, std::string> > s_falls;	// "fall": frame and name of what the map calls so
	Int s_find = -1;							// the state of the search to wait for
	Int s_people = 0;
	UnsignedInt s_stateAt = 0;

	// "steady": how evenly things go from picture to picture. 0 = like on rails, about 1.5 = thirty jumps a second on a screen of 120
	Bool s_steady = FALSE;
	struct Went { Vector3 at, step; Real angle = 0.0f, turned = 0.0f; Int seen = 0; };
	struct Evenness { double way = 0.0, change = 0.0; Real worst = 0.0f; UnsignedInt when = 0; std::string who; };
	std::map<std::pair<UnsignedInt, Int>, Went> s_went;
	std::map<std::string, Evenness> s_even;

	void steadyAdd( const char *what, Real way, Real change, const Object *o )
	{
		Evenness &e = s_even[what];
		e.way += way;
		e.change += change;
		if (change > e.worst)
		{
			e.worst = change;
			e.when = TheGameLogic->getFrame();
			e.who = o->getTemplate()->getName().str();
		}
	}

	void steadyTurn( Went &w, Real angle, const char *what, const Object *o, Real most )
	{
		const Real turned = stdAngleDiff(angle, w.angle);
		if (w.seen > 1 && fabsf(turned) < most && fabsf(turned) + fabsf(w.turned) > 0.00002f)
			steadyAdd(what, fabsf(turned), fabsf(turned - w.turned), o);
		w.angle = angle;
		w.turned = w.seen ? turned : 0.0f;
	}

	void steadyLook()
	{
		std::map<std::pair<UnsignedInt, Int>, Went> now;
		// the clock itself: when it is uneven, everything is
		static double s_clock = 0.0, s_clockStep = 0.0;
		const double clock = (double)TheGameLogic->getFrame() + TheFramePacer->getLogicFramePhase(), clockStep = clock - s_clock;
		if (!s_went.empty() && clockStep < 3.0 && s_clockStep < 3.0)
		{
			Evenness &e = s_even["clock"];
			e.way += fabs(clockStep);
			e.change += fabs(clockStep - s_clockStep);
		}
		s_clock = clock;
		s_clockStep = clockStep;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			Drawable *d = o->getDrawable();
			if (!d || o->isKindOf(KINDOF_IMMOBILE) || o->isKindOf(KINDOF_STRUCTURE) || d->isDrawableEffectivelyHidden() || d->getFullyObscuredByShroud())
				continue;
			ICoord2D on;
			if (TheTacticalView->worldToScreenTriReturn(o->getPosition(), &on) != View::WTS_INSIDE_FRUSTUM)		// what is not drawn stands where the match has it
				continue;
			W3DModelDraw *model = nullptr;
			for (DrawModule **m = d->getDrawModules(); *m && !model; ++m)
				model = dynamic_cast<W3DModelDraw *>(*m);
			RenderObjClass *r = model ? model->getRenderObject() : nullptr;
			if (!r)
				continue;
			const Matrix3D at = r->Get_Transform();
			const auto step = [&]( Int kind ) -> Went & { const auto key = std::make_pair((UnsignedInt)d->getID(), kind); const auto was = s_went.find(key); Went &w = now[key]; if (was != s_went.end()) w = was->second; return w; };
			const char *kind = o->isKindOf(KINDOF_PROJECTILE) ? "shells and rockets" : o->isKindOf(KINDOF_AIRCRAFT) ? "aircraft" : o->isKindOf(KINDOF_INFANTRY) ? "men" : o->isKindOf(KINDOF_VEHICLE) ? "machines" : "other";
			Went &w = step(0);
			const Vector3 went = at.Get_Translation() - w.at;
			if (w.seen > 1 && went.Length() < 60.0f && went.Length() + w.step.Length() > 0.0005f)
				steadyAdd(kind, went.Length(), (went - w.step).Length(), o);
			w.at = at.Get_Translation();
			w.step = w.seen ? went : Vector3(0, 0, 0);
			if (o->isKindOf(KINDOF_VEHICLE) && !o->isKindOf(KINDOF_AIRCRAFT))
				steadyTurn(w, at.Get_Z_Rotation(), "heading of machines", o, 0.5f);
			++w.seen;
			Matrix3D back;
			at.Get_Orthogonal_Inverse(back);
			const auto local = [&]( Int bone ) { Matrix3D m; Matrix3D::Multiply(back, r->Get_Bone_Transform(bone), &m); return m; };
			const Int turret = r->Get_Bone_Index("TURRET") ? r->Get_Bone_Index("TURRET") : r->Get_Bone_Index("TURRET01"), wheel = r->Get_Bone_Index("TIRE01");
			if (turret && o->isKindOf(KINDOF_VEHICLE))
			{
				Went &t = step(1);
				steadyTurn(t, local(turret).Get_Z_Rotation(), "turrets", o, 0.5f);
				++t.seen;
			}
			if (wheel)
			{
				Went &t = step(2);
				const Vector3 x = local(wheel).Get_X_Vector();
				steadyTurn(t, atan2f(x.Z, x.X), "wheels", o, 0.5f);
				++t.seen;
			}
		}
		s_went.swap(now);
	}

	// "wheels": how high the axles are above the ground as it is drawn, in every picture
	Bool s_wheels = FALSE;
	struct Axles { double sum = 0.0; Int count = 0, deep = 0; Real low = 1e6f, high = -1e6f; UnsignedInt when = 0; };
	std::map<std::string, Axles> s_axles;

	void wheelsLook()
	{
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			Drawable *d = o->getDrawable();
			ICoord2D on;
			if (!d || !o->isKindOf(KINDOF_VEHICLE) || o->isKindOf(KINDOF_AIRCRAFT) || o->isEffectivelyDead() || o->getLayer() != LAYER_GROUND || o->isSignificantlyAboveTerrain()
				|| TheTacticalView->worldToScreenTriReturn(o->getPosition(), &on) != View::WTS_INSIDE_FRUSTUM)
				continue;
			W3DModelDraw *model = nullptr;
			for (DrawModule **m = d->getDrawModules(); *m && !model; ++m)
				model = dynamic_cast<W3DModelDraw *>(*m);
			RenderObjClass *r = model ? model->getRenderObject() : nullptr;
			for (Int i = 1; r && i <= 8; ++i)
			{
				const Int bone = r->Get_Bone_Index((std::string("TIRE0") + char('0' + i)).c_str());
				if (!bone)
					continue;
				const Vector3 p = r->Get_Bone_Transform(bone).Get_Translation();
				const Real up = p.Z - TheTerrainLogic->getGroundHeight(p.X, p.Y) - UABump_height(p.X, p.Y);
				Axles &a = s_axles[o->getTemplate()->getName().str()];
				a.sum += up;
				++a.count;
				a.deep += up < 1.0f;
				a.high = max(a.high, up);
				if (up < a.low)
				{
					a.low = up;
					a.when = TheGameLogic->getFrame();
				}
			}
		}
	}

	// the match that is being set up: over the network or against bots only
	GameInfo *lobby()
	{
		return TheLAN && TheLAN->GetMyGame() ? (GameInfo *)TheLAN->GetMyGame() : (GameInfo *)TheSkirmishGameInfo;
	}

	/// also when the name stands for several variants, of which each thing is one: Ukraine_T64, Russia_Soldier
	Bool isThing( const Object *o, const std::string& name )
	{
		const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(name.c_str()), FALSE);
		return t && o->getTemplate()->isEquivalentTo(t);
	}

	void lobbyChanged()
	{
		if (!TheLAN || !TheLAN->GetMyGame())
			return;
		TheLAN->RequestGameOptions(GenerateGameOptionsString(), true);
		lanUpdateSlotList();
	}

	Int objects()
	{
		Int n = 0;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			++n;
		return n;
	}

	// "heat": where the ground units of a match spend their time, squares of 100 units, one look every two seconds
	enum { HEAT_SIDE = 46, HEAT_KINDS = 3 };
	Int s_heat[HEAT_KINDS][HEAT_SIDE][HEAT_SIDE];		// armies of the players, waves, armies in a fight
	Bool s_heatOn = FALSE;
	UnsignedInt s_heatAt = 0, s_heatLooks = 0;

	void watchHeat()
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (!s_heatOn || !TheGameLogic->isInGame() || frame / 60 == s_heatAt)
			return;
		s_heatAt = frame / 60;
		++s_heatLooks;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if ((!o->isKindOf(KINDOF_INFANTRY) && !o->isKindOf(KINDOF_VEHICLE)) || o->isKindOf(KINDOF_AIRCRAFT) || o->isEffectivelyDead() || o->isContained())
				continue;
			const Player *p = o->getControllingPlayer();
			const Int x = (Int)(o->getPosition()->x / 100.0f), y = (Int)(o->getPosition()->y / 100.0f);
			if (!p || p == ThePlayerList->getNeutralPlayer() || UAHud_sideOfObject(o) == 0 || x < 0 || y < 0 || x >= HEAT_SIDE || y >= HEAT_SIDE)
				continue;
			const Bool army = p->getPlayerTemplate() && p->getPlayerTemplate()->isPlayableSide();
			++s_heat[army ? 0 : 1][y][x];
			const AIUpdateInterface *ai = o->getAIUpdateInterface();
			if (army && ai && ai->getCurrentVictim())
				++s_heat[2][y][x];
		}
	}

	void printHeat()
	{
		static const char *const kinds[HEAT_KINDS] = { "army", "waves", "fight" };
		fprintf(stderr, "[SELFTEST] HEAT %u looks until frame %u\n", s_heatLooks, TheGameLogic->getFrame());
		for (Int k = 0; k < HEAT_KINDS; ++k)
			for (Int y = 0; y < HEAT_SIDE; ++y)
			{
				std::string row;
				for (Int x = 0; x < HEAT_SIDE; ++x)
					row += " " + std::to_string(s_heat[k][y][x]);
				fprintf(stderr, "[SELFTEST] HEAT %s %d:%s\n", kinds[k], y, row.c_str());
			}
	}

	// a match over the network: both copies print the same lines as long as they play the same match
	void watchNetwork()
	{
		if ((!TheNetwork && !UAReturn_follows()) || !TheGameLogic->isInGame())
			return;
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (frame % 600 == 0 && frame != s_stateAt)
		{
			s_stateAt = frame;
			fprintf(stderr, "[SELFTEST] NET frame %u: %d things, random %08X, states compared and equal %d\n", frame, objects(),
				GetGameLogicRandomSeedCRC(), UASelfTest_sameStates);
		}
		if (TheNetwork && TheNetwork->sawCRCMismatch() && !s_outOfStep)
		{
			s_outOfStep = TRUE;
			fprintf(stderr, "[SELFTEST] NET OUT OF STEP at frame %u\n", frame);
		}
	}

	// "ride": how the machines of a kind drive, a line for every frame of the logic
	std::string s_ride;
	Int s_rideLeft = 0;
	UnsignedInt s_rideAt = 0;

	void watchRide()
	{
		const UnsignedInt frame = TheGameLogic->getFrame();
		if (s_rideLeft <= 0 || frame == s_rideAt)
			return;
		s_rideAt = frame;
		--s_rideLeft;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getTemplate()->getName() == s_ride.c_str() && o->getDrawable() && o->getPhysics())
			{
				Real pitch = 0.0f, roll = 0.0f;
				o->getDrawable()->uaLean(&pitch, &roll);
				fprintf(stderr, "[SELFTEST] RIDE %u %u at %.2f %.2f %.2f turned %.2f speed %.2f pitch %.2f roll %.2f weight %d crater %.2f\n", frame, o->getID(), o->getPosition()->x, o->getPosition()->y, o->getPosition()->z,
					o->getOrientation() * 180.0f / PI, o->getPhysics()->getForwardSpeed2D() * LOGICFRAMES_PER_SECOND, pitch * 180.0f / PI, roll * 180.0f / PI, (Int)UARide_on(o), UABump_height(o->getPosition()->x, o->getPosition()->y));
			}
	}

	// "pan": one line for each drawn frame, printed as a summary
	struct PanFrame { Real ms, way, ground, zoom; };
	std::vector<PanFrame> s_pan;
	Coord3D s_panFrom = { 0.0f, 0.0f, 0.0f };
	Int s_panKey = 0, s_panHold = 0, s_panLeft = 0;

	void panKey( Bool down )
	{
		GameMessage *m = TheMessageStream->appendMessage(down ? GameMessage::MSG_RAW_KEY_DOWN : GameMessage::MSG_RAW_KEY_UP);
		m->appendIntegerArgument(s_panKey);
		m->appendIntegerArgument(down ? KEY_STATE_DOWN : KEY_STATE_UP);
	}

	void panStep()
	{
		const Coord3D at = TheTacticalView->getPosition();
		const Real dx = at.x - s_panFrom.x, dy = at.y - s_panFrom.y;
		s_pan.push_back({ TheFramePacer->getUpdateTime() * 1000.0f, sqrtf(dx * dx + dy * dy), at.z, TheTacticalView->getZoom() });
		s_panFrom = at;
		if (--s_panLeft == s_panHold && s_panKey)
			panKey(FALSE);
		if (s_panLeft > 0)
			return;
		// Uneven: how much the way changes from one frame to the next, in % of the whole way. A soft start and stop alone
		// give a few %; 0 is a perfectly even slide.
		Real way = 0.0f, change = 0.0f, worst = 0.0f, ms = 0.0f, msWorst = 0.0f, zoomWorst = 0.0f, groundWorst = 0.0f;
		for (size_t i = 0; i < s_pan.size(); ++i)
		{
			way += s_pan[i].way;
			ms += s_pan[i].ms;
			msWorst = max(msWorst, s_pan[i].ms);
			if (!i)
				continue;
			const Real d = fabsf(s_pan[i].way - s_pan[i - 1].way);
			change += d;
			worst = max(worst, d);
			zoomWorst = max(zoomWorst, (Real)fabsf(s_pan[i].zoom - s_pan[i - 1].zoom));
			groundWorst = max(groundWorst, (Real)fabsf(s_pan[i].ground - s_pan[i - 1].ground));
		}
		fprintf(stderr, "[SELFTEST] PAN smooth %d: %d frames, way %.0f, uneven %.1f%%, worst change of a step %.2f, ms %.2f worst %.2f, "
			"worst step of ground %.3f, of zoom %.5f\n", UACamera::s_on ? 1 : 0, (Int)s_pan.size(), way, way > 0.0f ? 100.0f * change / way : 0.0f,
			worst, ms / s_pan.size(), msWorst, groundWorst, zoomWorst);
		s_pan.clear();
	}

	void mouse( Real x, Real y, Uint32 type, Uint8 button = SDL_BUTTON_LEFT, Uint8 clicks = 1 )
	{
		int w = 0, h = 0;
		SDL_GetWindowSize(TheSDL3Window, &w, &h);
		SDL_Event e;
		SDL_zero(e);
		e.type = type;
		if (type == SDL_EVENT_MOUSE_MOTION)
		{
			e.motion.windowID = SDL_GetWindowID(TheSDL3Window);
			e.motion.x = x * w;
			e.motion.y = y * h;
		}
		else
		{
			e.button.windowID = SDL_GetWindowID(TheSDL3Window);
			e.button.button = button;
			e.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
			e.button.clicks = clicks;
			e.button.x = x * w;
			e.button.y = y * h;
		}
		SDL_PushEvent(&e);
	}
}

void UAAudit_start( Bool press );		// UAAudit.cpp
void UAAudit_logic();

Bool UASelfTest_on()
{
	static const char *s_file = getenv("UA_SELFTEST");
	return s_file && *s_file;
}

/// his nearest soldier of this type (anybody: of anyone of his side) captures the building, "*": it is his at once
static void capture( Player *me, const std::string& who, const std::string& name, Bool anybody )
{
	Object *building = nullptr, *man = nullptr;
	for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		if (name[0] == '@' ? !building && o->getTemplate()->getName() == name.c_str() + 1 : o->getName() == name.c_str())
			building = o;
	Real most = 0.0f;
	for (Object *o = TheGameLogic->getFirstObject(); o && building; o = o->getNextObject())
	{
		const Bool his = anybody ? UAHud_side(o->getControllingPlayer()) == UAHud_side(me) : o->getControllingPlayer() == me;
		if (!his || o->isEffectivelyDead() || o->getTemplate()->getName() != who.c_str())
			continue;
		const Coord3D& a = *o->getPosition(), & b = *building->getPosition();
		const Real d = (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y);
		if (!man || d < most)
		{
			man = o;
			most = d;
		}
	}
	const char *result = building ? "no such soldier" : "no such building";
	if (building && who == "*")
	{
		building->setTeam(me->getDefaultTeam());
		result = "his at once";
	}
	else if (man)
	{
		if (const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade("Upgrade_InfantryCaptureBuilding"))
			man->giveUpgrade(u);
		SpecialPowerModuleInterface *power = man->findSpecialPowerModuleInterface(SPECIAL_INFANTRY_CAPTURE_BUILDING);
		result = !power ? "he cannot capture" : TheActionManager->canCaptureBuilding(man, building, CMD_FROM_SCRIPT) ? "on his way" : "refused";
		if (power)
			power->doSpecialPowerAtObject(building, COMMAND_FIRED_BY_SCRIPT);
	}
	fprintf(stderr, "[SELFTEST] capture %s %s: %s\n", who.c_str(), name.c_str(), result);
}

// Models look up their guns and seats only inside the update of the match. A thing made outside of it, by the drawn frame,
// shows its muzzle flash all the time and has its gunner in the wrong place.
/// "busy": the time that a slower computer needs for a picture
void UASelfTest_busy()
{
	if (s_busy <= 0 && s_hang <= 0)
		return;
	static UnsignedInt s_hung = 0;
	const Bool hangs = s_hang > 0 && timeGetTime() - s_hung > (UnsignedInt)s_hangEvery;
	if (hangs)
		s_hung = timeGetTime();
	std::this_thread::sleep_for(std::chrono::milliseconds(hangs ? s_hang : s_busy));
}

void UASelfTest_logic()
{
	if (UASelfTest_on())
		watchNetwork();		// here, not in the drawn frame: a slow computer does several steps for one picture
	UAAudit_logic();
	// UA_HEAT=<frames>: the count of "heat" in a match without a picture (-headless), printed every so many frames
	static const Int s_heatEvery = getenv("UA_HEAT") ? atoi(getenv("UA_HEAT")) : 0;
	if (s_heatEvery > 0 && TheGameLogic->isInGame())
	{
		s_heatOn = TRUE;
		watchHeat();
		if (TheGameLogic->getFrame() > 0 && TheGameLogic->getFrame() % s_heatEvery == 0)
			printHeat();
	}
	for (Held &h : s_held)
		if (const Object *o = TheGameLogic->findObjectByID(h.id))
		{
			const Real now = o->getBodyModule()->getHealth();
			h.lost += max(0.0f, h.last - now);
			h.last = now;
		}
	std::vector<Birth> later;
	for (const Birth &b : s_born)
	{
		if (TheGameLogic->getFrame() < b.frame)
		{
			later.push_back(b);
			continue;
		}
		Coord3D at;
		at.set(b.x, b.y, TheTerrainLogic->getGroundHeight(b.x, b.y));
		if (Object *o = TheThingFactory->newObject(b.what, b.owner->getDefaultTeam()))
		{
			// on a bridge, not in the river below it
			at.z += 100.0f;
			const PathfindLayerEnum layer = TheTerrainLogic->getHighestLayerForDestination(&at);
			at.z = TheTerrainLogic->getLayerHeight(b.x, b.y, layer);
			o->setLayer(layer);
			o->setPosition(&at);
			// a building as after a worker: else a supply centre is unknown to the trucks and nobody unloads there
			if (o->isKindOf(KINDOF_STRUCTURE))
				for (BehaviorModule **m = o->getBehaviorModules(); *m; ++m)
					if (CreateModuleInterface *create = (*m)->getCreate())
						create->onBuildComplete();
		}
	}
	s_born.swap(later);
	for (size_t k = 0; k < s_captures.size(); )
	{
		const Capture c = s_captures[k];
		if (TheGameLogic->getFrame() < c.frame)
		{
			++k;
			continue;
		}
		AsciiString seat;
		seat.format("player%d", c.slot);
		if (Player *p = ThePlayerList->findPlayerWithNameKey(TheNameKeyGenerator->nameToKey(seat)))
			capture(p, c.who, c.name, FALSE);
		s_captures.erase(s_captures.begin() + k);
	}
	for (size_t k = 0; k < s_falls.size(); )
	{
		if (TheGameLogic->getFrame() < s_falls[k].first)
		{
			++k;
			continue;
		}
		if (Object *o = TheScriptEngine->getUnitNamed(AsciiString(s_falls[k].second.c_str())))
		{
			if (o->getBodyModule())
				o->getBodyModule()->setIndestructible(FALSE);
			o->kill();
		}
		fprintf(stderr, "[SELFTEST] FALL %s in frame %u\n", s_falls[k].second.c_str(), TheGameLogic->getFrame());
		s_falls.erase(s_falls.begin() + k);
	}
	for (size_t k = 0; k < s_bursts.size(); )
	{
		const Burst b = s_bursts[k];
		if (TheGameLogic->getFrame() < b.frame)
		{
			++k;
			continue;
		}
		s_bursts.erase(s_bursts.begin() + k);
		Object *who = nullptr;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (ThePlayerList->getLocalPlayer()->getRelationship(o->getTeam()) == ENEMIES && !o->isEffectivelyDead() && o->isKindOf(KINDOF_CAN_ATTACK)
				&& (!who || sqr(o->getPosition()->x - b.x) + sqr(o->getPosition()->y - b.y) < sqr(who->getPosition()->x - b.x) + sqr(who->getPosition()->y - b.y)))
				who = o;
		if (!who)
		{
			fprintf(stderr, "[SELFTEST] burst: no enemy\n");
			continue;
		}
		Coord3D at;
		at.set(b.x, b.y, TheTerrainLogic->getGroundHeight(b.x, b.y));
		const Coord3D stood = *who->getPosition();		// within its range
		who->setPosition(&at);
		TheWeaponStore->handleProjectileDetonation(b.weapon, who, &at, WeaponBonusConditionFlags(), TRUE);
		who->setPosition(&stood);
		FXList::doFXPos(b.weapon->getProjectileDetonateFX(LEVEL_REGULAR), &at);
	}
}

/// a picture is drawn, the match has not gone on yet: afterwards every model stands where the match has it
void UASelfTest_drawn()
{
	if (s_steady && TheGameLogic->isInGame())
		steadyLook();
	if (s_wheels && TheGameLogic->isInGame())
		wheelsLook();
}

void UASelfTest_update()
{
	if (!UASelfTest_on() || !TheGameLogic || !TheShell || !TheFramePacer)
		return;
	if (!s_read)
	{
		s_read = TRUE;
		std::ifstream in(getenv("UA_SELFTEST"));
		for (std::string line; std::getline(in, line);)
			if (!line.empty() && line[0] != '#')
				s_lines.push_back(line);
		fprintf(stderr, "[SELFTEST] %d lines\n", (Int)s_lines.size());
	}
	++s_drawn;
	if (s_rare)
	{
		// a match that is over stands still: without a picture its screen of victory would never come
		static UnsignedInt frame = 0;
		static UnsignedInt since = 0;
		const Bool due = frame / s_rare != TheGameLogic->getFrame() / s_rare;		// in a network match a frame may pass between two turns
		if (frame != TheGameLogic->getFrame())
			since = timeGetTime();
		frame = TheGameLogic->getFrame();
		TheGameClient->setDrawingEnabled(timeGetTime() - since > 1500 || s_until <= frame + 1 || due);
	}
	watchRide();
	watchHeat();
	if (s_panLeft > 0)
	{
		panStep();
		return;
	}
	if (s_follow && s_drawn % 3 == 0)
	{
		// the camera glides after the bots
		static Coord3D s_at = { 0.0f, 0.0f, 0.0f };
		Coord3D to;
		if (UAOtaman::camera(&to))
		{
			if (s_at.x == 0.0f)
				s_at = to;
			s_at.x += (to.x - s_at.x) * 0.06f;
			s_at.y += (to.y - s_at.y) * 0.06f;
			TheTacticalView->lookAt(&s_at);
			TheTacticalView->setZoom(s_follow);
		}
	}
	UASelfTest_filming = s_clip > 0;
	if (s_clip > 0)
	{
		const Real part = FramePacer::UA_Step > 0.0f ? FramePacer::UA_Step * 30.0f : 1.0f;		// of a logic frame
		uaFilmClock(1, part * 1000.0 / 30.0);
		if (getenv("UA_FILM"))
			fprintf(stderr, "[SELFTEST] PICTURE %d logic %u clock %u\n", s_shots + 1, TheGameLogic->getFrame(), (unsigned)timeGetTime());
		filmCamera(s_filmed, part / 30.0f);
		if (s_glide[2] > 0.0f)
		{
			for (Int i = 0; i < 3; ++i)
				s_glide[i] += s_glide[i + 3] * part;
			Coord3D at;
			at.set(s_glide[0], s_glide[1], 0.0f);
			TheTacticalView->lookAt(&at);
			TheTacticalView->setZoom(s_glide[2]);
		}
		if (s_beside > 0.0f)
		{
			Coord3D sum = { 0.0f, 0.0f, 0.0f };
			Int many = 0;
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
				if (o->getControllingPlayer() == ThePlayerList->getLocalPlayer() && o->isKindOf(KINDOF_INFANTRY) && !o->isEffectivelyDead() && !o->getContainedBy() &&
					fabs(o->getPosition()->x - s_middle.x) + fabs(o->getPosition()->y - s_middle.y) < 200.0f)
				{
					sum.x += o->getPosition()->x;
					sum.y += o->getPosition()->y;
					++many;
				}
			if (many)
			{
				sum.x /= many;
				sum.y /= many;
				const Real share = 0.12f;
				s_middle.x += (sum.x - s_middle.x) * share;
				s_middle.y += (sum.y - s_middle.y) * share;
				TheTacticalView->lookAt(&s_middle);
				TheTacticalView->setZoom(s_beside);
			}
		}
		UASelfTest_shot = -(++s_shots);
		if (--s_clip == 0)
		{
			W3DShroud::s_uaFogStep = 0.0f;
			FramePacer::UA_Step = 0.0f;
			uaFilmClock(0, 0.0);
			TheFramePacer->enableLogicTimeScale(TRUE);
			s_wait = s_beside > 0.0f ? 0 : 3;		// a film goes on after an order
			s_during.clear();
			return;
		}
		// orders in the middle of a film: a new film would leave out some frames of the match, which looks like a jump
		++s_filmed;
		if (s_during.empty() || s_filmed < s_during.front().first)
			return;
		s_lines.insert(s_lines.begin() + s_next, s_during.front().second);
		s_during.pop_front();
	}
	if (s_wait > 0)
	{
		--s_wait;
		return;
	}
	if (s_starting)
	{
		// the match has really begun
		if (!TheGameLogic->isInGame() || TheGameLogic->isInShellGame() || TheGameLogic->getFrame() < 20 || TheGameLogic->getFrame() > 600)
			return;
		s_starting = FALSE;
	}
	if (s_join || s_people > 0)
	{
		// a match of the other copy in the list; enough people who pressed "ready"
		Bool there = FALSE;
		if (s_join && TheLAN)
		{
			if (LANGameInfo *game = TheLAN->LookupGameByListOffset(0))
			{
				TheLAN->RequestGameJoin(game);
				there = TRUE;
			}
		}
		else if (s_people > 0 && TheLAN && TheLAN->GetMyGame())
		{
			Int ready = 0;
			for (Int i = 0; i < MAX_SLOTS; ++i)
				if (const GameSlot *g = TheLAN->GetMyGame()->getConstSlot(i))
					ready += g->isHuman() && (i == 0 || g->isAccepted()) ? 1 : 0;
			there = ready >= s_people;
		}
		if (!there)
		{
			if (++s_patience < 6000)
				return;
			fprintf(stderr, "[SELFTEST] nobody came\n");
			s_next = s_lines.size();
		}
		s_join = FALSE;
		s_people = 0;
		s_patience = 0;
		s_wait = 30;
		return;
	}
	if (!s_window.empty())
	{
		if (!TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(AsciiString(s_window.c_str()))))
		{
			if (++s_patience < 3000)
				return;
			fprintf(stderr, "[SELFTEST] no window %s\n", s_window.c_str());
			s_next = s_lines.size();
		}
		s_window.clear();
		s_patience = 0;
		s_wait = 30;
		return;
	}
	if (s_find >= 0)
	{
		if (UAFind_state() != s_find && ++s_patience < 3000)
			return;
		fprintf(stderr, "[SELFTEST] FIND state %d, note %d, mode %d, seats %d, bots %d\n", (int)UAFind_state(), (int)UAFind_note(), UAFind_foundMode(), UAFind_seats(), UAFind_foundBots());
		s_find = -1;
		s_patience = 0;
		return;
	}
	if (s_replayWait && UAReplay_jumping())
		return;
	if (s_restUntil != 0 && (Int)(s_restUntil - timeGetTime()) > 0)
		return;
	s_restUntil = 0;
	if (s_returning && !UAReturn_live())
		return;
	s_returning = FALSE;
	s_replayWait = FALSE;
	if (s_until > 0 && TheGameLogic->getFrame() < s_until && !UAMoment_holds())	// a match that is over does not go on to that frame
		return;
	s_until = 0;
	if (s_next >= s_lines.size())
	{
		if (!TheGameEngine->getQuitting())
			fprintf(stderr, "[SELFTEST] done\n");
		TheGameEngine->setQuitting(TRUE);
		return;
	}

	std::istringstream line(s_lines[s_next++]);
	std::string what;
	line >> what;
	fprintf(stderr, "[SELFTEST] frame %u: %s\n", TheGameLogic->getFrame(), s_lines[s_next - 1].c_str());
	Real x = 0.0f, y = 0.0f, z = 0.0f;
	Bool found = TRUE;
	if (what == "wait")					// drawn frames
		line >> s_wait;
	else if (what == "window")			// wait until this window is there
		line >> s_window;
	else if (what == "until")			// frame of the game
	{
		line >> s_until;
		s_lastUntil = s_until;
	}
	else if (what == "rare")			// n: during "until" draw only every n-th frame, 0 = all
	{
		line >> s_rare;
		TheGameClient->setDrawingEnabled(TRUE);
	}
	else if (what == "menu")
	{
		std::string name;
		line >> name;
		TheShell->push(AsciiString(name.c_str()));
	}
	else if (what == "start")
	{
		reallyDoStart();
		s_starting = TRUE;
	}
	else if (what == "host")			// from the lobby of the network game: our own match
	{
		if (TheLAN)
			TheLAN->RequestGameCreate(L"", FALSE);
	}
	else if (what == "join")			// the first match in the list
		s_join = TRUE;
	else if (what == "find")				// wait until the search is in this state (UAFindState), page -1 is open; the rest are clicks
		line >> s_find;
	else if (what == "people")			// how many people must be there and ready
		line >> s_people;
	else if (what == "begun")			// go on when the match runs, after "press" on the start button
		s_starting = TRUE;
	else if (what == "order" || what == "go" || what == "fire")	// "fire" = at the building at x y, whoever owns it. Beginning of a name or *, x y: all of his go there and fight ("go": a plain move), sent like a click, so it works over the network
	{
		std::string name;
		line >> name >> x >> y;
		if (name == "*")
			name.clear();
		GameMessage *group = nullptr;
		Int n = 0;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getControllingPlayer() == ThePlayerList->getLocalPlayer() && !o->isEffectivelyDead() && strncmp(o->getTemplate()->getName().str(), name.c_str(), name.size()) == 0
				&& o->getAIUpdateInterface() && !o->isKindOf(KINDOF_STRUCTURE))
			{
				if (!group)
				{
					group = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
					group->appendBooleanArgument(TRUE);
				}
				group->appendObjectIDArgument(o->getID());
				++n;
			}
		if (group)
		{
			Coord3D at;
			at.set(x, y, TheTerrainLogic->getGroundHeight(x, y));
			const Object *target = nullptr;
			for (Object *o = TheGameLogic->getFirstObject(); o && what == "fire"; o = o->getNextObject())
				if (o->isKindOf(KINDOF_STRUCTURE) && !o->isEffectivelyDead() && fabsf(o->getPosition()->x - x) < 15.0f && fabsf(o->getPosition()->y - y) < 15.0f)
					target = o;
			if (target)
				TheMessageStream->appendMessage(GameMessage::MSG_DO_FORCE_ATTACK_OBJECT)->appendObjectIDArgument(target->getID());
			else
				TheMessageStream->appendMessage(what == "go" ? GameMessage::MSG_DO_MOVETO : GameMessage::MSG_DO_ATTACKMOVETO)->appendLocationArgument(at);
		}
		fprintf(stderr, "[SELFTEST] ORDER to %d of %s\n", n, name.empty() ? "all" : name.c_str());
	}
	else if (what == "save")			// the match goes into a file in the folder of the self-test
	{
		const Int before = objects();
		const UnsignedInt frame = TheGameLogic->getFrame();
		const SaveResult r = TheGameState->saveGame("ua_selftest.sav", L"self-test", SAVE_FILE_TYPE_NORMAL);
		fprintf(stderr, "[SELFTEST] SAVE code %d, frame %u, %d things\n", (Int)r.saveCode, frame, before);
	}
	else if (what == "load")			// and comes back
	{
		AvailableGameInfo info;
		info.filename = "ua_selftest.sav";
		info.next = info.prev = nullptr;
		SaveCode code = SC_INVALID;
		try
		{
			TheGameState->getSaveGameInfoFromFile(info.filename, &info.saveGameInfo);
			code = TheGameState->loadGame(info);
		}
		catch (...)
		{
			fprintf(stderr, "[SELFTEST] LOAD could not read the file\n");
		}
		fprintf(stderr, "[SELFTEST] LOAD code %d, frame %u, %d things\n", (Int)code, TheGameLogic->getFrame(), objects());
	}
	else if (what == "fast")			// speed of the game, 30 = normal
	{
		Int fps = 30;
		line >> fps;
		TheFramePacer->setFramesPerSecondLimit(fps > 60 ? 1000 : 60);
		TheFramePacer->setLogicTimeScaleFps(fps);
		TheFramePacer->enableLogicTimeScale(TRUE);
	}
	else if (what == "cap")				// most frames a second, the speed of the game stays. Measure frame time with "cap 1000"
	{
		Int fps = 60;
		line >> fps;
		TheFramePacer->setFramesPerSecondLimit(fps);
		TheFramePacer->setLogicTimeScaleFps(30);
		TheFramePacer->enableLogicTimeScale(TRUE);
	}
	else if (what == "reveal")
		ThePartitionManager->revealMapForPlayerPermanently(ThePlayerList->getLocalPlayer()->getPlayerIndex());
	else if (what == "hud")			// 0: no panels and labels
	{
		line >> x;
		UASelfTest_hudHidden = x == 0.0f;
		TheGameLogic->setShowBehindBuildingMarkers(x != 0.0f);			// the lines round troops that something hides
		TheGameLogic->setDrawIconUI(x != 0.0f);													// and the bars above them
	}
	else if (what == "look")			// world x y, zoom
	{
		line >> x >> y >> z;
		Coord3D at;
		at.set(x, y, 0.0f);
		TheTacticalView->lookAt(&at);
		if (z > 0.0f)
			TheTacticalView->setZoom(z);
	}
	else if (what == "above")			// x y, height of the picture in world units (0 = off), height of the camera: the map from straight above
	{
		line >> g_uaAbove[0] >> g_uaAbove[1] >> g_uaAbove[2] >> g_uaAbove[3];
		Coord3D at;
		at.set(g_uaAbove[0], g_uaAbove[1], 0.0f);
		TheTacticalView->lookAt(&at);
		TheTacticalView->forceRedraw();
	}
	else if (what == "camera")			// angle pitch in degrees, field of view in degrees (0 = as it is): for pictures
	{
		line >> x >> y >> z;
		TheTacticalView->setAngle(x * PI / 180.0f);
		TheTacticalView->setPitch(y * PI / 180.0f);
		if (z > 0.0f)
			TheTacticalView->setFieldOfView(z * PI / 180.0f);
	}
	else if (what == "night" || what == "rain")
	{
		line >> x;
		UAWeather_force(what == "night", x);
	}
	else if (what == "music")			// 0 calm, 1 tension, 2 battle, -1 as in the game, 9 = the arkan of a long streak
	{
		line >> x;
		if (x > 8.0f)
			UAMusic_streak();
		else
			UAMusic_force((Int)x);
	}
	else if (what == "hour")			// place of the sun or the moon, 0..1
	{
		line >> x;
		UAWeather_forceHour(x);
	}
	else if (what == "freeze")			// 0/1: the match stands still
	{
		line >> x;
		TheGameLogic->setGamePaused(x > 0.0f, FALSE, FALSE);
	}
	else if (what == "show")			// scene | depth | shade | water | all: what the next pictures show; the first three are for tools/gfx/replay.py
	{
		std::string name;
		line >> name;
		if (TheW3DPostProcess)
			TheW3DPostProcess->show(name == "scene" ? 1 : name == "depth" ? 2 : name == "shade" ? 3 : name == "water" ? 4 : name == "cover" ? 5 : 0);
	}
	else if (what == "mood")			// fog, cloudy, gold, dusk or flash, 0..1; below 0 = as in the game
	{
		std::string name;
		line >> name >> x;
		UAWeather_forceMood(name.c_str(), x);
	}
	else if (what == "effect")			// name as in Options.ini, 0 or 1: a part of our picture off or on
	{
		std::string name;
		line >> name >> x;
		for (Int i = 0; i < UALOOK_COUNT; ++i)
			if (name == UALook_name(i))
				UALook_set(i, x > 0.0f);
		if (name == "UABlood")
			UABlood_set(x > 0.0f);
		if (name == "UASavings")			// skins bent once a picture, fewer copies on the graphics card: the picture has to stay the same
			UASkins::Keep = UACard::s_save = UALess::On = x > 0.0f;
		if (name == "UASolid")				// hidden surfaces are not painted (Mac): the picture has to stay the same
			UACard::s_solid = x > 0.0f;
		if (name == "UAGather")				// fire and smoke in fewer drawing calls: the picture has to stay the same
		{
			fprintf(stderr, "[SELFTEST] GATHER drawing calls since the last time: %u\n", SortingRendererClass::UA_Calls);
			SortingRendererClass::UA_Calls = 0;
			SortingRendererClass::UA_Gather = x > 0.0f;
		}
		if (name == "UALess")				// coarser models far away, see UALess.h: the picture has to stay the same
			UALess::On = x > 0.0f;
		if (name == "UALess" || name == "UASavings")
		{
			fprintf(stderr, "[SELFTEST] LESS since the last time: %u triangles of models with levels, drawn %u\n", UALess::Whole, UALess::Drawn);
			UALess::Whole = UALess::Drawn = 0;
		}
	}
	else if (what == "deep")			// 0..1: deeper, cooler shadows (UAShadowDepth in Options.ini)
	{
		line >> x;
		UALook_setDeep(x);
	}
	else if (what == "hull")			// 0..1: vehicles and soldiers keep the colour of their paint (UAHullColour in Options.ini)
	{
		line >> x;
		UALook_setHull(x);
	}
	else if (what == "own")				// 0..1: the line round the player's own troops (UAOwnOutline in Options.ini)
	{
		line >> x;
		UALook_setOwn(x);
	}
	else if (what == "under")			// 0|1: the second look of the marks under selected troops
	{
		line >> x;
		g_uaUnderLamp = x > 0.5f;
	}
	else if (what == "blast")			// x y, kind 0..5 (grenade, mine, shell, rocket, machine, bomb), radius of its burnt mark: only the look of an explosion
	{
		Coord3D at;
		Int kind = 2;
		Real radius = 17.0f;
		line >> at.x >> at.y >> kind >> radius;
		at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
		uaEarthFlies(at, radius, kind);
	}
	else if (what == "hit")				// x y, name of a weapon: only the look of its explosion, as large as in a fight
	{
		Coord3D at;
		std::string name;
		line >> at.x >> at.y >> name;
		at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
		if (const WeaponTemplate *w = TheWeaponStore->findWeaponTemplate(name.c_str()))
		{
			WeaponBonus bonus;
			const UAFXWeapon of( w->getPrimaryDamageRadius(bonus), w->getPrimaryDamage(bonus), &at );
			const FXList *fx = w->getProjectileDetonateFX(LEVEL_REGULAR);
			FXList::doFXPos(fx ? fx : w->getFireFX(LEVEL_REGULAR), &at);
		}
	}
	else if (what == "smoke")			// x y, name of a particle system
	{
		Coord3D at;
		std::string name;
		line >> at.x >> at.y >> name;
		at.z = TheTerrainLogic->getGroundHeight(at.x, at.y);
		const ParticleSystemTemplate *kind = TheParticleSystemManager->findTemplate(AsciiString(name.c_str()));
		if (ParticleSystem *made = kind ? TheParticleSystemManager->createParticleSystem(kind) : nullptr)
			made->setPosition(&at);
	}
	else if (what == "grass")			// percent of the tufts, only for this run
	{
		line >> x;
		OptionPreferences pref;
		UASettings_setGrassAmount(pref, (Int)x);
	}
	else if (what == "bots")			// army of all bots, before start
	{
		std::string name;
		line >> name;
		for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
			if (ThePlayerTemplateStore->getNthPlayerTemplate(i)->getName() == name.c_str())
				for (Int k = 0; k < MAX_SLOTS; ++k)
					if (lobby()->getSlot(k) && lobby()->getSlot(k)->isAI())
						lobby()->getSlot(k)->setPlayerTemplate(i);
		lobbyChanged();
	}
	else if (what == "foego")				// beginning of a name, x y: the machines of his enemies drive there (this computer only)
	{
		std::string name;
		Int n = 0;
		line >> name >> x >> y;
		Coord3D at;
		at.set(x, y, TheTerrainLogic->getGroundHeight(x, y));
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (UAHud_sideOfObject(o) != 0 && UAHud_sideOfObject(o) != UAHud_side(ThePlayerList->getLocalPlayer()) && o->getAIUpdateInterface() && !o->isEffectivelyDead()
				&& strncmp(o->getTemplate()->getName().str(), name.c_str(), name.size()) == 0 && ++n)
				o->getAIUpdateInterface()->aiMoveToPosition(&at, CMD_FROM_PLAYER);
		fprintf(stderr, "[SELFTEST] FOEGO %d of %s\n", n, name.c_str());
	}
	else if (what == "spawn" || what == "foe" || what == "give")	// name x y: for the player at this computer / for his enemy / "give 0 name x y": for that slot, 40 frames after the last "until", the same one on every computer of a network match
	{
		std::string name;
		Int slot = 0;
		if (what == "give")
			line >> slot;
		line >> name >> x >> y;
		const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(name.c_str()));
		Player *owner = ThePlayerList->getLocalPlayer();
		for (Int i = 0; what == "foe" && i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *p = ThePlayerList->getNthPlayer(i);
			if (p->getPlayerTemplate() && p->getPlayerTemplate()->isPlayableSide() && ThePlayerList->getLocalPlayer()->getRelationship(p->getDefaultTeam()) == ENEMIES)
				owner = p;
		}
		if (what == "give")
		{
			AsciiString seat;
			seat.format("player%d", slot);
			owner = ThePlayerList->findPlayerWithNameKey(TheNameKeyGenerator->nameToKey(seat));
		}
		if (t && owner)
			s_born.push_back({ t, owner, x, y, what == "give" ? s_lastUntil + 40 : 0 });	// "give": the same frame everywhere, however late this computer reads the line
	}
	else if (what == "fpvs")				// what soldiers and guns did to FPV drones so far; fpvs <percent>: they hit so often from now on, -1 = as in the game (solo only)
	{
		Int percent = -2;
		if (line >> percent)
			UADroneShot_chance(percent);
		UADroneShot_print();
	}
	else if (what == "guns")				// the fields for guns out on the map, and whose guns stand there
	{
		UAGunPlace fields[UAGunRule::MOST];
		for (Int side = 1; side <= 2; ++side)
			for (Int i = 0, n = UAGunField_places(side, fields, UAGunRule::MOST); i < n; ++i)
				fprintf(stderr, "[GUNS] field side %d at %.0f %.0f reach %.0f\n", side, fields[i].at.x, fields[i].at.y, fields[i].reach);
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (!o->isEffectivelyDead() && UAGunField_outside(o))
				fprintf(stderr, "[GUNS] frame %u player %d %s at %.0f %.0f, built %.0f %%, health %.0f\n", TheGameLogic->getFrame(), o->getControllingPlayer()->getPlayerIndex(), o->getTemplate()->getName().str(),
					o->getPosition()->x, o->getPosition()->y, o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) ? o->getConstructionPercent() : 100.0f, o->getBodyModule() ? o->getBodyModule()->getHealth() : 0.0f);
	}
	else if (what == "legal")			// name x0 y0 x1 y1 step [degrees]: for every place of this field the answer of the rules, a row = one y. . free, digits = LegalBuildCode, letters below = UATrafficWhy
	{
		std::string name;
		Real x1, y1, step = 20.0f, turn = 0.0f;
		line >> name >> x >> y >> x1 >> y1 >> step >> turn;
		const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(name.c_str()));
		Int count[16] = {}, soft = 0, all = 0;
		for (Real v = y1; t && v >= y; v -= step)
		{
			std::string row;
			for (Real u = x; u <= x1; u += step)
			{
				Coord3D at;
				at.set(u, v, TheTerrainLogic->getGroundHeight(u, v));
				UATraffic_note().why = UATRAFFIC_FREE;
				const Int code = (Int)TheBuildAssistant->isLocationLegalToBuild(&at, t, turn * PI / 180.0f, BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP, nullptr, ThePlayerList->getLocalPlayer());
				const Int why = (Int)UATraffic_note().why;
				++count[code & 15];
				++all;
				soft += code == LBC_OK && why != 0;
				row += code == LBC_OK ? (why ? (char)('a' + why) : '.') : code == LBC_NO_CLEAR_PATH ? (char)('A' + why) : (char)('0' + code);
			}
			fprintf(stderr, "[LEGAL] %5.0f %s\n", v, row.c_str());
		}
		fprintf(stderr, "[LEGAL] %s: %d places, free %d (of them with a warning %d), ground %d, slope %d, things %d, way %d, unseen %d, supplies %d\n", name.c_str(), all, count[0], soft, count[1], count[2], count[3], count[4], count[5], count[6]);
		TheTerrainVisual->removeAllBibs();
	}
	else if (what == "plan")			// worker, building: as if its button was pressed; then "mouse" and "drag"
	{
		std::string who, name;
		line >> who >> name;
		const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(name.c_str()));
		for (Object *o = TheGameLogic->getFirstObject(); o && t; o = o->getNextObject())
			if (isThing(o, who) && o->getControllingPlayer() == ThePlayerList->getLocalPlayer() && o->getDrawable())
			{
				TheInGameUI->placeBuildAvailable(t, o->getDrawable());
				break;
			}
		fprintf(stderr, "[SELFTEST] plan %s %s: %d\n", who.c_str(), name.c_str(), (Int)(TheInGameUI->getPendingPlaceType() != nullptr));
	}
	else if (what == "place")			// name x y [degrees]: may this building stand here? If so, it stands
	{
		std::string name;
		Real turn = 0.0f;
		line >> name >> x >> y >> turn;
		const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(name.c_str()));
		Player *me = ThePlayerList->getLocalPlayer();
		Coord3D at;
		at.set(x, y, TheTerrainLogic->getGroundHeight(x, y));
		const UnsignedInt before = timeGetTime();
		const LegalBuildCode code = t ? TheBuildAssistant->isLocationLegalToBuild(&at, t, turn * PI / 180.0f,
			BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::NO_OBJECT_OVERLAP, nullptr, me) : LBC_GENERIC_FAILURE;
		fprintf(stderr, "[SELFTEST] PLACE %s %.0f %.0f: %s (code %d, %u ms)\n", name.c_str(), x, y, code == LBC_OK ? "yes" : "NO", (Int)code, timeGetTime() - before);
		if (code == LBC_OK)
		{
			Object *o = TheThingFactory->newObject(t, me->getDefaultTeam());
			o->setPosition(&at);
			o->setOrientation(turn * PI / 180.0f);
			TheAI->pathfinder()->addObjectToPathfindMap(o);
			// as after a worker: without this a supply building is unknown to the pickups and nobody unloads there
			for (BehaviorModule **m = o->getBehaviorModules(); *m; ++m)
				if (CreateModuleInterface *create = (*m)->getCreate())
					create->onBuildComplete();
		}
		TheTerrainVisual->removeAllBibs();
	}
	else if (what == "stage")			// name x y percent [degrees]: a building of his that has come so far and stands still there (this computer only); the name again with other numbers makes another
	{
		std::string name;
		Real done = 0.0f, turn = 0.0f;
		line >> name >> x >> y >> done >> turn;
		if (const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(name.c_str())))
		{
			Object *o = TheThingFactory->newObject(t, ThePlayerList->getLocalPlayer()->getDefaultTeam(), MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNDER_CONSTRUCTION));
			Coord3D at;
			at.set(x, y, TheTerrainLogic->getGroundHeight(x, y));
			o->setPosition(&at);
			o->setOrientation(turn * PI / 180.0f);
			o->setConstructionPercent(done);
			o->getBodyModule()->internalChangeHealth(o->getBodyModule()->getMaxHealth() * (done / 100.0f - 1.0f));
			o->clearAndSetModelConditionFlags(MAKE_MODELCONDITION_MASK(MODELCONDITION_AWAITING_CONSTRUCTION),
				MAKE_MODELCONDITION_MASK2(MODELCONDITION_PARTIALLY_CONSTRUCTED, MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED));
		}
		else
			fprintf(stderr, "[SELFTEST] no %s\n", name.c_str());
	}
	else if (what == "sell")				// name: every such building of his is sold, this computer only; without a name: the chosen building, as its button does, for a pair
	{
		std::string name;
		line >> name;
		if (name.empty())
		{
			GameMessage *group = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
			group->appendBooleanArgument(TRUE);
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
				if (o->getDrawable() && o->getDrawable()->isSelected())
					group->appendObjectIDArgument(o->getID());
			TheMessageStream->appendMessage(GameMessage::MSG_SELL);
		}
		std::vector<Object *> all;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getTemplate()->getName() == name.c_str() && o->getControllingPlayer() == ThePlayerList->getLocalPlayer())
				all.push_back(o);
		for (Object *o : all)
			TheBuildAssistant->sellObject(o);
	}
	else if (what == "garrison")		// name x y: every soldier of this kind within 150 goes into the house nearest to the point
	{
		std::string name;
		line >> name >> x >> y;
		Object *house = nullptr;
		Real best = 1e12f;
		std::vector<Object *> men;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			const Real d = sqr(o->getPosition()->x - x) + sqr(o->getPosition()->y - y);
			if (name == o->getTemplate()->getName().str() && d < sqr(150.0f) && !o->isContained())
				men.push_back(o);
			else if (d < best && o->isKindOf(KINDOF_STRUCTURE) && o->getContain() && o->getContain()->isGarrisonable() && o->getContain()->getContainCount() == 0)
			{
				best = d;
				house = o;
			}
		}
		Int in = 0;
		for (Object *man : men)
			if (house && house->getContain()->isValidContainerFor(man, TRUE))
			{
				house->getContain()->addToContain(man);
				++in;
			}
		fprintf(stderr, "[SELFTEST] GARRISON %d of %d %s into %s at %.0f %.0f\n", in, (Int)men.size(), name.c_str(), house ? house->getTemplate()->getName().str() : "nothing",
			house ? house->getPosition()->x : 0.0f, house ? house->getPosition()->y : 0.0f);
	}
	else if (what == "supers")			// name: every bot gets this building behind its command center, ready to fire
	{
		std::string name;
		line >> name;
		const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(name.c_str()));
		for (Int i = 0; t && i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *p = ThePlayerList->getNthPlayer(i);
			const Object *home = p->getPlayerType() == PLAYER_COMPUTER && p->getPlayerTemplate() && p->getPlayerTemplate()->isPlayableSide() ? UAOtaman::home(p) : nullptr;
			if (!home)
				continue;
			Object *o = TheThingFactory->newObject(t, p->getDefaultTeam());
			Coord3D at = *home->getPosition();
			at.y += 150.0f;
			o->setPosition(&at);
			for (BehaviorModule **m = o->getBehaviorModules(); *m; ++m)
				if (SpecialPowerModuleInterface *sp = (*m)->getSpecialPower())
				{
					sp->setReadyFrame(TheGameLogic->getFrame() + 30);
					fprintf(stderr, "[SELFTEST] SUPER %s for player %d: %s\n", name.c_str(), i, sp->getPowerName().str());
				}
		}
	}
	else if (what == "salvo")			// how many gate towers of each side fire six rockets
		fprintf(stderr, "[SELFTEST] SALVO West %d, East %d\n", UASalvo_towers(1), UASalvo_towers(2));
	else if (what == "shop")			// open 0 | open 1, 2, 3 = page | order x y | ready | info | dump | buy upgrade | mines building (* = any of the side) | repair x y | smoke x y; orders are sent like clicks, so they work over the network
	{
		std::string job, name;
		line >> job;
		Player *me = ThePlayerList->getLocalPlayer();
		Int good = -1;
		ObjectID target = INVALID_ID;
		Coord3D at;
		at.zero();
		if (job == "open")
		{
			line >> name;
			UAHud_shopShow(name != "0");
		}
		else if (job == "dump")
			UAShop_dump();
		else if (job == "tips")			// the numbers of all buttons
			UATip_dump();
		else if (job == "counters")		// what beats what
			UACounter_dump();
		else if (job == "battle")		// one more battle is over: does the advice go
		{
			UACounter_battleOver(600);
			fprintf(stderr, "[SELFTEST] COUNTER %s\n", UACounter_on() ? "on" : "off");
		}
		else if (job == "buy")
		{
			line >> name;
			good = UAShop_find(me, name.c_str());
			fprintf(stderr, "[SELFTEST] SHOP %s: good %d, state %d\n", name.c_str(), good, (Int)UAShop_state(me, good));
		}
		else if (job == "mines")
		{
			line >> name;
			for (Object *o = TheGameLogic->getFirstObject(); o && good < 0; o = o->getNextObject())
				if ((name == "*" || strncmp(o->getTemplate()->getName().str(), name.c_str(), name.size()) == 0) && UAShop_canMine(me, o))
				{
					good = UASHOP_MINES;
					target = o->getID();
				}
		}
		else if (job == "repair" || job == "smoke" || job == "pontoon" || job == "tourniquet" || job == "dronegun" || job == "jamgun")
		{
			line >> at.x >> at.y;
			good = job == "smoke" ? UASHOP_SMOKE : job == "pontoon" ? UASHOP_PONTOON : job == "tourniquet" ? UASHOP_TOURNIQUET : job == "dronegun" ? UASHOP_DRONEGUN : job == "jamgun" ? UASHOP_JAMGUN : UASHOP_REPAIR;
		}
		else if (job == "rival")			// x y: the first player of the East lays a pontoon there (this computer only)
		{
			line >> at.x >> at.y;
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
				if (UAHud_side(ThePlayerList->getNthPlayer(i)) == 2)
				{
					UAPontoon_lay(ThePlayerList->getNthPlayer(i), at);
					break;
				}
		}
		else if (job == "drone")			// 0 = scout, 1 = guard, 2 = rockets; for the selected machines, 1 behind it = for all of that type
		{
			Int kind = 0, all = 0;
			line >> kind >> all;
			UAHud_escortOrder(kind, all != 0);
		}
		else if (job == "strong")			// evacuate = 0, iron, swarm, net, hush = 4
		{
			Int which = 0;
			line >> which >> at.x >> at.y;
			good = UASTRONG_FIRST + which;
		}
		else if (job == "ready")			// no order of any building has to wait; in a pair both scripts say it in the same frame
		{
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
				for (BehaviorModule **m = o->getBehaviorModules(); *m; ++m)
					if (SpecialPowerModuleInterface *power = (*m)->getSpecialPower())
						power->setReadyFrame(TheGameLogic->getFrame());
		}
		else if (job == "order")			// x y; the order of his army
		{
			line >> at.x >> at.y;
			good = UAOrder_of(me);
		}
		else if (job == "gun")			// 0 = long, 1 = high explosive
		{
			Int which = 0;
			line >> which;
			good = UAGUN_FIRST + which;
		}
		else if (job == "rival" || job == "ally")			// the same goods, used at once and for nothing by the first enemy or friend (this computer only)
		{
			Int which = 0;
			line >> which >> at.x >> at.y;
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				Player *p = ThePlayerList->getNthPlayer(i);
				if (UAHud_side(p) == 0 || p == me || (UAHud_side(p) == UAHud_side(me)) != (job == "ally"))
					continue;
				fprintf(stderr, "[SELFTEST] rival %d: %d\n", i, (Int)UAStrong_use(p, UASTRONG_FIRST + which, at));
				break;
			}
		}
		else if (job == "info")			// what every player has and can buy
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				const Player *p = ThePlayerList->getNthPlayer(i);
				Int goods[UASHOP_OWN];
				for (Int k = UAHud_side(p) ? UAShop_goods(p, goods) - 1 : -1; k >= 0; --k)
					fprintf(stderr, "[SELFTEST] SHOP player %d %s: %s %d $, state %d\n", i, p->getPlayerTemplate()->getSide().str(),
						UAShop_button(goods[k])->getUpgradeTemplate()->getUpgradeName().str(), UAShop_price(p, goods[k]), (Int)UAShop_state(p, goods[k]));
			}
		if (good >= 0)
		{
			GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_UA_SHOP);
			msg->appendIntegerArgument(good);
			msg->appendObjectIDArgument(target);
			msg->appendLocationArgument(at);
		}
	}
	else if (what == "levels")			// show 0|1, all <level>, take <place>, use <place> <x> <y>, rival <place> <x> <y>, info
	{
		std::string job;
		Int n = 0;
		Coord3D at;
		at.zero();
		line >> job >> n >> at.x >> at.y;
		Player *me = ThePlayerList->getLocalPlayer();
		if (job == "show")
			UAHud_levelsShow(n != 0);
		else if (job == "all" || job == "info")			// every player at once: in a network match both copies must do it in the same frame
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				Player *p = ThePlayerList->getNthPlayer(i);
				if (UALevels_card(p, 0) < 0)
					continue;
				if (job == "all")
					p->setRankLevel(n);
				fprintf(stderr, "[SELFTEST] LEVELS player %d level %d, points %d, choices %d, cards %d %d %d, frame %u\n", i, UALevels_level(p), p->getSkillPoints(), UALevels_free(p),
					UALevels_grade(p, UALevels_card(p, 0)), UALevels_grade(p, UALevels_card(p, 1)), UALevels_grade(p, UALevels_card(p, 2)), TheGameLogic->getFrame());
			}
		else if (job == "rival")			// any card (0 to 23), at once and for nothing, by the first enemy; this computer only
		{
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				Player *p = ThePlayerList->getNthPlayer(i);
				if (UAHud_side(p) == 0 || UAHud_side(p) == UAHud_side(me))
					continue;
				Int grade = 1;
				line >> grade;
				UnicodeString why;
				fprintf(stderr, "[SELFTEST] LEVELS card %d grade %d: %d, frame %u\n", n, grade, (Int)UACards_use(p, n, grade, at, &why), TheGameLogic->getFrame());
				break;
			}
		}
		else if (job == "mine")				// the same for the player himself
		{
			Int grade = 1;
			line >> grade;
			UnicodeString why;
			fprintf(stderr, "[SELFTEST] LEVELS card %d grade %d: %d, frame %u\n", n, grade, (Int)UACards_use(me, n, grade, at, &why), TheGameLogic->getFrame());
		}
		else
		{
			GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_UA_SHOP);
			msg->appendIntegerArgument((job == "take" ? UALEVELS_TAKE : UALEVELS_USE) + UALevels_card(me, n));
			msg->appendObjectIDArgument(INVALID_ID);
			msg->appendLocationArgument(at);
		}
	}
	else if (what == "dig" || what == "mine" || what == "charge")					// the button of the soldiers: the chosen infantry digs in
	{
		GameMessage *group = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);		// "select" chooses for the eye only
		group->appendBooleanArgument(TRUE);
		for (Drawable *d : *TheInGameUI->getAllSelectedDrawables())
			group->appendObjectIDArgument(d->getObject()->getID());
		std::string part;
		line >> part;
		if (what == "dig" && part == "aim")					// the button itself; then "drag down | move | up"
		{
			UAHud_aimDig();
			return;
		}
		if (what == "dig" && !part.empty())					// dig x y x y ...: a drawn line, a single place is a click
		{
			std::vector<Coord3D> corners;
			Coord3D c;
			c.zero();
			c.x = (Real)atof(part.c_str());
			while (line >> c.y)
			{
				corners.push_back(c);
				if (!(line >> c.x))
					break;
			}
			UADigAim_order(corners);
			return;
		}
		GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_UA_SHOP);
		Coord3D nowhere;
		nowhere.zero();
		msg->appendIntegerArgument(what == "mine" ? (Int)UASPEC_MINE : what == "charge" ? (Int)UASPEC_CHARGE : (Int)UADIG_ORDER);
		msg->appendObjectIDArgument(INVALID_ID);
		msg->appendLocationArgument(nowhere);
	}
	else if (what == "ambush")		// sum x y r name: machines there, own and of the enemy, with their health | place x y: the growth there | side: does the enemy see the machines of the player | nothing: the state
	{
		std::string part, name;
		line >> part;
		Coord3D c;
		c.zero();
		Real reach = 0.0f;
		line >> c.x >> c.y >> reach >> name;
		if (part == "place")
			fprintf(stderr, "[AMBUSH] growth at %.0f %.0f: %d\n", c.x, c.y, UASight_growth(c, 45.0f));
		else if (part == "sum")
		{
			const Int us = UAHud_side(ThePlayerList->getLocalPlayer());
			Int n[2] = {}, seen[2] = {};
			Real health[2] = {};
			const Object *any[3] = {};			// one player of each side, to ask what he sees
			for (const Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
				if (const Int side = o->getControllingPlayer() ? UAHud_side(o->getControllingPlayer()) : 0)		// not the waves, their player has no side
					any[side] = o;
			for (const Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			{
				const Int side = UAHud_sideOfObject(o);
				if (side == 0 || o->isEffectivelyDead() || !o->isKindOf(KINDOF_VEHICLE) || o->isKindOf(KINDOF_AIRCRAFT) || UASight_flies(o) || sqr(o->getPosition()->x - c.x) + sqr(o->getPosition()->y - c.y) > sqr(reach))
					continue;
				const Int k = side == us ? 0 : 1;
				++n[k];
				health[k] += o->getBodyModule()->getHealth();
				const Object *other = any[3 - side];
				const Bool shown = other && o->getShroudedStatus(other->getControllingPlayer()->getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR;
				seen[k] += shown ? 1 : 0;
				const DamageInfo *last = o->getBodyModule()->getLastDamageInfo();
				const Object *by = last ? TheGameLogic->findObjectByID(last->in.m_sourceID) : nullptr;
				fprintf(stderr, "[MACHINE] %u %s %s at %.0f %.0f health %.0f%s%s, last hit by %s\n", TheGameLogic->getFrame(), k ? "foe" : "own", o->getTemplate()->getName().str(), o->getPosition()->x, o->getPosition()->y,
					o->getBodyModule()->getHealth(), shown ? " seen" : "", UAAmbush_hidden(o) ? " hidden" : "", by ? by->getTemplate()->getName().str() : "-");
			}
			fprintf(stderr, "[DUEL2] %s frame %u: own %d health %.0f, seen %d; enemy %d health %.0f, seen %d\n", name.c_str(), TheGameLogic->getFrame(), n[0], health[0], seen[0], n[1], health[1], seen[1]);
		}
		else
			UAAmbush_print();
	}
	else if (what == "tactic")				// hold | careful | assault [x y [side]] for the selection (assault: the enemy nearest to x y); aim: the button of the assault; places; without a word: what they do
	{
		std::string part;
		line >> part;
		const Int us = UAHud_side(ThePlayerList->getLocalPlayer());
		if (part == "near" || part == "sum" || part == "foego")		// near x y r <tactic ...>: his infantry there is selected first | sum x y r name: who lives there | foego x y r tox toy
		{
			Coord3D c, to;
			Real reach = 0.0f;
			line >> c.x >> c.y >> reach;
			if (part == "foego")
				line >> to.x >> to.y;
			if (part == "near")
				TheInGameUI->deselectAllDrawables();
			Int n[2] = { 0, 0 };
			Real health[2] = { 0.0f, 0.0f };
			for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			{
				if (sqr(o->getPosition()->x - c.x) + sqr(o->getPosition()->y - c.y) > sqr(reach) || o->isEffectivelyDead() || !o->getAIUpdateInterface() || UAHud_sideOfObject(o) == 0)
					continue;
				const Bool own = UAHud_sideOfObject(o) == us;
				if (part == "near" && own && (UATactics_fits(o) || UAAmbush_fits(o)) && o->getDrawable())
					TheInGameUI->selectDrawable(o->getDrawable());
				if (part == "foego" && !own && o->isKindOf(KINDOF_VEHICLE))
				{
					to.z = TheTerrainLogic->getGroundHeight(to.x, to.y);
					o->getAIUpdateInterface()->aiAttackMoveToPosition(&to, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER);
				}
				if (own ? o->isKindOf(KINDOF_INFANTRY) : UAHide_isTank(o))
				{
					++n[own ? 0 : 1];
					health[own ? 0 : 1] += o->getBodyModule()->getHealth();
				}
			}
			if (part == "sum")
			{
				std::string name;
				line >> name;
				fprintf(stderr, "[DUEL] %s frame %u: %d men %.0f, %d tanks %.0f\n", name.c_str(), TheGameLogic->getFrame(), n[0], health[0], n[1], health[1]);
			}
			if (part != "near" || !(line >> part))
				return;
		}
		const Int kind = part == "hold" ? (Int)UATACTIC_HOLD : part == "careful" ? (Int)UATACTIC_CAREFUL : part == "assault" ? (Int)UATACTIC_ASSAULT : (Int)UATACTIC_NONE;
		if (part == "aim")
			UAHud_aimAssault();
		else if (part == "places")
		{
			UALaneCover_print();
			UABreak_print();
		}
		else if (part == "off" || part == "on")		// the new rules of infantry against tanks and of hiding, this computer only
			UAHide_test(part == "on");
		else if (kind == UATACTIC_NONE)
		{
			UATactics_print();
			UAHide_print();
			UAAmbush_print();
		}
		else
		{
			GameMessage *group = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
			group->appendBooleanArgument(TRUE);
			for (Drawable *d : *TheInGameUI->getAllSelectedDrawables())
				group->appendObjectIDArgument(d->getObject()->getID());
			Coord3D at;
			at.zero();
			Int side = 0;
			line >> at.x >> at.y >> side;
			const Object *foe = nullptr;
			const Int mine = UAHud_side(ThePlayerList->getLocalPlayer());
			for (const Object *o = TheGameLogic->getFirstObject(); o && kind == UATACTIC_ASSAULT; o = o->getNextObject())
				if (UAHud_sideOfObject(o) == 3 - mine && !o->isEffectivelyDead() && sqr(o->getPosition()->x - at.x) + sqr(o->getPosition()->y - at.y) < sqr(foe ? sqrtf(sqr(foe->getPosition()->x - at.x) + sqr(foe->getPosition()->y - at.y)) : 120.0f))
					foe = o;
			UATacticsAim_order(kind, foe ? foe->getID() : INVALID_ID, foe ? foe->getPosition() : &at, side);
		}
	}
	else if (what == "unman")				// name: every such machine loses its crew, this computer only
	{
		std::string name;
		line >> name;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getTemplate()->getName() == name.c_str() && UACrew_canLose(o))
			{
				o->setDisabled(DISABLED_UNMANNED);
				o->setTeam(ThePlayerList->getNeutralPlayer()->getDefaultTeam());
			}
	}
	else if (what == "seat")				// name of a machine without a crew: what he has selected gets in, sent like a click, so it works over the network
	{
		std::string name;
		line >> name;
		const Object *machine = nullptr;
		for (const Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getTemplate()->getName() == name.c_str() && UACrew_empty(o))
				machine = o;
		if (machine)
		{
			GameMessage *group = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
			group->appendBooleanArgument(TRUE);
			for (Drawable *d : *TheInGameUI->getAllSelectedDrawables())
				group->appendObjectIDArgument(d->getObject()->getID());
			GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_ENTER);
			msg->appendObjectIDArgument(INVALID_ID);
			msg->appendObjectIDArgument(machine->getID());
		}
		fprintf(stderr, "[SELFTEST] SEAT in %s: %s\n", name.c_str(), machine ? "sent" : "no such machine without a crew");
	}
	else if (what == "specs")				// the four soldiers of the barracks, empty machines, mines, crossings, the wood nearest to a sniper
	{
		for (Bridge *bridge = TheTerrainLogic->getFirstBridge(); bridge; bridge = bridge->getNext())
			fprintf(stderr, "[SELFTEST] CROSSING from %.0f %.0f to %.0f %.0f, state %d\n", bridge->peekBridgeInfo()->from.x, bridge->peekBridgeInfo()->from.y,
				bridge->peekBridgeInfo()->to.x, bridge->peekBridgeInfo()->to.y, (Int)bridge->peekBridgeInfo()->curDamageState);
		for (const Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			const Player *p = o->getControllingPlayer();
			const char *name = o->getTemplate()->getName().str();
			if (UASpecOps_isPrecious(o))
				fprintf(stderr, "[SELFTEST] SPEC %s %d of player %d at %.0f %.0f: hidden %d, found %d, covered %d, contained %d, health %.0f\n", name, (Int)o->getID(), p ? p->getPlayerIndex() : -1, o->getPosition()->x, o->getPosition()->y,
					(Int)o->testStatus(OBJECT_STATUS_STEALTHED), (Int)o->testStatus(OBJECT_STATUS_DETECTED), (Int)UASpecOps_covered(o), (Int)o->isContained(), o->getBodyModule()->getHealth());
			Coord3D wood;
			if (o->getTemplate()->getName() == "UA_Sniper" && UASight_woodNear(*o->getPosition(), 600.0f, 38.0f, &wood))
				fprintf(stderr, "[SELFTEST] WOOD near her at %.0f %.0f, trees by her %d\n", wood.x, wood.y, UASight_treesNear(*o->getPosition(), 38.0f));
			if (UACrew_empty(o))
				fprintf(stderr, "[SELFTEST] EMPTY %s at %.0f %.0f, player %d\n", name, o->getPosition()->x, o->getPosition()->y, p ? p->getPlayerIndex() : -1);
			else if (o->isKindOf(KINDOF_MINE))
				fprintf(stderr, "[SELFTEST] MINE %s at %.0f %.0f, player %d\n", name, o->getPosition()->x, o->getPosition()->y, p ? p->getPlayerIndex() : -1);
		}
	}
	else if (what == "covers")				// what the infantry under fire has done so far; covers 0|1: it looks for cover or not (this computer only)
	{
		if (line >> x)
			UACover_test(x > 0.0f);
		UACover_print();
	}
	else if (what == "blasts")				// who was thrown and who was saved; blasts 0|1: explosions throw, wounded are saved, or as before (this computer only)
	{
		if (line >> x)
		{
			UABlast_test(x > 0.0f);
			UARescue_test(x > 0.0f);
		}
		UABlast_print();
		UARescue_print();
	}
	else if (what == "burst")				// burst <weapon> x y [frames]: this weapon goes off there, the shot of the nearest enemy of the local player; so many frames later, for a clip
	{
		std::string name;
		Int later = 0;
		line >> name >> x >> y >> later;
		const WeaponTemplate *weapon = TheWeaponStore->findWeaponTemplate(name.c_str());
		if (weapon)
			s_bursts.push_back({ weapon, x, y, TheGameLogic->getFrame() + later });
		else
			fprintf(stderr, "[SELFTEST] burst: no such weapon\n");
	}
	else if (what == "strap")				// x y: every soldier near this place keeps a fifth of his health and gets a tourniquet of the shop (solo only)
	{
		line >> x >> y;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->isKindOf(KINDOF_INFANTRY) && !o->isEffectivelyDead() && sqr(o->getPosition()->x - x) + sqr(o->getPosition()->y - y) < sqr(150.0f))
			{
				DamageInfo info;
				info.in.m_damageType = DAMAGE_UNRESISTABLE;
				info.in.m_deathType = DEATH_NORMAL;
				info.in.m_sourceID = INVALID_ID;
				info.in.m_amount = max(0.0f, o->getBodyModule()->getHealth() - 0.2f * o->getBodyModule()->getMaxHealth());
				o->attemptDamage(&info);
				UARescue_heal(o, 0.5f, UATOURNIQUET_FRAMES);
			}
	}
	else if (what == "wound")				// x y: the soldier nearest to this place is shot down by his nearest enemy, badly enough for UARescue
	{
		line >> x >> y;
		Object *man = nullptr, *foe = nullptr;
		const auto off = [&]( const Object *o ) { return sqr(o->getPosition()->x - x) + sqr(o->getPosition()->y - y); };
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (UADig_fits(o) && !o->isEffectivelyDead() && (!man || off(o) < off(man)))
				man = o;
		for (Object *o = TheGameLogic->getFirstObject(); man && o; o = o->getNextObject())
			if (UADig_fits(o) && o->getRelationship(man) == ENEMIES && (!foe || off(o) < off(foe)))
				foe = o;
		if (man)
		{
			fprintf(stderr, "[SELFTEST] wound %s %u by %s\n", man->getTemplate()->getName().str(), (unsigned)man->getID(), foe ? foe->getTemplate()->getName().str() : "nobody");
			// the last bullet has to look like a bullet, a strong hit counts as a shell
			const DamageType kinds[] = { DAMAGE_UNRESISTABLE, DAMAGE_SMALL_ARMS };
			for (DamageType kind : kinds)
			{
				DamageInfo info;
				info.in.m_damageType = kind;
				info.in.m_deathType = DEATH_NORMAL;
				info.in.m_sourceID = foe ? foe->getID() : INVALID_ID;
				info.in.m_amount = kind == DAMAGE_SMALL_ARMS ? 30.0f : max(0.0f, man->getBodyModule()->getHealth() - 1.0f);
				man->attemptDamage(&info);
			}
		}
	}
	else if (what == "digs")				// who is dug in; digs <damage>: every soldier is hit by a bullet, a shell and by fire, solo only
	{
		Real hit = 0.0f;
		line >> hit;
		std::vector<Object *> men;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (UADig_fits(o) && UAHud_side(o->getControllingPlayer()) != 0)
				men.push_back(o);
		for (Object *o : men)
		{
			fprintf(stderr, "[SELFTEST] DIGS %s of player %d at %.0f %.0f: in a trench %d, speed %.2f, left %d, health %.1f", o->getTemplate()->getName().str(), o->getControllingPlayer()->getPlayerIndex(),
				o->getPosition()->x, o->getPosition()->y, (Int)UADig_holds(o), UADig_speed(o), UADig_left(o), o->getBodyModule()->getHealth());
			static const DamageType kinds[] = { DAMAGE_SMALL_ARMS, DAMAGE_EXPLOSION, DAMAGE_FLAME };
			for (DamageType kind : kinds)
				if (hit > 0.0f && !o->isEffectivelyDead())
				{
					const Real before = o->getBodyModule()->getHealth();
					DamageInfo info;
					info.in.m_damageType = kind;
					info.in.m_deathType = DEATH_NORMAL;
					info.in.m_sourceID = INVALID_ID;
					info.in.m_amount = hit;
					o->attemptDamage(&info);
					fprintf(stderr, ", hit -%.2f", before - o->getBodyModule()->getHealth());
				}
			fprintf(stderr, ", frame %u\n", TheGameLogic->getFrame());
		}
	}
	else if (what == "escortall")		// two drones for every machine of both sides, for nothing: the heaviest battle, to measure the speed
		fprintf(stderr, "[SELFTEST] ESCORTALL %d drones, %d things\n", UAEscort_giveAll(), objects());
	else if (what == "leans")			// how far each kind of drone leaned since the last time
		fprintf(stderr, "[SELFTEST] LEANS %s\n", UADroneMotion_report().str());
	else if (what == "escorts")			// the drones that fly with the machines of every player
	{
		std::map<Int, std::pair<Int, Int>> of;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (UAEscort_fits(o) && UAHud_side(o->getControllingPlayer()) != 0)
			{
				std::pair<Int, Int>& n = of[o->getControllingPlayer()->getPlayerIndex()];
				++n.first;
				for (Int has = UAEscort_has(o); has; has &= has - 1)
					++n.second;
			}
		for (const auto& n : of)
			fprintf(stderr, "[SELFTEST] ESCORTS player %d: %d machines, %d drones\n", n.first, n.second.first, n.second.second);
	}
	else if (what == "cages")			// how many of his machines have one
	{
		Int have = 0, fit = 0;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getControllingPlayer() == ThePlayerList->getLocalPlayer())
			{
				have += o->uaHasCage() ? 1 : 0;
				fit += UACage_fits(o) ? 1 : 0;
			}
		fprintf(stderr, "[SELFTEST] CAGES %d, without one %d\n", have, fit);
	}
	else if (what == "jammers")			// how many of his machines have one
	{
		Int have = 0, fit = 0;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getControllingPlayer() == ThePlayerList->getLocalPlayer())
			{
				have += o->uaHasJammer() ? 1 : 0;
				fit += UAJammer_fits(o) ? 1 : 0;
			}
		fprintf(stderr, "[SELFTEST] JAMMERS %d, without one %d\n", have, fit);
	}
	else if (what == "jam" || what == "unjam")				// x y: the machine nearest to this place gets a jammer, or loses it, whoever owns it (this computer only, not for network matches)
	{
		line >> x >> y;
		Object *best = nullptr;
		Real bestGap = 1e12f;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			const Real dx = o->getPosition()->x - x, dy = o->getPosition()->y - y;
			if (o->isKindOf(KINDOF_VEHICLE) && !o->isKindOf(KINDOF_AIRCRAFT) && !o->isEffectivelyDead() && dx * dx + dy * dy < bestGap)
			{
				best = o;
				bestGap = dx * dx + dy * dy;
			}
		}
		if (best)
			best->uaSetJammer(what == "jam");
		fprintf(stderr, "[SELFTEST] JAM %s %u\n", best ? best->getTemplate()->getName().str() : "-", best ? (UnsignedInt)best->getID() : 0u);
	}
	else if (what == "tough")			// name health: every such thing gets that much health, so it outlives a row of drones (not for network matches)
	{
		std::string name;
		Real health = 0.0f;
		line >> name >> health;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getTemplate()->getName() == name.c_str() && o->getBodyModule())
				o->getBodyModule()->setMaxHealth(health, FULLY_HEAL);
	}
	else if (what == "hold" || what == "health")		// name [words]: every such thing stands still for good and its lost health is counted | print health, loss, place and the words (solo only)
	{
		std::string name, note;
		line >> name;
		std::getline(line, note);
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getTemplate()->getName() != name.c_str() || !o->getBodyModule())
				continue;
			if (what == "hold")
			{
				o->setDisabled(DISABLED_HELD);
				s_held.push_back(Held{ o->getID(), o->getBodyModule()->getHealth(), 0.0f });
			}
			else
			{
				Real lost = 0.0f;
				for (const Held& h : s_held)
					lost += h.id == o->getID() ? h.lost : 0.0f;
				fprintf(stderr, "[SELFTEST] HEALTH%s: %s %u %.0f, lost %.0f at %.0f %.0f %.1f, frame %u\n", note.c_str(), name.c_str(), o->getID(), o->getBodyModule()->getHealth(), lost, o->getPosition()->x, o->getPosition()->y, o->getPosition()->z, TheGameLogic->getFrame());
			}
		}
	}
	else if (what == "aim")				// name of a command button (-: none): it waits for a place under the mouse, as after a click on it
	{
		std::string name;
		line >> name;
		const CommandButton *button = TheControlBar && name != "-" ? TheControlBar->findCommandButton(AsciiString(name.c_str())) : nullptr;
		TheInGameUI->setGUICommand(button);
		fprintf(stderr, "[SELFTEST] AIM %s %s\n", name.c_str(), button ? "waits" : "none");
	}
	else if (what == "jambuy")			// x y: buys jammers there as a click in the shop does, so it works over the network
	{
		line >> x >> y;
		const CommandButton *button = TheControlBar ? TheControlBar->findCommandButton("Command_UAPanelJammer") : nullptr;
		const Object *beacon = button ? UAShortcut_findObject(button) : nullptr;
		if (beacon)
		{
			Coord3D at;
			at.set(x, y, TheTerrainLogic->getGroundHeight(x, y));
			GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_DO_SPECIAL_POWER_AT_LOCATION);
			msg->appendIntegerArgument(button->getSpecialPowerTemplate()->getID());
			msg->appendLocationArgument(at);
			msg->appendRealArgument(0.0f);
			msg->appendObjectIDArgument(INVALID_ID);
			msg->appendIntegerArgument(button->getOptions());
			msg->appendObjectIDArgument(beacon->getID());
		}
		fprintf(stderr, "[SELFTEST] JAMBUY button %d, beacon %d\n", button != nullptr, beacon != nullptr);
	}
	else if (what == "attack" || what == "attackany")	// name of his, name of the target: every one of his (of anybody) shoots at the nearest one
	{
		std::string mine, foe;
		line >> mine >> foe;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if ((what == "attack" && o->getControllingPlayer() != ThePlayerList->getLocalPlayer()) || !isThing(o, mine) || !o->getAIUpdateInterface())
				continue;
			Object *best = nullptr;
			Real bestGap = 1e12f;
			for (Object *t = TheGameLogic->getFirstObject(); t; t = t->getNextObject())
			{
				const Real dx = t->getPosition()->x - o->getPosition()->x, dy = t->getPosition()->y - o->getPosition()->y;
				if (isThing(t, foe) && t != o && !t->isEffectivelyDead() && dx * dx + dy * dy < bestGap)
				{
					best = t;
					bestGap = dx * dx + dy * dy;
				}
			}
			if (best)
				o->getAIUpdateInterface()->aiAttackObject(best, NO_MAX_SHOTS_LIMIT, CMD_FROM_SCRIPT);
		}
	}
	else if (what == "hurt")				// name, name, damage: the first thing of the first name, of anybody, hits the nearest of the second name, wherever it stands
	{
		std::string who, whom;
		line >> who >> whom >> x;
		Object *from = nullptr, *best = nullptr;
		Real bestGap = 1e12f;
		for (Object *o = TheGameLogic->getFirstObject(); o && !from; o = o->getNextObject())
			if (isThing(o, who) && !o->isEffectivelyDead())
				from = o;
		for (Object *t = TheGameLogic->getFirstObject(); t && from; t = t->getNextObject())
		{
			const Real dx = t->getPosition()->x - from->getPosition()->x, dy = t->getPosition()->y - from->getPosition()->y;
			if (isThing(t, whom) && t != from && !t->isEffectivelyDead() && dx * dx + dy * dy < bestGap)
			{
				best = t;
				bestGap = dx * dx + dy * dy;
			}
		}
		fprintf(stderr, "[SELFTEST] hit %s\n", best ? "yes" : from ? "NOBODY" : "by nobody");
		if (best)
		{
			DamageInfo info;
			info.in.m_damageType = DAMAGE_ARMOR_PIERCING;
			info.in.m_deathType = DEATH_NORMAL;
			info.in.m_sourceID = from->getID();
			info.in.m_amount = x;
			best->attemptDamage(&info);
		}
	}
	else if (what == "make")			// factory unit [how many]: his first such building gets the order, sent like a click, so it works over the network
	{
		std::string shop, unit;
		Int n = 1;
		line >> shop >> unit >> n;
		const ThingTemplate *t = TheThingFactory->findTemplate(AsciiString(unit.c_str()));
		Object *o = TheGameLogic->getFirstObject();
		while (o && (o->getControllingPlayer() != ThePlayerList->getLocalPlayer() || o->isEffectivelyDead() || o->getTemplate()->getName() != shop.c_str()))
			o = o->getNextObject();
		ProductionUpdateInterface *pu = o ? o->getProductionUpdateInterface() : nullptr;
		const Int code = pu && t ? (Int)TheBuildAssistant->canMakeUnit(o, t) : -1;
		if (code == CANMAKE_OK)
		{
			GameMessage *group = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
			group->appendBooleanArgument(TRUE);
			group->appendObjectIDArgument(o->getID());
			for (Int i = 0; i < n; ++i)
			{
				GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_QUEUE_UNIT_CREATE);
				msg->appendIntegerArgument(t->getTemplateID());
				msg->appendIntegerArgument(pu->requestUniqueUnitID());
			}
		}
		fprintf(stderr, "[SELFTEST] MAKE %d %s in %s: code %d (0 = yes), money %u\n", n, unit.c_str(), shop.c_str(), code, ThePlayerList->getLocalPlayer()->getMoney()->countMoney());
	}
	else if (what == "work")			// name build plan x y | name dock target (* = nearest supplies) | name clear mine: his first such worker does a job
	{
		std::string name, job, thing;
		line >> name >> job >> thing >> x >> y;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			AIUpdateInterface *ai = o->getAIUpdateInterface();
			if (!ai || o->isEffectivelyDead() || o->getControllingPlayer() != ThePlayerList->getLocalPlayer() || o->getTemplate()->getName() != name.c_str())
				continue;
			const char *result = "nothing";
			if (job == "build")
			{
				Coord3D at;
				at.set(x, y, TheTerrainLogic->getGroundHeight(x, y));
				const ThingTemplate *plan = TheThingFactory->findTemplate(AsciiString(thing.c_str()));
				// sent like a click, so that every computer of a network match does it; what he may not do is told here
				static char why[64];
				const Int code = plan ? (Int)TheBuildAssistant->canMakeUnit(o, plan) : -1;
				const Int legal = plan ? (Int)TheBuildAssistant->isLocationLegalToBuild(&at, plan, 0.0f,
					BuildAssistant::TERRAIN_RESTRICTIONS | BuildAssistant::CLEAR_PATH | BuildAssistant::NO_OBJECT_OVERLAP | BuildAssistant::SHROUD_REVEALED, o, nullptr) : -1;
				snprintf(why, sizeof(why), "may he %d, place %d (0 = yes)", code, legal);
				result = why;
				if (code == CANMAKE_OK && legal == LBC_OK)
				{
					GameMessage *group = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
					group->appendBooleanArgument(TRUE);
					group->appendObjectIDArgument(o->getID());
					GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_DOZER_CONSTRUCT);
					msg->appendIntegerArgument(plan->getTemplateID());
					msg->appendLocationArgument(at);
					msg->appendRealArgument(0.0f);
				}
			}
			else if (job == "clear")
			{
				o->setWeaponSetFlag(WEAPONSET_MINE_CLEARING_DETAIL);
				result = "looks for mines";
			}
			Object *best = nullptr;
			Real bestGap = 1e12f;
			for (Object *t = TheGameLogic->getFirstObject(); job != "build" && t; t = t->getNextObject())
			{
				const Real dx = t->getPosition()->x - o->getPosition()->x, dy = t->getPosition()->y - o->getPosition()->y;
				if ((thing == "*" ? t->isKindOf(KINDOF_SUPPLY_SOURCE) : t->getTemplate()->getName() == thing.c_str()) && !t->isEffectivelyDead() && dx * dx + dy * dy < bestGap)
				{
					best = t;
					bestGap = dx * dx + dy * dy;
				}
			}
			if (best && job == "dock")
			{
				ai->aiDock(best, CMD_FROM_PLAYER);
				result = "carries";
			}
			else if (best && job == "clear")
				ai->aiAttackObject(best, NO_MAX_SHOTS_LIMIT, CMD_FROM_PLAYER);
			fprintf(stderr, "[SELFTEST] WORK %s %s %s: %s\n", name.c_str(), job.c_str(), thing.c_str(), result);
			break;
		}
	}
	else if (what == "carriers")		// every machine that can carry supplies: whose, where, its boxes, does it work, the money of its owner
	{
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			SupplyTruckAIInterface *truck = o->getAI() && !o->isEffectivelyDead() ? o->getAI()->getSupplyTruckAIInterface() : nullptr;
			Player *owner = truck ? o->getControllingPlayer() : nullptr;
			if (owner)
				fprintf(stderr, "[SELFTEST] CARRIER frame %u %s of %d at %.0f %.0f height %.0f: boxes %d, %s, money %u\n", TheGameLogic->getFrame(), o->getTemplate()->getName().str(), owner->getPlayerIndex(),
					o->getPosition()->x, o->getPosition()->y, o->getHeightAboveTerrain(), truck->getNumberBoxes(), truck->isCurrentlyFerryingSupplies() ? "carries" : "waits", owner->getMoney()->countMoney());
			const Object *goal = owner ? o->getAI()->getGoalObject() : nullptr;
			DockUpdateInterface *dock = goal ? const_cast<Object *>(goal)->getDockUpdateInterface() : nullptr;
			if (owner && owner == ThePlayerList->getLocalPlayer())
				fprintf(stderr, "[SELFTEST]   goal %s, state %d.%d, off %d; dock open %d, may come %d, may enter %d\n", goal ? goal->getTemplate()->getName().str() : "none", (Int)o->getAI()->getAIStateType(), (Int)o->getAI()->isMoving(),
					(Int)o->isDisabled(), dock ? (Int)dock->isDockOpen() : -1, dock ? (Int)dock->isClearToApproach(o) : -1, dock ? (Int)dock->isClearToEnter(o) : -1);
		}
	}
	else if (what == "supplies")		// [boxes [x y]]: what lies at every place with supplies; with a number so many are put there first (this computer only)
	{
		Int boxes = -1;
		line >> boxes;
		Real px, py;							// boxes x y: only the dock near this place
		const Bool one = (Bool)(bool)(line >> px >> py);
		static const NameKeyType s_dock = NAMEKEY("SupplyWarehouseDockUpdate");
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			SupplyWarehouseDockUpdate *dock = o->isKindOf(KINDOF_SUPPLY_SOURCE) ? (SupplyWarehouseDockUpdate *)o->findUpdateModule(s_dock) : nullptr;
			if (!dock)
				continue;
			if (boxes >= 0 && (!one || sqr(o->getPosition()->x - px) + sqr(o->getPosition()->y - py) < sqr(150.0f)))
				dock->setCashValue(boxes * TheGlobalData->m_baseValuePerSupplyBox);
			fprintf(stderr, "[SUPPLIES] frame %u %s %u at %.0f %.0f: %d boxes\n", TheGameLogic->getFrame(), o->getTemplate()->getName().str(), o->getID(), o->getPosition()->x, o->getPosition()->y, dock->getBoxesStored());
		}
	}
	else if (what == "signs")				// the row of upgrades under the portrait, for everything that the armies can build
		UAShop_dumpSigns();
	else if (what == "upgrade")			// object, upgrade: at once and for nothing
	{
		std::string name, up;
		line >> name >> up;
		const UpgradeTemplate *u = TheUpgradeCenter->findUpgrade(up.c_str());
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (u && o->getControllingPlayer() == ThePlayerList->getLocalPlayer() && o->getTemplate()->getName() == name.c_str())
				o->giveUpgrade(u);
	}
	else if (what == "places")			// what can be captured: whose it is, as the player at this computer knows it and in truth
		UAPlaces_dump();
	else if (what == "capture" || what == "foecapture")	// unit, name of a building on the map: his (foecapture: an enemy's) nearest such soldier captures it (upgrade given for nothing); * = it is his at once. @name = the first building of this type. "capture 0 unit name": the soldier of that slot, 60 frames after the last "until", the same frame on every computer of a network match
	{
		std::string who, name;
		line >> who >> name;
		if (!who.empty() && isdigit((unsigned char)who[0]))
		{
			const Int slot = atoi(who.c_str());
			who = name;
			line >> name;
			s_captures.push_back({ slot, who, name, s_lastUntil + 60 });
			return;
		}
		Player *me = ThePlayerList->getLocalPlayer();
		if (what == "foecapture")
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
				if (UAHud_side(ThePlayerList->getNthPlayer(i)) == 3 - UAHud_side(ThePlayerList->getLocalPlayer()))
					me = ThePlayerList->getNthPlayer(i);
		capture(me, who, name, what == "foecapture");
	}
	else if (what == "cage")				// object: all of them get the cage of the shop, without the money
	{
		std::string name;
		line >> name;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getTemplate()->getName() == name.c_str() && !o->isEffectivelyDead())
				o->uaSetCage(TRUE);
	}
	else if (what == "away")				// object: all of them are gone without a wreck, whoever owns them (the next one stands on a clean place)
	{
		std::string name;
		line >> name;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getTemplate()->getName() == name.c_str())
				TheGameLogic->destroyObject(o);
	}
	else if (what == "kill")				// object [percent] [mine|foe]: all of them die here, whoever owns them (wrecks, bridges)
	{
		std::string name, whose;
		Real left = 0.0f;					// with a number: only damaged down to that share of the health, in percent
		line >> name >> left >> whose;
		std::vector<Object *> all;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getTemplate()->getName() == name.c_str() && !o->isEffectivelyDead() && (whose.empty() || (UAHud_sideOfObject(o) == UAHud_side(ThePlayerList->getLocalPlayer())) == (whose == "mine")))
				all.push_back(o);
		for (Object *o : all)
		{
			if (left <= 0.0f)
			{
				o->kill();
				continue;
			}
			DamageInfo hit;
			hit.in.m_damageType = DAMAGE_UNRESISTABLE;
			hit.in.m_deathType = DEATH_NORMAL;
			hit.in.m_sourceID = INVALID_ID;
			hit.in.m_amount = o->getBodyModule()->getHealth() - o->getBodyModule()->getMaxHealth() * left / 100.0f;
			if (hit.in.m_amount > 0.0f)
				o->attemptDamage(&hit);
		}
		fprintf(stderr, "[SELFTEST] killed %d %s\n", (int)all.size(), name.c_str());
	}
	else if (what == "panels")			// every panel of a building or a builder: places without a button, what the shop took over, what cannot be built and why (for the player at this computer)
	{
		for (const ThingTemplate *t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate())
		{
			const CommandSet *set = t->isKindOf(KINDOF_STRUCTURE) || t->isKindOf(KINDOF_DOZER) ? TheControlBar->findCommandSet(t->friend_getCommandSetString()) : nullptr;
			if (!set)
				continue;
			std::string line;
			for (Int i = 0; i < MAX_COMMANDS_PER_SET; ++i)
			{
				const CommandButton *c = set->getCommandButton(i);
				const ThingTemplate *made = c ? c->getThingTemplate() : nullptr;
				if (!c)
				{
					line += i < 14 ? " " + std::to_string(i + 1) + ":-" : "";
					continue;
				}
				line += " " + std::to_string(i + 1) + ":" + c->getName().str();
				if (made && (made->getBuildable() == BSTATUS_NO || made->getBuildable() == BSTATUS_ONLY_BY_AI))
					line += "(NEVER)";
				for (Int k = 0; made && k < made->getPrereqCount(); ++k)
				{
					AsciiString need;
					need.translate(made->getNthPrereq(k)->getRequiresList(ThePlayerList->getLocalPlayer()));
					line += made->getNthPrereq(k)->isSatisfied(ThePlayerList->getLocalPlayer()) ? "" : need.isEmpty() ? "(NO REASON)" : "(needs)";
				}
				if (c->getUpgradeTemplate() && BitIsSet(c->getOptions(), NEED_UPGRADE) && !TheGameText->fetch(c->getUpgradeTemplate()->getDisplayNameLabel()).str()[0])
					line += "(UPGRADE WITHOUT NAME)";
			}
			fprintf(stderr, "[PANEL] %s |%s\n", t->getName().str(), line.c_str());
		}
	}
	else if (what == "effects")			// the signs of what is selected, in words
		UAEffects_print();
	else
		found = FALSE;
	if (found)
		return;

	// a second chain: MSVC takes at most 128 blocks inside each other (C1061)
	if (what == "usable")				// [rules]: every button that the army at this computer can reach: what can never be active, then a press of every power and weapon
	{
		std::string only;
		line >> only;
		UAAudit_start(only != "rules");
	}
	else if (what == "jumps")				// who jumped over the hills so far, how high, what it cost
		UAJump_print();
	if (what == "breach")			// this side (1 or 2) has taken the prize of the airfield (this computer only)
	{
		Int side = 0;
		line >> side;
		UAAirfield_breach(side);
	}
	else if (what == "status")			// name what milliseconds: fire, poison, emp, hacked, subdued, hide, lit, marked, frenzy; or shell damage from an enemy: how much comes through. All of them get it (this computer only)
	{
		std::string name, kind;
		Real much = 0.0f;
		line >> name >> kind >> much;
		const UnsignedInt frames = (UnsignedInt)(much * LOGICFRAMES_PER_SECOND / 1000.0f), now = TheGameLogic->getFrame();
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getTemplate()->getName() != name.c_str() || o->isEffectivelyDead())
				continue;
			DamageInfo hit;
			hit.in.m_amount = much;
			hit.in.m_damageType = kind == "poison" ? DAMAGE_POISON : kind == "fire" ? DAMAGE_FLAME : kind == "shell" ? DAMAGE_ARMOR_PIERCING : DAMAGE_STATUS;
			for (Int i = 0; i < ThePlayerList->getPlayerCount() && kind == "shell"; ++i)
				if (const Int side = UAHud_side(ThePlayerList->getNthPlayer(i)))
					if (side != UAHud_sideOfObject(o))
						hit.in.m_sourcePlayerMask = ThePlayerList->getNthPlayer(i)->getPlayerMask();
			const Real before = o->getBodyModule()->getHealth();
			hit.in.m_damageStatusType = kind == "hide" ? OBJECT_STATUS_RIDER8 : kind == "lit" ? OBJECT_STATUS_FAERIE_FIRE : OBJECT_STATUS_MARKED;
			if (kind == "emp" || kind == "hacked" || kind == "subdued")
				o->setDisabledUntil(kind == "emp" ? DISABLED_EMP : kind == "hacked" ? DISABLED_HACKED : DISABLED_SUBDUED, now + frames);
			else if (kind == "frenzy")
				o->doTempWeaponBonus(WEAPONBONUSCONDITION_FRENZY_TWO, frames);
			else
				o->attemptDamage(&hit);
			if (kind == "shell")
				fprintf(stderr, "[EFFECTS] %s %u: %.0f fired, %.1f lost\n", name.c_str(), (UnsignedInt)o->getID(), much, before - o->getBodyModule()->getHealth());
		}
	}
	else if (what == "blackout")		// the side of the player at this computer goes dark (this computer only)
		UABlackout_use(ThePlayerList->getLocalPlayer(), TRUE);
	else if (what == "flag")				// a flag of the map scripts, for example RzHoldWGo
	{
		std::string name;
		line >> name;
		TheScriptEngine->uaSetFlag(AsciiString(name.c_str()), TRUE);
	}
	else if (what == "select" || what == "selectany" || what == "take")		// all of his with these names | the first one of anybody | as select, and the match knows it too: needed before a click that gives an order
	{
		std::string name;
		TheInGameUI->deselectAllDrawables();
		while (line >> name)			// several names: a group of all of them
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if ((what == "selectany" || o->getControllingPlayer() == ThePlayerList->getLocalPlayer()) && o->getTemplate()->getName() == name.c_str() && o->getDrawable())
			{
				TheInGameUI->selectDrawable(o->getDrawable());
				if (what == "selectany")
					break;
			}
		if (what == "take")
		{
			GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
			msg->appendBooleanArgument(TRUE);
			for (Drawable *d : *TheInGameUI->getAllSelectedDrawables())
				if (d->getObject())
					msg->appendObjectIDArgument(d->getObject()->getID());
		}
	}
	else if (what == "voice")			// name select|move|attack: his first such thing answers as to a click, nothing is ordered
	{
		std::string name, kind;
		line >> name >> kind;
		const GameMessage::Type type = kind == "move" ? GameMessage::MSG_DO_MOVETO : kind == "attack" ? GameMessage::MSG_DO_ATTACK_OBJECT : GameMessage::MSG_CREATE_SELECTED_GROUP;
		Object *found = nullptr;
		for (Object *o = TheGameLogic->getFirstObject(); o && !found; o = o->getNextObject())
			if (o->getControllingPlayer() == ThePlayerList->getLocalPlayer() && o->getTemplate()->getName() == name.c_str() && o->getDrawable())
				found = o;
		fprintf(stderr, "[SELFTEST] voice %s %s%s\n", name.c_str(), kind.c_str(), found ? "" : ": no such thing");
		if (found)
		{
			DrawableList list;
			list.push_back(found->getDrawable());
			pickAndPlayUnitVoiceResponse(&list, type);
		}
	}
	else if (what == "say")				// events of the announcer (UA_Rz_night ...): the log tells which recordings are taken
	{
		std::string name;
		while (line >> name)
		{
			AudioEventRTS event(name.c_str());
			event.setPlayerIndex(ThePlayerList->getLocalPlayer()->getPlayerIndex());
			const Real length = TheAudio->getAudioLengthMS(&event);		// the same for both languages: scripts of the match wait for it
			TheAudio->addAudioEvent(&event);
			fprintf(stderr, "[SELFTEST] LENGTH %s %.0f\n", name.c_str(), length);
		}
	}
	else if (what == "ride")			// name, frames of the logic: tells how they drive
		line >> s_ride >> s_rideLeft;
	else if (what == "who")				// where are they, how are they
	{
		std::string name;
		line >> name;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getTemplate()->getName() == name.c_str())
			{
				const AIUpdateInterface *ai = o->getAIUpdateInterface();
				const Object *v = ai ? ai->getCurrentVictim() : nullptr;
				fprintf(stderr, "[SELFTEST] %s at %.0f %.0f %.0f health %.0f victim %s, frame %u, soft %d, spins %d, speed %.2f of %.2f\n", name.c_str(), o->getPosition()->x, o->getPosition()->y, o->getPosition()->z,
					o->getBodyModule()->getHealth(), v ? v->getTemplate()->getName().str() : "-", TheGameLogic->getFrame(),
					(int)UAMud_soft(o->getPosition()->x, o->getPosition()->y), (int)UAMud_spins(o), o->getPhysics() ? o->getPhysics()->getVelocityMagnitude() : 0.0f, ai ? ai->getCurLocomotorSpeed() : 0.0f);
			}
	}
	else if (what == "sum")				// check sum of the whole match now, to compare the two copies of a network match line by line
		fprintf(stderr, "[SELFTEST] SUM frame %u: %08X%s\n", TheGameLogic->getFrame(), TheGameLogic->getCRC(CRC_RECALC), TheNetwork && TheNetwork->sawCRCMismatch() ? ", THE COPIES DIFFER" : "");
	else if (what == "count")			// what every player owns
	{
		for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
		{
			Player *p = ThePlayerList->getNthPlayer(i);
			std::string all;
			std::map<std::string, Int> own;
			for (Object *o = TheGameLogic->getFirstObject(); p->getPlayerTemplate() && p->getPlayerTemplate()->isPlayableSide() && o; o = o->getNextObject())
				if (o->getControllingPlayer() == p && (o->isKindOf(KINDOF_STRUCTURE) || o->isKindOf(KINDOF_DOZER)) && !o->isEffectivelyDead())
					++own[std::string(o->getTemplate()->getName().str()) + (o->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) ? "(building)" : "")];
			for (const auto& a : own)
				all += " " + a.first + "x" + std::to_string(a.second);
			std::string shown;			// %ls prints nothing at all for our letters
			for (Int c = 0; c < p->getPlayerDisplayName().getLength(); ++c)
			{
				const UnsignedInt w = p->getPlayerDisplayName().getCharAt(c);
				if (w < 0x80)
					shown += (char)w;
				else if (w < 0x800)
					(shown += (char)(0xc0 | w >> 6)) += (char)(0x80 | (w & 63));
			}
			if (!all.empty())
				fprintf(stderr, "[SELFTEST] player %d %s \"%s\" $%u:%s\n", i, p->getPlayerTemplate()->getName().str(), shown.c_str(), p->getMoney()->countMoney(), all.c_str());
			if (!all.empty() && p->uaGetAI())
				UAOtaman::print(*p->uaGetAI());
		}
		std::map<std::string, Int> stands;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->isKindOf(KINDOF_STRUCTURE) && !o->isEffectivelyDead() && strncmp(o->getName().str(), "Rz", 2) == 0 && strncmp(o->getTemplate()->getName().str(), "UA_Rubizh", 9) == 0 && o->getBodyModule())
				stands[o->getName().str()] = (Int)(100.0f * o->getBodyModule()->getHealth() / o->getBodyModule()->getMaxHealth());
		std::string all;
		for (const auto& a : stands)
			all += " " + a.first.substr(2) + "=" + std::to_string(a.second);
		fprintf(stderr, "[SELFTEST] stands%s\n", all.c_str());
	}
	else if (what == "army")			// slot, army of that player, before start (the host decides, also in a network match)
	{
		Int slot = 0;
		std::string name;
		line >> slot >> name;
		for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
			if (lobby()->getSlot(slot) && ThePlayerTemplateStore->getNthPlayerTemplate(i)->getName() == name.c_str())
				lobby()->getSlot(slot)->setPlayerTemplate(i);
		lobbyChanged();
	}
	else if (what == "chair")			// seat, before start: 0 to 2 = West, 3 to 5 = East, for the player at this computer
	{
		Int seat = 0;
		line >> seat;
		fprintf(stderr, "[SELFTEST] chair %d: %d\n", seat, (Int)UALobby_sit(lobby(), lobby()->getLocalSlotNum(), seat));
		lobbyChanged();
	}
	else if (what == "level")			// slot, state (2 easy, 3 normal, 4 hard, 6 Otaman), before start
	{
		Int slot = 0, state = 0;
		line >> slot >> state;
		if (lobby()->getSlot(slot))
			lobby()->getSlot(slot)->setState((SlotState)state);
		lobbyChanged();
	}
	else if (what == "built")			// exact name of a building, whoever owns it: as if its worker had just finished it, for the words of the announcer
	{
		std::string name;
		line >> name;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getTemplate()->getName() == name.c_str() && o->getControllingPlayer())
			{
				fprintf(stderr, "[SELFTEST] built %s of player %d\n", name.c_str(), o->getControllingPlayer()->getPlayerIndex());
				o->getControllingPlayer()->onStructureConstructionComplete(nullptr, o, FALSE);
				break;
			}
	}
	else if (what == "sound")			// is the announcement of the winner still heard
		fprintf(stderr, "[SELFTEST] rain sounds %d, finale %d sounds %d frames left %d\n", (int)UAWeather_rainSounds(), (int)UAFeed_isFinale(), (int)UAFeed_finaleSounds(), (int)UAFeed_finaleFramesLeft());
	else if (what == "press")			// a button by its name in the layout
	{
		std::string name;
		line >> name;
		GameWindow *w = TheWindowManager->winGetWindowFromId(nullptr, TheNameKeyGenerator->nameToKey(AsciiString(name.c_str())));
		if (w)
			TheWindowManager->winSendSystemMsg(w->winGetOwner(), GBM_SELECTED, (WindowMsgData)w, w->winGetWindowId());
		else
			fprintf(stderr, "[SELFTEST] no button %s\n", name.c_str());
	}
	else if (what == "lose")				// he alone gives up and watches the others play on
		TheMessageStream->appendMessage(GameMessage::MSG_SELF_DESTRUCT)->appendBooleanArgument(TRUE);
	else if (what == "pause")		// as F9 in a match over the network
		UAPause_toggleRequest();
	else if (what == "returned")	// until this copy is back in a match that it has lost
		s_returning = TRUE;
	else if (what == "seconds")		// real time, also while the battle stands
	{
		Real seconds = 0.0f;
		line >> seconds;
		s_restUntil = timeGetTime() + (UnsignedInt)(seconds * 1000.0f);
	}
	else if (what == "vanish")		// this copy is gone without a word, as after a power cut: the others must go on with a bot in its place
	{
		fprintf(stderr, "[SELFTEST] vanish, frame %u\n", TheGameLogic->getFrame());
		fflush(stderr);
		std::_Exit(0);
	}
	else if (what == "fall")			// the same for a network match: 40 frames after the last "until", in the same frame on every computer
	{
		std::string name;
		line >> name;
		s_falls.push_back({ s_lastUntil + 40, name });
	}
	else if (what == "destroy")			// name given by the map: that thing is gone
	{
		std::string name;
		line >> name;
		if (Object *o = TheScriptEngine->getUnitNamed(AsciiString(name.c_str())))
		{
			if (o->getBodyModule())				// the headquarters are safe in the first minutes
				o->getBodyModule()->setIndestructible(FALSE);
			o->kill();
		}
		else
			fprintf(stderr, "[SELFTEST] no %s\n", name.c_str());
	}
	else if (what == "find")			// beginning of a name: look at the first such thing
	{
		std::string name;
		line >> name >> z;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (strncmp(o->getTemplate()->getName().str(), name.c_str(), name.size()) == 0)
			{
				fprintf(stderr, "[SELFTEST] %s at %.0f %.0f\n", o->getTemplate()->getName().str(), o->getPosition()->x, o->getPosition()->y);
				TheTacticalView->lookAt(o->getPosition());
				if (z > 0.0f)
					TheTacticalView->setZoom(z);
				break;
			}
	}
	else if (what == "staff")			// open 0/1 | charge | info | agree | send friend(0..) item | mark name (* = any enemy in sight) | ask x y; orders are sent like clicks, so they work over the network
	{
		std::string job, name;
		line >> job;
		Player *me = ThePlayerList->getLocalPlayer(), *friends[UACOALITION_FRIENDS];
		const Int side = UAHud_side(me), n = UACoalition_friends(me, friends);
		Int order = -1, a = 0, b = 0;
		Coord3D at;
		at.zero();
		if (job == "open")
		{
			line >> a;
			UAHud_staffShow(a != 0);
		}
		else if (job == "charge")		// not for network matches
			UACoalition_fill(side);
		else if (job == "agree")
			order = UACOALITION_AGREE;
		else if (job == "send")
		{
			line >> a >> b;
			if (a >= 0 && a < n)
			{
				a = friends[a]->getPlayerIndex();
				order = UACOALITION_SEND;
			}
		}
		else if (job == "ask")
		{
			line >> at.x >> at.y;
			order = UACOALITION_ASK;
		}
		else if (job == "mark")
		{
			line >> name;
			for (Object *o = TheGameLogic->getFirstObject(); o && order < 0; o = o->getNextObject())
				if ((name == "*" || strncmp(o->getTemplate()->getName().str(), name.c_str(), name.size()) == 0) && UACoalition_canMark(me, o))
				{
					a = o->getID();
					order = UACOALITION_MARK;
				}
		}
		if (order >= 0)
		{
			GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_UA_COALITION);
			msg->appendIntegerArgument(order);
			msg->appendIntegerArgument(a);
			msg->appendIntegerArgument(b);
			msg->appendLocationArgument(at);
		}
		fprintf(stderr, "[SELFTEST] STAFF %s: side %d, friends %d, order %d, charge %.3f, mark in %d, asks %d\n", job.c_str(), side, n, order,
			UACoalition_charge(me), UACoalition_markWait(me), UACoalition_asks(side, nullptr) != nullptr);
		if (job == "info")					// the machines that every player here could send
			for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
			{
				Player *p = ThePlayerList->getNthPlayer(i);
				for (Int k = 0; UAHud_side(p) != 0 && k < UACOALITION_ITEMS; ++k)
				{
					const ThingTemplate *t = UACoalition_item(p, k);
					fprintf(stderr, "[SELFTEST] STAFF player %d %s: %s %d $, may build %d\n", i, p->getPlayerTemplate()->getSide().str(), t ? t->getName().str() : "NONE",
						t ? t->calcCostToBuild(p) : 0, (int)UACoalition_canMake(p, k));
				}
			}
	}
	else if (what == "signal")			// number (UASignal.h), x y: a quick signal to the friends, sent over the network
	{
		Int kind = 0;
		Coord3D at;
		at.zero();
		line >> kind >> at.x >> at.y;
		UASignal_send(kind, at);
		fprintf(stderr, "[SELFTEST] SIGNAL %d at frame %u, wait %d\n", kind, TheGameLogic->getFrame(), UACoalition_signalWait(ThePlayerList->getLocalPlayer()));
	}
	else if (what == "table")		// 1 | 0: the table of the players (Tab)
	{
		Int on = 1;
		line >> on;
		UABoard_show(on != 0);
	}
	else if (what == "busy")		// ms, ms, every ms: a slow computer: each picture takes this long, and from time to time one much longer
		line >> s_busy >> s_hang >> s_hangEvery;
	else if (what == "straight")	// 0 | 1: the short way between two games of one network is broken, whole again
	{
		Int on = 1;
		line >> on;
		UADirect_cut(on == 0);
	}
	else if (what == "tablet")		// 1 | 0: the command tablet
	{
		line >> x;
		UATablet_show(x != 0.0f);
	}
	else if (what == "sketch")			// tool (UATablet.h), x y x y ...: draws on the tablet, sent to the friends
	{
		Int tool = 0;
		std::vector<Coord2D> at;
		Coord2D p;
		line >> tool;
		while (line >> p.x >> p.y)
			at.push_back(p);
		UATablet_place((UATabletTool)tool, at.empty() ? nullptr : &at[0], (Int)at.size());
		fprintf(stderr, "[SELFTEST] SKETCH %d, %d points, strokes known %d\n", tool, (Int)at.size(), (Int)UATablet_strokes().size());
	}
	else if (what == "tick")			// 1 | 0: hold the key left of 1 (wheel of signals) or let it go
	{
		line >> x;
		SDL_Event e;
		SDL_zero(e);
		e.type = x != 0.0f ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
		e.key.windowID = SDL_GetWindowID(TheSDL3Window);
		e.key.scancode = SDL_SCANCODE_GRAVE;
		e.key.key = SDLK_GRAVE;
		e.key.down = x != 0.0f;
		SDL_PushEvent(&e);
		s_wait = 0;
	}
	else if (what == "power" || what == "anypower")	// object, special power, x y: his first such object uses it there. "anypower": the first one of anybody, the same on every computer of a network match (put an "until" before it)
	{
		std::string name, power;
		line >> name >> power >> x >> y;
		const SpecialPowerTemplate *t = TheSpecialPowerStore->findSpecialPowerTemplate(AsciiString(power.c_str()));
		for (Object *o = TheGameLogic->getFirstObject(); o && t; o = o->getNextObject())
			if ((what == "anypower" || o->getControllingPlayer() == ThePlayerList->getLocalPlayer()) && o->getTemplate()->getName() == name.c_str())
				if (SpecialPowerModuleInterface *m = o->getSpecialPowerModule(t))
				{
					Coord3D at;
					at.set(x, y, UABridge_top(x, y));
					m->setReadyFrame(TheGameLogic->getFrame());
					m->doSpecialPowerAtLocation(&at, 0.0f, 0);
					fprintf(stderr, "[SELFTEST] power used\n");
					break;
				}
	}
	else if (what == "charged")			// exact name of an object, whoever owns it: its powers are ready now
	{
		std::string name;
		line >> name;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getTemplate()->getName() == name.c_str())
				for (BehaviorModule **m = o->getBehaviorModules(); *m; ++m)
					if (SpecialPowerModuleInterface *sp = (*m)->getSpecialPower())
						sp->setReadyFrame(TheGameLogic->getFrame());
	}
	else if (what == "follow")			// zoom: the camera goes with the bots «Отаман», 0 = stop
		line >> s_follow;
	else if (what == "slots")
	{
		for (Int k = 0; k < MAX_SLOTS; ++k)
			if (const GameSlot *g = lobby()->getSlot(k))
				fprintf(stderr, "[SELFTEST] slot %d state %d team %d start %d\n", k, (Int)g->getState(), g->getTeamNumber(), g->getStartPos());
	}
	else if (what == "seen")			// x y: does the player at this computer see this place now
	{
		line >> x >> y;
		Coord3D at;
		at.set(x, y, 0.0f);
		fprintf(stderr, "[SELFTEST] SEEN %.0f %.0f: %s\n", x, y, ThePartitionManager->getShroudStatusForPlayer(ThePlayerList->getLocalPlayer()->getPlayerIndex(), &at) == CELLSHROUD_CLEAR ? "yes" : "NO");
	}
	else if (what == "sightinfo")
		UASight_print();
	else if (what == "sight")			// 0/1, before "start": woods and hills close the view
	{
		line >> x;
		TheSkirmishGameInfo->setSight(x != 0.0f);
	}
	else if (what == "used")			// "used on" starts to count files, models and pictures; "used" writes used.txt beside the script
	{
		std::string on;
		line >> on;
		if (on == "on")
			UAUsed::On = true;
		else
			UAUsed::write((std::string(getenv("UA_SELFTEST")) + ".used").c_str());
	}
	else if (what == "cash")
	{
		Int n = 0;
		line >> n;
		Money m;
		m.setStartingCash(n);
		TheSkirmishGameInfo->setStartingCash(m);
	}
	else if (what == "purse")		// money that he has from now on, in the middle of a match (this computer only)
	{
		Int n = 0;
		line >> n;
		Money *m = ThePlayerList->getLocalPlayer()->getMoney();
		m->withdraw(m->countMoney(), FALSE);
		m->deposit(n, FALSE);
	}
	else if (what == "exp")		// exp points : experience of the own army, to see the ring round its level
	{
		Int n = 0;
		line >> n;
		ThePlayerList->getLocalPlayer()->addSkillPoints(n);
	}
	else if (what == "skills")		// this many ranks and points for the general, then every skill that can be bought
	{
		Player *me = ThePlayerList->getLocalPlayer();
		me->addSkillPoints(1000000);
		me->addSciencePurchasePoints(100);
		std::vector<AsciiString> all = TheScienceStore->friend_getScienceNames();
		for (Int pass = 0; pass < 4; ++pass)
			for (const AsciiString& name : all)
				me->attemptToPurchaseScience(TheScienceStore->friend_lookupScience(name.str()));
	}
	else if (what == "prize")
		UASuperReset_give(ThePlayerList->getLocalPlayer());
	else if (what == "mouse")			// parts of the window
	{
		line >> x >> y;
		mouse(x, y, SDL_EVENT_MOUSE_MOTION);
		s_wait = 3;
	}
	else if (what == "watch")			// what he has called in: how many fly, what came of it; watch <good>: a double click on its tile, the camera goes with it
	{
		Int good = 0;
		if (line >> good)
			for (Int i = 0; i < 2; ++i)
				UAWatch_clickGood(good);
		UAWatch_print();
	}
	else if (what == "double")			// x y: the second press of a double click, put a "click" at the same place before it
	{
		line >> x >> y;
		mouse(x, y, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, 2);
		mouse(x, y, SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, 2);
		s_wait = 6;
	}
	else if (what == "twice")			// x y: two presses at once, as a quick hand on a slow picture; on a Mac no double click is told, only two presses
	{
		line >> x >> y;
		mouse(x, y, SDL_EVENT_MOUSE_MOTION);
		for (Int i = 0; i < 2; ++i)
		{
			mouse(x, y, SDL_EVENT_MOUSE_BUTTON_DOWN);
			mouse(x, y, SDL_EVENT_MOUSE_BUTTON_UP);
		}
		s_wait = 6;
	}
	else if (what == "down")			// x y: the left button goes down there and stays, to see the pressed look
	{
		line >> x >> y;
		mouse(x, y, SDL_EVENT_MOUSE_MOTION);
		mouse(x, y, SDL_EVENT_MOUSE_BUTTON_DOWN);
		s_wait = 6;
	}
	else if (what == "bridge")			// x y on the screen: as if a bridge was clicked there, without the mouse that moves the camera
	{
		line >> x >> y;
		const ICoord2D at = { (Int)x, (Int)y };
		UABridgeHoles_click(&at);
	}
	else if (what == "click")
	{
		line >> x >> y;
		mouse(x, y, SDL_EVENT_MOUSE_MOTION);
		mouse(x, y, SDL_EVENT_MOUSE_BUTTON_DOWN);
		mouse(x, y, SDL_EVENT_MOUSE_BUTTON_UP);
		s_wait = 6;
	}
	else if (what == "order")			// x y: a click with the right button, an order where the player gives them so
	{
		line >> x >> y;
		mouse(x, y, SDL_EVENT_MOUSE_MOTION);
		mouse(x, y, SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT);
		mouse(x, y, SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_RIGHT);
		s_wait = 6;
	}
	else if (what == "talk")			// says who speaks now; "talk mute 2" and "talk hear 2" for the player of a slot
	{
		std::string job;
		Int slot = -1;
		line >> job >> slot;
		if (job == "mute" || job == "hear")
			UATalk_mute(slot, job == "mute");
		if (job == "trouble" || job == "off")		// "talk trouble 1": the plate as if this were wrong (UATalkDriver::Trouble), -1 = the truth; "talk off"
			UATalk_pretend(slot, job != "off");
		fprintf(stderr, "[SELFTEST] TALK takes part %d, letter G is ours %d, trouble %d, duck %.2f:", (int)UATalk_takesPart(), (int)UATalk_ownsLetter('g'), (int)(UATalk_trouble() != nullptr), UATalk_duck());
		for (Int i = 0; i < 8; ++i)
			fprintf(stderr, " %d%s%s%s", i, UATalk_canHear(i) ? "f" : "", UATalk_speaks(i) ? "S" : "", UATalk_isMuted(i) ? "m" : "");
		fprintf(stderr, "\n");
	}
	else if (what == "key")				// 1 | 0 down or up, 2 = pressed twice at once, then the name of the key as SDL calls it. Hold "Left Ctrl" for a few frames before the next key
	{
		std::string name;
		line >> x;
		std::getline(line >> std::ws, name);
		SDL_Event e;
		SDL_zero(e);
		e.type = x != 0.0f ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
		e.key.windowID = SDL_GetWindowID(TheSDL3Window);
		e.key.scancode = SDL_GetScancodeFromName(name.c_str());
		e.key.key = SDL_GetKeyFromScancode(e.key.scancode, SDL_KMOD_NONE, false);
		e.key.down = x != 0.0f;
		if (x == 2.0f)
			for (Int i = 0; i < 3; ++i)			// down, up, down; the last up comes below
			{
				e.type = i % 2 ? SDL_EVENT_KEY_UP : SDL_EVENT_KEY_DOWN;
				e.key.down = i % 2 == 0;
				SDL_PushEvent(&e);
				e.type = SDL_EVENT_KEY_UP;
				e.key.down = false;
			}
		SDL_PushEvent(&e);
		s_wait = 3;
	}
	else if (what == "type")			// words: come from the keyboard as text, into the field that has the focus
	{
		static std::string s_typed;		// SDL reads it later
		std::getline(line >> std::ws, s_typed);
		SDL_Event e;
		SDL_zero(e);
		e.type = SDL_EVENT_TEXT_INPUT;
		e.text.windowID = SDL_GetWindowID(TheSDL3Window);
		e.text.text = s_typed.c_str();
		SDL_PushEvent(&e);
		s_wait = 3;
	}
	else if (what == "drag")			// down | move | up, x y of the left button: placing and turning a building
	{
		std::string part;
		line >> part >> x >> y;
		mouse(x, y, SDL_EVENT_MOUSE_MOTION);
		if (part != "move")
			mouse(x, y, part == "down" ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP);
		s_wait = 6;
	}
	else if (what == "plan")			// name of a building (-: none): it hangs at the mouse and waits for a place, as after its button; then "drag move"
	{
		std::string name;
		line >> name;
		const ThingTemplate *t = name == "-" ? nullptr : TheThingFactory->findTemplate(AsciiString(name.c_str()));
		Drawable *mine = nullptr;
		for (Drawable *d = TheGameClient->firstDrawable(); d && !mine; d = d->getNextDrawable())
			if (d->getObject() && d->getObject()->getControllingPlayer() == ThePlayerList->getLocalPlayer() && d->isKindOf(KINDOF_STRUCTURE))
				mine = d;
		TheInGameUI->placeBuildAvailable(t, mine);
		s_wait = 6;
	}
	else if (what == "bars")			// 1: health bars above all troops, 0: only the chosen and the hurt; for this run
	{
		line >> x;
		UABars_setAlways(x != 0.0f, nullptr);
	}
	else if (what == "earnas")				// 0 to 2: earnings over the battle with the sign of this side, and they stay for a picture
	{
		line >> x;
		UAEarn_test((Int)x, TRUE);
	}
	else if (what == "earn")				// x y money experience: as if the player here had earned it there (this computer only)
	{
		Real money = 0.0f, points = 0.0f;
		line >> x >> y >> money >> points;
		Coord3D at = { x, y, TheTerrainLogic->getGroundHeight(x, y) };
		UnicodeString sum;
		sum.format(money < 0.0f ? L"-$%d" : L"+$%d", abs((Int)money));
		if (money != 0.0f)
			UAEarn_text(sum, at, ThePlayerList->getLocalPlayer()->getPlayerColor());
		if (points > 0.0f)
			UAEarn_experience((Int)points, at);
	}
	else if (what == "barsheet")			// 1: every state of the health bars beside each other
	{
		line >> x;
		UABars_showSheet(x != 0.0f);
	}
	else if (what == "wound")			// x y share: the machine nearest to this place keeps so much of its health, its armour is printed (this computer only)
	{
		line >> x >> y >> z;
		Object *best = nullptr;
		Real closest = 1.0e9f;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
		{
			const Real dx = o->getPosition()->x - x, dy = o->getPosition()->y - y;
			if (UABars_troopOf(o) != UATROOP_NONE && dx * dx + dy * dy < closest)
			{
				closest = dx * dx + dy * dy;
				best = o;
			}
		}
		if (best)
		{
			DamageInfo hit;
			hit.in.m_damageType = DAMAGE_UNRESISTABLE;
			hit.in.m_deathType = DEATH_NORMAL;
			hit.in.m_sourceID = INVALID_ID;
			hit.in.m_amount = best->getBodyModule()->getHealth() - best->getBodyModule()->getMaxHealth() * z;
			if (hit.in.m_amount > 0.0f)
				best->attemptDamage(&hit);
			fprintf(stderr, "[SELFTEST] WOUND %s armour %d health %.0f of %.0f\n", best->getTemplate()->getName().str(), UAHud_armour(best), best->getBodyModule()->getHealth(), best->getBodyModule()->getMaxHealth());
		}
	}
	else if (what == "jump")			// x y, drawn frames: the jump of a double press or of the minimap, printed like "pan"
	{
		Int frames = 40;
		line >> x >> y >> frames;
		Coord3D to;
		to.set(x, y, 0.0f);
		s_panKey = 0;
		s_panHold = 0;
		s_panLeft = max(1, frames);
		s_panFrom = TheTacticalView->getPosition();
		UACamera_go(&to);
	}
	else if (what == "where")			// middle of the picture and the place under the mouse at x y (parts of the window)
	{
		line >> x >> y;
		ICoord2D at;
		at.x = x * TheDisplay->getWidth();
		at.y = y * TheDisplay->getHeight();
		const Coord3D pos = TheTacticalView->getPosition();
		Coord3D under;
		under.zero();
		TheTacticalView->screenToWorldAtZ(&at, &under, pos.z);
		fprintf(stderr, "[SELFTEST] WHERE middle %.0f %.0f, under the mouse %.0f %.0f, height %.0f\n", pos.x, pos.y, under.x, under.y,
			TheTacticalView->getHeightAboveGround());
	}
	else if (what == "wheel")			// notches, up = closer, then x y of the mouse
	{
		int w = 0, h = 0;
		SDL_GetWindowSize(TheSDL3Window, &w, &h);
		line >> z >> x >> y;
		SDL_Event e;
		SDL_zero(e);
		e.type = SDL_EVENT_MOUSE_WHEEL;
		e.wheel.windowID = SDL_GetWindowID(TheSDL3Window);
		e.wheel.y = z;
		e.wheel.mouse_x = x * w;
		e.wheel.mouse_y = y * h;
		SDL_PushEvent(&e);
		s_wait = 6;
	}
	else if (what == "alt")				// 1 | 0: hold the Alt key or let it go, as from the keyboard
	{
		line >> x;
		SDL_Event e;
		SDL_zero(e);
		e.type = x != 0.0f ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
		e.key.windowID = SDL_GetWindowID(TheSDL3Window);
		e.key.scancode = SDL_SCANCODE_LALT;
		e.key.key = SDLK_LALT;
		e.key.mod = x != 0.0f ? SDL_KMOD_LALT : SDL_KMOD_NONE;
		e.key.down = x != 0.0f;
		SDL_PushEvent(&e);
		s_wait = 6;
	}
	else if (what == "turn")			// down | up of the wheel button at x y; angle = print where the camera looks
	{
		std::string part;
		line >> part;
		if (part == "angle")
			fprintf(stderr, "[SELFTEST] camera angle %.3f pitch %.3f\n", TheTacticalView->getAngle(), TheTacticalView->getPitch());
		else if (part == "keys")
		{
			TheMessageStream->appendMessage(GameMessage::MSG_META_BEGIN_CAMERA_ROTATE_LEFT);
			TheMessageStream->appendMessage(GameMessage::MSG_META_ALT_CAMERA_ROTATE_RIGHT);
		}
		else
		{
			line >> x >> y;
			mouse(x, y, SDL_EVENT_MOUSE_MOTION);
			mouse(x, y, part == "down" ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_MIDDLE);
		}
		s_wait = 6;
	}
	else if (what == "announce")		// number of the announcement (UAAnnounce.cpp), at once
	{
		line >> x;
		UAAnnounce_test((Int)x);
	}
	else if (what == "guide")			// ask 1/2 | page n | close | battle 1/2 | step n | hint n (UAGuide.cpp)
	{
		std::string part;
		Int n = 0;
		line >> part >> n;
		UAGuide_test(part.c_str(), n);
	}
	else if (what == "skin")				// faction, number of the look (UASkin.h): chosen, whether earned or not; in a match alone the machines change at once
	{
		std::string faction;
		Int look = 0;
		line >> faction >> look;
		UASkin_testAll();
		UASkin_choose(AsciiString(faction.c_str()), look);
		if (TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() && !TheGameLogic->isInMultiplayerGame())
			UASkin_set(ThePlayerList->getLocalPlayer(), look);		// at once; a match tells its look only at the start
	}
	else if (what == "armory")			// army 0..7, kind 0..4, place, weather 0..4, turn in degrees, zoom 0.6..2.4 if wanted (UAArmory.cpp)
	{
		Int army = 0, kind = 0, place = 0, weather = 0;
		Real turn = 0.0f;
		line >> army >> kind >> place >> weather >> turn;
		Real zoom = 1.0f;
		if (!(line >> zoom))
			zoom = 1.0f;
		UAArmory_test(army, kind, place, weather, turn, zoom);
	}
	else if (what == "empty")			// 1: the hall without its machine, 0: as ever
	{
		line >> x;
		UASelfTest_empty = x != 0;
	}
	else if (what == "cam")				// picture, angle, pitch, field of view, x, y, zoom: the camera of the next films goes softly through these keys; "cam off"
	{
		FilmKey k;
		if (!(line >> k.at))
			s_keys.clear();
		else
		{
			for (Real &v : k.v)
				line >> v;
			s_keys.push_back(k);
		}
		if (s_keys.size() == 1)
			filmCamera(0.0f, 0.0f);
	}
	else if (what == "track")			// beginning of a name: x y of the keys count from the first such machine; "track" alone: from the map
	{
		s_track.clear();
		line >> s_track;
		s_trackFresh = TRUE;
	}
	else if (what == "during")			// number, order: in the next film after so many pictures
	{
		Int after = 0;
		std::string order;
		line >> after;
		std::getline(line >> std::ws, order);
		s_during.push_back(std::make_pair(after, order));
	}
	else if (what == "rate")			// number: from now on so many pictures for a second of the match, in the middle of a film
	{
		line >> x;
		FramePacer::UA_Step = 1.0f / max(30.0f, x);
		W3DShroud::s_uaFogStep = FramePacer::UA_Step;
	}
	else if (what == "clip")			// number: so many frames in a row as pictures, one frame of the logic each. 60 a second make a film at double speed
	{
		line >> s_clip;
		s_filmed = 0;
		W3DShroud::s_uaFogStep = 1.0f / 60.0f;
		TheFramePacer->enableLogicTimeScale(FALSE);
	}
	else if (what == "film")			// number: so many pictures of a sixtieth of a second each, two for every frame of the logic: what turns or flies is as smooth as on the screen
	{
		line >> s_clip;
		s_filmed = 0;
		if (!(line >> x) || x < 30.0f)		// a second number: pictures for a second of the match, 30 to any
			x = 60.0f;
		W3DShroud::s_uaFogStep = 1.0f / x;
		FramePacer::UA_Step = 1.0f / x;
		TheFramePacer->setLogicTimeScaleFps(30);
		TheFramePacer->enableLogicTimeScale(TRUE);
	}
	else if (what == "crew" || what == "uncrew")	// crew man bus: all his soldiers of this kind get into his machine; uncrew bus: everybody out
	{
		std::string man, bus;
		if (what == "crew")
			line >> man;
		line >> bus;
		Object *where = nullptr;
		for (Object *o = TheGameLogic->getFirstObject(); o && !where; o = o->getNextObject())
			if (o->getControllingPlayer() == ThePlayerList->getLocalPlayer() && o->getTemplate()->getName() == bus.c_str() && o->getAIUpdateInterface())
				where = o;
		Int men = 0;
		if (where)		// as orders, so it is the same on every computer of a network match
		{
			GameMessage *group = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
			group->appendBooleanArgument(TRUE);
			if (what == "uncrew")
				group->appendObjectIDArgument(where->getID());
			for (Object *o = TheGameLogic->getFirstObject(); o && what == "crew"; o = o->getNextObject())
				if (o->getControllingPlayer() == where->getControllingPlayer() && o->getTemplate()->getName() == man.c_str() && !o->getContainedBy() && o->getAIUpdateInterface())
				{
					group->appendObjectIDArgument(o->getID());
					++men;
				}
			GameMessage *order = TheMessageStream->appendMessage(what == "crew" ? GameMessage::MSG_ENTER : GameMessage::MSG_EVACUATE);
			if (what == "crew")
			{
				order->appendObjectIDArgument(INVALID_ID);
				order->appendObjectIDArgument(where->getID());
			}
		}
		fprintf(stderr, "[SELFTEST] %s %s: %d go, %d inside\n", what.c_str(), bus.c_str(), men, where && where->getContain() ? (int)where->getContain()->getContainCount() : -1);
	}
	else if (what == "board")			// passenger, helicopter: his first such soldier goes in, so the helicopter lands for him (this computer only)
	{
		std::string man, bus;
		line >> man >> bus;
		Object *who = nullptr, *where = nullptr;
		for (Object *o = TheGameLogic->getFirstObject(); o; o = o->getNextObject())
			if (o->getControllingPlayer() == ThePlayerList->getLocalPlayer())
			{
				if (!who && o->getTemplate()->getName() == man.c_str() && !o->getContainedBy())
					who = o;
				if (!where && o->getTemplate()->getName() == bus.c_str())
					where = o;
			}
		if (who && where && who->getAIUpdateInterface())
			who->getAIUpdateInterface()->aiEnter(where, CMD_FROM_PLAYER);
		fprintf(stderr, "[SELFTEST] board %s\n", who && where ? "goes" : "nobody or nothing there");
	}
	else if (what == "beside")			// zoom x y: in the next clips the camera goes along with the middle of my infantry near this place, 0 = it stands
	{
		s_middle.zero();
		line >> s_beside >> s_middle.x >> s_middle.y;
	}
	else if (what == "glide")			// x y zoom, step of each for every picture: how the camera goes in the next clips; "glide 0 0 0": it stands
	{
		for (Real &g : s_glide)
			g = 0.0f;
		for (Real &g : s_glide)
			line >> g;
		if (s_glide[2] > 0.0f)
		{
			Coord3D at;
			at.set(s_glide[0], s_glide[1], 0.0f);
			TheTacticalView->lookAt(&at);
			TheTacticalView->setZoom(s_glide[2]);
		}
	}
	else if (what == "fog")				// 1: as it is, 0: the fog of the stock game, to compare
	{
		line >> x;
		W3DShroud::s_uaPlainFog = x == 0;
	}
	else if (what == "shot")
	{
		UASelfTest_shot = -(++s_shots);
		s_wait = 3;
	}
	else if (what == "puffs")			// all smoke, dust and fire in the match now: kind, how many clouds, how many pieces
	{
		std::map<std::string, std::pair<Int, Int>> kinds;
		for (ParticleSystem *system : TheParticleSystemManager->getAllParticleSystems())
			if (system && system->getTemplate())
			{
				std::pair<Int, Int>& kind = kinds[system->getTemplate()->getName().str()];
				++kind.first;
				for (Particle *p = system->getFirstParticle(); p; p = p->m_systemNext)
					++kind.second;
			}
		for (const auto& kind : kinds)
			fprintf(stderr, "[SELFTEST] PUFFS %s: %d, %d\n", kind.first.c_str(), kind.second.first, kind.second.second);
	}
	else if (what == "series")			// how many: pictures that go on by themselves, for the loading screens
	{
		Int every = 0;
		line >> UASelfTest_series >> every;
		if (every > 0)
			UASelfTest_every = every;
	}
	else if (what == "speed")			// first call starts the clock, the next one prints
	{
		const Uint64 now = SDL_GetTicksNS();
		if (s_speedFrom)
			fprintf(stderr, "[SELFTEST] SPEED %.2f ms a frame\n", (now - s_speedFrom) / 1e6 / max(1, s_drawn));
#ifdef __APPLE__
		task_vm_info_data_t mem;
		mach_msg_type_number_t words = TASK_VM_INFO_COUNT;
		if (task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&mem, &words) == KERN_SUCCESS)
			fprintf(stderr, "[SELFTEST] MEMORY %d MB, most so far %d MB\n", (int)(mem.phys_footprint >> 20), (int)(mem.ledger_phys_footprint_peak >> 20));
#endif
		s_speedFrom = now;
		s_drawn = 0;
	}
	else if (what == "heat")			// first call starts the count of where the units are, the next ones print it (tools/map_heat.py draws it)
	{
		if (s_heatOn)
			printHeat();
		s_heatOn = TRUE;
	}
	else if (what == "height")			// wanted height of the camera over the ground, its limits and the real one
		fprintf(stderr, "[SELFTEST] HEIGHT %.0f (%.0f to %.0f), camera over the ground %.0f\n", TheTacticalView->getHeightAboveGround(),
			TheTacticalView->getMinHeightAboveGround(), TheTacticalView->getMaxHeightAboveGround(), TheTacticalView->getCurrentHeightAboveGround());
	else if (what == "bookmark")		// save | go: place of the camera, like Ctrl+F1 and F1
	{
		std::string part;
		line >> part;
		TheMessageStream->appendMessage(part == "save" ? GameMessage::MSG_META_SAVE_VIEW1 : GameMessage::MSG_META_VIEW_VIEW1);
		s_wait = 6;
	}
	else if (what == "breath")			// 0 to 100: the camera floats by itself, off in a self-test unless asked for
	{
		line >> x;
		OptionPreferences pref;			// not written
		UASettings_setBreath(pref, (Int)x);
	}
	else if (what == "smooth")			// 0: turrets, wheels, rockets, debris in the thirty steps of the match as before, 1: between them
	{
		line >> x;
		FramePacer::UA_Smooth = x != 0.0f;
	}
	else if (what == "steady")			// rate: from here count how evenly everything moves, so many pictures for a second of the match; 0: print it
	{
		line >> x;
		s_steady = x > 0.0f;
		FramePacer::UA_Step = s_steady ? 1.0f / x : 0.0f;
		TheFramePacer->setLogicTimeScaleFps(30);
		TheFramePacer->enableLogicTimeScale(TRUE);
		for (const auto &e : s_even)
			fprintf(stderr, "[SELFTEST] STEADY %s: %.3f (way %.1f), worst %.3f %s at %u\n", e.first.c_str(), e.second.way > 0.0 ? e.second.change / e.second.way : 0.0, e.second.way, e.second.worst, e.second.who.c_str(), e.second.when);
		s_even.clear();
		s_went.clear();
	}
	else if (what == "stand")			// 0: machines on wheels take the slope of the one point under their middle as before, 1: of the ground under the wheels
	{
		line >> x;
		UARide_onWheels = x != 0.0f;
	}
	else if (what == "wheels")			// 1: from here look how high the axles are above the ground, 0: print it
	{
		line >> x;
		s_wheels = x != 0.0f;
		for (const auto &a : s_axles)
			fprintf(stderr, "[SELFTEST] WHEELS %s: %.2f on average, %.2f %% below 1, lowest %.2f at %u, highest %.2f\n", a.first.c_str(), a.second.sum / a.second.count, 100.0f * a.second.deep / a.second.count, a.second.low, a.second.when, a.second.high);
		s_axles.clear();
	}
	else if (what == "smoothcam")		// 0/1: the stock camera or ours
	{
		line >> x;
		UACamera::s_on = x != 0.0f;
	}
	else if (what == "pan")				// up | down | left | right | in | out, drawn frames: hold an arrow key or turn the wheel, print how even it was
	{
		std::string dir;
		Int frames = 90;
		line >> dir >> frames;
		s_panKey = dir == "up" ? KEY_UP : dir == "down" ? KEY_DOWN : dir == "left" ? KEY_LEFT : dir == "right" ? KEY_RIGHT : 0;
		if (s_panKey)
			panKey(TRUE);
		else
			TheTacticalView->userZoom(dir == "in" ? -60.0f : 60.0f);
		s_panHold = 60;							// the roll-out is measured too
		s_panLeft = max(1, frames) + s_panHold;
		s_panFrom = TheTacticalView->getPosition();
	}
	else if (what == "memory")		// what takes the memory now, into the log
		UAMemoryList_print();
	else if (what == "leave")			// a key for the start of the game or the picture at the end of a match
		UAMoment_press();
	else if (what == "replay")			// the bar of a replay: pause | speed n | jump seconds (the script goes on when it is done) | go seconds (it goes on at once) | eye -1 all, -2 West, -3 East, player | leave | state
	{
		std::string word;
		Real value = 0.0f;
		line >> word >> value;
		UAReplay_test(word == "go" ? "jump" : word.c_str(), value);
		s_replayWait = word == "jump";
	}
	else if (what == "sandbox")		// open (from the menu) | place template side count x y degrees | start | pause | again | leave ... see UASandboxBar.h
	{
		std::string rest;
		std::getline(line, rest);
		UASandbox_test(rest.c_str());
	}
	else if (what == "page")				// -1 "Play", 0 and more a battle of "My battles", -2 the replay of the first one
	{
		Int page = 0;
		line >> page;
		UAMenu_test(page);
		s_wait = 10;
	}
	else if (what == "front")			// scene of the main screen: 1 victory West, 2 victory East, 3 defeat West, 4 defeat East, 0 by the last battle
	{
		Int scene = 0;
		line >> scene;
		UAFront_test(scene);
	}
	else if (what == "moment")			// -1 off, 0 start of the game, 1 victory West, 2 victory East, 3 defeat West, 4 defeat East; second
	{
		Int kind = -1;
		Real second = 0.0f;
		line >> kind >> second;
		UAMoment_test(kind, second);
	}
	else if (what == "exit")				// out of the match as from its menu: the score screen follows
		TheGameLogic->exitGame();
	else if (what == "quit")
		s_next = s_lines.size();
}
