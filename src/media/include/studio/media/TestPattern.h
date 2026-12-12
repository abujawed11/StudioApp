#pragma once

// Writes a small synthetic media file (moving-bar video + sine tone) with FFmpeg's
// built-in LGPL encoders: MPEG-4 Part 2 video and AAC audio. Used to generate test
// fixtures at test time instead of committing media to git, and as the first proof
// that the encode/mux path works. Not a user-facing export path.

#include "studio/core/Cancellation.h"
#include "studio/core/Result.h"
#include "studio/core/Time.h"

#include <filesystem>

namespace studio::media {

struct TestPatternSpec {
    int width = 320;   // must be even (4:2:0)
    int height = 180;  // must be even
    core::FrameRate frameRate{30, 1};
    core::Duration duration = core::Duration::fromSeconds(1);
    bool video = true;
    bool audio = true;
    int sampleRate = 48'000;
    int channels = 2;
    double toneHz = 440.0;
};

// The container comes from the file extension (.mp4, .mkv, .mov ...).
// On failure or cancellation no partial file is left behind.
[[nodiscard]] core::Result<void> writeTestPattern(const std::filesystem::path& path, const TestPatternSpec& spec,
                                                  const core::CancellationToken& cancel = {});

}  // namespace studio::media
