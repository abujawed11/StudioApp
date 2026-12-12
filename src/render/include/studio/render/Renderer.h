#pragma once

// D3D11 picture renderer (ADR-002). One Renderer owns the device and the current
// picture; it draws that picture letterboxed either into a window (SwapChainView)
// or into memory (renderToMemory), through the same shaders, so preview and
// offscreen output match.
//
// Threading: all calls on one thread (the UI thread for the preview).

#include "studio/render/Gpu.h"

#include "studio/core/Result.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace studio::render {

struct Rect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    friend bool operator==(const Rect&, const Rect&) = default;
};

// The largest rectangle with the source aspect ratio, centred in the target
// (letterbox or pillarbox). Empty if any size is not positive.
[[nodiscard]] Rect fitRect(int sourceWidth, int sourceHeight, int targetWidth, int targetHeight);

struct Color {
    float r = 0, g = 0, b = 0, a = 1;
};

struct RendererOptions {
    GpuPreference preference = GpuPreference::Default;
    bool allowSoftwareFallback = true;  // WARP if no hardware device can be created
};

class Renderer {
public:
    static core::Result<std::unique_ptr<Renderer>> create(const RendererOptions& options = {});
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    [[nodiscard]] const AdapterInfo& adapter() const noexcept;
    [[nodiscard]] std::string featureLevel() const;

    // Copies a BGRA image (rows `stride` bytes apart) to the GPU as the current picture.
    core::Result<void> setImage(const std::uint8_t* bgra, int width, int height, int stride);
    void clearImage() noexcept;
    [[nodiscard]] bool hasImage() const noexcept;

    void setBackground(Color c) noexcept;

    // Draws the current picture letterboxed into a width x height target and
    // returns its BGRA pixels (stride = width * 4).
    core::Result<std::vector<std::uint8_t>> renderToMemory(int width, int height);

private:
    friend class SwapChainView;
    struct Impl;
    explicit Renderer(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

enum class PresentResult { Shown, Occluded };

// A flip-model swap chain on a native window. The Renderer must outlive it.
class SwapChainView {
public:
    // `hwnd` is the HWND of the target window; sizes are in physical pixels.
    static core::Result<std::unique_ptr<SwapChainView>> create(Renderer& renderer, void* hwnd, int width, int height);
    ~SwapChainView();
    SwapChainView(const SwapChainView&) = delete;
    SwapChainView& operator=(const SwapChainView&) = delete;

    core::Result<void> resize(int width, int height);
    // Draws the renderer's current picture and presents it (waits for vsync).
    core::Result<PresentResult> present();

    [[nodiscard]] int width() const noexcept;
    [[nodiscard]] int height() const noexcept;

private:
    struct Impl;
    explicit SwapChainView(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

}  // namespace studio::render
