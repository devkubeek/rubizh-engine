// UA build: see UALimbs.h. The points of UADoll turned into the bones of tools/soldiers and back.
#include <chrono>
#include <map>
#include <memory>
#include <string.h>
#include <time.h>
#include <vector>

#include "Common/FramePacer.h"
#include "GameClient/ClientRandomValue.h"
#include "GameClient/UASelfTest.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UABlast.h"
#include "GameLogic/UAMenSize.h"
#include "W3DDevice/GameClient/UADoll.h"
#include "W3DDevice/GameClient/UAEarth.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "W3DDevice/GameClient/UALimbs.h"
#include "WW3D2/hlod.h"
#include "WW3D2/htree.h"
#include "WWMath/matrix3d.h"
#include "WWMath/quat.h"

namespace
{
	const Int MOST = 64;												///< bodies at once
	const UnsignedInt FORGETS = 150;									///< frames without a picture of him

	enum Bone { B_HIPS, B_SPINE1, B_SPINE2, B_SPINE3, B_NECK, B_HEAD, B_SHOULDER_L, B_ARM_L, B_ELBOW_L, B_HAND_L, B_SHOULDER_R, B_ARM_R, B_ELBOW_R, B_HAND_R,
		B_THIGH_L, B_KNEE_L, B_FOOT_L, B_TOE_L, B_THIGH_R, B_KNEE_R, B_FOOT_R, B_TOE_R, B_GUN, BONES };
	const struct { const char *name; Int parent; } SKELETON[BONES] =
	{
		{ "hips", -1 }, { "spine.001", B_HIPS }, { "spine.002", B_SPINE1 }, { "spine.003", B_SPINE2 }, { "neck", B_SPINE3 }, { "head", B_NECK },
		{ "shoulder.L", B_SPINE3 }, { "upper_arm.L", B_SHOULDER_L }, { "forearm.L", B_ARM_L }, { "hand.L", B_ELBOW_L },
		{ "shoulder.R", B_SPINE3 }, { "upper_arm.R", B_SHOULDER_R }, { "forearm.R", B_ARM_R }, { "hand.R", B_ELBOW_R },
		{ "thigh.L", B_HIPS }, { "shin.L", B_THIGH_L }, { "foot.L", B_KNEE_L }, { "toe.L", B_FOOT_L },
		{ "thigh.R", B_HIPS }, { "shin.R", B_THIGH_R }, { "foot.R", B_KNEE_R }, { "toe.R", B_FOOT_R }, { "GUN", -1 }
	};

	// the fall on the ground is one that a man has made: the recorded clips of the soldiers take over from the points when the trunk strikes
	const Real S = UAMEN_SIZE;											///< the points are in the world, so as large as he is drawn; clips and bones as they are made
	const Real BLENDS = 9.0f;										///< frames from the points to the clip
	const char *const FALLS[] = { "BLB", "BLF", "FA1", "FA2", "FA3", "FA4", "FA5", "FA6", "FA7", "FA8", "DTA", "DTB", "DTC", "DTA2", "DTB2", "DTC2" };
	struct Fall { HAnimClass *clip; Real from, last; UnsignedInt used; Vector3 hips, ahead, chest; };		///< from: his hips are down; the end of it: place of the hips, way to the head, front of the chest
	std::map<AsciiString, std::vector<Fall>> s_falls;				///< by the name of the skeleton

	struct Shape { Quaternion turn[BONES]; Vector3 hips, gun; };		///< in the world

	struct Body
	{
		const Fall *fall;
		const Fall *arm[2];												///< the falls that his left and his right arm come from, null = the same
		Real landed, yaw;												///< the frame of it; heading of the clip
		Bool lives, back;
		Real air;
		UADoll doll;
		Vector3 before[UADoll::ALL];									///< the points one step earlier
		Real originX, originY;											///< the points are near zero
		UnsignedInt since, shown;
		Quaternion turned[BONES];										///< of every bone when he was thrown
		Quaternion pelvis, chest;										///< inverse of these frames then
		Vector3 first[UADoll::ALL];
		const HTreeClass *tree;
		Int bone[BONES];
		Vector3 hipsBase, gunBase;
		Bool rests;														///< the pose stays from here on
		Quaternion turn[BONES];
		Vector3 hips, gun;
	};
	std::map<ObjectID, std::unique_ptr<Body>> s_bodies;

	Real s_originX = 0.0f, s_originY = 0.0f;
	float ground( float x, float y ) { return TheTerrainLogic->getGroundHeight(x + s_originX, y + s_originY); }

	Vector3 unit( const Vector3& v )
	{
		const Real l = v.Length();
		return l > 0.0001f ? v * (1.0f / l) : Vector3(0.0f, 0.0f, 1.0f);
	}

	Vector3 cross( const Vector3& a, const Vector3& b ) { return UADoll::cross(a, b); }

	/// x ahead, y to the left, z up along the body
	Quaternion frameOf( const Vector3& up, const Vector3& left )
	{
		const Vector3 z = unit(up), x = unit(cross(left, z)), y = cross(z, x);
		Matrix3D m(TRUE);
		for (Int i = 0; i < 3; ++i)
		{
			m[i][0] = x[i];
			m[i][1] = y[i];
			m[i][2] = z[i];
		}
		return Build_Quaternion(m);
	}

	/// a bone of the picture without its size
	Quaternion turnOf( const Matrix3D& bone )
	{
		Matrix3D m = bone;
		m.Scale(1.0f / max(0.01f, bone.Get_X_Vector().Length()));
		return Build_Quaternion(m);
	}

	/// the smallest turn from a to b
	Quaternion between( const Vector3& a, const Vector3& b )
	{
		const Vector3 from = unit(a), to = unit(b), axis = cross(from, to);
		const Real w = 1.0f + UADoll::dot(from, to);
		if (w < 0.001f)
		{
			const Vector3 any = unit(cross(from, fabsf(from.X) < 0.8f ? Vector3(1.0f, 0.0f, 0.0f) : Vector3(0.0f, 1.0f, 0.0f)));
			return Quaternion(any.X, any.Y, any.Z, 0.0f);
		}
		return Normalize(Quaternion(axis.X, axis.Y, axis.Z, w));
	}

	Quaternion mix( const Quaternion& a, const Quaternion& b, Real share )
	{
		Quaternion q;
		Fast_Slerp(q, a, b, share);
		return q;
	}

	Bool findBones( Body& b, const HTreeClass *tree )
	{
		b.tree = tree;
		for (Int i = 0; i < BONES; ++i)
		{
			b.bone[i] = tree->Get_Bone_Index(SKELETON[i].name);
			if (b.bone[i] <= 0 || tree->Get_Parent_Index(b.bone[i]) != (SKELETON[i].parent < 0 ? 0 : b.bone[SKELETON[i].parent]))
				return FALSE;
		}
		Matrix3D at, still(TRUE);
		tree->Simple_Evaluate_Pivot(b.bone[B_HIPS], still, &at);
		b.hipsBase = at.Get_Translation();
		tree->Simple_Evaluate_Pivot(b.bone[B_GUN], still, &at);
		b.gunBase = at.Get_Translation();
		return TRUE;
	}

	/// the points of the pose that he shows now
	Bool begin( Body& b, const Object *obj, RenderObjClass *model, const Matrix3D& root, const UABlastThrow& t )
	{
		if (!findBones(b, model->Get_HTree()))
			return FALSE;
		b.since = t.since;
		b.rests = FALSE;
		b.fall = b.arm[0] = b.arm[1] = nullptr;
		b.landed = b.yaw = 0.0f;
		b.lives = !t.dead;
		b.back = t.back;
		b.air = t.air;
		b.originX = t.from.x;
		b.originY = t.from.y;
		const Vector3 seen = model->Get_Bone_Transform(b.bone[B_HIPS]).Get_Translation();
		if (fabsf(seen.X - t.from.x) + fabsf(seen.Y - t.from.y) > 16.0f)		// not in the last picture
		{
			Matrix3D there = root;
			there.Set_Translation(Vector3(t.from.x, t.from.y, t.from.z));
			model->Set_Transform(there);
		}
		static const Int POINT[UADoll::POINTS] = { B_HIPS, B_SPINE2, B_NECK, B_HEAD, B_ARM_L, B_ELBOW_L, B_HAND_L, B_ARM_R, B_ELBOW_R, B_HAND_R, B_THIGH_L, B_KNEE_L, B_FOOT_L, B_THIGH_R, B_KNEE_R, B_FOOT_R };
		const Vector3 origin(b.originX, b.originY, 0.0f);
		for (Int i = 0; i < BONES; ++i)
			b.turned[i] = turnOf(model->Get_Bone_Transform(b.bone[i]));
		for (Int i = 0; i < UADoll::POINTS; ++i)
			b.doll.at[i] = model->Get_Bone_Transform(b.bone[POINT[i]]).Get_Translation() - origin;
		b.doll.at[UADoll::HEAD] += b.turned[B_HEAD].Rotate_Vector(Vector3(0.0f, 0.0f, 1.2f * S));
		b.doll.at[UADoll::STOCK] = model->Get_Bone_Transform(b.bone[B_GUN]).Get_Translation() - origin;
		b.doll.at[UADoll::BARREL] = b.doll.at[UADoll::STOCK] + b.turned[B_GUN].Rotate_Vector(Vector3(4.9f * S, 0.0f, 0.0f));
		for (Int i = 0; i < UADoll::ALL; ++i)
			b.first[i] = b.before[i] = b.doll.at[i];
		const Vector3 *p = b.first;
		b.pelvis = Inverse(frameOf(p[UADoll::WAIST] - p[UADoll::HIPS], p[UADoll::THIGH_L] - p[UADoll::THIGH_R]));
		b.chest = Inverse(frameOf(p[UADoll::NECK] - p[UADoll::WAIST], p[UADoll::ARM_L] - p[UADoll::ARM_R]));

		UnsignedInt h = (UnsignedInt)obj->getID() * 2654435761u ^ t.since * 2246822519u;		// everybody flies in his own way
		float chance[10];
		for (float& c : chance)
		{
			h ^= h << 13;
			h ^= h >> 17;
			h ^= h << 5;
			c = (float)(h % 1000u) / 999.0f;
		}
		UADoll::Throw doll;
		doll.middle = Vector3(t.middle.x, t.middle.y, t.middle.z) - origin;
		doll.wayX = t.to.x - t.from.x;
		doll.wayY = t.to.y - t.from.y;
		doll.air = t.air;
		doll.top = t.top;
		doll.over = t.top < 5.0f ? 0.16f + 0.10f * chance[8] : 0.22f + 0.13f * chance[8];		// he ends flat
		doll.lives = !t.dead;
		doll.back = t.back;
		b.doll.launch(doll, chance);
		return TRUE;
	}

	/// a frame of a clip as it stands in the file, heading 0 at the root
	Shape clipShape( const Body& b, HAnimClass *clip, Real frame, Int arm = 0 )			///< arm: only this one and what it hangs on
	{
		Shape s;
		for (Int i = 0; i < BONES; ++i)
		{
			if (arm && i > B_SPINE3 && (i < arm - 1 || i > arm + 2))
				continue;
			Quaternion q(true);
			if (b.bone[i] < clip->Get_Num_Pivots())
				clip->Get_Orientation(q, b.bone[i], frame);
			s.turn[i] = SKELETON[i].parent < 0 ? q : s.turn[SKELETON[i].parent] * q;
		}
		if (arm)
			return s;
		clip->Get_Translation(s.hips, b.bone[B_HIPS], frame);
		s.hips += b.hipsBase;
		s.gun = Vector3(0.0f, 0.0f, 0.0f);
		if (b.bone[B_GUN] < clip->Get_Num_Pivots())
			clip->Get_Translation(s.gun, b.bone[B_GUN], frame);
		s.gun += b.gunBase;
		return s;
	}

	/// "UASN_SKL.UASN" of "UASN_SKL.UASN_FLY"
	Bool stemOf( RenderObjClass *model, AsciiString *stem )
	{
		HAnimClass *any = ((HLodClass *)model)->Peek_Animation();
		const char *name = any ? any->Get_Name() : nullptr, *end = name ? strrchr(name, '_') : nullptr;
		if (end)
			stem->format("%.*s", (Int)(end - name), name);
		return end != nullptr;
	}

	/// the clips are read one by one while nothing happens, not all in the moment of the first explosion
	void readAhead( const Object *obj, RenderObjClass *model, UnsignedInt frame )
	{
		static UnsignedInt s_looked = 0;
		static std::map<AsciiString, Int> s_read;
		if (frame % 4 != 0 || frame == s_looked || ((UnsignedInt)obj->getID() + frame / 4) % 16 != 0)
			return;
		AsciiString stem;
		if (!stemOf(model, &stem))
			return;
		Int& read = s_read[stem];
		if (read >= 10)
			return;
		s_looked = frame;
		AsciiString full;
		full.format("%s_%s", stem.str(), FALLS[read++]);
		if (HAnimClass *clip = W3DDisplay::m_assetManager->Get_HAnim(full.str()))
			clip->Release_Ref();
	}

	const std::vector<Fall>& fallsOf( const Body& b, RenderObjClass *model )
	{
		static const std::vector<Fall> NONE;
		AsciiString stem;
		if (!stemOf(model, &stem))
			return NONE;
		auto it = s_falls.find(stem);
		if (it != s_falls.end())
			return it->second;
		std::vector<Fall>& list = s_falls[stem];
		for (const char *tail : FALLS)
		{
			AsciiString full;
			full.format("%s_%s", stem.str(), tail);
			Fall f;
			f.clip = W3DDisplay::m_assetManager->Get_HAnim(full.str());				// kept
			if (!f.clip)
				continue;
			if (tail[0] == 'D' && list.size() > 4)									// the older ones only where nothing better is there
			{
				f.clip->Release_Ref();
				continue;
			}
			f.used = 0;
			f.last = (Real)(f.clip->Get_Num_Frames() - 1);
			f.from = f.last;
			for (Int i = 0; i < f.clip->Get_Num_Frames(); ++i)
				if (clipShape(b, f.clip, (Real)i).hips.Z < 3.2f)
				{
					f.from = (Real)i;
					break;
				}
			const Shape lies = clipShape(b, f.clip, f.last);
			f.hips = lies.hips;
			f.ahead = lies.turn[B_SPINE2].Rotate_Vector(Vector3(0.0f, 0.0f, 1.0f));
			f.chest = lies.turn[B_SPINE3].Rotate_Vector(Vector3(1.0f, 0.0f, 0.0f));
			list.push_back(f);
		}
		return list;
	}

	/// the recorded fall that is nearest to how he comes down
	void choose( Body& b, const Object *obj, RenderObjClass *model, const Matrix3D& root )
	{
		const std::vector<Fall>& list = fallsOf(b, model);
		const Vector3 *p = b.doll.at;
		const Vector3 body = unit(p[UADoll::NECK] - p[UADoll::HIPS]), front = unit(cross(p[UADoll::ARM_L] - p[UADoll::ARM_R], p[UADoll::NECK] - p[UADoll::WAIST]));
		Real best = 1000.0f;
		UnsignedInt h = (UnsignedInt)obj->getID() * 2246822519u ^ b.since * 3266489917u;
		for (const Fall& f : list)
		{
			const Real yaw = b.lives ? WWMath::Atan2f(root[1][0], root[0][0]) : WWMath::Atan2f(body.Y, body.X) - WWMath::Atan2f(f.ahead.Y, f.ahead.X);
			if (b.lives && f.clip != list[0].clip && f.clip != list[1].clip)		// his getting up begins where these two end
				continue;
			const Real c = WWMath::Cosf(yaw), s = WWMath::Sinf(yaw);
			const Vector3 chest(f.chest.X * c - f.chest.Y * s, f.chest.X * s + f.chest.Y * c, f.chest.Z);
			h = h * 2654435761u + 12345u;
			const Real off = b.lives ? ((f.chest.Z > 0.0f) == (b.back != 0) ? 0.0f : 1.0f) : (chest - front).Length() + 0.6f * (Real)((h >> 16) % 100u) / 100.0f
				+ (f.used && TheGameLogic->getFrame() - f.used < 150u ? 0.5f : 0.0f);			// not the same one side by side
			if (off < best)
			{
				best = off;
				b.fall = &f;
				b.yaw = yaw;
			}
		}
		if (!b.fall || b.lives)
			return;
		const_cast<Fall *>(b.fall)->used = max(1u, TheGameLogic->getFrame());
		for (Int side = 0; side < 2; ++side)
		{
			std::vector<const Fall *> alike;												// he lies on the same side of his body there
			for (const Fall& f : list)
				if ((f.chest - b.fall->chest).Length() < 0.7f)
					alike.push_back(&f);
			h = h * 2654435761u + 12345u;
			b.arm[side] = alike.empty() ? nullptr : alike[(h >> 16) % alike.size()];
		}
	}

	/// the bones from the points
	Shape shapeOf( const Body& b, Real share )
	{
		const Vector3 origin(b.originX, b.originY, 0.0f);
		Vector3 p[UADoll::ALL];
		for (Int i = 0; i < UADoll::ALL; ++i)
			p[i] = b.before[i] + (b.doll.at[i] - b.before[i]) * share;
		const Vector3 *o = b.first;
		const Quaternion pelvis = frameOf(p[UADoll::WAIST] - p[UADoll::HIPS], p[UADoll::THIGH_L] - p[UADoll::THIGH_R]) * b.pelvis;
		const Quaternion chest = frameOf(p[UADoll::NECK] - p[UADoll::WAIST], p[UADoll::ARM_L] - p[UADoll::ARM_R]) * b.chest;
		const auto limb = [&]( const Quaternion& above, Int from, Int to )
		{
			return between(above.Rotate_Vector(o[to] - o[from]), p[to] - p[from]) * above;
		};
		Quaternion by[BONES];
		by[B_HIPS] = pelvis;
		by[B_SPINE1] = mix(pelvis, chest, 0.35f);
		by[B_SPINE2] = mix(pelvis, chest, 0.7f);
		by[B_SPINE3] = by[B_SHOULDER_L] = by[B_SHOULDER_R] = chest;
		by[B_HEAD] = limb(chest, UADoll::NECK, UADoll::HEAD);
		by[B_NECK] = mix(chest, by[B_HEAD], 0.5f);
		by[B_ARM_L] = limb(chest, UADoll::ARM_L, UADoll::ELBOW_L);
		by[B_ELBOW_L] = by[B_HAND_L] = limb(by[B_ARM_L], UADoll::ELBOW_L, UADoll::HAND_L);
		by[B_ARM_R] = limb(chest, UADoll::ARM_R, UADoll::ELBOW_R);
		by[B_ELBOW_R] = by[B_HAND_R] = limb(by[B_ARM_R], UADoll::ELBOW_R, UADoll::HAND_R);
		by[B_THIGH_L] = limb(pelvis, UADoll::THIGH_L, UADoll::KNEE_L);
		by[B_KNEE_L] = by[B_FOOT_L] = by[B_TOE_L] = limb(by[B_THIGH_L], UADoll::KNEE_L, UADoll::FOOT_L);
		by[B_THIGH_R] = limb(pelvis, UADoll::THIGH_R, UADoll::KNEE_R);
		by[B_KNEE_R] = by[B_FOOT_R] = by[B_TOE_R] = limb(by[B_THIGH_R], UADoll::KNEE_R, UADoll::FOOT_R);
		by[B_GUN] = limb(Quaternion(true), UADoll::STOCK, UADoll::BARREL);

		Shape s;
		for (Int i = 0; i < BONES; ++i)
			s.turn[i] = by[i] * b.turned[i];
		s.hips = p[UADoll::HIPS] + origin;
		s.gun = p[UADoll::STOCK] + origin;
		return s;
	}

	void pose( Body& b, const Matrix3D& root, Real share, Real now )
	{
		const Real since = b.fall ? now - b.landed : 0.0f;
		const Real clipped = b.fall ? min(1.0f, since / BLENDS) : 0.0f, part = clipped * clipped * (3.0f - 2.0f * clipped);
		Shape s = part < 1.0f ? shapeOf(b, share) : Shape();
		if (part > 0.0f)
		{
			Shape c = clipShape(b, b.fall->clip, min(b.fall->last, b.fall->from + since));
			const Quaternion turn(0.0f, 0.0f, WWMath::Sinf(b.yaw * 0.5f), WWMath::Cosf(b.yaw * 0.5f));
			// who gets up again lies as his place and heading ask for, a dead man lies with his hips on his place
			const Vector3 place = root.Get_Translation(), from = b.lives ? Vector3(0.0f, 0.0f, 0.0f) : Vector3(b.fall->hips.X, b.fall->hips.Y, 0.0f);
			Real alongX, alongY;
			UABlast_slope(place.X, place.Y, &alongX, &alongY);
			const Quaternion slope = between(Vector3(0.0f, 0.0f, 1.0f), Vector3(-alongX, -alongY, 1.0f)), lies = slope * turn;
			c.hips = lies.Rotate_Vector((c.hips - from) * S) + place;
			c.gun = lies.Rotate_Vector((c.gun - from) * S) + place;
			for (Int side = 0; side < 2; ++side)
			{
				const Fall *other = b.arm[side];
				if (!other || other == b.fall)
					continue;
				const Int upper = side == 0 ? B_ARM_L : B_ARM_R;
				const Shape o = clipShape(b, other->clip, min(other->last, other->from + since), upper);
				const Quaternion by = c.turn[B_SPINE3] * Inverse(o.turn[B_SPINE3]);
				for (Int i = upper; i < upper + 3; ++i)
					c.turn[i] = by * o.turn[i];
			}
			for (Int i = 0; i < BONES; ++i)
			{
				c.turn[i] = lies * c.turn[i];
				if (part < 1.0f)
					c.turn[i] = mix(s.turn[i], c.turn[i], part);
			}
			if (part < 1.0f)
			{
				c.hips = s.hips + (c.hips - s.hips) * part;
				c.gun = s.gun + (c.gun - s.gun) * part;
			}
			s = c;
		}
		const Quaternion stands = Build_Quaternion(root);
		for (Int i = 0; i < BONES; ++i)
			b.turn[i] = Normalize(Inverse(SKELETON[i].parent < 0 ? stands : s.turn[SKELETON[i].parent]) * s.turn[i]);
		Vector3 at;
		Matrix3D::Inverse_Transform_Vector(root, s.hips, &at);
		b.hips = at * (1.0f / S) - b.hipsBase;
		Matrix3D::Inverse_Transform_Vector(root, s.gun, &at);
		b.gun = at * (1.0f / S) - b.gunBase;
	}

	/// a low skirt that rolls out from under him
	void dust( const Vector3& at )
	{
		const float x = at.X, y = at.Y, z = TheTerrainLogic->getGroundHeight(x, y) + 1.0f, colour[3] = { 0.76f, 0.66f, 0.53f };
		for (Int i = 0; i < 6; ++i)
		{
			const float a = 1.0472f * i + GameClientRandomValueReal(-0.4f, 0.4f), v = GameClientRandomValueReal(4.0f, 10.0f);
			const float from[3] = { x + WWMath::Cosf(a) * 2.5f, y + WWMath::Sinf(a) * 2.5f, z }, drift[3] = { WWMath::Cosf(a) * v, WWMath::Sinf(a) * v, GameClientRandomValueReal(0.4f, 1.6f) };
			UAPuff_add(from, drift, colour, GameClientRandomValueReal(0.7f, 1.6f), GameClientRandomValueReal(1.2f, 2.2f), GameClientRandomValueReal(2.6f, 4.4f), GameClientRandomValueReal(0.22f, 0.38f), 0.0f);
		}
	}

}

namespace
{
	/// self-test: what all bodies of one logic frame cost
	struct Cost
	{
		static double now()
		{
#ifdef __linux__
			timespec t;														// of this thread alone: the pictures of the cloud are drawn by the same processor
			clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
			return t.tv_sec * 1000.0 + t.tv_nsec / 1000000.0;
#else
			return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
#endif
		}
		const Bool on = UASelfTest_on();
		const double begins = on ? now() : 0.0;
		~Cost()
		{
			static UnsignedInt s_frame = 0;
			static Real s_sum = 0.0f, s_worst = 0.0f;
			static Int s_men = 0;
			if (!on)
				return;
			const UnsignedInt frame = TheGameLogic->getFrame();
			if (frame != s_frame)
			{
				if (s_sum > s_worst || s_men > 30)
					fprintf(stderr, "[LIMBS] frame %u: %d bodies, %.3f ms\n", s_frame, s_men, s_sum);
				s_worst = max(s_worst, s_sum);
				s_sum = 0.0f;
				s_men = 0;
				s_frame = frame;
			}
			s_sum += (Real)(now() - begins);
			++s_men;
		}
	};
}

Bool UALimbs_show( const Object *obj, RenderObjClass *model, const Matrix3D& root )
{
	if (!obj || !model || model->Class_ID() != RenderObjClass::CLASSID_HLOD)
		return FALSE;
	HTreeClass *tree = const_cast<HTreeClass *>(model->Get_HTree());
	if (!tree)
		return FALSE;
	const UnsignedInt frame = TheGameLogic->getFrame();
	UABlastThrow t;
	const Cost cost;
	const Bool flies = UABlast_limbs(obj, &t);
	auto it = s_bodies.find(obj->getID());
	if (it != s_bodies.end() && (frame < it->second->since || (!flies && !(it->second->rests && obj->isEffectivelyDead()))))
	{
		s_bodies.erase(it);
		it = s_bodies.end();
	}
	if (it == s_bodies.end() || (flies && it->second->since != t.since))
	{
		tree->UA_Give_None();
		if (!flies)
		{
			readAhead(obj, model, frame);
			return FALSE;
		}
		if (it == s_bodies.end() && (Int)s_bodies.size() >= MOST)
		{
			for (auto old = s_bodies.begin(); old != s_bodies.end(); )
				old = frame - old->second->shown > FORGETS ? s_bodies.erase(old) : std::next(old);
			if ((Int)s_bodies.size() >= MOST)
				return FALSE;
		}
		std::unique_ptr<Body> fresh = std::make_unique<Body>();
		if (!begin(*fresh, obj, model, root, t))
			return FALSE;
		it = s_bodies.insert_or_assign(obj->getID(), std::move(fresh)).first;
	}
	Body& b = *it->second;
	b.shown = frame;
	if (b.tree != tree && !findBones(b, tree))
		return FALSE;
	if (!b.rests)
	{
		s_originX = b.originX;
		s_originY = b.originY;
		const Real now = max(0.0f, ((Real)(frame - b.since) - 1.0f + TheFramePacer->getLogicFramePhase()) * 2.0f);		/* as Drawable::uaGlide */
		Vector3 lead = root.Get_Translation() - Vector3(b.originX, b.originY, 0.0f);
		if (b.lives)														// there his hips lie in the clips of falling and getting up
			lead += Vector3(root[0][0], root[1][0], 0.0f) * ((b.back ? -5.5f : 4.5f) * S * min(1.0f, now * 0.5f / b.air));
		while (b.doll.steps < now && !b.doll.asleep)
		{
			for (Int i = 0; i < UADoll::ALL; ++i)
				b.before[i] = b.doll.at[i];
			b.doll.step(lead, root[0][0], root[1][0], ground);
			if (b.doll.hit)
			{
				dust(b.doll.at[UADoll::WAIST] + Vector3(b.originX, b.originY, 0.0f));
				choose(b, obj, model, root);
				b.landed = b.doll.steps * 0.5f;
			}
		}
		pose(b, root, b.doll.asleep ? 1.0f : max(0.0f, min(1.0f, 1.0f - (b.doll.steps - now))), now * 0.5f);
		b.rests = b.fall ? now * 0.5f > b.landed + max(BLENDS, b.fall->last - b.fall->from) + 10.0f : b.doll.asleep;
	}
	for (Int i = 0; i < BONES; ++i)
		tree->UA_Give(b.bone[i], b.turn[i], i == B_HIPS ? b.hips : i == B_GUN ? b.gun : Vector3(0.0f, 0.0f, 0.0f));
	return TRUE;
}
