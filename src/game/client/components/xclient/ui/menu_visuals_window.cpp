// Shared settings and visuals panel.
#include "menu.h"

#include "feedback.h"
#include "icons.h"
#include "lang.h"
#include "theme.h"
#include "widgets.h"

#include <base/str.h>

#include <engine/client.h>
#include <engine/external/imgui/imgui.h>
#include <engine/external/imgui/imgui_internal.h>
#include <engine/shared/config.h>

#include <game/client/components/xclient/hud/xc_hud.h>
#include <game/client/components/xclient/streamer.h>
#include <game/client/gameclient.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>

using namespace XcUi;

namespace
{
	float EaseOut(float x)
	{
		x = std::clamp(x, 0.0f, 1.0f);
		return 1.0f - std::pow(1.0f - x, 3.0f);
	}
}

void CXcMenu::RenderVisualsWindow(float Dt) { RenderPanelWindow(Dt, false); }
void CXcMenu::RenderSettingsWindow(float Dt) { RenderPanelWindow(Dt, true); }

ImVec2 CXcMenu::PreparePanelWindow(float Dt, ImVec2 Display, float W, float H)
{
	const vec2 Screen(Display.x, Display.y);
	const bool Resized = Screen != m_PanelDisplay;
	m_PanelDisplay = Screen;
	if(Resized || m_aVisWinTarget[0] < 0.0f || m_VisWinOpen <= 0.0f)
	{
		m_aVisWinTarget[0] = (Display.x - W) * 0.5f;
		m_aVisWinTarget[1] = (Display.y - H) * 0.5f;
	}
	// it stays whole on the screen, so its round corners are always seen
	const float Edge = S(8.0f);
	m_aVisWinTarget[0] = std::clamp(m_aVisWinTarget[0], Edge, std::max(Edge, Display.x - W - Edge));
	m_aVisWinTarget[1] = std::clamp(m_aVisWinTarget[1], Edge, std::max(Edge, Display.y - H - Edge));
	if(Resized || m_aVisWinPos[0] < -9999.0f || m_VisWinOpen <= 0.0f)
	{
		m_aVisWinPos[0] = m_aVisWinTarget[0];
		m_aVisWinPos[1] = m_aVisWinTarget[1];
		m_aVisWinVel[0] = m_aVisWinVel[1] = 0.0f;
	}
	const float Stiff = AnimationSpeed() > 0.0f ? 260.0f : 0.0f;
	for(int a = 0; a < 2; a++)
	{
		if(Stiff <= 0.0f)
		{
			m_aVisWinPos[a] = m_aVisWinTarget[a];
			continue;
		}
		const float Damp = 2.0f * std::sqrt(Stiff) * 0.85f;
		const int Steps = std::max(1, (int)std::ceil(Dt / 0.008f));
		for(int s = 0; s < Steps; s++)
		{
			const float h = Dt / Steps;
			m_aVisWinVel[a] += ((m_aVisWinTarget[a] - m_aVisWinPos[a]) * Stiff - m_aVisWinVel[a] * Damp) * h;
			m_aVisWinPos[a] += m_aVisWinVel[a] * h;
		}
	}
	// opens: fades in, rises a little
	m_VisWinOpen = std::min(m_VisWinOpen + Dt / 0.4f, 1.0f);
	const float Open = EaseOut(m_VisWinOpen);
	const ImVec2 Min(m_aVisWinPos[0], m_aVisWinPos[1] + (1.0f - Open) * S(14.0f));

	ImGui::GetStyle().Alpha *= Open;
	ImGui::SetNextWindowPos(Min);
	ImGui::SetNextWindowSize(ImVec2(W, H));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
	return Min;
}

// the visuals or the settings in one compact window: the same look, the same moves
void CXcMenu::RenderPanelWindow(float Dt, bool SettingsKind)
{
	const STheme &t = Theme();
	ImGuiIO &Io = ImGui::GetIO();
	const ImVec2 Display = Io.DisplaySize;
	const float W = std::min(S((float)g_Config.m_XcUiWindowW), Display.x - S(32.0f));
	const float H = std::min(S((float)g_Config.m_XcUiWindowH), Display.y - S(40.0f));
	const bool Compact = g_Config.m_XcMenuCompactRail != 0;
	const float Target = Compact ? 0.0f : 1.0f;
	if(m_RailProgress < 0.0f || AnimationSpeed() <= 0.0f)
		m_RailProgress = Target;
	else
	{
		// Reverse in place on a second click. Never animate between absolute screen coordinates.
		const float Delta = Dt * AnimationSpeed() / 0.28f;
		m_RailProgress += std::clamp(Target - m_RailProgress, -Delta, Delta);
	}
	const float Reveal = SmoothStep01(m_RailProgress);
	const float LabelAlpha = SmoothStep01((Reveal - 0.42f) / 0.52f);
	const float FullRail = std::clamp(W * 0.21f, S(178.0f), S(224.0f));
	const float RailW = std::round(S(60.0f) + (FullRail - S(60.0f)) * Reveal);
	const float TopH = S(52.0f);
	const ImVec2 Min = PreparePanelWindow(Dt, Display, W, H);
	const ImVec2 Max(Min.x + W, Min.y + H);
	const float Split = Min.x + RailW;
	const float Mid = Min.y + TopH * 0.5f;
	const float Pad = S(15.0f);
	ImGui::Begin("##xc_visuals_window", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoNav);
	ImGui::PopStyleVar(2);
	ImGui::PushFont(Fonts().m_pBody);
	ImDrawList *pDraw = ImGui::GetWindowDrawList();
	ImFont *pLabel = Fonts().m_pLabel;
	ImFont *pSmall = Fonts().m_pSmall;
	const float Round = S(13.0f);
	ImVec4 Panel = Mix(t.m_Panel, t.m_Background, t.m_Dark ? 0.56f : 0.24f);
	Panel.w = 0.975f;
	pDraw->AddRectFilled(Min, Max, Col(Panel), Round);
	pDraw->AddRectFilled(Min, ImVec2(Split, Max.y), Col(t.m_Text, 0.016f), Round, ImDrawFlags_RoundCornersLeft);
	pDraw->AddRect(Min, Max, Col(t.m_Border), Round);
	pDraw->AddLine(ImVec2(Split, Min.y), ImVec2(Split, Max.y), Col(t.m_Border));
	pDraw->AddLine(ImVec2(Min.x, Min.y + TopH), ImVec2(Max.x, Min.y + TopH), Col(t.m_Border));

	const char *apVisIcons[NUM_VISUALS] = {XC_ICON_SLIDERS, XC_ICON_USER, XC_ICON_BOLT, XC_ICON_HAT, XC_ICON_HAMMER, XC_ICON_CROSSHAIR, XC_ICON_GLOBE, XC_ICON_STAR, XC_ICON_USERS};
	const char *apVisLabels[NUM_VISUALS] = {Tr("General"), Tr("Tee"), Tr("Movement"), Tr("Cosmetics"), Tr("Weapons"), Tr("Crosshair"), Tr("World"), Tr("Events"), Tr("Names")};
	const char *apSetIcons[NUM_SETTINGS] = {XC_ICON_PALETTE, XC_ICON_IMAGE, XC_ICON_USER, XC_ICON_GLOBE, XC_ICON_KEYBOARD, XC_ICON_VOLUME, XC_ICON_COMMENTS, XC_ICON_DESKTOP, XC_ICON_LAYERS, XC_ICON_BRUSH, XC_ICON_CROSSHAIR, XC_ICON_SLIDERS, XC_ICON_GEAR};
	const char *apSetLabels[NUM_SETTINGS] = {Tr("Interface"), Tr("Background"), Tr("Player"), Tr("Online"), Tr("Controls"), Tr("Sound"), Tr("Chat"), Tr("Graphics"), Tr("HUD"), Tr("Textures"), Tr("War list"), "TClient", "DDNet"};
	int &Section = SettingsKind ? m_SettingsSection : m_VisualsSection;
	const char *const *apLabels = SettingsKind ? apSetLabels : apVisLabels;
	const char *const *apIcons = SettingsKind ? apSetIcons : apVisIcons;
	const int Kind = SettingsKind ? 1 : 0;
	const bool NewSection = Kind != m_VisLastKind || Section != m_VisLastSection;
	const auto Text = [](ImDrawList *pList, ImFont *pFont, const char *pText, float X, float Y, ImU32 Color) {
		pList->AddText(pFont, pFont->FontSize, ImVec2(std::round(X), std::round(Y - TextMiddle(pFont, pFont->FontSize))), Color, pText);
	};
	const auto Action = [&](const char *pId, float X, float Y, float Width, const char *pIcon, const char *pHint, const char *pCaption, bool Active = false) {
		const ImVec2 P(X, Y - S(14.0f));
		ImGui::SetCursorScreenPos(P);
		const bool Hit = ImGui::InvisibleButton(pId, ImVec2(Width, S(28.0f)));
		const bool Over = ImGui::IsItemHovered();
		const float Hover = Animate(ImGui::GetID(pId) + 1, Over || Active ? 1.0f : 0.0f, 19.0f);
		const float Press = Animate(ImGui::GetID(pId) + 2, ImGui::IsItemActive() ? 1.0f : 0.0f, 32.0f);
		const float Inset = S(1.5f) * Press;
		const ImVec2 Start(P.x + Inset, P.y + Inset);
		const ImVec2 End(X + Width - Inset, Y + S(14.0f) - Inset);
		pDraw->AddRectFilled(Start, End, Col(t.m_Text, 0.012f + Hover * 0.056f), S(7.0f));
		pDraw->AddRect(Start, End, Col(t.m_Border), S(7.0f));
		const ImU32 Color = Col(Mix(t.m_TextMuted, t.m_Text, Hover));
		DrawIcon(pDraw, pLabel, S(13.0f + Hover - Press), ImVec2(X + (pCaption ? S(15.0f) : Width * 0.5f), Y), Color, pIcon);
		if(pCaption)
			Text(pDraw, pSmall, pCaption, X + S(28.0f), Y, Col(t.m_TextSecondary));
		if(Over && pHint && !pCaption && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
			ImGui::SetTooltip("%s", pHint);
		if(Hit)
			PlayUiSound(SOUND_CLICK);
		return Hit;
	};

	// Logo and profile stay anchored while the labels slide under the edge of the rail.
	ImGui::SetCursorScreenPos(ImVec2(Min.x + S(6.0f), Min.y + S(4.0f)));
	if(ImGui::InvisibleButton("##sidebar_toggle", ImVec2(RailW - S(12.0f), TopH - S(8.0f))))
	{
		g_Config.m_XcMenuCompactRail ^= 1;
		PlayUiSound(SOUND_CLICK);
	}
	const bool OverLogo = ImGui::IsItemHovered();
	const float LogoHover = Animate(ImGui::GetID("##logo_hover"), OverLogo ? 1.0f : 0.0f, 16.0f);
	if(OverLogo && m_RailProgress == Target && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
		ImGui::SetTooltip("%s", Compact ? Tr("Expand sidebar") : Tr("Collapse sidebar"));
	const float IconX = Min.x + S(30.0f);
	DrawLogo(pDraw, ImVec2(IconX, Mid), S(27.0f + 2.0f * LogoHover), t.m_Accent, 1.0f, !t.m_Dark);
	if(LabelAlpha > 0.0f)
	{
		pDraw->PushClipRect(Min, ImVec2(Split - S(30.0f), Max.y), true);
		Text(pDraw, Fonts().m_pTitle, "Exora", Min.x + S(49.0f), Mid, Col(t.m_Text, LabelAlpha));
		pDraw->PopClipRect();
	}

	const float BottomY = Max.y - S(26.0f);
	// Fade the middle action before the outer buttons slide into a stack.
	const float ThemeAlpha = SmoothStep01((RailW - S(142.0f)) / S(36.0f));
	const float Stack = 1.0f - SmoothStep01((RailW - S(80.0f)) / S(80.0f));
	const float FooterW = std::clamp((RailW - S(32.0f)) / 3.0f, S(36.0f), S(64.0f)) + S(4.0f) * Stack;
	const float FooterX = Min.x + S(10.0f);
	const float SwitchY = BottomY - S(34.0f) * Stack;
	if(Action("##find", FooterX, BottomY, FooterW, XC_ICON_SEARCH, Tr("Search (Ctrl+F)"), nullptr, m_SearchOpen))
		OpenSearch();
	if(ThemeAlpha > 0.0f)
	{
		ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * ThemeAlpha);
		ImGui::BeginDisabled(ThemeAlpha < 0.1f);
		if(Action("##themes", FooterX + FooterW + S(6.0f), BottomY, FooterW, XC_ICON_PALETTE, Tr("Theme presets"), nullptr))
			OpenThemePresets();
		ImGui::EndDisabled();
		ImGui::PopStyleVar();
	}
	const char *pOther = SettingsKind ? Tr("Visuals") : Tr("Settings");
	if(Action("##switch", Split - S(10.0f) - FooterW, SwitchY, FooterW, SettingsKind ? XC_ICON_WAND : XC_ICON_GEAR, pOther, nullptr))
	{
		m_Page = SettingsKind ? PAGE_VISUALS : PAGE_SETTINGS;
		m_PageAppear = 0.0f;
	}
	const float LabelX = Min.x + S(47.0f) - S(4.0f) * (1.0f - Reveal);
	// Keep the equipped tee above the scrolling categories, also in icon-only mode.
	const float ProfileY = Min.y + TopH + S(30.0f);
	const ImVec2 ProfileMin(Min.x + S(9.0f), ProfileY - S(20.0f));
	ImGui::SetCursorScreenPos(ProfileMin);
	if(ImGui::InvisibleButton("##player_profile", ImVec2(RailW - S(18.0f), S(40.0f))))
	{
		m_Page = PAGE_SETTINGS;
		m_SettingsSection = SETTINGS_PLAYER;
		m_ScrollTarget = 0.0f;
		PlayUiSound(SOUND_TAB);
	}
	const bool ProfileHovered = ImGui::IsItemHovered();
	const float ProfileHover = Animate(ImGui::GetID("##profile_hover"), ProfileHovered ? 1.0f : 0.0f, 18.0f);
	const float Selected = Animate(ImGui::GetID("##profile_selected"), SettingsKind && Section == SETTINGS_PLAYER ? 1.0f : 0.0f, 18.0f);
	pDraw->AddRectFilled(ProfileMin, ImVec2(Split - S(9.0f), ProfileY + S(20.0f)), Col(t.m_Text, Selected * 0.058f + ProfileHover * 0.034f), S(7.0f));
	const float Half = S(23.0f + ProfileHover);
	STeeDraw Avatar = {this, {IconX - Half, ProfileY - Half, IconX + Half, ProfileY + Half}, false, 0, ""};
	Avatar.m_Profile = true;
	Avatar.m_Alpha = ImGui::GetStyle().Alpha;
	pDraw->AddCallback(TeePreviewCallback, &Avatar, sizeof(Avatar));
	pDraw->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
	const char *pProfile = XcStreamer::OwnName(g_Config.m_PlayerName[0] ? g_Config.m_PlayerName : Client()->PlayerName());
	char aName[128];
	XcFitText(pLabel, pLabel->FontSize, pProfile, FullRail - S(68.0f), aName, sizeof(aName));
	if(LabelAlpha > 0.0f)
	{
		pDraw->PushClipRect(Min, ImVec2(Split - S(8.0f), Max.y), true);
		Text(pDraw, pLabel, aName, LabelX + S(6.0f), ProfileY, Col(t.m_Text, LabelAlpha));
		pDraw->PopClipRect();
	}
	if(ProfileHovered && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
		ImGui::SetTooltip("%s", LabelAlpha == 0.0f || str_comp(aName, pProfile) ? pProfile : Tr("Player"));

	const float NavTop = ProfileY + S(25.0f);
	ImGui::SetCursorScreenPos(ImVec2(Min.x, NavTop));
	ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, S(5.0f));
	ImGui::BeginChild(SettingsKind ? "##settings_nav" : "##visuals_nav", ImVec2(RailW, SwitchY - NavTop - S(28.0f)), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
	ImGui::PopStyleVar();
	ImDrawList *pNav = ImGui::GetWindowDrawList();
	const float RowH = S(33.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, S(2.0f)));
	const auto Group = [&](const char *pTitle, std::initializer_list<int> Items) {
		const float Y = ImGui::GetCursorScreenPos().y;
		const float HeadingH = S(16.0f) + S(12.0f) * Reveal;
		if(LabelAlpha > 0.0f)
			Text(pNav, pSmall, pTitle, Min.x + S(19.0f), Y + HeadingH * 0.55f, Col(t.m_TextMuted, LabelAlpha));
		if(LabelAlpha < 1.0f)
			pNav->AddLine(ImVec2(Min.x + S(18.0f), Y + HeadingH * 0.5f), ImVec2(Split - S(18.0f), Y + HeadingH * 0.5f), Col(t.m_Border, 1.0f - LabelAlpha));
		ImGui::Dummy(ImVec2(1.0f, HeadingH));
		for(int i : Items)
		{
			ImGui::PushID(i);
			const ImVec2 P(Min.x + S(9.0f), ImGui::GetCursorScreenPos().y);
			ImGui::SetCursorScreenPos(P);
			const bool Clicked = ImGui::InvisibleButton("##nav_item", ImVec2(RailW - S(18.0f), RowH));
			const bool Active = Section == i;
			const bool Hovered = ImGui::IsItemHovered();
			const float Hover = Animate(ImGui::GetID("##over"), Hovered ? 1.0f : 0.0f, 20.0f);
			const float On = Animate(ImGui::GetID("##on"), Active ? 1.0f : 0.0f, 18.0f);
			const float Center = P.y + RowH * 0.5f;
			pNav->AddRectFilled(P, ImVec2(Split - S(9.0f), P.y + RowH), Col(t.m_Text, On * 0.058f + Hover * 0.034f), S(7.0f));
			const ImU32 IconColor = Col(Mix(t.m_TextMuted, t.m_Text, std::max(On, Hover)));
			DrawIcon(pNav, pLabel, S(15.0f), ImVec2(IconX + S(2.0f) * Hover * Reveal, Center), IconColor, apIcons[i]);
			char aLabel[128];
			XcFitText(pLabel, pLabel->FontSize, apLabels[i], FullRail - S(62.0f), aLabel, sizeof(aLabel));
			if(LabelAlpha > 0.0f)
				Text(pNav, pLabel, aLabel, LabelX + S(2.0f) * Hover * Reveal, Center, Col(Mix(t.m_TextMuted, t.m_Text, std::max(On, Hover)), LabelAlpha));
			if(Hovered && m_RailProgress == Target && (LabelAlpha == 0.0f || str_comp(aLabel, apLabels[i])))
				ImGui::SetTooltip("%s", apLabels[i]);
			if(NewSection && Active && !ImGui::IsItemVisible())
				ImGui::SetScrollHereY(0.5f);
			if(Clicked)
			{
				Section = i;
				PlayUiSound(SOUND_TAB);
			}
			ImGui::PopID();
		}
	};
	if(SettingsKind)
	{
		Group(Tr("Game"), {SETTINGS_CONTROLS, SETTINGS_GRAPHICS, SETTINGS_SOUND});
		Group(Tr("Appearance"), {SETTINGS_INTERFACE, SETTINGS_BACKGROUND, SETTINGS_HUD, SETTINGS_TEXTURES});
		Group(Tr("Social"), {SETTINGS_ONLINE, SETTINGS_CHAT, SETTINGS_WARLIST});
		Group(Tr("Advanced"), {SETTINGS_TCLIENT, SETTINGS_DDNET});
	}
	else
	{
		Group(Tr("Effects"), {VISUALS_GENERAL, VISUALS_WORLD, VISUALS_EVENTS});
		Group(Tr("Player"), {VISUALS_TEE, VISUALS_MOVEMENT, VISUALS_COSMETICS, VISUALS_NAMES});
		Group(Tr("Game"), {VISUALS_WEAPONS, VISUALS_CROSSHAIR});
	}
	ImGui::PopStyleVar();
	ImGui::EndChild();

	const float CloseX = Max.x - Pad - S(30.0f);
	if(Action("##vis_close", CloseX, Mid, S(30.0f), XC_ICON_XMARK, Tr("Close"), nullptr))
	{
		if(IsOnline())
			SetActive(false);
		else
			m_Page = PAGE_HOME;
	}
	const float BodyW = W - RailW - Pad * 2.0f;
	// Base the breakpoint on the expanded width, so cards do not jump columns mid-animation.
	const bool FitsTwo = W - FullRail - Pad * 2.0f >= S(720.0f);
	const int Columns = FitsTwo ? g_Config.m_XcMenuColumns : 1;
	int Fold = 0;
	{
		const bool Wide = W - FullRail - Pad * 2.0f > S(635.0f);
		const char *pFold = m_AllFolded ? Tr("Expand all") : Tr("Collapse all");
		const char *pColumns = Columns == 1 ? Tr("One column") : Tr("Two columns");
		const auto WidthFor = [&](const char *pText) {
			return Wide ? S(39.0f) + pSmall->CalcTextSizeA(pSmall->FontSize, FLT_MAX, 0.0f, pText).x : S(30.0f);
		};
		const float ColumnX = CloseX - (FitsTwo ? WidthFor(pColumns) + S(6.0f) : 0.0f);
		if(FitsTwo && Action("##columns", ColumnX, Mid, WidthFor(pColumns), XC_ICON_LAYERS, pColumns, Wide ? pColumns : nullptr))
			g_Config.m_XcMenuColumns = Columns == 1 ? 2 : 1;
		const float FoldX = ColumnX - WidthFor(pFold) - S(6.0f);
		if(Action("##fold", FoldX, Mid, WidthFor(pFold), m_AllFolded ? XC_ICON_PLUS : XC_ICON_MINUS, pFold, Wide ? pFold : nullptr))
			Fold = m_AllFolded ? 1 : -1;
		float X = Split + Pad;
		pDraw->PushClipRect(ImVec2(X, Min.y), ImVec2(FoldX - S(8.0f), Min.y + TopH), true);
		if(W - FullRail - Pad * 2.0f > S(495.0f))
		{
			const char *pGroup = SettingsKind ? Tr("Settings") : Tr("Visuals");
			Text(pDraw, pSmall, pGroup, X, Mid, Col(t.m_TextMuted));
			X += pSmall->CalcTextSizeA(pSmall->FontSize, FLT_MAX, 0.0f, pGroup).x + S(10.0f);
			Text(pDraw, pSmall, "/", X, Mid, Col(t.m_TextMuted, 0.65f));
			X += S(17.0f);
		}
		DrawIcon(pDraw, pLabel, S(14.0f), ImVec2(X + S(7.0f), Mid), Col(t.m_Text), apIcons[Section]);
		Text(pDraw, pLabel, apLabels[Section], X + S(21.0f), Mid, Col(t.m_Text));
		pDraw->PopClipRect();
		ImGui::SetCursorScreenPos(ImVec2(Split, Min.y));
		ImGui::InvisibleButton("##drag_panel", ImVec2(std::max(1.0f, FoldX - Split - S(5.0f)), TopH));
		if(ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f))
		{
			m_aVisWinTarget[0] += Io.MouseDelta.x;
			m_aVisWinTarget[1] += Io.MouseDelta.y;
		}
	}
	// Keep the input and its clear button stationary while focus changes.
	const ImVec2 Content(Split + Pad, Min.y + TopH + S(14.0f));
	const ImVec2 Area(BodyW, H - TopH - S(28.0f));
	ImGui::SetCursorScreenPos(Content);
	if(Section != m_VisLastSection || Kind != m_VisLastKind)
	{
		m_VisLastKind = Kind;
		m_VisLastSection = Section;
		PageEntered();
		m_ScrollTarget = 0.0f;
		if(SettingsKind)
			g_Config.m_XcMenuSettingsSection = Section;
		else
			g_Config.m_XcMenuVisualsSection = Section;
		CancelBind();
	}
	BeginSmoothScroll("##vis_window_scroll", Area, ImGuiWindowFlags_NoScrollbar);
	ImGui::PushID(Kind);
	ImGui::PushID(Section);
	BeginPanelCards(Columns, Fold);
	if(SettingsKind)
		RenderSettingsSection(Section);
	else
		RenderVisualsSection(Section);
	m_AllFolded = EndPanelCards();
	ImGui::PopID();
	ImGui::PopID();
	EndCardScroll();
	if(SettingsKind || Section != VISUALS_COSMETICS)
		m_WheelCaptured = false;
	ResizeGrip(pDraw, Max);
	ImGui::PopFont();
	ImGui::End();
}

// a page that is not made of cards (the demos, the votes) in the same window: a title, a close button, the page
void CXcMenu::RenderPageWindow(float Dt, const char *pIcon, const char *pTitle, void (CXcMenu::*pfnPage)())
{
	const STheme &t = Theme();
	ImGuiIO &Io = ImGui::GetIO();
	const ImVec2 Display = Io.DisplaySize;
	const float W = std::min(S((float)g_Config.m_XcUiWindowW), Display.x - S(32.0f));
	const float H = std::min(S((float)g_Config.m_XcUiWindowH), Display.y - S(40.0f));
	const float TopH = S(60.0f);
	const ImVec2 Min = PreparePanelWindow(Dt, Display, W, H);
	const ImVec2 Max(Min.x + W, Min.y + H);
	ImGui::Begin("##xc_page_window", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoNav);
	ImGui::PopStyleVar(2);
	ImGui::PushFont(Fonts().m_pBody);
	ImDrawList *pDraw = ImGui::GetWindowDrawList();
	const float Round = S(18.0f);
	pDraw->AddRectFilled(Min, Max, Col(ImVec4(t.m_Panel.x, t.m_Panel.y, t.m_Panel.z, 0.95f)), Round);
	pDraw->AddRect(Min, Max, Col(t.m_Border), Round, 0, 1.0f);
	pDraw->AddLine(ImVec2(Min.x, Min.y + TopH), ImVec2(Max.x, Min.y + TopH), Col(t.m_Border), 1.0f);

	// the top: the logo, the icon and the name of the page, the profile, close; the free part drags
	{
		DrawLogo(pDraw, ImVec2(Min.x + S(32.0f), Min.y + TopH * 0.5f), S(28.0f), t.m_Accent, 1.0f, false);
		ImFont *pHead = Fonts().m_pTitle;
		const float HeadSize = pHead->FontSize * 1.15f;
		DrawIcon(pDraw, Fonts().m_pIcons, Fonts().m_pIcons->FontSize, ImVec2(Min.x + S(78.0f), Min.y + TopH * 0.5f), Col(t.m_Accent), pIcon);
		pDraw->AddText(pHead, HeadSize, ImVec2(Min.x + S(96.0f), Min.y + (TopH - HeadSize) * 0.5f), Col(t.m_Text), pTitle);
		const float B = S(32.0f);
		const ImVec2 CMin(Max.x - S(16.0f) - B, Min.y + (TopH - B) * 0.5f);
		ImGui::SetCursorScreenPos(CMin);
		const bool Close = ImGui::InvisibleButton("##page_close", ImVec2(B, B));
		const float CloseHover = Animate(ImGui::GetID("##page_close_h"), ImGui::IsItemHovered() ? 1.0f : 0.0f, 16.0f);
		pDraw->AddRectFilled(CMin, ImVec2(CMin.x + B, CMin.y + B), Col(ImVec4(1, 1, 1, 0.05f * CloseHover)), S(9.0f));
		pDraw->AddRect(CMin, ImVec2(CMin.x + B, CMin.y + B), Col(t.m_Border), S(9.0f), 0, 1.0f);
		DrawIcon(pDraw, Fonts().m_pSmall, Fonts().m_pSmall->FontSize, ImVec2(CMin.x + B * 0.5f, CMin.y + B * 0.5f), Col(Mix(t.m_TextMuted, t.m_Text, CloseHover)), XC_ICON_XMARK);
		const float DragL = Min.x + S(110.0f) + pHead->CalcTextSizeA(HeadSize, FLT_MAX, 0.0f, pTitle).x;
		const float DragR = CMin.x - S(12.0f);
		if(DragR > DragL)
		{
			ImGui::SetCursorScreenPos(ImVec2(DragL, Min.y));
			ImGui::InvisibleButton("##page_drag", ImVec2(DragR - DragL, TopH));
			if(ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f))
			{
				m_aVisWinTarget[0] += Io.MouseDelta.x;
				m_aVisWinTarget[1] += Io.MouseDelta.y;
			}
			if(ImGui::IsItemHovered() || ImGui::IsItemActive())
				ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
		}
		if(Close)
		{
			PlayUiSound(SOUND_CLICK);
			m_Page = PAGE_HOME;
		}
	}

	// the page itself, with room around it; it comes in like a new page
	if(m_LastPageWindow != m_Page)
	{
		m_LastPageWindow = m_Page;
		PageEntered();
	}
	const float Pad = S(18.0f);
	ImGui::SetCursorScreenPos(ImVec2(Min.x + Pad, Min.y + TopH + Pad));
	ImGui::BeginChild("##page_window_body", ImVec2(W - Pad * 2.0f, H - TopH - Pad * 2.0f), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	(this->*pfnPage)();
	ImGui::EndChild();
	ResizeGrip(pDraw, Max);
	ImGui::PopFont();
	ImGui::End();
}

// the bottom right corner of the windows: dragged, it changes their size; three short lines along the round corner
// show it, a little brighter under the mouse
void CXcMenu::ResizeGrip(ImDrawList *pDraw, ImVec2 Max)
{
	const STheme &t = Theme();
	const float G = S(22.0f);
	ImGui::SetCursorScreenPos(ImVec2(Max.x - G, Max.y - G));
	ImGui::InvisibleButton("##window_grip", ImVec2(G, G));
	const bool Active = ImGui::IsItemActive();
	const float Hover = Animate(ImGui::GetID("##window_grip_h"), (ImGui::IsItemHovered() || Active) ? 1.0f : 0.0f, 14.0f);
	if(Active && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0.0f))
	{
		const float Scale = std::max(S(1.0f), 0.01f);
		m_aGripSize[0] += ImGui::GetIO().MouseDelta.x / Scale;
		m_aGripSize[1] += ImGui::GetIO().MouseDelta.y / Scale;
		g_Config.m_XcUiWindowW = std::clamp((int)std::round(m_aGripSize[0]), 760, 2400);
		g_Config.m_XcUiWindowH = std::clamp((int)std::round(m_aGripSize[1]), 480, 1600);
	}
	else
	{
		m_aGripSize[0] = (float)g_Config.m_XcUiWindowW;
		m_aGripSize[1] = (float)g_Config.m_XcUiWindowH;
	}
	if(ImGui::IsItemHovered() || Active)
		ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
	const ImU32 Color = Col(Mix(t.m_TextMuted, t.m_Text, Hover), 0.35f + 0.5f * Hover);
	for(int i = 0; i < 3; i++)
	{
		const float d = S(6.0f) + i * S(4.0f);
		pDraw->AddLine(ImVec2(Max.x - S(5.0f) - d, Max.y - S(5.0f)), ImVec2(Max.x - S(5.0f), Max.y - S(5.0f) - d), Color, S(1.4f));
	}
}
