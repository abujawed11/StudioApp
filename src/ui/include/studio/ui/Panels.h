#pragma once

// Media bin and inspector panels. The preview is in Preview.h.

#include <QWidget>

class QLabel;
class QListWidget;
class QStackedWidget;

namespace studio::editor {
class EditorSession;
}

namespace studio::ui {

class ThemeManager;

// Imported files (Phase 2: listed for this session only; saved with projects in Phase 6).
class MediaBinPanel final : public QWidget {
    Q_OBJECT

public:
    explicit MediaBinPanel(QWidget* parent = nullptr);

    // Adds a row and returns its index.
    int addEntry(const QString& title, const QString& details, const QString& toolTip);
    // Selects a row without emitting entryActivated.
    void setCurrent(int row);
    [[nodiscard]] int count() const;
    [[nodiscard]] int current() const;

signals:
    void importRequested();
    // The user selected a row.
    void entryActivated(int row);

private:
    QListWidget* list_;
    QLabel* empty_;
};

class InspectorPanel final : public QWidget {
    Q_OBJECT

public:
    explicit InspectorPanel(editor::EditorSession& session, QWidget* parent = nullptr);

private:
    void refresh();

    editor::EditorSession& session_;
    QStackedWidget* stack_;
    QLabel* projectInfo_;
    QLabel* markerName_;
    QLabel* markerTime_;
    QLabel* markerFrame_;
};

}  // namespace studio::ui
