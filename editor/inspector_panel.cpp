#include "inspector_panel.hpp"

#include <QComboBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

#include "editor_state.hpp"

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
    connect(state_, &EditorState::documentChanged, this, &InspectorPanel::refresh);
    connect(state_, &EditorState::selectionChanged, this, &InspectorPanel::refresh);
    refresh();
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
    x_ = y_ = priority_ = nullptr;
    screenPos_ = nullptr;
    sprite_ = nullptr;
    session_ = 0;
    auto* column = new QVBoxLayout(content_);
    column->setContentsMargins(0, 0, 0, 0);
    layout_->addWidget(content_);

    const auto* object = state_->hasDocument()
                             ? gbe::editor::findObject(state_->document().scene(), state_->selected())
                             : nullptr;
    if (!object) {
        auto* hint = new QLabel("Select an object in the Scene or the Hierarchy.");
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
                state_->apply([&](Document& doc, gbe::Diagnostics&) {
                    return doc.setComponentField(objectId, componentId, "position", position, s);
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
            priority_ = makeSpin(0, 3);
            priority_->setToolTip("0 = drawn in front of all backgrounds, 3 = behind them");
            form->addRow("Sprite", sprite_);
            form->addRow("Priority", priority_);
            connect(sprite_, &QComboBox::activated, this, [this, objectId, componentId](int index) {
                const std::string asset = sprite_->itemData(index).toString().toStdString();
                state_->apply([&](Document& doc, gbe::Diagnostics&) {
                    return doc.setComponentField(objectId, componentId, "sprite", asset, 0);
                });
            });
            connect(priority_, &QSpinBox::valueChanged, this, [this, objectId, componentId](int value) {
                const int s = session();
                state_->apply([&](Document& doc, gbe::Diagnostics&) {
                    return doc.setComponentField(objectId, componentId, "priority", value, s);
                });
            });
            connect(priority_, &QSpinBox::editingFinished, this, [this] { session_ = 0; });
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
    for (const char* type : {"Transform", "SpriteRenderer"}) {
        menu->addAction(type, this, [this, objectId, type = std::string(type)] {
            const auto& assets = state_->document().project().assets;
            const std::string firstSprite = assets.empty() ? "" : assets.front().id;
            state_->apply([&](Document& doc, gbe::Diagnostics& diags) {
                return doc.addComponent(objectId, type, firstSprite, diags);
            });
        });
    }
    add->setMenu(menu);
    column->addWidget(add, 0, Qt::AlignLeft);
    column->addStretch();
}

void InspectorPanel::updateValues() {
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
        auto priority = renderer->fields.find("priority");
        if (priority != renderer->fields.end() && priority->is_number_integer()) setIfDifferent(priority_, priority->get<int>());
    }
}
