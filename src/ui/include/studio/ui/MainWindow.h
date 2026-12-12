#pragma once

#include <QByteArray>
#include <QMainWindow>

class QAction;
class QDockWidget;
class QLabel;

namespace studio::editor {
class EditorSession;
}

namespace studio::ui {

class Preferences;
class ThemeManager;
class TimelinePanel;

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    MainWindow(editor::EditorSession& session, Preferences& prefs, ThemeManager& theme, QWidget* parent = nullptr);

    // Every action registered in the menus, for the shortcut list and tests.
    [[nodiscard]] QList<QAction*> allActions() const { return actions_; }

    // Enables Help > Open Logs Folder and shows the path in Diagnostics.
    void setLogFile(const QString& path);

signals:
    // Emitted after the user accepts the Preferences dialog.
    void preferencesChanged();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    QAction* makeAction(QMenu* menu, const QString& objectName, const QString& text,
                        const QList<QKeySequence>& shortcuts = {});
    QAction* makePlannedAction(QMenu* menu, const QString& objectName, const QString& text, const QString& plannedNote,
                               const QList<QKeySequence>& shortcuts = {});
    void createDocks();
    void createMenus();
    void updateUndoActions();
    void updateStatus();
    void showStatusError(const QString& text);
    void resetLayout();

    editor::EditorSession& session_;
    Preferences& prefs_;
    ThemeManager& theme_;
    TimelinePanel* timeline_ = nullptr;
    QList<QDockWidget*> docks_;
    QList<QAction*> actions_;
    QAction* undo_ = nullptr;
    QAction* redo_ = nullptr;
    QAction* deleteMarker_ = nullptr;
    QAction* openLogs_ = nullptr;
    QString logFile_;
    QLabel* timecodeLabel_ = nullptr;
    QByteArray defaultState_;
};

}  // namespace studio::ui
