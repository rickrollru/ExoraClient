// Photoshop like tools for the map editor: a vertical tool strip on the left and tools that work on the
// map with the left mouse button. Brush is the classic editor behavior; eraser, bucket fill and the
// eyedropper change tiles of the selected tile layers and go into the undo history; hand and zoom
// only move the view.
#include "editor_style.h"

#include <base/math.h>
#include <base/str.h>

#include <engine/input.h>
#include <engine/keys.h>
#include <engine/shared/config.h>

#include <game/client/components/xclient/ui/lang.h>
#include <game/client/lineinput.h>
#include <game/client/ui.h>
#include <game/editor/editor.h>
#include <game/editor/editor_actions.h>
#include <game/editor/mapitems/image.h>
#include <game/editor/mapitems/layer_group.h>
#include <game/editor/mapitems/layer_tiles.h>

#include <algorithm>
#include <vector>
#include <sstream>
#include <array>

namespace
{
struct STool
{
	const char *m_pIcon; // Font Awesome 6 solid
	const char *m_pName;
	int m_Key;
	const char *m_pHint;
};

const STool s_aTools[CEditor::XC_NUM_TOOLS] = {
	{"\xef\x87\xbc", "Brush", KEY_B, "[B] Brush: drag to grab tiles as a brush, then paint with it. The classic editor tool."},
	{"\xef\x84\xad", "Eraser", KEY_E, "[E] Eraser: removes tiles under the mouse on the selected tile layers. Wheel with Shift changes the size."},
	{"\xef\x95\xb6", "Fill", KEY_G, "[G] Bucket fill: fills the connected area of the same tile with the first tile of the brush (an empty brush clears it)."},
	{"\xef\x83\x88", "Smart fill", KEY_U, "[U] Smart fill: drag a rectangle, it fills with blocks and the automapper of the layer makes the edges and corners. Shift erases the rectangle."},
	{"\xef\x8d\xa2", "Replace", KEY_J, "[J] Replace: every tile like the clicked one on the whole layer becomes the first tile of the brush (an empty brush removes them)."},
	{"\xee\x8b\x8a", "Magic wand", KEY_X, "[X] Magic wand: the connected area of the same tile becomes the brush. Shift takes every such tile of the layer, Alt erases the area."},
	{"\xef\x87\xbb", "Eyedropper", KEY_I, "[I] Eyedropper: takes the tile under the mouse as the brush and goes back to the brush tool."},
	{"\xef\x89\x96", "Hand", KEY_H, "[H] Hand: drag to move the view. Space or the middle mouse button work with every tool."},
	{"\xef\x80\x82", "Zoom", KEY_Z, "[Z] Zoom: left click zooms in, right click zooms out."},
};

// the tile layers the tools work on: the selected ones
std::vector<std::shared_ptr<CLayerTiles>> SelectedTileLayers(CEditorMap *pMap)
{
	std::vector<std::shared_ptr<CLayerTiles>> vLayers;
	for(size_t i = 0; i < pMap->m_vSelectedLayers.size(); i++)
	{
		std::shared_ptr<CLayer> pLayer = pMap->SelectedLayerType(i, LAYERTYPE_TILES);
		if(pLayer)
			vLayers.push_back(std::static_pointer_cast<CLayerTiles>(pLayer));
	}
	return vLayers;
}

// the tiles like the one at (x, y): connected (4 neighbors) or, with Global, the whole layer. Returns how many,
// the mask is width * height and the box is set to the bounding box
int SameTiles(const CLayerTiles *pLayer, int TileX, int TileY, bool Global, std::vector<bool> &vMask, ivec2 &BoxMin, ivec2 &BoxMax)
{
	vMask.assign((size_t)pLayer->m_Width * pLayer->m_Height, false);
	BoxMin = ivec2(TileX, TileY);
	BoxMax = ivec2(TileX, TileY);
	if(TileX < 0 || TileY < 0 || TileX >= pLayer->m_Width || TileY >= pLayer->m_Height)
		return 0;
	const CTile Target = pLayer->GetTile(TileX, TileY);
	const auto Same = [&](int x, int y) {
		const CTile Tile = pLayer->GetTile(x, y);
		return Tile.m_Index == Target.m_Index && Tile.m_Flags == Target.m_Flags;
	};
	int Count = 0;
	const auto Take = [&](int x, int y) {
		vMask[(size_t)y * pLayer->m_Width + x] = true;
		BoxMin = ivec2(std::min(BoxMin.x, x), std::min(BoxMin.y, y));
		BoxMax = ivec2(std::max(BoxMax.x, x), std::max(BoxMax.y, y));
		Count++;
	};
	if(Global)
	{
		for(int y = 0; y < pLayer->m_Height; y++)
			for(int x = 0; x < pLayer->m_Width; x++)
				if(Same(x, y))
					Take(x, y);
		return Count;
	}
	std::vector<bool> vVisited((size_t)pLayer->m_Width * pLayer->m_Height, false);
	std::vector<ivec2> vStack = {ivec2(TileX, TileY)};
	while(!vStack.empty() && Count < 250000)
	{
		const ivec2 P = vStack.back();
		vStack.pop_back();
		if(P.x < 0 || P.y < 0 || P.x >= pLayer->m_Width || P.y >= pLayer->m_Height)
			continue;
		const size_t Index = (size_t)P.y * pLayer->m_Width + P.x;
		if(vVisited[Index])
			continue;
		vVisited[Index] = true;
		if(!Same(P.x, P.y))
			continue;
		Take(P.x, P.y);
		vStack.push_back(ivec2(P.x + 1, P.y));
		vStack.push_back(ivec2(P.x - 1, P.y));
		vStack.push_back(ivec2(P.x, P.y + 1));
		vStack.push_back(ivec2(P.x, P.y - 1));
	}
	return Count;
}
} // namespace


namespace
{
constexpr int NUM_KEYS = CEditor::XC_NUM_TOOLS + 1;
using TKeys = std::array<int, NUM_KEYS>;

TKeys EditorKeys()
{
	TKeys Keys{};
	std::istringstream Saved(g_Config.m_XcEditorKeys);
	for(int &Key : Keys)
	{
		int Value;
		if(!(Saved >> Value))
			break;
		if((Value / 100 == 1 || Value / 100 == 2) && Value % 100 >= KEY_A && Value % 100 <= KEY_0)
			Key = Value;
	}
	return Keys;
}
}

bool CEditor::XcShortcut(int Key)
{
	if(m_XcCompare || m_Dialog != DIALOG_NONE || Ui()->IsPopupOpen() || CLineInput::GetActiveInput() || m_XcUi.BlocksShortcuts())
		return false;
	if(m_XcKeys && m_XcKeySlot < 0)
		return false;
	const bool Clear = Key == KEY_DELETE || Key == KEY_BACKSPACE;
	const bool Chord = Key >= KEY_A && Key <= KEY_0 && Input()->AltIsPressed() && (Input()->ModifierIsPressed() != Input()->ShiftIsPressed());
	if(!Chord && !(m_XcKeys && Clear))
		return false;
	const int Value = Clear ? 0 : (Input()->ModifierIsPressed() ? 100 : 200) + Key;
	TKeys Keys = EditorKeys();
	if(m_XcKeys)
	{
		for(int i = 0; i < NUM_KEYS; ++i)
		{
			if(Value && i != m_XcKeySlot && Keys[i] == Value)
			{
				m_XcConflict = true;
				return true;
			}
		}
		Keys[m_XcKeySlot] = Value;
		std::string Saved;
		for(int Binding : Keys)
			Saved += std::to_string(Binding) + " ";
		str_copy(g_Config.m_XcEditorKeys, Saved.c_str());
		m_XcKeySlot = -1;
		m_XcConflict = false;
		return true;
	}
	for(int i = 0; i < NUM_KEYS; ++i)
	{
		if(Keys[i] != Value)
			continue;
		if(i == XC_NUM_TOOLS)
			XcOpenComparison();
		else
			m_XcUi.SelectTool(i);
		m_XcShortcutUsed = true;
		return true;
	}
	return false;
}

void CEditor::XcOpenComparison()
{
	if(m_vpMaps.size() < 2)
		return;
	m_XcCompare = true;
	m_XcFocus = 0;
	m_aXcTabs[0] = m_SelectedMap;
	m_aXcTabs[1] = (m_SelectedMap + m_vpMaps.size() - 1) % m_vpMaps.size();
	// Prefer a real map over the blank tab left by startup.
	for(size_t i = 0; i + 1 < m_vpMaps.size(); ++i)
	{
		const auto Candidate = (m_SelectedMap + m_vpMaps.size() - 1 - i) % m_vpMaps.size();
		if(m_vpMaps[Candidate]->m_aFilename[0] || m_vpMaps[Candidate]->m_Modified)
		{
			m_aXcTabs[1] = Candidate;
			break;
		}
	}
}

void CEditor::XcClipPane()
{
	const float Scale = Graphics()->ScreenHeight() / m_UI.Screen()->h;
	const int X = round_to_int(m_XcPane.x * Scale);
	const int Y = round_to_int(m_XcPane.y * Scale);
	Graphics()->ClipEnable(X, Y, round_to_int((m_XcPane.x + m_XcPane.w) * Scale) - X,
		round_to_int((m_XcPane.y + m_XcPane.h) * Scale) - Y);
}

void CEditor::XcRenderWorkspace()
{
	using XcUi::Tr;
	m_XcUi.BackgroundUpdate();
	Graphics()->Clear(0.06f, 0.07f, 0.09f);
	Ui()->MapScreen();
	CUIRect Screen = *Ui()->Screen();
	m_CursorType = CURSOR_NORMAL;
	const bool Modern = XcNewUi();
	const auto Button = [&](CUIRect Box, const char *pText, bool Selected = false) {
		Box.Margin(1.0f, &Box);
		const bool Hover = Ui()->MouseInside(&Box);
		const float Shade = (Modern ? 0.14f : 0.38f) + (Hover ? 0.13f : 0);
		Box.Draw(Selected ? (Modern ? XcEditorStyle::Accent(0.65f) : ColorRGBA(0.55f, 0.05f, 0.04f, 1)) :
			ColorRGBA(Shade, Shade, Shade + 0.02f, 1), IGraphics::CORNER_ALL, Modern ? 5 : 2);
		Ui()->DoLabel(&Box, pText, 10, TEXTALIGN_MC, {.m_MaxWidth = Box.w - 6, .m_EllipsisAtEnd = true});
		return Hover && Ui()->MouseButtonClicked(0);
	};
	CUIRect Bar, Exit;
	Screen.HSplitTop(24, &Bar, &Screen);
	Bar.VSplitRight(72, &Bar, &Exit);
	const bool Back = Button(Exit, Tr("Back")) || Input()->KeyPress(KEY_ESCAPE);
	if(Back)
	{
		if(m_XcKeySlot < 0)
			m_XcKeys = m_XcCompare = false;
		m_XcKeySlot = -1;
		m_XcConflict = false;
		RenderMousePointer();
		return;
	}
	if(m_XcKeys)
	{
		Ui()->DoLabel(&Bar, Tr("Editor shortcuts"), 12, TEXTALIGN_MC);
		Screen.VMargin(std::max(0.0f, (Screen.w - 420) * 0.5f), &Screen);
		CUIRect Row;
		Screen.HSplitTop(36, &Row, &Screen);
		Ui()->DoLabel(&Row, Tr("Ctrl+Alt or Shift+Alt and a letter or digit. Delete clears the extra shortcut."), 10, TEXTALIGN_MC);
		const auto Keys = EditorKeys();
		const float Height = std::min(28.0f, (Screen.h - 36) / NUM_KEYS);
		for(int i = 0; i < NUM_KEYS; ++i)
		{
			CUIRect Label;
			Screen.HSplitTop(Height, &Row, &Screen);
			Row.VSplitMid(&Label, &Row);
			Ui()->DoLabel(&Label, Tr(i < XC_NUM_TOOLS ? s_aTools[i].m_pName : "Compare maps"), 11, TEXTALIGN_ML);
			const std::string Binding = Keys[i] ? std::string(Keys[i] < 200 ? "Ctrl+Alt+" : "Shift+Alt+") + Input()->KeyName(Keys[i] % 100) : "—";
			if(Button(Row, m_XcKeySlot == i ? (m_XcConflict ? Tr("Already assigned") : "...") : Binding.c_str(), m_XcKeySlot == i))
			{
				m_XcKeySlot = i;
				m_XcConflict = false;
			}
		}
		Screen.HSplitTop(28, &Row, &Screen);
		Ui()->DoLabel(&Row, Tr("Live test: F6 toggles building. Hold middle mouse for blocks."), 10, TEXTALIGN_MC);
	}
	else if(m_aXcTabs[0] < m_vpMaps.size() && m_aXcTabs[1] < m_vpMaps.size())
	{
		const char *apLayouts[] = {"1 : 1", "2 : 1", "1 : 2", "1 / 1"};
		for(int i = 0; i < 4; ++i)
		{
			CUIRect Slot;
			Bar.VSplitLeft(42, &Slot, &Bar);
			if(Button(Slot, apLayouts[i], m_XcSplit == i))
				m_XcSplit = i;
		}
		if(Bar.w > 390)
			Ui()->DoLabel(&Bar, Tr("Drag to pan. Scroll to zoom. Click a title to change maps."), 9, TEXTALIGN_MC);
		CUIRect aPanes[2];
		if(m_XcSplit == 3)
			Screen.HSplitMid(&aPanes[0], &aPanes[1], 2);
		else
		{
			Screen.VSplitLeft(Screen.w * (m_XcSplit == 0 ? 0.5f : m_XcSplit == 1 ? 2 / 3.0f : 1 / 3.0f), &aPanes[0], &aPanes[1]);
			aPanes[0].VSplitRight(2, &aPanes[0], nullptr);
		}
		for(int i = 0; i < 2; ++i)
		{
			CUIRect Title;
			aPanes[i].HSplitTop(20, &Title, &aPanes[i]);
			if(Button(Title, m_vpMaps[m_aXcTabs[i]]->m_aDisplayName, m_XcFocus == i))
			{
				m_XcFocus = i;
				do
					m_aXcTabs[i] = (m_aXcTabs[i] + 1) % m_vpMaps.size();
				while(m_aXcTabs[i] == m_aXcTabs[1 - i]);
			}
			m_SelectedMap = m_aXcTabs[i];
			if(Ui()->MouseInside(&aPanes[i]))
			{
				const int Scroll = Input()->KeyPress(KEY_MOUSE_WHEEL_DOWN) - Input()->KeyPress(KEY_MOUSE_WHEEL_UP);
				if(Scroll || Ui()->MouseButtonClicked(0))
					m_XcFocus = i;
				if(Scroll)
					MapView()->Zoom()->ScaleValue(Scroll > 0 ? 1.2f : 1 / 1.2f);
				if(Ui()->MouseButton(0) && m_XcFocus == i)
				{
					const float Scale = Map()->m_pGameGroup->Mapping().Width() / Ui()->Screen()->w;
					MapView()->OffsetWorld(vec2(Ui()->MouseDeltaX(), Ui()->MouseDeltaY()) * -Scale);
				}
			}
			MapView()->UpdateZoom();
			m_XcPane = aPanes[i];
			m_XcPaneOffset = vec2(0.5f - (m_XcPane.x + m_XcPane.w / 2) / Ui()->Screen()->w,
				0.5f - (m_XcPane.y + m_XcPane.h / 2) / Ui()->Screen()->h);
			XcClipPane();
			XcRenderCanvas(*Ui()->Screen());
			for(auto &pGroup : Map()->m_vpGroups)
				if(pGroup->m_Visible)
					pGroup->Render(Map());
			if(Map()->m_pGameGroup->m_Visible)
			{
				Map()->m_pGameGroup->MapScreen();
				for(auto &pLayer : Map()->m_pGameGroup->m_vpLayers)
					if(pLayer->m_Visible && pLayer->IsEntitiesLayer())
						pLayer->Render(Map());
			}
			Graphics()->ClipDisable();
			m_XcPane = {};
			Ui()->MapScreen();
		}
		m_SelectedMap = m_aXcTabs[m_XcFocus];
	}
	else
		m_XcCompare = false;
	RenderMousePointer();
}

bool CEditor::XcPhotoshopLayout() const
{
	// the new interface always has the tools
	return XcNewUi() || (XcEditorStyle::Enabled() && g_Config.m_XcEditorLayout);
}

bool CEditor::XcNewUi() const
{
	return g_Config.m_XcEditorUi && m_XcUi.IsReady();
}

void CEditor::XcToolInfo(int Tool, const char **ppIcon, const char **ppName, const char **ppHint)
{
	*ppIcon = s_aTools[Tool].m_pIcon;
	*ppName = s_aTools[Tool].m_pName;
	*ppHint = s_aTools[Tool].m_pHint;
}

void CEditor::XcHandleToolHotkeys()
{
	if(!XcPhotoshopLayout() || m_Dialog != DIALOG_NONE || CLineInput::GetActiveInput() != nullptr || Ui()->IsPopupOpen() ||
		Input()->ModifierIsPressed() || Input()->ShiftIsPressed() || Input()->AltIsPressed())
		return;
	for(int Tool = 0; Tool < XC_NUM_TOOLS; Tool++)
		if(Input()->KeyPress(s_aTools[Tool].m_Key))
			m_XcTool = Tool;
}

void CEditor::XcRenderToolStrip(CUIRect Strip)
{
	XcHandleToolHotkeys();
	if(m_XcFloatingTools.w > 0.0f)
	{
		// floating over the map: its own panel with a shadow
		CUIRect Shadow = Strip;
		Shadow.Margin(-2.0f, &Shadow);
		Shadow.y += 2.0f;
		Shadow.Draw(ColorRGBA(0.0f, 0.0f, 0.0f, 0.35f), IGraphics::CORNER_ALL, 7.0f);
		Strip.Draw(XcEditorStyle::Panel(), IGraphics::CORNER_ALL, 6.0f);
		Strip.DrawOutline(XcEditorStyle::PanelLine());
	}
	Strip.Margin(3.0f, &Strip);
	CUIRect Grip;
	Strip.HSplitTop(10.0f, &Grip, &Strip);
	XcDoPanelGrip(Grip, XC_PANEL_TOOLS);
	static int s_aButtons[XC_NUM_TOOLS] = {};
	for(int Tool = 0; Tool < XC_NUM_TOOLS; Tool++)
	{
		CUIRect Button;
		Strip.HSplitTop(24.0f, &Button, &Strip);
		Strip.HSplitTop(Tool == XC_TOOL_PICKER ? 10.0f : 3.0f, nullptr, &Strip); // a gap before the view tools
		if(DoButton_FontIcon(&s_aButtons[Tool], s_aTools[Tool].m_pIcon, m_XcTool == Tool ? 1 : 0, &Button, BUTTONFLAG_LEFT, s_aTools[Tool].m_pHint, IGraphics::CORNER_ALL, 10.0f))
			m_XcTool = Tool;
	}
	// After Effects like animation presets for the selection
	{
		Strip.HSplitTop(10.0f, nullptr, &Strip);
		CUIRect Button;
		Strip.HSplitTop(24.0f, &Button, &Strip);
		Strip.HSplitTop(3.0f, nullptr, &Strip);
		static int s_AnimateButton = 0;
		if(DoButton_FontIcon(&s_AnimateButton, "\xef\x80\x88", 0, &Button, BUTTONFLAG_LEFT, XcUi::Tr("Animation presets (After Effects): sway, spin, pulse and more for the selected quads"), IGraphics::CORNER_ALL, 10.0f))
			XcOpenAnimate();
	}
	if(m_XcTool == XC_TOOL_ERASER)
	{
		// the eraser size under the tools
		char aSize[16];
		str_format(aSize, sizeof(aSize), "%d", g_Config.m_XcEditorEraserSize);
		CUIRect Label;
		Strip.HSplitTop(14.0f, &Label, &Strip);
		Ui()->DoLabel(&Label, aSize, 9.0f, TEXTALIGN_MC);
	}
}

bool CEditor::XcDoMapTool(vec2 WorldPos, bool Inside)
{
	if(!m_ShowPicker && (m_XcUi.PlacingHints() || m_XcUi.DoQuadPen(WorldPos)))
		return true;
	if(m_XcTool == XC_TOOL_BRUSH || m_ShowPicker)
		return false;
	// Ctrl + mouse keeps panning like in the classic editor
	if(Input()->ModifierIsPressed())
		return true;

	static bool s_Painting = false;
	const auto FinishStroke = [&]() {
		if(s_Painting)
		{
			Map()->m_EditorHistory.RecordAction(std::make_shared<CEditorBrushDrawAction>(Map(), Map()->m_SelectedGroup));
			s_Painting = false;
		}
	};

	if(m_XcTool == XC_TOOL_HAND)
	{
		m_CursorType = CURSOR_NORMAL;
		str_copy(m_aTooltip, XcUi::Tr("Hand: drag to move the view"));
		return true;
	}
	if(m_XcTool == XC_TOOL_ZOOM)
	{
		str_copy(m_aTooltip, XcUi::Tr("Zoom: left click zooms in, right click zooms out"));
		if(Inside && Ui()->MouseButtonClicked(0))
			MapView()->Zoom()->ScaleValue(1.0f / 1.4f);
		else if(Inside && Ui()->MouseButtonClicked(1))
			MapView()->Zoom()->ScaleValue(1.4f);
		return true;
	}

	std::vector<std::shared_ptr<CLayerTiles>> vLayers = SelectedTileLayers(Map());
	if(vLayers.empty())
	{
		str_copy(m_aTooltip, XcUi::Tr("Select a tile layer to use this tool"));
		FinishStroke();
		return true;
	}
	const int TileX = vLayers[0]->ConvertX(WorldPos.x);
	const int TileY = vLayers[0]->ConvertY(WorldPos.y);

	if(m_XcTool == XC_TOOL_ERASER)
	{
		// Shift + wheel changes the size
		if(Input()->ShiftIsPressed())
		{
			if(Input()->KeyPress(KEY_MOUSE_WHEEL_UP))
				g_Config.m_XcEditorEraserSize = std::min(g_Config.m_XcEditorEraserSize + 1, 16);
			if(Input()->KeyPress(KEY_MOUSE_WHEEL_DOWN))
				g_Config.m_XcEditorEraserSize = std::max(g_Config.m_XcEditorEraserSize - 1, 1);
		}
		const int Size = g_Config.m_XcEditorEraserSize;
		const int Start = -(Size - 1) / 2;
		// outline of what gets erased
		CUIRect Outline = {(TileX + Start) * 32.0f, (TileY + Start) * 32.0f, Size * 32.0f, Size * 32.0f};
		Outline.DrawOutline(XcEditorStyle::Accent(0.9f));
		str_copy(m_aTooltip, XcUi::Tr("Eraser: hold the left mouse button. Shift + wheel changes the size"));
		if(Inside && Ui()->MouseButton(0))
		{
			for(const auto &pLayer : vLayers)
			{
				for(int y = TileY + Start; y < TileY + Start + Size; y++)
					for(int x = TileX + Start; x < TileX + Start + Size; x++)
						if(x >= 0 && y >= 0 && x < pLayer->m_Width && y < pLayer->m_Height && pLayer->GetTile(x, y).m_Index != 0)
						{
							pLayer->SetTile(x, y, CTile{0});
							s_Painting = true;
						}
			}
			if(s_Painting)
				Map()->OnModify();
		}
		else
			FinishStroke();
		return true;
	}

	if(m_XcTool == XC_TOOL_PICKER)
	{
		CUIRect Outline = {TileX * 32.0f, TileY * 32.0f, 32.0f, 32.0f};
		Outline.DrawOutline(XcEditorStyle::Accent(0.9f));
		str_copy(m_aTooltip, XcUi::Tr("Eyedropper: click a tile to paint with it"));
		if(Inside && Ui()->MouseButtonClicked(0))
		{
			m_pBrush->Clear();
			CUIRect Grab = {TileX * 32.0f + 1.0f, TileY * 32.0f + 1.0f, 30.0f, 30.0f};
			vLayers[0]->BrushGrab(m_pBrush.get(), Grab);
			m_XcTool = XC_TOOL_BRUSH;
		}
		return true;
	}

	if(m_XcTool == XC_TOOL_FILL)
	{
		CUIRect Outline = {TileX * 32.0f, TileY * 32.0f, 32.0f, 32.0f};
		Outline.DrawOutline(XcEditorStyle::Accent(0.9f));
		str_copy(m_aTooltip, XcUi::Tr("Bucket fill: click to fill the area of the same tile with the brush"));
		if(!Inside || !Ui()->MouseButtonClicked(0))
			return true;
		// the tile to fill with: the first tile of a tile brush, nothing clears the area
		CTile FillTile = CTile{0};
		if(!m_pBrush->IsEmpty() && m_pBrush->m_vpLayers[0]->m_Type == LAYERTYPE_TILES)
			FillTile = std::static_pointer_cast<CLayerTiles>(m_pBrush->m_vpLayers[0])->GetTile(0, 0);
		for(const auto &pLayer : vLayers)
		{
			if(TileX < 0 || TileY < 0 || TileX >= pLayer->m_Width || TileY >= pLayer->m_Height)
				continue;
			const CTile Target = pLayer->GetTile(TileX, TileY);
			if(Target.m_Index == FillTile.m_Index && Target.m_Flags == FillTile.m_Flags)
				continue;
			// flood fill over the same tile, 4 neighbors, at most a big area
			std::vector<bool> vVisited((size_t)pLayer->m_Width * pLayer->m_Height, false);
			std::vector<ivec2> vStack = {ivec2(TileX, TileY)};
			int Filled = 0;
			while(!vStack.empty() && Filled < 250000)
			{
				const ivec2 P = vStack.back();
				vStack.pop_back();
				if(P.x < 0 || P.y < 0 || P.x >= pLayer->m_Width || P.y >= pLayer->m_Height)
					continue;
				const size_t Index = (size_t)P.y * pLayer->m_Width + P.x;
				if(vVisited[Index])
					continue;
				vVisited[Index] = true;
				const CTile Tile = pLayer->GetTile(P.x, P.y);
				if(Tile.m_Index != Target.m_Index || Tile.m_Flags != Target.m_Flags)
					continue;
				pLayer->SetTile(P.x, P.y, FillTile);
				Filled++;
				vStack.push_back(ivec2(P.x + 1, P.y));
				vStack.push_back(ivec2(P.x - 1, P.y));
				vStack.push_back(ivec2(P.x, P.y + 1));
				vStack.push_back(ivec2(P.x, P.y - 1));
			}
			if(Filled > 0)
				s_Painting = true;
		}
		if(s_Painting)
			Map()->OnModify();
		FinishStroke();
		return true;
	}
	if(m_XcTool == XC_TOOL_SMART)
	{
		// drag a rectangle; on release it is filled (or erased with Shift) and the automapper runs over it
		static bool s_Dragging = false;
		static ivec2 s_Start;
		str_copy(m_aTooltip, XcUi::Tr("Smart fill: drag a rectangle. The automapper of the layer makes the edges. Shift erases"));
		const bool Erase = Input()->ShiftIsPressed();
		if(!s_Dragging)
		{
			CUIRect Outline = {TileX * 32.0f, TileY * 32.0f, 32.0f, 32.0f};
			Outline.DrawOutline(XcEditorStyle::Accent(0.9f));
			if(Inside && Ui()->MouseButtonClicked(0))
			{
				s_Dragging = true;
				s_Start = ivec2(TileX, TileY);
			}
			return true;
		}
		const ivec2 Min(std::min(s_Start.x, TileX), std::min(s_Start.y, TileY));
		const ivec2 Max(std::max(s_Start.x, TileX), std::max(s_Start.y, TileY));
		CUIRect Area = {Min.x * 32.0f, Min.y * 32.0f, (Max.x - Min.x + 1) * 32.0f, (Max.y - Min.y + 1) * 32.0f};
		Area.Draw(Erase ? ColorRGBA(1.0f, 0.35f, 0.35f, 0.18f) : XcEditorStyle::Accent(0.18f), IGraphics::CORNER_NONE, 0.0f);
		Area.DrawOutline(Erase ? ColorRGBA(1.0f, 0.4f, 0.4f, 0.9f) : XcEditorStyle::Accent(0.9f));
		char aSize[32];
		str_format(aSize, sizeof(aSize), "%d × %d", Max.x - Min.x + 1, Max.y - Min.y + 1);
		str_append(m_aTooltip, " · ");
		str_append(m_aTooltip, aSize);
		if(Ui()->MouseButton(0))
			return true;
		s_Dragging = false;

		CTile FillTile = CTile{1};
		if(!m_pBrush->IsEmpty() && m_pBrush->m_vpLayers[0]->m_Type == LAYERTYPE_TILES)
		{
			const CTile BrushTile = std::static_pointer_cast<CLayerTiles>(m_pBrush->m_vpLayers[0])->GetTile(0, 0);
			if(BrushTile.m_Index != 0)
				FillTile = BrushTile;
		}
		if(Erase)
			FillTile = CTile{0};
		for(const auto &pLayer : vLayers)
		{
			const int x0 = std::max(Min.x, 0), y0 = std::max(Min.y, 0);
			const int x1 = std::min(Max.x, pLayer->m_Width - 1), y1 = std::min(Max.y, pLayer->m_Height - 1);
			if(x0 > x1 || y0 > y1)
				continue;
			for(int y = y0; y <= y1; y++)
				for(int x = x0; x <= x1; x++)
					pLayer->SetTile(x, y, FillTile);
			s_Painting = true;
			// the automapper of the layer (or the first rule set of its picture) makes the borders
			if(pLayer->m_Image >= 0 && pLayer->m_Image < (int)Map()->m_vpImages.size() && !pLayer->m_HasGame && !pLayer->m_HasTele && !pLayer->m_HasSpeedup && !pLayer->m_HasSwitch && !pLayer->m_HasTune && !pLayer->m_HasFront)
			{
				CAutomapper &Automapper = Map()->m_vpImages[pLayer->m_Image]->m_Automapper;
				const int Config = pLayer->m_AutomapperConfig >= 0 ? pLayer->m_AutomapperConfig : (Automapper.ConfigNamesNum() > 0 ? 0 : -1);
				if(Config >= 0)
					Automapper.ProceedLocalized(pLayer.get(), Map()->m_pGameLayer.get(), pLayer->m_AutomapperReference, Config, pLayer->m_Seed, x0, y0, x1 - x0 + 1, y1 - y0 + 1);
			}
		}
		if(s_Painting)
			Map()->OnModify();
		FinishStroke();
		return true;
	}
	if(m_XcTool == XC_TOOL_REPLACE)
	{
		CUIRect Outline = {TileX * 32.0f, TileY * 32.0f, 32.0f, 32.0f};
		Outline.DrawOutline(XcEditorStyle::Accent(0.9f));
		str_copy(m_aTooltip, XcUi::Tr("Replace: click a tile, every tile like it on the layer becomes the brush tile"));
		if(!Inside || !Ui()->MouseButtonClicked(0))
			return true;
		CTile NewTile = CTile{0};
		if(!m_pBrush->IsEmpty() && m_pBrush->m_vpLayers[0]->m_Type == LAYERTYPE_TILES)
			NewTile = std::static_pointer_cast<CLayerTiles>(m_pBrush->m_vpLayers[0])->GetTile(0, 0);
		for(const auto &pLayer : vLayers)
		{
			std::vector<bool> vMask;
			ivec2 BoxMin, BoxMax;
			if(SameTiles(pLayer.get(), TileX, TileY, true, vMask, BoxMin, BoxMax) == 0)
				continue;
			const CTile Old = pLayer->GetTile(TileX, TileY);
			if(Old.m_Index == NewTile.m_Index && Old.m_Flags == NewTile.m_Flags)
				continue;
			for(int y = BoxMin.y; y <= BoxMax.y; y++)
				for(int x = BoxMin.x; x <= BoxMax.x; x++)
					if(vMask[(size_t)y * pLayer->m_Width + x])
						pLayer->SetTile(x, y, NewTile);
			s_Painting = true;
		}
		if(s_Painting)
			Map()->OnModify();
		FinishStroke();
		return true;
	}

	if(m_XcTool == XC_TOOL_WAND)
	{
		CUIRect Outline = {TileX * 32.0f, TileY * 32.0f, 32.0f, 32.0f};
		Outline.DrawOutline(XcEditorStyle::Accent(0.9f));
		str_copy(m_aTooltip, XcUi::Tr("Magic wand: click to take the area of the same tile as the brush. Shift: the whole layer, Alt: erase the area"));
		if(!Inside || !Ui()->MouseButtonClicked(0))
			return true;
		const std::shared_ptr<CLayerTiles> &pLayer = vLayers[0];
		std::vector<bool> vMask;
		ivec2 BoxMin, BoxMax;
		if(SameTiles(pLayer.get(), TileX, TileY, Input()->ShiftIsPressed(), vMask, BoxMin, BoxMax) == 0)
			return true;
		if(Input()->AltIsPressed())
		{
			// erase the area
			for(int y = BoxMin.y; y <= BoxMax.y; y++)
				for(int x = BoxMin.x; x <= BoxMax.x; x++)
					if(vMask[(size_t)y * pLayer->m_Width + x])
						pLayer->SetTile(x, y, CTile{0});
			s_Painting = true;
			Map()->OnModify();
			FinishStroke();
			return true;
		}
		// the bounding box becomes the brush, the tiles outside the area are emptied
		m_pBrush->Clear();
		const CUIRect Grab = {BoxMin.x * 32.0f + 1.0f, BoxMin.y * 32.0f + 1.0f, (BoxMax.x - BoxMin.x + 1) * 32.0f - 2.0f, (BoxMax.y - BoxMin.y + 1) * 32.0f - 2.0f};
		pLayer->BrushGrab(m_pBrush.get(), Grab);
		if(!m_pBrush->IsEmpty() && m_pBrush->m_vpLayers[0]->m_Type == LAYERTYPE_TILES)
		{
			std::shared_ptr<CLayerTiles> pBrushLayer = std::static_pointer_cast<CLayerTiles>(m_pBrush->m_vpLayers[0]);
			for(int y = 0; y < pBrushLayer->m_Height; y++)
				for(int x = 0; x < pBrushLayer->m_Width; x++)
					if(!vMask[(size_t)(BoxMin.y + y) * pLayer->m_Width + BoxMin.x + x])
						pBrushLayer->m_pTiles[(size_t)y * pBrushLayer->m_Width + x] = CTile{0};
		}
		m_XcTool = XC_TOOL_BRUSH;
		return true;
	}
	return false;
}
