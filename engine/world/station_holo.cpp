// How a HoloSuite looks while its show builds up, runs and goes out (the exe, 0x6196D0): the light in its dome, the
// screens that circle the guest, and the guest as a hologram.
#include <algorithm>
#include <cmath>

#include "world/station_parts.h"

namespace startopia {
namespace {

constexpr float kTurn = kPi / 1024;  // of 2048 per turn
constexpr std::array<float, 3> kGreen{0, 1, 168 / 255.0f};
// The light fills a ball that stands on the floor, in slices an eighth of a half turn apart.
constexpr float kBall = 300, kSliceWide = 464, kDiscWide = 500;
constexpr int kSlice = 128, kSlices = 8;

// How high over the floor the ball is cut at an angle, 0 at its foot and 1024 at its top; z points down.
float level(float angle) {
    return std::cos(angle * kTurn) * kBall - kBall;
}

}  // namespace

std::vector<HoloPose> holosuites(const World& world, float fraction, Deck deck) {
    std::vector<HoloPose> out;
    const float back = 1 - fraction;
    for (const Room& room : world.rooms()) {
        const HoloShow& show = room.holo;
        if (room.at.type != "holosuite" || room.at.deck != deck || !room.built()) continue;
        HoloPose pose{room.at.x, room.at.y};
        pose.door = (static_cast<float>(show.door) - static_cast<float>(show.door_moved) * back) / HoloShow::kDoorOpen;
        pose.state = show.glows() ? show.state : HoloShow::kFree;
        pose.left = static_cast<float>(show.timer) + back;
        for (const HoloScreen& screen : show.screens)
            if (screen.life && show.state == HoloShow::kRuns)
                pose.screens.push_back({static_cast<float>(screen.angle) - static_cast<float>(screen.drift) * back,
                                        static_cast<float>(screen.life) + back, screen.high});
        out.push_back(std::move(pose));
    }
    return out;
}

// The exe, 0x60F740: a grid runs over the figure, which shimmers between green and blue.
// assumption: how wide the grid is and that the shimmer goes by the height; the original counts the corners.
void hologram(std::vector<WorldTriangle>& posed, size_t first, float round, const Image& grid) {
    constexpr float kGrid = 1 / 160.0f, kShimmer = 40;
    const float aside = std::sin(std::fmod(round, 128.0f) * 16 * kTurn) / 4,
                up = std::cos(std::fmod(round, 32.0f) * 32 * kTurn) / 2;
    const auto wave = [&](float phase) { return 0.75f + std::sin((phase + round * kShimmer) * kTurn) / 4; };
    for (size_t i = first; i < posed.size(); ++i) {
        posed[i].texture = &grid, posed[i].blend = true;
        for (WorldCorner& c : posed[i].c) {
            const float bright = wave(c.p.z * 4 + 512);
            c.light = {0, wave(c.p.z * 4) * bright, bright};
            c.u = (c.p.x + c.p.y) * kGrid + aside, c.v = c.p.z * kGrid + up;
        }
    }
}

void Effects::holosuite(const Camera& camera, const HoloPose& pose, const Vec3& foot,
                        std::vector<Triangle>& out) const {
    constexpr float kPart = 0.45f, kThick = 10;
    const auto slice = [&](float angle, float narrow, float wide, const Image* picture) {
        const Vec3 at{foot.x, foot.y, foot.z + level(angle)};
        draw_cone(camera, {at, {0, 0, kThick}, narrow, wide, 20, kPart, 0}, kGreen, picture, out);
    };
    const auto wide = [](float angle) { return kSliceWide * std::sin(angle * kTurn); };
    if (pose.state == HoloShow::kStarts) {
        // A disc goes up and down again and leaves the slices behind as rings, then they fill from the floor up.
        const float at = std::fmod(pose.left * 25, 2048.0f);
        slice(at, 1, std::abs(std::sin(at * kTurn)) * kDiscWide, scan_);
        const float bright = std::clamp(std::sin(pose.left * 13 * kTurn), 0.0f, 1.0f);
        const float turned = pose.left * 75 * kTurn;
        const Vec3 aside{512 * std::sin(turned), 512 * std::cos(turned), 0};
        const std::array<float, 3> colour{0, bright, bright * kGreen[2]};
        // Two beams from the top of the ball down to the walls, two from its foot up to them.
        for (const float side : {1.0f, -1.0f}) {
            draw_cone(camera, {foot + Vec3{0, 0, -2 * kBall}, aside * side + Vec3{0, 0, kBall}, 10, 10, 10, kPart, 0},
                      colour, clouds_, out);
            draw_cone(camera, {foot, aside * side + Vec3{0, 0, -kBall}, 10, 10, 10, kPart, 0}, colour, clouds_, out);
        }
        const bool fills = pose.left < 31;
        const float reached = level(fills ? at - 1024 : at);
        for (int i = 1; i <= kSlices; ++i) {
            const auto angle = static_cast<float>(i * kSlice);
            if (!fills && i > 1 && reached >= level(angle - kSlice)) break;
            slice(angle, fills && reached < level(angle) ? 1 : wide(angle), wide(angle), clouds_);
        }
    } else if (pose.state == HoloShow::kRuns) {
        for (int i = 1; i < kSlices; ++i)
            slice(static_cast<float>(i * kSlice), 1, wide(static_cast<float>(i * kSlice)), clouds_);
        const auto seen = view_of(camera);
        for (const HoloPose::Screen& screen : pose.screens) {
            constexpr float kHalf = 64, kLow = 0.0048f, kHigh = 3.014f;
            const float bright = std::max(0.0f, std::sin(screen.left * kPi / HoloShow::kScreenRounds));
            const float angle = screen.angle * kTurn;
            const Vec3 along{kHalf * std::sin(angle), -kHalf * std::cos(angle), 0};
            const Vec3 at =
                foot + Vec3{kBall * std::cos(angle), kBall * std::sin(angle), screen.high ? -192.0f : -64.0f};
            ViewCorner c[4];
            for (int i = 0; i < 4; ++i) {
                const bool right = i == 1 || i == 2, top = i > 1;
                c[i] = {seen(at + along * (right ? 1.0f : -1.0f) + Vec3{0, 0, top ? -kHalf : kHalf}),
                        right ? kHigh : kLow,
                        top ? kHigh : kLow,
                        {0, bright, bright * 0.65f}};
            }
            // Seen from both sides.
            for (const auto& [a, b, d] : {std::array{0, 1, 2}, {0, 2, 3}, {0, 2, 1}, {0, 3, 2}})
                clip_and_project({c[a], c[b], c[d]}, screen_, out, true);
        }
    } else if (pose.state == HoloShow::kEnds) {
        // The slices go out from the top down. Beyond the top the original draws them once more, which makes them
        // brighter at first.
        const float until = pose.left * 102;
        for (int angle = kSlice; angle <= 2048 && static_cast<float>(angle - kSlice) < until; angle += kSlice)
            slice(static_cast<float>(angle), 1, std::abs(wide(static_cast<float>(angle))), clouds_);
    }
}

}  // namespace startopia
