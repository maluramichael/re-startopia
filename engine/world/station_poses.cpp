#include "world/station.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "world/projection.h"
#include "world/station_parts.h"
#include "world/world.h"

namespace startopia {
namespace {
// Where the gun of a Security Column is: over the floor and in front of its middle, by the meshes of its model.
constexpr float kColumnGun = 215, kColumnMuzzle = 90;

Figure::Model model_of(const std::string& race) {
    constexpr std::pair<const char*, Figure::Model> kModels[] = {{"grey", Figure::kGrey},
                                                                 {"targ", Figure::kTarg},
                                                                 {"zedem_monk", Figure::kZedem},
                                                                 {"siren", Figure::kSiren},
                                                                 {"male_siren", Figure::kMaleSiren},
                                                                 {"gor", Figure::kGor},
                                                                 {"karmarama", Figure::kKarmarama},
                                                                 {"turakken", Figure::kTurakken},
                                                                 {"gem_slug", Figure::kGemSlug},
                                                                 {kPenitent, Figure::kSuit}};
    for (const auto& [name, model] : kModels)
        if (race == name) return model;
    return Figure::kSaltHog;
}

// The key of a race's name in interface.txt. assumption: the Turakken are the ones listed as scientists.
const char* name_key(const std::string& race) {
    constexpr std::pair<const char*, const char*> kKeys[] = {{"grey", "grey"},
                                                             {"targ", "targ"},
                                                             {"zedem_monk", "zedem"},
                                                             {"siren", "siren"},
                                                             {"male_siren", "malesiren"},
                                                             {"gor", "gor"},
                                                             {"karmarama", "karmarama"},
                                                             {"turakken", "scientist"},
                                                             {"gem_slug", "gemslug"},
                                                             {kPenitent, "penancesuit"}};
    for (const auto& [name, key] : kKeys)
        if (race == name) return key;
    return "Salthog";
}

// The mesh with the pictures of a prisoner of that race.
const char* mugshot(const std::string& race) {
    constexpr std::pair<const char*, const char*> kShots[] = {
        {"gem_slug", "mugshot01"}, {"gor", "mugshot02"},        {"grey", "mugshot03"},     {"karmarama", "mugshot04"},
        {"siren", "mugshot05"},    {"male_siren", "mugshot06"}, {"salt_hog", "mugshot07"}, {"targ", "mugshot08"},
        {"turakken", "mugshot09"}, {"zedem_monk", "mugshot10"}};
    for (const auto& [name, mesh] : kShots)
        if (race == name) return mesh;
    return "";
}

// ponytail: assumption, vermin keep the half size the original gives them at birth.
constexpr float kVerminScale = 0.5f;

// The two of a chat take turns every two seconds.
const char* talks(int round, int until, int number, int partner) {
    const bool first = ((until - round) / (2 * World::kRoundsPerSecond)) % 2 == 0;
    return first == (number > partner) ? "talk" : "listen";
}

// The races whose model has a walk with bound hands, and those that hold a laser.
bool walks_as_convict(const std::string& race) {
    return race != "gor" && race != "targ" && race != "karmarama" && race != "turakken";
}
// The take of the race's shot, nullptr: its model has none.
const char* shot_take(const std::string& race) {
    if (race == "gor") return "lazerfire";
    if (race == "salt_hog" || race == "grey" || race == "targ" || race == "karmarama" || race == "zedem_monk")
        return "firelazer";
    return nullptr;
}

// From one place on the floor towards another, 2048 per turn, 0 towards +y.
int towards(float dx, float dy) {
    return static_cast<int>(std::lround(std::atan2(-dx, dy) * 1024 / kPi)) & 2047;
}

// Somebody on its way from one point of a room to another, both in cells: where it is and where it looks. Between the
// inside and the cell before the door it goes straight through that door.
struct Step {
    std::array<float, 2> at;
    int heading;
};
Step on_way(const World& world, const Peep& p, std::array<float, 2> from, std::array<float, 2> to, float done) {
    using Point = std::array<float, 2>;
    const auto between = [](const Point& a, const Point& b, float share) {
        return Point{a[0] + (b[0] - a[0]) * share, a[1] + (b[1] - a[1]) * share};
    };
    const Room& room = world.rooms()[static_cast<size_t>(p.target)];
    const Point outside{p.x + 0.5f, p.y + 0.5f};
    const int door = room_scalable(room.at.type) && from != to ? door_behind(room, p.x, p.y) : -1;
    if (door >= 0 && (from == outside || to == outside)) {
        const Fitting& piece = room.at.fittings[static_cast<size_t>(door)];
        const Point sill{piece.x + 0.5f, piece.y + 0.5f}, &far = from == outside ? to : from;
        // As World::walk_in counts: along the two axes. The door is one cell of it.
        const float way = 1 + std::abs(far[0] - sill[0]) + std::abs(far[1] - sill[1]);
        const float first = (from == outside ? 1 : way - 1) / way;
        const bool turned = done >= first;
        if (turned)
            done = first < 1 ? (done - first) / (1 - first) : 1, from = sill;
        else
            done /= first, to = sill;
    }
    return {between(from, to, done), towards(to[0] - from[0], to[1] - from[1])};
}

void walk(Figure& figure, const Step& step) {
    figure.position = {step.at[0] * kCellSize, step.at[1] * kCellSize, 0};
    figure.heading = step.heading;
}

// A guest of a bar: from the door to its seat, from one seat to the next, and out again.
void in_bar(const World& world, const Peep& p, float fraction, Figure& figure) {
    const std::array<float, 2> from = walk_start(p), to = world.inside(p);
    const float done = std::min(1.0f, (p.busy + fraction) / static_cast<float>(std::max(1, world.walk_in(p))));
    walk(figure, on_way(world, p, from, to, done));
    figure.take = "Walk";
    const Room& room = world.rooms()[static_cast<size_t>(p.target)];
    if (done < 1 || p.act == Peep::kBarLeaves || p.place < 0 || p.place >= static_cast<int>(room.at.fittings.size()))
        return;
    const Fitting& piece = room.at.fittings[static_cast<size_t>(p.place)];
    const std::array<float, 2> centre = bar_point(piece);
    figure.heading =
        bar_pod(piece.type) ? (piece.quarter_turns & 3) * 512 : towards(centre[0] - to[0], centre[1] - to[1]);
    if (bar_table(piece.type))
        figure.take = p.act == Peep::kBarAsleep   ? "drunksleep"
                      : p.act == Peep::kBarDrinks ? "drinkbeer"
                      : p.act == Peep::kBarTalks  ? "talkleft"
                                                  : "chairbreathing";
    else
        // The exe asks for "drink" here (0x450E00); where a model has a "drinkatbar" besides, it leaves that out
        // (0x5B9790).
        figure.take = p.act == Peep::kBarDrinks ? "drink" : p.act == Peep::kBarOrders ? "orderdrink" : "breathatbar";
}

// A guest of a disco: over the floor to its spot, a dance take once a beat there, and back to the door.
void on_floor(const World& world, const Peep& p, float fraction, Figure& figure) {
    const std::array<float, 2> from = walk_start(p), to = world.inside(p);
    const float done = std::min(1.0f, (p.busy + fraction) / static_cast<float>(std::max(1, world.walk_in(p))));
    walk(figure, on_way(world, p, from, to, done));
    figure.take = "Walk";
    if (done < 1 || p.act == Peep::kGoesOff) return;
    const Room& room = world.rooms()[static_cast<size_t>(p.target)];
    figure.heading = p.charge;
    figure.take = "dance";
    // PEEP_DANCE_MIXUP: every second one is half a beat behind (the exe, 0x457DD0). A still record holds them.
    const float behind = (p.number & 1) && world.tuned("PEEP_DANCE_MIXUP", 1) ? 0.5f : 0.0f;
    const float ahead = room.working() ? room.disco.tempo * room.disco.pitch * fraction : 0;
    figure.beat = std::fmod(room.disco.beat + ahead + behind, 1.0f);
}

// Doctor or patient in a sick bay: on the way to a piece, or at it.
void in_bay(const World& world, const Peep& p, float fraction, Figure& figure) {
    const std::array<float, 2> to = world.bay_spot(p, p.place), from = world.bay_spot(p, p.came);
    const int way = world.bay_way(p);
    const float done = std::min(1.0f, (static_cast<float>(p.stride) + fraction) / static_cast<float>(std::max(1, way)));
    walk(figure, on_way(world, p, from, to, p.stride < way ? done : 1));
    if (p.stride < way) {
        figure.take = world.ill(p) ? "walksick" : "Walk";
        return;
    }
    if (p.place < 0) return;
    const Fitting& piece = world.rooms()[static_cast<size_t>(p.target)].at.fittings[static_cast<size_t>(p.place)];
    const Peep* const other = world.at_piece(p.target, p.place, !p.patient);
    const bool both = other && other->stride >= world.bay_way(*other);
    const int busy = p.patient ? p.busy : both ? other->busy : 0;
    int heading = 1024;  // towards the wall the piece stands at, before it is turned
    figure.take = "Stand";
    if (piece.type == "waiting_couch") {
        heading = 0, figure.take = "sitting";  // looks into the room
    } else if (piece.type == "health_charts" && !p.patient) {
        heading = 1536;  // at the monitor
        const std::vector<Medidroid>& droids = world.rooms()[static_cast<size_t>(p.target)].medidroids;
        if (both && static_cast<size_t>(p.place) < droids.size()) {
            const Medidroid& m = droids[static_cast<size_t>(p.place)];
            if (m.state == Medidroid::State::kHome && m.count > 0) figure.take = "callpod";
            if (m.state == Medidroid::State::kDiagnosis) figure.take = "typingpod";
        }
    } else if (piece.type == "dispenser") {
        heading = p.patient ? 1024 : 512;
        if (both) figure.take = p.patient ? "pressbutton" : "ponder";
    } else if (piece.type == "medi_bed") {
        heading = 1536;  // the patient has the bed behind it and lies back on it, the doctor faces it
        if (both) figure.take = p.patient ? "table" : "heal";
    } else if (piece.type == "x_ray_machine") {
        // Between the plates, with half a turn after the first picture.
        heading = 512;
        const int skill = p.patient ? both ? other->talent[0] : 0 : p.talent[0];
        if (p.patient && busy > World::piece_rounds(piece.type, skill) / 2) heading = 1536;
        if (both && !p.patient) figure.take = "ponder";
    }
    figure.heading = (heading + piece.quarter_turns * 512) & 2047;
}
}  // namespace

std::vector<PlantPose> plant_poses(const World& world, float fraction) {
    std::vector<PlantPose> out;
    for (const Plant& p : world.plants()) {
        PlantPose pose;
        pose.at = {(p.x + 0.5f) * kCellSize, (p.y + 0.5f) * kCellSize, 0};
        const LandCell& c = world.land().at(p.x, p.y);
        pose.at.z = -ground_height(world.land(), pose.at.x, pose.at.y);
        if (p.type == 20) pose.at.z -= c.water;  // the lily floats
        pose.type = p.type, pose.heading = p.heading, pose.state = p.state, pose.harvest = p.harvest;
        pose.size = std::max(0.0f, p.size + (p.size - p.before) * fraction);
        pose.grown = std::max(0.0f, std::min(1.0f, p.size / p.full));
        out.push_back(pose);
    }
    return out;
}

// Waits before the door of a HoloSuite, walks to the middle of the room and out again.
static void into_show(const World& world, const Peep& p, float fraction, Figure& figure) {
    const RoomPlacement& room = world.rooms()[static_cast<size_t>(p.target)].at;
    const int way = std::max(1, world.walk_in(p));
    float gone = 0;
    if (p.busy > 0) gone = static_cast<float>(p.busy - 1) + fraction;
    if (p.busy < 0) gone = -(static_cast<float>(p.busy) + fraction);
    const float done = std::min(1.0f, gone / static_cast<float>(way));
    const std::array<float, 2> to = world.inside(p);
    std::array<float, 2> part{done, done};
    // The door is in the middle of the front, between two cells: first sideways to it, then straight on.
    part[room.quarter_turns & 1] = std::min(1.0f, done * 4);
    figure.position = {(p.x + 0.5f + (to[0] - p.x - 0.5f) * part[0]) * kCellSize,
                       (p.y + 0.5f + (to[1] - p.y - 0.5f) * part[1]) * kCellSize, 0};
    figure.heading = ((p.busy < 0 ? 0 : 1024) + room.quarter_turns * 512) & 2047;
    figure.take = p.busy && done < 1 ? "Walk" : "Stand";
}

// To its place around an Orophux, where it looks at it, and out again.
static void to_orophux(const World& world, const Peep& p, float fraction, Figure& figure) {
    const Room& room = world.rooms()[static_cast<size_t>(p.target)];
    const std::array<float, 2> from{p.x + 0.5f, p.y + 0.5f};
    const float way = static_cast<float>(std::max(1, world.walk_in(p)));
    const float done = std::min(1.0f, std::abs(static_cast<float>(p.busy) + fraction) / way);
    const std::array<float, 2> at = orophux_way(room, from, p.place, done);
    std::array<float, 2> looks{room.at.x + room.size.along / 2.0f, room.at.y + room.size.across / 2.0f};
    if (p.busy < 0) looks = orophux_way(room, from, p.place, done - 0.02f);
    if (p.busy >= 0 && done < 0.98f) looks = orophux_way(room, from, p.place, done + 0.02f);
    figure.position = {at[0] * kCellSize, at[1] * kCellSize, 0};
    figure.heading = static_cast<int>(std::lround(std::atan2(at[0] - looks[0], looks[1] - at[1]) * 1024 / kPi)) & 2047;
    figure.take = done < 1 ? "Walk" : "Stand";
}

// To its place at the Roulesse wheel, its takes there, and out again.
static void at_wheel(const World& world, const Peep& p, float fraction, Figure& figure) {
    const Room& room = world.rooms()[static_cast<size_t>(p.target)];
    const std::array<float, 2> from{p.x + 0.5f, p.y + 0.5f};
    const float way = static_cast<float>(std::max(1, world.walk_in(p)));
    const float done = std::min(1.0f, std::abs(static_cast<float>(p.busy) + fraction) / way);
    const std::array<float, 2> at = casino_way(room, from, p.place, done);
    std::array<float, 2> looks = casino_view(room, p.place);
    if (p.busy < 0) looks = casino_way(room, from, p.place, done - 0.02f);
    if (p.busy >= 0 && done < 0.98f) looks = casino_way(room, from, p.place, done + 0.02f);
    figure.position = {at[0] * kCellSize, at[1] * kCellSize, 0};
    figure.heading = towards(looks[0] - at[0], looks[1] - at[1]);
    figure.take = done < 1 ? "Walk" : "Stand";
    if (done < 1 || p.busy < 0) return;
    const GambleTakes& takes = gamble_takes(p.race);
    const bool wins = p.act == Peep::kWins, loses = p.act == Peep::kLoses;
    if (p.act != Peep::kPresses && !wins && !loses) return;
    if (!(wins ? takes.cheers : loses ? takes.grumbles : takes.presses)) return;
    figure.take = wins ? "happy" : loses ? "unhappy" : "pressbutton";
    figure.since = (static_cast<float>(p.stride) + fraction) / World::kRoundsPerSecond;
}

// To its place at a fountain, onto the bench and up again, and out.
static void on_bench(const World& world, const Peep& p, float fraction, Figure& figure) {
    const Room& room = world.rooms()[static_cast<size_t>(p.target)];
    const std::array<float, 2> from{p.x + 0.5f, p.y + 0.5f};
    const float way = static_cast<float>(std::max(1, world.walk_in(p)));
    const float done = std::min(1.0f, std::abs(static_cast<float>(p.busy) + fraction) / way);
    const std::array<float, 2> at = fountain_way(room, from, p.place, done);
    std::array<float, 2> looks = fountain_view(room, p.place);
    if (p.busy < 0) looks = fountain_way(room, from, p.place, done - 0.02f);
    if (p.busy >= 0 && done < 0.98f) looks = fountain_way(room, from, p.place, done + 0.02f);
    figure.position = {at[0] * kCellSize, at[1] * kCellSize, 0};
    figure.heading = towards(looks[0] - at[0], looks[1] - at[1]);
    figure.take = done < 1 ? "Walk" : "Stand";
    const BenchTakes& takes = bench_takes(p.race);
    if (done < 1 || p.busy < 0 || !takes.sits || p.act == Peep::kArrives || p.act == Peep::kLingers) return;
    figure.take = p.act == Peep::kSitsDown ? "tositting" : p.act == Peep::kSits ? "sitting" : "sittostand";
    float frame = (static_cast<float>(p.stride) + fraction) * World::kFramesPerRound;
    if (p.act == Peep::kSits) frame = std::fmod(frame, static_cast<float>(takes.sits));
    figure.since = frame / (World::kFramesPerRound * World::kRoundsPerSecond);
}

// Stowing: from the gate 384 units into the hold, puts the crate down and comes out again (the exe, 0x441AA0).
static void stow(const World& world, const Scuzzer& s, float fraction, Figure& figure) {
    if (s.job != Scuzzer::Job::kStow || s.busy <= 1 || s.target < 0 ||
        s.target >= static_cast<int>(world.rooms().size()))
        return;
    // busy 2 to kStowDrop on the way in, after that on the way out.
    const float way = s.busy < World::kStowDrop    ? static_cast<float>(s.busy - 2) + fraction
                      : s.busy == World::kStowDrop ? World::kStowDrive
                                                   : World::kStowDrop + World::kStowDrive + 1 - s.busy - fraction;
    const float share = std::max(0.0f, std::min(1.0f, way / World::kStowDrive));
    const bool from_left = s.x < world.rooms()[static_cast<size_t>(s.target)].at.x;
    figure.position.x += (from_left ? 384 : -384) * share;
}

static const char* scuzzer_take(const Scuzzer& s, bool walking, bool loaded) {
    using Job = Scuzzer::Job;
    return walking                                        ? (loaded ? "boxshuffle" : "Walk")
           : s.job == Job::kBuild                         ? "work"
           : s.job == Job::kRepair                        ? "work2"
           : s.job == Job::kClean || s.job == Job::kEmpty ? "sweep"
           : s.job == Job::kDump                          ? "throwobject"
           : s.job == Job::kCharge                        ? "charge"
           : s.job == Job::kDefuse                        ? "work"
           : s.job == Job::kArrest                        ? "shrug"
           : loaded                                       ? "boxstand"
                                                          : "stand";
}

// The cocktail bar's pianist floats about its room and plays while the bar works.
static Figure pianist_figure(const World& world, const Room& room, float fraction) {
    const Pianist at = pianist(room, fraction);
    Figure figure;
    figure.model = Figure::kPianist, figure.key = "cocktailbar";
    figure.position = {at.at[0] * kCellSize, at.at[1] * kCellSize, 0};
    figure.heading = at.heading & 2047;
    // The takes: turnon 31 pictures, turnoff 46, 30 a second.
    const float since = (static_cast<float>(world.round() - room.switched) + fraction) / World::kRoundsPerSecond;
    const bool switching = since < (room.playing ? 31 : 46) / 30.0f;
    if (switching) figure.since = since;
    figure.take = room.playing ? (switching ? "turnon" : "play") : (switching ? "turnoff" : "off");
    return figure;
}

// A Security Column sits closed until it has its eye on somebody, comes out, turns after it and shoots.
static Figure column_figure(const World& world, const Room& room, float fraction) {
    Figure figure;
    figure.model = Figure::kColumn, figure.key = "Gunner";
    figure.position = room_position(room.at);
    figure.heading = room.at.quarter_turns * 512;
    const float held = static_cast<float>(world.round() - room.roused) + fraction;
    const float shot = static_cast<float>(world.round() - room.fired) + fraction;
    const auto once = [&](const char* take, float rounds) {
        figure.take = take, figure.since = rounds / World::kRoundsPerSecond;
    };
    // The takes: offtostand 7 pictures, tofire 8, fire 3, standtooff 6, 30 a second.
    if (!room.watches) {
        if (held < 1.2f)
            once("standtooff", held);
        else
            figure.take = "off";
        return figure;
    }
    for (const Peep& p : world.peeps())
        if (p.number == room.watches)
            figure.heading = towards(beside((p.x + 0.5f) * kCellSize, figure.position.x) - figure.position.x,
                                     (p.y + 0.5f) * kCellSize - figure.position.y);
    if (held < 1.4f)
        once("offtostand", held);
    else if (shot < 0.6f)
        once("fire", shot);
    else
        figure.take = "stand";
    return figure;
}

// The guest of a HoloSuite shows as part of its show, nothing: it is out of sight.
static std::optional<Figure> show_guest(const World& world, const Peep& p, float into) {
    if (p.job != Peep::Job::kUse) return std::nullopt;
    const Room& room = world.rooms()[static_cast<size_t>(p.target)];
    if (room.at.type != "holosuite" || !room.holo.glows()) return std::nullopt;
    const std::array<float, 2> at = world.inside(p);
    Figure shown;
    shown.model = model_of(p.race), shown.key = name_key(p.race), shown.take = "Stand";
    shown.position = {at[0] * kCellSize, at[1] * kCellSize, 0};
    shown.heading = (1024 + room.at.quarter_turns * 512) & 2047;
    shown.hologram = static_cast<float>(world.round()) + into;
    return shown;
}

// What a peep shows wherever it is: its take, and over it whether it is wanted or employed.
static void dress(const World& world, const Peep& p, bool walking, float into, Figure& figure) {
    figure.model = model_of(p.race);
    figure.take = walking ? (world.ill(p) ? "walksick" : "Walk") : "Stand";
    figure.key = name_key(p.race);
    if (p.crime < 0) {
        figure.marked = static_cast<float>(peep_size(p.race).height) + 100;
        figure.restless = world.restless(p);
        if (walking && walks_as_convict(p.race)) figure.take = "convictwalk";
    } else if ((p.resident || p.side) && !p.spy) {
        // The exe, 0x5FF270: whoever is employed carries the logo of its corporation.
        figure.badge = static_cast<float>(peep_size(p.race).height) + 50;
        figure.side = p.side;
    }
    if (p.job == Peep::Job::kGarden && p.busy > 0 && !walking) figure.take = "dig";
    // The exe, 0x4298F0: before a work of art, slowly.
    if (p.detour >= 0 && p.stride > 0 && !walking && admired_mood(world.rooms()[static_cast<size_t>(p.detour)].at.type))
        figure.take = "agree", figure.since = (p.stride - 1 + into) / (10 * World::kRoundsPerSecond);
    const bool shooting = p.job == Peep::Job::kAttack || p.job == Peep::Job::kSmash;
    if (shooting && p.busy > 0 && !walking && shot_take(p.race)) figure.take = shot_take(p.race);
    // Who is in a panic or runs away runs; turakken and gem slugs have no take for that.
    const bool hurries = p.job == Peep::Job::kPanic || p.job == Peep::Job::kFlee;
    if (hurries && walking && p.race != "turakken" && p.race != "gem_slug") figure.take = "run";
    // The exe, 0x42DDC0: who stands where it is dangerous cowers, if its model can: gem slugs and penitents cannot.
    const bool cowers = p.race != "gem_slug" && p.race != kPenitent;
    if (cowers && !walking && std::strcmp(figure.take, "Stand") == 0 && world.scared(p.deck, segment_of(p.x)))
        figure.take = "loopingcower";
}

static void at_temple(const World& world, const Peep& p, float into, Figure& figure) {
    const std::array<float, 2> at = temple_position(p, into);
    figure.position = {at[0] * kCellSize, at[1] * kCellSize, 0};
    figure.position.z = -ground_height(world.land(), figure.position.x, figure.position.y);
    const bool gesture = p.act == Peep::kBlesses || p.act == Peep::kPuts;
    figure.take = temple_walks(p) ? "Walk" : p.act == Peep::kPraises ? "ritual1" : gesture ? "convert" : "Stand";
    // The twelve rise and spin (0x47ADD0), 20 units for each of the original's ticks.
    if (p.act == Peep::kKneels && world.temple().state >= 2) {
        const float up = static_cast<float>(world.temple().progress) / 4 + into;
        figure.position.z -= 20 * up;
        figure.heading = (figure.heading + static_cast<int>(64 * up)) & 2047;
    }
}

// To its seat or into the cell, where it stays in sight until the door is shut, and out again.
static void to_seat(const World& world, const Peep& p, float into, Figure& figure) {
    const std::array<float, 2> to = world.inside(p);
    const int way = std::max(1, world.walk_in(p));
    const float gone = p.busy < 0 ? -(p.busy + into) : p.busy + into;
    const float done = std::min(1.0f, gone / static_cast<float>(way));
    walk(figure, on_way(world, p, {p.x + 0.5f, p.y + 0.5f}, to, done));
    if (p.busy < 0) figure.heading = (figure.heading + 1024) & 2047;
    figure.take = done < 1 ? "Walk" : "Stand";
    // Before the window it looks out.
    const RoomPlacement& room = world.rooms()[static_cast<size_t>(p.target)].at;
    if (room.type == "viewing_gallery" && done >= 1 && p.busy >= 0)
        figure.heading = (1024 + room.quarter_turns * 512) & 2047;
}

// Into the booth or the bunk; once there it is out of sight, as in the original. At the recycler or the factory it
// stays in sight at the machine, and walks out again.
static void into_booth(const World& world, const Peep& p, float into, Figure& figure) {
    const std::string& room = world.rooms()[static_cast<size_t>(p.target)].at.type;
    const bool machine = room == "recycler" || room == "workshop";
    const std::array<float, 2> to = world.inside(p);
    const int way = std::max(1, world.walk_in(p));
    const bool out_again = p.busy < 0, works = machine && p.busy >= way;
    const float done = std::min(1.0f, std::abs(p.busy + into) / static_cast<float>(way));
    walk(figure, on_way(world, p, {p.x + 0.5f, p.y + 0.5f}, to, done));
    if (out_again) figure.heading = (figure.heading + 1024) & 2047;
    if (works) figure.heading = ((p.place & 3) * 512) & 2047;
    figure.take = works ? "fix" : "Walk";
    // A hotel's guest waits for the door, before it and behind it.
    if (hotel_stars(room) && !out_again && (p.busy == 0 || done >= 1)) figure.take = "Stand";
    if (hotel_stars(room) && p.place == -2 && !out_again) figure.heading = (figure.heading + 1024) & 2047;
}

static const char* lab_take(const std::string& piece) {
    return piece == "lab_bench"           ? "labbenchexperiment"
           : piece == "microscope"        ? "usemicroscope"
           : piece == "matter_replicator" ? "usereplicator"
           : piece == "workstation"       ? "typing "
                                          : "ponder";
}

// From the door to its piece, which it faces, with the take that belongs to it.
static void in_lab(const World& world, const Peep& p, float into, Figure& figure) {
    const Room& lab = world.rooms()[static_cast<size_t>(p.target)];
    const std::array<float, 2> to = world.inside(p);
    const int way = std::max(1, world.walk_in(p));
    const float done = std::min(1.0f, std::abs(p.busy + into) / static_cast<float>(way));
    walk(figure, on_way(world, p, {p.x + 0.5f, p.y + 0.5f}, to, done));
    if (p.busy < 0) figure.heading = (figure.heading + 1024) & 2047;
    figure.take = "Walk";
    if (done < 1 || p.busy < 0 || p.place < 0 || p.place >= static_cast<int>(lab.at.fittings.size())) return;
    const Fitting& piece = lab.at.fittings[static_cast<size_t>(p.place)];
    figure.heading = (1024 + piece.quarter_turns * 512) & 2047;
    const bool once = piece.type == "lab_bench" || piece.type == "microscope" || piece.type == "matter_replicator";
    figure.take = lab_take(piece.type);
    if (once) figure.since = (p.busy - way + into) / World::kRoundsPerSecond;
    // Something has been found out: a cheer.
    const int since = world.round() - lab.found;
    if (since < World::kRoundsPerSecond)
        figure.take = "eurika", figure.since = (static_cast<float>(since) + into) / World::kRoundsPerSecond;
}

// The exe, 0x47DF30: it presses the button, stands, and takes what comes out.
static void at_vendor(const Peep& p, float into, Figure& figure) {
    constexpr int kPress = World::kRoundsPerSecond, kTake = World::kVendorRounds - World::kRoundsPerSecond / 2;
    if (p.busy >= kPress && p.busy < kTake) return;
    const bool press = p.busy < kPress;
    figure.take = press ? "pressbutton" : "getitem";
    figure.since = (p.busy - (press ? 0 : kTake) + into) / World::kRoundsPerSecond;
}

// How it moves in the room it uses.
static void in_room(const World& world, const Peep& p, const std::string& room, float into, Figure& figure) {
    const bool machine = room == "recycler" || room == "workshop";
    if (room == "temple")
        at_temple(world, p, into, figure);
    else if (bar_room(room))
        in_bar(world, p, into, figure);
    else if (room == "disco")
        on_floor(world, p, into, figure);
    else if (room == "holosuite")
        into_show(world, p, into, figure);
    else if (room == "orophux")
        to_orophux(world, p, into, figure);
    else if (room == "casino")
        at_wheel(world, p, into, figure);
    else if (room == "fountain")
        on_bench(world, p, into, figure);
    else if (room == "securitycontrol" || room == "brig" || room == "love_nest" || room == "viewing_gallery")
        to_seat(world, p, into, figure);
    else if (room == "lavotron" || room == "berth" || hotel_stars(room) || room.compare(0, 5, "shop_") == 0 || machine)
        into_booth(world, p, into, figure);
    else if (room == "sick_bay")
        in_bay(world, p, into, figure);
    else if (room == "laboratory")
        in_lab(world, p, into, figure);
    else if (room == "vendor")
        at_vendor(p, into, figure);
}

static Figure body_figure(const World& world, const PortablePlacement& p, float fraction) {
    Figure figure;
    figure.model = model_of(p.content);
    figure.key = name_key(p.content);
    // The exe's take 0x55, whatever it has died of.
    figure.take = figure.model == Figure::kGemSlug ? "die" : "diefromhunger";
    figure.since = (static_cast<float>(world.round() - p.died) + fraction) / World::kRoundsPerSecond;
    figure.position = {(p.x + 0.5f) * kCellSize, (p.y + 0.5f) * kCellSize, 0};
    figure.heading = p.angle;
    figure.disease = shows(p.skin) ? p.skin : 0;
    figure.strength = 1;
    return figure;
}

static Figure burst_figure(const World& world, const Burst& b, float fraction) {
    Figure figure;
    figure.model = model_of(b.race);
    figure.key = name_key(b.race);
    figure.take = "Stand";
    figure.position = {b.place[0] * kCellSize, b.place[1] * kCellSize, 0};
    figure.heading = b.heading;
    figure.disease = shows(b.disease) ? b.disease : 0, figure.strength = 1;
    figure.burst = static_cast<float>(world.round() - b.round) + fraction;
    return figure;
}

// Where it is between the cell it comes from and the one it walks to; true while under way.
static bool stand_at(const World& world, Deck deck, float fraction, const Walker& w, Figure& figure) {
    const bool walking = (w.x != w.from_x || w.y != w.from_y) && w.walked < World::kRoundsPerCell;
    const float done = walking ? std::min(1.0f, (w.walked + fraction) / World::kRoundsPerCell) : 1;
    figure.position = {(w.from_x + way_along(w.from_x, w.x) * done + 0.5f) * kCellSize,
                       (w.from_y + (w.y - w.from_y) * done + 0.5f) * kCellSize, 0};
    figure.heading = w.heading;
    if (deck == Deck::kBio) figure.position.z = -ground_height(world.land(), figure.position.x, figure.position.y);
    return walking;
}

static Figure vermin_figure(const World& world, const Vermin& v, float fraction, Deck deck) {
    Figure figure;
    const bool walking = stand_at(world, deck, fraction, v, figure);
    figure.model = v.memau ? Figure::kMemau : Figure::kVermin;
    figure.key = v.memau ? "Memau" : "vermin";
    figure.scale = v.memau ? 1 : kVerminScale;
    figure.take = walking     ? "walk"
                  : v.eating  ? "eat"
                  : v.partner ? talks(world.round(), v.chat, v.number, v.partner)
                              : "stand";
    const bool born = v.age < kClimbRounds;
    if (born || v.diving) {
        figure.take = born ? "climbout" : "diveunder";
        figure.since = (static_cast<float>(born ? v.age : v.diving - 1) + fraction) / World::kRoundsPerSecond;
    }
    return figure;
}

std::vector<Figure> figures(const World& world, float fraction, Deck deck) {
    std::vector<Figure> out;
    const auto stand = [&](const Walker& w, Figure& figure) { return stand_at(world, deck, fraction, w, figure); };
    // How long ago it took the lift, in rounds.
    const auto rode = [&](const Walker& w) { return static_cast<float>(world.round() - w.lift.round) + fraction; };
    // The exe's effect goes 32 of its 1024 a round, an arrival only through the second half of them.
    const auto arrive = [&](const Walker& w, Figure& figure) {
        if (!world.appearing(w)) return;
        figure.suck = std::min(1023.0f, 512 + 32 * rode(w));
        figure.ride = w.deck > w.lift.from ? Figure::kArrivesUp : Figure::kArrivesDown;
    };
    // What still vanishes on the deck it left.
    const auto leave = [&](const Walker& w, Figure figure) {
        if (w.lift.from != deck || rode(w) >= World::kVanishRounds) return;
        figure.position = {(w.lift.x + 0.5f) * kCellSize, (w.lift.y + 0.5f) * kCellSize, 0};
        figure.heading = w.lift.heading;
        figure.suck = std::min(1023.0f, 32 * rode(w));
        figure.ride = w.deck > w.lift.from ? Figure::kLeavesUp : Figure::kLeavesDown;
        out.push_back(figure);
    };
    for (const Scuzzer& s : world.scuzzers()) {
        Figure left;
        left.crate = s.load ? s.load->type : "";
        if (s.police) left.model = Figure::kPoliceScuzzer, left.key = "PoliceScutter";
        leave(s, left);
        if (s.deck != deck) continue;
        Figure figure;
        const bool walking = stand(s, figure);
        figure.crate = s.load ? s.load->type : "";
        stow(world, s, fraction, figure);
        figure.take = scuzzer_take(s, walking, !figure.crate.empty());
        if (s.police) figure.model = Figure::kPoliceScuzzer, figure.key = "PoliceScutter";
        arrive(s, figure);
        out.push_back(figure);
    }
    for (const Room& room : world.rooms())
        if (room.at.type == "cocktail_bar" && room.at.deck == deck && room.built())
            out.push_back(pianist_figure(world, room, fraction));
    for (const Room& room : world.rooms())
        if (room.at.type == "gunner" && room.at.deck == deck && room.built())
            out.push_back(column_figure(world, room, fraction));
    for (const Peep& p : world.peeps()) {
        // Before a door that is not open yet it stands still.
        const bool waits = world.waits_at_door(p);
        const float into = waits ? 0 : fraction;  // the next round
        Figure left;
        left.model = model_of(p.race), left.key = name_key(p.race), left.take = "Stand";
        leave(p, left);
        if (p.deck != deck) continue;
        if (hidden(world, p)) {
            if (const std::optional<Figure> shown = show_guest(world, p, into)) out.push_back(*shown);
            continue;
        }
        Figure figure;
        const bool walking = stand(p, figure);
        dress(world, p, walking, into, figure);
        const std::string room =
            p.job == Peep::Job::kUse ? world.rooms()[static_cast<size_t>(p.target)].at.type : std::string();
        in_room(world, p, room, into, figure);
        if (waits) figure.take = "Stand";
        if (p.partner && !walking && room.empty()) figure.take = talks(world.round(), p.chat, p.number, p.partner);
        figure.disease = shows(p.skin) ? p.skin : 0;
        figure.strength = static_cast<float>(p.strength) / 255;
        arrive(p, figure);
        out.push_back(figure);
    }
    for (const Vermin& v : world.vermin())
        if (v.deck == deck) out.push_back(vermin_figure(world, v, fraction, deck));
    for (const PortablePlacement& p : world.portables)
        if (p.type == kDeadBody && p.deck == deck) out.push_back(body_figure(world, p, fraction));
    for (const Burst& b : world.bursts())
        if (b.deck == deck) out.push_back(burst_figure(world, b, fraction));
    return out;
}

std::vector<DiscoPose> discos(const World& world, float fraction, Deck deck) {
    static constexpr const char* kDjTakes[] = {"idle0", "idle1", "idle2", "idle3"};
    std::vector<DiscoPose> out;
    for (const Room& room : world.rooms()) {
        const DiscoShow& show = room.disco;
        if (room.at.type != "disco" || room.at.deck != deck || !room.built() || !show.dice.state) continue;
        DiscoPose pose;
        for (size_t i = 0; i < pose.at.size(); ++i) {
            const DiscoBot& bot = show.bots[i];
            std::array<float, 3> at{};
            for (size_t k = 0; k < 3; ++k) at[k] = bot.before[k] + (bot.at[k] - bot.before[k]) * fraction;
            pose.at[i] = {at[0], at[1], -at[2]};
            const float heading = bot.heading - bot.turn * (1 - fraction);
            pose.heading[i] = heading;
            // assumption: a light leans towards where its droid looks, so that its turns sweep the spot over the floor
            // as recordings of the original show it; a wall holds the spot.
            const float angle = heading * kPi / 1024, reach = at[2] * 0.8f;
            pose.spot[i] = {std::clamp(at[0] - std::sin(angle) * reach, (room.at.x + 1) * 256.0f,
                                       (room.at.x + room.size.along - 1) * 256.0f),
                            std::clamp(at[1] + std::cos(angle) * reach, (room.at.y + 1) * 256.0f,
                                       (room.at.y + room.size.across - 1) * 256.0f),
                            0};
        }
        pose.take = show.take >= 0 && show.take < 4 ? kDjTakes[show.take] : "stand";
        pose.playing = room.working();
        pose.floor = {room.at.x, room.at.y, room.size.along, room.size.across};
        pose.twinkle = world.round() / 2;
        out.push_back(pose);
    }
    return out;
}

std::vector<RecyclerPose> recyclers(const World& world, float fraction) {
    std::vector<RecyclerPose> out;
    for (const Room& room : world.rooms()) {
        if (room.at.type != "recycler" || room.at.deck != Deck::kSub || !room.built()) continue;
        const Arm& arm = room.arm;
        RecyclerPose pose;
        pose.x = room.at.x, pose.y = room.at.y, pose.units = room.units;
        for (size_t i = 0; i < arm.doors.size(); ++i) pose.doors[i] = arm.doors[i].position;
        for (size_t i = 0; i < arm.angles.size(); ++i) {
            // The shorter way round.
            int way = (arm.angles[i] - arm.before[i]) & (Arm::kTurn - 1);
            if (way > Arm::kTurn / 2) way -= Arm::kTurn;
            pose.angles[i] = (static_cast<float>(arm.before[i]) + static_cast<float>(way) * fraction) / 256;
        }
        pose.glow = static_cast<float>(arm.glow) / 256;
        pose.since = static_cast<float>(world.round() - arm.fired) + fraction;
        if (arm.collector >= 0) {
            const Room& collector = world.rooms()[static_cast<size_t>(arm.collector)];
            const std::array<int, 3> aim = arm_aim(room, collector);
            for (size_t i = 0; i < aim.size(); ++i) pose.aimed[i] = static_cast<float>(aim[i]) / 256;
            pose.collector = room_position(collector.at);
        }
        out.push_back(pose);
    }
    return out;
}

std::vector<AnalyserPose> analysers(const World& world, float fraction, Deck deck) {
    std::vector<AnalyserPose> out;
    const float now = static_cast<float>(world.round()) + fraction;
    for (const Room& lab : world.rooms()) {
        const float gone = now - static_cast<float>(lab.shines);
        if (lab.at.type != "laboratory" || lab.at.deck != deck || gone >= Effects::kLetterRounds) continue;
        const float bright = std::clamp(
            std::min(now - static_cast<float>(lab.shone), Room::kShineFade + 1 - gone) / Room::kShineFade, 0.0f, 1.0f);
        const auto projector = std::find_if(lab.at.fittings.begin(), lab.at.fittings.end(),
                                            [](const Fitting& piece) { return piece.type == "projector"; });
        if (projector != lab.at.fittings.end())
            out.push_back({projector->x, projector->y, bright, now, lab.shone, lab.shines, lab.studies,
                           world.decoded(lab.studies)});
    }
    return out;
}

// The exe, 0x61EF70: a column that is not built yet, in the pointer's hand as well, has a blue ring as far as a column
// without guards looks. A built one with power sends a green ring out to its range every 256 rounds: a quarter sine in
// 128 of them, then it fades for 15.
std::vector<RangeRing> range_rings(const World& world, const std::vector<Ghost>& ghosts, Deck deck) {
    std::vector<RangeRing> out;
    const float fresh = static_cast<float>(world.column_least()) * kCellSize;
    const std::array<float, 3> blue{0, 0, 180 / 255.0f};
    for (const Ghost& ghost : ghosts)
        if (ghost.room && ghost.room->type == "gunner") out.push_back({room_position(*ghost.room), fresh, blue});
    const int beat = world.round() % 256;
    const int grown = static_cast<int>(128 * std::sin(static_cast<float>(std::min(beat, 127)) * kPi / 256));
    const int green = beat < 128 ? 127 : (119 - 8 * beat) & 0xff;
    for (const Room& room : world.rooms()) {
        if (room.at.type != "gunner" || room.at.deck != deck) continue;
        if (!room.built()) {
            out.push_back({room_position(room.at), fresh, blue});
        } else if (room.working() && beat < 143) {
            const float radius = static_cast<float>(world.column_range()) * kCellSize * static_cast<float>(grown) / 128;
            out.push_back({room_position(room.at), radius, {0, static_cast<float>(green) / 255, 0}});
        }
    }
    return out;
}

std::vector<CounterSteam> counter_steams(const World& world, Deck deck) {
    std::vector<CounterSteam> out;
    for (const Room& room : world.rooms())
        if (room.at.deck == deck)
            if (const std::optional<Vec3> at = counter_steam(room))
                out.push_back({{at->x * kCellSize, at->y * kCellSize, -at->z}, room.faulty});
    return out;
}

std::vector<MedidroidPose> medidroids(const World& world, float fraction, Deck deck) {
    std::vector<MedidroidPose> out;
    const auto units = [](const std::array<int, 3>& p) {
        return Vec3{static_cast<float>(p[0]) / 256, static_cast<float>(p[1]) / 256, -static_cast<float>(p[2]) / 256};
    };
    for (const Room& room : world.rooms()) {
        if (room.at.deck != deck) continue;
        for (size_t i = 0; i < room.medidroids.size() && i < room.at.fittings.size(); ++i) {
            const Fitting& piece = room.at.fittings[i];
            if (piece.type != "health_charts") continue;
            const Medidroid& m = room.medidroids[i];
            const Vec3 from = units(m.before), to = units(m.at);
            MedidroidPose pose;
            pose.x = piece.x, pose.y = piece.y;
            pose.at = {from.x + (to.x - from.x) * fraction, from.y + (to.y - from.y) * fraction,
                       from.z + (to.z - from.z) * fraction};
            const auto patient = std::find_if(world.peeps().begin(), world.peeps().end(),
                                              [&](const Peep& p) { return p.number == m.patient; });
            if (m.state == Medidroid::State::kTreats && m.count > 0 && patient != world.peeps().end()) {
                pose.left = 200 * (1 - (static_cast<float>(m.count - 1) + fraction) / float{Medidroid::kTreatRounds});
                const PeepSize size = peep_size(patient->race);
                pose.height = size.height, pose.radius = size.radius;
                pose.patient = units(m.towards);
                pose.patient.z = 0;
            }
            out.push_back(pose);
        }
    }
    return out;
}

SecurityPose security(const World& world, float fraction, Deck deck) {
    SecurityPose out;
    for (size_t i = 0; i < world.rooms().size(); ++i) {
        const Room& room = world.rooms()[i];
        if (room.at.type != "brig" || room.at.deck != deck || !room.built()) continue;
        if (room.working()) out.fields.push_back({room.at.x, room.at.y, room.size.along, room.size.across});
        for (size_t k = 0; k < room.at.fittings.size(); ++k) {
            if (room.at.fittings[k].type != "cell") continue;
            SecurityPose::Cell cell;
            cell.piece = room.at.fittings[k];
            for (const Peep& p : world.peeps()) {
                if (p.job != Peep::Job::kUse || p.target != static_cast<int>(i) || p.place != static_cast<int>(k))
                    continue;
                cell.open = world.cell_door(p, fraction);
                if (cell.open <= 0) cell.race = mugshot(p.race);
            }
            out.cells.push_back(cell);
        }
    }
    const auto chest = [](const Peep& p) {
        return Vec3{(p.x + 0.5f) * kCellSize, (p.y + 0.5f) * kCellSize,
                    -0.7f * static_cast<float>(peep_size(p.race).height)};
    };
    for (const Peep& p : world.peeps()) {
        if ((p.job != Peep::Job::kAttack && p.job != Peep::Job::kSmash) || p.deck != deck) continue;
        const int since = since_shot(p.race, p.busy);
        if (since < 0) continue;
        const float age = static_cast<float>(since) + fraction;
        // The exe, 0x5CFF10: the streak is 0.2 + 0.8 x the beam's strength long.
        const auto length = [&](int x, int y) { return 0.2f + 0.8f * static_cast<float>(world.laser_power(p, x, y)); };
        if (p.job == Peep::Job::kSmash) {
            const RoomPlacement& room = world.rooms()[static_cast<size_t>(p.target)].at;
            Vec3 at = room_position(room);
            at.z = -kColumnGun;
            out.shots.push_back({chest(p), at, age, length(room.x, room.y), p.side});
            continue;
        }
        const auto victim = std::find_if(world.peeps().begin(), world.peeps().end(),
                                         [&](const Peep& o) { return o.number == p.target; });
        if (victim != world.peeps().end())
            out.shots.push_back({chest(p), chest(*victim), age, length(victim->x, victim->y), p.side});
    }
    for (const Room& room : world.rooms()) {
        const int age = world.round() - room.fired;
        if (room.at.type != "gunner" || room.at.deck != deck || age >= kShotRounds) continue;
        for (const Peep& victim : world.peeps()) {
            if (victim.number != room.watches) continue;
            Vec3 from = room_position(room.at), to = chest(victim);
            to.x = beside(to.x, from.x);
            const float length = std::max(1.0f, std::hypot(to.x - from.x, to.y - from.y));
            from.x += (to.x - from.x) / length * kColumnMuzzle, from.y += (to.y - from.y) / length * kColumnMuzzle;
            from.z = -kColumnGun;
            out.shots.push_back({from, to, static_cast<float>(age) + fraction});
        }
    }
    for (const Blast& b : world.blasts())
        if (b.deck == deck)
            out.blasts.push_back({{(b.x + 0.5f) * kCellSize, (b.y + 0.5f) * kCellSize, 0},
                                  static_cast<float>(world.round() - b.round) + fraction});
    for (const Razing& r : world.razings())
        if (r.deck == deck)
            out.razed.push_back({{r.x * kCellSize, r.y * kCellSize, 0},
                                 r.size,
                                 static_cast<float>(world.round() - r.round) + fraction});
    return out;
}

SkyPose sky(const World& world, float fraction) {
    SkyPose out;
    const float now = static_cast<float>(world.round()) + fraction;
    const auto ground = [&](float x, float y) { return Vec3{x, y, -ground_height(world.land(), x, y)}; };
    for (const Rock& r : world.rocks(Deck::kBio, fraction)) out.rocks.push_back({r.at, now, r.seed});
    for (const Impact& i : world.impacts())
        out.impacts.push_back({ground(static_cast<float>(i.x), static_cast<float>(i.y)),
                               static_cast<float>(world.round() - i.round) + fraction,
                               static_cast<uint32_t>(i.x + i.y)});
    for (const Burnt& b : world.burnt())
        out.burnt.push_back({ground((b.x + 0.5f) * kCellSize, (b.y + 0.5f) * kCellSize),
                             static_cast<float>(world.round() - b.round) + fraction, 0});
    return out;
}

std::vector<CratePose> crate_poses(const World& world, float fraction, Deck deck) {
    std::vector<CratePose> out;
    for (const CrateShow& show : world.crate_shows()) {
        if (show.crate.deck != deck) continue;
        const float now = static_cast<float>(world.round()) + fraction;
        CratePose pose{show.crate, "crateopen"};
        pose.rounds = now - static_cast<float>(show.opened);
        if (show.ends < 0 || now < static_cast<float>(show.ends)) {
            pose.sheet = std::min(1.0f, pose.rounds / kCrateOpening);
            if (pose.sheet < 1) pose.take = "crateopening", pose.progress = pose.sheet;
        } else if (show.used) {
            pose.take = "folddown", pose.sheet = 1;
            pose.progress = pose.fade = std::min(1.0f, (now - static_cast<float>(show.ends)) / kCrateFolding);
        } else {
            pose.take = "crateclosing";
            pose.progress = std::min(1.0f, (now - static_cast<float>(show.ends)) / kCrateClosing);
            pose.sheet = 1 - pose.progress;
        }
        out.push_back(pose);
    }
    // What is researched lies on the projector until it is found out. The exe turns it by 3 of 1024 a round
    // (Projectah::Update 0x415160; that a full turn is 1024 is measured in a video of mission 5).
    const float turn = -std::fmod(6 * (static_cast<float>(world.round()) + fraction), 2048.0f);
    for (const Room& lab : world.rooms()) {
        if (lab.at.deck != deck || lab.studies.empty() || !lab.sample) continue;
        for (const Fitting& piece : lab.at.fittings) {
            if (piece.type != "projector") continue;
            CratePose pose{*lab.sample, ""};
            pose.crate.x = piece.x, pose.crate.y = piece.y, pose.crate.deck = deck;
            pose.analysed = true, pose.turn = turn;
            out.push_back(pose);
            break;
        }
    }
    return out;
}

std::vector<HoldPose> cargo_holds(const World& world, float fraction, Deck deck) {
    std::vector<HoldPose> out;
    constexpr float kUnit = CargoDroid::kUnit;
    const auto between = [&](int before, int now) {
        return (static_cast<float>(before) + static_cast<float>(now - before) * fraction) / kUnit;
    };
    for (const Room& room : world.rooms()) {
        if (room.at.type != "cargo_bay" || room.at.deck != deck || !room.built()) continue;
        const CargoDroid& d = room.droid;
        HoldPose pose;
        pose.x = room.at.x, pose.y = room.at.y;
        pose.droid = {between(d.before[0], d.at[0]), between(d.before[1], d.at[1]), between(d.before[2], d.at[2])};
        // The exe, 0x61C980: waiting it hovers. assumption: at 30 pictures a second, it counts pictures there.
        if (d.state == CargoDroid::State::kRest) {
            const float pictures = (static_cast<float>(world.round()) + fraction) * 30 / World::kRoundsPerSecond;
            pose.droid.z += 17 * std::sin(std::fmod(pictures, 1024.0f) * 2 * kPi / 1024);
        }
        int way = (d.turn - d.turn_before) & (2048 * CargoDroid::kUnit - 1);
        if (way > 1024 * CargoDroid::kUnit) way -= 2048 * CargoDroid::kUnit;
        pose.turn = between(d.turn_before, d.turn_before + way);
        pose.barrier =
            static_cast<float>(d.barrier_before) + static_cast<float>(d.barrier - d.barrier_before) * fraction;
        pose.reach = between(d.reach_before, d.reach);
        for (const StoredCrate& stored : room.at.cargo) {
            if (!stored.waiting) continue;
            // On the droid once it is beside the crate, until it is in its place.
            const bool taken = d.state == CargoDroid::State::kStows ||
                               (d.state == CargoDroid::State::kFetches && d.reach < d.reach_before);
            if (stored.slot == d.slot && taken)
                pose.carried = stored.crate.type;
            else if (stored.slot == d.handed)
                pose.handed = stored.crate.type;
        }
        out.push_back(std::move(pose));
    }
    return out;
}

std::vector<Occupancy> occupancies(const World& world, float fraction, Deck deck) {
    std::vector<Occupancy> out;
    for (size_t i = 0; i < world.rooms().size(); ++i) {
        const Room& room = world.rooms()[i];
        const bool hotel = hotel_stars(room.at.type) > 0;
        if (room.at.deck != deck || !room.built()) continue;
        if (room.at.type == "viewing_gallery") {
            out.push_back({room.at.x, room.at.y, 0, static_cast<float>(room.shutter)});
            continue;
        }
        if (!hotel && room.at.type != "lavotron") continue;
        Occupancy o{room.at.x, room.at.y};
        o.door = (room.door - room.door_moved * (1 - fraction)) / World::kDoorSteps;
        for (const Peep& p : world.peeps()) {
            if (p.job != Peep::Job::kUse || p.target != static_cast<int>(i)) continue;
            if (hotel && p.place >= 0) o.lit |= 1 << p.place;
            if (!hotel && p.busy >= world.walk_in(p)) o.lit |= 1;
        }
        out.push_back(o);
    }
    return out;
}

std::vector<Rise> rises(const World& world, Deck deck) {
    std::vector<Rise> out;
    for (const Room& room : world.rooms())
        if (room.at.deck == deck && !room.built())
            out.push_back({room.at.x, room.at.y, static_cast<float>(room.work) / static_cast<float>(room.work_needed)});
    return out;
}

}  // namespace startopia
