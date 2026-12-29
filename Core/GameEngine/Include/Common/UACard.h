#pragma once
// UA build: what the game tells the graphics layer about a render pass, beyond what Direct3D 8 can say. Apple's cards work on
// small tiles and copy the targets of every pass between tile and memory: what nobody reads again need not be copied.
struct UACard
{
	static inline bool s_depthOnly = false;		///< of the passes into textures only the depth is read later, not colour or stencil
	static inline bool s_save = true;			///< false: as it was, for comparisons
	static inline bool s_solid = true;			///< shaders without discard for draws without alpha test; false: as it was
};
