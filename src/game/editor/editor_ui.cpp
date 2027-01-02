#include <base/color.h>
#include <base/math.h>
#include <engine/shared/config.h> // XClient
#include <game/client/components/xclient/ui/lang.h>

#include <game/client/components/xclient/editor/editor_style.h> // XClient
#include <game/client/ui.h>
#include <game/editor/editor.h>
#include <game/editor/editor_ui.h>

void CEditor::UpdateTooltip(const void *pId, const CUIRect *pRect, const char *pToolTip)
{
	if(Ui()->MouseInside(pRect) && !pToolTip)
		str_copy(m_aTooltip, "");
	else if(Ui()->HotItem() == pId && pToolTip)
		str_copy(m_aTooltip, pToolTip);
}

ColorRGBA CEditor::GetButtonColor(const void *pId, int Checked)
{
	if(XcEditorStyle::Enabled()) // XClient
		return XcEditorStyle::ButtonColor(Checked, Ui()->HotItem() == pId);
	if(Checked < 0)
		return ColorRGBA(0, 0, 0, 0.5f);

	switch(Checked)
	{
	case EditorButtonChecked::DANGEROUS_ACTION:
		return ColorRGBA(1.0f, 0.0f, 0.0f, Ui()->HotItem() == pId ? 0.75f : 0.5f);
	case EditorButtonChecked::POSITIVE_ACTION:
		return ColorRGBA(0.0f, 1.0f, 0.0f, Ui()->HotItem() == pId ? 0.75f : 0.5f);
	case 8: // invisible
		return ColorRGBA(0, 0, 0, 0);
	case 7: // selected + game layers
		if(Ui()->HotItem() == pId)
			return ColorRGBA(1, 0, 0, 0.4f);
		return ColorRGBA(1, 0, 0, 0.2f);

	case 6: // game layers
		if(Ui()->HotItem() == pId)
			return ColorRGBA(1, 1, 1, 0.4f);
		return ColorRGBA(1, 1, 1, 0.2f);

	case 5: // selected + image/sound should be embedded
		if(Ui()->HotItem() == pId)
			return ColorRGBA(1, 0, 0, 0.75f);
		return ColorRGBA(1, 0, 0, 0.5f);

	case 4: // image/sound should be embedded
		if(Ui()->HotItem() == pId)
			return ColorRGBA(1, 0, 0, 1.0f);
		return ColorRGBA(1, 0, 0, 0.875f);

	case 3: // selected + unused image/sound
		if(Ui()->HotItem() == pId)
			return ColorRGBA(1, 0, 1, 0.75f);
		return ColorRGBA(1, 0, 1, 0.5f);

	case 2: // unused image/sound
		if(Ui()->HotItem() == pId)
			return ColorRGBA(0, 0, 1, 0.75f);
		return ColorRGBA(0, 0, 1, 0.5f);

	case 1: // selected
		if(Ui()->HotItem() == pId)
			return ColorRGBA(1, 0, 0, 0.75f);
		return ColorRGBA(1, 0, 0, 0.5f);

	default: // regular
		if(Ui()->HotItem() == pId)
			return ColorRGBA(1, 1, 1, 0.75f);
		return ColorRGBA(1, 1, 1, 0.5f);
	}
}

int CEditor::DoButtonLogic(const void *pId, int Checked, const CUIRect *pRect, int Flags, const char *pToolTip)
{
	if(Ui()->MouseInside(pRect))
	{
		if(Flags & BUTTONFLAG_RIGHT)
			m_pUiGotContext = pId;
	}

	UpdateTooltip(pId, pRect, pToolTip);
	return Ui()->DoButtonLogic(pId, Checked, pRect, Flags);
}

// XClient: retain geometry and glyph buffers across frames. Slot identity
// may change when the layer list scrolls, so check style as well as text.
void CEditor::XcButtonVisual(const CUIRect &Box, const CUIRect &Label, const char *pText, ColorRGBA Color, int Corners, float Size, int Align, const SLabelProperties &Props, bool Icon)
{
	if(m_XcButtonSlot >= XC_BUTTON_SLOTS || !m_pXcButtons)
	{
		Box.Draw(Color, Corners, 3.0f);
		Ui()->DoLabel(&Label, pText, Size, Align, Props);
		return;
	}
	const int Slot = m_XcButtonSlot++ * 2;
	auto &Background = *m_pXcButtons->Rect(Slot);
	auto &Text = *m_pXcButtons->Rect(Slot + 1);
	if(Background.m_Corners != Corners)
	{
		Background.m_Width = -1;
		Background.m_Corners = Corners;
	}
	Background.Draw(&Box, Color, Corners, 3.0f);
	const int Style = (Icon ? 1 : 0) | (Props.m_EllipsisAtEnd ? 2 : 0);
	if(Text.m_Rounding != Size || Text.m_Corners != Style)
	{
		Text.m_Width = -1;
		Text.m_Rounding = Size;
		Text.m_Corners = Style;
	}
	Ui()->DoLabelStreamed(Text, &Label, pText, Size, Align, Props);
}

int CEditor::DoButton_Editor(const void *pId, const char *pText, int Checked, const CUIRect *pRect, int Flags, const char *pToolTip)
{
	// XClient: buttons of the property popups become buttons of the new properties panel
	if(m_XcCapture.m_Active)
	{
		m_XcCapture.m_vButtons.push_back({pId, pText, pToolTip ? pToolTip : "", Checked});
		if(m_XcCapture.m_pPendingButton == pId)
		{
			m_XcCapture.m_pPendingButton = nullptr;
			return 1;
		}
		return 0;
	}
	XcButtonVisual(*pRect, *pRect, pText, GetButtonColor(pId, Checked), IGraphics::CORNER_ALL, 10.0f, TEXTALIGN_MC, {});
	Checked %= 2;
	return DoButtonLogic(pId, Checked, pRect, Flags, pToolTip);
}

int CEditor::DoButton_Env(const void *pId, const char *pText, int Checked, const CUIRect *pRect, const char *pToolTip, ColorRGBA BaseColor, int Corners)
{
	float Bright = Checked ? 1.0f : 0.5f;
	float Alpha = Ui()->HotItem() == pId ? 1.0f : 0.75f;
	ColorRGBA Color = ColorRGBA(BaseColor.r * Bright, BaseColor.g * Bright, BaseColor.b * Bright, Alpha);

	pRect->Draw(Color, Corners, 3.0f);
	Ui()->DoLabel(pRect, pText, 10.0f, TEXTALIGN_MC);
	Checked %= 2;
	return DoButtonLogic(pId, Checked, pRect, BUTTONFLAG_LEFT, pToolTip);
}

int CEditor::DoButton_Ex(const void *pId, const char *pText, int Checked, const CUIRect *pRect, int Flags, const char *pToolTip, int Corners, float FontSize, int Align)
{
	CUIRect Rect;
	pRect->VMargin(((Align & TEXTALIGN_MASK_HORIZONTAL) == TEXTALIGN_CENTER) ? 1.0f : 5.0f, &Rect);

	SLabelProperties Props;
	Props.m_MaxWidth = Rect.w;
	Props.m_EllipsisAtEnd = true;
	XcButtonVisual(*pRect, Rect, pText, GetButtonColor(pId, Checked), Corners, FontSize, Align, Props);

	return DoButtonLogic(pId, Checked, pRect, Flags, pToolTip);
}

int CEditor::DoButton_FontIcon(const void *pId, const char *pText, int Checked, const CUIRect *pRect, int Flags, const char *pToolTip, int Corners, float FontSize)
{
	TextRender()->SetFontPreset(EFontPreset::ICON_FONT);
	TextRender()->SetRenderFlags(ETextRenderFlags::TEXT_RENDER_FLAG_ONLY_ADVANCE_WIDTH | ETextRenderFlags::TEXT_RENDER_FLAG_NO_X_BEARING | ETextRenderFlags::TEXT_RENDER_FLAG_NO_Y_BEARING);
	XcButtonVisual(*pRect, *pRect, pText, GetButtonColor(pId, Checked), Corners, FontSize, TEXTALIGN_MC, {}, true);
	TextRender()->SetRenderFlags(0);
	TextRender()->SetFontPreset(EFontPreset::DEFAULT_FONT);

	return DoButtonLogic(pId, Checked, pRect, Flags, pToolTip);
}

int CEditor::DoButton_MenuItem(const void *pId, const char *pText, int Checked, const CUIRect *pRect, int Flags, const char *pToolTip)
{
	if((Ui()->HotItem() == pId && Checked == 0) || Checked > 0)
		pRect->Draw(GetButtonColor(pId, Checked), IGraphics::CORNER_ALL, 3.0f);

	CUIRect Rect;
	pRect->VMargin(5.0f, &Rect);

	SLabelProperties Props;
	Props.m_MaxWidth = Rect.w;
	Props.m_EllipsisAtEnd = true;
	if(Checked < 0)
	{
		Props.SetColor(ColorRGBA(0.6f, 0.6f, 0.6f, 1.0f));
	}
	Ui()->DoLabel(&Rect, pText, 10.0f, TEXTALIGN_ML, Props);

	return DoButtonLogic(pId, Checked, pRect, Flags, pToolTip);
}

int CEditor::DoButton_DraggableEx(const void *pId, const char *pText, int Checked, const CUIRect *pRect, bool *pClicked, bool *pAbrupted, int Flags, const char *pToolTip, int Corners, float FontSize)
{
	CUIRect Rect;
	pRect->VMargin(pRect->w > 20.0f ? 5.0f : 0.0f, &Rect);

	SLabelProperties Props;
	Props.m_MaxWidth = Rect.w;
	Props.m_EllipsisAtEnd = true;
	XcButtonVisual(*pRect, Rect, pText, GetButtonColor(pId, Checked), Corners, FontSize, TEXTALIGN_MC, Props);

	if(Ui()->MouseInside(pRect))
	{
		if(Flags & BUTTONFLAG_RIGHT)
			m_pUiGotContext = pId;
	}

	UpdateTooltip(pId, pRect, pToolTip);
	return Ui()->DoDraggableButtonLogic(pId, Checked, pRect, pClicked, pAbrupted);
}

bool CEditor::DoEditBox(CLineInput *pLineInput, const CUIRect *pRect, float FontSize, int Corners, const char *pToolTip, const std::vector<STextColorSplit> &vColorSplits)
{
	UpdateTooltip(pLineInput, pRect, pToolTip);
	return Ui()->DoEditBox(pLineInput, pRect, FontSize, Corners, vColorSplits);
}

bool CEditor::DoClearableEditBox(CLineInput *pLineInput, const CUIRect *pRect, float FontSize, int Corners, const char *pToolTip, const std::vector<STextColorSplit> &vColorSplits)
{
	UpdateTooltip(pLineInput, pRect, pToolTip);
	return Ui()->DoClearableEditBox(pLineInput, pRect, FontSize, Corners, vColorSplits);
}

SEditResult<int> CEditor::UiDoValueSelector(const void *pId, CUIRect *pRect, const char *pLabel, int Current, int Min, int Max, int Step, float Scale, const char *pToolTip, bool IsDegree, bool IsHex, int Corners, const ColorRGBA *pColor, bool ShowValue)
{
	// logic
	static bool s_DidScroll = false;
	static float s_ScrollValue = 0.0f;
	static CLineInputNumber s_NumberInput;
	static int s_ButtonUsed = -1;
	static const void *s_pLastTextId = nullptr;

	const bool Inside = Ui()->MouseInside(pRect);
	const int Base = IsHex ? 16 : 10;

	if(Ui()->HotItem() == pId && s_ButtonUsed >= 0 && !Ui()->MouseButton(s_ButtonUsed))
	{
		Ui()->DisableMouseLock();
		if(Ui()->CheckActiveItem(pId))
		{
			Ui()->SetActiveItem(nullptr);
		}
		if(Inside && ((s_ButtonUsed == 0 && !s_DidScroll && Ui()->DoDoubleClickLogic(pId)) || s_ButtonUsed == 1))
		{
			s_pLastTextId = pId;
			s_NumberInput.SetInteger(Current, Base);
			s_NumberInput.SelectAll();
		}
		s_ButtonUsed = -1;
	}

	if(s_pLastTextId == pId)
	{
		str_copy(m_aTooltip, "Type your number. Press enter to confirm.");
		Ui()->SetActiveItem(&s_NumberInput);
		DoEditBox(&s_NumberInput, pRect, 10.0f, Corners);

		if(Ui()->ConsumeHotkey(CUi::HOTKEY_ENTER) || ((Ui()->MouseButtonClicked(1) || Ui()->MouseButtonClicked(0)) && !Inside))
		{
			Current = std::clamp(s_NumberInput.GetInteger(Base), Min, Max);
			Ui()->DisableMouseLock();
			Ui()->SetActiveItem(nullptr);
			s_pLastTextId = nullptr;
		}

		if(Ui()->ConsumeHotkey(CUi::HOTKEY_ESCAPE))
		{
			Ui()->DisableMouseLock();
			Ui()->SetActiveItem(nullptr);
			s_pLastTextId = nullptr;
		}
	}
	else
	{
		if(Ui()->CheckActiveItem(pId))
		{
			if(s_ButtonUsed == 0 && Ui()->MouseButton(0))
			{
				s_ScrollValue += Ui()->MouseDeltaX() * (Input()->ShiftIsPressed() ? 0.05f : 1.0f);

				if(absolute(s_ScrollValue) >= Scale)
				{
					int Count = (int)(s_ScrollValue / Scale);
					s_ScrollValue = std::fmod(s_ScrollValue, Scale);
					Current += Step * Count;
					Current = std::clamp(Current, Min, Max);
					s_DidScroll = true;

					// Constrain to discrete steps
					if(Count > 0)
						Current = Current / Step * Step;
					else
						Current = std::ceil(Current / (float)Step) * Step;
				}
			}

			if(pToolTip && s_pLastTextId != pId)
				str_copy(m_aTooltip, pToolTip);
		}
		else if(Ui()->HotItem() == pId)
		{
			if(Ui()->MouseButton(0))
			{
				s_ButtonUsed = 0;
				s_DidScroll = false;
				s_ScrollValue = 0.0f;
				Ui()->SetActiveItem(pId);
				Ui()->EnableMouseLock(pId);
			}
			else if(Ui()->MouseButton(1))
			{
				s_ButtonUsed = 1;
				Ui()->SetActiveItem(pId);
			}

			if(pToolTip && s_pLastTextId != pId)
				str_copy(m_aTooltip, pToolTip);
		}

		// render
		char aBuf[128];
		if(pLabel[0] != '\0')
		{
			if(ShowValue)
				str_format(aBuf, sizeof(aBuf), "%s %d", pLabel, Current);
			else
				str_copy(aBuf, pLabel);
		}
		else if(IsDegree)
			str_format(aBuf, sizeof(aBuf), "%d°", Current);
		else if(IsHex)
			str_format(aBuf, sizeof(aBuf), "#%06X", Current);
		else
			str_format(aBuf, sizeof(aBuf), "%d", Current);
		pRect->Draw(pColor ? *pColor : GetButtonColor(pId, 0), Corners, 3.0f);
		Ui()->DoLabel(pRect, aBuf, 10, TEXTALIGN_MC);
	}

	if(Inside && !Ui()->MouseButton(0) && !Ui()->MouseButton(1))
		Ui()->SetHotItem(pId);

	static const void *s_pEditing = nullptr;
	EEditState State = EEditState::NONE;
	if(s_pEditing == pId)
	{
		State = EEditState::EDITING;
	}
	if(((Ui()->CheckActiveItem(pId) && Ui()->CheckMouseLock() && s_DidScroll) || s_pLastTextId == pId) && s_pEditing != pId)
	{
		State = EEditState::START;
		s_pEditing = pId;
	}
	if(!Ui()->CheckMouseLock() && s_pLastTextId != pId && s_pEditing == pId)
	{
		State = EEditState::END;
		s_pEditing = nullptr;
	}

	return SEditResult<int>{State, Current};
}

// XClient: cache a repeating two-tone texture. Changing the workspace never edits a map.
void CEditor::XcRenderCanvas(CUIRect View)
{
	const float Size = XcEditorStyle::CheckerSize();
	const int A = g_Config.m_XcEditorCanvasA;
	const int B = g_Config.m_XcEditorCanvasB;
	if(A < 0 || B < 0)
	{
		RenderBackground(View, m_CheckerTexture, Size, XcEditorStyle::CheckerBrightness());
		return;
	}
	if(A == B)
	{
		View.Draw(ColorRGBA((unsigned)A), IGraphics::CORNER_NONE, 0.0f);
		return;
	}
	if(!m_XcCanvasTexture.IsValid() || m_aXcCanvasColors[0] != A || m_aXcCanvasColors[1] != B)
	{
		CImageInfo Image;
		Image.m_Width = Image.m_Height = 32;
		Image.m_Format = CImageInfo::FORMAT_RGBA;
		Image.Allocate();
		for(int y = 0; y < 32; ++y)
			for(int x = 0; x < 32; ++x)
			{
				const int Color = (x < 16) == (y < 16) ? A : B;
				unsigned char *pPixel = Image.m_pData + (y * 32 + x) * 4;
				pPixel[0] = (Color >> 16) & 255;
				pPixel[1] = (Color >> 8) & 255;
				pPixel[2] = Color & 255;
				pPixel[3] = 255;
			}
		if(m_XcCanvasTexture.IsValid())
			Graphics()->UnloadTexture(&m_XcCanvasTexture);
		m_XcCanvasTexture = Graphics()->LoadTextureRawMove(Image, 0);
		m_aXcCanvasColors[0] = A;
		m_aXcCanvasColors[1] = B;
	}
	RenderBackground(View, m_XcCanvasTexture, Size, 1.0f);
}

void CEditor::XcCanvasControls(CUIRect Row)
{
	using XcUi::Tr;
	int &A = g_Config.m_XcEditorCanvasA;
	int &B = g_Config.m_XcEditorCanvasB;
	const float Shade = XcEditorStyle::CheckerBrightness();
	const int DefaultA = round_to_int(153 * Shade) * 0x010101;
	const int DefaultB = round_to_int(187 * Shade) * 0x010101;
	CUIRect Button;
	Row.VSplitLeft(48.0f, &Button, &Row);
	Ui()->DoLabel(&Button, Tr("Canvas"), 10.0f, TEXTALIGN_MC);
	for(int i = 0; i < 2; ++i)
	{
		Row.VSplitLeft(20.0f, &Button, &Row);
		int &Color = i == 0 ? A : B;
		DoColorPickerButton(&Color, &Button, ColorRGBA((unsigned)(Color < 0 ? (i == 0 ? DefaultA : DefaultB) : Color)), [&](ColorRGBA Value) {
			if(A < 0)
				A = DefaultA;
			if(B < 0)
				B = DefaultB;
			Color = Value.Pack(false);
		});
		Row.VSplitLeft(3.0f, nullptr, &Row);
	}
	static int s_Reset;
	Row.VSplitLeft(60.0f, &Button, &Row);
	if(DoButton_Editor(&s_Reset, Tr("Reset"), 0, &Button, BUTTONFLAG_LEFT, Tr("Transparency grid")))
		A = B = -1;
}

void CEditor::RenderBackground(CUIRect View, IGraphics::CTextureHandle Texture, float Size, float Brightness) const
{
	// XClient: flat panels instead of the noise texture
	if(XcEditorStyle::Enabled() && Texture.Id() != m_CheckerTexture.Id() && (!m_XcCanvasTexture.IsValid() || Texture.Id() != m_XcCanvasTexture.Id()))
	{
		View.Draw(Brightness <= 0.0f ? XcEditorStyle::Window() : XcEditorStyle::Panel(), IGraphics::CORNER_NONE, 0.0f);
		return;
	}
	Graphics()->TextureSet(Texture);
	Graphics()->QuadsBegin();
	Graphics()->SetColor(Brightness, Brightness, Brightness, 1.0f);
	// XClient: the pattern sits on the screen, so it stays put when the panels hide (Tab) or resize
	Graphics()->QuadsSetSubset(View.x / Size, View.y / Size, (View.x + View.w) / Size, (View.y + View.h) / Size);
	IGraphics::CQuadItem QuadItem(View.x, View.y, View.w, View.h);
	Graphics()->QuadsDrawTL(&QuadItem, 1);
	Graphics()->QuadsEnd();
}
