// Map details and records for the current community.
#include "feedback.h"
#include "icons.h"
#include "lang.h"
#include "map_info.h"
#include "menu.h"
#include "theme.h"
#include "widgets.h"

#include <base/str.h>
#include <base/time.h>

#include <engine/client.h>
#include <engine/external/imgui/imgui.h>
#include <engine/external/imgui/imgui_internal.h>
#include <engine/external/json-parser/json.h>
#include <engine/http.h>
#include <engine/shared/config.h>
#include <engine/serverbrowser.h>
#include <engine/storage.h>

#include <game/client/gameclient.h>

#include <algorithm>
#include <cstdlib>
#include <ctime>

using namespace XcUi;

// Shared HTTPS reader. The bundled catalog remains available offline.
std::shared_ptr<IHttpRequest> CXcMenu::KogGet(const char *pPath)
{
	char aUrl[640];
	str_format(aUrl, sizeof(aUrl), "https://pnvkeyftg.lol/exora/kog/v1/%s", pPath);
	auto pTask = HttpGet(aUrl);
	pTask->Timeout(CTimeout{6000, 45000, 0, 0});
	pTask->FailOnErrorStatus(false);
	pTask->MaxResponseSize(4 * 1024 * 1024);
	return pTask;
}

bool CXcMenu::IsKogServer(const CServerInfo &Info)
{
	return str_comp_nocase(Info.m_aCommunityId, "kog") == 0 ||
		str_comp_nocase(Info.m_aGameType, "KoG") == 0 ||
		str_find_nocase(Info.m_aName, "kog.tw") ||
		str_find_nocase(Info.m_aName, "[KoG]") ||
		str_find_nocase(Info.m_aName, "KoG |") ||
		str_find_nocase(Info.m_aName, "King of Gores");
}

void CXcMenu::UpdateKogCatalog()
{
	if(!m_KogCatalogInitialized)
	{
		m_KogCatalogInitialized = true;
		if(char *pData = Storage()->ReadFileStr("kog_maps.json", IStorage::TYPE_ALL))
		{
			if(json_value *pJson = json_parse(pData, str_length(pData)))
			{
				ParseKogCatalog(*pJson, m_KogCatalog);
				json_value_free(pJson);
			}
			free(pData);
		}
	}
	const int64_t Now = time_get();
	if(m_pKogCatalogTask && m_pKogCatalogTask->Done())
	{
		bool Loaded = false;
		if(m_pKogCatalogTask->State() == EHttpState::DONE && m_pKogCatalogTask->StatusCode() == 200)
		{
			if(json_value *pJson = m_pKogCatalogTask->ResultJson())
			{
				Loaded = ParseKogCatalog(*pJson, m_KogCatalog);
				json_value_free(pJson);
			}
		}
		m_pKogCatalogTask.reset();
		m_KogCatalogNext = Now + (Loaded ? 3600 : 300) * time_freq();
	}
	if(!m_pKogCatalogTask && Now >= m_KogCatalogNext)
	{
		m_pKogCatalogTask = KogGet("maps");
		Http()->Run(m_pKogCatalogTask);
	}
}

// Compare names loosely only in the catalog. A vote always requires the
// complete map name from a current server option, never a partial match.
static std::string KogSearchKey(const char *pText)
{
	std::string Key;
	for(; *pText; ++pText)
	{
		const char C = *pText;
		if(C != ' ' && C != '_' && C != '-' && C != '.')
			Key += C >= 'A' && C <= 'Z' ? (char)(C + 'a' - 'A') : C;
	}
	return Key;
}

static std::vector<std::string> KogMatches(const TKogCatalog &Catalog, const char *pQuery)
{
	const std::string Query = KogSearchKey(pQuery);
	std::vector<std::string> vMatches;
	if(Query.empty())
		return vMatches;
	int Best = 100;
	for(const auto &Entry : Catalog)
	{
		const auto &Name = Entry.first;
		if(str_comp_nocase(Name.c_str(), pQuery) == 0)
			return {Name};
		const std::string Key = KogSearchKey(Name.c_str());
		int Score;
		if(Key == Query)
			Score = 0;
		else if(Query.size() >= 3 && Key.find(Query) == 0)
			Score = 1;
		else if(Query.size() >= 3 && Key.find(Query) != std::string::npos)
			Score = 2;
		else
		{
			const int Limit = Query.size() >= 8 ? 2 : 1;
			if(Best < 3 || Query.size() < 4 || std::abs((int)Key.size() - (int)Query.size()) > Limit)
				continue;
			const int Distance = str_utf8_dist(Query.c_str(), Key.c_str());
			if(Distance > Limit)
				continue;
			Score = 3 + Distance;
		}
		if(Score < Best)
		{
			Best = Score;
			vMatches.clear();
		}
		if(Score == Best && vMatches.size() < 3)
			vMatches.push_back(Name);
	}
	return vMatches;
}

static int KogMapOption(const CVoting &Voting, const char *pName)
{
	int Index = 0;
	for(auto *p = Voting.FirstOption(); p; p = p->m_pNext, ++Index)
	{
		const char *pEnd = str_startswith_nocase(str_skip_whitespaces_const(p->m_aDescription), pName);
		if(!pEnd)
			continue;
		pEnd = str_skip_whitespaces_const(pEnd);
		if(!*pEnd || *pEnd == '|' || str_startswith(pEnd, "│") || str_startswith(pEnd, "┃") || str_startswith(pEnd, "★"))
			return Index;
	}
	return -1;
}

static int KogCategoryOption(const CVoting &Voting, const std::string &Type)
{
	std::string Label;
	for(const char *pCategory : {"Solo", "Easy", "Main", "Hard", "Insane", "Extreme", "Mod", "Mods"})
	{
		if(str_comp_nocase(Type.c_str(), pCategory) == 0)
		{
			Label = str_startswith(pCategory, "Mod") ? "MODS maps with modifications" : Type + " maps";
			break;
		}
	}
	if(Label.empty())
		return -1;
	int Index = 0;
	for(auto *p = Voting.FirstOption(); p; p = p->m_pNext, ++Index)
	{
		const char *pLabel = str_skip_whitespaces_const(p->m_aDescription);
		// Only unchecked boxes. The checked category must not be toggled off.
		const char *pAfter = str_startswith(pLabel, "\xe2\x98\x90");
		if(!pAfter)
			pAfter = str_startswith(pLabel, "\xe2\x96\xa1");
		if(pAfter)
			pLabel = str_skip_whitespaces_const(pAfter);
		if(str_comp_nocase(pLabel, Label.c_str()) == 0)
			return Index;
	}
	return -1;
}

// KoG can send the category checkboxes well before the map options.
static bool KogHasMapList(const CVoting &Voting)
{
	for(auto *p = Voting.FirstOption(); p; p = p->m_pNext)
	{
		if(str_find(p->m_aDescription, "CHANGE MAP") || str_find(p->m_aDescription, "★") || str_find(p->m_aDescription, "✰"))
			return true;
	}
	return false;
}

bool CXcMenu::HandleKogMap(const char *pLine)
{
	const char *pQuery = str_startswith_nocase(pLine, "/map");
	if(!pQuery || (*pQuery && *pQuery != ' ') || Client()->State() != IClient::STATE_ONLINE || !IsKogServer(Client()->ServerInfo()))
		return false;
	m_KogWantedMap.clear();
	pQuery = str_skip_whitespaces_const(pQuery);
	auto &Chat = GameClient()->m_Chat;
	auto &Voting = GameClient()->m_Voting;
	if(!*pQuery)
		Chat.Echo(Tr("Usage: /map <map name>"));
	else if(Voting.IsVoting())
		Chat.Echo(Tr("A vote is already running."));
	else
	{
		UpdateKogCatalog();
		const auto vNames = KogMatches(m_KogCatalog, pQuery);
		if(vNames.empty())
			Chat.Echo(Tr("No matching KoG map found."));
		else if(vNames.size() > 1)
		{
			std::string Message = Tr("Be more specific: ");
			for(size_t i = 0; i < vNames.size(); ++i)
				Message += (i ? ", " : "") + vNames[i];
			Chat.Echo(Message.c_str());
		}
		else
		{
			m_KogWantedMap = vNames.front();
			m_KogWantedType = m_KogCatalog.at(m_KogWantedMap).m_Type;
			m_KogVoteConn = g_Config.m_ClDummy;
			m_KogCategorySent = false;
			m_KogListNotice = false;
			m_KogOptionCount = Voting.NumOptions();
			// Dispatch after chat closes. Never retain an index across a list refresh.
			m_KogCheckAfter = time_get() + time_freq() / 4;
			m_KogVoteDeadline = time_get() + 45 * time_freq();
		}
	}
	return true;
}

void CXcMenu::OnUpdate()
{
	if(m_KogWantedMap.empty())
		return;
	if(Client()->State() != IClient::STATE_ONLINE || g_Config.m_ClDummy != m_KogVoteConn || !IsKogServer(Client()->ServerInfo()))
	{
		m_KogWantedMap.clear();
		return;
	}
	const int64_t Now = time_get();
	if(Now < m_KogCheckAfter)
		return;
	m_KogCheckAfter = Now + time_freq() / 10;
	auto &Voting = GameClient()->m_Voting;
	auto &Chat = GameClient()->m_Chat;
	const auto Finish = [&](const char *pMessage) {
		const std::string Message = Tr(pMessage) + m_KogWantedMap;
		m_KogWantedMap.clear();
		Chat.Echo(Message.c_str());
	};
	const bool HasMaps = KogHasMapList(Voting);
	if(Now >= m_KogVoteDeadline)
	{
		if(Voting.IsVoting())
			Finish("Another vote is still active: ");
		else if(!HasMaps || Voting.IsReceivingOptions())
			Finish("KoG has not finished sending the map list: ");
		else if(m_KogCategorySent && KogCategoryOption(Voting, m_KogWantedType) >= 0)
			Finish("KoG did not switch categories for ");
		else
			Finish("Map missing from this server's list: ");
		return;
	}
	if(Voting.IsVoting() || Chat.IsActive())
		return;
	if(m_KogOptionCount != Voting.NumOptions())
	{
		m_KogOptionCount = Voting.NumOptions();
		m_KogCheckAfter = Now + time_freq() / 4;
		return;
	}
	const int Index = KogMapOption(Voting, m_KogWantedMap.c_str());
	if(Index >= 0)
	{
		// A received option is usable even on servers that omit group-end.
		Voting.CallvoteOption(Index, "", false);
		Finish("Map vote requested: ");
		return;
	}
	if(!HasMaps || Voting.IsReceivingOptions())
	{
		if(!m_KogListNotice)
		{
			Chat.Echo(Tr("Waiting for KoG to send the map list..."));
			m_KogListNotice = true;
		}
		return;
	}
	if(m_KogCategorySent)
		return;
	if(m_KogWantedType == "Unknown")
	{
		Finish("Unknown category. Select it in the server votes first: ");
		return;
	}
	const int Category = KogCategoryOption(Voting, m_KogWantedType);
	if(Category >= 0)
	{
		m_KogCategorySent = true;
		m_KogVoteDeadline = Now + 30 * time_freq();
		Voting.CallvoteOption(Category, "", false);
		Chat.Echo((Tr("Requesting the map category for ") + m_KogWantedMap).c_str());
	}
	else if(!m_KogListNotice)
	{
		Chat.Echo(Tr("Waiting for KoG to send the map list..."));
		m_KogListNotice = true;
	}
}

void CXcMenu::ConKogMaps(IConsole::IResult *pResult, void *pUserData)
{
	auto *pMenu = static_cast<CXcMenu *>(pUserData);
	pMenu->UpdateKogCatalog();
	const char *pFilter = pResult->NumArguments() ? pResult->GetString(0) : "";
	const int Page = pResult->NumArguments() > 1 ? std::clamp(pResult->GetInteger(1), 1, 1000) : 1;
	constexpr int PerPage = 20;
	int Matches = 0;
	char aLine[256];
	for(const auto &[Name, Difficulty] : pMenu->m_KogCatalog)
	{
		if(*pFilter && !str_find_nocase(Name.c_str(), pFilter) && !str_find_nocase(Difficulty.m_Type.c_str(), pFilter))
			continue;
		if(Matches++ / PerPage != Page - 1)
			continue;
		str_format(aLine, sizeof(aLine), "%s  ·  %s  %d/5", Name.c_str(), Difficulty.m_Type.c_str(), Difficulty.m_Stars);
		pMenu->Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "KoG", aLine);
	}
	str_format(aLine, sizeof(aLine), Tr("Maps found: %d | Page %d/%d"), Matches, Page, std::max(1, (Matches + PerPage - 1) / PerPage));
	pMenu->Console()->Print(IConsole::OUTPUT_LEVEL_STANDARD, "KoG", aLine);
}

const SKogDifficulty *CXcMenu::KogDifficultyFor(const char *pMap)
{
	UpdateKogCatalog();
	const auto It = m_KogCatalog.find(pMap);
	return It == m_KogCatalog.end() ? nullptr : &It->second;
}

void CXcMenu::UpdateMapInfo()
{
	const auto &Server = Client()->ServerInfo();
	const char *pMap = Server.m_aMap;
	const bool Kog = IsKogServer(Server);
	if(!pMap[0])
	{
		m_MapInfoState = STATS_LOADING;
		m_aMapInfoName[0] = 0;
		return;
	}
	if(str_comp(m_aMapInfoName, pMap) != 0 || Kog != m_MapInfoKog ||
		(Kog && !m_pMapTask && time_get() >= m_KogRetryAt))
	{
		if(m_pMapTask)
			m_pMapTask->Abort();
		m_MapInfoKog = Kog;
		str_copy(m_aMapInfoName, pMap);
		char aEscaped[384];
		EscapeUrl(aEscaped, pMap);
		char aUrl[576];
		if(Kog)
		{
			str_format(aUrl, sizeof(aUrl), "map?name=%s&limit=10", aEscaped);
			m_pMapTask = KogGet(aUrl);
		}
		else
		{
			const char *pPlaceholder = str_find(g_Config.m_XcMapInfoUrl, "%s");
			if(pPlaceholder)
				str_format(aUrl, sizeof(aUrl), "%.*s%s%s", (int)(pPlaceholder - g_Config.m_XcMapInfoUrl), g_Config.m_XcMapInfoUrl, aEscaped, pPlaceholder + 2);
			else
				str_format(aUrl, sizeof(aUrl), "%s%s", g_Config.m_XcMapInfoUrl, aEscaped);
			m_pMapTask = HttpGet(aUrl);
			m_pMapTask->Timeout(CTimeout{10000, 0, 500, 10});
			m_pMapTask->MaxResponseSize(8 * 1024 * 1024);
		}
		Http()->Run(m_pMapTask);
		m_MapInfoState = STATS_LOADING;
	}
	if(!m_pMapTask || !m_pMapTask->Done())
		return;
	auto pTask = std::move(m_pMapTask);
	m_MapInfoState = STATS_FAILED;
	if(Kog)
		m_KogRetryAt = time_get() + 60 * time_freq();
	if(pTask->State() != EHttpState::DONE)
		return;
	if(Kog && pTask->StatusCode() != 200)
	{
		if(pTask->StatusCode() == 404)
			m_MapInfoState = STATS_UNKNOWN;
		return;
	}
	json_value *pJson = pTask->ResultJson();
	if(Kog)
	{
		if(pJson && ParseKogMap(*pJson, pMap, m_MapInfo))
		{
			m_MapInfoState = STATS_LOADED;
			m_KogRetryAt = time_get() + (m_MapInfo.m_Stale ? 60 : 300) * time_freq();
			m_KogCatalog[pMap] = {m_MapInfo.m_Type, m_MapInfo.m_Stars};
		}
	}
	else
		m_MapInfoState = pJson && ParseMapInfo(*pJson, m_MapInfo) ? STATS_LOADED : STATS_UNKNOWN;
	if(pJson)
		json_value_free(pJson);
}

// colors of the DDNet server types, like on ddnet.org
static ImVec4 MapTypeColor(const char *pType)
{
	if(str_comp_nocase(pType, "Novice") == 0)
		return ImVec4(0.30f, 0.85f, 0.55f, 1.0f);
	if(str_comp_nocase(pType, "Moderate") == 0)
		return ImVec4(0.98f, 0.80f, 0.25f, 1.0f);
	if(str_comp_nocase(pType, "Brutal") == 0)
		return ImVec4(1.00f, 0.54f, 0.24f, 1.0f);
	if(str_comp_nocase(pType, "Insane") == 0)
		return ImVec4(1.00f, 0.30f, 0.30f, 1.0f);
	if(str_comp_nocase(pType, "Dummy") == 0)
		return ImVec4(0.55f, 0.65f, 1.00f, 1.0f);
	if(str_comp_nocase(pType, "Solo") == 0)
		return ImVec4(0.75f, 0.55f, 1.00f, 1.0f);
	return ImVec4(0.75f, 0.78f, 0.82f, 1.0f);
}

void CXcMenu::RenderMapInfoCard()
{
	UpdateMapInfo();
	const STheme &t = Theme();
	const bool Loaded = m_MapInfoState == STATS_LOADED;
	const char *pMap = Client()->ServerInfo().m_aMap;
	char aSubtitle[160];
	if(Loaded && !m_MapInfo.m_Mapper.empty())
		str_format(aSubtitle, sizeof(aSubtitle), "%s %s", Tr("by"), m_MapInfo.m_Mapper.c_str());
	else
		str_copy(aSubtitle, Tr("Current map"));
	if(!BeginCard("##mapinfo", pMap, aSubtitle))
		return;

	ImDrawList *pDraw = ImGui::GetWindowDrawList();
	const SKogDifficulty *pDifficulty = m_MapInfoKog ? KogDifficultyFor(pMap) : nullptr;
	if(!Loaded && !m_MapInfoKog)
	{
		Description(m_MapInfoState == STATS_LOADING ? Tr("Loading the map from ddnet.org...") : (m_MapInfoState == STATS_UNKNOWN ? Tr("ddnet.org does not know this map: it is new, custom or from another community") : Tr("Could not load the map from ddnet.org")));
		ParamLabel(Tr("Server"));
		ImGui::SameLine();
		ImGui::TextColored(t.m_Text, "%s", Client()->ServerInfo().m_aName);
		EndCard();
		return;
	}

	// The catalog is available even while the local reader is offline.
	if(Loaded || pDifficulty)
	{
		ImFont *pLabel = Fonts().m_pLabel;
		const char *pType = Loaded ? (m_MapInfo.m_Type.empty() ? "?" : m_MapInfo.m_Type.c_str()) : pDifficulty->m_Type.c_str();
		const ImVec4 TypeColor = MapTypeColor(pType);
		const ImVec2 Pos = ImGui::GetCursorScreenPos();
		const ImVec2 TypeSize = pLabel->CalcTextSizeA(pLabel->FontSize, FLT_MAX, 0.0f, pType);
		const float ChipHeight = pLabel->FontSize + S(10.0f);
		const ImVec2 ChipMax(Pos.x + TypeSize.x + S(20.0f), Pos.y + ChipHeight);
		pDraw->AddRectFilled(Pos, ChipMax, Col(TypeColor, 0.16f), S(6.0f));
		pDraw->AddRect(Pos, ChipMax, Col(TypeColor, 0.5f), S(6.0f));
		pDraw->AddText(pLabel, pLabel->FontSize, ImVec2(Pos.x + S(10.0f), Pos.y + S(5.0f)), Col(TypeColor), pType);

		// five stars, the filled ones in the accent color
		ImFont *pIcons = Fonts().m_pSmall;
		const float StarSize = pIcons->FontSize * 1.15f;
		float x = ChipMax.x + S(14.0f);
		for(int i = 0; i < 5; i++)
		{
			const bool Filled = i < (Loaded ? m_MapInfo.m_Stars : pDifficulty->m_Stars);
			DrawIcon(pDraw, pIcons, StarSize, ImVec2(x + StarSize * 0.5f, Pos.y + ChipHeight * 0.5f), Filled ? Col(t.m_Accent) : Col(t.m_TextMuted, 0.35f), XC_ICON_STAR);
			x += StarSize + S(4.0f);
		}
		char aPoints[64];
		if(m_MapInfoKog)
			str_copy(aPoints, "KoG.tw");
		else
			str_format(aPoints, sizeof(aPoints), "%s: %d", Tr("Points"), m_MapInfo.m_Points);
		pDraw->AddText(pLabel, pLabel->FontSize, ImVec2(x + S(10.0f), Pos.y + S(5.0f)), Col(t.m_TextSecondary), aPoints);
		ImGui::Dummy(ImVec2(AvailWidth(), ChipHeight + S(8.0f)));
	}

	if(!Loaded)
	{
		if(m_MapInfoState == STATS_LOADING)
			Description(Tr("Loading KoG records..."));
		else
		{
			Description(m_MapInfoState == STATS_UNKNOWN ? Tr("Map not found on KoG.tw") : Tr("KoG records are temporarily unavailable."));
			if(Button(Tr("Refresh"), false, -1.0f))
				m_KogRetryAt = 0;
		}
	}

	// release, finishes, median time
	if(!m_MapInfoKog)
	{
		char aaValues[3][64];
		if(m_MapInfo.m_Release > 0)
		{
			const time_t Release = (time_t)m_MapInfo.m_Release;
			struct tm Tm;
#if defined(CONF_FAMILY_WINDOWS)
			localtime_s(&Tm, &Release);
#else
			localtime_r(&Release, &Tm);
#endif
			strftime(aaValues[0], sizeof(aaValues[0]), "%d.%m.%Y", &Tm);
		}
		else
			str_copy(aaValues[0], "-");
		str_format(aaValues[1], sizeof(aaValues[1]), "%d", m_MapInfo.m_Finishes);
		if(m_MapInfo.m_MedianTime > 0.0f)
			FormatRaceTime(m_MapInfo.m_MedianTime, aaValues[2], sizeof(aaValues[2]));
		else
			str_copy(aaValues[2], "-");
		const char *apLabels[3] = {Tr("Released"), Tr("Finishes"), Tr("Median time")};
		const float Gap = S(8.0f);
		const float Width = (AvailWidth() - Gap * 2.0f) / 3.0f;
		const float Height = S(58.0f);
		const ImVec2 Start = ImGui::GetCursorScreenPos();
		ImFont *pValue = Fonts().m_pTitle;
		ImFont *pSmall = Fonts().m_pSmall;
		for(int i = 0; i < 3; i++)
		{
			const ImVec2 Min(Start.x + i * (Width + Gap), Start.y);
			const ImVec2 Max(Min.x + Width, Min.y + Height);
			pDraw->AddRectFilled(Min, Max, Col(t.m_Track, 0.6f), S(10.0f));
			pDraw->AddText(pSmall, pSmall->FontSize, ImVec2(Min.x + S(12.0f), Min.y + S(9.0f)), Col(t.m_TextMuted), apLabels[i]);
			pDraw->AddText(pValue, pValue->FontSize, ImVec2(Min.x + S(12.0f), Min.y + S(27.0f)), Col(t.m_Text), aaValues[i]);
		}
		ImGui::Dummy(ImVec2(AvailWidth(), Height + S(6.0f)));
	}

	// the best players: medals for the first three, your own name in the accent color
	const auto RenderRanks = [&](const std::vector<SMapInfo::SRank> &vRanks, const char *pTitle) {
		if(vRanks.empty())
			return;
		ParamLabel(pTitle);
		const ImVec4 aMedals[3] = {ImVec4(1.00f, 0.80f, 0.25f, 1.0f), ImVec4(0.78f, 0.80f, 0.85f, 1.0f), ImVec4(0.85f, 0.55f, 0.32f, 1.0f)};
		ImFont *pLabel = Fonts().m_pLabel;
		ImFont *pSmall = Fonts().m_pSmall;
		const float RowHeight = pLabel->FontSize + S(12.0f);
		for(const SMapInfo::SRank &Rank : vRanks)
		{
			const ImVec2 Pos = ImGui::GetCursorScreenPos();
			const float Width = AvailWidth();
			const bool Own = str_find_nocase(Rank.m_Name.c_str(), Client()->PlayerName()) != nullptr;
			if(Own)
				pDraw->AddRectFilled(Pos, ImVec2(Pos.x + Width, Pos.y + RowHeight), Col(t.m_Accent, 0.12f), S(8.0f));
			// rank badge
			char aRank[16];
			str_format(aRank, sizeof(aRank), "%d", Rank.m_Rank);
			const float Radius = RowHeight * 0.36f;
			const ImVec2 Center(Pos.x + S(6.0f) + Radius, Pos.y + RowHeight * 0.5f);
			const bool Medal = Rank.m_Rank >= 1 && Rank.m_Rank <= 3;
			pDraw->AddCircleFilled(Center, Radius, Medal ? Col(aMedals[Rank.m_Rank - 1], 0.9f) : Col(t.m_Track), 24);
			const ImVec2 RankSize = pSmall->CalcTextSizeA(pSmall->FontSize, FLT_MAX, 0.0f, aRank);
			pDraw->AddText(pSmall, pSmall->FontSize, ImVec2(Center.x - RankSize.x * 0.5f, Center.y - RankSize.y * 0.5f), Medal ? IM_COL32(20, 20, 24, 255) : Col(t.m_TextSecondary), aRank);
			// time on the right, name cut to the room left
			char aTime[32];
			FormatRaceTime(Rank.m_Time, aTime, sizeof(aTime));
			const ImVec2 TimeSize = pLabel->CalcTextSizeA(pLabel->FontSize, FLT_MAX, 0.0f, aTime);
			pDraw->AddText(pLabel, pLabel->FontSize, ImVec2(Pos.x + Width - TimeSize.x - S(8.0f), Pos.y + S(6.0f)), Col(t.m_TextSecondary), aTime);
			ImGui::PushFont(pLabel);
			const ImVec2 NamePos(Center.x + Radius + S(10.0f), Pos.y + S(6.0f));
			const float NameEnd = Pos.x + Width - TimeSize.x - S(20.0f);
			ImGui::PushStyleColor(ImGuiCol_Text, Own ? t.m_Accent : t.m_Text);
			ImGui::RenderTextEllipsis(pDraw, NamePos, ImVec2(NameEnd, NamePos.y + RowHeight), NameEnd, NameEnd, Rank.m_Name.c_str(), nullptr, nullptr);
			ImGui::PopStyleColor();
			ImGui::PopFont();
			ImGui::Dummy(ImVec2(Width, RowHeight + S(2.0f)));
		}
		ImGui::Dummy(ImVec2(0.0f, S(4.0f)));
	};
	if(Loaded)
	{
		if(m_MapInfoKog && m_MapInfo.m_Stale)
			Description(Tr("Showing saved records. KoG.tw is temporarily unavailable."));
		RenderRanks(m_MapInfo.m_vRanks, Tr("Top players"));
		RenderRanks(m_MapInfo.m_vTeamRanks, Tr("Top teams"));
	}

	if(Button(m_MapInfoKog ? Tr("Open on KoG.tw") : Tr("Open on ddnet.org"), false, -1.0f))
	{
		char aEscaped[256];
		EscapeUrl(aEscaped, Loaded ? m_MapInfo.m_Name.c_str() : pMap);
		char aUrl[512];
		str_format(aUrl, sizeof(aUrl), m_MapInfoKog ? "https://kog.tw/#p=maps&map=%s" : "https://ddnet.org/maps/%s", aEscaped);
		Client()->ViewLink(aUrl);
	}
	EndCard();
}
