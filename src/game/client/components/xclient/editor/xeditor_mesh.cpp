#include "xeditor_mesh.h"

#include <engine/graphics.h>
#include <game/editor/editor_rust.h>
#include <game/editor/mapitems/layer_quads.h>
#include <game/editor/mapitems/layer_tiles.h>
#include <game/editor/mapitems/map.h>

#include <array>
#include <cstdint>

namespace
{
struct SContext
{
	IGraphics *m_pGraphics;
	const CEditorMap *m_pMap;
	ColorRGBA m_Color;
};

struct SInfo
{
	float m_aColor[4];
	float m_aOffset[2];
	float m_Rotation;
};

static_assert(sizeof(SInfo) == 7 * sizeof(float));
static_assert(GRAPHICS_MAX_QUADS_RENDER_COUNT >= 256);

// Matches render.rs. No borrowed pointers survive a frame.
struct SFrame
{
	void *m_pContext;
	float m_aView[4];
	int (*m_pUpload)(void *, const void *, size_t, size_t);
	void (*m_pRelease)(void *, int);
	void (*m_pTiles)(void *, int, size_t, size_t);
	void (*m_pQuads)(void *, int, size_t, size_t, const SInfo *);
	void (*m_pEval)(void *, int, int, bool, float *);
};

extern "C"
{
	void *xc_mesh_new();
	void xc_mesh_free(void *pCache, void *pContext, void (*pRelease)(void *, int));
	void xc_mesh_tiles(void *pCache, const SFrame *pFrame, const CTile *pTiles, size_t Width, size_t Height, uint64_t Revision);
	void xc_mesh_quads(void *pCache, const SFrame *pFrame, const CQuad *pQuads, size_t Count, bool Textured);
}

int Upload(void *pData, const void *pVertices, size_t Bytes, size_t Stride)
{
	auto *pGraphics = static_cast<SContext *>(pData)->m_pGraphics;
	SBufferContainerInfo Info{};
	Info.m_Stride = (int)Stride;
	// DDNet copies the data into its command queue. Rust retains ownership.
	Info.m_VertBufferBindingIndex = pGraphics->CreateBufferObject(Bytes, const_cast<void *>(pVertices), 0);
	if(Stride == 12)
	{
		Info.m_vAttributes.push_back({2, GRAPHICS_TYPE_FLOAT, false, nullptr, 0});
		Info.m_vAttributes.push_back({4, GRAPHICS_TYPE_UNSIGNED_BYTE, false, (void *)8, 1});
	}
	else
	{
		Info.m_vAttributes.push_back({4, GRAPHICS_TYPE_FLOAT, false, nullptr, 0});
		Info.m_vAttributes.push_back({4, GRAPHICS_TYPE_UNSIGNED_BYTE, true, (void *)16, 0});
		if(Stride == 28)
			Info.m_vAttributes.push_back({2, GRAPHICS_TYPE_FLOAT, false, (void *)20, 0});
	}
	const int Id = pGraphics->CreateBufferContainer(&Info);
	pGraphics->IndicesNumRequiredNotify((unsigned)(Bytes / Stride / 4 * 6));
	return Id;
}

void Release(void *pData, int Id)
{
	static_cast<SContext *>(pData)->m_pGraphics->DeleteBufferContainer(Id, true);
}

void DrawTiles(void *pData, int Id, size_t First, size_t Count)
{
	auto &Ctx = *static_cast<SContext *>(pData);
	char *pOffset = reinterpret_cast<char *>(First * 6 * sizeof(unsigned));
	unsigned Indices = (unsigned)Count * 6;
	Ctx.m_pGraphics->RenderTileLayer(Id, Ctx.m_Color, &pOffset, &Indices, 1);
}

void DrawQuads(void *pData, int Id, size_t First, size_t Count, const SInfo *pInfo)
{
	std::array<SQuadRenderInfo, GRAPHICS_MAX_QUADS_RENDER_COUNT> aInfo;
	for(size_t i = 0; i < Count; ++i)
	{
		const auto &In = pInfo[i];
		const float *p = In.m_aColor;
		aInfo[i] = {ColorRGBA(p[0], p[1], p[2], p[3]), vec2(In.m_aOffset[0], In.m_aOffset[1]), In.m_Rotation, 0.0f};
	}
	static_cast<SContext *>(pData)->m_pGraphics->RenderQuadLayer(Id, aInfo.data(), Count, (int)First);
}

void Eval(void *pData, int Index, int Time, bool Color, float *pOut)
{
	ColorRGBA Value(pOut[0], pOut[1], pOut[2], pOut[3]);
	static_cast<SContext *>(pData)->m_pMap->m_EnvelopeEvaluator.EnvelopeEval(Time, Index, Value, Color ? 4 : 3);
	pOut[0] = Value.r;
	pOut[1] = Value.g;
	pOut[2] = Value.b;
	pOut[3] = Value.a;
}

SFrame Frame(SContext &Ctx)
{
	const CScreenRect View = Ctx.m_pGraphics->GetScreen();
	return {&Ctx, {View.m_TopLeft.x, View.m_TopLeft.y, View.m_BottomRight.x, View.m_BottomRight.y},
		Upload, Release, DrawTiles, DrawQuads, Eval};
}
} // namespace

CXcEditorMesh::CXcEditorMesh(IGraphics *pGraphics) :
	m_pGraphics(pGraphics), m_pCache(xc_mesh_new())
{
}

CXcEditorMesh::~CXcEditorMesh()
{
	SContext Ctx{m_pGraphics, nullptr, {}};
	xc_mesh_free(m_pCache, &Ctx, Release);
}

void CXcEditorMesh::Tiles(const CLayerTiles &Layer, ColorRGBA Color)
{
	SContext Ctx{m_pGraphics, nullptr, Color};
	const SFrame Draw = Frame(Ctx);
	xc_mesh_tiles(m_pCache, &Draw, Layer.m_pTiles, Layer.m_Width, Layer.m_Height, Layer.XcTileRevision());
}

// Sparse untextured art and tune overlays need no full-screen tile walk.
const std::vector<int> *CXcEditorMesh::SparseCells(const CLayerTiles &Layer)
{
	constexpr size_t Limit = 16384;
	if(m_SparseRevision != Layer.XcTileRevision())
	{
		m_vCells.clear();
		for(int i = 0; i < Layer.m_Width * Layer.m_Height && m_vCells.size() <= Limit; ++i)
			if(Layer.m_pTiles[i].m_Index)
				m_vCells.push_back(i);
		m_SparseRevision = Layer.XcTileRevision();
	}
	return m_vCells.size() <= Limit ? &m_vCells : nullptr;
}

void CXcEditorMesh::Quads(const CLayerQuads &Layer, const CEditorMap &Map, bool Textured)
{
	SContext Ctx{m_pGraphics, &Map, {}};
	const SFrame Draw = Frame(Ctx);
	xc_mesh_quads(m_pCache, &Draw, Layer.m_vQuads.data(), Layer.m_vQuads.size(), Textured);
}
