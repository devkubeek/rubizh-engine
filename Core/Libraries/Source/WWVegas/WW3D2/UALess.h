// UA build: less work for the graphics card with the same picture.
// Order: the triangles of a model lie so that the card can use a corner again that it has just worked out: a third fewer corners.
// Levels: the same corners, but fewer triangles, for a model so far away that nobody can see the difference: no point of its
// surface moves by more than half a point of the screen. Only drawing: rays, shadows as volumes and the rules see the whole model.
// The order is made when a model comes to the card. The levels take longer (8 ms for a soldier), so a thread of their own makes them
// and the model is drawn whole until they are there: no jerk when a kind appears for the first time.
// Uses meshoptimizer (folder meshopt, MIT licence).
#pragma once

#include <memory>
#include <vector>
#include "WWMath/vector3.h"
#include "WWMath/vector2.h"

class CameraClass;
class DX8PolygonRendererClass;
class MeshClass;

class UALess
{
public:
	enum { LEVELS = 3, FEWEST = 120, ROOM = 3 };	///< smaller models stay whole; an index buffer keeps room for so many times the model
	static inline bool On = true;					///< false: always whole models, for comparisons

	static inline const Vector3 *Posed = nullptr, *Posed_Normals = nullptr;	///< corners of the skin that comes to the card now

	struct Level { unsigned from = 0, count = 0; float error = 0.0f; };	///< error in units of the model

	static void Order(std::vector<unsigned> &indices, unsigned corners);

	struct Work;			///< one model on its way to its levels
	/// begins the levels of a model; true if they need room for whole * (ROOM - 1) indices behind the model
	static bool Begin(DX8PolygonRendererClass *renderer, const std::vector<unsigned> &indices, const Vector3 *at, const Vector3 *normal, const Vector2 *uv,
		unsigned corners, bool keepEdges);

	static void Forget(DX8PolygonRendererClass *renderer);				///< it is going away
	static void Same(const DX8PolygonRendererClass *from, DX8PolygonRendererClass *to);	///< a copy of it draws the same

	/// how much was drawn since the last call, for the self-test
	static inline unsigned Whole = 0, Drawn = 0;						///< triangles of what has levels: of the whole models, really drawn

	static inline float Coarse = 1.0f;		///< for a picture where only the shape counts: so many times farther off than allowed
	static void New_Camera(CameraClass *camera);						///< before models are drawn; also takes what is ready
	static int Choose(const Level (&levels)[LEVELS], MeshClass *mesh);		///< 0: the whole model

private:
	static void Take();
	static inline float s_points = 0.0f;			///< points of the screen for a unit at distance 1
	static inline Vector3 s_eye = Vector3(0.0f, 0.0f, 0.0f);
};
