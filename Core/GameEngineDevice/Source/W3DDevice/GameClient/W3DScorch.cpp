/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2026 TheSuperHackers
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include "W3DDevice/GameClient/W3DScorch.h"

#include "Common/GameMemory.h"
#include "Common/GameType.h"
#include "Common/GlobalData.h"
#include "Common/MapObject.h"
#include "W3DDevice/GameClient/TerrainTex.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/ww3d.h"

W3DScorch::W3DScorch(bool deduplicateScorches)
  : m_numComingIndices(0)
  , m_lastingShade(0)
  , m_scorchTexture(nullptr)
  , m_needBufferRecompute(true)
  , m_deduplicateScorches(deduplicateScorches)
{}

W3DScorch::~W3DScorch() { freeBuffers(); }

void W3DScorch::allocateBuffers()
{
	freeBuffers();
	m_lasting.maxVertices = MAX_SCORCH_VERTEX;
	m_lasting.maxIndices = MAX_SCORCH_INDEX;
	m_lasting.vertices = NEW_REF(DX8VertexBufferClass, (DX8_FVF_XYZDUV1, MAX_SCORCH_VERTEX, DX8VertexBufferClass::USAGE_DEFAULT));
	m_lasting.indices = NEW_REF(DX8IndexBufferClass, (MAX_SCORCH_INDEX));
	if (m_deduplicateScorches)    // the marks of the map itself are there from the start
	{
		m_fading.maxVertices = MAX_FADING_VERTEX;
		m_fading.maxIndices = MAX_FADING_INDEX;
		m_fading.vertices = NEW_REF(DX8VertexBufferClass, (DX8_FVF_XYZDUV1, MAX_FADING_VERTEX, DX8VertexBufferClass::USAGE_DEFAULT));
		m_fading.indices = NEW_REF(DX8IndexBufferClass, (MAX_FADING_INDEX));
	}
	m_scorchTexture = NEW ScorchTextureClass;
	invalidateBuffers();
}

void W3DScorch::freeBuffers()
{
	REF_PTR_RELEASE(m_lasting.vertices);
	REF_PTR_RELEASE(m_lasting.indices);
	REF_PTR_RELEASE(m_fading.vertices);
	REF_PTR_RELEASE(m_fading.indices);
	REF_PTR_RELEASE(m_scorchTexture);
}

void W3DScorch::clearAllScorches()
{
	m_scorches.clear();
	m_coming.clear();
	m_going.clear();
	invalidateBuffers();
}

void W3DScorch::invalidateBuffers()
{
	m_needBufferRecompute = true;
	m_lasting.numVertices = 0;
	m_lasting.numIndices = 0;
}

void W3DScorch::invalidateTexture()
{
	if (m_scorchTexture)
	{
		m_scorchTexture->Invalidate();
	}
}

void W3DScorch::addScorch(Vector3 location, Real radius, Scorches type)
{
	TScorch scorch;
	scorch.location = location;
	scorch.radius = radius;
	if (type >= 0 && (Int)type < SCORCH_MARKS_IN_TEXTURE)
		scorch.scorchType = type;
	else
		scorch.scorchType = SCORCH_1;

	if (m_deduplicateScorches && isDuplicate(scorch))
	{
		return;
	}

	scorch.since = WW3D::Get_Logic_Time_Milliseconds();
	if (m_fading.vertices)
	{
		m_coming.push_back(scorch);
		return;
	}

	if ((Int)m_scorches.size() >= MAX_SCORCH_MARKS)
	{
		m_scorches.pop_front();
	}
	m_scorches.push_back(scorch);

	invalidateBuffers();
}

void W3DScorch::settle(UnsignedInt now)
{
	Bool changed = false;
	while (!m_coming.empty() && now - m_coming.front().since >= COMING_TIME)
	{
		m_scorches.push_back(m_coming.front());
		m_coming.pop_front();
		changed = true;
	}
	while ((Int)m_scorches.size() > MAX_SCORCH_MARKS)
	{
		m_going.push_back(m_scorches.front());
		m_going.back().since = now;
		m_scorches.pop_front();
	}
	while (!m_going.empty() && now - m_going.front().since >= GOING_TIME)
	{
		m_going.pop_front();
	}
	if (changed)
	{
		invalidateBuffers();
	}
}

Bool W3DScorch::isDuplicate(const TScorch& scorch) const
{
	const Real limit = scorch.radius / 4;
	for (const std::deque<TScorch>* marks : { &m_scorches, &m_coming })
	{
		for (const TScorch& other : *marks)
		{
			if (other.scorchType == scorch.scorchType &&
			    fabsf(scorch.location.X - other.location.X) < limit &&
			    fabsf(scorch.location.Y - other.location.Y) < limit &&
			    fabsf(scorch.radius - other.radius) < limit)
			{
				return true;
			}
		}
	}
	return false;
}

void W3DScorch::drawScorches(WorldHeightMap& map)
{
	const UnsignedInt now = WW3D::Get_Logic_Time_Milliseconds();
	settle(now);
	updateScorches(map);
	updateFading(map, now);

	const Int going = m_fading.numIndices - m_numComingIndices;
	if (m_lasting.numIndices == 0 && m_fading.numIndices == 0)
	{
		return;
	}
	Renderer::Set_Shader(ShaderClass::_PresetAlphaShader);
	Renderer::Set_Texture(0, m_scorchTexture);

	// the newest marks lie under the older ones, so a mark that settles or leaves keeps its place in the pile
	if (m_numComingIndices > 0)
	{
		Renderer::Set_Index_Buffer(m_fading.indices, 0);
		Renderer::Set_Vertex_Buffer(m_fading.vertices);
		Renderer::Draw_Triangles(0, m_numComingIndices / 3, 0, m_fading.numVertices);
	}
	if (m_lasting.numIndices > 0)
	{
		Renderer::Set_Index_Buffer(m_lasting.indices, 0);
		Renderer::Set_Vertex_Buffer(m_lasting.vertices);
		Renderer::Draw_Triangles(0, m_lasting.numIndices / 3, 0, m_lasting.numVertices);
	}
	if (going > 0)
	{
		Renderer::Set_Index_Buffer(m_fading.indices, 0);
		Renderer::Set_Vertex_Buffer(m_fading.vertices);
		Renderer::Draw_Triangles(m_numComingIndices, going / 3, 0, m_fading.numVertices);
	}
}

static Real getMapHeight(WorldHeightMap& map, Int x, Int y)
{
	x += map.getBorderSizeInline();
	y += map.getBorderSizeInline();
	return map.getDataPtr()[x + y * map.getXExtent()] * MAP_HEIGHT_SCALE;
}

UnsignedInt W3DScorch::groundShade(Real alpha)
{
	Real shadeR = (TheGlobalData->m_terrainAmbient[0].red + TheGlobalData->m_terrainDiffuse[0].red) / 2.0f;
	Real shadeG = (TheGlobalData->m_terrainAmbient[0].green + TheGlobalData->m_terrainDiffuse[0].green) / 2.0f;
	Real shadeB = (TheGlobalData->m_terrainAmbient[0].blue + TheGlobalData->m_terrainDiffuse[0].blue) / 2.0f;
	return DX8Wrapper::Convert_Color_Clamp(Vector4(shadeR, shadeG, shadeB, alpha));
}

void W3DScorch::updateScorches(WorldHeightMap& map)
{
	if (m_scorches.empty() || !m_lasting.indices || !m_lasting.vertices)
	{
		return;
	}

	// UA build: the light of the day moves on: the marks follow it in small steps, not in one jump with the next explosion
	const UnsignedInt diffuse = groundShade(1.0f);
	for (Int shift = 0; shift < 24; shift += 8)
	{
		if (abs((Int)((diffuse >> shift) & 0xff) - (Int)((m_lastingShade >> shift) & 0xff)) > 3)
		{
			m_needBufferRecompute = true;
		}
	}
	if (!m_needBufferRecompute)
	{
		return;
	}

	m_needBufferRecompute = false;
	m_lastingShade = diffuse;
	m_lasting.numVertices = 0;
	m_lasting.numIndices = 0;

	DX8IndexBufferClass::WriteLockClass lockIdxBuffer(m_lasting.indices);
	DX8VertexBufferClass::WriteLockClass lockVtxBuffer(m_lasting.vertices);
	UnsignedShort* ib = lockIdxBuffer.Get_Index_Array();
	VertexFormatXYZDUV1* vb = (VertexFormatXYZDUV1*)lockVtxBuffer.Get_Vertex_Array();

	// TheSuperHackers @info Scorches are written in reverse order to ensure that the last added scorches fit in the buffers.
	for (std::deque<TScorch>::reverse_iterator it = m_scorches.rbegin(); it != m_scorches.rend(); ++it)
	{
		if (writeScorchToBuffer(*it, map, diffuse, vb, ib, m_lasting) == SCORCH_BUFFER_FULL)
		{
			return;
		}
	}
}

void W3DScorch::updateFading(WorldHeightMap& map, UnsignedInt now)
{
	m_fading.numVertices = 0;
	m_fading.numIndices = 0;
	m_numComingIndices = 0;
	if (!m_fading.vertices || !m_fading.indices || (m_coming.empty() && m_going.empty()))
	{
		return;
	}

	DX8IndexBufferClass::WriteLockClass lockIdxBuffer(m_fading.indices);
	DX8VertexBufferClass::WriteLockClass lockVtxBuffer(m_fading.vertices);
	UnsignedShort* ib = lockIdxBuffer.Get_Index_Array();
	VertexFormatXYZDUV1* vb = (VertexFormatXYZDUV1*)lockVtxBuffer.Get_Vertex_Array();

	for (std::deque<TScorch>::reverse_iterator it = m_coming.rbegin(); it != m_coming.rend(); ++it)
	{
		const Real part = min(1.0f, (now - it->since) / (Real)COMING_TIME);
		if (writeScorchToBuffer(*it, map, groundShade(part), vb, ib, m_fading) == SCORCH_BUFFER_FULL)
		{
			// too much at once: the oldest of them are at full strength with the next picture
			for (; it != m_coming.rend(); ++it)
			{
				it->since = now - COMING_TIME;
			}
			break;
		}
	}
	m_numComingIndices = m_fading.numIndices;
	for (std::deque<TScorch>::reverse_iterator it = m_going.rbegin(); it != m_going.rend(); ++it)
	{
		const Real part = max(0.0f, 1.0f - (now - it->since) / (Real)GOING_TIME);
		if (writeScorchToBuffer(*it, map, groundShade(part), vb, ib, m_fading) == SCORCH_BUFFER_FULL)
		{
			return;
		}
	}
}

W3DScorch::WriteScorchResult W3DScorch::writeScorchToBuffer(const TScorch& scorch, WorldHeightMap& map,
                                                          UnsignedInt diffuse, VertexFormatXYZDUV1* vb,
                                                          UnsignedShort* ib, Batch& batch)
{
	VertexFormatXYZDUV1* curVb = vb + batch.numVertices;
	UnsignedShort* curIb = ib + batch.numIndices;
	Real radius = scorch.radius;
	Vector3 loc = scorch.location;
	Int type = scorch.scorchType;
	Real amtToFloat = MAP_HEIGHT_SCALE / 10;

	Int minX = REAL_TO_INT_FLOOR((loc.X - radius) / MAP_XY_FACTOR);
	Int minY = REAL_TO_INT_FLOOR((loc.Y - radius) / MAP_XY_FACTOR);
	if (minX < -map.getBorderSizeInline())
		minX = -map.getBorderSizeInline();
	if (minY < -map.getBorderSizeInline())
		minY = -map.getBorderSizeInline();
	Int maxX = REAL_TO_INT_CEIL((loc.X + radius) / MAP_XY_FACTOR);
	Int maxY = REAL_TO_INT_CEIL((loc.Y + radius) / MAP_XY_FACTOR);
	maxX++;
	maxY++;
	if (maxX > map.getXExtent() - map.getBorderSizeInline())
	{
		maxX = map.getXExtent() - map.getBorderSizeInline();
	}
	if (maxY > map.getYExtent() - map.getBorderSizeInline())
	{
		maxY = map.getYExtent() - map.getBorderSizeInline();
	}

	const Int vertexCountX = maxX - minX;
	const Int vertexCountY = maxY - minY;
	if (vertexCountX <= 0 || vertexCountY <= 0)
	{
		return SCORCH_SKIPPED;
	}

	const Int requiredVertices = vertexCountX * vertexCountY;
	const Int requiredIndices = 6 * (vertexCountX - 1) * (vertexCountY - 1);
	if (batch.numVertices + requiredVertices > batch.maxVertices ||
	    batch.numIndices + requiredIndices > batch.maxIndices)
	{
		return SCORCH_BUFFER_FULL;
	}

	Int startVertex = batch.numVertices;
	Int i, j;
	for (j = minY; j < maxY; j++)
	{
		for (i = minX; i < maxX; i++)
		{
			curVb->diffuse = diffuse;
			Real theZ = amtToFloat + getMapHeight(map, i, j);
			// The scorchmarks are spaced out by 1.5 in the texture.
			Real uOffset = (type % SCORCH_PER_ROW) * 1.5f;
			Real vOffset = (type / SCORCH_PER_ROW) * 1.5f;
			Real X = i * MAP_XY_FACTOR;
			Real Y = j * MAP_XY_FACTOR;
			curVb->u1 = (uOffset + 0.5f + (X - loc.X) / (2 * radius)) / (SCORCH_PER_ROW + 1);
			curVb->v1 = (vOffset + 0.5f + (Y - loc.Y) / (2 * radius)) / (SCORCH_PER_ROW + 1);
			curVb->x = X;
			curVb->y = Y;
			curVb->z = theZ;
			curVb++;
			batch.numVertices++;
		}
	}
	Int yOffset = maxX - minX;
	for (j = 0; j < maxY - minY - 1; j++)
	{
		for (i = 0; i < maxX - minX - 1; i++)
		{
			Int xNdx = i + minX + map.getBorderSizeInline();
			Int yNdx = j + minY + map.getBorderSizeInline();
			Bool flipForBlend = map.getFlipState(xNdx, yNdx);
#if 0
			UnsignedByte alpha[4];
			float UA[4], VA[4];
			map.getAlphaUVData(xNdx, yNdx, UA, VA, alpha, &flipForBlend);
#endif
			if (flipForBlend)
			{
				*curIb++ = startVertex + j * yOffset + i + 1;
				*curIb++ = startVertex + j * yOffset + i + yOffset;
				*curIb++ = startVertex + j * yOffset + i;
				*curIb++ = startVertex + j * yOffset + i + 1;
				*curIb++ = startVertex + j * yOffset + i + 1 + yOffset;
				*curIb++ = startVertex + j * yOffset + i + yOffset;
			}
			else
			{
				*curIb++ = startVertex + j * yOffset + i;
				*curIb++ = startVertex + j * yOffset + i + 1 + yOffset;
				*curIb++ = startVertex + j * yOffset + i + yOffset;
				*curIb++ = startVertex + j * yOffset + i;
				*curIb++ = startVertex + j * yOffset + i + 1;
				*curIb++ = startVertex + j * yOffset + i + 1 + yOffset;
			}
			batch.numIndices += 6;
		}
	}

	return SCORCH_WRITTEN;
}
