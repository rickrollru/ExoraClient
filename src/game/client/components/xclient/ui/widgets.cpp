#include "widgets.h"

#include "feedback.h"
#include "icons.h"
#include "lang.h"
#include "theme.h"

#include <base/str.h>
#include <game/client/components/xclient/hud/xc_hud.h>

#include <engine/external/imgui/imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

namespace XcUi
{
	// the visible box of a text drawn at Size from (0, 0)
	static bool InkBounds(ImFont *pFont, float Size, const char *pText, ImVec2 &Min, ImVec2 &Max)
	{
		const float Scale = Size / pFont->FontSize;
		float x = 0.0f;
		bool Any = false;
		Min = ImVec2(FLT_MAX, FLT_MAX);
		Max = ImVec2(-FLT_MAX, -FLT_MAX);
		for(const char *p = pText; *p;)
		{
			unsigned int Char = 0;
			p += ImTextCharFromUtf8(&Char, p, nullptr);
			const ImFontGlyph *pGlyph = pFont->FindGlyph((ImWchar)Char);
			if(!pGlyph)
				continue;
			if(pGlyph->Visible)
			{
				Min.x = std::min(Min.x, x + pGlyph->X0 * Scale);
				Min.y = std::min(Min.y, pGlyph->Y0 * Scale);
				Max.x = std::max(Max.x, x + pGlyph->X1 * Scale);
				Max.y = std::max(Max.y, pGlyph->Y1 * Scale);
				Any = true;
			}
			x += pGlyph->AdvanceX * Scale;
		}
		return Any;
	}

	// the baked font of the same atlas closest to Size that has the glyph: drawn at its own size it stays sharp
	static ImFont *SharpFont(ImFont *pFont, float Size, const char *pText, float *pDrawSize)
	{
		*pDrawSize = Size;
		if(!pFont || !pFont->ContainerAtlas)
			return pFont;
		unsigned int Char = 0;
		ImTextCharFromUtf8(&Char, pText, nullptr);
		ImFont *pBest = pFont;
		float BestDiff = std::fabs(pFont->FontSize - Size);
		for(ImFont *pOther : pFont->ContainerAtlas->Fonts)
		{
			const float Diff = std::fabs(pOther->FontSize - Size);
			if(Diff < BestDiff && pOther->FindGlyphNoFallback((ImWchar)Char))
			{
				pBest = pOther;
				BestDiff = Diff;
			}
		}
		// a size close to a baked one is snapped to it (a pixel or so smaller or bigger looks the same)
		if(BestDiff <= std::max(1.5f, Size * 0.12f))
			*pDrawSize = pBest->FontSize;
		return pBest;
	}

	void DrawIcon(ImDrawList *pDraw, ImFont *pFont, float Size, ImVec2 Center, ImU32 Color, const char *pIcon)
	{
		if(!pIcon || !pIcon[0])
			return;
		if(!pFont)
			pFont = ImGui::GetFont();
		float DrawSize;
		ImFont *pUse = SharpFont(pFont, Size, pIcon, &DrawSize);
		ImVec2 Min, Max;
		if(!InkBounds(pUse, DrawSize, pIcon, Min, Max))
			return;
		const ImVec2 Pos(std::floor(Center.x - (Min.x + Max.x) * 0.5f + 0.5f), std::floor(Center.y - (Min.y + Max.y) * 0.5f + 0.5f));
		pDraw->AddText(pUse, DrawSize, Pos, Color, pIcon);
	}

	static ImGuiID s_DragId = 0;
	static int s_DragFrame = -10;
	static bool s_DragRelative = false;
	static bool s_DragShift = false;
	static float s_DragAnchorFraction = 0.0f;
	static float s_DragAnchorMouse = 0.0f;
	static float s_DragLast = 0.0f;
	static bool s_CursorSlowsDown = false;

	void SetCursorSlowsDown(bool SlowsDown)
	{
		s_CursorSlowsDown = SlowsDown;
	}

	bool AnyDragIsFine()
	{
		return s_DragShift && s_DragFrame >= ImGui::GetFrameCount() - 1;
	}

	float DragFraction(ImGuiID Id, float Current, float TrackLeft, float TrackWidth)
	{
		const ImGuiIO &Io = ImGui::GetIO();
		const int Frame = ImGui::GetFrameCount();
		const float Width = std::max(TrackWidth, 1.0f);
		if(s_DragId != Id || s_DragFrame < Frame - 1)
		{
			// a new drag: the mouse decides, as before
			s_DragId = Id;
			s_DragRelative = false;
			s_DragShift = false;
		}
		if(s_DragFrame == Frame)
			return s_DragLast;
		s_DragFrame = Frame;
		const float Mouse = Io.MousePos.x;
		const bool Shift = Io.KeyShift;
		if(Shift != s_DragShift)
		{
			// Shift pressed or let go: go on from where the value is now
			s_DragShift = Shift;
			s_DragAnchorFraction = s_DragRelative ? s_DragLast : Current;
			s_DragAnchorMouse = Mouse;
			s_DragRelative = true;
		}
		if(!s_DragRelative)
			s_DragLast = std::clamp((Mouse - TrackLeft) / Width, 0.0f, 1.0f);
		else
		{
			// slower with Shift; where the cursor itself is slowed down, the value stays right under it
			const float Factor = Shift && !s_CursorSlowsDown ? 0.1f : 1.0f;
			s_DragLast = std::clamp(s_DragAnchorFraction + (Mouse - s_DragAnchorMouse) / Width * Factor, 0.0f, 1.0f);
			// the mouse ran off the track end while slow: keep the anchor there so going back answers at once
			if(s_DragLast <= 0.0f || s_DragLast >= 1.0f)
			{
				s_DragAnchorFraction = s_DragLast;
				s_DragAnchorMouse = Mouse;
			}
		}
		return s_DragLast;
	}

	bool DragIsFine(ImGuiID Id)
	{
		return s_DragId == Id && s_DragShift && s_DragFrame >= ImGui::GetFrameCount() - 1;
	}

	float TextMiddle(ImFont *pFont, float Size)
	{
		ImVec2 Min, Max;
		if(!pFont || !InkBounds(pFont, Size, "H", Min, Max))
			return Size * 0.5f;
		return (Min.y + Max.y) * 0.5f;
	}

	bool MouseIn(ImVec2 Min, ImVec2 Max)
	{
		const ImVec2 Mouse = ImGui::GetIO().MousePos;
		return Mouse.x >= Min.x && Mouse.x < Max.x && Mouse.y >= Min.y && Mouse.y < Max.y;
	}

	static SFonts s_Fonts;
	static std::unordered_map<ImGuiID, float> s_Animations;

	void SetFonts(const SFonts &Fonts) { s_Fonts = Fonts; }
	const SFonts &Fonts() { return s_Fonts; }

	float Animate(ImGuiID Id, float Target, float Speed)
	{
		auto It = s_Animations.find(Id);
		if(It == s_Animations.end() || AnimationSpeed() <= 0.0f)
		{
			s_Animations[Id] = Target;
			return Target;
		}
		const float Dt = ImGui::GetIO().DeltaTime;
		float &Value = It->second;
		Value += (Target - Value) * (1.0f - std::exp(-Speed * AnimationSpeed() * Dt));
		if(std::abs(Target - Value) < 0.0005f)
			Value = Target;
		return Value;
	}

	// ---------------------------------------------------------------------------------------------
	// card grid state

	// Use a finite duration so a closed control cannot leave a faint, clickable tail.
	float PanelTransition(ImGuiID Id, bool Open, float Seconds)
	{
		ImGuiStorage *pState = ImGui::GetStateStorage();
		const float Target = Open ? 1.0f : 0.0f;
		float Previous = pState->GetFloat(Id, -1.0f);
		if(Previous == Target)
			return Target;
		if(Previous < 0.0f)
			Previous = Target;
		const float Step = AnimationSpeed() > 0.0f ? ImGui::GetIO().DeltaTime * AnimationSpeed() / Seconds : 1.0f;
		const float Progress = std::abs(Target - Previous) <= Step + 0.00001f ? Target : Previous + (Open ? Step : -Step);
		pState->SetFloat(Id, Progress);
		return SmoothStep01(Progress);
	}

	// Critically damped motion: a quick response and a soft landing without overshoot.
	// Integrate the exact curve so the timing is independent of the frame rate.
	static float RevealAmount(ImGuiID Id, bool Open, float Seconds)
	{
		ImGuiStorage *pState = ImGui::GetStateStorage();
		const float Target = Open ? 1.0f : 0.0f;
		const float Previous = pState->GetFloat(Id, -1.0f);
		if(Previous == Target)
			return Target;
		const ImGuiID VelocityId = ImHashStr("velocity", 0, Id);
		float Value = Target, Velocity = 0.0f;
		if(Previous >= 0.0f && AnimationSpeed() > 0.0f)
		{
			const float Dt = ImGui::GetIO().DeltaTime * AnimationSpeed();
			const float Rate = (Open ? 8.5f : 10.5f) / Seconds;
			const float Offset = Previous - Target;
			Velocity = pState->GetFloat(VelocityId);
			if(Velocity * Offset > 0.0f)
				Velocity = 0.0f; // reverse immediately on another click
			const float Travel = (Velocity + Rate * Offset) * Dt;
			const float Decay = std::exp(-Rate * Dt);
			Value = Target + (Offset + Travel) * Decay;
			Velocity = (Velocity - Rate * Travel) * Decay;
			if(std::abs(Value - Target) < 0.002f)
			{
				Value = Target;
				Velocity = 0.0f;
			}
		}
		pState->SetFloat(VelocityId, Velocity);
		pState->SetFloat(Id, Value);
		return Value;
	}

	struct SReveal
	{
		ImGuiID m_HeightId;
		ImVec2 m_Start;
		ImVec2 m_SavedMax;
		float m_Fraction;
	};
	static std::vector<SReveal> s_vReveals;

	bool BeginReveal(const char *pId, bool Open, float Seconds)
	{
		const ImGuiID Id = ImGui::GetID(pId);
		const float Fraction = RevealAmount(Id, Open, Seconds);
		if(Fraction <= 0.0f)
			return false;
		const ImGuiID HeightId = ImHashStr("height", 0, Id);
		const ImVec2 Start = ImGui::GetCursorScreenPos();
		s_vReveals.push_back({HeightId, Start, ImGui::GetCurrentWindow()->DC.CursorMaxPos, Fraction});
		if(Fraction < 1.0f)
		{
			const float Height = ImGui::GetStateStorage()->GetFloat(HeightId);
			ImGui::PushClipRect(ImVec2(-FLT_MAX, Start.y), ImVec2(FLT_MAX, Start.y + Height * Fraction), true);
			ImGui::PushItemFlag(ImGuiItemFlags_Disabled, true);
			const float Lift = (1.0f - Fraction) * (1.0f - Fraction);
			ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * (1.0f - Lift));
			ImGui::SetCursorScreenPos(ImVec2(Start.x, Start.y + std::round(S(10.0f) * Lift)));
		}
		ImGui::BeginGroup();
		return true;
	}

	void EndReveal()
	{
		ImGui::EndGroup();
		const SReveal State = s_vReveals.back();
		s_vReveals.pop_back();
		const ImVec2 Size = ImGui::GetItemRectSize();
		ImGui::GetStateStorage()->SetFloat(State.m_HeightId, Size.y);
		if(State.m_Fraction < 1.0f)
		{
			ImGui::PopStyleVar();
			ImGui::PopItemFlag();
			ImGui::PopClipRect();
			// Reserve only the visible height. The full group is measured even on its first frame.
			ImGui::GetCurrentWindow()->DC.CursorMaxPos = State.m_SavedMax;
			ImGui::SetCursorScreenPos(State.m_Start);
			// Collapse the trailing item gap with the content as well.
			const ImVec2 Gap = ImGui::GetStyle().ItemSpacing;
			ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(Gap.x, Gap.y * State.m_Fraction));
			ImGui::Dummy(ImVec2(Size.x, Size.y * State.m_Fraction));
			ImGui::PopStyleVar();
		}
	}

	// Keep native popup focus and outside-click handling. During the exit only,
	// draw an inert copy of the controls at their last position.
	bool BeginMenuPopup(const char *pId)
	{
		const bool Open = ImGui::IsPopupOpen(pId);
		const ImGuiID Id = ImGui::GetID(pId);
		ImGuiStorage *pState = ImGui::GetStateStorage();
		const ImGuiID Progress = ImHashStr("popup", 0, Id);
		const float Alpha = PanelTransition(Progress, Open, 0.12f);
		if(Alpha <= 0.0f || (!Open && ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup)))
		{
			ImGui::GetCurrentContext()->NextWindowData.ClearFlags();
			return false;
		}
		const ImGuiID X = ImHashStr("x", 0, Id), Y = ImHashStr("y", 0, Id);
		ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * Alpha);
		if(Open)
		{
			if(!ImGui::BeginPopup(pId))
			{
				ImGui::PopStyleVar();
				return false;
			}
			const ImVec2 Pos = ImGui::GetWindowPos();
			pState->SetFloat(X, Pos.x);
			pState->SetFloat(Y, Pos.y);
			pState->SetFloat(X + 1, ImGui::GetWindowWidth());
			pState->SetFloat(Y + 1, ImGui::GetWindowHeight());
		}
		else
		{
			char aWindow[40];
			std::snprintf(aWindow, sizeof(aWindow), "##closing_%08x", Id);
			ImGui::SetNextWindowPos(ImVec2(pState->GetFloat(X), pState->GetFloat(Y)));
			ImGui::SetNextWindowSize(ImVec2(pState->GetFloat(X + 1), pState->GetFloat(Y + 1)));
			ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::GetStyleColorVec4(ImGuiCol_PopupBg));
			ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, ImGui::GetStyle().PopupRounding);
			ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, ImGui::GetStyle().PopupBorderSize);
			const bool Draw = ImGui::Begin(aWindow, nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
				ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus);
			ImGui::PopStyleVar(2);
			ImGui::PopStyleColor();
			if(!Draw)
			{
				ImGui::End();
				ImGui::PopStyleVar();
				return false;
			}
			ImGui::PushItemFlag(ImGuiItemFlags_Disabled, true);
		}
		return true;
	}

	void EndMenuPopup()
	{
		if(ImGui::GetCurrentWindow()->Flags & ImGuiWindowFlags_Popup)
			ImGui::EndPopup();
		else
		{
			ImGui::PopItemFlag();
			ImGui::End();
		}
		ImGui::PopStyleVar();
	}

	struct SCardGrid
	{
		ImVec2 m_Start;
		float m_Width;
		int m_Columns;
		float m_aColumnY[4];
		// current card
		int m_Column;
		ImVec2 m_CardPos;
		float m_CardWidth;
		ImGuiID m_CardId;
		bool m_InCard;
		bool m_Dimmed;
		bool m_Highlighted;
		bool m_HeaderHovered;
		float m_Rise; // how far the current card is still below its place while it appears
		int m_NumCards;
		ImDrawListSplitter m_Splitter;
	};
	static std::vector<SCardGrid> s_vGrids;

	// cards appear one after another when a page opens
	static double s_PageEnterTime = -10.0;
	static constexpr double CARD_APPEAR_TIME = 0.32;
	static constexpr double CARD_APPEAR_STAGGER = 0.045;

	void PageEntered() { s_PageEnterTime = ImGui::GetTime(); }

	static std::string s_HighlightCard;
	static double s_HighlightStart = -10.0;
	static float s_HighlightY = -1.0f;
	static constexpr double HIGHLIGHT_TIME = 2.2;

	static int s_PanelColumns = 0;
	static int s_FoldAction = 0;
	static int s_PanelCards = 0;
	static int s_FoldedCards = 0;
	static bool s_RevealHighlight = false;

	bool AdvancedOptions(const char *pId, bool Reveal)
	{
		ImGui::PushID(pId);
		ImGuiStorage *pState = ImGui::GetStateStorage();
		const ImGuiID Key = ImGui::GetID("##advanced");
		bool Open = Reveal || pState->GetBool(Key);
		if(Button(Tr("Advanced"), Open, -1.0f))
			Open = !Open;
		pState->SetBool(Key, Open);
		const bool Visible = BeginReveal("##body", Open);
		ImGui::PopID();
		return Visible;
	}

	void BeginPanelCards(int Columns, int FoldAction)
	{
		s_PanelColumns = Columns;
		s_FoldAction = FoldAction;
		s_PanelCards = s_FoldedCards = 0;
	}

	bool EndPanelCards()
	{
		s_PanelColumns = 0;
		s_FoldAction = 0;
		return s_PanelCards > 0 && s_FoldedCards == s_PanelCards;
	}

	void HighlightCard(const char *pId)
	{
		s_HighlightCard = pId;
		s_RevealHighlight = true;
		s_HighlightStart = ImGui::GetTime();
		s_HighlightY = -1.0f;
	}

	float HighlightedCardY()
	{
		const float y = s_HighlightY;
		s_HighlightY = -1.0f;
		return y;
	}

	static float Gap() { return S(s_PanelColumns ? 10.0f : 12.0f); }
	static float CardPadding() { return S(s_PanelColumns ? 13.0f : 16.0f); }

	float AvailWidth()
	{
		if(!s_vGrids.empty() && s_vGrids.back().m_InCard)
		{
			const SCardGrid &Grid = s_vGrids.back();
			return Grid.m_CardPos.x + Grid.m_CardWidth - CardPadding() - ImGui::GetCursorScreenPos().x;
		}
		return ImGui::GetContentRegionAvail().x;
	}

	static ImFont *FontOr(ImFont *pFont)
	{
		return pFont ? pFont : ImGui::GetFont();
	}

	// ---------------------------------------------------------------------------------------------
	// text

	static void TextWith(ImFont *pFont, const ImVec4 &Color, const char *pText, float WrapWidth = 0.0f)
	{
		ImGui::PushFont(FontOr(pFont));
		ImGui::PushStyleColor(ImGuiCol_Text, Color);
		if(WrapWidth > 0.0f)
		{
			ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + WrapWidth);
			ImGui::TextUnformatted(pText);
			ImGui::PopTextWrapPos();
		}
		else
		{
			ImGui::TextUnformatted(pText);
		}
		ImGui::PopStyleColor();
		ImGui::PopFont();
	}

	void Header(const char *pText) { TextWith(s_Fonts.m_pHeader, Theme().m_Text, pText); }
	void Title(const char *pText) { TextWith(s_Fonts.m_pTitle, Theme().m_Text, pText); }
	void Description(const char *pText, float WrapWidth) { TextWith(s_Fonts.m_pSmall, Theme().m_TextMuted, pText, WrapWidth > 0.0f ? WrapWidth : AvailWidth()); }
	void ParamLabel(const char *pText) { TextWith(s_Fonts.m_pLabel, Theme().m_TextSecondary, pText); }

	void PanelRect(ImDrawList *pDrawList, ImVec2 Min, ImVec2 Max, float Rounding, const ImVec4 &Fill)
	{
		pDrawList->AddRectFilled(Min, Max, Col(Fill), Rounding);
		pDrawList->AddRect(Min, Max, Col(Theme().m_Border), Rounding, 0, 1.0f);
	}

	// ---------------------------------------------------------------------------------------------
	// controls

	bool Toggle(const char *pId, bool *pValue)
	{
		ImGuiWindow *pWindow = ImGui::GetCurrentWindow();
		if(pWindow->SkipItems)
			return false;
		const ImGuiID Id = pWindow->GetID(pId);
		const ImVec2 Size(S(38.0f), S(22.0f));
		const ImVec2 Pos = ImGui::GetCursorScreenPos();
		const ImRect Rect(Pos, ImVec2(Pos.x + Size.x, Pos.y + Size.y));
		ImGui::ItemSize(Rect);
		if(!ImGui::ItemAdd(Rect, Id))
			return false;

		bool Hovered, Held;
		const bool Pressed = ImGui::ButtonBehavior(Rect, Id, &Hovered, &Held);
		if(Pressed)
		{
			*pValue = !*pValue;
			PlayUiSound(*pValue ? SOUND_TOGGLE_ON : SOUND_TOGGLE_OFF);
			ImGui::MarkItemEdited(Id);
		}

		const STheme &t = Theme();
		const float On = Animate(Id, *pValue ? 1.0f : 0.0f, 16.0f);
		const float Hover = Animate(Id + 1, Hovered ? 1.0f : 0.0f, 18.0f);
		ImVec4 Track = Mix(t.m_Track, t.m_Accent, On);
		Track.w = std::min(Track.w + Hover * 0.06f, 1.0f);
		ImDrawList *pDraw = pWindow->DrawList;
		pDraw->AddRectFilled(Rect.Min, Rect.Max, Col(Track), Size.y * 0.5f);

		const float Radius = Size.y * 0.5f - S(3.0f);
		// the knob stretches a little while pressed
		const float Stretch = Animate(Id + 2, Held ? S(4.0f) : 0.0f, 20.0f);
		const float Left = Rect.Min.x + S(3.0f) + Radius;
		const float Right = Rect.Max.x - S(3.0f) - Radius;
		const float x = Left + (Right - Left) * On;
		const float y = Rect.Min.y + Size.y * 0.5f;
		const ImVec4 Knob = Mix(t.m_Dark ? t.m_TextSecondary : ImVec4(1, 1, 1, 1), t.m_OnAccent, On);
		pDraw->AddRectFilled(ImVec2(x - Radius - Stretch * (1.0f - On), y - Radius), ImVec2(x + Radius + Stretch * On, y + Radius), Col(Knob), Radius);
		return Pressed;
	}

	bool ToggleInt(const char *pId, int *pValue)
	{
		bool Value = *pValue != 0;
		if(!Toggle(pId, &Value))
			return false;
		*pValue = Value ? 1 : 0;
		return true;
	}

	static bool SliderBehavior(const char *pLabel, float *pFraction, const char *pValueText, ImGuiID *pId)
	{
		ImGuiWindow *pWindow = ImGui::GetCurrentWindow();
		if(pWindow->SkipItems)
			return false;
		const ImGuiID Id = pWindow->GetID(pLabel);
		*pId = Id;
		const STheme &t = Theme();
		ImFont *pLabelFont = FontOr(s_Fonts.m_pLabel);
		const float Width = AvailWidth();
		const float TextHeight = pLabelFont->FontSize;
		const float TrackHeight = S(s_PanelColumns ? 3.0f : 4.0f);
		const float GrabRadius = S(s_PanelColumns ? 5.5f : 7.0f);
		const ImVec2 Pos = ImGui::GetCursorScreenPos();
		const float TrackY = Pos.y + TextHeight + S(s_PanelColumns ? 7.0f : 10.0f) + GrabRadius;
		const ImRect Rect(Pos, ImVec2(Pos.x + Width, TrackY + GrabRadius));
		ImGui::ItemSize(Rect);
		if(!ImGui::ItemAdd(Rect, Id))
			return false;

		bool Hovered, Held;
		ImGui::ButtonBehavior(Rect, Id, &Hovered, &Held, ImGuiButtonFlags_PressedOnClick);
		bool Changed = false;
		const float TrackLeft = Rect.Min.x + GrabRadius;
		const float TrackRight = Rect.Max.x - GrabRadius;
		if(Held)
		{
			const float NewFraction = DragFraction(Id, *pFraction, TrackLeft, TrackRight - TrackLeft);
			if(NewFraction != *pFraction)
			{
				*pFraction = NewFraction;
				Changed = true;
			}
		}

		ImDrawList *pDraw = pWindow->DrawList;
		pDraw->AddText(pLabelFont, pLabelFont->FontSize, Pos, Col(t.m_TextSecondary), pLabel);
		const ImVec2 ValueSize = pLabelFont->CalcTextSizeA(pLabelFont->FontSize, FLT_MAX, 0.0f, pValueText);
		// the value turns accent while Shift drags it slowly
		pDraw->AddText(pLabelFont, pLabelFont->FontSize, ImVec2(Rect.Max.x - ValueSize.x, Pos.y), Col((s_PanelColumns && !(ImGui::GetCurrentContext()->CurrentItemFlags & ImGuiItemFlags_Disabled)) || (Held && DragIsFine(Id)) ? t.m_Accent : t.m_Text), pValueText);
		if(Hovered && !Held)
			ImGui::SetItemTooltip("%s", Tr("Hold Shift to drag precisely"));

		// while dragged the grab is exactly where the value is, no lag; it glides only on its own
		const float Shown = Animate(Id, *pFraction, Held ? 1000.0f : 16.0f);
		const float Focus = Animate(Id + 1, (Hovered || Held) ? 1.0f : 0.0f, 18.0f);
		const float FillX = TrackLeft + (TrackRight - TrackLeft) * Shown;
		// the line stops at the grab on both sides: nothing shows through it (also when the slider is off and
		// everything is half transparent)
		const bool Disabled = ImGui::GetCurrentContext()->CurrentItemFlags & ImGuiItemFlags_Disabled;
		const float Cut = GrabRadius + S(s_PanelColumns ? 0.0f : 2.0f);
		if(FillX + Cut < TrackRight)
			pDraw->AddRectFilled(ImVec2(FillX + Cut, TrackY - TrackHeight * 0.5f), ImVec2(TrackRight, TrackY + TrackHeight * 0.5f), Col(t.m_Track), TrackHeight);
		if(FillX - Cut > TrackLeft)
			pDraw->AddRectFilled(ImVec2(TrackLeft, TrackY - TrackHeight * 0.5f), ImVec2(FillX - Cut, TrackY + TrackHeight * 0.5f), Col(Disabled ? t.m_TextMuted : t.m_Accent, Disabled ? 0.6f : 1.0f), TrackHeight);
		if(Disabled)
		{
			// off: a calm grey grab, no halo and no dot
			pDraw->AddCircleFilled(ImVec2(FillX, TrackY), GrabRadius * 0.8f, Col(t.m_TextMuted, 0.8f), 24);
		}
		else
		{
			// soft halo around the grab while hovered
			if(Focus > 0.01f)
				pDraw->AddCircleFilled(ImVec2(FillX, TrackY), GrabRadius * (1.0f + 0.7f * Focus), Col(t.m_Accent, 0.18f * Focus), 24);
			pDraw->AddCircleFilled(ImVec2(FillX, TrackY), GrabRadius, Col(t.m_Accent), 24);
			pDraw->AddCircleFilled(ImVec2(FillX, TrackY), GrabRadius * 0.42f, Col(t.m_OnAccent), 16);
		}
		if(Changed)
			ImGui::MarkItemEdited(Id);
		return Changed;
	}

	bool SliderInt(const char *pLabel, int *pValue, int Min, int Max, const char *pFormat)
	{
		char aValue[64];
		std::snprintf(aValue, sizeof(aValue), pFormat, *pValue);
		float Fraction = Max > Min ? (float)(*pValue - Min) / (Max - Min) : 0.0f;
		ImGuiID Id;
		if(!SliderBehavior(pLabel, &Fraction, aValue, &Id))
			return false;
		const int NewValue = Min + (int)std::lround(Fraction * (Max - Min));
		if(NewValue == *pValue)
			return false;
		*pValue = NewValue;
		PlayUiSound(SOUND_TICK);
		return true;
	}

	bool Segmented(const char *pId, int *pCurrent, const char *const *ppItems, int NumItems)
	{
		ImGuiWindow *pWindow = ImGui::GetCurrentWindow();
		if(pWindow->SkipItems || NumItems <= 0)
			return false;
		const ImGuiID Id = pWindow->GetID(pId);
		const STheme &t = Theme();
		ImFont *pFont = FontOr(s_Fonts.m_pLabel);
		const float Width = AvailWidth();
		const float Height = S(32.0f);
		const ImVec2 Pos = ImGui::GetCursorScreenPos();
		const ImRect Rect(Pos, ImVec2(Pos.x + Width, Pos.y + Height));
		ImGui::ItemSize(Rect);
		if(!ImGui::ItemAdd(Rect, Id))
			return false;

		ImDrawList *pDraw = pWindow->DrawList;
		pDraw->AddRectFilled(Rect.Min, Rect.Max, Col(s_PanelColumns ? ImVec4(t.m_Text.x, t.m_Text.y, t.m_Text.z, 0.055f) : t.m_Track), S(8.0f));
		const float Inset = S(3.0f);
		const float SegmentWidth = (Width - Inset * 2.0f) / NumItems;
		const float Shown = Animate(Id, (float)*pCurrent, 16.0f);
		const ImVec2 HighlightMin(Rect.Min.x + Inset + SegmentWidth * Shown, Rect.Min.y + Inset);
		pDraw->AddRectFilled(HighlightMin, ImVec2(HighlightMin.x + SegmentWidth, Rect.Max.y - Inset), Col(t.m_Accent), S(7.0f));

		// one text size for all parts: the longest word decides how much smaller they get, down to 70%
		const float Room = SegmentWidth - S(10.0f);
		float Size = pFont->FontSize;
		for(int i = 0; i < NumItems; i++)
		{
			const float FullWidth = pFont->CalcTextSizeA(pFont->FontSize, FLT_MAX, 0.0f, ppItems[i]).x;
			if(FullWidth > Room)
				Size = std::min(Size, std::max(pFont->FontSize * Room / FullWidth, pFont->FontSize * 0.7f));
		}

		bool Changed = false;
		for(int i = 0; i < NumItems; i++)
		{
			const ImRect Segment(ImVec2(Rect.Min.x + Inset + SegmentWidth * i, Rect.Min.y), ImVec2(Rect.Min.x + Inset + SegmentWidth * (i + 1), Rect.Max.y));
			const ImGuiID SegmentId = Id + 10 + i;
			bool Hovered, Held;
			// every part is its own item: a button that is not added never gets the click
			ImGui::ItemAdd(Segment, SegmentId);
			if(ImGui::ButtonBehavior(Segment, SegmentId, &Hovered, &Held) && *pCurrent != i)
			{
				*pCurrent = i;
				PlayUiSound(SOUND_TAB);
				Changed = true;
			}
			// text color fades with the highlight passing under it
			const float Under = std::clamp(1.0f - std::abs(Shown - i), 0.0f, 1.0f);
			const float Hover = Animate(SegmentId, Hovered ? 1.0f : 0.0f, 18.0f);
			if(Hover > 0.01f && Under < 1.0f)
				pDraw->AddRectFilled(ImVec2(Segment.Min.x, HighlightMin.y), ImVec2(Segment.Max.x, Rect.Max.y - Inset), Col(t.m_Text, 0.04f * Hover * (1.0f - Under)), S(6.0f));
			const ImVec4 TextColor = Mix(Mix(t.m_TextSecondary, t.m_Text, Hover), t.m_OnAccent, Under);
			// still too long at the smallest size: cut with "...", it never runs into the next part
			const float TextWidth = std::min(pFont->CalcTextSizeA(Size, FLT_MAX, 0.0f, ppItems[i]).x, Room);
			const ImVec2 TextPos(std::floor(Segment.GetCenter().x - TextWidth * 0.5f), std::floor(Segment.GetCenter().y - TextMiddle(pFont, Size) + 0.5f));
			if(pFont->CalcTextSizeA(Size, FLT_MAX, 0.0f, ppItems[i]).x <= Room)
				pDraw->AddText(pFont, Size, TextPos, Col(TextColor), ppItems[i]);
			else
			{
				ImGui::PushFont(pFont);
				ImGui::PushStyleColor(ImGuiCol_Text, TextColor);
				ImGui::RenderTextEllipsis(pDraw, TextPos, ImVec2(TextPos.x + Room, Segment.Max.y), TextPos.x + Room, TextPos.x + Room, ppItems[i], nullptr, nullptr);
				ImGui::PopStyleColor();
				ImGui::PopFont();
				if(Hovered)
					ImGui::SetTooltip("%s", ppItems[i]);
			}
		}
		if(Changed)
			ImGui::MarkItemEdited(Id);
		return Changed;
	}

	bool BindChip(const char *pId, const char *pKeyName, bool Waiting)
	{
		ImGuiWindow *pWindow = ImGui::GetCurrentWindow();
		if(pWindow->SkipItems)
			return false;
		const ImGuiID Id = pWindow->GetID(pId);
		const STheme &t = Theme();
		ImFont *pFont = FontOr(s_Fonts.m_pSmall);
		const char *pText = Waiting ? "..." : (pKeyName && pKeyName[0] ? pKeyName : "-");
		const ImVec2 TextSize = pFont->CalcTextSizeA(pFont->FontSize, FLT_MAX, 0.0f, pText);
		const ImVec2 Size(std::max(TextSize.x + S(16.0f), S(34.0f)), TextSize.y + S(8.0f));
		const ImVec2 Pos = ImGui::GetCursorScreenPos();
		const ImRect Rect(Pos, ImVec2(Pos.x + Size.x, Pos.y + Size.y));
		ImGui::ItemSize(Rect);
		if(!ImGui::ItemAdd(Rect, Id))
			return false;
		bool Hovered, Held;
		const bool Pressed = ImGui::ButtonBehavior(Rect, Id, &Hovered, &Held);
		if(Pressed)
			PlayUiSound(SOUND_CLICK);
		const float Hover = Animate(Id, Hovered ? 1.0f : 0.0f, 18.0f);
		ImDrawList *pDraw = pWindow->DrawList;
		pDraw->AddRectFilled(Rect.Min, Rect.Max, Col(t.m_Track, 1.0f + Hover * 0.6f), S(6.0f));
		if(Waiting)
		{
			// pulsing accent outline while waiting for a key
			const float Pulse = 0.55f + 0.45f * std::sin((float)ImGui::GetTime() * 6.0f);
			pDraw->AddRect(Rect.Min, Rect.Max, Col(t.m_Accent, Pulse), S(6.0f), 0, S(1.5f));
		}
		else
		{
			pDraw->AddRect(Rect.Min, Rect.Max, Col(t.m_Border), S(6.0f));
		}
		pDraw->AddText(pFont, pFont->FontSize, ImVec2(Rect.GetCenter().x - TextSize.x * 0.5f, Rect.GetCenter().y - TextSize.y * 0.5f), Col(Waiting ? t.m_Accent : t.m_TextSecondary), pText);
		return Pressed;
	}

	bool Button(const char *pLabel, bool Primary, float Width)
	{
		ImGuiWindow *pWindow = ImGui::GetCurrentWindow();
		if(pWindow->SkipItems)
			return false;
		const ImGuiID Id = pWindow->GetID(pLabel);
		const STheme &t = Theme();
		ImFont *pFont = FontOr(s_Fonts.m_pLabel);
		const char *pEnd = ImGui::FindRenderedTextEnd(pLabel);
		const ImVec2 TextSize = pFont->CalcTextSizeA(pFont->FontSize, FLT_MAX, 0.0f, pLabel, pEnd);
		const float ButtonWidth = Width > 0.0f ? Width : (Width < 0.0f ? AvailWidth() : TextSize.x + S(28.0f));
		const ImVec2 Pos = ImGui::GetCursorScreenPos();
		const ImRect Rect(Pos, ImVec2(Pos.x + ButtonWidth, Pos.y + S(36.0f)));
		ImGui::ItemSize(Rect);
		if(!ImGui::ItemAdd(Rect, Id))
			return false;
		bool Hovered, Held;
		const bool Pressed = ImGui::ButtonBehavior(Rect, Id, &Hovered, &Held);
		if(Pressed)
			PlayUiSound(SOUND_CLICK);
		const float Hover = Animate(Id, Hovered ? 1.0f : 0.0f, 18.0f);
		const float Press = Animate(Id + 1, Held ? 1.0f : 0.0f, 25.0f);
		// pressing shrinks the button slightly
		const float Shrink = S(1.5f) * Press;
		const ImVec2 Min(Rect.Min.x + Shrink, Rect.Min.y + Shrink);
		const ImVec2 Max(Rect.Max.x - Shrink, Rect.Max.y - Shrink);
		ImDrawList *pDraw = pWindow->DrawList;
		if(Primary)
		{
			ImVec4 Fill = Mix(t.m_Accent, ImVec4(1, 1, 1, 1), 0.12f * Hover);
			pDraw->AddRectFilled(Min, Max, Col(Fill), S(10.0f));
		}
		else
		{
			pDraw->AddRectFilled(Min, Max, Col(t.m_Track, 1.0f + Hover * 0.8f), S(10.0f));
			pDraw->AddRect(Min, Max, Col(t.m_Border), S(10.0f));
		}
		pDraw->AddText(pFont, pFont->FontSize, ImVec2(Rect.GetCenter().x - TextSize.x * 0.5f, Rect.GetCenter().y - TextSize.y * 0.5f), Col(Primary ? t.m_OnAccent : t.m_Text), pLabel, pEnd);
		return Pressed;
	}

	bool IconButton(const char *pIcon, const char *pTooltip, bool Selected)
	{
		ImGuiWindow *pWindow = ImGui::GetCurrentWindow();
		if(pWindow->SkipItems)
			return false;
		const ImGuiID Id = pWindow->GetID(pTooltip ? pTooltip : pIcon);
		const STheme &t = Theme();
		ImFont *pFont = FontOr(s_Fonts.m_pLabel);
		const float Size = S(34.0f);
		const ImVec2 Pos = ImGui::GetCursorScreenPos();
		const ImRect Rect(Pos, ImVec2(Pos.x + Size, Pos.y + Size));
		ImGui::ItemSize(Rect);
		if(!ImGui::ItemAdd(Rect, Id))
			return false;
		bool Hovered, Held;
		const bool Pressed = ImGui::ButtonBehavior(Rect, Id, &Hovered, &Held);
		if(Pressed)
			PlayUiSound(SOUND_CLICK);
		const float Hover = Animate(Id, (Hovered || Selected) ? 1.0f : 0.0f, 18.0f);
		ImDrawList *pDraw = pWindow->DrawList;
		pDraw->AddRectFilled(Rect.Min, Rect.Max, Col(Selected ? ImVec4(t.m_Accent.x, t.m_Accent.y, t.m_Accent.z, 0.18f) : t.m_Track, Selected ? 1.0f : Hover * 1.4f), S(10.0f));
		DrawIcon(pDraw, pFont, pFont->FontSize, Rect.GetCenter(), Col(Selected ? t.m_Accent : Mix(t.m_TextSecondary, t.m_Text, Hover)), pIcon);
		if(pTooltip && Hovered)
			ImGui::SetTooltip("%s", pTooltip);
		return Pressed;
	}

	bool ColorSwatches(const char *pId, int *pCurrent, const ImVec4 *pColors, int NumColors)
	{
		ImGuiWindow *pWindow = ImGui::GetCurrentWindow();
		if(pWindow->SkipItems)
			return false;
		const ImGuiID Id = pWindow->GetID(pId);
		const STheme &t = Theme();
		const float Fit = std::clamp((AvailWidth() - S(4.0f)) / S(32.0f * NumColors - 10.0f), 0.01f, 1.0f);
		const float Radius = S(11.0f) * Fit;
		const float Spacing = S(10.0f) * Fit;
		const ImVec2 Pos = ImGui::GetCursorScreenPos();
		const ImRect Rect(Pos, ImVec2(Pos.x + NumColors * (Radius * 2.0f + Spacing) - Spacing + S(4.0f), Pos.y + Radius * 2.0f + S(4.0f)));
		ImGui::ItemSize(Rect);
		if(!ImGui::ItemAdd(Rect, Id))
			return false;
		bool Changed = false;
		ImDrawList *pDraw = pWindow->DrawList;
		for(int i = 0; i < NumColors; i++)
		{
			const ImVec2 Center(Pos.x + S(2.0f) + Radius + i * (Radius * 2.0f + Spacing), Pos.y + S(2.0f) + Radius);
			const ImRect Hit(ImVec2(Center.x - Radius, Center.y - Radius), ImVec2(Center.x + Radius, Center.y + Radius));
			bool Hovered, Held;
			ImGui::ItemAdd(Hit, Id + 10 + i);
			if(ImGui::ButtonBehavior(Hit, Id + 10 + i, &Hovered, &Held) && *pCurrent != i)
			{
				*pCurrent = i;
				PlayUiSound(SOUND_CLICK);
				Changed = true;
			}
			const float Selected = Animate(Id + 10 + i, *pCurrent == i ? 1.0f : 0.0f, 16.0f);
			const float Hover = Animate(Id + 100 + i, Hovered ? 1.0f : 0.0f, 18.0f);
			const float r = Radius * (0.78f + 0.12f * Hover - 0.18f * Selected);
			pDraw->AddCircleFilled(Center, r, Col(pColors[i]), 28);
			if(Selected > 0.01f)
				pDraw->AddCircle(Center, Radius, Col(t.m_Text, Selected), 28, S(1.6f));
		}
		if(Changed)
			ImGui::MarkItemEdited(Id);
		return Changed;
	}

	bool InputText(const char *pLabel, char *pBuffer, int BufferSize, const char *pHint, float Width, int Flags)
	{
		const STheme &t = Theme();
		ImGui::PushFont(FontOr(s_Fonts.m_pBody));
		ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, S(8.0f));
		ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(S(10.0f), S(8.0f)));
		ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 1.0f);
		ImGui::PushStyleColor(ImGuiCol_FrameBg, t.m_Track);
		ImGui::PushStyleColor(ImGuiCol_Border, t.m_Border);
		ImGui::SetNextItemWidth(Width > 0.0f ? Width : AvailWidth());
		const bool Changed = ImGui::InputTextWithHint(pLabel, pHint ? pHint : "", pBuffer, BufferSize, Flags);
		ImGui::PopStyleColor(2);
		ImGui::PopStyleVar(3);
		ImGui::PopFont();
		return Changed;
	}

	bool SearchField(const char *pId, char *pBuffer, int BufferSize, const char *pHint, float Width)
	{
		if(Width <= 0.0f)
			Width = AvailWidth();
		const bool ShowClear = pBuffer[0] && Width >= S(96.0f);
		bool Changed = InputText(pId, pBuffer, BufferSize, pHint, Width - (ShowClear ? S(40.0f) : 0.0f));
		if(ShowClear)
		{
			ImGui::SameLine(0.0f, S(6.0f));
			ImGui::PushID(pId);
			if(IconButton(XC_ICON_XMARK, Tr("Clear search")))
			{
				pBuffer[0] = 0;
				Changed = true;
			}
			ImGui::PopID();
		}
		return Changed;
	}

	void RowLabel(const char *pLabel, float ControlWidth)
	{
		const float Width = AvailWidth();
		const float StartX = ImGui::GetCursorPosX();
		ImFont *pFont = FontOr(s_Fonts.m_pLabel);
		// center the label on the control line
		const float Offset = std::max((S(22.0f) - pFont->FontSize) * 0.5f, 0.0f);
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + Offset);
		ParamLabel(pLabel);
		ImGui::SameLine();
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() - Offset);
		ImGui::SetCursorPosX(StartX + std::max(Width - ControlWidth, 0.0f));
	}

	// ---------------------------------------------------------------------------------------------
	// navigation

	bool TabCapsule(const char *pId, int *pCurrent, const char *const *ppIcons, const char *const *ppLabels, int NumTabs)
	{
		ImGuiWindow *pWindow = ImGui::GetCurrentWindow();
		if(pWindow->SkipItems)
			return false;
		const ImGuiID Id = pWindow->GetID(pId);
		const STheme &t = Theme();
		ImFont *pFont = FontOr(s_Fonts.m_pLabel);
		const float Height = S(40.0f);
		const float Inset = S(4.0f);
		const float IconGap = S(8.0f);
		const float TabPadding = S(16.0f);

		float aWidths[16];
		float Total = Inset * 2.0f;
		for(int i = 0; i < NumTabs && i < 16; i++)
		{
			const float IconWidth = pFont->CalcTextSizeA(pFont->FontSize, FLT_MAX, 0.0f, ppIcons[i]).x;
			const float LabelWidth = pFont->CalcTextSizeA(pFont->FontSize, FLT_MAX, 0.0f, ppLabels[i]).x;
			aWidths[i] = TabPadding * 2.0f + IconWidth + IconGap + LabelWidth;
			Total += aWidths[i];
		}
		const ImVec2 Pos = ImGui::GetCursorScreenPos();
		const ImRect Rect(Pos, ImVec2(Pos.x + Total, Pos.y + Height));
		ImGui::ItemSize(Rect);
		if(!ImGui::ItemAdd(Rect, Id))
			return false;

		ImDrawList *pDraw = pWindow->DrawList;
		PanelRect(pDraw, Rect.Min, Rect.Max, Height * 0.5f, t.m_Panel);

		// highlight slides and resizes between tabs
		// *pCurrent -1: the open page is not a tab here, nothing is highlighted
		const bool HasCurrent = *pCurrent >= 0 && *pCurrent < NumTabs;
		float SelectedX = Rect.Min.x + Inset;
		for(int i = 0; HasCurrent && i < *pCurrent; i++)
			SelectedX += aWidths[i];
		const float HighlightX = Animate(Id, SelectedX, 16.0f);
		const float HighlightW = Animate(Id + 1, HasCurrent ? aWidths[*pCurrent] : 0.0f, 16.0f);
		if(HighlightW > S(2.0f))
			pDraw->AddRectFilled(ImVec2(HighlightX, Rect.Min.y + Inset), ImVec2(HighlightX + HighlightW, Rect.Max.y - Inset), Col(t.m_Accent), (Height - Inset * 2.0f) * 0.5f);

		bool Changed = false;
		float x = Rect.Min.x + Inset;
		for(int i = 0; i < NumTabs; i++)
		{
			const ImRect Tab(ImVec2(x, Rect.Min.y), ImVec2(x + aWidths[i], Rect.Max.y));
			bool Hovered, Held;
			ImGui::ItemAdd(Tab, Id + 10 + i);
			if(ImGui::ButtonBehavior(Tab, Id + 10 + i, &Hovered, &Held) && *pCurrent != i)
			{
				*pCurrent = i;
				PlayUiSound(SOUND_TAB);
				Changed = true;
			}
			const float Under = HighlightW > S(2.0f) ? std::clamp(1.0f - std::abs(HighlightX - Tab.Min.x) / std::max(aWidths[i], 1.0f), 0.0f, 1.0f) : 0.0f;
			const float Hover = Animate(Id + 10 + i, Hovered ? 1.0f : 0.0f, 18.0f);
			const ImVec4 TextColor = Mix(Mix(t.m_TextMuted, t.m_Text, Hover), t.m_OnAccent, Under);
			// text and icon both centered on the middle of the capitals
			const float TextY = std::floor(Rect.GetCenter().y - TextMiddle(pFont, pFont->FontSize) + 0.5f);
			const float IconWidth = pFont->CalcTextSizeA(pFont->FontSize, FLT_MAX, 0.0f, ppIcons[i]).x;
			DrawIcon(pDraw, pFont, pFont->FontSize, ImVec2(x + TabPadding + IconWidth * 0.5f, Rect.GetCenter().y), Col(TextColor), ppIcons[i]);
			pDraw->AddText(pFont, pFont->FontSize, ImVec2(x + TabPadding + IconWidth + IconGap, TextY), Col(TextColor), ppLabels[i]);
			x += aWidths[i];
		}
		return Changed;
	}

	bool SideNav(const char *pId, int *pCurrent, const char *const *ppIcons, const char *const *ppLabels, int NumItems, float Width)
	{
		ImGuiWindow *pWindow = ImGui::GetCurrentWindow();
		if(pWindow->SkipItems)
			return false;
		const ImGuiID Id = pWindow->GetID(pId);
		const STheme &t = Theme();
		ImFont *pFont = FontOr(s_Fonts.m_pLabel);
		const float ItemHeight = S(40.0f);
		const ImVec2 Pos = ImGui::GetCursorScreenPos();
		const ImRect Rect(Pos, ImVec2(Pos.x + Width, Pos.y + ItemHeight * NumItems));
		ImGui::ItemSize(Rect);
		if(!ImGui::ItemAdd(Rect, Id))
			return false;

		ImDrawList *pDraw = pWindow->DrawList;
		const float HighlightY = Animate(Id, Pos.y + ItemHeight * *pCurrent, 16.0f);
		pDraw->AddRectFilled(ImVec2(Pos.x, HighlightY), ImVec2(Pos.x + Width, HighlightY + ItemHeight), Col(t.m_Card), S(10.0f));
		pDraw->AddRect(ImVec2(Pos.x, HighlightY), ImVec2(Pos.x + Width, HighlightY + ItemHeight), Col(t.m_Border), S(10.0f));
		// small accent bar on the left of the selected item
		pDraw->AddRectFilled(ImVec2(Pos.x + S(6.0f), HighlightY + S(12.0f)), ImVec2(Pos.x + S(9.0f), HighlightY + ItemHeight - S(12.0f)), Col(t.m_Accent), S(2.0f));

		bool Changed = false;
		for(int i = 0; i < NumItems; i++)
		{
			const ImRect Item(ImVec2(Pos.x, Pos.y + ItemHeight * i), ImVec2(Pos.x + Width, Pos.y + ItemHeight * (i + 1)));
			bool Hovered, Held;
			ImGui::ItemAdd(Item, Id + 10 + i);
			if(ImGui::ButtonBehavior(Item, Id + 10 + i, &Hovered, &Held) && *pCurrent != i)
			{
				*pCurrent = i;
				PlayUiSound(SOUND_TAB);
				Changed = true;
			}
			const float Hover = Animate(Id + 10 + i, (Hovered || *pCurrent == i) ? 1.0f : 0.0f, 18.0f);
			const ImVec4 TextColor = Mix(t.m_TextMuted, t.m_Text, Hover);
			const float TextY = std::floor(Item.GetCenter().y - TextMiddle(pFont, pFont->FontSize) + 0.5f);
			// the icons in one column: each centered in the same slot
			DrawIcon(pDraw, pFont, pFont->FontSize, ImVec2(Item.Min.x + S(27.0f), Item.GetCenter().y), Col(*pCurrent == i ? t.m_Accent : TextColor), ppIcons[i]);
			pDraw->AddText(pFont, pFont->FontSize, ImVec2(Item.Min.x + S(44.0f), TextY), Col(TextColor), ppLabels[i]);
		}
		return Changed;
	}

	// ---------------------------------------------------------------------------------------------
	// cards

	void BeginCardGrid(const char *pId, int Columns)
	{
		if(s_PanelColumns)
			Columns = std::min(Columns, s_PanelColumns);
		SCardGrid &Grid = s_vGrids.emplace_back();
		Grid.m_Start = ImGui::GetCursorScreenPos();
		Grid.m_Width = ImGui::GetContentRegionAvail().x;
		Grid.m_Columns = std::clamp(Columns, 1, 4);
		for(float &y : Grid.m_aColumnY)
			y = Grid.m_Start.y;
		Grid.m_InCard = false;
		Grid.m_NumCards = 0;
		Grid.m_Rise = 0.0f;
		ImGui::PushID(pId);
	}

	void EndCardGrid()
	{
		SCardGrid &Grid = s_vGrids.back();
		float Bottom = Grid.m_Start.y;
		for(int i = 0; i < Grid.m_Columns; i++)
			Bottom = std::max(Bottom, Grid.m_aColumnY[i]);
		ImGui::PopID();
		ImGui::SetCursorScreenPos(Grid.m_Start);
		ImGui::Dummy(ImVec2(Grid.m_Width, std::max(Bottom - Grid.m_Start.y - Gap(), 0.0f)));
		s_vGrids.pop_back();
	}

	static void FinishCard();

	bool BeginCard(const char *pId, const char *pTitle, const char *pDescription, int *pEnabled)
	{
		SCardGrid &Grid = s_vGrids.back();
		const STheme &t = Theme();
		// Balance once per layout. Resizing a card must never move its neighbours sideways.
		ImGuiStorage *pLayout = ImGui::GetStateStorage();
		const ImGuiID ColumnId = ImHashStr("column", 0, ImGui::GetID(pId) ^ (ImGuiID)Grid.m_Columns);
		int Column = s_PanelColumns && Grid.m_Columns > 1 ? pLayout->GetInt(ColumnId, -1) : -1;
		if(Column < 0 || Column >= Grid.m_Columns)
		{
			Column = 0;
			for(int i = 1; i < Grid.m_Columns; i++)
				if(Grid.m_aColumnY[i] < Grid.m_aColumnY[Column] - 1.0f)
					Column = i;
			if(s_PanelColumns && Grid.m_Columns > 1)
				pLayout->SetInt(ColumnId, Column);
		}
		Grid.m_Column = Column;
		Grid.m_CardWidth = (Grid.m_Width - Gap() * (Grid.m_Columns - 1)) / Grid.m_Columns;
		Grid.m_CardPos = ImVec2(Grid.m_Start.x + Column * (Grid.m_CardWidth + Gap()), Grid.m_aColumnY[Column]);
		// fades in and rises into its place, a little later than the card before it
		float Appear = 1.0f;
		if(AnimationSpeed() > 0.0f)
		{
			const double Age = (ImGui::GetTime() - s_PageEnterTime) * AnimationSpeed() - (s_PanelColumns ? std::min(Grid.m_NumCards, 5) * 0.016 : std::min(Grid.m_NumCards, 12) * CARD_APPEAR_STAGGER);
			const float x = std::clamp((float)(Age / CARD_APPEAR_TIME), 0.0f, 1.0f);
			Appear = 1.0f - (1.0f - x) * (1.0f - x) * (1.0f - x); // ease out
		}
		Grid.m_NumCards++;
		Grid.m_Rise = (1.0f - Appear) * S(s_PanelColumns ? 9.0f : 16.0f);
		Grid.m_CardPos.y += Grid.m_Rise;
		ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * Appear);
		Grid.m_CardId = ImGui::GetID(pId);
		Grid.m_InCard = true;
		Grid.m_Highlighted = ImGui::GetTime() - s_HighlightStart < HIGHLIGHT_TIME && s_HighlightCard == pId;
		if(Grid.m_Highlighted)
		{
			// position inside the scrolled content, the page scrolls there
			const ImGuiWindow *pWindow = ImGui::GetCurrentWindow();
			s_HighlightY = Grid.m_CardPos.y - pWindow->Pos.y + pWindow->Scroll.y;
		}

		ImDrawList *pDraw = ImGui::GetWindowDrawList();
		Grid.m_Splitter.Split(pDraw, 2);
		Grid.m_Splitter.SetCurrentChannel(pDraw, 1);
		ImGui::PushID(pId);
		ImGui::SetCursorScreenPos(ImVec2(Grid.m_CardPos.x + CardPadding(), Grid.m_CardPos.y + CardPadding()));
		ImGui::BeginGroup();

		// header: title and description on the left, toggle on the right
		const float ToggleWidth = pEnabled ? S(38.0f) + S(12.0f) : 0.0f;
		const ImVec2 HeaderPos = ImGui::GetCursorScreenPos();
		if(s_PanelColumns)
		{
			const float Right = Grid.m_CardPos.x + Grid.m_CardWidth - CardPadding();
			const float Height = S(23.0f);
			const float Center = HeaderPos.y + Height * 0.5f;
			const float LabelWidth = Grid.m_CardWidth - 2.0f * CardPadding() - ToggleWidth;
			ImGuiStorage *pState = ImGui::GetStateStorage();
			const ImGuiID Key = ImGui::GetID("##folded");
			const bool Off = pEnabled && !*pEnabled;
			const ImGuiID LastOff = ImGui::GetID("##was_off");
			bool Folded = pState->GetBool(Key, Off);
			if(pEnabled && pState->GetBool(LastOff, Off) != Off)
				Folded = Off;
			if(s_FoldAction)
				Folded = s_FoldAction < 0;
			if(Grid.m_Highlighted && s_RevealHighlight)
			{
				Folded = false;
				s_RevealHighlight = false;
			}
			const ImVec2 SwitchPos(Right - S(38.0f), HeaderPos.y);
			const ImVec2 SwitchEnd(Right, HeaderPos.y + S(22.0f));
			const bool OverSwitch = pEnabled && ImGui::IsMouseHoveringRect(SwitchPos, SwitchEnd);
			const ImRect Header(Grid.m_CardPos, ImVec2(Grid.m_CardPos.x + Grid.m_CardWidth, HeaderPos.y + Height + (Folded ? CardPadding() : S(5.0f))));
			const ImGuiID HeaderId = ImGui::GetID("##title");
			ImGui::ItemSize(ImVec2(std::max(LabelWidth, 1.0f), Height));
			bool OverTitle = false, Held = false;
			const bool TitleHit = ImGui::ItemAdd(Header, HeaderId) && (!OverSwitch || ImGui::GetActiveID() == HeaderId) &&
				ImGui::ButtonBehavior(Header, HeaderId, &OverTitle, &Held) && !OverSwitch;
			Grid.m_HeaderHovered = OverTitle && !OverSwitch;
			ImFont *pFont = Fonts().m_pLabel;
			char aTitle[256];
			XcFitText(pFont, pFont->FontSize, pTitle, LabelWidth, aTitle, sizeof(aTitle));
			pDraw->AddText(pFont, pFont->FontSize, ImVec2(HeaderPos.x, std::round(Center - TextMiddle(pFont, pFont->FontSize))), Col(t.m_Text), aTitle);
			const ImGuiID SuppressTip = ImGui::GetID("##suppress_tip");
			if(TitleHit || (!Grid.m_HeaderHovered && pState->GetBool(SuppressTip)))
				pState->SetBool(SuppressTip, TitleHit);
			if(Grid.m_HeaderHovered && !pState->GetBool(SuppressTip) && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && (str_comp(aTitle, pTitle) || (pDescription && *pDescription)))
			{
				ImGui::BeginTooltip();
				ImGui::PushTextWrapPos(S(320.0f));
				if(str_comp(aTitle, pTitle))
					ImGui::TextUnformatted(pTitle);
				if(pDescription && *pDescription)
					ImGui::TextUnformatted(pDescription);
				ImGui::PopTextWrapPos();
				ImGui::EndTooltip();
			}
			if(pEnabled)
			{
				ImGui::SetCursorScreenPos(SwitchPos);
				if(ToggleInt("##enabled", pEnabled))
					Folded = !*pEnabled;
				pState->SetBool(LastOff, !*pEnabled);
			}
			if(TitleHit)
			{
				Folded = !Folded;
				PlayUiSound(SOUND_CLICK);
			}
			pState->SetBool(Key, Folded);
			s_PanelCards++;
			if(Folded)
				s_FoldedCards++;
			ImGui::SetCursorScreenPos(ImVec2(HeaderPos.x, HeaderPos.y + Height));
			if(!BeginReveal("##card_body", !Folded, 0.24f))
			{
				// EndGroup includes the last hit rectangle. Keep the extra clickable
				// header padding out of the collapsed layout.
				ImGui::Dummy(ImVec2(0.0f, 0.0f));
				ImGui::EndGroup();
				FinishCard();
				return false;
			}
			ImGui::SetCursorScreenPos(ImVec2(HeaderPos.x, ImGui::GetCursorScreenPos().y + S(11.0f)));
		}
		else
		{
			Title(pTitle);
			if(pDescription && pDescription[0])
			{
				ImGui::SetCursorScreenPos(ImVec2(HeaderPos.x, ImGui::GetCursorScreenPos().y - S(6.0f)));
				Description(pDescription, Grid.m_CardWidth - CardPadding() * 2.0f - ToggleWidth);
			}
			const float HeaderBottom = ImGui::GetCursorScreenPos().y;
			if(pEnabled)
			{
				ImGui::SetCursorScreenPos(ImVec2(Grid.m_CardPos.x + Grid.m_CardWidth - CardPadding() - S(38.0f), HeaderPos.y));
				ToggleInt("##enabled", pEnabled);
			}
			ImGui::SetCursorScreenPos(ImVec2(HeaderPos.x, std::max(HeaderBottom, ImGui::GetCursorScreenPos().y)));
		}

		Grid.m_Dimmed = pEnabled && !*pEnabled;
		const float Dim = Animate(Grid.m_CardId + 5, Grid.m_Dimmed ? 1.0f : 0.0f, 14.0f);
		if(!s_PanelColumns)
		{
			// separator between header and parameters
			const float LineY = ImGui::GetCursorScreenPos().y + S(2.0f);
			pDraw->AddLine(ImVec2(Grid.m_CardPos.x + CardPadding(), LineY), ImVec2(Grid.m_CardPos.x + Grid.m_CardWidth - CardPadding(), LineY), Col(t.m_Border), 1.0f);
			ImGui::Dummy(ImVec2(0.0f, S(6.0f)));
		}
		ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * (1.0f - 0.10f * Dim));
		ImGui::BeginDisabled(Grid.m_Dimmed);
		return true;
	}

	void EndCard()
	{
		ImGui::EndDisabled();
		ImGui::PopStyleVar();
		if(s_PanelColumns)
			EndReveal();
		ImGui::EndGroup();
		FinishCard();
	}

	static void FinishCard()
	{
		SCardGrid &Grid = s_vGrids.back();
		const float Bottom = ImGui::GetItemRectMax().y + CardPadding();
		const ImVec2 Min = Grid.m_CardPos;
		const ImVec2 Max(Grid.m_CardPos.x + Grid.m_CardWidth, Bottom);

		ImDrawList *pDraw = ImGui::GetWindowDrawList();
		Grid.m_Splitter.SetCurrentChannel(pDraw, 0);
		const bool Visible = ImGui::IsRectVisible(Min, Max);
		const bool Hovered = s_PanelColumns ? Grid.m_HeaderHovered :
			ImGui::IsMouseHoveringRect(Min, Max) && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows);
		const float Hover = Animate(Grid.m_CardId + 6, Hovered ? 1.0f : 0.0f, 12.0f);
		const STheme &t = Theme();
		const float Round = S(s_PanelColumns ? 10.0f : 12.0f);
		if(Visible && s_PanelColumns)
		{
			pDraw->AddRectFilled(Min, Max, Col(IslandSurface(t, 1.0f)), Round);
			pDraw->AddRectFilled(Min, Max, Col(t.m_Text, 0.026f + Hover * 0.026f), Round);
			pDraw->AddRect(Min, Max, Col(t.m_Border), Round);
		}
		else if(Visible)
			PanelRect(pDraw, Min, Max, Round, Mix(t.m_Card, t.m_CardHover, Hover));
		Grid.m_Splitter.Merge(pDraw);
		if(Visible && Grid.m_Highlighted)
		{
			// found by the search: the accent frame pulses a few times and fades out
			const float Age = (float)(ImGui::GetTime() - s_HighlightStart);
			const float Fade = 1.0f - Age / (float)HIGHLIGHT_TIME;
			const float Pulse = 0.55f + 0.45f * std::cos(Age * 7.0f);
			pDraw->AddRect(Min, Max, Col(t.m_Accent, Fade * Pulse), Round, 0, S(2.0f));
		}

		ImGui::PopID();
		ImGui::PopStyleVar(); // the appear alpha
		Grid.m_aColumnY[Grid.m_Column] = Bottom - Grid.m_Rise + Gap();
		Grid.m_InCard = false;
	}

	void DrawLogo(ImDrawList *pDraw, ImVec2 Center, float Size, const ImVec4 &Accent, float Alpha, bool Tile)
	{
		// the logo is drawn in a 100 x 100 box (docs/xclient/logo/files/exora_hook_x.svg)
		const float k = Size / 100.0f;
		auto P = [&](float x, float y) { return ImVec2(Center.x + (x - 50.0f) * k, Center.y + (y - 50.0f) * k); };
		const float Thick = 9.0f * k;
		if(Tile)
			pDraw->AddRectFilled(P(0.0f, 0.0f), P(100.0f, 100.0f), Col(ImVec4(0.067f, 0.075f, 0.094f, 1.0f), Alpha), 28.0f * k);
		const ImU32 White = Col(ImVec4(0.93f, 0.933f, 0.95f, 1.0f), Alpha);
		const ImU32 Blue = Col(Accent, Alpha);
		// the hook: a straight line that curls at the bottom left
		pDraw->PathLineTo(P(74.0f, 26.0f));
		pDraw->PathLineTo(P(40.0f, 62.0f));
		pDraw->PathBezierCubicCurveTo(P(34.0f, 68.0f), P(30.0f, 72.0f), P(26.0f, 72.0f), 10);
		pDraw->PathBezierCubicCurveTo(P(21.0f, 72.0f), P(20.0f, 66.0f), P(24.0f, 63.0f), 10);
		pDraw->PathStroke(White, ImDrawFlags_None, Thick);
		// round caps
		pDraw->AddCircleFilled(P(74.0f, 26.0f), Thick * 0.5f, White, 16);
		pDraw->AddCircleFilled(P(24.0f, 63.0f), Thick * 0.5f, White, 16);
		// the accent line over it
		pDraw->AddLine(P(28.0f, 26.0f), P(74.0f, 76.0f), Blue, Thick);
		pDraw->AddCircleFilled(P(28.0f, 26.0f), Thick * 0.5f, Blue, 16);
		pDraw->AddCircleFilled(P(74.0f, 76.0f), Thick * 0.5f, Blue, 16);
	}
} // namespace XcUi
