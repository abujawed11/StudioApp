#pragma once

// Drives playback from the UI thread: a precise timer polls the PlaybackEngine,
// hands due frames to the preview and moves the session playhead along with the
// audio clock. Any playhead change that the controller did not make itself (a
// scrub, a keyboard step, Go to Start) pauses playback.

#include "studio/playback/PlaybackEngine.h"

#include <QObject>
#include <QString>

#include <memory>

class QTimer;

namespace studio::editor {
class EditorSession;
}

namespace studio::ui {

class PreviewWidget;

class PlaybackController final : public QObject {
    Q_OBJECT

public:
    PlaybackController(editor::EditorSession& session, PreviewWidget& preview, QObject* parent = nullptr);
    ~PlaybackController() override;

    // Replaces the playable source (stops playback first). nullptr: nothing to play.
    // `note` explains a limitation, e.g. no audio device ("playing without sound").
    void setSource(std::unique_ptr<playback::PlaybackEngine> engine, const QString& note = QString());

    [[nodiscard]] bool canPlay() const noexcept { return engine_ != nullptr; }
    [[nodiscard]] bool isPlaying() const noexcept { return engine_ && engine_->isPlaying(); }
    [[nodiscard]] QString note() const { return note_; }
    [[nodiscard]] QString outputDescription() const;
    [[nodiscard]] playback::PlaybackStats stats() const;

    void toggle();
    void play();
    void pause();

signals:
    void stateChanged();                    // canPlay() or isPlaying() changed
    void playbackFailed(const QString& message);

private:
    void tick();
    void stopTimer(bool requestStill);
    void onPlayheadChanged();

    editor::EditorSession& session_;
    PreviewWidget& preview_;
    std::unique_ptr<playback::PlaybackEngine> engine_;
    QString note_;
    QTimer* timer_ = nullptr;
    bool movingPlayhead_ = false;  // true while tick() sets the playhead
};

}  // namespace studio::ui
