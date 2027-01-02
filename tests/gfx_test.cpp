#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>

#include <re/test.h>
#include <re/viewport.h>

#include "gfx/raster.h"
#include "gfx/renderer.h"
#include "platform.h"
#include "platform/window.h"
#include "startup.h"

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

// Number of pixels that differ. A 16-bit desktop keeps only the upper bits, so those are compared there.
size_t differences(const Image& a, const Image& b, uint32_t mask = 0xFFFFFFFFu) {
    if (a.w != b.w || a.h != b.h) return a.px.size() + 1;
    size_t n = 0;
    for (size_t i = 0; i < a.px.size(); ++i) n += (a.px[i] & mask) != (b.px[i] & mask);
    return n;
}

// The renderer puts src into the view as the software does.
void same_as_the_blit(Renderer& renderer, const Image& src, const re::ViewRect& view, Image expected,
                      uint32_t mask = 0xFFFFFFFFu) {
    Image drawn;
    check(renderer.draw(src, view, &drawn), "drawn");
    blit_nearest(src, view, expected);
    const size_t n = differences(drawn, expected, mask);
    check(n == 0, std::to_string(view.w) + "x" + std::to_string(view.h) + ": " + std::to_string(n) +
                      " pixels differ from the software blit");
}

#ifndef _WIN32
// The largest difference of a colour channel.
int furthest(const Image& a, const Image& b) {
    if (a.w != b.w || a.h != b.h) return 256;
    int most = 0;
    for (size_t i = 0; i < a.px.size(); ++i)
        for (int shift = 0; shift < 24; shift += 8)
            most = std::max(
                most, std::abs(static_cast<int>(a.px[i] >> shift & 255) - static_cast<int>(b.px[i] >> shift & 255)));
    return most;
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
    const auto d3d9 = card_renderer(window);
    if (!d3d9) return;
    window.pump();
    const Image src = pattern(64, 32);
    RECT rc = {};
    GetClientRect(window.hwnd(), &rc);
    // Integer, 1:1, and two fractional scales where pixel centres fall exactly on texel borders.
    const re::ViewRect views[] = {
        re::fit_view(src.w, src.h, rc.right, rc.bottom, true), {3, 5, 64, 32}, {0, 0, 96, 48}, {7, 2, 224, 112}};
    HDC dc = GetDC(nullptr);
    const uint32_t mask = GetDeviceCaps(dc, BITSPIXEL) == 16 ? 0xF8FCF8u : 0xFFFFFFu;
    ReleaseDC(nullptr, dc);
    for (const re::ViewRect& view : views) same_as_the_blit(*d3d9, src, view, Image(rc.right, rc.bottom), mask);
}
#else
namespace {

// A floor towards the horizon, filtered from small mip levels at its far end; on it a fence with holes, a window pane
// laid over both, and a wall behind the pane that the pane's depth does not hide, but that of the second one (deep).
struct SmallStation {
    Image floor = pattern(64, 64), fence{16, 16}, pane{1, 1}, wall{1, 1};

    SmallStation() {
        for (int side = 32; side > 0; side /= 2) {
            floor.smaller.emplace_back(side, side);
            for (uint32_t& p : floor.smaller.back().px) p = 0xFF000000u | static_cast<uint32_t>(0x010204 * side);
        }
        for (int y = 0; y < fence.h; ++y)
            for (int x = 0; x < fence.w; ++x) fence.at(x, y) = x / 4 % 2 ? 0xFFC08040u : 0x00C08040u;
        pane.px[0] = 0x80203040u;
        wall.px[0] = 0xFF4060A0u;
    }

    // Corners left top, right top, right bottom, left bottom, each with its distance.
    static void add(std::vector<Triangle>& to, const Image& picture, const float (&corners)[4][3], float repeats,
                    bool blend = false, bool deep = false) {
        RasterVertex v[4];
        for (int i = 0; i < 4; ++i) {
            v[i].x = corners[i][0], v[i].y = corners[i][1];
            v[i].depth = v[i].q = 1 / corners[i][2];
            v[i].u = i == 1 || i == 2 ? repeats : 0, v[i].v = i > 1 ? repeats : 0;
            v[i].light[0] = 1, v[i].light[1] = 0.25f * static_cast<float>(i + 1), v[i].light[2] = 0.5f;
        }
        to.push_back({{v[0], v[1], v[2]}, &picture, blend, deep});
        to.push_back({{v[0], v[2], v[3]}, &picture, blend, deep});
    }

    std::vector<Triangle> view() const {
        std::vector<Triangle> out;
        add(out, floor, {{250, 200, 4000}, {390, 200, 4000}, {900, 480, 300}, {-260, 480, 300}}, 8);
        add(out, fence, {{100.3f, 150.2f, 900}, {300.7f, 170.1f, 1200}, {300.7f, 300.6f, 1200}, {100.3f, 350.4f, 900}},
            2);
        for (const bool deep : {false, true}) {
            const float x = deep ? 340 : 200;
            add(out, pane, {{x, 100, 500}, {x + 90, 100, 500}, {x + 90, 400, 500}, {x, 400, 500}}, 1, true, deep);
            add(out, wall, {{x + 20, 220, 800}, {x + 60, 220, 800}, {x + 60, 260, 800}, {x + 20, 260, 800}}, 1);
        }
        return out;
    }
};

}  // namespace

RE_TEST(gfx_gl_blit) {
    Window window("test", 320, 240, true);
    const auto gl = card_renderer(window);
    if (!gl) return;
    const Image src = pattern(64, 32);
    // Integer, 1:1, fractional where pixel centres fall exactly on texel borders, beyond the window, smaller, nothing.
    const re::ViewRect views[] = {re::fit_view(src.w, src.h, 320, 240, true),
                                  {3, 5, 64, 32},
                                  {0, 0, 96, 48},
                                  {7, 2, 224, 112},
                                  {-50, -20, 500, 333},
                                  {10, 10, 21, 11},
                                  {10, 10, 0, 5}};
    for (const re::ViewRect& view : views) same_as_the_blit(*gl, src, view, Image(320, 240));
    for (int w = 65; w <= 320; w += 17) same_as_the_blit(*gl, src, {1, 2, w, w * 3 / 5}, Image(320, 240));
    Image clear = src;
    for (uint32_t& p : clear.px) p &= 0x00FFFFFFu;
    same_as_the_blit(*gl, clear, {3, 5, 64, 32}, Image(320, 240));  // alpha is ignored

    // A scene before it leaves nothing behind, and the picture follows the window.
    const SmallStation station;
    Frame frame;
    frame.triangles = station.view();
    check(gl->draw_frame(frame, nullptr), "a scene in between");
    window.set_mode(WindowMode::kBorderless, 0, 0);
    const WindowSize size = window.client_size();
    same_as_the_blit(*gl, src, {7, 2, 224, 112}, Image(size.w, size.h));
}

// The layers of a frame: weighted with their alpha, a texel without any is left out whatever its colour.
RE_TEST(gfx_gl_layers) {
    Window window("test", 1280, 720, true);
    const auto gl = card_renderer(window);
    if (!gl) return;
    const Image back = pattern(160, 90);
    Image over(256, 8);
    for (int y = 0; y < over.h; ++y)
        for (int x = 0; x < over.w; ++x)
            over.at(x, y) = static_cast<uint32_t>(x) << 24 | static_cast<uint32_t>(x * y / 7) << 8;
    over.at(0, 3) = 0x00FFFFFFu;
    Frame frame;
    frame.layers = {{&back, {0, 0, 1280, 720}}, {&over, {100, 50, 1000, 600}}};
    Image soft(1280, 720), card;
    compose(frame, soft);
    check(gl->draw_frame(frame, &card), "drawn");
    const int most = furthest(card, soft);
    check(most <= 1, "laid over as in software, at most " + std::to_string(most) + " levels beside it");
}

RE_TEST(gfx_gl_scene) {
    Window window("test", kSceneWidth, kSceneHeight, true);
    const auto gl = card_renderer(window);
    if (!gl) return;
    const SmallStation station;
    Frame frame;
    frame.triangles = station.view();
    Image soft(kSceneWidth, kSceneHeight), card;
    compose(frame, soft);
    check(gl->draw_frame(frame, &card) && card.px.size() == soft.px.size(), "drawn");
    size_t off = 0;
    for (size_t i = 0; i < card.px.size() && i < soft.px.size(); ++i) {
        int most = 0;
        for (int shift = 0; shift < 24; shift += 8)
            most = std::max(most, std::abs(static_cast<int>(card.px[i] >> shift & 255) -
                                           static_cast<int>(soft.px[i] >> shift & 255)));
        off += most > 8;
    }
    const double percent = 100.0 * static_cast<double>(off) / static_cast<double>(soft.px.size());
    std::printf("the scene: %.3f percent of the pixels are more than 8 levels off\n", percent);
    check(percent < 1, std::to_string(percent) + " percent of the scene's pixels differ from the software picture");

    // In pixels of the window, not of the design: in software each pixel of the scene is a block of 2 x 2.
    window.set_mode(WindowMode::kWindowed, 2 * kSceneWidth, 2 * kSceneHeight);
    frame.scale = 2;
    check(gl->draw_frame(frame, &card) && card.w == 2 * kSceneWidth, "drawn at twice the size");
    size_t finer = 0;
    for (int y = 0; y + 1 < card.h; y += 2)
        for (int x = 0; x + 1 < card.w; x += 2)
            finer += card.at(x, y) != card.at(x + 1, y) || card.at(x, y) != card.at(x, y + 1);
    check(finer > card.px.size() / 20, std::to_string(finer) + " blocks show more than one colour");
}

// A texture is kept by its address until the scene goes.
RE_TEST(gfx_gl_forgets_textures) {
    Window window("test", 32, 32, true);
    const auto gl = card_renderer(window);
    if (!gl) return;
    Image texture(1, 1);
    const auto shown = [&](uint32_t colour) {
        texture.px[0] = colour;
        Frame frame;
        SmallStation::add(frame.triangles, texture, {{0, 0, 500}, {32, 0, 500}, {32, 32, 500}, {0, 32, 500}}, 1);
        Image shot;
        check(gl->draw_frame(frame, &shot), "drawn");
        return shot.at(16, 8) >> 16 & 255;
    };
    check(shown(0xFFC00000u) == 0xC0, "the first picture");
    gl->forget_textures();
    check(shown(0xFF400000u) == 0x40, "the next one at the same address");
}

// Asked for by name, and what another system has.
RE_TEST(gfx_gl_by_name) {
    Window window("test", 32, 32, true);
    if (!card_renderer(window)) return;
    check(std::string(make_renderer("gl", window)->name()) == "gl", "gl");
    check(std::string(make_renderer("auto", window)->name()) == "gl", "auto takes the graphics card");
    check(std::string(make_renderer("gdi", window)->name()) == "software", "gdi");
    std::string why;
    try {
        make_renderer("d3d9", window);
    } catch (const std::runtime_error& e) {
        why = e.what();
    }
    check(why.find("d3d9") != std::string::npos, "d3d9 is refused: " + why);
}
#endif
