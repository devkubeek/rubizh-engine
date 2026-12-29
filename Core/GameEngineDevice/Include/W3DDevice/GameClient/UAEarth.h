// UA build: what an explosion throws up (UAEarth.cpp): earth in jets, clods that fall and stay, sparks, a splash of dark earth on
// the ground, dust that rolls outwards and settles. Beside the fireball of the particles. Only the look: nothing of it is known to the match.
#pragma once

#include <vector>

/// fire and smoke (UABillows.h, UASmokes.h), KINDS * CELL points wide, ROWS * CELL high. Worked out beside the game; null until it is there
const std::vector<unsigned int> *UASmoke_picture();

/// before the smoke is drawn: nothing covers the land yet (the alpha of the picture)
void UASmoke_cleanCover();

struct UARingsLook;

typedef float (*UAEarthGround)( float x, float y );

/// what went off: a grenade is a blink with thin jets, a mine a steep column of earth, a shell a wide cone, a rocket mostly fire, a machine a
/// ball that rolls up into black smoke, a bomb all of it
enum UABlastKind { UABLAST_GRENADE, UABLAST_MINE, UABLAST_SHELL, UABLAST_ROCKET, UABLAST_MACHINE, UABLAST_BOMB, UABLAST_SALVO };
/// fire: how much of its fire it has, a weak charge throws mostly earth. size: 1 = the shell of a tank. earth: false where there is none to throw (a bridge, water): only fire, smoke and sparks
void UAEarth_add( int kind, float x, float y, float z, float size, bool earth, float seconds, UAEarthGround ground, float fire = 1.0f );
/// did one go off here in the last three seconds: the old round fireball stays away then
bool UAEarth_covers( const float at[3], float seconds );
/// a wreck that burns: one heap of black smoke, asked again and again as long as it burns
void UAEarth_smokes( const float at[3], float size, float strength, float seconds );
/// only light
void UAEarth_glow( const float at[3], float reach, float power, float life, float seconds );
/// how far the pressure wave of the explosions pushes the grass here, in units; false: nothing is pushed anywhere now
bool UAEarth_waves( float seconds );
void UAEarth_push( float x, float y, float *dx, float *dy );
/// the flashes that are burning now, the brightest first come; age 0..1. Things round them throw shadows (W3DPostProcess::Lamp)
struct UAEarthLight { float at[3], reach, power, age; };
int UAEarth_lights( UAEarthLight *out, int most, float seconds );

/// where a bullet ends. ways: the normal of the face; 'on' = the thing it hit, for a mark that goes with it (0: stands still)
enum UAHitKind { UAHIT_EARTH, UAHIT_ARMOUR, UAHIT_WALL, UAHIT_WATER, UAHIT_FLESH, UAHIT_WOOD, UAHIT_STRAW,
	UAHIT_NO_MARK = 16 };	// added to a kind: dust and splinters only, where the true surface isn't known
void UAShot_hit( int kind, const float at[3], const float normal[3], float seconds, unsigned int on, const float local[3], const float localNormal[3] );
/// a fence or hay flies apart: planks and splinters or stalks and chaff, away from the blast. half: of its box, turned by angle
void UAEarth_burst( bool straw, const float at[3], float angle, const float half[2], float height, const float blast[3], float seconds, UAEarthGround ground );
/// tracer and flash; far things get fewer pieces
void UAShot_fly( const float from[3], const float to[3], const float colour[3], bool shown, float seconds, float flight );
/// a missile leaves its tube or rail: along = the way it flies
void UAShot_launch( const float from[3], const float along[3], float ground, float seconds );
void UAShot_gun( const float from[3], const float along[3], float ground, float seconds );
/// did a gun fire here a moment ago: the old round flame ahead of its muzzle stays away then
bool UAShot_gunHere( const float at[3], float seconds );
/// twelve numbers, the rows of a matrix: where a thing stands now; null: it is gone
typedef const float *(*UAShotPlace)( unsigned int on );
void UAShot_places( UAShotPlace place );
/// is it in the picture that was drawn last
bool UAShot_seen( const float at[3] );

/// sun: towards it. Changes states of the device: the caller has to tell W3D
void UAEarth_draw( const UARingsLook &look, float seconds, const float sun[3], float night, float rain );
/// what lies on the ground was drawn by UAEarth_draw, under all smoke; this draws what flies, over it: jets of earth, sparks, tracers, flashes
/// shader: PS_SOFT of W3DPostProcess between beginSoft and endSoft, part as it gives it; 0: with the depth buffer and hard edges
bool UAEarth_flies();
const float *UAEarth_projection();
void UAEarth_drawFlying( unsigned int shader = 0, const float *part = nullptr );
void UAEarth_clear();
void UAEarth_release();

/// W3DParticleSys.cpp: one puff among the smoke of the match. life in seconds, sizes in units, grows: units a second at first
void UAPuff_add( const float at[3], const float drift[3], const float colour[3], float life, float size, float grows, float thick, float delay );
