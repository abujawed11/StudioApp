#include "studio/editor/EditorSession.h"
#include "studio/logging/Logging.h"
#include "studio/ui/MainWindow.h"
#include "studio/ui/Preferences.h"
#include "studio/ui/Theme.h"

#include <QApplication>
#include <QDir>
#include <QGuiApplication>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>

#include <filesystem>

namespace {

std::filesystem::path logDirectory() {
    // %LOCALAPPDATA%\StudioApp\logs: machine-local, not roamed.
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return std::filesystem::path(QDir(base).filePath(QStringLiteral("StudioApp/logs")).toStdU16String());
}

void logStartup() {
    qInfo("StudioApp %s starting (Qt runtime %s, %s, %s)", STUDIOAPP_VERSION, qVersion(),
          qPrintable(QSysInfo::prettyProductName()), qPrintable(QSysInfo::currentCpuArchitecture()));
    for (const QScreen* s : QGuiApplication::screens()) {
        qInfo("screen %s: %dx%d logical, device pixel ratio %.2f", qPrintable(s->name()), s->geometry().width(),
              s->geometry().height(), s->devicePixelRatio());
    }
}

}  // namespace

int main(int argc, char* argv[]) {
    // Qt 6 is per-monitor DPI aware (v2) by default; fractional scale factors
    // (125%, 150%) are passed through unrounded.
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("StudioApp"));
    QApplication::setOrganizationName(QStringLiteral("StudioApp"));
    QApplication::setApplicationVersion(QStringLiteral(STUDIOAPP_VERSION));

    // %APPDATA%\StudioApp\StudioApp.ini: user preferences, separate from projects.
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("StudioApp"), QStringLiteral("StudioApp"));
    studio::ui::Preferences prefs(settings);

    const auto logResult = studio::logging::initialize({logDirectory(), prefs.verboseLogging()});
    studio::logging::installQtMessageHandler();
    logStartup();

    studio::ui::ThemeManager theme;
    theme.apply(prefs.colorScheme());

    studio::editor::EditorSession session;
    studio::ui::MainWindow window(session, prefs, theme);
    if (logResult.ok()) {
        window.setLogFile(QString::fromStdU16String(studio::logging::logFilePath().u16string()));
    }
    QObject::connect(&window, &studio::ui::MainWindow::preferencesChanged, [&prefs] {
        studio::logging::setVerbose(prefs.verboseLogging());
        qInfo("preferences updated (verbose logging %s)", prefs.verboseLogging() ? "on" : "off");
    });
    window.show();

    const int exitCode = QApplication::exec();
    qInfo("StudioApp exiting with code %d", exitCode);
    studio::logging::shutdown();
    return exitCode;
}
