#ifndef GAME_CLIENT_COMPONENTS_XCLIENT_EDITOR_XEDITOR_MESH_H
#define GAME_CLIENT_COMPONENTS_XCLIENT_EDITOR_XEDITOR_MESH_H

#include <base/color.h>

class CEditorMap;
class CLayerTiles;
class CLayerQuads;
class IGraphics;

// Owned by one editor layer. Duplicating the layer starts with an empty cache.
class CXcEditorMesh
{
	IGraphics *m_pGraphics;
	void *m_pCache;

public:
	explicit CXcEditorMesh(IGraphics *pGraphics);
	~CXcEditorMesh();
	CXcEditorMesh(const CXcEditorMesh &) = delete;
	CXcEditorMesh &operator=(const CXcEditorMesh &) = delete;

	void Tiles(const CLayerTiles &Layer, ColorRGBA Color);
	void Quads(const CLayerQuads &Layer, const CEditorMap &Map, bool Textured);
};

#endif
