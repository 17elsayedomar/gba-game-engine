#include "play_controller.hpp"

#include <QProcess>
#include <QThread>

#include "editor_state.hpp"
#include "gbe/build/build_log.hpp"
#include "gbe/build/locations.hpp"

PlayController::PlayController(EditorState* state, QObject* parent) : QObject(parent), state_(state) {}

PlayController::~PlayController() {
    // make cannot be interrupted safely; wait for it so the thread does not
    // outlive the objects it reports to.
    if (thread_) thread_->wait();
    if (emulator_) {
        emulator_->disconnect();
        emulator_->kill();
        emulator_->waitForFinished(2000);
    }
}

void PlayController::fail(const QString& message) {
    state_->log(LogLevel::Error, "Play stopped: " + message);
    emit finished(false, clock_.elapsed() / 1000.0);
}

void PlayController::play() {
    if (isBusy() || !state_->hasDocument()) return;
    clock_.start();
    state_->log(LogLevel::Info, "Play: generating code...");

    // 1. Generate (fast, and it reads the document, so it stays on this thread).
    gbe::Diagnostics diags;
    auto generated = state_->document().generate(diags);
    state_->report(diags);
    if (!generated) return fail("the scene has errors (see above)");
    generateSeconds_ = clock_.elapsed() / 1000.0;
    state_->log(LogLevel::Info, QString("generated/: %1 written, %2 unchanged, %3 removed")
                                    .arg(generated->written)
                                    .arg(generated->unchanged)
                                    .arg(generated->removed));

    // 2. Build on a background thread. It gets copies of everything it needs and
    // never touches the document, so no locking is required.
    std::string error;
    auto toolchain = gbe::build::findToolchain(error);
    if (!toolchain) return fail(QString::fromStdString(error));
    const std::filesystem::path root = state_->document().root();
    state_->log(LogLevel::Info, "Play: building with make...");

    thread_ = QThread::create([this, toolchain = *toolchain, root] {
        result_ = gbe::build::runMake(toolchain, root, "", [this](const std::string& line) {
            QString text = QString::fromStdString(line).trimmed();
            // Hand each line to the window's thread; widgets may only be used there.
            QMetaObject::invokeMethod(state_, [state = state_, text] { state->log(LogLevel::Build, text); },
                                      Qt::QueuedConnection);
        });
    });
    connect(thread_, &QThread::finished, this, &PlayController::buildFinished);
    emit busyChanged(true);
    thread_->start();
}

void PlayController::buildFinished() {
    thread_->deleteLater();
    thread_ = nullptr;
    emit busyChanged(false);

    // Compiler errors and warnings, with file and line, always shown in the Console.
    int errors = 0;
    for (const auto& m : gbe::build::parseCompilerOutput(result_.output)) {
        using Kind = gbe::build::CompilerMessage::Kind;
        const QString where = m.line > 0 ? QString("%1:%2:%3").arg(QString::fromStdString(m.file)).arg(m.line).arg(m.column)
                                         : QString::fromStdString(m.file);
        const QString kind = m.kind == Kind::Error ? "error" : m.kind == Kind::Warning ? "warning" : "note";
        errors += m.kind == Kind::Error;
        emit state_->logMessage(m.kind == Kind::Error ? LogLevel::Error : m.kind == Kind::Warning ? LogLevel::Warning : LogLevel::Info,
                                QString("%1: %2: %3").arg(where, kind, QString::fromStdString(m.message)),
                                QString::fromStdString(m.file), m.line);
    }
    if (result_.exitCode != 0) {
        return fail(QString("make failed (exit code %1, %2 compiler %3)")
                        .arg(result_.exitCode)
                        .arg(errors)
                        .arg(errors == 1 ? "error" : "errors"));
    }
    const double buildSeconds = result_.seconds;

    // 3. Run.
    auto rom = state_->document().romPath();
    if (!rom) return fail("make finished, but no .gba file was found in the project folder");
    std::string error;
    auto emulator = gbe::build::findEmulator(error);
    if (!emulator) return fail(QString::fromStdString(error));
    if (emulator_) {
        emulator_->disconnect();
        emulator_->kill();
        emulator_->waitForFinished(2000);
        emulator_->deleteLater();
    }
    emulator_ = new QProcess(this);
    emulator_->setProgram(QString::fromStdWString(emulator->wstring()));
    emulator_->setArguments({QString::fromStdWString(rom->wstring())});
    emulator_->start();
    if (!emulator_->waitForStarted(5000)) return fail("mGBA did not start");

    const double total = clock_.elapsed() / 1000.0;
    state_->log(LogLevel::Info, QString("Play: mGBA started with %1 after %2 s (generate %3 s, make %4 s)")
                                    .arg(QString::fromStdWString(rom->filename().wstring()))
                                    .arg(total, 0, 'f', 2)
                                    .arg(generateSeconds_, 0, 'f', 2)
                                    .arg(buildSeconds, 0, 'f', 2));
    emit finished(true, total);
}
