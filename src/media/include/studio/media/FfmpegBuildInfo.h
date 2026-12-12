#pragma once

// What the linked FFmpeg libraries actually are, read at runtime (ADR-004).

#include <string>

namespace studio::media {

struct FfmpegBuildInfo {
    std::string version;        // av_version_info(), e.g. "9.1"
    std::string avcodecVersion; // "major.minor.micro"
    std::string avformatVersion;
    std::string avutilVersion;
    std::string license;        // avcodec_license()
    std::string configuration;  // avcodec_configuration(): the ./configure flags
};

[[nodiscard]] FfmpegBuildInfo ffmpegBuildInfo();

// True if the license is LGPL and the configuration enables neither GPL nor nonfree code.
[[nodiscard]] bool isLgplBuild(const FfmpegBuildInfo& info);

// True if `--enable-<feature>` appears in the configuration (e.g. "d3d11va", "nvenc").
[[nodiscard]] bool isConfigured(const FfmpegBuildInfo& info, const std::string& feature);

}  // namespace studio::media
