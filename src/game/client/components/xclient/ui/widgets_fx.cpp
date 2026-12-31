// Widgets for the visuals page: effect color picker and "mine / dummy / others" chips.
#include "feedback.h"
#include "icons.h"
#include "lang.h"
#include "theme.h"
#include "widgets.h"

#include <base/color.h>

#include <engine/external/imgui/imgui_internal.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace XcUi
{
	static ImVec4 HslToVec(float h, float s, float l)
	{
		const ColorRGBA Rgb = color_cast<ColorRGBA>(ColorHSLA(h, s, l, 1.0f));
		return ImVec4(Rgb.r, Rgb.g, Rgb.b, 1.0f);
	}

	// horizontal bar with the whole hue circle, the knob shows the current hue
	static bool HueBar(const char *pId, float *pHue, float Saturation, float Lightness)
	{
		ImGuiWindow *pWindow = ImGui::GetCurrentWindow();
		if(pWindow->SkipItems)
			return false;
		const ImGuiID Id = pWindow->GetID(pId);
		const float Width = AvailWidth();
		const float Height = S(14.0f);
		const ImVec2 Pos = ImGui::GetCursorScreenPos();
		// a bit taller hit area than the bar
		const ImRect Rect(Pos, ImVec2(Pos.x + Width, Pos.y + Height + S(8.0f)));
		ImGui::ItemSize(Rect);
		if(!ImGui::ItemAdd(Rect, Id))
			return false;
		bool Hovered, Held;
		ImGui::ButtonBehavior(Rect, Id, &Hovered, &Held, ImGuiButtonFlags_PressedOnClick);
		bool Changed = false;
		if(Held)
		{
			const float Hue = std::min(DragFraction(Id, *pHue, Rect.Min.x, Width), 0.999f);
			if(Hue != *pHue)
			{
				*pHue = Hue;
				Changed = true;
			}
		}

		ImDrawList *pDraw = pWindow->DrawList;
		const ImVec2 BarMin(Rect.Min.x, Rect.Min.y + S(4.0f));
		const ImVec2 BarMax(Rect.Max.x, BarMin.y + Height);
		// six gradient pieces make the hue circle, rounded ends are separate caps
		const int Pieces = 12;
		const float Rounding = Height * 0.5f;
		const float InnerMin = BarMin.x + Rounding;
		const float InnerWidth = (BarMax.x - BarMin.x) - Rounding * 2.0f;
		pDraw->AddCircleFilled(ImVec2(BarMin.x + Rounding, BarMin.y + Rounding), Rounding, Col(HslToVec(0.0f, Saturation, Lightness)), 16);
		pDraw->AddCircleFilled(ImVec2(BarMax.x - Rounding, BarMin.y + Rounding), Rounding, Col(HslToVec(0.999f, Saturation, Lightness)), 16);
		for(int i = 0; i < Pieces; i++)
		{
			const float a = (float)i / Pieces;
			const float b = (float)(i + 1) / Pieces;
			const ImU32 Left = Col(HslToVec(a, Saturation, Lightness));
			const ImU32 Right = Col(HslToVec(std::min(b, 0.999f), Saturation, Lightness));
			pDraw->AddRectFilledMultiColor(ImVec2(InnerMin + InnerWidth * a, BarMin.y), ImVec2(InnerMin + InnerWidth * b + 0.5f, BarMax.y), Left, Right, Right, Left);
		}
		const float KnobX = InnerMin + InnerWidth * *pHue;
		const float Knob = Animate(Id, Hovered || Held ? 1.0f : 0.0f, 18.0f);
		const ImVec2 KnobCenter(KnobX, BarMin.y + Rounding);
		pDraw->AddCircleFilled(KnobCenter, Rounding + S(3.0f) + Knob * S(1.5f), Col(ImVec4(1, 1, 1, 1)), 24);
		pDraw->AddCircleFilled(KnobCenter, Rounding + Knob * S(1.0f), Col(HslToVec(*pHue, Saturation, Lightness)), 24);
		return Changed;
	}

	bool EffectColorPicker(const char *pId, int *pMode, unsigned *pColor)
	{
		ImGui::PushID(pId);
		bool Changed = false;
		const char *apModes[] = {Tr("Accent"), Tr("Own"), Tr("Rainbow"), Tr("Skin")};
		int Mode = std::clamp(*pMode, 0, 3);
		if(Segmented("##mode", &Mode, apModes, 4))
		{
			*pMode = Mode;
			Changed = true;
		}
		if(BeginReveal("##custom_color", Mode == 1))
		{
			ColorHSLA Hsl(*pColor);
			// swatches: a few ready hues plus white
			static const float s_aHues[] = {0.61f, 0.53f, 0.44f, 0.33f, 0.22f, 0.13f, 0.07f, 0.0f, 0.93f, 0.8f, 0.72f};
			ImVec4 aColors[std::size(s_aHues) + 1];
			for(size_t i = 0; i < std::size(s_aHues); i++)
				aColors[i] = HslToVec(s_aHues[i], 0.9f, 0.62f);
			aColors[std::size(s_aHues)] = ImVec4(0.95f, 0.95f, 0.97f, 1.0f);
			int Picked = -1;
			if(ColorSwatches("##swatches", &Picked, aColors, (int)std::size(aColors)) && Picked >= 0)
			{
				if(Picked == (int)std::size(s_aHues))
					Hsl = ColorHSLA(Hsl.h, 0.0f, 1.0f, 1.0f);
				else
					Hsl = ColorHSLA(s_aHues[Picked], 0.9f, 0.62f, 1.0f);
				*pColor = Hsl.Pack(false);
				Changed = true;
			}
			float Hue = Hsl.h;
			if(HueBar("##hue", &Hue, std::max(Hsl.s, 0.6f), std::clamp(Hsl.l, 0.35f, 0.75f)))
			{
				Hsl.h = Hue;
				Hsl.s = std::max(Hsl.s, 0.6f);
				Hsl.l = std::clamp(Hsl.l, 0.35f, 0.75f);
				*pColor = Hsl.Pack(false);
				Changed = true;
			}
			int Lightness = (int)std::round(Hsl.l * 100.0f);
			if(SliderInt(Tr("Brightness"), &Lightness, 20, 100, "%d%%"))
			{
				Hsl.l = Lightness / 100.0f;
				*pColor = Hsl.Pack(false);
				Changed = true;
			}
			EndReveal();
		}
		ImGui::PopID();
		return Changed;
	}

	// a row of chips that are each on or off on their own
	static bool ToggleChipRow(const char *pId, const char *const *ppLabels, int **ppValues, int Num)
	{
		ImGuiWindow *pWindow = ImGui::GetCurrentWindow();
		if(pWindow->SkipItems || Num <= 0)
			return false;
		ImGui::PushID(pId);
		const STheme &t = Theme();
		ImFont *pFont = Fonts().m_pLabel ? Fonts().m_pLabel : ImGui::GetFont();
		const float Gap = S(6.0f);
		const float Width = (AvailWidth() - Gap * (Num - 1)) / Num;
		const float Height = S(30.0f);
		const ImVec2 Start = ImGui::GetCursorScreenPos();
		bool Changed = false;
		for(int i = 0; i < Num; i++)
		{
			const ImRect Rect(ImVec2(Start.x + i * (Width + Gap), Start.y), ImVec2(Start.x + i * (Width + Gap) + Width, Start.y + Height));
			const ImGuiID Id = pWindow->GetID(ppLabels[i]);
			ImGui::ItemSize(ImRect(Rect.Min, ImVec2(Rect.Max.x, Rect.Max.y)));
			if(i < Num - 1)
				ImGui::SameLine(0.0f, Gap);
			if(!ImGui::ItemAdd(Rect, Id))
				continue;
			bool Hovered, Held;
			if(ImGui::ButtonBehavior(Rect, Id, &Hovered, &Held))
			{
				*ppValues[i] = !*ppValues[i];
				PlayUiSound(*ppValues[i] ? SOUND_TOGGLE_ON : SOUND_TOGGLE_OFF);
				Changed = true;
			}
			const float On = Animate(Id, *ppValues[i] ? 1.0f : 0.0f, 16.0f);
			const float Hover = Animate(Id + 1, Hovered ? 1.0f : 0.0f, 18.0f);
			ImDrawList *pDraw = pWindow->DrawList;
			pDraw->AddRectFilled(Rect.Min, Rect.Max, Col(Mix(t.m_Track, ImVec4(t.m_Accent.x, t.m_Accent.y, t.m_Accent.z, 0.22f), On), 1.0f + Hover * 0.3f), S(8.0f));
			pDraw->AddRect(Rect.Min, Rect.Max, Col(t.m_Accent, On * 0.8f), S(8.0f), 0, 1.0f);
			const ImVec2 TextSize = pFont->CalcTextSizeA(pFont->FontSize, FLT_MAX, 0.0f, ppLabels[i]);
			pDraw->AddText(pFont, pFont->FontSize, ImVec2(std::floor(Rect.GetCenter().x - TextSize.x * 0.5f), std::floor(Rect.GetCenter().y - TextMiddle(pFont, pFont->FontSize) + 0.5f)), Col(Mix(t.m_TextMuted, t.m_Text, std::max(On, Hover))), ppLabels[i]);
		}
		ImGui::PopID();
		return Changed;
	}

	bool TargetChips(const char *pId, int *pSelf, int *pDummy, int *pOthers)
	{
		const char *apLabels[] = {Tr("Mine"), Tr("Dummy"), Tr("Others")};
		int *apValues[] = {pSelf, pDummy, pOthers};
		ImGui::PushID(pId);
		std::string Summary;
		for(int i = 0; i < 3; ++i)
		{
			if(!*apValues[i])
				continue;
			if(!Summary.empty())
				Summary += ", ";
			Summary += apLabels[i];
		}
		if(Summary.empty())
			Summary = Tr("None");
		else if(*pSelf && *pDummy && *pOthers)
			Summary = Tr("All");
		const float Width = AvailWidth();
		const ImVec2 Pos = ImGui::GetCursorScreenPos();
		const STheme &t = Theme();
		if(ImGui::InvisibleButton("##targets", ImVec2(Width, S(30.0f))))
		{
			ImGui::OpenPopup("##choose_targets");
			PlayUiSound(SOUND_CLICK);
		}
		if(ImGui::IsItemVisible())
		{
			const bool Active = ImGui::IsItemHovered() || ImGui::IsPopupOpen("##choose_targets");
			const float Hover = Animate(ImGui::GetID("##target_hover"), Active ? 1.0f : 0.0f, 18.0f);
			ImDrawList *pDraw = ImGui::GetWindowDrawList();
			pDraw->AddRectFilled(Pos, ImGui::GetItemRectMax(), Col(t.m_Text, 0.045f + Hover * 0.03f), S(7.0f));
			ImFont *pFont = Fonts().m_pLabel ? Fonts().m_pLabel : ImGui::GetFont();
			ImGui::PushFont(pFont);
			const float Size = pFont->FontSize;
			const float Y = std::round(Pos.y + S(15.0f) - TextMiddle(pFont, Size));
			const char *pTitle = Tr("Show for");
			const float TitleWidth = pFont->CalcTextSizeA(Size, FLT_MAX, 0.0f, pTitle).x;
			const float ValueWidth = pFont->CalcTextSizeA(Size, FLT_MAX, 0.0f, Summary.c_str()).x;
			const float Left = Pos.x + S(10.0f), Right = Pos.x + Width - S(10.0f);
			const float Split = std::min(Left + TitleWidth + S(10.0f), Pos.x + Width * 0.55f);
			ImGui::RenderTextEllipsis(pDraw, ImVec2(Left, Y), ImVec2(Split - S(6.0f), Pos.y + S(30.0f)), Split - S(6.0f), Split - S(6.0f), pTitle, nullptr, nullptr);
			const float X = std::max(Split, Right - ValueWidth);
			ImGui::PushStyleColor(ImGuiCol_Text, t.m_Accent);
			ImGui::RenderTextEllipsis(pDraw, ImVec2(X, Y), ImVec2(Right, Pos.y + S(30.0f)), Right, Right, Summary.c_str(), nullptr, nullptr);
			ImGui::PopStyleColor();
			ImGui::PopFont();
			if(X + ValueWidth > Right + 0.5f && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort))
				ImGui::SetTooltip("%s", Summary.c_str());
		}
		bool Changed = false;
		// Anchor the list to the value, independent of the click position.
		const float Pad = std::ceil(S(5.0f));
		const float Gap = std::ceil(S(2.0f));
		const float Row = std::ceil(S(30.0f));
		const ImVec2 Screen = ImGui::GetIO().DisplaySize;
		const float PopupW = std::min(S(164.0f), std::max(S(110.0f), Screen.x - 2 * Pad));
		const float PopupH = 2 * Pad + 3 * Row + 2 * Gap;
		const float Below = Pos.y + S(30.0f) + Pad;
		const float Top = Below + PopupH <= Screen.y - Pad ? Below : Pos.y - Pad - PopupH;
		const float Left = std::clamp(Pos.x + Width - PopupW, Pad, std::max(Pad, Screen.x - PopupW - Pad));
		ImGui::SetNextWindowPos(ImVec2(Left, std::max(Pad, Top)));
		ImGui::SetNextWindowSize(ImVec2(PopupW, PopupH));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(Pad, Pad));
		ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, Gap));
		ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, S(10.0f));
		if(BeginMenuPopup("##choose_targets"))
		{
			ImDrawList *pDraw = ImGui::GetWindowDrawList();
			ImFont *pFont = Fonts().m_pLabel ? Fonts().m_pLabel : ImGui::GetFont();
			ImFont *pIcon = Fonts().m_pSmall ? Fonts().m_pSmall : pFont;
			for(int i = 0; i < 3; ++i)
			{
				ImGui::PushID(i);
				if(ImGui::InvisibleButton("##target", ImVec2(ImGui::GetContentRegionAvail().x, Row), ImGuiButtonFlags_EnableNav))
				{
					*apValues[i] ^= 1;
					Changed = true;
					PlayUiSound(*apValues[i] ? SOUND_TOGGLE_ON : SOUND_TOGGLE_OFF);
				}
				const ImRect Rect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
				const bool Selected = *apValues[i] != 0;
				const float Hover = Animate(ImGui::GetID("##hover"), ImGui::IsItemHovered() ? 1.0f : 0.0f, 20.0f);
				pDraw->AddRectFilled(Rect.Min, Rect.Max, Col(t.m_Accent, (Selected ? 0.075f : 0.0f) + Hover * 0.07f), S(6.0f));
				const float Y = std::round(Rect.GetCenter().y - TextMiddle(pFont, pFont->FontSize));
				pDraw->AddText(pFont, pFont->FontSize, ImVec2(Rect.Min.x + S(10.0f), Y), Col(Selected ? t.m_Text : Mix(t.m_TextSecondary, t.m_Text, Hover)), apLabels[i]);
				if(Selected)
					DrawIcon(pDraw, pIcon, pIcon->FontSize, ImVec2(Rect.Max.x - S(16.0f), Rect.GetCenter().y), Col(t.m_Accent), XC_ICON_CHECK);
				ImGui::PopID();
			}
			EndMenuPopup();
		}
		ImGui::PopStyleVar(3);
		ImGui::PopID();
		return Changed;
	}

	bool FlagChips(const char *pId, int *pMask, const char *const *ppLabels, int Num)
	{
		int aOn[8] = {};
		int *apValues[8];
		Num = std::min(Num, 8);
		for(int i = 0; i < Num; i++)
		{
			aOn[i] = (*pMask >> i) & 1;
			apValues[i] = &aOn[i];
		}
		if(!ToggleChipRow(pId, ppLabels, apValues, Num))
			return false;
		int Mask = 0;
		for(int i = 0; i < Num; i++)
			Mask |= aOn[i] << i;
		*pMask = Mask;
		return true;
	}
	bool ChoiceChips(const char *pId, int *pCurrent, const char *const *ppItems, int NumItems, const bool *pMarked)
	{
		ImGuiWindow *pWindow = ImGui::GetCurrentWindow();
		if(pWindow->SkipItems)
			return false;
		ImGui::PushID(pId);
		const STheme &t = Theme();
		ImFont *pFont = Fonts().m_pLabel ? Fonts().m_pLabel : ImGui::GetFont();
		const float Gap = S(6.0f);
		const float Height = S(28.0f);
		const float PadX = S(12.0f);
		const float Avail = AvailWidth();
		const ImVec2 Start = ImGui::GetCursorScreenPos();
		float x = 0.0f, y = 0.0f;
		bool Changed = false;
		for(int i = 0; i < NumItems; i++)
		{
			const ImVec2 TextSize = pFont->CalcTextSizeA(pFont->FontSize, FLT_MAX, 0.0f, ppItems[i]);
			const float Width = std::min(TextSize.x + PadX * 2.0f, Avail);
			// the chips flow like words and wrap to the next line
			if(x > 0.0f && x + Width > Avail)
			{
				x = 0.0f;
				y += Height + Gap;
			}
			const ImRect Rect(ImVec2(Start.x + x, Start.y + y), ImVec2(Start.x + x + Width, Start.y + y + Height));
			x += Width + Gap;
			const ImGuiID Id = pWindow->GetID(i + 1);
			if(!ImGui::ItemAdd(Rect, Id))
				continue;
			bool Hovered, Held;
			if(ImGui::ButtonBehavior(Rect, Id, &Hovered, &Held) && *pCurrent != i)
			{
				*pCurrent = i;
				PlayUiSound(SOUND_CLICK);
				Changed = true;
			}
			const float On = Animate(Id, *pCurrent == i ? 1.0f : 0.0f, 16.0f);
			const float Hover = Animate(Id + 1000, Hovered ? 1.0f : 0.0f, 18.0f);
			ImDrawList *pDraw = pWindow->DrawList;
			pDraw->AddRectFilled(Rect.Min, Rect.Max, Col(Mix(t.m_Track, ImVec4(t.m_Accent.x, t.m_Accent.y, t.m_Accent.z, 0.22f), On), 1.0f + Hover * 0.3f), Height * 0.5f);
			pDraw->AddRect(Rect.Min, Rect.Max, Col(t.m_Accent, On * 0.8f), Height * 0.5f, 0, 1.0f);
			pDraw->AddText(pFont, pFont->FontSize, ImVec2(Rect.GetCenter().x - TextSize.x * 0.5f, Rect.GetCenter().y - TextSize.y * 0.5f), Col(Mix(t.m_TextMuted, t.m_Text, std::max(On, Hover))), ppItems[i]);
			if(pMarked && pMarked[i])
				pDraw->AddCircleFilled(ImVec2(Rect.Max.x - S(7.0f), Rect.Min.y + S(7.0f)), S(2.5f), Col(t.m_Accent));
		}
		ImGui::ItemSize(ImRect(Start, ImVec2(Start.x + Avail, Start.y + y + Height)));
		ImGui::PopID();
		return Changed;
	}
} // namespace XcUi
