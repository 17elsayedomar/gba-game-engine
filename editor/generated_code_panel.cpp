#include "generated_code_panel.hpp"

#include <QHBoxLayout>
#include <QComboBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QFontDatabase>
#include <QRegularExpression>
#include <QScrollBar>
#include <QShowEvent>
#include <QTimer>
#include <QVBoxLayout>

#include "editor_state.hpp"
#include "gbe/common/diagnostics.hpp"

void CppHighlighter::highlightBlock(const QString& text) {
    static const QRegularExpression keyword(R"(\b(static|const|extern|nullptr|int|bool|void|struct|return|namespace|using|if|else|while|for|true|false)\b)");
    static const QRegularExpression number(R"(\b\d+(\.\d+)?\b)");
    static const QRegularExpression string(R"("[^"]*")");
    auto paint = [&](const QRegularExpression& pattern, QColor color) {
        for (auto it = pattern.globalMatch(text); it.hasNext();) {
            auto match = it.next();
            setFormat(static_cast<int>(match.capturedStart()), static_cast<int>(match.capturedLength()), color);
        }
    };
    QString trimmed = text.trimmed();
    if (trimmed.startsWith('#')) {
        setFormat(0, static_cast<int>(text.size()), QColor(200, 120, 220));
        return;
    }
    paint(keyword, QColor(110, 160, 255));
    paint(number, QColor(230, 170, 90));
    paint(string, QColor(220, 140, 120));
    const qsizetype comment = text.indexOf("//");
    if (comment >= 0) {
        setFormat(static_cast<int>(comment), static_cast<int>(text.size() - comment), QColor(110, 190, 110));
    }
}

GeneratedCodePanel::GeneratedCodePanel(EditorState* state, QWidget* parent)
    : QWidget(parent),
      state_(state),
      files_(new QComboBox),
      text_(new QPlainTextEdit),
      status_(new QLabel),
      timer_(new QTimer(this)) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);

    auto* bar = new QHBoxLayout;
    bar->addWidget(new QLabel("File:"));
    bar->addWidget(files_, 1);
    status_->setEnabled(false);
    status_->setText("read-only preview — what Play would write to generated/");
    bar->addWidget(status_);
    layout->addLayout(bar);

    text_->setReadOnly(true);
    text_->setLineWrapMode(QPlainTextEdit::NoWrap);
    text_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    text_->setPlaceholderText("Open a project to see the generated code.");
    new CppHighlighter(text_->document());
    layout->addWidget(text_);

    timer_->setSingleShot(true);
    timer_->setInterval(100);  // at most ~10 refreshes per second while dragging
    connect(timer_, &QTimer::timeout, this, &GeneratedCodePanel::refresh);
    connect(state_, &EditorState::documentChanged, this, &GeneratedCodePanel::scheduleRefresh);
    connect(state_, &EditorState::projectOpened, this, &GeneratedCodePanel::scheduleRefresh);
    connect(files_, &QComboBox::currentTextChanged, this, &GeneratedCodePanel::showFile);
}

void GeneratedCodePanel::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    refresh();
}

void GeneratedCodePanel::scheduleRefresh() {
    if (!timer_->isActive()) timer_->start();
}

void GeneratedCodePanel::refresh() {
    if (!isVisible()) return;  // refreshed when the tab is shown again

    if (!state_->hasDocument()) {
        contents_.clear();
        files_->clear();
        text_->clear();
        text_->setPlaceholderText("Open a project to see the generated code.");
        return;
    }

    gbe::Diagnostics diags;
    auto files = state_->document().previewGenerated(diags);
    if (!files) {
        contents_.clear();
        files_->clear();
        QString message = "Cannot generate a preview right now.";
        for (const gbe::Diagnostic& d : diags.items()) {
            message += "\n" + QString::fromStdString(d.message);
        }
        text_->setPlainText(message);
        return;
    }

    const QString previous = files_->currentText();
    contents_.clear();
    for (const auto& file : *files) contents_[file.name] = file.content;

    {
        QSignalBlocker block(files_);
        files_->clear();
        for (const auto& [name, _] : contents_) files_->addItem(QString::fromStdString(name));
        int index = files_->findText(previous);
        if (index < 0) index = files_->findText("gen_scene_main.cpp");
        if (index < 0 && files_->count() > 0) index = 0;
        if (index >= 0) files_->setCurrentIndex(index);
    }
    showFile(files_->currentText());
}

void GeneratedCodePanel::showFile(const QString& name) {
    if (name.isEmpty()) {
        text_->clear();
        return;
    }
    const auto it = contents_.find(name.toStdString());
    if (it == contents_.end()) {
        text_->clear();
        return;
    }
    const QString next = QString::fromStdString(it->second);
    if (next == text_->toPlainText()) return;
    const int scroll = text_->verticalScrollBar()->value();
    text_->setPlainText(next);
    text_->verticalScrollBar()->setValue(scroll);
}
