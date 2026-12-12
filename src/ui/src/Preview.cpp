#include "studio/ui/Preview.h"

#include "studio/core/Timecode.h"
#include "studio/editor/EditorSession.h"
#include "studio/media/AsyncFrameReader.h"
#include "studio/render/Renderer.h"
#include "studio/ui/Theme.h"

#include <QEvent>
#include <QPainter>
#include <QStackedLayout>

namespace studio::ui {

using namespace studio::core;

namespace {
QString frameRateText(const FrameRate& rate) {
    const Rational fps = rate.framesPerSecond();
    if (fps.den() == 1) return QObject::tr("%1 fps").arg(fps.num());
    return QObject::tr("%1 fps").arg(rate.approx(), 0, 'f', 3);
}
}  // namespace

// ---------------------------------------------------------------- VideoSurface

VideoSurface::VideoSurface(render::Renderer& renderer, QWidget* parent) : QWidget(parent), renderer_(renderer) {
    setObjectName(QStringLiteral("videoSurface"));
    setAttribute(Qt::WA_NativeWindow);      // our own HWND for the swap chain
    setAttribute(Qt::WA_PaintOnScreen);     // Qt does not paint; D3D presents
    setAttribute(Qt::WA_NoSystemBackground);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setAutoFillBackground(false);
}

VideoSurface::~VideoSurface() = default;

QSize VideoSurface::pixelSize() const {
    const qreal dpr = devicePixelRatio();
    return {std::max(1, qRound(width() * dpr)), std::max(1, qRound(height() * dpr))};
}

bool VideoSurface::ensureSwapChain() {
    if (failed_ || !isVisible() || width() <= 0 || height() <= 0) return false;
    const QSize px = pixelSize();
    if (!swapChain_) {
        auto created = render::SwapChainView::create(renderer_, reinterpret_cast<void*>(winId()), px.width(), px.height());
        if (!created) {
            failed_ = true;
            emit renderFailed(QString::fromStdString(created.error().message));
            return false;
        }
        swapChain_ = std::move(created).value();
        qInfo("preview swap chain created: %dx%d physical pixels (device pixel ratio %.2f)", px.width(), px.height(),
              devicePixelRatio());
    } else if (swapChain_->width() != px.width() || swapChain_->height() != px.height()) {
        if (auto r = swapChain_->resize(px.width(), px.height()); !r) {
            failed_ = true;
            swapChain_.reset();
            emit renderFailed(QString::fromStdString(r.error().message));
            return false;
        }
    }
    return true;
}

void VideoSurface::renderNow() {
    if (!ensureSwapChain()) return;
    auto r = swapChain_->present();
    if (!r) {
        failed_ = true;
        swapChain_.reset();
        emit renderFailed(QString::fromStdString(r.error().message));
        return;
    }
    if (r.value() == render::PresentResult::Shown) ++presents_;
    // Occluded (minimised or covered): nothing to do; the next expose/paint draws again.
}

void VideoSurface::paintEvent(QPaintEvent*) {
    renderNow();
}

void VideoSurface::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    renderNow();
}

bool VideoSurface::event(QEvent* event) {
    switch (event->type()) {
    case QEvent::WinIdChange:
        // The HWND was recreated (e.g. reparenting): the old swap chain belongs to a dead window.
        swapChain_.reset();
        break;
    case QEvent::DevicePixelRatioChange:
        // Moved to a monitor with another scale factor: resize to the new physical size.
        renderNow();
        break;
    default: break;
    }
    return QWidget::event(event);
}

// ---------------------------------------------------------------- PreviewPlaceholder

PreviewPlaceholder::PreviewPlaceholder(editor::EditorSession& session, const ThemeManager& theme, QWidget* parent)
    : QWidget(parent), session_(session), theme_(theme) {
    setObjectName(QStringLiteral("previewPlaceholder"));
    setAttribute(Qt::WA_OpaquePaintEvent);
    connect(&session_, &editor::EditorSession::playheadChanged, this, qOverload<>(&QWidget::update));
    connect(&theme_, &ThemeManager::themeChanged, this, qOverload<>(&QWidget::update));
}

void PreviewPlaceholder::setMessage(const QString& message) {
    message_ = message;
    update();
}

void PreviewPlaceholder::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), ThemeManager::canvasBackground(theme_.isDark()));

    // Fit the project canvas aspect ratio with a margin.
    const QSize canvas = session_.canvasSize();
    const int margin = fontMetrics().height();
    const QRect avail = rect().adjusted(margin, margin, -margin, -margin);
    const QSize fitted = canvas.scaled(avail.size(), Qt::KeepAspectRatio);
    if (fitted.isEmpty()) return;
    const QRect frame(avail.center() - QPoint(fitted.width() / 2, fitted.height() / 2), fitted);

    p.fillRect(frame, Qt::black);
    p.setPen(palette().color(QPalette::Mid));
    p.drawRect(frame.adjusted(0, 0, -1, -1));

    p.setPen(QColor(0x9a, 0x9f, 0xa8));
    const QString info = message_.isEmpty() ? tr("No media · File > Import Media (Ctrl+I)\n%1 × %2 · %3")
                                                  .arg(canvas.width())
                                                  .arg(canvas.height())
                                                  .arg(frameRateText(session_.frameRate()))
                                            : message_;
    p.drawText(frame.adjusted(margin, margin, -margin, -margin), Qt::AlignCenter | Qt::TextWordWrap, info);

    const QString tc = QString::fromStdString(formatTimecode(session_.playhead().sinceOrigin(), session_.frameRate()));
    p.setPen(QColor(0xe3, 0xe5, 0xe8));
    p.drawText(frame.adjusted(margin / 2, 0, 0, -margin / 2), Qt::AlignLeft | Qt::AlignBottom, tc);
}

// ---------------------------------------------------------------- PreviewWidget

PreviewWidget::PreviewWidget(editor::EditorSession& session, const ThemeManager& theme, QWidget* parent)
    : QWidget(parent), session_(session) {
    setObjectName(QStringLiteral("preview"));
    setAccessibleName(tr("Preview"));
    stack_ = new QStackedLayout(this);
    stack_->setContentsMargins(0, 0, 0, 0);
    placeholder_ = new PreviewPlaceholder(session_, theme, this);
    stack_->addWidget(placeholder_);
    connect(&session_, &editor::EditorSession::playheadChanged, this, &PreviewWidget::requestFrame);
}

PreviewWidget::~PreviewWidget() {
    frames_.reset();  // joins the decode thread: no callbacks after this
    delete surface_;  // its swap chain must go before the renderer
    surface_ = nullptr;
}

QSize PreviewWidget::minimumSizeHint() const {
    return {320, 180};
}

bool PreviewWidget::ensureRenderer() {
    if (renderer_) return true;
    if (!rendererError_.isEmpty()) return false;
    auto created = render::Renderer::create();
    if (!created) {
        rendererError_ = QString::fromStdString(created.error().message);
        qWarning("GPU preview unavailable: %s", qPrintable(rendererError_));
        return false;
    }
    renderer_ = std::move(created).value();
    const auto& a = renderer_->adapter();
    qInfo("preview renderer: %s (%s, %llu MiB dedicated), D3D feature level %s%s", a.name.c_str(),
          render::vendorName(a.vendorId), static_cast<unsigned long long>(a.dedicatedVideoMemory / (1024 * 1024)),
          renderer_->featureLevel().c_str(), a.software ? ", SOFTWARE" : "");
    surface_ = new VideoSurface(*renderer_, this);
    stack_->addWidget(surface_);
    connect(surface_, &VideoSurface::renderFailed, this, [this](const QString& message) {
        rendererError_ = message;
        qWarning("preview rendering failed: %s", qPrintable(message));
        showPlaceholder(tr("GPU preview unavailable\n%1").arg(message));
    });
    return true;
}

void PreviewWidget::showPlaceholder(const QString& message) {
    placeholder_->setMessage(message);
    stack_->setCurrentWidget(placeholder_);
}

void PreviewWidget::setMessage(const QString& message) {
    placeholder_->setMessage(message);
}

bool PreviewWidget::showsVideo() const {
    return surface_ && stack_->currentWidget() == surface_;
}

QString PreviewWidget::rendererStatus() const {
    if (renderer_) {
        const auto& a = renderer_->adapter();
        return QStringLiteral("%1 (%2), D3D11 feature level %3%4")
            .arg(QString::fromStdString(a.name), QString::fromLatin1(render::vendorName(a.vendorId)),
                 QString::fromStdString(renderer_->featureLevel()), a.software ? QStringLiteral(", software") : QString());
    }
    return rendererError_.isEmpty() ? tr("not started (no video shown yet)") : tr("unavailable: %1").arg(rendererError_);
}

void PreviewWidget::setVideoSource(std::unique_ptr<media::VideoReader> reader) {
    frames_.reset();
    latestRequest_ = 0;
    displayed_.reset();
    if (renderer_) renderer_->clearImage();
    if (!reader) {
        showPlaceholder(QString());
        return;
    }
    if (!ensureRenderer()) {
        showPlaceholder(tr("GPU preview unavailable\n%1").arg(rendererError_));
        return;
    }
    frames_ = std::make_unique<media::AsyncFrameReader>(
        std::move(reader), [this](std::uint64_t id, core::Result<media::VideoFrame> frame) {
            // Worker thread: hand the frame to the UI thread. frames_ is destroyed (and joined)
            // before this widget, so `this` is valid here; queued calls to a deleted widget are dropped.
            auto shared = std::make_shared<core::Result<media::VideoFrame>>(std::move(frame));
            QMetaObject::invokeMethod(this, [this, id, shared] { onFrame(id, *shared); }, Qt::QueuedConnection);
        });
    stack_->setCurrentWidget(surface_);
    requestFrame();
}

void PreviewWidget::requestFrame() {
    if (!frames_ || playbackActive_) return;  // during playback, frames come from showPlaybackFrame()
    latestRequest_ = frames_->request(SourceTime::fromOffset(session_.playhead().sinceOrigin()));
}

void PreviewWidget::setPlaybackActive(bool active) {
    if (playbackActive_ == active) return;
    playbackActive_ = active;
    latestRequest_ = 0;  // a scrub result still in flight must not replace a playback frame
    if (!active) requestFrame();
}

void PreviewWidget::showPlaybackFrame(const media::VideoFrame& frame) {
    if (!frames_ || !renderer_) return;
    display(&frame);
}

void PreviewWidget::display(const media::VideoFrame* f) {
    if (f) {
        if (auto r = renderer_->setImage(f->bgra.data(), f->width, f->height, f->stride); !r) {
            qWarning("preview upload failed: %s", r.error().message.c_str());
            renderer_->clearImage();
            displayed_.reset();
        } else {
            displayed_ = f->time;
        }
    } else {
        renderer_->clearImage();
        displayed_.reset();
    }
    if (surface_) surface_->renderNow();
    emit frameDisplayed();
}

void PreviewWidget::onFrame(std::uint64_t requestId, core::Result<media::VideoFrame>& frame) {
    if (!frames_ || !renderer_ || requestId != latestRequest_) return;  // superseded
    // Past the end of the media (NotFound) shows an empty frame; other errors are logged.
    if (!frame.ok() && frame.error().code != ErrorCode::NotFound) {
        qWarning("preview decode failed: %s", frame.error().message.c_str());
    }
    display(frame.ok() ? &frame.value() : nullptr);
}

}  // namespace studio::ui
