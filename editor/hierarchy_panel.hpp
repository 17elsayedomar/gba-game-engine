#pragma once
// =============================================================================
// HierarchyPanel: the scene's objects as a tree (children under their parent),
// in the order they are stored, which is also the order of their GBA sprite
// entries. Click selects; double-click (or F2) renames.
// =============================================================================

#include <QWidget>

#include <string>

class EditorState;
class QTreeWidget;
class QTreeWidgetItem;

class HierarchyPanel : public QWidget {
    Q_OBJECT
public:
    explicit HierarchyPanel(EditorState* state, QWidget* parent = nullptr);

signals:
    void createRequested();
    void deleteRequested();

private:
    void rebuild();
    void syncSelection();

    EditorState* state_;
    QTreeWidget* tree_;
    std::string shape_;  // IDs, names and parents last shown; rebuild only when it changes
    bool updating_ = false;
};
