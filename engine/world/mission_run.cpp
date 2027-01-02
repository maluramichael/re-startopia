#include <re/ci_path.h>

#include "world/mission_run.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <map>
#include <numeric>
#include <stdexcept>

#include "core/bytes.h"
#include "world/class_data.h"

namespace startopia {
namespace {

// The words of the original's status line when a merchant finds no star dock to land at.
constexpr const char* kShipDetected = "trade_shipdetected";
constexpr int kTurnsPerRound = 4;         // the script counts 24 turns a second
constexpr int kShortMessageRounds = 120;  // "say !"
constexpr size_t kNoBlock = static_cast<size_t>(-1);

bool ends_with(const std::string& s, const std::string& end) {
    return s.size() > end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0;
}

// "set x [value] after say ..." and "trigger :l after say ...": where "after" stands, or the size.
size_t after_at(const Words& w) {
    for (size_t i = 2; i < w.size(); ++i)
        if (lower(w[i]) == "after") return i;
    return w.size();
}

// "set x 1 say ..." without "after" (mission 9): the exe takes no command behind the value, so the line fails and
// nothing is set or said (0x4EB110).
bool broken_set(const Words& w) {
    return lower(w[0]) == "set" && after_at(w) == w.size() && w.size() > 3 &&
           std::any_of(w.begin() + 3, w.end(), [](const std::string& word) { return lower(word) == "say"; });
}

// How many meteors and how strong a quake if the script does not say (the exe's METEOR_SHOWER_QUANTITY and 0x4ED9C0).
constexpr int kMeteors = 25, kQuakeStrength = 5;

constexpr const char* kCommands[] = {
    "title",        "disallow",      "place_room",   "placeroom",     "exterior_graphics",
    "clear",        "placeportable", "set",          "discover",      "place_peep",
    "say",          "say2",          "sayx",         "unsayx",        "cam_pos",
    "unlock",       "trader",        "incoming",     "trigger",       "win",
    "lose",         "addenergy",     "disable",      "allow",         "status_message",
    "show_counter", "tutorial",      "pbuffer",      "evaporate",     "multitrigger",
    "load_builds",  "load_class",    "load_moods",   "meteor_shower", "quake",
    "evacuate",     "unsay",         "hide_counter", "disble"};  // a typo in mish07-2; the exe knows no such command
                                                                 // either (0x4E5BC0)

int need_named(const std::string& name) {
    constexpr const char* kNames[] = {"mind",  "body", "soul",   "love",       "nourishment",
                                      "sleep", "fun",  "toilet", "drunkenness"};
    for (int n = 0; n < kNeeds; ++n)
        if (name == kNames[n]) return n;
    throw std::runtime_error("unknown mood in a mission script: " + name);
}

// One value of a command that may be a calculation in brackets, from w[i] on; i ends on its last word.
Words one_value(const Words& w, size_t& i) {
    Words value{w.at(i)};
    for (int open = value[0] == "("; open > 0; open += value.back() == "(" ? 1 : value.back() == ")" ? -1 : 0)
        value.push_back(w.at(++i));
    return value;
}

// The free cell nearest to (x, y), by rings around it. false if there is none.
bool free_near(const World& world, Deck deck, int& x, int& y) {
    const int cx = x, cy = y;
    for (int radius = 0; radius < kSegmentCellsAcross; ++radius)
        for (y = cy - radius; y <= cy + radius; ++y)
            for (x = cx - radius; x <= cx + radius; ++x)
                if (world.free_cell(deck, x, y)) return true;
    return false;
}

// Average of a need or the number of the peeps the words ask for: "race grey allset resident mood mind roger"
// (the exe, 0x4E8680). No race named: all of them. "stationwide" is read past, as there.
int peep_statistic(const std::vector<const World*>& stations, const Words& w) {
    std::vector<std::string> races;
    std::optional<bool> resident;
    bool dead = false;
    int need = -1;
    for (size_t i = 1; i + 1 < w.size(); ++i) {
        if (w[i] == "race" || w[i] == "stationwide") {  // "stationwide": the caller has chosen the stations
            continue;
        } else if ((w[i] == "allset" || w[i] == "allunset") && (w[i + 1] == "resident" || w[i + 1] == "dead")) {
            const bool set = w[i] == "allset";
            if (w[++i] == "resident")
                resident = set;
            else
                dead = set;
        } else if (w[i] == "mood") {
            need = need_named(w[++i]);
        } else {
            races.push_back(w[i]);
        }
    }
    // ponytail: who has died is a body in a crate here (beam.cpp) and no peep, so none is counted. That serves "as many
    // dead spies as there are spies"; mission 10's "= 7" needs the dead counted.
    if (dead) return 0;
    int count = 0, sum = 0;
    for (const World* station : stations)
        for (const Peep& p : station->peeps()) {
            if (resident && p.resident != *resident) continue;
            const std::string& race = p.spy ? "spy" : p.race;  // an agent is of its own race, whatever it looks like
            if (!races.empty() && std::find(races.begin(), races.end(), race) == races.end()) continue;
            ++count;
            if (need >= 0) sum += p.needs[static_cast<size_t>(need)];
        }
    if (need < 0) return count;
    return count ? sum / count : 0;
}

}  // namespace

MissionRun::MissionRun(const std::string& game_dir, int mission, const ScriptOptions& options, int player)
    : options_(options), player_(player) {
    char folder[32];
    std::snprintf(folder, sizeof(folder), "/missions/%02d/", mission);
    folder_ = game_dir + folder;
    shared_ = game_dir + "/missions/00/";
    for (ScriptBlock& read : load_mission_script(game_dir, mission, options, player)) {
        Block block;
        block.label = read.label;
        for (const Words& condition : read.conditions) block.conditions.push_back(parse_term(condition));
        for (const Words& w : read.commands) {
            const std::string name = lower(w[0]);
            if (std::none_of(std::begin(kCommands), std::end(kCommands), [&](const char* c) { return name == c; }))
                throw std::runtime_error("unknown mission script command: " + name);
            const size_t end = after_at(w);
            if (name == "set" && end > 2 && !broken_set(w)) parse_term(Words(w.begin() + 2, w.begin() + end));
        }
        block.commands = std::move(read.commands);
        blocks_.push_back(std::move(block));
    }
    if (player == 1) add_opponents(game_dir, mission);
}

// The exe, 0x4D9170: every player has a script of its own, the human "mishNN.txt", the others "mishNN-<player>.txt".
void MissionRun::add_opponents(const std::string& game_dir, int mission) {
    for (int player = 2; player <= 4; ++player) {
        char file[32];
        std::snprintf(file, sizeof(file), "mish%02d-%d.txt", mission, player);
        if (!std::ifstream(re::ci_path(folder_ + file))) return;
        const ClassData data = load_class_data(game_dir, mission);
        int others = data.number("AI_PLAYERS");
        // A sandbox has as many as its rules ask for, at most those (the exe, Level::Start 0x4BB9A0).
        if (mission == kSandboxMission) others = std::min(others, option("opt_number_of_ais"));
        if (player > 1 + others) return;
        auto other = std::make_unique<MissionRun>(game_dir, mission, options_, player);
        MissionStart start = load_mission(game_dir, mission, options_, player);
        start.portables.clear();  // its script sets them down, as the human's does
        // The tuning is one for all: the files a sandbox's difficulty loads in the human's script count for everyone.
        const MissionStart human = load_mission(game_dir, mission, options_);
        start.loads.insert(start.loads.begin(), human.loads.begin(), human.loads.end());
        other->station_ = std::make_unique<World>(game_dir, mission, start, kOracleLevelSeed, player);
        const int race = data.number("AI_PLAYER" + std::to_string(player - 1) + "_RACE") - 5;
        if (race >= 0 && race < static_cast<int>(std::size(kRaces))) other->race_ = kRaces[race];
        other->computer_ =
            std::make_unique<Computer>(kOracleLevelSeed + 100 + static_cast<uint32_t>(player), other->race_);
        opponents_.push_back(std::move(other));
    }
}

void MissionRun::seat(World& world) {
    seats_ = {{&world, this}};
    for (const auto& other : opponents_) seats_.push_back({other->station_.get(), other.get()});
    std::array<std::array<int, 16>, 3> holders{};
    for (size_t k = 0; k < seats_.size(); ++k) {
        const World& of = *seats_[k].world;
        for (const Deck deck : {Deck::kSub, Deck::kMid, Deck::kBio})
            for (int segment = 0; segment < 16; ++segment)
                if (of.span(deck).has(of.segment_numbered(segment)))
                    holders[static_cast<size_t>(deck)][static_cast<size_t>(segment)] = static_cast<int>(k) + 1;
    }
    for (size_t k = 0; k < seats_.size(); ++k) war_.unlocked[k] = seats_[k].world->unlocked();
    for (const Seat& s : seats_) s.world->set_holders(holders), s.world->set_war(war_);
    // Friends with open doors lend each other their plans.
    for (const Seat& s : seats_) {
        std::vector<const World*> lenders;
        for (const Deck deck : {Deck::kSub, Deck::kMid, Deck::kBio})
            for (const int n : {s.world->span(deck).first - 1, s.world->span(deck).end()}) {
                const int other = s.world->neighbour(deck, n);
                if (s.world->open_to(deck, n) && !war_.at(s.world->player(), other))
                    lenders.push_back(seats_[static_cast<size_t>(other)].world);
            }
        s.world->set_lenders(std::move(lenders));
    }
    for (const auto& other : opponents_) other->seats_ = seats_;
}

void MissionRun::trigger(World& world, const std::string& label) {
    for (size_t i = 0; i < blocks_.size(); ++i)
        if (blocks_[i].label == label && depth_ < 4) {
            ++depth_;
            run(world, i);
            --depth_;
            break;
        }
}

void MissionRun::warn(const World& world, const char* key) {
    Message m;
    m.keys = {key};
    m.expires = world.round() + kShortMessageRounds;
    post(std::move(m));
}

void MissionRun::step(World& world) {
    // The human's script: the war goes over the others' stations too.
    if (!opponents_.empty()) seat(world), wage(world);
    // What VAL says when a bomb appears and when one goes off.
    for (const PortablePlacement& p : world.portables)
        if (p.fuse && p.landed == world.round()) warn(world, "general_bomb01");
    for (const Blast& b : world.blasts())
        if (b.round == world.round() && !b.meteor) warn(world, "general_explode01");
    for (int unsold = world.take_unsold(); unsold > 0; --unsold) warn(world, "auction_receivednobids");
    for (size_t i = 0; i < messages_.size();) {
        const Message& m = messages_[i];
        if (m.sticky || m.expires < 0 || world.round() < m.expires) {
            ++i;
            continue;
        }
        if (!m.answer.empty()) variables_[m.answer] = kTimedOut;
        if (m.trade && trade_ && !trade_->open) trade_.reset();
        remove(world, i);
    }
    // The merchant whose call nobody has answered yet leaves with the dock or the comsensor (the exe, 0x57DC10).
    const bool lost = trade_ && trade_->merchant && !trade_->open && !world.trading_port();
    if (trade_ && (lost || world.round() >= trade_->departs)) {
        messages_.erase(std::remove_if(messages_.begin(), messages_.end(), [](const Message& m) { return m.trade; }),
                        messages_.end());
        trade_.reset();
        if (lost) passed_by(world);
    }
    for (size_t i = 0; i < blocks_.size(); ++i) {
        Block& block = blocks_[i];
        if (!block.disabled && std::all_of(block.conditions.begin(), block.conditions.end(),
                                           [&](const std::unique_ptr<Term>& t) { return eval(world, *t) != 0; }))
            run(world, i);
    }
    if (tutorial_ && ((tutorial_->wait == Tutorial::Wait::kValue && value(world, {tutorial_->what}) != 0) ||
                      (tutorial_->wait == Tutorial::Wait::kCursor && cursor_ == tutorial_->number) ||
                      (tutorial_->wait == Tutorial::Wait::kMessage &&
                       std::none_of(messages_.begin(), messages_.end(),
                                    [&](const Message& m) { return m.id == tutorial_->number; }))))
        finish_tutorial();
    // A sandbox ends when its time is up, a minute being 360 rounds (the exe, 0x4ADD40), and the best score wins
    // (0x4F4100). assumption: a tie goes to the human.
    const int minutes = option("opt_wintimer");
    if (minutes && result_ == Result::kRunning && world.round() >= minutes * 60 * World::kRoundsPerSecond) {
        final_score_ = score(world);
        const bool best = std::none_of(opponents_.begin(), opponents_.end(), [&](const auto& other) {
            return !war_.is_out(other->player_ - 1) && other->score(*other->station_) > final_score_;
        });
        result_ = best ? Result::kWon : Result::kLost;
        result_key_ = best ? "patch1_timeupwin" : "patch1_timeuplose";
    }
    // Their scripts run before their rounds: an energy node that finds its store empty switches off for good.
    // Assumption: the original's order is the same, its opponents pay their nodes.
    for (const auto& other : opponents_) {
        if (!war_.is_out(other->player_ - 1)) {
            other->step(*other->station_);
            // One that never had an energy collector is not out when its segments are taken, but has nothing to think
            // of.
            if (other->station_->segments() > 0) other->computer_->think(*other->station_, *other);
        }
        other->station_->step();
    }
}

int MissionRun::option(const std::string& name) const {
    const auto found = options_.find(name);
    return found == options_.end() ? 0 : found->second;
}

int MissionRun::score(const World& world) const {
    // Assumption: of the segments only those bought after the first one count.
    return world.energy.stored + 1000 * static_cast<int>(world.peeps().size()) +
           20000 * (world.discoveries() + world.segments() - 1);
}

void MissionRun::run(World& world, size_t block) {
    // A command that fails ends the block.
    for (const Words& w : blocks_[block].commands)
        if (!command(world, block, w)) return;
}

bool MissionRun::command(World& world, size_t block, const Words& w) {
    const std::string name = lower(w[0]);
    const auto arg = [&](size_t i) { return std::stoi(w.at(i)); };
    const size_t end = after_at(w);
    const std::vector<Words> later{Words(w.begin(), w.begin() + static_cast<std::ptrdiff_t>(end))};

    if (broken_set(w)) return false;
    if ((name == "set" || name == "trigger") && end < w.size()) {
        say(world, w, end + 1, later);
    } else if (name == "set") {
        set(world, lower(w.at(1)), Words(w.begin() + 2, w.end()));
    } else if (name == "multitrigger" && !seats_.empty()) {  // in every player's script (the exe, 0x4EB580)
        const std::string label = lower(w.at(1));
        for (const Seat& s : seats_) s.script->trigger(*s.world, label);
    } else if (name == "trigger" || name == "multitrigger") {
        trigger(world, lower(w.at(1)));
    } else if (name == "disable") {
        if (block != kNoBlock) blocks_[block].disabled = true;
    } else if (name == "say" || name == "say2" || name == "sayx") {
        say(world, w, 0, {});
    } else if (name == "unsayx" || name == "unsay") {  // one command in the exe (0x4E5BC0)
        unsay(world, arg(1));
    } else if (name == "incoming") {
        incoming(world, w);
    } else if (name == "placeportable") {
        place_portable(world, w);
    } else if (name == "place_peep") {
        place_peep(world, w);
    } else if (name == "discover") {
        world.discover(lower(w.at(1)));
    } else if (name == "cam_pos") {
        camera_ = std::array<int, 5>{arg(1), arg(2), arg(3), arg(4), arg(5)};
    } else if (name == "unlock") {
        // The offer is one for the whole station, whoever's script makes it (the exe, 0x4FCD40).
        for (size_t i = 1; i < w.size(); ++i) {
            world.offer_segment(world.segment_numbered(arg(i)));
            for (const Seat& s : seats_) s.world->offer_segment(s.world->segment_numbered(arg(i)));
        }
    } else if (name == "meteor_shower" || name == "quake" || name == "evacuate") {
        disaster(world, name, w);
    } else if (name == "allow" || name == "disallow") {
        if (lower(w.at(1)) == "decks") world.lock(deck_named(lower(w.at(2))), name == "disallow");
    } else if (name == "status_message") {
        // Assumption: it goes by itself like a "say !".
        Message m;
        m.keys = {lower(w.at(1))};
        m.expires = world.round() + kShortMessageRounds;
        post(m);
    } else if (name == "show_counter") {
        // "show_counter rehabssofar 2" or "show_counter array deathssofar 6 1".
        // ponytail: assumption, the last number is a place on the screen or a kind of icon; it is not used.
        if (lower(w.at(1)) == "array")
            counters_.push_back({lower(w.at(2)), arg(3)});
        else
            counters_.push_back({lower(w.at(1)), 0});
    } else if (name == "hide_counter") {
        // "hide_counter food_supply_crate_count 4", the numbers as in show_counter.
        const std::string what = lower(w.at(lower(w.at(1)) == "array" ? 2 : 1));
        counters_.erase(
            std::remove_if(counters_.begin(), counters_.end(), [&](const Counter& c) { return c.name == what; }),
            counters_.end());
    } else if (name == "trader") {
        trader(world, w);
    } else if (name == "addenergy") {
        world.energy.take(-std::max(-world.energy.stored, eval(world, *parse_term(w, 1))));
    } else if ((name == "win" || name == "lose") && result_ == Result::kRunning) {
        result_ = name == "win" ? Result::kWon : Result::kLost;
        result_key_ = w.size() > 1 ? lower(w[1]) : "";  // the tutorials name no text
    } else if (name == "tutorial") {
        tutorial(world, w);
    } else if (name == "pbuffer") {
        // Assumption from its use: the number of crates in the pattern buffer goes into the variable.
        variables_[lower(w.at(1))] = static_cast<int>(world.buffer.size());
    } else if (name == "evaporate") {
        evaporate(world, w);
    }
    // title, place_room, exterior_graphics and clear: the start of the mission reads them (load_mission).
    return true;
}

void MissionRun::unsay(World& world, int id) {
    for (size_t i = 0; i < messages_.size();) {
        Message& m = messages_[i];
        if (m.id != id) {
            ++i;
            continue;
        }
        m.sticky = false;
        if (m.hidden) {
            remove(world, i);
        } else {
            m.expires = world.round() + 1;
            ++i;
        }
    }
}

void MissionRun::incoming(const World& world, const Words& w) {
    Message m;
    for (size_t i = 2; i < w.size(); ++i) {
        const std::string word = lower(w[i]);
        if (word == "respond") {
            m.answer = lower(w.at(++i));
            m.choice = true;
        } else if (word == "within") {
            m.expires = world.round() + std::stoi(w.at(++i)) / kTurnsPerRound;
        } else if (word == "icon" || word == "skill") {
            one_value(w, ++i);
        } else if (word != "broadcast") {
            m.keys.push_back(word);
        }
    }
    post(m);
}

void MissionRun::place_portable(World& world, const Words& w) {
    PortablePlacement p = placed_portable(w);
    // Where one stands already, the next goes beside it, as the original sets a sandbox's crates down.
    const bool taken = std::any_of(world.portables.begin(), world.portables.end(), [&](const PortablePlacement& o) {
        return o.deck == p.deck && o.x == p.x && o.y == p.y;
    });
    int x = p.x, y = p.y;
    if (p.type != "litter" && taken && free_near(world, p.deck, x, y)) p.x = x, p.y = y;
    if (p.type == "litter")
        world.drop_litter(p.deck, p.x, p.y);
    else
        world.add_portable(p);
}

// So many crates of the type vanish: first from the floor, then from the buffer, then from the holds.
void MissionRun::evaporate(World& world, const Words& w) {
    const std::string type = lower(w.at(1));
    for (int left = std::stoi(w.at(2)); left > 0; --left) {
        const auto is = [&](const PortablePlacement& p) { return p.type == type; };
        const auto floor = std::find_if(world.portables.begin(), world.portables.end(), is);
        if (floor != world.portables.end()) {
            world.remove_portable(static_cast<size_t>(floor - world.portables.begin()));
            continue;
        }
        const auto held = std::find_if(world.buffer.begin(), world.buffer.end(), is);
        if (held != world.buffer.end())
            world.buffer.erase(held);
        else
            world.use_up(type, "");
    }
}

// The exe, 0x4ED860, 0x4ED9C0 and 0x4EEB00: "meteor_shower 3 bio_deck 25", "quake 5 3 sub_deck" and "evacuate bio_deck
// 3 60", where every number may be a calculation.
void MissionRun::disaster(World& world, const std::string& name, const Words& w) {
    size_t i = 0;
    const auto next = [&](int otherwise) {
        return ++i < w.size() ? eval(world, *parse_term(one_value(w, i))) : otherwise;
    };
    const auto next_deck = [&]() -> std::optional<Deck> {
        return ++i < w.size() ? std::optional<Deck>(deck_named(lower(w[i]))) : std::nullopt;
    };
    if (name == "meteor_shower") {
        const int segment = world.segment_numbered(next(0));
        const Deck deck = next_deck().value_or(Deck::kBio);
        world.meteor_shower(deck, segment, next(kMeteors));
    } else if (name == "quake") {
        const int strength = next(kQuakeStrength), segment = next(-1);
        world.quake(strength, segment < 0 ? std::nullopt : std::optional<int>(world.segment_numbered(segment)),
                    next_deck());
    } else {
        const Deck deck = next_deck().value_or(Deck::kBio);
        const int segment = world.segment_numbered(next(0));
        world.evacuate(deck, segment, next(0));
    }
}

void MissionRun::set(World& world, const std::string& name, const Words& value) {
    const int v = value.empty() ? 1 : eval(world, *parse_term(value));
    if (name == "energy") {
        world.energy.stored = v;
        return;
    }
    for (const bool every : {false, true}) {
        const std::string suffix = every ? "_every" : "_max";
        if (!ends_with(name, suffix)) continue;
        const std::string race = name.substr(0, name.size() - suffix.size());
        std::array<int, 2>& to = arrivals_[race];  // every, most
        to[every ? 0 : 1] = v;
        world.set_arrivals(race, to[0], to[1]);
    }
    variables_[name] = v;
}

int MissionRun::variable(const std::string& name) const {
    const auto found = variables_.find(name);
    return found == variables_.end() ? 0 : found->second;
}

namespace {

// What the scripts read of the station by name.
const std::map<std::string, int (*)(const World&)> kCounts{
    {"energy", [](const World& world) { return world.energy.stored; }},
    {"curedsofar", [](const World& world) { return world.cured(0); }},
    {"deathssofar", [](const World& world) { return world.deaths(0); }},
    {"arrivalssofar", [](const World& world) { return world.arrived(); }},
    {"portqueuestandard", [](const World& world) { return world.port_queue_standard(); }},
    {"portqueuepriority", [](const World& world) { return world.port_queue_priority(); }},
    {"departuressofar", [](const World& world) { return world.departed(); }},
    {"rehabssofar", [](const World& world) { return world.rehabilitated(); }},
    {"escapessofar", [](const World& world) { return world.escaped(); }},
    // The penitents made so far (the exe, 0x4F5230).
    {"num_suited", [](const World& world) { return world.converted(); }},
    {"convict_count", [](const World& world) { return world.convict_count(); }},
    {"police_scutter_count", [](const World& world) { return world.police_count(); }},
    {"segmentdecks", [](const World& world) { return world.segment_decks(); }},
    // "peep_count" is a counter of its own in the exe ("Peep_Count", 0x4F4370), not a race; mission 6 waits for more
    // than eight before Arona comes. assumption: it counts what normal_peep_count counts.
    {"peep_count", [](const World& world) { return static_cast<int>(world.peeps().size()); }},
    {"normal_peep_count", [](const World& world) { return static_cast<int>(world.peeps().size()); }},
    {"resident_count", [](const World& world) { return world.resident_count(); }},
    {"room_count", [](const World& world) { return world.room_count(); }},
    // Hired zedem (the exe, 0x4F3F50).
    {"residentmonkscount", [](const World& world) { return world.temple_monks(); }},
    {"num_ascensions", [](const World& world) { return world.ascensions(); }},
    {"scutter_count", [](const World& world) { return world.scutter_count(); }},
    // Both kinds of rubbish (the exe, 0x4F3F40).
    {"junk_count", [](const World& world) { return world.cargo("junk") + static_cast<int>(world.litter().size()); }},
    {"litter_count", [](const World& world) { return static_cast<int>(world.litter().size()); }},
    // Cargo, though its name has no "crate" (the exe, 0x403400, kind 13). Reads 0 in a game: the gem slugs that drop
    // it there (0x419360) do not do so here yet.
    {"turdite_count", [](const World& world) { return world.cargo("turdite"); }},
    {"vermin_count",
     [](const World& world) {
         return static_cast<int>(
             std::count_if(world.vermin().begin(), world.vermin().end(), [](const Vermin& v) { return !v.memau; }));
     }},
    {"blueprint_count", [](const World& world) { return world.sites(); }},
    {"lift_count", [](const World& world) { return world.lifts(); }},
};

}  // namespace

int MissionRun::value(const World& world, const Words& w) const {
    const std::string& name = w[0];
    if (name == "turn") return world.round() * kTurnsPerRound;
    if (name.rfind("opt_", 0) == 0) return option(name);
    // The exe, 0x4F4070: those who hold anything and are not out.
    if (name == "players") {
        int count = 0;
        for (size_t i = 0; i < seats_.size(); ++i)
            count += !war().is_out(static_cast<int>(i)) && seats_[i].world->segments() > 0;
        return std::max(1, count);
    }
    if (name == "human") return player_ == 1;
    if (name == "enemy_count") {  // the exe, 0x4F5170
        int count = 0;
        for (int i = 0; i < static_cast<int>(seats_.size()); ++i)
            count += i != player_ - 1 && war().at(player_ - 1, i) > 0;
        return count;
    }
    if (name == "sandbox_score") return score(world);
    if (name == "discovery_count") return world.discoveries();
    if (name == "decksegmentcount") {  // of all players (the exe, 0x4F3FB0)
        if (seats_.empty()) return world.segment_decks();
        int decks = 0;
        for (size_t i = 0; i < seats_.size(); ++i)
            if (!war().is_out(static_cast<int>(i))) decks += seats_[i].world->segment_decks();
        return decks;
    }
    if (name == "cargoexists") return world.cargo(w[1], w[2]);
    if (name == "pbuffer_size") return static_cast<int>(world.buffer.size());
    if (name == "peepstat") {
        std::vector<const World*> stations{&world};
        if (!seats_.empty() && std::find(w.begin(), w.end(), "stationwide") != w.end()) {
            stations.clear();
            for (const Seat& s : seats_) stations.push_back(s.world);
        }
        return peep_statistic(stations, w);
    }
    if (name == "array") return array_value(world, w);
    if (name[0] == '@') return world.level(name);
    if (name == "rnd") return dice_.next();
    if (const auto found = kCounts.find(name); found != kCounts.end()) return found->second(world);
    if (ends_with(name, "_crate_count")) return world.cargo(name.substr(0, name.size() - 6));
    if (ends_with(name, "_count")) {
        std::string what = name.substr(0, name.size() - 6);
        const std::string standing = "not_destroyed_";
        if (what.compare(0, standing.size(), standing) == 0) return world.standing(what.substr(standing.size()));
        if (what.compare(0, 5, "tree_") == 0 || what.compare(0, 5, "bush_") == 0) return world.plant_count(what);
        // A kind of peep or a piece of furniture, "love_chair_count": no name is both.
        return room_known(what) ? world.count(what) : world.peep_count(what) + world.fitted(what);
    }
    return variable(name);
}

// "array <name> <index>".
int MissionRun::array_value(const World& world, const Words& w) const {
    const int i = std::stoi(w[2]);
    if (w[1] == "ownsubdeck" || w[1] == "ownmiddeck" || w[1] == "ownbiodeck") {
        const Deck deck = w[1] == "ownsubdeck" ? Deck::kSub : w[1] == "ownmiddeck" ? Deck::kMid : Deck::kBio;
        // The number of the player that holds it, 0: nobody (the exe, 0x4F3E60).
        const auto holds = [&](const World& of) { return of.span(deck).has(of.segment_numbered(i)); };
        if (seats_.empty()) return holds(world) ? player_ : 0;
        for (size_t k = 0; k < seats_.size(); ++k)
            if (holds(*seats_[k].world)) return static_cast<int>(k) + 1;
        return 0;
    }
    if (w[1] == "curedsofar") return world.cured(i);
    if (w[1] == "deathssofar") return world.deaths(i);
    if (w[1] == "arrivalssofar") return world.arrived(i);
    if (w[1] == "departuressofar") return world.departed(i);
    if (w[1] == "rehabssofar") return world.rehabilitated(i);
    if (w[1] == "escapessofar") return world.escaped(i);
    throw std::runtime_error("unknown array in a mission script: " + w[1]);
}

int MissionRun::eval(const World& world, const Term& t) const {
    if (t.kind == Term::Kind::kNumber) return t.number;
    if (t.kind == Term::Kind::kValue) return value(world, t.value);
    const int a = eval(world, *t.left), b = eval(world, *t.right);
    switch (t.kind) {
        case Term::Kind::kAdd:
            return a + b;
        case Term::Kind::kSub:
            return a - b;
        case Term::Kind::kMul:
            return a * b;
        case Term::Kind::kDiv:
            return b ? a / b : a;  // as the original
        case Term::Kind::kMod:
            return b ? a % b : 0;
        case Term::Kind::kEqual:
            return a == b;
        case Term::Kind::kNotEqual:
            return a != b;
        case Term::Kind::kLess:
            return a < b;
        default:
            return a > b;
    }
}

void MissionRun::tutorial(const World& world, const Words& w) {
    Tutorial t;
    t.key = lower(w.at(1));
    size_t i = 2;
    if (i < w.size() && lower(w[i]) == "set") {
        t.variable = lower(w.at(i + 1));
        t.value = std::stoi(w.at(i + 2));
        i += 3;
    }
    if (i < w.size()) {
        const std::string word = lower(w[i]);
        const std::string next = i + 1 < w.size() ? lower(w[i + 1]) : "";
        if (word == "special" && next == "placeroom") {
            // The number picks the state: a plan laid down, held, being drawn, being resized.
            constexpr int kStates[] = {0x56, 0x55, 0x57, 0x58, 0x59};
            const int n = i + 2 < w.size() ? std::stoi(w[i + 2]) : 0;
            t.wait = Tutorial::Wait::kCursor;
            t.number = kStates[n >= 0 && n < 5 ? n : 0];
        } else if (word == "special") {
            t.wait = Tutorial::Wait::kValue;
            t.what = next;
        } else if (word == "message") {
            t.wait = Tutorial::Wait::kMessage;
            t.number = std::stoi(next);
        } else {
            t.wait = Tutorial::Wait::kDid;
            t.what = word;
            for (size_t n = i + 1; n < w.size() && word.compare(0, 4, "find") == 0; ++n) t.what += " " + lower(w[n]);
            // With nothing of the kind to point at the original waits for the right button.
            if ((word == "findportable" && std::none_of(world.portables.begin(), world.portables.end(),
                                                        [&](const PortablePlacement& p) { return p.type == next; })) ||
                (word == "findroom" && !world.count(next)) || (word == "findpeep" && !world.peep_count(next)))
                t.wait = Tutorial::Wait::kClick;
        }
    }
    tutorial_ = std::move(t);
}

void MissionRun::finish_tutorial() {
    if (!tutorial_) return;
    if (!tutorial_->variable.empty()) variables_[tutorial_->variable] = tutorial_->value;
    tutorial_.reset();
}

void MissionRun::dismiss_tutorial() {
    if (tutorial_ && tutorial_->wait == Tutorial::Wait::kClick) finish_tutorial();
}

void MissionRun::did(const std::string& what) {
    // "findportable scutter_crate" names no content: any will do.
    if (tutorial_ && tutorial_->wait == Tutorial::Wait::kDid &&
        (what + " ").compare(0, tutorial_->what.size() + 1, tutorial_->what + " ") == 0)
        finish_tutorial();
}

void MissionRun::cursor(int state) {
    cursor_ = state;
    // At once: the state may be another one before the next round.
    if (tutorial_ && tutorial_->wait == Tutorial::Wait::kCursor && state == tutorial_->number) finish_tutorial();
}

void MissionRun::post(Message message) {
    message.number = ++numbers_;
    messages_.push_back(std::move(message));
}

// "place_peep race [resident] [convict] [mood need value] ... [skill n] ... [infected disease] [transport]
// [x y deck [angle]]", a value in brackets may be a calculation.
void MissionRun::place_peep(World& world, const Words& w) {
    Guest guest;
    const auto number = [&](size_t i) { return std::stoi(w.at(i)); };
    size_t i = 1;
    guest.race = lower(w.at(i));
    if (guest.race == "(" || number_word(guest.race)) {
        const int race = eval(world, *parse_term(one_value(w, i))) - 5;
        if (race < 0 || race >= static_cast<int>(std::size(kRaces))) throw std::runtime_error("unknown race number");
        guest.race = kRaces[race];
    }
    bool enemies = false;
    while (++i < w.size()) {
        const std::string word = lower(w[i]);
        if (word == "enemies") {
            enemies = true;
        } else if (i + 2 < w.size() && ends_with(lower(w[i + 2]), "_deck")) {
            guest.at = {number(i), number(i + 1)};
            break;
        }
        // The exe knows both spellings, mission 5 writes the right one.
        if (word == "saboteur" || word == "assasin" || word == "assassin") {
            guest.spy = word == "saboteur" ? Peep::kSaboteur : Peep::kAssassin;
        } else if (word == "convict") {
            guest.convict = true;
        } else if (word == "resident") {
            guest.resident = true;
        } else if (word == "criminal") {
            guest.criminal = true;
        } else if (word == "skill" || word == "loyalty" || word == "dedication") {
            // Mission 5 draws the talents of its scientists: "skill ((rnd%3) + 3)".
            guest.talent[word == "skill"        ? 0
                         : word == "dedication" ? 1
                                                : 2] = eval(world, *parse_term(one_value(w, ++i)));
        } else if (word == "mood") {
            const int need = need_named(lower(w.at(i + 1)));
            i += 2;
            const Words value = one_value(w, i);
            guest.needs[static_cast<size_t>(need)] = std::max(0, eval(world, *parse_term(value)));
        } else if (word == "infected") {
            guest.disease = number(++i);
            if (guest.disease < 1 || guest.disease > 12) throw std::runtime_error("unknown disease in place_peep");
        } else if (number_word(word) && number(i) < 32) {
            guest.transport |= 1 << number(i);
        }
    }
    // A droid without a spot, as the computer players order them: beside the crates of the script (assumption).
    if (!guest.at && (guest.race == "scutter" || guest.race == "police_scutter")) {
        int x = world.span(Deck::kSub).first_cell() + 12, y = 18;
        if (!free_near(world, Deck::kSub, x, y)) return;
        guest.at = {x, y};
    }
    if (!enemies) return world.add_peep(guest);
    // One into the station of everybody this player is at war with, and nowhere if at peace (the exe, 0x435320).
    for (int k = 0; k < static_cast<int>(seats_.size()); ++k)
        if (k != player_ - 1 && war().at(player_ - 1, k) > 0) seats_[static_cast<size_t>(k)].world->add_peep(guest);
}

// w from `from` on is "say [!] [important] [arona] [n] key ...".
void MissionRun::say(const World& world, const Words& w, size_t from, std::vector<Words> after) {
    Message m;
    m.after = std::move(after);
    m.sticky = lower(w.at(from)) == "sayx";
    bool expires = false;
    for (size_t i = from + 1; i < w.size(); ++i) {
        const std::string word = lower(w[i]);
        if (word == "!")
            expires = true;
        else if (word == "important")
            m.sticky = true;
        else if (number_word(word))
            m.id = std::stoi(word);
        else if (word != "arona")
            m.keys.push_back(word);
    }
    if (expires) m.expires = world.round() + kShortMessageRounds;
    post(std::move(m));
}

void MissionRun::remove(World& world, size_t index) {
    const std::vector<Words> after = std::move(messages_[index].after);
    messages_.erase(messages_.begin() + static_cast<std::ptrdiff_t>(index));
    for (const Words& w : after) command(world, kNoBlock, w);
}

const Message* MissionRun::shown() const {
    for (const Message& m : messages_)
        if (!m.hidden) return &m;
    return nullptr;
}

void MissionRun::tick(World& world) {
    for (size_t i = 0; i < messages_.size(); ++i) {
        Message& m = messages_[i];
        if (m.hidden) continue;
        if (m.trade && trade_) trade_->open = true;
        if (!m.answer.empty()) variables_[m.answer] = kYes;
        if (m.sticky)
            m.hidden = true;
        else
            remove(world, i);
        return;
    }
}

void MissionRun::cross(World& world) {
    for (size_t i = 0; i < messages_.size(); ++i) {
        const Message& m = messages_[i];
        if (m.hidden) continue;
        if (!m.choice) return;
        if (m.trade) trade_.reset();
        if (!m.answer.empty()) variables_[m.answer] = kNo;
        remove(world, i);
        return;
    }
}

void MissionRun::reopen() {
    for (Message& m : messages_) m.hidden = false;
}

void MissionRun::passed_by(const World& world) {
    // Assumption: the original's line stands once, however many pass by.
    if (std::any_of(messages_.begin(), messages_.end(),
                    [](const Message& m) { return m.keys == std::vector<std::string>{kShipDetected}; }))
        return;
    Message m;
    m.keys = {kShipDetected};
    m.expires = world.round() + kShortMessageRounds;
    post(m);
}

bool MissionRun::of_use(const World& world, const std::string& type, const std::string& content) {
    if (type == "hard_plan_crate") return room_known(content);
    if (type == "technology_crate") return world.list_price(type, content) > 0;
    return type == "scutter_crate" || type == "furniture_plan_crate" || World::goods(type);
}

void MissionRun::trader(World& world, const Words& w) {
    const Bytes bytes = read_file((std::ifstream(re::ci_path(folder_ + w.at(1))) ? folder_ : shared_) + w.at(1));
    const std::string text(bytes.begin(), bytes.end());
    Trade trade;
    trade.departs = world.round() + std::stoi(w.at(2)) * World::kRoundsPerSecond;
    // Percent and pieces are drawn from the ranges; what is essential is there once, the rest of the pieces go by the
    // ratios. What it wants to buy is a number of pieces of its own, shared out by the second ratio, and at least five
    // of each ware it wants at all (the exe, 0x57BDC0).
    std::array<int, 2> sells{100, 100}, stocks{1, 1}, buys{0, 0}, wants{0, 0};
    const auto draw = [&](const std::array<int, 2>& range) {
        return range[0] + market_.next() % std::max(1, range[1] - range[0] + 1);
    };
    const auto whole = [](const std::string& s) { return s.empty() ? 0 : std::stoi(s); };
    std::vector<int> ratios, wishes;
    int all = 0, pieces = 0, wanted = 0;
    bool goods = false;
    std::string race;
    for (size_t at = 0; at < text.size();) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::vector<std::string> field{""};
        for (const char c : text.substr(at, end - at)) {
            if (c == ',')
                field.push_back("");
            else if (c != '\r')
                field.back() += c;
        }
        at = end + 1;
        field.resize(std::max<size_t>(field.size(), 6));
        if (field[0] == "race") race = lower(field[1]);
        if (field[0] == "sell range") sells = {whole(field[1]), whole(field[2])};
        if (field[0] == "stock range") stocks = {whole(field[1]), whole(field[2])}, pieces = draw(stocks);
        if (field[0] == "buy range") buys = {whole(field[1]), whole(field[2])};
        if (field[0] == "wanted range") wants = {whole(field[1]), whole(field[2])}, wanted = draw(wants);
        if (field[0] == "spend range") trade.cash = draw({whole(field[1]), whole(field[2])});
        if (goods && !field[0].empty()) {
            // A scuzzer crate holds a number in the scripts, a name in the lists.
            Goods g{field[0], listed_name(field[1])};
            // A technology goes by the tree's own name, '@' before it as in the scripts' crates (0x57B4B0).
            if (g.type == "technology_crate") g.content = "@" + script_word(field[1]);
            if (g.type == "scutter_crate")
                g.content = g.content == "police_scutter" ? kPoliceScutter : g.content == "memau" ? kMemauCrate : "1";
            if (of_use(world, g.type, g.content)) {
                // "price adjust" moves what it asks and what it pays (the exe, 0x57BDC0).
                const int list = world.list_price(g.type, g.content), adjust = whole(field[4]);
                g.offer = list * std::max(0, draw(buys) + adjust) / 100;
                g.price = list * std::max(0, draw(sells) + adjust) / 100;
                if (whole(field[5]) && pieces > 0) g.stock = 1, --pieces;
                trade.goods.push_back(g);
                ratios.push_back(whole(field[2]));
                all += ratios.back();
                wishes.push_back(whole(field[3]));
            }
        }
        if (field[0] == "type") goods = true;
    }
    // One of the wares, by its share of the ratios.
    const auto one_of = [&](const std::vector<int>& shares, int sum) {
        int left = market_.next() % sum;
        size_t i = 0;
        while (left >= shares[i]) left -= shares[i++];
        return i;
    };
    for (; pieces > 0 && all > 0; --pieces) ++trade.goods[one_of(ratios, all)].stock;
    const int wished = std::accumulate(wishes.begin(), wishes.end(), 0);
    for (; wanted > 0 && wished > 0; --wanted) ++trade.goods[one_of(wishes, wished)].wanted;
    for (Goods& g : trade.goods)
        if (g.wanted > 0) g.wanted = std::max(g.wanted, 5);
    trade.goods.erase(
        std::remove_if(trade.goods.begin(), trade.goods.end(), [](const Goods& g) { return !g.stock && !g.wanted; }),
        trade.goods.end());
    // Only Arona trades without a ship. The others turn round when there is nowhere to land or nobody to call them in
    // (the exe, 0x57E1F0), and all the player hears of it is that one was near.
    trade.merchant = race != "arona";
    if (trade.merchant && !world.trading_port()) return passed_by(world);
    trade_ = std::move(trade);
    messages_.erase(std::remove_if(messages_.begin(), messages_.end(), [](const Message& m) { return m.trade; }),
                    messages_.end());
    Message m;
    m.choice = m.trade = true;
    m.keys = {lower(w.at(3))};
    post(m);
}

bool MissionRun::buy(World& world, size_t item) {
    if (!trade_ || item >= trade_->goods.size()) return false;
    Goods& g = trade_->goods[item];
    if (!g.stock || world.energy.stored < g.price) return false;
    // Into a cargo hold with a free place (the exe, 0x405260), else it is beamed down where the script sets its own
    // crates down, or as near to that as there is room.
    int x = 12, y = 18;
    const int hold = World::storable(g.type) ? world.hold_for(Deck::kSub) : -1;
    if (hold >= 0) {
        const RoomPlacement& at = world.rooms()[static_cast<size_t>(hold)].at;
        x = at.x + 2, y = at.y + 2;
        world.store(static_cast<size_t>(hold), {g.type, g.content, x, y, Deck::kSub, 0});
    } else if (!free_near(world, Deck::kSub, x, y)) {
        return false;
    }
    world.energy.take(g.price);
    world.tag_price(-g.price, x + 0.5f, y + 0.5f);
    trade_->cash += g.price;
    --g.stock, ++g.bought;
    if (hold < 0) world.add_portable({g.type, g.content, x, y, Deck::kSub, 0});
    return true;
}

// The exe, 0x57F840 and 0x580DF0: what was bought from it, it takes back for what it got; else its own price, while it
// has fewer than it wants.
int MissionRun::offer(size_t item) const {
    if (!trade_ || item >= trade_->goods.size()) return 0;
    const Goods& g = trade_->goods[item];
    return g.bought > 0 ? g.price : g.stock < g.wanted ? g.offer : 0;
}

bool MissionRun::sell(World& world, size_t item) {
    const int pays = offer(item);
    if (!trade_ || !pays || trade_->cash < pays) return false;
    Goods& g = trade_->goods[item];
    const auto paid = [&] {
        world.energy.take(-pays);
        trade_->cash -= pays;
        ++g.stock;
        if (g.bought > 0) --g.bought;
        return true;
    };
    for (std::vector<PortablePlacement>* const from : {&world.buffer, &world.portables})
        for (size_t i = from->size(); i-- > 0;) {
            const PortablePlacement crate = (*from)[i];
            if (crate.type != g.type || crate.content != g.content) continue;
            if (from == &world.portables) {
                world.remove_portable(i);
                world.tag_price(pays, crate.x + 0.5f, crate.y + 0.5f);
            } else {
                from->erase(from->begin() + static_cast<std::ptrdiff_t>(i));
            }
            return paid();
        }
    return world.use_up(g.type, g.content) && paid();
}

void MissionRun::close_trade() {
    if (!trade_) return;
    trade_->open = false;
    if (std::all_of(trade_->goods.begin(), trade_->goods.end(), [](const Goods& g) { return !g.stock && !g.wanted; }))
        trade_.reset();
}

std::optional<std::array<int, 5>> MissionRun::take_camera() {
    const std::optional<std::array<int, 5>> out = camera_;
    camera_.reset();
    return out;
}

}  // namespace startopia
