#ifndef GAME_EDITOR_QUAD_ART_H
#define GAME_EDITOR_QUAD_ART_H

#include <base/types.h>

#include <engine/image.h>

#include <game/editor/mapitems/layer_quads.h>
#include <game/mapitems.h>

#include <memory>
#include <optional>

class CQuadArtParameters
{
public:
	int m_ImagePixelSize;
	int m_QuadPixelSize;
	bool m_Centralize;
	bool m_Optimize;
	char m_aFilename[IO_MAX_PATH_LENGTH];
};

#endif
