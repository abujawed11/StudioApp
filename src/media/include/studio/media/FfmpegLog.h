#pragma once

// Routes FFmpeg's own log output (av_log) to an application sink instead of stderr.

#include <functional>
#include <string_view>

namespace studio::media {

enum class FfmpegLogLevel { Error, Warning, Info, Debug };

// Called with one complete line (no trailing newline), from whichever thread FFmpeg
// logs on, so the sink must be thread-safe. An empty sink restores FFmpeg's default
// stderr output.
using FfmpegLogSink = std::function<void(FfmpegLogLevel, std::string_view)>;

void routeFfmpegLog(FfmpegLogSink sink);

// Normal: errors and warnings. Verbose: also informational messages.
void setFfmpegLogVerbose(bool verbose);

}  // namespace studio::media
