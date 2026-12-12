#include "studio/render/Gpu.h"
#include "studio/render/Renderer.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <iostream>
#include <vector>

using namespace studio;
using render::Rect;

namespace {

struct Pixel {
    int b, g, r;
};

Pixel at(const std::vector<std::uint8_t>& img, int width, int x, int y) {
    const std::size_t i = (static_cast<std::size_t>(y) * width + x) * 4;
    return {img[i], img[i + 1], img[i + 2]};
}

std::unique_ptr<render::Renderer> makeRenderer() {
    auto r = render::Renderer::create();
    EXPECT_TRUE(r.ok()) << (r.ok() ? "" : r.error().message);
    return r.ok() ? std::move(r).value() : nullptr;
}

}  // namespace

TEST(FitRect, LetterboxesAndPillarboxes) {
    EXPECT_EQ(render::fitRect(1920, 1080, 1920, 1080), (Rect{0, 0, 1920, 1080}));
    EXPECT_EQ(render::fitRect(1920, 1080, 960, 960), (Rect{0, 210, 960, 540}));   // bars top/bottom
    EXPECT_EQ(render::fitRect(1080, 1920, 1000, 1000), (Rect{218, 0, 563, 1000}));  // bars left/right (437 px split 218 + 219)
    EXPECT_EQ(render::fitRect(4, 3, 401, 301), (Rect{0, 0, 401, 301}));
    EXPECT_EQ(render::fitRect(0, 10, 100, 100), Rect{});
    EXPECT_EQ(render::fitRect(10, 10, 100, 0), Rect{});
    // Extreme ratios still give at least one pixel.
    EXPECT_EQ(render::fitRect(100000, 1, 100, 100).height, 1);
}

TEST(Gpu, EnumeratesAdapters) {
    const auto adapters = render::enumerateAdapters();
    ASSERT_FALSE(adapters.empty());
    for (const auto pref : {render::GpuPreference::Default, render::GpuPreference::HighPerformance,
                            render::GpuPreference::MinimumPower}) {
        const auto list = render::enumerateAdapters(pref);
        ASSERT_FALSE(list.empty());
        std::cout << "[gpu] preference " << static_cast<int>(pref) << ": ";
        for (const auto& a : list) {
            std::cout << a.name << " (" << render::vendorName(a.vendorId) << ", " << a.dedicatedVideoMemory / (1024 * 1024)
                      << " MiB" << (a.software ? ", software" : "") << "); ";
        }
        std::cout << "\n";
    }
}

TEST(Renderer, CreatesDeviceAndReportsAdapter) {
    auto r = makeRenderer();
    ASSERT_TRUE(r);
    std::cout << "[gpu] renderer on " << r->adapter().name << " (" << render::vendorName(r->adapter().vendorId)
              << "), feature level " << r->featureLevel() << "\n";
    EXPECT_FALSE(r->adapter().name.empty());
    EXPECT_FALSE(r->hasImage());
}

TEST(Renderer, DrawsLetterboxedPictureOffscreen) {
    auto r = makeRenderer();
    ASSERT_TRUE(r);
    r->setBackground({0.0f, 1.0f, 0.0f, 1.0f});  // green bars, easy to tell apart

    // 8x4 picture: left half red, right half blue.
    const int w = 8, h = 4;
    std::vector<std::uint8_t> img(static_cast<std::size_t>(w) * h * 4);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            std::uint8_t* p = img.data() + (static_cast<std::size_t>(y) * w + x) * 4;
            const bool left = x < w / 2;
            p[0] = left ? 0 : 255;  // B
            p[1] = 0;               // G
            p[2] = left ? 255 : 0;  // R
            p[3] = 255;
        }
    }
    ASSERT_TRUE(r->setImage(img.data(), w, h, w * 4).ok());
    ASSERT_TRUE(r->hasImage());

    // 2:1 picture in a 64x64 target -> 64x32 at y = 16, green bars above and below.
    auto out = r->renderToMemory(64, 64);
    ASSERT_TRUE(out.ok()) << out.error().message;
    const auto& px = out.value();
    ASSERT_EQ(px.size(), 64u * 64u * 4u);

    for (const int y : {0, 8, 15, 48, 55, 63}) {
        const Pixel p = at(px, 64, 32, y);
        EXPECT_TRUE(p.g > 240 && p.r < 15 && p.b < 15) << "bar row " << y << ": " << p.r << "," << p.g << "," << p.b;
    }
    const Pixel left = at(px, 64, 8, 32);
    EXPECT_TRUE(left.r > 240 && left.g < 15 && left.b < 15) << left.r << "," << left.g << "," << left.b;
    const Pixel right = at(px, 64, 56, 32);
    EXPECT_TRUE(right.b > 240 && right.g < 15 && right.r < 15) << right.r << "," << right.g << "," << right.b;

    // Clearing the picture leaves only the background.
    r->clearImage();
    auto empty = r->renderToMemory(16, 16);
    ASSERT_TRUE(empty.ok());
    const Pixel c = at(empty.value(), 16, 8, 8);
    EXPECT_TRUE(c.g > 240 && c.r < 15 && c.b < 15);
}

TEST(Renderer, RejectsInvalidInput) {
    auto r = makeRenderer();
    ASSERT_TRUE(r);
    std::uint8_t one[4] = {};
    EXPECT_FALSE(r->setImage(nullptr, 1, 1, 4).ok());
    EXPECT_FALSE(r->setImage(one, 1, 1, 2).ok());  // stride too small
    EXPECT_FALSE(r->setImage(one, 0, 1, 4).ok());
    EXPECT_FALSE(r->renderToMemory(0, 10).ok());
}
