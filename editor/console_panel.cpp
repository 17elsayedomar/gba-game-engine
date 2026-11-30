#include "console_panel.hpp"

#include <QCheckBox>
#include <QDesktopServices>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QListWidget>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

#include "editor_state.hpp"

namespace {
constexpr int kFileRole = Qt::UserRole;
constexpr int kBuildRole = Qt::UserRole + 1;
}  // namespace

ConsolePanel::ConsolePanel(EditorState* state, QWidget* parent)
    : QWidget(parent), state_(state), list_(new QListWidget), showBuild_(new QCheckBox("Show full build output")) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    auto* bar = new QHBoxLayout;
    auto* clearButton = new QPushButton("Clear");
    bar->addWidget(clearButton);
    bar->addWidget(showBuild_);
    bar->addStretch();
    layout->addLayout(bar);
    layout->addWidget(list_);
    list_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    showBuild_->setChecked(false);  // errors and warnings are always shown

    connect(clearButton, &QPushButton::clicked, this, &ConsolePanel::clear);
    connect(showBuild_, &QCheckBox::toggled, this, [this](bool show) {
        for (int i = 0; i < list_->count(); ++i) {
            QListWidgetItem* item = list_->item(i);
            if (item->data(kBuildRole).toBool()) item->setHidden(!show);
        }
    });
    connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        const QString file = item->data(kFileRole).toString();
        if (file.isEmpty() || !state_->hasDocument()) return;
        std::filesystem::path path = file.toStdWString();
        // GCC prints MSYS paths ("/c/Users/...") for files outside the project.
        if (file.size() > 3 && file[0] == '/' && file[2] == '/') {
            path = (QString(file[1]) + ":" + file.mid(2)).toStdWString();
        } else if (path.is_relative()) {
            path = state_->document().root() / path;
        }
        QDesktopServices::openUrl(QUrl::fromLocalFile(QString::fromStdWString(path.wstring())));
    });
    connect(state_, &EditorState::logMessage, this, &ConsolePanel::add);
}

void ConsolePanel::add(LogLevel level, const QString& text, const QString& file, int line) {
    auto* item = new QListWidgetItem(text);
    switch (level) {
        case LogLevel::Error: item->setForeground(QColor(240, 90, 90)); break;
        case LogLevel::Warning: item->setForeground(QColor(230, 180, 60)); break;
        case LogLevel::Build:
            item->setForeground(QColor(140, 140, 150));
            item->setData(kBuildRole, true);
            break;
        case LogLevel::Info: break;
    }
    if (!file.isEmpty()) {
        item->setData(kFileRole, file);
        item->setToolTip(line > 0 ? QString("Double-click to open %1 (line %2)").arg(file).arg(line)
                                  : QString("Double-click to open %1").arg(file));
    }
    list_->addItem(item);
    // Only works once the item is in the list.
    if (level == LogLevel::Build) item->setHidden(!showBuild_->isChecked());
    list_->scrollToBottom();
}

void ConsolePanel::clear() { list_->clear(); }
