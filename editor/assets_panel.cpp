#include "assets_panel.hpp"

#include <QAbstractItemView>
#include <QComboBox>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeySequence>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QShortcut>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include <functional>
#include <map>
#include <string>

#include "asset_drag.hpp"
#include "editor_state.hpp"
#include "gbe/codegen/project_ops.hpp"

using gbe::editor::Document;

namespace {
constexpr int kIdRole = Qt::UserRole;          // asset id, or empty for a folder
constexpr int kFolderRole = Qt::UserRole + 1;  // folder path relative to assets/ ("" = root)
constexpr int kThumbSize = 48;

// Tree that drags asset IDs and accepts drops onto folders (move).
class AssetTreeWidget : public QTreeWidget {
public:
    explicit AssetTreeWidget(QWidget* parent = nullptr) : QTreeWidget(parent) {
        setDragEnabled(true);
        setAcceptDrops(true);
        setDropIndicatorShown(true);
        setDragDropMode(QAbstractItemView::DragDrop);
        setDefaultDropAction(Qt::MoveAction);
    }

    std::function<void(const QStringList& ids, const QString& folderRel)> moveDropped;

protected:
    // Qt 6 QTreeWidget does not expose a stable mimeData(items) override on all
    // builds, so we start the drag ourselves with the multi-selection.
    void startDrag(Qt::DropActions /*supportedActions*/) override {
        QStringList ids;
        for (QTreeWidgetItem* item : selectedItems()) {
            if (!item) continue;
            const QString id = item->data(0, kIdRole).toString();
            if (!id.isEmpty()) ids.push_back(id);
        }
        if (ids.isEmpty()) return;
        auto* mime = new QMimeData;
        setGbeAssetIds(mime, ids);
        auto* drag = new QDrag(this);
        drag->setMimeData(mime);
        drag->exec(Qt::CopyAction | Qt::MoveAction, Qt::MoveAction);
    }

    void dragEnterEvent(QDragEnterEvent* event) override {
        if (event->mimeData() && event->mimeData()->hasFormat(kGbeAssetIdsMime)) {
            event->acceptProposedAction();
            return;
        }
        QTreeWidget::dragEnterEvent(event);
    }

    void dragMoveEvent(QDragMoveEvent* event) override {
        if (event->mimeData() && event->mimeData()->hasFormat(kGbeAssetIdsMime)) {
            event->acceptProposedAction();
            return;
        }
        QTreeWidget::dragMoveEvent(event);
    }

    void dropEvent(QDropEvent* event) override {
        const QStringList ids = gbeAssetIdsFrom(event->mimeData());
        if (ids.isEmpty() || !moveDropped) {
            event->ignore();
            return;
        }
        QString folder;
        if (QTreeWidgetItem* item = itemAt(event->position().toPoint())) {
            folder = item->data(0, kFolderRole).toString();
        }
        moveDropped(ids, folder);
        event->acceptProposedAction();
    }
};

QString folderFromAssetPath(const std::string& path) {
    // "assets/robot.png" -> ""; "assets/enemies/a.png" -> "enemies"
    QString rel = QString::fromStdString(path);
    if (rel.startsWith("assets/")) rel = rel.mid(7);
    const int slash = rel.lastIndexOf('/');
    return slash < 0 ? QString() : rel.left(slash);
}

QString normalizeFolderInput(QString folder) {
    folder = folder.trimmed();
    if (folder.startsWith("assets/")) folder = folder.mid(7);
    while (folder.startsWith('/')) folder = folder.mid(1);
    while (folder.endsWith('/')) folder.chop(1);
    return folder;
}
}  // namespace

AssetsPanel::AssetsPanel(EditorState* state, QWidget* parent)
    : QWidget(parent), state_(state), tree_(new AssetTreeWidget), filter_(new QComboBox) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    auto* buttons = new QHBoxLayout;
    auto* import = new QPushButton("Import PNG...");
    import->setToolTip("Copy a PNG into assets/. Full-size GBA sprites need ≤15 colors + "
                       "transparency; larger images import as sheets for Unpack.");
    auto* unpack = new QPushButton("Unpack...");
    unpack->setToolTip("Split the selected sheet into one sprite per grid cell (original kept)");
    auto* add = new QPushButton("Add to Scene");
    add->setToolTip("Create an object for each selected convertible sprite (or double-click one)");
    buttons->addWidget(import);
    buttons->addWidget(unpack);
    buttons->addWidget(add);
    buttons->addStretch();
    layout->addLayout(buttons);

    filter_->addItem("All", static_cast<int>(Filter::All));
    filter_->addItem("Sprites", static_cast<int>(Filter::Sprites));
    filter_->addItem("Sheets", static_cast<int>(Filter::Sheets));
    filter_->setToolTip("Sheets = multi-frame or not yet a single GBA sprite (unpack / set frame size)");
    layout->addWidget(filter_);
    layout->addWidget(tree_);

    tree_->setHeaderHidden(true);
    tree_->setIconSize(QSize(kThumbSize, kThumbSize));
    tree_->setContextMenuPolicy(Qt::CustomContextMenu);
    tree_->setExpandsOnDoubleClick(false);
    tree_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    tree_->setToolTip("Drag selection to a folder, the Scene, or the Inspector");
    static_cast<AssetTreeWidget*>(tree_)->moveDropped = [this](const QStringList& ids, const QString& folder) {
        moveAssetsToFolder(ids, folder);
    };
    auto* delKey = new QShortcut(QKeySequence::Delete, tree_);
    connect(delKey, &QShortcut::activated, this, &AssetsPanel::deleteSelected);

    connect(import, &QPushButton::clicked, this, &AssetsPanel::importDialog);
    connect(unpack, &QPushButton::clicked, this, &AssetsPanel::unpackSelected);
    connect(add, &QPushButton::clicked, this, &AssetsPanel::addSelectedToScene);
    connect(filter_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this] {
        shownFingerprint_.clear();
        rebuild();
    });
    connect(tree_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item) {
        if (!item) return;
        if (isFolderItem(item)) {
            item->setExpanded(!item->isExpanded());
            return;
        }
        addSelectedToScene();
    });
    connect(tree_, &QTreeWidget::customContextMenuRequested, this, &AssetsPanel::contextMenu);
    connect(state_, &EditorState::projectOpened, this, [this] {
        shownFingerprint_.clear();
        rebuild();
    });
    connect(state_, &EditorState::documentChanged, this, &AssetsPanel::rebuild);
}

bool AssetsPanel::isFolderItem(QTreeWidgetItem* item) const {
    return item && item->data(0, kIdRole).toString().isEmpty();
}

AssetsPanel::Filter AssetsPanel::currentFilter() const {
    return static_cast<Filter>(filter_->currentData().toInt());
}

bool AssetsPanel::isSheetAsset(const std::string& assetId) const {
    if (!state_->hasDocument()) return false;
    const auto* asset = state_->document().project().findAsset(assetId);
    if (!asset) return false;
    if (asset->hasFrameGrid()) return true;
    const auto* sprite = state_->document().sprite(assetId);
    if (!sprite) return true;           // oversized / not convertible alone
    return sprite->frameCount > 1;      // multi-frame sheet used as animation
}

QStringList AssetsPanel::selectedAssetIds() const {
    QStringList ids;
    for (QTreeWidgetItem* item : tree_->selectedItems()) {
        if (isFolderItem(item)) continue;
        const QString id = item->data(0, kIdRole).toString();
        if (!id.isEmpty()) ids.push_back(id);
    }
    return ids;
}

QString AssetsPanel::selectedFolderRel() const {
    QTreeWidgetItem* item = tree_->currentItem();
    if (!item) return {};
    return item->data(0, kFolderRole).toString();
}

void AssetsPanel::rebuild() {
    if (!state_->hasDocument()) return;
    QString fingerprint = QString::number(static_cast<int>(currentFilter())) + '\n';
    for (const auto& asset : state_->document().project().assets) {
        fingerprint += QString::fromStdString(asset.id) + '\n' + QString::fromStdString(asset.path) + '\n';
    }
    for (const std::string& path : gbe::codegen::listAssetFolders(state_->document().project().root)) {
        fingerprint += QString::fromStdString(path) + '\n';
    }
    if (fingerprint == shownFingerprint_) return;
    shownFingerprint_ = fingerprint;

    const QStringList keepIds = selectedAssetIds();
    const QString keepFolder = selectedFolderRel();
    tree_->clear();

    std::map<QString, QTreeWidgetItem*> folders;
    folders[QString()] = tree_->invisibleRootItem();

    std::function<QTreeWidgetItem*(const QString&)> ensureFolder;
    ensureFolder = [&](const QString& rel) -> QTreeWidgetItem* {
        if (auto it = folders.find(rel); it != folders.end()) return it->second;
        QString parentRel;
        QString name = rel;
        const int slash = rel.lastIndexOf('/');
        if (slash >= 0) {
            parentRel = rel.left(slash);
            name = rel.mid(slash + 1);
        }
        QTreeWidgetItem* parent = ensureFolder(parentRel);
        auto* item = new QTreeWidgetItem(parent, {name});
        item->setData(0, kIdRole, QString());
        item->setData(0, kFolderRole, rel);
        item->setToolTip(0, "assets/" + rel);
        item->setExpanded(true);
        folders[rel] = item;
        return item;
    };

    // Always show folder structure so you can drop imports into empty folders.
    for (const std::string& path : gbe::codegen::listAssetFolders(state_->document().project().root)) {
        QString rel = QString::fromStdString(path);
        if (rel.startsWith("assets/")) rel = rel.mid(7);
        if (!rel.isEmpty()) ensureFolder(rel);
    }

    const Filter filter = currentFilter();
    for (const auto& asset : state_->document().project().assets) {
        const bool sheet = isSheetAsset(asset.id);
        if (filter == Filter::Sprites && sheet) continue;
        if (filter == Filter::Sheets && !sheet) continue;

        const QString folderRel = folderFromAssetPath(asset.path);
        QTreeWidgetItem* parent = ensureFolder(folderRel);

        QString text = QString::fromStdString(Document::assetName(asset));
        if (const auto* sprite = state_->document().sprite(asset.id)) {
            text += QString("\n%1x%2, %3 colors, %4 tiles")
                        .arg(sprite->width)
                        .arg(sprite->height)
                        .arg(sprite->colorCount)
                        .arg(sprite->tileCount());
            if (sprite->frameCount > 1) text += QString(", %1 frames").arg(sprite->frameCount);
        } else {
            text += "\n(sheet — Unpack or set frame size)";
        }
        QPixmap thumb = state_->pixmapFor(asset.id);
        if (!thumb.isNull()) thumb = thumb.scaled(kThumbSize, kThumbSize, Qt::KeepAspectRatio, Qt::FastTransformation);
        auto* item = new QTreeWidgetItem(parent, {text});
        item->setIcon(0, QIcon(thumb));
        item->setData(0, kIdRole, QString::fromStdString(asset.id));
        item->setData(0, kFolderRole, folderRel);
        item->setToolTip(0, QString::fromStdString(asset.path));
    }

    // Restore prior multi-selection when those assets are still visible.
    tree_->clearSelection();
    bool restored = false;
    QTreeWidgetItemIterator it(tree_);
    while (*it) {
        QTreeWidgetItem* item = *it;
        const QString id = item->data(0, kIdRole).toString();
        if (!id.isEmpty() && keepIds.contains(id)) {
            item->setSelected(true);
            if (!restored) {
                tree_->setCurrentItem(item);
                restored = true;
            }
        }
        ++it;
    }
    if (!restored && keepIds.isEmpty() && !keepFolder.isEmpty()) {
        QTreeWidgetItemIterator foldersIt(tree_);
        while (*foldersIt) {
            QTreeWidgetItem* item = *foldersIt;
            if (isFolderItem(item) && item->data(0, kFolderRole).toString() == keepFolder) {
                tree_->setCurrentItem(item);
                item->setSelected(true);
                break;
            }
            ++foldersIt;
        }
    }
}

void AssetsPanel::importDialog() {
    if (!state_->hasDocument()) return;
    QStringList files = QFileDialog::getOpenFileNames(this, "Import PNG", {}, "PNG images (*.png)");
    const QString folder = selectedFolderRel();
    for (const QString& file : files) {
        gbe::Diagnostics diags;
        auto meta = state_->document().importSprite(file.toStdWString(), diags);
        state_->report(diags);
        if (!meta) continue;
        if (!folder.isEmpty()) {
            gbe::Diagnostics moveDiags;
            auto moved = state_->document().moveAsset(meta->id, folder.toStdString(), moveDiags);
            state_->report(moveDiags);
            if (moved) meta = moved;
        }
        state_->log(LogLevel::Info, QString("Imported %1 as sprite \"%2\"")
                                        .arg(QString::fromStdString(meta->path),
                                             QString::fromStdString(Document::assetName(*meta))));
        state_->notifyChanged();
    }
}

void AssetsPanel::addSelectedToScene() {
    if (!state_->hasDocument()) return;
    const QStringList ids = selectedAssetIds();
    if (ids.isEmpty()) return;

    std::string lastId;
    int placed = 0;
    for (const QString& idText : ids) {
        const std::string assetId = idText.toStdString();
        const auto* asset = state_->document().project().findAsset(assetId);
        const auto* sprite = state_->document().sprite(assetId);
        if (!asset || !sprite) continue;
        const int x = 120 - sprite->width / 2 + (placed % 4) * 8;
        const int y = 80 - sprite->height / 2 + (placed / 4) * 8;
        state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
            lastId = doc.createObject(doc.uniqueObjectName(Document::assetName(*asset)), x, y);
            return doc.addComponent(lastId, "SpriteRenderer", assetId, diags) || !lastId.empty();
        });
        ++placed;
    }
    if (placed == 0) {
        state_->log(LogLevel::Error, "Selected items are sheets only — Unpack or set frame size first");
        return;
    }
    if (!lastId.empty()) state_->select(lastId);
    if (placed > 1) state_->log(LogLevel::Info, QString("Added %1 sprites to the scene").arg(placed));
}

void AssetsPanel::unpackSelected() {
    const QStringList ids = selectedAssetIds();
    if (ids.size() != 1 || !state_->hasDocument()) {
        if (ids.size() > 1) state_->log(LogLevel::Error, "Unpack one sheet at a time");
        return;
    }
    const std::string assetId = ids.front().toStdString();
    const auto* asset = state_->document().project().findAsset(assetId);
    if (!asset) return;

    int cellW = asset->hasFrameGrid() ? asset->frameWidth : 16;
    int cellH = asset->hasFrameGrid() ? asset->frameHeight : 16;
    bool ok = false;
    cellW = QInputDialog::getInt(this, "Unpack spritesheet",
                                 "Cell width (pixels; must be a GBA sprite size):", cellW, 8, 64, 1, &ok);
    if (!ok) return;
    cellH = QInputDialog::getInt(this, "Unpack spritesheet",
                                 "Cell height (pixels; must be a GBA sprite size):", cellH, 8, 64, 1, &ok);
    if (!ok) return;

    gbe::Diagnostics diags;
    auto created = state_->document().unpackSprite(assetId, cellW, cellH, diags);
    state_->report(diags);
    if (!created) return;
    state_->log(LogLevel::Info, QString("Unpacked %1 into %2 sprite(s); original sheet kept")
                                    .arg(QString::fromStdString(Document::assetName(*asset)))
                                    .arg(created->size()));
    state_->notifyChanged();
}

void AssetsPanel::renameSelected() {
    const QStringList ids = selectedAssetIds();
    if (ids.size() != 1 || !state_->hasDocument()) {
        if (ids.size() > 1) state_->log(LogLevel::Error, "Rename one sprite at a time");
        return;
    }
    const auto* asset = state_->document().project().findAsset(ids.front().toStdString());
    if (!asset) return;
    bool ok = false;
    QString name = QInputDialog::getText(this, "Rename sprite", "New file name (no extension):",
                                         QLineEdit::Normal, QString::fromStdString(Document::assetName(*asset)), &ok);
    if (!ok || name.trimmed().isEmpty()) return;
    gbe::Diagnostics diags;
    auto updated = state_->document().renameAsset(ids.front().toStdString(), name.trimmed().toStdString(), diags);
    state_->report(diags);
    if (!updated) return;
    state_->log(LogLevel::Info, QString("Renamed to %1").arg(QString::fromStdString(updated->path)));
    state_->notifyChanged();
}

void AssetsPanel::deleteSelected() {
    if (!state_->hasDocument()) return;

    const QStringList ids = selectedAssetIds();
    if (ids.isEmpty()) {
        QTreeWidgetItem* item = tree_->currentItem();
        if (!item || !isFolderItem(item)) return;
        const QString folder = item->data(0, kFolderRole).toString();
        if (folder.isEmpty()) return;
        if (QMessageBox::question(this, "Delete folder",
                                  QString("Delete empty folder assets/%1?").arg(folder)) != QMessageBox::Yes) {
            return;
        }
        gbe::Diagnostics diags;
        if (!state_->document().deleteAssetFolder(folder.toStdString(), diags)) {
            state_->report(diags);
            return;
        }
        state_->log(LogLevel::Info, QString("Deleted folder assets/%1").arg(folder));
        state_->notifyChanged();
        return;
    }

    QStringList names;
    for (const QString& id : ids) {
        if (const auto* asset = state_->document().project().findAsset(id.toStdString())) {
            names.push_back(QString::fromStdString(Document::assetName(*asset)));
        }
    }
    const QString prompt = ids.size() == 1 ? QString("Delete \"%1\"?").arg(names.value(0))
                                           : QString("Delete %1 sprites?\n%2").arg(ids.size()).arg(names.join(", "));
    if (QMessageBox::question(this, "Delete sprites", prompt) != QMessageBox::Yes) return;

    int deleted = 0;
    for (const QString& id : ids) {
        gbe::Diagnostics diags;
        if (!state_->document().deleteAsset(id.toStdString(), diags)) {
            state_->report(diags);
            continue;
        }
        ++deleted;
    }
    if (deleted > 0) {
        state_->log(LogLevel::Info, QString("Deleted %1 sprite(s)").arg(deleted));
        state_->notifyChanged();
    }
}

void AssetsPanel::moveAssetsToFolder(const QStringList& ids, const QString& folderRel) {
    if (ids.isEmpty() || !state_->hasDocument()) return;
    const QString folder = normalizeFolderInput(folderRel);
    int moved = 0;
    for (const QString& id : ids) {
        gbe::Diagnostics diags;
        auto updated = state_->document().moveAsset(id.toStdString(), folder.toStdString(), diags);
        state_->report(diags);
        if (updated) ++moved;
    }
    if (moved > 0) {
        state_->log(LogLevel::Info, folder.isEmpty()
                                        ? QString("Moved %1 sprite(s) to assets/").arg(moved)
                                        : QString("Moved %1 sprite(s) to assets/%2").arg(moved).arg(folder));
        state_->notifyChanged();
    }
}

void AssetsPanel::moveSelected() {
    const QStringList ids = selectedAssetIds();
    if (ids.isEmpty() || !state_->hasDocument()) return;
    bool ok = false;
    QString folder = QInputDialog::getText(
        this, ids.size() == 1 ? "Move sprite" : "Move sprites",
        "Folder under assets/ (empty = assets root).\nExample: enemies or enemies/boss",
        QLineEdit::Normal, selectedFolderRel(), &ok);
    if (!ok) return;
    moveAssetsToFolder(ids, folder);
}

void AssetsPanel::newFolder() {
    if (!state_->hasDocument()) return;
    QString base = selectedFolderRel();
    bool ok = false;
    QString name = QInputDialog::getText(this, "New folder", "Folder name under assets/:", QLineEdit::Normal,
                                         base.isEmpty() ? QString("sprites") : base + "/new", &ok);
    if (!ok) return;
    name = normalizeFolderInput(name);
    if (name.isEmpty()) return;

    gbe::Diagnostics diags;
    if (!state_->document().createAssetFolder(name.toStdString(), diags)) {
        state_->report(diags);
        return;
    }
    state_->log(LogLevel::Info, QString("Created folder assets/%1").arg(name));
    state_->notifyChanged();
}

void AssetsPanel::contextMenu(const QPoint& pos) {
    QTreeWidgetItem* item = tree_->itemAt(pos);
    if (item && !item->isSelected()) {
        tree_->clearSelection();
        tree_->setCurrentItem(item);
        item->setSelected(true);
    }

    const QStringList ids = selectedAssetIds();
    QMenu menu(this);
    menu.addAction("New Folder...", this, &AssetsPanel::newFolder);
    if (ids.size() == 1) {
        menu.addSeparator();
        menu.addAction("Rename...", this, &AssetsPanel::renameSelected);
        menu.addAction("Move to Folder...", this, &AssetsPanel::moveSelected);
        menu.addAction("Unpack...", this, &AssetsPanel::unpackSelected);
        menu.addAction("Add to Scene", this, &AssetsPanel::addSelectedToScene);
        menu.addSeparator();
        menu.addAction("Delete", this, &AssetsPanel::deleteSelected);
    } else if (ids.size() > 1) {
        menu.addSeparator();
        menu.addAction(QString("Move %1 to Folder...").arg(ids.size()), this, &AssetsPanel::moveSelected);
        menu.addAction("Add to Scene", this, &AssetsPanel::addSelectedToScene);
        menu.addSeparator();
        menu.addAction(QString("Delete %1").arg(ids.size()), this, &AssetsPanel::deleteSelected);
    } else if (item && isFolderItem(item) && !item->data(0, kFolderRole).toString().isEmpty()) {
        menu.addSeparator();
        menu.addAction("Delete Folder", this, &AssetsPanel::deleteSelected);
    }
    menu.exec(tree_->viewport()->mapToGlobal(pos));
}
