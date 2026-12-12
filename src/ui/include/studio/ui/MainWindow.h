#pragma once

#include "studio/core/Result.h"
#include "studio/media/MediaInfo.h"

#include <QByteArray>
#include <QMainWindow>
#include <QStringList>

#include <utility>
#include <vector>

class QAction;
class QDockWidget;
class QLabel;
class QThreadPool;

namespace studio::editor {
class EditorSession;
}

namespace studio::ui {

class MediaBinPanel;
class PlaybackController;
class Preferences;
class PreviewWidget;
class ThemeManager;
class TimelinePanel;

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    MainWindow(editor::EditorSession& session, Preferences& prefs, ThemeManager& theme, QWidget* parent = nullptr);
    ~MainWindow() override;

    // Probes each file on a worker thread and adds it to the media bin; the last
    // successfully imported file becomes the preview source.
    void importMedia(const QStringList& paths);

    // Every action registered in the menus, for the shortcut list and tests.
    [[nodiscard]] QList<QAction*> allActions() const { return actions_; }

    // Enables Help > Open Logs Folder and shows the path in Diagnostics.
    void setLogFile(const QString& path);

signals:
    // Emitted after the user accepts the Preferences dialog.
    void preferencesChanged();
    // One file finished importing (ok = added to the media bin).
    void importFinished(bool ok);
    // The preview source (scrub reader and playback engine) finished opening, or failed to.
    void previewSourceReady(bool ok);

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
    void chooseMediaToImport();
    void finishImport(const QString& path, const core::Result<media::MediaInfo>& probed);
    void activateMedia(int row);
    void updatePlayAction();
    QWidget* createTransportBar();
    void updateTransportIcons();

    struct MediaEntry {
        QString path;
        media::MediaInfo info;
    };

    editor::EditorSession& session_;
    Preferences& prefs_;
    ThemeManager& theme_;
    TimelinePanel* timeline_ = nullptr;
    PreviewWidget* preview_ = nullptr;
    PlaybackController* playback_ = nullptr;
    QAction* playPause_ = nullptr;
    QLabel* transportTime_ = nullptr;
    std::vector<std::pair<QAction*, int>> transportIcons_;  // action, icon kind
    MediaBinPanel* mediaBin_ = nullptr;
    QThreadPool* jobs_ = nullptr;  // import / open work; waited for in the destructor
    std::vector<MediaEntry> media_;
    int activeMedia_ = -1;
    int activation_ = 0;  // increments per activation; stale open results are ignored
    QString lastImportFolder_;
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
