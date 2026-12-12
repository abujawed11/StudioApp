#pragma once

// User preferences and window/session UI state. Stored separately from any
// project (default: %APPDATA%\StudioApp\StudioApp.ini). Never project content.

#include "studio/ui/Theme.h"

#include <QByteArray>
#include <QSettings>
#include <QString>

namespace studio::ui {

class Preferences {
public:
    explicit Preferences(QSettings& settings) : settings_(settings) {}

    [[nodiscard]] ColorSchemePreference colorScheme() const;
    void setColorScheme(ColorSchemePreference p);

    [[nodiscard]] bool verboseLogging() const;
    void setVerboseLogging(bool verbose);

    [[nodiscard]] bool restoreWindowLayout() const;
    void setRestoreWindowLayout(bool restore);

    [[nodiscard]] QByteArray windowGeometry() const;
    void setWindowGeometry(const QByteArray& geometry);
    [[nodiscard]] QByteArray windowState() const;
    void setWindowState(const QByteArray& state);
    void clearWindowLayout();

    [[nodiscard]] QString storageLocation() const { return settings_.fileName(); }
    void sync() { settings_.sync(); }

private:
    QSettings& settings_;
};

}  // namespace studio::ui
