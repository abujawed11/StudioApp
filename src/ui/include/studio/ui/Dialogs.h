#pragma once

#include <QDialog>
#include <QList>
#include <QString>

class QAction;
class QCheckBox;
class QComboBox;

namespace studio::ui {

class Preferences;
class ThemeManager;

class PreferencesDialog final : public QDialog {
    Q_OBJECT

public:
    PreferencesDialog(Preferences& prefs, ThemeManager& theme, QWidget* parent = nullptr);

    void accept() override;

private:
    Preferences& prefs_;
    ThemeManager& theme_;
    QComboBox* colorScheme_;
    QCheckBox* restoreLayout_;
    QCheckBox* verboseLogging_;
};

// Lists every action that has a shortcut, generated from the live actions.
class ShortcutsDialog final : public QDialog {
    Q_OBJECT

public:
    ShortcutsDialog(const QList<QAction*>& actions, QWidget* parent = nullptr);
};

// Technical information for bug reports. Contains no media or project content.
// previewRenderer: the preview GPU status line (PreviewWidget::rendererStatus), if known.
[[nodiscard]] QString buildDiagnosticsReport(const Preferences& prefs, const QString& logFile,
                                             const QString& previewRenderer = QString());

class DiagnosticsDialog final : public QDialog {
    Q_OBJECT

public:
    DiagnosticsDialog(const Preferences& prefs, const QString& logFile, const QString& previewRenderer = QString(),
                      QWidget* parent = nullptr);
};

}  // namespace studio::ui
