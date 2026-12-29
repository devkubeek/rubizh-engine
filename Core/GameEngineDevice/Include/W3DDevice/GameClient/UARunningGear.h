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

/// The tracks of one model.
class UATracks
{
public:
	UATracks();
	~UATracks();

	void collect( RenderObjClass *robj );	///< takes the TREADS meshes of the model
	void drive( const Object *obj );			///< moves them on, once per logic frame

private:
	UATracks( const UATracks & ) = delete;
	UATracks &operator=( const UATracks & ) = delete;

	void release();

	enum { MAX_TRACKS = 4 };

	struct Track
	{
		RenderObjClass *m_mesh;
		RenderObjClass::Material_Override m_material;	///< carries the present offset of the picture
		Real m_slope;		///< change of the picture along the machine on the ground side, sign included
		Real m_side;		///< distance from the middle of the machine, left is positive
	};

	Track m_track[MAX_TRACKS];
	Int m_count;
	Real m_dirX, m_dirY;	///< nose in the frame before
	Bool m_known;
};
