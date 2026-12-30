#ifndef GAME_CLIENT_COMPONENTS_XCLIENT_HUD_XC_HUD_H
#define GAME_CLIENT_COMPONENTS_XCLIENT_HUD_XC_HUD_H

#include <engine/console.h>
#include <engine/external/imgui/imgui.h>

#include <game/client/component.h>
#include <game/client/components/xclient/ui/imgui_backend.h>

#include <array>
#include <string>
#include <vector>

// The XClient HUD: watermark, race timer, speed, weapon and in-game notifications, drawn with
// Dear ImGui in its own context. Every element can be moved and resized in the HUD editor.
class CXcHud : public CComponent
{
	// the frame rate in the watermark, averaged
	int m_FpsShown = 0;
	int m_FpsFrames = 0;
	float m_FpsTime = 0.0f;

public:
	enum
	{
		ELEMENT_WATERMARK = 0,
		ELEMENT_TIMER,
		ELEMENT_SPEED,
		ELEMENT_WEAPON,
		ELEMENT_MUSIC,
		ELEMENT_KEYS,
		ELEMENT_MINITOP,
		ELEMENT_EFFECTS,
		ELEMENT_LATENCY,
		ELEMENT_ISLAND,
		ELEMENT_STOPWATCH,
		NUM_ELEMENTS,
	};

	int Sizeof() const override { return sizeof(*this); }
	void OnConsoleInit() override;
	void ToggleStopwatch();
	void ResetStopwatch();
	bool StopwatchRunning() const { return m_StopwatchStart != 0; }
	void StopwatchText(char *pBuffer, int Size) const;
	void OnInit() override;
	void OnShutdown() override;
	void OnRender() override;
	bool OnInput(const IInput::CEvent &Event) override;
	bool OnCursorMove(float x, float y, IInput::ECursorType CursorType) override;
	void OnStateChange(int NewState, int OldState) override;

	void SetEditing(bool Editing);
	// the classic HUD hides what the new one shows
	bool HidesClassicTimer() const;
	// the classic weapons, jumps and player state in the corner are hidden (xc_hud_hide_classic)
	bool HidesClassicState() const;
	// interface units the classic top left HUD (ammo, player state) moves down to make room for the watermark
	float ClassicTopLeftShift(float InterfaceHeight) const;

	// shared look for the emote wheel and the spectator menu (xc_hud_wheels)
	void RenderWheelBackground(vec2 Center, float InnerRadius, float OuterRadius, int NumItems, int Selected, float Alpha) const;
	ColorRGBA WheelPanelColor() const;
	ColorRGBA WheelSelectColor() const;
	// the scoreboard in the colors of the menu (xc_hud_scoreboard)
	ColorRGBA ScoreboardPanelColor() const;
	ColorRGBA ScoreboardHighlightColor() const;
	ColorRGBA ScoreboardHoverColor() const;
	// the chat in the colors of the HUD (xc_chat_style); Kind 1 = mention or input, 2 = team, 3 = whisper, 4 = server
	ColorRGBA ChatLineColor() const;
	ColorRGBA ChatMarkColor(int Kind) const;

	// the new chat draws the lines and the input instead of CChat (xc_chat_new)
	bool DrawsChat() const;
	enum
	{
		XC_CHAT_MINIMAL = 0,
		XC_CHAT_PLATES,
		XC_CHAT_GLASS,
		XC_CHAT_BUBBLES,
		XC_CHAT_PANEL,
	};
	enum
	{
		XC_CHAT_COLORS_CLIENT = 0, // the colors of the menu
		XC_CHAT_COLORS_ACCENT,
		XC_CHAT_COLORS_SKIN,
		XC_CHAT_COLORS_GAME, // the classic chat colors
	};

	// the own scoreboard replaces the classic one (xc_scoreboard)
	bool DrawsScoreboard() const;

	// big banner at the top: finish time, new records (Kind 0 = finish, 1 = personal record, 2 = server record);
	// with the island taking notifications it shows there instead
	void ShowBanner(const char *pTitle, const char *pSubtitle, int Kind);
	// a short notification on the island (Kind like the banner)
	void IslandNotify(const char *pTitle, const char *pSubtitle, int Kind);
	// the menu is open in game: the island is drawn over it (Open: how far the menu is open)
	void RenderIslandOverMenu(float Open);
	bool OnIslandMenuInput(const IInput::CEvent &Event);
	void CloseMenuIsland();
	bool IslandTakesNotes() const;

private:
	struct SElementConfig
	{
		const char *m_pName;
		int *m_pEnabled;
		int *m_pX;
		int *m_pY;
		int *m_pScale;
		int m_DefaultX;
		int m_DefaultY;
	};

	CImGuiBackend m_Backend;
	bool m_Editing = false;
	int m_Dragging = -1;
	float m_aDragOffset[2] = {};
	bool m_aSnapped[2] = {};
	float m_aaRects[NUM_ELEMENTS][4] = {}; // last drawn rect of every element (x0, y0, x1, y1)

	static void ConEditHud(IConsole::IResult *pResult, void *pUserData);
	static void ConFocus(IConsole::IResult *pResult, void *pUserData);
	static void ConFriendAim(IConsole::IResult *pResult, void *pUserData);
	static void ConIslandPlayer(IConsole::IResult *pResult, void *pUserData);

	SElementConfig Element(int Index) const;
	bool Visible() const;
	float Unit(int Element) const;
	ImVec2 Center(int Element) const;

	// the glass plate of every element: the game blurred under it (render module), a dark tint, a fine rim;
	// Rounding < 0: 16 units, or half the height for a thin plate
	static float PlateRadius(float Height, float Unit);
	void RenderMusicCover(ImDrawList *pDraw, ImVec2 Min, float Size, float Alpha);
	void RenderPlate(ImDrawList *pDraw, ImVec2 Min, ImVec2 Max, float Unit, float Alpha, bool Accent = false);
	// the speed of the last seconds for the little graph, sampled 30 times a second
	float m_aSpeedHistory[96] = {};
	int m_SpeedHistoryPos = 0;
	float m_aWeaponLit[6] = {};
	float m_SpeedHistoryTime = 0.0f;
	void RenderWatermark(ImDrawList *pDraw, float Alpha);
	int64_t m_StopwatchStart = 0;
	int64_t m_StopwatchElapsed = 0;
	void RenderStopwatch(ImDrawList *pDraw, float Alpha);
	void RenderTimer(ImDrawList *pDraw, float Alpha);
	void RenderSpeed(ImDrawList *pDraw, float Alpha);
	void RenderWeapon(ImDrawList *pDraw, float Alpha);
	void RenderMusic(ImDrawList *pDraw, float Alpha);
	void RenderBanner(ImDrawList *pDraw);
	void RenderKeys(ImDrawList *pDraw, float Alpha);
	// input delay: how long from a key or mouse event to the frame that shows it (averaged)
	void RenderLatency(ImDrawList *pDraw, float Alpha);
	unsigned m_LastKeyTicks = 0;
	unsigned m_LastMouseTicks = 0;
	float m_KeyDelay = -1.0f;
	float m_MouseDelay = -1.0f;
	float m_FrameMs = 0.0f;
	// xc_scoreboard.cpp
	void RenderScoreboard(ImDrawList *pDraw, float Dt);
	void RenderMiniTop(ImDrawList *pDraw, float Alpha);
	int PlayerTimeMillis(const struct CNetObj_PlayerInfo *pInfo, bool *pCentis) const;
	enum class ETeeSource { PLAYER, CHAT };
	struct STeeDraw
	{
		CXcHud *m_pHud;
		ETeeSource m_Source;
		int m_Index;
		vec2 m_Pos;
		float m_Size;
		float m_Alpha;
	};
	static void TeeCallback(const ImDrawList *pList, const ImDrawCmd *pCmd);
	void AddTee(ImDrawList *pDraw, ETeeSource Source, int Index, ImVec2 Center, float Size, float Alpha);
	float m_ScoreboardOpen = 0.0f;
	// with the scoreboard mouse unlocked (like the classic one): a click on a player opens a small popup
	bool ScoreboardMouse() const;
	void RenderScoreboardPopup(ImDrawList *pDraw, float U, float Alpha);
	int m_ScoreboardPopupId = -1;
	float m_aScoreboardPopupPos[2] = {};
	float m_aScoreboardPopupRect[4] = {}; // x0, y0, x1, y1 of the popup drawn last frame
	// elements fade in and out when they are turned on or off, the whole HUD while the menu opens
	float m_aShown[NUM_ELEMENTS] = {};
	float m_MenuFade = 1.0f;
	float m_ScoreboardOpenTime = 0.0f;
	float m_aKeyPress[5] = {};
	char m_aBannerTitle[128] = {};
	char m_aBannerSubtitle[128] = {};
	int m_BannerKind = 0;
	float m_BannerStart = -100.0f;
	float m_MusicAlpha = 0.0f;
	void RenderEditor(ImDrawList *pDraw);
	// xc_hud_editor.cpp: the editor with springs, name plates and right click menus
	enum
	{
		MENU_NONE = 0,
		MENU_ELEMENT,
		MENU_ADD,
	};
	static const char *ElementIcon(int Index);
	void UpdateEditorMotion(float Dt);
	void TransformElement(ImDrawList *pDraw, int VtxStart, int Index);
	bool RenderEditorMenu(float U);
	void RenderIslandMenu(ImDrawList *pDraw, float Inner, float RowH, float U, float a);
	float m_aaDrawPos[NUM_ELEMENTS][2] = {};
	float m_aaDrawVel[NUM_ELEMENTS][2] = {};
	float m_aLean[NUM_ELEMENTS] = {};
	float m_aLift[NUM_ELEMENTS] = {};
	float m_aPop[NUM_ELEMENTS] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
	float m_aFrame[NUM_ELEMENTS] = {};
	float m_aGuide[2] = {};
	bool m_MotionValid = false;
	float m_EditorOpen = 0.0f;
	int m_MenuKind = MENU_NONE;
	int m_MenuElement = -1;
	float m_aMenuPos[2] = {};
	float m_MenuOpenTime = 0.0f;
	float m_MenuHeight = 200.0f;
	float m_aIslandRowY[4] = {};
	int m_IslandRowDrag = -1;
	float m_IslandRowGrab = 0.0f;
	// xc_island.cpp: the island at the top
	void RenderIsland(ImDrawList *pDraw, float Alpha, float Dt, bool OverMenu = false);
	bool m_IslandMenuPressed = false;
	bool IslandHas(char Part) const;
	float m_IslandW = 0.0f, m_IslandH = 0.0f, m_IslandVelW = 0.0f, m_IslandVelH = 0.0f;
	float m_aIslandLayer[3] = {}; // the small island, a notification, the player
	char m_aIslandPill[256] = {};
	char m_aIslandPillOld[256] = {};
	float m_IslandPillSwap = 1.0f;
	std::string m_IslandTrack;
	float m_IslandPlayerUntil = -1.0f;
	bool m_IslandPlayerPinned = false;
	bool m_IslandPlayerMenuPinned = false;
	char m_aIslandNoteTitle[128] = {};
	char m_aIslandNoteSub[128] = {};
	int m_IslandNoteKind = 0;
	float m_IslandNoteStart = -100.0f;
	float m_IslandLyricRoll = 0.0f;
	bool m_IslandPillLyric = false;
	float m_IslandPillTextW = 0.0f;
	std::string m_IslandSeenTrack; // a new track opens the player only when it stays a moment
	float m_IslandSeenTrackTime = 0.0f;
	float m_aIslandPillRect[4] = {};
	bool m_IslandOverControl = false; // the mouse is over a button of the player (the editor does not drag then)
	float m_aDragStart[2] = {};
	// xc_chat.cpp: the new chat
	float m_ChatOpen = 0.0f;
	float m_ChatInputScroll = 0.0f;
	std::vector<std::array<float, 5>> m_vChatBlurRects; // glass look: where the game gets blurred (x0, y0, x1, y1, corner radius in pixels)
	void RenderChat(ImDrawList *pDraw, float Dt, float HudAlpha);
	void RenderChatInput(ImDrawList *pDraw, ImVec2 Min, ImVec2 Max, float U, float Alpha);
	void BlurChat();
	// xc_effects.cpp: active states of the tee (freeze, jetpack, endless hook...) like potion effects
	enum
	{
		EFFECT_FREEZE = 0,
		EFFECT_DEEP_FREEZE,
		EFFECT_LIVE_FREEZE,
		EFFECT_NINJA,
		EFFECT_JETPACK,
		EFFECT_ENDLESS_HOOK,
		EFFECT_ENDLESS_JUMP,
		EFFECT_SUPER,
		EFFECT_INVINCIBLE,
		EFFECT_SOLO,
		EFFECT_NO_COLLISION,
		EFFECT_NO_HOOK,
		EFFECT_NO_HAMMER,
		EFFECT_NO_SHOOTING,
		EFFECT_TELEGUN,
		EFFECT_PRACTICE,
		EFFECT_LOCK,
		EFFECT_TEAM0,
		NUM_EFFECTS,
	};
	float m_aEffectShown[NUM_EFFECTS] = {};
	bool m_aEffectWasActive[NUM_EFFECTS] = {};
	int m_EffectsClientId = -1;
	void RenderEffects(ImDrawList *pDraw, float Alpha, float Dt);
	void DrawEffectIcon(ImDrawList *pDraw, int Effect, ImVec2 Min, float Size, float Alpha);

	// helpers
	int LocalClientId() const;
	int RaceTimeCentis(bool *pRacing) const;
	float SpeedBps() const;
	ImVec2 PlaceRect(int Element, ImVec2 Size);
};

// text cut with "…" to fit MaxWidth
void XcFitText(ImFont *pFont, float Size, const char *pText, float MaxWidth, char *pBuf, int BufSize);

#endif
