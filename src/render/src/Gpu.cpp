#include "studio/render/Gpu.h"

#include "DxCommon.h"

namespace studio::render {

namespace detail {

std::string toUtf8(const wchar_t* text) {
    if (!text || !*text) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (n <= 1) return {};
    std::string out(static_cast<std::size_t>(n - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), n, nullptr, nullptr);
    return out;
}

AdapterInfo describe(IDXGIAdapter1* adapter) {
    AdapterInfo info;
    DXGI_ADAPTER_DESC1 desc{};
    if (adapter && SUCCEEDED(adapter->GetDesc1(&desc))) {
        info.name = toUtf8(desc.Description);
        info.vendorId = desc.VendorId;
        info.deviceId = desc.DeviceId;
        info.dedicatedVideoMemory = desc.DedicatedVideoMemory;
        info.sharedSystemMemory = desc.SharedSystemMemory;
        info.software = (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0;
    }
    return info;
}

std::vector<ComPtr<IDXGIAdapter1>> adapters(GpuPreference preference) {
    std::vector<ComPtr<IDXGIAdapter1>> out;
    ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return out;

    ComPtr<IDXGIFactory6> factory6;
    if (SUCCEEDED(factory.As(&factory6))) {
        const DXGI_GPU_PREFERENCE pref = preference == GpuPreference::HighPerformance ? DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE
                                         : preference == GpuPreference::MinimumPower  ? DXGI_GPU_PREFERENCE_MINIMUM_POWER
                                                                                      : DXGI_GPU_PREFERENCE_UNSPECIFIED;
        for (UINT i = 0;; ++i) {
            ComPtr<IDXGIAdapter1> a;
            if (factory6->EnumAdapterByGpuPreference(i, pref, IID_PPV_ARGS(&a)) == DXGI_ERROR_NOT_FOUND) break;
            out.push_back(std::move(a));
        }
        return out;
    }
    for (UINT i = 0;; ++i) {
        ComPtr<IDXGIAdapter1> a;
        if (factory->EnumAdapters1(i, &a) == DXGI_ERROR_NOT_FOUND) break;
        out.push_back(std::move(a));
    }
    return out;
}

}  // namespace detail

std::vector<AdapterInfo> enumerateAdapters(GpuPreference preference) {
    std::vector<AdapterInfo> out;
    for (const auto& a : detail::adapters(preference)) out.push_back(detail::describe(a.Get()));
    return out;
}

const char* vendorName(unsigned vendorId) noexcept {
    switch (vendorId) {
    case 0x10DE: return "NVIDIA";
    case 0x8086: return "Intel";
    case 0x1002:
    case 0x1022: return "AMD";
    case 0x1414: return "Microsoft";
    case 0x5143: return "Qualcomm";
    default: return "Unknown";
    }
}

}  // namespace studio::render
