// Qt Test suite for the editor session and UI shell.
//
// Set STUDIOAPP_SCREENSHOT_DIR to save a rendering of the main window
// (used to review layout at different QT_SCALE_FACTOR values).

#include "studio/core/Timecode.h"
#include "studio/editor/EditorSession.h"
#include "studio/ui/Dialogs.h"
#include "studio/ui/MainWindow.h"
#include "studio/ui/Preferences.h"
#include "studio/ui/Theme.h"
#include "studio/ui/TimelineViewport.h"

#include <QAction>
#include <QDockWidget>
#include <QSet>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using namespace studio;
using namespace studio::core;

class UiTests final : public QObject {
    Q_OBJECT

private slots:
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
                                "actionNewRecording", "actionImportMedia", "actionPlayPause"}) {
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

QTEST_MAIN(UiTests)
#include "ui_test.moc"
