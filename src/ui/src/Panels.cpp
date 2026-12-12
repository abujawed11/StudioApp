#include "studio/ui/Panels.h"

#include "studio/core/Timecode.h"
#include "studio/editor/EditorSession.h"


#include <QFormLayout>
#include <QLabel>
#include <QListWidget>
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

// ---------------------------------------------------------------- Media bin

MediaBinPanel::MediaBinPanel(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("mediaBin"));
    auto* layout = new QVBoxLayout(this);

    auto* import = new QPushButton(tr("Import Media…"), this);
    import->setObjectName(QStringLiteral("importMediaButton"));
    import->setToolTip(tr("Add video or audio files (Ctrl+I)"));
    connect(import, &QPushButton::clicked, this, &MediaBinPanel::importRequested);
    layout->addWidget(import);

    list_ = new QListWidget(this);
    list_->setObjectName(QStringLiteral("mediaList"));
    list_->setAccessibleName(tr("Imported media"));
    list_->setWordWrap(true);
    list_->setTextElideMode(Qt::ElideMiddle);
    list_->hide();
    connect(list_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row >= 0) emit entryActivated(row);
    });
    layout->addWidget(list_, 1);

    empty_ = new QLabel(tr("No media yet.\nImported files will appear here.\nRecordings arrive in Phase 3."), this);
    empty_->setAlignment(Qt::AlignCenter);
    empty_->setWordWrap(true);
    empty_->setForegroundRole(QPalette::PlaceholderText);
    layout->addWidget(empty_, 1);
}

int MediaBinPanel::addEntry(const QString& title, const QString& details, const QString& toolTip) {
    auto* item = new QListWidgetItem(details.isEmpty() ? title : title + QLatin1Char('\n') + details);
    item->setToolTip(toolTip);
    {
        const QSignalBlocker block(list_);
        list_->addItem(item);
    }
    empty_->hide();
    list_->show();
    return list_->count() - 1;
}

void MediaBinPanel::setCurrent(int row) {
    const QSignalBlocker block(list_);
    list_->setCurrentRow(row);
}

int MediaBinPanel::count() const {
    return list_->count();
}

int MediaBinPanel::current() const {
    return list_->currentRow();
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
