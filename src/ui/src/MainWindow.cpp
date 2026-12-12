#include "studio/ui/MainWindow.h"

#include "studio/core/Timecode.h"
#include "studio/editor/EditorSession.h"
#include "studio/media/Readers.h"
#include "studio/ui/Dialogs.h"
#include "studio/ui/Panels.h"
#include "studio/ui/PlaybackController.h"
#include "studio/ui/Preview.h"
#include "studio/ui/Preferences.h"
#include "studio/ui/Theme.h"
#include "studio/ui/TimelineView.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDockWidget>
#include <QFileDialog>
#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QScreen>
#include <QStandardPaths>
#include <QStatusBar>
#include <QThreadPool>
#include <QUrl>

#include <filesystem>
#include <memory>
#include <optional>

namespace studio::ui {

using namespace studio::core;

namespace {
constexpr int kLayoutVersion = 1;  // bump when dock layout changes incompatibly

QString errorText(const Error& e) {
    switch (e.code) {
        case ErrorCode::AlreadyExists: return QObject::tr("There is already a marker at the playhead.");
        case ErrorCode::InvalidArgument: return QObject::tr("Select a marker first.");
        default: return QObject::tr("The action could not be completed.");
    }
}
}  // namespace

MainWindow::MainWindow(editor::EditorSession& session, Preferences& prefs, ThemeManager& theme, QWidget* parent)
    : QMainWindow(parent), session_(session), prefs_(prefs), theme_(theme) {
    setObjectName(QStringLiteral("mainWindow"));
    setWindowTitle(tr("Untitled[*] — StudioApp"));
    setDockOptions(QMainWindow::AnimatedDocks | QMainWindow::AllowTabbedDocks);
    setCorner(Qt::BottomLeftCorner, Qt::BottomDockWidgetArea);
    setCorner(Qt::BottomRightCorner, Qt::BottomDockWidgetArea);

    jobs_ = new QThreadPool(this);
    jobs_->setMaxThreadCount(2);
    preview_ = new PreviewWidget(session_, theme_, this);
    setCentralWidget(preview_);
    playback_ = new PlaybackController(session_, *preview_, this);
    connect(playback_, &PlaybackController::playbackFailed, this, &MainWindow::showStatusError);
    createDocks();
    createMenus();

    timecodeLabel_ = new QLabel(this);
    timecodeLabel_->setObjectName(QStringLiteral("timecodeLabel"));
    statusBar()->addPermanentWidget(timecodeLabel_);

    connect(&session_, &editor::EditorSession::historyChanged, this, &MainWindow::updateUndoActions);
    connect(&session_, &editor::EditorSession::selectionChanged, this, &MainWindow::updateUndoActions);
    connect(&session_, &editor::EditorSession::playheadChanged, this, &MainWindow::updateStatus);
    updateUndoActions();
    updateStatus();

    // Default size: 75% of the available screen area. Side panels ~18% of the
    // width each, timeline ~30% of the height, so the preview stays dominant.
    if (const QScreen* screen = QGuiApplication::primaryScreen()) {
        const QRect avail = screen->availableGeometry();
        resize(avail.width() * 3 / 4, avail.height() * 3 / 4);
    }
    resizeDocks({docks_[0], docks_[1]}, {width() * 18 / 100, width() * 18 / 100}, Qt::Horizontal);
    resizeDocks({docks_[2]}, {height() * 30 / 100}, Qt::Vertical);
    defaultState_ = saveState(kLayoutVersion);
    if (prefs_.restoreWindowLayout()) {
        restoreGeometry(prefs_.windowGeometry());
        restoreState(prefs_.windowState(), kLayoutVersion);
    }
    timeline_->canvas()->setFocus();
}

void MainWindow::createDocks() {
    const auto makeDock = [this](const QString& objectName, const QString& title, QWidget* content, Qt::DockWidgetArea area) {
        auto* dock = new QDockWidget(title, this);
        dock->setObjectName(objectName);
        dock->setWidget(content);
        addDockWidget(area, dock);
        docks_ << dock;
        return dock;
    };
    mediaBin_ = new MediaBinPanel(this);
    connect(mediaBin_, &MediaBinPanel::importRequested, this, &MainWindow::chooseMediaToImport);
    connect(mediaBin_, &MediaBinPanel::entryActivated, this, &MainWindow::activateMedia);
    makeDock(QStringLiteral("mediaBinDock"), tr("Media Bin"), mediaBin_, Qt::LeftDockWidgetArea);
    makeDock(QStringLiteral("inspectorDock"), tr("Inspector"), new InspectorPanel(session_, this), Qt::RightDockWidgetArea);
    timeline_ = new TimelinePanel(session_, theme_, this);
    makeDock(QStringLiteral("timelineDock"), tr("Timeline"), timeline_, Qt::BottomDockWidgetArea);
}

QAction* MainWindow::makeAction(QMenu* menu, const QString& objectName, const QString& text,
                                const QList<QKeySequence>& shortcuts) {
    auto* action = new QAction(text, this);
    action->setObjectName(objectName);
    action->setShortcuts(shortcuts);
    menu->addAction(action);
    QWidget::addAction(action);  // shortcuts work even when the menu bar is hidden
    actions_ << action;
    return action;
}

QAction* MainWindow::makePlannedAction(QMenu* menu, const QString& objectName, const QString& text,
                                       const QString& plannedNote, const QList<QKeySequence>& shortcuts) {
    QAction* action = makeAction(menu, objectName, text, shortcuts);
    action->setEnabled(false);
    action->setToolTip(tr("Planned: %1").arg(plannedNote));
    action->setStatusTip(action->toolTip());
    return action;
}

void MainWindow::createMenus() {
    // File
    QMenu* file = menuBar()->addMenu(tr("&File"));
    file->setToolTipsVisible(true);
    makePlannedAction(file, QStringLiteral("actionNewProject"), tr("&New Project"), tr("projects (Phase 6)"), {QKeySequence::New});
    makePlannedAction(file, QStringLiteral("actionOpenProject"), tr("&Open Project…"), tr("projects (Phase 6)"), {QKeySequence::Open});
    makePlannedAction(file, QStringLiteral("actionSave"), tr("&Save"), tr("projects (Phase 6)"), {QKeySequence::Save});
    makePlannedAction(file, QStringLiteral("actionSaveAs"), tr("Save &As…"), tr("projects (Phase 6)"), {QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S)});
    file->addSeparator();
    makePlannedAction(file, QStringLiteral("actionNewRecording"), tr("New &Recording…"), tr("screen recording (Phase 3)"), {QKeySequence(Qt::CTRL | Qt::Key_R)});
    QAction* importAction = makeAction(file, QStringLiteral("actionImportMedia"), tr("&Import Media…"), {QKeySequence(Qt::CTRL | Qt::Key_I)});
    importAction->setStatusTip(tr("Add video or audio files to the media bin"));
    connect(importAction, &QAction::triggered, this, &MainWindow::chooseMediaToImport);
    file->addSeparator();
    QAction* quit = makeAction(file, QStringLiteral("actionExit"), tr("E&xit"), {QKeySequence(Qt::CTRL | Qt::Key_Q)});
    connect(quit, &QAction::triggered, this, &QWidget::close);

    // Edit
    QMenu* edit = menuBar()->addMenu(tr("&Edit"));
    edit->setToolTipsVisible(true);
    undo_ = makeAction(edit, QStringLiteral("actionUndo"), tr("&Undo"), {QKeySequence::Undo});
    redo_ = makeAction(edit, QStringLiteral("actionRedo"), tr("&Redo"), {QKeySequence(Qt::CTRL | Qt::Key_Y), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z)});
    connect(undo_, &QAction::triggered, this, [this] { session_.undo(); });
    connect(redo_, &QAction::triggered, this, [this] {
        if (auto r = session_.redo(); !r.ok()) showStatusError(errorText(r.error()));
    });
    edit->addSeparator();
    QAction* addMarker = makeAction(edit, QStringLiteral("actionAddMarker"), tr("Add &Marker at Playhead"), {QKeySequence(Qt::Key_M)});
    connect(addMarker, &QAction::triggered, this, [this] {
        if (auto r = session_.addMarkerAtPlayhead(); !r.ok()) {
            showStatusError(errorText(r.error()));
        } else {
            qDebug("marker added at frame %lld", static_cast<long long>(session_.playheadFrame().value));
        }
    });
    deleteMarker_ = makeAction(edit, QStringLiteral("actionDeleteMarker"), tr("&Delete Marker"), {QKeySequence::Delete});
    connect(deleteMarker_, &QAction::triggered, this, [this] {
        if (auto r = session_.deleteSelectedMarker(); !r.ok()) showStatusError(errorText(r.error()));
    });
    edit->addSeparator();
    QAction* prefsAction = makeAction(edit, QStringLiteral("actionPreferences"), tr("&Preferences…"), {QKeySequence(Qt::CTRL | Qt::Key_Comma)});
    connect(prefsAction, &QAction::triggered, this, [this] {
        if (PreferencesDialog(prefs_, theme_, this).exec() == QDialog::Accepted) emit preferencesChanged();
    });

    // View
    QMenu* view = menuBar()->addMenu(tr("&View"));
    QAction* zoomIn = makeAction(view, QStringLiteral("actionZoomIn"), tr("Zoom &In"), {QKeySequence(Qt::CTRL | Qt::Key_Equal), QKeySequence(Qt::CTRL | Qt::Key_Plus)});
    QAction* zoomOut = makeAction(view, QStringLiteral("actionZoomOut"), tr("Zoom &Out"), {QKeySequence(Qt::CTRL | Qt::Key_Minus)});
    QAction* zoomFit = makeAction(view, QStringLiteral("actionZoomToFit"), tr("Zoom to &Fit"), {QKeySequence(Qt::CTRL | Qt::Key_0)});
    connect(zoomIn, &QAction::triggered, this, [this] { timeline_->canvas()->zoomBy(1.5); });
    connect(zoomOut, &QAction::triggered, this, [this] { timeline_->canvas()->zoomBy(1 / 1.5); });
    connect(zoomFit, &QAction::triggered, this, [this] { timeline_->canvas()->zoomToFit(); });
    view->addSeparator();
    QMenu* panels = view->addMenu(tr("&Panels"));
    for (QDockWidget* dock : docks_) panels->addAction(dock->toggleViewAction());
    QAction* reset = makeAction(view, QStringLiteral("actionResetLayout"), tr("&Reset Panel Layout"));
    connect(reset, &QAction::triggered, this, &MainWindow::resetLayout);

    // Playback / navigation
    QMenu* playback = menuBar()->addMenu(tr("&Playback"));
    playback->setToolTipsVisible(true);
    playPause_ = makeAction(playback, QStringLiteral("actionPlayPause"), tr("&Play"), {QKeySequence(Qt::Key_Space)});
    connect(playPause_, &QAction::triggered, playback_, &PlaybackController::toggle);
    connect(playback_, &PlaybackController::stateChanged, this, &MainWindow::updatePlayAction);
    updatePlayAction();
    playback->addSeparator();
    const auto nav = [&](const QString& name, const QString& text, QKeySequence key, auto&& fn) {
        QAction* a = makeAction(playback, name, text, {key});
        connect(a, &QAction::triggered, this, fn);
    };
    nav(QStringLiteral("actionGoToStart"), tr("Go to &Start"), QKeySequence(Qt::Key_Home), [this] { session_.setPlayhead(TimelineTime::origin()); });
    nav(QStringLiteral("actionGoToEnd"), tr("Go to &End"), QKeySequence(Qt::Key_End), [this] { session_.setPlayhead(session_.contentEnd()); });
    nav(QStringLiteral("actionPreviousFrame"), tr("Previous &Frame"), QKeySequence(Qt::Key_Left), [this] { session_.stepFrames(-1); });
    nav(QStringLiteral("actionNextFrame"), tr("&Next Frame"), QKeySequence(Qt::Key_Right), [this] { session_.stepFrames(1); });
    nav(QStringLiteral("actionBackOneSecond"), tr("&Back 1 Second"), QKeySequence(Qt::SHIFT | Qt::Key_Left), [this] { session_.stepBy(-Duration::fromSeconds(1)); });
    nav(QStringLiteral("actionForwardOneSecond"), tr("F&orward 1 Second"), QKeySequence(Qt::SHIFT | Qt::Key_Right), [this] { session_.stepBy(Duration::fromSeconds(1)); });

    // Help
    QMenu* help = menuBar()->addMenu(tr("&Help"));
    QAction* shortcuts = makeAction(help, QStringLiteral("actionShortcuts"), tr("&Keyboard Shortcuts"), {QKeySequence(Qt::Key_F1)});
    connect(shortcuts, &QAction::triggered, this, [this] { ShortcutsDialog(actions_, this).exec(); });
    QAction* diagnostics = makeAction(help, QStringLiteral("actionDiagnostics"), tr("&Diagnostics…"));
    connect(diagnostics, &QAction::triggered, this, [this] {
        DiagnosticsDialog(prefs_, logFile_, preview_->rendererStatus(), this).exec();
    });
    openLogs_ = makeAction(help, QStringLiteral("actionOpenLogsFolder"), tr("Open &Logs Folder"));
    openLogs_->setEnabled(false);
    connect(openLogs_, &QAction::triggered, this, [this] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(logFile_).absolutePath()));
    });
    help->addSeparator();
    QAction* about = makeAction(help, QStringLiteral("actionAbout"), tr("&About StudioApp"));
    connect(about, &QAction::triggered, this, [this] {
        QMessageBox::about(this, tr("About StudioApp"),
                           tr("<b>StudioApp %1</b><p>Screen recorder and video editor for Windows — in development.</p>"
                              "<p>Built with Qt %2.</p>")
                               .arg(QApplication::applicationVersion(), QString::fromLatin1(qVersion())));
    });
    QAction* aboutQt = makeAction(help, QStringLiteral("actionAboutQt"), tr("About &Qt"));
    connect(aboutQt, &QAction::triggered, qApp, &QApplication::aboutQt);
}

void MainWindow::setLogFile(const QString& path) {
    logFile_ = path;
    openLogs_->setEnabled(!path.isEmpty());
}

void MainWindow::updateUndoActions() {
    undo_->setEnabled(session_.canUndo());
    redo_->setEnabled(session_.canRedo());
    undo_->setText(session_.canUndo() ? tr("&Undo %1").arg(session_.undoText()) : tr("&Undo"));
    redo_->setText(session_.canRedo() ? tr("&Redo %1").arg(session_.redoText()) : tr("&Redo"));
    deleteMarker_->setEnabled(session_.selectedMarker().has_value());
    setWindowModified(session_.isModified());
}

void MainWindow::updateStatus() {
    const auto tc = QString::fromStdString(formatTimecode(session_.playhead().sinceOrigin(), session_.frameRate()));
    timecodeLabel_->setText(tr("%1 · Frame %2").arg(tc).arg(session_.playheadFrame().value));
}

void MainWindow::showStatusError(const QString& text) {
    statusBar()->showMessage(text, 4000);
}

void MainWindow::resetLayout() {
    for (QDockWidget* dock : docks_) dock->show();
    restoreState(defaultState_, kLayoutVersion);
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (session_.isModified()) {
        const auto answer = QMessageBox::warning(
            this, tr("Discard changes?"),
            tr("This session has unsaved changes. Saving projects is not available yet "
               "(planned for Phase 6), so closing will discard them."),
            QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel);
        if (answer != QMessageBox::Discard) {
            event->ignore();
            return;
        }
    }
    prefs_.setWindowGeometry(saveGeometry());
    prefs_.setWindowState(saveState(kLayoutVersion));
    prefs_.sync();
    event->accept();
}

MainWindow::~MainWindow() {
    delete playback_;  // stops playback while the preview still exists
    playback_ = nullptr;
    // Import jobs post results back to `this`; let running ones finish first.
    jobs_->clear();
    jobs_->waitForDone();
}

// ---------------------------------------------------------------- media import

namespace {

QString importErrorText(const Error& e) {
    switch (e.code) {
    case ErrorCode::NotFound: return QObject::tr("the file was not found");
    case ErrorCode::Unsupported: return QObject::tr("it is not a supported video or audio file");
    case ErrorCode::IoError: return QObject::tr("the file could not be read");
    case ErrorCode::Cancelled: return QObject::tr("the import was cancelled");
    default: return QObject::tr("an unexpected error occurred (see the log)");
    }
}

std::filesystem::path toPath(const QString& path) {
    return std::filesystem::path(path.toStdU16String());
}

// Length shown on the timeline: the video stream if it has one, else the container.
std::optional<Duration> mediaLength(const media::MediaInfo& info) {
    if (const auto* v = info.firstVideo(); v && v->duration) return v->duration;
    return info.duration;
}

QString channelText(int channels) {
    switch (channels) {
    case 1: return QObject::tr("mono");
    case 2: return QObject::tr("stereo");
    default: return QObject::tr("%1 ch").arg(channels);
    }
}

QString describeMedia(const media::MediaInfo& info, const FrameRate& displayRate) {
    QStringList parts;
    if (const auto len = mediaLength(info)) parts << QString::fromStdString(formatTimecode(*len, displayRate));
    if (const auto* v = info.firstVideo()) {
        QString video = QStringLiteral("%1×%2").arg(v->width).arg(v->height);
        if (v->frameRate) {
            const Rational fps = v->frameRate->framesPerSecond();
            video += fps.den() == 1 ? QObject::tr(" · %1 fps").arg(fps.num())
                                    : QObject::tr(" · %1 fps").arg(v->frameRate->approx(), 0, 'f', 3);
        }
        parts << video;
    }
    if (const auto* a = info.firstAudio()) {
        parts << QObject::tr("%1 Hz %2").arg(a->sampleRate).arg(channelText(a->channels));
    }
    return parts.join(QStringLiteral(" · "));
}

QString mediaToolTip(const QString& path, const media::MediaInfo& info) {
    QStringList lines{QDir::toNativeSeparators(path), QObject::tr("Container: %1").arg(QString::fromStdString(info.formatLongName))};
    for (const auto& s : info.streams) {
        QString line = QStringLiteral("#%1 %2: %3").arg(s.index).arg(QString::fromLatin1(media::toString(s.kind)),
                                                                    QString::fromStdString(s.codecName));
        if (s.kind == media::StreamKind::Video) {
            line += QStringLiteral(" %1×%2 %3").arg(s.width).arg(s.height).arg(QString::fromStdString(s.pixelFormat));
            if (s.attachedPicture) line += QObject::tr(" (cover art)");
        } else if (s.kind == media::StreamKind::Audio) {
            line += QStringLiteral(" %1 Hz %2 %3").arg(s.sampleRate).arg(channelText(s.channels), QString::fromStdString(s.sampleFormat));
        }
        lines << line;
    }
    return lines.join(QLatin1Char('\n'));
}

}  // namespace

void MainWindow::chooseMediaToImport() {
    if (lastImportFolder_.isEmpty()) {
        lastImportFolder_ = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
    }
    const QStringList files = QFileDialog::getOpenFileNames(
        this, tr("Import Media"), lastImportFolder_,
        tr("Video and audio files (*.mp4 *.m4v *.mov *.mkv *.webm *.avi *.wmv *.mts *.m2ts *.ts *.mpg *.mpeg "
           "*.mp3 *.m4a *.aac *.wav *.flac *.ogg *.opus);;All files (*)"));
    if (files.isEmpty()) return;
    lastImportFolder_ = QFileInfo(files.front()).absolutePath();
    importMedia(files);
}

void MainWindow::importMedia(const QStringList& paths) {
    for (const QString& path : paths) {
        statusBar()->showMessage(tr("Importing %1…").arg(QFileInfo(path).fileName()));
        jobs_->start([this, path] {
            // Worker thread. `this` outlives the job: the destructor waits for jobs_.
            auto probed = std::make_shared<Result<media::MediaInfo>>(media::probeMedia(toPath(path)));
            QMetaObject::invokeMethod(this, [this, path, probed] { finishImport(path, *probed); }, Qt::QueuedConnection);
        });
    }
}

void MainWindow::finishImport(const QString& path, const Result<media::MediaInfo>& probed) {
    const QString name = QFileInfo(path).fileName();
    if (!probed.ok() || (!probed.value().firstVideo() && !probed.value().firstAudio())) {
        const QString reason = probed.ok() ? tr("it has no video or audio") : importErrorText(probed.error());
        qWarning("import failed for %s: %s", qPrintable(path),
                 probed.ok() ? "no video or audio stream" : probed.error().message.c_str());
        showStatusError(tr("Could not import %1: %2.").arg(name, reason));
        emit importFinished(false);
        return;
    }
    const media::MediaInfo& info = probed.value();
    media_.push_back({path, info});
    const int row = mediaBin_->addEntry(name, describeMedia(info, session_.frameRate()), mediaToolTip(path, info));
    qInfo("imported %s: %s", qPrintable(path), qPrintable(describeMedia(info, session_.frameRate())));
    statusBar()->showMessage(tr("Imported %1").arg(name), 4000);
    activateMedia(row);
    emit importFinished(true);
}

void MainWindow::updatePlayAction() {
    if (!playPause_ || !playback_) return;
    const bool playing = playback_->isPlaying();
    playPause_->setText(playing ? tr("&Pause") : tr("&Play"));
    playPause_->setEnabled(playback_->canPlay());
    playPause_->setToolTip(playback_->canPlay() ? (playing ? tr("Pause (Space)") : tr("Play from the playhead (Space)"))
                                                : tr("Import media to play it"));
}

void MainWindow::activateMedia(int row) {
    if (row < 0 || row >= static_cast<int>(media_.size())) return;
    activeMedia_ = row;
    mediaBin_->setCurrent(row);
    const MediaEntry& entry = media_[static_cast<std::size_t>(row)];
    const QString name = QFileInfo(entry.path).fileName();
    const int activation = ++activation_;

    playback_->setSource(nullptr);
    session_.setPreviewSource(name, mediaLength(entry.info));
    session_.setPlayhead(TimelineTime::origin());
    timeline_->canvas()->zoomToFit();

    preview_->setVideoSource(nullptr);
    const bool hasVideo = entry.info.firstVideo() != nullptr;
    preview_->setMessage(hasVideo ? tr("Opening %1…").arg(name) : tr("Audio only\n%1\nPress Space to play").arg(name));

    struct Opened {
        std::optional<Result<std::unique_ptr<media::VideoReader>>> reader;
        std::optional<Result<playback::OpenedPlayback>> playback;
    };
    const QString path = entry.path;
    const media::MediaInfo info = entry.info;
    jobs_->start([this, path, info, hasVideo, activation] {
        // Worker thread: open the scrub reader and the playback engine (decoders + audio device).
        auto opened = std::make_shared<Opened>();
        if (hasVideo) opened->reader.emplace(media::VideoReader::open(toPath(path)));
        opened->playback.emplace(playback::openPlayback(toPath(path), info));
        QMetaObject::invokeMethod(this, [this, activation, opened, path] {
            if (activation != activation_) return;  // the user picked another file meanwhile
            const QString fileName = QFileInfo(path).fileName();
            bool ok = true;
            if (opened->reader) {
                if (!opened->reader->ok()) {
                    qWarning("cannot open %s for preview: %s", qPrintable(path), opened->reader->error().message.c_str());
                    preview_->setMessage(tr("Cannot show %1\n%2").arg(fileName, importErrorText(opened->reader->error())));
                    ok = false;
                } else {
                    preview_->setVideoSource(std::move(*opened->reader).value());
                }
            }
            if (ok && opened->playback->ok()) {
                auto& p = opened->playback->value();
                playback_->setSource(std::move(p.engine), QString::fromStdString(p.audioNote));
                if (!p.audioNote.empty()) {
                    qWarning("%s", p.audioNote.c_str());
                    showStatusError(QString::fromStdString(p.audioNote));
                }
            } else if (ok) {
                qWarning("cannot play %s: %s", qPrintable(path), opened->playback->error().message.c_str());
                showStatusError(tr("%1 cannot be played: %2").arg(fileName, importErrorText(opened->playback->error())));
            }
            emit previewSourceReady(ok);
        }, Qt::QueuedConnection);
    });
}

}  // namespace studio::ui
