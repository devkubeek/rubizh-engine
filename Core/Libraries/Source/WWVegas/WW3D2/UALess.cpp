// meshoptimizer first: it needs nothing of the engine
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#define Vector3 MeshoptVector3	// the precompiled header of the Windows build has brought ours already
#include "meshopt/simplifier.cpp"
#include "meshopt/vcacheoptimizer.cpp"
#include "meshopt/allocator.cpp"
#undef Vector3

#include "UALess.h"
#include "dx8renderer.h"
#include "dx8polygonrenderer.h"
#include "dx8wrapper.h"
#include "camera.h"
#include "mesh.h"
#include "meshmdl.h"
#include "ww3d.h"

void UALess::Order(std::vector<unsigned> &indices, unsigned corners)
{
	if (indices.size() < 6)
		return;
	std::vector<unsigned> better(indices.size());
	meshopt_optimizeVertexCache(better.data(), indices.data(), indices.size(), corners);
	indices.swap(better);
}

struct UALess::Work
{
	std::vector<DX8PolygonRendererClass *> renderers;		// main thread only
	std::vector<unsigned> model;
	std::vector<Vector3> at;
	std::vector<float> other;								// normal and picture coordinates of every corner
	float weights[5];
	bool keepEdges;
	unsigned offset;										// of the vertices in their buffer

	std::vector<unsigned> less;								// all levels, one behind the other
	Level levels[LEVELS];
	std::atomic<bool> ready { false };

	void Run();
};

namespace
{
	// never destroyed: the thread may still be busy when the game ends
	struct Shop
	{
		std::mutex lock;
		std::condition_variable wake;
		std::deque<std::shared_ptr<UALess::Work>> todo;
		std::vector<std::shared_ptr<UALess::Work>> open;	// main thread only
		bool started = false;
	};
	Shop &shop()
	{
		static Shop *s_shop = new Shop;
		return *s_shop;
	}
}

void UALess::Work::Run()
{
	static const float ERRORS[LEVELS] = { 0.07f, 0.13f, 0.25f };	// a tank seen from the usual height: 3 to 5 points a unit
	const size_t whole = model.size();
	const unsigned corners = (unsigned)at.size();
	std::vector<unsigned> found(whole);
	size_t before = whole;
	int level = 0;
	for (int i = 0; i < LEVELS; ++i)
	{
		float error = 0.0f;
		const size_t count = meshopt_simplifyWithAttributes(found.data(), model.data(), whole, &at[0].X, corners, sizeof(Vector3),
			other.data(), 5 * sizeof(float), weights, 5, nullptr, 0, ERRORS[i],
			meshopt_SimplifyErrorAbsolute | meshopt_SimplifyPrune | (keepEdges ? meshopt_SimplifyLockBorder : 0), &error);
		if (count < 3 || count * 100 > before * 85 || less.size() + count > whole * (ROOM - 1))
			continue;
		std::vector<unsigned> sorted(found.begin(), found.begin() + count);
		Order(sorted, corners);
		levels[level].from = (unsigned)(whole + less.size());
		levels[level].count = (unsigned)count;
		levels[level].error = ERRORS[i];
		++level;
		less.insert(less.end(), sorted.begin(), sorted.end());
		before = count;
	}
}

bool UALess::Begin(DX8PolygonRendererClass *renderer, const std::vector<unsigned> &indices, const Vector3 *at, const Vector3 *normal,
	const Vector2 *uv, unsigned corners, bool keepEdges)
{
	const size_t whole = indices.size();
	if (whole < FEWEST * 3 || !at || !normal)
		return false;

	std::shared_ptr<Work> work = std::make_shared<Work>();
	work->renderers.push_back(renderer);
	work->model = indices;
	work->at.assign(at, at + corners);
	work->keepEdges = keepEdges;
	work->offset = renderer->Get_Vertex_Offset();

	// how many units of the surface one unit of the picture coordinates covers: a slipped picture counts like a moved point
	double surface = 0.0, picture = 0.0;
	if (uv)
		for (size_t i = 0; i < whole; i += 3)
		{
			const unsigned a = indices[i], b = indices[i + 1], c = indices[i + 2];
			Vector3 across;
			Vector3::Cross_Product(at[b] - at[a], at[c] - at[a], &across);
			surface += across.Length();
			picture += fabs((uv[b].X - uv[a].X) * (uv[c].Y - uv[a].Y) - (uv[c].X - uv[a].X) * (uv[b].Y - uv[a].Y));
		}
	const float slip = picture > 1e-9 ? 0.5f * (float)sqrt(surface / picture) : 0.0f;
	for (int i = 0; i < 5; ++i)
		work->weights[i] = i < 3 ? 0.5f : slip;
	work->other.assign(corners * 5, 0.0f);
	for (unsigned i = 0; i < corners; ++i)
	{
		float *other = &work->other[i * 5];
		other[0] = normal[i].X;
		other[1] = normal[i].Y;
		other[2] = normal[i].Z;
		if (uv)
		{
			other[3] = uv[i].X;
			other[4] = uv[i].Y;
		}
	}

	Shop &s = shop();
	s.open.push_back(work);
	{
		std::lock_guard<std::mutex> hold(s.lock);
		s.todo.push_back(work);
	}
	if (!s.started)
	{
		s.started = true;
		std::thread([&s]()
		{
			for (;;)
			{
				std::shared_ptr<Work> next;
				{
					std::unique_lock<std::mutex> hold(s.lock);
					s.wake.wait(hold, [&s]() { return !s.todo.empty(); });
					next = s.todo.front();
					s.todo.pop_front();
				}
				next->Run();
				next->ready.store(true, std::memory_order_release);
			}
		}).detach();
	}
	s.wake.notify_one();
	return true;
}

void UALess::Forget(DX8PolygonRendererClass *renderer)
{
	for (const std::shared_ptr<Work> &work : shop().open)
	{
		std::vector<DX8PolygonRendererClass *> &all = work->renderers;
		all.erase(std::remove(all.begin(), all.end(), renderer), all.end());
	}
}

void UALess::Same(const DX8PolygonRendererClass *from, DX8PolygonRendererClass *to)
{
	for (const std::shared_ptr<Work> &work : shop().open)
		if (std::find(work->renderers.begin(), work->renderers.end(), from) != work->renderers.end())
			work->renderers.push_back(to);
}

/// what the thread has finished goes behind its model, where the room was kept
void UALess::Take()
{
	std::vector<std::shared_ptr<Work>> &open = shop().open;
	for (size_t i = 0; i < open.size();)
	{
		Work &work = *open[i];
		if (!work.ready.load(std::memory_order_acquire))
		{
			++i;
			continue;
		}
		if (!work.renderers.empty() && !work.less.empty())
		{
			DX8PolygonRendererClass *first = work.renderers.front();
			IndexBufferClass *buffer = first->Get_Texture_Category()->Get_Container()->UA_Peek_Index_Buffer();
			{
				IndexBufferClass::AppendLockClass l(buffer, first->Get_Index_Offset() + (unsigned)work.model.size(), (unsigned)work.less.size());
				unsigned short *to = l.Get_Index_Array();
				for (unsigned index : work.less)
					*to++ = (unsigned short)(index + work.offset);
			}
			for (DX8PolygonRendererClass *renderer : work.renderers)
				for (int level = 0; level < LEVELS; ++level)
					renderer->UA_Levels[level] = work.levels[level];
		}
		open.erase(open.begin() + i);
	}
}

void UALess::New_Camera(CameraClass *camera)
{
	Take();
	s_points = 0.0f;
	if (!camera || camera->Get_Projection_Type() != CameraClass::PERSPECTIVE)
		return;
	int wide = 0, high = 0, bits = 0;
	bool windowed = false;
	WW3D::Get_Render_Target_Resolution(wide, high, bits, windowed);
	Vector2 low, top;
	camera->Get_View_Plane(low, top);
	if (top.X - low.X > 0.0f)
		s_points = wide / (top.X - low.X);
	s_eye = camera->Get_Position();
}

int UALess::Choose(const Level (&levels)[LEVELS], MeshClass *mesh)
{
	if (!On || !levels[0].count || s_points <= 0.0f || !mesh)
		return 0;
	// the corners of a skin are already in the world, and its own ball means nothing: a man stands where his whole figure is
	const bool skin = mesh->Peek_Model()->Get_Flag(MeshModelClass::SKIN) != 0;
	float away;
	if (skin)
	{
		if (!mesh->Get_Container())
			return 0;
		away = (mesh->Get_Container()->Get_Position() - s_eye).Length() - 20.0f;
	}
	else
	{
		const SphereClass &ball = mesh->Get_Bounding_Sphere();
		away = (ball.Center - s_eye).Length() - ball.Radius;
	}
	if (away <= 0.0f)
		return 0;
	const Matrix3D &stand = mesh->Get_Transform();
	const float size = skin ? 1.0f : Vector3(stand[0][0], stand[1][0], stand[2][0]).Length();
	const float allowed = 0.5f * Coarse * away / (s_points * (size > 0.01f ? size : 1.0f));
	int level = 0;
	while (level < LEVELS && levels[level].count && levels[level].error <= allowed)
		++level;
	return level;
}
