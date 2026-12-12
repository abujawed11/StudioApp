// Logging: file creation under a Unicode (Hindi) folder, Qt message routing,
// level switching. Relies on the UTF-8 process manifest (ADR-009).

#include "studio/logging/Logging.h"

#include <QFile>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QtTest>

class LoggingTests final : public QObject {
    Q_OBJECT

private slots:
    void writesToUnicodeFolderAndRoutesQtMessages();
    void reportsUnwritableLocation();
    void cleanup() { studio::logging::shutdown(); }
};

namespace {
QByteArray readAll(const std::filesystem::path& p) {
    QFile f(QString::fromStdU16String(p.u16string()));
    if (!f.open(QIODevice::ReadOnly)) return {};
    return f.readAll();
}
}  // namespace

void LoggingTests::writesToUnicodeFolderAndRoutesQtMessages() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const std::filesystem::path dir =
        std::filesystem::path(tmp.path().toStdU16String()) / std::filesystem::path(u"लॉग फ़ाइलें");

    const auto r = studio::logging::initialize({dir, /*verbose=*/false});
    QVERIFY2(r.ok(), r.ok() ? "" : r.error().message.c_str());
    QCOMPARE(studio::logging::logFilePath(), dir / "studioapp.log");
    QVERIFY(std::filesystem::exists(dir / "studioapp.log"));

    studio::logging::installQtMessageHandler();
    qInfo("info line %d", 1);
    qDebug("debug line hidden");
    studio::logging::setVerbose(true);
    qDebug("debug line shown");
    qWarning("warning नमस्ते");  // flushes (flush_on warn)
    studio::logging::shutdown();

    // Line format: [date time] [level] [tTHREAD] message
    const QString log = QString::fromUtf8(readAll(dir / "studioapp.log"));
    const auto hasLine = [&](const QString& level, const QString& text) {
        return log.contains(QRegularExpression(QStringLiteral(R"(\[%1\] \[t\d+\] %2)")
                                                   .arg(QRegularExpression::escape(level), QRegularExpression::escape(text))));
    };
    QVERIFY2(hasLine(QStringLiteral("info"), QStringLiteral("info line 1")), qPrintable(log));
    QVERIFY(!log.contains(QStringLiteral("debug line hidden")));
    QVERIFY(hasLine(QStringLiteral("debug"), QStringLiteral("debug line shown")));
    QVERIFY(hasLine(QStringLiteral("warning"), QStringLiteral("warning नमस्ते")));
}

void LoggingTests::reportsUnwritableLocation() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    // A regular file where the log directory should be.
    const std::filesystem::path blocker = std::filesystem::path(tmp.path().toStdU16String()) / "blocker";
    QFile f(QString::fromStdU16String(blocker.u16string()));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.close();

    const auto r = studio::logging::initialize({blocker / "logs", false});
    QVERIFY(!r.ok());
    QVERIFY(r.error().code == studio::core::ErrorCode::IoError);
    QVERIFY(studio::logging::logFilePath().empty());
    qInfo("logging still works without a file");  // must not crash
}

QTEST_GUILESS_MAIN(LoggingTests)
#include "logging_test.moc"
