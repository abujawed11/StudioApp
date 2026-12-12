#pragma once

// Preview, media bin and inspector panels.

#include <QWidget>

class QLabel;
class QStackedWidget;

namespace studio::editor {
class EditorSession;
}

namespace studio::ui {

class ThemeManager;

// Phase 1: shows the project canvas and playhead time. Real D3D11 video
// rendering replaces the painted canvas in Phase 2 (ADR-002).
class PreviewWidget final : public QWidget {
    Q_OBJECT

public:
    PreviewWidget(editor::EditorSession& session, const ThemeManager& theme, QWidget* parent = nullptr);
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    editor::EditorSession& session_;
    const ThemeManager& theme_;
};

class MediaBinPanel final : public QWidget {
    Q_OBJECT

public:
    explicit MediaBinPanel(QWidget* parent = nullptr);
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
