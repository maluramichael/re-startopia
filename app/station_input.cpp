#include "station_play.h"

#include <algorithm>
#include <cmath>

#include "world/hand_parts.h"
#include "world/projection.h"

namespace startopia {

bool StationPlay::call_fighters(int by) {
    if (on_bio_deck() || !hand.idle()) return false;
    if (const int number = hand.peep_under(shown_, world); number >= 0) {
        const Peep& p = *world.peep(number);
        if (targetable(p) && (by > 0 || p.marked[0])) {
            world.mark_peep(number, 0, by);
            return true;
        }
    }
    const std::optional<std::array<int, 2>> cell = hand.floor_under(shown_);
    for (const Muster& m : world.musters())
        if (cell && m.side == 0 && m.deck == deck && m.x == (*cell)[0] && m.y == (*cell)[1]) {
            world.mark_muster(m.number, by);
            return true;
        }
    return call_beyond(by);
}

bool StationPlay::call_beyond(int by) {
    const std::optional<std::array<int, 2>> cell = hand.floor_under(shown_);
    for (const Beyond& b : beyond()) {
        World& theirs = *b.world;
        if (!world.war().at(0, b.player)) continue;
        const int side = theirs.side_for(0);
        const size_t s = static_cast<size_t>(side);
        if (const int number = hand.peep_under(shown_, theirs, b.shift); number >= 0) {
            const Peep& p = *theirs.peep(number);
            // Its own people and others' intruders; visitors and the player's own are no targets.
            if ((p.resident || (p.side && p.side != side)) && b.shows(p.x) && (by > 0 || p.marked[s])) {
                theirs.mark_peep(number, side, by);
                return true;
            }
        }
        if (!cell || !b.seen.has(segment_of((*cell)[0]))) continue;
        const int x = cell_on_ring((*cell)[0] - b.shift), y = (*cell)[1];
        for (const Muster& m : theirs.musters())
            if (m.side == side && m.deck == deck && m.x == x && m.y == y) {
                theirs.mark_muster(m.number, by);
                return true;
            }
        if (const Room* const room = theirs.room_at(deck, x, y); room && (by > 0 || room->marked[s])) {
            theirs.mark_room(static_cast<size_t>(room - theirs.rooms().data()), side, by);
            return true;
        }
    }
    return false;
}

void StationPlay::press() {
    if (paused_) return;
    left_down_ = true;
    const int x = layout_.ui_x(mouse_x_), y = layout_.ui_y(mouse_y_);
    // A bulkhead's buttons lie over everything in the middle of the picture, panels and windows included.
    const std::vector<std::pair<Rect, Lock>> buttons = hand.door_buttons(world);
    const bool on_door =
        !exterior && !panel.end_shown() &&
        std::any_of(buttons.begin(), buttons.end(), [&](const auto& b) { return b.first.contains(x, y); });
    if (!on_door && panel.press(world, script, x, y)) {
        const MissionPanel::End end = panel.take_end();
        if (end == MissionPanel::End::kNextLevel) choice_ = Choice::kNextMission;
        if (end == MissionPanel::End::kReplay) choice_ = Choice::kRestart;
        if (end == MissionPanel::End::kQuit) choice_ = Choice::kQuitMission;
        if (panel.take_alien_button() && !exterior) roster.toggle(), chart.close(), script.did("osdpeepmanagement");
        if (const std::optional<Deck> wanted = panel.take_deck(); wanted && !exterior) show(*wanted);
        // Assumption: over the middle of the segment, as far from its walls as the camera is.
        if (const std::optional<int> segment = panel.take_segment(); segment && !exterior)
            camera.glide_over((static_cast<float>(*segment) + 0.5f) * kSegmentCellsAlong * kCellSize,
                              camera.position.y);
        redraw();
        return;
    }
    if (exterior) return;
    // On the bio deck a click beside a bulkhead's buttons closes them.
    if (on_bio_deck() && !buttons.empty() && !on_door) hand.cancel(world);
    if (on_bio_deck() && !on_door) {
        // A crate under the pointer goes aboard, else a brush that is out raises.
        const int crate = bio_pointed(world.portables.size(), [&](size_t i) -> std::optional<Vec3> {
            const PortablePlacement& p = world.portables[i];
            if (p.deck != Deck::kBio) return std::nullopt;
            return Vec3{(p.x + 0.5f) * kCellSize, (p.y + 0.5f) * kCellSize, -40};
        });
        if (crate < 0) {
            brushing_ = panel.brush().tool.has_value();
            if (const std::optional<uint8_t> command = stroke()) paint(*command);
        } else if (!world.beam_in(static_cast<size_t>(crate)))
            panel.say(world.buffer.size() >= kBufferSlots ? "general_Patternbufferfull" : "general_Cannotbeamup");
        return;
    }
    if (!on_door && chart.press()) return;
    // The alien panel lies over the list.
    const bool on_alien = hand.peep() >= 0 && alien_window(layout_.ui_width).contains(x, y);
    if (!on_alien && !on_door && roster.press(world)) {
        if (roster.open_tab() == Roster::Tab::kOverview) script.did("managementoverview");
        if (const std::optional<int> other = roster.take_foe_switch())
            script.set_foe(world, *other, !world.war().at(0, *other));
        if (const std::optional<int> number = roster.take_chosen()) hand.show_peep(world, *number);
        if (const std::optional<Walker> who = roster.take_visit()) visit(*who);
        return;
    }
    if (call_fighters(1)) return;
    if (hand.press(shown_, world)) redraw();
    if (!hand.idle()) chart.close();  // for the window that is open now
    if (hand.take_chart()) chart.open(world), roster.close();
    for (const std::string& key : hand.take_notices()) panel.say(key);
    if (const auto numbers = hand.take_shortfall()) panel.note("interface_OpeningFreshSegXYouOnlyHaveY", *numbers);
    tell_script();
}

std::optional<uint8_t> StationPlay::stroke() const {
    if (!brushing_ || !(left_down_ || right_down_) || !panel.brush().tool || !on_bio_deck() ||
        panel.over_hud(layout_.ui_x(mouse_x_), layout_.ui_y(mouse_y_)))
        return std::nullopt;
    if (left_down_ && right_down_) return panel.brush().smooth_command();
    return panel.brush().command(left_down_);
}

void StationPlay::cancel() {
    if (paused_) return;
    right_down_ = true;
    if (panel.cancel(script, layout_.ui_x(mouse_x_), layout_.ui_y(mouse_y_))) return;
    if (on_bio_deck()) {
        if (panel.over_hud(layout_.ui_x(mouse_x_), layout_.ui_y(mouse_y_))) return;
        if (hand.bio_door_press(world, bio_door_at(mouse_x_, mouse_y_))) return;
        // With a tool out the right button lowers, with both buttons it smooths the land.
        if (panel.brush().tool) {
            brushing_ = true;
            if (const std::optional<uint8_t> command = stroke()) paint(*command);
            return;
        }
        // Else a plant under the pointer is marked for harvest, or no longer (the exe, 0x5229B0).
        if (const int plant = plant_near(mouse_x_, mouse_y_); plant >= 0)
            world.mark_harvest(static_cast<size_t>(plant));
        return;
    }
    // Wherever it is pressed: the original has one window open at a time and closes that first (the exe, 0x523440).
    if (chart.is_open()) {
        chart.close();
        return;
    }
    if (hand.peep() < 0 && roster.over()) {
        roster.close();
        return;
    }
    if (call_fighters(-1)) return;
    const bool planned = hand.draft().has_value();
    // Held on the floor this press sets down a muster point (run()).
    mustering_ = hand.idle() ? hand.floor_under(shown_) : std::nullopt;
    mustering_since_ = seconds();
    hand.menu_press(shown_, world);
    tell_script();
    if (planned) redraw();
}

// The camera keeps its height and looks at the peep or droid.
void StationPlay::visit(const Walker& p) {
    show(p.deck);
    const Vec3 ahead = camera.forward();
    const float reach = -camera.position.z / std::max(0.2f, ahead.z);
    camera.glide_over((static_cast<float>(p.x) + 0.5f) * kCellSize - ahead.x * reach,
                      (static_cast<float>(p.y) + 0.5f) * kCellSize - ahead.y * reach);
}

void StationPlay::tell_script() {
    for (const std::string& what : hand.take_actions()) script.did(what);
    script.cursor(hand.cursor(world));
}

// What a plant measures from its foot to its top.
static float plant_height(const Plant& p) {
    return ((p.type & 1) || p.type >= 18 ? 150.0f : 800.0f) * p.size;
}

// ponytail: the pointer finds a plant by its foot or the middle of its height, not by its leaves.
int StationPlay::plant_near(int x, int y) const {
    const int found = bio_near(x, y, world.plants().size() * 2, [&](size_t i) -> std::optional<Vec3> {
        const Plant& p = world.plants()[i / 2];
        return Vec3{(p.x + 0.5f) * kCellSize, (p.y + 0.5f) * kCellSize, i % 2 ? -plant_height(p) / 2 : 0};
    });
    return found < 0 ? -1 : found / 2;
}

const Exterior& StationPlay::bio_view() const {
    if (!bio_view_) bio_view_ = std::make_unique<Exterior>(game_dir_, start);
    return *bio_view_;
}

std::optional<int> StationPlay::bio_door_at(int x, int y) const {
    const int scene_x = layout_.scene_x(x), scene_y = layout_.scene_y(y);
    const Span& own = world.span(Deck::kBio);
    std::optional<float> door;
    int behind = 0;
    for (const bool upper : {false, true}) {
        const float along = static_cast<float>(upper ? own.end_cell() : own.first_cell()) * kCellSize;
        const std::optional<float> distance = bio_view().door_distance(shown_, scene_x, scene_y, along, upper);
        if (distance && (!door || *distance < *door)) door = distance, behind = upper ? own.end() : own.first - 1;
    }
    if (!door) return std::nullopt;
    if (const std::optional<Vec3> land = land_under(scene_x, scene_y); land && distance_ahead(shown_, *land) < *door)
        return std::nullopt;
    const int plant = plant_near(x, y);
    if (plant < 0) return behind;
    const Plant& p = world.plants()[static_cast<size_t>(plant)];
    Vec3 foot{(p.x + 0.5f) * kCellSize, (p.y + 0.5f) * kCellSize, 0};
    foot.z = -ground_height(world.land(), foot.x, foot.y);
    const float ahead = distance_ahead(shown_, foot);
    const auto low = screen_of(shown_, foot), high = screen_of(shown_, {foot.x, foot.y, foot.z - plant_height(p)});
    if (!low || !high || ahead >= *door) return behind;
    // assumption: before a door a plant is hit within a quarter of its height around its middle line, at least so many
    // design pixels, so that the door beside it can be hit as well. The original goes by the leaves.
    constexpr float kLeast = 8;
    const float reach = std::max(kLeast, Camera::kFocal * plant_height(p) / 4 / ahead);
    const float dx = static_cast<float>((*high)[0] - (*low)[0]), dy = static_cast<float>((*high)[1] - (*low)[1]);
    const float px = static_cast<float>(scene_x - (*low)[0]), py = static_cast<float>(scene_y - (*low)[1]);
    const float up = std::max(0.0f, std::min(1.0f, (px * dx + py * dy) / std::max(1.0f, dx * dx + dy * dy)));
    return std::hypot(px - dx * up, py - dy * up) <= reach ? std::nullopt : std::optional<int>(behind);
}

int StationPlay::bio_near(int x, int y, size_t count, const std::function<std::optional<Vec3>(size_t)>& place) const {
    constexpr int kReach = 30;  // design pixels
    int found = -1, nearest = kReach * kReach + 1;
    for (size_t i = 0; i < count; ++i) {
        std::optional<Vec3> at = place(i);
        if (!at) continue;
        at->z -= ground_height(world.land(), at->x, at->y);
        const auto seen = screen_of(shown_, *at);
        if (!seen) continue;
        const int dx = (*seen)[0] - layout_.scene_x(x), dy = (*seen)[1] - layout_.scene_y(y);
        if (dx * dx + dy * dy < nearest) nearest = dx * dx + dy * dy, found = static_cast<int>(i);
    }
    return found;
}

// The ray meets the floor, then the land's height there, a few times over.
std::optional<Vec3> StationPlay::land_under(int x, int y) const {
    float height = 0;
    std::optional<Vec3> at;
    for (int tries = 0; tries < 4; ++tries) {
        at = pick(shown_, x, y, height);
        if (!at) return std::nullopt;
        const int column = cell_of(at->x), row = cell_of(at->y);
        if (row < 0 || row >= kLandRows - 1) return std::nullopt;
        height = kLandRise * world.land().at(column, row).height;
    }
    return at;
}

void StationPlay::paint(uint8_t command) {
    const std::optional<Vec3> at = land_under(layout_.scene_x(mouse_x_), layout_.scene_y(mouse_y_));
    if (at) world.land().command(cell_of(at->x) & (kLandColumns - 1), cell_of(at->y), command);
}

void StationPlay::show(Deck wanted) {
    if (wanted == deck || world.locked(wanted)) return;
    deck = wanted;
    camera.use_bio_limits(deck == Deck::kBio);
    if (deck == Deck::kBio) chart.close();
    // Its drawer takes clicks from now on, whether a picture was drawn or not (the autopilot in the background).
    panel.set_camera(shown_.position.x, deck);
    hand.show(deck);
    redraw();
}

void StationPlay::key(char c) {
    if (paused_) return;
    // The manual: 1 for the engineering deck, 2 for the entertainment deck.
    if (c == '1' || c == '2') show(c == '1' ? Deck::kSub : Deck::kMid);
    if (c == 'r') hand.rotate();
    if (c == 'u') hand.unpack(world);
    tell_script();
}

CameraInput StationPlay::read(Window& window) {
    if (chart.over() && wheel) chart.scroll(wheel), wheel = 0;
    if (roster.over() && wheel) roster.scroll(world, -wheel), wheel = 0;
    const int slide = panel.held() == MissionPanel::Hold::kSlider ? panel.slide() : 0;
    CameraInput in;
    if (keys) {
        in = *keys;
        in.up = in.up || slide > 0, in.down = in.down || slide < 0;
        return in;
    }
    in.wheel = wheel;
    wheel = 0;
    if (!window.in_front()) {
        looking_ = false;
        release();
        return in;
    }
    in.forward = window.held(HeldKey::kUp);
    in.back = window.held(HeldKey::kDown);
    in.left = window.held(HeldKey::kLeft);
    in.right = window.held(HeldKey::kRight);
    in.up = window.held(HeldKey::kInsert) || slide > 0;
    in.down = window.held(HeldKey::kDelete) || slide < 0;

    const Pointer p = window.pointer();
    if (window.held(HeldKey::kLook) || panel.held() == MissionPanel::Hold::kBall) {
        // The pointer stays where it was; its travel turns the view.
        if (looking_) {
            in.look_x = static_cast<float>(p.x - anchor_.x) / layout_.scale;
            in.look_y = static_cast<float>(p.y - anchor_.y) / layout_.scale;
            window.set_pointer(anchor_);
        } else {
            anchor_ = p;
        }
        looking_ = true;
        return in;
    }
    looking_ = false;
    const WindowSize client = window.client_size();
    if (p.x >= 0 && p.y >= 0 && p.x < client.w && p.y < client.h) {
        // Only the outermost pixels of the original's 640x480 scroll; here those of the window, one design pixel wide.
        const float edge = layout_.scale;
        in.left = in.left || p.x < 2 * edge;
        in.right = in.right || p.x >= client.w - edge;
        in.forward = in.forward || p.y < 2 * edge;
        in.back = in.back || p.y >= client.h - edge;
    }
    return in;
}

}  // namespace startopia
