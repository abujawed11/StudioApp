#include "studio/ui/PlaybackController.h"

#include "studio/editor/EditorSession.h"
#include "studio/ui/Preview.h"

#include <QElapsedTimer>
#include <QTimer>

namespace studio::ui {

using core::Duration;
using core::SourceTime;
using core::TimelineTime;

namespace {
constexpr int kTickMilliseconds = 4;  // well under one frame at 60 fps; frames are shown when due
}

PlaybackController::PlaybackController(editor::EditorSession& session, PreviewWidget& preview, QObject* parent)
    : QObject(parent), session_(session), preview_(preview) {
    setObjectName(QStringLiteral("playbackController"));
    timer_ = new QTimer(this);
    timer_->setTimerType(Qt::PreciseTimer);
    timer_->setInterval(kTickMilliseconds);
    connect(timer_, &QTimer::timeout, this, &PlaybackController::tick);
    connect(&session_, &editor::EditorSession::playheadChanged, this, &PlaybackController::onPlayheadChanged);
}

PlaybackController::~PlaybackController() {
    // The preview may already be gone during window teardown: only stop the engine here.
    timer_->stop();
    engine_.reset();
}

QString PlaybackController::outputDescription() const {
    return engine_ ? QString::fromStdString(engine_->sink().description()) : QString();
}

playback::PlaybackStats PlaybackController::stats() const {
    return engine_ ? engine_->stats() : playback::PlaybackStats{};
}

void PlaybackController::setSource(std::unique_ptr<playback::PlaybackEngine> engine, const QString& note) {
    if (isPlaying()) stopTimer(/*requestStill=*/true);
    engine_ = std::move(engine);
    note_ = note;
    if (engine_) qInfo("playback output: %s", qPrintable(outputDescription()));
    emit stateChanged();
}

void PlaybackController::toggle() {
    isPlaying() ? pause() : play();
}

void PlaybackController::play() {
    if (!engine_ || engine_->isPlaying()) return;
    SourceTime from = SourceTime::fromOffset(session_.playhead().sinceOrigin());
    // At (or in the last frame before) the end, start again from the beginning.
    const Duration oneFrame = core::frameStart(core::FrameIndex{1}, session_.frameRate());
    if (from.sinceOrigin() + oneFrame >= engine_->length()) from = SourceTime::origin();

    QElapsedTimer started;
    started.start();
    if (auto r = engine_->play(from); !r) {
        qWarning("playback failed to start: %s", r.error().message.c_str());
        emit playbackFailed(tr("Playback could not start: %1").arg(QString::fromStdString(r.error().message)));
        return;
    }
    qDebug("playback started at %.3f s in %lld ms", from.sinceOrigin().toSecondsApprox(),
           static_cast<long long>(started.elapsed()));
    preview_.setPlaybackActive(true);
    tick();  // shows the first frame and moves the playhead now
    timer_->start();
    emit stateChanged();
}

void PlaybackController::pause() {
    if (!isPlaying()) return;
    stopTimer(/*requestStill=*/true);
    emit stateChanged();
}

void PlaybackController::stopTimer(bool requestStill) {
    timer_->stop();
    const auto stats = engine_->stats();
    engine_->pause();
    qDebug("playback paused: shown %lld, dropped %lld, underrun %lld audio frames",
           static_cast<long long>(stats.framesShown), static_cast<long long>(stats.framesDropped),
           static_cast<long long>(stats.audioUnderrunFrames));
    if (requestStill) preview_.setPlaybackActive(false);  // redraws the still frame at the playhead
}

void PlaybackController::tick() {
    if (!engine_ || !engine_->isPlaying()) return;
    if (auto frame = engine_->frameForPosition()) preview_.showPlaybackFrame(*frame);

    const bool finished = engine_->finished();
    movingPlayhead_ = true;
    session_.setPlayhead(finished ? session_.contentEnd()
                                  : TimelineTime::fromOffset(engine_->position().sinceOrigin()));
    movingPlayhead_ = false;

    QString failure;
    if (engine_->sink().deviceLost()) {
        failure = tr("The audio device was disconnected. Playback stopped.");
    } else if (const auto error = engine_->error()) {
        failure = tr("Playback stopped: %1").arg(QString::fromStdString(error->message));
    }
    if (finished || !failure.isEmpty()) {
        pause();
        if (!failure.isEmpty()) {
            qWarning("%s", qPrintable(failure));
            emit playbackFailed(failure);
        }
    }
}

void PlaybackController::onPlayheadChanged() {
    if (!movingPlayhead_ && isPlaying()) pause();  // the user moved the playhead
}

}  // namespace studio::ui
