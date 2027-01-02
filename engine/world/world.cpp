#include "world/world.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

namespace startopia {
namespace {

// Crates stand one to a cell.
bool same_cell(const PortablePlacement& a, const PortablePlacement& b) {
    return a.deck == b.deck && a.x == b.x && a.y == b.y;
}

// Numbers of the exe (docs/engine/simulation.md, "Energy").
constexpr int kDrainPerRound = 40;  // COLLECTOR_DRAIN 240 a second, taken from what is stored beyond that
constexpr int kPowerRate = 8;       // ROOM_POWER_RATE
constexpr int kCollectorStrength = 16, kNodeStrength = 4;  // ENERGY_COLLECTOR(_NODE)_STRENGTH
constexpr std::pair<const char*, int> kGoods[] = {{"industrial_crate", 1},         {"medical_supply_crate", 2},
                                                  {"food_supply_crate", 3},        {"hardware_crate", 4},
                                                  {"luxury_item_crate", 6},        {"ore_crate", 7},
                                                  {"black_market_goods_crate", 8}, {"alien_artifact_crate", 10}};

int& cell(std::vector<int>& deck, int x, int y) {
    return deck[static_cast<size_t>(y) * kRingCells + static_cast<size_t>(x)];
}

int ring(int x) {
    return (x % kRingCells + kRingCells) % kRingCells;
}

// What a collector or node adds to the priority of a room: its strength over the distance of their middles.
int pull(const Room& room, const Room& source) {
    const int strength = source.at.type == "collector"        ? kCollectorStrength
                         : source.at.type == "collector_node" ? kNodeStrength
                                                              : 0;
    if (!strength || source.at.deck != room.at.deck || !source.built()) return 0;
    const int dx = way_along(room.at.x + room.size.along / 2, source.at.x + source.size.along / 2);
    const int dy = std::abs((room.at.y + room.size.across / 2) - (source.at.y + source.size.across / 2));
    const int distance = static_cast<int>(std::sqrt(static_cast<double>(dx * dx + dy * dy)));
    return (strength << 16) / std::max(distance, 1);
}

bool sound(const RoomPlacement& room, const std::vector<Fitting>& fittings) {
    RoomPlacement built = room;
    built.fittings.clear();
    for (const Fitting& piece : fittings) {
        if (!can_fit(built, piece)) return false;
        built.fittings.push_back(piece);
    }
    return furnished(built);
}

}  // namespace

// The shapes the exe builds at run time (0x412CF0), seen from the piece's own cell before it is turned: the bunk that
// cell and the ramp south of it, the diagnosis unit its corner with an arm to the west and one to the south, the medi
// bed three cells from west to east and two southwards. The floors of the models cover the same cells, but for those
// where the user of the dispenser or of a bench in the laboratory stands.
std::vector<std::array<int, 2>> fitting_cells(const Fitting& piece, bool floor_only) {
    std::vector<std::array<int, 2>> local{{0, 0}};
    if (piece.type == "bunk" || piece.type == "love_chair") local.push_back({0, 1});
    // The tables of the bars three by three around their own cell, the counters five by five, the rough bar's four
    // by three around a corner (the exe, 0x412CF0).
    const auto block = [&](int west, int north, int east, int south) {
        local.clear();
        for (int y = north; y <= south; ++y)
            for (int x = west; x <= east; ++x) local.push_back({x, y});
    };
    if (bar_table(piece.type)) block(-1, -1, 1, 1);
    if (piece.type == "beer_bar_bar" || piece.type == "cocktail_bar_bar") block(-2, -2, 2, 2);
    if (piece.type == "rough_bar_bar") block(-2, -1, 1, 1);
    // The Slugpartment's counter is a cross, its slugs stand in the free corners.
    if (piece.type == "slug_bar_bar") local = {{0, 0}, {0, -1}, {1, 0}, {0, 1}, {-1, 0}};
    // Two by two cells and the strip in front of its door.
    if (piece.type == "cell") local = {{0, 0}, {1, 0}, {0, 1}, {1, 1}, {0, 2}, {1, 2}};
    if (piece.type == "health_charts") local = {{0, 0}, {-1, 0}, {0, 1}};
    if (piece.type == "dispenser") local.push_back({1, 0});
    if (piece.type == "medi_bed") local = {{0, 0}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}};
    if (piece.type == "x_ray_machine") local = {{0, 0}, {1, 0}, {2, 0}, {0, 1}, {1, 1}};
    if (piece.type == "projector")  // its model is three cells across, around its own
        local = {{0, 0}, {-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}};
    if (piece.type == "analysis_bin")  // three by three, from its own corner
        local = {{0, 0}, {1, 0}, {2, 0}, {0, 1}, {1, 1}, {2, 1}, {0, 2}, {1, 2}, {2, 2}};
    if (!floor_only && (piece.type == "dispenser" || piece.type == "lab_bench" || piece.type == "workstation" ||
                        piece.type == "microscope" || piece.type == "matter_replicator"))
        local.push_back({0, 1});
    std::vector<std::array<int, 2>> cells;
    for (std::array<int, 2> at : local) {
        for (int q = 0; q < (piece.quarter_turns & 3); ++q) at = {-at[1], at[0]};
        cells.push_back({piece.x + at[0], piece.y + at[1]});
    }
    return cells;
}

// The exe turns a shape about its pivot and hangs that on the pointer's cell. For the brig's cell the pivot is the
// corner between its first four cells, for every other piece here the middle of its own one.
std::array<int, 2> fitting_pointer(const Fitting& piece) {
    static constexpr std::array<int, 2> kBehindPivot[4] = {{1, 1}, {0, 1}, {0, 0}, {1, 0}};
    // The rough bar's counter has its corner before its own cell, the brig's cell behind it.
    static constexpr std::array<int, 2> kBeforePivot[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    if (piece.type != "cell" && piece.type != "rough_bar_bar") return {piece.x, piece.y};
    const auto& steps = piece.type == "cell" ? kBehindPivot : kBeforePivot;
    const std::array<int, 2>& step = steps[piece.quarter_turns & 3];
    return {piece.x + step[0], piece.y + step[1]};
}

Fitting held_fitting(Fitting piece) {
    const std::array<int, 2> at = fitting_pointer(piece);
    piece.x -= at[0] - piece.x, piece.y -= at[1] - piece.y;
    return piece;
}

// From the shapes the exe builds at run time (0x412CF0): 24 x 24 characters, three to a cell, with up to two letters
// for where the piece is used from. Here in thirds of a cell from the middle of the piece's own one.
std::vector<UseSpot> fitting_uses(const Fitting& piece) {
    struct Use {
        const char* type;
        int x, y, facing;
    };
    static constexpr Use kUses[] = {{"projector", 3, 3, 0},
                                    {"workstation", 0, 2, 0},
                                    {"lab_bench", 0, 2, 0},
                                    {"microscope", 0, 2, 0},
                                    {"matter_replicator", 0, 2, 0},
                                    {"analysis_bin", 6, 6, 0},
                                    {"bunk", 0, 3, 0},
                                    {"health_charts", -3, 0, 1},
                                    {"health_charts", 0, 3, 0},
                                    {"waiting_couch", 0, 0, 0},
                                    {"dispenser", 3, 0, 3},
                                    {"dispenser", 0, 1, 0},
                                    {"medi_bed", -2, 1, 1},
                                    {"medi_bed", 3, 3, 1},
                                    {"x_ray_machine", 1, 0, 1},
                                    {"x_ray_machine", 6, 0, 3},
                                    {"cell", 1, 2, 0},
                                    {"love_chair", 0, 2, 0},
                                    {"love_bench", 0, 0, 2}};
    std::vector<UseSpot> out;
    for (const Use& use : kUses) {
        if (piece.type != use.type) continue;
        std::array<int, 2> at{use.x, use.y};
        for (int q = 0; q < (piece.quarter_turns & 3); ++q) at = {-at[1], at[0]};
        out.push_back({at[0] / 3.0f, at[1] / 3.0f, (use.facing + piece.quarter_turns) & 3});
    }
    return out;
}

// ponytail: without the original's check that the door can reach every piece; it matters once anybody walks.
bool can_fit(const RoomPlacement& room, const Fitting& piece) {
    const Footprint f = room_footprint(room);
    for (const auto& cell : fitting_cells(piece)) {
        if (cell[0] < room.x || cell[0] >= room.x + f.along || cell[1] < room.y || cell[1] >= room.y + f.across)
            return false;
        for (const Fitting& other : room.fittings)
            for (const auto& taken : fitting_cells(other))
                if (taken == cell) return false;
    }
    if (piece.type != "door") {
        const std::vector<std::string> allowed = room_furniture(room.type);
        if (std::find(allowed.begin(), allowed.end(), piece.type) == allowed.end()) return false;
        if (!on_wall(piece.type)) return true;
    }
    const int q = piece.quarter_turns & 3;
    return q == 0   ? piece.y == room.y
           : q == 1 ? piece.x == room.x + f.along - 1
           : q == 2 ? piece.y == room.y + f.across - 1
                    : piece.x == room.x;
}

bool on_wall(const std::string& type) {
    return type == "door" || type == "clock" || type == "teevee";
}

Fitting against_wall(const RoomPlacement& room, Fitting piece) {
    for (int i = 0; on_wall(piece.type) && i < 4 && !can_fit(room, piece); ++i)
        piece.quarter_turns = (piece.quarter_turns + 1) % 4;
    return piece;
}

// A door and the piece the room works with.
bool furnished(const RoomPlacement& room) {
    const std::vector<std::string> pieces = room_furniture(room.type);
    const auto has = [&](const std::string& type) {
        return std::any_of(room.fittings.begin(), room.fittings.end(),
                           [&](const Fitting& f) { return f.type == type; });
    };
    // A disco needs nothing but its door: the DJ comes with it.
    return has("door") && (room.type == "disco" || (!pieces.empty() && has(pieces.front())));
}

std::vector<std::string> room_furniture(const std::string& room) {
    // The last three go into every room of free size (the exe's table, 0x4126E0).
    if (room == "berth") return {"bunk", "clock", "teevee", "lavalamp"};
    if (room == "brig") return {"cell", "clock", "teevee", "lavalamp"};
    if (room == "sick_bay")
        return {"health_charts", "waiting_couch", "dispenser", "medi_bed",
                "x_ray_machine", "clock",         "teevee",    "lavalamp"};
    // The projector is the analyser. The bin may stand there, but nothing offers it (can_furnish).
    if (room == "laboratory")
        return {"projector",    "lab_bench", "workstation", "microscope", "matter_replicator",
                "analysis_bin", "clock",     "teevee",      "lavalamp"};
    if (room == "disco") return {"clock", "teevee", "lavalamp"};
    // The chair is the Siren's, the benches are for her guests.
    if (room == "love_nest") return {"love_chair", "love_bench", "clock", "teevee", "lavalamp"};
    if (room == "slugpartment") return {"slug_bar_bar", "slug_bar_table", "clock", "teevee", "lavalamp"};
    // A counter and tables, "rough_bar_bar" and "rough_bar_table".
    if (bar_room(room)) return {room + "_bar", room + "_table", "clock", "teevee", "lavalamp"};
    return {};
}

RoomPlacement moved_along(RoomPlacement room, int cells) {
    const int by = cell_on_ring(room.x + cells) - room.x;
    room.x += by;
    for (Fitting& piece : room.fittings) piece.x += by;
    return room;
}

World::World(const std::string& game_dir, int mission, const MissionStart& start, uint32_t level_seed, int player)
    : portables(start.portables),
      data_(load_class_data(game_dir, mission, start.loads)),
      land_(Land::generate(level_seed, LandTuning::from(data_))),
      locked_(start.locked_decks) {
    for (auto& deck : cells_) deck.assign(static_cast<size_t>(kRingCells) * kSegmentCellsAcross, -1);
    node_spend_ = data_.number("COLLECTOR_NODE_SPEND");
    node_seconds_ = data_.number("COLLECTOR_NODE_STORE");
    first_segment_ = data_.number("PLAYER_" + std::to_string(player) + "_SEGMENT");
    player_ = player - 1;
    energy.stored = start.energy;
    collector_holds_ = start.collector_holds;
    research_halves_ = start.research_halves;
    for (const RoomPlacement& room : start.rooms) add_room(room, room_footprint(room));
}

void World::add_room(const RoomPlacement& placement, Footprint size) {
    const RoomPlacement at = moved_along(placement, 0);
    Room room;
    room.at = at;
    room.size = size;
    room.running_cost = size.along * size.across * data_.room(at.type).running_cost_per_square;

    if (at.y < 0 || at.y + size.across > kSegmentCellsAcross || size.along <= 0 || size.along > kRingCells ||
        size.across <= 0)
        throw std::runtime_error("room outside the deck: " + at.type);
    std::vector<int>& deck = cells_[static_cast<size_t>(at.deck)];
    for (int y = at.y; y < at.y + size.across; ++y)
        for (int x = at.x; x < at.x + size.along; ++x)
            if (cell(deck, ring(x), y) != -1) throw std::runtime_error("room on a room: " + at.type);
    for (int y = at.y; y < at.y + size.across; ++y)
        for (int x = at.x; x < at.x + size.along; ++x) cell(deck, ring(x), y) = static_cast<int>(rooms_.size());
    rooms_.push_back(room);
    rooms_.back().at.stage = kStageBuilt;
    if (at.type == "shop_general") rooms_.back().units = tuned("SHOP_MAX_STOCK_LEVEL_GENERAL", 20);
    if (at.type == "shop_music") rooms_.back().units = tuned("SHOP_MAX_STOCK_LEVEL_MUSIC", 40);
    litter_.erase(std::remove_if(litter_.begin(), litter_.end(),
                                 [&](const Litter& l) { return room_at(l.deck, l.x, l.y) != nullptr; }),
                  litter_.end());
    reorder();
    ++revision_;
}

void World::reorder() {
    // Newest first among equals, as the original's object lists.
    served_.clear();
    for (size_t i = rooms_.size(); i-- > 0;) {
        rooms_[i].priority = 0;
        for (const Room& source : rooms_) rooms_[i].priority += pull(rooms_[i], source);
        served_.push_back(static_cast<int>(i));
    }
    std::stable_sort(served_.begin(), served_.end(), [this](int a, int b) {
        return rooms_[static_cast<size_t>(a)].priority > rooms_[static_cast<size_t>(b)].priority;
    });
}

// The original's check, 0x46D520, for a segment whose doors to the neighbours are shut: the room keeps a cell to the
// walls and the ends of the deck, and its cells and the red outline around it share none with another outline. A cargo
// hold stands right at a long wall instead, turned with its back to it.
// ponytail: around such a room the original lets the corners of two outlines meet.
// ponytail: without the original's checks for people, their paths and a free side; they matter once anybody walks.
bool World::can_place(const RoomPlacement& placement) const {
    const RoomPlacement at = moved_along(placement, 0);
    if (!room_allowed(at.type, at.deck) || std::find(locked_.begin(), locked_.end(), at.deck) != locked_.end())
        return false;
    const Footprint f = room_footprint(at);
    if (room_scalable(at.type)) {
        const int least = std::max(data_.number("ROOM_MIN_SIZE"), room_least(at.type));
        const int most = data_.number("ROOM_MAX_SIZE");
        if (f.along < least || f.across < least || f.along * f.across > most * most) return false;
    }
    // Inside one segment, a cell from its walls and from the ends of the deck.
    const int within = within_segment(at.x);
    if (!span(at.deck).has(segment_of(at.x)) || within < 1 || within + f.along > kSegmentCellsAlong - 1) return false;
    if (room_at_wall(at.type) ? at.quarter_turns != (at.y ? 2 : 0) || (at.y && at.y + f.across != kSegmentCellsAcross)
                              : at.y < 1 || at.y + f.across > kSegmentCellsAcross - 1)
        return false;

    std::vector<Area> taken;
    for (int base = span(at.deck).first_cell(); base < span(at.deck).end_cell(); base += kSegmentCellsAlong)
        for (const Area& lift : kLifts) taken.push_back({cell_on_ring(base + lift.x), lift.y, lift.along, lift.across});
    for (const Room& room : rooms_)
        if (room.at.deck == at.deck) taken.push_back({room.at.x, room.at.y, room.size.along, room.size.across});
    const auto inside = [](const Area& a, int x, int y, int margin) {
        return x >= a.x - margin && x < a.x + a.along + margin && y >= a.y - margin && y < a.y + a.across + margin;
    };
    const Area own{at.x, at.y, f.along, f.across};
    for (const Area& other : taken)
        for (int y = at.y - 1; y <= at.y + f.across; ++y)
            for (int x = at.x - 1; x <= at.x + f.along; ++x) {
                const bool filled = inside(other, x, y, 0);
                if (filled ? inside(own, x, y, 0) : inside(other, x, y, 1)) return false;
            }
    // A crate would vanish under the room.
    return std::none_of(portables.begin(), portables.end(),
                        [&](const PortablePlacement& p) { return p.deck == at.deck && inside(own, p.x, p.y, 0); });
}

std::vector<std::array<int, 2>> World::blocked_cells(const RoomPlacement& at) const {
    const auto outlined = [&](int x, int y) {
        for (int j = y - 1; j <= y + 1; ++j)
            for (int i = x - 1; i <= x + 1; ++i) {
                if (room_at(at.deck, i, j)) return true;
                for (const Area& lift : kLifts) {
                    const int lx = within_segment(i);
                    if (lx >= lift.x && lx < lift.x + lift.along && j >= lift.y && j < lift.y + lift.across)
                        return true;
                }
            }
        return false;
    };
    std::vector<std::array<int, 2>> out;
    const Footprint f = room_footprint(at);
    const int wall = room_at_wall(at.type) ? 0 : 1;  // how far it stays away from the long walls
    for (int y = at.y; y < at.y + f.across; ++y)
        for (int x = at.x; x < at.x + f.along; ++x) {
            const int within = within_segment(x);
            if (within < 1 || within >= kSegmentCellsAlong - 1 || y < wall || y >= kSegmentCellsAcross - wall ||
                !free_cell(at.deck, x, y) || outlined(x, y))
                out.push_back({x, y});
        }
    return out;
}

bool World::free_cell(Deck deck, int x, int y) const {
    x = cell_on_ring(x);
    if (!span(deck).has(segment_of(x)) || y < 0 || y >= kSegmentCellsAcross || room_at(deck, x, y)) return false;
    for (const Area& lift : kLifts) {
        const int lx = within_segment(x);
        if (lx >= lift.x && lx < lift.x + lift.along && y >= lift.y && y < lift.y + lift.across) return false;
    }
    return std::none_of(portables.begin(), portables.end(),
                        [&](const PortablePlacement& p) { return p.deck == deck && p.x == x && p.y == y; });
}

bool World::beam_in(size_t portable) {
    if (portable >= portables.size() || buffer.size() >= kBufferSlots) return false;
    if (portables[portable].type == kDeadBody && round_ - portables[portable].died < kDyingRounds) return false;
    buffer.push_back(portables[portable]);
    forget_orders(buffer.back());
    if (buffer.back().fuse) buffer.back().fuse = std::max(1, buffer.back().fuse - round_);
    portables.erase(portables.begin() + static_cast<std::ptrdiff_t>(portable));
    return true;
}

bool World::put_down(size_t slot, Deck deck, int x, int y, int quarter_turns) {
    if (slot >= buffer.size()) return false;
    x = cell_on_ring(x);
    // Whatever is dropped onto a recycler waits in it for the salt hogs, whether it has energy or not (the exe,
    // 0x4D6B90).
    const Room* under = room_at(deck, x, y);
    if (under && under->at.type == "recycler" && under->built()) {
        feed(rooms_[static_cast<size_t>(under - rooms_.data())], buffer[slot]);
        buffer.erase(buffer.begin() + static_cast<std::ptrdiff_t>(slot));
        ++revision_;
        return true;
    }
    if (under && under->at.type == "laboratory" && analyse(static_cast<size_t>(under - rooms_.data()), buffer[slot])) {
        buffer.erase(buffer.begin() + static_cast<std::ptrdiff_t>(slot));
        return true;
    }
    if (under && under->at.type == "sick_bay" && under->working() && buffer[slot].type == "medical_supply_crate") {
        rooms_[static_cast<size_t>(under - rooms_.data())].units += kCrateUses;
        buffer.erase(buffer.begin() + static_cast<std::ptrdiff_t>(slot));
        ++revision_;
        return true;
    }
    if (under && store(static_cast<size_t>(under - rooms_.data()), buffer[slot])) {
        buffer.erase(buffer.begin() + static_cast<std::ptrdiff_t>(slot));
        return true;
    }
    if (buffer[slot].type == kBeamedPiece && room_is_furniture(buffer[slot].content)) {
        // The exe, 0x473140 and 0x413900: out in the open it needs free floor, nothing else.
        const RoomPlacement at{buffer[slot].content, x, y, deck, quarter_turns};
        if (!can_stand(at)) return false;
        buffer.erase(buffer.begin() + static_cast<std::ptrdiff_t>(slot));
        add_room(at, room_footprint(at));
        return true;
    }
    // A furniture crate goes into a room like a beamed piece and stays a crate on the open floor.
    if (buffer[slot].type == kBeamedPiece || (under && buffer[slot].type == "furniture_crate")) {
        if (!under || !under->built() || !room_scalable(under->at.type)) return false;
        const Fitting piece = against_wall(under->at, held_fitting({buffer[slot].content, x, y, quarter_turns}));
        if (!can_fit(under->at, piece)) return false;
        Room& room = rooms_[static_cast<size_t>(under - rooms_.data())];
        // The droids are counted by the pieces.
        if (!room.medidroids.empty()) {
            Medidroid droid;
            droid.at = droid.before = droid.towards = medidroid_home(piece);
            room.medidroids.push_back(droid);
        }
        room.at.fittings.push_back(piece);
        buffer.erase(buffer.begin() + static_cast<std::ptrdiff_t>(slot));
        ++revision_;
        return true;
    }
    if (!free_cell(deck, x, y)) return false;
    if (buffer[slot].type == kBeamedScuzzer) {
        const PortablePlacement& held = buffer[slot];
        Scuzzer s;
        s.deck = deck, s.x = s.from_x = x, s.y = s.from_y = y, s.walked = kRoundsPerCell;
        s.heading = held.angle;
        // Enough to get to a recharger (the exe, 0x4D6B90).
        s.battery = std::max(held.battery, tuned("SCUZZER_BEAMING_GIVES_THEM_CHARGE", 50));
        s.condition = held.condition;
        s.junk = held.junk, s.junk_value = held.value;
        s.police = held.content == kPoliceScutter;
        s.number = droid_numbers_++;
        scuzzers_.push_back(s);
        buffer.erase(buffer.begin() + static_cast<std::ptrdiff_t>(slot));
        ++revision_;
        return true;
    }
    PortablePlacement crate = buffer[slot];
    crate.deck = deck, crate.x = x, crate.y = y, crate.landed = round_;
    if (crate.fuse) crate.fuse += round_;
    crate.left_alone = round_ + tuned("SCUZZER_LEAVE_CRATES_ALONE_TIME", 10) * kRoundsPerSecond;
    portables.push_back(crate);
    buffer.erase(buffer.begin() + static_cast<std::ptrdiff_t>(slot));
    return true;
}

void World::add_scuzzer(Deck deck, int x, int y, bool police) {
    Scuzzer s;
    s.deck = deck, s.x = s.from_x = cell_on_ring(x), s.y = s.from_y = y;
    s.battery = s.condition = data_.number("SCUTTER_BATTERY_SIZE");
    s.police = police;
    s.number = droid_numbers_++;
    scuzzers_.push_back(s);
}

bool World::unpack(const PortablePlacement& crate, int x, int y, Deck deck, int quarter_turns) {
    if (crate.type == "technology_crate") {
        discover(crate.content);
    } else if (crate.type == "furniture_plan_crate" && room_known(crate.content)) {
        // A bench or a lamp is in the crate itself: it stands at once, no scuzzer has to build it (tutorial 2).
        const RoomPlacement at{crate.content, x, y, deck, quarter_turns};
        if (!can_place(at)) return false;
        discover("@" + tech_name(crate.content));
        add_room(at, room_footprint(at));
    } else if (crate.type == "furniture_plan_crate") {
        discover("@" + tech_name(crate.content));
    } else if (crate.type == "scutter_crate" && crate.content == kMemauCrate) {
        add_memau(deck, x, y);  // assumption: one to a crate, the script's place_peep fills up to four
    } else if (crate.type == "scutter_crate") {
        add_scuzzer(deck, x, y, crate.content == kPoliceScutter);
    } else {
        if (crate.type != "hard_plan_crate") return false;
        const RoomPlacement at{crate.content, x, y, deck, quarter_turns};
        if (!can_place(at)) return false;
        add_site(at, true);
    }
    return true;
}

bool World::unpack(size_t slot, int x, int y, Deck deck, int quarter_turns) {
    if (slot >= buffer.size() || (buffer[slot].type == "scutter_crate" && !free_cell(deck, x, y)) ||
        !unpack(buffer[slot], x, y, deck, quarter_turns))
        return false;
    buffer.erase(buffer.begin() + static_cast<std::ptrdiff_t>(slot));
    return true;
}

bool World::unpack_standing(size_t portable, int x, int y, Deck deck, int quarter_turns) {
    if (portable >= portables.size()) return false;
    const PortablePlacement crate = portables[portable];
    if (crate.type == "scutter_crate") x = crate.x, y = crate.y, deck = crate.deck;
    if (!unpack(crate, x, y, deck, quarter_turns)) return false;
    remove_portable(portable);
    // It folds up where it stood; one that was not open yet opens first.
    const auto show = std::find_if(crate_shows_.begin(), crate_shows_.end(),
                                   [&](const CrateShow& s) { return s.ends < 0 && same_cell(s.crate, crate); });
    if (show != crate_shows_.end())
        show->ends = round_, show->used = true;
    else
        crate_shows_.push_back(
            {crate, round_, round_ + (crate.type == "scutter_crate" ? kScutterUnpack : kCrateOpening), true});
    return true;
}

void World::hold_open(const PortablePlacement* crate) {
    bool held = false;
    for (auto show = crate_shows_.begin(); show != crate_shows_.end();) {
        if (show->ends >= 0) {
            ++show;
        } else if (crate && same_cell(show->crate, *crate)) {
            held = true, ++show;
        } else if (std::any_of(portables.begin(), portables.end(),
                               [&](const PortablePlacement& p) { return same_cell(p, show->crate); })) {
            show->ends = round_, ++show;
        } else {
            show = crate_shows_.erase(show);  // somebody has taken it away
        }
    }
    if (!crate || held) return;
    // The kinds that have the model that opens (the exe, 0x635DE0).
    const std::string& type = crate->type;
    if (type != "hard_plan_crate" && type != "furniture_plan_crate" && type != "technology_crate" &&
        type != "scutter_crate")
        return;
    crate_shows_.erase(std::remove_if(crate_shows_.begin(), crate_shows_.end(),
                                      [&](const CrateShow& s) { return !s.used && same_cell(s.crate, *crate); }),
                       crate_shows_.end());
    crate_shows_.push_back({*crate, round_});
}

// A room as the player places it: nothing of it stands until the scuzzers have built it.
void World::add_site(const RoomPlacement& at, bool packed) {
    add_room(at, room_footprint(at));
    Room& room = rooms_.back();
    room.packed = packed;
    room.work_needed = room.size.along * room.size.across * kWorkPerCell;
    room.at.stage = 0;
    reorder();
}

int World::price(const RoomPlacement& plan, const std::vector<Fitting>& before) const {
    int total = 0;
    for (const char* type : {"door",
                             "bunk",
                             "cell",
                             "health_charts",
                             "waiting_couch",
                             "dispenser",
                             "medi_bed",
                             "x_ray_machine",
                             "love_chair",
                             "love_bench",
                             "clock",
                             "teevee",
                             "lavalamp",
                             "analysis_bin",
                             "lab_bench",
                             "workstation",
                             "microscope",
                             "matter_replicator",
                             "projector",
                             "rough_bar_bar",
                             "rough_bar_table",
                             "cocktail_bar_bar",
                             "cocktail_bar_table",
                             "beer_bar_bar",
                             "beer_bar_table",
                             "slug_bar_bar",
                             "slug_bar_table"}) {
        const auto of = [&](const std::vector<Fitting>& list) {
            return static_cast<int>(
                std::count_if(list.begin(), list.end(), [&](const Fitting& f) { return f.type == type; }));
        };
        const int more = of(plan.fittings) - of(before);
        if (!more) continue;
        const bool door = type == std::string("door");
        // A door is priced by its room, and none of its cost comes back.
        const int each = door       ? data_.room(plan.type).cost_to_add_door
                         : more > 0 ? data_.furniture(type).cost_to_buy_furniture
                                    : data_.furniture(type).recycle_value;
        total += door && more < 0 ? 0 : more * each;
    }
    return total;
}

int World::stock_max(const Room& room) const {
    if (room.at.type == "shop_general") return tuned("SHOP_MAX_STOCK_LEVEL_GENERAL", 20);
    if (room.at.type == "shop_music") return tuned("SHOP_MAX_STOCK_LEVEL_MUSIC", 40);
    return kCrateUses;
}

bool World::afford(int cost) {
    if (cost > energy.stored) return false;
    energy.take(cost);
    return true;
}

void World::tag_price(int amount, float x, float y, Deck deck) {
    if (!amount) return;
    // Over the ones that have just come up at the same place (the exe, 0x6AE9E0).
    int lift = 0;
    for (const PriceTag& tag : price_tags_)
        if (tag.deck == deck && round_ - tag.round < 5 && std::abs(tag.x - x) < 0.4f && std::abs(tag.y - y) < 0.4f)
            lift = std::max(lift, tag.lift + 80);
    price_tags_.push_back({amount, x, y, round_, lift, deck});
}

void World::tag_price(int amount, const Room& room) {
    tag_price(amount, room.at.x + room.size.along / 2.0f, room.at.y + room.size.across / 2.0f, room.at.deck);
}

bool World::build(const PortablePlacement& crate, const RoomPlacement& plan) {
    if (crate.type != "hard_plan_crate" || crate.content != plan.type || !room_scalable(plan.type) ||
        !can_place(plan) || !sound(plan, plan.fittings) || !afford(price(plan)))
        return false;
    add_site(plan, true);
    return true;
}

bool World::build(size_t slot, const RoomPlacement& plan) {
    if (slot >= buffer.size() || !build(buffer[slot], plan)) return false;
    buffer.erase(buffer.begin() + static_cast<std::ptrdiff_t>(slot));
    return true;
}

bool World::build_standing(size_t portable, const RoomPlacement& plan) {
    if (portable >= portables.size() || !build(portables[portable], plan)) return false;
    remove_portable(portable);
    return true;
}

bool World::refit(size_t room, const std::vector<Fitting>& fittings) {
    if (room >= rooms_.size() || !room_scalable(rooms_[room].at.type) || !sound(rooms_[room].at, fittings))
        return false;
    RoomPlacement plan = rooms_[room].at;
    plan.fittings = fittings;
    if (!afford(price(plan, rooms_[room].at.fittings))) return false;
    if (plan.type == "brig") move_prisoners(static_cast<int>(room), fittings);
    rooms_[room].at.fittings = fittings;
    rooms_[room].medidroids.clear();
    rooms_[room].doors.clear();
    return true;
}

int World::fitted(const std::string& type) const {
    int total = 0;
    for (const Room& room : rooms_)
        if (room.built())
            for (const Fitting& piece : room.at.fittings) total += piece.type == type;
    return total;
}

int World::count(const std::string& type) const {
    return static_cast<int>(
        std::count_if(rooms_.begin(), rooms_.end(), [&](const Room& r) { return r.at.type == type && r.built(); }));
}

int World::standing(const std::string& type) const {
    return static_cast<int>(
        std::count_if(rooms_.begin(), rooms_.end(), [&](const Room& r) { return r.at.type == type; }));
}

int World::room_count() const {
    // assumption: what the original counts as a room of the player ("Room_Count"); benches and lamps are furniture.
    return static_cast<int>(std::count_if(rooms_.begin(), rooms_.end(),
                                          [](const Room& r) { return r.built() && !room_is_furniture(r.at.type); }));
}

int World::sites() const {
    return static_cast<int>(std::count_if(rooms_.begin(), rooms_.end(), [](const Room& r) { return !r.built(); }));
}

int World::cargo(const std::string& type, const std::string& content) const {
    const auto is = [&](const PortablePlacement& p) {
        return p.type == type && (content.empty() || p.content == content);
    };
    auto total =
        std::count_if(portables.begin(), portables.end(), is) + std::count_if(buffer.begin(), buffer.end(), is);
    for (const Scuzzer& s : scuzzers_) total += s.load && is(*s.load);
    for (const Room& room : rooms_)
        total += std::count_if(room.at.cargo.begin(), room.at.cargo.end(),
                               [&](const StoredCrate& stored) { return is(stored.crate); });
    return static_cast<int>(total);
}

int World::list_price(const std::string& type, const std::string& content) const {
    if (type == "hard_plan_crate") return data_.room(content).cost_to_build;
    if (type == "furniture_crate" || type == "furniture_plan_crate")
        return data_.furniture(content).cost_to_buy_furniture;
    if (type == "scutter_crate") return 1000;
    // A technology costs what the thing it stands for costs (the exe, 0x57F570); 0 for what the tree does not have.
    if (type == "technology_crate") {
        const std::string tech = tech_in(type, content);
        if (!data_.tech.count(tech) && !in_tree(tech)) return 0;
        for (const std::string& name : {engine_tech(tech), tech}) {
            const auto room = data_.classes.find("room " + name);
            if (room != data_.classes.end() && room->second.cost_to_build) return room->second.cost_to_build;
            const auto piece = data_.classes.find("furn " + name);
            if (piece != data_.classes.end() && piece->second.cost_to_buy_furniture)
                return piece->second.cost_to_buy_furniture;
        }
        if (tech == "police_scutter" || tech.rfind("scutter_level", 0) == 0) return list_price("scutter_crate", "1");
        return data_.number("CARGO_BASIC_RRP_0005");
    }
    // The exe's crate types in their order (CT_INDUSTRIAL is 1), which number the prices; 0 for the others.
    for (const auto& [goods, number] : kGoods)
        if (type == goods) {
            char price[32];
            std::snprintf(price, sizeof(price), "CARGO_BASIC_RRP_%04d", number);
            return data_.number(price);
        }
    return 0;
}

bool World::goods(const std::string& type) {
    return std::any_of(std::begin(kGoods), std::end(kGoods), [&](const auto& g) { return type == g.first; });
}

std::vector<Product> World::products() const {
    std::vector<Product> out;
    // Alien artifacts come from the bio deck; assumption: they cannot be ordered.
    for (const auto& goods : kGoods)
        if (goods.second != 10) out.push_back({goods.first, "", 0});
    out.push_back({"scutter_crate", "1", 0});
    if (knows("@scutter_level2")) out.push_back({"scutter_crate", "2", 0});
    if (knows("@police_scutter")) out.push_back({"scutter_crate", kPoliceScutter, 0});
    for (const char* room :
         {"vendor",     "lavotron",        "berth",           "sick_bay",       "satcom",      "dry_dock",
          "workshop",   "cargo_bay",       "hotel_one",       "hotel_two",      "hotel_three", "shop_general",
          "shop_music", "love_nest",       "charger",         "collector_node", "collector",   "port",
          "recycler",   "laboratory",      "securitycontrol", "brig",           "gunner",      "plaza_bench",
          "plaza_lamp", "viewing_gallery", "rough_bar",       "cocktail_bar",   "beer_bar",    "disco",
          "holosuite",  "orophux",         "slugpartment",    "casino",         "fountain"})
        if (knows("@" + tech_name(room))) out.push_back({"hard_plan_crate", room, 0});
    for (const char* piece :
         {"lab_bench", "workstation", "microscope", "health_charts", "dispenser", "medi_bed", "bunk", "love_chair",
          "litter_bin", "rough_bar_bar", "rough_bar_table", "cocktail_bar_bar", "cocktail_bar_table", "beer_bar_bar",
          "beer_bar_table", "slug_bar_bar", "slug_bar_table"})
        if (knows("@" + tech_name(piece))) out.push_back({"furniture_plan_crate", piece, 0});
    for (Product& p : out) {
        const char* percent = p.type == "scutter_crate"     ? "CARGO_BUILD_SCUTTER_PERCENT"
                              : p.type == "hard_plan_crate" ? "CARGO_BUILD_HARDPLAN_PERCENT"
                                                            : "CARGO_BUILD_GENERIC_PERCENT";
        // Every improvement of what is in the crate makes it five per cent cheaper.
        const std::string tech = tech_in(p.type, p.content);
        const int better = tech.empty() ? 0 : std::max(0, level("@" + tech) - 1);
        p.price = list_price(p.type, p.content) * data_.number(percent) / 100 * (100 - 5 * better) / 100;
    }
    return out;
}

bool World::produce(size_t room, const std::string& type, const std::string& content) {
    if (room >= rooms_.size() || rooms_[room].at.type != "workshop" || !rooms_[room].built() ||
        rooms_[room].queue.size() >= kFactoryQueue)
        return false;
    for (const Product& p : products())
        if (p.type == type && p.content == content) {
            if (!afford(p.price)) return false;
            tag_price(-p.price, rooms_[room]);
            rooms_[room].queue.push_back(p);
            return true;
        }
    return false;
}

bool World::cancel_product(size_t room) {
    if (room >= rooms_.size() || rooms_[room].queue.empty()) return false;
    std::vector<Product>& queue = rooms_[room].queue;
    energy.take(-queue.back().price);
    queue.pop_back();
    if (queue.empty()) rooms_[room].labour = 0;
    return true;
}

void World::lock(Deck deck, bool locked) {
    locked_.erase(std::remove(locked_.begin(), locked_.end(), deck), locked_.end());
    if (locked) locked_.push_back(deck);
}

int World::segment_decks() const {
    int owned = 0;
    for (const Span& s : spans_) owned += s.count;
    return owned;
}

int World::segments() const {
    int out = 0;
    for (int n = 0; n < kRingSegments; ++n)
        out += std::any_of(spans_.begin(), spans_.end(), [n](const Span& s) { return s.has(n); });
    return out;
}

bool World::may_advance(Deck deck, int n) const {
    if (!tuned("SEGMENT_MUST_OWN_ALL", 0)) return true;
    const int from = n < span(deck).first ? span(deck).first : span(deck).end() - 1;
    for (const Deck other : {Deck::kSub, Deck::kMid, Deck::kBio})
        if (!locked(other) && !span(other).has(from)) return false;
    return true;
}

void World::add_portable(const PortablePlacement& p) {
    portables.push_back(p);
    portables.back().x = cell_on_ring(p.x);
    portables.back().landed = round_;
    ++revision_;
}

void World::remove_portable(size_t portable) {
    const PortablePlacement crate = portables.at(portable);
    portables.erase(portables.begin() + static_cast<std::ptrdiff_t>(portable));
    forget_orders(crate);
    ++revision_;
}

bool World::can_order(const std::string& type) const {
    return lent("@" + tech_name(type));
}

// Known here or by a friend behind an open door. Only for the build menus, not for the factory or research.
bool World::lent(const std::string& tech) const {
    return knows(tech) ||
           std::any_of(lenders_.begin(), lenders_.end(), [&](const World* other) { return other->knows(tech); });
}

bool World::can_furnish(const std::string& type) const {
    constexpr const char* kKnownFirst[] = {"dispenser",   "medi_bed",   "x_ray_machine",     "projector",   "lab_bench",
                                           "workstation", "microscope", "matter_replicator", "analysis_bin"};
    return std::none_of(std::begin(kKnownFirst), std::end(kKnownFirst),
                        [&](const char* piece) { return type == piece; }) ||
           lent("@" + tech_name(type));
}

int World::order_price(const RoomPlacement& at) const {
    return data_.room(at.type).cost_to_build + price(at);
}

bool World::order(const RoomPlacement& at, bool planned) {
    if ((planned && !can_order(at.type)) || !can_place(at)) return false;
    if (room_scalable(at.type) && !sound(at, at.fittings)) return false;
    if (!afford(order_price(at))) return false;
    add_site(at);
    tag_price(-data_.room(at.type).cost_to_build, rooms_.back());
    return true;
}

bool World::open_segment(Deck deck, int n) {
    if (!can_open(deck, n) || energy.stored < segment_price()) return false;
    energy.take(segment_price());
    Span& own = spans_[static_cast<size_t>(deck)];
    own.moving = n < own.first ? own.first : n;
    own.first = std::min(own.first, n);
    ++own.count;
    own.opened = 0;
    ++revision_;
    return true;
}

const Room* World::room_at(Deck deck, int x, int y) const {
    if (y < 0 || y >= kSegmentCellsAcross) return nullptr;
    const int room =
        cells_[static_cast<size_t>(deck)][static_cast<size_t>(y) * kRingCells + static_cast<size_t>(ring(x))];
    return room < 0 ? nullptr : &rooms_[static_cast<size_t>(room)];
}

// The original's round, 0x4A2180 and then 0x46F4B0 for every room.
void World::step() {
    ++round_;
    // With its last segment taken there is nothing left to play, only the clock of the scripts.
    if (!segment_decks()) return;
    land_.step();
    grow();
    if (round_ % (60 * kRoundsPerSecond) == 0) {
        std::rotate(balance_.earned.begin(), balance_.earned.begin() + 1, balance_.earned.end());
        std::rotate(balance_.spent.begin(), balance_.spent.begin() + 1, balance_.spent.end());
        balance_.earned.back() = energy.earned, balance_.spent.back() = energy.spent;
        energy.earned = energy.spent = 0;
    }
    crate_shows_.erase(std::remove_if(crate_shows_.begin(), crate_shows_.end(),
                                      [&](const CrateShow& s) {
                                          return s.ends >= 0 &&
                                                 round_ >= s.ends + (s.used ? kCrateFolding : kCrateClosing);
                                      }),
                       crate_shows_.end());
    price_tags_.erase(std::remove_if(price_tags_.begin(), price_tags_.end(),
                                     [&](const PriceTag& tag) { return round_ - tag.round >= kPriceTagRounds; }),
                      price_tags_.end());
    for (Span& s : spans_) {
        for (size_t side = 0; side < 2; ++side)
            if (s.broken >> side & 1 && s.forced[side] < kBulkheadOpen)
                s.forced[side] = std::min(kBulkheadOpen, s.forced[side] + 16);
        if (s.opened >= kBulkheadOpen) continue;
        s.opened = std::min(kBulkheadOpen, s.opened + 16);
        revision_ += s.opened == kBulkheadOpen;
    }
    spoil();
    const auto collectors = std::count_if(rooms_.begin(), rooms_.end(),
                                          [](const Room& r) { return r.at.type == "collector" && r.working(); });
    const int beyond = energy.stored - collector_holds_ * static_cast<int>(collectors);
    if (beyond > 0) energy.take(std::min(beyond, kDrainPerRound));
    // What is stored can be drawn on as well; the running costs never take from the store.
    energy.available = energy.stored;
    energy.demand = energy.supply = 0;
    for (const int i : served_) run(rooms_[static_cast<size_t>(i)]);
    tick_bombs();
    for (size_t i = 0; i < rooms_.size(); ++i)
        if (rooms_[i].at.type == "gunner") watch(i);
    if (round_ % kRoundsPerSecond == 0) command();
    clear_bodies();
    tick_disasters();
    for (Scuzzer& s : scuzzers_) run(s);
    for (size_t i = 0; i < rooms_.size(); ++i)
        if (hotel_stars(rooms_[i].at.type)) swing(i);
    for (Room& room : rooms_) run_doors(room);
    for (size_t i = 0; i < rooms_.size(); ++i)
        if (rooms_[i].at.type == "sick_bay" && rooms_[i].built()) tend(i);
    for (size_t i = 0; i < rooms_.size(); ++i)
        if (rooms_[i].at.type == "cargo_bay" && rooms_[i].built()) sort_cargo(i);
    for (Room& room : rooms_)
        if (room.at.type == "vendor" && room.working()) stock(room);
    for (Room& room : rooms_)
        if (room.at.type == "disco") play_disco(room);
    for (size_t i = 0; i < rooms_.size(); ++i)
        if (rooms_[i].at.type == "holosuite") run_holosuite(i);
    for (size_t i = 0; i < rooms_.size(); ++i)
        if (rooms_[i].at.type == "orophux") run_orophux(i);
    for (Room& room : rooms_)
        if (room.at.type == "casino") run_casino(room);
    for (Room& room : rooms_)
        if (room.at.type == "fountain" && room.built()) room.fountain.step(room.working());
    end_auctions();
    arrive();
    tend_temple();
    slide_shutters();
    for (size_t i = 0; i < peeps_.size();)
        if (run(peeps_[i]))
            get_over_slap(peeps_[i++]);
        else
            peeps_.erase(peeps_.begin() + static_cast<std::ptrdiff_t>(i));
    blasts_.erase(std::remove_if(blasts_.begin(), blasts_.end(),
                                 [&](const Blast& b) { return round_ - b.round >= kBlastRounds; }),
                  blasts_.end());
    razings_.erase(std::remove_if(razings_.begin(), razings_.end(),
                                  [&](const Razing& r) { return round_ - r.round >= kRazingRounds; }),
                   razings_.end());
    burnt_.erase(
        std::remove_if(burnt_.begin(), burnt_.end(), [&](const Burnt& b) { return round_ - b.round >= kBurntRounds; }),
        burnt_.end());
    impacts_.erase(std::remove_if(impacts_.begin(), impacts_.end(),
                                  [&](const Impact& i) { return round_ - i.round >= kImpactRounds; }),
                   impacts_.end());
    if (round_ % kRoundsPerSecond == 0) breed();
    vermin_.erase(std::remove_if(vermin_.begin(), vermin_.end(), [&](Vermin& v) { return !run(v); }), vermin_.end());
    bursts_.erase(std::remove_if(bursts_.begin(), bursts_.end(),
                                 [&](const Burst& b) { return round_ - b.round >= kBurstRounds; }),
                  bursts_.end());
}

void World::run(Room& room) {
    if (!room.built()) return;  // a building site takes and gives no energy
    // An energy node (the power booster) takes its energy from the store; if that is not there it switches off.
    if (room.at.type == "collector_node" && round_ > room.next_second) {
        room.next_second = round_ + kRoundsPerSecond;  // the original's "second" is seven rounds long
        if (room.switched_on && room.working() && --room.countdown <= 0) {
            if (energy.stored >= node_spend_) {
                energy.take(node_spend_);
                tag_price(-node_spend_, room);
                room.countdown = node_seconds_;
            } else {
                room.switched_on = false;
                room.countdown = 0;
            }
        }
    }

    bool fed = false;
    // Worn out it fails, until it has been repaired.
    if (room.switched_on && room.wear < kWearMost) {
        if (room.running_cost <= 0) {
            energy.supply -= room.running_cost;
            energy.available -= room.running_cost;
            fed = true;
        } else {
            energy.demand += room.running_cost;
            fed = energy.available >= room.running_cost;
            // A room that does not get its share leaves nothing for those behind it.
            energy.available = fed ? energy.available - room.running_cost : 0;
        }
    }
    room.power = std::max(0, std::min(255, room.power + (fed ? kPowerRate : -kPowerRate)));
    draw_fault(room);
    if (room.at.type == "recycler") swing(room);
    if (room.at.type == "cocktail_bar") tell_pianist(room, round_);
}

}  // namespace startopia
