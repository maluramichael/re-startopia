#include "world/hand.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <tuple>

#include "core/bytes.h"
#include "formats/dds.h"
#include "formats/tga.h"
#include "world/projection.h"

namespace startopia {
namespace {

constexpr int kFontCell = 12;
// A crate is this high; a click on its upper half still means it.
constexpr float kCrateMiddle = 58;

// The buttons in the bottom left.
constexpr std::pair<Hand::Button, const char*> kCorner[] = {
    {Hand::kUnpack, "Unpack"}, {Hand::kRotate, "Rotate"}, {Hand::kCancel, "Cancel"}};
constexpr Hand::Button kButtons[] = {Hand::kUnpack,  Hand::kRotate, Hand::kCancel,  Hand::kAccept,
                                     Hand::kDecline, Hand::kHire,   Hand::kFire,    Hand::kPromote,
                                     Hand::kEdit,    Hand::kPower,  Hand::kDemolish};
// The build window: rows of 12 over the panel with Accept, Decline and the room's name.
constexpr int kWindowWide = 162, kRowHigh = 12, kPanelHigh = 95;
// Colours premultiplied by alpha, for the see-through slots and lists.
constexpr uint32_t kSlotBack = 0xA0104050u, kListBack = 0xD0081418u, kMarkBack = 0xFF205060u;
constexpr uint32_t kCyan = 0x30E0C0, kWhite = 0xF0F0F0, kRed = 0xFF0000;
constexpr int kPriceTop = 107;  // the text in the dark bar of "32unlock price"

Rect panel_at(int ui_width, int ui_height) {
    return {ui_width * 68 / 100, ui_height * 57 / 100 + 66, kWindowWide, kPanelHigh};
}

// The panel a room has of its own over its window (the exe, RoomPanel::Show, 0x54C220): which part of its sheet,
// how far right of the window it starts and how far it reaches down over it, where the price field and the left
// edges of its arrows are and how high these stand.
struct Upper {
    const char* sheet;
    int sheet_x, sheet_y, wide, high, x, overlap, field_x, field_y, left, right, arrow_y;
};
constexpr Upper kPricePanel{"32berth", 0, 164, 147, 49, 6, 11, 0x33, 0x13, 0x25, 0x64, 0x18};
constexpr Upper kBerthPanel{"32berth", 1, 7, 146, 144, 7, 12, 0x32, 0x73, 0x24, 0x63, 0x77};
constexpr Upper kVendorPanel{"32dino", 1, 1, 146, 128, 7, 12, 0x32, 0x62, 0x24, 0x63, 0x66};
constexpr Upper kShopPanel{"32manage-7", 63, 126, 146, 70, 7, 12, 0x32, 0x29, 0x24, 0x63, 0x2d};
constexpr int kFieldWide = 0x2e, kArrowWide = 11, kArrowHigh = 10, kStockWide = 61;
constexpr uint32_t kPriceColour = 0xADF6A9;

// Only the rooms of the engine; the collector, the laboratory and so on have none or one that is not built.
const Upper* upper_of(const std::string& type) {
    if (type == "port" || type == "lavotron" || type == "love_nest") return &kPricePanel;
    if (type == "berth" || type == "hotel_one") return &kBerthPanel;
    if (type == "vendor") return &kVendorPanel;
    if (type == "sick_bay" || type == "shop_general" || type == "shop_music") return &kShopPanel;
    return nullptr;
}

// A finished room's (SHOW_ROOM_PANELS_ON_BLUEPRINTS is 0).
const Upper* upper(const World& world, int room) {
    if (room < 0 || !world.rooms()[static_cast<size_t>(room)].built()) return nullptr;
    return upper_of(world.rooms()[static_cast<size_t>(room)].at.type);
}

Rect upper_at(const Upper& u, int ui_width, int ui_height) {
    const Rect foot = panel_at(ui_width, ui_height);
    return {foot.x + u.x, foot.y - u.high + u.overlap, u.wide, u.high};
}

// Kinds of cargo on a page of the hold's window.
constexpr size_t kHoldRows = 14;
// Its five kinds, as the original has them (tutorial 3): the picture, the label and what the pointer says.
struct Category {
    const char *icon, *label, *hint;
};
constexpr Category kCategories[] = {{"32cargo_hardplan", "BuildHardplan", "CargobayHardplan"},
                                    {"32cargo_furnitureplan", "BuildFurnitureplan", "CargobayFurnitureplan"},
                                    {"32cargo_technology", "BuildTechnology", "CargobayTechnologyplan"},
                                    {"32cargo_scuzzer", "BuildDroids", "CargobayScuzzerplan"},
                                    {"32cargo_luxury_item", "BuildCargo", "CargobayCargo"}};
constexpr int kCategoryCount = static_cast<int>(std::size(kCategories)), kCategoryHigh = 32;

int category_of(const std::string& type) {
    if (type == "hard_plan_crate") return 0;
    if (type == "furniture_crate" || type == "furniture_plan_crate") return 1;
    if (type == "technology_crate") return 2;
    return type == "scutter_crate" ? 3 : 4;
}

// A picture of the pattern buffer at half its size.
const Image& half(const Image& image) {
    return image.smaller.empty() ? image : image.smaller.front();
}

// The alien panel: its upper parts, and where the box with the application hangs.
constexpr int kAlienHigh = 250, kCvAt = 214;
// As fast as the messages: 40 characters a second would be 7.
constexpr size_t kCharsPerRound = 7;

// The text keys of a room or piece are its script name without the underscores.
std::string text_key(std::string type) {
    type.erase(std::remove(type.begin(), type.end(), '_'), type.end());
    return type;
}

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

std::optional<std::array<int, 2>> screen_of(const Camera& camera, const Vec3& grid) {
    const Vec3 eye = camera.position;
    const float angle = (grid.x - eye.x) / kRingRadius, radius = kRingRadius + grid.z;
    const Vec3 to{radius * std::sin(angle), grid.y - eye.y, radius * std::cos(angle) - (eye.z + kRingRadius)};
    const float depth = dot(to, camera.forward());
    if (depth <= 1) return std::nullopt;
    return std::array<int, 2>{static_cast<int>(kSceneWidth / 2.0f + Camera::kFocal * dot(to, camera.right()) / depth),
                              static_cast<int>(kSceneHeight / 2.0f + Camera::kFocal * dot(to, camera.down()) / depth)};
}

Hand::Hand(const std::string& game_dir, const std::string& language)
    : dir_(game_dir + "/data/"), texts_(game_dir, language), applications_(game_dir, language) {
    font_ = Font(decode_tga(read_file(dir_ + "JohnTestFont1.tga")), kFontCell);
}

const Image& Hand::art(const std::string& file) {
    const auto found = art_.find(file);
    if (found != art_.end()) return found->second;
    return art_[file] = decode_dds(read_file(dir_ + "Interface/" + file + ".tga.ddt"));
}

Rect Hand::slot(int index, int ui_width, int ui_height) {
    // Up the right edge, the first at the bottom.
    return {ui_width - 40, ui_height - 35 * (index + 1), 38, 34};
}

Rect Hand::button(Button which, int ui_width, int ui_height) {
    const Rect panel = panel_at(ui_width, ui_height);
    switch (which) {
        case kAccept:
            return {panel.x + 24, panel.y + 6, 55, 19};
        case kDecline:
            return {panel.x + 84, panel.y + 6, 55, 19};
        case kPower:  // the three slots of a room's window, where the original has them
            return {panel.x + 14, panel.y + 49, 36, 33};
        case kEdit:
            return {panel.x + 63, panel.y + 49, 36, 33};
        case kDemolish:
            return {panel.x + 112, panel.y + 49, 36, 33};
        case kHire:
            return {alien_window(ui_width).x + 144, alien_window(ui_width).y + 36, 46, 43};
        case kFire:
            return {alien_window(ui_width).x + 144, alien_window(ui_width).y + 80, 46, 43};
        case kPromote:
            return {alien_window(ui_width).x + 216, alien_window(ui_width).y + 71, 36, 41};
        default:
            return {40 + static_cast<int>(which) * 74, ui_height - 24, 72, 18};
    }
}

Rect Hand::category_row(int index, int ui_width, int ui_height) {
    const Rect panel = panel_at(ui_width, ui_height);
    return {panel.x, panel.y - 4 - (kCategoryCount - index) * kCategoryHigh, kWindowWide, kCategoryHigh};
}

Rect Hand::row(int index, int rows, int ui_width, int ui_height) {
    const Rect panel = panel_at(ui_width, ui_height);
    return {panel.x, panel.y - 4 - (rows - index) * kRowHigh, kWindowWide, kRowHigh};
}

std::vector<std::string> Hand::pieces(const World& world) const {
    if (!draft_ || tool_.empty()) return {};
    std::vector<std::string> out = room_furniture(draft_->type);
    out.erase(
        std::remove_if(out.begin(), out.end(), [&](const std::string& piece) { return !world.can_furnish(piece); }),
        out.end());
    out.insert(out.begin(), "door");
    return out;
}

const PortablePlacement* Hand::crate(const World& world) const {
    if (standing_) return opened(world) >= 0 ? &world.portables[static_cast<size_t>(opened(world))] : nullptr;
    return selected_ >= 0 && selected_ < static_cast<int>(world.buffer.size())
               ? &world.buffer[static_cast<size_t>(selected_)]
               : nullptr;
}

bool Hand::crate_selected(const World& world, const char* type) const {
    const PortablePlacement* const chosen = crate(world);
    return chosen && (chosen->type == type || (std::string(type) == kBeamedPiece && is_piece(*chosen)));
}

// A crate that tells the player something: how to build a room, or a piece of furniture.
bool Hand::knowledge_selected(const World& world) const {
    return crate_selected(world, "technology_crate") || crate_selected(world, "furniture_plan_crate");
}

bool Hand::plan_selected(const World& world) const {
    return (crate_selected(world, "hard_plan_crate") || crate_selected(world, "furniture_plan_crate")) &&
           room_known(crate(world)->content);
}

// A bench or a lamp straight from its crate: the second click sets it up, there is no window (video of tutorial 2).
bool Hand::single_piece(const World& world) const {
    return order_.empty() && crate_selected(world, "furniture_plan_crate") && plan_selected(world);
}

std::string Hand::plan_type(const World& world) const {
    if (!order_.empty()) return order_;
    return plan_selected(world) ? crate(world)->content : "";
}

bool Hand::drawing_plan(const World& world) const {
    const std::string type = plan_type(world);
    return unpacking_ && !type.empty() && room_scalable(type);
}

void Hand::show(Deck deck) {
    deck_ = deck;
    draft_.reset(), corner_.reset(), grab_.reset(), opened_.reset();
    menu_ = standing_ = false;
    peep_ = factory_ = hold_ = category_ = editing_ = room_ = -1;
    demolishing_ = false;
    door_.reset();
}

std::vector<std::string> Hand::orders(const World& world) const {
    std::vector<std::string> out;
    for (const char* type :
         {"vendor", "lavotron", "berth", "sick_bay", "laboratory", "securitycontrol", "brig", "gunner", "hotel_one",
          "shop_general", "shop_music", "love_nest", "plaza_bench", "plaza_lamp", "satcom", "workshop", "cargo_bay"})
        // Bench and lamp stand on the engineering deck only when they come out of a crate (tutorial 2).
        if (room_allowed(type, deck_) && !(deck_ == Deck::kSub && std::string(type).rfind("plaza_", 0) == 0) &&
            world.can_order(type))
            out.push_back(type);
    return out;
}

bool Hand::shown(const World& world, Button which) const {
    const bool droid = crate_selected(world, "scutter_crate");
    if (which == kUnpack) return !unpacking_ && !draft_ && (plan_selected(world) || droid || knowledge_selected(world));
    const bool furnishing = draft_ && !tool_.empty();
    if (which == kRotate)
        return furnishing || (!draft_ && !unpacking_ && crate_selected(world, kBeamedPiece)) ||
               (unpacking_ && !drawing_plan(world) && !droid);
    if (which == kCancel) return !draft_ && (selected_ >= 0 || unpacking_ || numbered(world, peep_));
    if (which == kHire || which == kFire) {
        const Peep* p = numbered(world, peep_);
        return p && p->resident == (which == kFire);
    }
    if (which == kPromote) {
        const Peep* p = numbered(world, peep_);
        return p && p->resident && p->rank < kRankMost;
    }
    if (which == kEdit || which == kPower || which == kDemolish) {
        const int at = which == kEdit ? room_ : panel_room();
        if (at < 0) return false;
        const Room& room = world.rooms()[static_cast<size_t>(at)];
        if (which == kEdit) return room.built() && room_scalable(room.at.type);
        if (which == kPower) return room.at.type != "collector";
        return !(docked_ && room.at.type == "dry_dock");
    }
    // While the plan is taken up there is no window, the next click sets it down.
    const bool planned = draft_ && !grab_ && !single_piece(world);
    if (which == kDecline) return planned || menu_ || demolishing_;
    return planned || demolishing_;
}

int Hand::cursor(const World& world) const {
    if (grab_) return grab_->sides ? 0x58 : 0x55;
    if (draft_) return tool_.empty() ? 0x56 : 0;
    if (corner_) return 0x57;
    return unpacking_ && !drawing_plan(world) && !crate_selected(world, "scutter_crate") ? 0x55 : 0;
}

void Hand::show_peep(const World& world, int number) {
    cancel(world);
    menu_ = false;
    peep_ = number;
}

std::optional<std::array<Rect, 2>> Hand::price_buttons(const World& world) const {
    const Upper* u = upper(world, room_);
    if (!u) return std::nullopt;
    const Rect at = upper_at(*u, ui_.ui_width, ui_.ui_height);
    return std::array<Rect, 2>{Rect{at.x + u->left, at.y + u->arrow_y, kArrowWide, kArrowHigh},
                               Rect{at.x + u->right, at.y + u->arrow_y, kArrowWide, kArrowHigh}};
}

std::string Hand::hint(const World& world) const {
    if (const auto arrows = price_buttons(world)) {
        if ((*arrows)[0].contains(ui_x_, ui_y_)) return "DecreasePrice";
        if ((*arrows)[1].contains(ui_x_, ui_y_)) return "IncreasePrice";
    }
    for (const auto& [which, key] : {std::pair(kHire, "PeepHire"), {kFire, "PeepFire"}, {kPromote, "PeepPromote"}})
        if (shown(world, which) && button(which, ui_.ui_width, ui_.ui_height).contains(ui_x_, ui_y_)) return key;
    for (const auto& [which, key] : {std::pair(kPower, "RoomPower"), {kEdit, "RoomEdit"}, {kDemolish, "RoomDemolish"}})
        if (shown(world, which) && button(which, ui_.ui_width, ui_.ui_height).contains(ui_x_, ui_y_)) return key;
    if (hold_ >= 0) {
        if (button(kEdit, ui_.ui_width, ui_.ui_height).contains(ui_x_, ui_y_)) return "CargobayAuction";
        for (int i = 0; category_ < 0 && i < kCategoryCount; ++i)
            if (category_row(i, ui_.ui_width, ui_.ui_height).contains(ui_x_, ui_y_)) return kCategories[i].hint;
    }
    for (const auto& [at, lock] : door_buttons(world)) {
        if (!at.contains(ui_x_, ui_y_)) continue;
        if (lock == Lock::kBreach) return "ForceUnlockSegment";
        if (lock == Lock::kCapture) return "TakeoverSegment";
        if (lock == Lock::kRelock || lock == Lock::kLock) return "LockSegment";
        if (lock == Lock::kUnlock) return "UnlockSegment";
        if (lock == Lock::kCancel) return "CancelForceSegment";
    }
    return "";
}

void Hand::cancel(const World& world) {
    const bool anything = opened(world) >= 0 || selected_ >= 0 || peep_ >= 0 || unpacking_ || draft_ || menu_ ||
                          factory_ >= 0 || hold_ >= 0 || room_ >= 0 || door_;
    factory_ = hold_ = category_ = room_ = -1;
    demolishing_ = false;
    door_.reset();
    page_ = 0;
    selected_ = -1;
    peep_ = -1;
    opened_.reset();
    standing_ = false;
    unpacking_ = false;
    turns_ = 0;
    corner_.reset();
    draft_.reset();
    grab_.reset();
    editing_ = -1;
    order_.clear();
    menu_ = !anything && !orders(world).empty();
}

int Hand::crate_under(const Camera& camera, const World& world) const {
    for (const float height : {kCrateMiddle, 0.0f}) {
        const std::optional<Vec3> at = pick(camera, x_, y_, height);
        if (!at) continue;
        for (size_t i = 0; i < world.portables.size(); ++i) {
            const PortablePlacement& p = world.portables[i];
            if (p.deck == deck_ && p.x == cell_of(at->x) && p.y == cell_of(at->y)) return static_cast<int>(i);
        }
    }
    return -1;
}

int Hand::peep_under(const Camera& camera, const World& world, int shift) const {
    for (const float height : {100.0f, 40.0f, 0.0f}) {
        const std::optional<Vec3> at = pick(camera, x_, y_, height);
        if (!at) continue;
        for (const Peep& p : world.peeps())
            if (p.deck == deck_ && !hidden(world, p) && p.x + shift == cell_of(at->x) && p.y == cell_of(at->y))
                return p.number;
    }
    return -1;
}

std::optional<std::array<int, 2>> Hand::floor_under(const Camera& camera) const {
    const std::optional<Vec3> at = pick(camera, x_, y_);
    if (!at) return std::nullopt;
    return std::array<int, 2>{cell_of(at->x), cell_of(at->y)};
}

bool Hand::idle() const {
    return !(opened_ || peep_ >= 0 || selected_ >= 0 || unpacking_ || draft_ || menu_ || factory_ >= 0 || hold_ >= 0 ||
             room_ >= 0 || door_);
}

int Hand::scuzzer_under(const Camera& camera, const World& world) const {
    for (const float height : {60.0f, 0.0f}) {
        const std::optional<Vec3> at = pick(camera, x_, y_, height);
        if (!at) continue;
        for (size_t i = 0; i < world.scuzzers().size(); ++i) {
            const Scuzzer& s = world.scuzzers()[i];
            if (s.deck == deck_ && s.x == cell_of(at->x) && s.y == cell_of(at->y)) return static_cast<int>(i);
        }
    }
    return -1;
}

std::optional<RoomPlacement> Hand::free_piece(const Camera& camera, const World& world) const {
    if (draft_ || unpacking_ || !crate_selected(world, kBeamedPiece) || !room_is_furniture(crate(world)->content))
        return std::nullopt;
    const std::optional<Vec3> at = pick(camera, x_, y_);
    if (!at) return std::nullopt;
    // Centred on the cell under the pointer, as a rigid room is.
    RoomPlacement piece{crate(world)->content, 0, 0, deck_, turns_};
    const Footprint f = room_footprint(piece);
    piece.x = cell_of(at->x - (f.along - 1) * kCellSize / 2);
    piece.y = cell_of(at->y - (f.across - 1) * kCellSize / 2);
    return piece;
}

// The exe, 0x4D65E0: a thing that says no to slot 0x70 gets "Cannotbeamup" and its voice, a full buffer
// "Patternbufferfull".
void Hand::refuse(const World& world) {
    notices_.push_back(world.buffer.size() >= kBufferSlots ? "general_Patternbufferfull" : "general_Cannotbeamup");
}

std::optional<Fitting> Hand::beamed_piece(const Camera& camera, const World& world) const {
    if (draft_ || unpacking_ || !crate_selected(world, kBeamedPiece) || room_is_furniture(crate(world)->content))
        return std::nullopt;
    const std::optional<Vec3> at = pick(camera, x_, y_);
    if (!at) return std::nullopt;
    const Fitting piece = held_fitting({crate(world)->content, cell_of(at->x), cell_of(at->y), turns_});
    const Room* const room = world.room_at(deck_, cell_of(at->x), cell_of(at->y));
    return room && room_scalable(room->at.type) ? against_wall(room->at, piece) : piece;
}

int Hand::opened(const World& world) const {
    for (size_t i = 0; opened_ && i < world.portables.size(); ++i)
        if (world.portables[i].deck == deck_ && world.portables[i].x == opened_->x &&
            world.portables[i].y == opened_->y)
            return static_cast<int>(i);
    return -1;
}

std::optional<Rect> Hand::crate_window(const World& world) const {
    if (!opened_ || standing_ || opened(world) < 0) return std::nullopt;
    // The icon under the pointer, the window inside the picture.
    return Rect{std::max(0, std::min(ui_.ui_width - 128, opened_->ui_x - 64)),
                std::max(0, std::min(ui_.ui_height - 128, opened_->ui_y - 64)), 128, 128};
}

std::optional<Rect> Hand::crate_icon(const World& world) const {
    const std::optional<Rect> w = crate_window(world);
    return w ? std::optional<Rect>({w->x + 32, w->y + 32, 64, 64}) : std::nullopt;
}

void Hand::menu_press(const Camera& camera, const World& world) {
    if (!idle()) {
        cancel(world);
        return;
    }
    if (const int peep = peep_under(camera, world); peep >= 0) {
        peep_ = peep;
        actions_.push_back("findpeep " + numbered(world, peep)->race);
        return;
    }
    if (const int crate = crate_under(camera, world); crate >= 0) {
        const PortablePlacement& p = world.portables[static_cast<size_t>(crate)];
        if (p.type != "junk" && p.type != kDeadBody) {
            opened_ = Opened{p.x, p.y, ui_x_, ui_y_};
            actions_.push_back("findportable " + p.type + (p.content.empty() ? "" : " " + p.content));
            return;
        }
    }
    if (const std::optional<Vec3> at = pick(camera, x_, y_)) {
        const Room* room = world.room_at(deck_, cell_of(at->x), cell_of(at->y));
        // Every room has its window, a building site too; the cargo hold's also shows what lies in it (tutorial 3).
        if (room && !room_is_furniture(room->at.type)) {
            const int index = static_cast<int>(room - world.rooms().data());
            (room->built() && room->at.type == "cargo_bay" ? hold_ : room_) = index;
            if (room->built()) actions_.push_back("findroom " + room->at.type);
            return;
        }
        if (!room && open_door(world, cell_of(at->x), 1)) return;
    }
    cancel(world);
}

bool Hand::open_door(const World& world, int x, int edge) {
    const Span& own = world.span(deck_);
    const std::optional<int> behind = x >= own.end_cell() - edge    ? std::optional<int>(own.end())
                                      : x < own.first_cell() + edge ? std::optional<int>(own.first - 1)
                                                                    : std::nullopt;
    if (!behind || world.locks(deck_, *behind).empty()) return false;
    door_ = Door{*behind, ui_x_, ui_y_};
    return true;
}

// ponytail: the pointer is on the wall where its ray meets the floor behind it; hit the door's mesh if that is not
// enough.
bool Hand::bio_door_press(const Camera& camera, const World& world) {
    if (door_) return door_.reset(), true;
    const std::optional<Vec3> at = pick(camera, x_, y_);
    return at && open_door(world, cell_of(at->x), 0);
}

std::optional<Rect> Hand::door_button() const {
    if (!door_) return std::nullopt;
    return Rect{std::max(0, std::min(ui_.ui_width - 128, door_->ui_x - 64)),
                std::max(0, std::min(ui_.ui_height - 128, door_->ui_y - 64)), 128, 128};
}

std::vector<std::pair<Rect, Lock>> Hand::door_buttons(const World& world) const {
    std::vector<std::pair<Rect, Lock>> out;
    if (!door_) return out;
    const std::vector<Lock> locks = world.locks(deck_, door_->segment);
    Rect at = *door_button();
    const int wide = at.w * static_cast<int>(locks.size());
    at.x = std::max(0, std::min(ui_.ui_width - wide, door_->ui_x - wide / 2));
    for (const Lock lock : locks) out.push_back({at, lock}), at.x += at.w;
    return out;
}

bool Hand::build_rigid(World& world) {
    if (!draft_) return false;
    const RoomPlacement draft = *draft_;
    const bool built =
        !order_.empty() ? world.order(draft)
        : standing_     ? world.unpack_standing(static_cast<size_t>(opened(world)), draft.x, draft.y, draft.deck,
                                                draft.quarter_turns)
                    : world.unpack(static_cast<size_t>(selected_), draft.x, draft.y, draft.deck, draft.quarter_turns);
    if (built) cancel(world), actions_.push_back("roompanelokbutton");
    return built;
}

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

std::vector<RoomPlacement> Hand::rooms(const World& world) const {
    std::vector<RoomPlacement> out;
    for (size_t i = 0; i < world.rooms().size(); ++i)
        if (static_cast<int>(i) != editing_) out.push_back(world.rooms()[i].at);
    // Before it is confirmed a plan is all blueprint; then its furniture stands on it.
    if (draft_ && !tool_.empty()) {
        out.push_back(*draft_);
        if (editing_ < 0) out.back().stage = kStagePlan;
    }
    return out;
}

// What would be set down at the pointer. A door, a clock or an image projector turns to a wall its cell lies on, the
// chosen one if it can.
std::optional<Fitting> Hand::piece(const Camera& camera) const {
    if (!draft_ || tool_.empty()) return std::nullopt;
    const std::optional<Vec3> at = pick(camera, x_, y_, kBlueprintHeight);
    if (!at) return std::nullopt;
    return against_wall(*draft_, held_fitting({tool_, cell_of(at->x), cell_of(at->y), turns_}));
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
    const int x = cell_of(at->x), y = cell_of(at->y);
    RoomPlacement room = *draft_;
    if (!grab_->sides) {
        room.x += x - grab_->x, room.y += y - grab_->y;
        return room;
    }
    // A side follows the pointer, the one opposite stays; drawn past it, they change places.
    const auto follow = [](int& from, int& length, int pointer, bool low, bool high) {
        if (!low && !high) return;
        const int stays = low ? from + length - 1 : from;
        from = std::min(pointer, stays), length = std::abs(pointer - stays) + 1;
    };
    follow(room.x, room.along, x, grab_->sides & 1, grab_->sides & 4);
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
    const int x = cell_of(at->x), y = cell_of(at->y);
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
    const int x = cell_of(at->x), y = cell_of(at->y);
    // As in the original, a click beyond a side takes that side too.
    const int right = draft_->x + draft_->along - 1, far = draft_->y + draft_->across - 1;
    grab_ = Grab{x, y, (x >= right ? 4 : x <= draft_->x ? 1 : 0) | (y >= far ? 8 : y <= draft_->y ? 2 : 0)};
    return true;
}

void Hand::unpack(World& world) {
    if (plan_selected(world) || crate_selected(world, "scutter_crate")) {
        unpacking_ = true;
    } else if (knowledge_selected(world) && world.unpack(static_cast<size_t>(selected_), 0, 0, deck_, 0)) {
        selected_ = -1;
    }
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
        const std::array<int, 2> here{cell_of(at->x), cell_of(at->y)}, from = corner_.value_or(here);
        room.x = std::min(from[0], here[0]), room.y = std::min(from[1], here[1]);
        room.along = std::abs(here[0] - from[0]) + 1, room.across = std::abs(here[1] - from[1]) + 1;
        room.quarter_turns = 0;
        return room;
    }
    // One that has to stand at a wall turns its back to the nearer one, and is drawn to it from two cells away.
    const bool wall = room_at_wall(type);
    if (wall) room.quarter_turns = at->y < kSegmentCellsAcross * kCellSize / 2 ? 0 : 2;
    const Footprint f = room_footprint(room);
    room.x = cell_of(at->x - (f.along - 1) * kCellSize / 2);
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
        const int x = cell_of(at->x), y = cell_of(at->y);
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

bool Hand::press(const Camera& camera, World& world) {
    for (const Button which : kButtons) {
        if (!shown(world, which) || !button(which, ui_.ui_width, ui_.ui_height).contains(ui_x_, ui_y_)) continue;
        if (which == kUnpack) {
            const int revision = world.revision();
            const size_t crates = world.buffer.size();
            unpack(world);
            return world.revision() != revision || world.buffer.size() != crates;
        }
        if (which == kHire || which == kFire || which == kPromote) {
            const bool done = which == kFire   ? world.fire(peep_)
                              : which == kHire ? world.hire(peep_)
                                               : world.promote(peep_);
            if (done)
                sounds_.push_back(std::string("data/sfx/hi/sfx/panel/peeppanel/") +
                                  (which == kFire   ? "fire"
                                   : which == kHire ? "hire"
                                                    : "promote1") +
                                  ".TFA");
            return false;
        }
        if (which == kRotate) {
            rotate();
            return false;
        }
        if (which == kPower) {
            const size_t index = static_cast<size_t>(panel_room());
            if (!world.switch_room(index)) return false;
            sounds_.push_back(std::string("data/sfx/hi/sfx/panel/general/") +
                              (world.rooms()[index].switched_on ? "poweron.TFA" : "poweroff.TFA"));
            return true;
        }
        if (which == kDemolish) {
            demolishing_ = true;
            return false;
        }
        if (demolishing_ && (which == kAccept || which == kDecline)) {
            demolishing_ = false;
            if (which == kDecline || !world.demolish(static_cast<size_t>(panel_room()))) return false;
            cancel(world);
            menu_ = false;
            sounds_.push_back("data/sfx/hi/sfx/panel/general/demolishroom.TFA");
            return true;
        }
        if (which == kEdit) {
            const int index = room_;
            const RoomPlacement at = world.rooms()[static_cast<size_t>(index)].at;
            cancel(world);
            editing_ = index;
            draft_ = at;
            tool_ = room_furniture(at.type).at(0);
            actions_.push_back("addfurniturebutton");
            return false;
        }
        if (which == kAccept) {
            if (!draft_) return false;
            const RoomPlacement& draft = *draft_;
            if (rigid_laid()) return build_rigid(world);
            if (tool_.empty()) {  // the plan is confirmed, on to the furniture
                if (world.can_place(draft)) {
                    tool_ = room_furniture(draft.type).at(0);
                    actions_.push_back("roompanelokbutton");
                    return true;
                }
                return false;
            }
            bool built = false;
            if (!order_.empty())
                built = world.order(draft);
            else if (editing_ >= 0)
                built = world.refit(static_cast<size_t>(editing_), draft.fittings);
            else if (standing_)
                built = world.build_standing(static_cast<size_t>(opened(world)), draft);
            else
                built = world.build(static_cast<size_t>(selected_), draft);
            if (built) cancel(world), actions_.push_back("roompanelokbutton");
            return built;
        }
        const bool planned = draft_.has_value();
        cancel(world);
        return planned;
    }
    if (factory_ >= 0) {
        const std::vector<Product> products = world.products();
        const int rows = factory_rows(world);
        for (int i = 0; i < rows; ++i) {
            if (!row(i, rows, ui_.ui_width, ui_.ui_height).contains(ui_x_, ui_y_)) continue;
            const size_t room = static_cast<size_t>(factory_);
            if (i < static_cast<int>(products.size()))
                world.produce(room, products[static_cast<size_t>(i)].type, products[static_cast<size_t>(i)].content);
            else
                world.cancel_product(room);
            return false;
        }
        if (panel_at(ui_.ui_width, ui_.ui_height).contains(ui_x_, ui_y_)) return false;
    }
    if (hold_ >= 0)
        if (const std::optional<bool> done = press_hold(world)) return *done;
    // The rest of an open window takes the click.
    if ((draft_ && !grab_) || menu_) {
        const std::vector<std::string> offered = menu_ ? orders(world) : pieces(world);
        const int rows = static_cast<int>(offered.size());
        for (int i = 0; i < rows; ++i) {
            if (!row(i, rows, ui_.ui_width, ui_.ui_height).contains(ui_x_, ui_y_)) continue;
            if (menu_) {
                order_ = offered[static_cast<size_t>(i)];
                menu_ = false;
                unpacking_ = true;
            } else {
                tool_ = offered[static_cast<size_t>(i)];
            }
            return false;
        }
        if (panel_at(ui_.ui_width, ui_.ui_height).contains(ui_x_, ui_y_)) return false;
    }
    if (door_) {
        const int segment = door_->segment;
        const std::vector<std::pair<Rect, Lock>> buttons = door_buttons(world);
        door_.reset();
        for (const auto& [at, lock] : buttons) {
            if (!at.contains(ui_x_, ui_y_)) continue;
            if (lock != Lock::kBuy) {
                if (!world.order_lock(segment, deck_, lock)) return false;
            } else if (!world.open_segment(deck_, segment)) {
                if (world.energy.stored < world.segment_price())
                    shortfall_ = {world.segment_price(), world.energy.stored};
                return false;
            }
            actions_.push_back("segmentdoor");
            return true;
        }
    }
    if (room_ >= 0) {
        if (const auto arrows = price_buttons(world)) {
            for (int i = 0; i < 2; ++i) {
                if (!(*arrows)[static_cast<size_t>(i)].contains(ui_x_, ui_y_)) continue;
                const bool changed = world.step_price(static_cast<size_t>(room_), i ? 1 : -1);
                sounds_.push_back(std::string("data/sfx/hi/sfx/panel/general/") + (!changed ? "error.TFA"
                                                                                   : i      ? "increaseprice.TFA"
                                                                                            : "decreaseprice.TFA"));
                return changed;
            }
        }
        if (panel_at(ui_.ui_width, ui_.ui_height).contains(ui_x_, ui_y_)) return false;
        if (const Upper* u = upper(world, room_))
            if (upper_at(*u, ui_.ui_width, ui_.ui_height).contains(ui_x_, ui_y_)) return false;
        room_ = -1;
        demolishing_ = false;
    }
    if (numbered(world, peep_) && alien_window(ui_.ui_width).contains(ui_x_, ui_y_)) return false;
    if (const std::optional<Rect> window = crate_window(world)) {
        const std::optional<Rect> icon = crate_icon(world);
        if (icon && icon->contains(ui_x_, ui_y_)) {
            actions_.push_back("opencratebutton");
            return unpack_opened(world);
        }
        if (window->contains(ui_x_, ui_y_)) return false;
        opened_.reset();
    }
    if (rigid_laid()) {  // taken up wherever the click is, its middle comes under the pointer (the exe, 0x520200)
        if (single_piece(world)) return build_rigid(world);
        draft_.reset();
        unpacking_ = true;
        return false;
    }
    if (draft_) return tool_.empty() ? adjust(camera, world) : furnish(camera, world);
    for (int i = 0; i < kBufferSlots && !world.buffer.empty(); ++i) {
        if (!slot(i, ui_.ui_width, ui_.ui_height).contains(ui_x_, ui_y_)) continue;
        // A second click on a crate unpacks it.
        if (i == selected_ && !unpacking_) {
            const int revision = world.revision();
            const size_t crates = world.buffer.size();
            unpack(world);
            return world.revision() != revision || world.buffer.size() != crates;
        }
        // The hold's window stays: what is taken from the buffer may go into its auction field.
        const int hold = hold_, category = category_;
        cancel(world);
        menu_ = false;
        hold_ = hold, category_ = category;
        if (i < static_cast<int>(world.buffer.size())) {
            selected_ = i;
            if (world.buffer[static_cast<size_t>(i)].type == kBeamedPiece)
                turns_ = world.buffer[static_cast<size_t>(i)].angle / 512;
        }
        return false;
    }

    if (unpacking_ && crate_selected(world, "scutter_crate")) {
        const std::optional<Vec3> at = pick(camera, x_, y_);
        if (!at || !world.unpack(static_cast<size_t>(selected_), cell_of(at->x), cell_of(at->y), deck_, 0))
            return false;
        cancel(world);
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
        tool_.clear();
        return true;
    }
    if (unpacking_) {
        const std::optional<RoomPlacement> room = target(camera, world);
        if (!room || !world.can_place(*room)) return false;  // the blueprint stays with the pointer, red
        draft_ = room;
        tool_.clear();
        unpacking_ = false;
        return false;
    }
    if (selected_ >= 0) {
        const std::optional<Vec3> at = pick(camera, x_, y_);
        const std::optional<RoomPlacement> stood = free_piece(camera, world);
        if (!at || !world.put_down(static_cast<size_t>(selected_), deck_, stood ? stood->x : cell_of(at->x),
                                   stood ? stood->y : cell_of(at->y), turns_))
            return false;
        cancel(world);
        return true;
    }
    menu_ = false;
    // A click on a peep, at its chest or its feet, chooses it.
    peep_ = peep_under(camera, world);
    if (peep_ >= 0) return false;
    if (const int crate = crate_under(camera, world); crate >= 0) {
        if (world.beam_in(static_cast<size_t>(crate))) return true;
        refuse(world);
        return false;
    }
    if (const int droid = scuzzer_under(camera, world); droid >= 0) {
        if (world.beam_scuzzer(static_cast<size_t>(droid))) return true;
        refuse(world);
        return false;
    }
    const std::optional<Vec3> at = pick(camera, x_, y_);
    const Room* room = at ? world.room_at(deck_, cell_of(at->x), cell_of(at->y)) : nullptr;
    if (at && room && room_is_furniture(room->at.type)) {
        if (world.beam_free(static_cast<size_t>(room - world.rooms().data()))) {
            factory_ = hold_ = -1, demolishing_ = false;  // the rooms behind it have other numbers now
            return true;
        }
        refuse(world);
        return false;
    }
    if (at && room && room_scalable(room->at.type)) {
        const std::array<int, 2> here{cell_of(at->x), cell_of(at->y)};
        bool refused = false;
        for (size_t i = 0; i < room->at.fittings.size(); ++i) {
            const auto cells = fitting_cells(room->at.fittings[i]);
            if (std::find(cells.begin(), cells.end(), here) == cells.end()) continue;
            if (world.beam_piece(static_cast<size_t>(room - world.rooms().data()), i)) return true;
            refused = true;
        }
        if (refused && room->built()) {
            refuse(world);
            return false;
        }
    }
    if (room && room->built() && room->at.type == "workshop") {
        cancel(world);
        menu_ = false;
        factory_ = static_cast<int>(room - world.rooms().data());
        return false;
    }
    if (room && room->built() && room->at.type == "cargo_bay") {
        cancel(world);
        menu_ = false;
        hold_ = static_cast<int>(room - world.rooms().data());
        return false;
    }
    return false;
}

std::string Hand::tech_title(const std::string& tech) {
    if (tech.empty()) return tech;
    const std::string key = text_key(tech.compare(0, 13, "scutter_level") == 0 ? "scutter" : tech);
    for (const std::string& k : {key, key + "Crate"}) {
        std::string text = texts_.interface_text(k);
        if (text != k) return text;
    }
    // Without one in interface.txt: its own name, spelled out.
    std::string out = tech;
    std::replace(out.begin(), out.end(), '_', ' ');
    return out;
}

std::string Hand::crate_name(const PortablePlacement& crate) {
    if (crate.type == kDeadBody) return texts_.interface_text(race_text(crate.content));
    return texts_.interface_text(crate.type == "scutter_crate" || crate.type == kBeamedScuzzer
                                     ? (crate.content == kPoliceScutter ? "PoliceScutter" : "Scutter")
                                 : crate.type == "bomb" ? "BombCrate"
                                                        : text_key(crate.content.empty() ? crate.type : crate.content));
}

const Image& Hand::picture(const std::string& key, const Rect& size, const std::string& label, const Image* icon,
                           uint32_t colour, uint32_t back) {
    Image& image = pictures_[key];
    if (!image.px.empty()) return image;
    image = Image(size.w, size.h);
    for (uint32_t& pixel : image.px) pixel = back;
    if (icon) draw_sprite(image, *icon, {0, 0, icon->w, icon->h}, (size.w - icon->w) / 2, (size.h - icon->h) / 2);
    font_.draw(image, label, (size.w - font_.width(label)) / 2, (size.h - kFontCell) / 2, colour);
    return image;
}

void Hand::draw_row(const Rect& r, const std::string& name, int price, bool marked, std::vector<Layer>& out) {
    Image& image = pictures_["row " + name + " " + std::to_string(price) + (marked ? "*" : " ")];
    if (image.px.empty()) {
        image = Image(r.w, r.h);
        for (uint32_t& pixel : image.px) pixel = marked ? kMarkBack : kListBack;
        const std::string cost = std::to_string(price);
        font_.draw(image, name, 6, 0, marked ? kWhite : kCyan);
        font_.draw(image, cost, r.w - font_.width(cost) - 6, 0, marked ? kWhite : kCyan);
    }
    out.push_back({&image, ui_.place(r)});
}

int Hand::factory_rows(const World& world) const {
    if (factory_ < 0) return 0;
    const bool queued = !world.rooms()[static_cast<size_t>(factory_)].queue.empty();
    return static_cast<int>(world.products().size()) + (queued ? 1 : 0);
}

void Hand::draw_factory(const World& world, std::vector<Layer>& out) {
    if (factory_ < 0) return;
    const Room& room = world.rooms()[static_cast<size_t>(factory_)];
    const std::vector<Product> products = world.products();
    const int rows = factory_rows(world);
    const auto name = [&](const std::string& type, const std::string& content) { return crate_name({type, content}); };
    for (size_t i = 0; i < products.size(); ++i)
        draw_row(row(static_cast<int>(i), rows, ui_.ui_width, ui_.ui_height),
                 name(products[i].type, products[i].content), products[i].price,
                 !room.queue.empty() && room.queue.front().type == products[i].type &&
                     room.queue.front().content == products[i].content,
                 out);
    if (!room.queue.empty())
        draw_row(row(rows - 1, rows, ui_.ui_width, ui_.ui_height),
                 texts_.interface_text("Decline") + ": " + name(room.queue.back().type, room.queue.back().content),
                 room.queue.back().price, false, out);
}

std::optional<bool> Hand::press_hold(World& world) {
    const auto on = [&](const Rect& r) { return r.contains(ui_x_, ui_y_); };
    if (selected_ >= 0 && !unpacking_ && on(button(kEdit, ui_.ui_width, ui_.ui_height))) {
        if (!world.auction(static_cast<size_t>(selected_))) return false;
        selected_ = -1, turns_ = 0;
        return true;
    }
    if (category_ < 0) {
        for (int i = 0; i < kCategoryCount; ++i) {
            if (!on(category_row(i, ui_.ui_width, ui_.ui_height))) continue;
            category_ = i, page_ = 0;
            return false;
        }
    } else {
        const std::vector<Shelf> kinds = shelves(world);
        const size_t from = static_cast<size_t>(page_) * kHoldRows;
        const int shown = static_cast<int>(std::min(kHoldRows, kinds.size() - std::min(from, kinds.size()))),
                  rows = 1 + shown + (kinds.size() > kHoldRows);
        for (int i = 0; i < rows; ++i) {
            if (!on(row(i, rows, ui_.ui_width, ui_.ui_height))) continue;
            if (!i) {
                category_ = -1, page_ = 0;
            } else if (i == shown + 1) {
                page_ = from + kHoldRows < kinds.size() ? page_ + 1 : 0;
            } else {
                const bool taken =
                    world.take_out(static_cast<size_t>(hold_), kinds[from + static_cast<size_t>(i - 1)].slot);
                if (taken && shown == 1 && page_ > 0) --page_;
                return taken;
            }
            return false;
        }
    }
    if (on(panel_at(ui_.ui_width, ui_.ui_height))) return false;
    return std::nullopt;
}

std::vector<Hand::Shelf> Hand::shelves(const World& world) const {
    std::vector<Shelf> out;
    if (hold_ < 0) return out;
    for (const StoredCrate& stored : world.rooms()[static_cast<size_t>(hold_)].at.cargo) {
        if (category_of(stored.crate.type) != category_) continue;
        const auto same = std::find_if(out.begin(), out.end(), [&](const Shelf& s) {
            return s.crate.type == stored.crate.type && s.crate.content == stored.crate.content;
        });
        if (same == out.end()) {
            out.push_back({stored.crate, stored.slot, 1});
            continue;
        }
        ++same->count;
        if (stored.crate.rot < same->crate.rot) same->crate = stored.crate, same->slot = stored.slot;
    }
    std::sort(out.begin(), out.end(), [](const Shelf& a, const Shelf& b) {
        return std::tie(a.crate.type, a.crate.content) < std::tie(b.crate.type, b.crate.content);
    });
    return out;
}

void Hand::draw_hold(const World& world, std::vector<Layer>& out) {
    if (hold_ < 0) return;
    const std::vector<StoredCrate>& cargo = world.rooms()[static_cast<size_t>(hold_)].at.cargo;
    if (category_ < 0) {
        for (int i = 0; i < kCategoryCount; ++i) {
            const Category& kind = kCategories[i];
            const Rect r = category_row(i, ui_.ui_width, ui_.ui_height);
            const int count = static_cast<int>(std::count_if(
                cargo.begin(), cargo.end(), [&](const StoredCrate& s) { return category_of(s.crate.type) == i; }));
            Image& image = pictures_["kind " + std::to_string(i) + " " + std::to_string(count)];
            if (image.px.empty()) {
                image = Image(r.w, r.h);
                for (uint32_t& pixel : image.px) pixel = kListBack;
                const Image& icon = half(art(std::string("Pattern Buffer Icons/") + kind.icon));
                draw_sprite(image, icon, {0, 0, icon.w, icon.h}, 2, 0);
                const std::string number = std::to_string(count), label = texts_.interface_text(kind.label);
                font_.draw(image, number, 2 + (kCategoryHigh - font_.width(number)) / 2, (r.h - kFontCell) / 2, kWhite);
                font_.draw(image, label, 40 + (r.w - 40 - font_.width(label)) / 2, (r.h - kFontCell) / 2, kCyan);
            }
            out.push_back({&image, ui_.place(r)});
        }
    } else {
        const std::vector<Shelf> kinds = shelves(world);
        const size_t from = std::min(static_cast<size_t>(page_) * kHoldRows, kinds.size());
        const int shown = static_cast<int>(std::min(kHoldRows, kinds.size() - from)),
                  rows = 1 + shown + (kinds.size() > kHoldRows);
        const auto line = [&](int i, const std::string& text) {
            const Rect r = row(i, rows, ui_.ui_width, ui_.ui_height);
            Image& image = pictures_["cargo " + text];
            if (image.px.empty()) {
                image = Image(r.w, r.h);
                for (uint32_t& pixel : image.px) pixel = kListBack;
                font_.draw(image, text, 6, 0, kCyan);
            }
            out.push_back({&image, ui_.place(r)});
        };
        // The way back is ours: how the original goes back to the five is not read.
        line(0, "<<  " + texts_.interface_text(kCategories[category_].label));
        for (int i = 0; i < shown; ++i) {
            const Shelf& kind = kinds[from + static_cast<size_t>(i)];
            line(1 + i, std::to_string(kind.count) + "  " + crate_name(kind.crate));
        }
        if (rows > shown + 1) line(rows - 1, ">>  " + std::to_string(page_ + 1));
    }
    // What is being auctioned shows in the field.
    if (!world.auctions().empty()) {
        const PortablePlacement& crate = world.auctions().front().crate;
        const Image& icon = half(art(std::string("Pattern Buffer Icons/") + cargo_icon(crate.type, crate.content)));
        Rect r = button(kEdit, ui_.ui_width, ui_.ui_height);
        r = {r.x + (r.w - icon.w) / 2, r.y + (r.h - icon.h) / 2, icon.w, icon.h};
        out.push_back({&icon, ui_.place(r)});
    }
}

// The window of a room: what it is or what the lit bars are about to do, and in its slots power, furnishing and
// demolishing. The sheet 32newmain has the lit bars and the faces of the buttons.
void Hand::draw_room(const World& world, std::vector<Layer>& out) {
    const int at = panel_room();
    if (at < 0) return;
    const Room& room = world.rooms()[static_cast<size_t>(at)];
    std::string title;
    if (demolishing_)
        title = texts_.interface_text(!room.built() ? "CancelBlueprint" : room.packed ? "RePackRoom" : "Demolish");
    else if (factory_ >= 0)
        title = texts_.interface_text("Workshop") + " " + std::to_string(room.queue.size()) + " / " +
                std::to_string(kFactoryQueue);
    else if (hold_ >= 0)
        title = texts_.interface_text("CargoBay") + " " + std::to_string(room.at.cargo.size()) + " / " +
                std::to_string(kCargoSlots);
    else
        title = texts_.interface_text(text_key(room.at.type));
    const Rect panel = panel_at(ui_.ui_width, ui_.ui_height);
    Image& image = pictures_[(demolishing_ ? "lit room " : "room ") + title];
    if (image.px.empty()) {
        image = Image(panel.w, panel.h);
        draw_sprite(image, art("32newmain"), {3, 9, kWindowWide, 95}, 0, 0);
        if (demolishing_) {
            draw_sprite(image, art("32newmain"), {5, 107, 52, 17}, 25, 7);
            draw_sprite(image, art("32newmain"), {115, 107, 52, 17}, 85, 7);
        }
        font_.draw(image, title, (kWindowWide - font_.width(title)) / 2, 33, kCyan);
    }
    out.push_back({&image, ui_.place(panel)});
    const auto face = [&](Button which, int x, int y) {
        if (!shown(world, which)) return;
        const Rect r = button(which, ui_.ui_width, ui_.ui_height);
        Image& picture = pictures_["face " + std::to_string(x) + " " + std::to_string(y)];
        if (picture.px.empty()) {
            picture = Image(r.w, r.h);
            draw_sprite(picture, art("32newmain"), {x, y, r.w, r.h}, 0, 0);
        }
        out.push_back({&picture, ui_.place(r)});
    };
    face(kPower, room.switched_on ? 2 : 41, 131);
    face(kEdit, 153, 131);
    face(kDemolish, demolishing_ ? 116 : 78, 131);
}

// Its sheet, the price with its arrows and, over a shop or a sick bay, what is left in stock. The rest the exe has
// in these panels (who sleeps in which pod, what feeds the dine-o-mat) is not built.
void Hand::draw_room_panel(const World& world, std::vector<Layer>& out) {
    const Upper* u = upper(world, room_);
    if (!u) return;
    const Room& room = world.rooms()[static_cast<size_t>(room_)];
    const bool stocked = u == &kShopPanel;
    const int stock =
        stocked ? kStockWide * std::clamp(room.units, 0, world.stock_max(room)) / std::max(1, world.stock_max(room))
                : 0;
    char price[16];
    std::snprintf(price, sizeof(price), "%05d", world.visit_price(room));
    Image& image =
        pictures_[std::string("upper ") + u->sheet + " " + room.at.type + " " + price + " " + std::to_string(stock)];
    if (image.px.empty()) {
        image = Image(u->wide, u->high);
        draw_sprite(image, art(u->sheet), {u->sheet_x, u->sheet_y, u->wide, u->high}, 0, 0);
        draw_sprite(image, art("32dino"), {142, 129, kArrowWide, kArrowHigh}, u->left, u->arrow_y);
        draw_sprite(image, art("32dino"), {152, 129, kArrowWide, kArrowHigh}, u->right, u->arrow_y);
        font_.draw(image, price, u->field_x + (kFieldWide - font_.width(price)) / 2, u->field_y, kPriceColour);
        if (u == &kPricePanel)
            for (const int x : {0xf, 0x64}) draw_sprite(image, art("32berth"), {89, 215, 34, 11}, x, 0xb);
        if (stocked) {
            const Image& icon = art(std::string("Pattern Buffer Icons/32cargo_") +
                                    (room.at.type == "sick_bay" ? "medical_supply" : "industrial"));
            draw_sprite(image, icon, {0, 0, icon.w, icon.h}, 0xe, 10);
            draw_sprite(image, art(u->sheet), {63, 198, stock, 5}, 0x3a, 0x16);
        }
    }
    out.push_back({&image, ui_.place(upper_at(*u, ui_.ui_width, ui_.ui_height))});
}

void Hand::draw_window(const World& world, std::vector<Layer>& out) {
    if ((!draft_ || grab_ || single_piece(world)) && !menu_) return;
    const auto add = [&](const Rect& r, const Image& image) { out.push_back({&image, ui_.place(r)}); };
    const std::vector<std::string> offered = menu_ ? orders(world) : pieces(world);
    const int rows = static_cast<int>(offered.size());
    for (int i = 0; i < rows; ++i) {
        const std::string& what = offered[static_cast<size_t>(i)];
        draw_row(row(i, rows, ui_.ui_width, ui_.ui_height), texts_.interface_text(text_key(what)),
                 menu_ ? world.list_price("hard_plan_crate", what) : piece_price(world, what), what == tool_, out);
    }
    const std::string title = menu_ ? "" : texts_.interface_text(text_key(draft_->type));
    const Rect panel = panel_at(ui_.ui_width, ui_.ui_height);
    const std::string key = "window " + title;
    Image& image = pictures_[key];
    if (image.px.empty()) {
        image = Image(panel.w, panel.h);
        draw_sprite(image, art("32newmain"), {3, 9, kWindowWide, 95}, 0, 0);
        const std::string accept = texts_.interface_text("Accept"), decline = texts_.interface_text("Decline");
        font_.draw(image, accept, 51 - font_.width(accept) / 2, 9, kWhite);
        font_.draw(image, decline, 111 - font_.width(decline) / 2, 9, kWhite);
        font_.draw(image, title, (kWindowWide - font_.width(title)) / 2, 33, kCyan);
    }
    add(panel, image);
}

void Hand::draw_alien(const World& world, std::vector<Layer>& out) {
    const Peep* p = numbered(world, peep_);
    if (!p) {
        cv_peep_ = -1;
        return;
    }
    const Rect at = alien_window(ui_.ui_width);
    const std::string race = race_picture(p->race);
    // The needs under the mood icons, in eighths so that the picture is not drawn anew every second.
    constexpr Need kShown[] = {kBody, kNourishment, kToilet, kLove, kFun, kSleep, kSoul};
    constexpr int kIconMiddle[] = {22, 58, 92, 128, 162, 197, 232};
    const int cash = std::max(0, p->money), hire = std::max(0, world.hire_price(*p)), promote = world.promote_price(*p);
    std::string needs = std::to_string(cash) + " " + std::to_string(hire) + " ";
    for (const Need need : kShown) needs += std::to_string(p->needs[need] * 8 / kNeedMost) + " ";
    for (const int talent : p->talent) needs += std::to_string(talent);
    // Its rank in lit squares; those up to the rank it thinks it should have blink.
    const int squares = p->resident && world.round() & 1 ? expected_rank(*p) : p->rank;
    needs += " " + std::to_string(promote) + " " + std::to_string(squares);
    const std::string key = "alien " + race + (p->resident ? " resident " : " visitor ") + needs;
    Image& image = pictures_[key];
    if (image.px.empty()) {
        image = Image(at.w, kAlienHigh);
        draw_sprite(image, art("32panel01"), {0, 0, 256, 176}, 0, 0);
        draw_sprite(image, art("32panel02"), {0, 0, 256, 72}, 0, 178);
        const Image& face = art("portraits/32" + race + "_128");
        draw_sprite(image, face, {0, 0, face.w, face.h}, 9 + (128 - face.w) / 2, 9 + (126 - face.h) / 2);
        const auto middle = [&](const std::string& text, int x, int y) {
            font_.draw(image, text, x - font_.width(text) / 2, y, kWhite);
        };
        middle(texts_.interface_text(race_text(p->race)), 197, 10);
        middle(std::to_string(cash), 226, 30);
        middle(std::to_string(hire), 226, 54);
        middle(std::to_string(promote), 226, 117);
        // The ring hires, the crossed one fires; the other of the two is dark.
        const Rect upper = button(kHire, ui_.ui_width, ui_.ui_height),
                   lower = button(kFire, ui_.ui_width, ui_.ui_height);
        constexpr int kRing = 1, kCrossed = 95, kDark = 189;
        draw_sprite(image, art("32panelbuttons"), {p->resident ? kDark : kRing, 179, upper.w, upper.h}, upper.x - at.x,
                    upper.y - at.y);
        draw_sprite(image, art("32panelbuttons"), {p->resident ? kCrossed : kDark, 179, lower.w, lower.h},
                    lower.x - at.x, lower.y - at.y);
        for (int n = 0; n < squares; ++n) draw_sprite(image, art("32pip"), {0, 0, 4, 4}, 202, 105 - 8 * n);
        // The star is in the art; it is dark for who cannot be promoted.
        if (!p->resident) {
            const Rect star = button(kPromote, ui_.ui_width, ui_.ui_height);
            for (int y = 0; y < star.h; ++y)
                for (int x = 0; x < star.w; ++x) {
                    uint32_t& pixel = image.at(star.x - at.x + x, star.y - at.y + y);
                    pixel = over(pixel, 0xFF000000u, 150);
                }
        }
        for (int i = 0; i < 7; ++i) {
            const int eighths = p->needs[kShown[i]] * 8 / kNeedMost;
            for (int x = 0; x < eighths * 3; ++x)
                for (int y = 0; y < 3; ++y)
                    image.at(kIconMiddle[i] - 12 + x, 168 + y) = eighths > 2 ? 0xFF30F030u : 0xFFF06040u;
        }
        // A lit star in as many of the five squares as the talent has.
        const char* const talents[] = {"Skill", "Dedication", "Loyalty"};
        for (int i = 0; i < 3; ++i) {
            middle(texts_.interface_text(talents[i]), 45 + 82 * i, 191);
            for (int n = 0; n < std::min(p->talent[static_cast<size_t>(i)], 5); ++n)
                draw_sprite(image, art("32pip"), {0, 0, 4, 4}, 26 + 82 * i + 9 * n, 184);
        }
    }
    out.push_back({&image, ui_.place({at.x, at.y, at.w, kAlienHigh})});

    // The box with the application hangs below and is typed.
    if (cv_peep_ != p->number) {
        cv_peep_ = p->number, cv_since_ = world.round();
        cv_text_ = applications_.text(p->race, p->number);
    }
    const size_t typed =
        std::min(cv_text_.size(), static_cast<size_t>(std::max(0, world.round() - cv_since_)) * kCharsPerRound);
    const std::string shown = std::to_string(p->number) + " " + cv_text_.substr(0, typed);
    if (cv_image_.px.empty() || cv_shown_ != shown) {
        cv_shown_ = shown;
        cv_image_ = Image(256, 240);
        draw_sprite(cv_image_, art("32panel03"), {0, 0, 256, 240}, 0, 0);
        // Broken into lines by the whole text, so that no word jumps while it is typed.
        constexpr int kLeft = 27, kWidth = 202, kTop = 48;
        int x = 0, y = kTop;
        for (size_t i = 0; i < typed;) {
            if (cv_text_[i] == '\n') {
                x = 0, y += kFontCell, ++i;
                continue;
            }
            const size_t end = std::max(i + 1, std::min(cv_text_.find_first_of(" \n", i), cv_text_.size()));
            const std::string word = cv_text_.substr(i, end - i);
            if (x && word != " " && x + font_.width(word) > kWidth) x = 0, y += kFontCell;
            const std::string part = word.substr(0, typed - i);
            if (y + kFontCell <= 230) font_.draw(cv_image_, part, kLeft + x, y, kCyan);
            x += font_.width(part), i = end;
        }
        if (typed < cv_text_.size() && y + kFontCell <= 230)
            for (int down = 1; down < 10; ++down)
                for (int across = 2; across < 5; ++across)
                    cv_image_.at(kLeft + x + across, y + down) = 0xFF000000u | kCyan;
    }
    out.push_back({&cv_image_, ui_.place({at.x, at.y + kCvAt, 256, 240})});
}

void Hand::draw_crate(const World& world, std::vector<Layer>& out) {
    const std::optional<Rect> at = crate_window(world);
    if (!at) return;
    const PortablePlacement& crate = world.portables[static_cast<size_t>(opened(world))];
    const std::string name = crate_name(crate);
    Image& image = pictures_["crate " + crate.type + " " + name];
    if (image.px.empty()) {
        image = Image(at->w, at->h);
        draw_sprite(image, art("crates/32cargopanel01"), {0, 0, 128, 128}, 0, 0);
        // The icons lie four by four; the third of the third row stands for all that is not known.
        const Rect cell = crate.type == "scutter_crate"          ? Rect{1, 3}
                          : crate.type == "hard_plan_crate"      ? Rect{2, 3}
                          : crate.type == "furniture_crate"      ? Rect{3, 3}
                          : crate.type == "furniture_plan_crate" ? Rect{3, 3}
                          : crate.type == "technology_crate"     ? Rect{0, 1}
                                                                 : Rect{0, 2};
        draw_sprite(image, art("crates/32allcrates"), {cell.x * 64, cell.y * 64, 64, 64}, 32, 32);
        font_.draw(image, name, (128 - font_.width(name)) / 2, 103, kCyan);
    }
    out.push_back({&image, ui_.place(*at)});
}

void Hand::draw_door(const World& world, std::vector<Layer>& out) {
    const auto add = [&](const Rect& r, const Image& image) { out.push_back({&image, ui_.place(r)}); };
    for (const auto& [at, lock] : door_buttons(world)) {
        if (lock != Lock::kBuy) {
            // Greyed while there is no security scuzzer to do it.
            const bool none = world.police_count() == world.cargo(kBeamedScuzzer, kPoliceScutter) &&
                              lock != Lock::kUnlock && lock != Lock::kLock;
            const bool taking = world.lock_order() && world.lock_order()->what == Lock::kCapture;
            const std::string name = lock == Lock::kBreach                          ? "force unlock"
                                     : lock == Lock::kCapture                       ? "attack01"
                                     : lock == Lock::kUnlock                        ? "unlock"
                                     : lock == Lock::kRelock || lock == Lock::kLock ? "lock"
                                     : taking                                       ? "dontattack"
                                                                                    : "cancel force lock";
            const bool grey = none && lock != Lock::kCancel && name != "dontattack";
            const std::string key = "door icons/32" + name + (grey ? " g" : "");
            Image& image = pictures_["bulkhead " + key];
            if (image.px.empty()) {
                image = Image(at.w, at.h);
                draw_sprite(image, art(key), {0, 0, at.w, at.h}, 0, 0);
            }
            add(at, image);
            continue;
        }
        // The price stands in the bar at the foot of the picture, red while the energy is short (exe 0x569E10).
        const std::string price = std::to_string(world.segment_price());
        const bool short_of = world.energy.stored < world.segment_price();
        Image& image = pictures_["bulkhead button " + price + (short_of ? "*" : "")];
        if (image.px.empty()) {
            image = Image(at.w, at.h);
            draw_sprite(image, art("door icons/32unlock price"), {0, 0, at.w, at.h}, 0, 0);
            font_.draw(image, price, (at.w - font_.width(price)) / 2, kPriceTop, short_of ? kRed : kWhite);
        }
        add(at, image);
    }
}

void Hand::draw(const World& world, std::vector<Layer>& out) {
    const auto add = [&](const Rect& r, const Image& image) { out.push_back({&image, ui_.place(r)}); };
    for (int i = 0; i < kBufferSlots && !world.buffer.empty(); ++i) {
        const bool filled = i < static_cast<int>(world.buffer.size()), marked = i == selected_;
        const Image* icon = nullptr;
        std::string what;
        if (filled) {
            what = cargo_icon(world.buffer[static_cast<size_t>(i)].type, world.buffer[static_cast<size_t>(i)].content);
            icon = &art("Pattern Buffer Icons/" + what);
        }
        add(slot(i, ui_.ui_width, ui_.ui_height),
            picture((marked ? "*slot " : " slot ") + what, slot(i), "", icon, kWhite, marked ? kMarkBack : kSlotBack));
    }
    // What the chosen crate holds, or the room of the menu's blueprint.
    if (const PortablePlacement* const chosen = crate(world)) {
        const std::string name = crate_name(*chosen);
        const Rect at{40, ui_.ui_height - 44, 146, 18};
        add(at, picture("what " + name, at, name, nullptr, kCyan, kListBack));
    }
    for (const auto& [which, label] : kCorner) {
        if (!shown(world, which)) continue;
        const Rect r = button(which, ui_.ui_width, ui_.ui_height);
        add(r, picture(std::string("button ") + label, r, label, nullptr, kWhite, kMarkBack));
    }
    draw_window(world, out);
    draw_room(world, out);
    draw_room_panel(world, out);
    draw_factory(world, out);
    draw_hold(world, out);
    draw_alien(world, out);
    draw_crate(world, out);
    draw_door(world, out);
}

}  // namespace startopia
