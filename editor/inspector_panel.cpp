#include "inspector_panel.hpp"

#include <algorithm>
#include <limits>
#include <optional>

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFormLayout>
#include <QInputDialog>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include "asset_drag.hpp"
#include "editor_state.hpp"
#include "gbe/scripts/scripts.hpp"

using gbe::editor::Document;

namespace {

QSpinBox* makeSpin(int min, int max) {
    auto* spin = new QSpinBox;
    spin->setRange(min, max);
    spin->setKeyboardTracking(false);  // apply when Enter is pressed, not on every key
    return spin;
}

void setIfDifferent(QSpinBox* spin, int value) {
    if (spin && spin->value() != value) {
        QSignalBlocker block(spin);  // a refresh is not a user edit
        spin->setValue(value);
    }
}

}  // namespace

InspectorPanel::InspectorPanel(EditorState* state, QWidget* parent) : QWidget(parent), state_(state) {
    // The fields sit in a scroll area, so a short panel scrolls instead of
    // squeezing the panels next to it.
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* inner = new QWidget;
    scroll->setWidget(inner);
    outer->addWidget(scroll);
    layout_ = new QVBoxLayout(inner);
    layout_->setContentsMargins(4, 4, 4, 4);
    setAcceptDrops(true);
    scroll->setAcceptDrops(true);
    scroll->viewport()->setAcceptDrops(true);
    inner->setAcceptDrops(true);
    scroll->installEventFilter(this);
    scroll->viewport()->installEventFilter(this);
    inner->installEventFilter(this);
    setToolTip("Drop a sprite from Assets to set it on the selected object");
    connect(state_, &EditorState::documentChanged, this, &InspectorPanel::refresh);
    connect(state_, &EditorState::selectionChanged, this, &InspectorPanel::refresh);
    refresh();
}

bool InspectorPanel::acceptAssetDrag(QDragEnterEvent* event) const {
    return event->mimeData() && event->mimeData()->hasFormat(kGbeAssetIdsMime) && state_->hasDocument() &&
           !state_->selected().empty();
}

bool InspectorPanel::acceptAssetDrag(QDragMoveEvent* event) const {
    return event->mimeData() && event->mimeData()->hasFormat(kGbeAssetIdsMime) && state_->hasDocument() &&
           !state_->selected().empty();
}

void InspectorPanel::dragEnterEvent(QDragEnterEvent* event) {
    if (acceptAssetDrag(event)) {
        event->acceptProposedAction();
        return;
    }
    QWidget::dragEnterEvent(event);
}

void InspectorPanel::dragMoveEvent(QDragMoveEvent* event) {
    if (acceptAssetDrag(event)) {
        event->acceptProposedAction();
        return;
    }
    QWidget::dragMoveEvent(event);
}

void InspectorPanel::applyDroppedAssets(QDropEvent* event) {
    const QStringList ids = gbeAssetIdsFrom(event->mimeData());
    const std::string objectId = state_->selected();
    if (ids.isEmpty() || objectId.empty() || !state_->hasDocument()) {
        event->ignore();
        return;
    }

    std::string assetId;
    for (const QString& id : ids) {
        if (state_->document().sprite(id.toStdString())) {
            assetId = id.toStdString();
            break;
        }
    }
    if (assetId.empty()) {
        state_->log(LogLevel::Error, "Dropped sheet only — Unpack or set frame size first");
        event->ignore();
        return;
    }

    const auto* object = gbe::editor::findObject(state_->document().scene(), objectId);
    if (!object) {
        event->ignore();
        return;
    }
    if (const auto* renderer = gbe::editor::findComponent(*object, "SpriteRenderer")) {
        const std::string componentId = renderer->id;
        state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
            return doc.setComponentField(objectId, componentId, "sprite", assetId, 0, diags);
        });
    } else {
        state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
            return doc.addComponent(objectId, "SpriteRenderer", assetId, diags);
        });
    }
    if (ids.size() > 1) {
        state_->log(LogLevel::Info, "Applied the first convertible sprite from the selection");
    }
    event->acceptProposedAction();
}

void InspectorPanel::dropEvent(QDropEvent* event) { applyDroppedAssets(event); }

bool InspectorPanel::eventFilter(QObject* watched, QEvent* event) {
    switch (event->type()) {
        case QEvent::DragEnter:
            if (auto* e = static_cast<QDragEnterEvent*>(event); acceptAssetDrag(e)) {
                e->acceptProposedAction();
                return true;
            }
            break;
        case QEvent::DragMove:
            if (auto* e = static_cast<QDragMoveEvent*>(event); acceptAssetDrag(e)) {
                e->acceptProposedAction();
                return true;
            }
            break;
        case QEvent::Drop:
            applyDroppedAssets(static_cast<QDropEvent*>(event));
            return true;
        default:
            break;
    }
    return QWidget::eventFilter(watched, event);
}

int InspectorPanel::session() {
    if (session_ == 0) session_ = state_->document().newSession();
    return session_;
}

void InspectorPanel::refresh() {
    std::string shape;
    if (state_->hasDocument()) {
        if (const auto* o = gbe::editor::findObject(state_->document().scene(), state_->selected())) {
            shape = o->id;
            for (const auto& c : o->components) shape += "|" + c.id;
        } else {
            shape = "scene|";
            if (state_->document().scene().backgroundTilemap) shape += *state_->document().scene().backgroundTilemap;
            shape += "|assets:" + std::to_string(state_->document().project().assets.size());
        }
    }
    if (shape != shape_ || !content_) {
        shape_ = shape;
        rebuild();
    }
    updateValues();
}

void InspectorPanel::rebuild() {
    // The old fields may be in the middle of sending a signal (e.g. the Remove
    // button that caused this rebuild), so they are deleted a moment later.
    if (content_) {
        content_->hide();
        layout_->removeWidget(content_);
        content_->deleteLater();
    }
    content_ = new QWidget;
    name_ = nullptr;
    x_ = y_ = frame_ = priority_ = nullptr;
    colW_ = colH_ = colOx_ = colOy_ = nullptr;
    colSolid_ = colStatic_ = nullptr;
    animHold_ = nullptr;
    animMode_ = nullptr;
    animPlaying_ = nullptr;
    sceneTilemap_ = nullptr;
    screenPos_ = nullptr;
    sprite_ = nullptr;
    scriptFields_.clear();
    session_ = 0;
    auto* column = new QVBoxLayout(content_);
    column->setContentsMargins(0, 0, 0, 0);
    layout_->addWidget(content_);

    const auto* object = state_->hasDocument()
                             ? gbe::editor::findObject(state_->document().scene(), state_->selected())
                             : nullptr;
    if (!object) {
        if (state_->hasDocument()) {
            // Scene settings (no object selected): background tilemap for M3.1.
            auto* box = new QGroupBox("Scene");
            auto* form = new QFormLayout(box);
            sceneTilemap_ = new QComboBox;
            sceneTilemap_->addItem("(none — flat backdrop color only)", QString());
            for (const auto& asset : state_->document().project().assets) {
                sceneTilemap_->addItem(QString::fromStdString(Document::assetName(asset)),
                                       QString::fromStdString(asset.id));
            }
            sceneTilemap_->setToolTip(
                "Imported PNG used as a Mode 0 background tilemap behind sprites (multiples of 8×8)");
            form->addRow("Background tilemap", sceneTilemap_);
            connect(sceneTilemap_, &QComboBox::activated, this, [this](int index) {
                const std::string id = sceneTilemap_->itemData(index).toString().toStdString();
                state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
                    return doc.setBackgroundTilemap(id, diags);
                });
            });
            column->addWidget(box);
        }
        auto* hint = new QLabel(state_->hasDocument()
                                    ? "Select an object in the Scene or the Hierarchy to edit it."
                                    : "Open a project to edit the scene.");
        hint->setWordWrap(true);
        hint->setEnabled(false);
        column->addWidget(hint);
        column->addStretch();
        return;
    }
    const std::string objectId = object->id;

    // --- Name
    auto* nameRow = new QFormLayout;
    name_ = new QLineEdit;
    nameRow->addRow("Name", name_);
    column->addLayout(nameRow);
    connect(name_, &QLineEdit::editingFinished, this, [this, objectId] {
        const std::string name = name_->text().trimmed().toStdString();
        state_->apply([&](Document& doc, gbe::Diagnostics& diags) { return doc.renameObject(objectId, name, diags); });
        updateValues();  // shows the stored name again if the new one was refused
    });

    // --- One box per component
    for (const auto& component : object->components) {
        const std::string componentId = component.id;
        auto* box = new QGroupBox(QString::fromStdString(component.type));
        auto* form = new QFormLayout(box);
        auto* remove = new QPushButton("Remove");
        remove->setToolTip("Remove this component (can be undone)");
        connect(remove, &QPushButton::clicked, this, [this, objectId, componentId] {
            state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
                return doc.removeComponent(objectId, componentId, diags);
            });
        });

        if (component.type == "Transform") {
            x_ = makeSpin(-32768, 32767);
            y_ = makeSpin(-32768, 32767);
            x_->setToolTip("Pixels from the left edge of the screen (or of the parent)");
            y_->setToolTip("Pixels from the top edge of the screen (or of the parent); down is positive");
            form->addRow("X", x_);
            form->addRow("Y", y_);
            screenPos_ = new QLabel;
            screenPos_->setEnabled(false);
            form->addRow(screenPos_);
            auto setPosition = [this, objectId, componentId] {
                const auto* o = gbe::editor::findObject(state_->document().scene(), objectId);
                if (!o) return;
                const auto* transform = gbe::editor::findComponent(*o, "Transform");
                if (!transform) return;
                nlohmann::json position = transform->fields.value("position", nlohmann::json::array({0, 0}));
                position[0] = x_->value();
                position[1] = y_->value();
                const int s = session();
                state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
                    return doc.setComponentField(objectId, componentId, "position", position, s, diags);
                });
            };
            connect(x_, &QSpinBox::valueChanged, this, setPosition);
            connect(y_, &QSpinBox::valueChanged, this, setPosition);
            connect(x_, &QSpinBox::editingFinished, this, [this] { session_ = 0; });
            connect(y_, &QSpinBox::editingFinished, this, [this] { session_ = 0; });
        } else if (component.type == "SpriteRenderer") {
            sprite_ = new QComboBox;
            for (const auto& asset : state_->document().project().assets) {
                sprite_->addItem(QString::fromStdString(Document::assetName(asset)), QString::fromStdString(asset.id));
            }
            // Max is refreshed in updateValues() from the asset's frame count.
            frame_ = makeSpin(0, 0);
            frame_->setToolTip("Which picture from the sprite sheet to show (0 = first)");
            priority_ = makeSpin(0, 3);
            priority_->setToolTip("0 = drawn in front of all backgrounds, 3 = behind them");
            form->addRow("Sprite", sprite_);
            form->addRow("Frame", frame_);
            form->addRow("Priority", priority_);
            connect(sprite_, &QComboBox::activated, this, [this, objectId, componentId](int index) {
                const std::string asset = sprite_->itemData(index).toString().toStdString();
                state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
                    return doc.setComponentField(objectId, componentId, "sprite", asset, 0, diags);
                });
            });
            connect(frame_, &QSpinBox::valueChanged, this, [this, objectId, componentId](int value) {
                const int s = session();
                state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
                    return doc.setComponentField(objectId, componentId, "frame", value, s, diags);
                });
            });
            connect(frame_, &QSpinBox::editingFinished, this, [this] { session_ = 0; });
            connect(priority_, &QSpinBox::valueChanged, this, [this, objectId, componentId](int value) {
                const int s = session();
                state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
                    return doc.setComponentField(objectId, componentId, "priority", value, s, diags);
                });
            });
            connect(priority_, &QSpinBox::editingFinished, this, [this] { session_ = 0; });
        } else if (component.type == "BoxCollider") {
            colW_ = makeSpin(1, 32767);
            colH_ = makeSpin(1, 32767);
            colOx_ = makeSpin(-32768, 32767);
            colOy_ = makeSpin(-32768, 32767);
            colW_->setToolTip("Width of the collision box in pixels");
            colH_->setToolTip("Height of the collision box in pixels");
            colOx_->setToolTip("Horizontal offset from the Transform position (pixels)");
            colOy_->setToolTip("Vertical offset from the Transform position (pixels)");
            colSolid_ = new QCheckBox("Blocks other solid colliders");
            colStatic_ = new QCheckBox("Never pushed (walls, floors)");
            form->addRow("Width", colW_);
            form->addRow("Height", colH_);
            form->addRow("Offset X", colOx_);
            form->addRow("Offset Y", colOy_);
            form->addRow(colSolid_);
            form->addRow(colStatic_);
            auto setSize = [this, objectId, componentId] {
                const int s = session();
                state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
                    return doc.setComponentField(objectId, componentId, "size",
                                                 nlohmann::json::array({colW_->value(), colH_->value()}), s, diags);
                });
            };
            auto setOffset = [this, objectId, componentId] {
                const int s = session();
                state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
                    return doc.setComponentField(objectId, componentId, "offset",
                                                 nlohmann::json::array({colOx_->value(), colOy_->value()}), s, diags);
                });
            };
            connect(colW_, &QSpinBox::valueChanged, this, setSize);
            connect(colH_, &QSpinBox::valueChanged, this, setSize);
            connect(colOx_, &QSpinBox::valueChanged, this, setOffset);
            connect(colOy_, &QSpinBox::valueChanged, this, setOffset);
            connect(colW_, &QSpinBox::editingFinished, this, [this] { session_ = 0; });
            connect(colH_, &QSpinBox::editingFinished, this, [this] { session_ = 0; });
            connect(colOx_, &QSpinBox::editingFinished, this, [this] { session_ = 0; });
            connect(colOy_, &QSpinBox::editingFinished, this, [this] { session_ = 0; });
            connect(colSolid_, &QCheckBox::toggled, this, [this, objectId, componentId](bool on) {
                state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
                    return doc.setComponentField(objectId, componentId, "solid", on, 0, diags);
                });
            });
            connect(colStatic_, &QCheckBox::toggled, this, [this, objectId, componentId](bool on) {
                state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
                    return doc.setComponentField(objectId, componentId, "static", on, 0, diags);
                });
            });
        } else if (component.type == "SpriteAnimator") {
            animHold_ = makeSpin(1, 65535);
            animHold_->setToolTip("Game frames to show each picture (4 ≈ 15 pictures/sec at 60 Hz)");
            animMode_ = new QComboBox;
            animMode_->addItem("Loop", QString("loop"));
            animMode_->setItemData(0, "0→1→2→0→1→2… (jumps from last back to first)", Qt::ToolTipRole);
            animMode_->addItem("Ping-pong", QString("pingpong"));
            animMode_->setItemData(1, "0→1→2→1→0→1→2… (turns around at each end, no jump)", Qt::ToolTipRole);
            animMode_->addItem("Once", QString("once"));
            animMode_->setItemData(2, "0→1→2 then stop on the last picture", Qt::ToolTipRole);
            animMode_->setToolTip(
                "Loop: last jumps to first. Ping-pong: walks to the end then back. Once: plays then stops.");
            animPlaying_ = new QCheckBox("Playing");
            animPlaying_->setToolTip("Uncheck to freeze on the current frame (scripts can also set anim_playing)");
            form->addRow("Hold", animHold_);
            form->addRow("Mode", animMode_);
            form->addRow(animPlaying_);
            connect(animHold_, &QSpinBox::valueChanged, this, [this, objectId, componentId](int value) {
                const int s = session();
                state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
                    return doc.setComponentField(objectId, componentId, "hold", value, s, diags);
                });
            });
            connect(animHold_, &QSpinBox::editingFinished, this, [this] { session_ = 0; });
            connect(animMode_, &QComboBox::activated, this, [this, objectId, componentId](int index) {
                const std::string mode = animMode_->itemData(index).toString().toStdString();
                state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
                    return doc.setComponentField(objectId, componentId, "mode", mode, 0, diags);
                });
            });
            connect(animPlaying_, &QCheckBox::toggled, this, [this, objectId, componentId](bool on) {
                state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
                    return doc.setComponentField(objectId, componentId, "playing", on, 0, diags);
                });
            });
        } else if (component.type == "Script") {
            addScriptFields(form, objectId, componentId, component.fields.value("script", std::string()));
        } else {
            form->addRow(new QLabel("This component type is not supported by the editor yet."));
        }
        form->addRow(remove);
        column->addWidget(box);
    }

    // --- Add Component
    auto* add = new QToolButton;
    add->setText("Add Component");
    add->setPopupMode(QToolButton::InstantPopup);
    auto* menu = new QMenu(add);
    for (const char* type : {"Transform", "SpriteRenderer", "BoxCollider", "SpriteAnimator"}) {
        menu->addAction(type, this, [this, objectId, type = std::string(type)] {
            const auto& assets = state_->document().project().assets;
            const std::string firstSprite = assets.empty() ? "" : assets.front().id;
            state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
                return doc.addComponent(objectId, type, firstSprite, diags);
            });
        });
    }
    // Scripts: the ones in scripts/, then "New Script..." (creates the starter files).
    QMenu* scriptMenu = menu->addMenu("Script");
    gbe::Diagnostics scanDiags;
    for (const auto& info : state_->document().availableScripts(scanDiags)) {
        scriptMenu->addAction(QString::fromStdString(info.name), this, [this, objectId, name = info.name] {
            state_->apply([&](Document& doc, gbe::Diagnostics& diags) { return doc.addScript(objectId, name, diags); });
        });
    }
    if (!scriptMenu->isEmpty()) scriptMenu->addSeparator();
    scriptMenu->addAction("New Script...", this, [this, objectId] {
        bool ok = false;
        const QString typed = QInputDialog::getText(this, "New Script",
                                                    "Name of the script (like PlayerController):",
                                                    QLineEdit::Normal, "", &ok);
        if (!ok) return;
        const std::string name = typed.trimmed().toStdString();
        state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
            return doc.createScript(name, diags) && doc.addScript(objectId, name, diags);
        });
    });
    add->setMenu(menu);
    column->addWidget(add, 0, Qt::AlignLeft);
    column->addStretch();
}

void InspectorPanel::updateValues() {
    if (sceneTilemap_ && state_->hasDocument()) {
        QSignalBlocker block(sceneTilemap_);
        const auto& tm = state_->document().scene().backgroundTilemap;
        const int index = sceneTilemap_->findData(QString::fromStdString(tm ? *tm : ""));
        sceneTilemap_->setCurrentIndex(index >= 0 ? index : 0);
    }
    if (!name_) return;
    const auto& scene = state_->document().scene();
    const auto* object = gbe::editor::findObject(scene, state_->selected());
    if (!object) return;
    if (!name_->hasFocus()) name_->setText(QString::fromStdString(object->name));
    if (auto local = gbe::editor::localPosition(*object)) {
        setIfDifferent(x_, local->x);
        setIfDifferent(y_, local->y);
        if (screenPos_) {
            auto world = gbe::editor::worldPosition(scene, *object);
            screenPos_->setText(object->parent ? QString("On screen: (%1, %2), relative to the parent").arg(world.x).arg(world.y)
                                               : QString("Whole pixels; (0, 0) is the top-left corner"));
        }
    }
    if (const auto* renderer = gbe::editor::findComponent(*object, "SpriteRenderer")) {
        if (sprite_) {
            QSignalBlocker block(sprite_);
            int index = sprite_->findData(QString::fromStdString(gbe::editor::spriteOf(*object)));
            sprite_->setCurrentIndex(index);
        }
        if (frame_) {
            int maxFrame = 0;
            if (const auto* converted = state_->document().sprite(gbe::editor::spriteOf(*object))) {
                maxFrame = std::max(0, converted->frameCount - 1);
            }
            {
                QSignalBlocker block(frame_);
                frame_->setMaximum(maxFrame);
            }
            setIfDifferent(frame_, gbe::editor::frameOf(*object));
        }
        auto priority = renderer->fields.find("priority");
        if (priority != renderer->fields.end() && priority->is_number_integer()) setIfDifferent(priority_, priority->get<int>());
    }
    if (const auto* collider = gbe::editor::findComponent(*object, "BoxCollider")) {
        auto size = collider->fields.find("size");
        if (size != collider->fields.end() && size->is_array() && size->size() == 2) {
            if ((*size)[0].is_number_integer()) setIfDifferent(colW_, (*size)[0].get<int>());
            if ((*size)[1].is_number_integer()) setIfDifferent(colH_, (*size)[1].get<int>());
        }
        auto offset = collider->fields.find("offset");
        if (offset != collider->fields.end() && offset->is_array() && offset->size() == 2) {
            if ((*offset)[0].is_number_integer()) setIfDifferent(colOx_, (*offset)[0].get<int>());
            if ((*offset)[1].is_number_integer()) setIfDifferent(colOy_, (*offset)[1].get<int>());
        }
        if (colSolid_) {
            QSignalBlocker block(colSolid_);
            auto solid = collider->fields.find("solid");
            colSolid_->setChecked(solid == collider->fields.end() || (solid->is_boolean() && solid->get<bool>()));
        }
        if (colStatic_) {
            QSignalBlocker block(colStatic_);
            auto isStatic = collider->fields.find("static");
            colStatic_->setChecked(isStatic != collider->fields.end() && isStatic->is_boolean() &&
                                   isStatic->get<bool>());
        }
    }
    if (const auto* animator = gbe::editor::findComponent(*object, "SpriteAnimator")) {
        auto hold = animator->fields.find("hold");
        if (hold != animator->fields.end() && hold->is_number_integer()) setIfDifferent(animHold_, hold->get<int>());
        if (animMode_) {
            QSignalBlocker block(animMode_);
            std::string mode = "loop";
            auto m = animator->fields.find("mode");
            if (m != animator->fields.end() && m->is_string()) mode = m->get<std::string>();
            const int index = animMode_->findData(QString::fromStdString(mode));
            animMode_->setCurrentIndex(index >= 0 ? index : 0);
        }
        if (animPlaying_) {
            QSignalBlocker block(animPlaying_);
            auto playing = animator->fields.find("playing");
            animPlaying_->setChecked(playing == animator->fields.end() ||
                                     (playing->is_boolean() && playing->get<bool>()));
        }
    }
    // Script values: show the stored value (or the default). A field the user is
    // typing in keeps its text until it is done.
    for (const ScriptField& field : scriptFields_) {
        const auto* o = gbe::editor::findObject(scene, field.objectId);
        if (!o) continue;
        const gbe::model::Component* component = nullptr;
        for (const auto& c : o->components) {
            if (c.id == field.componentId) component = &c;
        }
        if (!component) continue;
        // The stored value, or the script's default when the scene has none.
        const nlohmann::json properties = component->fields.value("properties", nlohmann::json::object());
        nlohmann::json fallback = field.defaultText;  // fixed-point text
        if (field.kind == ValueKind::Int) fallback = std::stoi(field.defaultText);
        if (field.kind == ValueKind::Bool) fallback = field.defaultText == "true";
        const nlohmann::json value = properties.contains(field.property) ? properties[field.property] : fallback;
        if (auto* edit = qobject_cast<QLineEdit*>(field.widget)) {
            if (edit->hasFocus()) continue;
            QSignalBlocker block(edit);
            edit->setText(QString::fromStdString(value.is_string() ? value.get<std::string>() : value.dump()));
        } else if (auto* spin = qobject_cast<QSpinBox*>(field.widget)) {
            if (value.is_number_integer()) setIfDifferent(spin, value.get<int>());
        } else if (auto* check = qobject_cast<QCheckBox*>(field.widget)) {
            QSignalBlocker block(check);
            check->setChecked(value.is_boolean() && value.get<bool>());
        }
    }
}

// The GBE_PROPERTY fields of one Script component, read from scripts/ (D-017).
// Values are written through the Document, so each change can be undone; a
// refused value is shown in the Console and the field goes back to the stored value.
void InspectorPanel::addScriptFields(QFormLayout* form, const std::string& objectId, const std::string& componentId,
                                     const std::string& scriptName) {
    gbe::Diagnostics scan;
    std::optional<gbe::scripts::ScriptInfo> info;
    for (const auto& s : state_->document().availableScripts(scan)) {
        if (s.name == scriptName) info = s;
    }
    if (!info) {
        auto* missing = new QLabel("Script file missing: scripts/" +
                                   QString::fromStdString(gbe::scripts::fileStemFor(scriptName)) + ".hpp");
        missing->setWordWrap(true);
        missing->setStyleSheet("color: #e06060;");
        form->addRow(missing);
        return;
    }
    auto* openScript = new QPushButton("Open script…");
    openScript->setToolTip(
        "Open this script's .hpp in your default editor (same idea as double-clicking a Console error)");
    const std::string headerRel = info->header;
    connect(openScript, &QPushButton::clicked, this, [this, headerRel] {
        if (!state_->hasDocument()) return;
        const auto path = state_->document().root() / headerRel;
        QDesktopServices::openUrl(QUrl::fromLocalFile(QString::fromStdWString(path.wstring())));
    });
    form->addRow(openScript);
    for (const gbe::scripts::Property& prop : info->properties) {
        const std::string property = prop.name;
        auto setValue = [this, objectId, componentId, property](const std::string& text) {
            state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
                return doc.setScriptValue(objectId, componentId, property, text, 0, diags);
            });
            updateValues();  // a refused value goes back to what is stored
        };
        QWidget* widget = nullptr;
        ValueKind kind = ValueKind::Fixed;
        if (prop.type == gbe::scripts::PropertyType::Fixed) {
            auto* edit = new QLineEdit;
            connect(edit, &QLineEdit::editingFinished, this, [edit, setValue] { setValue(edit->text().trimmed().toStdString()); });
            widget = edit;
        } else if (prop.type == gbe::scripts::PropertyType::Int) {
            auto* spin = makeSpin(std::numeric_limits<int>::min(), std::numeric_limits<int>::max());
            connect(spin, &QSpinBox::valueChanged, this, [setValue](int v) { setValue(std::to_string(v)); });
            widget = spin;
            kind = ValueKind::Int;
        } else {
            auto* check = new QCheckBox;
            connect(check, &QCheckBox::toggled, this, [setValue](bool on) { setValue(on ? "true" : "false"); });
            widget = check;
            kind = ValueKind::Bool;
        }
        widget->setToolTip(QString::fromStdString(prop.help));
        form->addRow(QString::fromStdString(prop.name), widget);
        scriptFields_.push_back({widget, kind, objectId, componentId, property, prop.defaultText});
    }
    updateValues();
}
