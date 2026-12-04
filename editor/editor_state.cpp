#include "editor_state.hpp"

#include <QImage>

#include "gbe/assets/sprite_converter.hpp"

bool EditorState::openProject(const std::filesystem::path& root) {
    gbe::Diagnostics diags;
    auto opened = gbe::editor::Document::open(root, diags);
    report(diags);
    if (!opened) return false;
    document_ = std::move(*opened);
    selected_.clear();
    pixmaps_.clear();
    log(LogLevel::Info, QString("Opened project %1 (%2)")
                            .arg(QString::fromStdString(document_->project().settings.name),
                                 QString::fromStdString(root.generic_string())));
    emit projectOpened();
    emit documentChanged();
    emit selectionChanged();
    return true;
}

void EditorState::notifyChanged() {
    // An undo can remove the selected object; then nothing is selected.
    if (!selected_.empty() && !gbe::editor::findObject(document_->scene(), selected_)) {
        selected_.clear();
        emit selectionChanged();
    }
    emit documentChanged();
}

void EditorState::select(const std::string& objectId) {
    if (objectId == selected_) return;
    selected_ = objectId;
    emit selectionChanged();
}

QPixmap EditorState::pixmapFor(const std::string& assetId) {
    auto cached = pixmaps_.find(assetId);
    if (cached != pixmaps_.end()) return cached->second;
    QPixmap pixmap;
    if (const gbe::assets::ConvertedSprite* sprite = document_->sprite(assetId)) {
        gbe::assets::Image image = gbe::assets::toImage(*sprite);
        // QImage only borrows the bytes, so copy() makes it own them.
        QImage view(image.rgba.data(), image.width, image.height, image.width * 4, QImage::Format_RGBA8888);
        pixmap = QPixmap::fromImage(view.copy());
    }
    pixmaps_[assetId] = pixmap;
    return pixmap;
}

void EditorState::log(LogLevel level, const QString& text) { emit logMessage(level, text, {}, 0); }

void EditorState::report(const gbe::Diagnostics& diags) {
    for (const gbe::Diagnostic& d : diags.items()) {
        std::string where = d.file;
        if (d.line > 0) where += ":" + std::to_string(d.line);
        QString text = QString::fromStdString(d.file.empty() ? d.message : where + ": " + d.message);
        emit logMessage(d.severity == gbe::Severity::Error ? LogLevel::Error : LogLevel::Warning, text,
                        QString::fromStdString(d.file), d.line);
    }
}
