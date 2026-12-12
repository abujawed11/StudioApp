#include "studio/render/Renderer.h"

#include "DxCommon.h"

#include <algorithm>
#include <iterator>
#include <cstring>

namespace studio::render {

using core::Error;
using core::ErrorCode;
using detail::ComPtr;
using detail::hrError;

namespace {

// One full-screen triangle; the viewport limits it to the letterbox rectangle.
constexpr char kShaderSource[] = R"(
Texture2D picture : register(t0);
SamplerState linearClamp : register(s0);
struct VSOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
VSOut vs_main(uint id : SV_VertexID) {
    VSOut o;
    o.uv = float2((id << 1) & 2, id & 2);
    o.pos = float4(o.uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    return o;
}
float4 ps_main(VSOut i) : SV_Target {
    return float4(picture.Sample(linearClamp, i.uv).rgb, 1.0);
}
)";

core::Result<ComPtr<ID3DBlob>> compile(const char* entry, const char* target) {
    ComPtr<ID3DBlob> code;
    ComPtr<ID3DBlob> errors;
    const HRESULT hr = D3DCompile(kShaderSource, sizeof(kShaderSource) - 1, "studio_picture", nullptr, nullptr, entry,
                                  target, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
    if (FAILED(hr)) {
        std::string msg = std::string("compile ") + entry;
        if (errors) msg += ": " + std::string(static_cast<const char*>(errors->GetBufferPointer()), errors->GetBufferSize());
        return hrError(hr, msg);
    }
    return code;
}

const char* levelName(D3D_FEATURE_LEVEL l) {
    switch (l) {
    case D3D_FEATURE_LEVEL_12_2: return "12_2";
    case D3D_FEATURE_LEVEL_12_1: return "12_1";
    case D3D_FEATURE_LEVEL_12_0: return "12_0";
    case D3D_FEATURE_LEVEL_11_1: return "11_1";
    case D3D_FEATURE_LEVEL_11_0: return "11_0";
    case D3D_FEATURE_LEVEL_10_1: return "10_1";
    case D3D_FEATURE_LEVEL_10_0: return "10_0";
    default: return "older than 10_0";
    }
}

}  // namespace

Rect fitRect(int sw, int sh, int tw, int th) {
    if (sw <= 0 || sh <= 0 || tw <= 0 || th <= 0) return {};
    // Compare aspect ratios exactly in 64-bit: sw/sh vs tw/th.
    Rect r;
    if (static_cast<long long>(sw) * th >= static_cast<long long>(tw) * sh) {
        r.width = tw;  // source is wider: full width, bars top and bottom
        r.height = static_cast<int>(std::max<long long>(1, (static_cast<long long>(tw) * sh + sw / 2) / sw));
    } else {
        r.height = th;  // source is taller: full height, bars left and right
        r.width = static_cast<int>(std::max<long long>(1, (static_cast<long long>(th) * sw + sh / 2) / sh));
    }
    r.x = (tw - r.width) / 2;
    r.y = (th - r.height) / 2;
    return r;
}

// ---------------------------------------------------------------------------

struct Renderer::Impl {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_10_0;
    AdapterInfo adapter;

    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11SamplerState> sampler;

    ComPtr<ID3D11Texture2D> picture;
    ComPtr<ID3D11ShaderResourceView> pictureView;
    int pictureWidth = 0;
    int pictureHeight = 0;
    bool hasPicture = false;
    Color background{0.06f, 0.06f, 0.07f, 1.0f};

    void draw(ID3D11RenderTargetView* target, int width, int height) {
        context->OMSetRenderTargets(1, &target, nullptr);
        const float clear[4] = {background.r, background.g, background.b, background.a};
        context->ClearRenderTargetView(target, clear);
        if (!hasPicture) return;
        const Rect r = fitRect(pictureWidth, pictureHeight, width, height);
        if (r.width <= 0 || r.height <= 0) return;
        const D3D11_VIEWPORT vp{static_cast<float>(r.x), static_cast<float>(r.y), static_cast<float>(r.width),
                                static_cast<float>(r.height), 0.0f, 1.0f};
        context->RSSetViewports(1, &vp);
        context->IASetInputLayout(nullptr);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vs.Get(), nullptr, 0);
        context->PSSetShader(ps.Get(), nullptr, 0);
        context->PSSetShaderResources(0, 1, pictureView.GetAddressOf());
        context->PSSetSamplers(0, 1, sampler.GetAddressOf());
        context->Draw(3, 0);
        ID3D11ShaderResourceView* none = nullptr;
        context->PSSetShaderResources(0, 1, &none);
    }
};

Renderer::Renderer(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Renderer::~Renderer() = default;

core::Result<std::unique_ptr<Renderer>> Renderer::create(const RendererOptions& options) {
    auto m = std::make_unique<Impl>();
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1,
                                        D3D_FEATURE_LEVEL_10_0};
    const auto tryCreate = [&](IDXGIAdapter* adapter, D3D_DRIVER_TYPE type, UINT flags) {
        m->device.Reset();
        m->context.Reset();
        return D3D11CreateDevice(adapter, type, nullptr, flags, levels, static_cast<UINT>(std::size(levels)),
                                 D3D11_SDK_VERSION, &m->device, &m->level, &m->context);
    };
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
#ifndef NDEBUG
    const UINT debugFlags = flags | D3D11_CREATE_DEVICE_DEBUG;  // needs the optional "Graphics Tools" feature
#else
    const UINT debugFlags = flags;
#endif

    const auto candidates = detail::adapters(options.preference);
    IDXGIAdapter* first = candidates.empty() ? nullptr : candidates.front().Get();
    const D3D_DRIVER_TYPE firstType = first ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE;
    HRESULT hr = tryCreate(first, firstType, debugFlags);
    if (FAILED(hr) && debugFlags != flags) hr = tryCreate(first, firstType, flags);
    if (FAILED(hr) && options.allowSoftwareFallback) hr = tryCreate(nullptr, D3D_DRIVER_TYPE_WARP, flags);
    if (FAILED(hr)) return hrError(hr, "D3D11CreateDevice");

    // Describe the adapter the device actually runs on.
    ComPtr<IDXGIDevice> dxgiDevice;
    ComPtr<IDXGIAdapter> used;
    ComPtr<IDXGIAdapter1> used1;
    if (SUCCEEDED(m->device.As(&dxgiDevice)) && SUCCEEDED(dxgiDevice->GetAdapter(&used)) && SUCCEEDED(used.As(&used1))) {
        m->adapter = detail::describe(used1.Get());
    }

    auto vsCode = compile("vs_main", "vs_4_0");
    if (!vsCode) return vsCode.error();
    auto psCode = compile("ps_main", "ps_4_0");
    if (!psCode) return psCode.error();
    if (hr = m->device->CreateVertexShader(vsCode.value()->GetBufferPointer(), vsCode.value()->GetBufferSize(), nullptr, &m->vs);
        FAILED(hr)) {
        return hrError(hr, "CreateVertexShader");
    }
    if (hr = m->device->CreatePixelShader(psCode.value()->GetBufferPointer(), psCode.value()->GetBufferSize(), nullptr, &m->ps);
        FAILED(hr)) {
        return hrError(hr, "CreatePixelShader");
    }
    D3D11_SAMPLER_DESC sd{};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    if (hr = m->device->CreateSamplerState(&sd, &m->sampler); FAILED(hr)) return hrError(hr, "CreateSamplerState");

    return std::unique_ptr<Renderer>(new Renderer(std::move(m)));
}

const AdapterInfo& Renderer::adapter() const noexcept { return impl_->adapter; }
std::string Renderer::featureLevel() const { return levelName(impl_->level); }
bool Renderer::hasImage() const noexcept { return impl_->hasPicture; }
void Renderer::clearImage() noexcept { impl_->hasPicture = false; }
void Renderer::setBackground(Color c) noexcept { impl_->background = c; }

core::Result<void> Renderer::setImage(const std::uint8_t* bgra, int width, int height, int stride) {
    if (!bgra || width <= 0 || height <= 0 || stride < width * 4) {
        return Error{ErrorCode::InvalidArgument, "setImage: invalid image"};
    }
    Impl& m = *impl_;
    if (!m.picture || m.pictureWidth != width || m.pictureHeight != height) {
        m.picture.Reset();
        m.pictureView.Reset();
        D3D11_TEXTURE2D_DESC td{};
        td.Width = static_cast<UINT>(width);
        td.Height = static_cast<UINT>(height);
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        if (const HRESULT hr = m.device->CreateTexture2D(&td, nullptr, &m.picture); FAILED(hr)) {
            return hrError(hr, "CreateTexture2D (picture)");
        }
        if (const HRESULT hr = m.device->CreateShaderResourceView(m.picture.Get(), nullptr, &m.pictureView); FAILED(hr)) {
            m.picture.Reset();
            return hrError(hr, "CreateShaderResourceView");
        }
        m.pictureWidth = width;
        m.pictureHeight = height;
    }
    m.context->UpdateSubresource(m.picture.Get(), 0, nullptr, bgra, static_cast<UINT>(stride), 0);
    m.hasPicture = true;
    return {};
}

core::Result<std::vector<std::uint8_t>> Renderer::renderToMemory(int width, int height) {
    if (width <= 0 || height <= 0) return Error{ErrorCode::InvalidArgument, "renderToMemory: invalid size"};
    Impl& m = *impl_;
    D3D11_TEXTURE2D_DESC td{};
    td.Width = static_cast<UINT>(width);
    td.Height = static_cast<UINT>(height);
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> target;
    if (const HRESULT hr = m.device->CreateTexture2D(&td, nullptr, &target); FAILED(hr)) {
        return hrError(hr, "CreateTexture2D (offscreen)");
    }
    ComPtr<ID3D11RenderTargetView> rtv;
    if (const HRESULT hr = m.device->CreateRenderTargetView(target.Get(), nullptr, &rtv); FAILED(hr)) {
        return hrError(hr, "CreateRenderTargetView (offscreen)");
    }
    m.draw(rtv.Get(), width, height);

    td.Usage = D3D11_USAGE_STAGING;
    td.BindFlags = 0;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;
    if (const HRESULT hr = m.device->CreateTexture2D(&td, nullptr, &staging); FAILED(hr)) {
        return hrError(hr, "CreateTexture2D (staging)");
    }
    m.context->CopyResource(staging.Get(), target.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (const HRESULT hr = m.context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped); FAILED(hr)) {
        return hrError(hr, "Map (staging)");
    }
    std::vector<std::uint8_t> out(static_cast<std::size_t>(width) * 4 * static_cast<std::size_t>(height));
    for (int y = 0; y < height; ++y) {
        std::memcpy(out.data() + static_cast<std::size_t>(y) * width * 4,
                    static_cast<const std::uint8_t*>(mapped.pData) + static_cast<std::size_t>(y) * mapped.RowPitch,
                    static_cast<std::size_t>(width) * 4);
    }
    m.context->Unmap(staging.Get(), 0);
    return out;
}

// ---------------------------------------------------------------------------

struct SwapChainView::Impl {
    Renderer::Impl* renderer = nullptr;
    HWND hwnd = nullptr;
    ComPtr<IDXGISwapChain1> swapChain;
    ComPtr<ID3D11RenderTargetView> rtv;
    int width = 0;
    int height = 0;

    core::Result<void> createTargetView() {
        ComPtr<ID3D11Texture2D> back;
        if (const HRESULT hr = swapChain->GetBuffer(0, IID_PPV_ARGS(&back)); FAILED(hr)) return hrError(hr, "GetBuffer");
        if (const HRESULT hr = renderer->device->CreateRenderTargetView(back.Get(), nullptr, &rtv); FAILED(hr)) {
            return hrError(hr, "CreateRenderTargetView (swap chain)");
        }
        return {};
    }
};

SwapChainView::SwapChainView(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

SwapChainView::~SwapChainView() {
    if (impl_ && impl_->renderer) {
        impl_->renderer->context->OMSetRenderTargets(0, nullptr, nullptr);
        impl_->rtv.Reset();
        impl_->renderer->context->Flush();
    }
}

core::Result<std::unique_ptr<SwapChainView>> SwapChainView::create(Renderer& renderer, void* hwnd, int width, int height) {
    if (!hwnd) return Error{ErrorCode::InvalidArgument, "SwapChainView: no window"};
    auto m = std::make_unique<Impl>();
    m->renderer = renderer.impl_.get();
    m->hwnd = static_cast<HWND>(hwnd);
    m->width = std::max(1, width);
    m->height = std::max(1, height);

    ComPtr<IDXGIDevice> dxgiDevice;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<IDXGIFactory2> factory;
    HRESULT hr = m->renderer->device.As(&dxgiDevice);
    if (SUCCEEDED(hr)) hr = dxgiDevice->GetAdapter(&adapter);
    if (SUCCEEDED(hr)) hr = adapter->GetParent(IID_PPV_ARGS(&factory));
    if (FAILED(hr)) return hrError(hr, "get DXGI factory");

    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = static_cast<UINT>(m->width);
    desc.Height = static_cast<UINT>(m->height);
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
    if (hr = factory->CreateSwapChainForHwnd(m->renderer->device.Get(), m->hwnd, &desc, nullptr, nullptr, &m->swapChain);
        FAILED(hr)) {
        return hrError(hr, "CreateSwapChainForHwnd");
    }
    factory->MakeWindowAssociation(m->hwnd, DXGI_MWA_NO_ALT_ENTER);  // Qt owns fullscreen handling
    if (auto r = m->createTargetView(); !r) return r.error();
    return std::unique_ptr<SwapChainView>(new SwapChainView(std::move(m)));
}

core::Result<void> SwapChainView::resize(int width, int height) {
    Impl& m = *impl_;
    width = std::max(1, width);
    height = std::max(1, height);
    if (width == m.width && height == m.height) return {};
    m.renderer->context->OMSetRenderTargets(0, nullptr, nullptr);
    m.rtv.Reset();
    m.renderer->context->Flush();
    if (const HRESULT hr = m.swapChain->ResizeBuffers(0, static_cast<UINT>(width), static_cast<UINT>(height),
                                                      DXGI_FORMAT_UNKNOWN, 0);
        FAILED(hr)) {
        return hrError(hr, "ResizeBuffers");
    }
    m.width = width;
    m.height = height;
    return m.createTargetView();
}

core::Result<PresentResult> SwapChainView::present() {
    Impl& m = *impl_;
    m.renderer->draw(m.rtv.Get(), m.width, m.height);
    const HRESULT hr = m.swapChain->Present(1, 0);
    if (hr == DXGI_STATUS_OCCLUDED) return PresentResult::Occluded;
    if (FAILED(hr)) return hrError(hr, "Present");
    return PresentResult::Shown;
}

int SwapChainView::width() const noexcept { return impl_->width; }
int SwapChainView::height() const noexcept { return impl_->height; }

}  // namespace studio::render
