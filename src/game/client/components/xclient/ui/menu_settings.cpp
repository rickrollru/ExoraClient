#include "feedback.h"
#include "icons.h"
#include "lang.h"
#include "menu.h"
#include "theme.h"
#include "widgets.h"

#include <base/str.h>

#include <engine/external/imgui/imgui.h>
#include <engine/external/imgui/imgui_internal.h>
#include <engine/graphics.h>
#include <engine/keys.h>
#include <engine/shared/config.h>
#include <engine/sound.h>

#include <game/client/components/xclient/hud/xc_hud.h>
#include <game/client/gameclient.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <vector>
#include <string>

using namespace XcUi;

struct SBindEntry
{
	const char *m_pLabel;
	const char *m_pCommand;
};

static const SBindEntry s_aBinds[] = {
	{"Move left", "+left"},
	{"Move right", "+right"},
	{"Jump", "+jump"},
	{"Hook", "+hook"},
	{"Fire", "+fire"},
	{"Kill", "kill"},
	{"Next weapon", "+nextweapon"},
	{"Previous weapon", "+prevweapon"},
	{"Chat all", "+show_chat; chat all"},
	{"Team chat", "+show_chat; chat team"},
	{"Scoreboard", "+scoreboard"},
	{"Emoticons", "+emote"},
	{"Spectator mode", "+spectate"},
	{"Toggle dummy", "toggle cl_dummy 0 1"},
	{"Music: play / pause", "xc_music_play_pause"},
	{"Music: next track", "xc_music_next"},
	{"Music: previous track", "xc_music_prev"},
	{"Stopwatch: start / pause", "xc_stopwatch"},
	{"Stopwatch: reset", "xc_stopwatch_reset"},
	{"Focus mode", "xc_focus"},
	{"Friend under the crosshair", "xc_friend_aim"},
	{"Visuals window", "xc_visuals"},
	{"Island player", "xc_island_player"},
};

// --------------------------------------------------------------------------------------------
// config helpers

void CXcMenu::SetConfigInt(const char *pName, int Value)
{
	char aCommand[256];
	str_format(aCommand, sizeof(aCommand), "%s %d", pName, Value);
	Console()->ExecuteLine(aCommand, IConsole::CLIENT_ID_UNSPECIFIED);
}

void CXcMenu::SetConfigString(const char *pName, const char *pValue)
{
	char aEscaped[512];
	char *pDst = aEscaped;
	str_escape(&pDst, pValue, aEscaped + sizeof(aEscaped));
	char aCommand[640];
	str_format(aCommand, sizeof(aCommand), "%s \"%s\"", pName, aEscaped);
	Console()->ExecuteLine(aCommand, IConsole::CLIENT_ID_UNSPECIFIED);
}

bool CXcMenu::ConfigToggle(const char *pId, const char *pName, int *pValue)
{
	int Value = *pValue;
	if(!ToggleInt(pId, &Value))
		return false;
	SetConfigInt(pName, Value);
	return true;
}

bool CXcMenu::ConfigSlider(const char *pLabel, const char *pName, int *pValue, int Min, int Max, const char *pFormat)
{
	int Value = *pValue;
	if(!SliderInt(pLabel, &Value, Min, Max, pFormat))
		return false;
	SetConfigInt(pName, Value);
	return true;
}

bool CXcMenu::ConfigSegmented(const char *pId, const char *pName, int *pValue, const char *const *ppItems, int NumItems, const int *pValues)
{
	int Current = 0;
	for(int i = 0; i < NumItems; i++)
		if((pValues ? pValues[i] : i) == *pValue)
			Current = i;
	if(!Segmented(pId, &Current, ppItems, NumItems))
		return false;
	SetConfigInt(pName, pValues ? pValues[Current] : Current);
	return true;
}

void CXcMenu::ConfigText(const char *pLabel, const char *pName, const char *pValue, int MaxLength)
{
	// edit a copy, write it to the config when the field is left (sends the player info only once)
	static std::map<std::string, std::string> s_Buffers;
	std::string &Buffer = s_Buffers[pName];
	char aBuffer[256];
	ParamLabel(pLabel);
	ImGui::PushID(pName);
	const bool Editing = ImGui::GetActiveID() == ImGui::GetID("##text");
	str_copy(aBuffer, Editing ? Buffer.c_str() : pValue, std::min((int)sizeof(aBuffer), MaxLength));
	InputText("##text", aBuffer, std::min((int)sizeof(aBuffer), MaxLength));
	const bool Done = ImGui::IsItemDeactivatedAfterEdit();
	ImGui::PopID();
	Buffer = aBuffer;
	if(Done)
		SetConfigString(pName, aBuffer);
}

void CXcMenu::ToggleRow(const char *pLabel, const char *pName, int *pValue)
{
	RowLabel(pLabel, S(38.0f));
	ConfigToggle(pName, pName, pValue);
}

// --------------------------------------------------------------------------------------------
// layout

void CXcMenu::RenderSettingsSection(int Section)
{
	switch(Section)
	{
	case SETTINGS_INTERFACE: RenderSettingsInterface(); break;
	case SETTINGS_BACKGROUND: RenderSettingsBackground(); break;
	case SETTINGS_PLAYER: RenderSettingsPlayer(); break;
	case SETTINGS_ONLINE: RenderSettingsOnline(); break;
	case SETTINGS_CONTROLS: RenderSettingsControls(); break;
	case SETTINGS_SOUND: RenderSettingsSound(); break;
	case SETTINGS_CHAT: RenderSettingsChat(); break;
	case SETTINGS_GRAPHICS: RenderSettingsGraphics(); break;
	case SETTINGS_TEXTURES: RenderSettingsTextures(); break;
	case SETTINGS_WARLIST: RenderSettingsWarList(); break;
	case SETTINGS_TCLIENT: RenderSettingsTClient(); break;
	case SETTINGS_DDNET: RenderSettingsDDNet(); break;
	default: RenderSettingsHud(); break;
	}
}

void CXcMenu::RenderSettings()
{
	const char *apIcons[NUM_SETTINGS] = {XC_ICON_PALETTE, XC_ICON_IMAGE, XC_ICON_USER, XC_ICON_GLOBE, XC_ICON_KEYBOARD, XC_ICON_VOLUME, XC_ICON_COMMENTS, XC_ICON_DESKTOP, XC_ICON_LAYERS, XC_ICON_BRUSH, XC_ICON_CROSSHAIR, XC_ICON_SLIDERS, XC_ICON_GEAR};
	const char *apLabels[NUM_SETTINGS] = {Tr("Interface"), Tr("Background"), Tr("Player"), Tr("Online"), Tr("Controls"), Tr("Sound"), Tr("Chat"), Tr("Graphics"), Tr("HUD"), Tr("Textures"), Tr("War list"), "TClient", "DDNet"};

	const float NavWidth = S(210.0f);
	const ImVec2 Start = ImGui::GetCursorScreenPos();
	if(SideNav("##sections", &m_SettingsSection, apIcons, apLabels, NUM_SETTINGS, NavWidth))
	{
		m_ScrollTarget = 0.0f;
		CancelBind();
	}

	ImGui::SetCursorScreenPos(ImVec2(Start.x + NavWidth + S(20.0f), Start.y));
	const ImVec2 Avail = ImGui::GetContentRegionAvail();
	BeginSmoothScroll("##settings_scroll", ImVec2(Avail.x, Avail.y));
	Header(apLabels[m_SettingsSection]);
	ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
	RenderSettingsSection(m_SettingsSection);
	EndCardScroll();
}

// --------------------------------------------------------------------------------------------
// sections

void CXcMenu::RenderSettingsInterface()
{
	BeginCardGrid("##interface", 2);

	if(BeginCard("##presets", Tr("Theme presets"), Tr("Choose a theme to preview it. Apply to keep it or press Esc to cancel.")))
	{
		RenderThemePresets();
		EndCard();
	}

	if(BeginCard("##theme", Tr("Theme"), Tr("Look of the menu: dark or light, and the accent color")))
	{
		const char *apThemes[] = {Tr("Dark"), Tr("Light")};
		ConfigSegmented("##theme_mode", "xc_ui_theme", &g_Config.m_XcUiTheme, apThemes, 2);
		ParamLabel(Tr("Accent"));
		ImVec4 aColors[NUM_ACCENTS];
		for(int i = 0; i < NUM_ACCENTS; i++)
			aColors[i] = AccentColor(i, Theme().m_Dark);
		int Accent = g_Config.m_XcUiAccent;
		if(ColorSwatches("##accent", &Accent, aColors, NUM_ACCENTS))
			SetConfigInt("xc_ui_accent", Accent);
		// the last swatch is the own color
		const unsigned OldAccentColor = g_Config.m_XcUiAccentColor;
		ConfigColorRow(Tr("Own accent color"), &g_Config.m_XcUiAccentColor, false);
		if(g_Config.m_XcUiAccentColor != OldAccentColor)
			g_Config.m_XcUiAccent = ACCENT_CUSTOM;
		ConfigSlider(Tr("Background tint"), "xc_ui_tint", &g_Config.m_XcUiTint, 0, 100, "%d%%");
		if(g_Config.m_XcUiTint > 0)
			ConfigColorRow(Tr("Tint color"), &g_Config.m_XcUiTintColor, false);
		EndCard();
	}

	if(BeginCard("##font", Tr("Font"), Tr("Main font of the menu")))
	{
		const char *apFonts[] = {"Manrope", "Onest", "Unbounded"};
		ConfigSegmented("##font_family", "xc_ui_font", &g_Config.m_XcUiFont, apFonts, 3);
		EndCard();
	}

	if(BeginCard("##scale", Tr("Scale"), Tr("Size of the menu for your screen")))
	{
		const char *apScales[] = {Tr("Auto"), "1080p", "2K", "4K"};
		static const int s_aScales[] = {0, 100, 133, 200};
		ConfigSegmented("##scale_mode", "xc_ui_scale", &g_Config.m_XcUiScale, apScales, 4, s_aScales);
		// the size applies when the slider is let go: resizing the menu under the mouse made it jump
		static int s_DragSize = -1;
		int Size = s_DragSize >= 0 ? s_DragSize : g_Config.m_XcUiSize;
		SliderInt(Tr("Size"), &Size, 70, 200, "%d%%");
		if(ImGui::IsItemActive())
			s_DragSize = Size;
		else
		{
			if(Size != g_Config.m_XcUiSize)
				SetConfigInt("xc_ui_size", Size);
			s_DragSize = -1;
		}
		EndCard();
	}

	if(BeginCard("##animations", Tr("Animations"), Tr("How smooth the menu moves")))
	{
		const char *apModes[] = {Tr("Off"), Tr("Fast"), Tr("Normal"), Tr("Smooth")};
		ConfigSegmented("##anim_mode", "xc_ui_animations", &g_Config.m_XcUiAnimations, apModes, 4);
		EndCard();
	}

	if(BeginCard("##cursor", Tr("Cursor"), Tr("The mouse cursor of the menus, the HUD editor and the wheels")))
	{
		const char *apCursors[] = {Tr("Standard"), Tr("Arrow"), Tr("Dot"), Tr("Triangle"), Tr("Picture")};
		ConfigSegmented("##cursor_style", "xc_cursor", &g_Config.m_XcCursor, apCursors, 5);
		if(g_Config.m_XcCursor != 0 && g_Config.m_XcCursor != 4)
		{
			ParamLabel(Tr("Color"));
			const char *apColors[] = {Tr("Accent"), Tr("Own"), Tr("Rainbow")};
			ConfigSegmented("##cursor_color_mode", "xc_cursor_color_mode", &g_Config.m_XcCursorColorMode, apColors, 3);
			if(g_Config.m_XcCursorColorMode == 1)
				ConfigColorRow(Tr("Own color"), &g_Config.m_XcCursorColor, false);
			ToggleRow(Tr("Contrast outline"), "xc_cursor_outline", &g_Config.m_XcCursorOutline);
			ToggleRow(Tr("Glow"), "xc_cursor_glow", &g_Config.m_XcCursorGlow);
		}
		if(g_Config.m_XcCursor != 0)
			ConfigSlider(Tr("Size"), "xc_cursor_size", &g_Config.m_XcCursorSize, 50, 200, "%d%%");
		if(g_Config.m_XcCursor == 4)
		{
			ConfigText(Tr("Picture name"), "xc_cursor_file", g_Config.m_XcCursorFile, sizeof(g_Config.m_XcCursorFile));
			Description(Tr("A PNG in the folder xclient/cursors of the game settings, the top left corner points"));
		}
		EndCard();
	}

	if(BeginCard("##start_screen", Tr("Start screen"), Tr("A clock when the client starts, a click opens the home"), &g_Config.m_XcStartClock))
	{
		ToggleRow(Tr("24 hours"), "xc_start_clock_24h", &g_Config.m_XcStartClock24h);
		ToggleRow(Tr("Date"), "xc_start_clock_date", &g_Config.m_XcStartClockDate);
		EndCard();
	}
	if(BeginCard("##home_style", Tr("Home page"), g_Config.m_XcHomeStyle == 0 ? Tr("Only the tee, Play and a row of icons") : Tr("Music, friends, news and the stage")))
	{
		const char *apStyles[] = {Tr("Minimal"), Tr("Detailed")};
		ConfigSegmented("##home_style_seg", "xc_home_style", &g_Config.m_XcHomeStyle, apStyles, 2);
		EndCard();
	}

	if(BeginCard("##language", Tr("Game language"), Tr("Language of the menu and the game")))
	{
		const char *apLanguages[] = {"Русский", "English"};
		int Current = IsRussian() ? 0 : 1;
		if(Segmented("##language_mode", &Current, apLanguages, 2))
			SetConfigString("cl_languagefile", Current == 0 ? "languages/russian.txt" : "");
		EndCard();
	}

	RenderTopbarCard();
	RenderUpdateCard();

	if(BeginCard("##classic_editor", Tr("Editor"), nullptr))
	{
		bool Classic = !g_Config.m_XcEditorUi;
		RowLabel(Tr("Classic editor"), S(38.0f));
		if(Toggle("##classic_editor_enabled", &Classic))
		{
			SetConfigInt("xc_editor_ui", Classic ? 0 : 1);
			if(Classic)
			{
				SetConfigInt("xc_editor_style", 0);
				SetConfigInt("xc_editor_layout", 0);
			}
		}
		if(Classic)
			ConfigSlider(Tr("Editor interface size"), "xc_editor_classic_scale", &g_Config.m_XcEditorClassicScale, 70, 125, "%d%%");
		else
			ConfigSlider(Tr("Editor interface size"), "xc_editor_scale", &g_Config.m_XcEditorScale, 70, 200, "%d%%");
		ToggleRow(Tr("Color tune zones in the editor"), "xc_editor_tune_colors", &g_Config.m_XcEditorTuneColors);
		EndCard();
	}

	if(BeginCard("##classic", Tr("Classic menu"), Tr("The old DDNet menu, for settings that are not here yet")))
	{
		if(Button(Tr("Open"), false, -1.0f))
			m_WantClassic = true;
		ToggleRow(Tr("Use the new menu"), "xc_new_menu", &g_Config.m_XcNewMenu);
		EndCard();
	}

	EndCardGrid();
	if(m_WantClassic)
	{
		m_WantClassic = false;
		OpenClassicMenu();
	}
}

void CXcMenu::RenderSettingsPlayer()
{
	const STheme &t = Theme();
	const bool Dummy = m_PlayerTarget == 1;
	BeginCardGrid("##player", 2);
	if(BeginCard("##profile", Tr("Tee"), Tr("Name, clan, skin and colors of you or your dummy")))
	{
		const char *apWho[] = {Tr("Me"), Tr("Dummy")};
		Segmented("##who", &m_PlayerTarget, apWho, 2);
		// a big living preview of the tee that is edited
		const float PreviewHeight = S(150.0f);
		const ImVec2 Pos = ImGui::GetCursorScreenPos();
		const float Width = AvailWidth();
		ImDrawList *pDraw = ImGui::GetWindowDrawList();
		pDraw->AddRectFilled(Pos, ImVec2(Pos.x + Width, Pos.y + PreviewHeight), Col(t.m_Track), S(10.0f));
		AddTeePreview(pDraw, ImVec2(Pos.x + Width * 0.5f - PreviewHeight * 0.5f, Pos.y), ImVec2(Pos.x + Width * 0.5f + PreviewHeight * 0.5f, Pos.y + PreviewHeight), false, m_PlayerTarget);
		ImGui::Dummy(ImVec2(Width, PreviewHeight));
		if(Dummy)
		{
			ConfigText(Tr("Name"), "dummy_name", g_Config.m_ClDummyName, sizeof(g_Config.m_ClDummyName));
			ConfigText(Tr("Clan"), "dummy_clan", g_Config.m_ClDummyClan, sizeof(g_Config.m_ClDummyClan));
			ConfigText(Tr("Skin name"), "dummy_skin", g_Config.m_ClDummySkin, sizeof(g_Config.m_ClDummySkin));
			ToggleRow(Tr("Custom colors"), "dummy_use_custom_color", &g_Config.m_ClDummyUseCustomColor);
			if(g_Config.m_ClDummyUseCustomColor)
			{
				ConfigColorRow(Tr("Body"), &g_Config.m_ClDummyColorBody, false);
				ConfigColorRow(Tr("Feet"), &g_Config.m_ClDummyColorFeet, false);
			}
		}
		else
		{
			ConfigText(Tr("Name"), "player_name", g_Config.m_PlayerName, sizeof(g_Config.m_PlayerName));
			ConfigText(Tr("Clan"), "player_clan", g_Config.m_PlayerClan, sizeof(g_Config.m_PlayerClan));
			ConfigText(Tr("Skin name"), "player_skin", g_Config.m_ClPlayerSkin, sizeof(g_Config.m_ClPlayerSkin));
			ToggleRow(Tr("Custom colors"), "player_use_custom_color", &g_Config.m_ClPlayerUseCustomColor);
			if(g_Config.m_ClPlayerUseCustomColor)
			{
				ConfigColorRow(Tr("Body"), &g_Config.m_ClPlayerColorBody, false);
				ConfigColorRow(Tr("Feet"), &g_Config.m_ClPlayerColorFeet, false);
			}
		}
		EndCard();
	}

	if(BeginCard("##dummy", Tr("Dummy"), Tr("A second tee on the same server that you can switch to")))
	{
		const bool Online = Client()->State() == IClient::STATE_ONLINE;
		const bool Connected = Client()->DummyConnected();
		const bool Connecting = Client()->DummyConnecting() || Client()->DummyConnectingDelayed();
		Description(Connected ? Tr("The dummy is on the server") : (Connecting ? Tr("The dummy is connecting...") : (Online ? Tr("The dummy is not connected") : Tr("Join a server to spawn the dummy"))));
		ImGui::BeginDisabled(!Online || Connecting);
		if(Button(Connected ? Tr("Disconnect the dummy") : Tr("Connect the dummy"), !Connected, AvailWidth()))
		{
			if(Connected)
				Client()->DummyDisconnect(nullptr);
			else if(Client()->DummyAllowed())
				Client()->DummyConnect();
			else
				Toast(Tr("This server does not allow a dummy"), TOAST_ERROR);
		}
		ImGui::EndDisabled();
		ImGui::BeginDisabled(!Connected);
		if(Button(g_Config.m_ClDummy ? Tr("Play as yourself") : Tr("Play as the dummy"), false, AvailWidth()))
			SetConfigInt("cl_dummy", g_Config.m_ClDummy ? 0 : 1);
		ImGui::EndDisabled();
		if(Button(Tr("Copy my skin to the dummy"), false, AvailWidth()))
		{
			SetConfigString("dummy_skin", g_Config.m_ClPlayerSkin);
			SetConfigInt("dummy_use_custom_color", g_Config.m_ClPlayerUseCustomColor);
			SetConfigInt("dummy_color_body", (int)g_Config.m_ClPlayerColorBody);
			SetConfigInt("dummy_color_feet", (int)g_Config.m_ClPlayerColorFeet);
			Toast(Tr("The dummy wears your skin now"), TOAST_SUCCESS);
		}
		EndCard();
	}

	if(BeginCard("##skins", Tr("Skins"), Dummy ? Tr("Click a skin to put it on the dummy") : Tr("Click a skin to put it on")))
	{
		// search in the skin names, the list filters itself
		// the search is the DDNet filter itself (it is saved), cleared every time the page opens again
		static int s_LastFrame = -10;
		if(ImGui::GetFrameCount() - s_LastFrame > 1 && g_Config.m_ClSkinFilterString[0])
		{
			g_Config.m_ClSkinFilterString[0] = '\0';
			GameClient()->m_Skins.SkinList().ForceRefresh();
		}
		s_LastFrame = ImGui::GetFrameCount();
		if(InputText("##skin_filter", g_Config.m_ClSkinFilterString, sizeof(g_Config.m_ClSkinFilterString), Tr("Search skins")))
			GameClient()->m_Skins.SkinList().ForceRefresh();
		std::vector<CSkins::CSkinListEntry> &vSkins = GameClient()->m_Skins.SkinList().Skins();
		const char *pCurrent = Dummy ? g_Config.m_ClDummySkin : g_Config.m_ClPlayerSkin;
		const float Tile = S(72.0f);
		const float Gap = S(6.0f);
		const float Width = AvailWidth();
		const int Columns = std::max(1, (int)((Width + Gap) / (Tile + Gap)));
		const int Rows = ((int)vSkins.size() + Columns - 1) / Columns;
		const float ListHeight = std::min(Rows * (Tile + Gap), S(340.0f));
		BeginInnerScroll("##skin_grid", ImVec2(Width, std::max(ListHeight, Tile)));
		ImDrawList *pGridDraw = ImGui::GetWindowDrawList();
		const ImVec2 Start = ImGui::GetCursorScreenPos();
		for(int i = 0; i < (int)vSkins.size(); i++)
		{
			const ImVec2 Min(Start.x + (i % Columns) * (Tile + Gap), Start.y + (i / Columns) * (Tile + Gap));
			const ImVec2 Max(Min.x + Tile, Min.y + Tile);
			ImGui::SetCursorScreenPos(Min);
			ImGui::PushID(i);
			const bool Clicked = ImGui::InvisibleButton("##skin", ImVec2(Tile, Tile));
			const bool Hovered = ImGui::IsItemHovered();
			ImGui::PopID();
			// only the visible tiles load their skins and draw
			if(!ImGui::IsRectVisible(Min, Max))
				continue;
			CSkins::CSkinListEntry &Entry = vSkins[i];
			Entry.RequestLoad();
			const char *pName = Entry.SkinContainer()->Name();
			const bool Selected = str_comp(pName, pCurrent) == 0;
			pGridDraw->AddRectFilled(Min, Max, Col(Selected ? ImVec4(t.m_Accent.x, t.m_Accent.y, t.m_Accent.z, 0.22f) : t.m_Track, Hovered ? 1.3f : 1.0f), S(8.0f));
			if(Selected)
				pGridDraw->AddRect(Min, Max, Col(t.m_Accent), S(8.0f), 0, S(1.5f));
			AddTeePreview(pGridDraw, ImVec2(Min.x + Tile * 0.1f, Min.y + Tile * 0.02f), ImVec2(Max.x - Tile * 0.1f, Max.y - Tile * 0.18f), true, m_PlayerTarget, pName);
			char aShort[32];
			XcFitText(Fonts().m_pSmall, Fonts().m_pSmall->FontSize, pName, Tile - S(6.0f), aShort, sizeof(aShort));
			const ImVec2 TextSize = Fonts().m_pSmall->CalcTextSizeA(Fonts().m_pSmall->FontSize, FLT_MAX, 0.0f, aShort);
			pGridDraw->AddText(Fonts().m_pSmall, Fonts().m_pSmall->FontSize, ImVec2((Min.x + Max.x - TextSize.x) * 0.5f, Max.y - TextSize.y - S(3.0f)), Col(Selected ? t.m_Text : t.m_TextMuted), aShort);
			if(Hovered)
				ImGui::SetTooltip("%s", pName);
			if(Clicked)
			{
				PlayUiSound(SOUND_CLICK);
				SetConfigString(Dummy ? "dummy_skin" : "player_skin", pName);
			}
		}
		ImGui::SetCursorScreenPos(ImVec2(Start.x, Start.y + Rows * (Tile + Gap)));
		ImGui::Dummy(ImVec2(1.0f, 1.0f));
		EndInnerScroll();
		if(vSkins.empty())
			Description(Tr("No skins found"));
		EndCard();
	}
	EndCardGrid();
}

void CXcMenu::RenderSettingsControls()
{
	BeginCardGrid("##controls", 2);
	if(BeginCard("##binds", Tr("Key binds"), Tr("Click a key and press a new one, Esc cancels")))
	{
		Description(Tr("Hold modifiers for a shortcut. Delete clears the displayed key."));
		CBinds &Binds = GameClient()->m_Binds;
		for(int i = 0; i < (int)std::size(s_aBinds); i++)
		{
			char aKey[128];
			Binds.GetKey(s_aBinds[i].m_pCommand, aKey, sizeof(aKey));
			ImFont *pFont = Fonts().m_pSmall;
			RowLabel(Tr(s_aBinds[i].m_pLabel), std::max(S(90.0f), pFont->CalcTextSizeA(pFont->FontSize, FLT_MAX, 0.0f, aKey).x + S(18.0f)));
			ImGui::PushID(i);
			if(BindChip("##bind", aKey, m_BindWaiting == i))
			{
				CancelBind();
				m_BindWaiting = i;
			}
			if(m_BindWaiting == i && m_ConflictKey != KEY_UNKNOWN)
			{
				Binds.GetKeyBindName(m_ConflictKey, m_ConflictMask, aKey, sizeof(aKey));
				const char *pAction = Tr("Custom command");
				for(const auto &Entry : s_aBinds)
					if(m_ConflictCommand == Entry.m_pCommand)
						pAction = Tr(Entry.m_pLabel);
				char aMessage[384];
				str_format(aMessage, sizeof(aMessage), Tr("%s is already bound to %s."), aKey, pAction);
				Description(aMessage);
				if(Button(Tr("Replace"), true))
					ApplyBind(m_ConflictKey, m_ConflictMask);
				ImGui::SameLine();
				if(Button(Tr("Cancel")))
					CancelBind();
			}
			ImGui::PopID();
		}
		EndCard();
	}

	if(BeginCard("##mouse", Tr("Mouse"), Tr("Sensitivity in game and in menus")))
	{
		ConfigSlider(Tr("In game"), "inp_mousesens", &g_Config.m_InpMousesens, 1, 500);
		ConfigSlider(Tr("In menus"), "ui_mousesens", &g_Config.m_UiMousesens, 1, 500);
		ConfigSlider(Tr("Max mouse distance"), "cl_mouse_max_distance", &g_Config.m_ClMouseMaxDistance, 0, 5000);
		EndCard();
	}

	if(BeginCard("##camera", Tr("Camera"), Tr("Dynamic camera follows the mouse"), &g_Config.m_ClDyncam))
	{
		ConfigSlider(Tr("Max distance"), "cl_dyncam_max_distance", &g_Config.m_ClDyncamMaxDistance, 0, 2000);
		ConfigSlider(Tr("Follow factor"), "cl_dyncam_follow_factor", &g_Config.m_ClDyncamFollowFactor, 0, 200);
		ConfigSlider(Tr("Deadzone"), "cl_dyncam_deadzone", &g_Config.m_ClDyncamDeadzone, 1, 1300);
		EndCard();
	}

	if(BeginCard("##zoom", Tr("Camera zoom"), Tr("How far the camera sees and how smooth it moves")))
	{
		ConfigSlider(Tr("Default zoom"), "cl_default_zoom", &g_Config.m_ClDefaultZoom, 0, 20);
		ConfigSlider(Tr("Smooth zoom, ms"), "cl_smooth_zoom_time", &g_Config.m_ClSmoothZoomTime, 0, 5000);
		ConfigSlider(Tr("Camera smoothness"), "cl_dyncam_smoothness", &g_Config.m_ClDyncamSmoothness, 0, 100);
		ConfigSlider(Tr("Calm on fast mouse moves"), "cl_dyncam_stabilizing", &g_Config.m_ClDyncamStabilizing, 0, 100);
		EndCard();
	}

	if(BeginCard("##prediction", Tr("Prediction and ping"), Tr("How the game guesses ahead of the server, so it plays without delay. Only the picture: what goes to the server stays the same")))
	{
		ParamLabel(Tr("Preset"));
		const char *apPresets[] = {Tr("Responsive"), Tr("Balanced"), Tr("Stable"), Tr("Own")};
		int Preset = CXcPrediction::CurrentPreset();
		const bool Picked = Segmented("##pred_preset", &Preset, apPresets, 4);
		if(Picked)
		{
			if(Preset < CXcPrediction::PRESET_CUSTOM)
				CXcPrediction::ApplyPreset(Preset);
			else
				g_Config.m_XcPredPreset = CXcPrediction::PRESET_CUSTOM;
		}
		const CXcPrediction &Prediction = GameClient()->m_XcPrediction;
		char aStatus[160];
		if(Client()->State() == IClient::STATE_ONLINE)
			str_format(aStatus, sizeof(aStatus), Tr("Now: %d ms ahead, connection jitter %.1f ms, %.1f corrections a second"), Client()->GetPredictionTime(), Prediction.JitterMs(), Prediction.CorrectionsPerSecond());
		else
			str_copy(aStatus, Tr("Join a server to see how the prediction does"));
		Description(aStatus);
		// a change by hand makes the preset the own one
		const auto Key = []() { return g_Config.m_XcPredAutoMargin + g_Config.m_XcPredSmooth * 2 + g_Config.m_XcPredSmartFreeze * 4 + g_Config.m_ClAntiPing * 8 + g_Config.m_ClAntiPingPreInput * 16 + g_Config.m_XcPredGhost * 32 + (g_Config.m_XcPredAutoMargin ? 0 : g_Config.m_ClPredictionMargin * 128); };
		const int KeyBefore = Key();
		ToggleRow(Tr("Predict my movement"), "cl_predict", &g_Config.m_ClPredict);
		ToggleRow(Tr("Predict the dummy"), "cl_predict_dummy", &g_Config.m_ClPredictDummy);
		if(AdvancedOptions("##prediction_details", Picked && Preset == CXcPrediction::PRESET_CUSTOM))
		{
			ToggleRow(Tr("Margin by itself"), "xc_pred_auto_margin", &g_Config.m_XcPredAutoMargin);
			if(g_Config.m_XcPredAutoMargin)
			{
				str_format(aStatus, sizeof(aStatus), Tr("Margin %d ms: as much as the connection needs, changed slowly"), g_Config.m_ClPredictionMargin);
				Description(aStatus);
			}
			else
				ConfigSlider(Tr("Prediction margin"), "cl_prediction_margin", &g_Config.m_ClPredictionMargin, 1, 300, "%d ms");
			ToggleRow(Tr("Smooth corrections of your tee"), "xc_pred_smooth", &g_Config.m_XcPredSmooth);
			ToggleRow(Tr("Calm freeze: no jumps entering and leaving it"), "xc_pred_smart_freeze", &g_Config.m_XcPredSmartFreeze);
			ToggleRow(Tr("Predict other players"), "cl_antiping", &g_Config.m_ClAntiPing);
			if(g_Config.m_ClAntiPing)
			{
				ToggleRow(Tr("By their real inputs from the server"), "cl_antiping_preinput", &g_Config.m_ClAntiPingPreInput);
				ToggleRow(Tr("Smooth other players"), "cl_antiping_smooth", &g_Config.m_ClAntiPingSmooth);
				ToggleRow(Tr("Grenades"), "cl_antiping_grenade", &g_Config.m_ClAntiPingGrenade);
				ToggleRow(Tr("Bullets and lasers"), "cl_antiping_weapons", &g_Config.m_ClAntiPingWeapons);
			}
			ParamLabel(Tr("Where the server has the tees"));
			const char *apGhost[] = {Tr("Off"), Tr("Others"), Tr("Everyone")};
			ConfigSegmented("##pred_ghost", "xc_pred_ghost", &g_Config.m_XcPredGhost, apGhost, 3);
			EndReveal();
		}
		if(Key() != KeyBefore)
			g_Config.m_XcPredPreset = CXcPrediction::PRESET_CUSTOM;
		ToggleRow(Tr("Prediction in the latency plate of the HUD"), "xc_hud_latency_pred", &g_Config.m_XcHudLatencyPred);
		EndCard();
	}
	if(BeginCard("##fast_input", Tr("Exora input"), Tr("Your tee on the screen answers your keys sooner and without jerks. Only the picture: what goes to the server stays the same"), &g_Config.m_XcFastInput))
	{
		ToggleRow(Tr("Automatic amount"), "xc_fast_input_auto", &g_Config.m_XcFastInputAuto);
		if(g_Config.m_XcFastInputAuto)
		{
			char aBuf[64];
			str_format(aBuf, sizeof(aBuf), Tr("Now: %d ms sooner"), GameClient()->m_XcFastInput.AutoMs());
			Description(aBuf);
		}
		else
			ConfigSlider(Tr("How much sooner"), "xc_fast_input_amount", &g_Config.m_XcFastInputAmount, 1, 100, "%d ms");
		ConfigSlider(Tr("Smooth corrections"), "xc_fast_input_smooth", &g_Config.m_XcFastInputSmooth, 0, 100, "%d%%");
		ToggleRow(Tr("Other players too"), "xc_fast_input_others", &g_Config.m_XcFastInputOthers);
		if(g_Config.m_XcFastInputOthers)
			Description(CXcFastInput::Others() ? Tr("This server sends the inputs of other players ahead: they are shown one tick sooner by their real keys") : Tr("Works only on servers that send the inputs of other players ahead, here they stay as they are"));
		Description(Tr("Up to one game tick (20 ms) only hides the wait for the next tick. More shows your tee ahead of the server and can wobble. Beyond 40 ms the tee glides on with its speed and stops at walls"));
		EndCard();
	}
	EndCardGrid();
}

void CXcMenu::CancelBind()
{
	m_BindWaiting = -1;
	m_BindModifierKey = KEY_UNKNOWN;
	m_ConflictKey = KEY_UNKNOWN;
	m_ConflictMask = KeyModifier::NONE;
	m_ConflictCommand.clear();
}

void CXcMenu::ApplyBind(int Key, int Mask)
{
	CBinds &Binds = GameClient()->m_Binds;
	const char *pCommand = s_aBinds[m_BindWaiting].m_pCommand;
	if(Key != KEY_UNKNOWN)
	{
		const char *pExisting = Binds.Get(Key, Mask);
		if(str_comp(pExisting, pCommand) == 0)
		{
			CancelBind();
			return;
		}
		// Never overwrite a binding that changed while the prompt was open.
		if(pExisting[0] && (m_ConflictKey != Key || m_ConflictMask != Mask || m_ConflictCommand != pExisting))
		{
			m_ConflictKey = Key;
			m_ConflictMask = Mask;
			m_ConflictCommand = pExisting;
			return;
		}
	}
	const CBindSlot Old = Binds.FindBind(pCommand);
	if(Old != EMPTY_BIND_SLOT)
		Binds.Bind(Old.m_Key, "", false, Old.m_ModifierMask);
	if(Key != KEY_UNKNOWN)
		Binds.Bind(Key, pCommand, false, Mask);
	CancelBind();
}

void CXcMenu::OnBindInput(const IInput::CEvent &Event)
{
	if(Event.m_Flags & (IInput::FLAG_TEXT | IInput::FLAG_REPEAT))
		return;
	const int Key = Event.m_Key;
	const bool Press = Event.m_Flags & IInput::FLAG_PRESS;
	if(Press && Key == KEY_ESCAPE)
	{
		CancelBind();
		return;
	}
	if(m_ConflictKey != KEY_UNKNOWN)
	{
		// Only the explicit Replace button may displace another command.
		if(Key >= KEY_MOUSE_1 && Key <= KEY_MOUSE_WHEEL_RIGHT)
			m_Backend.OnInput(Event);
		return;
	}
	if(Key <= KEY_FIRST || Key >= KEY_LAST)
		return;
	const int Modifier = CBinds::GetModifierMaskOfKey(Key);
	// A modifier alone binds on release. A non-modifier pressed first captures the chord.
	if(Press && Modifier)
	{
		m_BindModifierKey = Key;
		return;
	}
	if(!Press && (!(Event.m_Flags & IInput::FLAG_RELEASE) || Key != m_BindModifierKey))
		return;
	const int Mask = CBinds::GetModifierMask(Input()) & ~Modifier;
	if(Key == KEY_DELETE && Mask == KeyModifier::NONE)
		ApplyBind(KEY_UNKNOWN, KeyModifier::NONE);
	else
		ApplyBind(Key, Mask);
}

void CXcMenu::RenderSettingsSound()
{
	BeginCardGrid("##sound", 2);
	const int PreviousSound = g_Config.m_SndEnable;
	const bool ShowVolume = BeginCard("##volume", Tr("Sound"), Tr("Sound and volume"), &g_Config.m_SndEnable);
	if(PreviousSound != g_Config.m_SndEnable)
		GameClient()->m_Menus.UpdateMusicState();
	if(ShowVolume)
	{
		if(g_Config.m_SndEnable && !Sound()->IsSoundEnabled())
		{
			Description(Tr("Restart the client to enable sound"));
			if(Button(Tr("Restart now"), true, -1.0f))
				Client()->Restart();
		}
		ConfigSlider(Tr("Master volume"), "snd_volume", &g_Config.m_SndVolume, 0, 100, "%d%%");
		ConfigSlider(Tr("Game"), "snd_game_volume", &g_Config.m_SndGameVolume, 0, 100, "%d%%");
		ConfigSlider(Tr("Chat"), "snd_chat_volume", &g_Config.m_SndChatVolume, 0, 100, "%d%%");
		ConfigSlider(Tr("Ambient"), "snd_ambient_volume", &g_Config.m_SndMapVolume, 0, 100, "%d%%");
		ToggleRow(Tr("Mute when not active"), "snd_nonactive_mute", &g_Config.m_SndNonactiveMute);
		ToggleRow(Tr("Menu music"), "snd_enable_music", &g_Config.m_SndMusic);
		if(BeginReveal("##music_volume", g_Config.m_SndMusic != 0))
		{
			ConfigSlider(Tr("Music volume"), "snd_background_music_volume", &g_Config.m_SndBackgroundMusicVolume, 0, 100, "%d%%");
			EndReveal();
		}
		EndCard();
	}
	if(BeginCard("##chat_sounds", Tr("Game and chat"), Tr("Choose which sounds to play")))
	{
		ToggleRow(Tr("Game sounds"), "snd_game", &g_Config.m_SndGame);
		ToggleRow(Tr("Gun sound"), "snd_gun", &g_Config.m_SndGun);
		ToggleRow(Tr("Chat messages"), "snd_chat", &g_Config.m_SndChat);
		ToggleRow(Tr("Team chat messages"), "snd_team_chat", &g_Config.m_SndTeamChat);
		ToggleRow(Tr("Server messages"), "snd_servermessage", &g_Config.m_SndServerMessage);
		ToggleRow(Tr("When your name is mentioned"), "snd_highlight", &g_Config.m_SndHighlight);
		EndCard();
	}
	if(BeginCard("##ui_sounds", Tr("Interface sounds"), Tr("Clicks, switches and notifications"), &g_Config.m_XcUiSounds))
	{
		ConfigSlider(Tr("Volume"), "xc_ui_sound_volume", &g_Config.m_XcUiSoundVolume, 0, 100, "%d%%");
		ParamLabel(Tr("Sound set"));
		const char *apPacks[] = {"Exora", "Flower"};
		if(ConfigSegmented("##ui_sound_pack", "xc_ui_sound_pack", &g_Config.m_XcUiSoundPack, apPacks, 2))
			PlayUiSound(SOUND_TOGGLE_ON);
		ToggleRow(Tr("Tick when a slider moves"), "xc_ui_sound_ticks", &g_Config.m_XcUiSoundTicks);
		EndCard();
	}
	RenderEventSoundsCard();
	EndCardGrid();
}

void CXcMenu::RenderSettingsChat()
{
	BeginCardGrid("##chat", 2);
	if(BeginCard("##chat_look", Tr("Chat"), Tr("How the chat looks"), &g_Config.m_ClShowChat))
	{
		ConfigSlider(Tr("Font size"), "cl_chat_size", &g_Config.m_ClChatFontSize, 10, 100);
		ConfigSlider(Tr("Width"), "cl_chat_width", &g_Config.m_ClChatWidth, 140, 400);
		ToggleRow(Tr("Old chat style"), "cl_chat_old", &g_Config.m_ClChatOld);
		ToggleRow(Tr("Only friends"), "cl_show_chat_friends", &g_Config.m_ClShowChatFriends);
		ToggleRow(Tr("Team colors"), "cl_chat_teamcolors", &g_Config.m_ClChatTeamColors);
		ToggleRow(Tr("System messages"), "cl_show_chat_system", &g_Config.m_ClShowChatSystem);
		ToggleRow(Tr("New messages slide in"), "xc_chat_anim", &g_Config.m_XcChatAnim);
		ToggleRow(Tr("Server greeting box on join"), "xc_motd", &g_Config.m_XcMotd);
		EndCard();
	}

	if(BeginCard("##chat_new", Tr("New chat"), Tr("Five looks, avatars, time, groups and an own input line. Needs the new HUD"), &g_Config.m_XcChatNew))
	{
		ParamLabel(Tr("Look"));
		const char *apLooks[] = {Tr("Minimal"), Tr("Plates"), Tr("Glass"), Tr("Bubbles"), Tr("Panel")};
		ConfigSegmented("##chat_look_new", "xc_chat_look", &g_Config.m_XcChatLook, apLooks, 5);
		static const char *const s_apLookHints[] = {
			"Text and channel markers without message panels",
			"Every message on its own plate",
			"Frosted glass: the game blurred behind the messages",
			"Messenger bubbles, your messages on the right",
			"One panel for the whole chat",
		};
		Description(Tr(s_apLookHints[std::clamp(g_Config.m_XcChatLook, 0, 4)]));
		if(g_Config.m_XcChatLook == 2 && !Graphics()->XcRenderAvailable())
			Description(Tr("Without OpenGL 3.3 the glass is not blurred"));
		ConfigSlider(Tr("Text size"), "xc_chat_scale", &g_Config.m_XcChatScale, 60, 200, "%d%%");
		ConfigSlider(Tr("Width"), "xc_chat_width", &g_Config.m_XcChatWidth, 250, 1000, "%d px");
		ConfigSlider(Tr("Height above the bottom"), "xc_chat_y", &g_Config.m_XcChatY, 0, 500, "%d px");
		if(g_Config.m_XcChatLook != 0)
			ConfigSlider(Tr("Plate opacity"), "xc_chat_opacity", &g_Config.m_XcChatOpacity, 0, 100, "%d%%");
		ParamLabel(Tr("Colors"));
		const char *apNames[] = {Tr("Client style"), Tr("Accent names"), Tr("Skin names"), Tr("Game colors")};
		ConfigSegmented("##chat_name_color", "xc_chat_name_color", &g_Config.m_XcChatNameColor, apNames, 4);
		ToggleRow(Tr("Avatars (the tee of the player)"), "xc_chat_avatars", &g_Config.m_XcChatAvatars);
		ToggleRow(Tr("Time of messages"), "xc_chat_time", &g_Config.m_XcChatTime);
		ToggleRow(Tr("Group messages of one player"), "xc_chat_group", &g_Config.m_XcChatGroup);
		if(g_Config.m_XcChatLook == 0)
			ToggleRow(Tr("Text shadow"), "xc_chat_shadow", &g_Config.m_XcChatShadow);
		ToggleRow(Tr("Animation of new messages"), "xc_chat_anim", &g_Config.m_XcChatAnim);
		if(g_Config.m_XcChatAnim)
		{
			const char *apAnims[] = {Tr("Slide in"), Tr("Fade in")};
			ConfigSegmented("##chat_anim_style", "xc_chat_anim_style", &g_Config.m_XcChatAnimStyle, apAnims, 2);
		}
		ConfigSlider(Tr("Messages stay"), "xc_chat_lifetime", &g_Config.m_XcChatLifetime, 3, 60, "%d s");
		ConfigSlider(Tr("Messages on screen"), "xc_chat_lines", &g_Config.m_XcChatLines, 1, 30);
		ConfigSlider(Tr("Messages while typing"), "xc_chat_history", &g_Config.m_XcChatHistory, 5, 64);
		if(!g_Config.m_XcHud)
			Description(Tr("Turn on the new HUD in Settings > HUD"));
		EndCard();
	}
	if(!g_Config.m_XcChatNew && BeginCard("##chat_style", Tr("Chat in the HUD style"), Tr("Plates in the theme colors, marks for mentions, team chat and whispers, a framed input"), &g_Config.m_XcChatStyle))
	{
		ConfigSlider(Tr("Plate opacity"), "xc_chat_opacity", &g_Config.m_XcChatOpacity, 0, 100, "%d%%");
		Description(Tr("Accent: you were mentioned. Mint: team chat. Pink: whisper. Gray: server"));
		EndCard();
	}
	EndCardGrid();
}

void CXcMenu::RenderPrivacyCards()
{
	if(BeginCard("##streamer", Tr("Streamer mode"), Tr("Hide names on name plates, in the scoreboard, the chat and the HUD. Only on your screen")))
	{
		ParamLabel(Tr("Hide names"));
		const char *apModes[] = {Tr("Off"), Tr("Mine"), Tr("Mine and friends"), Tr("Everyone")};
		ConfigSegmented("##streamer_names", "xc_streamer_names", &g_Config.m_XcStreamerNames, apModes, 4);
		if(g_Config.m_XcStreamerNames)
			ConfigText(Tr("Instead of my name"), "xc_streamer_replacement", g_Config.m_XcStreamerReplacement, sizeof(g_Config.m_XcStreamerReplacement));
		ToggleRow(Tr("Hide passwords from /save"), "cl_streamer_mode", &g_Config.m_ClStreamerMode);
		Description(Tr("Others are shown as \"Player\" and their number"));
		EndCard();
	}
	if(BeginCard("##discord", Tr("Discord status"), Tr("Server, map with its picture and play time in your Discord profile. Discord must be running on this computer"), &g_Config.m_XcDiscord))
	{
		ToggleRow(Tr("Server name"), "xc_discord_server", &g_Config.m_XcDiscordServer);
		ToggleRow(Tr("Map"), "xc_discord_map", &g_Config.m_XcDiscordMap);
		ToggleRow(Tr("Map picture from ddnet.org"), "xc_discord_map_image", &g_Config.m_XcDiscordMapImage);
		ToggleRow(Tr("Player count"), "xc_discord_players", &g_Config.m_XcDiscordPlayers);
		ToggleRow(Tr("Play time"), "xc_discord_time", &g_Config.m_XcDiscordTime);
		ToggleRow(Tr("Button to the client Discord"), "xc_discord_button", &g_Config.m_XcDiscordButton);
		ConfigText(Tr("Application id"), "xc_discord_app_id", g_Config.m_XcDiscordAppId, sizeof(g_Config.m_XcDiscordAppId));
		if(g_Config.m_XcDiscord)
			Description(GameClient()->m_XcDiscordRpc.Connected() ? Tr("Connected to Discord") : Tr("Discord is not found: start it and wait a few seconds"));
		EndCard();
	}

}

// A resolution that is not the monitor's own in real fullscreen: the monitor stretches the picture and it gets
// blurry. The same look stays sharp with the monitor's resolution and the game stretched inside (xc_aspect_ratio)
void CXcMenu::RenderSharpStretchHint()
{
	const ivec2 Desktop = Graphics()->XcDesktopSize();
	if(g_Config.m_GfxFullscreen != 1 || Desktop.x <= 0 || Desktop.y <= 0)
		return;
	const float DesktopAspect = Desktop.x / (float)Desktop.y;
	const float ModeAspect = g_Config.m_GfxScreenWidth / (float)std::max(g_Config.m_GfxScreenHeight, 1);
	if(std::abs(DesktopAspect - ModeAspect) < 0.03f && g_Config.m_GfxScreenWidth >= Desktop.x)
		return;
	Description(Tr("The resolution is not the monitor's own: the monitor stretches the picture and it gets blurry. The same picture stays sharp with the monitor's resolution and the game stretched inside."));
	if(Button(Tr("Make it sharp"), true, AvailWidth()))
	{
		g_Config.m_XcAspectRatio = (int)std::round(ModeAspect * 100.0f);
		g_Config.m_GfxScreenWidth = Desktop.x;
		g_Config.m_GfxScreenHeight = Desktop.y;
		Graphics()->ResizeToScreen();
		Toast(Tr("Monitor resolution, the game stretched inside"));
	}
}

void CXcMenu::RenderSettingsGraphics()
{
	const STheme &t = Theme();
	char aBuf[128];
	// the screen modes are asked once and again when the window moves to another screen
	static CVideoMode s_aModes[256];
	static int s_NumModes = -1;
	static int s_ModesScreen = -1;
	static bool s_ListenerAdded = false;
	static bool s_ModesReload = false;
	if(!s_ListenerAdded)
	{
		s_ListenerAdded = true;
		Graphics()->AddWindowPropChangeListener([]() { s_ModesReload = true; });
	}
	static int s_ModesAll = -1;
	if(s_NumModes < 0 || s_ModesReload || s_ModesScreen != g_Config.m_GfxScreen || s_ModesAll != g_Config.m_GfxDisplayAllVideoModes)
	{
		s_ModesAll = g_Config.m_GfxDisplayAllVideoModes;
		s_NumModes = Graphics()->GetVideoModes(s_aModes, (int)std::size(s_aModes), g_Config.m_GfxScreen);
		s_ModesScreen = g_Config.m_GfxScreen;
		s_ModesReload = false;
	}
	static bool s_FsaaNeedsRestart = false;
	static char s_aStartBackend[64] = "";
	static char s_aStartGpu[64] = "";
	if(!s_aStartBackend[0])
	{
		str_format(s_aStartBackend, sizeof(s_aStartBackend), "%s %d.%d.%d", g_Config.m_GfxBackend, g_Config.m_GfxGLMajor, g_Config.m_GfxGLMinor, g_Config.m_GfxGLPatch);
		str_copy(s_aStartGpu, g_Config.m_GfxGpuName);
	}

	BeginCardGrid("##graphics", 2);

	// ---- resolution
	if(BeginCard("##resolution", Tr("Resolution"), Tr("The size of the picture and the refresh rate of the monitor")))
	{
		const int Gcd = std::gcd(std::max(g_Config.m_GfxScreenWidth, 1), std::max(g_Config.m_GfxScreenHeight, 1));
		str_format(aBuf, sizeof(aBuf), "%s: %d×%d · %d %s · %d:%d", Tr("Now"),
			(int)(g_Config.m_GfxScreenWidth * Graphics()->ScreenHiDPIScale()), (int)(g_Config.m_GfxScreenHeight * Graphics()->ScreenHiDPIScale()),
			g_Config.m_GfxScreenRefreshRate, Tr("Hz"), g_Config.m_GfxScreenWidth / Gcd, g_Config.m_GfxScreenHeight / Gcd);
		ImGui::PushFont(Fonts().m_pLabel);
		ImGui::TextColored(t.m_Text, "%s", aBuf);
		ImGui::PopFont();
		ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
		BeginInnerScroll("##modes", ImVec2(AvailWidth(), S(220.0f)));
		const ImGuiID ModesScrollId = ImGui::GetID("##inner_scroll");
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, S(2.0f)));
		// the biggest first, whatever order the system reports
		std::vector<int> vOrder(std::max(s_NumModes, 0));
		for(int i = 0; i < (int)vOrder.size(); i++)
			vOrder[i] = i;
		std::stable_sort(vOrder.begin(), vOrder.end(), [](int a, int b) {
			const int AreaA = s_aModes[a].m_WindowWidth * s_aModes[a].m_WindowHeight, AreaB = s_aModes[b].m_WindowWidth * s_aModes[b].m_WindowHeight;
			return AreaA != AreaB ? AreaA > AreaB : s_aModes[a].m_RefreshRate > s_aModes[b].m_RefreshRate;
		});
		static bool s_ScrolledToCurrent = false;
		ImDrawList *pDraw = ImGui::GetWindowDrawList();
		const float RowWidth = ImGui::GetContentRegionAvail().x;
		const float RowHeight = S(30.0f);
		for(int i : vOrder)
		{
			const CVideoMode &Mode = s_aModes[i];
			const bool Selected = Mode.m_WindowWidth == g_Config.m_GfxScreenWidth && Mode.m_WindowHeight == g_Config.m_GfxScreenHeight && Mode.m_RefreshRate == g_Config.m_GfxScreenRefreshRate;
			ImGui::PushID(i);
			const ImVec2 Min = ImGui::GetCursorScreenPos();
			if(ImGui::InvisibleButton("##mode", ImVec2(RowWidth, RowHeight)) && !Selected)
			{
				g_Config.m_GfxScreenWidth = Mode.m_WindowWidth;
				g_Config.m_GfxScreenHeight = Mode.m_WindowHeight;
				g_Config.m_GfxScreenRefreshRate = Mode.m_RefreshRate;
				Graphics()->ResizeToScreen();
			}
			const bool Hovered = ImGui::IsItemHovered();
			if(Selected && !s_ScrolledToCurrent)
			{
				// open on the mode in use
				m_InnerScrollTargets[ModesScrollId] = Min.y - ImGui::GetWindowPos().y + ImGui::GetScrollY() - ImGui::GetWindowHeight() * 0.4f;
				s_ScrolledToCurrent = true;
			}
			if(Selected)
				pDraw->AddRectFilled(Min, ImVec2(Min.x + RowWidth, Min.y + RowHeight), Col(t.m_Accent, 0.22f), S(7.0f));
			else if(Hovered)
				pDraw->AddRectFilled(Min, ImVec2(Min.x + RowWidth, Min.y + RowHeight), Col(t.m_Track, 0.6f), S(7.0f));
			const int ModeGcd = std::gcd(std::max(Mode.m_WindowWidth, 1), std::max(Mode.m_WindowHeight, 1));
			char aSize[32], aRest[48];
			str_format(aSize, sizeof(aSize), "%d×%d", Mode.m_CanvasWidth, Mode.m_CanvasHeight);
			str_format(aRest, sizeof(aRest), "%d %s · %d:%d", Mode.m_RefreshRate, Tr("Hz"), Mode.m_WindowWidth / ModeGcd, Mode.m_WindowHeight / ModeGcd);
			ImFont *pLabel = Fonts().m_pLabel;
			ImFont *pSmall = Fonts().m_pSmall;
			pDraw->AddText(pLabel, pLabel->FontSize, ImVec2(Min.x + S(10.0f), Min.y + (RowHeight - pLabel->FontSize) * 0.5f), Col(Selected ? t.m_Text : t.m_TextSecondary), aSize);
			const float RestWidth = pSmall->CalcTextSizeA(pSmall->FontSize, FLT_MAX, 0.0f, aRest).x;
			pDraw->AddText(pSmall, pSmall->FontSize, ImVec2(Min.x + RowWidth - RestWidth - S(10.0f), Min.y + (RowHeight - pSmall->FontSize) * 0.5f), Col(t.m_TextMuted), aRest);
			ImGui::PopID();
		}
		if(s_NumModes == 0)
			Description(Tr("The system did not report any screen modes"));
		ImGui::PopStyleVar();
		EndInnerScroll();
		ToggleRow(Tr("Show all modes (also unusual ones)"), "gfx_display_all_video_modes", &g_Config.m_GfxDisplayAllVideoModes);
		EndCard();
	}

	// ---- window
	if(BeginCard("##screen", Tr("Window"), Tr("Window mode, monitor and frame rate")))
	{
		ParamLabel(Tr("Window mode"));
		const char *apModes[] = {Tr("Window"), Tr("Borderless window"), Tr("Fullscreen window"), Tr("Desktop fullscreen"), Tr("Fullscreen")};
		int Mode = g_Config.m_GfxFullscreen ? (g_Config.m_GfxFullscreen == 1 ? 4 : (g_Config.m_GfxFullscreen == 2 ? 3 : 2)) : (g_Config.m_GfxBorderless ? 1 : 0);
		if(ChoiceChips("##window_mode", &Mode, apModes, 5))
		{
			static const int s_aFullscreen[] = {0, 0, 3, 2, 1};
			Graphics()->SetWindowParams(s_aFullscreen[Mode], Mode == 1);
		}
		Description(Tr("«Desktop fullscreen» switches windows fastest; «Fullscreen» may give a bit more FPS"));
		if(Graphics()->GetNumScreens() > 1)
		{
			ParamLabel(Tr("Monitor"));
			const int NumScreens = std::min(Graphics()->GetNumScreens(), 8);
			static char s_aaScreenNames[8][96];
			const char *apScreens[8];
			for(int i = 0; i < NumScreens; i++)
			{
				str_format(s_aaScreenNames[i], sizeof(s_aaScreenNames[i]), "%d: %s", i + 1, Graphics()->GetScreenName(i));
				apScreens[i] = s_aaScreenNames[i];
			}
			int Screen = g_Config.m_GfxScreen;
			if(ChoiceChips("##monitor", &Screen, apScreens, NumScreens) && Screen != g_Config.m_GfxScreen)
				Graphics()->SwitchWindowScreen(Screen, true);
		}
		bool Vsync = g_Config.m_GfxVsync != 0;
		RowLabel(Tr("V-Sync (smooth, but adds delay)"), S(38.0f));
		if(Toggle("##vsync", &Vsync))
			Graphics()->SetVSync(Vsync);
		ConfigSlider(Tr("FPS limit"), "gfx_refresh_rate", &g_Config.m_GfxRefreshRate, 0, 1000, g_Config.m_GfxRefreshRate == 0 ? Tr("unlimited") : "%d");
		ConfigSlider(Tr("FPS when the game is in the background"), "cl_refresh_rate_inactive", &g_Config.m_ClRefreshRateInactive, 0, 500, g_Config.m_ClRefreshRateInactive == 0 ? Tr("unlimited") : "%d");
		ToggleRow(Tr("Show FPS"), "cl_showfps", &g_Config.m_ClShowfps);
		EndCard();
	}

	// ---- aspect ratio
	if(BeginCard("##aspect", Tr("Aspect ratio"), Tr("Draw the game in another aspect ratio and stretch it over the whole screen, like 4:3 stretched in CS")))
	{
		static const int s_aRatios[] = {0, 133, 125, 160, 178, 233};
		const char *apRatios[] = {Tr("Like the screen"), "4:3", "5:4", "16:10", "16:9", "21:9"};
		int Current = -1;
		for(int i = 0; i < (int)std::size(s_aRatios); i++)
			if(g_Config.m_XcAspectRatio == s_aRatios[i])
				Current = i;
		const int Before = Current;
		ChoiceChips("##ratio", &Current, apRatios, (int)std::size(s_aRatios));
		if(Current != Before && Current >= 0)
			g_Config.m_XcAspectRatio = s_aRatios[Current];
		int Custom = g_Config.m_XcAspectRatio == 0 ? (int)std::round(Graphics()->ScreenAspect() * 100.0f) : g_Config.m_XcAspectRatio;
		char aFormat[32];
		str_format(aFormat, sizeof(aFormat), "%.2f : 1", Custom / 100.0f);
		if(SliderInt(Tr("Own ratio"), &Custom, 100, 300, aFormat))
			g_Config.m_XcAspectRatio = Custom;
		const float Screen = Graphics()->ScreenAspect();
		const float Game = g_Config.m_XcAspectRatio > 0 ? g_Config.m_XcAspectRatio / 100.0f : Screen;
		if(std::abs(Game - Screen) < 0.02f)
			Description(Tr("The game looks as usual"));
		else if(Game < Screen)
			Description(Tr("Narrower than the screen: everything looks wider and bigger, you see less to the sides"));
		else
			Description(Tr("Wider than the screen: everything looks thinner, you see more to the sides (up to the limit of the game)"));
		Description(Tr("Only the game is stretched: the HUD, the chat and the menus stay sharp. The editor always shows the map as it is."));
		RenderSharpStretchHint();
		EndCard();
	}

	// ---- picture quality and the renderer
	if(BeginCard("##quality", Tr("Picture"), Tr("Smoothing, details and the renderer")))
	{
		ParamLabel(Tr("Smooth edges (FSAA)"));
		static const int s_aFsaa[] = {0, 2, 4, 8, 16};
		const char *apFsaa[] = {Tr("Off"), "2×", "4×", "8×", "16×"};
		int Fsaa = 0;
		for(int i = 0; i < (int)std::size(s_aFsaa); i++)
			if(g_Config.m_GfxFsaaSamples == s_aFsaa[i])
				Fsaa = i;
		if(ChoiceChips("##fsaa", &Fsaa, apFsaa, (int)std::size(s_aFsaa)))
		{
			uint32_t Backend = 0;
			if(Graphics()->SetMultiSampling(s_aFsaa[Fsaa], Backend))
				g_Config.m_GfxFsaaSamples = (int)Backend; // applied right away (the card may give less than asked)
			else
			{
				g_Config.m_GfxFsaaSamples = s_aFsaa[Fsaa];
				s_FsaaNeedsRestart = true;
			}
		}
		ToggleRow(Tr("High detail (map decorations)"), "gfx_high_detail", &g_Config.m_GfxHighDetail);

		// the renderers this computer has
		struct SRenderer
		{
			char m_aLabel[64];
			const char *m_pName;
			int m_Major, m_Minor, m_Patch;
		};
		static std::vector<SRenderer> s_vRenderers;
		if(s_vRenderers.empty())
		{
			for(int Type = 0; Type < BACKEND_TYPE_COUNT; Type++)
			{
				if(EBackendType(Type) == BACKEND_TYPE_AUTO)
					continue;
				for(int Age = 0; Age < GRAPHICS_DRIVER_AGE_TYPE_COUNT; Age++)
				{
					SRenderer Renderer;
					if(!Graphics()->GetDriverVersion(EGraphicsDriverAgeType(Age), Renderer.m_Major, Renderer.m_Minor, Renderer.m_Patch, Renderer.m_pName, EBackendType(Type)))
						continue;
					if(EBackendType(Type) == BACKEND_TYPE_OPENGL && EGraphicsDriverAgeType(Age) != GRAPHICS_DRIVER_AGE_TYPE_LEGACY && g_Config.m_GfxDriverIsBlocked)
						continue;
					str_format(Renderer.m_aLabel, sizeof(Renderer.m_aLabel), "%s %d.%d", Renderer.m_pName, Renderer.m_Major, Renderer.m_Minor);
					s_vRenderers.push_back(Renderer);
				}
			}
		}
		if(s_vRenderers.size() > 1)
		{
			ParamLabel(Tr("Renderer"));
			std::vector<const char *> vpLabels;
			int Current = -1;
			for(size_t i = 0; i < s_vRenderers.size(); i++)
			{
				const SRenderer &Renderer = s_vRenderers[i];
				vpLabels.push_back(Renderer.m_aLabel);
				if(str_comp_nocase(Renderer.m_pName, g_Config.m_GfxBackend) == 0 && Renderer.m_Major == g_Config.m_GfxGLMajor && Renderer.m_Minor == g_Config.m_GfxGLMinor && Renderer.m_Patch == g_Config.m_GfxGLPatch)
					Current = (int)i;
			}
			if(ChoiceChips("##renderer", &Current, vpLabels.data(), (int)vpLabels.size()) && Current >= 0)
			{
				const SRenderer &Renderer = s_vRenderers[Current];
				str_copy(g_Config.m_GfxBackend, Renderer.m_pName);
				g_Config.m_GfxGLMajor = Renderer.m_Major;
				g_Config.m_GfxGLMinor = Renderer.m_Minor;
				g_Config.m_GfxGLPatch = Renderer.m_Patch;
			}
			Description(Tr("The glow, the blur and the neon outline of Exora need OpenGL 3.3"));
		}
		const auto &GpuList = Graphics()->GetGpus();
		if(GpuList.m_vGpus.size() > 1)
		{
			ParamLabel(Tr("Graphics card"));
			std::vector<const char *> vpGpus;
			vpGpus.push_back(Tr("Automatic"));
			int Current = str_comp(g_Config.m_GfxGpuName, "auto") == 0 ? 0 : -1;
			for(size_t i = 0; i < GpuList.m_vGpus.size(); i++)
			{
				vpGpus.push_back(GpuList.m_vGpus[i].m_aName);
				if(str_comp(GpuList.m_vGpus[i].m_aName, g_Config.m_GfxGpuName) == 0)
					Current = (int)i + 1;
			}
			if(ChoiceChips("##gpu", &Current, vpGpus.data(), (int)vpGpus.size()) && Current >= 0)
				str_copy(g_Config.m_GfxGpuName, Current == 0 ? "auto" : GpuList.m_vGpus[Current - 1].m_aName);
		}
		// some of these need a restart of the game
		char aBackend[64];
		str_format(aBackend, sizeof(aBackend), "%s %d.%d.%d", g_Config.m_GfxBackend, g_Config.m_GfxGLMajor, g_Config.m_GfxGLMinor, g_Config.m_GfxGLPatch);
		const bool NeedRestart = str_comp(aBackend, s_aStartBackend) != 0 || str_comp(g_Config.m_GfxGpuName, s_aStartGpu) != 0 || s_FsaaNeedsRestart;
		if(NeedRestart)
		{
			ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
			Description(Tr("The game has to restart for this"));
			if(Button(Tr("Restart now"), true, -1.0f))
				Client()->Restart();
		}
		EndCard();
	}

	if(BeginCard("##latency", Tr("Input delay"), Tr("The mouse in the game already comes as raw input, past the Windows pointer. The delay comes from the frame queue, VSync and the window mode")))
	{
		// every setting that adds delay, with its state
		const bool VsyncOff = !g_Config.m_GfxVsync;
		const bool Exclusive = g_Config.m_GfxFullscreen == 1;
		const bool Unlimited = g_Config.m_GfxRefreshRate == 0 || g_Config.m_GfxRefreshRate >= 480;
		const bool Queue = g_Config.m_XcLowLatency && Graphics()->XcRenderAvailable();
		const bool Sync = g_Config.m_XcInputSync;
		const bool Skip = g_Config.m_GfxAsyncRenderOld;
		const auto &&StateRow = [&](const char *pLabel, bool Good, const char *pHint) {
			ImGui::PushStyleColor(ImGuiCol_Text, Good ? ImVec4(0.24f, 0.84f, 0.64f, 1.0f) : ImVec4(1.0f, 0.54f, 0.24f, 1.0f));
			ImGui::TextUnformatted(Good ? XC_ICON_CHECK : XC_ICON_XMARK);
			ImGui::PopStyleColor();
			ImGui::SameLine(0.0f, S(10.0f));
			ImGui::TextUnformatted(pLabel);
			if(!Good && pHint)
				Description(pHint);
		};
		StateRow(Tr("VSync off"), VsyncOff, Tr("VSync waits for the monitor: up to 2-3 frames of delay"));
		StateRow(Tr("Fullscreen (exclusive)"), Exclusive, Tr("A window goes through the Windows compositor: one frame more"));
		StateRow(Tr("FPS without a low limit"), Unlimited, Tr("More frames: every frame shows newer input"));
		StateRow(Tr("The driver does not queue frames"), Queue, Graphics()->XcRenderAvailable() ? nullptr : Tr("Needs OpenGL 3.3"));
		StateRow(Tr("Synchronous frames"), Sync, Tr("The next frame reads the input only after the previous one went to the GPU: one frame less, a bit less FPS"));
		StateRow(Tr("Skip a frame when the GPU is busy"), Skip, nullptr);
		ImGui::Dummy(ImVec2(0.0f, S(6.0f)));
		if(Button(Tr("Set everything for the lowest delay"), true, -1.0f))
		{
			if(g_Config.m_GfxVsync)
			{
				g_Config.m_GfxVsync = 0;
				Graphics()->SetVSync(false);
			}
			g_Config.m_GfxRefreshRate = 0;
			g_Config.m_ClRefreshRate = 0;
			g_Config.m_XcLowLatency = 1;
			g_Config.m_XcInputSync = 1;
			g_Config.m_GfxAsyncRenderOld = 1;
			if(g_Config.m_GfxFullscreen != 1)
				Graphics()->SetWindowParams(1, false);
			Toast(Tr("Set for the lowest delay"));
		}
		ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
		ToggleRow(Tr("Synchronous frames"), "xc_input_sync", &g_Config.m_XcInputSync);
		ToggleRow(Tr("Show the input delay in the HUD"), "xc_hud_latency", &g_Config.m_XcHudLatency);
		Description(Tr("Also: a mouse with 1000 Hz or more, the game on the monitor with the highest refresh rate. The ping to the server is network, the client cannot lower it"));
		EndCard();
	}
	if(BeginCard("##performance", Tr("Performance"), Tr("Low, medium or high in one click, then each effect by hand")))
	{
		const bool Customize = RenderPerformance();
		ImGui::Dummy(ImVec2(0.0f, S(6.0f)));
		if(AdvancedOptions("##renderer_details", Customize))
		{
			ToggleRow(Tr("Detailed map"), "gfx_high_detail", &g_Config.m_GfxHighDetail);
			ToggleRow(Tr("Blur the game behind the menu"), "xc_menu_blur", &g_Config.m_XcMenuBlur);
			ToggleRow(Tr("Blur own background"), "xc_menu_bg_blur", &g_Config.m_XcMenuBgBlur);
			ToggleRow(Tr("Neon glow"), "xc_glow", &g_Config.m_XcGlow);
			ToggleRow(Tr("Sparkles"), "xc_items_sparkles", &g_Config.m_XcItemsSparkles);
			// the render module draws the glow, the blur and the neon outline
			ToggleRow(Tr("Effects module (OpenGL 3.3)"), "xc_render", &g_Config.m_XcRender);
			ToggleRow(Tr("Low input latency"), "xc_low_latency", &g_Config.m_XcLowLatency);
			if(!Graphics()->XcRenderAvailable())
				Description(Tr("Not available: needs OpenGL 3.3"));
			ParamLabel(Tr("Effect quality"));
			const char *apQuality[] = {Tr("Low"), Tr("Medium"), Tr("High")};
			ConfigSegmented("##quality", "xc_fx_quality", &g_Config.m_XcFxQuality, apQuality, 3);
			ToggleRow(Tr("Lower the effects when FPS drops"), "xc_auto_quality", &g_Config.m_XcAutoQuality);
			if(GameClient()->m_FxRenderer.Reduced())
				Description(Tr("Glow and bloom are off now: the game was below 50 FPS"));
			ToggleRow(Tr("FPS log in the console"), "xc_perf_log", &g_Config.m_XcPerfLog);
			if(g_Config.m_XcPerfLog)
				ToggleRow(Tr("What each part costs (CPU and GPU)"), "xc_perf_detail", &g_Config.m_XcPerfDetail);
			EndReveal();
		}
		EndCard();
	}
	EndCardGrid();
}

void CXcMenu::RenderSettingsHud()
{
	BeginCardGrid("##hud", 2);
	if(BeginCard("##hud_classic", Tr("Standard DDNet HUD"), Tr("Turn off the whole standard HUD or only some of its parts"), &g_Config.m_XcHudClassic))
	{
		ToggleRow(Tr("Health and ammo"), "cl_showhud_healthammo", &g_Config.m_ClShowhudHealthAmmo);
		ToggleRow(Tr("Weapons, jumps and states (ninja, jetpack...)"), "cl_showhud_ddrace", &g_Config.m_ClShowhudDDRace);
		if(g_Config.m_ClShowhudDDRace)
			ToggleRow(Tr("Jumps indicator"), "cl_showhud_jumps_indicator", &g_Config.m_ClShowhudJumpsIndicator);
		ToggleRow(Tr("Race timer"), "cl_showhud_timer", &g_Config.m_ClShowhudTimer);
		ToggleRow(Tr("Checkpoint and finish times"), "xc_hud_classic_effects", &g_Config.m_XcHudClassicEffects);
		if(g_Config.m_XcHudClassicEffects)
			ToggleRow(Tr("Difference to the best checkpoint"), "cl_showhud_time_cp_diff", &g_Config.m_ClShowhudTimeCpDiff);
		ToggleRow(Tr("Score"), "cl_showhud_score", &g_Config.m_ClShowhudScore);
		ToggleRow(Tr("Spectator count"), "cl_showhud_spectator_count", &g_Config.m_ClShowhudSpectatorCount);
		ToggleRow(Tr("Dummy actions"), "cl_showhud_dummy_actions", &g_Config.m_ClShowhudDummyActions);
		ToggleRow(Tr("Position"), "cl_showhud_player_position", &g_Config.m_ClShowhudPlayerPosition);
		ToggleRow(Tr("Speed"), "cl_showhud_player_speed", &g_Config.m_ClShowhudPlayerSpeed);
		ToggleRow(Tr("Aim angle"), "cl_showhud_player_angle", &g_Config.m_ClShowhudPlayerAngle);
		ToggleRow(Tr("Spectator panel"), "cl_showhud_spectator", &g_Config.m_ClShowhudSpectator);
		ToggleRow(Tr("FPS"), "cl_showfps", &g_Config.m_ClShowfps);
		ToggleRow(Tr("Local time always"), "cl_show_local_time_always", &g_Config.m_ClShowLocalTimeAlways);
		ToggleRow(Tr("Game messages (pause, warmup, sudden death, team balance)"), "xc_hud_classic_messages", &g_Config.m_XcHudClassicMessages);
		ToggleRow(Tr("Old style records"), "cl_showrecord", &g_Config.m_ClShowRecord);
		ToggleRow(Tr("Frozen teammates at the top (TClient)"), "tc_frozen_tees_hud", &g_Config.m_TcShowFrozenHud);
		ToggleRow(Tr("Status bar (TClient)"), "tc_statusbar", &g_Config.m_TcStatusBar);
		Description(Tr("The connection warning always stays. The vote panel is in the Scoreboard card"));
		EndCard();
	}

	if(BeginCard("##hud_stopwatch", Tr("Stopwatch"), Tr("Works with the standard DDNet HUD"), &g_Config.m_XcHudStopwatch))
	{
		auto &Hud = GameClient()->m_XcHud;
		char aTime[32];
		Hud.StopwatchText(aTime, sizeof(aTime));
		Description(aTime);
		ImGui::PushID("stopwatch");
		const float Half = (AvailWidth() - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
		if(Button(Hud.StopwatchRunning() ? Tr("Pause") : Tr("Start / resume"), true, Half))
			Hud.ToggleStopwatch();
		ImGui::SameLine();
		if(Button(Tr("Reset"), false, Half))
			Hud.ResetStopwatch();
		ImGui::PopID();
		ConfigSlider(Tr("Stopwatch size"), "xc_hud_stopwatch_scale", &g_Config.m_XcHudStopwatchScale, 50, 200, "%d%%");
		if(Button(Tr("Open the HUD editor"), false, -1.0f))
			GameClient()->m_XcHud.SetEditing(true);
		EndCard();
	}

	if(BeginCard("##hud_main", Tr("New HUD"), Tr("Watermark, timer, speed and weapon in the style of the menu"), &g_Config.m_XcHud))
	{
		if(Button(Tr("Open the HUD editor"), true, -1.0f))
			GameClient()->m_XcHud.SetEditing(true);
		Description(Tr("Drag the elements in the game, the mouse wheel changes their size"));
		ConfigSlider(Tr("HUD rounding"), "xc_hud_rounding", &g_Config.m_XcHudRounding, 0, 100, "%d%%");
		ToggleRow(Tr("Watermark"), "xc_hud_watermark", &g_Config.m_XcHudWatermark);
		ToggleRow(Tr("Race timer"), "xc_hud_timer", &g_Config.m_XcHudTimer);
		ToggleRow(Tr("Speed"), "xc_hud_speed", &g_Config.m_XcHudSpeed);
		ToggleRow(Tr("Weapon"), "xc_hud_weapon", &g_Config.m_XcHudWeapon);
		if(g_Config.m_XcHudWeapon)
			ToggleRow(Tr("All weapons and jumps under the weapon"), "xc_hud_weapon_list", &g_Config.m_XcHudWeaponList);
		ToggleRow(Tr("Hide the standard HUD in the corner (weapons, jumps, states)"), "xc_hud_hide_classic", &g_Config.m_XcHudHideClassic);
		ToggleRow(Tr("Music"), "xc_hud_music", &g_Config.m_XcHudMusic);
		ToggleRow(Tr("Keystrokes"), "xc_hud_keys", &g_Config.m_XcHudKeys);
		ToggleRow(Tr("Effects (freeze, jetpack, endless hook...)"), "xc_hud_effects", &g_Config.m_XcHudEffects);
		if(g_Config.m_XcHudEffects)
		{
			ToggleRow(Tr("Compact: icons and timers only"), "xc_hud_effects_compact", &g_Config.m_XcHudEffectsCompact);
			ToggleRow(Tr("Notify when an effect starts or ends"), "xc_hud_effects_notify", &g_Config.m_XcHudEffectsNotify);
		}
		ToggleRow(Tr("Input delay of keys and mouse"), "xc_hud_latency", &g_Config.m_XcHudLatency);
		ToggleRow(Tr("Focus mode (timer and speed only, no chat)"), "xc_focus_mode", &g_Config.m_XcFocusMode);
		ToggleRow(Tr("Notifications"), "xc_hud_toasts", &g_Config.m_XcHudToasts);
		EndCard();
	}
	if(BeginCard("##hud_sizes", Tr("Sizes"), Tr("Size of every element in percent")))
	{
		ConfigSlider(Tr("Watermark"), "xc_hud_watermark_scale", &g_Config.m_XcHudWatermarkScale, 50, 200, "%d%%");
		ConfigSlider(Tr("Race timer"), "xc_hud_timer_scale", &g_Config.m_XcHudTimerScale, 50, 200, "%d%%");
		ConfigSlider(Tr("Speed"), "xc_hud_speed_scale", &g_Config.m_XcHudSpeedScale, 50, 200, "%d%%");
		ConfigSlider(Tr("Weapon"), "xc_hud_weapon_scale", &g_Config.m_XcHudWeaponScale, 50, 200, "%d%%");
		ConfigSlider(Tr("Music"), "xc_hud_music_scale", &g_Config.m_XcHudMusicScale, 50, 200, "%d%%");
		ConfigSlider(Tr("Keystrokes"), "xc_hud_keys_scale", &g_Config.m_XcHudKeysScale, 50, 200, "%d%%");
		ConfigSlider(Tr("Effects"), "xc_hud_effects_scale", &g_Config.m_XcHudEffectsScale, 50, 200, "%d%%");
		EndCard();
	}
	if(BeginCard("##hud_scoreboard", Tr("Scoreboard"), Tr("The player list on Tab and the top of the server in the HUD")))
	{
		ToggleRow(Tr("Own scoreboard: teams, medals, times and pings"), "xc_scoreboard", &g_Config.m_XcScoreboard);
		if(g_Config.m_XcScoreboard)
		{
			ToggleRow(Tr("Show clans"), "xc_scoreboard_clan", &g_Config.m_XcScoreboardClan);
			ConfigSlider(Tr("Size"), "xc_scoreboard_scale", &g_Config.m_XcScoreboardScale, 60, 150, "%d%%");
		}
		else
			ToggleRow(Tr("Standard scoreboard in the colors of the menu"), "xc_hud_scoreboard", &g_Config.m_XcHudScoreboard);
		ToggleRow(Tr("Vote panel"), "xc_hud_classic_vote", &g_Config.m_XcHudClassicVote);
		if(g_Config.m_XcHudClassicVote)
			ToggleRow(Tr("Vote panel in the same style"), "xc_hud_votes", &g_Config.m_XcHudVotes);
		ToggleRow(Tr("Top of the server in the HUD"), "xc_hud_minitop", &g_Config.m_XcHudMinitop);
		if(g_Config.m_XcHudMinitop)
			ConfigSlider(Tr("Players in the list"), "xc_hud_minitop_count", &g_Config.m_XcHudMinitopCount, 1, 5);
		EndCard();
	}

	if(BeginCard("##music_player", Tr("Music player"), Tr("What plays in the browser or a music app: YouTube, SoundCloud, Yandex Music, Spotify..."), &g_Config.m_XcMusic))
	{
		if(!GameClient()->m_XcMusic.Supported())
			Description(Tr("Not supported on this system"));
		ToggleRow(Tr("Hide in the HUD when paused"), "xc_hud_music_autohide", &g_Config.m_XcHudMusicAutohide);
		ToggleRow(Tr("Share track title and artist with other players"), "xc_share_track", &g_Config.m_XcShareTrack);
		if(g_Config.m_XcShareTrack)
			Description(g_Config.m_XcCosmeticsShare ? Tr("Your track is public in the server roster.") : Tr("Enable cosmetics sharing to publish your track."));
		ToggleRow(Tr("Notify when the track changes"), "xc_music_toasts", &g_Config.m_XcMusicToasts);
		Description(Tr("Keys for play, next and previous are in Controls > Key binds"));
		EndCard();
	}
	if(BeginCard("##lyrics", Tr("Song lyrics"), Tr("The words of the song in the player, in time with it: a plate on the screen and words on the map"), &g_Config.m_XcLyrics))
	{
		ParamLabel(Tr("Where"));
		const char *apShow[] = {Tr("Plate"), Tr("On the map"), Tr("Both")};
		ConfigSegmented("##lyrics_show", "xc_lyrics_show", &g_Config.m_XcLyricsShow, apShow, 3);
		ConfigSlider(Tr("Size"), "xc_lyrics_size", &g_Config.m_XcLyricsSize, 50, 200, "%d%%");
		ConfigSlider(Tr("Plate height"), "xc_lyrics_y", &g_Config.m_XcLyricsY, 10, 95, "%d%%");
		if(g_Config.m_XcLyricsShow != 0)
		{
			ParamLabel(Tr("Words on the map"));
			const char *apColor[] = {Tr("White"), Tr("Theme color"), Tr("Rainbow")};
			ConfigSegmented("##lyrics_color", "xc_lyrics_color", &g_Config.m_XcLyricsColor, apColor, 3);
			ConfigSlider(Tr("Glow"), "xc_lyrics_glow", &g_Config.m_XcLyricsGlow, 0, 100, "%d%%");
			if(g_Config.m_XcLyricsGlow > 0)
				ConfigSlider(Tr("Glow size"), "xc_lyrics_glow_size", &g_Config.m_XcLyricsGlowSize, 30, 250, "%d%%");
			ConfigSlider(Tr("Distance from the tee"), "xc_lyrics_spread", &g_Config.m_XcLyricsSpread, 40, 250, "%d%%");
			ConfigSlider(Tr("Time on the map"), "xc_lyrics_time", &g_Config.m_XcLyricsTime, 10, 80, "%d00 ms");
		}
		ConfigSlider(Tr("Shift against the music"), "xc_lyrics_offset", &g_Config.m_XcLyricsOffset, -5000, 5000, "%d ms");
		ToggleRow(Tr("More sources: NetEase Music and lyrics without times (marked with \xe2\x89\x88)"), "xc_lyrics_extra", &g_Config.m_XcLyricsExtra);
		Description(Tr("The lyrics come from lrclib.net and NetEase Music by the title and the artist. A song not found is looked for again in two minutes"));
		EndCard();
	}
	if(BeginCard("##hud_wheels", Tr("Wheels"), Tr("Emote wheel and spectator menu in the colors of the menu"), &g_Config.m_XcHudWheels))
	{
		Description(Tr("The chosen emote lights up in the accent color"));
		EndCard();
	}
	EndCardGrid();
}
