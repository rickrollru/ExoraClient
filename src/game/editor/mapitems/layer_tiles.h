#ifndef GAME_EDITOR_MAPITEMS_LAYER_TILES_H
#define GAME_EDITOR_MAPITEMS_LAYER_TILES_H

#include "layer.h"

#include <cstdint>
#include <memory>

#include <base/dbg.h>
#include <base/mem.h>

#include <game/editor/editor_rust.h> // XClient
#include <game/editor/editor_trackers.h>
#include <game/editor/enums.h>

#include <map>
#include <set>
#include <type_traits>

struct STileStateChange
{
	bool m_Changed;
	CTile m_Previous;
	CTile m_Current;
	bool m_PreviousGores = false;
	bool m_CurrentGores = false;
};

template<typename T>
using EditorTileStateChangeHistory = std::map<int, std::map<int, T>>;

/**
 * Represents a direction to shift a tile layer with the CLayerTiles::Shift function.
 * The underlying type is `int` as this is also used with the CEditor::DoPropertiesWithState function.
 */
enum class EShiftDirection : int
{
	LEFT,
	RIGHT,
	UP,
	DOWN,
};

class CIntRect
{
public:
	int x, y;
	int w, h;
};

class CLayerTiles : public CLayer
{
	std::unique_ptr<class CXcEditorMesh> m_pXcMesh; // XClient
	mutable uint64_t m_XcTileRevision = 1;
	uint64_t m_XcOverviewRevision = 0;
	bool m_XcSparseOverview = false;
	bool XcCanBufferOverview();

protected:
	// XClient: all tile grids, including the metadata of special layers,
	// share the same transformations and have identical dimensions.
	template<typename T>
	void ShiftImpl(T *pTiles, EShiftDirection Direction, int ShiftBy)
	{
		if(ShiftBy > 0)
			xc_shift(pTiles, m_Width, m_Height, sizeof(T), (int)Direction, ShiftBy);
	}
	template<typename T>
	void TransformImpl(T *pTiles, uint8_t Op, const uint8_t *pRotation = nullptr)
	{
		static_assert(sizeof(T) == 2 || sizeof(T) == 4 || sizeof(T) == 6);
		static_assert(sizeof(CSpeedupTile) == 6 && offsetof(CSpeedupTile, m_Angle) == 4);
		xc_transform_grid(pTiles, m_Width, m_Height, sizeof(T), Op, pRotation, std::is_same_v<T, CSpeedupTile>);
	}
	const uint8_t *RotationPolicy(bool Preserve = false) const;

public:
	// XClient: call after direct writes to the tile array as well as brush edits.
	const std::vector<int> *XcSparseCells();
	void XcTilesChanged() const { ++m_XcTileRevision; }
	uint64_t XcTileRevision() const { return m_XcTileRevision; }

	CLayerTiles(CEditorMap *pMap, int w, int h);
	CLayerTiles(CEditorMap *pMap, int w, int h, bool Clear); // XClient: map loading fills every cell
	CLayerTiles(const CLayerTiles &Other);
	~CLayerTiles() override;

	[[nodiscard]] virtual CTile GetTile(int x, int y) const;
	virtual void SetTile(int x, int y, CTile Tile);
	void SetTileIgnoreHistory(int x, int y, CTile Tile, bool GoresFreeze = false) const;
	bool IsGoresFreeze(int x, int y) const { return m_GoresFreeze.count({x, y}) != 0; }
	void PaintBrush(CLayerTiles *pBrush, int X, int Y, int Width, int Height, bool Empty, bool Fill);
	mutable std::set<std::pair<int, int>> m_GoresFreeze;

	virtual void Resize(int NewW, int NewH);
	virtual void Shift(EShiftDirection Direction);

	void MakePalette() const;
	void Render(const CEditorMap *pRenderMap) override;

	int ConvertX(float x) const;
	int ConvertY(float y) const;
	void Convert(CUIRect Rect, CIntRect *pOut) const;
	void Snap(CUIRect *pRect) const;
	void Clamp(CIntRect *pRect) const;

	bool IsEntitiesLayer() const override;

	[[nodiscard]] virtual bool IsEmpty() const;
	void BrushSelecting(CUIRect Rect) override;
	int BrushGrab(CLayerGroup *pBrush, CUIRect Rect) override;
	void FillSelection(bool Empty, CLayer *pBrush, CUIRect Rect) override;
	void FillGameTiles(EGameTileOp Fill);
	bool CanFillGameTiles() const;
	void BrushDraw(CLayer *pBrush, vec2 WorldPos) override;
	void BrushFlipX() override;
	void BrushFlipY() override;
	void BrushRotate(float Amount) override;

	std::shared_ptr<CLayer> Duplicate() const override;
	const char *TypeName() const override;

	virtual void ShowInfo();
	CUi::EPopupMenuFunctionResult RenderProperties(CUIRect *pToolbox) override;

	struct SCommonPropState
	{
		enum
		{
			MODIFIED_SIZE = 1 << 0,
			MODIFIED_COLOR = 1 << 1,
		};
		int m_Modified = 0;
		int m_Width = -1;
		int m_Height = -1;
		int m_Color = 0;
	};
	static CUi::EPopupMenuFunctionResult RenderCommonProperties(SCommonPropState &State, CEditorMap *pEditorMap, CUIRect *pToolbox, std::vector<std::shared_ptr<CLayerTiles>> &vpLayers, std::vector<int> &vLayerIndices);

	bool IsEnvelopeUsed(int EnvelopeIndex) const override;
	bool IsImageUsed(int ImageIndex) const override;

	void ModifyImageIndex(const FIndexModifyFunction &IndexModifyFunction) override;
	void ModifyEnvelopeIndex(const FIndexModifyFunction &IndexModifyFunction) override;

	void PrepareForSave();

	void GetSize(float *pWidth, float *pHeight) override
	{
		*pWidth = m_Width * 32.0f;
		*pHeight = m_Height * 32.0f;
	}

	void FlagModified(int x, int y, int w, int h);

	bool m_HasGame;
	int m_Image;
	int m_Width;
	int m_Height;
	CColor m_Color;
	int m_ColorEnv;
	int m_ColorEnvOffset;
	CTile *m_pTiles;

	// DDRace

	int m_FillGameTile = -1;
	bool m_LiveGameTiles = false;
	int m_AutomapperConfig;
	int m_AutomapperReference;
	int m_Seed;
	bool m_AutoAutomapper;
	bool m_HasTele;
	bool m_HasSpeedup;
	bool m_HasFront;
	bool m_HasSwitch;
	bool m_HasTune;
	char m_aFilename[IO_MAX_PATH_LENGTH];
	bool m_KnownTextModeLayer = false;
	bool m_RenderOverlays = true;

	EditorTileStateChangeHistory<STileStateChange> m_TilesHistory;
	virtual void ClearHistory() { m_TilesHistory.clear(); }

	static bool HasAutomapEffect(ETilesProp Prop);

protected:
	void RecordStateChange(int x, int y, CTile Previous, CTile Tile);

	void ShowPreventUnusedTilesWarning();

	friend class CAutomapper;
};

#endif
