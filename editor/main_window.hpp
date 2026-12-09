#pragma once
// =============================================================================
// MainWindow: menus, toolbar, the Scene viewport in the middle and the panels
// around it (Qt dock widgets: drag a panel's title bar to move it, or drop it
// on another panel to make tabs).
//
// The title shows the project and scene, with "*" when there are unsaved
// changes. Closing with unsaved changes asks first.
// =============================================================================

#include <QMainWindow>

#include <filesystem>

class EditorState;
class PlayController;
class SceneView;
class AssetsPanel;
class QAction;
class QLabel;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(EditorState* state, PlayController* play);

    bool openProject(const std::filesystem::path& folderOrFile);
    SceneView* sceneView() const { return sceneView_; }

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void buildMenus();
    void updateTitleAndActions();
    bool save();
    bool maybeSave();  // false = the user cancelled
    void newProjectDialog();
    void openProjectDialog();
    void exportSourceDialog();
    void createObject();
    void deleteSelected();

    EditorState* state_;
    PlayController* play_;
    SceneView* sceneView_;
    AssetsPanel* assets_;
    QLabel* zoomLabel_;
    QLabel* pixelLabel_;
    QAction* saveAction_ = nullptr;
    QAction* undoAction_ = nullptr;
    QAction* redoAction_ = nullptr;
    QAction* playAction_ = nullptr;
    QAction* deleteAction_ = nullptr;
    QList<QAction*> needsProject_;
};
