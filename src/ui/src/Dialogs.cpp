#include "studio/ui/Dialogs.h"

#include "studio/ui/Preferences.h"
#include "studio/ui/Theme.h"

#include "studio/media/FfmpegBuildInfo.h"
#include "studio/render/Gpu.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QStyle>
#include <QSysInfo>
#include <QTableWidget>
#include <QVBoxLayout>

namespace studio::ui {

// ---------------------------------------------------------------- Preferences

PreferencesDialog::PreferencesDialog(Preferences& prefs, ThemeManager& theme, QWidget* parent)
    : QDialog(parent),
      prefs_(prefs),
      theme_(theme),
      colorScheme_(new QComboBox(this)),
      restoreLayout_(new QCheckBox(this)),
      verboseLogging_(new QCheckBox(this)) {
    setWindowTitle(tr("Preferences"));
    setObjectName(QStringLiteral("preferencesDialog"));

    for (auto p : {ColorSchemePreference::System, ColorSchemePreference::Light, ColorSchemePreference::Dark}) {
        colorScheme_->addItem(displayName(p), QVariant::fromValue(static_cast<int>(p)));
    }
    colorScheme_->setCurrentIndex(colorScheme_->findData(static_cast<int>(prefs_.colorScheme())));
    restoreLayout_->setText(tr("Restore window size and panel layout on startup"));
    restoreLayout_->setChecked(prefs_.restoreWindowLayout());
    verboseLogging_->setText(tr("Verbose diagnostic logging"));
    verboseLogging_->setToolTip(tr("Writes more detail to the log files. Useful when reporting a problem."));
    verboseLogging_->setChecked(prefs_.verboseLogging());

    auto* form = new QFormLayout;
    form->addRow(tr("&Appearance:"), colorScheme_);
    form->addRow(QString(), restoreLayout_);
    form->addRow(tr("Diagnostics:"), verboseLogging_);

    auto* location = new QLabel(tr("Preferences are stored in:\n%1").arg(prefs_.storageLocation()), this);
    location->setWordWrap(true);
    location->setForegroundRole(QPalette::PlaceholderText);
    location->setTextInteractionFlags(Qt::TextSelectableByMouse);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(location);
    layout->addStretch(1);
    layout->addWidget(buttons);
}

void PreferencesDialog::accept() {
    const auto scheme = static_cast<ColorSchemePreference>(colorScheme_->currentData().toInt());
    prefs_.setColorScheme(scheme);
    prefs_.setRestoreWindowLayout(restoreLayout_->isChecked());
    prefs_.setVerboseLogging(verboseLogging_->isChecked());
    prefs_.sync();
    theme_.apply(scheme);
    QDialog::accept();
}

// ---------------------------------------------------------------- Shortcuts

ShortcutsDialog::ShortcutsDialog(const QList<QAction*>& actions, QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("Keyboard Shortcuts"));
    setObjectName(QStringLiteral("shortcutsDialog"));

    auto* table = new QTableWidget(this);
    table->setColumnCount(3);
    table->setHorizontalHeaderLabels({tr("Command"), tr("Shortcut"), tr("Status")});
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->verticalHeader()->hide();

    for (QAction* a : actions) {
        if (a->shortcuts().isEmpty()) continue;
        QStringList keys;
        for (const QKeySequence& k : a->shortcuts()) keys << k.toString(QKeySequence::NativeText);
        const int row = table->rowCount();
        table->insertRow(row);
        table->setItem(row, 0, new QTableWidgetItem(QString(a->text()).remove(QLatin1Char('&'))));
        table->setItem(row, 1, new QTableWidgetItem(keys.join(QStringLiteral(", "))));
        table->setItem(row, 2, new QTableWidgetItem(a->isEnabled() ? tr("Available") : tr("Planned / unavailable")));
    }
    table->resizeColumnsToContents();
    table->horizontalHeader()->setStretchLastSection(true);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(table);
    layout->addWidget(buttons);
    resize(fontMetrics().averageCharWidth() * 70, fontMetrics().height() * 28);
}

// ---------------------------------------------------------------- Diagnostics

QString buildDiagnosticsReport(const Preferences& prefs, const QString& logFile, const QString& previewRenderer) {
    QStringList lines;
    lines << QStringLiteral("StudioApp %1").arg(QApplication::applicationVersion());
#ifdef NDEBUG
    lines << QStringLiteral("Build: Release");
#else
    lines << QStringLiteral("Build: Debug");
#endif
    lines << QStringLiteral("Qt: runtime %1, compiled against %2").arg(QString::fromLatin1(qVersion()), QStringLiteral(QT_VERSION_STR));
    lines << QStringLiteral("OS: %1 (kernel %2, %3)")
                 .arg(QSysInfo::prettyProductName(), QSysInfo::kernelVersion(), QSysInfo::currentCpuArchitecture());
    lines << QStringLiteral("Style: %1").arg(QApplication::style() ? QApplication::style()->name() : QString());
    {
        const auto ff = studio::media::ffmpegBuildInfo();
        lines << QStringLiteral("FFmpeg: %1 (avcodec %2, avformat %3, avutil %4)")
                     .arg(QString::fromStdString(ff.version), QString::fromStdString(ff.avcodecVersion),
                          QString::fromStdString(ff.avformatVersion), QString::fromStdString(ff.avutilVersion));
        lines << QStringLiteral("FFmpeg license: %1%2")
                     .arg(QString::fromStdString(ff.license),
                          studio::media::isLgplBuild(ff) ? QString() : QStringLiteral("  [NOT the expected LGPL build]"));
        QStringList hw;
        for (const char* f : {"d3d11va", "dxva2", "mediafoundation", "nvenc", "nvdec", "libvpl", "amf"}) {
            if (studio::media::isConfigured(ff, f)) {
                hw << QString::fromLatin1(f);
            }
        }
        lines << QStringLiteral("FFmpeg hardware support compiled in: %1 (runtime availability not yet checked)")
                     .arg(hw.isEmpty() ? QStringLiteral("none") : hw.join(QStringLiteral(", ")));
    }
    lines << QString();

    // GPUs in the order Windows ranks them for this app; the preview uses the first one.
    const auto describeAdapter = [](const studio::render::AdapterInfo& a) {
        return QStringLiteral("%1 [%2, %3 MiB dedicated%4]")
            .arg(QString::fromStdString(a.name), QString::fromLatin1(studio::render::vendorName(a.vendorId)))
            .arg(a.dedicatedVideoMemory / (1024 * 1024))
            .arg(a.software ? QStringLiteral(", software") : QString());
    };
    const auto adapters = studio::render::enumerateAdapters(studio::render::GpuPreference::Default);
    lines << QStringLiteral("GPU adapters (Windows order for this app): %1").arg(adapters.size());
    for (const auto& a : adapters) lines << QStringLiteral("  ") + describeAdapter(a);
    const auto fast = studio::render::enumerateAdapters(studio::render::GpuPreference::HighPerformance);
    if (!fast.empty()) lines << QStringLiteral("High-performance GPU: %1").arg(describeAdapter(fast.front()));
    lines << QStringLiteral("Preview renderer: %1")
                 .arg(previewRenderer.isEmpty() ? QStringLiteral("(not reported)") : previewRenderer);
    lines << QString();

    const auto screens = QGuiApplication::screens();
    lines << QStringLiteral("Screens: %1").arg(screens.size());
    for (const QScreen* s : screens) {
        const QRect g = s->geometry();
        lines << QStringLiteral("  %1%2").arg(s->name(), s == QGuiApplication::primaryScreen() ? QStringLiteral(" (primary)") : QString());
        lines << QStringLiteral("    logical geometry: %1x%2 at (%3, %4)").arg(g.width()).arg(g.height()).arg(g.x()).arg(g.y());
        lines << QStringLiteral("    device pixel ratio: %1 (scaling %2%)").arg(s->devicePixelRatio()).arg(qRound(s->devicePixelRatio() * 100));
        lines << QStringLiteral("    logical DPI: %1, physical DPI: %2").arg(s->logicalDotsPerInch(), 0, 'f', 1).arg(s->physicalDotsPerInch(), 0, 'f', 1);
        lines << QStringLiteral("    refresh rate: %1 Hz").arg(s->refreshRate(), 0, 'f', 2);
    }
    lines << QString();
    lines << QStringLiteral("Preferences file: %1").arg(prefs.storageLocation());
    lines << QStringLiteral("Log file: %1").arg(logFile.isEmpty() ? QStringLiteral("(unavailable)") : logFile);
    lines << QStringLiteral("Verbose logging: %1").arg(prefs.verboseLogging() ? QStringLiteral("on") : QStringLiteral("off"));
    return lines.join(QLatin1Char('\n'));
}

DiagnosticsDialog::DiagnosticsDialog(const Preferences& prefs, const QString& logFile, const QString& previewRenderer,
                                     QWidget* parent)
    : QDialog(parent) {
    setWindowTitle(tr("Diagnostics"));
    setObjectName(QStringLiteral("diagnosticsDialog"));

    auto* text = new QPlainTextEdit(this);
    text->setReadOnly(true);
    text->setPlainText(buildDiagnosticsReport(prefs, logFile, previewRenderer));
    text->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    auto* copy = buttons->addButton(tr("&Copy to Clipboard"), QDialogButtonBox::ActionRole);
    connect(copy, &QPushButton::clicked, this, [text] { QGuiApplication::clipboard()->setText(text->toPlainText()); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto* note = new QLabel(tr("Technical details for troubleshooting. No recordings or project content are included."), this);
    note->setWordWrap(true);

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(note);
    layout->addWidget(text);
    layout->addWidget(buttons);
    resize(fontMetrics().averageCharWidth() * 80, fontMetrics().height() * 24);
}

}  // namespace studio::ui
