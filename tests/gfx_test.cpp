#include <chrono>
#include <cstdio>
#include <cstdlib>

#include <re/test.h>
#include <re/viewport.h>

#include "gfx/raster.h"
#include "gfx/renderer.h"
#include "platform.h"
#include "platform/window.h"

using namespace startopia;
using re::test::check;

namespace {

// Every texel differs from its neighbours, so a shift of one pixel shows.
Image pattern(int w, int h) {
    Image image(w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            image.at(x, y) = 0xFF000000u | static_cast<uint32_t>(x * 37 % 256) << 16 |
                             static_cast<uint32_t>(y * 59 % 256) << 8 | static_cast<uint32_t>((x + y) % 2 * 255);
    return image;
}

#ifdef _WIN32
// Number of pixels that differ. A 16-bit desktop keeps only the upper bits, so those are compared there.
size_t differences(const Image& a, const Image& b, uint32_t mask) {
    if (a.w != b.w || a.h != b.h) return a.px.size() + 1;
    size_t n = 0;
    for (size_t i = 0; i < a.px.size(); ++i) n += (a.px[i] & mask) != (b.px[i] & mask);
    return n;
}
#endif

// A texture drawn flat over a square of size x size pixels, once.
Image drawn(const Image& texture, int size) {
    const auto corner = [&](int x, int y) {
        RasterVertex v;
        v.x = static_cast<float>(x * size), v.y = static_cast<float>(y * size);
        v.u = static_cast<float>(x), v.v = static_cast<float>(y);
        v.light[0] = v.light[1] = v.light[2] = 1;
        return v;
    };
    Image picture(size, size);
    draw_scene({{{corner(0, 0), corner(1, 0), corner(1, 1)}, &texture},
                {{corner(0, 0), corner(1, 1), corner(0, 1)}, &texture}},
               picture);
    return picture;
}


}  // namespace

// The rasteriser does without std::floor, std::lround and std::log2 per pixel: rounding, wrapping and the mip level
// stay what those gave.
RE_TEST(gfx_raster_filters_and_picks_mip_levels) {
    Image stripes(2, 1);
    stripes.px = {0xFF000000u, 0xFFFFFFFFu};
    check(drawn(stripes, 1).at(0, 0) == 0xFF808080u, "127.5 rounds up");
    const Image four = drawn(stripes, 4);
    check(four.at(0, 0) == 0xFF404040u && four.at(1, 0) == 0xFF404040u && four.at(2, 0) == 0xFFBFBFBFu &&
              four.at(3, 0) == 0xFFBFBFBFu,
          "the filter wraps around both edges");

    // Each level in a grey of its own, 0 for the full texture.
    const auto grey = [](int side, int level) {
        Image image(side, side);
        for (uint32_t& p : image.px) p = 0xFF000000u + 0x202020u * static_cast<uint32_t>(level);
        return image;
    };
    Image texture = grey(256, 0);
    for (int level = 1; level <= 5; ++level) texture.smaller.push_back(grey(256 >> level, level));
    // Pixels across the texture and the level: log2 of the texels per pixel less 0.4, rounded.
    const int cases[][2] = {{256, 0}, {142, 0}, {134, 1}, {128, 1}, {71, 1}, {67, 2}, {32, 3}, {2, 5}};
    for (const auto& c : cases)
        check(drawn(texture, c[0]).at(c[0] / 2, c[0] / 3) == 0xFF000000u + 0x202020u * static_cast<uint32_t>(c[1]),
              "level at " + std::to_string(c[0]) + " pixels");
}

RE_TEST(gfx_soft_blit) {
    const Image src = pattern(2, 2);
    Image target(6, 5);
    blit_nearest(src, {1, 0, 4, 4}, target);
    check(target.at(0, 0) == 0xFF000000u && target.at(5, 4) == 0xFF000000u, "black around");
    check(target.at(1, 0) == src.at(0, 0) && target.at(2, 1) == src.at(0, 0), "top left texel doubled");
    check(target.at(3, 2) == src.at(1, 1) && target.at(4, 3) == src.at(1, 1), "bottom right texel doubled");
}

// A steady frame is rasterised once; a changed corner or a frame that is not steady is rasterised again.
RE_TEST(gfx_scene_cache) {
    Image white(1, 1), first(32, 32), second(32, 32), fresh(32, 32);
    white.px[0] = 0xFFFFFFFFu;
    Frame frame;
    frame.steady = true;
    frame.triangles = {
        {{{0, 0, 0, 1, 0, 0, {1, 1, 1}}, {32, 0, 0, 1, 0, 0, {1, 1, 1}}, {0, 32, 0, 1, 0, 0, {1, 1, 1}}}, &white}};
    SceneCache cache;
    compose(frame, first, &cache);
    cache.scene.px.assign(cache.scene.px.size(), 0xFF123456u);
    compose(frame, second, &cache);
    check(second.at(0, 0) == 0xFF123456u, "the standing scene is taken from the cache");

    frame.triangles[0].v[0].light[0] = 0.5f;
    compose(frame, second, &cache);
    compose(frame, fresh);
    check(second.px == fresh.px && second.px != first.px, "a changed scene is drawn again");

    frame.steady = false;
    cache.scene.px.assign(cache.scene.px.size(), 0xFF123456u);
    compose(frame, second, &cache);
    check(second.px == fresh.px, "a frame that is not steady is always drawn");
}

#ifdef _WIN32
RE_TEST(gfx_background_window) {
    const Window window("test", 320, 240, true);
    check(MonitorFromWindow(window.hwnd(), MONITOR_DEFAULTTONULL) == nullptr, "on no monitor");
    check(GetForegroundWindow() != window.hwnd(), "not in front");
}

// A callback that throws inside the window procedure must not end the process.
RE_TEST(gfx_window_throws_on) {
    const auto thrown = [](const std::function<void()>& act) -> std::string {
        try {
            act();
        } catch (const std::runtime_error& e) {
            return e.what();
        }
        return "";
    };
    const auto fail = [] { throw std::runtime_error("broken take"); };
    const auto quit_posted = [] {
        MSG msg;
        return PeekMessageA(&msg, nullptr, WM_QUIT, WM_QUIT, PM_REMOVE) != 0;
    };
    {
        Window window("test", 320, 240, true);
        check(thrown([&] { window.run(fail); }) == "broken take", "paint");
        PostMessageA(window.hwnd(), WM_CHAR, 'a', 0);
        check(thrown([&] { window.pump([&](const Input&) { fail(); }); }) == "broken take", "input");
        check(
            thrown([&] { window.run([] {}, nullptr, [&]() -> bool { throw std::runtime_error("idle"); }); }) == "idle",
            "idle");
        bool painting = false;
        const auto paint = [&] {
            if (painting) fail();
        };
        const auto idle = [&] {
            painting = true;
            window.redraw_now();
            return true;
        };
        check(thrown([&] { window.run(paint, nullptr, idle); }) == "broken take", "redraw_now");
    }
    check(!quit_posted(), "nothing left that would close the error box");
}

RE_TEST(gfx_d3d9_readback) {
    Window window("test", 320, 240, true);
    std::string why;
    const auto d3d9 = make_d3d9_renderer(window, &why);
    if (!d3d9) {
        // Build servers have no graphics card; on a developer machine a missing device is an error.
        check(std::getenv("CI") != nullptr, "Direct3D 9 device (" + why + ")");
        return;
    }
    window.pump();
    const Image src = pattern(64, 32);
    RECT rc = {};
    GetClientRect(window.hwnd(), &rc);
    // Integer, 1:1, and two fractional scales where pixel centres fall exactly on texel borders.
    const re::ViewRect views[] = {
        re::fit_view(src.w, src.h, rc.right, rc.bottom, true), {3, 5, 64, 32}, {0, 0, 96, 48}, {7, 2, 224, 112}};
    for (const re::ViewRect& view : views) {
        Image drawn, expected(rc.right, rc.bottom);
        check(d3d9->draw(src, view, &drawn), "drawn");
        blit_nearest(src, view, expected);
        HDC dc = GetDC(nullptr);
        const uint32_t mask = GetDeviceCaps(dc, BITSPIXEL) == 16 ? 0xF8FCF8u : 0xFFFFFFu;
        ReleaseDC(nullptr, dc);
        const size_t n = differences(drawn, expected, mask);
        check(n == 0, std::to_string(view.w) + "x" + std::to_string(view.h) + ": " + std::to_string(n) +
                          " pixels differ from the software blit");
    }
}
#endif

