// Phase 0 build check: a minimal Qt Widgets window linked against studio_core.
// The real application shell (media bin, preview, timeline, inspector) is Phase 1.

#include "studio/core/Rational.h"

#include <QApplication>
#include <QLabel>
#include <QMainWindow>
#include <QStatusBar>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("StudioApp"));
    QApplication::setOrganizationName(QStringLiteral("StudioApp"));

    // A real call into the core library, so the link is exercised.
    const auto frameMicros = studio::core::rescale(1, studio::core::Rational(1001, 30000),
                                                   studio::core::Rational(1, 1'000'000));

    QMainWindow window;
    window.setWindowTitle(QStringLiteral("StudioApp"));

    auto* label = new QLabel(
        QStringLiteral("StudioApp foundation build\nQt %1 · one 29.97 fps frame = %2 µs")
            .arg(QString::fromLatin1(qVersion()))
            .arg(frameMicros),
        &window);
    label->setAlignment(Qt::AlignCenter);
    window.setCentralWidget(label);
    window.statusBar()->showMessage(QStringLiteral("Phase 0 — toolchain check"));

    window.resize(960, 600);
    window.show();
    return QApplication::exec();
}
