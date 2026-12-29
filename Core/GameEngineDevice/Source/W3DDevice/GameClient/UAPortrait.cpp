// UA build: the living portrait, see GameClient/UAPortrait.h.
//
// Nothing is prepared for it: the models that stand on the map at this moment are copied (they share meshes and textures with them), so the
// cage, the jammer, a bought gun, the paint of the army and the damage are always right. Every picture takes over what the machine does:
// turret, recoil, wheels, tracks, the flash of the gun. What is added is only for the eye: the look around of a turret that has nothing to
// do, the engine, the sway of the camera, a jolt for a shot or a hit.
//
// A man is another matter: the light men of the map are made for a few pixels. He has pictures of his detailed model in the light of each
// weather (tools/portrait/men.py), laid over a net that breathes, shifts its weight and turns its head. Without them his model stands there.

#include "W3DDevice/GameClient/UAPortrait.h"

#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Display.h"
#include "GameClient/Drawable.h"
#include "GameClient/Image.h"
#include "GameClient/UAPortrait.h"
#include "GameClient/UASelfTest.h"
#include "GameClient/UAWeather.h"
#include "GameLogic/AI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "W3DDevice/GameClient/UARotors.h"
#include "W3DDevice/GameClient/UARunningGear.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/W3DPostProcess.h"
#include "WW3D2/camera.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/dynamesh.h"
#include "WW3D2/hanim.h"
#include "WW3D2/hlod.h"
#include "WW3D2/light.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/rendobj.h"
#include "WW3D2/scene.h"
#include "WW3D2/shader.h"
#include "WW3D2/texture.h"
#include "WW3D2/vertmaterial.h"
#include "WW3D2/ww3d.h"

#include <algorithm>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <string.h>
#include <vector>

namespace
{
	struct Rgb { Real r, g, b; };
	enum Mood { DAY, EVENING, NIGHT, RAIN, FOG, MOODS };
	/// the lights of each weather: from everywhere, the sun from the front, the edge from behind
	struct Light { const char *name; Rgb around, sun, edge; };
	const Light LIGHTS[MOODS] =
	{
		{ "Day",     { 0.42f, 0.45f, 0.51f }, { 1.42f, 1.24f, 0.96f }, { 0.85f, 0.95f, 1.10f } },
		{ "Evening", { 0.38f, 0.33f, 0.36f }, { 1.22f, 0.86f, 0.56f }, { 1.60f, 0.92f, 0.42f } },
		{ "Night",   { 0.32f, 0.37f, 0.48f }, { 0.44f, 0.50f, 0.64f }, { 1.05f, 0.66f, 0.34f } },
		{ "Rain",    { 0.42f, 0.45f, 0.49f }, { 0.52f, 0.55f, 0.58f }, { 0.72f, 0.82f, 0.92f } },
		{ "Fog",     { 0.48f, 0.49f, 0.50f }, { 0.50f, 0.50f, 0.48f }, { 0.70f, 0.72f, 0.74f } },
	};
	const Real HORIZON = 0.36f, YARD_HORIZON = 0.27f, HALL_SHAPE = 1.88f;		// of the pictures of the hall and the yard, see tools/portrait/backs.py and yard.py
	const Real HALF = 0.17f;			// half the angle of the camera, up and down
	const Real MIN_STEP = 1.0f / 65.0f;	// not more pictures a second than this: the bar is redrawn far more often on a fast display

	/// one model of it. bone: on which bone of the first one it sits, 0 = on the machine itself
	struct Piece
	{
		RenderObjClass *from, *copy;	// from: only compared with, never used after the picture in which it was found
		const ModelConditionInfo *state;
		const Object *owner;
		Int bone;
		Matrix3D at;
		std::string name;
	};
	struct Found { RenderObjClass *model; const ModelConditionInfo *state; const Object *owner; Int bone; };

	std::vector<Piece> s_pieces;
	SimpleSceneClass *s_scene = nullptr, *s_plain = nullptr;
	LightClass *s_sun = nullptr, *s_edge = nullptr;
	CameraClass *s_camera = nullptr;
	Image *s_image = nullptr;
	UATracks *s_tracks = nullptr;

	ObjectID s_who = INVALID_ID;
	Real s_clock = 0.0f, s_since = 0.0f;		// seconds; since: when this one was selected
	UnsignedInt s_ticks = 0, s_frame = 0, s_shot = 0;
	Real s_health = 0.0f, s_hit = 0.0f, s_kick = 0.0f, s_way = 0.0f, s_speed = 0.0f, s_free = 0.0f;
	Real s_yaw = 0.0f;
	/// the frame that holds it, in units of the model: middle and half the size of what has to be seen
	struct Frame { Real side, up, wide, high, deep; } s_view, s_wanted;

	enum Kind { GROUND, FLIES, MAN, BUILDING };
	Kind s_kind = GROUND;

	/// A man near the camera does not repeat what the man on the map does: a run or an aimed gun, seen from the waist up, only looks like
	/// jerking. He stands at ease in the first picture of his clip STA and is moved bone by bone: breath, weight, now and then a look aside.
	enum { HIPS, LOW_BACK, BACK, CHEST, NECK, HEAD, LEFT, RIGHT, GUN, MAN_BONES };
	const char *const MAN_NAMES[MAN_BONES] = { "hips", "spine.001", "spine.002", "spine.003", "neck", "head", "shoulder.L", "shoulder.R", "GUN" };
	struct Man
	{
		Bool stands;					// FALSE: not one of our men (a crew, an old model), he does what the one on the map does
		Int bone[MAN_BONES];
		Matrix3D rest[MAN_BONES];		// where they are in that picture, the man at the middle and looking along x
		Real face, chin;				// turn of the head that brings his face to the camera
		Real yaw, pitch;				// where he looks now, from there
		Real fromYaw, fromPitch, toYaw, toPitch, since, lasts, wait;
		Int looks;
	} s_man = {};

	/// Where he is in his picture, 0..1 from its upper left corner, see tools/portrait/menpack.py
	struct Picture { std::string name; Vector2 eyes, headFrom, headTo, neck, chest; Real metre; };		// metre: how many heights of the picture
	const Picture *s_picture = nullptr;		// of the man who is shown now
	const Real PICTURE_SHAPE = 1.6f;
	Mood s_moodWas = DAY, s_moodIs = DAY;
	Real s_moodSince = -100.0f;

	Real mix( Real a, Real b, Real t ) { return a + (b - a) * t; }
	Real step( Real lo, Real hi, Real x )
	{
		const Real t = min(1.0f, max(0.0f, (x - lo) / (hi - lo)));
		return t * t * (3.0f - 2.0f * t);
	}
	Real chance( Int n )
	{
		UnsignedInt k = (UnsignedInt)n * 374761393u + 668265263u;
		k = (k ^ (k >> 13)) * 1274126177u;
		return ((k ^ (k >> 16)) & 0xffff) / 65535.0f;
	}
	Matrix3D times( const Matrix3D& a, const Matrix3D& b )
	{
		Matrix3D made;
		Matrix3D::Multiply(a, b, &made);
		return made;
	}
	Matrix3D against( const Matrix3D& a )
	{
		Matrix3D back;
		a.Get_Orthogonal_Inverse(back);
		return back;
	}

	void drop()
	{
		delete s_tracks;
		s_tracks = nullptr;
		for (Piece& p : s_pieces)
			REF_PTR_RELEASE(p.copy);
		s_pieces.clear();
	}

	void start()
	{
		if (s_scene)
			return;
		s_scene = NEW_REF(SimpleSceneClass, ());
		s_plain = NEW_REF(SimpleSceneClass, ());
		s_plain->Set_Ambient_Light(Vector3(1.0f, 1.0f, 1.0f));
		for (LightClass **light : { &s_sun, &s_edge })
		{
			*light = NEW_REF(LightClass, (LightClass::DIRECTIONAL));
			s_scene->Add_Render_Object(*light);
		}
		s_camera = NEW_REF(CameraClass, ());
	}

	void aim( LightClass *light, Vector3 way, const Rgb& color, Real much = 1.0f )
	{
		way.Normalize();
		Matrix3D m;
		m.Set(Vector3(1, 0, 0), Vector3(0, 1, 0), way, Vector3(0, 0, 0));
		light->Set_Ambient(Vector3(0, 0, 0));
		light->Set_Diffuse(Vector3(color.r, color.g, color.b) * much);
		light->Set_Specular(Vector3(0, 0, 0));
		light->Set_Transform(m);
	}

	/// the models of one thing on the map as they are now
	void look( const Object *obj, Int bone, std::vector<Found>& found )
	{
		const Drawable *draw = obj->getDrawable();
		if (!draw)
			return;
		for (DrawModule const **module = draw->getDrawModules(); module && *module; ++module)
		{
			W3DModelDraw *one = dynamic_cast<W3DModelDraw *>(const_cast<DrawModule *>(*module));
			RenderObjClass *model = one ? one->getRenderObject() : nullptr;
			if (!model || !one->uaState())
				continue;
			found.push_back({ model, one->uaState(), obj, bone });
			Int turret = one->uaState()->m_turrets[0].m_turretAngleBone;
			if (turret <= 0)
				turret = model->Get_Bone_Index("TURRET");
			if (turret <= 0)
				turret = model->Get_Bone_Index("TURRET01");
			if (found.size() > 1 || model->Get_Bone_Index("POST01") > 0)		// a pickup: its turret is a man at a gun
				turret = 0;
			for (RenderObjClass *more : { one->uaCage(), one->uaJammer() })
				if (more)
					found.push_back({ more, nullptr, nullptr, max(0, turret) });
		}
		// a turret that is a thing of its own
		if (const ContainModuleInterface *contain = obj->getContain())
			if (const ContainedItemsList *riders = contain->getContainedItemsList())
				for (const Object *rider : *riders)
					if (rider && rider->isKindOf(KINDOF_PORTABLE_STRUCTURE))
						look(rider, 0, found);
	}

	Bool holds( const std::string& name, std::initializer_list<const char *> words )
	{
		for (const char *word : words)
			if (name.find(word) != std::string::npos)
				return TRUE;
		return FALSE;
	}

	/// how much of it has to be seen: its corners as the camera sees them. What sticks out (guns, aerials, blades) may leave the picture
	void measure( const ThingTemplate *thing )
	{
		std::vector<Real> side, up;
		Real deep = 1.0f, head = 0.0f;
		const Real c = cosf(s_yaw), s = sinf(s_yaw);
		for (Piece& p : s_pieces)
		{
			if (p.owner == nullptr)
				continue;
			p.copy->Set_Transform(p.at);
			if (s_kind == MAN && !s_man.stands)
				for (Int i = 0; i < p.copy->Get_Num_Bones() && head <= 0.0f; ++i)
				{
					const char *bone = p.copy->Get_Bone_Name(i);
					if (bone && (strstr(bone, "HEAD") || strstr(bone, "Head") || strcmp(bone, "head") == 0))
						head = p.copy->Get_Bone_Transform(i).Get_Translation().Z;
				}
			for (Int i = 0; i < p.copy->Get_Num_Sub_Objects(); ++i)
			{
				RenderObjClass *part = p.copy->Get_Sub_Object(i);
				if (!part)
					continue;
				MeshModelClass *model = part->Class_ID() == RenderObjClass::CLASSID_MESH && part->Is_Not_Hidden_At_All() ? ((MeshClass *)part)->Peek_Model() : nullptr;
				std::string name = part->Get_Name() ? part->Get_Name() : "";
				for (char& k : name)
					k = (char)toupper((unsigned char)k);
				if (model && !model->Get_Flag(MeshGeometryClass::SKIN) && !holds(name, { "ROTOR", "BLUR", "PROP", "BLADE", "MUZZLE", "HEADLIGHT" }))
				{
					const Matrix3D at = part->Get_Transform();
					const Vector3 *points = model->Get_Vertex_Array();
					const Int count = model->Get_Vertex_Count(), skip = max(1, count / 400);
					for (Int k = 0; k < count; k += skip)
					{
						Vector3 v;
						Matrix3D::Transform_Vector(at, points[k], &v);
						if (s_kind == BUILDING && v.Z < 1.0f)		// its yard, and the foot that goes into a slope
							continue;
						side.push_back(v.X * c - v.Y * s);
						up.push_back(v.Z);
						deep = max(deep, sqrtf(v.X * v.X + v.Y * v.Y));
					}
				}
				part->Release_Ref();
			}
		}
		if (s_kind == MAN && s_man.stands)
		{
			const Vector3 at = s_man.rest[HEAD].Get_Translation();
			s_wanted = { at.X * c - at.Y * s + 0.15f, at.Z - 0.70f, 2.2f, 2.55f, 1.0f };		// head and shoulders and the weapon, the name lies below
			return;
		}
		if (s_kind == MAN)
		{
			if (head <= 0.5f)			// a crew round its gun
			{
				s_wanted = { 0.0f, 5.2f, 11.0f, 7.5f, 5.0f };
				return;
			}
			const Real tall = (head > 0.5f ? head * 1.13f : 9.0f);
			s_wanted = { 0.0f, tall * 0.775f, tall * 0.36f, tall * 0.26f, tall * 0.1f };		// from the waist up, the name lies below
			return;
		}
		if (side.size() < 8)
		{
			const Real r = max(5.0f, thing->getTemplateGeometryInfo().getMajorRadius());
			s_wanted = { 0.0f, r * 0.4f, r, r * 0.5f, r };
			return;
		}
		std::sort(side.begin(), side.end());
		std::sort(up.begin(), up.end());
		auto part = []( const std::vector<Real>& v, Real t ) { return v[(size_t)(t * (v.size() - 1))]; };
		const Real rim = s_kind == BUILDING ? 0.005f : s_kind == FLIES ? 0.02f : 0.03f;
		const Real x0 = part(side, rim), x1 = part(side, 1.0f - rim), z0 = s_kind == BUILDING ? 0.0f : part(up, 0.0f), z1 = part(up, 0.99f);
		s_wanted = { (x0 + x1) * 0.5f, (z0 + z1) * 0.5f, (x1 - x0) * 0.5f, (z1 - z0) * 0.5f, deep };
	}

	Real ease( Real t ) { t = min(1.0f, max(0.0f, t)); return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }

	/// brings him into the pose from which everything starts
	void standAtEase()
	{
		s_man.stands = FALSE;
		RenderObjClass *man = s_pieces.empty() ? nullptr : s_pieces.front().copy;
		const HTreeClass *tree = man ? man->Get_HTree() : nullptr;
		if (s_kind != MAN || !tree || !tree->Get_Name())
			return;
		for (Int i = 0; i < MAN_BONES; ++i)
			if ((s_man.bone[i] = man->Get_Bone_Index(MAN_NAMES[i])) <= 0)
				return;
		std::string name = tree->Get_Name();		// "UASN_SKL" gives "UASN_SKL.UASN_STA"
		const size_t end = name.rfind('_');
		if (end == std::string::npos)
			return;
		name += "." + name.substr(0, end) + "_STA";
		HAnimClass *clip = W3DDisplay::m_assetManager->Get_HAnim(name.c_str());
		if (!clip)
			return;
		for (Int i = 1; i < man->Get_Num_Bones(); ++i)
			if (tree->Is_Bone_Captured(i))
				man->Release_Bone(i);
		man->Set_Animation(clip, 0.0f, RenderObjClass::ANIM_MODE_MANUAL);
		REF_PTR_RELEASE(clip);
		man->Set_Transform(Matrix3D(1));
		for (Int i = 0; i < MAN_BONES; ++i)
			s_man.rest[i] = man->Get_Bone_Transform(s_man.bone[i]);
		const Vector3 ahead = s_man.rest[HEAD].Get_X_Vector();
		s_man.face = max(-0.75f, min(0.75f, -1.5708f + 0.17f - s_yaw - atan2f(ahead.Y, ahead.X)));		// not quite into the camera
		s_man.chin = max(-0.35f, min(0.35f, asinf(max(-1.0f, min(1.0f, ahead.Z))) + 0.02f));
		s_man.stands = TRUE;
	}

	/// turns a bone and moves it, both as seen from the man; what hangs on it goes along
	void bend( RenderObjClass *man, Int which, Real yaw, Real pitch, Real roll, const Vector3& by = Vector3(0, 0, 0) )
	{
		Matrix3D turn(1), rest = s_man.rest[which];
		turn.Rotate_Z(yaw);
		turn.Rotate_Y(pitch);						// > 0: forward and down
		turn.Rotate_X(roll);
		turn.Set_Translation(by);
		rest.Set_Translation(Vector3(0, 0, 0));
		man->Capture_Bone(s_man.bone[which]);
		man->Control_Bone(s_man.bone[which], times(against(rest), times(turn, rest)));
	}

	/// where he looks at this moment. t: seconds since he was selected
	void lookAbout( Real t )
	{
		Man& m = s_man;
		// the look: straight on for a long while, then aside, a moment there, and back. Never the same twice
		if (t - m.since > m.lasts + m.wait)
		{
			const Int n = ++m.looks + (Int)s_who * 13;
			const Bool aside = m.looks & 1;
			const Real way = chance(n * 3) < 0.5f ? -1.0f : 1.0f;
			m.fromYaw = m.yaw;
			m.fromPitch = m.pitch;
			m.toYaw = aside ? way * mix(0.16f, 0.36f, chance(n * 3 + 1)) : 0.10f * (chance(n * 3 + 1) - 0.5f);
			m.toPitch = aside ? mix(-0.03f, 0.07f, chance(n * 3 + 2)) : 0.0f;
			m.since = t;
			m.lasts = 0.75f + 1.6f * fabsf(m.toYaw - m.fromYaw);
			m.wait = aside ? mix(1.4f, 3.8f, chance(n * 5 + 2)) : mix(6.0f, 15.0f, chance(n * 5 + 2));
		}
		const Real k = ease((t - m.since) / m.lasts);
		m.yaw = mix(m.fromYaw, m.toYaw, k);
		m.pitch = mix(m.fromPitch, m.toPitch, k);
	}

	/// what moves in a man who has nothing to do
	void live( RenderObjClass *man, Real t )
	{
		const Man& m = s_man;
		lookAbout(t);

		const Real own = t + (Real)(s_who % 97);
		const Real beat = 1.46f * own + 0.45f * sinf(own * 0.21f);				// a breath takes about 4.3 seconds
		const Real breath = 0.5f - 0.5f * cosf(beat + 0.35f * sinf(beat));
		const Real weight = 0.65f * sinf(own * 0.53f) + 0.35f * sinf(own * 0.83f + 1.0f);
		const Real still = 0.5f * sinf(own * 0.91f) + 0.5f * sinf(own * 0.37f + 2.0f), nod = sinf(own * 0.61f + 0.7f);

		bend(man, HIPS, 0.0f, 0.0f, 0.0f, Vector3(0.0f, 0.055f * weight, 0.0f));
		bend(man, LOW_BACK, 0.010f * still, 0.0f, 0.011f * weight);
		bend(man, BACK, 0.10f * m.yaw, 0.0f, -0.004f * weight);
		bend(man, CHEST, 0.0f, -0.017f * breath, 0.0f);
		const Vector3 up(0.0f, 0.0f, 0.065f * breath);
		bend(man, LEFT, 0.0f, 0.0f, 0.0f, up);
		bend(man, RIGHT, 0.0f, 0.0f, 0.0f, up);
		bend(man, NECK, 0.40f * (m.face + m.yaw), 0.4f * (m.chin + m.pitch) + 0.012f * breath, -0.006f * weight);
		bend(man, HEAD, 0.50f * m.yaw + 0.60f * m.face + 0.009f * still, 0.6f * (m.chin + m.pitch) + 0.006f * nod, 0.10f * m.yaw);

		// the weapon hangs on nothing but goes exactly with the shoulders, so it stays in both hands
		man->Set_Transform(Matrix3D(1));
		Matrix3D lift(1);
		lift.Set_Translation(up);
		const Matrix3D chest = times(man->Get_Bone_Transform(m.bone[CHEST]), against(m.rest[CHEST]));
		man->Capture_Bone(m.bone[GUN]);
		man->Control_Bone(m.bone[GUN], times(against(m.rest[GUN]), times(times(chest, lift), m.rest[GUN])));
	}

	void copy( const Object *obj, const std::vector<Found>& found )
	{
		drop();
		for (const Found& f : found)
		{
			RenderObjClass *made = f.model->Clone();
			if (!made)
				continue;
			made->Set_Hidden(FALSE);
			made->Set_User_Data(nullptr);			// that says to the world how the sun and the fog of war lie on it
			for (Int i = 0; i < made->Get_Num_Sub_Objects(); ++i)
				if (RenderObjClass *part = made->Get_Sub_Object(i))
				{
					part->Set_User_Data(nullptr);
					part->Release_Ref();
				}
			Piece p = { f.model, made, f.state, f.owner, s_pieces.empty() ? 0 : f.bone, Matrix3D(1), f.model->Get_Name() ? f.model->Get_Name() : "" };
			if (!s_pieces.empty())
			{
				RenderObjClass *first = found.front().model;
				p.at = times(against(p.bone > 0 ? first->Get_Bone_Transform(p.bone) : first->Get_Transform()), f.model->Get_Transform());
			}
			s_pieces.push_back(p);
		}
		if (!s_pieces.empty() && s_kind == GROUND)
		{
			s_tracks = NEW UATracks;
			s_tracks->collect(s_pieces.front().copy);
		}
	}

	/// it does what the machine on the map does
	void follow( const Object *obj, const std::vector<Found>& found, Real scan )
	{
		for (size_t n = 0; n < s_pieces.size(); ++n)
		{
			Piece& p = s_pieces[n];
			RenderObjClass *from = found[n].model, *to = p.copy;
			if (n == 0 && s_man.stands)
			{
				live(to, s_clock - s_since);
				const Int parts = min(from->Get_Num_Sub_Objects(), to->Get_Num_Sub_Objects());
				for (Int i = 0; i < parts; ++i)
				{
					RenderObjClass *x = from->Get_Sub_Object(i), *y = to->Get_Sub_Object(i);
					if (x && y && y->Get_Name())
						y->Set_Hidden(x->Is_Hidden() || strstr(y->Get_Name(), "MUZZLE") || strstr(y->Get_Name(), "Muzzle"));
					REF_PTR_RELEASE(x);
					REF_PTR_RELEASE(y);
				}
				continue;
			}
			// the same movement, at its own pace: one that is out of sight does not go on moving
			HLodClass *a = from->Class_ID() == RenderObjClass::CLASSID_HLOD ? (HLodClass *)from : nullptr, *b = to->Class_ID() == RenderObjClass::CLASSID_HLOD ? (HLodClass *)to : nullptr;
			if (a && b)
			{
				Real at = 0.0f, pace = 1.0f, own = 0.0f, ownPace = 1.0f;
				Int frames = 0, mode = RenderObjClass::ANIM_MODE_LOOP, ownFrames = 0, ownMode = 0;
				HAnimClass *anim = a->Peek_Animation_And_Info(at, frames, mode, pace), *mine = b->Peek_Animation_And_Info(own, ownFrames, ownMode, ownPace);
				if (anim != mine || (anim && mode != ownMode))
				{
					if (anim)
						b->Set_Animation(anim, at, mode);
					else
						b->Set_Animation();
				}
				if (anim && pace != ownPace)
					b->Set_Animation_Frame_Rate_Multiplier(pace);
			}
			const Int bones = min(from->Get_Num_Bones(), to->Get_Num_Bones());
			const HTreeClass *tree = from->Get_HTree();
			for (Int i = 1; tree && i < bones; ++i)
				if (tree->Is_Bone_Captured(i))
				{
					Matrix3D held(1);
					tree->Get_Bone_Control(i, held);
					to->Capture_Bone(i);
					to->Control_Bone(i, held);
				}
				else if (to->Is_Bone_Captured(i))
					to->Release_Bone(i);
			// the turret is asked from the machine itself: out of sight its model stands still
			const AIUpdateInterface *ai = p.owner ? p.owner->getAIUpdateInterface() : nullptr;
			for (Int t = 0; ai && p.state && (p.state->m_validStuff & ModelConditionInfo::TURRETS_VALID) && t < MAX_TURRETS; ++t)
			{
				const ModelConditionInfo::TurretInfo& turret = p.state->m_turrets[t];
				Real angle = 0.0f, pitch = 0.0f;
				if (turret.m_turretAngleBone <= 0 || !ai->getTurretRotAndPitch((WhichTurretType)t, &angle, &pitch))
					continue;
				Matrix3D turn(1);
				turn.Rotate_Z(angle + turret.m_turretArtAngle + (t == 0 ? scan : -scan));
				to->Capture_Bone(turret.m_turretAngleBone);
				to->Control_Bone(turret.m_turretAngleBone, turn);
			}
			UARotors_copy(from, to);
			const Int parts = min(from->Get_Num_Sub_Objects(), to->Get_Num_Sub_Objects());
			for (Int i = 0; i < parts; ++i)
			{
				RenderObjClass *x = from->Get_Sub_Object(i), *y = to->Get_Sub_Object(i);
				if (x && y && x->Is_Hidden() != y->Is_Hidden())
					y->Set_Hidden(x->Is_Hidden());
				REF_PTR_RELEASE(x);
				REF_PTR_RELEASE(y);
			}
		}
	}

	/// the commander looks around: holds, turns, holds. Radians
	Real lookAround( Real t )
	{
		const Real beat = 5.2f;
		const Int n = (Int)(t / beat);
		const Real a = (chance(n + (Int)s_who * 7) - 0.5f) * 0.80f, b = (chance(n + 1 + (Int)s_who * 7) - 0.5f) * 0.80f;
		return mix(n ? a : 0.0f, b, step(0.45f, 0.85f, t / beat - n));
	}

	DynamicMeshClass *sheet( const char *picture, Bool clear, Int polys )
	{
		DynamicMeshClass *mesh = NEW_REF(DynamicMeshClass, (polys, polys * 3));
		VertexMaterialClass *material = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
		ShaderClass shader = picture ? ShaderClass::_PresetOpaqueShader : ShaderClass::_PresetAlphaSolidShader;
		shader.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
		shader.Set_Depth_Compare(ShaderClass::PASS_ALWAYS);
		shader.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_DISABLE);
		if (picture)
			shader.Set_Primary_Gradient(ShaderClass::GRADIENT_MODULATE);
		mesh->Set_Vertex_Material(material, true);
		if (picture)
			if (TextureClass *texture = W3DDisplay::m_assetManager->Get_Texture(picture, MIP_LEVELS_1))
			{
				mesh->Set_Texture(texture, true);
				texture->Release_Ref();
			}
		mesh->Set_Shader(shader);
		REF_PTR_RELEASE(material);
		return mesh;
	}

	void show( DynamicMeshClass *mesh )
	{
		s_plain->Add_Render_Object(mesh);
		WW3D::Render(s_plain, s_camera, false, false);
		s_plain->Remove_Render_Object(mesh);
		REF_PTR_RELEASE(mesh);
	}

	/// The repair hall of the screen "Армії" stands behind it, behind an aircraft its sky, behind a building its yard. row: where the horizon is, 0 = top, 1 = bottom.
	/// shift: the camera went round it by this, so what is far away goes by
	void drawBack( Mood mood, Real away, Real shape, Real row, Real shift )
	{
		char name[32];
		const Bool sky = s_kind == FLIES;
		snprintf(name, sizeof(name), "UA_Po%s%s.tga", sky ? "Sky" : s_kind == BUILDING ? "Yard" : "Hall", LIGHTS[mood].name);
		DynamicMeshClass *mesh = sheet(name, FALSE, 2);
		const Real tall = tanf(HALF) * away, wide = tall * shape;
		const Real part = sky ? 1.0f : s_kind == MAN ? 0.62f : 0.84f;		// how much of the height of the picture is seen
		const Real top = sky ? 0.0f : max(0.0f, (s_kind == BUILDING ? YARD_HORIZON : HORIZON) - row * part), low = sky ? 1.0f : top + part;
		const Real across = sky ? 0.5f * shape * 0.62f : part * shape / HALL_SHAPE;
		const Real moved = sky ? s_way - floorf(s_way) : (s_kind == MAN ? 0.42f : 0.46f) - 0.5f * across + shift;
		const Matrix3D eye = s_camera->Get_Transform();
		mesh->Begin_Tri_Strip();
		for (Int k = 0; k < 4; ++k)
		{
			const Real x = k & 2 ? 1.0f : -1.0f, y = k & 1 ? -1.0f : 1.0f;
			Vector3 v;
			Matrix3D::Transform_Vector(eye, Vector3(x * wide * 1.01f, y * tall * 1.01f, -away), &v);
			mesh->Color(1.0f, 1.0f, 1.0f, 1.0f);
			mesh->UV(moved + across * (x + 1.0f) * 0.5f, k & 1 ? low : top);
			mesh->Location(v.X, v.Y, v.Z);
			mesh->End_Vertex();
		}
		mesh->End_Tri_Strip();
		show(mesh);
	}

	/// it stands on the ground: dark below it, soft towards the outside
	void drawFoot( const Matrix3D& stand, Real strong )
	{
		const Int ROUND = 28;
		DynamicMeshClass *mesh = sheet(nullptr, TRUE, ROUND * 4);
		MinMaxAABoxClass all;
		Bool any = FALSE;
		for (const Piece& p : s_pieces)
			if (p.owner)
			{
				p.copy->Set_Transform(p.at);
				const AABoxClass box = p.copy->Get_Bounding_Box();
				if (any) all.Add_Box(box); else all.Init(box);
				any = TRUE;
			}
		const Real deep = min(s_view.deep, any ? 0.5f * (all.MaxCorner.X - all.MinCorner.X) : s_view.deep), across = any ? min(deep, 0.5f * (all.MaxCorner.Y - all.MinCorner.Y)) : deep * 0.6f;
		const Real rings[3] = { 0.0f, 0.86f, 1.32f }, dark[3] = { 0.85f * strong, 0.68f * strong, 0.0f };
		for (Int r = 0; r < 2; ++r)
		{
			mesh->Begin_Tri_Strip();
			for (Int i = 0; i <= ROUND; ++i)
			{
				const Real turn = 6.2831853f * i / ROUND, x = cosf(turn), y = sinf(turn), square = 1.0f / powf(powf(fabsf(x), 5.0f) + powf(fabsf(y), 5.0f), 0.2f);		// nearly a rectangle
				for (Int k = 0; k < 2; ++k)
				{
					Vector3 v;
					Matrix3D::Transform_Vector(stand, Vector3(x * square * deep * rings[r + k], y * square * across * rings[r + k], 0.02f), &v);
					mesh->Color(0.02f, 0.02f, 0.03f, dark[r + k]);
					mesh->Location(v.X, v.Y, v.Z);
					mesh->End_Vertex();
				}
			}
			mesh->End_Tri_Strip();
		}
		show(mesh);
	}

	Mood moodNow()
	{
		UAMood m = {};
		if (!UAWeather_active())
			return DAY;
		UAWeather_mood(&m);
		return m.night > 0.55f ? NIGHT : m.rain > 0.4f || m.cloudy > 0.75f ? RAIN : m.fog > 0.55f ? FOG : max(m.gold, m.dusk) > 0.45f ? EVENING : DAY;
	}

	/// the picture that belongs to a model of the map, nullptr if he has none
	const Picture *pictureOf( const char *model )
	{
		static std::vector<Picture> s_all;
		static Bool s_read = FALSE;
		if (!s_read)
		{
			s_read = TRUE;
			std::string text;
			if (File *file = TheFileSystem->openFile("Data\\UA_PoMen.txt", File::READ | File::BINARY))
			{
				text.resize(max(0, file->size()));
				text.resize(max(0, file->read(&text[0], (Int)text.size())));
				file->close();
			}
			for (size_t at = 0; at < text.size(); )
			{
				const size_t end = min(text.find('\n', at), text.size());
				const std::string line = text.substr(at, end - at);
				at = end + 1;
				char name[64], other[64];
				Picture p;
				if (sscanf(line.c_str(), "%63s = %63s", name, other) == 2)		// the same picture as another man
				{
					for (size_t i = 0; i < s_all.size(); ++i)
						if (s_all[i].name == other)
						{
							p = s_all[i];
							p.name = std::string(name) + "=" + other;
							s_all.push_back(p);
							break;
						}
				}
				else if (sscanf(line.c_str(), "%63s %f %f %f %f %f %f %f %f %f %f %f", name, &p.eyes.X, &p.eyes.Y, &p.headFrom.X, &p.headFrom.Y, &p.headTo.X, &p.headTo.Y,
						&p.neck.X, &p.neck.Y, &p.chest.X, &p.chest.Y, &p.metre) == 12 && p.metre > 0.1f)
				{
					p.name = name;
					s_all.push_back(p);
				}
			}
		}
		const size_t length = model ? strlen(model) : 0;
		for (const Picture& p : s_all)
			if (length && strnicmp(p.name.c_str(), model, length) == 0 && (p.name.size() == length || p.name[length] == '='))
				return &p;
		return nullptr;
	}

	/// How far a point of him has moved, all in metres of the picture, y down. Small and soft enough that nobody sees a flat picture bend
	Vector2 moved( const Picture& p, const Vector2& at, Real breath, Real weight, Real yaw, Real pitch, Real tilt )
	{
		const Real k = 1.0f / p.metre, x = at.X * PICTURE_SHAPE * k, y = at.Y * k;
		const Real cx = p.chest.X * PICTURE_SHAPE * k, cy = p.chest.Y * k;
		Vector2 by(0.0f, 0.0f);
		// the chest widens and rises, shoulders and head go up with it
		const Real dx = (x - cx) / 0.30f, dy = (y - cy) / 0.26f;
		by.X += (x - cx) * 0.036f * breath * expf(-dx * dx - dy * dy);
		by.Y -= 0.0135f * breath * (1.0f - step(cy - 0.10f, cy + 0.42f, y));
		// the weight goes from one leg to the other: more the higher
		const Real high = max(0.0f, cy + 0.55f - y);
		by.X += 0.034f * weight * high;
		by.Y += 0.0045f * weight * weight;
		// the head turns like a ball: its middle moves, its outline hardly
		const Real hx = (p.headFrom.X + p.headTo.X) * 0.5f * PICTURE_SHAPE * k, hy = (p.headFrom.Y + p.headTo.Y) * 0.5f * k;
		const Real rx = max(0.10f, min(0.17f, (p.headTo.X - p.headFrom.X) * 0.5f * PICTURE_SHAPE * k)), ry = max(0.13f, min(0.20f, (p.headTo.Y - p.headFrom.Y) * 0.5f * k));
		const Real qx = (x - hx) / rx, qy = (y - hy) / ry, away = sqrtf(qx * qx + qy * qy);
		const Real on = 1.0f - step(0.95f, 1.55f, away);
		if (on > 0.0f)
		{
			const Real ball = sqrtf(max(0.0f, 1.0f - min(1.0f, away * away * 0.8f)));
			by.X += on * (rx * yaw * (0.28f + 0.75f * ball) - (y - (hy + ry)) * tilt);
			by.Y += on * (ry * pitch * (0.20f + 0.75f * ball) + (x - hx) * tilt);
		}
		return by;
	}

	/// a picture over the whole view, larger by `large`; with a man it lies on a net that lives
	void drawSheet( const char *name, Int blend, const Rgb& color, Real alpha, Real away, Real shape, Real large, const Vector2& shift, const Picture *man, Real breath, Real weight, Real tilt )
	{
		enum { ACROSS = 40, DOWN = 26 };
		const Int nx = man ? ACROSS : 1, ny = man ? DOWN : 1;
		DynamicMeshClass *mesh = sheet(name, FALSE, nx * ny * 2);
		if (blend)
		{
			ShaderClass over = ShaderClass::_PresetOpaqueShader;
			over.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
			over.Set_Depth_Compare(ShaderClass::PASS_ALWAYS);
			over.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_DISABLE);
			over.Set_Primary_Gradient(ShaderClass::GRADIENT_MODULATE);
			over.Set_Src_Blend_Func(blend == 1 ? ShaderClass::SRCBLEND_ONE : ShaderClass::SRCBLEND_ZERO);
			over.Set_Dst_Blend_Func(blend == 1 ? ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA : ShaderClass::DSTBLEND_ONE_MINUS_SRC_COLOR);
			mesh->Set_Shader(over);
		}
		const Real tall = tanf(HALF) * away, cover = max(1.0f, shape / PICTURE_SHAPE) * large;		// half the height of the picture, in halves of the view
		const Matrix3D eye = s_camera->Get_Transform();
		for (Int j = 0; j < ny; ++j)
		{
			mesh->Begin_Tri_Strip();
			for (Int i = 0; i <= nx; ++i)
				for (Int k = 0; k < 2; ++k)
				{
					const Vector2 at((Real)i / nx, (Real)(j + k) / ny);
					Vector2 by = shift;
					if (man)
						by += moved(*man, at, breath, weight, s_man.yaw, s_man.pitch, tilt) * man->metre;
					const Real x = ((at.X - 0.5f) * PICTURE_SHAPE + by.X) * 2.0f * cover, y = (at.Y - 0.5f + by.Y) * 2.0f * cover;
					Vector3 v;
					Matrix3D::Transform_Vector(eye, Vector3(x * tall, -y * tall, -away), &v);
					mesh->Color(color.r * alpha, color.g * alpha, color.b * alpha, alpha);
					mesh->UV(at.X, at.Y);
					mesh->Location(v.X, v.Y, v.Z);
					mesh->End_Vertex();
				}
			mesh->End_Tri_Strip();
		}
		show(mesh);
	}

	/// rain in the open gate at the left, behind him
	void drawDrops( Real strong, Real away, Real shape, Real t )
	{
		const Int DROPS = 46;
		DynamicMeshClass *mesh = sheet(nullptr, TRUE, DROPS * 2);
		const Real tall = tanf(HALF) * away, wide = tall * shape;
		const Matrix3D eye = s_camera->Get_Transform();
		for (Int i = 0; i < DROPS; ++i)
		{
			const Real deep = chance(i * 3), speed = mix(1.5f, 2.9f, deep), run = t * speed + 7.0f * chance(i * 3 + 1);
			const Real y = 1.25f - 2.5f * (run - floorf(run)), x = -1.0f + 0.50f * chance(i * 3 + 2 + 97 * (Int)floorf(run)) - 0.05f * y;
			const Real length = mix(0.07f, 0.17f, deep), thick = mix(0.0022f, 0.0045f, deep);
			mesh->Begin_Tri_Strip();
			for (Int k = 0; k < 4; ++k)
			{
				Vector3 v;
				Matrix3D::Transform_Vector(eye, Vector3((x + (k & 1 ? 0.006f : 0.0f)) * wide + (k & 2 ? thick : -thick) * tall, (y - (k & 1 ? length : 0.0f)) * tall, -away), &v);
				mesh->Color(0.80f, 0.86f, 0.92f, (k & 1 ? 0.34f : 0.04f) * strong * mix(0.5f, 1.0f, deep));
				mesh->Location(v.X, v.Y, v.Z);
				mesh->End_Vertex();
			}
			mesh->End_Tri_Strip();
		}
		show(mesh);
	}

	/// a man as good as in the screen of the armies: his picture for this weather, moved a little all the time
	void paintPicture( const Object *obj, Real shape )
	{
		const Real t = s_clock - s_since, own = (Real)((Int)s_who % 17);
		const Mood now = moodNow();
		if (t <= 0.0f)
			s_moodWas = s_moodIs = now;				// a new man comes in the weather of this moment
		else if (now != s_moodIs)
		{
			s_moodWas = s_moodIs;
			s_moodIs = now;
			s_moodSince = s_clock;
		}
		const Real turned = s_moodWas == s_moodIs ? 1.0f : step(0.0f, 2.5f, s_clock - s_moodSince);
		lookAbout(t);
		// in faster than out, a moment of rest after it
		const Real beat = t / 3.9f + 0.13f * own, part = beat - floorf(beat);
		const Real breath = part < 0.42f ? ease(part / 0.42f) : 1.0f - ease((part - 0.42f) / 0.50f);
		const Real weight = 0.75f * sinf(t * 0.53f + own) + 0.25f * sinf(t * 1.21f + 2.0f * own), tilt = 0.022f * sinf(t * 0.37f + own) + 0.10f * s_man.yaw;
		const Real away = 100.0f, large = 1.045f + 0.05f * (1.0f - step(0.0f, 0.45f, t));
		const Real red = min(1.0f, max(s_hit, s_health < 0.28f ? 0.38f + 0.30f * sinf(t * 4.2f) : 0.0f));

		Matrix3D view;
		view.Look_At(Vector3(0.0f, 0.0f, 0.0f), Vector3(0.0f, 1.0f, 0.0f), 0.0f);
		s_camera->Set_Transform(view);
		s_camera->Set_View_Plane(2.0f * atanf(tanf(HALF) * shape), 2.0f * HALF);
		s_camera->Set_Viewport(Vector2(0.0f, 0.0f), Vector2(1.0f, 1.0f));
		s_camera->Set_Clip_Planes(1.0f, 1000.0f);
		DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, TRUE);

		// "KP_Rifle=KP_Recoil": the picture of another man
		const size_t other = s_picture->name.find('=');
		const std::string who = other == std::string::npos ? s_picture->name : s_picture->name.substr(other + 1);
		for (Int pass = turned < 1.0f ? 0 : 1; pass < 2; ++pass)
		{
			const Mood mood = pass ? s_moodIs : s_moodWas;
			const Real there = pass && turned < 1.0f ? turned : 1.0f;
			// clouds before the sun, a lamp that is not quite steady
			const Real glow = mood == NIGHT ? 1.0f - 0.05f * (0.5f + 0.5f * sinf(t * 2.3f) * sinf(t * 5.9f)) : 1.0f + 0.05f * sinf(t * 0.45f);
			const Rgb light = { glow, glow * (1.0f - 0.62f * red), glow * (1.0f - 0.66f * red) };
			char name[96];
			snprintf(name, sizeof(name), "UA_PmBack%s.tga", LIGHTS[mood].name);
			drawSheet(name, there < 1.0f ? 1 : 0, light, there, away, shape, large * 1.03f, Vector2(-0.011f * weight, 0.0f), nullptr, 0, 0, 0);
			if (mood == RAIN)
				drawDrops(there, away, shape, t);
			snprintf(name, sizeof(name), "UA_Pm%s%s.tga", who.c_str(), LIGHTS[mood].name);
			drawSheet(name, 1, light, there, away, shape, large, Vector2(0.0f, 0.028f), s_picture, breath, weight, tilt);
		}
		// his bands are white: what the colour of the player leaves out is taken away
		const Color owner = obj->getIndicatorColor();
		const Rgb less = { 1.0f - ((owner >> 16) & 255) / 255.0f, 1.0f - ((owner >> 8) & 255) / 255.0f, 1.0f - (owner & 255) / 255.0f };
		const std::string bands = "UA_Pm" + who + "Band.tga";
		drawSheet(bands.c_str(), 2, less, 1.0f, away, shape, large, Vector2(0.0f, 0.028f), s_picture, breath, weight, tilt);
	}

	void paint( const Object *obj, Real shape, Real dt )
	{
		if (s_picture)
		{
			paintPicture(obj, shape);
			return;
		}
		static Mood s_mood = DAY;
		s_mood = moodNow();
		const Light& light = LIGHTS[s_mood];
		const Real t = s_clock - s_since;

		// a new one comes nearer for a moment
		const Real come = 1.0f - 0.07f * (1.0f - step(0.0f, 0.45f, t));
		const Real soft_ = 1.0f - expf(-dt * 6.0f);
		s_view.side = mix(s_view.side, s_wanted.side, soft_); s_view.up = mix(s_view.up, s_wanted.up, soft_);
		s_view.wide = mix(s_view.wide, s_wanted.wide, soft_); s_view.high = mix(s_view.high, s_wanted.high, soft_);
		s_view.deep = s_wanted.deep;

		const Real tall = tanf(HALF);
		const Real fill = s_kind == MAN ? 1.0f : s_kind == FLIES ? 0.95f : s_kind == BUILDING ? 0.92f : 0.97f, over = s_kind == MAN ? 1.0f : s_kind == FLIES ? 0.74f : s_kind == BUILDING ? 0.70f : 0.80f;
		const Real away = max(s_view.wide / (tall * shape * fill), s_view.high / (tall * over)) / come + s_view.deep * 0.75f;
		const Real sway = s_kind == MAN ? 0.014f * sinf(t * 0.19f) : s_kind == BUILDING ? 0.24f * sinf(t * 0.22f) : 0.10f * sinf(t * 0.42f), pitch = (s_kind == MAN ? 0.02f : s_kind == FLIES ? 0.12f : s_kind == BUILDING ? 0.115f : 0.075f) + (s_kind == MAN ? 0.003f : 0.012f) * sinf(t * 0.31f + 1.0f);

		// the machine: engine, road, shot, hit
		const Real drive = step(0.05f, 1.2f, fabsf(s_speed)), size = s_view.wide;
		Matrix3D stand(1);
		Real lift = 0.0f, nod = 0.0f, roll = 0.0f;
		if (s_kind == GROUND)
		{
			lift = size * (0.0022f * sinf(t * 57.0f) + drive * (0.010f * sinf(t * 9.1f) + 0.006f * sinf(t * 14.3f + 2.0f)));
			nod = 0.0016f * sinf(t * 41.0f) + drive * (0.016f * sinf(t * 6.3f) + 0.008f * sinf(t * 11.7f));
			roll = 0.004f * sinf(t * 1.3f) + drive * 0.010f * sinf(t * 7.9f + 1.0f);
		}
		else if (s_kind == FLIES)
		{
			lift = size * 0.030f * sinf(t * 1.25f);
			nod = 0.035f * sinf(t * 0.83f + 0.5f) - 0.05f * drive;
			roll = 0.075f * sinf(t * 0.61f);
		}
		const Real kick = s_kind == BUILDING ? 0.0f : s_kick;
		nod -= 0.050f * kick;						// the gun throws it back
		const Real shaken = s_hit * (s_kind == MAN ? 0.0f : s_kind == BUILDING ? 0.15f : 1.0f);
		roll += shaken * 0.045f * sinf(t * 47.0f);
		lift += shaken * size * 0.02f * sinf(t * 61.0f);
		stand.Set_Translation(Vector3(0.0f, 0.0f, lift));
		stand.Rotate_Z(s_yaw + sway);
		stand.Translate(Vector3(-size * 0.055f * kick, 0.0f, 0.0f));
		stand.Rotate_Y(nod);
		stand.Rotate_X(roll);

		const Vector3 target(s_view.side, 0.0f, s_view.up - (s_kind == GROUND ? s_view.high * 0.06f : s_kind == BUILDING ? s_view.high * 0.26f : s_kind == FLIES ? s_view.high * 0.20f : 0.0f)		/* the name lies below */);
		const Vector3 eye(target.X, -cosf(pitch) * away, target.Z + sinf(pitch) * away);
		Matrix3D view;
		view.Look_At(eye, target, 0.0f);
		s_camera->Set_Transform(view);
		s_camera->Set_View_Plane(2.0f * atanf(tall * shape), 2.0f * HALF);
		s_camera->Set_Viewport(Vector2(0.0f, 0.0f), Vector2(1.0f, 1.0f));
		s_camera->Set_Clip_Planes(max(0.3f, away * 0.05f), away * 12.0f);

		DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, TRUE);
		drawBack(s_mood, away * 8.0f, shape, 0.5f - 0.5f * tanf(pitch) / tall, 0.10f * sway);
		if (s_kind == GROUND || s_kind == BUILDING)
		{
			Matrix3D flat(1);
			flat.Rotate_Z(s_yaw + sway);
			drawFoot(flat, (s_mood == RAIN || s_mood == FOG ? 0.7f : 0.95f) * (s_kind == BUILDING ? 0.7f : 1.0f));
		}

		// a hit, or nearly lost: red light over everything, and less of the other
		const Real red = min(1.0f, max(s_hit, s_health < 0.28f ? 0.38f + 0.30f * sinf(t * 4.2f) : 0.0f)), rest = 1.0f - 0.45f * red;
		const Real up = (s_kind == FLIES ? 1.35f : s_kind == MAN ? 1.25f : 1.0f) * rest;		// high up light comes from the clouds below too; a face needs some more
		s_scene->Set_Ambient_Light(Vector3(light.around.r * up + 0.75f * red, light.around.g * up + 0.04f * red, light.around.b * up));
		aim(s_sun, s_kind == MAN ? Vector3(0.55f, 0.75f, -0.32f) : Vector3(0.62f, 0.62f, -0.66f), light.sun, (1.0f + 0.6f * s_kick) * rest);
		aim(s_edge, Vector3(-0.72f, -0.62f, -0.34f), light.edge);

		for (size_t n = 0; n < s_pieces.size(); ++n)
		{
			Piece& p = s_pieces[n];
			p.copy->Set_Transform(times(p.bone > 0 ? s_pieces.front().copy->Get_Bone_Transform(p.bone) : stand, p.at));
			s_scene->Add_Render_Object(p.copy);
		}
		DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, TRUE);
		WW3D::Render(s_scene, s_camera, false, false);
		for (Piece& p : s_pieces)
			s_scene->Remove_Render_Object(p.copy);
	}

	/// a squad that is one thing for the player has no model of its own (the riflemen of North Korea): one of its men stands for it, always the same
	const Object *manOf( const Object *squad )
	{
		static ObjectID s_squad = INVALID_ID, s_chosen = INVALID_ID;
		const Object *man = s_squad == squad->getID() ? TheGameLogic->findObjectByID(s_chosen) : nullptr;
		if (!man || man->isEffectivelyDead())
		{
			SpawnBehaviorInterface *spawns = squad->getSpawnBehaviorInterface();
			man = spawns ? spawns->getClosestSlave(squad->getPosition()) : nullptr;
			s_squad = squad->getID();
			s_chosen = man ? man->getID() : INVALID_ID;
		}
		return man ? man : squad;
	}

	Bool draw( const Object *obj, const IRegion2D& place )
	{
		if (obj->isKindOf(KINDOF_MOB_NEXUS))
			obj = manOf(obj);
		const Int w = place.hi.x - place.lo.x, h = place.hi.y - place.lo.y;
		const Drawable *body = obj->getDrawable();
		if (!TheW3DPostProcess || !W3DDisplay::m_assetManager || !TheDisplay || !body || w < 8 || h < 8 || obj->isEffectivelyDead())
			return FALSE;
		if (!(obj->isKindOf(KINDOF_STRUCTURE) || obj->isKindOf(KINDOF_VEHICLE) || obj->isKindOf(KINDOF_AIRCRAFT) || obj->isKindOf(KINDOF_INFANTRY)))
			return FALSE;
		if (body->isDrawableEffectivelyHidden())		// in the fog or inside of something: its model says nothing
			return FALSE;
		std::vector<Found> found;
		look(obj, 0, found);
		if (found.empty())
			return FALSE;

		static const Real s_testStep = getenv("UA_PORTRAIT_STEP") ? (Real)atof(getenv("UA_PORTRAIT_STEP")) : 0.0f;		// films of the self-test: seconds a picture
		const UnsignedInt ticks = timeGetTime();
		Real dt = s_testStep > 0.0f && UASelfTest_on() ? s_testStep : (ticks - s_ticks) / 1000.0f;
		const Bool other = obj->getID() != s_who;
		Bool changed = other || found.size() != s_pieces.size();
		for (size_t i = 0; !changed && i < found.size(); ++i)
			changed = found[i].model != s_pieces[i].from || found[i].bone != s_pieces[i].bone || s_pieces[i].name != (found[i].model->Get_Name() ? found[i].model->Get_Name() : "");
		TextureClass *image = TheW3DPostProcess->portrait();
		if (changed || !image || dt >= MIN_STEP)
		{
			dt = min(0.1f, max(0.0f, dt));
			s_ticks = ticks;
			s_clock += dt;
			start();
			const Real health = obj->getBodyModule() && obj->getBodyModule()->getMaxHealth() > 0.0f ? obj->getBodyModule()->getHealth() / obj->getBodyModule()->getMaxHealth() : 1.0f;
			const UnsignedInt shot = obj->getLastShotFiredFrame();
			if (other)
			{
				s_who = obj->getID();
				s_since = s_clock;
				s_kind = obj->isKindOf(KINDOF_STRUCTURE) ? BUILDING : obj->isKindOf(KINDOF_AIRCRAFT) || obj->isKindOf(KINDOF_DRONE) && obj->isAboveTerrain() ? FLIES : obj->isKindOf(KINDOF_INFANTRY) ? MAN : GROUND;
				s_yaw = s_kind == MAN ? -1.25f : s_kind == FLIES ? -0.80f : -0.86f;
				s_hit = s_kick = s_speed = s_free = 0.0f;
				s_man.yaw = s_man.pitch = s_man.fromYaw = s_man.fromPitch = s_man.toYaw = s_man.toPitch = s_man.since = 0.0f;
				s_man.lasts = 1.0f;
				s_man.wait = 2.5f + 3.0f * chance((Int)s_who);
				s_man.looks = 0;
				s_health = health;
				s_shot = shot;
			}
			if (changed)
			{
				const UnsignedInt began = timeGetTime();
				s_picture = s_kind == MAN ? pictureOf(found.front().model->Get_Name()) : nullptr;
				copy(obj, found);
				if (!s_picture)
				{
					standAtEase();
					for (size_t i = 0; i < s_pieces.size(); ++i)
						s_pieces[i].state = found[i].state;
					follow(obj, found, 0.0f);
					measure(obj->getTemplate());
				}
				if (other)
					s_view = s_wanted;
				if (UASelfTest_on())
					fprintf(stderr, "[PORTRAIT] %s (%s): %d models in %u ms, frame %.1f x %.1f%s%s\n", obj->getTemplate()->getName().str(), found.front().model->Get_Name(), (Int)s_pieces.size(),
						(unsigned)(timeGetTime() - began), s_wanted.wide, s_wanted.high, s_picture ? ", picture " : "", s_picture ? s_picture->name.c_str() : "");
			}
			if (s_pieces.empty())
				return FALSE;

			if (health < s_health - 0.004f)
				s_hit = min(1.0f, s_hit + 0.35f + 3.0f * (s_health - health));
			s_health = health;
			if (shot != s_shot && s_kind != MAN)
				s_kick = 1.0f;
			s_shot = shot;
			s_hit *= expf(-dt * 5.0f);
			s_kick *= expf(-dt * 6.5f);
			const PhysicsBehavior *physics = obj->getPhysics();
			Real speed = physics ? UAGear_way(obj) : 0.0f;
			if (TheGameLogic->isGamePaused())
				speed = 0.0f;
			s_speed = mix(s_speed, speed, 1.0f - expf(-dt * 4.0f));
			s_way -= dt * (s_kind == FLIES ? 0.012f + 0.05f * s_speed : 0.075f * s_speed);
			s_way -= floorf(s_way);
			if (TheGameLogic->getFrame() != s_frame && s_tracks)
				s_tracks->drive(obj);
			s_frame = TheGameLogic->getFrame();
			// a turret with work to do is left alone, else the commander begins to look around after a moment
			const AIUpdateInterface *ai = obj->getAIUpdateInterface();
			Real angle = 0.0f, pitch = 0.0f;
			const Bool turned = ai && ai->getTurretRotAndPitch(TURRET_MAIN, &angle, &pitch) && fabsf(angle) > 0.05f;
			const Bool busy = turned || (ai && ai->getCurrentVictim()) || s_kick > 0.05f || (s_kind != GROUND && s_kind != BUILDING);
			s_free = busy ? s_free * expf(-dt * 5.0f) : min(1.0f, s_free + dt * 0.8f);
			for (size_t i = 0; i < s_pieces.size(); ++i)
			{
				s_pieces[i].state = found[i].state;
				s_pieces[i].owner = found[i].owner;
			}
			if (!s_picture)
				follow(obj, found, s_free * lookAround(s_clock - s_since));

			TheDisplay->flush();
			if (!TheW3DPostProcess->beginPortrait(w, h))
				return FALSE;
			paint(obj, (Real)w / h, dt);
			TheDisplay->flush();
			image = TheW3DPostProcess->endPortrait();
		}
		if (!image)
			return FALSE;
		if (!s_image)
		{
			s_image = newInstance(Image);
			s_image->setName("UA_LivingPortrait");
			s_image->setStatus(IMAGE_STATUS_RAW_TEXTURE);
			Region2D all;
			all.lo.x = all.lo.y = 0.0f;
			all.hi.x = all.hi.y = 1.0f;
			s_image->setUV(&all);
		}
		s_image->setTextureWidth(w);
		s_image->setTextureHeight(h);
		ICoord2D size;
		size.x = w; size.y = h;
		s_image->setImageSize(&size);
		s_image->setRawTextureData(image);
		TheDisplay->drawImage(s_image, place.lo.x, place.lo.y, place.hi.x, place.hi.y, GameMakeColor(255, 255, 255, 255), Display::DRAW_IMAGE_SOLID);
		TheDisplay->flush();
		return TRUE;
	}
}

void uaPortraitInit()
{
	g_uaPortraitDraw = draw;
}

void uaPortraitOver()
{
	drop();
	s_who = INVALID_ID;
	s_picture = nullptr;
	if (s_scene)
		for (LightClass *light : { s_sun, s_edge })
			s_scene->Remove_Render_Object(light);
	REF_PTR_RELEASE(s_sun);
	REF_PTR_RELEASE(s_edge);
	REF_PTR_RELEASE(s_camera);
	REF_PTR_RELEASE(s_plain);
	REF_PTR_RELEASE(s_scene);
	if (s_image)
	{
		s_image->setRawTextureData(nullptr);
		deleteInstance(s_image);
		s_image = nullptr;
	}
}
