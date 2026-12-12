#include "studio/ui/Theme.h"

#include <QApplication>
#include <QPalette>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>

namespace studio::ui {

QString toSettingsValue(ColorSchemePreference p) {
    switch (p) {
        case ColorSchemePreference::Light: return QStringLiteral("light");
        case ColorSchemePreference::Dark: return QStringLiteral("dark");
        case ColorSchemePreference::System: break;
    }
    return QStringLiteral("system");
}

ColorSchemePreference colorSchemeFromSettingsValue(const QString& value) {
    if (value == QLatin1String("light")) return ColorSchemePreference::Light;
    if (value == QLatin1String("dark")) return ColorSchemePreference::Dark;
    return ColorSchemePreference::System;
}

QString displayName(ColorSchemePreference p) {
    switch (p) {
        case ColorSchemePreference::Light: return QObject::tr("Light");
        case ColorSchemePreference::Dark: return QObject::tr("Dark");
        case ColorSchemePreference::System: break;
    }
    return QObject::tr("Follow Windows setting");
}

namespace {

QPalette darkPalette() {
    QPalette p;
    const QColor text(0xe3, 0xe5, 0xe8);
    const QColor disabled(0x6b, 0x70, 0x79);
    p.setColor(QPalette::Window, QColor(0x20, 0x22, 0x26));
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, QColor(0x18, 0x19, 0x1c));
    p.setColor(QPalette::AlternateBase, QColor(0x24, 0x26, 0x2a));
    p.setColor(QPalette::ToolTipBase, QColor(0x2b, 0x2e, 0x33));
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::PlaceholderText, QColor(0x8a, 0x8f, 0x98));
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, QColor(0x2b, 0x2e, 0x33));
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, QColor(0xff, 0x6b, 0x6b));
    p.setColor(QPalette::Highlight, QColor(0x2a, 0x9d, 0x8f));
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Link, QColor(0x5c, 0xc8, 0xbb));
    p.setColor(QPalette::Light, QColor(0x3a, 0x3d, 0x43));
    p.setColor(QPalette::Midlight, QColor(0x32, 0x35, 0x3a));
    p.setColor(QPalette::Mid, QColor(0x3a, 0x3d, 0x43));
    p.setColor(QPalette::Dark, QColor(0x14, 0x15, 0x18));
    p.setColor(QPalette::Shadow, Qt::black);
    for (auto role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText}) {
        p.setColor(QPalette::Disabled, role, disabled);
    }
    p.setColor(QPalette::Disabled, QPalette::Highlight, QColor(0x3a, 0x3d, 0x43));
    return p;
}

QPalette lightPalette() {
    QPalette p;
    const QColor text(0x1d, 0x1f, 0x23);
    const QColor disabled(0x9a, 0xa0, 0xa8);
    p.setColor(QPalette::Window, QColor(0xf3, 0xf4, 0xf6));
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, Qt::white);
    p.setColor(QPalette::AlternateBase, QColor(0xf0, 0xf1, 0xf3));
    p.setColor(QPalette::ToolTipBase, Qt::white);
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::PlaceholderText, QColor(0x80, 0x86, 0x8f));
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, QColor(0xe9, 0xea, 0xee));
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, QColor(0xc6, 0x28, 0x28));
    p.setColor(QPalette::Highlight, QColor(0x1f, 0x8a, 0x7e));
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Link, QColor(0x17, 0x6f, 0x66));
    p.setColor(QPalette::Light, Qt::white);
    p.setColor(QPalette::Midlight, QColor(0xe0, 0xe2, 0xe6));
    p.setColor(QPalette::Mid, QColor(0xc9, 0xcc, 0xd2));
    p.setColor(QPalette::Dark, QColor(0xa0, 0xa4, 0xab));
    p.setColor(QPalette::Shadow, QColor(0x60, 0x60, 0x60));
    for (auto role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText}) {
        p.setColor(QPalette::Disabled, role, disabled);
    }
    return p;
}

}  // namespace

ThemeManager::ThemeManager(QObject* parent) : QObject(parent) {
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [this] {
        if (preference_ == ColorSchemePreference::System) applyPalette();
    });
}

void ThemeManager::apply(ColorSchemePreference preference) {
    preference_ = preference;
    // Requesting a scheme also makes Windows draw a matching title bar.
    switch (preference) {
        case ColorSchemePreference::Light: QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Light); break;
        case ColorSchemePreference::Dark: QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Dark); break;
        case ColorSchemePreference::System: QGuiApplication::styleHints()->unsetColorScheme(); break;
    }
    applyPalette();
}

void ThemeManager::applyPalette() {
    switch (preference_) {
        case ColorSchemePreference::Light: dark_ = false; break;
        case ColorSchemePreference::Dark: dark_ = true; break;
        case ColorSchemePreference::System:
            // Unknown (no system preference reported) falls back to dark, the editor default.
            dark_ = QGuiApplication::styleHints()->colorScheme() != Qt::ColorScheme::Light;
            break;
    }
    QApplication::setPalette(dark_ ? darkPalette() : lightPalette());
    emit themeChanged();
}

QColor ThemeManager::markerColor(bool dark) {
    return dark ? QColor(0xf2, 0xb1, 0x3c) : QColor(0xc7, 0x80, 0x00);
}

QColor ThemeManager::canvasBackground(bool dark) {
    return dark ? QColor(0x0e, 0x0f, 0x11) : QColor(0xd9, 0xdb, 0xdf);
}

}  // namespace studio::ui
