#include "xeditor_live.h"

#include "xeditor_coop.h"
#include "xeditor_tiles.h"

#include <base/log.h>
#include <base/net.h>
#include <base/str.h>

#include <engine/client.h>
#include <engine/serverbrowser.h>
#include <engine/shared/packer.h>

#include <game/editor/editor.h>
#include <game/editor/mapitems/layer_group.h>
#include <game/editor/mapitems/layer_tiles.h>
#include <engine/shared/config.h>

#include <game/xc_live_edit.h>

#include <generated/protocol.h>

#include <game/client/gameclient.h>
#include <game/client/components/xclient/ui/lang.h>
#include <game/editor/editor_actions.h>
#include <game/editor/mapitems/layer_game.h>
#include <cmath>
#include <cstring>

namespace
{
int LayerFlags(const CLayerTiles *pLayer)
{
	return (pLayer->m_HasGame ? 1 : 0) | (pLayer->m_HasTele ? 2 : 0) | (pLayer->m_HasSpeedup ? 4 : 0) | (pLayer->m_HasFront ? 8 : 0) | (pLayer->m_HasSwitch ? 16 : 0) | (pLayer->m_HasTune ? 32 : 0);
}

// the cells of a layer, kept apart: the tiles and the extra data
void ReadLayer(CLayerTiles *pLayer, std::vector<uint8_t> &vTiles, std::vector<uint8_t> &vExtra)
{
	const int Extra = XcEditorTiles::ExtraSize(pLayer);
	const size_t Cells = (size_t)pLayer->m_Width * pLayer->m_Height;
	const uint8_t *pTiles = (const uint8_t *)pLayer->m_pTiles;
	vTiles.assign(pTiles, pTiles + Cells * sizeof(CTile));
	vExtra.clear();
	if(Extra)
	{
		if(const uint8_t *pExtra = XcEditorTiles::ExtraData(pLayer))
			vExtra.assign(pExtra, pExtra + Cells * Extra);
		else
			vExtra.assign(Cells * Extra, 0);
	}
}
} // namespace

void CXcLiveEdit::Start(CEditorMap *pMap, uint32_t CoopMapId, const char *pMapName)
{
	Stop();
	m_pMap = CoopMapId ? nullptr : pMap;
	m_CoopMapId = CoopMapId;
	m_MapName = pMapName;
	TakeSnapshot(pMap);
	m_Hint = true;
	log_info("xc_live", "live editing of '%s' started", pMapName);
}

void CXcLiveEdit::Stop()
{
	m_pMap = nullptr;
	m_CoopMapId = 0;
	m_Build = m_Wheel = m_Hint = false;
	m_Button = 0;
	m_NextDiff = 0;
	m_vSnaps.clear();
	m_vQueue.clear();
}

CEditorMap *CXcLiveEdit::CurrentMap()
{
	if(m_CoopMapId)
	{
		// editing together: the tab may have been loaded again from the room, find it by its id
		for(const auto &pMap : m_pEditor->m_vpMaps)
			if(m_pCoop->MapId(pMap.get()) == m_CoopMapId)
				return pMap.get();
		return nullptr;
	}
	for(const auto &pMap : m_pEditor->m_vpMaps)
		if(pMap.get() == m_pMap)
			return m_pMap;
	return nullptr;
}

void CXcLiveEdit::TakeSnapshot(CEditorMap *pMap)
{
	m_vSnaps.clear();
	for(int g = 0; g < (int)pMap->m_vpGroups.size(); g++)
	{
		for(int l = 0; l < (int)pMap->m_vpGroups[g]->m_vpLayers.size(); l++)
		{
			CLayerTiles *pLayer = XcEditorTiles::TileLayer(pMap, g, l);
			if(!pLayer || !pLayer->m_pTiles)
				continue;
			SSnap Snap;
			Snap.m_Revision = pLayer->XcTileRevision();
			Snap.m_pIdentity = pLayer;
			Snap.m_Group = g;
			Snap.m_Layer = l;
			Snap.m_Width = pLayer->m_Width;
			Snap.m_Height = pLayer->m_Height;
			Snap.m_CellSize = sizeof(CTile) + XcEditorTiles::ExtraSize(pLayer);
			Snap.m_Flags = LayerFlags(pLayer);
			Snap.m_Image = pLayer->m_Image;
			Snap.m_Name = pLayer->m_aName;
			ReadLayer(pLayer, Snap.m_vTiles, Snap.m_vExtra);
			m_vSnaps.push_back(std::move(Snap));
		}
	}
}

// the changed cells since the last look, straight from the layers: whole rows are compared first, a map that did not
// change only needs a revision check for each layer
void CXcLiveEdit::Diff(CEditorMap *pMap)
{
	std::vector<uint8_t> vPacked;
	vPacked.reserve(XcLiveEdit::MAX_MESSAGE_DATA);
	for(SSnap &Snap : m_vSnaps)
	{
		CLayerTiles *pLayer = XcEditorTiles::TileLayer(pMap, Snap.m_Group, Snap.m_Layer);
		// another layer at this place, or a new size: the server does not have it
		if(!pLayer || !pLayer->m_pTiles || pLayer->m_Width != Snap.m_Width || pLayer->m_Height != Snap.m_Height ||
			(int)sizeof(CTile) + XcEditorTiles::ExtraSize(pLayer) != Snap.m_CellSize || LayerFlags(pLayer) != Snap.m_Flags || pLayer->m_Image != Snap.m_Image || Snap.m_Name != pLayer->m_aName)
			continue;
		if(Snap.m_pIdentity == pLayer && Snap.m_Revision == pLayer->XcTileRevision())
			continue;
		Snap.m_Revision = pLayer->XcTileRevision();
		Snap.m_pIdentity = pLayer;
		const int Extra = Snap.m_CellSize - (int)sizeof(CTile);
		const uint8_t *pTiles = (const uint8_t *)pLayer->m_pTiles;
		const uint8_t *pExtra = Extra ? XcEditorTiles::ExtraData(pLayer) : nullptr;
		if(Extra && !pExtra)
			continue;
		const size_t RowTiles = (size_t)Snap.m_Width * sizeof(CTile);
		const size_t RowExtra = (size_t)Snap.m_Width * Extra;

		// runs of changed cells, packed into messages under the size limit
		const int CellSize = Snap.m_CellSize;
		const int MaxCells = XcLiveEdit::MAX_MESSAGE_DATA / CellSize;
		std::vector<XcLiveEdit::SRun> vRuns;
		int Bytes = 0;
		const auto FlushMessage = [&]() {
			if(vRuns.empty())
				return;
			CPacker Packer;
			Packer.Reset();
			XcLiveEdit::Write(&Packer, Snap.m_Group, Snap.m_Layer, CellSize, vRuns);
			if(!Packer.Error())
				m_vQueue.emplace_back(Packer.Data(), Packer.Data() + Packer.Size());
			vRuns.clear();
			vPacked.clear();
			Bytes = 0;
		};
		const auto Changed = [&](size_t i) {
			return std::memcmp(pTiles + i * sizeof(CTile), Snap.m_vTiles.data() + i * sizeof(CTile), sizeof(CTile)) != 0 ||
			       (Extra && std::memcmp(pExtra + i * Extra, Snap.m_vExtra.data() + i * Extra, Extra) != 0);
		};
		for(int y = 0; y < Snap.m_Height; y++)
		{
			if(std::memcmp(pTiles + y * RowTiles, Snap.m_vTiles.data() + y * RowTiles, RowTiles) == 0 &&
				(!Extra || std::memcmp(pExtra + y * RowExtra, Snap.m_vExtra.data() + y * RowExtra, RowExtra) == 0))
				continue;
			int x = 0;
			while(x < Snap.m_Width)
			{
				const size_t Start = (size_t)y * Snap.m_Width + x;
				if(!Changed(Start))
				{
					x++;
					continue;
				}
				int End = x + 1;
				while(End < Snap.m_Width && End - x < MaxCells && Changed((size_t)y * Snap.m_Width + End))
					End++;
				const int Count = End - x;
				if(Bytes + Count * CellSize + 16 > XcLiveEdit::MAX_MESSAGE_DATA)
					FlushMessage();
				// the cells as they travel: CTile, then the extra data; the snapshot takes them
				const size_t PackedAt = vPacked.size();
				for(size_t i = Start; i < Start + Count; i++)
				{
					vPacked.insert(vPacked.end(), pTiles + i * sizeof(CTile), pTiles + (i + 1) * sizeof(CTile));
					std::memcpy(Snap.m_vTiles.data() + i * sizeof(CTile), pTiles + i * sizeof(CTile), sizeof(CTile));
					if(Extra)
					{
						vPacked.insert(vPacked.end(), pExtra + i * Extra, pExtra + (i + 1) * Extra);
						std::memcpy(Snap.m_vExtra.data() + i * Extra, pExtra + i * Extra, Extra);
					}
				}
				vRuns.push_back({(int)Start, Count, vPacked.data() + PackedAt});
				Bytes += Count * CellSize + 8;
				x = End;
			}
		}
		FlushMessage();
	}
}

void CXcLiveEdit::Update()
{
	if(!Active())
		return;
	CEditor &E = *m_pEditor;
	CEditorMap *pMap = CurrentMap();
	if(!pMap)
	{
		log_info("xc_live", "the live tab is gone");
		Stop();
		return;
	}
	// only into the map that is played, on the local server
	IClient *pClient = E.Client();
	if(!OnServer())
	{
		m_Build = m_Wheel = false;
		m_Button = 0;
		return;
	}
	const float Now = pClient->GlobalTime();
	if(Now >= m_NextDiff && m_vQueue.size() < 64)
	{
		m_NextDiff = Now + 0.033f;
		Diff(pMap);
	}
	// a big fill goes out over a few frames, the server must not take it for a flood
	for(int Sent = 0; Sent < 12 && !m_vQueue.empty(); Sent++)
	{
		CMsgPacker Msg(NETMSGTYPE_CL_XCLIVETILES);
		Msg.AddRaw(m_vQueue.front().data(), (int)m_vQueue.front().size());
		pClient->SendMsgActive(&Msg, MSGFLAG_VITAL);
		m_vQueue.pop_front();
	}
}

namespace
{
constexpr int s_aBlocks[] = {TILE_SOLID, TILE_NOHOOK, TILE_FREEZE, TILE_UNFREEZE, TILE_DEATH, TILE_START, TILE_FINISH, TILE_AIR};
constexpr const char *s_apNames[] = {"Solid", "No hook", "Freeze", "Unfreeze", "Death", "Race start", "Finish", "Eraser"};
}

bool CXcLiveEdit::OnServer() const
{
	IClient *pClient = m_pEditor->Client();
	return pClient->State() == IClient::STATE_ONLINE && pClient->RconAuthed() &&
		net_addr_is_local(&pClient->ServerAddress()) && str_comp(pClient->ServerInfo().m_aMap, m_MapName.c_str()) == 0;
}

bool CXcLiveEdit::CanBuild()
{
	if(g_Config.m_ClEditor || g_Config.m_ClDummy || !OnServer())
		return false;
	auto *pGame = static_cast<CGameClient *>(m_pEditor->Kernel()->RequestInterface<IGameClient>());
	return !pGame->m_Menus.IsActive() && !pGame->m_GameConsole.IsActive() && !pGame->m_Chat.IsActive() &&
		!pGame->m_Snap.m_SpecInfo.m_Active && pGame->m_Snap.m_pLocalCharacter && CurrentMap();
}

bool CXcLiveEdit::Input(int Key, bool Press)
{
	if(!Active())
		return false;
	if(!Press)
	{
		if(Key == KEY_MOUSE_3)
			m_Wheel = false;
		if(Key == m_Button)
			m_Button = 0;
		return false;
	}
	if(!CanBuild())
		return false;
	if(Key == KEY_F6 || (m_Build && Key == KEY_ESCAPE))
	{
		m_Build = !m_Build;
		m_Wheel = false;
		m_Button = 0;
		return true;
	}
	if(!m_Build)
		return false;
	if(Key == KEY_MOUSE_3)
	{
		m_Wheel = true;
		m_Button = 0;
		return true;
	}
	if(Key != KEY_MOUSE_1 && Key != KEY_MOUSE_2)
		return false;
	if(!m_Wheel)
	{
		m_Button = Key;
		auto *pGame = static_cast<CGameClient *>(m_pEditor->Kernel()->RequestInterface<IGameClient>());
		const vec2 Target = pGame->m_Controls.m_aTargetPos[0];
		Paint(CurrentMap(), (int)std::floor(Target.x / 32.0f), (int)std::floor(Target.y / 32.0f));
	}
	return true;
}

void CXcLiveEdit::Paint(CEditorMap *pMap, int X, int Y)
{
	auto &pLayer = pMap->m_pGameLayer;
	if(!pLayer || pLayer->m_Readonly || X < 0 || Y < 0 || X >= pLayer->m_Width || Y >= pLayer->m_Height)
		return;
	const int Block = m_Button == KEY_MOUSE_2 ? TILE_AIR : s_aBlocks[m_Selected];
	if(pLayer->GetTile(X, Y).m_Index == Block)
		return;
	for(const SSnap &Snap : m_vSnaps)
	{
		if(!(Snap.m_Flags & 1) || XcEditorTiles::TileLayer(pMap, Snap.m_Group, Snap.m_Layer) != pLayer.get() ||
			Snap.m_Width != pLayer->m_Width || Snap.m_Height != pLayer->m_Height)
			continue;
		pLayer->SetTile(X, Y, CTile{(unsigned char)Block});
		pMap->XcMarkModified(); // SetTile already invalidated the game and affected front layer.
		pMap->m_EditorHistory.RecordAction(std::make_shared<CEditorBrushDrawAction>(pMap, Snap.m_Group));
		break;
	}
}

void CXcLiveEdit::Render()
{
	if(!Active())
		return;
	if(!CanBuild())
	{
		m_Wheel = false;
		m_Button = 0;
		return;
	}
	auto *pGame = static_cast<CGameClient *>(m_pEditor->Kernel()->RequestInterface<IGameClient>());
	if(m_Hint)
	{
		pGame->m_Chat.Echo(XcUi::Tr("Live test: F6 toggles building. Hold middle mouse for blocks."));
		m_Hint = false;
	}
	if(!m_Build)
		return;
	auto *pG = m_pEditor->Graphics();
	auto *pText = m_pEditor->TextRender();
	const auto Previous = pG->GetScreen();
	const vec2 Target = pGame->m_Controls.m_aTargetPos[0];
	const int X = (int)std::floor(Target.x / 32.0f);
	const int Y = (int)std::floor(Target.y / 32.0f);
	if(!m_Wheel && m_Button)
		Paint(CurrentMap(), X, Y);
	const ColorRGBA Accent(1.0f, 0.55f, 0.15f, 0.92f);
	const ColorRGBA Panel(0.06f, 0.07f, 0.09f, 0.90f);
	if(!m_Wheel)
	{
		pG->MapScreenToInterface(pGame->m_Camera.m_Center.x, pGame->m_Camera.m_Center.y, pGame->m_Camera.m_Zoom);
		pG->DrawRect(X * 32.0f, Y * 32.0f, 32, 32, ColorRGBA(1.0f, 0.6f, 0.2f, 0.40f), 0, 0);
	}
	const float Width = pG->ScreenAspect() * 400.0f;
	pG->MapScreen(CScreenRect(0, 0, Width, 400));
	const vec2 Center(Width / 2, 200);
	const auto Icon = [&](int Index, vec2 Pos) {
		const int Id = s_aBlocks[Index];
		pG->DrawRect(Pos.x - 18, Pos.y - 18, 36, 36, Index == m_Selected ? Accent : Panel, IGraphics::CORNER_ALL, 8);
		if(Id == TILE_AIR)
		{
			pText->Text(Pos.x - 5, Pos.y - 8, 16, "X");
			return;
		}
		pG->TextureSet(m_pEditor->GetEntitiesTexture());
		pG->QuadsBegin();
		const float U = (Id % 16) / 16.0f, V = (Id / 16) / 16.0f;
		pG->QuadsSetSubset(U, V, U + 1 / 16.0f, V + 1 / 16.0f);
		IGraphics::CQuadItem Quad(Pos.x - 13, Pos.y - 13, 26, 26);
		pG->QuadsDrawTL(&Quad, 1);
		pG->QuadsEnd();
	};
	if(m_Wheel)
	{
		const vec2 Aim = pGame->m_Controls.m_aMousePos[0];
		constexpr int Count = std::size(s_aBlocks);
		constexpr float Step = 2.0f * pi / Count;
		if(length(Aim) > 10)
			m_Selected = ((int)std::round(std::atan2(Aim.y, Aim.x) / Step) + Count) % Count;
		for(int i = 0; i < Count; ++i)
			Icon(i, Center + direction(i * Step) * 68.0f);
	}
	else
		Icon(m_Selected, vec2(Width / 2, 347));
	const char *pLabel = XcUi::Tr(s_apNames[m_Selected]);
	const float W = pText->TextWidth(10, pLabel);
	const float Top = m_Wheel ? 190 : 369;
	pG->DrawRect(Center.x - W / 2 - 7, Top, W + 14, 20, Panel, IGraphics::CORNER_ALL, 5);
	pText->Text(Center.x - W / 2, Top + 5, 10, pLabel);
	pG->MapScreen(Previous);
}
