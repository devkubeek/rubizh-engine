// UA build: the video report of a strike, the part that draws the world. See GameClient/UAReport.h.
//
// A second view of the world would be dear, so it is small and plain: a picture of about 440x330, no shadows, no grass, no light of our own,
// at most thirty times a second and only for the few seconds of a report. The land exists only round the main camera, so the report has a
// piece of its own round the target (HeightMap.cpp, W3DRoadBuffer.cpp); it is made in small steps while the drone is still on its way.

#include "W3DDevice/GameClient/UAReportView.h"

#include "Common/GlobalData.h"
#include "Common/UASpike.h"
#include "GameClient/Display.h"
#include "GameClient/Image.h"
#include "GameClient/UAHud.h"
#include "GameClient/UAReport.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UAWeather.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/UAWarm.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DPostProcess.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "WW3D2/camera.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/shader.h"
#include "WW3D2/texture.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace
{
	CameraClass *s_camera = nullptr;
	Image *s_image = nullptr;
	Bool s_aimed = FALSE;
	Real s_x = 0.0f, s_y = 0.0f;
	Int s_wide = 0, s_high = 0;			///< of the window, known since it was drawn for the first time

	Bool draw( const IRegion2D& place )
	{
		TextureClass *const texture = TheW3DPostProcess ? TheW3DPostProcess->report() : nullptr;
		if (!texture)
			return FALSE;
		if (!s_image)
		{
			s_image = newInstance(Image);
			s_image->setName("UA_StrikeReport");
			s_image->setStatus(IMAGE_STATUS_RAW_TEXTURE);
			Region2D all;
			all.lo.x = all.lo.y = 0.0f;
			all.hi.x = all.hi.y = 1.0f;
			s_image->setUV(&all);
		}
		s_image->setTextureWidth(s_wide);
		s_image->setTextureHeight(s_high);
		ICoord2D size;
		size.x = s_wide; size.y = s_high;
		s_image->setImageSize(&size);
		s_image->setRawTextureData(texture);
		TheDisplay->drawImage(s_image, place.lo.x, place.lo.y, place.hi.x, place.hi.y, GameMakeColor(255, 255, 255, 255), Display::DRAW_IMAGE_SOLID);
		TheDisplay->flush();
		return TRUE;
	}

	void look( const UAReportShot& shot, Real shape )
	{
		if (!s_camera)
			s_camera = NEW_REF( CameraClass, () );
		// W3D: the camera looks along -z, x is to the right, y is up
		Vector3 back(shot.eye.x - shot.look.x, shot.eye.y - shot.look.y, shot.eye.z - shot.look.z);
		back.Normalize();
		Vector3 right;
		Vector3::Cross_Product(Vector3(0.0f, 0.0f, 1.0f), back, &right);
		if (right.Length() < 0.01f)
			right.Set(1.0f, 0.0f, 0.0f);
		right.Normalize();
		Vector3 up;
		Vector3::Cross_Product(back, right, &up);
		const Real c = cosf(shot.roll), s = sinf(shot.roll);
		const Vector3 r = right * c + up * s, u = up * c - right * s;
		s_camera->Set_Transform(Matrix3D(r, u, back, Vector3(shot.eye.x, shot.eye.y, shot.eye.z)));
		s_camera->Set_View_Plane(2.0f * atanf(shot.wide), 2.0f * atanf(shot.wide / shape));
		s_camera->Set_Viewport(Vector2(0.0f, 0.0f), Vector2(1.0f, 1.0f));
		s_camera->Set_Clip_Planes(1.0f, 900.0f);
	}

	/// the world from the camera of the report into the picture of the report
	Bool drawWorld( RTS3DScene *scene, Real water, const UAReportShot& shot, Real night, Real rain, Int *things )
	{
		const Real grey = 1.0f - 0.35f * rain;
		const auto part = [night, grey]( Real day, Real dark ) { return (unsigned int)(255.0f * (day + (dark - day) * night) * grey); };
		if (!TheW3DPostProcess->beginReport(s_wide, s_high, 0xff000000u | part(0.66f, 0.08f) << 16 | part(0.70f, 0.10f) << 8 | part(0.72f, 0.14f)))
			return FALSE;
		look(shot, (Real)s_wide / s_high);
		s_camera->Set_User_Data(scene);
		s_camera->Apply();
		D3DVIEWPORT8 whole = { 0, 0, (DWORD)(s_wide * 4 / 3), (DWORD)(s_high * 4 / 3), 0.0f, 1.0f };
		DX8Wrapper::Set_Viewport(&whole);
		DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, TRUE);
		DX8Wrapper::Set_DX8_Render_State(D3DRS_ZWRITEENABLE, TRUE);
		DX8Wrapper::Set_DX8_Render_State(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
		DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE, 0x7);
		*things = scene->uaDrawReport(*s_camera, water, shot.own, Vector3(shot.target.x, shot.target.y, shot.target.z), shot.round);
		TheW3DPostProcess->endReport();
		DX8Wrapper::Invalidate_Cached_Render_States();
		ShaderClass::Invalidate();
		return TRUE;
	}

	/// the lens, the noise and the torn lines over it
	void drawSignal( const UAReportShot& shot, Real night )
	{
		W3DPostProcess::ReportLook as;
		as.bad = shot.bad;
		as.snow = shot.snow;
		as.lens = shot.drone ? 1.0f : 0.35f;
		as.gain = 1.10f + 3.2f * night;
		as.grey = (shot.drone ? 0.45f : 0.25f) + 0.55f * night;		// at night such cameras see in grey
		if (as.grey > 1.0f)
			as.grey = 1.0f;
		as.seed = (Real)(TheGameLogic->getFrame() % 997u) * 0.0137f;
		TheW3DPostProcess->reportAgain(as);
		DX8Wrapper::Invalidate_Cached_Render_States();
		ShaderClass::Invalidate();
	}

	/// Below the load screen: a report that nobody sees. The graphics card gets its programs now, the first strike of a match does not halt the game.
	void rehearse( RTS3DScene *scene, Real water )
	{
		// the weather of the match has not begun yet, so the name of the map tells
		AsciiString map = TheGlobalData->m_mapName;
		map.toLower();
		if (!UALook_on(UALOOK_REPORT) || !strstr(map.str(), "ua rubizh 2") || !TheTacticalView || !TheTerrainLogic)
			return;
		Real wide = 0.0f, high = 0.0f;
		UAReport_size(&wide, &high);
		s_wide = (Int)(wide * UAHud_barScale());
		s_high = (Int)(high * UAHud_barScale());
		UAReportShot shot;
		memset(&shot, 0, sizeof(shot));
		shot.look = TheTacticalView->getPosition();
		shot.look.z = TheTerrainLogic->getGroundHeight(shot.look.x, shot.look.y);
		shot.target = shot.eye = shot.look;
		shot.eye.x -= 150.0f;
		shot.eye.z += 60.0f;
		shot.wide = 1.0f;
		shot.round = 10.0f;
		shot.drone = TRUE;
		shot.own = INVALID_ID;
		s_aimed = TRUE;				// the next picture without a report puts the land away
		s_x = shot.look.x;
		s_y = shot.look.y;
		TheTerrainRenderObject->uaReportAim(s_x, s_y);
		TheTerrainRenderObject->uaReportBuild(16);
		Real night = 0.0f, rain = 0.0f;
		UAWeather_look(&night, &rain);
		Int things = 0;
		const UnsignedInt begun = timeGetTime();
		if (!drawWorld(scene, water, shot, night, rain, &things))
			return;
		drawSignal(shot, night);
		if (UASelfTest_on())
			fprintf(stderr, "[REPORT] rehearsal below the load screen: %d things, %u ms\n", things, (unsigned)(timeGetTime() - begun));
	}
}

void uaReportViewInit() { g_uaReportDraw = draw; }

void uaReportViewOver()
{
	REF_PTR_RELEASE(s_camera);
	s_aimed = FALSE;
	if (s_image)
	{
		s_image->setRawTextureData(nullptr);
		deleteInstance(s_image);
		s_image = nullptr;
	}
}

void uaReportView( RTS3DScene *scene, float water )
{
	if (!TheW3DPostProcess || !TheTerrainRenderObject || !scene)
		return;
	if (UAWarm_sceneBelow())
	{
		rehearse(scene, water);
		return;
	}
	Coord3D middle;
	if (!UAReport_ground(&middle))
	{
		if (s_aimed)
			TheTerrainRenderObject->uaReportOver();
		s_aimed = FALSE;
		return;
	}
	if (!s_aimed || fabsf(middle.x - s_x) > 220.0f || fabsf(middle.y - s_y) > 220.0f)
	{
		s_aimed = TRUE;
		s_x = middle.x;
		s_y = middle.y;
		TheTerrainRenderObject->uaReportAim(s_x, s_y);
	}
	TheTerrainRenderObject->uaReportBuild(1);
	UAReportShot shot;
	if (!UAReport_shot(&shot))
		return;
	IRegion2D place;
	if (!UAReport_place(&place))
		return;
	s_wide = place.hi.x - place.lo.x;
	s_high = place.hi.y - place.lo.y;
	const UnsignedInt begun = timeGetTime();
	static UASpike::Tally s_tally;
	UASpike spike("video report", 8.0, &s_tally);
	Real night = 0.0f, rain = 0.0f;
	UAWeather_look(&night, &rain);
	Int things = 0;
	if (shot.world && !drawWorld(scene, water, shot, night, rain, &things))
		return;
	drawSignal(shot, night);
	if (shot.world && UASelfTest_on() && TheGameLogic->getFrame() % 10 == 0)
		fprintf(stderr, "[REPORT] frame %u: %d things, %u ms\n", TheGameLogic->getFrame(), things, (unsigned)(timeGetTime() - begun));
}
