#ifndef GAME_EDITOR_EDITOR_HISTORY_H
#define GAME_EDITOR_EDITOR_HISTORY_H

#include "editor_action.h"

#include <game/client/ui_listbox.h>
#include <game/editor/map_object.h>

#include <cstddef>
#include <memory>
#include <vector>

class CEditorHistory : public CMapObject
{
public:
	explicit CEditorHistory(CEditorMap *pMap);
	~CEditorHistory() override;
	CEditorHistory(const CEditorHistory &) = delete;
	CEditorHistory &operator=(const CEditorHistory &) = delete;

	void RecordAction(const std::shared_ptr<IEditorAction> &pAction);
	void RecordAction(const std::shared_ptr<IEditorAction> &pAction, const char *pDisplay);
	void Execute(const std::shared_ptr<IEditorAction> &pAction, const char *pDisplay = nullptr);

	bool Undo();
	bool Redo();

	void Clear();
	bool CanUndo() const { return Count(false) != 0; }
	bool CanRedo() const { return Count(true) != 0; }

	void BeginBulk();
	void EndBulk(const char *pDisplay = nullptr);
	void EndBulk(int DisplayToUse);

	size_t Count(bool Redo) const;
	const std::shared_ptr<IEditorAction> &Action(bool Redo, size_t Index) const;

private:
	void *m_pHistory; // XClient: Rust owns both stacks.
	std::vector<std::shared_ptr<IEditorAction>> m_vpBulkActions;
	bool m_IsBulk = false;
};

enum class EHistoryType
{
	EDITOR,
	ENVELOPE,
	SERVER_SETTINGS,
};

class CEditorHistoryUiState
{
public:
	EHistoryType m_HistoryType = EHistoryType::EDITOR;
	CListBox m_aListBoxes[(int)EHistoryType::SERVER_SETTINGS + 1];
	int m_aSelectedActionIndices[(int)EHistoryType::SERVER_SETTINGS + 1] = {0};
	const char m_aHistoryTypeButtonIds[(int)EHistoryType::SERVER_SETTINGS + 1] = {0};
	const char m_DeleteButtonId = 0;
	const char m_BaseActionButtonId = 0;
};

#endif
