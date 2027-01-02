/* (c) Magnus Auvinen. See licence.txt in the root of the distribution for more information. */
/* If you are missing that file, acquire a complete release at teeworlds.com.                */
#ifndef ENGINE_EDITOR_H
#define ENGINE_EDITOR_H
#include "kernel.h"

class IEditor : public IInterface
{
	MACRO_INTERFACE("editor")
public:
	virtual void Init() = 0;
	virtual void OnUpdate() = 0;
	virtual void OnRender() = 0;
	virtual void OnActivate() = 0;
	virtual void OnWindowResize() = 0;
	virtual void OnClose() = 0;
	virtual bool HasUnsavedData() const = 0;
	virtual bool HandleMapDrop(const char *pFilename, int StorageType) = 0;
	virtual bool Load(const char *pFilename, int StorageType) = 0;
	virtual bool Save(const char *pFilename) = 0;
	virtual void UpdateMentions() = 0;
	virtual void ResetMentions() = 0;
	virtual void OnIngameMoved() = 0;
	virtual void ResetIngameMoved() = 0;
	virtual void XcBackgroundUpdate() {} // XClient: editing together keeps running while the editor is closed
	virtual bool XcBuildInput(int Key, bool Press) { return false; } // XClient: local map test
	virtual void XcRenderInGame() {} // XClient: playing together, the cursors of the friends in the world
};

extern IEditor *CreateEditor();
#endif
