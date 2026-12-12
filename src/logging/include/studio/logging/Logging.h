#pragma once

// Application logging (spdlog). Rotating UTF-8 log files in the user's local
// app-data folder, plus the debugger output window in Debug builds. Qt
// messages (qDebug/qInfo/qWarning/...) are routed into the same log.
//
// Logs hold technical events only: no recorded content, no typed text, and
// file paths only where needed for diagnosis.
// Not for real-time audio callbacks (synchronous sinks).

#include "studio/core/Result.h"

#include <filesystem>

namespace studio::logging {

struct LogConfig {
    std::filesystem::path directory;  // created if missing
    bool verbose = false;             // debug level instead of info
};

// Always installs a working logger. Returns IoError if the log file could not
// be opened; logging then continues to the debugger output only.
core::Result<void> initialize(const LogConfig& config);
void setVerbose(bool verbose);
void installQtMessageHandler();
// Flushes and releases sinks; call before exit.
void shutdown();

[[nodiscard]] std::filesystem::path logFilePath();

}  // namespace studio::logging
