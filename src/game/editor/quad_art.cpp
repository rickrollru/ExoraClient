#include <game/client/components/xclient/editor/image_tools.h>
#include "quad_art.h"

#include "editor.h"
#include "editor_actions.h"
#include "editor_rust.h" // XClient

#include <base/fs.h>
#include <base/str.h>

#include <game/editor/mapitems/image.h>

#include <algorithm>
#include <array>
#include <map>
#include <vector>

void CEditorMap::AddQuadArt(CImageInfo &&Image, const CQuadArtParameters &Parameters, bool IgnoreHistory)
{
	if(!Image.m_pData || Image.m_Format != CImageInfo::FORMAT_RGBA || Parameters.m_ImagePixelSize <= 0 || Parameters.m_QuadPixelSize <= 0)
		return;
	char aQuadArtName[IO_MAX_PATH_LENGTH];
	fs_split_file_extension(fs_filename(Parameters.m_aFilename), aQuadArtName, sizeof(aQuadArtName));

	std::shared_ptr<CLayerGroup> pGroup = NewGroup();
	str_copy(pGroup->m_aName, aQuadArtName);
	pGroup->m_UseClipping = true;
	pGroup->m_ClipX = -1;
	pGroup->m_ClipY = -1;
	pGroup->m_ClipH = std::ceil(Image.m_Height * 1.f * Parameters.m_QuadPixelSize / Parameters.m_ImagePixelSize) + 2;
	pGroup->m_ClipW = std::ceil(Image.m_Width * 1.f * Parameters.m_QuadPixelSize / Parameters.m_ImagePixelSize) + 2;

	// XClient: consume batches immediately instead of copying a second full layer.
	struct SImport
	{
		CEditorMap *m_pMap;
		CLayerGroup *m_pGroup;
		std::map<std::array<int, 4>, std::shared_ptr<CLayerQuads>> m_Layers;
	} Import{this, pGroup.get(), {}};
	xc_quad_art(Image.m_pData, Image.m_Width, Image.m_Height, Parameters.m_ImagePixelSize, Parameters.m_QuadPixelSize, Parameters.m_Optimize, Parameters.m_Centralize, &Import,
		[](void *pContext, const CQuad *pQuads, size_t Count) {
			auto &Out = *static_cast<SImport *>(pContext);
			for(size_t i = 0; i < Count; ++i)
			{
				const CQuad &Quad = pQuads[i];
				const CColor &Color = Quad.m_aColors[0];
				const std::array<int, 4> Key = {Color.r, Color.g, Color.b, Color.a};
				auto [It, Inserted] = Out.m_Layers.try_emplace(Key);
				if(Inserted)
				{
					auto pLayer = std::make_shared<CLayerQuads>(Out.m_pMap);
					if(Color.a == 255)
						str_format(pLayer->m_aName, sizeof(pLayer->m_aName), "#%02X%02X%02X", (unsigned)Color.r, (unsigned)Color.g, (unsigned)Color.b);
					else
						str_format(pLayer->m_aName, sizeof(pLayer->m_aName), "#%02X%02X%02X%02X", (unsigned)Color.r, (unsigned)Color.g, (unsigned)Color.b, (unsigned)Color.a);
					pLayer->m_Flags |= LAYERFLAG_DETAIL;
					Out.m_pGroup->AddLayer(pLayer);
					It->second = std::move(pLayer);
				}
				It->second->m_vQuads.push_back(Quad);
			}
		});
	Image.Free();

	if(!IgnoreHistory)
		m_EditorHistory.RecordAction(std::make_shared<CEditorActionQuadArt>(this, pGroup));

	OnModify();
}

bool CEditor::CallbackAddQuadArt(const char *pFilepath, int StorageType, void *pUser)
{
	CEditor *pEditor = (CEditor *)pUser;

	pEditor->m_QuadArtParameters.m_ImagePixelSize = 1;
	pEditor->m_QuadArtParameters.m_QuadPixelSize = 4;
	pEditor->m_QuadArtParameters.m_Optimize = true;
	pEditor->m_QuadArtParameters.m_Centralize = false;

	if(!XcImageTools::LoadAnyImage(pEditor->Storage(), pFilepath, StorageType, pEditor->m_QuadArtImageInfo))
	{
		pEditor->ShowFileDialogError("Failed to load image from file '%s'.", pFilepath);
		return false;
	}

	str_copy(pEditor->m_QuadArtParameters.m_aFilename, pFilepath);

	CUIRect View = *(pEditor->Ui()->Screen());

	static SPopupMenuId s_PopupQuadArtId;
	constexpr float PopupWidth = 400.0f;
	constexpr float PopupHeight = 120.0f;
	pEditor->Ui()->DoPopupMenu(&s_PopupQuadArtId, View.w / 2.0f - PopupWidth / 2.0f, View.h / 2.0f - PopupHeight / 2.0f, PopupWidth, PopupHeight, pEditor, PopupQuadArt);
	return false;
}

CUi::EPopupMenuFunctionResult CEditor::PopupQuadArt(void *pContext, CUIRect View, bool Active)
{
	CEditor *pEditor = static_cast<CEditor *>(pContext);

	enum
	{
		PROP_IMAGE_PIXELSIZE = 0,
		PROP_QUAD_PIXELSIZE,
		PROP_OPTIMIZE,
		PROP_CENTRALIZE,
		NUM_PROPS,
	};

	CProperty aProps[] = {
		{"Image pixelsize", pEditor->m_QuadArtParameters.m_ImagePixelSize, PROPTYPE_INT, 1, 1024},
		{"Quad pixelsize", pEditor->m_QuadArtParameters.m_QuadPixelSize, PROPTYPE_INT, 1, 1024},
		{"Optimize", pEditor->m_QuadArtParameters.m_Optimize, PROPTYPE_BOOL, false, true},
		{"Centralize", pEditor->m_QuadArtParameters.m_Centralize, PROPTYPE_BOOL, false, true},
		{nullptr},
	};

	static int s_aIds[NUM_PROPS] = {0};
	int NewVal = 0;

	// Title
	CUIRect Label;
	View.HSplitTop(20.0f, &Label, &View);
	pEditor->Ui()->DoLabel(&Label, "Configure quad art", 20.0f, TEXTALIGN_MC);
	View.HSplitTop(10.0f, nullptr, &View);

	// Properties
	int Prop = pEditor->DoProperties(&View, aProps, s_aIds, &NewVal);

	if(Prop == PROP_IMAGE_PIXELSIZE)
	{
		pEditor->m_QuadArtParameters.m_ImagePixelSize = NewVal;
	}
	else if(Prop == PROP_QUAD_PIXELSIZE)
	{
		pEditor->m_QuadArtParameters.m_QuadPixelSize = NewVal;
	}
	else if(Prop == PROP_OPTIMIZE)
	{
		pEditor->m_QuadArtParameters.m_Optimize = (bool)NewVal;
	}
	else if(Prop == PROP_CENTRALIZE)
	{
		pEditor->m_QuadArtParameters.m_Centralize = (bool)NewVal;
	}

	// Buttons
	CUIRect BottomBar, Left, Right;
	View.HSplitBottom(20.f, &View, &BottomBar);
	BottomBar.VSplitLeft(110.f, &Left, &BottomBar);

	static int s_Cancel;
	if(pEditor->DoButton_Editor(&s_Cancel, "Cancel", 0, &Left, BUTTONFLAG_LEFT, nullptr))
	{
		pEditor->m_QuadArtImageInfo.Free();
		return CUi::POPUP_CLOSE_CURRENT;
	}

	BottomBar.VSplitRight(110.f, &BottomBar, &Right);
	static int s_Confirm;
	constexpr int MaximumQuadThreshold = 100'000;
	if(pEditor->DoButton_Editor(&s_Confirm, "Confirm", 0, &Right, BUTTONFLAG_LEFT, nullptr))
	{
		size_t MaximumQuadNumber = (pEditor->m_QuadArtImageInfo.m_Width / pEditor->m_QuadArtParameters.m_ImagePixelSize) *
					   (pEditor->m_QuadArtImageInfo.m_Height / pEditor->m_QuadArtParameters.m_ImagePixelSize);
		if(MaximumQuadNumber > MaximumQuadThreshold)
		{
			pEditor->m_PopupEventType = CEditor::POPEVENT_QUAD_ART_BIG_IMAGE;
			pEditor->m_PopupEventActivated = true;
		}
		else
		{
			pEditor->Map()->AddQuadArt(std::move(pEditor->m_QuadArtImageInfo), pEditor->m_QuadArtParameters, false);
			pEditor->OnDialogClose();
		}
		return CUi::POPUP_CLOSE_CURRENT;
	}

	return CUi::POPUP_KEEP_OPEN;
}
