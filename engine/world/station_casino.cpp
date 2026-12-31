// How the Roulesse wheel of a casino looks (the exe, 0x61E020): its sixteen pockets, the ball, and the lamps on the
// desks of those who have staked.
#include <algorithm>
#include <cmath>

#include "world/station_parts.h"

namespace startopia {
namespace {

constexpr float kUnit = kPi / 1024;  // of 2048 per turn
// How far behind the room's middle that of the wheel and that of the desks lie.
constexpr float kWheelBehind = 122, kDesksBehind = 127;
constexpr int kPocketWide = 2048 / Casino::kPockets;

// On a circle around the middle of the room's model, which has its front towards +y and z pointing down.
Vec3 on_circle(float angle, float distance, float height, float behind) {
    return {std::sin(angle * kUnit) * distance, -std::cos(angle * kUnit) * distance - behind, -height};
}

// A picture that leans: its upper edge on one circle, its lower one on another, from one angle to the next.
struct Panel {
    float from, to;
    float far, high;  // of the upper edge
    float close, low;
    float behind;
};

void draw_panel(const Panel& p, const Transform& room, const Image& picture, float bright,
                std::vector<WorldTriangle>& out) {
    const std::array<float, 3> light{bright, bright, bright};
    const auto corner = [&](float angle, float distance, float height, float u, float v) {
        return WorldCorner{room.apply(on_circle(angle, distance, height, p.behind)), u, v, light};
    };
    const WorldCorner c[4] = {corner(p.from, p.far, p.high, 0, 0), corner(p.to, p.far, p.high, 1, 0),
                              corner(p.to, p.close, p.low, 1, 1), corner(p.from, p.close, p.low, 0, 1)};
    // Its front is on the side its upper edge leans away from.
    if (p.far > p.close) {
        out.push_back({{c[0], c[2], c[1]}, &picture, picture.translucent});
        out.push_back({{c[0], c[3], c[2]}, &picture, picture.translucent});
    } else {
        out.push_back({{c[0], c[1], c[2]}, &picture, picture.translucent});
        out.push_back({{c[0], c[2], c[3]}, &picture, picture.translucent});
    }
}

// Which pockets of a worn wheel are dark now, a bit each: the more it is worn, the more of them flicker.
uint32_t dark_pockets(const Room& room) {
    const float worn = static_cast<float>(room.wear) / kWearMost;
    // The rounds that are dark, from the exe's table.
    constexpr int kDark[] = {1, 5, 16, 17, 20};
    if (worn <= 0.2f || std::find(std::begin(kDark), std::end(kDark), room.casino.countdown & 0x15) == std::end(kDark))
        return 0;
    uint32_t out = 0;
    for (int k = static_cast<int>(11 - 10 * worn); k < Casino::kPockets; k += static_cast<int>(12 - 10 * worn))
        out |= 1u << k;
    return out;
}

}  // namespace

std::vector<CasinoPose> casinos(const World& world, float fraction, Deck deck) {
    std::vector<CasinoPose> out;
    for (size_t i = 0; i < world.rooms().size(); ++i) {
        const Room& room = world.rooms()[i];
        const Casino& c = room.casino;
        if (room.at.type != "casino" || room.at.deck != deck || !room.built()) continue;
        CasinoPose pose;
        pose.x = room.at.x, pose.y = room.at.y;
        const int moved = ((c.angle - c.before + Casino::kTurn / 2) & (Casino::kTurn - 1)) - Casino::kTurn / 2;
        pose.angle = static_cast<float>(c.before) + static_cast<float>(moved) * fraction;
        pose.drift = static_cast<float>(c.drift_before) + static_cast<float>(c.drift - c.drift_before) * fraction;
        pose.works = room.working();
        pose.dark = dark_pockets(room);
        for (int k = 0; k < Casino::kPockets; ++k) pose.pockets[static_cast<size_t>(k)] = c.colour_of(k);
        for (const Peep& p : world.peeps())
            if (p.job == Peep::Job::kUse && p.target == static_cast<int>(i) && p.place >= 0)
                pose.stakes[static_cast<size_t>(p.place)] = p.charge;
        out.push_back(pose);
    }
    return out;
}

void draw_casino(const CasinoPose& pose, const Mesh& ball, const std::vector<const Image*>& ball_pictures,
                 const CasinoPictures& pictures, const Transform& room, const std::vector<Lamp>& lamps,
                 std::vector<WorldTriangle>& out) {
    Transform at = room;
    at.offset = room.apply(on_circle(pose.angle, 822 + pose.drift, std::min(420 + pose.drift, 520.0f), kWheelBehind));
    emit(ball, ball_pictures, at, nullptr, lamps, out);
    if (!pose.works) return;
    for (int k = 0; k < Casino::kPockets; ++k) {
        const float from = static_cast<float>(0xBFF + k * kPocketWide) - pose.angle / 2;
        const auto colour = static_cast<size_t>(pose.pockets[static_cast<size_t>(k)]);
        const Panel pocket{from, from + kPocketWide, 992, 520, 864, 370, kWheelBehind};
        draw_panel(pocket, room, *pictures.pocket[colour], pose.dark >> k & 1 ? 8 / 255.0f : 1.0f, out);
    }
    for (int place = 0; place < Casino::kPlaces; ++place) {
        const auto stake = static_cast<size_t>(pose.stakes[static_cast<size_t>(place)]);
        if (stake != Casino::kRed && stake != Casino::kGreen) continue;
        Panel lamp;
        if (place < Casino::kInnerPlaces) {
            const auto to = static_cast<float>(0x848 - place * 0x200);
            lamp = {to - 0x90, to, 277, 244, 296, 156, kDesksBehind};
        } else {
            const auto to = static_cast<float>(-0x61 - (place - Casino::kInnerPlaces) * 0x100);
            lamp = {to - 0x40, to, 645, 236, 632, 150, kDesksBehind};
        }
        draw_panel(lamp, room, *pictures.lamp[stake], 1, out);
    }
}

}  // namespace startopia
