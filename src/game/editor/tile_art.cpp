#include <game/client/components/xclient/editor/image_tools.h>
#include "editor.h"
#include "editor_actions.h"

#include <base/fs.h>
#include <base/str.h>

#include <game/editor/mapitems/image.h>

#include <array>

// XClient: the Rust image module returns sorted RGBA colors and one-based
// indices. Counting stops as soon as the map image limit would be exceeded.
extern "C" size_t xc_tile_palette(const uint8_t *pPixels, size_t Count, uint8_t *pColors, size_t Capacity, uint16_t *pIndices);

constexpr int NumTilesRow = 16;
constexpr int NumTilesColumn = 16;
constexpr int NumTiles = NumTilesRow * NumTilesColumn;
constexpr int TileSize = 64;

static constexpr size_t MAX_COLORS = 63 * (NumTiles - 1);
using TPalette = std::array<uint8_t, MAX_COLORS * 4>;

static size_t TilePalette(const CImageInfo &Image, TPalette &Colors, uint16_t *pIndices)
{
	if(!Image.m_pData || Image.m_Format != CImageInfo::FORMAT_RGBA)
		return MAX_COLORS + 1;
	return xc_tile_palette(Image.m_pData, Image.m_Width * Image.m_Height, Colors.data(), MAX_COLORS, pIndices);
}

static std::vector<std::array<ColorRGBA, NumTiles>> GroupColors(const std::vector<ColorRGBA> &vColors)
{
	std::vector<std::array<ColorRGBA, NumTiles>> vaColorGroups;

	for(size_t i = 0; i < vColors.size(); i += NumTiles - 1)
	{
		auto &Group = vaColorGroups.emplace_back();
		std::copy_n(vColors.begin() + i, std::min((size_t)NumTiles - 1, vColors.size() - i), Group.begin() + 1);
	}

	return vaColorGroups;
}

static void SetColorTile(CImageInfo &Image, int x, int y, ColorRGBA Color)
{
	for(int i = 0; i < TileSize; i++)
	{
		for(int j = 0; j < TileSize; j++)
			Image.SetPixelColor(x * TileSize + i, y * TileSize + j, Color);
	}
}

static CImageInfo ColorGroupToImage(const std::array<ColorRGBA, NumTiles> &aColorGroup)
{
	CImageInfo Image;
	Image.m_Width = NumTilesRow * TileSize;
	Image.m_Height = NumTilesColumn * TileSize;
	Image.m_Format = CImageInfo::FORMAT_RGBA;
	Image.Allocate();

	for(int y = 0; y < NumTilesColumn; y++)
	{
		for(int x = 0; x < NumTilesRow; x++)
		{
			int ColorIndex = x + NumTilesRow * y;
			SetColorTile(Image, x, y, aColorGroup[ColorIndex]);
		}
	}

	return Image;
}

static std::vector<CImageInfo> ColorGroupsToImages(const std::vector<std::array<ColorRGBA, NumTiles>> &vaColorGroups)
{
	std::vector<CImageInfo> vImages;
	vImages.reserve(vaColorGroups.size());
	for(const auto &ColorGroup : vaColorGroups)
		vImages.push_back(ColorGroupToImage(ColorGroup));

	return vImages;
}

static std::shared_ptr<CEditorImage> ImageInfoToEditorImage(CEditorMap *pMap, CImageInfo &Image, const char *pName)
{
	std::shared_ptr<CEditorImage> pEditorImage = std::make_shared<CEditorImage>(pMap);
	*pEditorImage = std::move(Image);

	pEditorImage->m_Texture = pMap->Editor()->Graphics()->LoadTextureRaw(*pEditorImage, pMap->Editor()->Graphics()->TextureLoadFlags(), pName);
	pEditorImage->m_External = 0;
	str_copy(pEditorImage->m_aName, pName);

	return pEditorImage;
}

static std::shared_ptr<CLayerTiles> AddLayerWithImage(CEditorMap *pMap, const std::shared_ptr<CLayerGroup> &pGroup, int Width, int Height, CImageInfo &Image, const char *pName)
{
	std::shared_ptr<CEditorImage> pEditorImage = ImageInfoToEditorImage(pMap, Image, pName);
	pMap->m_vpImages.push_back(pEditorImage);

	std::shared_ptr<CLayerTiles> pLayer = std::make_shared<CLayerTiles>(pMap, Width, Height);
	str_copy(pLayer->m_aName, pName);
	pLayer->m_Image = pMap->m_vpImages.size() - 1;
	pGroup->AddLayer(pLayer);

	return pLayer;
}

void CEditorMap::AddTileArt(CImageInfo &&Image, const char *pFilename, bool IgnoreHistory)
{
	// XClient: finish indexing before modifying the map, including on redo.
	TPalette Colors{};
	std::vector<uint16_t> vIndices(Image.m_Width * Image.m_Height);
	const size_t Count = TilePalette(Image, Colors, vIndices.data());
	if(m_vpImages.size() + (Count + NumTiles - 2) / (NumTiles - 1) >= 64)
	{
		Image.Free();
		Editor()->ShowFileDialogError("Too many colors for tile art.");
		return;
	}
	std::vector<ColorRGBA> vUniqueColors;
	vUniqueColors.reserve(Count);
	for(size_t i = 0; i < Count; ++i)
	{
		const uint8_t *p = &Colors[i * 4];
		vUniqueColors.emplace_back(p[0] / 255.0f, p[1] / 255.0f, p[2] / 255.0f, p[3] / 255.0f);
	}
	char aTileArtFilename[IO_MAX_PATH_LENGTH];
	fs_split_file_extension(fs_filename(pFilename), aTileArtFilename, sizeof(aTileArtFilename));

	std::shared_ptr<CLayerGroup> pGroup = NewGroup();
	str_copy(pGroup->m_aName, aTileArtFilename);

	int ImageCount = m_vpImages.size();

	auto vaColorGroups = GroupColors(vUniqueColors);
	auto vColorImages = ColorGroupsToImages(vaColorGroups);
	std::vector<std::shared_ptr<CLayerTiles>> vpLayers;
	char aImageName[IO_MAX_PATH_LENGTH];
	for(size_t i = 0; i < vColorImages.size(); i++)
	{
		str_format(aImageName, sizeof(aImageName), "%s %" PRIzu, aTileArtFilename, i + 1);
		vpLayers.push_back(AddLayerWithImage(this, pGroup, Image.m_Width, Image.m_Height, vColorImages[i], aImageName));
	}
	// New layers start empty. Write each non-transparent pixel just once.
	for(size_t i = 0; i < vIndices.size(); ++i)
	{
		if(!vIndices[i])
			continue;
		const int Index = vIndices[i] - 1;
		vpLayers[Index / (NumTiles - 1)]->m_pTiles[i].m_Index = 1 + Index % (NumTiles - 1);
	}
	auto IndexMap = SortImages();

	if(!IgnoreHistory)
	{
		m_EditorHistory.RecordAction(std::make_shared<CEditorActionTileArt>(this, ImageCount, pFilename, IndexMap));
	}

	Image.Free();
	OnModify();
}

void CEditor::TileArtCheckColors()
{
	// XClient: count only, without allocating per-pixel indices for the confirmation dialog.
	TPalette Colors{};
	const size_t NumColorGroups = (TilePalette(m_TileArtImageInfo, Colors, nullptr) + NumTiles - 2) / (NumTiles - 1);
	if(Map()->m_vpImages.size() + NumColorGroups >= 64)
	{
		m_PopupEventType = CEditor::POPEVENT_TILE_ART_TOO_MANY_COLORS;
		m_PopupEventActivated = true;
		m_TileArtImageInfo.Free();
	}
	else if(NumColorGroups > 1)
	{
		m_PopupEventType = CEditor::POPEVENT_TILE_ART_MANY_COLORS;
		m_PopupEventActivated = true;
	}
	else
	{
		Map()->AddTileArt(std::move(m_TileArtImageInfo), m_aTileArtFilename, false);
		OnDialogClose();
	}
}

bool CEditor::CallbackAddTileArt(const char *pFilepath, int StorageType, void *pUser)
{
	CEditor *pEditor = (CEditor *)pUser;

	if(!XcImageTools::LoadAnyImage(pEditor->Storage(), pFilepath, StorageType, pEditor->m_TileArtImageInfo))
	{
		pEditor->ShowFileDialogError("Failed to load image from file '%s'.", pFilepath);
		return false;
	}

	str_copy(pEditor->m_aTileArtFilename, pFilepath);
	if(pEditor->m_TileArtImageInfo.m_Width * pEditor->m_TileArtImageInfo.m_Height > 10'000)
	{
		pEditor->m_PopupEventType = CEditor::POPEVENT_TILE_ART_BIG_IMAGE;
		pEditor->m_PopupEventActivated = true;
		return false;
	}
	else
	{
		pEditor->TileArtCheckColors();
		return false;
	}
}
