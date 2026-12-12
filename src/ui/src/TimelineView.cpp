#include "studio/ui/TimelineView.h"

#include "studio/core/Timecode.h"
#include "studio/editor/EditorSession.h"
#include "studio/ui/Theme.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace studio::ui {

using namespace studio::core;

namespace {
constexpr double kMarkerHitRadius = 6.0;
const Duration kTrailingRoom = Duration::fromSeconds(30);
const Duration kMinimumLength = Duration::fromSeconds(60);

std::int64_t floorDiv(std::int64_t a, std::int64_t b) {
    std::int64_t q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
    return q;
}
}  // namespace

TimelineCanvas::TimelineCanvas(editor::EditorSession& session, const ThemeManager& theme, QWidget* parent)
    : QWidget(parent), session_(session), theme_(theme) {
    setObjectName(QStringLiteral("timelineCanvas"));
    setAccessibleName(tr("Timeline"));
    setAccessibleDescription(tr("Click or drag to move the playhead. Ctrl+mouse wheel zooms."));
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAttribute(Qt::WA_OpaquePaintEvent);

    connect(&session_, &editor::EditorSession::playheadChanged, this, [this] {
        ensurePlayheadVisible();
        update();
    });
    connect(&session_, &editor::EditorSession::markersChanged, this, [this] {
        update();
        emit viewChanged();
    });
    connect(&session_, &editor::EditorSession::selectionChanged, this, qOverload<>(&QWidget::update));
    connect(&session_, &editor::EditorSession::previewSourceChanged, this, [this] {
        update();
        emit viewChanged();
    });
    connect(&theme_, &ThemeManager::themeChanged, this, qOverload<>(&QWidget::update));
}

QSize TimelineCanvas::sizeHint() const {
    return {800, rulerHeight() * 6};
}

QSize TimelineCanvas::minimumSizeHint() const {
    return {200, rulerHeight() * 3};
}

int TimelineCanvas::rulerHeight() const {
    return fontMetrics().height() * 2 + 4;  // scales with font and DPI
}

Duration TimelineCanvas::scrollableLength() const {
    const TimelineTime furthest = std::max(session_.contentEnd(), session_.playhead());
    return std::max(kMinimumLength, furthest.sinceOrigin() + kTrailingRoom);
}

void TimelineCanvas::setOrigin(TimelineTime t) {
    const TimelineTime before = viewport_.origin();
    viewport_.setOrigin(t);
    if (viewport_.origin() != before) {
        update();
        emit viewChanged();
    }
}

void TimelineCanvas::zoomBy(double factor) {
    // Anchor on the playhead when it is visible, otherwise on the view center.
    const double px = viewport_.xFor(session_.playhead());
    const double anchor = (px >= 0 && px <= width()) ? px : width() / 2.0;
    viewport_.zoomAround(anchor, factor);
    update();
    emit viewChanged();
}

void TimelineCanvas::zoomToFit() {
    const TimelineTime end = std::max({session_.contentEnd(), session_.playhead(),
                                       TimelineTime::fromOffset(Duration::fromSeconds(10))});
    viewport_.fit(end + Duration::fromFlicks(end.flicks() / 20), width());
    update();
    emit viewChanged();
}

void TimelineCanvas::ensurePlayheadVisible() {
    const double x = viewport_.xFor(session_.playhead());
    if (x < 0 || x > width()) {
        setOrigin(session_.playhead() - viewport_.visibleDuration(width() * 0.1));
    }
}

std::optional<MarkerId> TimelineCanvas::markerAt(QPointF pos) const {
    if (pos.y() > rulerHeight()) return std::nullopt;
    std::optional<MarkerId> best;
    double bestDistance = kMarkerHitRadius + 1;
    for (const Marker& m : session_.markers().markers()) {
        const double d = std::abs(viewport_.xFor(m.time) - pos.x());
        if (d <= kMarkerHitRadius && d < bestDistance) {
            best = m.id;
            bestDistance = d;
        }
    }
    return best;
}

void TimelineCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, false);
    const QPalette& pal = palette();
    const int w = width();
    const int h = height();
    const int ruler = rulerHeight();
    const bool dark = theme_.isDark();

    // Background: ruler + empty track area.
    p.fillRect(rect(), pal.base());
    p.fillRect(QRect(0, 0, w, ruler), pal.window());
    p.setPen(pal.color(QPalette::Mid));
    p.drawLine(0, ruler, w, ruler);

    // Ruler ticks and labels.
    const FrameRate& rate = session_.frameRate();
    const double minLabelPx = fontMetrics().horizontalAdvance(QStringLiteral("00:00:00;00")) + fontMetrics().averageCharWidth() * 3;
    const Duration major = TimelineViewport::majorTickStep(viewport_.pixelsPerSecond(), rate, minLabelPx);
    Duration minor = major;
    for (std::int64_t div : {5, 2}) {
        if (major.flicks() % div == 0 && (major.toSecondsApprox() / div) * viewport_.pixelsPerSecond() >= 6) {
            minor = Duration::fromFlicks(major.flicks() / div);
            break;
        }
    }
    const bool labelFrames = major.flicks() % kFlicksPerSecond != 0;
    const TimelineTime viewEnd = viewport_.timeAt(w);

    p.setPen(pal.color(QPalette::Disabled, QPalette::WindowText));
    for (std::int64_t i = floorDiv(viewport_.origin().flicks(), minor.flicks());; ++i) {
        const TimelineTime t = TimelineTime::fromFlicks(i * minor.flicks());
        if (t > viewEnd) break;
        const int x = static_cast<int>(std::lround(viewport_.xFor(t)));
        const bool isMajor = t.flicks() % major.flicks() == 0;
        p.drawLine(x, ruler - (isMajor ? ruler / 2 : ruler / 5), x, ruler);
        if (isMajor) {
            p.setPen(pal.color(QPalette::WindowText));
            const QString label = QString::fromStdString(formatTimecode(t.sinceOrigin(), rate, labelFrames));
            p.drawText(QPoint(x + 4, fontMetrics().ascent() + 2), label);
            p.setPen(pal.color(QPalette::Disabled, QPalette::WindowText));
        }
    }

    // Preview source (Phase 2: one file, from time zero).
    if (const auto length = session_.previewSourceLength(); length && *length > Duration{}) {
        const double x0 = viewport_.xFor(TimelineTime::origin());
        const double x1 = viewport_.xFor(TimelineTime::fromOffset(*length));
        const int barTop = ruler + fontMetrics().height() / 2;
        const int barHeight = std::max(fontMetrics().height() * 2, (h - ruler) / 3);
        const QRectF bar(QPointF(std::max(x0, -2.0), barTop), QPointF(std::min(x1, w + 2.0), barTop + barHeight));
        if (bar.width() > 0) {
            QColor fill = pal.color(QPalette::Highlight);
            fill.setAlpha(dark ? 110 : 90);
            p.fillRect(bar, fill);
            p.setPen(pal.color(QPalette::Highlight));
            p.drawRect(bar.adjusted(0, 0, -1, -1));
            p.setPen(pal.color(QPalette::Text));
            const QRectF textRect = bar.adjusted(fontMetrics().averageCharWidth(), 0, -fontMetrics().averageCharWidth(), 0);
            p.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft,
                       fontMetrics().elidedText(session_.previewSourceName(), Qt::ElideRight, static_cast<int>(textRect.width())));
        }
    }

    // Empty-state hint.
    if (session_.markers().empty() && !session_.previewSourceLength()) {
        p.setPen(pal.color(QPalette::PlaceholderText));
        p.drawText(QRect(0, ruler, w, h - ruler), Qt::AlignCenter,
                   tr("Empty timeline · import media (Ctrl+I) or press M to add a marker"));
    }

    // Markers.
    const QColor markerColor = ThemeManager::markerColor(dark);
    const double tri = ruler * 0.28;
    p.setRenderHint(QPainter::Antialiasing, true);
    for (const Marker& m : session_.markers().markers()) {
        const double x = viewport_.xFor(m.time);
        if (x < -tri || x > w + tri) continue;
        const bool selected = session_.selectedMarker() == m.id;
        QPen line(markerColor, 1, Qt::DashLine);
        p.setPen(line);
        p.drawLine(QPointF(x, ruler), QPointF(x, h));
        QPainterPath shape;
        shape.moveTo(x - tri, ruler - tri * 1.6);
        shape.lineTo(x + tri, ruler - tri * 1.6);
        shape.lineTo(x, ruler);
        shape.closeSubpath();
        p.setPen(selected ? QPen(pal.color(QPalette::HighlightedText), 1.5) : Qt::NoPen);
        p.setBrush(markerColor);
        p.drawPath(shape);
    }

    // Playhead.
    const double px = viewport_.xFor(session_.playhead());
    if (px >= -8 && px <= w + 8) {
        const QColor accent = pal.color(QPalette::Highlight);
        p.setPen(QPen(accent, 2));
        p.drawLine(QPointF(px, 0), QPointF(px, h));
        QPainterPath handle;
        const double hw = ruler * 0.22;
        handle.addRoundedRect(QRectF(px - hw, 1, hw * 2, ruler * 0.4), 2, 2);
        p.setPen(Qt::NoPen);
        p.setBrush(accent);
        p.drawPath(handle);
    }

    if (hasFocus()) {
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setPen(QPen(pal.color(QPalette::Highlight), 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(rect().adjusted(0, 0, -1, -1));
    }
}

void TimelineCanvas::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton) {
        QWidget::mousePressEvent(event);
        return;
    }
    if (const auto marker = markerAt(event->position())) {
        session_.selectMarker(marker);
        return;
    }
    session_.selectMarker(std::nullopt);
    scrubbing_ = true;
    session_.setPlayhead(viewport_.timeAt(event->position().x()));
}

void TimelineCanvas::mouseMoveEvent(QMouseEvent* event) {
    if (scrubbing_) {
        session_.setPlayhead(viewport_.timeAt(std::clamp(event->position().x(), 0.0, double(width()))));
    }
    setCursor(markerAt(event->position()) ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

void TimelineCanvas::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) scrubbing_ = false;
    QWidget::mouseReleaseEvent(event);
}

void TimelineCanvas::wheelEvent(QWheelEvent* event) {
    const double delta = event->angleDelta().y() != 0 ? event->angleDelta().y() : event->angleDelta().x();
    if (delta == 0) return;
    if (event->modifiers() & Qt::ControlModifier) {
        viewport_.zoomAround(event->position().x(), std::pow(1.0015, delta));
        update();
        emit viewChanged();
    } else {
        // One notch (120) scrolls a tenth of the visible width.
        const Duration step = viewport_.visibleDuration(width() * 0.1 * std::abs(delta) / 120.0);
        setOrigin(delta > 0 ? viewport_.origin() - std::min(step, viewport_.origin().sinceOrigin())
                            : viewport_.origin() + step);
    }
    event->accept();
}

void TimelineCanvas::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    emit viewChanged();
}

TimelinePanel::TimelinePanel(editor::EditorSession& session, const ThemeManager& theme, QWidget* parent)
    : QWidget(parent),
      canvas_(new TimelineCanvas(session, theme, this)),
      scrollBar_(new QScrollBar(Qt::Horizontal, this)) {
    scrollBar_->setAccessibleName(tr("Timeline scroll"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(canvas_, 1);
    layout->addWidget(scrollBar_);

    // Scroll bar units are milliseconds of timeline time.
    connect(canvas_, &TimelineCanvas::viewChanged, this, &TimelinePanel::syncScrollBar);
    connect(scrollBar_, &QScrollBar::valueChanged, this, [this](int ms) {
        canvas_->setOrigin(TimelineTime::fromOffset(Duration::fromMilliseconds(ms)));
    });
    syncScrollBar();
}

void TimelinePanel::syncScrollBar() {
    const auto toMs = [](Duration d) {
        return static_cast<int>(std::clamp<std::int64_t>(d.flicks() / (kFlicksPerSecond / 1000), 0, INT32_MAX));
    };
    const int visible = toMs(canvas_->viewport().visibleDuration(canvas_->width()));
    const int length = toMs(canvas_->scrollableLength());
    const QSignalBlocker block(scrollBar_);
    scrollBar_->setRange(0, std::max(0, length - visible));
    scrollBar_->setPageStep(std::max(1, visible));
    scrollBar_->setSingleStep(std::max(1, visible / 10));
    scrollBar_->setValue(toMs(canvas_->viewport().origin().sinceOrigin()));
}

}  // namespace studio::ui
