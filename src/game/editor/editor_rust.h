#ifndef GAME_EDITOR_EDITOR_RUST_H
#define GAME_EDITOR_EDITOR_RUST_H

// XClient: synchronous ABI of src/engine/shared/editor. Map buffers and
// callback contexts belong to C++ and must not escape the call.
#include <game/mapitems.h>

#include <cstddef>
#include <cstdint>

static_assert(sizeof(CTile) == 4 && offsetof(CTile, m_Flags) == 1);
static_assert(sizeof(CQuad) == 38 * sizeof(int32_t) && offsetof(CQuad, m_aColors) == 40 && offsetof(CQuad, m_aTexcoords) == 104 && offsetof(CQuad, m_PosEnv) == 136);
static_assert(TILEFLAG_XFLIP == 1 && TILEFLAG_YFLIP == 2 && TILEFLAG_ROTATE == 8);

extern "C"
{
	void xc_quad_art(const uint8_t *pPixels, size_t Width, size_t Height, size_t Step, int Scale, bool Optimize, bool Center, void *pContext, void (*pEmit)(void *, const CQuad *, size_t));
	void xc_transform_quads(CQuad *pQuads, size_t Count, uint8_t Op, float Sin, float Cos);

	void xc_shift(void *pData, size_t Width, size_t Height, size_t Stride, int Direction, size_t Amount);
	void xc_resize(const void *pSource, size_t Width, size_t Height, void *pTarget, size_t NewWidth, size_t NewHeight, size_t Stride);
	void xc_transform_grid(void *pData, size_t Width, size_t Height, size_t Stride, uint8_t Op, const uint8_t *pRotation, bool Speedup);

	static_assert(TILE_THROUGH_CUT == 5 && TILE_AIR == 0 && TILE_FREEZE == 9 && TILE_SOLID == 1);
	void xc_paint(void *pContext, int W, int H, int X, int Y, int Width, int Height, int BrushW, int BrushH, bool Empty, bool Destructive, bool Gores,
		uint8_t (*pRead)(void *, int, int, int), void (*pWrite)(void *, int, int, int, int, int));

	void *xc_history_new(void (*pRelease)(void *));
	void xc_history_free(void *pHistory);
	void xc_history_clear(void *pHistory);
	size_t xc_history_count(void *pHistory, bool Redo);
	void *xc_history_at(void *pHistory, bool Redo, size_t Index);
	void xc_history_push(void *pHistory, void *pAction, int Limit);
	void *xc_history_step(void *pHistory, bool Redo);

	struct SXcMatch
	{
		int m_Id, m_Flag, m_Test;
	};
	struct SXcCondition
	{
		int m_X, m_Y, m_Mode;
		size_t m_First, m_Count;
	};
	struct SXcModulo
	{
		int m_X, m_Y, m_OffsetX, m_OffsetY;
	};
	struct SXcRule
	{
		int m_Id, m_Flag, m_SkipEmpty, m_SkipFull;
		float m_Probability;
		size_t m_First, m_Count, m_FirstMod, m_NumMod;
	};
	void xc_automap(CTile *pTiles, int Width, int Height, const CTile *pGame, int GameWidth, int GameHeight, int Filter, bool Copy, unsigned Seed, unsigned Run, int OffsetX, int OffsetY,
		const SXcRule *pRules, size_t Rules, const SXcCondition *pConditions, size_t Conditions, const SXcMatch *pMatches, size_t Matches, const SXcModulo *pMods, size_t Mods, uint8_t *pTouched);

	struct SXcGrid
	{
		uint8_t *m_pTiles, *m_pExtra, *m_pOldTiles, *m_pOldExtra;
		size_t m_Cells, m_Extra;
	};
	bool xc_diff(const SXcGrid *pGrid, size_t Width, int Group, int Layer, void *pContext, void (*pAppend)(void *, const uint8_t *, size_t));
	bool xc_apply_run(const SXcGrid *pGrid, size_t Start, size_t Count, const uint8_t *pData, size_t Size);
}
#endif
