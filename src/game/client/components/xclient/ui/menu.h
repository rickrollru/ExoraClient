#ifndef GAME_CLIENT_COMPONENTS_XCLIENT_UI_MENU_H
#define GAME_CLIENT_COMPONENTS_XCLIENT_UI_MENU_H

#include "backgrounds.h"
#include "map_preview.h"
#include "imgui_backend.h"
#include "map_info.h"

#include <engine/console.h>
#include <engine/keys.h>

#include <engine/shared/config.h>

#include <game/client/component.h>

#include <memory>
#include <unordered_map>
#include <map>
#include <string>
#include <vector>

class CServerInfo;
class IHttpRequest;
class CFsFileInfo;

struct ImVec2;

// The new XClient menu (Dear ImGui). Replaces the classic menu on Esc and in the main menu,
// the classic one stays reachable with a button.
namespace XcSettingsList
{
	struct SList;
}

class CXcMenu : public CComponent
{
public:
	enum
	{
		PAGE_HOME = 0,
		PAGE_SERVERS,
		PAGE_VISUALS,
		PAGE_CONFIGS,
		PAGE_DEMOS,
		PAGE_VOTES,
		PAGE_SETTINGS,
		NUM_PAGES,
	};

	enum
	{
		SETTINGS_INTERFACE = 0,
		SETTINGS_BACKGROUND,
		SETTINGS_PLAYER,
		SETTINGS_ONLINE,
		SETTINGS_CONTROLS,
		SETTINGS_SOUND,
		SETTINGS_CHAT,
		SETTINGS_GRAPHICS,
		SETTINGS_HUD,
		SETTINGS_TEXTURES,
		SETTINGS_WARLIST,
		SETTINGS_TCLIENT,
		SETTINGS_DDNET,
		NUM_SETTINGS,
	};

	enum
	{
		VISUALS_GENERAL = 0,
		VISUALS_TEE,
		VISUALS_MOVEMENT,
		VISUALS_COSMETICS,
		VISUALS_WEAPONS,
		VISUALS_CROSSHAIR,
		VISUALS_WORLD,
		VISUALS_EVENTS,
		VISUALS_NAMES,
		VISUALS_CONFIGS,
		NUM_VISUALS,
	};

	int Sizeof() const override { return sizeof(*this); }
	void OnConsoleInit() override;
	void OnInit() override;
	void OnShutdown() override;
	bool OnInput(const IInput::CEvent &Event) override;
	bool OnCursorMove(float x, float y, IInput::ECursorType CursorType) override;
	void OnRender() override;
	void OnUpdate() override;
	bool HandleKogMap(const char *pLine);
	void OnStateChange(int NewState, int OldState) override;

	bool IsActive() const { return m_Active && g_Config.m_XcNewMenu; }
	bool CapturingBind() const { return IsActive() && m_BindWaiting >= 0; }
	void SetActive(bool Active);
	// the connecting and loading screens in the style of the menu (menu_status.cpp);
	// Progress 0..1, -1 = running without a known amount, -2 = no bar.
	// Returns STATUS_NOT_DRAWN when the classic screen should be drawn instead
	enum
	{
		STATUS_NOT_DRAWN = 0,
		STATUS_DRAWN,
		STATUS_BUTTON, // the button under the text was pressed
	};
	int RenderStatusScreen(const char *pTitle, const char *pText, const char *pExtra, float Progress, const char *pButton);
	// opens the new menu on a page (from the classic menu); Section: of the visuals or the settings
	void OpenAt(int Page, int Section);

private:
	CImGuiBackend m_Backend;
	// our own sounds and the Flower set (xc_ui_sound_pack), XcUi::NUM_SOUNDS each
	enum
	{
		NUM_UI_SOUND_PACKS = 2,
	};
	int m_aaUiSounds[NUM_UI_SOUND_PACKS][7] = {{-1, -1, -1, -1, -1, -1, -1}, {-1, -1, -1, -1, -1, -1, -1}};
	float m_aUiSoundTime[7] = {};
	static void PlayUiSoundCallback(void *pUser, int Sound);
	bool m_Active = false;
	float m_OpenAnimation = 0.0f;
	// the content waits until the window size and the fonts stay the same for a moment (at the start the window
	// is resized and the fonts are built again, the layout needs a frame to measure itself): it fades in then,
	// instead of being seen jumping into place
	float m_SettleTime = 0.0f;
	vec2 m_SettleScreen = vec2(0.0f, 0.0f);
	bool m_FontsRebuilt = true;
	float Settled() const;
	int m_Page = PAGE_HOME;
	int m_SettingsSection = SETTINGS_INTERFACE;
	int m_LastPageKey = -1;
	float m_LastOpenAnimation = 0.0f;
	int m_BindWaiting = -1;
	int m_BindModifierKey = KEY_UNKNOWN;
	int m_ConflictKey = KEY_UNKNOWN;
	int m_ConflictMask = 0;
	std::string m_ConflictCommand;
	void CancelBind();
	void ApplyBind(int Key, int Mask);
	float m_ScrollTarget = 0.0f;
	bool m_WantClassic = false;

	// servers page
	std::string m_SelectedServer; // address
	float m_BrowserAutoTime = 0.0f; // seconds since the server list was refreshed, for xc_br_auto_refresh
	bool m_ScrollToSelected = false; // the list scrolls to the selected server once (the play button of the home page)
	bool m_ServersRequested = false; // the home page asks for the list too
	bool m_BrowserOpened = false;
	bool m_ServerExpanded = false; // the selected row is opened in place
	bool m_BrowserDrawerOpen = false; // the drawer of filters / friends
	int m_BrowserDrawerTab = 0;
	bool m_SearchFocusNext = false;
	bool m_BrowserExoraOnly = false; // the "Exora" pill: only servers with players of this client
	enum
	{
		PILL_EXORA = -100,
	};
	bool m_ServersFullScreen = false; // the browser fills the screen (main menu, minimal home), with a back button
	float RenderServerRow(const class CServerInfo *pInfo, float Width, bool Draw);
	char m_aFriendName[16] = {};
	char m_aFriendClan[12] = {};
	CXcMapPreviews m_MapPreviews;
	// the map scheme in a rect: covers it, cut to its shape (ImDrawFlags corners)
	bool DrawMapPreview(struct ImDrawList *pDraw, const CServerInfo *pInfo, ImVec2 Min, ImVec2 Max, float Rounding, int Corners, float Alpha);

	// configs page
	struct SConfigEntry
	{
		std::string m_Name;
		long long m_Modified;
	};
	std::vector<SConfigEntry> m_vConfigs;
	bool m_ConfigsDirty = true;
	bool m_VisualConfigs = false;
	std::string m_SelectedConfig;
	std::string m_SelectedCode; // export code of the selected config
	char m_aNewConfigName[32] = {};
	char m_aImportCode[32768] = {};
	char m_aRenameBuffer[32] = {};
	std::string m_RenameFor; // config the rename field was filled for
	float m_DeleteArmedUntil = 0.0f;

	// menu background (menu_bg.cpp)
	enum
	{
		BG_ANIMATED = 0,
		BG_BLUR_GAME,
		BG_MAP, // the menu map offline, the game without blur online
		BG_CUSTOM,
	};
	CXcBackgrounds m_Backgrounds;
	bool m_BackgroundsScanned = false;

	// game textures (assets), menu_assets.cpp
	enum
	{
		ASSET_GAME = 0,
		ASSET_EMOTICONS,
		ASSET_PARTICLES,
		ASSET_HUD,
		ASSET_EXTRAS,
		ASSET_ENTITIES,
		NUM_ASSET_TYPES,
	};
	struct SAssetEntry
	{
		std::string m_Name;
		IGraphics::CTextureHandle m_Preview;
		bool m_Loaded = false; // the preview is uploaded (or failed)
		std::shared_ptr<class CXcAssetPreviewJob> m_pJob; // reads and shrinks the picture in the background
	};
	int m_AssetType = ASSET_GAME;
	std::vector<SAssetEntry> m_avAssets[NUM_ASSET_TYPES];
	bool m_aAssetsScanned[NUM_ASSET_TYPES] = {};
	char m_aAssetPath[IO_MAX_PATH_LENGTH] = "";
	void ScanAssets(int Type);
	void UnloadAssetPreviews();
	void HandleAssetFile(const char *pPath);
	char m_aBgPath[512] = {};
	// textures must not be unloaded while the ImGui frame that draws them is being built,
	// so adding and deleting happen at the start of the next frame
	std::string m_BgPendingAdd;
	std::string m_BgPendingRemove; // "f:<file>" or "m:<map>"
	std::string m_BgDeleteArmed; // "f:<file>" or "m:<map>" waiting for the second click
	float m_BgDeleteArmedUntil = 0.0f;
	int EffectiveBackground() const;
	CXcBackgrounds::EAddResult ImportImage(CXcBackgrounds &Images, const char *pPath, char *pAdded, int AddedSize);
	void HandleBackgroundFile(const char *pPath);
	void RemoveBackground(const std::string &Key);
	bool BackgroundTile(const char *pId, IGraphics::CTextureHandle Texture, float TextureAspect, const char *pName, const char *pBadge, bool Selected, bool Deletable, bool *pDelete, float Width, float UMin = 0.0f, float UMax = 1.0f, float TileAspect = 16.0f / 9.0f, bool Contain = false);
	void RenderSettingsBackground();

	// theme and performance presets (menu_presets.cpp)
	struct SThemePreset
	{
		std::string m_Name;
		int m_Theme = 0;
		int m_Accent = 0;
		int m_Font = 0;
		int m_Background = 1;
		int m_Dim = 25;
		int m_Tint = 0;
		unsigned m_AccentColor = 10223527;
		unsigned m_TintColor = 10223527;
		int m_AnimStyle = 0;
		int m_Blur = 0;
		int m_GameBackground = 0;
		int m_GifSpeed = 100;
		std::string m_BgFile;
		std::string m_MenuMap = "auto";
		bool m_Builtin = false;
	};
	std::vector<SThemePreset> m_vThemePresets;
	bool m_ThemePresetsLoaded = false;
	char m_aPresetName[32] = {};
	std::string m_PresetDeleteArmed;
	float m_PresetDeleteArmedUntil = 0.0f;
	void LoadThemePresets();
	bool SaveThemePresets();
	static bool ParseThemePreset(const std::string &Line, SThemePreset &Preset);
	static std::string EncodeThemePreset(const SThemePreset &Preset);
	static SThemePreset CurrentThemePreset();
	SThemePreset m_BeforePreview;
	bool m_ThemePreview = false;
	int m_SelectedPreset = -1;
	void PreviewTheme(SThemePreset Preset, int Index = -1);
	void CancelThemePreview();
	void ClearDeleteConfirmations();
	void RenderThemePreview();
	bool ThemePresetActive(const SThemePreset &Preset) const;
	void ApplyThemePreset(const SThemePreset &Preset);
	void RenderThemePresets();
	int CurrentPerformancePreset() const;
	bool RenderPerformance();

	// last applied style values, the style and fonts are rebuilt when they change
	int m_AppliedTheme = -1;
	int m_AppliedAccent = -1;
	unsigned m_AppliedThemeKey = 0;
	float m_AppliedScale = -1.0f;

	static void ConToggleMenu(IConsole::IResult *pResult, void *pUserData);

	bool IsOnline() const;
	float UiScale() const;
	void UpdateStyle();
	void RenderBackground();
	void RenderAnimatedBackground(struct ImDrawList *pDraw, float Alpha);
	void RenderMenuBackground(struct ImDrawList *pDraw, float Alpha); // the chosen animated background (xc_menu_anim_style)
	float m_BackgroundTime = 0.0f;
	void RenderFrame();
	void RenderTopBar(float Width);
	// the side menu (xc_topbar_style 1): a column of square page buttons on the left of the menu
	void RenderSideRail(ImVec2 Min, float Height);
	float SideRailWidth() const;
	void RenderTopbarCard(); // Settings > Interface
	bool TopbarButtonAction(int Button);
	void RenderHome();
	// the home page (menu_home_v2.cpp)
	bool IconSquare(const char *pId, const char *pIcon, float Size, const char *pTip, int Kind = 0);
	void RenderHomeStage(float Width, float Height);
	void RenderMusicBar(float Width, float Height);
	void RenderHomeFriends(float Width, float Height);
	void RenderWhatsNew(float Width, float Height);
	void RenderHomeFooter(float Width, float Height);
	void UpdateClientUpdates();
	struct SClientUpdate
	{
		std::string m_Title;
		std::string m_Text;
	};
	std::vector<SClientUpdate> m_vClientUpdates;
	std::string m_ClientUpdatesVersion;
	bool m_UpdatesRequested = false;
	std::shared_ptr<class IHttpRequest> m_pUpdatesRequest;
	// menu_update.cpp: the client updates itself from the GitHub releases
	enum
	{
		UPDATE_NONE = 0,
		UPDATE_CHECKING,
		UPDATE_LATEST,
		UPDATE_AVAILABLE,
		UPDATE_DOWNLOADING,
		UPDATE_READY,
		UPDATE_FAILED,
	};
	int m_UpdateState = UPDATE_NONE;
	char m_aUpdateVersion[32] = "";
	char m_aUpdateError[160] = "";
	std::string m_UpdatePage;
	std::string m_UpdateAsset; // the download address of the archive for this system, empty when there is none
	std::string m_UpdateAssetName;
	std::string m_UpdateAssetSha;
	int64_t m_UpdateAssetSize = 0;
	bool m_UpdateToastShown = false;
	std::shared_ptr<class IHttpRequest> m_pUpdateDownload;
	static int CompareVersions(const char *pA, const char *pB);
	void TakeRelease(const struct _json_value *pRelease);
	void CheckForUpdate();
	void StartUpdateDownload();
	void UpdateSelfUpdate();
	bool InstallUpdate();
	void RenderUpdateBanner(float Width);
	void RenderUpdateCard();
	// menu_status.cpp: the "disconnected" and "password" windows over the menu
	void RenderConnectionPopup();
	double m_StatusTime = 0.0;
	bool m_PasswordFocus = true;
	// the tee is drawn by DDNet in the middle of the ImGui frame through a draw callback
	struct STeeDraw
	{
		CXcMenu *m_pMenu;
		float m_aRect[4]; // x0, y0, x1, y1 in pixels
		bool m_Still; // looks to the right without bobbing (hat editor)
		int m_Who; // 0 = you, 1 = the dummy
		char m_aSkin[24]; // a skin from the gallery in the colors of m_Who, empty = the skin m_Who wears
		int m_ColorMode = -1; // -1: the colors of m_Who, 0: the skin's own colors, 1: m_Body and m_Feet
		int m_Body = 0;
		int m_Feet = 0;
		float m_Alpha = -1.0f; // -1: the alpha of the menu
		vec2 m_Look = vec2(0.0f, 0.0f); // 0, 0: the eyes follow the cursor
		bool m_Profile = false; // show equipped cosmetics even in a small avatar
	};
	static void TeePreviewCallback(const struct ImDrawList *pList, const struct ImDrawCmd *pCmd);
	void DrawTeePreview(const STeeDraw &Data);
	// menu_start.cpp: the clock when the client starts, the minimal home, the animated backgrounds
	bool m_StartLocked = false; // the clock screen is up
	float m_StartTime = 0.0f; // how long the clock is shown
	float m_StartLeave = -1.0f; // seconds since the clock was clicked away, -1 while it stays
	float m_HomeTime = 0.0f; // how long the minimal home is shown: its parts come in one after another
	int m_HomeLeaveTo = -1; // the page the minimal home is leaving for
	float m_HomeLeave = 0.0f;
	float m_PageAppear = 1.0f; // a page opened from the minimal home fades in
	int m_LastShownPage = -1;
	bool MinimalHome() const;
	void RenderStartScreen(float Dt);
	void RenderMinimalHome(float Dt);
	// the minimal home in game (Esc on a server)
	enum
	{
		GAME_POPUP_NONE = 0,
		GAME_POPUP_VOTE,
		GAME_POPUP_DISCONNECT,
	};
	bool m_PlayerPanel = false;
	bool m_VoteProfile = false;
	int64_t m_ProfileRetry = 0;
	int64_t m_ProfileDeadline = 0;
	int m_ProfileId = -1;
	int m_ProfileTab = 0;
	int m_ProfileStatus = STATS_LOADING;
	bool m_ProfileKog = false;
	std::string m_ProfileName;
	char m_aRosterSearch[64] = {};
	char m_aProfileSearch[128] = {};
	std::shared_ptr<IHttpRequest> m_pProfileTask;
	SXcPlayerProfile m_Profile;
	int m_ProfileFilterTab = -1;
	std::string m_ProfileFilter;
	std::vector<int> m_vProfileMatches;
	void OpenPlayerProfile(int Id);
	void RequestPlayerProfile();
	void RenderPlayerProfiles();
	static std::shared_ptr<IHttpRequest> KogGet(const char *pPath);
	bool m_GameMapCard = false; // the map card slid in
	int m_GamePopup = GAME_POPUP_NONE;
	bool GameHome() const;
	bool GameHomeEscape(); // Esc closes the card or the popup first
	void RenderGameHome(float Dt);
	void OpenMapEditor();
	void LeaveHome(int Page);
	void RenderTeesBackground(struct ImDrawList *pDraw, float Alpha);
	void RenderWavesBackground(struct ImDrawList *pDraw, float Alpha);
	void AddTeePreview(struct ImDrawList *pDraw, const ImVec2 &Min, const ImVec2 &Max, bool Still = false, int Who = 0, const char *pSkin = nullptr);
	void AddTeeSkin(struct ImDrawList *pDraw, const ImVec2 &Min, const ImVec2 &Max, const char *pSkin, bool CustomColors, int Body, int Feet); // someone else's tee
	int m_PlayerTarget = 0; // Settings > Player edits 0 = you, 1 = the dummy

	enum
	{
		STATS_LOADING = 0, // map details from DDNet or KoG
		STATS_LOADED,
		STATS_UNKNOWN, // unknown map
		STATS_FAILED,
	};
	std::shared_ptr<IHttpRequest> m_pMapTask;
	char m_aMapInfoName[128] = {};
	int m_MapInfoState = STATS_LOADING;
	SMapInfo m_MapInfo;
	bool m_MapInfoKog = false;
	int64_t m_KogRetryAt = 0;
	bool m_KogCatalogInitialized = false;
	int64_t m_KogCatalogNext = 0;
	TKogCatalog m_KogCatalog;
	std::string m_KogWantedMap;
	std::string m_KogWantedType;
	bool m_KogCategorySent = false;
	bool m_KogListNotice = false;
	int m_KogOptionCount = -1;
	int64_t m_KogVoteDeadline = 0;
	int64_t m_KogCheckAfter = 0;
	int m_KogVoteConn = 0;
	std::shared_ptr<IHttpRequest> m_pKogCatalogTask;
	static bool IsKogServer(const CServerInfo &Info);
	static void ConKogMaps(IConsole::IResult *pResult, void *pUserData);
	void UpdateKogCatalog();
	const SKogDifficulty *KogDifficultyFor(const char *pMap);
	void UpdateMapInfo();
	void RenderMapInfoCard();

	// search (menu_search.cpp)
	bool m_SearchOpen = false;
	bool m_SearchFocus = false;
	char m_aSearch[64] = {};
	int m_SearchSelected = 0;
	int m_SearchFirst = 0;
	bool m_ScrollToHighlight = false;
	bool m_AllFolded = false;
	void SelectSearchEntry(int Index);
	void OpenSearch();
	void RenderSearch();
	void RenderServers();
	void RenderServerList(float Left, float Width, float Top, float FooterY);
	void UpdateBrowser();
	void RenderBrowserTypes();
	void RenderServerPlayers(const CServerInfo *pInfo, const std::vector<std::string> *pExora);
	void RenderBrowserFilters();
	void RenderBrowserFriends(bool Docked);
	void RenderBrowserStatus(int NumShown, int NumPlayers, float Width);
	void DrawFlag(struct ImDrawList *pDraw, int Country, ImVec2 Min, float Height, float Alpha = 1.0f);
	void DrawCommunityIcon(struct ImDrawList *pDraw, const char *pCommunityId, ImVec2 Min, float Height, bool Active = true);
	// visuals page (menu_visuals.cpp)
	int m_VisualsSection = VISUALS_GENERAL;
	void RenderVisualsSection(int Section);
	// the visuals as a compact window over the game (xc_visuals_window): an icon rail, the cards of the section,
	// search, dragged by its top on a spring
	void RenderVisualsWindow(float Dt);
	void RenderSettingsWindow(float Dt);
	ImVec2 PreparePanelWindow(float Dt, ImVec2 Display, float W, float H);
	void RenderPanelWindow(float Dt, bool SettingsKind);
	void RenderPageWindow(float Dt, const char *pIcon, const char *pTitle, void (CXcMenu::*pfnPage)());
	int m_LastPageWindow = -1;
	void RenderSettingsSection(int Section);
	bool PanelWindow() const; // the visuals or the settings show as the compact window now
	int m_VisLastKind = -1;
	void ResizeGrip(ImDrawList *pDraw, ImVec2 Max);
	float m_aGripSize[2] = {};
	static void ConToggleVisuals(IConsole::IResult *pResult, void *pUserData);
	vec2 m_PanelDisplay = vec2(0.0f, 0.0f);
	float m_aVisWinPos[2] = {-1.0f, -1.0f};
	float m_aVisWinTarget[2] = {-1.0f, -1.0f};
	float m_VisWinOpen = 0.0f;
	int m_VisLastSection = -1;
	float m_RailProgress = -1.0f;
	int m_aLastFxStyle[32] = {}; // last chosen style of each style card, to turn it back on
	bool StyleCard(const char *pId, const char *pTitle, const char *pDescription, const char *pConfig, int *pValue, const char *const *ppStyles, int NumStyles);
	void RenderVisualsGeneral();
	void RenderVisualsTee();
	void RenderVisualsMovement();
	void RenderVisualsCosmeticsExtra(); // accessory and cape under the hats
	void RenderVisualsWeapons();
	void RenderVisualsCrosshair();
	void RenderVisualsWorld();
	void RenderVisualsEvents();
	void RenderVisualsNames();
	void RenderEventSoundsCard();
	void ParticleTuning(int Group); // FxTune::EGroup
	// cosmetics editor (menu_cosmetics.cpp): own hats from pictures and gifs
	void RenderVisualsCosmetics();
	void RenderSharedCosmeticsCard();
	void RenderSettingsOnline();
	void RenderPrivacyCards();
	// cosmetics sets (menu_cosmetic_presets.cpp)
	struct SCosmeticPreset
	{
		std::string m_Name;
		std::string m_Text;
		std::string m_Summary;
	};
	std::vector<SCosmeticPreset> m_vCosmeticPresets;
	bool m_CosmeticPresetsLoaded = false;
	char m_aCosmeticPresetName[48] = "";
	std::string m_CosmeticDeleteArmed;
	float m_CosmeticDeleteArmedUntil = 0.0f;
	std::string CurrentCosmeticsText() const;
	void LoadCosmeticPresets();
	void RenderCosmeticPresets();
	void RenderHatEditor(float Size);
	void HandleHatFile(const char *pPath);
	bool m_CapesScanned = false;
	void CapePreview(const char *pId);
	bool m_HatsScanned = false;
	bool m_WeatherScanned = false;
	char m_aWeatherPath[512] = {};
	std::string m_WeatherPendingAdd;
	std::string m_WeatherPendingRemove;
	void RenderWeatherCard();
	void HandleWeatherFile(const char *pPath);
	char m_aHatPath[512] = {};
	std::string m_HatPendingAdd;
	std::string m_HatPendingRemove;
	int m_HatDrag = 0; // 0 none, 1 move, 2 resize, 3 rotate
	float m_aHatDragStart[4] = {}; // x, y, size, rotation when the drag started
	float m_aHatDragMouse[2] = {};
	bool m_WheelCaptured = false; // the hat preview uses the mouse wheel, the page must not scroll
	void RenderVisuals();
	void OpenThemePresets();
	void RenderConfigs(bool VisualsOnly = false);

	// demos page (menu_demos.cpp)
	struct SDemoEntry
	{
		std::string m_File; // file or folder name
		std::string m_Name; // shown, without .demo
		bool m_IsDir = false;
		int m_StorageType = 0;
		int64_t m_Date = 0;
		bool m_InfoLoaded = false;
		bool m_Valid = false;
		char m_aMap[64] = {};
		int m_Length = 0; // seconds
		int m_Markers = 0;
		int64_t m_Size = 0;
		char m_aTimestamp[20] = {};
	};
	std::vector<SDemoEntry> m_vDemos;
	std::vector<int> m_vDemoView; // indices into m_vDemos after search and sort
	bool m_DemosDirty = true;
	bool m_DemosViewDirty = true;
	std::string m_DemoFolder;
	std::string m_SelectedDemo;
	char m_aDemoSearch[64] = {};
	int m_DemoSort = 0;
	char m_aDemoRename[128] = {};
	std::string m_DemoRenameFor;
	// rendering a demo into a video (needs the build with FFmpeg)
	char m_aDemoVideoName[128] = {};
	std::string m_DemoVideoFor;
	int m_DemoRenderSpeed = 4; // index into DEMO_SPEEDS, 1x
	bool m_DemoRenderReplace = false;
	bool m_DemoRendering = false;
	std::string m_DemoRenderedName;
	void RenderDemoVideo(SDemoEntry *pEntry);
	void UpdateDemoRender();
	std::string m_DemoDeleteArmed;
	float m_DemoDeleteArmedUntil = 0.0f;
	static int DemoListCallback(const CFsFileInfo *pInfo, int IsDir, int StorageType, void *pUser);
	void RefreshDemos();
	void DemoPath(const SDemoEntry &Entry, char *pBuf, int BufSize) const;
	void LoadDemoInfo(SDemoEntry &Entry);
	void UpdateDemoView();
	bool RenderDemoCard(int Index, float Width, float Height);
	void RenderDemoDetails(SDemoEntry *pEntry, float Height);
	void PlayDemo(const SDemoEntry &Entry);
	void RenderDemos();
	// the player bar while a demo plays (menu_demoplayer.cpp): over the game, no blur, hides when the mouse rests
	bool m_DemoBar = false;
	float m_DemoBarAnim = 0.0f;
	float m_DemoIdle = 0.0f;
	bool m_DemoSliceOpen = false;
	bool m_DemoSliceRemoveChat = false;
	char m_aDemoSliceName[128] = "";
	float m_DemoSeekRatio = -1.0f;
	bool DemoBarInput(const IInput::CEvent &Event);

public:
	// the demo player bar is on screen (the HUD steps back meanwhile, it lies under the bar)
	bool DemoBarShown() const { return m_DemoBarAnim > 0.0f; }

private:
	void RenderDemoOverlay(float Dt);
	void RenderDemoBar(float Alpha);
	void DemoSeek(float Ratio, float Seconds);

	// menu_votes.cpp: the current vote, the vote options of the server and votes on players
	std::string m_VoteOption; // server description, independent of list order
	int m_VotePlayer = -1;
	char m_aVoteReason[16] = {};
	char m_aVoteFilter[64] = {};
	void RenderVotes();

	std::vector<SConfigEntry> ListConfigFiles(const char *pFolder);
	void RefreshConfigList();
	void ConfigPath(const char *pName, char *pBuf, int BufSize) const;
	std::string CurrentConfigText() const;
	bool WriteConfig(const char *pName, const std::string &Text);
	bool ReadConfig(const char *pName, std::string &Text) const;
	static std::string EncodeConfig(const std::string &Text, bool VisualsOnly);
	static bool DecodeConfig(const char *pCode, std::string &Text);
	static std::string FilterConfig(const std::string &Text, bool VisualsOnly = false);
	void RenderPlaceholder(const char *pIcon, const char *pTitle, const char *pText, bool ClassicButton);
	void BeginSmoothScroll(const char *pId, ImVec2 Size, int ExtraFlags = 0);
	void EndSmoothScroll();
	void EndCardScroll();
	// a list inside a scrolled page: it glides too, and while the mouse is over it the page does not move
	void BeginInnerScroll(const char *pId, ImVec2 Size, int ExtraFlags = 0);
	void EndInnerScroll();
	std::unordered_map<unsigned, float> m_InnerScrollTargets;
	bool m_InnerWheel = false; // a list under the mouse took the wheel last frame
	void OpenClassicMenu();

	// settings (menu_settings.cpp)
	void RenderSettings();
	void RenderSettingsInterface();
	void RenderSettingsPlayer();
	void RenderSettingsControls();
	void RenderSettingsSound();
	void RenderSettingsChat();
	void RenderSettingsGraphics();
	void RenderSharpStretchHint();
	void RenderSettingsHud();
	void OnBindInput(const IInput::CEvent &Event);

	// config helpers: go through the console so change callbacks (sending player info...) run
	void SetConfigInt(const char *pName, int Value);
	void SetConfigString(const char *pName, const char *pValue);
	bool ConfigToggle(const char *pId, const char *pName, int *pValue);
	bool ConfigSlider(const char *pLabel, const char *pName, int *pValue, int Min, int Max, const char *pFormat = "%d");
	bool ConfigSegmented(const char *pId, const char *pName, int *pValue, const char *const *ppItems, int NumItems, const int *pValues = nullptr);
	void ConfigText(const char *pLabel, const char *pName, const char *pValue, int MaxLength);
	void ToggleRow(const char *pLabel, const char *pName, int *pValue);
	void ConfigColorRow(const char *pLabel, unsigned *pValue, bool Alpha);
	// Settings > TClient (menu_tclient.cpp)
	void RenderSettingsTClient();
	void RenderSettingsWarList(); // menu_warlist.cpp
	void RenderSettingsTextures(); // menu_assets.cpp
	char m_aTcSearch[64] = {};
	bool m_TcOnlyChanged = false;
	// Settings > DDNet (menu_ddnet.cpp) and the list both use (menu_settings_list.cpp)
	void RenderSettingsDDNet();
	void RenderSettingsList(const XcSettingsList::SList &List, char *pSearch, int SearchSize, bool *pOnlyChanged);
	char m_aDdSearch[64] = {};
	bool m_DdOnlyChanged = false;
};

#endif
