#pragma once
// =============================================================================
// ResourcesPanel: how much of the GBA's sprite hardware the scene uses.
// The numbers come from the same planning the code generator does, so they
// are what the built game will use. Refreshed shortly after each change.
// =============================================================================

#include <QWidget>

class EditorState;
class QLabel;
class QProgressBar;
class QTimer;

class ResourcesPanel : public QWidget {
    Q_OBJECT
public:
    explicit ResourcesPanel(EditorState* state, QWidget* parent = nullptr);

private:
    void refresh();

    EditorState* state_;
    QProgressBar* sprites_;
    QProgressBar* tiles_;
    QProgressBar* banks_;
    QLabel* status_;
    QTimer* timer_;
};
