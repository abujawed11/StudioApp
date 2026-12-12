#include "studio/media/FfmpegBuildInfo.h"

#include "Ffmpeg.h"

namespace studio::media {

namespace {

std::string versionString(unsigned v) {
    return std::to_string(AV_VERSION_MAJOR(v)) + "." + std::to_string(AV_VERSION_MINOR(v)) + "." +
           std::to_string(AV_VERSION_MICRO(v));
}

std::string safe(const char* s) { return s ? std::string(s) : std::string(); }

}  // namespace

FfmpegBuildInfo ffmpegBuildInfo() {
    FfmpegBuildInfo info;
    info.version = safe(av_version_info());
    info.avcodecVersion = versionString(avcodec_version());
    info.avformatVersion = versionString(avformat_version());
    info.avutilVersion = versionString(avutil_version());
    info.license = safe(avcodec_license());
    info.configuration = safe(avcodec_configuration());
    return info;
}

bool isConfigured(const FfmpegBuildInfo& info, const std::string& feature) {
    const std::string flag = "--enable-" + feature;
    std::size_t pos = 0;
    while ((pos = info.configuration.find(flag, pos)) != std::string::npos) {
        const std::size_t end = pos + flag.size();
        // Whole-word match: "--enable-gpl" must not match "--enable-gpl-foo".
        if (end == info.configuration.size() || info.configuration[end] == ' ' || info.configuration[end] == '=') {
            return true;
        }
        pos = end;
    }
    return false;
}

bool isLgplBuild(const FfmpegBuildInfo& info) {
    return info.license.find("LGPL") != std::string::npos && !isConfigured(info, "gpl") &&
           !isConfigured(info, "nonfree");
}

}  // namespace studio::media
