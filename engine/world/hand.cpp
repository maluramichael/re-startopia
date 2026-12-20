#include "world/hand.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "core/bytes.h"
#include "formats/dds.h"
#include "formats/tga.h"
#include "world/projection.h"

namespace startopia {
namespace {

constexpr int kFontCell = 12;
// A crate is this high; a click on its upper half still means it.
constexpr float kCrateMiddle = 58;

constexpr const char* kLabels[] = {"Unpack", "Rotate", "Cancel", "Bunk", "Door", "Accept", "Hire"};
constexpr Hand::Button kButtons[] = {Hand::kUnpack, Hand::kRotate, Hand::kCancel, Hand::kBunk,
                                     Hand::kDoor,   Hand::kAccept, Hand::kHire};

// The one with that number, nullptr once it has left.
const Peep* numbered(const World& world, int number) {
    for (const Peep& p : world.peeps())
        if (p.number == number) return &p;
    return nullptr;
}

int cell_of(float v) {
    return static_cast<int>(std::floor(v / kCellSize));
}

}  // namespace

std::optional<Vec3> pick(const Camera& camera, int x, int y, float height) {
    const Vec3 right = camera.right(), down = camera.down(), forward = camera.forward(), eye = camera.position;
    // The reverse of the projection, which puts the middle of the picture half a pixel on (world/projection.cpp).
    const float sx = (x - kSceneWidth / 2.0f) / Camera::kFocal, sy = (y - kSceneHeight / 2.0f) / Camera::kFocal;
    const Vec3 ray{forward.x + right.x * sx + down.x * sy, forward.y + right.y * sx + down.y * sy,
                   forward.z + right.z * sx + down.z * sy};
    // A level of the deck is a cylinder around the station's axis, and the eye is inside it.
    const float centre = eye.z + kRingRadius, radius = kRingRadius - height;
    const float a = ray.x * ray.x + ray.z * ray.z, b = 2 * ray.z * centre, c = centre * centre - radius * radius;
    if (c >= 0 || a <= 0) return std::nullopt;
    const float t = (-b + std::sqrt(b * b - 4 * a * c)) / (2 * a);
    const float angle = std::atan2(t * ray.x, centre + t * ray.z);
    return Vec3{eye.x + angle * kRingRadius, eye.y + t * ray.y, -height};
}

Hand::Hand(const std::string& game_dir) {
    const std::string data = game_dir + "/data/", icons = data + "Interface/Pattern Buffer Icons/";
    font_ = Font(decode_tga(read_file(data + "JohnTestFont1.tga")), kFontCell);
    plan_icon_ = decode_dds(read_file(icons + "32cargo_hardplan.tga.ddt"));
    crate_icon_ = decode_dds(read_file(icons + "32cargo_scuzzer.tga.ddt"));
}

Rect Hand::slot(int index) {
    return {11 + index * 62, 430, 60, 46};
}

Rect Hand::button(Button which) {
    // A chosen peep and a chosen crate exclude each other: their buttons share the row.
    if (which == kHire) return {11, 408, 146, 18};
    return {11 + static_cast<int>(which) * 74, 408, 72, 18};
}

bool Hand::plan_selected(const World& world) const {
    return selected_ >= 0 && selected_ < static_cast<int>(world.buffer.size()) &&
           world.buffer[static_cast<size_t>(selected_)].type == "hard_plan_crate" &&
           room_known(world.buffer[static_cast<size_t>(selected_)].content);
}

bool Hand::droid_selected(const World& world) const {
    return selected_ >= 0 && selected_ < static_cast<int>(world.buffer.size()) &&
           world.buffer[static_cast<size_t>(selected_)].type == "scutter_crate";
}

bool Hand::drawing_plan(const World& world) const {
    return unpacking_ && plan_selected(world) && room_scalable(world.buffer[static_cast<size_t>(selected_)].content);
}

bool Hand::shown(const World& world, Button which) const {
    if (which == kUnpack) return !unpacking_ && !draft_ && (plan_selected(world) || droid_selected(world));
    if (which == kRotate) return draft_ || (unpacking_ && !drawing_plan(world) && !droid_selected(world));
    if (which == kCancel) return draft_ || selected_ >= 0 || numbered(world, peep_);
    if (which == kHire) return numbered(world, peep_) != nullptr;
    return draft_.has_value();
}

void Hand::cancel() {
    selected_ = -1;
    peep_ = -1;
    unpacking_ = false;
    turns_ = 0;
    corner_.reset();
    draft_.reset();
    before_.clear();
    editing_ = -1;
    tool_ = "bunk";
}

std::vector<RoomPlacement> Hand::rooms(const World& world) const {
    std::vector<RoomPlacement> out;
    for (size_t i = 0; i < world.rooms().size(); ++i)
        if (static_cast<int>(i) != editing_) out.push_back(world.rooms()[i].at);
    if (draft_) out.push_back(*draft_);
    return out;
}

// What would be set down at the pointer. A door turns to a wall its cell lies on, the chosen one if it can.
std::optional<Fitting> Hand::piece(const Camera& camera) const {
    if (!draft_) return std::nullopt;
    const std::optional<Vec3> at = pick(camera, x_, y_, kBlueprintHeight);
    if (!at) return std::nullopt;
    Fitting piece{tool_, cell_of(at->x), cell_of(at->y), turns_};
    for (int i = 0; piece.type == "door" && i < 4 && !can_fit(*draft_, piece); ++i)
        piece.quarter_turns = (piece.quarter_turns + 1) % 4;
    return piece;
}

bool Hand::furnish(const Camera& camera) {
    const std::optional<Fitting> next = piece(camera);
    if (!next || !draft_) return false;
    std::vector<Fitting>& fittings = draft_->fittings;
    const std::array<int, 2> at{next->x, next->y};
    for (auto it = fittings.begin(); it != fittings.end(); ++it) {
        const auto cells = fitting_cells(*it);
        if (std::find(cells.begin(), cells.end(), at) == cells.end()) continue;
        fittings.erase(it);
        return true;
    }
    if (!can_fit(*draft_, *next)) return false;
    fittings.push_back(*next);
    return true;
}

void Hand::unpack(const World& world) {
    if (plan_selected(world) || droid_selected(world)) unpacking_ = true;
}

// Where the blueprint lies: its sheet has the middle under the pointer.
std::optional<RoomPlacement> Hand::target(const Camera& camera, const World& world) const {
    if (!unpacking_ || !plan_selected(world)) return std::nullopt;
    const std::optional<Vec3> at = pick(camera, x_, y_, kBlueprintHeight);
    if (!at) return std::nullopt;
    RoomPlacement room{world.buffer[static_cast<size_t>(selected_)].content, 0, 0, Deck::kSub, turns_};
    if (drawing_plan(world)) {
        // From the first corner to the pointer; before that, the one cell under it.
        const std::array<int, 2> here{cell_of(at->x), cell_of(at->y)}, from = corner_.value_or(here);
        room.x = std::min(from[0], here[0]), room.y = std::min(from[1], here[1]);
        room.along = std::abs(here[0] - from[0]) + 1, room.across = std::abs(here[1] - from[1]) + 1;
        room.quarter_turns = 0;
        return room;
    }
    const Footprint f = room_footprint(room);
    room.x = cell_of(at->x - (f.along - 1) * kCellSize / 2);
    room.y = cell_of(at->y - (f.across - 1) * kCellSize / 2);
    return room;
}

std::optional<Ghost> Hand::ghost(const Camera& camera, const World& world) const {
    if (draft_) {
        const std::optional<Fitting> next = piece(camera);
        if (!next) return std::nullopt;
        const auto cells = fitting_cells(*next);
        const auto [x0, x1] = std::minmax(cells.front()[0], cells.back()[0]);
        const auto [y0, y1] = std::minmax(cells.front()[1], cells.back()[1]);
        return Ghost{x0, y0, x1 - x0 + 1, y1 - y0 + 1, can_fit(*draft_, *next)};
    }
    if (unpacking_ && droid_selected(world)) {
        const std::optional<Vec3> at = pick(camera, x_, y_);
        if (!at) return std::nullopt;
        const int x = cell_of(at->x), y = cell_of(at->y);
        return Ghost{x, y, 1, 1, world.free_cell(Deck::kSub, x, y)};
    }
    const std::optional<RoomPlacement> room = target(camera, world);
    if (!room) return std::nullopt;
    const Footprint f = room_footprint(*room);
    const bool first = drawing_plan(world) && !corner_;
    return Ghost{room->x, room->y, f.along, f.across,
                 first ? world.free_cell(room->deck, room->x, room->y) : world.can_place(*room)};
}

bool Hand::press(const Camera& camera, World& world, bool crates) {
    for (const Button which : kButtons) {
        if (!shown(world, which) || !button(which).contains(x_, y_)) continue;
        if (which == kUnpack) {
            unpack(world);
        } else if (which == kHire) {
            const Peep* p = numbered(world, peep_);
            if (p->resident)
                world.fire(peep_);
            else
                world.hire(peep_);
        } else if (which == kRotate) {
            rotate();
        } else if (which == kBunk || which == kDoor) {
            tool_ = which == kBunk ? "bunk" : "door";
        } else if (which == kAccept && draft_) {
            const bool built = editing_ < 0 ? world.build(static_cast<size_t>(selected_), *draft_)
                                            : world.refit(static_cast<size_t>(editing_), draft_->fittings);
            if (built) cancel();
            return built;
        } else {
            const bool planned = draft_.has_value();
            cancel();
            return planned;
        }
        return false;
    }
    if (draft_) return furnish(camera);
    for (int i = 0; i < kBufferSlots && !world.buffer.empty(); ++i) {
        if (!slot(i).contains(x_, y_)) continue;
        // A second click on a plan or scuzzer crate unpacks it.
        if (i == selected_ && (plan_selected(world) || droid_selected(world))) {
            unpacking_ = true;
        } else {
            cancel();
            if (i < static_cast<int>(world.buffer.size())) selected_ = i;
        }
        return false;
    }

    if (unpacking_ && droid_selected(world)) {
        const std::optional<Vec3> at = pick(camera, x_, y_);
        if (!at || !world.unpack(static_cast<size_t>(selected_), cell_of(at->x), cell_of(at->y), Deck::kSub, 0))
            return false;
        cancel();
        return true;
    }
    if (drawing_plan(world)) {
        const std::optional<RoomPlacement> room = target(camera, world);
        if (!room) return false;
        if (!corner_) {
            corner_ = {room->x, room->y};
            return false;
        }
        if (!world.can_place(*room)) return false;  // the other corner is still to be found
        unpacking_ = false;
        corner_.reset();
        draft_ = room;
        return true;
    }
    if (unpacking_) {
        const std::optional<RoomPlacement> room = target(camera, world);
        if (!room || !world.unpack(static_cast<size_t>(selected_), room->x, room->y, room->deck, room->quarter_turns))
            return false;  // the blueprint stays, red
        cancel();
        return true;
    }
    if (selected_ >= 0) {
        const std::optional<Vec3> at = pick(camera, x_, y_);
        if (!at || !world.put_down(static_cast<size_t>(selected_), Deck::kSub, cell_of(at->x), cell_of(at->y)))
            return false;
        cancel();
        return true;
    }
    // A click on a peep, at its chest or its feet, chooses it.
    peep_ = -1;
    for (const float height : {100.0f, 40.0f, 0.0f}) {
        const std::optional<Vec3> at = pick(camera, x_, y_, height);
        if (!at) continue;
        for (const Peep& p : world.peeps()) {
            if (p.deck != Deck::kSub || asleep(world, p) || p.x != cell_of(at->x) || p.y != cell_of(at->y)) continue;
            peep_ = p.number;
            return false;
        }
    }
    for (const float height : {kCrateMiddle, 0.0f}) {
        const std::optional<Vec3> at = pick(camera, x_, y_, height);
        if (!at) continue;
        for (size_t i = 0; crates && i < world.portables.size(); ++i) {
            const PortablePlacement& p = world.portables[i];
            if (p.deck == Deck::kSub && p.x == cell_of(at->x) && p.y == cell_of(at->y)) return world.beam_in(i);
        }
    }
    const std::optional<Vec3> at = pick(camera, x_, y_);
    const Room* room = at ? world.room_at(Deck::kSub, cell_of(at->x), cell_of(at->y)) : nullptr;
    if (room && room_scalable(room->at.type)) {
        cancel();
        editing_ = static_cast<int>(room - world.rooms().data());
        draft_ = room->at;
        before_ = room->at.fittings;
    }
    return false;
}

const Image& Hand::picture(const std::string& key, const Rect& size, const std::string& label, const Image* icon,
                           bool marked) {
    Image& image = pictures_[key];
    if (!image.px.empty()) return image;
    image = Image(size.w, size.h);
    for (int y = 0; y < size.h; ++y)
        for (int x = 0; x < size.w; ++x) {
            const bool edge = x == 0 || y == 0 || x == size.w - 1 || y == size.h - 1;
            image.at(x, y) = !edge ? 0xFF182028u : marked ? 0xFFF0C040u : 0xFF607080u;
        }
    if (icon) draw_sprite(image, *icon, {0, 0, icon->w, icon->h}, (size.w - icon->w) / 2, 1);
    // Below the icon; without one in the middle.
    font_.draw(image, label, (size.w - font_.width(label)) / 2,
               icon ? size.h - kFontCell - 1 : (size.h - kFontCell) / 2, 0xFFFFFF);
    return image;
}

void Hand::draw(const World& world, std::vector<Triangle>& out) {
    // Flat and in front of everything.
    const auto add = [&](const Rect& r, const Image& image) {
        RasterVertex c[4];
        for (int i = 0; i < 4; ++i) {
            const int cx = i == 1 || i == 2, cy = i >= 2;
            c[i] = {static_cast<float>(r.x + cx * r.w),
                    static_cast<float>(r.y + cy * r.h),
                    1 / kNear,
                    1 / kNear,
                    static_cast<float>(cx),
                    static_cast<float>(cy),
                    {1, 1, 1}};
        }
        out.push_back({{c[0], c[1], c[2]}, &image});
        out.push_back({{c[0], c[2], c[3]}, &image});
    };
    for (int i = 0; i < kBufferSlots && !world.buffer.empty(); ++i) {
        const bool filled = i < static_cast<int>(world.buffer.size()), marked = i == selected_;
        std::string label;
        const Image* icon = nullptr;
        if (filled) {
            const PortablePlacement& crate = world.buffer[static_cast<size_t>(i)];
            const bool plan = crate.type == "hard_plan_crate";
            label = plan ? crate.content : "scuzzer";
            icon = plan ? &plan_icon_ : &crate_icon_;
        }
        add(slot(i), picture((marked ? "*" : " ") + label, slot(i), label, icon, marked));
    }
    const Peep* chosen = numbered(world, peep_);
    if (chosen) {
        const std::string who =
            std::string(chosen->race == "grey" ? "grey" : "salt hog") + (chosen->resident ? ", resident" : ", visitor");
        const Rect at{11, 388, 146, 18};
        add(at, picture("who " + who, at, who, nullptr, false));
    }
    for (const Button which : kButtons) {
        if (!shown(world, which)) continue;
        const bool marked =
            draft_ && (which == kBunk || which == kDoor) && std::string(tool_) == (which == kBunk ? "bunk" : "door");
        std::string label = kLabels[which];
        if (which == kHire) label = chosen->resident ? "Fire" : "Hire " + std::to_string(world.hire_price()) + " E";
        add(button(which), picture((marked ? "*" : " ") + label, button(which), label, nullptr, marked));
    }
    // What Accept takes from the store.
    if (draft_) {
        const std::string cost = std::to_string(world.price(draft_->fittings, before_)) + " E";
        const Rect at = button(static_cast<Button>(kAccept + 1));
        add(at, picture("cost " + cost, at, cost, nullptr, false));
    }
}

}  // namespace startopia
