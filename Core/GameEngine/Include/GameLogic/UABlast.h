// UA build, Rubizh map: an explosion throws infantry. Where a man lands follows from the place and the strength of the explosion and is the same
// on every computer; the arc, the somersaults and the clips are only drawn. Who lives gets up by himself, at once if he has an order; for a few
// seconds nothing throws him again. The dead fly by the same rule instead of in a random direction.
// Game logic without random numbers (a scatter of the id and the frame). Not saved: after loading everybody stands.
// The one switch: UABLAST_ON. The numbers: the top of UABlast.cpp.
#pragma once

#include "Lib/BaseType.h"
#include "Common/GameType.h"

class DamageInfoInput;
class Matrix3D;
class Object;

const Bool UABLAST_ON = TRUE;					///< FALSE: as before

/// what a man shows instead of his usual clip; the clips are those of the soldiers (tools/soldiers), each has an older one in its place, see W3DModelDraw
enum UAPose
{
	UAPOSE_NONE, UAPOSE_KNOCKED_BACK, UAPOSE_KNOCKED_FRONT,			///< off his feet: he ends on his back or on his belly
	UAPOSE_AIR,																									///< thrown high, he turns over
	UAPOSE_HITS_BACK, UAPOSE_HITS_FRONT,												///< on the ground again
	UAPOSE_LIES_BACK, UAPOSE_LIES_FRONT, UAPOSE_RISES_BACK, UAPOSE_RISES_FRONT,
	UAPOSE_FALLS, UAPOSE_DRAGGED, UAPOSE_DRAGS, UAPOSE_DRESSES,	///< wounded and helper, UARescue.h
	UAPOSE_DEAD_BACK, UAPOSE_DEAD_FRONT,
	UAPOSE_FALLS_FRONT, UAPOSE_CRAWLS,
	UAPOSE_TAKES, UAPOSE_LIFTED, UAPOSE_LETS, UAPOSE_LAID, UAPOSE_STANDS, UAPOSE_TREATED, UAPOSE_SHOOTS,	///< the scene of two bodies, tools/cover/duo.py
	UAPOSE_HURRIES, UAPOSE_STEPS_UP, UAPOSE_DROPS, UAPOSE_HOPS, UAPOSE_LEAPS, UAPOSE_CLIMBS,	///< into machines, in and out of trenches, UABoard.h
	UAPOSE_COUNT
};

// ---- game logic
/// around the damage of one explosion (WeaponTemplate::dealDamageInternal): who is hit in between flies away from its middle
class UABlastHere
{
public:
	UABlastHere( const Coord3D *at, Real radius, Real damage, Int damageType, Int deathType );
	~UABlastHere();
private:
	Coord3D m_at;
	Real m_radius, m_damage;
	Bool m_throws;
};
Bool UABlast_here();																												///< an explosion that throws is being reckoned just now
void UABlast_logicUpdate();
void UABlast_hit( Object *victim, const DamageInfoInput& in, Real lost );		///< he has lost that much health and lives
Bool UABlast_dies( Object *victim, ObjectID from, Bool flings );						///< TRUE = he flies by our rule; flings: the rules of the game would throw this dead man
void UABlast_rise( Object *man, Bool back );																///< he lies there and gets up now
Bool UABlast_flies( ObjectID unit );																				///< he has not come down yet
Bool UABlast_stops( const Object *obj );																		///< he does nothing by himself now, orders wait (wounded too)

// ---- drawing only
void UABlast_draw( const Object *obj, Matrix3D *mtx );
Bool UABlast_ducks( const Object *obj );																			///< hit or shaken a moment ago: he runs bent
/// his body follows the points of UADoll (UALimbs.cpp) while this is TRUE; a model without such bones is moved by UABlast_arc
struct UABlastThrow { UnsignedInt since; Coord3D from, to, middle; Real air, top; Bool dead, back; };
Bool UABlast_limbs( const Object *obj, UABlastThrow *out );
void UABlast_arc( const Object *obj, Matrix3D *mtx );
void UABlast_slope( Real x, Real y, Real *alongX, Real *alongY );						///< how much the ground rises there under a lying man, a unit a unit
Bool UABlast_kneels( const Object *obj );																		///< an explosion near him forces him on one knee
UAPose UABlast_pose( const Object *obj, Real *rate );												///< rate: speed of the clip; of the wounded too

// ---- self-test
void UABlast_test( Bool on );
void UABlast_print();
