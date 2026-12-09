#include "main_window.hpp"

#include <QApplication>
#include <QCloseEvent>
#include <QDockWidget>
#include <QFileDialog>
#include <QInputDialog>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QSettings>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>

#include "assets_panel.hpp"
#include "console_panel.hpp"
#include "editor_state.hpp"
#include "gbe/build/locations.hpp"
#include "gbe/codegen/project_ops.hpp"
#include "generated_code_panel.hpp"
#include "hierarchy_panel.hpp"
#include "inspector_panel.hpp"
#include "play_controller.hpp"
#include "resources_panel.hpp"
#include "scene_view.hpp"

using gbe::editor::Document;

namespace {

QDockWidget* addDock(QMainWindow* window, const QString& title, QWidget* content, Qt::DockWidgetArea area) {
    auto* dock = new QDockWidget(title, window);
    dock->setObjectName(title);  // lets Qt remember the layout (saveState)
    dock->setWidget(content);
    window->addDockWidget(area, dock);
    return dock;
}

}  // namespace

MainWindow::MainWindow(EditorState* state, PlayController* play)
    : state_(state), play_(play), sceneView_(new SceneView(state)), assets_(new AssetsPanel(state)),
      zoomLabel_(new QLabel), pixelLabel_(new QLabel) {
    setCentralWidget(sceneView_);
    setDockOptions(AnimatedDocks | AllowTabbedDocks | AllowNestedDocks);
    setTabPosition(Qt::AllDockWidgetAreas, QTabWidget::North);  // tabs on top (Omar's feedback)

    auto* hierarchy = new HierarchyPanel(state_);
    QDockWidget* hierarchyDock = addDock(this, "Hierarchy", hierarchy, Qt::LeftDockWidgetArea);
    QDockWidget* assetsDock = addDock(this, "Assets", assets_, Qt::LeftDockWidgetArea);
    splitDockWidget(hierarchyDock, assetsDock, Qt::Vertical);
    QDockWidget* inspectorDock = addDock(this, "Inspector", new InspectorPanel(state_), Qt::RightDockWidgetArea);
    QDockWidget* resourcesDock = addDock(this, "Resources", new ResourcesPanel(state_), Qt::RightDockWidgetArea);
    splitDockWidget(inspectorDock, resourcesDock, Qt::Vertical);
    QDockWidget* consoleDock = addDock(this, "Console", new ConsolePanel(state_), Qt::BottomDockWidgetArea);
    QDockWidget* generatedDock = addDock(this, "Generated code", new GeneratedCodePanel(state_), Qt::BottomDockWidgetArea);
    tabifyDockWidget(consoleDock, generatedDock);
    consoleDock->raise();  // keep Console on top; Generated code is one click away
    // Dock sizes only stick once the window has its final size.
    QTimer::singleShot(0, this, [=, this] {
        resizeDocks({hierarchyDock, inspectorDock}, {240, 300}, Qt::Horizontal);
        resizeDocks({consoleDock, resourcesDock}, {170, 130}, Qt::Vertical);
        sceneView_->centerOnScreen();  // also when no project is open
    });
    connect(hierarchy, &HierarchyPanel::createRequested, this, &MainWindow::createObject);
    connect(hierarchy, &HierarchyPanel::deleteRequested, this, &MainWindow::deleteSelected);

    buildMenus();
    hierarchy->addAction(deleteAction_);
    statusBar()->addPermanentWidget(pixelLabel_);
    statusBar()->addPermanentWidget(zoomLabel_);
    connect(sceneView_, &SceneView::zoomChanged, this, [this](int zoom) { zoomLabel_->setText(QString("Zoom %1x").arg(zoom)); });
    connect(sceneView_, &SceneView::hoveredPixel, this,
            [this](int x, int y) { pixelLabel_->setText(QString("Pixel (%1, %2)").arg(x).arg(y)); });
    zoomLabel_->setText(QString("Zoom %1x").arg(sceneView_->zoom()));

    connect(state_, &EditorState::documentChanged, this, &MainWindow::updateTitleAndActions);
    connect(state_, &EditorState::projectOpened, this, &MainWindow::updateTitleAndActions);
    connect(play_, &PlayController::busyChanged, this, [this](bool busy) {
        playAction_->setEnabled(!busy && state_->hasDocument());
        if (busy) statusBar()->showMessage("Building...");
    });
    connect(play_, &PlayController::finished, this, [this](bool ok, double seconds) {
        statusBar()->showMessage(ok ? QString("Running in mGBA (%1 s)").arg(seconds, 0, 'f', 1) : "Play failed, see Console",
                                 5000);
    });
    updateTitleAndActions();
    state_->log(LogLevel::Info, "Welcome. Open a project (File > Open Project) or create one (File > New Project).");
}

void MainWindow::buildMenus() {
    QMenu* file = menuBar()->addMenu("&File");
    file->addAction("&New Project...", this, &MainWindow::newProjectDialog);
    file->addAction("&Open Project...", QKeySequence::Open, this, &MainWindow::openProjectDialog);
    saveAction_ = file->addAction("&Save Scene", QKeySequence::Save, this, &MainWindow::save);
    file->addSeparator();
    QAction* import = file->addAction("&Import PNG...", assets_, &AssetsPanel::importDialog);
    QAction* exportSource = file->addAction("E&xport Source...");
    connect(exportSource, &QAction::triggered, this, &MainWindow::exportSourceDialog);
    file->addSeparator();
    file->addAction("E&xit", this, &QWidget::close);

    QMenu* edit = menuBar()->addMenu("&Edit");
    undoAction_ = edit->addAction("&Undo", QKeySequence::Undo, this, [this] {
        state_->apply([](Document& doc, gbe::Diagnostics&) { return doc.undo(); });
    });
    redoAction_ = edit->addAction("&Redo", this, [this] {
        state_->apply([](Document& doc, gbe::Diagnostics&) { return doc.redo(); });
    });
    redoAction_->setShortcuts({QKeySequence("Ctrl+Y"), QKeySequence("Ctrl+Shift+Z")});
    edit->addSeparator();
    QAction* create = edit->addAction("&Create GameObject", QKeySequence("Ctrl+Shift+N"), this, &MainWindow::createObject);
    QAction* del = edit->addAction("&Delete", QKeySequence::Delete, this, &MainWindow::deleteSelected);
    // Only while the Scene view or the Hierarchy has focus, so the Delete key
    // still deletes text in the Inspector's fields.
    del->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    sceneView_->addAction(del);
    deleteAction_ = del;

    QMenu* view = menuBar()->addMenu("&View");
    QAction* snap = view->addAction("&Snap to 8 px Grid");
    snap->setCheckable(true);
    snap->setShortcut(QKeySequence("G"));
    snap->setShortcutContext(Qt::WidgetShortcut);
    sceneView_->addAction(snap);
    connect(snap, &QAction::toggled, sceneView_, &SceneView::setSnapToGrid);
    QAction* hand = view->addAction("&Hand Tool (pan)");
    hand->setCheckable(true);
    hand->setShortcut(QKeySequence("H"));
    hand->setShortcutContext(Qt::WidgetShortcut);
    sceneView_->addAction(hand);
    connect(hand, &QAction::toggled, sceneView_, &SceneView::setHandTool);
    view->addAction("Zoom &In", QKeySequence::ZoomIn, this, [this] { sceneView_->zoomBy(1); });
    view->addAction("Zoom &Out", QKeySequence::ZoomOut, this, [this] { sceneView_->zoomBy(-1); });
    view->addAction("&Center on GBA Screen", this, [this] { sceneView_->centerOnScreen(); });
    view->addSeparator();
    for (QDockWidget* dock : findChildren<QDockWidget*>()) view->addAction(dock->toggleViewAction());

    QMenu* game = menuBar()->addMenu("&Game");
    playAction_ = game->addAction("&Play", QKeySequence("F5"), play_, &PlayController::play);
    playAction_->setToolTip("Generate, build and run in mGBA (F5)");

    QToolBar* bar = addToolBar("Main");
    bar->setObjectName("Main toolbar");
    bar->setMovable(false);
    bar->addAction(playAction_);
    bar->addSeparator();
    bar->addAction(undoAction_);
    bar->addAction(redoAction_);
    bar->addSeparator();
    bar->addAction(snap);
    bar->addAction(hand);

    needsProject_ = {saveAction_, import, exportSource, create, del, playAction_};
}

void MainWindow::updateTitleAndActions() {
    const bool open = state_->hasDocument();
    for (QAction* action : needsProject_) action->setEnabled(open);
    if (open && play_->isBusy()) playAction_->setEnabled(false);
    if (!open) {
        setWindowTitle("GBA Game Engine");
        undoAction_->setEnabled(false);
        redoAction_->setEnabled(false);
        return;
    }
    const Document& doc = state_->document();
    // "[*]" is where Qt shows the "*" for unsaved changes.
    setWindowTitle(QString("%1 - %2[*] - GBA Game Engine")
                       .arg(QString::fromStdString(doc.project().settings.name),
                            QString::fromStdString(doc.scene().path)));
    setWindowModified(doc.isModified());
    undoAction_->setEnabled(doc.canUndo());
    redoAction_->setEnabled(doc.canRedo());
    // The menu says what will be undone; the toolbar button keeps a short,
    // fixed label (setIconText) so the buttons after it don't jump around.
    undoAction_->setText(doc.canUndo() ? "&Undo " + QString::fromStdString(doc.undoText()) : "&Undo");
    redoAction_->setText(doc.canRedo() ? "&Redo " + QString::fromStdString(doc.redoText()) : "&Redo");
    undoAction_->setIconText("Undo");
    redoAction_->setIconText("Redo");
    undoAction_->setToolTip(undoAction_->text().remove('&'));
    redoAction_->setToolTip(redoAction_->text().remove('&'));
}

bool MainWindow::openProject(const std::filesystem::path& folderOrFile) {
    // Accept the project folder or the .gbeproj file inside it.
    std::error_code ec;
    const std::filesystem::path root =
        std::filesystem::is_regular_file(folderOrFile, ec) ? folderOrFile.parent_path() : folderOrFile;
    if (!maybeSave()) return false;
    if (!state_->openProject(root)) {
        statusBar()->showMessage("Could not open the project, see Console", 5000);
        return false;
    }
    QSettings().setValue("lastProject", QString::fromStdWString(root.wstring()));
    return true;
}

bool MainWindow::save() {
    if (!state_->hasDocument()) return false;
    gbe::Diagnostics diags;
    const bool ok = state_->document().save(diags);
    state_->report(diags);
    if (ok) {
        const QString path = QString::fromStdString(state_->document().scene().path);
        state_->log(LogLevel::Info, "Saved " + path);
        statusBar()->showMessage("Saved " + path, 4000);
    }
    updateTitleAndActions();
    return ok;
}

bool MainWindow::maybeSave() {
    if (!state_->hasDocument() || !state_->document().isModified()) return true;
    auto answer = QMessageBox::question(this, "Unsaved changes",
                                        "The scene has unsaved changes. Save them?",
                                        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (answer == QMessageBox::Save) return save();
    return answer == QMessageBox::Discard;
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (maybeSave()) {
        event->accept();
    } else {
        event->ignore();
    }
}

void MainWindow::newProjectDialog() {
    if (!maybeSave()) return;
    bool ok = false;
    QString name = QInputDialog::getText(this, "New Project", "Project name (letters, digits, spaces, - and _):",
                                         QLineEdit::Normal, "MyGame", &ok)
                       .trimmed();
    if (!ok || name.isEmpty()) return;
    QString parent = QFileDialog::getExistingDirectory(this, "Where should the project folder \"" + name + "\" go?");
    if (parent.isEmpty()) return;
    const std::filesystem::path folder = std::filesystem::path(parent.toStdWString()) / name.toStdWString();

    gbe::Diagnostics diags;
    const auto runtime = gbe::build::findEngineRuntime(QApplication::applicationFilePath().toStdWString());
    const bool created = gbe::codegen::createProject(folder, name.toStdString(), runtime, diags);
    state_->report(diags);
    if (!created) {
        statusBar()->showMessage("Could not create the project, see Console", 5000);
        return;
    }
    state_->log(LogLevel::Info, "Created project in " + QString::fromStdWString(folder.wstring()));
    openProject(folder);
}

void MainWindow::openProjectDialog() {
    QString file = QFileDialog::getOpenFileName(this, "Open Project", {}, "GBA Game Engine projects (*.gbeproj)");
    if (!file.isEmpty()) openProject(file.toStdWString());
}

void MainWindow::exportSourceDialog() {
    if (!state_->hasDocument()) return;
    if (!maybeSave()) return;
    const QString suggested = QString::fromStdString(state_->document().project().settings.name) + "-source";
    QString parent = QFileDialog::getExistingDirectory(this, "Where should the export folder go?");
    if (parent.isEmpty()) return;
    bool ok = false;
    QString name = QInputDialog::getText(this, "Export Source", "Folder name (must be empty or new):",
                                         QLineEdit::Normal, suggested, &ok)
                       .trimmed();
    if (!ok || name.isEmpty()) return;
    const std::filesystem::path out = std::filesystem::path(parent.toStdWString()) / name.toStdWString();

    gbe::Diagnostics diags;
    const auto runtime = gbe::build::findEngineRuntime(QApplication::applicationFilePath().toStdWString());
    const bool exported =
        gbe::codegen::exportSource(state_->document().project().root, out, runtime, diags);
    state_->report(diags);
    if (!exported) {
        statusBar()->showMessage("Export failed, see Console", 5000);
        return;
    }
    state_->log(LogLevel::Info, "Exported self-contained source to " + QString::fromStdWString(out.wstring()) +
                                    " — build with make (see README.md)");
    statusBar()->showMessage("Exported source", 5000);
}

void MainWindow::createObject() {
    std::string id;
    state_->apply([&](Document& doc, gbe::Diagnostics&) {
        id = doc.createObject(doc.uniqueObjectName("GameObject"), 116, 76);  // near the middle of the screen
        return !id.empty();
    });
    state_->select(id);
}

void MainWindow::deleteSelected() {
    const std::string id = state_->selected();
    if (id.empty()) return;
    state_->apply([&](Document& doc, gbe::Diagnostics&) { return doc.deleteObject(id); });
}
