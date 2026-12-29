// UA build: what takes the memory. Self-test word "memory": the whole program, the buffers of the models, and the pictures by the beginning
// of their names, with the largest of them. Sizes are counted from the picture's own measures, the drivers do not all tell them.
#include <windows.h>

#include "Common/UAMemory.h"
#include "W3DDevice/GameClient/UAMemoryList.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DDisplay.h"
#include "WW3D2/dx8indexbuffer.h"
#include "WW3D2/dx8vertexbuffer.h"
#include "WW3D2/texture.h"

#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace
{
	struct Sum
	{
		Int many = 0;
		double kb = 0.0;
		void add( double more ) { ++many; kb += more; }
	};

	double bitsOf( D3DFORMAT format )
	{
		switch (format)
		{
			case D3DFMT_DXT1: return 4;
			case D3DFMT_DXT2: case D3DFMT_DXT3: case D3DFMT_DXT4: case D3DFMT_DXT5: case D3DFMT_L8: case D3DFMT_A8: case D3DFMT_P8: return 8;
			case D3DFMT_R5G6B5: case D3DFMT_A1R5G5B5: case D3DFMT_X1R5G5B5: case D3DFMT_A4R4G4B4: case D3DFMT_A8L8: case D3DFMT_V8U8: return 16;
			default: return 32;
		}
	}

	/// "ua_bayraktar_d.dds" belongs to "ua_ba": enough to tell the armies, the ground and the menu from each other
	std::string familyOf( const std::string &name )
	{
		const size_t line = name.find('_');
		return line == std::string::npos || line > 4 ? name.substr(0, 3) : name.substr(0, line + 3);
	}

	void print( const char *head, const std::map<std::string, Sum> &sums, size_t most )
	{
		std::vector<std::pair<double, std::string> > order;
		for (const auto &one : sums)
			order.push_back(std::make_pair(-one.second.kb, one.first));
		std::sort(order.begin(), order.end());
		fprintf(stderr, "[MEMORY] %s:", head);
		for (size_t i = 0; i < order.size() && i < most; ++i)
		{
			const Sum &sum = sums.find(order[i].second)->second;
			fprintf(stderr, " %s %.1f MB (%d);", order[i].second.c_str(), sum.kb / 1024.0, sum.many);
		}
		fprintf(stderr, "\n");
	}
}

void UAMemoryList_print()
{
	if (!W3DDisplay::m_assetManager)
		return;
	UAMemory_print("now");
	std::map<std::string, Sum> families, formats, single;
	Sum all, unused;
	Int waiting = 0;
	HashTemplateIterator<StringClass, TextureClass *> it(W3DDisplay::m_assetManager->Texture_Hash());
	for (it.First(); !it.Is_Done(); it.Next())
	{
		TextureClass *texture = it.Peek_Value();
		IDirect3DTexture8 *d3d = texture && texture->Is_Initialized() ? texture->Peek_D3D_Texture() : nullptr;
		if (!d3d)
		{
			++waiting;
			continue;
		}
		double kb = 0.0;
		D3DSURFACE_DESC top = {};
		for (DWORD level = 0; level < d3d->GetLevelCount(); ++level)
		{
			D3DSURFACE_DESC desc;
			if (FAILED(d3d->GetLevelDesc(level, &desc)))
				break;
			if (level == 0)
				top = desc;
			kb += desc.Width * (double)desc.Height * bitsOf(desc.Format) / 8.0 / 1024.0;
		}
		std::string name = texture->Get_Texture_Name().str();
		std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return (char)tolower(c); });
		all.add(kb);
		if (texture->Num_Refs() == 1)
			unused.add(kb);
		families[familyOf(name)].add(kb);
		formats[bitsOf(top.Format) < 9 ? "packed" : bitsOf(top.Format) < 17 ? "16 bits" : "32 bits"].add(kb);
		char measure[64];
		snprintf(measure, sizeof(measure), " %ux%u/%d", (unsigned)top.Width, (unsigned)top.Height, (int)bitsOf(top.Format));
		single[name + measure].add(kb);
	}
	fprintf(stderr, "[MEMORY] pictures: %d with %.0f MB, of them needed by nothing now %d with %.0f MB, %d only known by name; models: corners %.0f MB, triangles %.0f MB\n",
		all.many, all.kb / 1024.0, unused.many, unused.kb / 1024.0, waiting,
		VertexBufferClass::Get_Total_Allocated_Memory() / 1048576.0, IndexBufferClass::Get_Total_Allocated_Memory() / 1048576.0);
	print("kinds", formats, 3);
	print("families", families, 40);
	print("largest", single, 40);
	fflush(stderr);
}
