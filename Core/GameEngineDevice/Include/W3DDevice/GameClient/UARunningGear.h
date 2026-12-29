/** UA build: wheels and tracks that follow the ground.
	Wheels turn by the way driven divided by their own radius, tracks run by the way driven at their own
	side, so they start and stop with the machine and run against each other when it turns on the spot. */
#pragma once

#include "WW3D2/rendobj.h"

class Object;

/// Way driven along the nose of the machine in this logic frame, negative while it backs off.
Real UAGear_way( const Object *obj );

/// Radius of the wheel that hangs on this bone, 0 if the model has none there.
Real UAGear_wheelRadius( RenderObjClass *robj, Int bone );

/// Angle a wheel turns in this frame. Eased off at speed, or the spokes would seem to run backwards.
Real UAGear_wheelStep( Real way, Real radius, Bool spins );

/// Where the wheels, the cab and the trailer stand. The match gives it thirty times a second, the picture shows what lies between.
struct UAGearPose
{
	Real turn = 0.0f, steer = 0.0f, cab = 0.0f, trailer = 0.0f;
	Real frontLeft = 0.0f, frontRight = 0.0f, rearLeft = 0.0f, rearRight = 0.0f;		///< heights of the wheels on their springs
};

class UAGear
{
public:
	void step( const UAGearPose &now );		///< once per logic frame
	UAGearPose shown() const;							///< for this picture
	Bool known() const { return m_known; }

private:
	UAGearPose m_from, m_to;
	Bool m_known = FALSE;
};

/// The tracks of one model.
class UATracks
{
public:
	UATracks();
	~UATracks();

	void collect( RenderObjClass *robj );	///< takes the TREADS meshes of the model
	void drive( const Object *obj );			///< moves them on, once per logic frame
	void show();													///< for every picture

private:
	UATracks( const UATracks & ) = delete;
	UATracks &operator=( const UATracks & ) = delete;

	void release();

	enum { MAX_TRACKS = 4 };

	struct Track
	{
		RenderObjClass *m_mesh;
		RenderObjClass::Material_Override m_material;	///< carries the present offset of the picture
		Real m_from, m_to;	///< offset at the last frame of the logic and at this one
		Real m_slope;		///< change of the picture along the machine on the ground side, sign included
		Real m_side;		///< distance from the middle of the machine, left is positive
	};

	Track m_track[MAX_TRACKS];
	Int m_count;
	Real m_dirX, m_dirY;	///< nose in the frame before
	Bool m_known;
};
