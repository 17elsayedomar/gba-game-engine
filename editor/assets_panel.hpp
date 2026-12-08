#pragma once
// =============================================================================
// AssetsPanel: the project's imported sprites, shown in their GBA colors.
// "Import PNG..." copies an image into assets/ (with its .meta file);
// double-click or "Add to Scene" creates an object showing that sprite.
// =============================================================================

#include <QWidget>

class EditorState;
class QListWidget;

class AssetsPanel : public QWidget {
    Q_OBJECT
public:
    explicit AssetsPanel(EditorState* state, QWidget* parent = nullptr);

public slots:
    void importDialog();

private:
    void rebuild();
    void addSelectedToScene();
    void unpackSelected();

    EditorState* state_;
    QListWidget* list_;
    size_t shownCount_ = 0;
};
