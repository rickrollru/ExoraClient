#include "imgui_backend.h"

#include <base/log.h>
#include <base/str.h>

#include <engine/external/imgui/imgui.h>
#include <engine/external/imgui/misc/freetype/imgui_freetype.h>
#include <engine/image.h>
#include <engine/keys.h>
#include <engine/storage.h>

#include <cmath>
#include <string>
#include <tuple>

static const char *const s_apFontFamilies[] = {"Manrope", "Onest", "Unbounded"};
static const char *const ICON_FONT = "fonts/Font_Awesome_6_Free-Solid-900.otf";
// for what the text fonts do not have: symbols (stars, arrows, shapes) and emoji, from the fonts DDNet ships; without
// them votes and chat lines showed "?" (KoG votes, "INS, *****" in the map info)
static const char *const SYMBOL_FONT = "fonts/DejaVuSans.ttf";
static const char *const EMOJI_FONT = "fonts/NotoEmoji-Regular.ttf";

static ImGuiKey TranslateKey(int Key)
{
	switch(Key)
	{
	case KEY_TAB: return ImGuiKey_Tab;
	case KEY_LEFT: return ImGuiKey_LeftArrow;
	case KEY_RIGHT: return ImGuiKey_RightArrow;
	case KEY_UP: return ImGuiKey_UpArrow;
	case KEY_DOWN: return ImGuiKey_DownArrow;
	case KEY_PAGEUP: return ImGuiKey_PageUp;
	case KEY_PAGEDOWN: return ImGuiKey_PageDown;
	case KEY_HOME: return ImGuiKey_Home;
	case KEY_END: return ImGuiKey_End;
	case KEY_INSERT: return ImGuiKey_Insert;
	case KEY_DELETE: return ImGuiKey_Delete;
	case KEY_BACKSPACE: return ImGuiKey_Backspace;
	case KEY_SPACE: return ImGuiKey_Space;
	case KEY_RETURN: return ImGuiKey_Enter;
	case KEY_KP_ENTER: return ImGuiKey_KeypadEnter;
	case KEY_ESCAPE: return ImGuiKey_Escape;
	case KEY_A: return ImGuiKey_A;
	case KEY_C: return ImGuiKey_C;
	case KEY_F: return ImGuiKey_F;
	case KEY_V: return ImGuiKey_V;
	case KEY_X: return ImGuiKey_X;
	case KEY_Y: return ImGuiKey_Y;
	case KEY_Z: return ImGuiKey_Z;
	case KEY_LCTRL: return ImGuiKey_LeftCtrl;
	case KEY_RCTRL: return ImGuiKey_RightCtrl;
	case KEY_LSHIFT: return ImGuiKey_LeftShift;
	case KEY_RSHIFT: return ImGuiKey_RightShift;
	case KEY_LALT: return ImGuiKey_LeftAlt;
	case KEY_RALT: return ImGuiKey_RightAlt;
	case KEY_LGUI: return ImGuiKey_LeftSuper;
	case KEY_RGUI: return ImGuiKey_RightSuper;
	default: return ImGuiKey_None;
	}
}

static const char *GetClipboard(ImGuiContext *pContext)
{
	(void)pContext;
	// ImGui only reads the text right away, a static copy is enough
	static std::string s_Clipboard;
	IInput *pInput = (IInput *)ImGui::GetIO().BackendRendererUserData;
	s_Clipboard = pInput->GetClipboardText();
	return s_Clipboard.c_str();
}

static void SetClipboard(ImGuiContext *pContext, const char *pText)
{
	(void)pContext;
	IInput *pInput = (IInput *)ImGui::GetIO().BackendRendererUserData;
	pInput->SetClipboardText(pText);
}

bool CImGuiBackend::Init(IGraphics *pGraphics, IInput *pInput, IStorage *pStorage)
{
	m_pGraphics = pGraphics;
	m_pInput = pInput;
	m_pStorage = pStorage;

	IMGUI_CHECKVERSION();
	m_pContext = ImGui::CreateContext();
	ImGui::SetCurrentContext(m_pContext);
	ImGuiIO &Io = ImGui::GetIO();
	Io.IniFilename = nullptr;
	Io.LogFilename = nullptr;
	Io.BackendPlatformName = "ddnet_xclient";
	Io.BackendRendererName = "ddnet_igraphics";
	Io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset;
	Io.BackendPlatformUserData = this;
	Io.BackendRendererUserData = pInput;
	Io.ConfigInputTrickleEventQueue = true;
	Io.ConfigWindowsMoveFromTitleBarOnly = true;

	ImGuiPlatformIO &PlatformIo = ImGui::GetPlatformIO();
	PlatformIo.Platform_GetClipboardTextFn = GetClipboard;
	PlatformIo.Platform_SetClipboardTextFn = SetClipboard;
	return true;
}

void CImGuiBackend::MakeCurrent()
{
	if(m_pContext)
		ImGui::SetCurrentContext(m_pContext);
}

void CImGuiBackend::Shutdown()
{
	if(!m_pContext)
		return;
	if(m_FontTexture.IsValid())
		m_pGraphics->UnloadTexture(&m_FontTexture);
	if(m_TextInput)
		m_pInput->StopTextInput();
	ImGui::SetCurrentContext(m_pContext);
	ImGuiIO &Io = ImGui::GetIO();
	Io.BackendPlatformUserData = nullptr;
	Io.BackendRendererUserData = nullptr;
	Io.BackendPlatformName = nullptr;
	Io.BackendRendererName = nullptr;
	Io.Fonts->Clear();
	ImGui::DestroyContext(m_pContext);
	m_pContext = nullptr;
}

const unsigned char *CImGuiBackend::ReadFont(const char *pPath, int *pSize)
{
	void *pData = nullptr;
	unsigned Size = 0;
	if(!m_pStorage->ReadFile(pPath, IStorage::TYPE_ALL, &pData, &Size))
	{
		log_error("xclient/ui", "failed to load font '%s'", pPath);
		return nullptr;
	}
	std::vector<unsigned char> &Buffer = m_vFontData.emplace_back((unsigned char *)pData, (unsigned char *)pData + Size);
	free(pData);
	*pSize = (int)Size;
	return Buffer.data();
}

void CImGuiBackend::LoadFonts(int Family, float Scale, EFontSet Set, int ChatPixels)
{
	Family = std::clamp(Family, 0, (int)std::size(s_apFontFamilies) - 1);
	if(Family == m_FontFamily && Scale == m_FontScale && Set == m_FontSet && ChatPixels == m_ChatPixels)
		return;
	m_FontFamily = Family;
	m_FontScale = Scale;
	m_FontSet = Set;
	m_ChatPixels = ChatPixels;
	const bool Hud = Set == EFontSet::HUD;

	ImGui::SetCurrentContext(m_pContext);
	ImFontAtlas *pAtlas = ImGui::GetIO().Fonts;
	pAtlas->Clear();
	m_vFontData.clear();
	m_vFontData.reserve(8);

	char aPath[128];
	int RegularSize, SemiBoldSize, BoldSize, IconSize;
	str_format(aPath, sizeof(aPath), "xclient/fonts/%s-Regular.ttf", s_apFontFamilies[Family]);
	const unsigned char *pRegular = ReadFont(aPath, &RegularSize);
	str_format(aPath, sizeof(aPath), "xclient/fonts/%s-SemiBold.ttf", s_apFontFamilies[Family]);
	const unsigned char *pSemiBold = ReadFont(aPath, &SemiBoldSize);
	str_format(aPath, sizeof(aPath), "xclient/fonts/%s-Bold.ttf", s_apFontFamilies[Family]);
	const unsigned char *pBold = ReadFont(aPath, &BoldSize);
	const unsigned char *pIcons = ReadFont(ICON_FONT, &IconSize);
	int SymbolSize, EmojiSize;
	const unsigned char *pSymbols = ReadFont(SYMBOL_FONT, &SymbolSize);
	const unsigned char *pEmoji = ReadFont(EMOJI_FONT, &EmojiSize);
	// Latin and Greek letters with marks, letter-like symbols, arrows, maths, technical, enclosed letters, boxes,
	// shapes, misc symbols and dingbats (the stars), more arrows
	static const ImWchar s_aSymbolRanges[] = {0x0100, 0x024f, 0x0370, 0x03ff, 0x20a0, 0x20cf, 0x2100, 0x23ff, 0x2460, 0x27bf, 0x2b00, 0x2bff, 0};
	static const ImWchar s_aEmojiRanges[] = {0x1f300, 0x1f6ff, 0x1f900, 0x1f9ff, 0};

	static const ImWchar s_aIconRanges[] = {0xe000, 0xf8ff, 0};
	// Latin, Cyrillic and the general punctuation (dashes, quotes, ellipsis)
	static const ImWchar s_aTextRanges[] = {0x0020, 0x00ff, 0x0400, 0x052f, 0x2000, 0x206f, 0x2116, 0x2116, 0};
	const ImWchar *pTextRanges = s_aTextRanges;

	const auto AddFont = [&](const unsigned char *pData, int Size, float Pixels, bool IncludeIcons = true) -> ImFont * {
		if(!pData)
			return pAtlas->AddFontDefault();
		// ImGui truncates fractional sizes. Match layout rounding before FreeType hints the glyphs.
		const float Height = std::max(1.0f, std::round(Pixels * Scale));
		ImFontConfig Config;
		Config.PixelSnapH = true;
		Config.RasterizerMultiply = Height <= 14.0f ? 1.16f : (Height < 18.0f ? 1.10f : 1.0f);
		Config.FontDataOwnedByAtlas = false;
		// FreeType with light hinting: the letters sit on the pixel grid, sharp like the rest of the system
		Config.FontBuilderFlags = ImGuiFreeTypeBuilderFlags_LightHinting;
		Config.OversampleH = 1;
		Config.OversampleV = 1;
		ImFont *pFont = pAtlas->AddFontFromMemoryTTF((void *)pData, Size, Height, &Config, pTextRanges);
		if(pIcons && IncludeIcons)
		{
			// icons inside the same font, so text and icons mix in one string
			ImFontConfig IconConfig;
			IconConfig.FontDataOwnedByAtlas = false;
			IconConfig.MergeMode = true;
			IconConfig.PixelSnapH = true;
			IconConfig.FontBuilderFlags = ImGuiFreeTypeBuilderFlags_LightHinting;
			IconConfig.GlyphMinAdvanceX = Height;
			IconConfig.GlyphOffset = ImVec2(0.0f, 0.5f * Scale);
			pAtlas->AddFontFromMemoryTTF((void *)pIcons, IconSize, std::round(Height * 0.9f), &IconConfig, s_aIconRanges);
		}
		// the fallbacks: only the characters the font before has not got are taken from them
		for(const auto &[pFallback, FallbackSize, pRanges] : {std::tuple{pSymbols, SymbolSize, (const ImWchar *)s_aSymbolRanges}, std::tuple{pEmoji, EmojiSize, (const ImWchar *)s_aEmojiRanges}})
		{
			if(!pFallback)
				continue;
			ImFontConfig FallbackConfig;
			FallbackConfig.FontDataOwnedByAtlas = false;
			FallbackConfig.MergeMode = true;
			FallbackConfig.PixelSnapH = true;
			FallbackConfig.FontBuilderFlags = ImGuiFreeTypeBuilderFlags_LightHinting;
			FallbackConfig.OversampleH = 1;
			FallbackConfig.OversampleV = 1;
			pAtlas->AddFontFromMemoryTTF((void *)pFallback, FallbackSize, Height, &FallbackConfig, pRanges);
		}
		return pFont;
	};

	// first font is the default one
	// Only chat uses the regular body in the HUD. Share the label at matching sizes.
	const float BodySize = Hud && ChatPixels > 0 ? ChatPixels / Scale : (Hud ? 14.5f : 15.0f);
	m_Fonts.m_pBody = AddFont(pRegular, RegularSize, BodySize, !Hud);
	m_Fonts.m_pLabel = AddFont(pSemiBold, SemiBoldSize, Hud ? 14.5f : 14.0f);
	m_Fonts.m_pChatName = Hud && ChatPixels > 0 && ChatPixels != std::round(14.5f * Scale) ?
		AddFont(pSemiBold, SemiBoldSize, BodySize, false) : m_Fonts.m_pLabel;
	m_Fonts.m_pTitle = AddFont(pBold, BoldSize, 16.0f);
	m_Fonts.m_pHeader = AddFont(pBold, BoldSize, 24.0f);
	m_Fonts.m_pSmall = AddFont(pRegular, RegularSize, Hud ? 12.0f : 13.0f);
	// Editor icons are embedded in the text fonts.
	if(Set == EFontSet::EDITOR)
	{
		m_Fonts.m_pIcons = m_Fonts.m_pLabel;
		m_Fonts.m_pClock = m_Fonts.m_pHeader;
		m_Fonts.m_pDisplay = m_Fonts.m_pHeader;
	}
	else
	{
		m_Fonts.m_pIcons = AddFont(pSemiBold, SemiBoldSize, 18.0f);
		m_Fonts.m_pDisplay = nullptr;
		int ClockSize;
		const unsigned char *pClock = ReadFont("xclient/fonts/Unbounded-Regular.ttf", &ClockSize);
		static const ImWchar s_aClockRanges[] = {0x0020, 0x0020, 0x0030, 0x003a, 0x0041, 0x0041, 0x004d, 0x004d, 0x0050, 0x0050, 0};
		if(pClock)
		{
			ImFontConfig Config;
			Config.FontDataOwnedByAtlas = false;
			Config.FontBuilderFlags = ImGuiFreeTypeBuilderFlags_LightHinting;
			m_Fonts.m_pClock = pAtlas->AddFontFromMemoryTTF((void *)pClock, ClockSize, std::round(132.0f * Scale), &Config, s_aClockRanges);
			// the same face for big words (Latin and Cyrillic), other characters from the symbols font
			const float DisplayHeight = std::round((Hud ? 24.0f : 56.0f) * Scale);
			m_Fonts.m_pDisplay = pAtlas->AddFontFromMemoryTTF((void *)pClock, ClockSize, DisplayHeight, &Config, pTextRanges);
			if(pSymbols)
			{
				ImFontConfig FallbackConfig;
				FallbackConfig.FontDataOwnedByAtlas = false;
				FallbackConfig.MergeMode = true;
				FallbackConfig.FontBuilderFlags = ImGuiFreeTypeBuilderFlags_LightHinting;
				pAtlas->AddFontFromMemoryTTF((void *)pSymbols, SymbolSize, DisplayHeight, &FallbackConfig, s_aSymbolRanges);
			}
		}
		else
			m_Fonts.m_pClock = m_Fonts.m_pHeader;
		if(!m_Fonts.m_pDisplay)
			m_Fonts.m_pDisplay = m_Fonts.m_pHeader;
	}
	pAtlas->Build();
	// the icons inside text: each one is moved so its drawing sits on the middle of the capitals and in the middle
	// of its own place, so icons next to words and icons in a column line up
	for(ImFont *pFont : pAtlas->Fonts)
	{
		const ImFontGlyph *pCap = pFont->FindGlyphNoFallback((ImWchar)'H');
		if(!pCap)
			continue;
		const float CapMiddle = (pCap->Y0 + pCap->Y1) * 0.5f;
		for(ImFontGlyph &Glyph : pFont->Glyphs)
		{
			if(Glyph.Codepoint < 0xe000 || Glyph.Codepoint > 0xf8ff || !Glyph.Visible)
				continue;
			const float ShiftY = std::round(CapMiddle - (Glyph.Y0 + Glyph.Y1) * 0.5f);
			Glyph.Y0 += ShiftY;
			Glyph.Y1 += ShiftY;
			const float Ink = Glyph.X1 - Glyph.X0;
			if(Ink < Glyph.AdvanceX)
			{
				const float ShiftX = std::round((Glyph.AdvanceX - Ink) * 0.5f - Glyph.X0);
				Glyph.X0 += ShiftX;
				Glyph.X1 += ShiftX;
			}
		}
	}

	unsigned char *pPixels;
	int Width, Height;
	pAtlas->GetTexDataAsRGBA32(&pPixels, &Width, &Height);
	if(m_FontTexture.IsValid())
		m_pGraphics->UnloadTexture(&m_FontTexture);
	CImageInfo Image;
	Image.m_Width = Width;
	Image.m_Height = Height;
	Image.m_Format = CImageInfo::FORMAT_RGBA;
	Image.m_pData = pPixels;
	m_FontTexture = m_pGraphics->LoadTextureRaw(Image, IGraphics::TEXLOAD_NO_MIPMAPS, "xclient_ui_font");
	Image.m_pData = nullptr; // owned by the atlas
	pAtlas->SetTexID((ImTextureID)(uintptr_t)TextureId(m_FontTexture));
}

void *CImGuiBackend::TextureId(IGraphics::CTextureHandle Texture)
{
	for(size_t i = 0; i < m_vTextures.size(); i++)
	{
		if(m_vTextures[i].Id() == Texture.Id())
			return (void *)(uintptr_t)(i + 1);
	}
	m_vTextures.push_back(Texture);
	return (void *)(uintptr_t)m_vTextures.size();
}

bool CImGuiBackend::OnInput(const IInput::CEvent &Event)
{
	if(!m_pContext)
		return false;
	ImGui::SetCurrentContext(m_pContext);
	ImGuiIO &Io = ImGui::GetIO();

	if(Event.m_Flags & IInput::FLAG_TEXT)
	{
		Io.AddInputCharactersUTF8(Event.m_aText);
		return true;
	}

	const bool Down = (Event.m_Flags & IInput::FLAG_PRESS) != 0;
	const bool Up = (Event.m_Flags & IInput::FLAG_RELEASE) != 0;
	if(!Down && !Up)
		return false;

	if(Event.m_Key >= KEY_MOUSE_1 && Event.m_Key <= KEY_MOUSE_3)
	{
		Io.AddMouseButtonEvent(Event.m_Key - KEY_MOUSE_1, Down);
		return true;
	}
	if(Down && (Event.m_Key == KEY_MOUSE_WHEEL_UP || Event.m_Key == KEY_MOUSE_WHEEL_DOWN))
	{
		Io.AddMouseWheelEvent(0.0f, Event.m_Key == KEY_MOUSE_WHEEL_UP ? 1.0f : -1.0f);
		return true;
	}

	const ImGuiKey Key = TranslateKey(Event.m_Key);
	if(Key != ImGuiKey_None)
	{
		Io.AddKeyEvent(Key, Down);
		Io.AddKeyEvent(ImGuiMod_Ctrl, m_pInput->ModifierIsPressed());
		Io.AddKeyEvent(ImGuiMod_Shift, m_pInput->ShiftIsPressed());
		Io.AddKeyEvent(ImGuiMod_Alt, m_pInput->AltIsPressed());
	}
	return true;
}

void CImGuiBackend::OnMouseMove(vec2 MousePos)
{
	if(!m_pContext)
		return;
	ImGui::SetCurrentContext(m_pContext);
	const float ScaleX = m_pGraphics->ScreenWidth() / std::max((float)m_pGraphics->WindowWidth(), 1.0f);
	const float ScaleY = m_pGraphics->ScreenHeight() / std::max((float)m_pGraphics->WindowHeight(), 1.0f);
	ImGui::GetIO().AddMousePosEvent(MousePos.x * ScaleX, MousePos.y * ScaleY);
}

void CImGuiBackend::NewFrame(float Dt, vec2 MousePos)
{
	ImGui::SetCurrentContext(m_pContext);
	ImGuiIO &Io = ImGui::GetIO();
	// render in drawable pixels, the mouse comes in window coordinates
	const float Width = (float)m_pGraphics->ScreenWidth();
	const float Height = (float)m_pGraphics->ScreenHeight();
	Io.DisplaySize = ImVec2(Width, Height);
	Io.DisplayFramebufferScale = ImVec2(1.0f, 1.0f);
	Io.DeltaTime = std::max(Dt, 1.0f / 1000.0f);
	const float ScaleX = Width / std::max((float)m_pGraphics->WindowWidth(), 1.0f);
	const float ScaleY = Height / std::max((float)m_pGraphics->WindowHeight(), 1.0f);
	Io.AddMousePosEvent(MousePos.x * ScaleX, MousePos.y * ScaleY);

	// a key released while the events went elsewhere (the editor closed on Esc, alt-tab)
	// would stay held here and repeat forever: release what the engine sees released
	bool aEngineDown[ImGuiKey_NamedKey_COUNT] = {};
	for(int Key = 0; Key < KEY_LAST; Key++)
	{
		const ImGuiKey ImKey = TranslateKey(Key);
		if(ImKey != ImGuiKey_None && m_pInput->KeyIsPressed(Key))
			aEngineDown[ImKey - ImGuiKey_NamedKey_BEGIN] = true;
	}
	for(int ImKey = ImGuiKey_NamedKey_BEGIN; ImKey < ImGuiKey_GamepadStart; ImKey++) // the keyboard only
	{
		if(ImGui::IsKeyDown((ImGuiKey)ImKey) && !aEngineDown[ImKey - ImGuiKey_NamedKey_BEGIN])
			Io.AddKeyEvent((ImGuiKey)ImKey, false);
	}
	for(int Button = 0; Button < 3; Button++)
	{
		if(ImGui::IsMouseDown(Button) && !m_pInput->KeyIsPressed(KEY_MOUSE_1 + Button))
			Io.AddMouseButtonEvent(Button, false);
	}

	ImGui::NewFrame();
}

void CImGuiBackend::Render()
{
	ImGui::SetCurrentContext(m_pContext);
	ImGui::Render();
	RenderDrawData(ImGui::GetDrawData());

	// text fields need the system text input (also shows the on screen keyboard on phones)
	const bool WantText = ImGui::GetIO().WantTextInput;
	if(WantText != m_TextInput)
	{
		m_TextInput = WantText;
		if(WantText)
			m_pInput->StartTextInput();
		else
			m_pInput->StopTextInput();
	}
}

void CImGuiBackend::RenderDrawList(ImDrawList *pList, float DisplayWidth, float DisplayHeight)
{
	ImDrawData Data;
	Data.Valid = true;
	Data.CmdLists.push_back(pList);
	Data.CmdListsCount = 1;
	Data.TotalVtxCount = pList->VtxBuffer.Size;
	Data.TotalIdxCount = pList->IdxBuffer.Size;
	Data.DisplayPos = ImVec2(0.0f, 0.0f);
	Data.DisplaySize = ImVec2(DisplayWidth, DisplayHeight);
	Data.FramebufferScale = ImVec2(1.0f, 1.0f);
	RenderDrawData(&Data);
}

void CImGuiBackend::RenderDrawData(ImDrawData *pDrawData)
{
	if(!pDrawData || pDrawData->TotalVtxCount == 0)
		return;
	IGraphics *pGraphics = m_pGraphics;
	const CScreenRect SavedScreen = pGraphics->GetScreen();
	pGraphics->MapScreen(CScreenRect(0.0f, 0.0f, pDrawData->DisplaySize.x, pDrawData->DisplaySize.y));
	pGraphics->WrapClamp();

	for(const ImDrawList *pList : pDrawData->CmdLists)
	{
		const ImDrawVert *pVertices = pList->VtxBuffer.Data;
		const ImDrawIdx *pIndices = pList->IdxBuffer.Data;
		for(const ImDrawCmd &Cmd : pList->CmdBuffer)
		{
			const ImVec4 Clip = Cmd.ClipRect;
			if(Clip.z <= Clip.x || Clip.w <= Clip.y)
				continue;
			pGraphics->ClipEnable((int)Clip.x, (int)Clip.y, (int)(Clip.z - Clip.x + 0.5f), (int)(Clip.w - Clip.y + 0.5f));
			if(Cmd.UserCallback)
			{
				if(Cmd.UserCallback != ImDrawCallback_ResetRenderState)
					Cmd.UserCallback(pList, &Cmd);
				continue;
			}

			const size_t TextureIndex = (size_t)Cmd.GetTexID();
			if(TextureIndex >= 1 && TextureIndex <= m_vTextures.size())
			{
				// a picture (cover, preview, skin) can be unloaded after it was put into this frame: skip it
				if(!pGraphics->XcTextureAlive(m_vTextures[TextureIndex - 1]))
					continue;
				pGraphics->TextureSet(m_vTextures[TextureIndex - 1]);
			}
			else
				pGraphics->TextureClear();

			pGraphics->TrianglesBegin();
			// ImDrawVert has the same layout, the whole command goes in one call
			static_assert(sizeof(ImDrawVert) == sizeof(IGraphics::SXcTriVertex) && sizeof(ImDrawIdx) == sizeof(unsigned short));
			pGraphics->XcDrawTriangles(reinterpret_cast<const IGraphics::SXcTriVertex *>(pVertices + Cmd.VtxOffset), pIndices + Cmd.IdxOffset, (int)Cmd.ElemCount);
			pGraphics->TrianglesEnd();
		}
	}

	pGraphics->ClipDisable();
	pGraphics->WrapNormal();
	pGraphics->MapScreen(SavedScreen);
}
