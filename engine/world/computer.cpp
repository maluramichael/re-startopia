// The computer administrator's thinking (the exe's ComputerPlayer, 0x4C6D00): tickets, of which one is thought at
// random, and purchases that wait until there is energy for them.
// ponytail: left out are auctions, research, unblocking rooms, demolishing to make room, adding furniture to a
// standing room and the orders to its droids, which here find their work by themselves.
#include "world/computer.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "core/archive.h"
#include "world/mission_run.h"

namespace startopia {
namespace {

constexpr size_t kMostIdeas = 1000;
constexpr int kRoundsPerMinute = 360;
// The rooms it may build of what it knows, by the exe's numbers. Those the engine has no room of yet it passes over.
constexpr const char* kRooms[] = {
    "port",         "collector", "berth",       "sick_bay", "laboratory", "dry_dock",        "recycler",
    "cargo_bay",    "workshop",  "charger",     "vendor",   "satcom",     "securitycontrol", "disco",
    "hotel_one",    "hotel_two", "hotel_three", "lavotron", "shop_music", "shop_general",    "rough_bar",
    "cocktail_bar", "beer_bar",  "casino",      "brig",     "love_nest",  "viewing_gallery"};
constexpr const char* kCrates[] = {"hard_plan_crate", "furniture_plan_crate", "scutter_crate", "technology_crate"};
constexpr int kScutterCrates = 2;  // its place in kCrates
// A wish for the factory that is no room: the crate of a security scuzzer.
constexpr const char* kBreacher = "security scuzzer";

// Fighters of its own that are at home.
int fighters(const World& world) {
    return static_cast<int>(std::count_if(world.peeps().begin(), world.peeps().end(),
                                          [](const Peep& p) { return p.resident && !p.side && fights(p); }));
}

bool makes(const Product& p, const std::string& wish) {
    if (wish == "scutter_crate") return p.type == wish && p.content != kPoliceScutter;
    if (wish == kBreacher) return p.type == "scutter_crate" && p.content == kPoliceScutter;
    return p.type == "hard_plan_crate" && p.content == wish;
}

// Cells of the rooms of a deck, of all it has to build on (24 across, the walls left out).
float used(const World& world, Deck deck) {
    int cells = 0;
    for (const Room& r : world.rooms())
        if (r.at.deck == deck) cells += r.size.along * r.size.across;
    return static_cast<float>(cells) /
           static_cast<float>(std::max(1, world.span(deck).count) * kSegmentCellsAlong * 24);
}

int first_room(const World& world, const std::string& type) {
    for (size_t i = 0; i < world.rooms().size(); ++i)
        if (world.rooms()[i].at.type == type && world.rooms()[i].built()) return static_cast<int>(i);
    return -1;
}

int crate_on_floor(const World& world, const std::string& type, const std::string& content) {
    for (size_t i = 0; i < world.portables.size(); ++i)
        if (world.portables[i].type == type && (content.empty() || world.portables[i].content == content))
            return static_cast<int>(i);
    return -1;
}

int residents(const World& world, const std::string& race) {
    return static_cast<int>(std::count_if(world.peeps().begin(), world.peeps().end(),
                                          [&](const Peep& p) { return p.resident && p.race == race; }));
}

// How many of a race it takes at most (0x4D3430, 0x4C8B10).
bool wants_more(const World& world, const std::string& race) {
    const int has = residents(world, race);
    const auto pieces = [&](std::initializer_list<const char*> types) {
        int sum = 0;
        for (const char* type : types) sum += world.fitted(type);
        return sum;
    };
    if (race == "salt_hog") return has < 5 * (world.count("workshop") + world.count("recycler"));
    if (race == "grey") return has < pieces({"health_charts", "medi_bed", "x_ray_machine"});
    if (race == "gor") return has < 2 * world.count("securitycontrol");
    if (race == "targ") return has < 2 * world.count("satcom");
    // Four to a segment of bio deck.
    if (race == "karmarama") return !world.locked(Deck::kBio) && has < 4 * world.span(Deck::kBio).count;
    if (race == "turakken")
        return world.count("laboratory") &&
               has < 3 + pieces({"lab_bench", "workstation", "microscope", "matter_replicator"});
    if (race == "siren" || race == "male_siren")
        return residents(world, "siren") + residents(world, "male_siren") < world.count("love_nest");
    // Twelve to a temple (0x4D3430); the first one, which builds it, its script gives it.
    if (race == "zedem_monk") return has < 12 * world.count("temple");
    return false;
}

// Which of its trader's goods is the crate it wishes for, -1: none any more.
int offered(const MissionRun& script, const std::string& type, const std::string& content) {
    const std::optional<Trade>& trade = script.trade();
    if (!trade) return -1;
    const std::vector<Goods>& goods = trade->goods;
    for (size_t i = 0; i < goods.size(); ++i)
        if (goods[i].stock && goods[i].type == type && goods[i].content == content) return static_cast<int>(i);
    return -1;
}

}  // namespace

std::optional<RoomPlacement> room_plan(const World& world, const std::string& type, Deck deck, int from_row) {
    if (type == "brig") return deck == Deck::kSub ? brig_plan(world, 5) : std::nullopt;
    RoomPlacement room{type, 0, 0, deck, 0};
    if (room_scalable(type)) room.along = room.across = std::max(5, room_least(type));
    if (type == "laboratory") room.along = 8;
    // One that stands at a long wall may have the near one, at row 0.
    for (room.y = room_at_wall(type) ? 0 : std::max(1, from_row); room.y < kSegmentCellsAcross - 1; ++room.y)
        for (room.x = world.span(deck).first_cell() + 1; room.x < world.span(deck).end_cell() - 1; ++room.x)
            for (room.quarter_turns = 0; room.quarter_turns < (room_scalable(type) ? 1 : 4); ++room.quarter_turns) {
                if (!world.can_place(room)) continue;
                if (!room_scalable(type)) return room;
                const std::string piece = room_furniture(type).at(0);
                room.fittings = {{"door", room.x + 2, room.y, 0}};
                if (type == "disco") return room;  // nothing but the floor
                // The benches, one for every scientist, along the far wall, and the projector, the analyser, without
                // which the script sends no trader.
                if (type == "laboratory") {
                    room.fittings = {{"door", room.x + 6, room.y, 0}};
                    for (int i = 1; i < room.along; ++i)
                        room.fittings.push_back({"lab_bench", room.x + i, room.y + 4, 2});
                    room.fittings.push_back({piece, room.x + 4, room.y + 1, 0});
                } else if (bar_room(type))
                    // ponytail: only the counter; a room of six has no place for a table beside it.
                    room.fittings.push_back({piece, room.x + 3, room.y + 3, 0});
                else if (piece == "love_chair")
                    room.fittings.insert(room.fittings.end(), {{piece, room.x + 1, room.y + 3, 0},
                                                               {"love_bench", room.x + 4, room.y + 1, 0}});
                else if (piece == "bunk")
                    for (int i = 0; i < 5; ++i) room.fittings.push_back({piece, room.x + i, room.y + 4, 2});
                else
                    room.fittings.insert(room.fittings.end(), {{piece, room.x + 1, room.y + 3, 0},
                                                               {"waiting_couch", room.x + 4, room.y + 1, 0},
                                                               {"waiting_couch", room.x + 4, room.y + 2, 0},
                                                               {"waiting_couch", room.x + 4, room.y + 3, 0}});
                if (piece == "health_charts" && world.can_furnish("dispenser"))
                    room.fittings.push_back({"dispenser", room.x + 3, room.y + 4, 2});
                return room;
            }
    return std::nullopt;
}

std::optional<RoomPlacement> Computer::plan(const World& world, const std::string& room) {
    const int of = static_cast<int>(world.rooms().size()) * 32 + world.segment_decks();
    if (of != full_of_ || world.round() >= full_since_ + kRoundsPerMinute)
        full_.clear(), full_of_ = of, full_since_ = world.round();
    if (std::find(full_.begin(), full_.end(), room) != full_.end()) return std::nullopt;
    for (const Deck deck : {Deck::kSub, Deck::kMid})
        if (const std::optional<RoomPlacement> spot = room_plan(world, room, deck)) return spot;
    full_.push_back(room);
    return std::nullopt;
}

void Computer::queue(Thought what, const std::string& name, int a, int times) {
    for (; times > 0 && ideas_.size() < kMostIdeas; --times) ideas_.push_back({what, name, a});
}

void Computer::wish(Purchase what, const std::string& name, int a) {
    for (const Wish& w : wishes_)
        if (w.what == what && w.name == name && w.a == a) return;
    wishes_.push_back({what, name, a});
}

void Computer::drop(size_t index) {
    const int gone = static_cast<int>(index), last = static_cast<int>(wishes_.size()) - 1;
    if (best_ == gone)
        best_ = -1, best_worth_ = 0, seen_ = 0;
    else if (best_ == last)
        best_ = gone;
    wishes_[index] = wishes_.back();
    wishes_.pop_back();
}

int Computer::afford(const World& world) {
    return world.energy.stored - world.tuned("AI_EMERGENCY_BUFFER_M", 1000) * world.segment_decks() -
           world.tuned("AI_EMERGENCY_BUFFER_C", 0);
}

void Computer::think(World& world, MissionRun& script) {
    if (world.round() && world.round() % kRoundsPerMinute == 0) {
        const int handout =
            world.tuned("AI_HANDOUT_PER_MINUTE", 0) + (afford(world) < 1 ? world.tuned("AI_TOO_POOR_HANDOUT", 500) : 0);
        world.energy.take(-handout);
    }
    if (const std::optional<Trade>& trade = script.trade(); trade && trade->departs != visited_) {
        visited_ = trade->departs;
        queue(Thought::kTrader);
    }
    const int thinks = world.tuned("AI_THINKS_PER_TURN", 4);
    for (int i = 0; i < thinks; ++i) {
        if (ideas_.size() < 10) queue(Thought::kLookAround);
        if (i == 0 && world.round() % 6 == 0) queue(Thought::kLookAround);
        const size_t pick = static_cast<size_t>(draw(static_cast<int>(ideas_.size())));
        const Idea idea = ideas_[pick];
        ideas_[pick] = ideas_.back();
        ideas_.pop_back();
        act(world, idea, script);
        shop(world, script);
    }
}

void Computer::act(World& world, const Idea& idea, MissionRun& script) {
    switch (idea.what) {
        case Thought::kHostile:
            return hostile(world, script);
        case Thought::kLookAround:
            return look_around(world);
        case Thought::kEnergy:
            return energy(world);
        case Thought::kExamine:
            return examine(world);
        case Thought::kBuild:
            return build(world, idea.name);
        case Thought::kUseCrate:
            return use_crate(world, idea.name, kCrates[idea.a]);
        case Thought::kMoreRoom:
            ++crowded_[static_cast<size_t>(idea.a)];
            return wish(Purchase::kSegment, "", idea.a);
        case Thought::kHire:
            return wish(Purchase::kHire, idea.name);
        case Thought::kDroids:
            if (crate_on_floor(world, "scutter_crate", "") >= 0)
                queue(Thought::kUseCrate, "", 2);
            else if (world.scutter_count() <= std::max(5, world.segment_decks() / 2) && world.count("workshop"))
                wish(Purchase::kMake, "scutter_crate");
            return;
        case Thought::kHygiene:
            if (!world.standing("recycler")) queue(Thought::kBuild, "recycler");
            if (world.standing("litter_bin") < static_cast<int>(world.peeps().size()) / 10)
                queue(Thought::kBuild, "litter_bin");
            return;
        case Thought::kBio:
            return bio(world);
        case Thought::kKnownRooms:
            for (const char* room : kRooms)
                if (room_known(room) && world.can_order(room) && !world.standing(room)) queue(Thought::kBuild, room);
            return;
        case Thought::kTrader:
            return trade(world, script);
        case Thought::kWeapons: {
            const int deck = (idea.a % 3 + 3) % 3;
            return arm(world, static_cast<Deck>(deck), (idea.a - deck) / 3);
        }
    }
}

// 0x4CCF10.
void Computer::look_around(World& world) {
    queue(Thought::kEnergy);
    queue(Thought::kExamine, "", 0, 2);
    if (!world.locked(Deck::kBio) && draw(std::max(1, world.tuned("AI_BIO_THINKNESS", 8))) == 0)
        queue(Thought::kBio, "", 0, race_ == "karmarama" ? 2 : 1);
    if (draw(40) == 0) queue(Thought::kKnownRooms);
    // The exe, 0x4CCF10: one time in five.
    if ((enemy_beside(world, Deck::kSub) || enemy_beside(world, Deck::kMid) || enemy_beside(world, Deck::kBio)) &&
        war_dice_.next() % 5 == 0)
        queue(Thought::kHostile);
    // The exe's expand action also unlocks its door to a friend, for free but only when it would grow (0x4D2F20 and
    // 0x4D2B80, door state 1).
    for (const Deck deck : {Deck::kSub, Deck::kMid, Deck::kBio}) {
        if (world.locked(deck)) continue;
        for (const int n : {world.span(deck).first - 1, world.span(deck).end()})
            if (world.locks(deck, n) == std::vector<Lock>{Lock::kUnlock} && would_grow(world, deck))
                world.order_lock(n, deck, Lock::kUnlock);
    }
}

// Unless it is rich, the deck has to be full first; the oftener it found no room, the less so (0x4D2F20).
bool Computer::would_grow(const World& world, Deck deck) const {
    if (world.energy.stored > world.segment_price() * world.tuned("AI_EXPAND_FOR_HELL_OF_IT", 5)) return true;
    // The bio deck asks for no share, but gets at most one segment ahead of the sub deck.
    if (deck == Deck::kBio) return world.span(Deck::kBio).count <= world.span(Deck::kSub).count;
    const float full =
        world.tuned_real(deck == Deck::kSub ? "AI_EXPAND_SUB" : "AI_EXPAND_MID", 0.6f) -
        static_cast<float>(crowded_[static_cast<size_t>(deck)]) * world.tuned_real("AI_EXPAND_RELAX", 0.03f);
    return full <= 0.01f || used(world, deck) >= full;
}

// The exe, 0x4D28D0: AI_FIGHT_<n>_HUMANS and AI_FIGHT_<a>_<b>.
bool Computer::enemy_next_door(const World& world, Deck deck, int n) {
    const int me = world.player(), other = world.neighbour(deck, n);
    if (!world.beyond(deck, n) || other < 0 || other == me) return false;
    if (world.war().is_out(other)) return true;
    const std::string pair = other ? std::to_string(std::min(me, other)) + "_" + std::to_string(std::max(me, other))
                                   : std::to_string(me) + "_HUMANS";
    return world.war().possible && world.tuned(("AI_FIGHT_" + pair).c_str(), 1);
}

bool Computer::enemy_beside(const World& world, Deck deck) {
    return enemy_next_door(world, deck, world.span(deck).first - 1) ||
           enemy_next_door(world, deck, world.span(deck).end());
}

void Computer::hostile(World& world, MissionRun& script) {
    const int me = world.player();
    // The deck its security scuzzer is on, else one where there is somebody to fight.
    const auto breacher =
        std::find_if(world.scuzzers().begin(), world.scuzzers().end(), [](const Scuzzer& s) { return s.police; });
    Deck deck = breacher == world.scuzzers().end() ? Deck::kSub : breacher->deck;
    for (const Deck other : {Deck::kSub, Deck::kMid, Deck::kBio})
        if (!enemy_beside(world, deck) && !world.locked(other) && enemy_beside(world, other)) deck = other;
    for (const int n : {world.span(deck).first - 1, world.span(deck).end()}) {
        if (!enemy_next_door(world, deck, n)) continue;
        const int other = world.neighbour(deck, n);
        const bool out = world.war().is_out(other);
        if (!out && !world.war().at(me, other)) {
            const int might = world.tuned("AI_MIGHT_FIGHT", 800);
            if (might > 0 && war_dice_.next() % might == 0) script.declare_war(other);
            continue;
        }
        if (!out) need_breacher(world, script);
        World& theirs = script.part(other);
        const std::vector<Lock> offered = world.locks(deck, n);
        const auto has = [&](Lock what) { return std::find(offered.begin(), offered.end(), what) != offered.end(); };
        // Only the human can be gone over to.
        if (!other && has(Lock::kRelock)) attack(world, theirs, n);
        if (out) {
            world.order_lock(n, deck, Lock::kCapture);
            continue;
        }
        // Found again: an order or an attack above may have moved the droids.
        const bool none =
            std::none_of(world.scuzzers().begin(), world.scuzzers().end(), [](const Scuzzer& s) { return s.police; });
        if (none || world.lock_order()) continue;
        if (war_dice_.next() % std::max(1, world.tuned("AI_TAKEOVER_DELAY", 5) * 6) != 0) continue;
        if (has(Lock::kBreach)) {
            world.order_lock(n, deck, Lock::kBreach);
        } else if (has(Lock::kCapture)) {
            // It takes what is behind the door if the other is not stronger, else it shuts the door again (the exe,
            // 0x4D11F0; assumption: its five counters are the fighters).
            const int against = fighters(theirs);
            world.order_lock(n, deck, against <= fighters(world) || against < 4 ? Lock::kCapture : Lock::kRelock);
        }
    }
}

// The exe, 0x4CA270: a crate of its own, else one from its factory or a trader.
void Computer::need_breacher(World& world, MissionRun& script) {
    if (world.police_count() > world.cargo(kBeamedScuzzer, kPoliceScutter)) return;
    if (crate_on_floor(world, "scutter_crate", kPoliceScutter) >= 0)
        queue(Thought::kUseCrate, kPoliceScutter, kScutterCrates);
    else if (world.count("workshop"))
        wish(Purchase::kMake, kBreacher);
    else if (offered(script, "scutter_crate", kPoliceScutter) >= 0)
        wish(Purchase::kBuy, kPoliceScutter, kScutterCrates);
}

// Half of its fighters go through the broken door and are set on what keeps the other going (the exe scores
// AI_ATTACK_COLLECTOR 4, AI_ATTACK_FACTORY 4, AI_ATTACK_NODE 1).
void Computer::attack(World& world, World& theirs, int n) {
    const int me = world.player();
    std::vector<int> ready;
    for (const Peep& p : world.peeps())
        if (p.resident && !p.side && fights(p) && !p.patient && !p.crime) ready.push_back(p.number);
    const auto over = [&] {
        return static_cast<int>(std::count_if(theirs.peeps().begin(), theirs.peeps().end(),
                                              [&](const Peep& p) { return p.side == me && fights(p); }));
    };
    int there = over();
    const int most = (there + static_cast<int>(ready.size())) / 2;
    for (size_t i = 0; i < ready.size() && there < most; ++i) there += world.send_over(ready[i], theirs, n);
    for (const char* type : {"collector", "workshop", "collector_node"}) {
        for (size_t i = 0; i < theirs.rooms().size(); ++i) {
            const Room& r = theirs.rooms()[i];
            if (r.at.type != type || r.wear >= kWearMost) continue;
            for (int calls = r.marked[static_cast<size_t>(me)]; calls < std::min(there, kMarkMost); ++calls)
                theirs.mark_room(i, me, 1);
            return;
        }
    }
}

// 0x4CBF10. Too poor: nothing more is hired or built until there is energy again.
void Computer::energy(World& world) {
    if (afford(world) < 1) {
        for (size_t i = wishes_.size(); i-- > 0;)
            if (wishes_[i].what != Purchase::kSegment) drop(i);
        ideas_.erase(
            std::remove_if(ideas_.begin(), ideas_.end(),
                           [](const Idea& i) { return i.what == Thought::kHire || i.what == Thought::kBuild; }),
            ideas_.end());
        return;
    }
    std::vector<size_t> off;
    for (size_t i = 0; i < world.rooms().size(); ++i)
        if (!world.rooms()[i].switched_on && world.rooms()[i].at.type != "port") off.push_back(i);
    if (!off.empty()) world.switch_room(off[static_cast<size_t>(draw(static_cast<int>(off.size())))]);
    if (world.standing("collector") > world.count("collector")) queue(Thought::kDroids);
    if (world.energy.demand > world.energy.supply) queue(Thought::kBuild, "collector");
}

// 0x4D0FC0.
void Computer::examine(World& world) {
    const int what = draw(7);
    if (what < 2)
        examine_peep(world);
    else if (what < 4)
        examine_room(world);
    else if (!world.portables.empty()) {
        const PortablePlacement& p =
            world.portables[static_cast<size_t>(draw(static_cast<int>(world.portables.size())))];
        for (size_t kind = 0; kind < std::size(kCrates); ++kind)
            if (p.type == kCrates[kind]) queue(Thought::kUseCrate, p.content, static_cast<int>(kind));
    }
    if (draw(2) == 0) queue(Thought::kExamine);
}

// 0x4D0280: what somebody lacks decides what it builds.
void Computer::examine_peep(const World& world) {
    const int peeps = static_cast<int>(world.peeps().size());
    const int all = peeps + static_cast<int>(world.scuzzers().size());
    if (!all) return;
    const int pick = draw(all);
    if (pick >= peeps) {
        if (!world.standing("charger")) queue(Thought::kBuild, "charger");
        return;
    }
    const Peep& p = world.peeps()[static_cast<size_t>(pick)];
    // assumption: a room for every twelve people is enough of a kind.
    const auto want = [&](const char* room) {
        if (room_known(room) && world.standing(room) < 1 + peeps / 12) queue(Thought::kBuild, room);
    };
    if (p.crime > 0 && !p.resident) want("brig");
    if (world.ill(p)) {
        const int how = draw(3);
        // Somebody hurt: a Security Column there (0x4D0280).
        if (how == 2) queue(Thought::kWeapons, "", p.x * 3 + static_cast<int>(p.deck));
        if (how == 0) {
            want("sick_bay");
            queue(Thought::kHire, "grey");
            queue(Thought::kHygiene);
        } else if (how == 1) {
            want("vendor");
        }
        return;
    }
    constexpr Need kWishes[] = {kBody, kNourishment, kToilet, kLove, kFun, kSleep};
    Need worst = *std::min_element(std::begin(kWishes), std::end(kWishes),
                                   [&](Need a, Need b) { return p.needs[a] < p.needs[b]; });
    // Somebody who lacks soul has it hire a monk (0x4D0280), which only a temple has places for.
    if (world.count("temple") && p.needs[kSoul] < p.needs[worst]) worst = kSoul;
    // assumption: it wishes for something below a third.
    if (p.needs[worst] >= kNeedMost / 3) return;
    if (worst == kSoul) return queue(Thought::kHire, "zedem_monk");
    constexpr const char* kFood[] = {"vendor", "rough_bar", "cocktail_bar", "beer_bar"};
    constexpr const char* kFun[] = {"casino", "orophux",   "viewing_gallery", "holosuite",
                                    "disco",  "rough_bar", "beer_bar",        "cocktail_bar"};
    constexpr const char* kBeds[] = {"berth",     "berth",     "berth",     "hotel_one",
                                     "hotel_one", "hotel_two", "hotel_two", "hotel_three"};
    if (worst == kBody) return want(draw(4) ? "sick_bay" : "vendor");
    if (worst == kNourishment) return want(kFood[draw(4)]);
    if (worst == kToilet) return want("lavotron");
    if (worst == kLove) return want("love_nest");
    if (worst == kSleep) return want(p.race == "gem_slug" ? "hotel_three" : kBeds[draw(8)]);
    for (int n = peeps / 12; n > 0; --n) want(kFun[draw(8)]);
}

// 0x4CC2B0: a Security Column within ten cells of the spot, at most two to a segment, not on the bio deck.
void Computer::arm(World& world, Deck deck, int x) {
    const Span& span = world.span(deck);
    // Without asking for its plans, as in the exe (assumption: nor does what takes the order there).
    if (deck == Deck::kBio || !span.count || world.sites() >= world.tuned("AI_MAX_BLUEPRINTS", 2) ||
        world.standing("gunner") > 2 * span.count)
        return;
    std::vector<RoomPlacement> spots;
    for (int i = std::max(span.first_cell(), x - 10); i < std::min(span.end_cell(), x + 11); ++i)
        for (int y = 1; y < kSegmentCellsAcross - 1; ++y)
            if (const RoomPlacement at{"gunner", i, y, deck, 0}; world.can_place(at)) spots.push_back(at);
    // assumption: the exe's "more than three" is the number of free spots.
    if (spots.size() <= 3) return;
    const RoomPlacement& at = spots[static_cast<size_t>(draw(static_cast<int>(spots.size())))];
    if (!world.order(at, false)) queue(Thought::kEnergy);
}

// 0x4CF570.
void Computer::examine_room(World& world) {
    if (world.rooms().empty()) return;
    const size_t index = static_cast<size_t>(draw(static_cast<int>(world.rooms().size())));
    const Room& room = world.rooms()[index];
    const std::string type = room.at.type;
    if (room.wear >= 0xFFFF) {
        if (world.demolish(index)) queue(Thought::kBuild, type);
        return;
    }
    if (!room.built() || room.wear > world.tuned("ROOM_DETERIORATION_START", 0x7FFF)) return queue(Thought::kDroids);
    if (type == "dry_dock" && !world.standing("satcom")) queue(Thought::kBuild, "satcom");
    if (type == "sick_bay") queue(Thought::kHire, "grey");
    if (type == "laboratory") queue(Thought::kHire, "turakken");
    if (type == "recycler" || type == "workshop") queue(Thought::kHire, "salt_hog");
    if (type == "satcom") queue(Thought::kHire, "targ");
    if (type == "securitycontrol") queue(Thought::kHire, "gor");
    if (type == "love_nest") queue(Thought::kHire, draw(2) ? "male_siren" : "siren");
}

// 0x4C8DF0.
void Computer::build(const World& world, const std::string& room) {
    if (!room_known(room) || world.sites() >= world.tuned("AI_MAX_BLUEPRINTS", 2) ||
        world.standing(room) > world.count(room))
        return;
    const bool crate = crate_on_floor(world, "hard_plan_crate", room) >= 0;
    if (!world.can_order(room)) {
        if (std::find(wanted_.begin(), wanted_.end(), room) == wanted_.end()) wanted_.push_back(room);
        if (crate) queue(Thought::kUseCrate, room, 0);
        if (crate_on_floor(world, "furniture_plan_crate", room) >= 0) queue(Thought::kUseCrate, room, 1);
        return;
    }
    if (crate && room != "collector") return queue(Thought::kUseCrate, room, 0);
    if (room != "collector" && world.count("workshop")) return wish(Purchase::kMake, room);
    for (const Wish& w : wishes_)
        if (w.what == Purchase::kPlace && w.name == room) return;
    if (const std::optional<RoomPlacement> spot = plan(world, room))
        wish(Purchase::kPlace, room, world.order_price(*spot));
    else
        queue(Thought::kMoreRoom, "", draw(2));
}

// 0x4C9550.
void Computer::use_crate(World& world, const std::string& content, const std::string& type) {
    const int found = crate_on_floor(world, type, content);
    if (found < 0) return;
    const size_t at = static_cast<size_t>(found);
    const PortablePlacement crate = world.portables[at];
    const bool hard = type == "hard_plan_crate";
    if ((hard || type == "furniture_plan_crate") && room_known(crate.content)) {
        const std::optional<RoomPlacement> spot = plan(world, crate.content);
        // No spot on either deck: one of them is to grow.
        if (!spot) return queue(Thought::kMoreRoom, "", draw(2));
        if (hard && room_scalable(crate.content))
            world.build_standing(at, *spot);
        else
            world.unpack_standing(at, spot->x, spot->y, spot->deck, spot->quarter_turns);
    } else if (!hard) {
        world.unpack_standing(at, crate.x, crate.y, crate.deck, 0);
    }
}

// 0x4CC9F0.
void Computer::bio(World& world) {
    const int what = draw(42);
    if (what == 0) return queue(Thought::kMoreRoom, "", static_cast<int>(Deck::kBio));
    if (what < 16) return queue(Thought::kHire, "karmarama");
    if (what < 20) {
        const long goods = std::count_if(world.portables.begin(), world.portables.end(),
                                         [](const PortablePlacement& p) { return World::goods(p.type); });
        if (goods >= 10 && !world.standing("cargo_bay")) queue(Thought::kBuild, "cargo_bay");
        return;
    }
    const Span& span = world.span(Deck::kBio);
    if (!span.count) return;
    const int x = span.first_cell() + draw(span.end_cell() - span.first_cell()), y = 1 + draw(30);
    if (what < 40) {
        // Any plant beyond a seedling, to be cut once it is full; the more there are and the poorer it is, the sooner.
        // Not while more than 25 crates lie on the bio deck.
        if (std::count_if(world.portables.begin(), world.portables.end(),
                          [](const PortablePlacement& p) { return p.deck == Deck::kBio; }) > 25)
            return;
        std::vector<size_t> ripe;
        for (size_t i = 0; i < world.plants().size(); ++i)
            if (!world.plants()[i].harvest && world.plants()[i].size > 0.15f) ripe.push_back(i);
        const int count = static_cast<int>(ripe.size());
        if (count && afford(world) <= world.tuned("AI_TREE_CHOPPYNESS", 1500) * count)
            world.mark_harvest(ripe[static_cast<size_t>(draw(count))]);
    } else if (what == 40) {
        int wet = 0, cells = 0;
        for (int i = span.first_cell(); i < span.end_cell(); ++i)
            for (int j = 1; j < kSegmentCellsAcross - 1; ++j, ++cells) wet += world.land().at(i, j).water > 0;
        const float ideal = world.tuned_real("AI_IDEAL_WATER", 0.11f);
        if (static_cast<float>(wet) < ideal * static_cast<float>(cells))
            world.land().command(x, y, 0x80 | 1 | 2 << 2);  // water, size 3, more of it
    } else {
        // Humidity or temperature at a spot, one way or the other.
        world.land().command(x, y, static_cast<uint8_t>((2 + draw(2)) | 3 << 2 | (draw(2) ? 0x80 : 0)));
    }
}

// 0x4CA640 and 0x4CB710: once a visit, and it takes its time about it (AI_DITHERY).
void Computer::trade(World& world, MissionRun& script) {
    if (!script.trade()) return;  // it has left again
    if (draw(1 + world.tuned("AI_DITHERY", 1)) != 0) return queue(Thought::kTrader);
    if (!world.standing("dry_dock")) queue(Thought::kBuild, "dry_dock");
    if (!world.standing("satcom")) queue(Thought::kBuild, "satcom");
    const bool cramped = used(world, Deck::kSub) >= world.tuned_real("AI_CRAMPED", 0.6f);
    if (cramped) queue(Thought::kMoreRoom, "", static_cast<int>(Deck::kSub));
    const std::optional<Trade>& offer = script.trade();
    for (size_t i = 0; offer && i < offer->goods.size(); ++i) {
        const Goods g = offer->goods[i];
        // What it keeps of a kind of goods.
        while (World::goods(g.type) && world.cargo(g.type, g.content) > 2)
            if (!script.sell(world, i)) break;
        const bool useful =
            (g.type == "hard_plan_crate" && std::find(wanted_.begin(), wanted_.end(), g.content) != wanted_.end() &&
             !world.standing(g.content)) ||
            (g.type == "technology_crate" && !world.knows(g.content)) ||
            (g.type == "scutter_crate" && world.scutter_count() < 5);
        if (!useful || cramped || !g.stock) continue;
        for (size_t kind = 0; kind < std::size(kCrates); ++kind)
            if (g.type == kCrates[kind]) wish(Purchase::kBuy, g.content, static_cast<int>(kind));
    }
    script.close_trade();
}

// The exe, 0x4D4EB0: it looks at one wish a think and pays for the one that is worth the most for its price, once it
// has seen all the others again. Then it rests.
void Computer::shop(World& world, MissionRun& script) {
    if (rest_ > 0) --rest_;
    if (wishes_.empty()) return;
    if (looking_ >= static_cast<int>(wishes_.size())) looking_ = 0;
    const size_t at = static_cast<size_t>(looking_);
    Worth worth;
    if (!weigh(world, script, wishes_[at], worth)) return drop(at);
    ++seen_;
    const bool payable = worth.price >= 0 && worth.price <= afford(world);
    const float score =
        payable ? std::clamp(static_cast<float>(worth.priority) / std::log(static_cast<float>(worth.price) + 2), 1.0f,
                             999999.0f)
                : 0;
    if (best_ == looking_ && score < best_worth_) best_ = -1, best_worth_ = 0, seen_ = 0;
    if (payable && best_ != looking_ && score > best_worth_) best_ = looking_, best_worth_ = score, seen_ = 0;
    if (best_ != looking_ || seen_ <= static_cast<int>(wishes_.size()) || rest_ > 0) {
        ++looking_;
        return;
    }
    if (pay(world, script, wishes_[at]) && worth.price > 0)
        rest_ += world.tuned("AI_SPLASH_SEPARATION", 8) * world.tuned("AI_THINKS_PER_TURN", 4) * 6;
    drop(at);
}

bool Computer::weigh(const World& world, const MissionRun& script, const Wish& w, Worth& worth) const {
    switch (w.what) {
        case Purchase::kSegment: {
            const Deck deck = static_cast<Deck>(w.a);
            // What its script has unlocked for it and nobody holds, else one it can fight for.
            const int below = world.span(deck).first - 1, above = world.span(deck).end();
            const bool buys = world.can_open(deck, below) || world.can_open(deck, above);
            if (world.locked(deck) || (!buys && !enemy_beside(world, deck))) return false;
            worth = {world.tuned("AI_SPEND_SEG", 38000), buys ? world.segment_price() : 0};
            return would_grow(world, deck);
        }
        case Purchase::kHire: {
            if (!wants_more(world, w.name)) return false;
            const int budget =
                std::min({afford(world), world.energy.stored / 5, world.tuned("PEEP_COST_HIRE_SCALER", 25) * 225 + 50});
            worth = {world.tuned("AI_SPEND_HIRE", 10000), -1};
            if (budget < 1 || world.round() < hire_from_) return true;
            for (const Peep& p : world.peeps())
                if (!p.resident && !p.side && p.race == w.name && p.crime >= 0 && world.hire_price(p) <= budget)
                    worth.price = std::max(worth.price, world.hire_price(p));
            return worth.price >= 0;
        }
        case Purchase::kPlace:
            if (world.standing(w.name) > world.count(w.name)) return false;
            worth = {world.tuned("AI_SPEND_PLACE_DISCOVERED_ROOM", 20000), w.a};
            return true;
        case Purchase::kMake: {
            const int workshop = first_room(world, "workshop");
            if (workshop < 0 || world.rooms()[static_cast<size_t>(workshop)].queue.size() > 2) return false;
            for (const Product& p : world.products())
                if (makes(p, w.name)) {
                    worth = {world.tuned("AI_SPEND_MANUFACTURE", 11000), p.price};
                    return true;
                }
            return false;
        }
        case Purchase::kBuy: {
            const int good = offered(script, kCrates[w.a], w.name);
            const std::optional<Trade>& trade = script.trade();
            if (good < 0 || !trade || crate_on_floor(world, kCrates[w.a], w.name) >= 0) return false;
            worth = {world.tuned("AI_SPEND_TRADER_CRATES", 60000), trade->goods[static_cast<size_t>(good)].price};
            return true;
        }
    }
    return false;
}

bool Computer::pay(World& world, MissionRun& script, const Wish& w) {
    switch (w.what) {
        case Purchase::kSegment: {
            const Deck deck = static_cast<Deck>(w.a);
            const Span span = world.span(deck);
            const int first = draw(2);
            for (int side = 0; side < 2; ++side) {
                const int n = (side ^ first) ? span.first - 1 : span.end();
                if (world.open_segment(deck, n)) {
                    crowded_ = {};
                    return true;
                }
            }
            // Nothing to buy: it wants a neighbour's, and that means war (the exe, 0x4D2B80).
            for (int side = 0; side < 2; ++side) {
                const int n = (side ^ first) ? span.first - 1 : span.end();
                if (enemy_next_door(world, deck, n)) script.declare_war(world.neighbour(deck, n));
            }
            return false;
        }
        case Purchase::kHire: {
            const int budget =
                std::min({afford(world), world.energy.stored / 5, world.tuned("PEEP_COST_HIRE_SCALER", 25) * 225 + 50});
            std::vector<int> fit;
            for (const Peep& p : world.peeps())
                if (!p.resident && !p.side && p.race == w.name && p.crime >= 0 && world.hire_price(p) <= budget)
                    fit.push_back(p.number);
            if (fit.empty()) return false;
            const int number = fit[static_cast<size_t>(draw(static_cast<int>(fit.size())))];
            const int price = world.hire_price(*world.peep(number));
            if (!world.hire(number)) return false;
            // assumption: AI_HIRE_SPEND_PER_MINUTE spaces the hirings by what they cost.
            hire_from_ = std::max(hire_from_, world.round()) +
                         price * kRoundsPerMinute / std::max(1, world.tuned("AI_HIRE_SPEND_PER_MINUTE", 500));
            return true;
        }
        case Purchase::kPlace: {
            if (const std::optional<RoomPlacement> spot = plan(world, w.name)) return world.order(*spot);
            queue(Thought::kMoreRoom, "", draw(2));
            return false;
        }
        case Purchase::kMake: {
            const int workshop = first_room(world, "workshop");
            if (workshop < 0) return false;
            for (const Product& p : world.products())
                if (makes(p, w.name)) return world.produce(static_cast<size_t>(workshop), p.type, p.content);
            return false;
        }
        case Purchase::kBuy: {
            const int good = offered(script, kCrates[w.a], w.name);
            return good >= 0 && script.buy(world, static_cast<size_t>(good));
        }
    }
    return false;
}

void Computer::archive(Archive& a) {
    for (std::vector<std::string>* rooms : {&wanted_, &full_}) a.list(*rooms, [&](std::string& room) { a(room); });
    a.list(ideas_, [&](Idea& i) { a(i.what, i.name, i.a); });
    a.list(wishes_, [&](Wish& w) { a(w.what, w.name, w.a); });
    a(crowded_[0], crowded_[1], crowded_[2], dice_.state, war_dice_.state, looking_, best_, seen_, rest_, best_worth_,
      hire_from_, visited_, full_since_, full_of_);
}

}  // namespace startopia
