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

MissionStart without_crates(MissionStart start) {
    start.portables.clear();
    return start;
}

template <class T>
void append(std::vector<T>& to, const std::vector<T>& more) {
    to.insert(to.end(), more.begin(), more.end());
}

// What moves in the rooms of a deck: the station's own, and what the neighbours have behind broken bulkheads, moved
// along to where it is seen.
struct RoomPoses {
    RoomPoses(const World& world, float share, Deck deck)
        : occupied(occupancies(world, share, deck)),
          dancing(discos(world, share, deck)),
          shows(holosuites(world, share, deck)),
          creatures(orophuxes(world, share, deck)),
          wheels(casinos(world, share, deck)),
          doors(door_poses(world, share, deck)),
          raised(rises(world, deck)),
          guarded(security(world, share, deck)),
          steams(counter_steams(world, deck)),
          water(fountains(world, share, deck)) {}

    // shift: cells from the neighbour's x to the player's.
    void add(const World& theirs, float share, Deck deck, int shift) {
        const float along = static_cast<float>(shift) * kCellSize;
        for (Occupancy o : occupancies(theirs, share, deck)) o.x = cell_on_ring(o.x + shift), occupied.push_back(o);
        for (HoloPose h : holosuites(theirs, share, deck))
            h.x = cell_on_ring(h.x + shift), shows.push_back(std::move(h));
        for (OrophuxPose o : orophuxes(theirs, share, deck)) o.x = cell_on_ring(o.x + shift), creatures.push_back(o);
        for (CasinoPose c : casinos(theirs, share, deck)) c.x = cell_on_ring(c.x + shift), wheels.push_back(c);
        for (DoorPose d : door_poses(theirs, share, deck)) d.x = cell_on_ring(d.x + shift), doors.push_back(d);
        for (Rise r : rises(theirs, deck)) r.x = cell_on_ring(r.x + shift), raised.push_back(r);
        for (DiscoPose d : discos(theirs, share, deck)) {
            for (Vec3& at : d.at) at.x += along;
            d.floor.x = cell_on_ring(d.floor.x + shift);
            dancing.push_back(d);
        }
        SecurityPose their_security = security(theirs, share, deck);
        for (SecurityPose::Cell& c : their_security.cells) c.piece.x = cell_on_ring(c.piece.x + shift);
        for (SecurityPose::Field& f : their_security.fields) f.x = cell_on_ring(f.x + shift);
        for (SecurityPose::Shot& s : their_security.shots) s.from.x += along, s.to.x += along;
        for (SecurityPose::Blast& blast : their_security.blasts) blast.at.x += along;
        for (SecurityPose::Razed& r : their_security.razed) r.at.x += along;
        for (CounterSteam s : counter_steams(theirs, deck)) s.at.x += along, steams.push_back(s);
        for (FountainPose f : fountains(theirs, share, deck)) f.foot.x += along, water.push_back(f);
        append(guarded.cells, their_security.cells);
        append(guarded.fields, their_security.fields);
        append(guarded.shots, their_security.shots);
        append(guarded.blasts, their_security.blasts);
        append(guarded.razed, their_security.razed);
    }

    std::vector<Occupancy> occupied;
    std::vector<DiscoPose> dancing;
    std::vector<HoloPose> shows;
    std::vector<OrophuxPose> creatures;
    std::vector<CasinoPose> wheels;
    std::vector<DoorPose> doors;
    std::vector<Rise> raised;
    SecurityPose guarded;
    std::vector<CounterSteam> steams;
    std::vector<FountainPose> water;
};

// A mission has no rules to choose.
ScriptOptions options_of(int number, const SandboxSettings& rules) {
    return number == kSandboxMission ? rules.options() : ScriptOptions{};
}

// How loud what happens in a room is.
float volume_of(const Camera& camera, const Room& room) {
    return room_volume(camera, room.at.x + room.size.along / 2.0f, room.at.y + room.size.across / 2.0f);
}

// STARTOPIA_SEED lays the floor as in an earlier run, which the autopilot names at its start.
uint32_t fresh_seed() {
    const char* asked = std::getenv("STARTOPIA_SEED");
    return static_cast<uint32_t>(asked ? std::strtoull(asked, nullptr, 10) : clock_now() / 1000000);
}

RingHolders ring_holders(const World& world) {
    RingHolders out;
    for (int n = 0; n < 16; ++n) {
        const size_t i = static_cast<size_t>(n);
        out.bio[i] = world.holder_of(Deck::kBio, n);
        out.below[i] = world.holder_of(Deck::kSub, n) || world.holder_of(Deck::kMid, n);
    }
    return out;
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
      chart(game_dir, language),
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
    if (!exterior && !bio && !panel.end_shown()) {
        roster.draw(world, out.layers);
        hand.draw(world, out.layers);
        chart.draw(world, out.layers);
    }
    if (!exterior && !bio && !panel.end_shown()) draw_targets(out.layers);
    panel.draw(world, script, out.layers);
    if (!exterior && !panel.end_shown()) hand.draw_door(world, out.layers);  // over the panels, as it takes the click
    if (!exterior && !panel.end_shown()) draw_pointer(out.layers);
    if (exterior)
        out.triangles = exterior->view(shown_, seconds, nullptr, ring_holders(world));
    else if (bio)
        view_bio(seconds, opening, out);
    else
        view_deck(seconds, opening, out);
    if (pointed_) {
        const re::ViewRect at = layout_.place({0, 0, cursor_.w, cursor_.h});
        out.layers.push_back({&cursor_, {mouse_x_, mouse_y_, at.w, at.h}});
    }
    return out;
}

void StationPlay::view_bio(double seconds, bool opening, Frame& out) {
    out.triangles = bio_view().view(shown_, seconds, &world.land(), ring_holders(world));
    // What stands on the land: plants, crates and whoever is there.
    const double into = seconds * World::kRoundsPerSecond - world.round();
    const float share = static_cast<float>(std::max(0.0, std::min(1.0, into)));
    scene.ground(&world.land());
    if (stale_ || built_ != deck) build();
    scene.plant(plant_poses(world, share));
    scene.shrine(world.temple());
    scene.unpack({}), scene.guard({}), scene.analyse({}), scene.treat({}), scene.range({}), scene.dance({});
    scene.project({}), scene.rouse({});
    scene.steam({}, 0), scene.pour({});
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
}

void StationPlay::view_deck(double seconds, bool opening, Frame& out) {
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
    RoomPoses poses(world, share, deck);
    for (const Beyond& b : beyond()) {
        add_figures(walking, b, share);
        poses.add(*b.world, share, deck, b.shift);
    }
    const Span& own = world.span(deck);
    for (int side = 0; side < 2; ++side)
        // Sparks only where it was broken, not where friends unlocked it.
        if (own.broken >> side & 1 &&
            world.war().breached >> world.bulkhead(deck, side ? own.end() : own.first - 1) & 1)
            poses.guarded.forced.push_back({static_cast<float>(side ? own.end_cell() : own.first_cell()) * kCellSize,
                                            own.forced[static_cast<size_t>(side)],
                                            static_cast<float>(world.round()) + share});
    scene.occupy(std::move(poses.occupied));
    scene.dance(std::move(poses.dancing));
    scene.project(std::move(poses.shows));
    scene.rouse(std::move(poses.creatures));
    scene.spin(std::move(poses.wheels));
    scene.swing(std::move(poses.doors));
    scene.raise(std::move(poses.raised));
    scene.guard(std::move(poses.guarded));
    scene.steam(std::move(poses.steams), static_cast<float>(world.round()) + share);
    scene.pour(std::move(poses.water));
    scene.sky({});
    std::vector<AnalyserPose> lit = analysers(world, share, deck);
    for (AnalyserPose& a : lit) a.name = hand.tech_title(a.name);
    scene.analyse(std::move(lit));
    const std::vector<Ghost> ghosts = hand.ghosts(shown_, world);
    scene.range(range_rings(world, ghosts, deck));
    // Label and marks are for the pointer over the station, not over a panel or a blueprint.
    std::optional<Aim> aim;
    if (pointed_ && !paused_ && ghosts.empty() && !over_interface(out.layers))
        aim = Aim{static_cast<float>(layout_.scene_x(mouse_x_)), static_cast<float>(layout_.scene_y(mouse_y_)), true,
                  std::nullopt};
    out.triangles = scene.view(shown_, seconds, opening, ghosts, walking, world.price_tags(), aim ? &*aim : nullptr);
    std::vector<std::string> name = aim && aim->thing ? aim->thing->keys : std::vector<std::string>();
    if (pointed_ && !paused_ && !panel.end_shown())
        for (const std::string& key : {panel.hint(), hand.hint(world), roster.hint(world)})
            if (name.empty() && !key.empty()) name = {key};
    if (pointed_ && !paused_ && chart.over()) {  // its names are no keys: the label shows them as they are
        const std::string title = chart.title(world);
        name = title.empty() ? std::vector<std::string>() : std::vector<std::string>{title};
    }
    draw_hover(name, seconds, out.layers);
}

StationPlay::RoomLoop StationPlay::room_loop(const std::string& type) const {
    RoomLoop out;
    if (exterior) return out;
    for (const Room& room : world.rooms()) {
        if (room.at.type != type || room.at.deck != deck || !room.working()) continue;
        // assumption: a worn record is meant to be heard. In the exe the pitch bends the beat, no code that hands it to
        // the sound was found.
        if (const float volume = volume_of(camera, room); volume > out.volume) out = {volume, room.disco.pitch};
    }
    return out;
}

std::vector<StationPlay::Beyond> StationPlay::beyond() {
    std::vector<Beyond> out;
    const Span& own = world.span(deck);
    int left = kRingSegments - own.count;  // the ring has no more
    for (int side = 0; side < 2; ++side) {
        if (!(own.broken >> side & 1)) continue;
        const int n = side ? own.end() : own.first - 1;
        const int player = world.neighbour(deck, n);
        if (player < 1 || player >= script.players()) continue;
        World& theirs = script.part(player);
        const Span& part = theirs.span(deck);
        const int there = part.number_of(theirs.segment_numbered(world.first_segment() + n));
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

bool StationPlay::merchant_docked() const {
    const std::optional<Trade>& trade = script.trade();
    return trade && trade->merchant;
}

void StationPlay::redraw() {
    drawn_ = revision();
    docked_ = merchant_docked();
    hand.docked(docked_);
    stale_ = true;  // put together when a picture is asked for: every click on a panel comes here
    const Span& own = world.span(deck);
    camera.max_x = own.end_cell() * kCellSize - (own.closed() ? 0 : 356);
    camera.min_x = own.first_cell() * kCellSize + (own.closed() ? 0 : 512);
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
            rooms.push_back(moved_along(r.at, b.shift));
        }
        for (PortablePlacement p : b.world->portables)
            if (b.shows(p.x)) p.x = cell_on_ring(p.x + b.shift), crates.push_back(std::move(p));
        for (Litter l : b.world->litter())
            if (b.shows(l.x)) l.x = cell_on_ring(l.x + b.shift), litter.push_back(l);
        span.first = std::min(span.first, b.seen.first);
        span.count += b.seen.count;
    }
    scene.place(rooms, crates, litter, span, docked_, deck, world.span(deck));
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

// The exe, 0x45E7B0 and 0x45EBC0: the door, and the show as it starts and ends. assumption: heard from half the volume
// of the room's loop on, as these sounds have no volume of their own here.
void StationPlay::hear_holosuites() {
    for (const Room& room : world.rooms()) {
        const HoloShow& show = room.holo;
        if (room.at.type != "holosuite" || room.at.deck != deck || exterior) continue;
        const int before = show.door - show.door_moved;
        const char* const sound = show.state == HoloShow::kStarts && before == HoloShow::kDoorOpen && show.door_moved
                                      ? "STARTUP"
                                  : show.state == HoloShow::kEnds && show.timer == HoloShow::kEndRounds ? "SHUTDOWN"
                                  : show.door_moved > 0 && before == 0                                  ? "OPENDOOR"
                                  : show.door_moved < 0 && before == HoloShow::kDoorOpen                ? "CLOSEDOOR"
                                                                                                        : nullptr;
        if (sound && volume_of(camera, room) > 0.5f)
            sounds_.push_back(std::string("data/sfx/hi/sfx/facilities/holosuite/") + sound + ".TFA");
    }
}

// The exe, 0x466180: as it takes a guest and as it lets go of it. assumption: heard as far as the HoloSuite's door.
void StationPlay::hear_orophuxes() {
    for (const Room& room : world.rooms()) {
        if (room.at.type != "orophux" || room.at.deck != deck || exterior) continue;
        if (volume_of(camera, room) <= 0.5f) continue;
        if (room.orophux.took == world.round()) sounds_.push_back("data/sfx/hi/sfx/facilities/orophux/suckup.TFA");
        if (room.orophux.let_go == world.round()) sounds_.push_back("data/sfx/hi/sfx/facilities/orophux/spewout.TFA");
    }
}

// The exe, 0x465580.
StationPlay::Film StationPlay::tossing() const {
    Film out;
    for (const Room& room : world.rooms()) {
        if (room.at.type != "orophux" || room.at.deck != deck || exterior || room.orophux.volume <= 0) continue;
        const float volume = room.orophux.volume * volume_of(camera, room);
        if (volume > out.volume)
            out = {"hi/sfx/facilities/orophux/undulateloop" + std::to_string(room.orophux.loop) + ".TFA", volume};
    }
    return out;
}

// The exe, 0x454090 and 0x454C00: a stake, the stop of the wheel and which colour has won. assumption: heard as far as
// the HoloSuite's door.
void StationPlay::hear_casinos() {
    constexpr std::array<const char*, 4> kCalls{nullptr, "redwins", "greenwins", "housewins"};
    const auto hear = [&](const char* sound) {
        sounds_.push_back(std::string("data/sfx/hi/sfx/facilities/casino/") + sound + ".TFA");
    };
    for (size_t i = 0; i < world.rooms().size(); ++i) {
        const Room& room = world.rooms()[i];
        if (room.at.type != "casino" || room.at.deck != deck || exterior || !room.working()) continue;
        if (volume_of(camera, room) <= 0.5f) continue;
        if (room.casino.countdown == 0) hear("win");
        if (room.casino.countdown == Casino::kCalls && room.casino.result) hear(kCalls[room.casino.result]);
        for (const Peep& p : world.peeps())
            if (p.job == Peep::Job::kUse && p.target == static_cast<int>(i) && p.act == Peep::kBets && p.charge &&
                p.stride == 0)
                hear("click");
    }
}

// The exe, 0x458F70 and 0x4590B0: as it begins to open and to shut. assumption: heard as far as the HoloSuite's door.
void StationPlay::hear_doors() {
    for (const Room& room : world.rooms()) {
        if (room.doors.empty() || room.at.deck != deck || exterior || volume_of(camera, room) <= 0.5f) continue;
        for (const RoomDoor& door : room.doors)
            for (const bool opens : {true, false}) {
                if ((opens ? door.asked : door.let_go) != world.round()) continue;
                const std::string sound = door_sound(room.at.type, opens);
                if (!sound.empty()) sounds_.push_back("data/sfx/" + sound);
            }
    }
}

// The exe, 0x454090: the faster, the louder and the higher. assumption: its number for the pitch is that of the speed
// the sound is played at.
StationPlay::Film StationPlay::whirring() const {
    Film out;
    for (const Room& room : world.rooms()) {
        if (room.at.type != "casino" || room.at.deck != deck || exterior || room.casino.speed <= 0) continue;
        const float fast = static_cast<float>(room.casino.speed) / 100;
        const float volume = fast * volume_of(camera, room);
        if (volume > out.volume) out = {"hi/sfx/facilities/casino/whirr.TFA", volume, 2 * fast * fast + 0.25f};
    }
    return out;
}

StationPlay::Film StationPlay::film() const {
    Film out;
    for (const Room& room : world.rooms()) {
        if (room.at.type != "holosuite" || room.at.deck != deck || exterior || room.holo.state != HoloShow::kRuns)
            continue;
        const float volume = volume_of(camera, room);
        if (volume > out.volume)
            out = {std::string("hi/sfx/facilities/holosuite/") + holo_film(room.holo.film) + ".TFA", volume};
    }
    return out;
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
