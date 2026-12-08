#include "assets_panel.hpp"

#include <QFileDialog>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

#include "editor_state.hpp"

using gbe::editor::Document;

namespace {
constexpr int kIdRole = Qt::UserRole;
constexpr int kThumbSize = 48;
}  // namespace

AssetsPanel::AssetsPanel(EditorState* state, QWidget* parent)
    : QWidget(parent), state_(state), list_(new QListWidget) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    auto* buttons = new QHBoxLayout;
    auto* import = new QPushButton("Import PNG...");
    import->setToolTip("Copy a PNG (at most 15 colors + transparency) into assets/");
    auto* unpack = new QPushButton("Unpack...");
    unpack->setToolTip("Split the selected sheet into one sprite per grid cell (original kept)");
    auto* add = new QPushButton("Add to Scene");
    add->setToolTip("Create an object showing the selected sprite (or double-click it)");
    buttons->addWidget(import);
    buttons->addWidget(unpack);
    buttons->addWidget(add);
    buttons->addStretch();
    layout->addLayout(buttons);
    layout->addWidget(list_);
    list_->setIconSize(QSize(kThumbSize, kThumbSize));

    connect(import, &QPushButton::clicked, this, &AssetsPanel::importDialog);
    connect(unpack, &QPushButton::clicked, this, &AssetsPanel::unpackSelected);
    connect(add, &QPushButton::clicked, this, &AssetsPanel::addSelectedToScene);
    connect(list_, &QListWidget::itemDoubleClicked, this, &AssetsPanel::addSelectedToScene);
    connect(state_, &EditorState::projectOpened, this, [this] {
        shownCount_ = static_cast<size_t>(-1);
        rebuild();
    });
    connect(state_, &EditorState::documentChanged, this, &AssetsPanel::rebuild);
}

void AssetsPanel::rebuild() {
    if (!state_->hasDocument()) return;
    const auto& assets = state_->document().project().assets;
    if (assets.size() == shownCount_) return;  // assets are only added (deleting comes later)
    shownCount_ = assets.size();
    list_->clear();
    for (const auto& asset : assets) {
        QString text = QString::fromStdString(Document::assetName(asset));
        if (const auto* sprite = state_->document().sprite(asset.id)) {
            text += QString("\n%1x%2, %3 colors, %4 tiles")
                        .arg(sprite->width)
                        .arg(sprite->height)
                        .arg(sprite->colorCount)
                        .arg(sprite->tileCount());
            if (sprite->frameCount > 1) text += QString(", %1 frames").arg(sprite->frameCount);
        } else {
            text += "\n(cannot be converted; see Play errors)";
        }
        QPixmap thumb = state_->pixmapFor(asset.id);
        if (!thumb.isNull()) thumb = thumb.scaled(kThumbSize, kThumbSize, Qt::KeepAspectRatio, Qt::FastTransformation);
        auto* item = new QListWidgetItem(QIcon(thumb), text);
        item->setData(kIdRole, QString::fromStdString(asset.id));
        item->setToolTip(QString::fromStdString(asset.path));
        list_->addItem(item);
    }
}

void AssetsPanel::importDialog() {
    if (!state_->hasDocument()) return;
    QStringList files = QFileDialog::getOpenFileNames(this, "Import PNG", {}, "PNG images (*.png)");
    for (const QString& file : files) {
        gbe::Diagnostics diags;
        auto meta = state_->document().importSprite(file.toStdWString(), diags);
        state_->report(diags);
        if (meta) {
            state_->log(LogLevel::Info, QString("Imported %1 as sprite \"%2\"")
                                            .arg(QString::fromStdString(meta->path),
                                                 QString::fromStdString(Document::assetName(*meta))));
            state_->notifyChanged();
        }
    }
}

void AssetsPanel::addSelectedToScene() {
    QListWidgetItem* item = list_->currentItem();
    if (!item || !state_->hasDocument()) return;
    const std::string assetId = item->data(kIdRole).toString().toStdString();
    const auto* asset = state_->document().project().findAsset(assetId);
    const auto* sprite = state_->document().sprite(assetId);
    if (!asset || !sprite) return;
    // In the middle of the screen. Object + SpriteRenderer are two undo steps.
    const int x = 120 - sprite->width / 2, y = 80 - sprite->height / 2;
    std::string id;
    state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
        id = doc.createObject(doc.uniqueObjectName(Document::assetName(*asset)), x, y);
        return doc.addComponent(id, "SpriteRenderer", assetId, diags) || !id.empty();
    });
    state_->select(id);
}

void AssetsPanel::unpackSelected() {
    QListWidgetItem* item = list_->currentItem();
    if (!item || !state_->hasDocument()) return;
    const std::string assetId = item->data(kIdRole).toString().toStdString();
    const auto* asset = state_->document().project().findAsset(assetId);
    if (!asset) return;

    // Default to the sheet's frame size when set, otherwise 16x16 (a common cell).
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
