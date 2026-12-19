#include "world/hand.h"

#include <cmath>

#include "core/bytes.h"
#include "formats/dds.h"
#include "formats/tga.h"
#include "world/projection.h"

namespace startopia {
namespace {

constexpr int kFontCell = 12;
// A crate is this high; a click on its upper half still means it.
constexpr float kCrateMiddle = 58;

const char* button_label(Hand::Button which) {
    return which == Hand::kUnpack ? "Unpack" : which == Hand::kRotate ? "Rotate" : "Cancel";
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
    return {11 + static_cast<int>(which) * 74, 408, 72, 18};
}

bool Hand::plan_selected(const World& world) const {
    return selected_ >= 0 && selected_ < static_cast<int>(world.buffer.size()) &&
           world.buffer[static_cast<size_t>(selected_)].type == "hard_plan_crate" &&
           room_known(world.buffer[static_cast<size_t>(selected_)].content);
}

bool Hand::shown(const World& world, Button which) const {
    if (which == kUnpack) return !unpacking_ && plan_selected(world);
    if (which == kRotate) return unpacking_;
    return selected_ >= 0;
}

void Hand::cancel() {
    selected_ = -1;
    unpacking_ = false;
    turns_ = 0;
}

void Hand::unpack(const World& world) {
    if (plan_selected(world)) unpacking_ = true;
}

// Where the blueprint lies: its sheet has the middle under the pointer.
std::optional<RoomPlacement> Hand::target(const Camera& camera, const World& world) const {
    if (!unpacking_ || !plan_selected(world)) return std::nullopt;
    const std::optional<Vec3> at = pick(camera, x_, y_, kBlueprintHeight);
    if (!at) return std::nullopt;
    RoomPlacement room{world.buffer[static_cast<size_t>(selected_)].content, 0, 0, Deck::kSub, turns_};
    const Footprint f = room_footprint(room);
    room.x = cell_of(at->x - (f.along - 1) * kCellSize / 2);
    room.y = cell_of(at->y - (f.across - 1) * kCellSize / 2);
    return room;
}

std::optional<Ghost> Hand::ghost(const Camera& camera, const World& world) const {
    const std::optional<RoomPlacement> room = target(camera, world);
    if (!room) return std::nullopt;
    const Footprint f = room_footprint(*room);
    return Ghost{room->x, room->y, f.along, f.across, world.can_place(*room)};
}

bool Hand::press(const Camera& camera, World& world, bool crates) {
    for (const Button which : {kUnpack, kRotate, kCancel}) {
        if (!shown(world, which) || !button(which).contains(x_, y_)) continue;
        if (which == kUnpack)
            unpack(world);
        else if (which == kRotate)
            rotate();
        else
            cancel();
        return false;
    }
    for (int i = 0; i < kBufferSlots && !world.buffer.empty(); ++i) {
        if (!slot(i).contains(x_, y_)) continue;
        // A second click on a plan crate unpacks it.
        if (i == selected_ && plan_selected(world)) {
            unpacking_ = true;
        } else {
            cancel();
            if (i < static_cast<int>(world.buffer.size())) selected_ = i;
        }
        return false;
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
    if (!crates) return false;
    for (const float height : {kCrateMiddle, 0.0f}) {
        const std::optional<Vec3> at = pick(camera, x_, y_, height);
        if (!at) continue;
        for (size_t i = 0; i < world.portables.size(); ++i) {
            const PortablePlacement& p = world.portables[i];
            if (p.deck == Deck::kSub && p.x == cell_of(at->x) && p.y == cell_of(at->y)) return world.beam_in(i);
        }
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
    for (const Button which : {kUnpack, kRotate, kCancel})
        if (shown(world, which))
            add(button(which), picture(std::string("button ") + button_label(which), button(which), button_label(which),
                                       nullptr, false));
}

}  // namespace startopia
