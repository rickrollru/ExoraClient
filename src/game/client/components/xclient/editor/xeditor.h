// The new map editor interface in the XClient style, drawn with Dear ImGui like the menu and the HUD.
// The editor itself (the map, the tools, the undo history, the hotkeys) stays the DDNet one; this class
// only replaces the panels around the map: the top bar with the menus and map tabs, the layers tree on
// the left, the properties on the right, the floating tool capsule and the status bar.
#ifndef GAME_CLIENT_COMPONENTS_XCLIENT_EDITOR_XEDITOR_H
#define GAME_CLIENT_COMPONENTS_XCLIENT_EDITOR_XEDITOR_H

#include <base/types.h>
#include <game/mapitems.h>
#include <base/vmath.h>

#include <engine/graphics.h>
#include <engine/input.h>

#include "xeditor_coop.h"
#include "xeditor_live.h"
#include "xeditor_solver.h"

#include <game/client/components/xclient/ui/imgui_backend.h>

#include <engine/external/imgui/imgui.h>
#include <game/client/lineinput.h>
#include <game/client/ui.h>
#include <game/client/ui_rect.h>

#include <memory>
#include <string>
#include <vector>

class CEditor;
namespace XcAutomap
{
	struct SConfig;
}
struct ImDrawList;

// While a capture is active, CEditor::DoPropertiesWithState and CEditor::DoButton_Editor draw nothing: they
// record the properties and buttons of a property popup for the new properties panel and hand back the
// change the panel made in the last frame, so the classic popup code keeps doing the work (and the undo).
struct SXcCapturedProp
{
	std::string m_Name;
	int m_Value;
	int m_Type;
	int m_Min;
	int m_Max;
};
struct SXcCapturedButton
{
	const void *m_pId;
	std::string m_Label;
	std::string m_Tooltip;
	int m_Checked;
};
struct SXcCapture
{
	bool m_Active = false;
	int m_Call = 0;
	std::vector<std::vector<SXcCapturedProp>> m_vvProps;
	std::vector<SXcCapturedButton> m_vButtons;
	int m_PendingCall = -1;
	int m_PendingProp = -1;
	int m_PendingValue = 0;
	EEditState m_PendingState = EEditState::NONE;
	const void *m_pPendingButton = nullptr;
};

class CXcEditorUi
{
public:
	void Init(CEditor *pEditor);
	bool IsReady() const { return m_Gui.IsReady(); }

	// input from the editor, before the editor UI gets it
	void OnMouseMove(vec2 MousePos);
	bool HoldsMouse() const { return m_HoldMouse; }
	// while the editor is closed (playing): editing together and live editing keep running
	void BackgroundUpdate();
	void OnHeldMouseMove(vec2 Delta);
	void OnInput(const IInput::CEvent &Event);
	void OpenMapDetails() { m_MapDetailsRequest = true; }
	// an error or a notice of the editor, shown in a dialog of the new interface
	void ShowMessage(const char *pMessage, const char *pTitle = nullptr); // the title: "Something went wrong" when not given
	// true while the mouse is over a panel, a menu or the capsule: the map must not react then
	bool WantsMouse() const { return m_WantsMouse; }

	// the whole frame of the editor with the new interface (replaces CEditor::Render)
	void Render();
	// Classic DDNet keeps its own panels and only opens requested Exora tools.
	void OpenClassicMenu(bool Kog, const CUIRect &Button);
	void OpenClassicTools(float X, float Y);
	void OpenCoop() { m_CoopRequest = true; }
	bool CoopActive() const { return m_Coop.Role() != CXcCoop::ROLE_NONE; }
	void RenderClassicOverlay(CUIRect View);
	void RenderMapExtras(CUIRect View);
	bool BlocksShortcuts() const { return m_Typing || m_ClassicBusy || DialogOpen() || m_SettingTyping; }
	bool ClassicBusy() const { return m_ClassicBusy; }
	bool PlacingHints() const { return m_HintMode; }
	void SelectTool(int Tool);
	bool ClassicInput() const { return m_ClassicBusy || m_ClassicWake || m_CoopRequest || m_HintMode || CoopActive(); }
	bool QuadPenActive() const { return m_QuadPen; }
	void ToggleQuadPen();
	void ToggleGoresBrush();
	bool PlayTogether() const;
	void TestMap();

private:
	CEditor *m_pEditor = nullptr;
	bool m_ClassicKog = false;
	bool m_ClassicWake = false;
	bool m_PrefabsRequest = false;
	bool ClassicExora(CUIRect View);
	bool m_ClassicBusy = false;
	void RenderPanels(bool Gui, bool Dock, bool Classic);
	void RenderClassicMenu();
	bool RenderKogTools(CUIRect *pView = nullptr);
	CImGuiBackend m_Gui;
	bool m_WantsMouse = false;
	bool m_Typing = false;
	// while an ImGui text field is active, a dummy line input is active too: the editor checks
	// CLineInput::GetActiveInput() before every hotkey, so typing a name does not paint or switch tools
	CLineInputBuffered<64> m_TypingInput;
	float m_FontScale = 0.0f;
	int m_FontFamily = -1;

	// the panels in ImGui pixels, measured every frame
	float m_TopHeight = 0.0f;
	float m_LeftWidth = 0.0f;
	float m_RightWidth = 0.0f;
	float m_SplitDrag = 0.0f; // the part of a pixel the panel edge was dragged
	// dragging a number: the mouse stays where it is, only the value moves (like Blender)
	bool m_DragThisFrame = false;
	bool m_HoldMouse = false;
	vec2 m_HeldOffset = vec2(0.0f, 0.0f);
	bool HoldMouseWhileDragging(bool Changed = false);
	void RenderPanelSplitters();
	float m_StatusHeight = 0.0f;
	// the map view between the panels in editor UI units
	CUIRect m_View = {0.0f, 0.0f, 0.0f, 0.0f};
	CUIRect m_Dock = {0.0f, 0.0f, 0.0f, 0.0f};

	// the properties panel: one capture of a classic property popup per kind
	enum
	{
		CAPTURE_QUAD = 0,
		CAPTURE_POINT,
		CAPTURE_SOURCE,
		CAPTURE_BRUSH, // the numbers of the teleporter, switch, speedup and tune brushes
		CAPTURE_LAYER,
		CAPTURE_GROUP,
		CAPTURE_EVENT, // the buttons of the event popup (unsaved changes, warnings)
		NUM_CAPTURES,
	};
	struct SCaptureState
	{
		SXcCapture m_Result; // what the popup recorded this frame
		int m_PendingCall = -1;
		int m_PendingProp = -1;
		int m_PendingValue = 0;
		EEditState m_PendingState = EEditState::NONE;
		const void *m_pPendingButton = nullptr;
		// a drag in progress: which property, so it ends with EEditState::END
		int m_EditingCall = -1;
		int m_EditingProp = -1;
		int m_EditingValue = 0;
	};
	SCaptureState m_aCaptures[NUM_CAPTURES];
	float m_CardInnerWidth = 0.0f; // the width inside the card that is drawn
	const void *m_pLastQuads = nullptr;
	const void *m_pLastBrushLayer = nullptr; // the quad popup color is taken from the quad when the selection changes
	CUi::EPopupMenuFunctionResult RunCapture(int Kind, CUi::FPopupMenuFunction pfnPopup, void *pContext, bool Active = true);
	void SetPending(int Kind, int Call, int Prop, int Value, EEditState State);
	void RenderCaptureCard(int Kind, const char *pId, const char *pTitle, const char *pSubtitle, int SkipButtons = 0);
	void RenderProp(int Kind, int Call, int Index, const SXcCapturedProp &Prop, float LabelWidth);
	// the tile under the mouse (stays on the last tile while the mouse is over the panels)
	int m_InspectX = -1;
	int m_InspectY = -1;
	void RenderInspector(const std::shared_ptr<class CLayerTiles> &pLayer);

public:
	// prefabs: tile layers of the brush saved in xclient/prefabs (xeditor_prefabs.cpp)
	struct SPrefabTile
	{
		int m_Index = 0;
		int m_Flags = 0;
		int m_aExtra[4] = {}; // the data of the tele, switch, speedup or tune tile
	};
	struct SPrefabLayer
	{
		std::string m_Kind; // tiles, game, front, tele, switch, speedup, tune
		int m_Width = 0;
		int m_Height = 0;
		CColor m_Color;
		std::string m_Image; // the name of the picture, found again by name in the map
		std::vector<SPrefabTile> m_vTiles;
	};
	struct SPrefab
	{
		std::string m_Name;
		std::vector<SPrefabLayer> m_vLayers;
		// a small picture made once when the prefab is read: the tile index of each block, 0 is empty
		int m_PreviewWidth = 0;
		int m_PreviewHeight = 0;
		std::vector<int> m_vPreview;
		std::vector<bool> m_vPreviewGame;
	};

private:
	std::vector<SPrefab> m_vPrefabs;
	bool m_PrefabsScanned = false;
	bool m_ShowPrefabs = false;
	char m_aPrefabName[64] = {};
	void ScanPrefabs();
	bool ReadPrefab(SPrefab &Prefab);
	bool SavePrefab(const char *pName);
	void UsePrefab(const SPrefab &Prefab);

	// dragging a layer or a group in the tree: a card follows the mouse, the rows part where it will land
	enum
	{
		DRAG_NONE = 0,
		DRAG_LAYER,
		DRAG_GROUP,
	};
	int m_DragKind = DRAG_NONE;
	int m_DragGroup = -1;
	int m_DragLayer = -1;
	bool m_DragEntities = false; // game layers stay in the game group
	ImVec2 m_DragGrab = {}; // where the row was taken, from its corner
	ImVec2 m_DragGhost = {}; // the card, smoothed
	float m_DragTime = 0.0f;
	int m_DropGroup = -1; // where it lands: before layer m_DropIndex of m_DropGroup (a group drag: before group m_DropGroup)
	int m_DropIndex = -1;
	std::string m_DragLabel;
	const char *m_pDragIcon = nullptr;
	ImVec4 m_DragIconColor = {};
	bool DropIsNoOp() const;

	// layers panel state
	int m_RenameGroup = -1;
	int m_RenameLayer = -1;
	char m_aRename[16] = {};
	bool m_RenameFocus = false;
	char m_aLayerFilter[32] = {};
	bool m_ShowProperties = true;

	float Scale() const;
	float UiToPixels() const; // editor UI units -> ImGui pixels
	void UpdateFonts();
	void HandleTyping();

	void RenderTopBar();
	float RenderMenus(float x, float y); // returns where the menus end
	void RenderMapTabs(float x0, float x1, float y);
	int m_SwitchToMap = -1; // a tab clicked, switched at the start of the next frame
	int m_CloseMap = -1;

public:
	// the shown map changed (CEditor::Reset): drop what points into the old one
	void ForgetMap();
	bool DoQuadPen(vec2 WorldPos);

private:
	void RenderLeftPanel();
	void RenderLayersTree();
	void RenderPrefabsPanel();
	void RenderImagesPanel();
	void RenderSoundsPanel();
	void RenderRightPanel();
	void RenderCapsule();
	void RenderStatusBar();
	void RenderDockFrame();
	// Ctrl+K: every command of the editor by its name, like in Figma
	void RenderPalette();
	// map details: author, version, credits, license
	void RenderMapDetails();
	bool m_MapDetailsRequest = false;
	// open / save / add an image or a sound: the classic file browser in the new style
	void RenderFileDialog();
	bool m_FileDialogShown = false;
	bool m_FileFocus = false;
	char m_aFileFilter[IO_MAX_PATH_LENGTH] = {};
	char m_aFileName[IO_MAX_PATH_LENGTH] = {};
	// several images or sounds picked with Ctrl (Shift: a range) and added at once
	std::vector<std::string> m_vFileMulti;
	std::string m_FileMultiPath; // the folder they are in: another folder starts over
	int m_FileMultiAnchor = -1;
	// the new folder and delete cards over the file dialog
	enum
	{
		FILESUB_NONE = 0,
		FILESUB_NEW_FOLDER,
		FILESUB_DELETE,
		FILESUB_OVERWRITE,
	};
	int m_FileSub = FILESUB_NONE;
	bool m_FileSubFocus = false;
	char m_aNewFolder[128] = {};
	char m_aFileDelete[IO_MAX_PATH_LENGTH] = {};
	bool m_FileDeleteIsDir = false;
	void RenderFileSubDialog();

	// questions and warnings of the editor (unsaved changes, remove a used image...) and error messages
	bool m_EventOpen = false;
	bool m_EventCloseAfterPress = false;
	struct SMessage
	{
		std::string m_Text;
		std::string m_Title;
	};
	std::vector<SMessage> m_vMessages;
	void RenderEventDialog();
	void RenderMessages();
	bool DialogOpen() const { return m_EventOpen || !m_vMessages.empty(); }

	// the docks under the map: server settings and history (the envelopes stay classic until the timeline)
	char m_aSettingInput[256] = {};
	bool m_SettingFocus = false;
	bool m_SettingTyping = false;
	bool m_SettingsDockOpen = false; // the field gets the keyboard when the dock opens
	bool BeginDock(const char *pId, int ExtraEditor, ImVec2 &Min, ImVec2 &Max);
	void RenderServerSettingsDock();
	void RenderHistoryDock();
	// the envelopes as a timeline (xeditor_envelopes.cpp)
	std::shared_ptr<class CEnvelope> m_pEnvLast;
	int m_EnvSelPoint = -1;
	float m_EnvScroll = 0.0f; // the first second shown
	float m_EnvView = 5.0f; // how many seconds are shown
	float m_EnvValuePan = 0.0f; // the graph moved up or down with the held wheel
	bool m_EnvPanning = false;
	void PanEnvelopeView(ImVec2 AreaMin, ImVec2 AreaMax, float TrackWidth, float GraphHeight);
	bool m_EnvDragging = false;
	CFixedTime m_EnvDragOld;
	int m_EnvValueOld = 0;
	int m_EnvRename = -1;
	bool m_EnvRenameFocus = false;
	char m_aEnvRename[32] = {};
	void RenderEnvelopesDock();
	// experimental: one graph with bezier handles, like the graph editor of After Effects (xc_editor_env_curves)
	int m_EnvGraphChannel = 0;
	float m_EnvGraphLow = 0.0f;
	float m_EnvGraphHigh = 1.0f;
	enum
	{
		ENVDRAG_NONE = 0,
		ENVDRAG_KEY,
		ENVDRAG_IN,
		ENVDRAG_OUT,
	};
	int m_EnvGraphDrag = ENVDRAG_NONE;
	int m_EnvGraphDragPoint = -1;
	CFixedTime m_aEnvGraphOldTime[2];
	int m_aEnvGraphOldValue[2] = {};
	void RenderEnvelopeGraph(const std::shared_ptr<class CEnvelope> &pEnv, int EnvIndex, float Width, float Height, float Now);
	void SetEnvelopeCurve(const std::shared_ptr<class CEnvelope> &pEnv, int EnvIndex, int Point, int Curve);
	bool m_PaletteOpen = false;
	bool m_PaletteFocus = false;
	char m_aPaletteSearch[64] = {};
	int m_PaletteSelected = 0;

	// the picture card with the color correction (xeditor_images.cpp)
	const class CEditorImage *m_pAdjustImage = nullptr;
	int m_aAdjust[4] = {}; // brightness, contrast, saturation in -100..100, hue in degrees
	std::vector<uint8_t> m_vAdjustBackup; // the pixels before the last apply, for one undo
	IGraphics::CTextureHandle m_ImagePreview;
	void RenderImageCard();
	void AdjustPixels(uint8_t *pData, size_t NumPixels) const;
	void UpdateImagePreview(const class CEditorImage *pImage);
	void ReloadImageTexture(class CEditorImage *pImage);

	// editing one map together (xeditor_coop.cpp, the window in xeditor_coop_ui.cpp)
	CXcCoop m_Coop;
	CXcLiveEdit m_Live;
	bool m_CoopRequest = false;
	char m_aCoopPort[8] = {};
	char m_aCoopAddress[128] = {};
	char m_aCoopError[160] = {};
	void RenderCoop();
	void RenderCoopCursors();
	void RenderCoopTees();

	// the bot of the map generator: finds a way from the spawn to the finish on the real physics
	std::shared_ptr<XcSolver::CJob> m_pSolveJob;
	std::vector<vec2> m_vSolvePath;
	bool m_SolveFound = false;
	XcSolver::SResult m_SolveResult; // the last result: heat map, room along the way, tower spots
	bool m_ShowHeat = false;
	// tower skips: after each run a second search in the background, allowed to stand on frozen tees in freeze
	// pits; where its way did, a tower skip (only shown when asked for)
	std::shared_ptr<XcSolver::CJob> m_pTowerJob;
	std::vector<vec2> m_vTowerSpots;
	bool m_ShowTowers = false;
	std::vector<float> m_vSolveHeat; // the heat map: per point of the way, 0 the easiest of this map, 1 the hardest
	char m_aSolveSummary[160] = ""; // the time of the last run, shown over the map while its way is shown
	bool m_SolveIdeal = false; // the running search is the ideal (not human) run
	int m_SolveHumanTicks = -1; // the time of the last finished human-like run, to compare with the ideal one
	// help for the bot: points the way passes in order, set by clicks while the mode is on
	std::vector<vec2> m_vSolveHints;
	std::string m_SolveMapKey; // the map the hints and the result belong to: another map clears them
	char m_aSolveMap[128] = ""; // the name of the map the running search is on, for its log
	bool m_HintMode = false;
	void RenderSolveHints();
	// the ideal route: through the hints without physics, a dot flies along it
	void StartIdealRoute();
	void RenderIdealRoute();
	XcSolver::SRoute m_IdealRoute;
	float m_IdealRouteStart = 0.0f;
	void RenderSolveHeat();
	std::shared_ptr<XcSolver::CJob> StartJob(int TowerDepth, bool Forgiving, bool Ideal);
	void StartSolve(bool Forgiving = false, bool Ideal = false);
	void UpdateSolve();
	void RenderSolvePath();

public:
	CXcLiveEdit &Live() { return m_Live; }
	void RenderInGame(); // playing together: the cursors of the friends in the world

private:
	void UpdateCoop();

	// tune zones: every parameter of a zone with an explanation next to it (xeditor_tune.cpp)
	bool m_TuneRequest = false;
	double m_TuneOpenTime = 0.0;
	bool m_TypingLastFrame = false; // Esc that ended typing must not close the editor
	int m_TuneZone = 1;
	int m_TuneMessagesZone = -1; // the zone the message fields were filled for
	char m_aTuneFilter[32] = {};
	char m_aTuneEnter[128] = {};
	char m_aTuneLeave[128] = {};
	void RenderTuneZones();
	void RenderTuneSummary(); // the zone of the brush in the properties of the tune layer
	int FindTuneSetting(int Zone, const char *pName, float *pValue) const;
	int FindTuneMessage(int Zone, bool Enter, char *pMessage, int MessageSize) const;
	void SetTuneCommand(int Index, const char *pCommand);
	void SetTuneParam(int Zone, const char *pName, const float *pValue); // nullptr: back to the default
	void SetTuneMessage(int Zone, bool Enter, const char *pMessage);
	void PaintTuneZone(int Zone);

	// the automapper builder: rules for a tileset made with the mouse (xeditor_automap.cpp)
	struct SAutomapBuilder;
	std::shared_ptr<SAutomapBuilder> m_pAutomap;
	bool m_AutomapRequest = false;
	void RenderAutomapBuilder();
	void SaveAutomapRules(const XcAutomap::SConfig *pConfig); // the wizard's set, or null: the file as edited by hand
	void GuessAutomapRoles();
	void RenderAutomapRules(unsigned long long Texture, float LeftW, float MidW, float BodyH, float Gap);

	// the editor wiki (xeditor_wiki.cpp)
	bool m_WikiRequest = false;
	int m_WikiPage = 0;
	bool m_WikiScrollTop = false;
	char m_aWikiSearch[64] = "";
	void RenderWiki();

	// "Make 3D": depth for every player from parallax copies of a layer (xeditor_depth.cpp)
	bool m_DepthRequest = false;
	bool m_TreeScrollToSelection = false; // the layer was picked on the map: the tree shows it
	int m_DepthLevels = 6;
	int m_DepthStep = 1;
	int m_DepthDark = 10;
	int m_DepthPiece = 1;
	void RenderDepthDialog();

	void OpenArtImport(bool Quad);
	bool m_QuadPen = false;
	std::weak_ptr<class CLayer> m_pPenLayer;
	std::vector<vec2> m_vPenPoints;
	void MakeDepth(int Levels, int Step, int Dark, int Piece);

public:
	void OpenDepthDialog();
	void OpenWiki(const char *pPageId = nullptr);
	void OpenAutomapBuilder(int Image);
	void OpenAutomapBuilderForSelection(); // the picture of the selected tile layer, else the selected picture

private:
	// map themes: a background group with a gradient (xeditor_images.cpp)
	bool m_ThemesRequest = false;
	void RenderThemes();
	void AddThemeBackground(int Theme);

	// small widgets in the editor style
	bool IconButton(const char *pId, const char *pIcon, const char *pTooltip, bool Active = false, bool Enabled = true, float Size = 0.0f);
	bool QuickActionItem(class CQuickAction &Action, const char *pLabel = nullptr, const char *pShortcut = nullptr);
};

#endif
