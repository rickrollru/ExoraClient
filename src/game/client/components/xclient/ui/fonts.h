#ifndef GAME_CLIENT_COMPONENTS_XCLIENT_UI_FONTS_H
#define GAME_CLIENT_COMPONENTS_XCLIENT_UI_FONTS_H

struct ImFont;

namespace XcUi
{
	struct SFonts
	{
		ImFont *m_pChatName = nullptr; // HUD nickname at the chosen chat size
		ImFont *m_pBody = nullptr; // regular, main text
		ImFont *m_pLabel = nullptr; // semi bold, parameter names and buttons
		ImFont *m_pTitle = nullptr; // bold, card titles
		ImFont *m_pHeader = nullptr; // bold, page headers
		ImFont *m_pSmall = nullptr; // regular, descriptions and hints
		ImFont *m_pIcons = nullptr; // big icons for the top bar
		ImFont *m_pClock = nullptr; // thin big digits of the start screen clock (digits and colon only)
		ImFont *m_pDisplay = nullptr; // the wide face, big: the map name of the in-game menu
	};
}

#endif
