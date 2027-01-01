// What a held blueprint costs, how it is reshaped and where its ghost stands.
#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "world/hand_parts.h"
#include "world/projection.h"

namespace startopia {

// As in the original (0x407D20) the crate stays where it is until its room stands; without one it is only closed again.
bool Hand::unpack_opened(World& world) {
    const size_t index = static_cast<size_t>(opened(world));
    const std::string type = world.portables[index].type;
    peep_ = -1;
    turns_ = 0;
    if (type == "scutter_crate" || type == "technology_crate" ||
        (type == "furniture_plan_crate" && !room_known(world.portables[index].content))) {
        const bool done = world.unpack_standing(index, 0, 0, deck_, 0);
        opened_.reset();
        return done;
    }
    standing_ = true;
    if (plan_selected(world))
        unpacking_ = true;
    else
        opened_.reset(), standing_ = false;  // nothing in it that could be unpacked
    return false;
}

int Hand::piece_price(const World& world, const std::string& type) const {
    if (!draft_) return 0;
    RoomPlacement room;
    room.type = draft_->type, room.fittings = {{type, 0, 0, 0}};
    return world.price(room);
}

bool Hand::furnish(const Camera& camera, World& world) {
    const std::optional<Fitting> next = piece(camera);
    if (!next || !draft_) return false;
    std::vector<Fitting>& fittings = draft_->fittings;
    const std::array<int, 2> at = fitting_pointer(*next);
    for (auto it = fittings.begin(); it != fittings.end(); ++it) {
        const auto cells = fitting_cells(*it);
        if (std::find(cells.begin(), cells.end(), at) == cells.end()) continue;
        world.tag_price(-world.price({draft_->type}, {*it}), it->x + 0.5f, it->y + 0.5f);
        fittings.erase(it);
        return true;
    }
    if (!can_fit(*draft_, *next)) return false;
    fittings.push_back(*next);
    world.tag_price(-piece_price(world, next->type), next->x + 0.5f, next->y + 0.5f);
    return true;
}

std::optional<RoomPlacement> Hand::reshaped(const Camera& camera) const {
    if (!grab_ || !draft_) return std::nullopt;
    const std::optional<Vec3> at = pick(camera, x_, y_, kBlueprintHeight);
    if (!at) return std::nullopt;
    const int x = column_of(at->x), y = cell_of(at->y);
    RoomPlacement room = *draft_;
    if (!grab_->sides) {
        room.x = cell_on_ring(room.x + way_along(grab_->x, x)), room.y += y - grab_->y;
        return room;
    }
    // A side follows the pointer, the one opposite stays; drawn past it, they change places.
    const auto follow = [](int& from, int& length, int pointer, bool low, bool high) {
        if (!low && !high) return;
        const int stays = low ? from + length - 1 : from;
        from = std::min(pointer, stays), length = std::abs(pointer - stays) + 1;
    };
    follow(room.x, room.along, room.x + way_along(room.x, x), grab_->sides & 1, grab_->sides & 4);
    follow(room.y, room.across, y, grab_->sides & 2, grab_->sides & 8);
    return room;
}

// The arrows of a plan of free size (the exe, 0x522110 and 0x5206C0): at the sides that follow the pointer while it
// is drawn or pulled, at all four while it is carried whole.
int Hand::plan_arrows(const Camera& camera, const World& world) const {
    const bool drawing = !draft_ && unpacking_ && corner_ && drawing_plan(world);
    if (!drawing && !(draft_ && grab_ && room_scalable(draft_->type))) return 0;
    if (!drawing && !grab_->sides) return 15;
    const std::optional<Vec3> at = pick(camera, x_, y_, kBlueprintHeight);
    if (!at) return 0;
    // One axis: the end that stays, where the pointer is, and the bits of the two sides.
    const auto side = [](int stays, int pointer, int low, int high, int grabbed) {
        return pointer < stays ? low : pointer > stays ? high : grabbed;
    };
    const int stays = drawing ? (*corner_)[0] : draft_->x;
    const int x = stays + way_along(stays, column_of(at->x)), y = cell_of(at->y);
    if (drawing) return side((*corner_)[1], y, 1, 4, 0) | side((*corner_)[0], x, 8, 2, 0);
    const int sides = grab_->sides;
    int out = 0;
    if (sides & 5) out |= side(sides & 1 ? draft_->x + draft_->along - 1 : draft_->x, x, 8, 2, sides & 1 ? 8 : 2);
    if (sides & 10) out |= side(sides & 2 ? draft_->y + draft_->across - 1 : draft_->y, y, 1, 4, sides & 2 ? 1 : 4);
    return out;
}

// The first click takes the drawn plan up, the second sets it down.
bool Hand::adjust(const Camera& camera, const World& world) {
    if (!draft_) return false;
    if (grab_) {
        const std::optional<RoomPlacement> room = reshaped(camera);
        if (!room || !world.can_place(*room)) return false;  // it stays with the pointer, red
        draft_ = room;
        grab_.reset();
        return true;
    }
    const std::optional<Vec3> at = pick(camera, x_, y_, kBlueprintHeight);
    if (!at) return false;
    const int x = draft_->x + way_along(draft_->x, column_of(at->x)), y = cell_of(at->y);
    // As in the original, a click beyond a side takes that side too.
    const int right = draft_->x + draft_->along - 1, far = draft_->y + draft_->across - 1;
    grab_ = Grab{x, y, (x >= right ? 4 : x <= draft_->x ? 1 : 0) | (y >= far ? 8 : y <= draft_->y ? 2 : 0)};
    return true;
}

// Where the blueprint lies: its sheet has the middle under the pointer.
std::optional<RoomPlacement> Hand::target(const Camera& camera, const World& world) const {
    const std::string type = plan_type(world);
    if (!unpacking_ || type.empty()) return std::nullopt;
    const std::optional<Vec3> at = pick(camera, x_, y_, kBlueprintHeight);
    if (!at) return std::nullopt;
    RoomPlacement room{type, 0, 0, deck_, turns_};
    if (drawing_plan(world)) {
        // From the first corner to the pointer; before that, the one cell under it.
        std::array<int, 2> here{column_of(at->x), cell_of(at->y)};
        const std::array<int, 2> from = corner_.value_or(here);
        here[0] = from[0] + way_along(from[0], here[0]);
        room.x = std::min(from[0], here[0]), room.y = std::min(from[1], here[1]);
        room.along = std::abs(here[0] - from[0]) + 1, room.across = std::abs(here[1] - from[1]) + 1;
        room.quarter_turns = 0;
        return room;
    }
    // One that has to stand at a wall turns its back to the nearer one, and is drawn to it from two cells away.
    const bool wall = room_at_wall(type);
    if (wall) room.quarter_turns = at->y < kSegmentCellsAcross * kCellSize / 2 ? 0 : 2;
    const Footprint f = room_footprint(room);
    room.x = column_of(at->x - (f.along - 1) * kCellSize / 2);
    room.y = cell_of(at->y - (f.across - 1) * kCellSize / 2);
    const int against = room.quarter_turns ? kSegmentCellsAcross - f.across : 0;
    if (wall && std::abs(room.y - against) <= 2) room.y = against;
    return room;
}

namespace {

Ghost piece_ghost(const Fitting& piece, RoomPlacement room, bool fits) {
    const auto cells = fitting_cells(piece);
    int x0 = cells.front()[0], x1 = x0, y0 = cells.front()[1], y1 = y0;
    for (const auto& cell : cells) {
        x0 = std::min(x0, cell[0]), x1 = std::max(x1, cell[0]);
        y0 = std::min(y0, cell[1]), y1 = std::max(y1, cell[1]);
    }
    room.fittings = {piece};
    return Ghost{x0, y0, x1 - x0 + 1, y1 - y0 + 1, fits, Ghost::kPiece, room};
}

Ghost plan_ghost(const World& world, const RoomPlacement& plan, const Footprint& f, bool fits) {
    Ghost out{plan.x, plan.y, f.along, f.across, fits, Ghost::kPlan, plan};
    if (!fits) out.blocked = world.blocked_cells(plan);
    return out;
}

}  // namespace

std::optional<Ghost> Hand::ghost(const Camera& camera, const World& world) const {
    // The drawn plan stays a blueprint until it is confirmed: empty it would not show at all.
    if (draft_ && tool_.empty()) {
        const RoomPlacement plan = reshaped(camera).value_or(*draft_);
        const Footprint f = room_footprint(plan);
        Ghost out = plan_ghost(world, plan, f, world.can_place(plan));
        out.arrows = plan_arrows(camera, world);
        return out;
    }
    if (draft_) {
        const std::optional<Fitting> next = piece(camera);
        if (!next) return std::nullopt;
        return piece_ghost(*next, *draft_, can_fit(*draft_, *next));
    }
    if (const std::optional<Fitting> held = beamed_piece(camera, world)) {
        const std::array<int, 2> at = fitting_pointer(*held);
        const Room* const room = world.room_at(deck_, at[0], at[1]);
        const bool fits = room && room->built() && room_scalable(room->at.type) && can_fit(room->at, *held);
        // Drawn as in a room it belongs in, wherever it is held.
        RoomPlacement own;
        own.type = fits ? room->at.type : "sick_bay";
        return piece_ghost(*held, own, fits || (room && room->built() && room->at.type == "recycler"));
    }
    if (const std::optional<RoomPlacement> stood = free_piece(camera, world)) {
        const Footprint f = room_footprint(*stood);
        return Ghost{stood->x, stood->y, f.along, f.across, world.can_stand(*stood), Ghost::kPlan, stood};
    }
    if (unpacking_ && crate_selected(world, "scutter_crate")) {
        const std::optional<Vec3> at = pick(camera, x_, y_);
        if (!at) return std::nullopt;
        const int x = column_of(at->x), y = cell_of(at->y);
        return Ghost{x, y, 1, 1, world.free_cell(deck_, x, y)};
    }
    const std::optional<RoomPlacement> room = target(camera, world);
    if (!room) return std::nullopt;
    const Footprint f = room_footprint(*room);
    const bool first = drawing_plan(world) && !corner_;
    Ghost out =
        plan_ghost(world, *room, f, first ? world.free_cell(room->deck, room->x, room->y) : world.can_place(*room));
    out.arrows = plan_arrows(camera, world);
    return out;
}

std::vector<Ghost> Hand::ghosts(const Camera& camera, const World& world) const {
    std::vector<Ghost> out;
    // A standing room that is opened again has its floor and needs no sheet.
    if (draft_ && !tool_.empty() && editing_ < 0)
        out.push_back({draft_->x, draft_->y, draft_->along, draft_->across, true, Ghost::kConfirmed, draft_});
    if (const std::optional<Ghost> held = ghost(camera, world)) out.push_back(*held);
    return out;
}

}  // namespace startopia
