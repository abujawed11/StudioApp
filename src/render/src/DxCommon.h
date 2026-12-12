#pragma once

// Private to studio_render: Windows / DXGI / D3D11 includes and helpers.

#include <windows.h>

#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include "studio/core/Result.h"
#include "studio/render/Gpu.h"

#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace studio::render::detail {

using Microsoft::WRL::ComPtr;

std::string toUtf8(const wchar_t* text);
AdapterInfo describe(IDXGIAdapter1* adapter);
std::vector<ComPtr<IDXGIAdapter1>> adapters(GpuPreference preference);

inline core::Error hrError(HRESULT hr, std::string_view what) {
    char buf[16];
    snprintf(buf, sizeof(buf), "0x%08lX", static_cast<unsigned long>(hr));
    const bool lost = hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET || hr == DXGI_ERROR_DEVICE_HUNG;
    return core::Error{core::ErrorCode::Internal,
                       std::string(what) + " failed (HRESULT " + buf + (lost ? ", GPU device lost)" : ")")};
}

}  // namespace studio::render::detail
