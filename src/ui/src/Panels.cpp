#include "studio/ui/Panels.h"

#include "studio/core/Timecode.h"
#include "studio/editor/EditorSession.h"
#include "studio/ui/Theme.h"

#include <QFormLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace studio::ui {

using namespace studio::core;

namespace {
QString frameRateText(const FrameRate& rate) {
    const Rational fps = rate.framesPerSecond();
    if (fps.den() == 1) return QObject::tr("%1 fps").arg(fps.num());
    return QObject::tr("%1 fps").arg(rate.approx(), 0, 'f', 3);
}
}  // namespace

// ---------------------------------------------------------------- Preview

PreviewWidget::PreviewWidget(editor::EditorSession& session, const ThemeManager& theme, QWidget* parent)
    : QWidget(parent), session_(session), theme_(theme) {
    setObjectName(QStringLiteral("preview"));
    setAccessibleName(tr("Preview"));
    setAttribute(Qt::WA_OpaquePaintEvent);
    connect(&session_, &editor::EditorSession::playheadChanged, this, qOverload<>(&QWidget::update));
    connect(&theme_, &ThemeManager::themeChanged, this, qOverload<>(&QWidget::update));
}

QSize PreviewWidget::minimumSizeHint() const {
    return {320, 180};
}

void PreviewWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const bool dark = theme_.isDark();
    p.fillRect(rect(), ThemeManager::canvasBackground(dark));

    // Fit the project canvas aspect ratio with a margin.
    const QSize canvas = session_.canvasSize();
    const int margin = fontMetrics().height();
    const QRect avail = rect().adjusted(margin, margin, -margin, -margin);
    QSize fitted = canvas.scaled(avail.size(), Qt::KeepAspectRatio);
    if (fitted.isEmpty()) return;
    const QRect frame(avail.center() - QPoint(fitted.width() / 2, fitted.height() / 2), fitted);

    p.fillRect(frame, Qt::black);
    p.setPen(palette().color(QPalette::Mid));
    p.drawRect(frame.adjusted(0, 0, -1, -1));

    p.setPen(QColor(0x9a, 0x9f, 0xa8));
    const QString info = tr("No media\n%1 × %2 · %3")
                             .arg(canvas.width())
                             .arg(canvas.height())
                             .arg(frameRateText(session_.frameRate()));
    p.drawText(frame, Qt::AlignCenter, info);

    const QString tc = QString::fromStdString(formatTimecode(session_.playhead().sinceOrigin(), session_.frameRate()));
    p.setPen(QColor(0xe3, 0xe5, 0xe8));
    p.drawText(frame.adjusted(margin / 2, 0, 0, -margin / 2), Qt::AlignLeft | Qt::AlignBottom, tc);
}

// ---------------------------------------------------------------- Media bin

MediaBinPanel::MediaBinPanel(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("mediaBin"));
    auto* layout = new QVBoxLayout(this);

    auto* import = new QPushButton(tr("Import Media…"), this);
    import->setObjectName(QStringLiteral("importMediaButton"));
    import->setEnabled(false);
    import->setToolTip(tr("Planned: media import arrives with the project model (Phase 6)."));
    layout->addWidget(import);

    auto* empty = new QLabel(tr("No media yet.\nRecordings and imported files will appear here."), this);
    empty->setAlignment(Qt::AlignCenter);
    empty->setWordWrap(true);
    empty->setForegroundRole(QPalette::PlaceholderText);
    layout->addWidget(empty, 1);
}

// ---------------------------------------------------------------- Inspector

InspectorPanel::InspectorPanel(editor::EditorSession& session, QWidget* parent)
    : QWidget(parent), session_(session), stack_(new QStackedWidget(this)) {
    setObjectName(QStringLiteral("inspector"));
    auto* outer = new QVBoxLayout(this);
    outer->addWidget(stack_);

    // Page 0: nothing selected -> project info.
    auto* emptyPage = new QWidget(stack_);
    auto* emptyLayout = new QVBoxLayout(emptyPage);
    auto* nothing = new QLabel(tr("Nothing selected"), emptyPage);
    nothing->setForegroundRole(QPalette::PlaceholderText);
    projectInfo_ = new QLabel(emptyPage);
    projectInfo_->setWordWrap(true);
    emptyLayout->addWidget(nothing);
    emptyLayout->addWidget(projectInfo_);
    emptyLayout->addStretch(1);
    stack_->addWidget(emptyPage);

    // Page 1: marker.
    auto* markerPage = new QWidget(stack_);
    auto* form = new QFormLayout(markerPage);
    markerName_ = new QLabel(markerPage);
    markerTime_ = new QLabel(markerPage);
    markerFrame_ = new QLabel(markerPage);
    for (QLabel* l : {markerName_, markerTime_, markerFrame_}) l->setTextInteractionFlags(Qt::TextSelectableByMouse);
    form->addRow(tr("Type:"), new QLabel(tr("Marker"), markerPage));
    form->addRow(tr("Name:"), markerName_);
    form->addRow(tr("Time:"), markerTime_);
    form->addRow(tr("Frame:"), markerFrame_);
    stack_->addWidget(markerPage);

    connect(&session_, &editor::EditorSession::selectionChanged, this, &InspectorPanel::refresh);
    connect(&session_, &editor::EditorSession::markersChanged, this, &InspectorPanel::refresh);
    refresh();
}

void InspectorPanel::refresh() {
    const QSize canvas = session_.canvasSize();
    projectInfo_->setText(tr("Canvas: %1 × %2\nFrame rate: %3\nMarkers: %4")
                              .arg(canvas.width())
                              .arg(canvas.height())
                              .arg(frameRateText(session_.frameRate()))
                              .arg(session_.markers().size()));

    const Marker* m = session_.selectedMarker() ? session_.markers().find(*session_.selectedMarker()) : nullptr;
    if (m == nullptr) {
        stack_->setCurrentIndex(0);
        return;
    }
    markerName_->setText(QString::fromStdString(m->label));
    markerTime_->setText(QString::fromStdString(formatTimecode(m->time.sinceOrigin(), session_.frameRate())));
    markerFrame_->setText(QString::number(frameAt(m->time.sinceOrigin(), session_.frameRate()).value));
    stack_->setCurrentIndex(1);
}

}  // namespace studio::ui
