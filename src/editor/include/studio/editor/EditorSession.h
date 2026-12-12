#pragma once

// The in-memory editing session: document data, playhead, selection and undo
// history. Lives on the UI thread. Every document change goes through the
// CommandHistory. Project persistence arrives in Phase 6.

#include "studio/core/Command.h"
#include "studio/core/Markers.h"
#include "studio/core/Result.h"
#include "studio/core/Time.h"

#include <QObject>
#include <QSize>
#include <QString>

#include <cstdint>
#include <optional>

namespace studio::editor {

class EditorSession final : public QObject {
    Q_OBJECT

public:
    explicit EditorSession(QObject* parent = nullptr);

    [[nodiscard]] const core::FrameRate& frameRate() const noexcept { return frameRate_; }
    [[nodiscard]] QSize canvasSize() const noexcept { return canvasSize_; }

    // The playhead always sits on a frame boundary at or after time zero.
    [[nodiscard]] core::TimelineTime playhead() const noexcept { return playhead_; }
    [[nodiscard]] core::FrameIndex playheadFrame() const;
    void setPlayhead(core::TimelineTime t);
    void stepFrames(std::int64_t frames);
    void stepBy(core::Duration d);
    // Start of the last frame of the content: the later of the latest marker and the
    // last frame of the preview source. Time zero when empty.
    [[nodiscard]] core::TimelineTime contentEnd() const;

    // Phase 2: the one imported file shown in the preview, mapped 1:1 onto the timeline
    // from time zero. Not document data (no undo, not saved); clips arrive with the
    // project model. An empty name clears it.
    void setPreviewSource(const QString& name, std::optional<core::Duration> length);
    [[nodiscard]] const QString& previewSourceName() const noexcept { return previewSourceName_; }
    [[nodiscard]] std::optional<core::Duration> previewSourceLength() const noexcept { return previewSourceLength_; }

    [[nodiscard]] const core::MarkerSet& markers() const noexcept { return markers_; }
    [[nodiscard]] std::optional<core::MarkerId> selectedMarker() const noexcept { return selectedMarker_; }
    void selectMarker(std::optional<core::MarkerId> id);

    // Error AlreadyExists if a marker is already at the playhead.
    core::Result<void> addMarkerAtPlayhead();
    // Error InvalidArgument if no marker is selected.
    core::Result<void> deleteSelectedMarker();

    [[nodiscard]] bool canUndo() const noexcept { return history_.canUndo(); }
    [[nodiscard]] bool canRedo() const noexcept { return history_.canRedo(); }
    [[nodiscard]] QString undoText() const { return QString::fromStdString(history_.undoLabel()); }
    [[nodiscard]] QString redoText() const { return QString::fromStdString(history_.redoLabel()); }
    [[nodiscard]] bool isModified() const noexcept { return !history_.isClean(); }
    bool undo();
    core::Result<void> redo();

signals:
    void playheadChanged();
    void markersChanged();
    void selectionChanged();
    void historyChanged();
    void previewSourceChanged();

private:
    void onHistoryChanged();

    core::FrameRate frameRate_{30, 1};
    QSize canvasSize_{1920, 1080};
    core::TimelineTime playhead_;
    core::MarkerSet markers_;
    core::CommandHistory history_;
    std::optional<core::MarkerId> selectedMarker_;
    int nextMarkerNumber_ = 1;
    QString previewSourceName_;
    std::optional<core::Duration> previewSourceLength_;
};

}  // namespace studio::editor
