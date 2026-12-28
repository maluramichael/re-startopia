// The Viewing Gallery: a room against the hull whose two shutters slide open onto space while it works; visitors
// stand before the window and look. Rules and numbers are those of the original (0x45AA40 the room, 0x45ADA0 a
// visit).
#include <algorithm>

#include "world/world.h"

namespace startopia {
namespace {

// The six places from the middle of the room, in cells, with the window towards -y (0x45A910).
constexpr float kPlaces[kGalleryPlaces][2] = {{-2, 0},   {2, 0},           {-3, 1.5f},
                                              {3, 1.5f}, {-1.875f, 1.45f}, {1.875f, 1.45f}};
constexpr int kLooks = 20, kRoundsPerLook = 8;

}  // namespace

std::array<float, 2> gallery_place(const Room& room, int place) {
    std::array<float, 2> at{kPlaces[place % kGalleryPlaces][0], kPlaces[place % kGalleryPlaces][1]};
    for (int q = 0; q < (room.at.quarter_turns & 3); ++q) at = {-at[1], at[0]};
    return {room.at.x + room.size.along / 2.0f + at[0], room.at.y + room.size.across / 2.0f + at[1]};
}

void World::slide_shutters() {
    const int most = tuned("GALLERY_DOOR_MAX", 880), rate = tuned("GALLERY_DOOR_RATE", 1);
    for (Room& room : rooms_)
        if (room.at.type == "viewing_gallery")
            room.shutter = std::clamp(room.shutter + (room.working() ? 4 : -32) * rate, 0, most);
}

bool World::shutters_moving(Deck deck) const {
    const int most = tuned("GALLERY_DOOR_MAX", 880);
    return std::any_of(rooms_.begin(), rooms_.end(), [&](const Room& room) {
        return room.at.type == "viewing_gallery" && room.at.deck == deck &&
               (room.working() ? room.shutter < most : room.shutter > 0);
    });
}

bool World::watching(const Peep& p) const {
    return p.busy >= walk_in(p) && 2 * rooms_[static_cast<size_t>(p.target)].shutter >= tuned("GALLERY_DOOR_MAX", 880);
}

// A free place, looked for from a random one on (0x45AD20), and how long it looks: twenty steps less the up to six it
// starts with.
void World::take_place(Peep& p) {
    const int first = dice_.next() % kGalleryPlaces;
    for (int i = 0; i < kGalleryPlaces; ++i) {
        p.place = (first + i) % kGalleryPlaces;
        if (std::none_of(peeps_.begin(), peeps_.end(), [&](const Peep& o) {
                return o.number != p.number && o.job == Peep::Job::kUse && o.target == p.target && o.place == p.place;
            }))
            break;
    }
    p.stride = (kLooks - dice_.next() % 7) * kRoundsPerLook;
}

// To its place, looking, and back out. busy: rounds since it came in, below 0 on the way out.
void World::gaze(Peep& p) {
    const Room& room = rooms_[static_cast<size_t>(p.target)];
    if (p.busy < 0) {
        if (++p.busy == 0) p.job = Peep::Job::kIdle, p.place = -1;
        return;
    }
    const int way = walk_in(p);
    if (++p.busy < way + p.stride) return;
    if (!p.resident) pay(p, room, visit_price(room));
    p.busy = -std::max(1, way);
    p.stride = 0;
}

}  // namespace startopia
