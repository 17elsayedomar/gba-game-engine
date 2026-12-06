#pragma once
// =============================================================================
// GeneratedCodePanel: a read-only preview of the gen_* files Play would write.
//
// The texts come from the in-memory scene (unsaved edits included), not from
// disk. Editing belongs in the scene and in scripts/; generated/ is never
// hand-edited (D-012). Refresh is limited to about 10 times per second so a
// drag does not re-highlight the whole file on every mouse move (D-003).
// =============================================================================

#include <QSyntaxHighlighter>
#include <QWidget>

#include <map>
#include <string>

class EditorState;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QShowEvent;
class QTimer;

// Simple C++ colors for the dark theme. Qt only re-highlights lines that change.
class CppHighlighter : public QSyntaxHighlighter {
public:
    using QSyntaxHighlighter::QSyntaxHighlighter;

protected:
    void highlightBlock(const QString& text) override;
};

class GeneratedCodePanel : public QWidget {
    Q_OBJECT
public:
    explicit GeneratedCodePanel(EditorState* state, QWidget* parent = nullptr);

public slots:
    void refresh();

protected:
    void showEvent(QShowEvent* event) override;

private:
    void scheduleRefresh();
    void showFile(const QString& name);

    EditorState* state_;
    QComboBox* files_;
    QPlainTextEdit* text_;
    QLabel* status_;
    QTimer* timer_;
    std::map<std::string, std::string> contents_;  // file name -> full text
};
