#include "studio/ui/Preferences.h"

namespace studio::ui {

namespace {
const QString kColorScheme = QStringLiteral("appearance/colorScheme");
const QString kRestoreLayout = QStringLiteral("window/restoreLayout");
const QString kVerboseLogging = QStringLiteral("diagnostics/verboseLogging");
const QString kGeometry = QStringLiteral("window/geometry");
const QString kState = QStringLiteral("window/state");
}  // namespace

ColorSchemePreference Preferences::colorScheme() const {
    return colorSchemeFromSettingsValue(settings_.value(kColorScheme).toString());
}

void Preferences::setColorScheme(ColorSchemePreference p) {
    settings_.setValue(kColorScheme, toSettingsValue(p));
}

bool Preferences::verboseLogging() const {
    return settings_.value(kVerboseLogging, false).toBool();
}

void Preferences::setVerboseLogging(bool verbose) {
    settings_.setValue(kVerboseLogging, verbose);
}

bool Preferences::restoreWindowLayout() const {
    return settings_.value(kRestoreLayout, true).toBool();
}

void Preferences::setRestoreWindowLayout(bool restore) {
    settings_.setValue(kRestoreLayout, restore);
}

QByteArray Preferences::windowGeometry() const {
    return settings_.value(kGeometry).toByteArray();
}

void Preferences::setWindowGeometry(const QByteArray& geometry) {
    settings_.setValue(kGeometry, geometry);
}

QByteArray Preferences::windowState() const {
    return settings_.value(kState).toByteArray();
}

void Preferences::setWindowState(const QByteArray& state) {
    settings_.setValue(kState, state);
}

void Preferences::clearWindowLayout() {
    settings_.remove(kGeometry);
    settings_.remove(kState);
}

}  // namespace studio::ui
