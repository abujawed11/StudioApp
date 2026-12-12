#include "studio/editor/EditorSession.h"

#include <algorithm>
#include <string>

namespace studio::editor {

using namespace studio::core;

EditorSession::EditorSession(QObject* parent) : QObject(parent) {
    history_.setChangedCallback([this] { onHistoryChanged(); });
}

FrameIndex EditorSession::playheadFrame() const {
    return frameAt(playhead_.sinceOrigin(), frameRate_);
}

void EditorSession::setPlayhead(TimelineTime t) {
    if (t < TimelineTime::origin()) {
        t = TimelineTime::origin();
    }
    const FrameIndex frame = frameAt(t.sinceOrigin(), frameRate_, Rounding::NearestHalfAwayFromZero);
    const TimelineTime snapped = TimelineTime::fromOffset(frameStart(frame, frameRate_));
    if (snapped != playhead_) {
        playhead_ = snapped;
        emit playheadChanged();
    }
}

void EditorSession::stepFrames(std::int64_t frames) {
    const std::int64_t target = std::max<std::int64_t>(0, playheadFrame().value + frames);
    setPlayhead(TimelineTime::fromOffset(frameStart(FrameIndex{target}, frameRate_)));
}

void EditorSession::stepBy(Duration d) {
    setPlayhead(playhead_ + d);
}

TimelineTime EditorSession::contentEnd() const {
    TimelineTime end = markers_.empty() ? TimelineTime::origin() : markers_.markers().back().time;
    if (previewSourceLength_ && *previewSourceLength_ > Duration{}) {
        const FrameIndex frames = frameAt(*previewSourceLength_, frameRate_, Rounding::Up);
        const TimelineTime lastFrame = TimelineTime::fromOffset(frameStart(FrameIndex{frames.value - 1}, frameRate_));
        end = std::max(end, lastFrame);
    }
    return end;
}

void EditorSession::setPreviewSource(const QString& name, std::optional<Duration> length) {
    if (name.isEmpty()) length.reset();
    if (name == previewSourceName_ && length == previewSourceLength_) return;
    previewSourceName_ = name;
    previewSourceLength_ = length;
    emit previewSourceChanged();
}

void EditorSession::selectMarker(std::optional<MarkerId> id) {
    if (id && markers_.find(*id) == nullptr) {
        id.reset();
    }
    if (id != selectedMarker_) {
        selectedMarker_ = id;
        emit selectionChanged();
    }
}

Result<void> EditorSession::addMarkerAtPlayhead() {
    const auto& all = markers_.markers();
    if (std::any_of(all.begin(), all.end(), [&](const Marker& m) { return m.time == playhead_; })) {
        return Error{ErrorCode::AlreadyExists, "a marker already exists at the playhead"};
    }
    Marker marker{MarkerId::generate(), playhead_, "Marker " + std::to_string(nextMarkerNumber_)};
    const MarkerId id = marker.id;
    if (auto r = history_.execute(makeAddMarkerCommand(markers_, std::move(marker))); !r.ok()) {
        return r;
    }
    ++nextMarkerNumber_;
    selectMarker(id);
    return {};
}

Result<void> EditorSession::deleteSelectedMarker() {
    if (!selectedMarker_) {
        return Error{ErrorCode::InvalidArgument, "no marker selected"};
    }
    return history_.execute(makeRemoveMarkerCommand(markers_, *selectedMarker_));
}

bool EditorSession::undo() {
    return history_.undo();
}

Result<void> EditorSession::redo() {
    return history_.redo();
}

void EditorSession::onHistoryChanged() {
    // Markers are the only document data so far; any history step may change them.
    emit markersChanged();
    if (selectedMarker_ && markers_.find(*selectedMarker_) == nullptr) {
        selectedMarker_.reset();
        emit selectionChanged();
    }
    emit historyChanged();
}

}  // namespace studio::editor
