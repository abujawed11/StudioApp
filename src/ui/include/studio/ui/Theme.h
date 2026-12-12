#pragma once

// StudioApp's own visual style: Qt Fusion with original light and dark
// palettes. "System" follows the Windows app color mode and updates live.

#include <QColor>
#include <QObject>
#include <QString>

namespace studio::ui {

enum class ColorSchemePreference { System, Light, Dark };

[[nodiscard]] QString toSettingsValue(ColorSchemePreference p);
[[nodiscard]] ColorSchemePreference colorSchemeFromSettingsValue(const QString& value);
[[nodiscard]] QString displayName(ColorSchemePreference p);

class ThemeManager final : public QObject {
    Q_OBJECT

public:
    explicit ThemeManager(QObject* parent = nullptr);

    void apply(ColorSchemePreference preference);
    [[nodiscard]] ColorSchemePreference preference() const noexcept { return preference_; }
    [[nodiscard]] bool isDark() const noexcept { return dark_; }

    // Colors for custom-painted widgets that the palette does not cover.
    [[nodiscard]] static QColor markerColor(bool dark);
    [[nodiscard]] static QColor canvasBackground(bool dark);

signals:
    void themeChanged();

private:
    void applyPalette();

    ColorSchemePreference preference_ = ColorSchemePreference::System;
    bool dark_ = true;
};

}  // namespace studio::ui
