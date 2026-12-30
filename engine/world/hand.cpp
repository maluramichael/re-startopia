#include "world/hand.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "core/bytes.h"
#include "formats/dds.h"
#include "formats/tga.h"
#include "world/hand_parts.h"
#include "world/projection.h"
#include "world/script.h"

namespace startopia {

const Peep* numbered(const World& world, int number) {
    for (const Peep& p : world.peeps())
        if (p.number == number) return &p;
    return nullptr;
}

namespace {

// A crate is this high; a click on its upper half still means it.
constexpr float kCrateMiddle = 58;

constexpr Hand::Button kButtons[] = {Hand::kUnpack,  Hand::kRotate, Hand::kCancel,  Hand::kAccept,
                                     Hand::kDecline, Hand::kHire,   Hand::kFire,    Hand::kPromote,
                                     Hand::kEdit,    Hand::kPower,  Hand::kDemolish};
// The build window: rows of 12 over the panel with Accept, Decline and the room's name.
constexpr int kRowHigh = 12;

int cell_of(float v) {
    return static_cast<int>(std::floor(v / kCellSize));
}

}  // namespace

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
         {"vendor",     "lavotron",        "berth",       "sick_bay",     "laboratory",  "securitycontrol",
          "brig",       "gunner",          "hotel_one",   "hotel_two",    "hotel_three", "shop_general",
          "shop_music", "love_nest",       "plaza_bench", "plaza_lamp",   "satcom",      "workshop",
          "cargo_bay",  "viewing_gallery", "rough_bar",   "cocktail_bar", "beer_bar",    "disco"})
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

std::string Hand::hint(const World& world) const {
    if (const std::string key = room_panel_hint(world); !key.empty()) return key;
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
    door_ = behind;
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
    return Rect{(ui_.ui_width - 128) / 2, (ui_.ui_height - 128) / 2, 128, 128};
}

std::vector<std::pair<Rect, Lock>> Hand::door_buttons(const World& world) const {
    std::vector<std::pair<Rect, Lock>> out;
    if (!door_) return out;
    const std::vector<Lock> locks = world.locks(deck_, *door_);
    Rect at = door_button().value_or(Rect{});
    const int wide = at.w * static_cast<int>(locks.size());
    at.x = (ui_.ui_width - wide) / 2;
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
        const int segment = *door_;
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
        if (const std::optional<bool> done = press_room_panel(world)) return *done;
        if (panel_at(ui_.ui_width, ui_.ui_height).contains(ui_x_, ui_y_)) return false;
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

std::string Hand::crate_name(const PortablePlacement& crate) {
    if (crate.type == kDeadBody) return texts_.interface_text(race_text(crate.content));
    if (crate.type == "technology_crate" && !crate.content.empty()) return tech_title(crate.content.substr(1));
    return texts_.interface_text(crate.type == "scutter_crate" || crate.type == kBeamedScuzzer
                                     ? (crate.content == kPoliceScutter ? "PoliceScutter"
                                        : crate.content == kMemauCrate  ? "Memau"
                                                                        : "Scutter")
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

}  // namespace startopia
