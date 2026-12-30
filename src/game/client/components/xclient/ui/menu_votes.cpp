// Votes page: the running vote with yes/no, the vote options of the server and votes to kick a player
// or move them to the spectators. Only calls the normal DDNet votes, like the classic menu does.
#include "feedback.h"
#include "icons.h"
#include "lang.h"
#include "menu.h"
#include "theme.h"
#include "widgets.h"

#include <base/str.h>

#include <engine/client.h>
#include <engine/external/imgui/imgui.h>
#include <engine/external/imgui/imgui_internal.h>

#include <game/client/gameclient.h>

#include <algorithm>

using namespace XcUi;

namespace
{
// a row of a list: rounded plate, accent when selected
bool ListRow(const char *pId, const char *pText, const char *pSubText, bool Selected, bool *pDoubleClicked, bool SelectOnPress = false)
{
	const STheme &t = Theme();
	const float Height = S(34.0f);
	const float Width = AvailWidth();
	const ImVec2 Min = ImGui::GetCursorScreenPos();
	const ImVec2 Max(Min.x + Width, Min.y + Height);
	const bool Released = ImGui::InvisibleButton(pId, ImVec2(Width, Height));
	if(!ImGui::IsItemVisible())
		return false;
	const bool Clicked = SelectOnPress ? ImGui::IsItemClicked() : Released;
	const bool Hovered = ImGui::IsItemHovered();
	*pDoubleClicked = Hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
	ImDrawList *pDraw = ImGui::GetWindowDrawList();
	const float Hover = Animate(ImGui::GetID(pId), Hovered ? 1.0f : 0.0f);
	if(SelectOnPress && Clicked)
		Selected = true;
	if(Selected)
	{
		pDraw->AddRectFilled(Min, Max, Col(ImVec4(t.m_Accent.x, t.m_Accent.y, t.m_Accent.z, 0.2f)), S(8.0f));
		pDraw->AddRect(Min, Max, Col(t.m_Accent, 0.8f), S(8.0f), 0, S(1.2f));
	}
	else
		pDraw->AddRectFilled(Min, Max, Col(t.m_Track, 0.55f + Hover * 0.45f), S(8.0f));
	ImFont *pFont = Fonts().m_pLabel;
	const float TextY = Min.y + (Height - pFont->FontSize) * 0.5f;
	pDraw->PushClipRect(Min, Max, true);
	pDraw->AddText(pFont, pFont->FontSize, ImVec2(Min.x + S(12.0f), TextY), Col(Selected ? t.m_Text : t.m_TextSecondary), pText);
	if(pSubText && pSubText[0])
	{
		ImFont *pSmall = Fonts().m_pSmall;
		const float SubWidth = pSmall->CalcTextSizeA(pSmall->FontSize, FLT_MAX, 0.0f, pSubText).x;
		pDraw->AddText(pSmall, pSmall->FontSize, ImVec2(Max.x - SubWidth - S(12.0f), Min.y + (Height - pSmall->FontSize) * 0.5f), Col(t.m_TextMuted), pSubText);
	}
	pDraw->PopClipRect();
	return Clicked;
}
} // namespace

void CXcMenu::RenderVotes()
{
	if(Client()->State() != IClient::STATE_ONLINE)
	{
		RenderPlaceholder(XC_ICON_CHECK, Tr("Votes"), Tr("Join a server to vote"), false);
		return;
	}

	if(m_VoteProfile)
	{
		const float W = std::min(S(440.0f), ImGui::GetContentRegionAvail().x);
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (ImGui::GetContentRegionAvail().x - W) * 0.5f);
		ImGui::BeginChild("##vote_profile", ImVec2(W, 0), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
		RenderPlayerProfiles();
		ImGui::EndChild();
		return;
	}
	const STheme &t = Theme();
	CVoting &Voting = GameClient()->m_Voting;
	const bool Admin = Client()->RconAuthed();
	BeginCardGrid("##votes", 2);

	if(BeginCard("##vote_now", Tr("Current vote"), Voting.IsVoting() ? Tr("Vote yes or no, the bar shows how the others voted") : Tr("Nobody is voting right now")))
	{
		if(Voting.IsVoting())
		{
			Title(Voting.VoteDescription());
			char aInfo[128];
			if(Voting.VoteReason()[0])
				str_format(aInfo, sizeof(aInfo), "%s: %s · %s %d", Tr("Reason"), Voting.VoteReason(), Tr("seconds left"), Voting.SecondsLeft());
			else
				str_format(aInfo, sizeof(aInfo), "%s %d", Tr("seconds left"), Voting.SecondsLeft());
			Description(aInfo);

			// one bar: yes from the left in mint, no from the right in red
			const ImVec4 Yes(0.24f, 0.84f, 0.64f, 1.0f);
			const ImVec4 No(1.0f, 0.3f, 0.3f, 1.0f);
			const float Width = AvailWidth();
			const float Height = S(10.0f);
			const ImVec2 Min = ImGui::GetCursorScreenPos();
			ImDrawList *pDraw = ImGui::GetWindowDrawList();
			pDraw->AddRectFilled(Min, ImVec2(Min.x + Width, Min.y + Height), Col(t.m_Track), Height * 0.5f);
			const float Total = (float)std::max(Voting.XcTotal(), 1);
			const float YesPart = Animate(ImGui::GetID("##yes_bar"), Voting.XcYes() / Total);
			const float NoPart = Animate(ImGui::GetID("##no_bar"), Voting.XcNo() / Total);
			if(YesPart > 0.001f)
				pDraw->AddRectFilled(Min, ImVec2(Min.x + Width * YesPart, Min.y + Height), Col(Yes), Height * 0.5f);
			if(NoPart > 0.001f)
				pDraw->AddRectFilled(ImVec2(Min.x + Width * (1.0f - NoPart), Min.y), ImVec2(Min.x + Width, Min.y + Height), Col(No), Height * 0.5f);
			ImGui::Dummy(ImVec2(Width, Height + S(4.0f)));
			char aCount[128];
			str_format(aCount, sizeof(aCount), "%s %d · %s %d · %s %d", Tr("Yes"), Voting.XcYes(), Tr("No"), Voting.XcNo(), Tr("Did not vote"), std::max(Voting.XcTotal() - Voting.XcYes() - Voting.XcNo(), 0));
			Description(aCount);

			const float ButtonWidth = (AvailWidth() - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
			const int Taken = Voting.TakenChoice();
			if(Button(Taken == 1 ? Tr("You voted yes") : Tr("Yes (F3)"), Taken != -1, ButtonWidth))
				Voting.Vote(1);
			ImGui::SameLine();
			if(Button(Taken == -1 ? Tr("You voted no") : Tr("No (F4)"), false, ButtonWidth))
				Voting.Vote(-1);
		}
		EndCard();
	}

	if(BeginCard("##vote_reason", Tr("Reason"), Tr("Optional, other players see it next to your vote")))
	{
		InputText("##reason", m_aVoteReason, sizeof(m_aVoteReason), Tr("Reason for the vote (optional)"));
		if(Admin)
			Description(Tr("You are an admin: hold Ctrl when you start a vote to force it"));
		EndCard();
	}

	if(BeginCard("##vote_options", Tr("Server votes"), Tr("Click a vote and start it, a double click starts it at once")))
	{
		SearchField("##vote_filter", m_aVoteFilter, sizeof(m_aVoteFilter), Tr("Search votes"));
		const int NumOptions = Voting.NumOptions();
		const float ListHeight = std::clamp(NumOptions * S(38.0f), S(38.0f), S(380.0f));
		BeginInnerScroll("##options", ImVec2(AvailWidth(), ListHeight));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, S(4.0f)));
		int Index = 0;
		int Shown = 0;
		int SelectedIndex = -1;
		bool Start = false;
		for(const CVoteOptionClient *pOption = Voting.FirstOption(); pOption; pOption = pOption->m_pNext, Index++)
		{
			if(m_aVoteFilter[0] && !str_utf8_find_nocase(pOption->m_aDescription, m_aVoteFilter))
				continue;
			Shown++;
			const bool Selected = m_VoteOption == pOption->m_aDescription;
			ImGui::PushID(Index);
			bool Double = false;
			if(ListRow("##option", pOption->m_aDescription, nullptr, Selected, &Double, true))
			{
				Start = Double && Selected;
				m_VoteOption = pOption->m_aDescription;
				SelectedIndex = Index;
				PlayUiSound(SOUND_CLICK);
			}
			else if(Selected && !m_VoteOption.empty())
				SelectedIndex = Index;
			ImGui::PopID();
		}
		ImGui::PopStyleVar();
		EndInnerScroll();
		if(NumOptions == 0 && Voting.IsReceivingOptions())
			Description(Tr("Loading votes..."));
		else if(Shown == 0)
			Description(NumOptions == 0 ? Tr("This server has no votes") : Tr("No votes found"));
		// Received options are usable even while the server is sending more.
		const bool CanStart = SelectedIndex >= 0 && !Voting.IsVoting();
		const int Wait = Voting.XcVoteWait();
		if(Wait)
		{
			char aWait[96];
			str_format(aWait, sizeof(aWait), "%s: %d", Tr("seconds left"), Wait);
			Description(aWait);
		}
		if(Voting.XcQueuedVote()[0])
		{
			Description(Voting.XcQueuedVote());
			if(Button(Tr("Cancel queued vote"), false, AvailWidth()))
				Voting.XcCancelVote();
		}
		else if(Wait)
		{
			ImGui::BeginDisabled(!CanStart);
			if(Button(Tr("Send after cooldown"), true, AvailWidth()) && CanStart)
				Voting.XcQueueVote(m_VoteOption.c_str(), m_aVoteReason);
			ImGui::EndDisabled();
		}
		else
		{
			ImGui::BeginDisabled(!CanStart);
			if((Button(Tr("Start the vote"), true, AvailWidth()) || Start) && CanStart)
			{
				Voting.CallvoteOption(SelectedIndex, m_aVoteReason, Admin && Input()->ModifierIsPressed());
				m_aVoteReason[0] = '\0';
				Toast(Tr("Vote request sent"), TOAST_SUCCESS);
			}
			ImGui::EndDisabled();
		}
		EndCard();
	}

	if(BeginCard("##vote_players", Tr("Players"), Tr("Start a vote to kick a player or move them to the spectators")))
	{
		const int LocalId = GameClient()->m_Snap.m_LocalClientId;
		int NumOthers = 0;
		for(const CNetObj_PlayerInfo *pInfo : GameClient()->m_Snap.m_apInfoByName)
			NumOthers += pInfo && pInfo->m_ClientId != LocalId;
		const float ListHeight = std::clamp(NumOthers * S(38.0f), S(4.0f), S(300.0f));
		BeginInnerScroll("##players", ImVec2(AvailWidth(), ListHeight));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, S(4.0f)));
		bool Found = false;
		for(const CNetObj_PlayerInfo *pInfo : GameClient()->m_Snap.m_apInfoByName)
		{
			if(!pInfo || pInfo->m_ClientId == LocalId || pInfo->m_ClientId < 0 || pInfo->m_ClientId >= MAX_CLIENTS)
				continue;
			const int Id = pInfo->m_ClientId;
			if(Id == m_VotePlayer)
				Found = true;
			const auto &ClientData = GameClient()->m_aClients[Id];
			ImGui::PushID(Id);
			bool Double = false;
			if(ListRow("##player", ClientData.m_aName, ClientData.m_aClan, m_VotePlayer == Id, &Double))
			{
				m_VotePlayer = Id;
				PlayUiSound(SOUND_CLICK);
			}
			ImGui::PopID();
		}
		ImGui::PopStyleVar();
		EndInnerScroll();
		if(!Found)
			m_VotePlayer = -1;
		if(NumOthers == 0)
			Description(Tr("Nobody else is on the server"));
		ImGui::BeginDisabled(m_VotePlayer < 0);
		if(Button(Tr("View profile"), false, -1.0f) && m_VotePlayer >= 0)
		{
			OpenPlayerProfile(m_VotePlayer);
			m_VoteProfile = m_ProfileId >= 0;
		}
		ImGui::EndDisabled();
		ImGui::BeginDisabled(m_VotePlayer < 0 || Voting.IsVoting());
		const float ButtonWidth = (AvailWidth() - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
		if(Button(Tr("Vote to kick"), false, ButtonWidth))
		{
			Voting.CallvoteKick(m_VotePlayer, m_aVoteReason, Admin && Input()->ModifierIsPressed());
			m_aVoteReason[0] = '\0';
			Toast(Tr("Vote started"), TOAST_SUCCESS);
		}
		ImGui::SameLine();
		if(Button(Tr("Vote to spectators"), false, ButtonWidth))
		{
			Voting.CallvoteSpectate(m_VotePlayer, m_aVoteReason, Admin && Input()->ModifierIsPressed());
			m_aVoteReason[0] = '\0';
			Toast(Tr("Vote started"), TOAST_SUCCESS);
		}
		ImGui::EndDisabled();
		EndCard();
	}
	EndCardGrid();
}
