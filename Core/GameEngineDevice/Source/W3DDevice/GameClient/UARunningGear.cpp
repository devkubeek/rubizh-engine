/** UA build: wheels and tracks that follow the ground, see the header. */

#include <math.h>
#include <string.h>

#include "Common/FramePacer.h"
#include "GameLogic/Object.h"
#include "GameLogic/UAMud.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "W3DDevice/GameClient/UARunningGear.h"
#include "WW3D2/mapper.h"
#include "WW3D2/matinfo.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WWMath/aabox.h"

// More than these in a frame and the eye sees the next spoke or link as the one before.
static const Real WHEEL_MOST = 0.36f;		// radians, a wheel has six to eight holes
static const Real TRACK_MOST = 0.055f;		// of the picture, which shows eight links

/// Exact while slow, never above the limit.
static Real eased( Real step, Real most )
{
	const Real part = 1.0f - expf(-fabsf(step) / most);
	return step < 0.0f ? -most * part : most * part;
}

Real UAGear_way( const Object *obj )
{
	const PhysicsBehavior *physics = obj->getPhysics();
	if (physics == nullptr)
		return 0.0f;
	Coord3D nose;
	obj->getUnitDirectionVector2D(nose);
	const Coord3D *vel = physics->getVelocity();
	return vel->x * nose.x + vel->y * nose.y;
}

Real UAGear_wheelRadius( RenderObjClass *robj, Int bone )
{
	Real radius = 0.0f;
	if (robj == nullptr || bone <= 0)
		return radius;
	for (Int i = 0; i < robj->Get_Num_Sub_Objects(); ++i)
	{
		RenderObjClass *sub = robj->Get_Sub_Object(i);
		if (sub == nullptr)
			continue;
		if (sub->Class_ID() == RenderObjClass::CLASSID_MESH && robj->Get_Sub_Object_Bone_Index(sub) == bone)
		{
			AABoxClass box;
			sub->Get_Obj_Space_Bounding_Box(box);
			radius = max(radius, max(box.Extent.X, box.Extent.Z));
		}
		REF_PTR_RELEASE(sub);
	}
	return radius * robj->Get_ObjectScale();
}

Real UAGear_wheelStep( Real way, Real radius, Bool spins )
{
	if (radius <= 0.0f)
		return 0.0f;
	return eased((spins ? 3.5f : 1.0f) * way / radius, WHEEL_MOST);
}

void UAGear::step( const UAGearPose &now )
{
	m_from = m_known ? m_to : now;
	m_to = now;
	m_known = TRUE;
}

UAGearPose UAGear::shown() const
{
	const Real t = TheFramePacer->uaPhase();
	UAGearPose p;
	p.turn = m_from.turn + stdAngleDiff(m_to.turn, m_from.turn) * t;
	p.steer = WWMath::Lerp(m_from.steer, m_to.steer, t);
	p.cab = WWMath::Lerp(m_from.cab, m_to.cab, t);
	p.trailer = WWMath::Lerp(m_from.trailer, m_to.trailer, t);
	p.frontLeft = WWMath::Lerp(m_from.frontLeft, m_to.frontLeft, t);
	p.frontRight = WWMath::Lerp(m_from.frontRight, m_to.frontRight, t);
	p.rearLeft = WWMath::Lerp(m_from.rearLeft, m_to.rearLeft, t);
	p.rearRight = WWMath::Lerp(m_from.rearRight, m_to.rearRight, t);
	return p;
}

/// Change of U along X on the side that lies on the ground.
static Real groundSlope( MeshModelClass *model )
{
	const Vector3 *point = model->Get_Vertex_Array();
	const Vector2 *uv = model->Get_UV_Array(0, 0);
	const TriIndex *poly = model->Get_Polygon_Array();
	if (point == nullptr || uv == nullptr || poly == nullptr)
		return 0.0f;

	Real sum = 0.0f, weight = 0.0f;
	for (Int i = 0; i < model->Get_Polygon_Count(); ++i)
	{
		const Vector3 a = point[poly[i].J] - point[poly[i].I];
		const Vector3 b = point[poly[i].K] - point[poly[i].I];
		const Real up = a.X * b.Y - a.Y * b.X;	// twice the area seen from above
		const Real tilt = fabsf(a.Y * b.Z - a.Z * b.Y) + fabsf(a.Z * b.X - a.X * b.Z);
		if (up >= -0.0001f || tilt > -0.3f * up)
			continue;		// not a face that looks down
		const Real ua = uv[poly[i].J].X - uv[poly[i].I].X;
		const Real ub = uv[poly[i].K].X - uv[poly[i].I].X;
		sum -= ua * b.Y - ub * a.Y;		// slope times area
		weight -= up;
	}
	return weight > 0.0f ? sum / weight : 0.0f;
}

UATracks::UATracks() : m_count(0), m_dirX(0.0f), m_dirY(0.0f), m_known(FALSE)
{
	for (Int i = 0; i < MAX_TRACKS; ++i)
	{
		m_track[i].m_mesh = nullptr;
		m_track[i].m_slope = 0.0f;
		m_track[i].m_from = m_track[i].m_to = 0.0f;
		m_track[i].m_side = 0.0f;
	}
}

UATracks::~UATracks()
{
	release();
}

void UATracks::release()
{
	for (Int i = 0; i < m_count; ++i)
		REF_PTR_RELEASE(m_track[i].m_mesh);
	m_count = 0;
}

void UATracks::collect( RenderObjClass *robj )
{
	release();
	m_known = FALSE;
	if (robj == nullptr)
		return;

	for (Int i = 0; i < robj->Get_Num_Sub_Objects() && m_count < MAX_TRACKS; ++i)
	{
		RenderObjClass *sub = robj->Get_Sub_Object(i);
		if (sub == nullptr)
			continue;
		const char *name = sub->Class_ID() == RenderObjClass::CLASSID_MESH ? sub->Get_Name() : nullptr;
		name = name ? strchr(name, '.') : nullptr;
		MaterialInfoClass *mat = name && _strnicmp(name + 1, "TREADS", 6) == 0 ? sub->Get_Material_Info() : nullptr;
		if (mat)
		{
			for (Int j = 0; j < mat->Vertex_Material_Count(); ++j)
			{
				TextureMapperClass *mapper = mat->Peek_Vertex_Material(j)->Peek_Mapper();
				if (mapper == nullptr || mapper->Mapper_ID() != TextureMapperClass::MAPPER_ID_LINEAR_OFFSET)
					continue;
				((LinearOffsetTextureMapperClass *)mapper)->Set_UV_Offset_Delta(Vector2(0, 0));	// no scrolling by itself

				AABoxClass box;
				sub->Get_Obj_Space_Bounding_Box(box);
				Track &track = m_track[m_count++];
				sub->Add_Ref();
				track.m_mesh = sub;
				track.m_material.customUVOffset = Vector2(0, 0);
				track.m_from = track.m_to = 0.0f;
				track.m_side = box.Center.Y;
				track.m_slope = groundSlope(((MeshClass *)sub)->Peek_Model());
				sub->Set_User_Data(&track.m_material);
				break;
			}
			REF_PTR_RELEASE(mat);
		}
		REF_PTR_RELEASE(sub);
	}
}

void UATracks::drive( const Object *obj )
{
	if (m_count == 0)
		return;

	Coord3D nose;
	obj->getUnitDirectionVector2D(nose);
	const Real turn = m_known ? atan2f(m_dirX * nose.y - m_dirY * nose.x, m_dirX * nose.x + m_dirY * nose.y) : 0.0f;
	m_dirX = nose.x;
	m_dirY = nose.y;
	m_known = TRUE;

	const Real way = UAGear_way(obj) * (UAMud_spins(obj) ? 1.7f : 1.0f);
	for (Int i = 0; i < m_count; ++i)
	{
		Track &track = m_track[i];
		// A turn to the left takes the left track back. The links on the ground stay where they lie.
		track.m_from = track.m_to - floorf(track.m_to);
		track.m_to = track.m_from + eased((way - turn * track.m_side) * track.m_slope, TRACK_MOST);
	}
}

void UATracks::show()
{
	const Real t = TheFramePacer->uaPhase();
	for (Int i = 0; i < m_count; ++i)
	{
		const Real u = WWMath::Lerp(m_track[i].m_from, m_track[i].m_to, t);
		m_track[i].m_material.customUVOffset.Set(u - floorf(u), 0);
	}
}
