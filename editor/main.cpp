// =============================================================================
// gbe_editor — the GBA Game Engine editor.
//
//   gbe_editor [project folder or .gbeproj file] [options]
//
// Without one it reopens the last project. Options for automated checks:
//   --log <file>          also write every Console message to <file>
//   --play                press Play once the window is shown
//   --screenshot <file>   save a picture of the window (after --play: once
//                         mGBA has started or Play failed), then quit
//   --quit-after <ms>     quit after this many milliseconds
// =============================================================================

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPalette>
#include <QScreen>
#include <QSettings>
#include <QStyleFactory>
#include <QTextStream>
#include <QTimer>

#include "editor_state.hpp"
#include "main_window.hpp"
#include "play_controller.hpp"

namespace {

// A dark theme: easier on the eyes for long sessions, and the GBA screen
// stands out. Fusion is Qt's own style and looks the same on every system.
void applyDarkTheme(QApplication& app) {
    app.setStyle(QStyleFactory::create("Fusion"));
    QPalette p;
    p.setColor(QPalette::Window, QColor(45, 45, 50));
    p.setColor(QPalette::WindowText, QColor(220, 220, 225));
    p.setColor(QPalette::Base, QColor(30, 30, 34));
    p.setColor(QPalette::AlternateBase, QColor(45, 45, 50));
    p.setColor(QPalette::ToolTipBase, QColor(60, 60, 66));
    p.setColor(QPalette::ToolTipText, QColor(230, 230, 235));
    p.setColor(QPalette::Text, QColor(220, 220, 225));
    p.setColor(QPalette::Button, QColor(55, 55, 62));
    p.setColor(QPalette::ButtonText, QColor(220, 220, 225));
    p.setColor(QPalette::Highlight, QColor(60, 120, 200));
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Disabled, QPalette::Text, QColor(120, 120, 128));
    p.setColor(QPalette::Disabled, QPalette::WindowText, QColor(120, 120, 128));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(120, 120, 128));
    app.setPalette(p);
}

}  // namespace

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QApplication::setOrganizationName("GBA Game Engine");
    QApplication::setApplicationName("GBA Game Engine Editor");
    applyDarkTheme(app);

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addPositionalArgument("project", "Project folder (the one with the .gbeproj file)");
    QCommandLineOption logOption("log", "Write Console messages to <file>.", "file");
    QCommandLineOption playOption("play", "Press Play once the window is shown.");
    QCommandLineOption screenshotOption("screenshot", "Save a picture of the window to <file>, then quit.", "file");
    QCommandLineOption quitOption("quit-after", "Quit after <ms> milliseconds.", "ms");
    parser.addOptions({logOption, playOption, screenshotOption, quitOption});
    parser.process(app);

    EditorState state;
    PlayController play(&state);
    MainWindow window(&state, &play);

    std::unique_ptr<QFile> logFile;
    if (parser.isSet(logOption)) {
        logFile = std::make_unique<QFile>(parser.value(logOption));
        if (logFile->open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
            QObject::connect(&state, &EditorState::logMessage, [&logFile](LogLevel, const QString& text, const QString&, int) {
                QTextStream(logFile.get()) << text << "\n";
                logFile->flush();
            });
        }
    }

    window.resize(1280, 800);
    window.showMaximized();

    QString project = parser.positionalArguments().value(0);
    if (project.isEmpty()) {
        // A remembered project may have been moved or deleted since; that is not an error.
        project = QSettings().value("lastProject").toString();
        if (!project.isEmpty() && !QFileInfo(project).isDir()) {
            state.log(LogLevel::Info, "The last project (" + QDir::toNativeSeparators(project) +
                                          ") no longer exists. Open or create one in the File menu.");
            QSettings().remove("lastProject");
            project.clear();
        }
    }
    if (!project.isEmpty()) window.openProject(project.toStdWString());

    auto takeScreenshot = [&] {
        window.grab().save(parser.value(screenshotOption));
        app.quit();
    };
    if (parser.isSet(playOption)) {
        QTimer::singleShot(300, &play, &PlayController::play);
        if (parser.isSet(screenshotOption)) {
            QObject::connect(&play, &PlayController::finished, &window, [&] { QTimer::singleShot(500, takeScreenshot); });
        }
    } else if (parser.isSet(screenshotOption)) {
        QTimer::singleShot(1500, takeScreenshot);
    }
    if (parser.isSet(quitOption)) QTimer::singleShot(parser.value(quitOption).toInt(), &app, &QApplication::quit);
    return app.exec();
}
