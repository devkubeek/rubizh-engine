// UA build: see UAAfterimage.h
#include "W3DDevice/GameClient/UAAfterimage.h"

#include <vector>

#include "GameClient/Drawable.h"
#include "GameClient/GameClient.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/rendobj.h"
#include "WW3D2/ww3d.h"

namespace
{
	struct Afterimage
	{
		RenderObjClass *model;
		RenderObjClass *comes;		///< what stands in its place now
		DrawableID follow;
		Matrix3D offset;			///< from the thing to its model
		UnsignedInt since, lasts;
		Int kind;
	};

	enum { MOST = 40, COMING = 250 };		///< COMING: milliseconds the new one takes, the old one stays whole for so long
	const Real BACK = 0.25f;		///< less than the painted stripes stand off their walls
	std::vector<Afterimage> s_images;

	void drop(size_t at)
	{
		s_images[at].model->Release_Ref();
		if (s_images[at].comes)
			s_images[at].comes->Release_Ref();
		s_images.erase(s_images.begin() + at);
	}

	Real soft(Real t) { return t <= 0.0f ? 0.0f : t >= 1.0f ? 1.0f : t * t * (3.0f - 2.0f * t); }

	void take(RenderObjClass *&place, RenderObjClass *model)
	{
		model->Add_Ref();
		if (place)
			place->Release_Ref();
		place = model;
	}

	/// the settings of a part (tracks) live in the module that is about to go
	void forget(RenderObjClass *model)
	{
		model->Set_User_Data(nullptr);
		for (Int i = 0; i < model->Get_Num_Sub_Objects(); i++)
		{
			if (RenderObjClass *part = model->Get_Sub_Object(i))
			{
				forget(part);
				part->Release_Ref();
			}
		}
	}
}

void UAAfterimage_keep(RenderObjClass *model, DrawableID follow, const Matrix3D &place, Int kind, UnsignedInt milliseconds)
{
	if (s_images.size() >= MOST)
		drop(0);

	Afterimage image;
	image.model = model;
	image.comes = nullptr;
	image.follow = follow;
	Matrix3D back;
	place.Get_Orthogonal_Inverse(back);
	Matrix3D::Multiply(back, model->Get_Transform(), &image.offset);
	image.since = WW3D::Get_Logic_Time_Milliseconds();
	image.lasts = milliseconds;
	image.kind = kind;
	model->Add_Ref();
	forget(model);
	s_images.push_back(image);
}

void UAAfterimage_replacedBy(const RenderObjClass *old, RenderObjClass *model, DrawableID follow)
{
	if (s_images.empty() || !old)
		return;
	Afterimage &last = s_images.back();
	if (last.model == old && last.follow == follow && !last.comes)
	{
		take(last.comes, model);
		last.lasts += COMING;
		return;
	}

	// a blow can change the look several times before the next picture: the one that nobody has seen is left out
	for (size_t i = 0; i < s_images.size(); i++)
	{
		if (s_images[i].comes != old)
			continue;
		take(s_images[i].comes, model);
		if (stricmp(s_images[i].model->Get_Name(), model->Get_Name()) == 0)
		{
			// there and back again: what was fading into the first one goes on with this one
			for (Afterimage &before : s_images)
				if (before.comes == s_images[i].model)
					take(before.comes, model);
			drop(i);
		}
		return;
	}
}

Real UAAfterimage_comes(const RenderObjClass *model)
{
	for (const Afterimage &image : s_images)
		if (image.comes == model)
			return soft((WW3D::Get_Logic_Time_Milliseconds() - image.since) / (Real)COMING);
	return 1.0f;
}

/// The ground plate of a house and its glass are drawn from a list that knows nothing of the opacity of the model.
static void fadeSorted(RenderObjClass *model, Real opacity)
{
	for (Int i = 0; i < model->Get_Num_Sub_Objects(); i++)
		if (RenderObjClass *part = model->Get_Sub_Object(i))
		{
			if (part->Class_ID() == RenderObjClass::CLASSID_MESH && ((MeshClass *)part)->Peek_Model()->Get_Flag(MeshGeometryClass::SORT))
				((MeshClass *)part)->UA_Fade = opacity;
			part->Release_Ref();
		}
}

RenderObjClass *UAAfterimage_next(Int &at, const Vector3 &toViewer, Real &opacity, Int &kind)
{
	const UnsignedInt now = WW3D::Get_Logic_Time_Milliseconds();
	while (at < (Int)s_images.size())
	{
		Afterimage &image = s_images[at];
		if (now - image.since >= image.lasts)
		{
			drop(at);
			continue;
		}
		if (image.follow != INVALID_DRAWABLE_ID && TheGameClient)
		{
			if (Drawable *draw = TheGameClient->findDrawableByID(image.follow))
			{
				Matrix3D place;
				Matrix3D::Multiply(*draw->getTransformMatrix(), image.offset, &place);
				if (image.comes)
					place.Set_Translation(place.Get_Translation() - toViewer * BACK);
				image.model->Set_Transform(place);
			}
			else
				image.follow = INVALID_DRAWABLE_ID;
		}
		const Int whole = image.comes ? COMING : 0;
		opacity = 1.0f - soft(((Int)(now - image.since) - whole) / (Real)((Int)image.lasts - whole));
		kind = image.kind;
		fadeSorted(image.model, opacity);
		at++;
		return image.model;
	}
	return nullptr;
}

void UAAfterimage_clear()
{
	while (!s_images.empty())
		drop(s_images.size() - 1);
}
