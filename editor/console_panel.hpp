#pragma once
// =============================================================================
// ConsolePanel: messages from the editor, the code generator and the build.
// Compiler errors and warnings are shown in color with file and line;
// double-click one to open that file in your usual code editor.
// =============================================================================

#include <QWidget>

enum class LogLevel;
class EditorState;
class QCheckBox;
class QListWidget;

class ConsolePanel : public QWidget {
    Q_OBJECT
public:
    explicit ConsolePanel(EditorState* state, QWidget* parent = nullptr);

public slots:
    void add(LogLevel level, const QString& text, const QString& file, int line);
    void clear();

private:
    EditorState* state_;
    QListWidget* list_;
    QCheckBox* showBuild_;
};
