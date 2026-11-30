#include "hierarchy_panel.hpp"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <map>

#include "editor_state.hpp"

namespace {
constexpr int kIdRole = Qt::UserRole;
}

HierarchyPanel::HierarchyPanel(EditorState* state, QWidget* parent)
    : QWidget(parent), state_(state), tree_(new QTreeWidget) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    auto* buttons = new QHBoxLayout;
    auto* create = new QPushButton("+ Create");
    create->setToolTip("Create an empty GameObject (Ctrl+Shift+N)");
    auto* remove = new QPushButton("Delete");
    remove->setToolTip("Delete the selected object and its children (Del)");
    buttons->addWidget(create);
    buttons->addWidget(remove);
    buttons->addStretch();
    layout->addLayout(buttons);
    layout->addWidget(tree_);

    tree_->setHeaderHidden(true);
    tree_->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    connect(create, &QPushButton::clicked, this, &HierarchyPanel::createRequested);
    connect(remove, &QPushButton::clicked, this, &HierarchyPanel::deleteRequested);

    connect(tree_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* item) {
        if (updating_) return;
        state_->select(item ? item->data(0, kIdRole).toString().toStdString() : std::string());
    });
    // The user finished typing a new name.
    connect(tree_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem* item) {
        if (updating_) return;
        const std::string id = item->data(0, kIdRole).toString().toStdString();
        const std::string name = item->text(0).trimmed().toStdString();
        // Renaming rebuilds the tree, which deletes `item`. Doing that inside
        // the item's own signal is unsafe, so the rename runs right after it.
        QMetaObject::invokeMethod(this, [this, id, name] {
            bool renamed = state_->apply([&](gbe::editor::Document& doc, gbe::Diagnostics& diags) {
                return doc.renameObject(id, name, diags);
            });
            if (!renamed) {  // empty or unchanged name: show the stored name again
                shape_.clear();
                rebuild();
            }
        }, Qt::QueuedConnection);
    });
    connect(state_, &EditorState::documentChanged, this, &HierarchyPanel::rebuild);
    connect(state_, &EditorState::selectionChanged, this, &HierarchyPanel::syncSelection);
}

void HierarchyPanel::rebuild() {
    if (!state_->hasDocument()) return;
    const auto& scene = state_->document().scene();
    // Rebuilding the tree during a drag (60 times a second) would be wasted
    // work and would close an open rename box, so only rebuild when the tree
    // would actually look different.
    std::string shape;
    for (const auto& o : scene.objects) shape += o.id + "|" + o.name + "|" + o.parent.value_or("") + "\n";
    if (shape == shape_) return;
    shape_ = shape;

    updating_ = true;
    tree_->clear();
    std::map<std::string, QTreeWidgetItem*> byId;
    for (const auto& o : scene.objects) {
        auto* item = new QTreeWidgetItem({QString::fromStdString(o.name)});
        item->setData(0, kIdRole, QString::fromStdString(o.id));
        item->setFlags(item->flags() | Qt::ItemIsEditable);
        byId[o.id] = item;
    }
    for (const auto& o : scene.objects) {
        auto parent = o.parent ? byId.find(*o.parent) : byId.end();
        if (parent != byId.end()) {
            parent->second->addChild(byId[o.id]);
        } else {
            tree_->addTopLevelItem(byId[o.id]);
        }
    }
    tree_->expandAll();
    updating_ = false;
    syncSelection();
}

void HierarchyPanel::syncSelection() {
    updating_ = true;
    QTreeWidgetItem* found = nullptr;
    const QString id = QString::fromStdString(state_->selected());
    for (QTreeWidgetItemIterator it(tree_); *it; ++it) {
        if ((*it)->data(0, kIdRole).toString() == id) found = *it;
    }
    tree_->setCurrentItem(found);
    if (!found) tree_->clearSelection();
    updating_ = false;
}
