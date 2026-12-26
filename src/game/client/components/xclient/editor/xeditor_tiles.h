#ifndef GAME_CLIENT_COMPONENTS_XCLIENT_EDITOR_XEDITOR_TILES_H
#define GAME_CLIENT_COMPONENTS_XCLIENT_EDITOR_XEDITOR_TILES_H

#include <game/editor/mapitems/layer_group.h>
#include <game/editor/mapitems/layer_speedup.h>
#include <game/editor/mapitems/layer_switch.h>
#include <game/editor/mapitems/layer_tele.h>
#include <game/editor/mapitems/layer_tiles.h>
#include <game/editor/mapitems/layer_tune.h>
#include <game/editor/mapitems/map.h>

#include <cstdint>

namespace XcEditorTiles
{
	// the special data of a tile layer next to its CTile array
	inline int ExtraSize(const CLayerTiles *pLayer)
	{
		if(pLayer->m_HasTele)
			return sizeof(CTeleTile);
		if(pLayer->m_HasSpeedup)
			return sizeof(CSpeedupTile);
		if(pLayer->m_HasSwitch)
			return sizeof(CSwitchTile);
		if(pLayer->m_HasTune)
			return sizeof(CTuneTile);
		return 0;
	}

	inline uint8_t *ExtraData(CLayerTiles *pLayer)
	{
		if(pLayer->m_HasTele)
			return (uint8_t *)static_cast<CLayerTele *>(pLayer)->m_pTeleTile;
		if(pLayer->m_HasSpeedup)
			return (uint8_t *)static_cast<CLayerSpeedup *>(pLayer)->m_pSpeedupTile;
		if(pLayer->m_HasSwitch)
			return (uint8_t *)static_cast<CLayerSwitch *>(pLayer)->m_pSwitchTile;
		if(pLayer->m_HasTune)
			return (uint8_t *)static_cast<CLayerTune *>(pLayer)->m_pTuneTile;
		return nullptr;
	}

	inline CLayerTiles *TileLayer(CEditorMap *pMap, int Group, int Layer)
	{
		if(Group < 0 || Group >= (int)pMap->m_vpGroups.size())
			return nullptr;
		const auto &vpLayers = pMap->m_vpGroups[Group]->m_vpLayers;
		if(Layer < 0 || Layer >= (int)vpLayers.size() || vpLayers[Layer]->m_Type != LAYERTYPE_TILES)
			return nullptr;
		return static_cast<CLayerTiles *>(vpLayers[Layer].get());
	}
}

#endif
