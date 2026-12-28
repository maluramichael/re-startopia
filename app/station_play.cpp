#include "station_play.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

#include <re/log.h>

#include "core/bytes.h"
#include "formats/dds.h"
#include "formats/tga.h"
#include "world/projection.h"
#include "world/save.h"
#include "world/soundscape.h"

namespace startopia {
namespace {

// The original's TOOLTIP_DELAY.
constexpr double kTooltipSeconds = 0.5;

MissionStart without_crates(MissionStart start) {
    start.portables.clear();
    return start;
}

template <class T>
void append(std::vector<T>& to, const std::vector<T>& more) {
    to.insert(to.end(), more.begin(), more.end());
}

// A mission has no rules to choose.
ScriptOptions options_of(int number, const SandboxSettings& rules) {
    return number == kSandboxMission ? rules.options() : ScriptOptions{};
}

// STARTOPIA_SEED lays the floor as in an earlier run, which the autopilot names at its start.
uint32_t fresh_seed() {
    const char* asked = std::getenv("STARTOPIA_SEED");
    return static_cast<uint32_t>(asked ? std::strtoull(asked, nullptr, 10) : clock_now() / 1000000);
}

}  // namespace

StationPlay::StationPlay(const std::string& game_dir, int number, bool outside, const std::string& language,
                         std::optional<uint32_t> seed, const SandboxSettings& rules)
    : mission(number),
      level_seed(seed ? *seed : fresh_seed()),
      sandbox(rules),
      start(without_crates(load_mission(game_dir, number, options_of(number, rules)))),
      world(game_dir, number, start, level_seed),
      script(game_dir, number, options_of(number, rules)),
      scene(game_dir, start, level_seed),
      hand(game_dir, language),
      panel(game_dir, language),
      roster(game_dir, language, hand.applications()),
      game_dir_(game_dir) {
    if (outside) {
        exterior = std::make_unique<Exterior>(game_dir, start);
        camera.go_outside();
    }
    before_ = shown_ = camera;
    white_ = Image(1, 1);
    white_.at(0, 0) = 0xFFFFFFFFu;
    green_ = Image(1, 1);
    green_.at(0, 0) = 0xFF00D000u;
    cursor_ = decode_tga(read_file(game_dir + "/data/cursors/mouse.tga"));
    const Image reticle = decode_dds(read_file(game_dir + "/data/papalmagnet/32attack.tga.ddt"));
    // The exe, 0x753B34: with one call the reticle is half as bright, with two three quarters. Layers take their
    // colours premultiplied by alpha.
    for (size_t i = 0; i < reticles_.size(); ++i) {
        reticles_[i] = reticle;
        for (uint32_t& p : reticles_[i].px) {
            const uint32_t a = (p >> 24) * (2 + static_cast<uint32_t>(i)) / 4;
            p = a << 24 | ((p >> 16 & 255) * a / 255 << 16) | ((p >> 8 & 255) * a / 255 << 8) | ((p & 255) * a / 255);
        }
    }
    const Image numbers = decode_dds(read_file(game_dir + "/data/papalmagnet/numbers.tga.ddt"));  // 4 x 4 of 32
    for (int n = 0; n < 10; ++n) {
        // Only the columns the glyph covers, so that it can be centred.
        const int left = n % 4 * 32, top = n / 4 * 32;
        int first = 32, last = 0;
        for (int y = 0; y < 32; ++y)
            for (int x = 0; x < 32; ++x)
                if (numbers.at(left + x, top + y) >> 24 > 64) first = std::min(first, x), last = std::max(last, x + 1);
        Image& digit = digits_[static_cast<size_t>(n)] = Image(std::max(1, last - first), 32);
        for (int y = 0; y < digit.h; ++y)
            for (int x = 0; x < last - first; ++x) digit.at(x, y) = numbers.at(left + first + x, top + y);
    }
}

void StationPlay::archive(Archive& a) {
    world.archive(a);
    script.archive(a);
    panel.archive(a);
    camera.archive(a);
    a(deck);
    double now = seconds();
    a(now, ticks_);
    if (!a.loading()) return;
    since_ = clock_now() - static_cast<long long>(now * kClockRate);
    before_ = shown_ = camera;
    hand.show(deck);
    redraw();
}

Bytes StationPlay::save() {
    Bytes state;
    Archive a(state);
    archive(a);
    return seal_save({mission, level_seed, sandbox}, state);
}

std::unique_ptr<StationPlay> StationPlay::load(const std::string& game_dir, const Bytes& file,
                                               const std::string& language) {
    Bytes state;
    const SaveHeader header = open_save(file, state);
    auto play =
        std::make_unique<StationPlay>(game_dir, header.mission, false, language, header.level_seed, header.sandbox);
    Reader in(state);
    Archive a(in);
    play->archive(a);
    if (!in.done()) a.fail("longer than its state");
    return play;
}

double StationPlay::seconds() const {
    if (clock) return *clock;
    return static_cast<double>((paused_ ? paused_ : clock_now()) - since_) / kClockRate;
}

void StationPlay::release_clock() {
    keys.reset();
    if (!clock) return;
    since_ = clock_now() - static_cast<long long>(*clock * kClockRate);
    clock.reset();
}

void StationPlay::escape() {
    if (paused_) {
        since_ += clock_now() - paused_;
        paused_ = 0;
    } else {
        paused_ = clock_now();
        wheel = 0;
        looking_ = false;
        release();
        release_cancel();
    }
}

bool StationPlay::over_interface(const std::vector<Layer>& layers) const {
    return std::any_of(layers.begin(), layers.end(), [&](const Layer& layer) {
        const re::ViewRect& r = layer.dst;
        const int x = mouse_x_ - r.x, y = mouse_y_ - r.y;
        return x >= 0 && y >= 0 && x < r.w && y < r.h &&
               layer.image->at(x * layer.image->w / r.w, y * layer.image->h / r.h) >> 24 > 1;
    });
}

void StationPlay::settle(double seconds) {
    // One tick behind the clock: the camera of the tick before and the one now, the share of the way by the time.
    shown_ = Camera::between(before_, camera,
                             static_cast<float>(std::max(
                                 0.0, std::min(1.0, seconds * Camera::kTicksPerSecond - static_cast<double>(ticks_)))));
    shown_.position = shown_.position + shake_.offset();
    panel.update(script, seconds);
    panel.set_camera(shown_.position.x, deck);
}

std::vector<std::string> StationPlay::take_sounds() {
    std::vector<std::string> out = panel.take_sounds();
    out.insert(out.end(), sounds_.begin(), sounds_.end());
    sounds_.clear();
    for (const std::vector<std::string>& more : {hand.take_sounds(), roster.take_sounds()})
        out.insert(out.end(), more.begin(), more.end());
    return out;
}

Frame StationPlay::view(double seconds, bool opening) {
    settle(seconds);
    Frame out;
    out.scale = layout_.scale, out.x = layout_.x, out.y = layout_.y;
    const bool bio = on_bio_deck();
    if (bio && !bio_view_) bio_view_ = std::make_unique<Exterior>(game_dir_, start);
    if (!exterior && !bio && !panel.end_shown()) {
        roster.draw(world, out.layers);
        hand.draw(world, out.layers);
    }
    if (!exterior && !bio && !panel.end_shown()) draw_targets(out.layers);
    panel.draw(world, script, out.layers);
    if (!exterior && !panel.end_shown()) hand.draw_door(world, out.layers);  // over the panels, as it takes the click
    if (!exterior && !panel.end_shown()) draw_pointer(out.layers);
    if (exterior) {
        out.triangles = exterior->view(shown_, seconds);
    } else if (bio) {
        out.triangles = bio_view_->view(shown_, seconds, &world.land());
        // What stands on the land: plants, crates and whoever is there.
        const double into = seconds * World::kRoundsPerSecond - world.round();
        const float share = static_cast<float>(std::max(0.0, std::min(1.0, into)));
        scene.ground(&world.land());
        if (stale_ || built_ != deck) build();
        scene.plant(plant_poses(world, share));
        scene.shrine(world.temple());
        scene.unpack({}), scene.guard({}), scene.analyse({}), scene.treat({}), scene.range({}), scene.dance({});
        scene.steam({}, 0);
        scene.sky(sky(world, share));
        std::vector<Figure> walking = figures(world, share, Deck::kBio);
        const std::vector<Beyond> others = beyond();
        for (const Beyond& b : others) add_figures(walking, b, share);
        const std::vector<Triangle> stands = scene.view(shown_, seconds, opening, {}, walking);
        out.triangles.insert(out.triangles.end(), stands.begin(), stands.end());
        std::vector<std::string> name;
        if (pointed_ && !paused_ && !panel.end_shown())
            for (const std::string& key : {panel.hint(), hand.hint(world)})
                if (name.empty() && !key.empty()) name = {key};
        draw_hover(name, seconds, out.layers);
    } else {
        const double into = seconds * World::kRoundsPerSecond - world.round();
        if (stale_ || built_ != deck) build();
        scene.slide(world.span(deck).opened, world.span(deck).forced);
        const float share = static_cast<float>(std::max(0.0, std::min(1.0, into)));
        scene.work(recyclers(world, share));
        scene.treat(medidroids(world, share, deck));
        scene.sort(cargo_holds(world, share, deck));
        scene.unpack(crate_poses(world, share, deck));
        // With what the neighbours have behind broken bulkheads.
        std::vector<Figure> walking = figures(world, share, deck);
        std::vector<Occupancy> occupied = occupancies(world, share, deck);
        std::vector<DiscoPose> dancing = discos(world, share, deck);
        std::vector<Rise> raised = rises(world, deck);
        SecurityPose guarded = security(world, share, deck);
        std::vector<Vec3> steams = counter_steams(world, deck);
        for (const Beyond& b : beyond()) {
            add_figures(walking, b, share);
            const float along = static_cast<float>(b.shift) * kCellSize;
            for (Occupancy o : occupancies(*b.world, share, deck)) o.x += b.shift, occupied.push_back(o);
            for (Rise r : rises(*b.world, deck)) r.x += b.shift, raised.push_back(r);
            for (DiscoPose d : discos(*b.world, share, deck)) {
                for (Vec3& at : d.at) at.x += along;
                for (Vec3& spot : d.spot) spot.x += along;
                d.floor.x += b.shift;
                dancing.push_back(d);
            }
            SecurityPose theirs = security(*b.world, share, deck);
            for (SecurityPose::Cell& c : theirs.cells) c.piece.x += b.shift;
            for (SecurityPose::Field& f : theirs.fields) f.x += b.shift;
            for (SecurityPose::Shot& s : theirs.shots) s.from.x += along, s.to.x += along;
            for (SecurityPose::Blast& blast : theirs.blasts) blast.at.x += along;
            for (SecurityPose::Razed& r : theirs.razed) r.at.x += along;
            for (Vec3 s : counter_steams(*b.world, deck)) s.x += along, steams.push_back(s);
            append(guarded.cells, theirs.cells);
            append(guarded.fields, theirs.fields);
            append(guarded.shots, theirs.shots);
            append(guarded.blasts, theirs.blasts);
            append(guarded.razed, theirs.razed);
        }
        const Span& own = world.span(deck);
        for (int side = 0; side < 2; ++side)
            // Sparks only where it was broken, not where friends unlocked it.
            if (own.broken >> side & 1 &&
                world.war().breached >> world.bulkhead(deck, side ? own.end() : own.first - 1) & 1)
                guarded.forced.push_back({static_cast<float>(side ? own.end_cell() : own.first_cell()) * kCellSize,
                                          own.forced[static_cast<size_t>(side)],
                                          static_cast<float>(world.round()) + share});
        scene.occupy(std::move(occupied));
        scene.dance(std::move(dancing));
        scene.raise(std::move(raised));
        scene.guard(std::move(guarded));
        scene.steam(std::move(steams), static_cast<float>(world.round()) + share);
        scene.sky({});
        std::vector<AnalyserPose> lit = analysers(world, share, deck);
        for (AnalyserPose& a : lit) a.name = hand.tech_title(a.name);
        scene.analyse(std::move(lit));
        const std::vector<Ghost> ghosts = hand.ghosts(shown_, world);
        scene.range(range_rings(world, ghosts, deck));
        // Label and marks are for the pointer over the station, not over a panel or a blueprint.
        std::optional<Aim> aim;
        if (pointed_ && !paused_ && ghosts.empty() && !over_interface(out.layers))
            aim = Aim{static_cast<float>(layout_.scene_x(mouse_x_)), static_cast<float>(layout_.scene_y(mouse_y_)),
                      true, std::nullopt};
        out.triangles =
            scene.view(shown_, seconds, opening, ghosts, walking, world.price_tags(), aim ? &*aim : nullptr);
        std::vector<std::string> name = aim && aim->thing ? aim->thing->keys : std::vector<std::string>();
        if (pointed_ && !paused_ && !panel.end_shown())
            for (const std::string& key : {panel.hint(), hand.hint(world), roster.hint(world)})
                if (name.empty() && !key.empty()) name = {key};
        draw_hover(name, seconds, out.layers);
    }
    if (pointed_) {
        const re::ViewRect at = layout_.place({0, 0, cursor_.w, cursor_.h});
        out.layers.push_back({&cursor_, {mouse_x_, mouse_y_, at.w, at.h}});
    }
    return out;
}

float StationPlay::room_loop_volume(const std::string& type) const {
    float out = 0;
    if (exterior || on_bio_deck()) return out;
    for (const Room& room : world.rooms())
        if (room.at.type == type && room.at.deck == deck && room.working())
            out = std::max(
                out, room_volume(camera, room.at.x + room.size.along / 2.0f, room.at.y + room.size.across / 2.0f));
    return out;
}

std::vector<StationPlay::Beyond> StationPlay::beyond() {
    std::vector<Beyond> out;
    const Span& own = world.span(deck);
    int left = kGridSegments - own.count;  // the ring has no more
    for (int side = 0; side < 2; ++side) {
        if (!(own.broken >> side & 1)) continue;
        const int n = side ? own.end() : own.first - 1;
        const int player = world.neighbour(deck, n);
        if (player < 1 || player >= script.players()) continue;
        World& theirs = script.part(player);
        const int there = theirs.segment_numbered(world.first_segment() + n);
        const Span& part = theirs.span(deck);
        if (!part.has(there)) continue;
        const int count = std::min(left, side ? part.end() - there : there - part.first + 1);
        left -= count;
        out.push_back({player, &theirs, (n - there) * kSegmentCellsAlong, {side ? n : n - count + 1, count}});
    }
    return out;
}

int StationPlay::revision() {
    int out = world.revision();
    for (const Beyond& b : beyond()) out += b.world->revision();
    return out;
}

void StationPlay::add_figures(std::vector<Figure>& out, const Beyond& b, float share) const {
    const int ours = b.world->side_for(0);
    for (Figure f : figures(*b.world, share, deck)) {
        f.position.x += static_cast<float>(b.shift) * kCellSize;
        if (!b.seen.has(segment_of(static_cast<int>(std::floor(f.position.x / kCellSize))))) continue;
        // The logos by the player's numbers.
        if (f.badge > 0) f.side = f.side == 0 ? b.player : f.side == ours ? 0 : f.side;
        out.push_back(std::move(f));
    }
}

void StationPlay::draw_hover(const std::vector<std::string>& name, double seconds, std::vector<Layer>& out) {
    if (name != hovered_) hovered_ = name, hovered_since_ = seconds;
    if (!name.empty() && seconds - hovered_since_ >= kTooltipSeconds)
        panel.draw_label(name, layout_.ui_x(mouse_x_), layout_.ui_y(mouse_y_), out);
}

// The original's white line from the tutorial panel to what it speaks of: down, across, down.
void StationPlay::draw_pointer(std::vector<Layer>& out) {
    const std::optional<Tutorial>& tutorial = script.tutorial();
    if (!tutorial) return;
    const Tutorial& t = *tutorial;
    std::optional<std::array<int, 2>> to;  // window pixels
    const auto at_rect = [&](const Rect& r) {
        const re::ViewRect v = layout_.place(r);
        to = std::array<int, 2>{v.x + v.w / 2, v.y + v.h / 2};
    };
    std::optional<Rect> button;
    if (t.what == "opencratebutton") button = hand.crate_icon(world);
    if (t.what == "roompanelokbutton") button = hand.accept_button(world);
    if (t.what == "addfurniturebutton") button = hand.edit_button(world);
    if (t.what == "segmentdoor") button = hand.door_button();
    if (t.what == "managementoverview" && roster.is_open()) button = roster.tab(Roster::Tab::kOverview);
    if (!button) button = panel.widget(t.what);
    // A point on the deck in view.
    const auto at_grid = [&](float x, float y, float height) {
        if (const auto seen = screen_of(shown_, {x * kCellSize, y * kCellSize, -height}))
            to = std::array<int, 2>{static_cast<int>(layout_.x + (*seen)[0] * layout_.scale),
                                    static_cast<int>(layout_.y + (*seen)[1] * layout_.scale)};
    };
    if (button) {
        at_rect(*button);
    } else if (t.what == "segmentdoor") {
        // The bulkhead that has a button: to be bought, or at war broken open.
        const Span& own = world.span(deck);
        if (!world.locks(deck, own.end()).empty())
            at_grid(static_cast<float>(own.end_cell()), kSegmentCellsAcross / 2.0f, 100);
        else if (!world.locks(deck, own.first - 1).empty())
            at_grid(static_cast<float>(own.first_cell()), kSegmentCellsAcross / 2.0f, 100);
    } else if (t.what.compare(0, 9, "findroom ") == 0) {
        for (const Room& room : world.rooms()) {
            if (room.at.deck != deck || room.at.type != t.what.substr(9)) continue;
            at_grid(room.at.x + room.size.along / 2.0f, room.at.y + room.size.across / 2.0f, 0);
            break;
        }
    } else if (t.what.compare(0, 9, "findpeep ") == 0) {
        for (const Peep& p : world.peeps()) {
            if (p.deck != deck || p.race != t.what.substr(9)) continue;
            at_grid(p.x + 0.5f, p.y + 0.5f, 100);
            break;
        }
    } else if (t.what.compare(0, 13, "findportable ") == 0) {
        for (const PortablePlacement& p : world.portables) {
            const std::string name = p.type + " " + (p.content.empty() ? "" : p.content + " ");
            if (p.deck != deck || name.compare(0, t.what.size() - 12, t.what.substr(13) + " ") != 0) continue;
            at_grid(p.x + 0.5f, p.y + 0.5f, 100);
            break;
        }
    }
    if (!to) return;
    const re::ViewRect from = layout_.place(panel.tutorial_window());
    const int x0 = from.x + from.w / 2, y0 = from.y + from.h, x1 = (*to)[0], y1 = (*to)[1];
    const int w = std::max(2, static_cast<int>(layout_.ui * 3));
    if (y1 > y0) {
        const int y = (y0 + y1) / 2;
        out.push_back({&white_, {x0, y0, w, y - y0}});
        out.push_back({&white_, {std::min(x0, x1), y, std::abs(x1 - x0) + w, w}});
        out.push_back({&white_, {x1, y, w, y1 - y}});
    } else if (x1 < from.x) {
        // Beside the panel, as to the drawer: across, up, across.
        const int side = from.y + from.h / 2, x = (from.x + x1) / 2;
        out.push_back({&white_, {x, side, from.x - x, w}});
        out.push_back({&white_, {x, std::min(side, y1), w, std::abs(side - y1) + w}});
        out.push_back({&white_, {x1, y1, x - x1, w}});
    } else {
        return;  // behind the panel
    }
    if (!button) return;
    // A green frame around the button, thick and thin again every two seconds.
    const re::ViewRect on = layout_.place({button->x - 4, button->y - 4, button->w + 8, button->h + 8});
    const double swing = std::abs(std::fmod(this->seconds(), 2.0) - 1);
    const int thick = w + static_cast<int>(swing * std::max(0, std::min(on.w, on.h) / 2 - w));
    out.push_back({&green_, {on.x, on.y, on.w, thick}});
    out.push_back({&green_, {on.x, on.y + on.h - thick, on.w, thick}});
    out.push_back({&green_, {on.x, on.y + thick, thick, on.h - 2 * thick}});
    out.push_back({&green_, {on.x + on.w - thick, on.y + thick, thick, on.h - 2 * thick}});
}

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
        const int x = (*cell)[0] - b.shift, y = (*cell)[1];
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

// The exe, 0x6A4520: a reticle over every target, the larger and brighter the more fighters are called to it, with the
// number of those that have gone for it. It hangs 2 x ATTACKSPRITE_SIZE (100) over the higher of the target and
// ATTACKSPRITE_HEIGHT (256).
void StationPlay::draw_targets(std::vector<Layer>& out) {
    const auto reticle = [&](const World& of, int ours, float x, float y, float height, int calls, Peep::Job job,
                             int target) {
        const Vec3 middle{x * kCellSize, y * kCellSize, -(std::max(height, 256.0f) + 200)};
        const int at_most = std::min(calls, 9);
        const float half = 70 + 100.0f / 30 * static_cast<float>(at_most);
        const auto seen = screen_of(shown_, middle), edge = screen_of(shown_, middle + shown_.right() * half);
        if (!seen || !edge) return;
        const float px = layout_.x + (*seen)[0] * layout_.scale, py = layout_.y + (*seen)[1] * layout_.scale;
        const float r =
            std::hypot(static_cast<float>((*edge)[0] - (*seen)[0]), static_cast<float>((*edge)[1] - (*seen)[1])) *
            layout_.scale;
        const float unit = r / 32;  // of the picture's 64
        const auto put = [&](const Image& image, float left, float top, float w, float h) {
            out.push_back({&image,
                           {static_cast<int>(px + left * unit), static_cast<int>(py + top * unit),
                            static_cast<int>(w * unit), static_cast<int>(h * unit)}});
        };
        put(reticles_[static_cast<size_t>(std::clamp(at_most, 1, 3) - 1)], -32, -32, 64, 64);
        const int there = static_cast<int>(std::count_if(of.peeps().begin(), of.peeps().end(), [&](const Peep& p) {
            return p.side == ours && p.job == job && p.target == target;
        }));
        // The digits are drawn three quarters of their size.
        const auto digit = [&](int n, float middle_x) {
            const Image& image = digits_[static_cast<size_t>(n)];
            const float w = static_cast<float>(image.w) * 0.75f;
            put(image, middle_x - w / 2, -12, w, 24);
        };
        if (there > 9) digit(there / 10 % 10, -6), digit(there % 10, 6);
        if (there > 0 && there < 10) digit(there, 0);
    };
    // What the player's fighters are set on in a station: side is what they are there.
    const auto targets = [&](const World& of, int side, int shift, const std::function<bool(int)>& shows) {
        const size_t s = static_cast<size_t>(side);
        const float along = static_cast<float>(shift);
        for (const Peep& p : of.peeps())
            if (p.deck == deck && p.marked[s] && (p.side != side || p.spy) && shows(p.x) && !hidden(of, p))
                reticle(of, side, along + p.x + 0.5f, p.y + 0.5f, static_cast<float>(peep_size(p.race).height),
                        p.marked[s], Peep::Job::kAttack, p.number);
        for (const Muster& m : of.musters())
            if (m.deck == deck && m.side == side)  // one nobody is called to shows the smallest and faintest
                reticle(of, side, along + m.x + 0.5f, m.y + 0.5f, 0, m.marks, Peep::Job::kMuster, m.number);
        for (size_t i = 0; i < of.rooms().size(); ++i) {
            const Room& r = of.rooms()[i];
            if (r.at.deck == deck && r.marked[s] && r.built() && r.wear < kWearMost && shows(r.at.x))
                reticle(of, side, along + r.at.x + r.size.along / 2.0f, r.at.y + r.size.across / 2.0f, 0, r.marked[s],
                        Peep::Job::kSmash, static_cast<int>(i));
        }
    };
    targets(world, 0, 0, [](int) { return true; });
    for (const Beyond& b : beyond())
        targets(*b.world, b.world->side_for(0), b.shift, [&](int x) { return b.shows(x); });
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
        if (panel.take_alien_button() && !exterior) roster.toggle(), script.did("osdpeepmanagement");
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
        if (hand.bio_door_press(shown_, world)) return;
        // With a tool out the right button lowers, with both buttons it smooths the land.
        if (panel.brush().tool) {
            brushing_ = true;
            if (const std::optional<uint8_t> command = stroke()) paint(*command);
            return;
        }
        // Else a plant under the pointer is marked for harvest, or no longer (the exe, 0x5229B0).
        // ponytail: the pointer finds a plant by its foot or the middle of its height, not by its leaves.
        const int plant = bio_pointed(world.plants().size() * 2, [&](size_t i) -> std::optional<Vec3> {
            const Plant& p = world.plants()[i / 2];
            const float tall = (p.type & 1) || p.type >= 18 ? 150.0f : 800.0f;
            return Vec3{(p.x + 0.5f) * kCellSize, (p.y + 0.5f) * kCellSize, i % 2 ? -tall * p.size / 2 : 0};
        });
        if (plant >= 0) world.mark_harvest(static_cast<size_t>(plant / 2));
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

bool StationPlay::merchant_docked() const {
    const std::optional<Trade>& trade = script.trade();
    return trade && trade->merchant;
}

void StationPlay::tell_script() {
    for (const std::string& what : hand.take_actions()) script.did(what);
    script.cursor(hand.cursor(world));
}

void StationPlay::redraw() {
    drawn_ = revision();
    docked_ = merchant_docked();
    hand.docked(docked_);
    stale_ = true;  // put together when a picture is asked for: every click on a panel comes here
    camera.max_x = world.span(deck).end_cell() * kCellSize - 356;
    camera.min_x = world.span(deck).first_cell() * kCellSize + 512;
}

void StationPlay::build() {
    stale_ = false;
    built_ = deck;
    std::vector<RoomPlacement> rooms = hand.rooms(world);
    std::vector<PortablePlacement> crates = world.portables;
    std::vector<Litter> litter = world.litter();
    Span span = world.span(deck);
    for (const Beyond& b : beyond()) {
        for (const Room& r : b.world->rooms()) {
            if (!b.shows(r.at.x + r.size.along / 2)) continue;
            rooms.push_back(r.at);
            rooms.back().x += b.shift;
            for (Fitting& piece : rooms.back().fittings) piece.x += b.shift;
        }
        for (PortablePlacement p : b.world->portables)
            if (b.shows(p.x)) p.x += b.shift, crates.push_back(std::move(p));
        for (Litter l : b.world->litter())
            if (b.shows(l.x)) l.x += b.shift, litter.push_back(l);
        span.first = std::min(span.first, b.seen.first);
        span.count += b.seen.count;
    }
    scene.place(rooms, crates, litter, span, docked_, deck, world.span(deck));
}

int StationPlay::bio_pointed(size_t count, const std::function<std::optional<Vec3>(size_t)>& place) const {
    constexpr int kReach = 30;  // design pixels
    int found = -1, nearest = kReach * kReach + 1;
    for (size_t i = 0; i < count; ++i) {
        std::optional<Vec3> at = place(i);
        if (!at) continue;
        at->z -= ground_height(world.land(), at->x, at->y);
        const auto seen = screen_of(shown_, *at);
        if (!seen) continue;
        const int dx = (*seen)[0] - layout_.scene_x(mouse_x_), dy = (*seen)[1] - layout_.scene_y(mouse_y_);
        if (dx * dx + dy * dy < nearest) nearest = dx * dx + dy * dy, found = static_cast<int>(i);
    }
    return found;
}

// The spot of the land under the pointer: the ray meets the floor, then the land's height there, a few times over.
void StationPlay::paint(uint8_t command) {
    const int x = layout_.scene_x(mouse_x_), y = layout_.scene_y(mouse_y_);
    float height = 0;
    for (int tries = 0; tries < 4; ++tries) {
        const std::optional<Vec3> at = pick(shown_, x, y, height);
        if (!at) return;
        const int column = static_cast<int>(std::floor(at->x / 256)), row = static_cast<int>(std::floor(at->y / 256));
        if (row < 0 || row >= kLandRows - 1) return;
        height = kLandRise * world.land().at(column, row).height;
        if (tries == 3) world.land().command(column & (kLandColumns - 1), row, command);
    }
}

void StationPlay::show(Deck wanted) {
    if (wanted == deck || world.locked(wanted)) return;
    deck = wanted;
    camera.use_bio_limits(deck == Deck::kBio);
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

// The exe, 0x412040: from the middle of the segment, or from below the camera when the whole station quakes.
void StationPlay::feel_quake() {
    const Quake& quake = world.last_quake();
    if (exterior || quake.round != world.round() || quake.deck.value_or(deck) != deck) return;
    const int segment = quake.segment.value_or(segment_of(static_cast<int>(std::floor(camera.position.x / kCellSize))));
    constexpr int kMiddleAlong = kSegmentCellsAlong / 2, kMiddleAcross = kSegmentCellsAcross / 2;
    const Vec3 middle{(static_cast<float>(segment * kSegmentCellsAlong + kMiddleAlong) + 0.5f) * kCellSize,
                      (static_cast<float>(kMiddleAcross) + 0.5f) * kCellSize, 0};
    shake_.start(middle, camera.position, quake.segment ? 0.75f : 1.0f);
}

// The exe, 0x411250: a meteor is heard when it goes off.
void StationPlay::hear_meteors() {
    for (const Blast& b : world.blasts())
        if (b.meteor && b.round == world.round() && b.deck == deck && !exterior)
            sounds_.push_back("data/sfx/hi/sfx/explomulti2.TFA");
}

void StationPlay::run(Window& window) {
    if (paused_) return;
    const double now = seconds();
    // As the original: it catches up with the clock, at most ten rounds per picture.
    const long long rounds = static_cast<long long>(now * World::kRoundsPerSecond);
    for (int n = 0; n < 10 && world.round() < rounds; ++n) world.step(), script.step(world), feel_round();
    // The script may take the deck in view away (the bio deck's tutorial): then the first one that is left.
    for (const Deck open : {Deck::kBio, Deck::kMid, Deck::kSub})
        if (world.locked(deck)) show(open);
    const std::optional<std::array<int, 5>> look = script.take_camera();
    if (look && !exterior) show(Deck::kSub), camera.glide_to(*look);  // a point of the sub deck
    world.hold_open(hand.open_crate(world));
    // The exe, 0x51F060: the right button held for COMBAT_MUSTER_HOLDDOWN, a second, on the same cell.
    if (mustering_ && (!window.held(HeldKey::kCancel) || hand.floor_under(shown_) != mustering_)) mustering_.reset();
    if (mustering_ && now - mustering_since_ >= 1) {
        bool placed = world.place_muster(0, deck, (*mustering_)[0], (*mustering_)[1]);
        for (const Beyond& b : beyond())
            if (!placed && world.war().at(0, b.player) && b.seen.has(segment_of((*mustering_)[0])))
                placed =
                    b.world->place_muster(b.world->side_for(0), deck, (*mustering_)[0] - b.shift, (*mustering_)[1]);
        if (placed) {
            if (!hand.idle()) hand.menu_press(shown_, world);  // what the press has opened goes again
            redraw();
        }
        mustering_.reset();
    }
    // The window reports no release of the right button.
    if (right_down_ && !window.held(HeldKey::kCancel)) release_cancel();
    // What the scuzzers did.
    if (revision() != drawn_ || docked_ != merchant_docked()) redraw();
    const long long due = static_cast<long long>(now * Camera::kTicksPerSecond);
    // After a stall the camera does not race.
    ticks_ = std::max(ticks_, due - 10);
    for (; ticks_ < due; ++ticks_) {
        before_ = camera;
        camera.tick(read(window));
        shake_.tick();
        if (const std::optional<uint8_t> command = stroke()) paint(*command);
    }
}

}  // namespace startopia
