#include "world/room_way.h"

#include <algorithm>
#include <cmath>

#include "world/world.h"

namespace startopia {

static float leg_length(const Spot& a, const Spot& b) {
    return std::hypot(b[0] - a[0], b[1] - a[1]);
}

Spot on_deck(const Room& room, Spot at) {
    for (int q = 0; q < (room.at.quarter_turns & 3); ++q) at = {-at[1], at[0]};
    return {room.at.x + room.size.along / 2.0f + at[0], room.at.y + room.size.across / 2.0f + at[1]};
}

Spot in_room(const Room& room, const Spot& at) {
    Spot out{at[0] - room.at.x - room.size.along / 2.0f, at[1] - room.at.y - room.size.across / 2.0f};
    for (int q = 0; q < (room.at.quarter_turns & 3); ++q) out = {out[1], -out[0]};
    return out;
}

float way_length(const std::vector<Spot>& way) {
    float out = 0;
    for (size_t i = 1; i < way.size(); ++i) out += leg_length(way[i - 1], way[i]);
    return out;
}

Spot way_point(const std::vector<Spot>& way, float done) {
    float left = std::clamp(done, 0.0f, 1.0f) * way_length(way);
    for (size_t i = 1; i < way.size(); ++i) {
        const float leg = leg_length(way[i - 1], way[i]);
        if (left < leg) {
            const float part = left / leg;
            return {way[i - 1][0] + (way[i][0] - way[i - 1][0]) * part,
                    way[i - 1][1] + (way[i][1] - way[i - 1][1]) * part};
        }
        left -= leg;
    }
    return way.back();
}

}  // namespace startopia
