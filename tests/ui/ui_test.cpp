// Qt Test suite for the editor session and UI shell.
//
// Set STUDIOAPP_SCREENSHOT_DIR to save a rendering of the main window
// (used to review layout at different QT_SCALE_FACTOR values).

#include "studio/core/Timecode.h"
#include "studio/editor/EditorSession.h"
#include "studio/ui/Dialogs.h"
#include "studio/media/TestPattern.h"
#include "studio/ui/MainWindow.h"
#include "studio/ui/Panels.h"
#include "studio/ui/PlaybackController.h"
#include "studio/ui/Preview.h"
#include "studio/ui/Preferences.h"
#include "studio/ui/Theme.h"
#include "studio/ui/TimelineViewport.h"

#include <QAction>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QSet>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QToolButton>
#include <QLabel>
#include <QtTest>

#include <filesystem>

using namespace studio;
using namespace studio::core;

class UiTests final : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void viewportMapsTimeAndPixels();
    void viewportZoomKeepsAnchorFixed();
    void viewportTickStepIsNiceAndReadable();
    void preferencesRoundTrip();
    void sessionPlayheadSnapsToFramesAndClamps();
    void sessionMarkersUndoRedoAndSelection();
    void mainWindowActionsAreWired();
    void mainWindowShortcutsDoNotConflict();
    void mainWindowRenders();
    void diagnosticsReportListsScreens();
    void sessionPreviewSourceExtendsContent();
    void importShowsFramesInPreview();
    void importReportsUnsupportedFiles();
    void playbackPlaysPausesAndStopsAtEnd();
};

namespace {
TimelineTime seconds(double s) {
    return TimelineTime::fromFlicks(std::llround(s * kFlicksPerSecond));
}
}  // namespace

void UiTests::viewportMapsTimeAndPixels() {
    ui::TimelineViewport v;
    v.setPixelsPerSecond(100);
    v.setOrigin(seconds(2));
    QCOMPARE(v.xFor(seconds(3)), 100.0);
    QCOMPARE(v.timeAt(250), seconds(4.5));
    QCOMPARE(v.timeAt(-10'000), TimelineTime::origin());  // clamped at zero
    QCOMPARE(v.visibleDuration(500), Duration::fromSeconds(5));
    v.setOrigin(seconds(-5));
    QCOMPARE(v.origin(), TimelineTime::origin());
}

void UiTests::viewportZoomKeepsAnchorFixed() {
    ui::TimelineViewport v;
    v.setPixelsPerSecond(50);
    v.setOrigin(seconds(10));
    const TimelineTime anchor = v.timeAt(300);
    v.zoomAround(300, 2.0);
    QCOMPARE(v.pixelsPerSecond(), 100.0);
    QVERIFY(std::abs(v.xFor(anchor) - 300) < 0.01);
    v.zoomAround(0, 1e9);
    QCOMPARE(v.pixelsPerSecond(), ui::TimelineViewport::kMaxPixelsPerSecond);
}

void UiTests::viewportTickStepIsNiceAndReadable() {
    const FrameRate fps30{30, 1};
    // Wide zoom: whole seconds or minutes, at least minPixels apart.
    for (double pps : {0.05, 0.5, 5.0, 50.0, 500.0, 4000.0}) {
        const Duration step = ui::TimelineViewport::majorTickStep(pps, fps30, 90);
        QVERIFY2(step.toSecondsApprox() * pps >= 90, qPrintable(QString::number(pps)));
    }
    QCOMPARE(ui::TimelineViewport::majorTickStep(100, fps30, 90), Duration::fromSeconds(1));
    QCOMPARE(ui::TimelineViewport::majorTickStep(4000, fps30, 90), frameStart(FrameIndex{1}, fps30));
}

void UiTests::preferencesRoundTrip() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("prefs.ini"));
    {
        QSettings s(path, QSettings::IniFormat);
        ui::Preferences p(s);
        QCOMPARE(p.colorScheme(), ui::ColorSchemePreference::System);  // default
        QVERIFY(p.restoreWindowLayout());
        p.setColorScheme(ui::ColorSchemePreference::Light);
        p.setRestoreWindowLayout(false);
        p.setWindowState(QByteArray("state"));
        p.sync();
    }
    QSettings s(path, QSettings::IniFormat);
    ui::Preferences p(s);
    QCOMPARE(p.colorScheme(), ui::ColorSchemePreference::Light);
    QVERIFY(!p.restoreWindowLayout());
    QCOMPARE(p.windowState(), QByteArray("state"));
    p.clearWindowLayout();
    QVERIFY(p.windowState().isEmpty());
    QCOMPARE(ui::colorSchemeFromSettingsValue(QStringLiteral("garbage")), ui::ColorSchemePreference::System);
}

void UiTests::sessionPlayheadSnapsToFramesAndClamps() {
    editor::EditorSession s;
    QSignalSpy spy(&s, &editor::EditorSession::playheadChanged);
    s.setPlayhead(seconds(1.01));  // 30.3 frames -> frame 30
    QCOMPARE(s.playheadFrame().value, 30);
    QCOMPARE(s.playhead(), seconds(1));
    s.setPlayhead(seconds(1.0));  // same frame: no signal
    QCOMPARE(spy.count(), 1);
    s.stepFrames(-100);
    QCOMPARE(s.playhead(), TimelineTime::origin());
    s.stepBy(Duration::fromSeconds(2));
    QCOMPARE(s.playheadFrame().value, 60);
    QCOMPARE(QString::fromStdString(formatTimecode(s.playhead().sinceOrigin(), s.frameRate())), QStringLiteral("00:00:02;00"));
}

void UiTests::sessionMarkersUndoRedoAndSelection() {
    editor::EditorSession s;
    QVERIFY(!s.isModified());
    s.setPlayhead(seconds(5));
    QVERIFY(s.addMarkerAtPlayhead().ok());
    QCOMPARE(s.markers().size(), size_t(1));
    QVERIFY(s.selectedMarker().has_value());
    QVERIFY(s.isModified());
    QCOMPARE(s.undoText(), QStringLiteral("Add Marker"));
    // QVERIFY, not QCOMPARE: QTest would pick up core::toString(ErrorCode) via ADL.
    QVERIFY(s.addMarkerAtPlayhead().error().code == ErrorCode::AlreadyExists);

    s.setPlayhead(seconds(9));
    QVERIFY(s.addMarkerAtPlayhead().ok());
    QCOMPARE(s.contentEnd(), seconds(9));
    QVERIFY(s.deleteSelectedMarker().ok());
    QCOMPARE(s.markers().size(), size_t(1));
    QVERIFY(!s.selectedMarker().has_value());
    QVERIFY(s.deleteSelectedMarker().error().code == ErrorCode::InvalidArgument);

    QVERIFY(s.undo());  // marker at 9 s is back
    QCOMPARE(s.markers().size(), size_t(2));
    QVERIFY(s.undo());
    QVERIFY(s.undo());
    QVERIFY(s.markers().empty());
    QVERIFY(!s.isModified());
    QVERIFY(s.redo().ok());
    QCOMPARE(s.markers().size(), size_t(1));
}

void UiTests::mainWindowActionsAreWired() {
    QTemporaryDir dir;
    QSettings settings(dir.filePath(QStringLiteral("prefs.ini")), QSettings::IniFormat);
    ui::Preferences prefs(settings);
    ui::ThemeManager theme;
    editor::EditorSession session;
    ui::MainWindow w(session, prefs, theme);

    const auto action = [&](const char* name) {
        auto* a = w.findChild<QAction*>(QString::fromLatin1(name));
        if (!a) qFatal("missing action %s", name);
        return a;
    };

    // Planned features are visibly disabled.
    for (const char* planned : {"actionNewProject", "actionOpenProject", "actionSave", "actionSaveAs",
                                "actionNewRecording"}) {
        QVERIFY2(!action(planned)->isEnabled(), planned);
        QVERIFY2(action(planned)->toolTip().startsWith(QStringLiteral("Planned")), planned);
    }

    QVERIFY(!action("actionUndo")->isEnabled());
    QVERIFY(!action("actionDeleteMarker")->isEnabled());

    action("actionNextFrame")->trigger();
    QCOMPARE(session.playheadFrame().value, 1);
    action("actionForwardOneSecond")->trigger();
    QCOMPARE(session.playheadFrame().value, 31);

    action("actionAddMarker")->trigger();
    QCOMPARE(session.markers().size(), size_t(1));
    QVERIFY(action("actionUndo")->isEnabled());
    QCOMPARE(action("actionUndo")->text(), QStringLiteral("&Undo Add Marker"));
    QVERIFY(action("actionDeleteMarker")->isEnabled());
    QVERIFY(w.isWindowModified());

    action("actionGoToStart")->trigger();
    QCOMPARE(session.playhead(), TimelineTime::origin());
    action("actionGoToEnd")->trigger();
    QCOMPARE(session.playheadFrame().value, 31);

    action("actionUndo")->trigger();
    QVERIFY(session.markers().empty());
    QVERIFY(!w.isWindowModified());
    QVERIFY(action("actionRedo")->isEnabled());
    action("actionRedo")->trigger();
    QCOMPARE(session.markers().size(), size_t(1));

    // Docks exist and can be reset after hiding.
    auto* timelineDock = w.findChild<QDockWidget*>(QStringLiteral("timelineDock"));
    QVERIFY(timelineDock);
    timelineDock->hide();
    action("actionResetLayout")->trigger();
    QVERIFY(!timelineDock->isHidden());
}

void UiTests::mainWindowShortcutsDoNotConflict() {
    QTemporaryDir dir;
    QSettings settings(dir.filePath(QStringLiteral("prefs.ini")), QSettings::IniFormat);
    ui::Preferences prefs(settings);
    ui::ThemeManager theme;
    editor::EditorSession session;
    ui::MainWindow w(session, prefs, theme);

    QSet<QString> seen;
    for (QAction* a : w.allActions()) {
        QVERIFY2(!a->objectName().isEmpty(), qPrintable(a->text()));
        for (const QKeySequence& k : a->shortcuts()) {
            const QString key = k.toString(QKeySequence::PortableText);
            QVERIFY2(!seen.contains(key), qPrintable(QStringLiteral("duplicate shortcut %1").arg(key)));
            seen.insert(key);
        }
    }
    QVERIFY(seen.size() >= 15);
}

void UiTests::mainWindowRenders() {
    QTemporaryDir dir;
    QSettings settings(dir.filePath(QStringLiteral("prefs.ini")), QSettings::IniFormat);
    ui::Preferences prefs(settings);
    ui::ThemeManager theme;
    theme.apply(ui::ColorSchemePreference::Dark);
    editor::EditorSession session;
    ui::MainWindow w(session, prefs, theme);  // default size and dock proportions
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    // Some content so markers, selection and playhead are visible.
    for (double t : {2.0, 7.5, 12.0}) {
        session.setPlayhead(seconds(t));
        QVERIFY(session.addMarkerAtPlayhead().ok());
    }
    session.setPlayhead(seconds(9.4));
    QTest::qWait(50);

    const QPixmap shot = w.grab();
    QVERIFY(!shot.isNull());
    // Core panels keep usable sizes: preview larger than the timeline panel.
    auto* preview = w.findChild<QWidget*>(QStringLiteral("preview"));
    auto* timeline = w.findChild<QWidget*>(QStringLiteral("timelineCanvas"));
    QVERIFY(preview && timeline);
    QVERIFY2(preview->height() > timeline->height(),
             qPrintable(QStringLiteral("preview %1 vs timeline %2").arg(preview->height()).arg(timeline->height())));
    QVERIFY(timeline->height() >= timeline->minimumSizeHint().height());

    const QByteArray outDir = qgetenv("STUDIOAPP_SCREENSHOT_DIR");
    if (!outDir.isEmpty()) {
        const qreal dpr = w.devicePixelRatio();
        const QString file = QStringLiteral("%1/mainwindow_dpr%2.png").arg(QString::fromLocal8Bit(outDir)).arg(qRound(dpr * 100));
        QVERIFY(shot.save(file));
        qInfo("saved %s", qPrintable(file));
    }
    // Discard the session so closing does not prompt.
    while (session.undo()) {
    }
    w.close();
}

void UiTests::diagnosticsReportListsScreens() {
    QTemporaryDir dir;
    QSettings settings(dir.filePath(QStringLiteral("prefs.ini")), QSettings::IniFormat);
    ui::Preferences prefs(settings);
    const QString report = ui::buildDiagnosticsReport(prefs, QStringLiteral("C:/logs/studioapp.log"));
    QVERIFY(report.contains(QStringLiteral("device pixel ratio")));
    QVERIFY(report.contains(QStringLiteral("Qt: runtime")));
    QVERIFY(report.contains(prefs.storageLocation()));
    QVERIFY(report.contains(QStringLiteral("C:/logs/studioapp.log")));
    QVERIFY(ui::buildDiagnosticsReport(prefs, QString()).contains(QStringLiteral("(unavailable)")));
}

void UiTests::initTestCase() {
    QApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings);  // as in main.cpp
}

void UiTests::sessionPreviewSourceExtendsContent() {
    editor::EditorSession s;
    QSignalSpy spy(&s, &editor::EditorSession::previewSourceChanged);
    QCOMPARE(s.contentEnd(), TimelineTime::origin());
    s.setPreviewSource(QStringLiteral("clip.mp4"), Duration::fromSeconds(2));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(s.contentEnd().sinceOrigin(), frameStart(FrameIndex{59}, s.frameRate()));  // last frame of 2 s at 30 fps
    s.setPreviewSource(QStringLiteral("clip.mp4"), Duration::fromSeconds(2));
    QCOMPARE(spy.count(), 1);  // unchanged: no signal
    s.setPreviewSource(QString(), Duration::fromSeconds(5));  // empty name clears
    QVERIFY(!s.previewSourceLength().has_value());
    QCOMPARE(s.contentEnd(), TimelineTime::origin());
}

void UiTests::importShowsFramesInPreview() {
    QTemporaryDir dir;
    QSettings settings(dir.filePath(QStringLiteral("prefs.ini")), QSettings::IniFormat);
    ui::Preferences prefs(settings);
    ui::ThemeManager theme;
    editor::EditorSession session;

    media::TestPatternSpec spec;  // 320x180, 30 fps, 1 s, with audio
    const QString clip = dir.filePath(QStringLiteral("clip.mp4"));
    QVERIFY(media::writeTestPattern(std::filesystem::path(clip.toStdU16String()), spec).ok());

    ui::MainWindow w(session, prefs, theme);
    auto* action = w.findChild<QAction*>(QStringLiteral("actionImportMedia"));
    QVERIFY(action && action->isEnabled());
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QSignalSpy imported(&w, &ui::MainWindow::importFinished);
    QSignalSpy ready(&w, &ui::MainWindow::previewSourceReady);
    w.importMedia({clip});
    QVERIFY(imported.wait(10000));
    QCOMPARE(imported.front().front().toBool(), true);
    QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 10000);
    QCOMPARE(ready.front().front().toBool(), true);

    auto* bin = w.findChild<ui::MediaBinPanel*>(QStringLiteral("mediaBin"));
    QVERIFY(bin);
    QCOMPARE(bin->count(), 1);
    QCOMPARE(bin->current(), 0);
    QCOMPARE(session.previewSourceName(), QStringLiteral("clip.mp4"));
    QCOMPARE(session.previewSourceLength(), std::optional<Duration>(Duration::fromSeconds(1)));
    QCOMPARE(session.contentEnd().sinceOrigin(), frameStart(FrameIndex{29}, session.frameRate()));

    auto* preview = w.findChild<ui::PreviewWidget*>(QStringLiteral("preview"));
    QVERIFY(preview);
    QTRY_VERIFY_WITH_TIMEOUT(preview->displayedFrameTime().has_value(), 10000);
    QVERIFY2(preview->showsVideo(), qPrintable(preview->rendererStatus()));
    QCOMPARE(*preview->displayedFrameTime(), SourceTime::origin());
    qInfo("preview renderer: %s", qPrintable(preview->rendererStatus()));

    // Scrub: every request is answered with the frame at the playhead.
    for (const std::int64_t frame : {15, 3, 29, 0, 22}) {
        session.setPlayhead(TimelineTime::fromOffset(frameStart(FrameIndex{frame}, session.frameRate())));
        QTRY_COMPARE_WITH_TIMEOUT(preview->displayedFrameTime(),
                                  std::optional<SourceTime>(SourceTime::fromOffset(frameStart(FrameIndex{frame}, spec.frameRate))),
                                  5000);
    }
    // Past the end: nothing is drawn, and the preview keeps working afterwards.
    session.setPlayhead(TimelineTime::fromOffset(Duration::fromSeconds(3)));
    QTRY_VERIFY_WITH_TIMEOUT(!preview->displayedFrameTime().has_value(), 5000);
    session.setPlayhead(TimelineTime::origin());
    QTRY_VERIFY_WITH_TIMEOUT(preview->displayedFrameTime().has_value(), 5000);

    // The D3D surface presented frames into its own window, at physical-pixel size.
    auto* surface = w.findChild<ui::VideoSurface*>(QStringLiteral("videoSurface"));
    QVERIFY(surface);
    QVERIFY(surface->presentCount() > 0);
    QCOMPARE(surface->pixelSize().width(), qRound(surface->width() * surface->devicePixelRatio()));

    // Resizing the window resizes the swap chain without errors.
    const int before = surface->presentCount();
    w.resize(w.width() - 120, w.height() - 80);
    QTRY_VERIFY_WITH_TIMEOUT(surface->presentCount() > before, 5000);
    QVERIFY(preview->showsVideo());
    w.close();
}

void UiTests::importReportsUnsupportedFiles() {
    QTemporaryDir dir;
    QSettings settings(dir.filePath(QStringLiteral("prefs.ini")), QSettings::IniFormat);
    ui::Preferences prefs(settings);
    ui::ThemeManager theme;
    editor::EditorSession session;
    const QString notMedia = dir.filePath(QStringLiteral("notes.txt"));
    {
        QFile f(notMedia);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray(4096, '\0'));
    }
    ui::MainWindow w(session, prefs, theme);
    QSignalSpy imported(&w, &ui::MainWindow::importFinished);
    w.importMedia({notMedia, dir.filePath(QStringLiteral("missing.mp4"))});
    QTRY_COMPARE_WITH_TIMEOUT(imported.count(), 2, 10000);
    QCOMPARE(imported.at(0).front().toBool(), false);
    QCOMPARE(imported.at(1).front().toBool(), false);
    auto* bin = w.findChild<ui::MediaBinPanel*>(QStringLiteral("mediaBin"));
    QCOMPARE(bin->count(), 0);
    QVERIFY(!session.previewSourceLength().has_value());
}

void UiTests::playbackPlaysPausesAndStopsAtEnd() {
    QTemporaryDir dir;
    QSettings settings(dir.filePath(QStringLiteral("prefs.ini")), QSettings::IniFormat);
    ui::Preferences prefs(settings);
    ui::ThemeManager theme;
    editor::EditorSession session;

    media::TestPatternSpec spec;  // 1 s, 30 fps; silent tone so the speakers stay quiet
    spec.toneHz = 0;
    const QString clip = dir.filePath(QStringLiteral("play.mp4"));
    QVERIFY(media::writeTestPattern(std::filesystem::path(clip.toStdU16String()), spec).ok());

    ui::MainWindow w(session, prefs, theme);
    auto* play = w.findChild<QAction*>(QStringLiteral("actionPlayPause"));
    QVERIFY(play);
    QVERIFY(!play->isEnabled());  // nothing to play yet
    w.show();
    QVERIFY(QTest::qWaitForWindowExposed(&w));

    QSignalSpy ready(&w, &ui::MainWindow::previewSourceReady);
    w.importMedia({clip});
    QTRY_COMPARE_WITH_TIMEOUT(ready.count(), 1, 10000);
    QVERIFY(ready.front().front().toBool());
    auto* controller = w.findChild<ui::PlaybackController*>(QStringLiteral("playbackController"));
    auto* preview = w.findChild<ui::PreviewWidget*>(QStringLiteral("preview"));
    QVERIFY(controller && preview);
    QVERIFY(controller->canPlay());
    QVERIFY(play->isEnabled());
    qInfo("playback output: %s %s", qPrintable(controller->outputDescription()), qPrintable(controller->note()));

    // Play to the end: the playhead follows the clock and stops on the last frame.
    QElapsedTimer clock;
    clock.start();
    play->trigger();
    QVERIFY(controller->isPlaying());
    QCOMPARE(play->text(), QStringLiteral("&Pause"));
    QTRY_VERIFY_WITH_TIMEOUT(session.playheadFrame().value >= 10, 3000);
    QTRY_VERIFY_WITH_TIMEOUT(!controller->isPlaying(), 4000);
    const qint64 elapsed = clock.elapsed();
    const auto stats = controller->stats();
    qInfo("played 1 s in %lld ms: shown %lld, dropped %lld, underrun %lld", static_cast<long long>(elapsed),
          static_cast<long long>(stats.framesShown), static_cast<long long>(stats.framesDropped),
          static_cast<long long>(stats.audioUnderrunFrames));
    QVERIFY2(elapsed >= 850 && elapsed <= 1600, qPrintable(QString::number(elapsed)));
    QCOMPARE(session.playhead(), session.contentEnd());
    QCOMPARE(play->text(), QStringLiteral("&Play"));
    QVERIFY(stats.framesShown >= 25);
    QTRY_COMPARE_WITH_TIMEOUT(preview->displayedFrameTime(),
                              std::optional<SourceTime>(SourceTime::fromOffset(frameStart(FrameIndex{29}, spec.frameRate))), 5000);

    // Play at the end restarts from the beginning; a scrub pauses and shows the scrubbed frame.
    play->trigger();
    QVERIFY(controller->isPlaying());
    QTRY_VERIFY_WITH_TIMEOUT(session.playheadFrame().value >= 3, 3000);
    QVERIFY(session.playheadFrame().value < 29);
    session.setPlayhead(TimelineTime::fromOffset(frameStart(FrameIndex{20}, session.frameRate())));
    QVERIFY(!controller->isPlaying());
    QTRY_COMPARE_WITH_TIMEOUT(preview->displayedFrameTime(),
                              std::optional<SourceTime>(SourceTime::fromOffset(frameStart(FrameIndex{20}, spec.frameRate))), 5000);

    // The on-screen player controls: clicking Play plays, clicking again pauses and holds the playhead.
    auto* bar = w.findChild<QWidget*>(QStringLiteral("transportBar"));
    QVERIFY(bar && bar->isVisible());
    auto* playButton = bar->findChild<QToolButton*>(QStringLiteral("transportPlay"));
    QVERIFY(playButton && playButton->defaultAction() == play && playButton->isEnabled());
    QTest::mouseClick(playButton, Qt::LeftButton);
    QVERIFY(controller->isPlaying());
    QTRY_VERIFY_WITH_TIMEOUT(session.playheadFrame().value >= 23, 3000);
    QTest::mouseClick(playButton, Qt::LeftButton);
    QVERIFY(!controller->isPlaying());
    const auto pausedAt = session.playheadFrame();
    QTest::qWait(150);
    QCOMPARE(session.playheadFrame(), pausedAt);

    // The other buttons step and jump; the time label shows playhead / length.
    const auto click = [&](const char* name) {
        auto* b = bar->findChild<QToolButton*>(QString::fromLatin1(name));
        QVERIFY2(b && b->isEnabled(), name);
        QTest::mouseClick(b, Qt::LeftButton);
    };
    click("transportStart");
    QCOMPARE(session.playheadFrame().value, 0);
    click("transportNextFrame");
    QCOMPARE(session.playheadFrame().value, 1);
    click("transportForward");
    QCOMPARE(session.playheadFrame().value, 31);  // 1 s later (the playhead may pass the media end)
    click("transportPrevFrame");
    QCOMPARE(session.playheadFrame().value, 30);
    click("transportBack");
    QCOMPARE(session.playheadFrame().value, 0);
    click("transportEnd");
    QCOMPARE(session.playhead(), session.contentEnd());
    auto* time = bar->findChild<QLabel*>(QStringLiteral("transportTime"));
    QVERIFY(time);
    QVERIFY2(time->text().endsWith(QStringLiteral(" / 00:00:01;00")), qPrintable(time->text()));
    w.close();
}

QTEST_MAIN(UiTests)
#include "ui_test.moc"
