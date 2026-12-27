// Cache visible parts of large tile layers at overview zoom.
#ifndef GAME_CLIENT_COMPONENTS_XCLIENT_EDITOR_XEDITOR_LOD_H
#define GAME_CLIENT_COMPONENTS_XCLIENT_EDITOR_XEDITOR_LOD_H

#include <base/color.h>

class CEditor;
class CEditorMap;
class CLayerTiles;

namespace XcEditorLod
{
void TilesChanged(const CEditorMap *pMap, float Previous, int X, int Y, int Width, int Height);
// draws the layer as its picture when that is worth it, false: draw it the normal way
bool Render(CEditor *pEditor, const CLayerTiles *pLayer, const CEditorMap *pMap, ColorRGBA Color);
} // namespace XcEditorLod

#endif
