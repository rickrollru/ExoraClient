// Theme presets (theme + accent + font + background in one click) and performance presets.
#include "feedback.h"
#include "icons.h"
#include "lang.h"
#include "menu.h"
#include "theme.h"
#include "widgets.h"

#include <base/io.h>
#include <base/str.h>

#include <engine/external/imgui/imgui.h>
#include <engine/external/imgui/imgui_internal.h>
#include <engine/shared/config.h>
#include <engine/storage.h>

#include <game/client/gameclient.h>

#include <algorithm>
#include <charconv>

using namespace XcUi;

static const char *const THEME_PRESETS_FILE = "xclient/theme_presets.cfg";

// ---------------------------------------------------------------------------------------------
// theme presets

void CXcMenu::LoadThemePresets()
{
	m_ThemePresetsLoaded = true;
	m_vThemePresets.clear();

	// shipped with the client, they only change colors and fonts, the background stays animated
	const auto Builtin = [&](const char *pName, int Theme, int Accent, int Font) {
		SThemePreset Preset;
		Preset.m_Name = pName;
		Preset.m_Theme = Theme;
		Preset.m_Accent = Accent;
		Preset.m_Font = Font;
		Preset.m_Background = 1;
		Preset.m_Builtin = true;
		m_vThemePresets.push_back(Preset);
	};
	Builtin("Midnight", THEME_DARK, ACCENT_BLUE, 0);
	Builtin("Mint", THEME_DARK, ACCENT_MINT, 1);
	Builtin("Sunset", THEME_DARK, ACCENT_ORANGE, 2);
	Builtin("Sakura", THEME_DARK, ACCENT_PINK, 0);
	Builtin("Paper", THEME_LIGHT, ACCENT_WHITE, 0);
	Builtin("Lime", THEME_LIGHT, ACCENT_LIME, 1);

	// own presets: one per line, fields separated by tabs
	char *pFile = Storage()->ReadFileStr(THEME_PRESETS_FILE, IStorage::TYPE_SAVE);
	if(!pFile)
		return;
	char aLine[512];
	const char *pRest = pFile;
	while((pRest = str_next_token(pRest, "\n", aLine, sizeof(aLine))))
	{
		SThemePreset Preset;
		std::string Line = aLine;
		if(!Line.empty() && Line.back() == '\r')
			Line.pop_back();
		if(!ParseThemePreset(Line, Preset))
			continue;
		// Legacy records never stored the custom palette or animation options.
		if(std::count(Line.begin(), Line.end(), '\t') < 8)
		{
			Preset.m_AccentColor = g_Config.m_XcUiAccentColor;
			Preset.m_Tint = g_Config.m_XcUiTint;
			Preset.m_TintColor = g_Config.m_XcUiTintColor;
			Preset.m_AnimStyle = g_Config.m_XcMenuAnimStyle;
			Preset.m_Blur = g_Config.m_XcMenuBgBlur;
			Preset.m_GameBackground = g_Config.m_XcMenuBackgroundGame;
			Preset.m_GifSpeed = g_Config.m_XcMenuBgGifSpeed;
		}
		m_vThemePresets.push_back(Preset);
	}
	free(pFile);
}

static constexpr const char *THEME_PREFIX = "EXORA-THEME-1:";

bool CXcMenu::ParseThemePreset(const std::string &Line, SThemePreset &Preset)
{
	if(Line.empty() || Line.size() >= 512 || !str_utf8_check(Line.c_str()))
		return false;
	for(unsigned char Ch : Line)
		if(Ch < 32 && Ch != '\t')
			return false;
	std::vector<std::string> vFields;
	size_t Start = 0;
	for(;;)
	{
		const size_t End = Line.find('\t', Start);
		vFields.push_back(Line.substr(Start, End - Start));
		if(End == std::string::npos)
			break;
		Start = End + 1;
	}
	if(vFields.size() < 6 || (vFields.size() > 8 && vFields.size() != 15))
		return false;
	Preset = SThemePreset{};
	Preset.m_Name = vFields[0];
	if(Preset.m_Name.size() >= 32 || Preset.m_Name.find_first_not_of(' ') == std::string::npos)
		return false;
	if(vFields.size() > 6 && vFields[6] != "-")
		Preset.m_BgFile = vFields[6];
	if(vFields.size() > 7)
		Preset.m_MenuMap = vFields[7] == "-" ? "" : vFields[7];
	const auto ValidFile = [](const std::string &File, size_t Capacity) {
		return File.size() < Capacity && File.find_first_of("/\\:") == std::string::npos && File != "." && File != "..";
	};
	if(!ValidFile(Preset.m_BgFile, sizeof(g_Config.m_XcMenuBgFile)) || !ValidFile(Preset.m_MenuMap, sizeof(g_Config.m_ClMenuMap)))
		return false;
	const auto Read = [&](int Index, auto &Value, unsigned Max) {
		const auto &Field = vFields[Index];
		unsigned Number = 0;
		const char *pEnd = Field.data() + Field.size();
		const auto Result = std::from_chars(Field.data(), pEnd, Number);
		if(Result.ec != std::errc{} || Result.ptr != pEnd || Number > Max)
			return false;
		Value = Number;
		return true;
	};
	if(!Read(1, Preset.m_Theme, 1) || !Read(2, Preset.m_Accent, NUM_ACCENTS - 1) ||
		!Read(3, Preset.m_Font, 2) || !Read(4, Preset.m_Background, 3) || !Read(5, Preset.m_Dim, 90))
		return false;
	return vFields.size() <= 8 ||
		(Read(8, Preset.m_AccentColor, 0xffffffffu) && Read(9, Preset.m_Tint, 100) &&
			Read(10, Preset.m_TintColor, 0xffffffffu) && Read(11, Preset.m_AnimStyle, 2) &&
			Read(12, Preset.m_Blur, 1) && Read(13, Preset.m_GameBackground, 4) &&
			Read(14, Preset.m_GifSpeed, 300) && Preset.m_GifSpeed >= 25);
}

std::string CXcMenu::EncodeThemePreset(const SThemePreset &Preset)
{
	return Preset.m_Name + "\t" + std::to_string(Preset.m_Theme) + "\t" + std::to_string(Preset.m_Accent) +
		"\t" + std::to_string(Preset.m_Font) + "\t" + std::to_string(Preset.m_Background) + "\t" + std::to_string(Preset.m_Dim) +
		"\t" + (Preset.m_BgFile.empty() ? "-" : Preset.m_BgFile) + "\t" + (Preset.m_MenuMap.empty() ? "-" : Preset.m_MenuMap) +
		"\t" + std::to_string(Preset.m_AccentColor) + "\t" + std::to_string(Preset.m_Tint) + "\t" + std::to_string(Preset.m_TintColor) +
		"\t" + std::to_string(Preset.m_AnimStyle) + "\t" + std::to_string(Preset.m_Blur) + "\t" + std::to_string(Preset.m_GameBackground) +
		"\t" + std::to_string(Preset.m_GifSpeed);
}

bool CXcMenu::SaveThemePresets()
{
	static const char *const TEMP_FILE = "xclient/theme_presets.cfg.tmp";
	Storage()->CreateFolder("xclient", IStorage::TYPE_SAVE);
	IOHANDLE File = Storage()->OpenFile(TEMP_FILE, IOFLAG_WRITE, IStorage::TYPE_SAVE);
	if(File)
	{
		bool Ok = true;
		for(const SThemePreset &Preset : m_vThemePresets)
		{
			if(Preset.m_Builtin)
				continue;
			const std::string Line = EncodeThemePreset(Preset) + "\n";
			if(io_write(File, Line.data(), (unsigned)Line.size()) != Line.size())
			{
				Ok = false;
				break;
			}
		}
		if(io_close(File) == 0 && Ok && Storage()->RenameFile(TEMP_FILE, THEME_PRESETS_FILE, IStorage::TYPE_SAVE))
			return true;
		Storage()->RemoveFile(TEMP_FILE, IStorage::TYPE_SAVE);
	}
	LoadThemePresets();
	m_SelectedPreset = -1;
	Toast(Tr("Could not save"), TOAST_ERROR);
	return false;
}

CXcMenu::SThemePreset CXcMenu::CurrentThemePreset()
{
	SThemePreset Preset;
	Preset.m_Theme = g_Config.m_XcUiTheme;
	Preset.m_Accent = g_Config.m_XcUiAccent;
	Preset.m_Font = g_Config.m_XcUiFont;
	Preset.m_Background = g_Config.m_XcMenuBackground;
	Preset.m_Dim = g_Config.m_XcMenuBgDim;
	Preset.m_AccentColor = g_Config.m_XcUiAccentColor;
	Preset.m_Tint = g_Config.m_XcUiTint;
	Preset.m_TintColor = g_Config.m_XcUiTintColor;
	Preset.m_AnimStyle = g_Config.m_XcMenuAnimStyle;
	Preset.m_Blur = g_Config.m_XcMenuBgBlur;
	Preset.m_GameBackground = g_Config.m_XcMenuBackgroundGame;
	Preset.m_GifSpeed = g_Config.m_XcMenuBgGifSpeed;
	Preset.m_BgFile = g_Config.m_XcMenuBgFile;
	Preset.m_MenuMap = g_Config.m_ClMenuMap;
	return Preset;
}

bool CXcMenu::ThemePresetActive(const SThemePreset &Preset) const
{
	if(Preset.m_Builtin)
		return Preset.m_Theme == g_Config.m_XcUiTheme && Preset.m_Accent == g_Config.m_XcUiAccent && Preset.m_Font == g_Config.m_XcUiFont && !g_Config.m_XcUiTint;
	return Preset.m_Theme == g_Config.m_XcUiTheme &&
		Preset.m_Accent == g_Config.m_XcUiAccent &&
		Preset.m_Font == g_Config.m_XcUiFont &&
		Preset.m_Background == g_Config.m_XcMenuBackground &&
		Preset.m_Dim == g_Config.m_XcMenuBgDim &&
		Preset.m_AccentColor == g_Config.m_XcUiAccentColor &&
		Preset.m_Tint == g_Config.m_XcUiTint &&
		Preset.m_TintColor == g_Config.m_XcUiTintColor &&
		Preset.m_AnimStyle == g_Config.m_XcMenuAnimStyle &&
		Preset.m_Blur == g_Config.m_XcMenuBgBlur &&
		Preset.m_GameBackground == g_Config.m_XcMenuBackgroundGame &&
		Preset.m_GifSpeed == g_Config.m_XcMenuBgGifSpeed &&
		Preset.m_BgFile == g_Config.m_XcMenuBgFile && Preset.m_MenuMap == g_Config.m_ClMenuMap;
}

void CXcMenu::ApplyThemePreset(const SThemePreset &Preset)
{
	g_Config.m_XcUiTheme = Preset.m_Theme;
	g_Config.m_XcUiAccent = Preset.m_Accent;
	g_Config.m_XcUiFont = Preset.m_Font;
	g_Config.m_XcMenuBackground = Preset.m_Background;
	g_Config.m_XcMenuBgDim = Preset.m_Dim;
	g_Config.m_XcUiAccentColor = Preset.m_AccentColor;
	g_Config.m_XcUiTint = Preset.m_Tint;
	g_Config.m_XcUiTintColor = Preset.m_TintColor;
	g_Config.m_XcMenuAnimStyle = Preset.m_AnimStyle;
	g_Config.m_XcMenuBgBlur = Preset.m_Blur;
	g_Config.m_XcMenuBackgroundGame = Preset.m_GameBackground;
	g_Config.m_XcMenuBgGifSpeed = Preset.m_GifSpeed;
	str_copy(g_Config.m_XcMenuBgFile, Preset.m_BgFile.c_str());
	if(Preset.m_MenuMap != g_Config.m_ClMenuMap)
	{
		str_copy(g_Config.m_ClMenuMap, Preset.m_MenuMap.c_str());
		GameClient()->m_MenuBackground.LoadMenuBackground();
	}
}

void CXcMenu::PreviewTheme(SThemePreset Preset, int Index)
{
	if(!m_ThemePreview)
		m_BeforePreview = CurrentThemePreset();
	m_ThemePreview = true;
	m_SelectedPreset = Index;
	m_PresetDeleteArmed.clear();
	str_copy(m_aPresetName, Preset.m_Name.c_str());
	if(Preset.m_Builtin)
	{
		auto Base = m_BeforePreview;
		Base.m_Theme = Preset.m_Theme;
		Base.m_Accent = Preset.m_Accent;
		Base.m_Font = Preset.m_Font;
		Base.m_Tint = 0;
		ApplyThemePreset(Base);
	}
	else
		ApplyThemePreset(Preset);
}

void CXcMenu::CancelThemePreview()
{
	if(!m_ThemePreview)
		return;
	m_ThemePreview = false;
	m_SelectedPreset = -1;
	m_aPresetName[0] = '\0';
	ApplyThemePreset(m_BeforePreview);
}

void CXcMenu::RenderThemePreview()
{
	if(!m_ThemePreview)
		return;
	ImGui::SetNextWindowPos(ImVec2(ImGui::GetIO().DisplaySize.x * 0.5f, ImGui::GetIO().DisplaySize.y - S(10.0f)), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
	ImGui::Begin("##theme_preview", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove);
	ImGui::AlignTextToFramePadding();
	ImGui::TextUnformatted(Tr("Theme preview"));
	ImGui::SameLine();
	if(Button(Tr("Apply"), true))
		m_ThemePreview = false;
	ImGui::SameLine();
	if(Button(Tr("Cancel")))
		CancelThemePreview();
	ImGui::End();
}

void CXcMenu::RenderThemePresets()
{
	if(!m_ThemePresetsLoaded)
		LoadThemePresets();
	if(!m_PresetDeleteArmed.empty() && ImGui::GetTime() > m_PresetDeleteArmedUntil)
		m_PresetDeleteArmed.clear();

	ImDrawList *pDraw = ImGui::GetWindowDrawList();
	const float Gap = S(10.0f);
	const float MinWidth = S(150.0f);
	const float Avail = AvailWidth();
	const int Columns = std::max(1, (int)((Avail + Gap) / (MinWidth + Gap)));
	const float Width = (Avail - Gap * (Columns - 1)) / Columns;
	const float PreviewHeight = S(64.0f);
	const float Height = PreviewHeight + S(28.0f);
	static const char *const s_apFonts[] = {"Manrope", "Onest", "Unbounded"};

	int Remove = -1;
	int Apply = -1;
	for(int i = 0; i < (int)m_vThemePresets.size(); i++)
	{
		const SThemePreset &Preset = m_vThemePresets[i];
		if(i % Columns != 0)
			ImGui::SameLine(0.0f, Gap);
		else if(i > 0)
			ImGui::Dummy(ImVec2(0.0f, Gap * 0.3f));
		ImGui::PushID(i);
		const ImVec2 Pos = ImGui::GetCursorScreenPos();
		const bool Clicked = ImGui::InvisibleButton("##preset", ImVec2(Width, Height));
		const bool Hovered = ImGui::IsItemHovered();
		const bool Active = ThemePresetActive(Preset);
		const float Hover = Animate(ImGui::GetID("##hover"), Hovered ? 1.0f : 0.0f);
		const float Select = Animate(ImGui::GetID("##select"), Active ? 1.0f : 0.0f);

		// small picture of the menu in the preset's colors: background, panel, a card with an accent button
		const STheme Look = MakeTheme(Preset.m_Theme, Preset.m_Accent, Preset.m_AccentColor, Preset.m_Tint, Preset.m_TintColor);
		const ImVec2 Max(Pos.x + Width, Pos.y + PreviewHeight);
		const float Rounding = S(10.0f);
		pDraw->AddRectFilled(Pos, Max, Col(ImVec4(Look.m_Background.x, Look.m_Background.y, Look.m_Background.z, 1.0f)), Rounding);
		pDraw->PushClipRect(ImVec2(Pos.x + S(2.0f), Pos.y + S(2.0f)), ImVec2(Max.x - S(2.0f), Max.y - S(2.0f)), true);
		pDraw->AddCircleFilled(ImVec2(Pos.x + Width * 0.8f, Pos.y + PreviewHeight * 0.3f), PreviewHeight * 0.45f, Col(Look.m_Accent, 0.16f), 32);
		const ImVec2 CardMin(Pos.x + S(10.0f), Pos.y + S(12.0f));
		const ImVec2 CardMax(Pos.x + Width * 0.62f, Max.y - S(10.0f));
		pDraw->AddRectFilled(CardMin, CardMax, Col(ImVec4(Look.m_Card.x, Look.m_Card.y, Look.m_Card.z, 1.0f)), S(6.0f));
		pDraw->AddRectFilled(ImVec2(CardMin.x + S(8.0f), CardMin.y + S(8.0f)), ImVec2(CardMin.x + (CardMax.x - CardMin.x) * 0.6f, CardMin.y + S(12.0f)), Col(Look.m_Text, 0.8f), S(2.0f));
		pDraw->AddRectFilled(ImVec2(CardMin.x + S(8.0f), CardMin.y + S(17.0f)), ImVec2(CardMin.x + (CardMax.x - CardMin.x) * 0.8f, CardMin.y + S(20.0f)), Col(Look.m_TextMuted, 0.7f), S(2.0f));
		pDraw->AddRectFilled(ImVec2(CardMin.x + S(8.0f), CardMax.y - S(14.0f)), ImVec2(CardMax.x - S(8.0f), CardMax.y - S(6.0f)), Col(Look.m_Accent), S(4.0f));
		// toggle in the accent color on the right
		const ImVec2 ToggleMin(Pos.x + Width * 0.7f, Max.y - S(22.0f));
		pDraw->AddRectFilled(ToggleMin, ImVec2(ToggleMin.x + S(22.0f), ToggleMin.y + S(12.0f)), Col(Look.m_Accent), S(6.0f));
		pDraw->AddCircleFilled(ImVec2(ToggleMin.x + S(16.0f), ToggleMin.y + S(6.0f)), S(4.0f), Col(Look.m_OnAccent), 12);
		pDraw->PopClipRect();
		if(Hover > 0.0f)
			pDraw->AddRectFilled(Pos, Max, Col(ImVec4(1, 1, 1, 1), 0.06f * Hover), Rounding);
		pDraw->AddRect(Pos, Max, Col(Mix(Theme().m_Border, Theme().m_Accent, Select)), Rounding, 0, 1.0f + S(1.5f) * Select);

		// name and font under the picture
		ImFont *pSmall = Fonts().m_pSmall;
		const char *pName = Preset.m_Builtin ? Tr(Preset.m_Name.c_str()) : Preset.m_Name.c_str();
		ImGui::RenderTextEllipsis(pDraw, ImVec2(Pos.x + S(2.0f), Max.y + S(6.0f)), ImVec2(Pos.x + Width * 0.6f, Max.y + S(24.0f)), Pos.x + Width * 0.6f, Pos.x + Width * 0.6f, pName, nullptr, nullptr);
		const char *pFont = s_apFonts[Preset.m_Font];
		const float FontWidth = pSmall->CalcTextSizeA(pSmall->FontSize, FLT_MAX, 0.0f, pFont).x;
		pDraw->AddText(pSmall, pSmall->FontSize, ImVec2(Pos.x + Width - FontWidth - S(2.0f), Max.y + S(8.0f)), Col(Theme().m_TextMuted), pFont);

		// own presets have a delete button
		bool OverTrash = false;
		if(!Preset.m_Builtin)
		{
			const bool Armed = m_PresetDeleteArmed == Preset.m_Name;
			if(Hover > 0.01f || Armed)
			{
				const float Radius = S(11.0f);
				const ImVec2 Center(Max.x - S(6.0f) - Radius, Pos.y + S(6.0f) + Radius);
				OverTrash = ImGui::IsMouseHoveringRect(ImVec2(Center.x - Radius, Center.y - Radius), ImVec2(Center.x + Radius, Center.y + Radius));
				pDraw->AddRectFilled(ImVec2(Center.x - (Radius), Center.y - (Radius)), ImVec2(Center.x + (Radius), Center.y + (Radius)), Armed ? Col(ImVec4(1.0f, 0.3f, 0.3f, 1.0f)) : Col(ImVec4(0, 0, 0, 1), OverTrash ? 0.8f : 0.55f), S(6.0f));
				DrawIcon(pDraw, pSmall, pSmall->FontSize, Center, Col(ImVec4(1, 1, 1, 1)), XC_ICON_TRASH);
				if(OverTrash)
					ImGui::SetTooltip("%s", Armed ? Tr("Click again to delete") : Tr("Delete"));
			}
		}
		if(Clicked && OverTrash)
		{
			if(m_PresetDeleteArmed == Preset.m_Name)
				Remove = i;
			else
			{
				m_PresetDeleteArmed = Preset.m_Name;
				m_PresetDeleteArmedUntil = (float)ImGui::GetTime() + 3.0f;
			}
		}
		else if(Clicked)
			Apply = i;
		ImGui::PopID();
	}

	if(Apply >= 0)
	{
		PreviewTheme(m_vThemePresets[Apply], Apply);
		PlayUiSound(SOUND_TAB);
	}
	if(Remove >= 0)
	{
		if(m_SelectedPreset == Remove)
		{
			CancelThemePreview();
			m_SelectedPreset = -1;
			m_aPresetName[0] = '\0';
		}
		else if(m_SelectedPreset > Remove)
			m_SelectedPreset--;
		m_vThemePresets.erase(m_vThemePresets.begin() + Remove);
		m_PresetDeleteArmed.clear();
		if(SaveThemePresets())
			Toast(Tr("Deleted"));
	}

	ImGui::Dummy(ImVec2(0.0f, S(6.0f)));
	InputText("##preset_name", m_aPresetName, sizeof(m_aPresetName), Tr("Preset name"), AvailWidth());
	const bool Enter = ImGui::IsItemDeactivated() && (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter));
	const bool Save = Button(Tr("Save current"), true, -1.0f) || Enter;
	const bool Rename = m_SelectedPreset >= 0 && !m_vThemePresets[m_SelectedPreset].m_Builtin && Button(Tr("Rename"), false, -1.0f);
	if(Save || Rename)
	{
		SThemePreset Preset = Rename ? m_vThemePresets[m_SelectedPreset] : CurrentThemePreset();
		Preset.m_Name = m_aPresetName[0] || Rename ? m_aPresetName : Tr("My preset");
		SThemePreset Checked;
		const auto It = std::find_if(m_vThemePresets.begin(), m_vThemePresets.end(), [&](const SThemePreset &Other) {
			return str_comp_nocase(Other.m_Name.c_str(), Preset.m_Name.c_str()) == 0;
		});
		if(Preset.m_Name.find('\t') != std::string::npos || !ParseThemePreset(EncodeThemePreset(Preset), Checked))
			Toast(Tr("Invalid theme preset"), TOAST_ERROR);
		else if(It != m_vThemePresets.end() && (It->m_Builtin || It - m_vThemePresets.begin() != m_SelectedPreset))
			Toast(Tr("Choose another preset name"), TOAST_ERROR);
		else
		{
			if(Rename || It != m_vThemePresets.end())
				m_vThemePresets[m_SelectedPreset] = Preset;
			else
			{
				m_SelectedPreset = (int)m_vThemePresets.size();
				m_vThemePresets.push_back(Preset);
			}
			m_PresetDeleteArmed.clear();
			if(SaveThemePresets())
			{
				str_copy(m_aPresetName, Preset.m_Name.c_str());
				Toast(Tr("Preset saved"));
			}
		}
	}

	Description(Tr("Theme codes include file names only. Install custom backgrounds separately."));
	if(Button(Tr("Copy theme code"), false, -1.0f))
	{
		auto Preset = CurrentThemePreset();
		Preset.m_Name = m_aPresetName[0] ? m_aPresetName : Tr("My preset");
		Input()->SetClipboardText((THEME_PREFIX + EncodeThemePreset(Preset)).c_str());
		Toast(Tr("Theme code copied"));
	}
	if(Button(Tr("Preview from clipboard"), false, -1.0f))
	{
		const std::string Code = Input()->GetClipboardText();
		SThemePreset Preset;
		if(Code.size() < 540 && Code.rfind(THEME_PREFIX, 0) == 0 && ParseThemePreset(Code.substr(str_length(THEME_PREFIX)), Preset))
			PreviewTheme(Preset);
		else
			Toast(Tr("Invalid theme preset"), TOAST_ERROR);
	}
	if(Button(Tr("Reset menu design"), false, -1.0f))
	{
		SThemePreset Default;
		Default.m_Tint = 40; // Match XcInitNewProfile.
		PreviewTheme(Default);
	}
}

// ---------------------------------------------------------------------------------------------
// performance presets

namespace
{
	struct SPerformance
	{
		int m_HighDetail;
		int m_FxQuality;
		int m_MenuBlur;
		int m_BgBlur;
		int m_Bloom;
		int m_TeeGlow; // the neon outline draws every tee a second time
		int m_Sparkles;
	};
	// low turns off everything heavy, medium keeps the look with cheaper bloom, high is everything
	const SPerformance gs_aPerformance[] = {
		{0, 0, 0, 0, 0, 0, 0},
		{1, 1, 1, 0, 80, 1, 1},
		{1, 2, 1, 0, 100, 1, 1},
	};
} // namespace

int CXcMenu::CurrentPerformancePreset() const
{
	for(int i = 0; i < 3; i++)
	{
		const SPerformance &p = gs_aPerformance[i];
		if(g_Config.m_GfxHighDetail == p.m_HighDetail && g_Config.m_XcFxQuality == p.m_FxQuality && g_Config.m_XcMenuBlur == p.m_MenuBlur && g_Config.m_XcMenuBgBlur == p.m_BgBlur && g_Config.m_XcBloom == p.m_Bloom &&
			g_Config.m_XcGlow == p.m_TeeGlow && g_Config.m_XcItemsSparkles == p.m_Sparkles)
			return i;
	}
	return -1;
}

void CXcMenu::RenderPerformance()
{
	const int Current = CurrentPerformancePreset();
	int Selected = Current < 0 ? 3 : Current;
	const char *apModes[] = {Tr("Low"), Tr("Medium"), Tr("High"), Tr("Custom")};
	if(Segmented("##performance_mode", &Selected, apModes, 4) && Selected < 3)
	{
		const SPerformance &p = gs_aPerformance[Selected];
		SetConfigInt("gfx_high_detail", p.m_HighDetail);
		SetConfigInt("xc_fx_quality", p.m_FxQuality);
		SetConfigInt("xc_menu_blur", p.m_MenuBlur);
		SetConfigInt("xc_menu_bg_blur", p.m_BgBlur);
		SetConfigInt("xc_bloom", p.m_Bloom);
		SetConfigInt("xc_glow", p.m_TeeGlow);
		SetConfigInt("xc_items_sparkles", p.m_Sparkles);
	}
	Description(Selected == 3 ? Tr("Your own mix, change anything below") : (Selected == 0 ? Tr("For weak computers: no blur, no bloom, simple map") : (Selected == 1 ? Tr("Balanced: blur and light bloom") : Tr("Everything on"))));
	// each effect by hand
	ToggleRow(Tr("Detailed map"), "gfx_high_detail", &g_Config.m_GfxHighDetail);
	ToggleRow(Tr("Blur the game behind the menu"), "xc_menu_blur", &g_Config.m_XcMenuBlur);
	ToggleRow(Tr("Blur own background"), "xc_menu_bg_blur", &g_Config.m_XcMenuBgBlur);
	ToggleRow(Tr("Neon glow"), "xc_glow", &g_Config.m_XcGlow);
	ToggleRow(Tr("Sparkles"), "xc_items_sparkles", &g_Config.m_XcItemsSparkles);
}
