#include "feedback.h"
#include "icons.h"
#include "lang.h"
#include "menu.h"
#include "share_xc2.h"
#include "theme.h"
#include "widgets.h"

#include <base/io.h>
#include <base/str.h>
#include <base/time.h>

#include <engine/client.h>
#include <engine/external/imgui/imgui.h>
#include <engine/input.h>
#include <engine/shared/config.h>
#include <engine/storage.h>

#include <game/client/gameclient.h>

#include <zlib.h>

#include <algorithm>
#include <algorithm>
#include <string_view>
#include <unordered_set>

using namespace XcUi;

static const char *const CONFIG_FOLDER = "xclient/configs";
static const char *const VISUAL_FOLDER = "xclient/visuals";
static const char *const CODE_PREFIX = "XC2:";

// --------------------------------------------------------------------------------------------
// files and codes

void CXcMenu::ConfigPath(const char *pName, char *pBuf, int BufSize) const
{
	str_format(pBuf, BufSize, "%s/%s.cfg", m_VisualConfigs ? VISUAL_FOLDER : CONFIG_FOLDER, pName);
}

// settings that belong to this client and never go into a config or a code: the id and the secret of the shared
// cosmetics (whoever has them could show their look as yours) and the address of the service
static bool PrivateSetting(const char *pName)
{
	return str_startswith(pName, "xc_share_track") || str_startswith(pName, "xc_cosmetics_id") || str_startswith(pName, "xc_cosmetics_secret") || str_startswith(pName, "xc_cosmetics_url");
}

std::string CXcMenu::CurrentConfigText() const
{
	// every XClient setting, written as console commands
	std::string Text = "# Exora Client config\n";
	char aLine[1024];
	char aEscaped[512];
#define MACRO_CONFIG_INT(Name, ScriptName, Def, Min, Max, Save, Desc) \
	if(!PrivateSetting(#ScriptName)) { \
	str_format(aLine, sizeof(aLine), "%s %d\n", #ScriptName, g_Config.m_##Name); \
	Text += aLine; }
#define MACRO_CONFIG_COL(Name, ScriptName, Def, Save, Desc) \
	str_format(aLine, sizeof(aLine), "%s %u\n", #ScriptName, (unsigned)g_Config.m_##Name); \
	Text += aLine;
#define MACRO_CONFIG_STR(Name, ScriptName, Len, Def, Save, Desc) \
	if(!PrivateSetting(#ScriptName)) \
	{ \
		char *pDst = aEscaped; \
		str_escape(&pDst, g_Config.m_##Name, aEscaped + sizeof(aEscaped)); \
		str_format(aLine, sizeof(aLine), "%s \"%s\"\n", #ScriptName, aEscaped); \
		Text += aLine; \
	}
#include <engine/shared/config_variables_xclient.h>
#undef MACRO_CONFIG_INT
#undef MACRO_CONFIG_COL
#undef MACRO_CONFIG_STR
	return Text;
}

// Only registered visual settings may be saved or applied, including when importing a full XC1 code.
static bool VisualSetting(std::string_view Name)
{
	static const std::unordered_set<std::string_view> s_Registered = {
#define MACRO_CONFIG_INT(Name, ScriptName, ...) #ScriptName,
#define MACRO_CONFIG_COL(Name, ScriptName, ...) #ScriptName,
#define MACRO_CONFIG_STR(Name, ScriptName, ...) #ScriptName,
#include <engine/shared/config_variables_xclient.h>
#undef MACRO_CONFIG_INT
#undef MACRO_CONFIG_COL
#undef MACRO_CONFIG_STR
	};
	if(!s_Registered.count(Name) || Name.substr(0, 3) != "xc_")
		return false;
	Name.remove_prefix(3);
	if(Name == "fx_style" || Name == "fx_over_tiles" || Name == "hats_over_tiles")
		return true;
	static const std::unordered_set<std::string_view> s_Effects = {
		"bloom", "fxglow", "fxtune", "impact", "hit", "weather", "jump", "land", "run", "trail",
		"items", "projectile", "laser", "freeze", "hammer", "explosion", "replace", "crosshair",
		"motion", "speed", "world", "vignette", "finish", "death", "spawn", "teleport", "checkpoint",
		"dummy", "team", "friend", "name", "jelly", "flying", "floaters", "screen", "camera", "flash",
		"shake", "hat", "cape", "scarf", "accessory", "hook", "glow", "block", "ambience", "particles",
		"weapon", "swing", "tee", "3d"};
	return s_Effects.count(Name.substr(0, Name.find('_'))) != 0;
}

std::string CXcMenu::FilterConfig(const std::string &Text, bool VisualsOnly)
{
	// a config may come from anyone: only XClient settings get through, no binds, no connect, no exec
	std::string Result;
	size_t Start = 0;
	while(Start < Text.size())
	{
		size_t End = Text.find('\n', Start);
		if(End == std::string::npos)
			End = Text.size();
		std::string Line = Text.substr(Start, End - Start);
		Start = End + 1;
		if(!Line.empty() && Line.back() == '\r')
			Line.pop_back();
		if(Line.empty() || Line[0] == '#')
			continue;
		// one command per line, no command separators
		if(Line.compare(0, 3, "xc_") != 0 || Line.find(';') != std::string::npos || PrivateSetting(Line.c_str()))
			continue;
		if(VisualsOnly)
		{
			const size_t Space = Line.find(' ');
			if(Space == std::string::npos || Space + 1 == Line.size() || Line.find('\r') != std::string::npos || Line.find('\0') != std::string::npos ||
				!VisualSetting(std::string_view(Line).substr(0, Space)))
				continue;
		}
		Result += Line;
		Result += '\n';
	}
	return Result;
}

// XC2 is a lossless delta against a fixed dictionary, independent of the receiver's
// current profile. A missing setting must stay missing, not reset to its default.
static std::vector<std::string_view> ShareRows(bool VisualsOnly)
{
	std::vector<std::string_view> vRows;
	std::string_view Dictionary(XC2_DICTIONARY);
	while(!Dictionary.empty())
	{
		const size_t End = Dictionary.find('\n');
		if(!VisualsOnly || Dictionary.front() == '+')
			vRows.push_back(Dictionary.substr(1, End - 1));
		Dictionary.remove_prefix(End + 1);
	}
	return vRows;
}

static std::string PackSettings(std::string_view Text, bool VisualsOnly)
{
	const auto vRows = ShareRows(VisualsOnly);
	std::string Packed(1, VisualsOnly ? 'V' : 'F');
	size_t Index = 0;
	while(!Text.empty())
	{
		const size_t End = Text.find('\n');
		const auto Line = Text.substr(0, End);
		Text.remove_prefix(std::min(End, Text.size() - 1) + 1);
		const size_t Space = Line.find(' ');
		const auto Name = Line.substr(0, Space);
		size_t Match = Index;
		while(Match < vRows.size() && vRows[Match].substr(0, vRows[Match].find(' ')) != Name)
			++Match;
		if(Match == vRows.size() || Space == std::string_view::npos)
		{
			Packed += '!';
			Packed += Line;
			Packed += '\n';
			continue;
		}
		Packed.append(Match - Index, '-');
		Index = Match + 1;
		if(Line == vRows[Match])
			Packed += '.';
		else
		{
			Packed += ':';
			Packed += Line.substr(Space + 1);
			Packed += '\n';
		}
	}
	return Packed;
}

static bool UnpackSettings(std::string_view Packed, std::string &Text)
{
	if(Packed.empty() || (Packed.front() != 'V' && Packed.front() != 'F'))
		return false;
	const auto vRows = ShareRows(Packed.front() == 'V');
	Packed.remove_prefix(1);
	std::string Result;
	size_t Index = 0;
	while(!Packed.empty())
	{
		const char Op = Packed.front();
		Packed.remove_prefix(1);
		if(Op != '!' && Index >= vRows.size())
			return false;
		if(Op == '-')
		{
			++Index;
			continue;
		}
		if(Op == '.')
			Result += vRows[Index++];
		else if(Op == ':' || Op == '!')
		{
			const size_t End = Packed.find('\n');
			if(End == std::string_view::npos)
				return false;
			if(Op == ':')
			{
				const auto Row = vRows[Index++];
				Result += Row.substr(0, Row.find(' ') + 1);
			}
			Result += Packed.substr(0, End);
			Packed.remove_prefix(End + 1);
		}
		else
			return false;
		Result += '\n';
		if(Result.size() > 64 * 1024)
			return false;
	}
	Text.swap(Result);
	return true;
}

std::string CXcMenu::EncodeConfig(const std::string &Text, bool VisualsOnly)
{
	const std::string Packed = PackSettings(Text, VisualsOnly);
	std::vector<unsigned char> vCompressed(compressBound((uLong)Packed.size()));
	uLongf CompressedSize = (uLongf)vCompressed.size();
	if(compress2(vCompressed.data(), &CompressedSize, (const Bytef *)Packed.data(), (uLong)Packed.size(), Z_BEST_COMPRESSION) != Z_OK)
		return "";
	std::string Code(CODE_PREFIX);
	std::vector<char> vBase64(CompressedSize * 4 / 3 + 8);
	str_base64(vBase64.data(), (int)vBase64.size(), vCompressed.data(), (int)CompressedSize);
	Code += vBase64.data();
	return Code;
}

bool CXcMenu::DecodeConfig(const char *pCode, std::string &Text)
{
	// accept codes with spaces or line breaks from chat or messengers
	std::string Clean;
	for(const char *p = pCode; *p; p++)
		if(!str_isspace(*p))
			Clean += *p;
	const bool Legacy = Clean.compare(0, 4, "XC1:") == 0;
	if(!Legacy && Clean.compare(0, str_length(CODE_PREFIX), CODE_PREFIX) != 0)
		return false;
	std::vector<unsigned char> vCompressed(Clean.size());
	const int CompressedSize = str_base64_decode(vCompressed.data(), (int)vCompressed.size(), Clean.c_str() + str_length(CODE_PREFIX));
	if(CompressedSize <= 0)
		return false;
	std::vector<unsigned char> vText(64 * 1024);
	uLongf TextSize = (uLongf)vText.size();
	if(uncompress(vText.data(), &TextSize, vCompressed.data(), CompressedSize) != Z_OK)
		return false;
	if(!Legacy)
		return UnpackSettings(std::string_view((const char *)vText.data(), TextSize), Text);
	Text.assign((const char *)vText.data(), TextSize);
	return true;
}

bool CXcMenu::WriteConfig(const char *pName, const std::string &Text)
{
	Storage()->CreateFolder("xclient", IStorage::TYPE_SAVE);
	Storage()->CreateFolder(m_VisualConfigs ? VISUAL_FOLDER : CONFIG_FOLDER, IStorage::TYPE_SAVE);
	char aPath[IO_MAX_PATH_LENGTH];
	ConfigPath(pName, aPath, sizeof(aPath));
	IOHANDLE File = Storage()->OpenFile(aPath, IOFLAG_WRITE, IStorage::TYPE_SAVE);
	if(!File)
		return false;
	const bool Written = io_write(File, Text.data(), (unsigned)Text.size()) == Text.size();
	if(io_close(File) != 0 || !Written)
		return false;
	m_ConfigsDirty = true;
	return true;
}

bool CXcMenu::ReadConfig(const char *pName, std::string &Text) const
{
	char aPath[IO_MAX_PATH_LENGTH];
	ConfigPath(pName, aPath, sizeof(aPath));
	void *pData;
	unsigned Size;
	if(!Storage()->ReadFile(aPath, IStorage::TYPE_SAVE, &pData, &Size))
		return false;
	Text.assign((const char *)pData, Size);
	free(pData);
	return true;
}

std::vector<CXcMenu::SConfigEntry> CXcMenu::ListConfigFiles(const char *pFolder)
{
	std::vector<SConfigEntry> vFiles;
	Storage()->ListDirectoryInfo(IStorage::TYPE_SAVE, pFolder, [](const CFsFileInfo *pInfo, int IsDir, int, void *pUser) {
		const char *pName = pInfo->m_pName;
		const int Length = str_length(pName);
		if(!IsDir && Length > 4 && str_comp(pName + Length - 4, ".cfg") == 0)
			static_cast<std::vector<SConfigEntry> *>(pUser)->push_back({std::string(pName, Length - 4), (long long)pInfo->m_TimeModified});
		return 0;
	}, &vFiles);
	return vFiles;
}

void CXcMenu::RefreshConfigList()
{
	m_vConfigs = ListConfigFiles(m_VisualConfigs ? VISUAL_FOLDER : CONFIG_FOLDER);
	// newest first
	std::sort(m_vConfigs.begin(), m_vConfigs.end(), [](const SConfigEntry &a, const SConfigEntry &b) { return a.m_Modified > b.m_Modified; });
	m_ConfigsDirty = false;
}

static void SanitizeName(char *pName)
{
	str_sanitize_filename(pName);
	for(char *p = pName; *p; p++)
		if(*p == '/' || *p == '\\' || *p == '.')
			*p = '_';
}

// --------------------------------------------------------------------------------------------
// page

void CXcMenu::OpenThemePresets()
{
	m_Page = PAGE_SETTINGS;
	m_SettingsSection = SETTINGS_INTERFACE;
	m_ScrollTarget = 0.0f;
	HighlightCard("##presets");
	m_ScrollToHighlight = true;
}

void CXcMenu::RenderConfigs(bool VisualsOnly)
{
	if(m_VisualConfigs != VisualsOnly)
	{
		m_VisualConfigs = VisualsOnly;
		m_ConfigsDirty = true;
		m_SelectedConfig.clear();
		m_SelectedCode.clear();
		m_RenameFor.clear();
		m_aNewConfigName[0] = m_aImportCode[0] = m_aRenameBuffer[0] = '\0';
		m_DeleteArmedUntil = 0.0f;
	}
	const auto Snapshot = [&]() {
		const std::string Text = CurrentConfigText();
		return VisualsOnly ? "# Exora visuals\n" + FilterConfig(Text, true) : Text;
	};
	// A full config must never capture an unconfirmed theme.
	CancelThemePreview();
	const STheme &t = Theme();
	if(m_ConfigsDirty)
		RefreshConfigList();

	const ImVec2 Area = ImGui::GetContentRegionAvail();
	const bool Stack = Area.x < S(660.0f);
	const float DetailsWidth = Stack ? Area.x : S(340.0f);
	const float ListWidth = Stack ? Area.x : Area.x - DetailsWidth - S(16.0f);
	const float PaneHeight = Stack ? (Area.y - S(16.0f)) * 0.5f : Area.y;
	const ImVec2 ListPos = ImGui::GetCursorScreenPos();

	ImGui::BeginChild("##config_list", ImVec2(ListWidth, PaneHeight), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
	Header(VisualsOnly ? Tr("Visual configs") : Tr("Configs"));
	Description(VisualsOnly ? Tr("Save and share visual effects and cosmetics only.") : Tr("Your Exora Client settings, saved locally. Share a config with a short code."));
	ImGui::Dummy(ImVec2(0.0f, S(8.0f)));

	if(!VisualsOnly && Button(Tr("Theme presets"), false, -1.0f))
		OpenThemePresets();

	BeginCardGrid("##config_actions", ListWidth < S(500.0f) ? 1 : 2);
	if(BeginCard("##new", Tr("New config"), VisualsOnly ? nullptr : Tr("Saves your current settings")))
	{
		InputText("##new_name", m_aNewConfigName, sizeof(m_aNewConfigName), Tr("Config name"));
		if(Button(Tr("Save current"), true, -1.0f))
		{
			char aName[32];
			str_copy(aName, m_aNewConfigName[0] ? m_aNewConfigName : "config");
			SanitizeName(aName);
			char aPath[IO_MAX_PATH_LENGTH];
			ConfigPath(aName, aPath, sizeof(aPath));
			if(Storage()->FileExists(aPath, IStorage::TYPE_SAVE))
				Toast(Tr("A file with this name already exists"), TOAST_ERROR);
			else if(WriteConfig(aName, Snapshot()))
			{
				m_SelectedConfig = aName;
				m_SelectedCode.clear();
				m_aNewConfigName[0] = '\0';
				Toast(Tr("Saved"));
			}
			else
				Toast(Tr("Could not save"), TOAST_ERROR);
		}
		EndCard();
	}
	if(BeginCard("##import", Tr("Import"), Tr("Paste a config code from a friend")))
	{
		InputText("##import_code", m_aImportCode, sizeof(m_aImportCode), "XC2:...");
		if(Button(Tr("Import"), false, -1.0f))
		{
			std::string Text;
			const bool Decoded = DecodeConfig(m_aImportCode, Text);
			const std::string Safe = Decoded ? FilterConfig(Text, VisualsOnly) : "";
			if(Safe.empty())
				Toast(Decoded && VisualsOnly ? Tr("No visual settings found") : Tr("This code is not a valid config"), TOAST_ERROR);
			else
			{
				char aName[32], aPath[IO_MAX_PATH_LENGTH];
				int Number = (int)m_vConfigs.size();
				do
				{
					str_format(aName, sizeof(aName), "imported_%d", ++Number);
					ConfigPath(aName, aPath, sizeof(aPath));
				} while(Storage()->FileExists(aPath, IStorage::TYPE_SAVE));
				if(WriteConfig(aName, (VisualsOnly ? "# Exora visuals\n" : "# Exora Client config (imported)\n") + Safe))
				{
					m_SelectedConfig = aName;
					m_SelectedCode.clear();
					m_aImportCode[0] = '\0';
					Toast(Tr("Imported"));
				}
				else
					Toast(Tr("Could not save"), TOAST_ERROR);
			}
		}
		EndCard();
	}
	EndCardGrid();

	ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
	Title(Tr("Saved configs"));
	if(m_vConfigs.empty())
		Description(Tr("No configs yet"));

	// config cards, three per row
	const float Gap = S(12.0f);
	const int Columns = std::max(1, (int)((ImGui::GetContentRegionAvail().x + Gap) / (S(220.0f) + Gap)));
	const float CardWidth = (ImGui::GetContentRegionAvail().x - Gap * (Columns - 1)) / Columns;
	const float CardHeight = S(72.0f);
	ImDrawList *pDraw = ImGui::GetWindowDrawList();
	for(size_t i = 0; i < m_vConfigs.size(); i++)
	{
		const SConfigEntry &Entry = m_vConfigs[i];
		if(i % Columns != 0)
			ImGui::SameLine(0.0f, Gap);
		const ImVec2 Min = ImGui::GetCursorScreenPos();
		const ImVec2 Max(Min.x + CardWidth, Min.y + CardHeight);
		ImGui::PushID(Entry.m_Name.c_str());
		if(ImGui::InvisibleButton("##config", ImVec2(CardWidth, CardHeight)))
		{
			m_SelectedConfig = Entry.m_Name;
			m_SelectedCode.clear();
		}
		const bool Hovered = ImGui::IsItemHovered();
		const ImGuiID Id = ImGui::GetItemID();
		ImGui::PopID();
		const float Hover = Animate(Id, Hovered ? 1.0f : 0.0f, 16.0f);
		const float Select = Animate(Id + 1, m_SelectedConfig == Entry.m_Name ? 1.0f : 0.0f, 16.0f);
		pDraw->AddRectFilled(Min, Max, Col(Mix(t.m_Card, t.m_CardHover, Hover)), S(12.0f));
		pDraw->AddRect(Min, Max, Col(Mix(t.m_Border, t.m_Accent, Select)), S(12.0f), 0, 1.0f + Select);
		ImFont *pLabel = Fonts().m_pLabel;
		ImFont *pSmall = Fonts().m_pSmall;
		const ImVec4 Clip(Min.x + S(14.0f), Min.y, Max.x - S(14.0f), Max.y);
		char aTitle[96];
		str_format(aTitle, sizeof(aTitle), "%s  %s", XC_ICON_FOLDER, Entry.m_Name.c_str());
		pDraw->AddText(pLabel, pLabel->FontSize, ImVec2(Min.x + S(14.0f), Min.y + S(14.0f)), Col(t.m_Text), aTitle, nullptr, 0.0f, &Clip);
		char aDate[64];
		str_timestamp_ex((time_t)Entry.m_Modified, aDate, sizeof(aDate), "%d.%m.%Y %H:%M");
		pDraw->AddText(pSmall, pSmall->FontSize, ImVec2(Min.x + S(14.0f), Max.y - S(14.0f) - pSmall->FontSize), Col(t.m_TextMuted), aDate, nullptr, 0.0f, &Clip);
	}
	ImGui::EndChild();

	// details of the selected config
	ImGui::SetCursorScreenPos(Stack ? ImVec2(ListPos.x, ListPos.y + PaneHeight + S(16.0f)) : ImVec2(ListPos.x + ListWidth + S(16.0f), ListPos.y));
	ImGui::BeginChild("##config_details_area", ImVec2(DetailsWidth, PaneHeight), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar);
	const ImVec2 PanelMin = ImGui::GetCursorScreenPos();
	PanelRect(ImGui::GetWindowDrawList(), PanelMin, ImVec2(PanelMin.x + DetailsWidth, PanelMin.y + PaneHeight), S(14.0f), t.m_Card);
	const float Pad = S(18.0f);
	ImGui::SetCursorScreenPos(ImVec2(PanelMin.x + Pad, PanelMin.y + Pad));
	ImGui::BeginChild("##config_details", ImVec2(DetailsWidth - Pad * 2.0f, PaneHeight - Pad * 2.0f), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
	const auto Selected = std::find_if(m_vConfigs.begin(), m_vConfigs.end(), [&](const SConfigEntry &Entry) { return Entry.m_Name == m_SelectedConfig; });
	// the rename field follows the selection, however it changed (click, save, import, rename)
	if(m_RenameFor != m_SelectedConfig)
	{
		m_RenameFor = m_SelectedConfig;
		str_copy(m_aRenameBuffer, m_SelectedConfig.c_str());
		m_DeleteArmedUntil = 0.0f;
	}
	if(Selected == m_vConfigs.end())
	{
		Title(Tr("Configs"));
		Description(Tr("Pick a config to load, rename or share it"));
	}
	else
	{
		ImGui::PushFont(Fonts().m_pHeader);
		ImGui::TextColored(t.m_Text, "%s", Selected->m_Name.c_str());
		ImGui::PopFont();
		char aDate[64];
		str_timestamp_ex((time_t)Selected->m_Modified, aDate, sizeof(aDate), "%d.%m.%Y %H:%M");
		Description(aDate);
		ImGui::Dummy(ImVec2(0.0f, S(4.0f)));

		char aPath[IO_MAX_PATH_LENGTH];
		ConfigPath(Selected->m_Name.c_str(), aPath, sizeof(aPath));
		if(Button(Tr("Load"), true, -1.0f))
		{
			// run only the XClient settings, even if the file was edited by hand
			std::string Text;
			if(ReadConfig(Selected->m_Name.c_str(), Text))
			{
				const std::string Safe = FilterConfig(Text, VisualsOnly);
				size_t Start = 0;
				while(Start < Safe.size())
				{
					const size_t End = Safe.find('\n', Start);
					const std::string Line = Safe.substr(Start, End - Start);
					Console()->ExecuteLine(Line.c_str(), IConsole::CLIENT_ID_UNSPECIFIED, false);
					Start = End == std::string::npos ? Safe.size() : End + 1;
				}
				if(Safe.empty())
					Toast(VisualsOnly ? Tr("No visual settings found") : Tr("This code is not a valid config"), TOAST_ERROR);
				else
					Toast(Tr("Loaded"));
			}
		}
		if(Button(Tr("Overwrite with current"), false, -1.0f))
		{
			if(WriteConfig(Selected->m_Name.c_str(), Snapshot()))
			{
				m_SelectedCode.clear();
				Toast(Tr("Saved"));
			}
			else
				Toast(Tr("Could not save"), TOAST_ERROR);
		}

		ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
		ParamLabel(Tr("Rename"));
		InputText("##rename", m_aRenameBuffer, sizeof(m_aRenameBuffer));
		if(Button(Tr("Rename"), false, -1.0f) && m_aRenameBuffer[0])
		{
			char aNewName[32];
			str_copy(aNewName, m_aRenameBuffer);
			SanitizeName(aNewName);
			char aNewPath[IO_MAX_PATH_LENGTH];
			ConfigPath(aNewName, aNewPath, sizeof(aNewPath));
			if(Storage()->FileExists(aNewPath, IStorage::TYPE_SAVE))
				Toast(Tr("A file with this name already exists"), TOAST_ERROR);
			else if(Storage()->RenameFile(aPath, aNewPath, IStorage::TYPE_SAVE))
			{
				m_SelectedConfig = aNewName;
				m_ConfigsDirty = true;
				Toast(Tr("Renamed"));
			}
		}

		// delete needs a second click within three seconds
		const bool Armed = ImGui::GetTime() < m_DeleteArmedUntil;
		if(Button(Armed ? Tr("Click again to delete") : Tr("Delete"), false, -1.0f))
		{
			if(Armed)
			{
				Storage()->RemoveFile(aPath, IStorage::TYPE_SAVE);
				m_SelectedConfig.clear();
				m_ConfigsDirty = true;
				m_DeleteArmedUntil = 0.0f;
				Toast(Tr("Deleted"));
			}
			else
			{
				m_DeleteArmedUntil = (float)ImGui::GetTime() + 3.0f;
			}
		}

		ImGui::Dummy(ImVec2(0.0f, S(6.0f)));
		Title(Tr("Share code"));
		if(m_SelectedCode.empty())
		{
			std::string Text;
			if(ReadConfig(m_SelectedConfig.c_str(), Text))
				m_SelectedCode = EncodeConfig(FilterConfig(Text, VisualsOnly), VisualsOnly);
		}
		ImGui::PushFont(Fonts().m_pSmall);
		ImGui::PushTextWrapPos(0.0f);
		ImGui::TextColored(t.m_TextMuted, "%.120s%s", m_SelectedCode.c_str(), m_SelectedCode.size() > 120 ? "..." : "");
		ImGui::PopTextWrapPos();
		ImGui::PopFont();
		if(Button(Tr("Copy code"), false, -1.0f))
		{
			Input()->SetClipboardText(m_SelectedCode.c_str());
			Toast(Tr("Code copied"));
		}
	}
	ImGui::EndChild();
	ImGui::EndChild();
}
