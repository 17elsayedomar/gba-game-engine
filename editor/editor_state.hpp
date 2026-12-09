#pragma once
// =============================================================================
// EditorState: the one object every panel talks to.
//
// It owns the open project (a core gbe::editor::Document), remembers which
// object is selected, and tells all panels when something changed (Qt signals).
// Panels never talk to each other directly: the Scene view moves an object
// through EditorState, EditorState emits documentChanged(), and the Inspector
// and Hierarchy refresh themselves. This keeps every panel simple and
// independent of the others.
// =============================================================================

#include <QObject>
#include <QPixmap>
#include <QString>

#include <filesystem>
#include <map>
#include <optional>
#include <string>

#include "gbe/common/diagnostics.hpp"
#include "gbe/editor/document.hpp"

enum class LogLevel { Info, Warning, Error, Build };

class EditorState : public QObject {
    Q_OBJECT
public:
    explicit EditorState(QObject* parent = nullptr) : QObject(parent) {}

    bool hasDocument() const { return document_.has_value(); }
    gbe::editor::Document& document() { return *document_; }
    const gbe::editor::Document& document() const { return *document_; }

    bool openProject(const std::filesystem::path& root);

    // Runs one edit on the document, shows its messages in the Console, and
    // tells every panel when something changed. `change` returns true if it
    // changed the scene, e.g.
    //   state.apply([&](auto& doc, auto& diags) { return doc.renameObject(id, name, diags); });
    template <typename Change>
    bool apply(Change&& change) {
        if (!document_) return false;
        gbe::Diagnostics diags;
        const bool changed = change(*document_, diags);
        report(diags);
        if (changed) notifyChanged();
        return changed;
    }
    void notifyChanged();

    const std::string& selected() const { return selected_; }
    void select(const std::string& objectId);

    // One frame of the sprite as the GBA shows it. Null pixmap if unusable.
    QPixmap pixmapFor(const std::string& assetId, int frame = 0);
    // 240×160 preview of a background tilemap asset (Mode 0 BG0). Null if unusable.
    QPixmap pixmapForTilemap(const std::string& assetId);

    void log(LogLevel level, const QString& text);
    void report(const gbe::Diagnostics& diags);

signals:
    void projectOpened();
    void documentChanged();
    void selectionChanged();
    // `file`/`line` are set for compiler messages, so the Console can open the file.
    void logMessage(LogLevel level, const QString& text, const QString& file, int line);

private:
    std::optional<gbe::editor::Document> document_;
    std::string selected_;
    std::map<std::string, QPixmap> pixmaps_;
};
