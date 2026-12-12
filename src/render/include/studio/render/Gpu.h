#pragma once

// GPU adapter discovery (DXGI). Used for diagnostics and adapter choice on
// hybrid laptops (e.g. Intel iGPU + NVIDIA dGPU).

#include <cstdint>
#include <string>
#include <vector>

namespace studio::render {

struct AdapterInfo {
    std::string name;  // UTF-8, from the driver
    unsigned vendorId = 0;
    unsigned deviceId = 0;
    std::uint64_t dedicatedVideoMemory = 0;
    std::uint64_t sharedSystemMemory = 0;
    bool software = false;  // WARP / Microsoft Basic Render Driver
};

enum class GpuPreference {
    Default,          // Windows' choice for this app (Settings > System > Display > Graphics)
    HighPerformance,  // usually the discrete GPU
    MinimumPower,     // usually the integrated GPU
};

// Adapters in the order Windows ranks them for `preference`.
[[nodiscard]] std::vector<AdapterInfo> enumerateAdapters(GpuPreference preference = GpuPreference::Default);

[[nodiscard]] const char* vendorName(unsigned vendorId) noexcept;

}  // namespace studio::render
