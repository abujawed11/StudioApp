#pragma once

// Timeline panel: a custom-painted canvas (ruler, playhead, markers) plus a
// horizontal scroll bar. Paints only what is visible; there is no widget per
// item. Tracks and clips arrive in Phase 7.

#include "studio/core/Markers.h"
#include "studio/ui/TimelineViewport.h"

#include <QWidget>

#include <optional>

class QScrollBar;

namespace studio::editor {
class EditorSession;
}

namespace studio::ui {

class ThemeManager;

class TimelineCanvas final : public QWidget {
    Q_OBJECT

public:
    TimelineCanvas(editor::EditorSession& session, const ThemeManager& theme, QWidget* parent = nullptr);

    [[nodiscard]] const TimelineViewport& viewport() const noexcept { return viewport_; }
    void setOrigin(core::TimelineTime t);
    void zoomBy(double factor);
    void zoomToFit();
    // Length the scroll bar covers: content, playhead and some room after them.
    [[nodiscard]] core::Duration scrollableLength() const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void viewChanged();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    [[nodiscard]] int rulerHeight() const;
    [[nodiscard]] std::optional<core::MarkerId> markerAt(QPointF pos) const;
    void ensurePlayheadVisible();

    editor::EditorSession& session_;
    const ThemeManager& theme_;
    TimelineViewport viewport_;
    bool scrubbing_ = false;
};

class TimelinePanel final : public QWidget {
    Q_OBJECT

public:
    TimelinePanel(editor::EditorSession& session, const ThemeManager& theme, QWidget* parent = nullptr);

    [[nodiscard]] TimelineCanvas* canvas() const noexcept { return canvas_; }

private:
    void syncScrollBar();

    TimelineCanvas* canvas_;
    QScrollBar* scrollBar_;
};

}  // namespace studio::ui
