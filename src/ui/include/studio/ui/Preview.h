#pragma once

// The preview panel (ADR-002): decoded frames at the playhead, drawn by D3D11
// into a native child window. Qt cannot paint over that window ("airspace"), so
// messages are shown on a separate placeholder page instead of as overlays.

#include "studio/core/Result.h"
#include "studio/core/Time.h"

#include <QString>
#include <QWidget>

#include <cstdint>
#include <memory>
#include <optional>

class QStackedLayout;

namespace studio::editor {
class EditorSession;
}
namespace studio::media {
class AsyncFrameReader;
class VideoReader;
struct VideoFrame;
}  // namespace studio::media
namespace studio::render {
class Renderer;
class SwapChainView;
}  // namespace studio::render

namespace studio::ui {

class ThemeManager;

// Native child window that D3D11 presents into. Qt does not paint it.
class VideoSurface final : public QWidget {
    Q_OBJECT

public:
    VideoSurface(render::Renderer& renderer, QWidget* parent = nullptr);
    ~VideoSurface() override;

    QPaintEngine* paintEngine() const override { return nullptr; }

    // Draws the renderer's current picture now (no-op while hidden).
    void renderNow();
    // Size of the swap chain in physical pixels.
    [[nodiscard]] QSize pixelSize() const;
    [[nodiscard]] int presentCount() const noexcept { return presents_; }

signals:
    void renderFailed(const QString& message);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool event(QEvent* event) override;

private:
    bool ensureSwapChain();

    render::Renderer& renderer_;
    std::unique_ptr<render::SwapChainView> swapChain_;
    int presents_ = 0;
    bool failed_ = false;
};

// Painted page shown when there is no video to draw.
class PreviewPlaceholder final : public QWidget {
    Q_OBJECT

public:
    PreviewPlaceholder(editor::EditorSession& session, const ThemeManager& theme, QWidget* parent = nullptr);
    void setMessage(const QString& message);  // empty = default "No media" text
    [[nodiscard]] const QString& message() const noexcept { return message_; }

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    editor::EditorSession& session_;
    const ThemeManager& theme_;
    QString message_;
};

class PreviewWidget final : public QWidget {
    Q_OBJECT

public:
    PreviewWidget(editor::EditorSession& session, const ThemeManager& theme, QWidget* parent = nullptr);
    ~PreviewWidget() override;
    QSize minimumSizeHint() const override;

    // Shows frames from `reader` at the playhead (takes ownership); nullptr removes the video.
    void setVideoSource(std::unique_ptr<media::VideoReader> reader);
    // Text for the placeholder page (e.g. "Audio only"); empty restores the default.
    void setMessage(const QString& message);

    // While playback is active the preview ignores playhead changes; the playback controller
    // supplies frames with showPlaybackFrame(). Deactivating redraws the frame at the playhead.
    void setPlaybackActive(bool active);
    void showPlaybackFrame(const media::VideoFrame& frame);

    [[nodiscard]] bool showsVideo() const;
    [[nodiscard]] std::optional<core::SourceTime> displayedFrameTime() const noexcept { return displayed_; }
    // "<adapter> (feature level x)" once the GPU renderer exists, or why it is unavailable.
    [[nodiscard]] QString rendererStatus() const;

signals:
    // A requested frame (or "past the end") has been drawn.
    void frameDisplayed();

private:
    bool ensureRenderer();
    void requestFrame();
    void onFrame(std::uint64_t requestId, core::Result<media::VideoFrame>& frame);
    void showPlaceholder(const QString& message);
    void display(const media::VideoFrame* frame);  // nullptr: empty picture

    editor::EditorSession& session_;
    QStackedLayout* stack_ = nullptr;
    PreviewPlaceholder* placeholder_ = nullptr;
    VideoSurface* surface_ = nullptr;
    std::unique_ptr<render::Renderer> renderer_;
    QString rendererError_;
    std::unique_ptr<media::AsyncFrameReader> frames_;
    std::uint64_t latestRequest_ = 0;
    std::optional<core::SourceTime> displayed_;
    bool playbackActive_ = false;
};

}  // namespace studio::ui
