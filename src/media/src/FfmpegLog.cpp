#include "studio/media/FfmpegLog.h"

#include "Ffmpeg.h"

#include <cstdarg>
#include <memory>
#include <mutex>
#include <string>

namespace studio::media {

namespace {

std::mutex& sinkMutex() {
    static std::mutex m;
    return m;
}

std::shared_ptr<const FfmpegLogSink>& sinkSlot() {
    static std::shared_ptr<const FfmpegLogSink> sink;
    return sink;
}

FfmpegLogLevel mapLevel(int level) {
    if (level <= AV_LOG_ERROR) return FfmpegLogLevel::Error;
    if (level <= AV_LOG_WARNING) return FfmpegLogLevel::Warning;
    if (level <= AV_LOG_INFO) return FfmpegLogLevel::Info;
    return FfmpegLogLevel::Debug;
}

void callback(void* avcl, int level, const char* fmt, va_list vl) {
    if (level > av_log_get_level()) {
        return;
    }
    std::shared_ptr<const FfmpegLogSink> sink;
    {
        std::lock_guard lock(sinkMutex());
        sink = sinkSlot();
    }
    if (!sink) {
        av_log_default_callback(avcl, level, fmt, vl);
        return;
    }
    // FFmpeg may build one line from several calls; assemble per thread.
    thread_local std::string pending;
    thread_local int printPrefix = 1;
    char buf[1024];
    av_log_format_line2(avcl, level, fmt, vl, buf, sizeof(buf), &printPrefix);
    pending += buf;
    if (!pending.empty() && pending.back() == '\n') {
        while (!pending.empty() && (pending.back() == '\n' || pending.back() == '\r')) {
            pending.pop_back();
        }
        if (!pending.empty()) {
            (*sink)(mapLevel(level), pending);
        }
        pending.clear();
    }
}

}  // namespace

void routeFfmpegLog(FfmpegLogSink sink) {
    {
        std::lock_guard lock(sinkMutex());
        sinkSlot() = sink ? std::make_shared<const FfmpegLogSink>(std::move(sink)) : nullptr;
    }
    av_log_set_callback(&callback);
}

void setFfmpegLogVerbose(bool verbose) { av_log_set_level(verbose ? AV_LOG_INFO : AV_LOG_WARNING); }

}  // namespace studio::media
