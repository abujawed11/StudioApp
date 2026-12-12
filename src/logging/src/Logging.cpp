#include "studio/logging/Logging.h"

#include <QString>
#include <QtGlobal>

#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/spdlog.h>
#ifdef _WIN32
#include <spdlog/sinks/msvc_sink.h>
#endif

#include <chrono>
#include <cstring>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace studio::logging {

namespace {
constexpr std::size_t kMaxFileBytes = 5 * 1024 * 1024;
constexpr std::size_t kMaxFiles = 4;  // studioapp.log + 4 rotated = at most ~25 MB

std::filesystem::path g_logFile;

std::string toUtf8(const std::filesystem::path& p) {
    const std::u8string u8 = p.u8string();
    return std::string(u8.begin(), u8.end());
}

void qtMessageHandler(QtMsgType type, const QMessageLogContext& context, const QString& message) {
    const std::string text = message.toStdString();
    const char* category = context.category;
    const bool showCategory = category != nullptr && std::strcmp(category, "default") != 0;
    const auto log = [&](spdlog::level::level_enum level) {
        if (showCategory) {
            spdlog::log(level, "[{}] {}", category, text);
        } else {
            spdlog::log(level, "{}", text);
        }
    };
    switch (type) {
        case QtDebugMsg: log(spdlog::level::debug); break;
        case QtInfoMsg: log(spdlog::level::info); break;
        case QtWarningMsg: log(spdlog::level::warn); break;
        case QtCriticalMsg: log(spdlog::level::err); break;
        case QtFatalMsg:
            log(spdlog::level::critical);
            spdlog::default_logger()->flush();  // Qt aborts after the handler returns
            break;
    }
}
}  // namespace

core::Result<void> initialize(const LogConfig& config) {
    std::vector<spdlog::sink_ptr> sinks;
#if defined(_WIN32) && !defined(NDEBUG)
    sinks.push_back(std::make_shared<spdlog::sinks::msvc_sink_mt>());
#endif

    std::optional<core::Error> fileError;
    try {
        const std::filesystem::path file = config.directory / "studioapp.log";
        // UTF-8 path; works for any Unicode folder because the executable's
        // manifest sets the process code page to UTF-8 (ADR-009).
        sinks.push_back(std::make_shared<spdlog::sinks::rotating_file_sink_mt>(toUtf8(file), kMaxFileBytes, kMaxFiles));
        g_logFile = file;
    } catch (const spdlog::spdlog_ex& e) {
        fileError = core::Error{core::ErrorCode::IoError, e.what()};
        g_logFile.clear();
    }

    auto logger = std::make_shared<spdlog::logger>("studio", sinks.begin(), sinks.end());
    logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] [t%t] %v");
    logger->flush_on(spdlog::level::warn);
    spdlog::set_default_logger(std::move(logger));
    setVerbose(config.verbose);
    spdlog::flush_every(std::chrono::seconds(2));

    if (fileError) {
        spdlog::warn("log file unavailable: {}", fileError->message);
        return *fileError;
    }
    return {};
}

void setVerbose(bool verbose) {
    spdlog::set_level(verbose ? spdlog::level::debug : spdlog::level::info);
}

void installQtMessageHandler() {
    qInstallMessageHandler(qtMessageHandler);
}

void shutdown() {
    qInstallMessageHandler(nullptr);
    spdlog::shutdown();
}

std::filesystem::path logFilePath() {
    return g_logFile;
}

}  // namespace studio::logging
