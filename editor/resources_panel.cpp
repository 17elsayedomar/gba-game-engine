#include "resources_panel.hpp"

#include <QFormLayout>
#include <QLabel>
#include <QProgressBar>
#include <QTimer>

#include "editor_state.hpp"

namespace {
QProgressBar* makeBar(int max, const QString& tip) {
    auto* bar = new QProgressBar;
    bar->setRange(0, max);
    bar->setFormat("%v / %m");
    bar->setToolTip(tip);
    return bar;
}
}  // namespace

ResourcesPanel::ResourcesPanel(EditorState* state, QWidget* parent)
    : QWidget(parent),
      state_(state),
      sprites_(makeBar(gbe::editor::ResourceUsage::kMaxSprites, "Sprite entries in OAM (one per object with a sprite)")),
      tiles_(makeBar(gbe::editor::ResourceUsage::kMaxTiles,
                     "8x8 sprite tiles in video memory (an image used several times counts once)")),
      banks_(makeBar(gbe::editor::ResourceUsage::kMaxBanks, "16-color sprite palettes (one per different image)")),
      status_(new QLabel),
      timer_(new QTimer(this)) {
    auto* form = new QFormLayout(this);
    form->addRow("Sprites", sprites_);
    form->addRow("Sprite tiles", tiles_);
    form->addRow("Palette banks", banks_);
    status_->setWordWrap(true);
    status_->setEnabled(false);
    form->addRow(status_);

    // Planning reads the images, so wait until the user pauses (e.g. stops dragging).
    timer_->setSingleShot(true);
    timer_->setInterval(250);
    connect(timer_, &QTimer::timeout, this, &ResourcesPanel::refresh);
    connect(state_, &EditorState::documentChanged, timer_, qOverload<>(&QTimer::start));
}

void ResourcesPanel::refresh() {
    if (!state_->hasDocument()) return;
    gbe::Diagnostics diags;
    auto usage = state_->document().resources(diags);
    if (!usage) {
        status_->setText("Cannot plan the scene right now; press Play to see the errors.");
        return;
    }
    sprites_->setValue(usage->sprites);
    tiles_->setValue(usage->tiles);
    banks_->setValue(usage->banks);
    status_->setText("Same planning as the build. Memory sizes (ROM, RAM) come later.");
}
