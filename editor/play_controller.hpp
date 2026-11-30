#pragma once
// =============================================================================
// PlayController: what the Play button does.
//
//   1. generate  write generated/ from the editor's current state (it does not
//                need to be saved first; your scene file is not touched)
//   2. build     run make with devkitARM (on a background thread, so the
//                window stays responsive; output goes to the Console)
//   3. run       start mGBA with the ROM. An mGBA started by an earlier Play
//                is closed first, so only one game window is open.
//
// Every step is timed and the times are written to the Console.
// =============================================================================

#include <QElapsedTimer>
#include <QObject>

#include <string>

#include "gbe/build/make_runner.hpp"

class EditorState;
class QProcess;
class QThread;

class PlayController : public QObject {
    Q_OBJECT
public:
    explicit PlayController(EditorState* state, QObject* parent = nullptr);
    ~PlayController() override;

    bool isBusy() const { return thread_ != nullptr; }

public slots:
    void play();

signals:
    void busyChanged(bool busy);
    // Sent when mGBA was started (seconds since Play was pressed), or when a step failed.
    void finished(bool ok, double seconds);

private:
    void buildFinished();
    void fail(const QString& message);

    EditorState* state_;
    QThread* thread_ = nullptr;
    QProcess* emulator_ = nullptr;
    QElapsedTimer clock_;
    double generateSeconds_ = 0;
    gbe::build::MakeResult result_;  // written by the build thread, read after it ended
};
