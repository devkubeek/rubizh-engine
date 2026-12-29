// UA build, Rubizh map: ground machines have weight, see UARide.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/Player.h"
#include "GameClient/Drawable.h"
#include "GameClient/UAHud.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/UABump.h"
#include "GameLogic/UARide.h"
#include "GameLogic/Module/AIUpdate.h"

namespace
{
	const Real FPS = LOGICFRAMES_PER_SECOND;
	const Real DEG = PI / 180.0f;

	/// light, heavy
	struct Pair { Real light, heavy; Real of( Real weight ) const { return light + (heavy - light) * weight; } };

	// the movement
	const Pair SPEEDS = { 42.0f, 26.0f };				///< units a second: this quick is light, this slow is heavy
	const Pair GATHER = { 0.45f, 1.0f };				///< seconds from standing to full speed
	const Pair STOP = { 0.35f, 0.7f };					///< seconds from full speed to standing
	const Pair TURN = { 150.0f, 95.0f };				///< degrees a second, tracks turning on the spot
	const Pair TURN_START = { 0.17f, 0.30f };		///< seconds until it turns that fast
	const Real AT_ONCE = 400.0f;								///< units a second for each second: rules above this mean "at once"

	// the picture
	const Pair LEAN = { 0.035f, 0.085f };				///< degrees for each unit a second gained or lost in a second
	const Real LEAN_SIDE = 0.6f;								///< of that in a turn
	const Pair SPRING = { 10.0f, 6.5f };				///< radians a second
	const Pair DAMP = { 0.50f, 0.38f };					///< below 1 = it swings past and settles
	const Pair KICK = { 0.34f, 0.17f };
	const Real MOST = 6.5f * DEG;
	const Real GROUND_SPRING = 13.0f, GROUND_DAMP = 0.8f;
	const Real RUMBLE = 0.22f * DEG;						///< small bumps of the ground at full speed
	const Real BUMP_SPRING = 14.0f, BUMP_DAMP = 0.45f;	///< wheels in a crater
	const Real BELLY = 0.9f;										///< units: so far the ground may come up between the wheels before it lifts the machine
	const Real MOST_WAY = 8.0f;									///< units in a frame: more is no driving, it was put there

	Real clamped( Real x, Real most ) { return x > most ? most : x < -most ? -most : x; }

	/// one frame of a spring; rate in radians a frame, stiff in radians a second
	void spring( Real &x, Real &rate, Real goal, Real stiff, Real damp )
	{
		const Int PARTS = 3;
		const Real w = stiff / FPS / PARTS;
		Real v = rate / PARTS;
		for (Int i = 0; i < PARTS; ++i)
		{
			v += w * w * (goal - x) - 2.0f * damp * w * v;
			x += v;
		}
		rate = v * PARTS;
	}

	/// what craters and trenches add under the four corners of a machine
	struct Corners { Real front, back, left, right; };
	Corners bumps( const Coord3D *at, const Coord3D *dir, Real lengthHalf, Real widthHalf )
	{
		Real h[2][2];
		for (Int i = 0; i < 2; ++i)
			for (Int j = 0; j < 2; ++j)
			{
				const Real along = i ? -lengthHalf : lengthHalf, aside = j ? -widthHalf : widthHalf;		// aside > 0: left
				h[i][j] = UABump_height(at->x + dir->x * along - dir->y * aside, at->y + dir->y * along + dir->x * aside);
			}
		// it lies on whatever is higher under its middle: a heap of earth does not come up through the hull
		const Real PRESSED = 0.6f;
		const Real middle = UABump_height(at->x, at->y) - PRESSED - (h[0][0] + h[0][1] + h[1][0] + h[1][1]) * 0.25f;
		if (middle > 0.0f)
			for (Int i = 0; i < 4; ++i)
				h[i / 2][i % 2] += middle;
		const Corners c = { (h[0][0] + h[0][1]) * 0.5f, (h[1][0] + h[1][1]) * 0.5f, (h[0][0] + h[1][0]) * 0.5f, (h[0][1] + h[1][1]) * 0.5f };
		return c;
	}
}

Bool UARide_on( const Object *obj )
{
	const Player *owner = obj->getControllingPlayer();
	return owner && UAHud_side(owner) != 0 && obj->isKindOf(KINDOF_VEHICLE) && !obj->isKindOf(KINDOF_AIRCRAFT);
}

Real UARide_weight( Real topSpeed )
{
	const Real w = (SPEEDS.light - topSpeed * FPS) / (SPEEDS.light - SPEEDS.heavy);
	return w < 0.0f ? 0.0f : w > 1.0f ? 1.0f : w;
}

Real UARide_pull( Real rules, Real topSpeed )
{
	return rules * FPS * FPS < AT_ONCE ? rules : topSpeed / (GATHER.of(UARide_weight(topSpeed)) * FPS);
}

Real UARide_brakes( Real rules, Real topSpeed )
{
	return rules * FPS * FPS < AT_ONCE ? rules : topSpeed / (STOP.of(UARide_weight(topSpeed)) * FPS);
}

Real UARide_turnRate( Real rules, Real topSpeed )
{
	const Real most = TURN.of(UARide_weight(topSpeed)) * DEG / FPS;
	return rules < most ? rules : most;
}

Real UARide_turn( Real wanted, Real most, Real topSpeed, Real &now )
{
	const Real left = WWMath::Fabs(wanted);
	const Real gain = most / (TURN_START.of(UARide_weight(topSpeed)) * FPS);		// each frame
	Real speed = wanted < 0.0f ? -now : now;		// > 0: it already turns the right way
	if (speed < 0.0f)
		speed = 0.0f;
	speed += gain;
	const Real end = WWMath::Sqrt(2.0f * gain * left) * 0.8f + gain * 0.5f;		// so that it can still slow down
	if (speed > end)
		speed = end;
	if (speed > most)
		speed = most;
	if (speed > left)
		speed = left;
	now = wanted < 0.0f ? -speed : speed;
	return now;
}

Real UARide_kick( const Object *obj )
{
	const AIUpdateInterface *ai = obj && UARide_on(obj) ? obj->getAIUpdateInterface() : nullptr;
	const Locomotor *drive = ai ? ai->getCurLocomotor() : nullptr;
	return drive && (drive->getAppearance() == LOCO_TREADS || (drive->getAppearance() == LOCO_WHEELS_FOUR && !drive->hasSuspension())) ? KICK.of(UARide_weight(drive->uaTopSpeed())) : 1.0f;
}

void UARide_lean( const Drawable *draw, const Object *obj, Real topSpeed, Bool onGround, DrawableLocoInfo *info )
{
	UARideLean &ride = info->m_uaRide;
	const Real weight = UARide_weight(topSpeed);
	const Coord3D *at = draw->getPosition(), *dir = draw->getUnitDirectionVector2D();
	const UnsignedInt now = TheGameLogic->getFrame();
	const Real angle = draw->getOrientation(), wayX = at->x - ride.at.x, wayY = at->y - ride.at.y;
	const Bool known = ride.frame != 0 && now - ride.frame <= 2 && wayX * wayX + wayY * wayY < MOST_WAY * MOST_WAY;
	if (known && now == ride.frame)
		return;

	// speed is read from the way it made: near its goal a machine is moved without its physics knowing
	Real pull = 0.0f, turn = 0.0f;
	if (known)
	{
		const Real speed = (wayX * dir->x + wayY * dir->y) * FPS / (now - ride.frame);
		pull = clamped((speed - ride.speed) * FPS, 130.0f);
		turn = stdAngleDiff(angle, ride.angle) * FPS / (now - ride.frame);
		ride.speed = speed;
		ride.way += WWMath::Fabs(speed) / FPS;
	}
	else
		ride.speed = ride.pull = ride.side = 0.0f;
	ride.pull += (pull - ride.pull) * 0.45f;
	ride.side += (turn * ride.speed - ride.side) * 0.3f;
	ride.turn = turn;
	ride.angle = angle;
	ride.at = *at;
	ride.frame = now;

	// nose up to go, down to brake; outwards in a turn
	const Real lean = LEAN.of(weight) * DEG;
	spring(info->m_accelerationPitch, info->m_accelerationPitchRate, -lean * ride.pull, SPRING.of(weight), DAMP.of(weight));
	spring(info->m_accelerationRoll, info->m_accelerationRollRate, -lean * LEAN_SIDE * ride.side, SPRING.of(weight), DAMP.of(weight));
	info->m_accelerationPitch = clamped(info->m_accelerationPitch, MOST);
	info->m_accelerationRoll = clamped(info->m_accelerationRoll, MOST);

	if (!onGround)
	{
		ride.lift *= 0.7f;
		return;
	}
	// it stands on both ends of its tracks, not on the one point in the middle
	const Real lengthHalf = obj->getGeometryInfo().getMajorRadius() * 0.7f, widthHalf = obj->getGeometryInfo().getMinorRadius() * 0.8f;
	const PathfindLayerEnum layer = obj->getLayer();
	const Corners bump = layer == LAYER_GROUND ? bumps(at, dir, lengthHalf, widthHalf) : Corners();
	const Real front = bump.front + TheTerrainLogic->getLayerHeight(at->x + dir->x * lengthHalf, at->y + dir->y * lengthHalf, layer);
	const Real back = bump.back + TheTerrainLogic->getLayerHeight(at->x - dir->x * lengthHalf, at->y - dir->y * lengthHalf, layer);
	const Real left = bump.left + TheTerrainLogic->getLayerHeight(at->x - dir->y * widthHalf, at->y + dir->x * widthHalf, layer);
	const Real right = bump.right + TheTerrainLogic->getLayerHeight(at->x + dir->y * widthHalf, at->y - dir->x * widthHalf, layer);
	const Real middle = TheTerrainLogic->getLayerHeight(at->x, at->y, layer);
	Real pitch = lengthHalf > 1.0f ? WWMath::Atan2(back - front, 2.0f * lengthHalf) : 0.0f;
	Real roll = widthHalf > 1.0f ? WWMath::Atan2(right - left, 2.0f * widthHalf) : 0.0f;
	pitch = clamped(pitch, 35.0f * DEG);
	roll = clamped(roll, 30.0f * DEG);
	const Real share = topSpeed > 0.0f ? clamped(ride.speed / (topSpeed * FPS), 1.0f) : 0.0f;
	pitch += RUMBLE * share * (Sin(ride.way * 0.37f) + 0.6f * Sin(ride.way * 0.83f));
	roll += RUMBLE * 0.7f * share * Sin(ride.way * 0.29f + 1.0f);
	if (!known)
	{
		info->m_pitch = pitch;
		info->m_roll = roll;
		info->m_pitchRate = info->m_rollRate = 0.0f;
	}
	spring(info->m_pitch, info->m_pitchRate, pitch, GROUND_SPRING, GROUND_DAMP);
	spring(info->m_roll, info->m_rollRate, roll, GROUND_SPRING, GROUND_DAMP);
	Real lift = clamped((front + back) * 0.5f - middle, 2.5f);
	if (UARide_onWheels && lift < -BELLY)		// on the top of a bank it lies on its belly
		lift = -BELLY;
	ride.lift += (lift - ride.lift) * 0.3f;
}

Bool UARide_onWheels = TRUE;

// The slope of the triangle under the middle says nothing about the edge of a road or a bank: there a pickup lay on its side with
// two wheels under the ground.
void UARide_stand( const Drawable *draw, const Object *obj, UAStand *stand )
{
	const Real lengthHalf = max(1.0f, obj->getGeometryInfo().getMajorRadius() * 0.7f), widthHalf = max(1.0f, obj->getGeometryInfo().getMinorRadius() * 0.8f);
	const Coord3D *at = draw->getPosition(), *dir = draw->getUnitDirectionVector2D();
	const PathfindLayerEnum layer = obj->getLayer();
	const auto ground = [&]( Real along, Real left )
	{
		along *= lengthHalf;
		left *= widthHalf;
		return TheTerrainLogic->getLayerHeight(at->x + dir->x * along - dir->y * left, at->y + dir->y * along + dir->x * left, layer);
	};
	const Real fl = ground(1, 1), fr = ground(1, -1), rl = ground(-1, 1), rr = ground(-1, -1), middle = ground(0, 0);
	const Real mean = (fl + fr + rl + rr) * 0.25f, nose = (fl + fr - rl - rr) * 0.25f, side = (fl + rl - fr - rr) * 0.25f;		// at the wheels, against the mean
	stand->pitch = clamped(-WWMath::Atan2(nose, lengthHalf), 35.0f * DEG);
	stand->roll = clamped(-WWMath::Atan2(side, widthHalf), 30.0f * DEG);
	stand->length = lengthHalf;
	stand->width = widthHalf;
	for (Int i = 0; i < 2; ++i)
		for (Int j = 0; j < 2; ++j)
		{
			const Real along = i ? -lengthHalf : lengthHalf, left = j ? -widthHalf : widthHalf;
			stand->under[i][j] = (i ? (j ? rr : rl) : (j ? fr : fl)) - middle
				+ (layer == LAYER_GROUND ? UABump_height(at->x + dir->x * along - dir->y * left, at->y + dir->y * along + dir->x * left) : 0.0f);
		}
	Real up = middle - mean;
	up = max(up, max(ground(0.5f, 0) - mean - nose * 0.5f, ground(-0.5f, 0) - mean + nose * 0.5f));
	up = max(up, max(ground(0, 1) - mean - side, ground(0, -1) - mean + side));
	stand->lift = clamped(mean - middle + max(0.0f, up - BELLY), 6.0f);
}

void UARide_bumps( const Drawable *draw, const Object *obj, UARideLean *ride, Real *goalPitch, Real *goalRoll )
{
	const Real lengthHalf = obj->getGeometryInfo().getMajorRadius() * 0.7f, widthHalf = obj->getGeometryInfo().getMinorRadius() * 0.8f;
	Corners bump = Corners();
	if (obj->getLayer() == LAYER_GROUND)
		bump = bumps(draw->getPosition(), draw->getUnitDirectionVector2D(), lengthHalf, widthHalf);
	*goalPitch = lengthHalf > 1.0f ? WWMath::Atan2(bump.back - bump.front, 2.0f * lengthHalf) : 0.0f;
	*goalRoll = widthHalf > 1.0f ? WWMath::Atan2(bump.right - bump.left, 2.0f * widthHalf) : 0.0f;
	spring(ride->bumpPitch, ride->bumpPitchRate, *goalPitch, BUMP_SPRING, BUMP_DAMP);
	spring(ride->bumpRoll, ride->bumpRollRate, *goalRoll, BUMP_SPRING, BUMP_DAMP);
	ride->lift += ((bump.front + bump.back) * 0.5f - ride->lift) * 0.4f;
}
