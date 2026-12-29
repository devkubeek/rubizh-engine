// UA build: see UADog.h. The film is a mean shape and a few others with how much of each belongs to a picture. A skin is sent to the card
// anew in every picture, so it is enough to write its corners.

#include "W3DDevice/GameClient/UADog.h"

#include "Common/FileSystem.h"
#include "Common/file.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/rendobj.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <vector>

namespace
{
	enum { TUFT = 5 };			// corners of one tuft
	struct Film
	{
		Int corners = 0, shapes = 0, pictures = 0, skin = 0, faces = 0, tufts = 0, perMesh = 0;
		Real rate = 20.0f;
		std::vector<Real> mean, basis, much, loose;
		std::vector<UnsignedShort> split, face, same, root;
		std::vector<Vector3> at, normal;		// the picture that is worked out now
	};
	Film s_film;

	template <class T> Bool take( const std::vector<char>& all, size_t& from, std::vector<T>& to, size_t count )
	{
		if (count > (all.size() - from) / sizeof(T))
			return FALSE;
		to.resize(count);
		if (count)
			memcpy(to.data(), all.data() + from, count * sizeof(T));
		from += count * sizeof(T);
		return TRUE;
	}

	Bool below( const std::vector<UnsignedShort>& list, Int limit )
	{
		for (UnsignedShort n : list)
			if (n >= limit)
				return FALSE;
		return TRUE;
	}

	Bool read( Film& f )
	{
		File *file = TheFileSystem->openFile("Art\\W3D\\UA_Dog.bin", File::READ | File::BINARY);
		if (!file)
			return FALSE;
		std::vector<char> all(max(0, (Int)file->size()));
		const Bool whole = !all.empty() && file->read(all.data(), (Int)all.size()) == (Int)all.size();
		file->close();
		if (!whole || all.size() < 36 || memcmp(all.data(), "UADG", 4))
			return FALSE;
		Int head[7];
		memcpy(head, all.data() + 4, sizeof(head));
		memcpy(&f.rate, all.data() + 32, 4);
		for (Int n : head)
			if (n < 1 || n > 65535)
				return FALSE;
		f.corners = head[0]; f.shapes = head[1]; f.pictures = head[2]; f.skin = head[3]; f.faces = head[4]; f.tufts = head[5]; f.perMesh = head[6];
		size_t from = 36;
		const size_t c = f.corners;
		if (!take(all, from, f.mean, c * 3) || !take(all, from, f.basis, c * 3 * f.shapes) || !take(all, from, f.much, (size_t)f.pictures * f.shapes) || !take(all, from, f.split, f.skin)
			|| !take(all, from, f.face, (size_t)f.faces * 3) || !take(all, from, f.same, c) || !take(all, from, f.root, f.tufts) || !take(all, from, f.loose, (size_t)f.tufts * TUFT * 3))
			return FALSE;
		f.at.resize(c);
		f.normal.resize(c);
		return f.rate > 0.0f && below(f.split, f.corners) && below(f.face, f.corners) && below(f.same, f.corners) && below(f.root, f.faces);
	}

	void work( Film& f, Real seconds )
	{
		const Real t = fmodf(max(0.0f, seconds) * f.rate, (Real)f.pictures);
		const Int a = min(f.pictures - 1, (Int)t), b = (a + 1) % f.pictures;
		const Real s = t - a;
		const Int n = f.corners * 3;
		Real *at = &f.at[0].X;
		memcpy(at, f.mean.data(), n * sizeof(Real));
		for (Int k = 0; k < f.shapes; ++k)
		{
			const Real much = f.much[a * f.shapes + k] * (1.0f - s) + f.much[b * f.shapes + k] * s;
			const Real *shape = &f.basis[(size_t)k * n];
			for (Int i = 0; i < n; ++i)
				at[i] += much * shape[i];
		}
		for (Vector3& v : f.normal)
			v.Set(0.0f, 0.0f, 0.0f);
		for (Int i = 0; i < f.faces; ++i)
		{
			const UnsignedShort *c = &f.face[i * 3];
			Vector3 flat;
			Vector3::Cross_Product(f.at[c[1]] - f.at[c[0]], f.at[c[2]] - f.at[c[0]], &flat);
			for (Int k = 0; k < 3; ++k)
				f.normal[f.same[c[k]]] += flat;
		}
		for (Int i = 0; i < f.corners; ++i)
			if (f.same[i] == i)
				f.normal[i].Normalize();
		for (Int i = 0; i < f.corners; ++i)
			f.normal[i] = f.normal[f.same[i]];
	}
}

RenderObjClass *uaDogMake()
{
	if (s_film.at.empty() && !read(s_film))
	{
		s_film = Film();
		return nullptr;
	}
	RenderObjClass *dog = W3DDisplay::m_assetManager->Create_Render_Obj("UA_Dog");
	if (!dog)
		s_film = Film();
	return dog;
}

void uaDogMove( RenderObjClass *dog, Real seconds )
{
	Film& f = s_film;
	if (!dog || f.at.empty())
		return;
	work(f, seconds);
	for (Int i = 0; i < dog->Get_Num_Sub_Objects(); ++i)
	{
		RenderObjClass *part = dog->Get_Sub_Object(i);
		if (!part)
			continue;
		MeshModelClass *model = part->Class_ID() == RenderObjClass::CLASSID_MESH ? ((MeshClass *)part)->Peek_Model() : nullptr;
		const char *name = model ? strchr(part->Get_Name(), '.') : nullptr;
		if (name)
		{
			Vector3 *at = model->Get_Vertex_Array(), *normal = const_cast<Vector3 *>(model->Get_Vertex_Normal_Array());
			const Int count = model->Get_Vertex_Count();
			const Bool vest = !_stricmp(name, ".VEST");			// its corners come after those of the skin
			if ((vest || !_stricmp(name, ".SKIN")) && count <= f.skin)
				for (Int k = 0; k < count; ++k)
				{
					const Int c = f.split[vest ? f.skin - count + k : k];
					at[k] = f.at[c];
					normal[k] = f.normal[c];
				}
			else if (!_strnicmp(name, ".HAIR", 5))
			{
				const Int first = atoi(name + 5) * f.perMesh, last = min(f.tufts - first, count / TUFT);
				for (Int k = 0; k < last; ++k)
				{
					const UnsignedShort *c = &f.face[f.root[first + k] * 3];
					const Vector3& a = f.at[c[0]];
					Vector3 e = f.at[c[1]] - a, up, side;
					Vector3::Cross_Product(e, f.at[c[2]] - a, &up);
					e.Normalize();
					up.Normalize();
					Vector3::Cross_Product(up, e, &side);
					Vector3 light = f.normal[c[0]] + f.normal[c[1]] + f.normal[c[2]];
					light.Normalize();
					const Real *q = &f.loose[(size_t)(first + k) * TUFT * 3];
					for (Int j = 0; j < TUFT; ++j, q += 3)
					{
						at[k * TUFT + j] = a + e * q[0] + side * q[1] + up * q[2];
						normal[k * TUFT + j] = light;
					}
				}
			}
		}
		part->Release_Ref();
	}
}

void uaDogRelease() { s_film = Film(); }
