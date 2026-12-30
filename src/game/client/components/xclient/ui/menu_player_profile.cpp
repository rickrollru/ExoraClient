#include "icons.h"
#include "lang.h"
#include "menu.h"
#include "theme.h"
#include "widgets.h"

#include <base/str.h>
#include <base/time.h>

#include <engine/external/imgui/imgui.h>
#include <engine/external/json-parser/json.h>
#include <engine/http.h>
#include <engine/serverbrowser.h>

#include <game/client/gameclient.h>

#include <algorithm>
#include <cstdio>

using namespace XcUi;

static void DrawProfileHistory(const SXcPlayerProfile &Profile)
{
	const auto &v = Profile.m_vHistory;
	if(v.empty())
		return;
	const auto &T = Theme();
	const auto Bounds = std::minmax_element(v.begin(), v.end(), [](const auto &A, const auto &B) { return A.second < B.second; });
	const int Low = Bounds.first->second;
	const int High = Bounds.second->second;
	const ImVec2 Min = ImGui::GetCursorScreenPos();
	const float Width = std::max(S(24), ImGui::GetContentRegionAvail().x);
	ImGui::Dummy(ImVec2(Width, S(88)));
	auto *pDraw = ImGui::GetWindowDrawList();
	pDraw->AddRectFilled(Min, ImGui::GetItemRectMax(), Col(T.m_Track, 0.4f), S(8));
	const int Last = (int)v.size() - 1;
	const float Step = (Width - S(20)) / std::max(1, Last);
	const int Index = ImGui::IsItemHovered() ? std::clamp((int)((ImGui::GetMousePos().x - Min.x - S(10)) / Step + 0.5f), 0, Last) : Last;
	const auto Point = [&](int i) {
		const float Fraction = High == Low ? 0.5f : (float)(v[i].second - Low) / (High - Low);
		return ImVec2(Min.x + (Last ? S(10) + i * Step : Width * 0.5f), Min.y + S(77) - S(44) * Fraction);
	};
	for(int i = 1; i <= Last; ++i)
		pDraw->AddLine(Point(i - 1), Point(i), Col(T.m_Accent), S(1.7f));
	pDraw->AddCircleFilled(Point(Index), S(3.5f), Col(T.m_Accent));
	char aLabel[128];
	str_format(aLabel, sizeof(aLabel), "%s   %s   %d", Tr("Monthly points"), v[Index].first.c_str(), v[Index].second);
	pDraw->AddText(Fonts().m_pSmall, Fonts().m_pSmall->FontSize, ImVec2(Min.x + S(10), Min.y + S(8)), Col(T.m_Text), aLabel);
	if(Profile.m_CachedHistory)
		ImGui::TextDisabled("%s", Tr("Saved chart"));
}

void CXcMenu::OpenPlayerProfile(int Id)
{
	if(m_pProfileTask)
		m_pProfileTask->Abort();
	m_pProfileTask.reset();
	m_Profile = {};
	m_ProfileFilterTab = -1;
	m_vProfileMatches.clear();
	m_ProfileId = -1;
	m_ProfileRetry = 0;
	m_VoteProfile = false;
	m_ProfileName.clear();
	m_ProfileTab = 0;
	m_aProfileSearch[0] = 0;
	if(Id < 0 || Id >= MAX_CLIENTS || !GameClient()->m_aClients[Id].m_Active)
		return;
	m_ProfileId = Id;
	m_ProfileName = GameClient()->m_aClients[Id].m_aName;
	m_ProfileKog = IsKogServer(Client()->ServerInfo());
	m_ProfileStatus = STATS_LOADING;
	m_ProfileDeadline = time_get() + 270 * time_freq();
	RequestPlayerProfile();
}

void CXcMenu::RequestPlayerProfile()
{
	m_ProfileRetry = 0;
	char aName[128], aPath[256];
	EscapeUrl(aName, m_ProfileName.c_str());
	if(m_ProfileKog)
	{
		str_format(aPath, sizeof(aPath), "player?name=%s", aName);
		m_pProfileTask = KogGet(aPath);
	}
	else
	{
		str_format(aPath, sizeof(aPath), "https://ddnet.org/players/?json2=%s", aName);
		m_pProfileTask = HttpGet(aPath);
		m_pProfileTask->Timeout(CTimeout{6000, 20000, 0, 0});
		m_pProfileTask->MaxResponseSize(8 * 1024 * 1024);
	}
	Http()->Run(m_pProfileTask);
}

void CXcMenu::RenderPlayerProfiles()
{
	const auto &T = Theme();
	const auto Tee = [&](int Id, ImVec2 Min, float Size) {
		const auto &C = GameClient()->m_aClients[Id];
		AddTeeSkin(ImGui::GetWindowDrawList(), Min, ImVec2(Min.x + Size, Min.y + Size), C.m_aSkinName, C.m_UseCustomColor, C.m_ColorBody, C.m_ColorFeet);
	};
	if(m_ProfileId >= 0)
	{
		const auto &C = GameClient()->m_aClients[m_ProfileId];
		if(!C.m_Active || m_ProfileName != C.m_aName || m_ProfileKog != IsKogServer(Client()->ServerInfo()))
			OpenPlayerProfile(-1);
	}
	if(m_ProfileId < 0)
	{
		Title(Tr("Players"));
		SearchField("##roster", m_aRosterSearch, sizeof(m_aRosterSearch), Tr("Search players"));
		BeginInnerScroll("##roster_rows", ImVec2(AvailWidth(), 0.0f));
		bool Found = false;
		for(const auto *p : GameClient()->m_Snap.m_apInfoByName)
		{
			if(!p || p->m_ClientId < 0 || p->m_ClientId >= MAX_CLIENTS)
				continue;
			const int Id = p->m_ClientId;
			const auto &C = GameClient()->m_aClients[Id];
			if(!C.m_Active || (m_aRosterSearch[0] && !str_utf8_find_nocase(C.m_aName, m_aRosterSearch)))
				continue;
			Found = true;
			ImGui::PushID(Id);
			const ImVec2 Min = ImGui::GetCursorScreenPos();
			const bool Click = ImGui::InvisibleButton("##player", ImVec2(AvailWidth(), S(46.0f)));
			if(ImGui::IsItemVisible())
			{
				auto *pDraw = ImGui::GetWindowDrawList();
				const ImVec2 Max = ImGui::GetItemRectMax();
				const bool Hover = ImGui::IsItemHovered();
				const char *pTrack = GameClient()->m_XcCosmetics.Track(Id);
				const char *pSub = pTrack[0] ? pTrack : C.m_aClan;
				pDraw->AddRectFilled(Min, Max, Col(T.m_Track, Hover ? 0.85f : 0.35f), S(8.0f));
				Tee(Id, ImVec2(Min.x + S(4), Min.y + S(3)), S(40));
				pDraw->PushClipRect(Min, ImVec2(Max.x - S(30), Max.y), true);
				pDraw->AddText(Fonts().m_pLabel, Fonts().m_pLabel->FontSize, ImVec2(Min.x + S(52), Min.y + S(pSub[0] ? 6 : 15)), Col(T.m_Text), C.m_aName);
				if(pSub[0])
					pDraw->AddText(Fonts().m_pSmall, Fonts().m_pSmall->FontSize, ImVec2(Min.x + S(52), Min.y + S(25)), Col(pTrack[0] ? T.m_Accent : T.m_TextMuted), pSub);
				pDraw->PopClipRect();
				DrawIcon(pDraw, Fonts().m_pLabel, S(13), ImVec2(Max.x - S(16), Min.y + S(23)), Col(Hover ? T.m_Accent : T.m_TextMuted), XC_ICON_ARROW_RIGHT);
			}
			ImGui::PopID();
			if(Click)
				OpenPlayerProfile(Id);
		}
		if(!Found)
			Description(Tr("No players found"));
		EndInnerScroll();
		return;
	}

	if(IconButton(XC_ICON_ARROW_LEFT, Tr("Players")))
	{
		OpenPlayerProfile(-1);
		return;
	}
	ImGui::SameLine();
	ParamLabel(m_ProfileKog ? "KoG" : "DDNet");
	const auto &C = GameClient()->m_aClients[m_ProfileId];
	const ImVec2 Hero = ImGui::GetCursorScreenPos();
	ImGui::Dummy(ImVec2(S(68), S(68)));
	Tee(m_ProfileId, Hero, S(68));
	ImGui::SameLine();
	ImGui::BeginGroup();
	Title(C.m_aName);
	Description(C.m_aClan[0] ? C.m_aClan : C.m_aSkinName);
	ImGui::EndGroup();
	const char *pTrack = GameClient()->m_XcCosmetics.Track(m_ProfileId);
	if(pTrack[0])
	{
		ParamLabel(Tr("Now playing"));
		Description(pTrack);
	}
	if(m_ProfileRetry && time_get() >= m_ProfileRetry)
		RequestPlayerProfile();
	if(m_pProfileTask && m_pProfileTask->Done())
	{
		auto pTask = std::move(m_pProfileTask);
		if(m_ProfileKog && pTask->State() == EHttpState::DONE && pTask->StatusCode() == 202 && time_get() < m_ProfileDeadline)
		{
			m_ProfileRetry = time_get() + 2 * time_freq();
			Description(Tr("KoG is preparing the profile. You can close this panel."));
			return;
		}
		json_value *pJson = pTask->State() == EHttpState::DONE && pTask->StatusCode() == 200 ? pTask->ResultJson() : nullptr;
		if(pJson && ParsePlayerProfile(*pJson, m_ProfileKog, m_ProfileName.c_str(), m_Profile))
		{
			m_ProfileFilterTab = -1;
			m_ProfileStatus = STATS_LOADED;
			if(m_Profile.m_Refreshing && time_get() < m_ProfileDeadline)
				m_ProfileRetry = time_get() + 6 * time_freq();
		}
		else if(m_ProfileStatus != STATS_LOADED)
			m_ProfileStatus = STATS_FAILED;
		if(pJson)
			json_value_free(pJson);
	}
	if(m_ProfileStatus != STATS_LOADED)
	{
		Description(m_ProfileStatus == STATS_LOADING ? Tr("Loading profile...") : Tr("Could not load this profile"));
		if(m_ProfileStatus != STATS_LOADING && Button(Tr("Retry"), false, -1.0f))
			OpenPlayerProfile(m_ProfileId);
		return;
	}
	const auto &P = m_Profile;
	if(P.m_Stale)
	{
		Description(m_ProfileRetry || m_pProfileTask ? Tr("Updating saved profile...") : Tr("Saved profile"));
		Description(P.m_Fetched.c_str());
	}
	const float Gap = ImGui::GetStyle().ItemSpacing.x;
	const float Width = (AvailWidth() - 2 * Gap) / 3;
	const auto Metric = [&](const char *pCaption, const std::string &Value) {
		const ImVec2 Pos = ImGui::GetCursorScreenPos();
		ImGui::Dummy(ImVec2(Width, S(57)));
		auto *pDraw = ImGui::GetWindowDrawList();
		pDraw->AddRectFilled(Pos, ImGui::GetItemRectMax(), Col(T.m_Track, 0.55f), S(9));
		pDraw->AddText(Fonts().m_pSmall, Fonts().m_pSmall->FontSize, ImVec2(Pos.x + S(10), Pos.y + S(8)), Col(T.m_TextMuted), pCaption);
		pDraw->AddText(Fonts().m_pTitle, Fonts().m_pTitle->FontSize, ImVec2(Pos.x + S(10), Pos.y + S(27)), Col(T.m_Text), Value.c_str());
	};
	Metric(Tr("Rank"), P.m_Rank > 0 ? "#" + std::to_string(P.m_Rank) : "—");
	ImGui::SameLine();
	Metric(Tr("Points"), std::to_string(P.m_Points));
	ImGui::SameLine();
	Metric(Tr("Finished"), std::to_string(P.m_vFinished.size()));
	const char *apTabs[] = {Tr("Overview"), Tr("Finished"), Tr("Unfinished")};
	Segmented("##profile_tab", &m_ProfileTab, apTabs, 3);
	if(m_ProfileTab)
		SearchField("##map_filter", m_aProfileSearch, sizeof(m_aProfileSearch), Tr("Search maps"));
	ImGui::PushID(m_ProfileName.c_str());
	ImGui::PushID(m_ProfileTab);
	BeginInnerScroll("##details", ImVec2(AvailWidth(), 0.0f));
	auto Row = [](const char *pLabel, const std::string &Value) {
		ImGui::TextColored(Theme().m_TextSecondary, "%s", pLabel);
		const float W = ImGui::CalcTextSize(Value.c_str()).x;
		if(W + S(10) < ImGui::GetContentRegionAvail().x - ImGui::GetItemRectSize().x)
			ImGui::SameLine(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - W);
		ImGui::TextWrapped("%s", Value.c_str());
	};
	if(!m_ProfileTab)
	{
		if(m_ProfileKog)
		{
			Row(Tr("Fixed points"), std::to_string(P.m_Fixed));
			Row(Tr("Season points"), std::to_string(P.m_Season));
			if(!P.m_Duration.empty())
			{
				int Months, Days, Hours, Minutes, Seconds;
				char aTime[96];
				if(std::sscanf(P.m_Duration.c_str(), "%d %*[^,], %d %*[^,], %d %*[^,], %d %*[^,], %d", &Months, &Days, &Hours, &Minutes, &Seconds) == 5)
				{
					str_format(aTime, sizeof(aTime), "%d %s %d %s %02d:%02d:%02d", Months, Tr("mo"), Days, Tr("days"), Hours, Minutes, Seconds);
					Row(Tr("Time on finished maps"), aTime);
				}
				else
					Row(Tr("Time on finished maps"), P.m_Duration);
			}
			DrawProfileHistory(P);
			if(!P.m_Skin.empty())
			{
				const ImVec2 Min = ImGui::GetCursorScreenPos();
				ImGui::Dummy(ImVec2(S(42), S(42)));
				AddTeeSkin(ImGui::GetWindowDrawList(), Min, ImGui::GetItemRectMax(), P.m_Skin.c_str(), P.m_SkinColors, P.m_Body, P.m_Feet);
				ImGui::SameLine();
				ImGui::BeginGroup();
				ImGui::TextColored(T.m_TextMuted, "%s", Tr("Profile skin"));
				ImGui::TextUnformatted(P.m_Skin.c_str());
				ImGui::EndGroup();
			}
			if(!P.m_Aliases.empty())
				Row(Tr("Also known as"), P.m_Aliases);
		}
		else
			Row(Tr("Hours in the last year"), std::to_string(P.m_Hours));
		ImGui::Separator();
		Title(Tr("Map progress"));
		for(const auto &[Label, Value] : P.m_vProgress)
		{
			Row(Label.c_str(), Value);
			int Done, Total;
			if(std::sscanf(Value.c_str(), "%d / %d", &Done, &Total) == 2 && Total > 0)
			{
				const ImVec2 Pos = ImGui::GetCursorScreenPos();
				const float W = AvailWidth();
				ImGui::Dummy(ImVec2(W, S(3)));
				auto *pDraw = ImGui::GetWindowDrawList();
				pDraw->AddRectFilled(Pos, ImGui::GetItemRectMax(), Col(T.m_Track), S(1.5f));
				if(Done > 0)
					pDraw->AddRectFilled(Pos, ImVec2(Pos.x + W * std::min(Done, Total) / Total, Pos.y + S(3)), Col(T.m_Accent), S(1.5f));
			}
		}
		if(!P.m_vPartners.empty())
		{
			ImGui::Separator();
			Title(Tr("Top teammates"));
			for(const auto &[Label, Value] : P.m_vPartners)
				Row(Label.c_str(), Value);
		}
		if(!P.m_vRecent.empty())
		{
			ImGui::Separator();
			Title(Tr("Recent finishes"));
			for(const auto &[Label, Value] : P.m_vRecent)
				Row(Label.c_str(), Value);
		}
	}
	else
	{
		const auto &Maps = m_ProfileTab == 1 ? P.m_vFinished : P.m_vMissing;
		// Avoid scanning thousands of UTF-8 map names on every frame.
		if(m_ProfileFilterTab != m_ProfileTab || m_ProfileFilter != m_aProfileSearch)
		{
			m_ProfileFilterTab = m_ProfileTab;
			m_ProfileFilter = m_aProfileSearch;
			m_vProfileMatches.clear();
			for(int i = 0; i < (int)Maps.size(); ++i)
				if(m_ProfileFilter.empty() || str_utf8_find_nocase(Maps[i].m_Name.c_str(), m_aProfileSearch))
					m_vProfileMatches.push_back(i);
		}
		if(m_vProfileMatches.empty())
			Description(Tr("No maps found"));
		ImGuiListClipper Clipper;
		Clipper.Begin((int)m_vProfileMatches.size());
		while(Clipper.Step())
			for(int i = Clipper.DisplayStart; i < Clipper.DisplayEnd; ++i)
			{
				const auto &Map = Maps[m_vProfileMatches[i]];
				ImGui::TextUnformatted(Map.m_Name.c_str());
				if(m_ProfileTab == 1)
				{
					ImGui::TextColored(T.m_TextMuted, "%s   ×%d   %s", Map.m_Time.c_str(), Map.m_Finishes, Map.m_Date.c_str());
					if(ImGui::IsItemHovered())
						ImGui::SetTooltip("%s   ·   %s   ·   %s", Tr("Best time"), Tr("Finishes"), m_ProfileKog ? Tr("Last finish") : Tr("Map category"));
				}
			}
	}
	EndInnerScroll();
	ImGui::PopID();
	ImGui::PopID();
}
