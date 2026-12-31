// What visitors and residents do in a round (docs/engine/people.md, "Peeps"): they arrive through the port, their needs
// change by the second, they walk to the room that serves the lowest one, queue, use it, and visitors leave again.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "world/world.h"

namespace startopia {
namespace {

// What serves which need.
struct Service {
    const char* room;
    Need need;
    const char* wanted;  // the cutoff below which a peep goes there
    const char* mood;    // what it does to the peep
};
constexpr Service kServices[] = {
    {"lavotron", kToilet, "CUTOFF_BURSTING", "MOOD_INC_LAVOTRONING"},
    {"vendor", kNourishment, "CUTOFF_UNDERNOURISHED", "MOOD_INC_USE_VENDING_MACHINE"},
    {"berth", kSleep, "CUTOFF_TIRED", "MOOD_INC_RESTING"},
    {"hotel_one", kSleep, "CUTOFF_TIRED", "MOOD_INC_HOTEL_ONE"},
    {"hotel_two", kSleep, "CUTOFF_TIRED", "MOOD_INC_HOTEL_TWO"},
    {"hotel_three", kSleep, "CUTOFF_TIRED", "MOOD_INC_HOTEL_THREE"},
    {"shop_general", kFun, "CUTOFF_BORED", "MOOD_INC_SHOPPING_GENERAL"},
    {"shop_music", kFun, "CUTOFF_BORED", "MOOD_INC_SHOPPING_MUSIC"},
    {"love_nest", kLove, "CUTOFF_HORNY", "MOOD_INC_LOVING"},
    {"disco", kFun, "CUTOFF_BORED", "MOOD_INC_DANCING"},
    {"holosuite", kFun, "CUTOFF_BORED", "MOOD_INC_HOLOSUITE"},
    // assumption: the original weighs all needs a room raises; this one gives love most of all, then fun.
    {"orophux", kFun, "CUTOFF_BORED", "MOOD_INC_OROPHUXING"},
    {"orophux", kLove, "CUTOFF_HORNY", "MOOD_INC_OROPHUXING"},
    {"casino", kFun, "CUTOFF_BORED", "MOOD_INC_GAMBLE_WIN"},
    {"fountain", kFun, "CUTOFF_BORED", "MOOD_INC_FOUNTAIN"},
    // Drinking is fun; by the missions' rows it takes nourishment rather than gives it.
    {"rough_bar", kFun, "CUTOFF_BORED", "MOOD_INC_ROUGH_BAR"},
    {"cocktail_bar", kFun, "CUTOFF_BORED", "MOOD_INC_COCKTAIL_BAR"},
    {"beer_bar", kFun, "CUTOFF_BORED", "MOOD_INC_BEER_BAR"},
    // Neither food nor a bed: by the missions' rows it is fun for gem slugs, and nothing at all for the others.
    {"slugpartment", kFun, "CUTOFF_BORED", "MOOD_INC_SLUG_BAR"},
    {"viewing_gallery", kFun, "CUTOFF_BORED", "MOOD_INC_GALLERY"},
    // assumption: the original weighs the temple with the other rooms; here a soul below CUTOFF_BORED seeks it.
    {"temple", kSoul, "CUTOFF_BORED", "MOOD_INC_TEMPLE"},
};
// The diseases in the order of the exe's numbers (0x5C44D0), from 1 on, as the moods files name them.
constexpr const char* kDiseaseNames[kDiseases] = {"EXPLODYHEAD", "BLOTCHYGREEN",      "SPACEPLAGUE", "ALIENSPAWN",
                                                  "COMMONCOLD",  "RADIATIONSICKNESS", "SOLARFEVER",  "LUNAPSYCHOSIS",
                                                  "NYMPHITUS",   "GUTWORMS",          "DROOPEYE",    "HYPERACTIVITUS"};
// Rounds after which who waits for a free piece in the sick bay looks round for another one.
constexpr int kPatience = 30;

// A talent of a new peep: 0 to 5, the low ones more often (the exe, 0x435650).
int talent(LevelRandom& dice) {
    const int drawn = dice.next() % 22;
    int level = 0;
    for (int upto = 6; level < 5 && drawn > upto;) upto += 6 - ++level;
    return level;
}

// How much of a criminal somebody is who is one: around the middle more seldom (the exe, 0x435650).
int crime_level(LevelRandom& dice) {
    const int first = dice.next() & 0x7F, second = dice.next() & 0x7F;
    return std::clamp(std::abs(first + second - 128), 1, 127);
}

bool shop(const std::string& room) {
    return room == "shop_general" || room == "shop_music";
}

// These are gone into, the dine-o-mat is used from in front of it.
bool enters(const Room& room) {
    return room.at.type == "lavotron" || room.at.type == "berth" || hotel_stars(room.at.type) || shop(room.at.type) ||
           room.at.type == "holosuite";
}

bool siren(const Peep& p) {
    return p.race == "siren" || p.race == "male_siren";
}

// ponytail: the original plays "fix" at the recycler to its end; that is a second.
constexpr int kRecycleRounds = 6;
// A walking peep looks around every so many rounds (the exe, 0x428550), for a bin if it has a wrapper and for
// statues and art; the take that throws it in is about this long.
constexpr int kLookRounds = 8, kBinRounds = 6;
// Before a piece of art it plays "agree" at a tenth of its speed and then once as usual (the exe, 0x4298F0).
// ponytail: that goes with the length of the race's take, about 26 to 42 rounds; one number here.
constexpr int kAdmireRounds = 30;
// Workers at a recycler or a factory.
constexpr int kWorkPlaces = 4;

// Its workers go into the machine's room and are shown there.
bool workplace(const std::string& room) {
    return room == "recycler" || room == "workshop";
}

int side_of(const Room& room, int x, int y) {
    return y < room.at.y ? 0 : x >= room.at.x + room.size.along ? 1 : y >= room.at.y + room.size.across ? 2 : 3;
}

struct Bad {
    Need need;
    const char* cutoff;
    const char* mood;
};
constexpr Bad kBad[] = {
    {kBody, "CUTOFF_BAD_BODY", "MOOD_BAD_BODY"},       {kFun, "CUTOFF_BAD_FUN", "MOOD_BAD_FUN"},
    {kLove, "CUTOFF_BAD_LOVE", "MOOD_BAD_LOVE"},       {kNourishment, "CUTOFF_BAD_NOURISH", "MOOD_BAD_NOURISH"},
    {kSleep, "CUTOFF_BAD_SLEEP", "MOOD_BAD_SLEEP"},    {kSoul, "CUTOFF_BAD_SOUL", "MOOD_BAD_SOUL"},
    {kToilet, "CUTOFF_BAD_TOILET", "MOOD_BAD_TOILET"},
};

const Service* service(const std::string& room) {
    for (const Service& s : kServices)
        if (room == s.room) return &s;
    return nullptr;
}

}  // namespace

void change(Peep& p, const std::vector<int>& by) {
    for (size_t i = 0; i < by.size() && i < p.needs.size(); ++i)
        p.needs[i] = std::max(0, std::min(kNeedMost, p.needs[i] + by[i]));
}

const char* disease_name(int disease) {
    return kDiseaseNames[disease - 1];
}

int expected_rank(const Peep& p) {
    return std::max(p.rank, (p.talent[0] + p.talent[1] + p.talent[2]) / 3);
}

bool hidden(const World& world, const Peep& p) {
    if (world.locked_up(p)) return true;
    if (p.job != Peep::Job::kUse) return false;
    const Room& room = world.rooms()[static_cast<size_t>(p.target)];
    if (hotel_stars(room.at.type)) return p.place >= 0;  // behind its window
    if (room.at.type == "holosuite") return p.busy > 0 && room.holo.shut();
    if (room.at.type == "orophux") return p.act != Peep::kWaitsBelow;
    return enters(room) && p.busy >= world.walk_in(p);
}

std::array<float, 2> World::inside(const Peep& p) const {
    const Room& room = rooms_[static_cast<size_t>(p.target)];
    if (bar_room(room.at.type)) return bar_position(p);
    if (room.at.type == "disco") return floor_position(p);
    if (room.at.type == "temple") return temple_position(p);
    if (room.at.type == "viewing_gallery" && p.place >= 0) return gallery_place(room, p.place);
    if (room.at.type == "orophux" && p.place >= 0) return orophux_way(room, {p.x + 0.5f, p.y + 0.5f}, p.place, 1);
    if (room.at.type == "casino" && p.place >= 0) return casino_place(room, p.place);
    if (room.at.type == "fountain" && p.place >= 0) return fountain_place(room, p.place);
    if (workplace(room.at.type) && p.place >= 0) {
        // The four sides of the machine, which stands a cell in front of the room's middle (the exe, 0x46A540).
        const auto& front = kOut[(room.at.quarter_turns + 2) & 3];
        const auto& side = kOut[p.place & 3];
        return {room.at.x + room.size.along / 2.0f + front[0] + 1.5f * side[0],
                room.at.y + room.size.across / 2.0f + front[1] + 1.5f * side[1]};
    }
    if (room.at.type == "securitycontrol") {
        // Six seats around the gun in the middle, as many as the original gives out (the exe, 0x474C40). Assumption:
        // before the four screens in the corners and the two consoles between them.
        constexpr float kSeats[6][2] = {{-2.7f, -1.6f}, {0, -1.8f}, {2.5f, -1.7f},
                                        {2.5f, 1.7f},   {0, 1.8f},  {-2.7f, 1.6f}};
        std::array<float, 2> at{kSeats[p.place % 6][0], kSeats[p.place % 6][1]};
        for (int q = 0; q < (room.at.quarter_turns & 3); ++q) at = {-at[1], at[0]};
        return {room.at.x + room.size.along / 2.0f + at[0], room.at.y + room.size.across / 2.0f + at[1]};
    }
    if (room.at.type == "sick_bay") {
        const std::array<float, 2> from = bay_spot(p, p.came), to = bay_spot(p, p.place);
        const float done = static_cast<float>(p.stride) / static_cast<float>(std::max(1, bay_way(p)));
        return {from[0] + (to[0] - from[0]) * done, from[1] + (to[1] - from[1]) * done};
    }
    if (p.place >= 0 && p.place < static_cast<int>(room.at.fittings.size())) {
        const Fitting& piece = room.at.fittings[static_cast<size_t>(p.place)];
        std::array<float, 2> at{};
        if (piece.type == "cell") at = {0.5f, 0.5f};  // the middle of its two by two cells
        // In front of a piece of the laboratory, the projector is three cells across.
        if (study_rounds(piece.type)) at = {0, piece.type == "projector" ? 1.4f : 0.4f};
        for (int q = 0; q < (piece.quarter_turns & 3); ++q) at = {-at[1], at[0]};
        return {piece.x + 0.5f + at[0], piece.y + 0.5f + at[1]};
    }
    std::array<float, 2> middle{0, 0};
    // Where the hotels' doors stand from their middles, by the meshes of their models: the motel's and the revolving
    // one of the two star hotel are round booths, the three star's slides in its front wall.
    constexpr float kDoors[][2] = {{0, 0.5f}, {1, 0.84f}, {0, 1}};
    if (const int stars = hotel_stars(room.at.type)) middle = {kDoors[stars - 1][0], kDoors[stars - 1][1]};
    for (int q = 0; q < (room.at.quarter_turns & 3); ++q) middle = {-middle[1], middle[0]};
    return {room.at.x + room.size.along / 2.0f + middle[0], room.at.y + room.size.across / 2.0f + middle[1]};
}

// Doctor and patient at the pieces, in cells from the piece's own before it is turned. Every piece has
// a red plate on its floor for the patient and a yellow one for the doctor; recordings of the original show both at the
// diagnosis unit. assumption: the patient of the x-ray machine stands between its plates.
std::array<float, 2> World::bay_spot(const Peep& p, int place) const {
    const std::vector<Fitting>& pieces = rooms_[static_cast<size_t>(p.target)].at.fittings;
    if (place < 0 || place >= static_cast<int>(pieces.size())) return {p.x + 0.5f, p.y + 0.5f};
    const Fitting& piece = pieces[static_cast<size_t>(place)];
    std::array<float, 2> at{};
    if (piece.type == "health_charts") at = p.patient ? std::array<float, 2>{0, 1} : std::array<float, 2>{-1, 0};
    if (piece.type == "dispenser") at = p.patient ? std::array<float, 2>{0, 0} : std::array<float, 2>{1, 0};
    if (piece.type == "medi_bed") at = p.patient ? std::array<float, 2>{0.4f, 0.5f} : std::array<float, 2>{-0.5f, 0.5f};
    if (piece.type == "x_ray_machine") at = p.patient ? std::array<float, 2>{0.6f, 0.5f} : std::array<float, 2>{2, 0};
    for (int q = 0; q < (piece.quarter_turns & 3); ++q) at = {-at[1], at[0]};
    return {piece.x + 0.5f + at[0], piece.y + 0.5f + at[1]};
}

int World::bay_way(const Peep& p) const {
    const std::array<float, 2> from = bay_spot(p, p.came), to = bay_spot(p, p.place);
    return kRoundsPerCell * static_cast<int>(std::lround(std::abs(to[0] - from[0]) + std::abs(to[1] - from[1])));
}

int World::walk_in(const Peep& p) const {
    const std::array<float, 2> to = inside(p);
    // Inside a bar it also walks from seat to seat, and off a dance floor from where it stands.
    const Room& room = rooms_[static_cast<size_t>(p.target)];
    const std::string& type = room.at.type;
    if (type == "orophux" && p.place >= 0)
        return static_cast<int>(
            std::lround(kRoundsPerCell * orophux_way_length(room, {p.x + 0.5f, p.y + 0.5f}, p.place)));
    if (type == "casino" && p.place >= 0)
        return static_cast<int>(
            std::lround(kRoundsPerCell * casino_way_length(room, {p.x + 0.5f, p.y + 0.5f}, p.place)));
    if (type == "fountain" && p.place >= 0)
        return static_cast<int>(
            std::lround(kRoundsPerCell * fountain_way_length(room, {p.x + 0.5f, p.y + 0.5f}, p.place)));
    const bool moves = bar_room(type) || type == "disco";
    const std::array<float, 2> from = moves ? walk_start(p) : std::array<float, 2>{p.x + 0.5f, p.y + 0.5f};
    return kRoundsPerCell * static_cast<int>(std::lround(std::abs(to[0] - from[0]) + std::abs(to[1] - from[1])));
}

int World::peep_count(const std::string& race) const {
    if (race == "memau")
        return static_cast<int>(std::count_if(vermin_.begin(), vermin_.end(), [](const Vermin& v) { return v.memau; }));
    // An agent is of its own race "spy" (the exe's CSpy), whatever it looks like.
    return static_cast<int>(std::count_if(peeps_.begin(), peeps_.end(), [&](const Peep& p) {
        return !p.side && (p.spy ? race == "spy" : p.race == race);
    }));
}

int World::resident_count() const {
    return static_cast<int>(std::count_if(peeps_.begin(), peeps_.end(), [](const Peep& p) { return p.resident; }));
}

void World::set_arrivals(const std::string& race, int every, int most) {
    for (Intake& in : intakes_)
        if (in.race == race) {
            in.every = every, in.most = most;
            in.wait = std::min(in.wait, every);
            return;
        }
    intakes_.push_back({race, every, most, every});
}

Peep* World::peep(int number) {
    for (Peep& p : peeps_)
        if (p.number == number) return &p;
    return nullptr;
}

int World::hire_price(const Peep& p) const {
    // The exe, 0x432A60.
    const int sum = p.talent[0] + p.talent[1] + p.talent[2];
    return data_.number("PEEP_COST_HIRE_SCALER") * sum * sum + 50;
}

// The exe, 0x480990. Assumption: its cutoffs are those below which a need spoils the mood.
// In the order of the mood pictures.
constexpr Need kPictures[] = {kBody, kNourishment, kToilet, kLove, kFun, kSleep, kSoul};

// The exe, 0x430ED0, 0x4BDD00 and 0x4D9EA0.
std::array<float, 8> World::moods() const {
    std::array<float, 8> sums{};
    int count = 0;
    for (const Peep& p : peeps_) {
        if (p.needs[kBody] < 1 || p.side) continue;  // it is dying, or not one of the station's
        ++count;
        for (size_t i = 0; i < std::size(kPictures); ++i) sums[i] += static_cast<float>(p.needs[kPictures[i]]);
        sums[7] += static_cast<float>(std::min({p.needs[kMind], p.needs[kBody], p.needs[kSoul]}));
    }
    for (float& sum : sums) sum = count ? sum / static_cast<float>(count * kNeedMost) : 1.0f;
    return sums;
}

int World::mood(const Peep& p) const {
    const auto worst = std::min_element(std::begin(kPictures), std::end(kPictures),
                                        [&](Need a, Need b) { return p.needs[a] < p.needs[b]; });
    for (const Bad& bad : kBad)
        if (bad.need == *worst && p.needs[*worst] < data_.mood(bad.cutoff, p.race)[0])
            return static_cast<int>(worst - std::begin(kPictures)) + 1;
    return 10;
}

int World::promote_price(const Peep& p) const {
    // The exe, 0x432A90, with its PEEP_COST_PROMOTE_SCALER of 10: a tenth of what somebody of the next rank costs.
    const int sum = 3 * (p.rank + 1);
    return (data_.number("PEEP_COST_HIRE_SCALER") * sum * sum + 50) / 10;
}

bool World::hire(int number) {
    Peep* p = peep(number);
    // assumption: nobody who has a sentence to serve can be hired.
    if (!p || p->resident || p->side || p->crime < 0 || p->race == kPenitent || !afford(hire_price(*p))) return false;
    p->resident = true;
    change(*p, data_.mood("MOOD_HIRED", p->race));
    // What it did as a visitor ends here: a hired one takes orders.
    if (p->job == Peep::Job::kLeave || p->job == Peep::Job::kRomp) p->job = Peep::Job::kIdle;
    return true;
}

bool World::fire(int number) {
    Peep* p = peep(number);
    if (!p || !p->resident) return false;
    p->resident = false;
    change(*p, data_.mood("MOOD_FIRED", p->race));
    return true;
}

// The exe, 0x431810: as glad as when it was hired.
bool World::promote(int number) {
    Peep* p = peep(number);
    if (!p || !p->resident || p->rank >= kRankMost || !afford(promote_price(*p))) return false;
    ++p->rank;
    change(*p, data_.mood("MOOD_HIRED", p->race));
    return true;
}

// The exe, 0x4272A0: every 10 to 20 minutes a resident gets better at something, and it minds a rank below its worth.
void World::learn(Peep& p) {
    if (p.learns < round_) {
        p.learns = next_lesson();
        int& talent = p.talent[static_cast<size_t>(dice_.next() % 3)];
        talent = std::min(kRankMost, talent + 1);
    }
    for (int n = p.rank; n < expected_rank(p); ++n) change(p, data_.mood("MOOD_INC_UNDERRANKED", p.race));
}

int World::next_lesson() {
    constexpr int kMinute = 60 * kRoundsPerSecond;
    return round_ + 10 * kMinute + dice_.next() % (10 * kMinute);
}

// Free cells beside the working ports of a deck.
std::vector<int> World::ports(Deck deck) const {
    std::vector<int> out;
    for (const Room& room : rooms_) {
        if (room.at.type != "port" || room.at.deck != deck || !room.working()) continue;
        const std::vector<int> cells = beside(room);
        out.insert(out.end(), cells.begin(), cells.end());
    }
    return out;
}

// The port beside that cell has seen somebody come or go.
void World::count_use(Deck deck, int cell) {
    for (Room& room : rooms_) {
        if (room.at.type != "port" || room.at.deck != deck) continue;
        const std::vector<int> cells = beside(room);
        if (std::find(cells.begin(), cells.end(), cell) != cells.end()) {
            ++room.uses;
            return;
        }
    }
}

// A berth is entered through its doors, every other room is used from beside it.
std::vector<int> World::entrances(const Room& room) const {
    if (!room_scalable(room.at.type)) return beside(room);
    std::vector<int> out;
    for (const Fitting& piece : room.at.fittings) {
        if (piece.type != "door") continue;
        const int x = piece.x + kOut[piece.quarter_turns & 3][0], y = piece.y + kOut[piece.quarter_turns & 3][1];
        if (span(room.at.deck).has(segment_of(x)) && y >= 0 && y < kSegmentCellsAcross && !blocked(room.at.deck, x, y))
            out.push_back(grid_cell(x, y));
    }
    return out;
}

// How many can use the room at once: one a bunk or love bench, else what the exe's rooms hold (0x45F850, 0x475B80).
int World::places_of(const Room& room) const {
    if (const int stars = hotel_stars(room.at.type)) return stars == 1 ? 2 : 3;
    if (shop(room.at.type)) return 3;
    if (room.at.type == "viewing_gallery") return kGalleryPlaces;
    if (room.at.type == "orophux") return Orophux::kPlaces;
    if (room.at.type == "casino") return Casino::kPlaces;
    if (room.at.type == "fountain") return Fountain::kPlaces;
    if (!room_scalable(room.at.type)) return 1;
    if (bar_room(room.at.type)) return bar_seats(room);
    // A dancer a cell of the floor (the exe, 0x4574F0); what stands there takes its cells.
    if (room.at.type == "disco")
        return room.size.along * room.size.across -
               static_cast<int>(std::count_if(room.at.fittings.begin(), room.at.fittings.end(),
                                              [](const Fitting& f) { return f.type != "door"; }));
    const bool love = room.at.type == "love_nest";
    const auto pieces = std::count_if(room.at.fittings.begin(), room.at.fittings.end(),
                                      [&](const Fitting& f) { return f.type == (love ? "love_bench" : "bunk"); });
    // Without a bench a guest joins the Siren on her chair (the exe, 0x464490).
    return love ? std::max(1, static_cast<int>(pieces)) : static_cast<int>(pieces);
}

int World::free_place(const Peep& p, int first, int places) const {
    int place = first;
    for (int i = 0; i < places; ++i) {
        place = (first + i) % places;
        if (std::none_of(peeps_.begin(), peeps_.end(), [&](const Peep& o) {
                return o.number != p.number && o.job == Peep::Job::kUse && o.target == p.target && o.place == place;
            }))
            break;
    }
    return place;
}

// The cells of a room's queue, its head first: at the door of a berth, else in front of the room, then straight away
// from it and round what stands in the way. The front is the side the model's +y looks to: the lavotron's door is
// there, and the dine-o-mat's user looks back from it (the exe, 0x47DF30 and 0x42AA10).
std::vector<int> World::queue(const Room& room, size_t length) const {
    std::vector<int> line = entrances(room);
    if (line.empty()) return line;
    int head = line.front();
    if (!room_scalable(room.at.type)) {
        const int side = (room.at.quarter_turns + 2) & 3;
        const int x = side == 1   ? room.at.x + room.size.along
                      : side == 3 ? room.at.x - 1
                                  : room.at.x + (room.size.along - (side == 2)) / 2;
        const int y = side == 0   ? room.at.y - 1
                      : side == 2 ? room.at.y + room.size.across
                                  : room.at.y + (room.size.across - (side == 3)) / 2;
        const int front = grid_cell(x, y);
        if (std::find(line.begin(), line.end(), front) != line.end()) head = front;
    }
    int towards = side_of(room, grid_x(head), grid_y(head));
    line = {head};
    while (line.size() < length) {
        int next = -1;
        for (const int turn : {0, 1, 3}) {
            const int side = (towards + turn) & 3;
            const int x = grid_x(line.back()) + kOut[side][0], y = grid_y(line.back()) + kOut[side][1];
            if (!span(room.at.deck).has(segment_of(x)) || y < 0 || y >= kSegmentCellsAcross ||
                blocked(room.at.deck, x, y) || std::find(line.begin(), line.end(), grid_cell(x, y)) != line.end())
                continue;
            next = grid_cell(x, y), towards = side;
            break;
        }
        if (next < 0) break;
        line.push_back(next);
    }
    return line;
}

// The exe, 0x428550: a square around it, mostly of 3 x 3 cells and now and then of up to 11 x 11.
bool World::in_sight(const Peep& p, const Room& room) const {
    const int drawn = ((p.number + round_) & 0x3F) * 2 + 1, reach = (drawn > 11 ? 3 : drawn) / 2;
    // A piece is found at its middle cell.
    const Footprint size = room_footprint(room.at);
    return room.at.deck == p.deck && std::abs(room.at.x + size.along / 2 - p.x) <= reach &&
           std::abs(room.at.y + size.across / 2 - p.y) <= reach;
}

// Only a bin nobody else is at.
int World::bin_in_sight(const Peep& p) const {
    for (int i = 0; i < static_cast<int>(rooms_.size()); ++i) {
        const Room& r = rooms_[static_cast<size_t>(i)];
        if (r.at.type == "litter_bin" && in_sight(p, r) &&
            std::none_of(peeps_.begin(), peeps_.end(), [&](const Peep& o) { return o.detour == i; }))
            return i;
    }
    return -1;
}

// Each statue or work of art in sight is one chance in STATUE_UNLIKELINESS. The dice are only thrown for one.
int World::admired_in_sight(const Peep& p) {
    const int unlikely = std::max(1, tuned("STATUE_UNLIKELINESS", 10));
    for (int i = 0; i < static_cast<int>(rooms_.size()); ++i) {
        const Room& r = rooms_[static_cast<size_t>(i)];
        if (admired_mood(r.at.type) && in_sight(p, r) && dice_.next() % unlikely == 0) return i;
    }
    return -1;
}

// The exe, 0x429630.
void World::bin(Peep& p) {
    Room& bin = rooms_[static_cast<size_t>(p.detour)];
    const int there = approach(p, beside(bin));
    if (there == 0) return void(p.stride = 0);
    if (there > 0) {
        face(p, bin);
        if (++p.stride < kBinRounds) return;
        ++bin.units, bin.value += kJunkValue;
        p.wrapper = false;
    }
    p.detour = -1;  // done, or there is no way to it
}

// The exe, 0x4298F0: it walks to the piece, faces it, takes it in and is the better for it.
void World::admire(Peep& p) {
    const Room& piece = rooms_[static_cast<size_t>(p.detour)];
    const int there = approach(p, beside(piece));
    if (there == 0) return void(p.stride = 0);
    if (there > 0) {
        face(p, piece);
        if (++p.stride < kAdmireRounds) return;
        change(p, data_.mood(admired_mood(piece.at.type), p.race));
    }
    p.detour = -1;
}

// Once a second: who is due comes out of the port.
void World::arrive() {
    if (round_ % kRoundsPerSecond) return;
    for (Intake& in : intakes_) {
        if (!in.every || peep_count(in.race) >= in.most || --in.wait > 0) continue;
        in.wait = in.every;
        if (ports(Deck::kSub).empty()) continue;
        Peep p;
        p.race = in.race;
        const int criminals = tuned("PEEP_CRIMINAL_PROBABILITY", 0);  // of a hundred
        if (criminals > 0 && dice_.next() % 100 < criminals) p.crime = crime_level(dice_);
        // Some come ill, with one of the diseases vermin carry (the exe, 0x435650); guests of the script never do.
        const int ill = tuned("DISEASE_DOCKING_CHANCE", 0);  // of a hundred
        if (ill > 0 && chance_.next() % 100 < ill) p.disease = vermin_disease();
        appear(p, {});
    }
}

// needs: what the script asks for, empty or -1: drawn between the two blocks of MOOD_AT_BIRTH (the exe, 0x4BCFA0).
void World::appear(Peep p, const std::vector<int>& needs) {
    const std::vector<int> cells = ports(Deck::kSub);
    // Without a working port it steps out in the middle of the deck.
    const int cell = p.x || p.y      ? grid_cell(p.x, p.y)
                     : cells.empty() ? grid_cell(kSegmentCellsAlong / 2, kSegmentCellsAcross / 2)
                                     : cells.front();
    count_use(Deck::kSub, cell);
    p.number = ++numbers_;
    const std::vector<int>&best = data_.mood("MOOD_AT_BIRTH", p.race), &least = data_.mood("MOOD_AT_BIRTH2", p.race);
    for (size_t i = 0; i < p.needs.size(); ++i) {
        const int part = dice_.next() & 0xFF;
        const int drawn =
            i < std::min(best.size(), least.size()) ? (best[i] * part + least[i] * (255 - part)) / 255 : 0;
        p.needs[i] = std::min(kNeedMost, i < needs.size() && needs[i] >= 0 ? needs[i] : drawn);
    }
    for (int& t : p.talent) {
        const int drawn = talent(dice_);
        if (t < 0) t = drawn;
    }
    p.x = p.from_x = grid_x(cell);
    p.y = p.from_y = grid_y(cell);
    p.money = (data_.mood("POOREST", p.race)[0] + data_.mood("RICHEST", p.race)[0]) / 2;
    p.learns = next_lesson();
    peeps_.push_back(p);
    tally(arrived_, p);
}

void World::add_peep(const Guest& guest) {
    // The script's droids are no peeps (tutorial 2 builds with the one it places).
    if (guest.at && (guest.race == "scutter" || guest.race == "police_scutter")) {
        add_scuzzer(Deck::kSub, guest.at->at(0), guest.at->at(1), guest.race == "police_scutter");
        ++revision_;
        return;
    }
    if (guest.race == "memau") {  // an animal that steps off at the port
        const std::vector<int> cells = ports(Deck::kSub);
        const int cell = cells.empty() ? grid_cell(kSegmentCellsAlong / 2, kSegmentCellsAcross / 2) : cells.front();
        return add_memau(Deck::kSub, grid_x(cell), grid_y(cell));
    }
    Peep p;
    p.talent = guest.talent;
    p.race = guest.race;
    if (p.race == "spy") {
        // assumption: an agent looks like one of the ordinary visitors.
        constexpr const char* kDisguises[] = {"grey", "gor", "targ", "karmarama", "zedem_monk", "siren"};
        p.race = kDisguises[watch_.next() % std::size(kDisguises)];
    }
    p.resident = guest.resident;
    p.disease = guest.disease;
    p.transport = guest.transport | 1;
    if (guest.criminal) p.crime = crime_level(dice_);
    if (guest.convict) p.crime = -kSentence;
    p.spy = guest.spy;
    p.side = guest.side;
    if (p.side) p.resident = false;  // nobody here pays or orders it about
    if (p.spy) p.acts = round_ + tuned("SPY_NAUGHTINESS_DELAY", 60) * kRoundsPerSecond;
    if (guest.at && free_cell(p.deck, guest.at->at(0), guest.at->at(1))) p.x = guest.at->at(0), p.y = guest.at->at(1);
    appear(p, {guest.needs.begin(), guest.needs.end()});
}

// Once a second.
void World::feel(Peep& p) {
    change(p, data_.mood("MOOD_INC_DEFAULT", p.race));
    if (p.resident) learn(p);
    if (p.job == Peep::Job::kUse) {
        const std::string& room = rooms_[static_cast<size_t>(p.target)].at.type;
        const Service* used = service(room);
        if (workplace(room) || room == "satcom" || room == "securitycontrol" || room == "laboratory" ||
            (room == "sick_bay" && !p.patient && at_piece(p.target, p.place, true)))
            change(p, data_.mood("MOOD_INC_WORK", p.race));
        // The machine, the shop, the HoloSuite, the casino and the fountain pay out at the end, the Siren of a love
        // nest works.
        if (room == "love_nest" && p.resident && siren(p))
            change(p, data_.mood("MOOD_INC_WORK", p.race));
        else if (bar_room(room)) {
            if (seated(p)) {
                const bool faulty = rooms_[static_cast<size_t>(p.target)].faulty;
                change(p, data_.mood(faulty ? std::string(used->mood) + "_FAULTY" : used->mood, p.race));
                if (p.act == Peep::kBarAsleep) change(p, data_.mood("MOOD_INC_RESTING", p.race));
            }
        } else if (room == "disco") {
            feel_dancing(p);
        } else if (room == "orophux") {
            // On board it feels the ride once, orophux.cpp.
            if (p.act == Peep::kWaitsBelow && p.busy >= walk_in(p)) change(p, data_.mood("MOOD_INC_IDLE", p.race));
        } else if (used && p.busy >= 0 && used->need != kNourishment && !shop(room) && room != "holosuite" &&
                   room != "casino" && room != "fountain" && (room != "viewing_gallery" || watching(p))) {
            change(p, data_.mood(used->mood, p.race));
        }
    }
    if (p.disease) change(p, data_.mood(std::string("MOOD_INC_DISEASE_") + disease_name(p.disease), p.race));
    if (p.partner < 0 && data_.moods.count("MOOD_INC_VERMIN_INFECT"))
        change(p, data_.mood("MOOD_INC_VERMIN_INFECT", p.race));
    for (const Bad& bad : kBad)
        if (p.needs[bad.need] < data_.mood(bad.cutoff, p.race)[0]) change(p, data_.mood(bad.mood, p.race));
}

int World::wish(const Peep& p) const {
    const Ways from = ways(p.deck, p.x, p.y);
    int lowest = kNeedMost + 1, best = -1;
    int shortest = 0;
    double most = 0;
    // The exe, 0x433300: every square of the way takes a share of a place's score, so a better price is worth a walk.
    const double per_square = tuned_real("ROOM_SCORE_SCALE_PER_SQUARE", 0.99f);
    for (const Service& s : kServices) {
        const int need = p.needs[s.need];
        if (need > lowest) continue;
        // A Siren does not seek love where she would be the one to give it.
        if (s.need == kLove && p.resident && siren(p)) continue;
        // A hired monk works in the temple.
        if (s.need == kSoul && p.resident && p.race == "zedem_monk") continue;
        // Who has something urgent to do would leave a bar or a disco again at once.
        if ((bar_room(s.room) || std::string(s.room) == "disco") && in_a_hurry(p)) continue;
        for (int i = 0; i < static_cast<int>(rooms_.size()); ++i) {
            const Room& r = rooms_[static_cast<size_t>(i)];
            // The cutoff is only looked up where there is such a room.
            if (r.at.type != s.room || need >= data_.mood(s.wanted, p.race)[0] || !offers(i)) continue;
            // Nor to a bed that does nothing for its race, as a gem slug in the motel: it would never leave.
            // Nor a monk to an Orophux, who has no fun with it, nor anybody but a gem slug to a Slugpartment.
            const bool picky = s.need == kSleep || r.at.type == "orophux" || r.at.type == "slugpartment" ||
                               r.at.type == "casino" || r.at.type == "fountain";
            if (picky && data_.mood(s.mood, p.race)[s.need] <= 0) continue;
            const int steps = way_to(from, p.deck, r);
            if (steps < 0) continue;
            // The shortest queue for its size, then the best score: with the usual prices the nearest. A resident pays
            // nothing.
            const int queue =
                static_cast<int>(std::count_if(peeps_.begin(), peeps_.end(),
                                               [&](const Peep& other) {
                                                   return other.target == i &&
                                                          (other.job == Peep::Job::kGo || other.job == Peep::Job::kUse);
                                               })) /
                std::max(1, places_of(r));
            const double score = (p.resident ? 1.0 : price_weight(r)) * std::pow(per_square, steps);
            if (need < lowest || queue < shortest || (queue == shortest && score > most))
                lowest = need, best = i, shortest = queue, most = score;
        }
    }
    return best;
}

// The steps to the room's door; to one on another deck those to the lift and what the original adds for the change,
// -1: no way there. ponytail: the way from the lift to the room is not looked at.
int World::way_to(const Ways& from, Deck deck, const Room& room) const {
    if (room.at.deck != deck && locked(room.at.deck)) return -1;
    const std::vector<int> goals = room.at.deck == deck ? entrances(room) : lift_cells(deck, room.at.deck);
    int steps = -1;
    for (const int cell : goals)
        if (from.steps[cell] >= 0 && (steps < 0 || from.steps[cell] < steps)) steps = from.steps[cell];
    if (steps < 0 || room.at.deck == deck) return steps;
    return entrances(room).empty() ? -1 : steps + tuned("ROOM_SCORE_DISTANCE_FOR_CHANGE_DECK", 32);
}

bool World::staffed(int room) const {
    return std::any_of(peeps_.begin(), peeps_.end(), [&](const Peep& p) {
        return p.job == Peep::Job::kUse && p.target == room && p.resident && siren(p);
    });
}

bool World::offers(int room) const {
    const Room& r = rooms_[static_cast<size_t>(room)];
    if (!r.working()) return false;
    if (r.at.type == "love_nest") return staffed(room);
    if (r.at.type == "orophux") return r.orophux.grown();
    if (r.at.type == "temple") return temple_visitors() < kTempleVisitors;
    if (r.at.type == "vendor") {
        for (int i = 0; i < kFoods; ++i)
            if (r.feeds & 1 << i && r.food[static_cast<size_t>(i)] > 0) return true;
        return false;
    }
    if (shop(r.at.type) && !r.units)
        return energy.stored >=
               tuned(r.at.type == "shop_music" ? "SHOP_STOCK_RECHARGE_COST_MUSIC" : "SHOP_STOCK_RECHARGE_COST_GENERAL",
                     0);
    return true;
}

// Rubbish waits in it and the energy it becomes has a collector to go to (the exe, 0x46A8E0).
bool World::recycles(const Room& room) const {
    return room.at.type == "recycler" && room.working() && room.units > 0 &&
           std::any_of(rooms_.begin(), rooms_.end(),
                       [](const Room& r) { return r.at.type == "collector" && r.working(); });
}

bool World::makes(const Room& room) const {
    return room.at.type == "workshop" && room.working() && !room.queue.empty();
}

bool World::manned(int room) const {
    return std::any_of(peeps_.begin(), peeps_.end(),
                       [&](const Peep& p) { return p.job == Peep::Job::kUse && p.target == room && p.race == "targ"; });
}

bool World::trading_port() const {
    const bool dock =
        std::any_of(rooms_.begin(), rooms_.end(), [](const Room& r) { return r.at.type == "dry_dock" && r.working(); });
    if (!dock) return false;
    for (int i = 0; i < static_cast<int>(rooms_.size()); ++i)
        if (rooms_[static_cast<size_t>(i)].at.type == "satcom" && rooms_[static_cast<size_t>(i)].working() && manned(i))
            return true;
    return false;
}

// The finished crate appears beside the factory; without room for it, it waits.
void World::deliver(Room& room) {
    const Product& made = room.queue.front();
    for (const int cell : beside(room)) {
        const int x = grid_x(cell), y = grid_y(cell);
        if (!free_cell(room.at.deck, x, y)) continue;
        add_portable({made.type, made.content, x, y, room.at.deck, 0});
        room.queue.erase(room.queue.begin());
        room.labour = 0;
        ++room.uses;
        return;
    }
}

// A round at the factory. ponytail: assumption, a crate takes CARGO_BUILD_ENERGY_TO_LABOUR per cent of its price
// in labour, and a salt hog gives skill + 1 of it a second; the original's steps of work are not read.
void World::manufacture(Peep& p) {
    Room& room = rooms_[static_cast<size_t>(p.target)];
    const int way = walk_in(p);
    if (p.busy < 0) {
        if (++p.busy == 0) p.job = Peep::Job::kIdle, p.place = -1;
        return;
    }
    if (++p.busy < way) return;
    const int worked = p.busy - way;
    if (worked % kRoundsPerSecond != 0) return;
    if (worked > 0 && makes(room)) {
        const int needed = room.queue.front().price * data_.number("CARGO_BUILD_ENERGY_TO_LABOUR") / 100;
        room.labour = std::min(needed, room.labour + p.talent[0] + 1);
        use(static_cast<size_t>(p.target));
        if (room.labour >= needed) deliver(room);
    }
    if (!p.resident || (p.disease && bay_for(p, true) >= 0) || !makes(room) || wish(p) >= 0) p.busy = -std::max(1, way);
}

// The middle of the side its place is on, else another free cell of that side, else any.
std::vector<int> World::work_cells(const Room& room, int place) const {
    std::vector<int> all = beside(room);
    std::vector<int> side;
    for (const int cell : all)
        if (side_of(room, grid_x(cell), grid_y(cell)) == place) side.push_back(cell);
    if (side.empty()) return all;
    return {side[side.size() / 2]};
}

// The exe, 0x428010: the more of a criminal, the sooner.
bool World::tempted(const Peep& p) {
    return p.crime > 0 && dice_.next() % (tuned("CRIMINAL_DOES_A_CRIME_EVERY_X_SECONDS", 120) * 5) < p.crime;
}

// The exe, 0x43C8D0. What is recycled waits for the arm. A thief keeps half: as in the original it is paid that half
// out of the store, and only the other half goes to the arm, so that the station gains nothing by it.
void World::recycle(Peep& p) {
    Room& room = rooms_[static_cast<size_t>(p.target)];
    const int way = walk_in(p);
    if (p.busy < 0) {
        if (++p.busy == 0) p.job = Peep::Job::kIdle, p.place = -1;
        return;
    }
    if (++p.busy < way) return;
    const int worked = p.busy - way;
    if (worked > 0 && worked % kRecycleRounds == 0 && room.units > 0) {
        const int taken = std::min(room.units, p.talent[0] + 1);
        int gained = taken * (room.value / room.units);
        room.units -= taken, room.value -= gained;
        if (p.thieving) {
            witness(p);
            gained /= 2;
            p.money += gained;
            const int lost = std::min(gained, energy.stored);
            energy.take(lost);
            tag_price(-lost, inside(p)[0], inside(p)[1]);
        }
        room.arm.doors.at(static_cast<size_t>(p.place & 3)).moving = true;
        room.arm.pending += gained;
        ++room.uses;
        use(static_cast<size_t>(p.target));
        p.thieving = tempted(p);  // every take is work of its own
    }
    if (worked % kRecycleRounds == 0 &&
        ((!p.resident && !p.thieving) || (p.disease && bay_for(p, true) >= 0) || !recycles(room) || wish(p) >= 0))
        p.busy = -std::max(1, way);
}

// What to do next: leave, or go to the room for the lowest need that has one.
void World::choose(Peep& p) {
    if (p.crime < 0 || p.spy) return plot(p);
    if (p.race == kPenitent) {
        // To kneel, once they are twelve and the stones stand (the exe, 0x439DF0).
        const int temple = temple_room();
        if (temple >= 0 && !locked(Deck::kBio) && temple_.state < 2 && stones_ready())
            p.job = Peep::Job::kGo, p.target = temple, p.place = -1, p.since = -1;
        return;
    }
    // Without a sick bay to go to, the ill carry on like anybody and leave when fed up (the exe, 0x4272A0 and
    // 0x433300 ask for no disease). Who stands about instead chats all day and passes it on.
    const int cure = ill(p) ? bay_for(p, true) : -1;
    p.patient = cure >= 0;
    if (p.patient) {
        p.job = Peep::Job::kGo, p.target = cure, p.since = -1;
        return;
    }
    if (!p.resident && p.needs[kMind] <= data_.mood("CUTOFF_LEAVE", p.race)[0]) {
        p.job = Peep::Job::kLeave;
        return;
    }
    const int best = wish(p);
    if (best < 0) {
        // A visiting monk that is at a crime goes to work in the temple (the exe, 0x428010 and 0x41E690).
        if (!p.resident && p.race == "zedem_monk" && temple_room() >= 0) {
            p.thieving = tempted(p);
            if (p.thieving && seek_temple(p)) return;
        }
        if (!p.resident && seek_romp(p)) return;
        if (p.resident && p.race == "zedem_monk") {
            seek_temple(p);
            return;
        }
        if (p.resident && siren(p)) {
            // A hired Siren takes the chair of a love nest without one.
            const Ways to = ways(p.deck, p.x, p.y);
            for (int i = 0; i < static_cast<int>(rooms_.size()); ++i) {
                const Room& r = rooms_[static_cast<size_t>(i)];
                const bool claimed = std::any_of(peeps_.begin(), peeps_.end(), [&](const Peep& o) {
                    return o.number != p.number && o.target == i && o.resident && siren(o) &&
                           (o.job == Peep::Job::kGo || o.job == Peep::Job::kUse);
                });
                if (r.at.type != "love_nest" || !r.working() || claimed || way_to(to, p.deck, r) < 0) continue;
                p.job = Peep::Job::kGo, p.target = i, p.place = -1, p.since = -1;
                return;
            }
            return;
        }
        // No need to see to: a hired salt hog works at the recycler.
        if (p.resident && p.race == "grey") {
            // And a hired Grey at the health charts of a sick bay.
            const int bay = bay_for(p, false);
            if (bay >= 0) p.job = Peep::Job::kGo, p.target = bay, p.since = -1;
            return;
        }
        if (p.resident && p.race == "targ") {
            // And a hired Targ at a comsensor without one.
            const Ways to = ways(p.deck, p.x, p.y);
            for (int i = 0; i < static_cast<int>(rooms_.size()); ++i) {
                const Room& r = rooms_[static_cast<size_t>(i)];
                const bool claimed = std::any_of(peeps_.begin(), peeps_.end(), [&](const Peep& o) {
                    return o.number != p.number && o.target == i && o.race == "targ" &&
                           (o.job == Peep::Job::kGo || o.job == Peep::Job::kUse);
                });
                if (r.at.type != "satcom" || r.at.deck != p.deck || !r.working() || claimed) continue;
                const std::vector<int> cells = entrances(r);
                if (std::none_of(cells.begin(), cells.end(), [&](int cell) { return to.steps[cell] >= 0; })) continue;
                p.job = Peep::Job::kGo, p.target = i, p.place = -1, p.since = -1;
                return;
            }
            return;
        }
        if (p.resident && p.race == "gor" && stand_guard(p)) return;
        if (p.resident && p.race == "turakken" && seek_bench(p)) return;
        if (p.resident && p.race == "karmarama") {
            // A hired Karmarama gardens on the bio deck.
            if (!locked(Deck::kBio)) p.job = Peep::Job::kGarden, p.target = -1, p.busy = 0;
            return;
        }
        if (p.race != "salt_hog") return;
        // ponytail: of the crimes only this one is built; the original's salt hog goes to the factory every other time.
        p.thieving = tempted(p);
        if (!p.resident && !p.thieving) return;
        const Ways from = ways(p.deck, p.x, p.y);
        for (int i = 0; i < static_cast<int>(rooms_.size()); ++i) {
            const Room& r = rooms_[static_cast<size_t>(i)];
            if (r.at.deck != p.deck || !(p.thieving ? recycles(r) : has_work(r))) continue;
            for (int place = 0; place < kWorkPlaces; ++place) {
                const std::vector<int> cells = work_cells(r, place);
                if (std::any_of(peeps_.begin(), peeps_.end(),
                                [&](const Peep& o) {
                                    return o.number != p.number && o.target == i && o.place == place &&
                                           (o.job == Peep::Job::kGo || o.job == Peep::Job::kUse);
                                }) ||
                    std::none_of(cells.begin(), cells.end(), [&](int cell) { return from.steps[cell] >= 0; }))
                    continue;
                p.job = Peep::Job::kGo;
                p.target = i, p.place = place, p.since = -1;
                return;
            }
        }
        return;
    }
    if (!p.resident && p.money < visit_price(rooms_[static_cast<size_t>(best)])) {
        p.job = Peep::Job::kLeave;  // out of money
        return;
    }
    p.job = Peep::Job::kGo;
    p.target = best;
    p.since = -1;
}

// Whoever is at that piece of a sick bay as its patient or as its doctor.
const Peep* World::at_piece(int room, int place, bool patient) const {
    for (const Peep& p : peeps_)
        if (p.job == Peep::Job::kUse && p.target == room && p.place == place && p.patient == patient) return &p;
    return nullptr;
}

bool World::has_doctor(int room, const Peep& patient) const {
    return std::any_of(peeps_.begin(), peeps_.end(), [&](const Peep& p) {
        return p.number != patient.number && p.job == Peep::Job::kUse && p.target == room && !p.patient && p.place >= 0;
    });
}

// The exe, 0x478F20: a doctor takes health charts without one; a patient those that have a doctor and no patient, else
// a couch to wait on. Without any doctor in the room there is no place for a patient.
int World::bay_place(const Peep& p) const {
    const std::vector<Fitting>& pieces = rooms_[static_cast<size_t>(p.target)].at.fittings;
    if (p.patient && !has_doctor(p.target, p)) return -1;
    int couch = -1;
    for (int i = 0; i < static_cast<int>(pieces.size()); ++i) {
        const std::string& type = pieces[static_cast<size_t>(i)].type;
        const Peep* const patient = at_piece(p.target, i, true);
        if (type == "waiting_couch" && p.patient && !patient && couch < 0) couch = i;
        if (type != "health_charts") continue;
        const Peep* const doctor = at_piece(p.target, i, false);
        if (p.patient ? doctor && !patient : !doctor) return i;
    }
    return couch;
}

bool World::ill(const Peep& p) const {
    return p.disease || p.needs[kBody] < data_.mood("CUTOFF_ILLNESS", p.race)[0];
}

// The same terms as in choose(): the ill without a sick bay to go to would come straight back and start over.
bool World::called_away(const Peep& p) const {
    if ((round_ + p.number) % kRoundsPerSecond) return false;
    if (wish(p) >= 0) return true;
    return ill(p) && bay_for(p, true) >= 0;
}

// For a patient the bay with the fewest others to a doctor, for a doctor one with charts to spare; then the nearest.
// The original gives a bay without a doctor half the score (ROOM_SCORE_NO_WORKER) and turns away who comes all the
// same, so here nobody sets off for one.
int World::bay_for(const Peep& p, bool patient) const {
    if (std::none_of(rooms_.begin(), rooms_.end(), [](const Room& r) { return r.at.type == "sick_bay"; })) return -1;
    const Ways from = ways(p.deck, p.x, p.y);
    int best = -1, fewest = 0, nearest = 0;
    for (int i = 0; i < static_cast<int>(rooms_.size()); ++i) {
        const Room& r = rooms_[static_cast<size_t>(i)];
        if (r.at.type != "sick_bay" || !r.working() || (patient && !has_doctor(i, p))) continue;
        const int steps = way_to(from, p.deck, r);
        if (steps < 0) continue;
        int patients = 0, doctors = 0;
        for (const Peep& o : peeps_) {
            if (o.number == p.number || o.target != i || (o.job != Peep::Job::kGo && o.job != Peep::Job::kUse))
                continue;
            ++(o.patient ? patients : doctors);
        }
        const auto charts = std::count_if(r.at.fittings.begin(), r.at.fittings.end(),
                                          [](const Fitting& f) { return f.type == "health_charts"; });
        if (!patient && doctors >= charts) continue;
        const int crowd = patient ? patients * 100 / doctors : doctors;
        if (best < 0 || crowd < fewest || (crowd == fewest && steps < nearest))
            best = i, fewest = crowd, nearest = steps;
    }
    return best;
}

// At the other pieces the Grey works 6 - skill times: "heal" at the bed, 15 frames, "ponder" at the other two, 18. The
// x-ray machine takes its two pictures as well.
int World::piece_rounds(const std::string& type, int skill) {
    const int frames = (type == "medi_bed" ? 15 : 18) * (6 - skill);
    return (frames * kRoundsPerSecond + 29) / 30 + (type == "x_ray_machine" ? 8 : 0);
}

// assumption: the next one in the list, so that every kind gets its turn.
int World::free_piece(int room, int after) const {
    const std::vector<Fitting>& pieces = rooms_[static_cast<size_t>(room)].at.fittings;
    const int count = static_cast<int>(pieces.size());
    for (int k = 1; k <= count; ++k) {
        const int i = (after + k) % count;
        const std::string& type = pieces[static_cast<size_t>(i)].type;
        if ((type == "dispenser" || type == "medi_bed" || type == "x_ray_machine") && !at_piece(room, i, true) &&
            !at_piece(room, i, false))
            return i;
    }
    return -1;
}

void World::go_to(Peep& p, int place) {
    p.came = p.place, p.place = place, p.stride = 0, p.busy = 0;
}

// After a treatment (the exe, 0x4796E0): whose body is not well enough yet goes on with its doctor to a piece of
// furniture for the hard cases, and to another one after that. Without a free one it has to come again.
void World::go_on(Peep& p) {
    const Peep* const doctor = at_piece(p.target, p.place, false);
    const int next = p.needs[kBody] < data_.mood("CUTOFF_ILLNESS", p.race)[0] ? free_piece(p.target, p.place) : -1;
    if (!doctor || next < 0) return discharge(p);
    go_to(*peep(doctor->number), next);
    go_to(p, next);
}

// A round in the sick bay (the exe, 0x4796E0 and 0x41A190). What the doctor does with the patient at the charts is up
// to the droid, see tend().
void World::attend(Peep& p) {
    Room& room = rooms_[static_cast<size_t>(p.target)];
    std::vector<Fitting>& pieces = room.at.fittings;
    if (!room.working() || p.place >= static_cast<int>(pieces.size())) {
        p.job = Peep::Job::kIdle, p.place = -1, p.busy = 0;
        return;
    }
    if (!arrived(p)) {
        ++p.stride;
        return;
    }
    if (p.place < 0) {  // out of the door
        p.job = Peep::Job::kIdle, p.busy = 0;
        return;
    }
    const std::string& type = pieces[static_cast<size_t>(p.place)].type;
    if (!p.patient) {
        if (at_piece(p.target, p.place, true)) return;
        if (!p.resident || called_away(p))
            go_to(p, -1);
        else if (type != "health_charts")
            go_to(p, bay_place(p));
        return;
    }
    if (type == "waiting_couch") {
        if (!has_doctor(p.target, p)) return go_to(p, -1);  // nobody waits for a doctor to come (the exe, 0x4796E0)
        // The worst goes first.
        const bool worse = std::any_of(peeps_.begin(), peeps_.end(), [&](const Peep& o) {
            return o.number != p.number && o.job == Peep::Job::kUse && o.target == p.target && o.patient &&
                   o.place >= 0 && o.place < static_cast<int>(pieces.size()) &&
                   pieces[static_cast<size_t>(o.place)].type == "waiting_couch" && o.needs[kBody] < p.needs[kBody];
        });
        const int charts = worse ? -1 : bay_place(p);
        if (charts >= 0 && pieces[static_cast<size_t>(charts)].type == "health_charts") go_to(p, charts);
        return;
    }
    const Peep* const doctor = at_piece(p.target, p.place, false);
    if (type == "health_charts") {
        // Its doctor is gone. Once it has been treated, the droid still lets it go.
        if (!doctor && room.medidroids.at(static_cast<size_t>(p.place)).patient != p.number) go_to(p, -1);
        return;
    }
    if (!doctor) return go_to(p, -1);
    if (!arrived(*doctor) || ++p.busy < piece_rounds(type, doctor->talent[0])) return;
    change(p, data_.mood("MOOD_INC_CURING", p.race));
    go_on(p);
}

void World::tally(std::array<int, 32>& counts, const Peep& p) {
    for (size_t bit = 0; bit < counts.size(); ++bit) counts[bit] += p.transport >> bit & 1;
}

bool World::run(Peep& p) {
    if (round_ % kRoundsPerSecond == 0) feel(p);
    if (p.needs[kBody] < data_.mood("CUTOFF_DIE", p.race)[0]) {
        tally(deaths_, p);
        if (p.disease == kExplodyHead)
            burst(p);
        else
            lay_out(p);
        return false;
    }

    fade(p);
    if (p.job != Peep::Job::kIdle) p.idle = 0;

    if (p.job == Peep::Job::kUse && (stopped_by_door(p) || goes_out(p))) return true;
    if (p.job == Peep::Job::kUse && rooms_[static_cast<size_t>(p.target)].at.type == "temple") {
        worship(p);
        return true;
    }
    if (p.job == Peep::Job::kBuildTemple) {
        if (p.walked < kRoundsPerCell)
            ++p.walked;
        else
            raise_temple(p);
        return true;
    }
    if (p.job == Peep::Job::kUse && rooms_[static_cast<size_t>(p.target)].at.type == "sick_bay") {
        attend(p);
        return true;
    }
    if (p.job == Peep::Job::kUse && rooms_[static_cast<size_t>(p.target)].at.type == "recycler") {
        recycle(p);
        return true;
    }
    if (p.job == Peep::Job::kUse && rooms_[static_cast<size_t>(p.target)].at.type == "workshop") {
        manufacture(p);
        return true;
    }
    if (p.job == Peep::Job::kUse && rooms_[static_cast<size_t>(p.target)].at.type == "laboratory") {
        research(p);
        return true;
    }
    if (p.job == Peep::Job::kUse && rooms_[static_cast<size_t>(p.target)].at.type == "brig") {
        serve(p);
        return true;
    }
    if (p.job == Peep::Job::kUse && hotel_stars(rooms_[static_cast<size_t>(p.target)].at.type)) {
        lodge(p);
        return true;
    }
    if (p.job == Peep::Job::kUse &&
        (rooms_[static_cast<size_t>(p.target)].at.type == "satcom" ||
         rooms_[static_cast<size_t>(p.target)].at.type == "securitycontrol" ||
         (rooms_[static_cast<size_t>(p.target)].at.type == "love_nest" && p.resident && siren(p)))) {
        ++p.busy;
        // It stays until something else needs it.
        if (!rooms_[static_cast<size_t>(p.target)].working() || !p.resident || called_away(p)) {
            if (room_scalable(rooms_[static_cast<size_t>(p.target)].at.type))
                go_out(p);
            else
                p.job = Peep::Job::kIdle;
        }
        return true;
    }
    if (p.job == Peep::Job::kUse && bar_room(rooms_[static_cast<size_t>(p.target)].at.type)) {
        drink(p);
        return true;
    }
    if (p.job == Peep::Job::kUse && rooms_[static_cast<size_t>(p.target)].at.type == "disco") {
        dance(p);
        return true;
    }
    if (p.job == Peep::Job::kUse && rooms_[static_cast<size_t>(p.target)].at.type == "viewing_gallery") {
        gaze(p);
        return true;
    }
    if (p.job == Peep::Job::kUse && rooms_[static_cast<size_t>(p.target)].at.type == "holosuite") {
        watch_show(p);
        return true;
    }
    if (p.job == Peep::Job::kUse && rooms_[static_cast<size_t>(p.target)].at.type == "orophux") {
        ride_orophux(p);
        return true;
    }
    if (p.job == Peep::Job::kUse && rooms_[static_cast<size_t>(p.target)].at.type == "casino") {
        gamble(p);
        return true;
    }
    if (p.job == Peep::Job::kUse && rooms_[static_cast<size_t>(p.target)].at.type == "fountain") {
        enjoy_fountain(p);
        return true;
    }
    if (p.job == Peep::Job::kUse) {
        const Room& room = rooms_[static_cast<size_t>(p.target)];
        const Service& used = *service(room.at.type);
        ++p.busy;
        const bool vending = used.need == kNourishment;
        if (vending || shop(room.at.type)) {
            if (p.busy < (vending ? kVendorRounds : kShopRounds)) return true;
            // The dine-o-mat's guest pays for what it got; with nothing in stock it goes away hungry.
            if (vending && !eat(p, rooms_[static_cast<size_t>(p.target)])) {
                p.job = Peep::Job::kIdle;
                return true;
            }
            if (vending && !p.resident) pay(p, room, visit_price(room));
            if (!vending) change(p, data_.mood(used.mood, p.race));
            // What a shop sells it keeps in hand for some seconds (the exe, 0x47751E).
            if (vending || !p.wrapper) p.drops_after = vending ? 0 : round_ + (p.number % 3 + 6) * kRoundsPerSecond;
            p.wrapper = true;
            if (!vending) {
                // The exe, 0x476F60: a criminal may walk out without paying, one chance in 255 for each level of its
                // crime.
                if (p.crime > 0 && static_cast<int>(dice_.next() % 255) < p.crime)
                    alarm_police(p);
                else if (!p.resident)
                    pay(p, room, visit_price(room));
            }
        } else if (p.needs[used.need] < kNeedMost && offers(p.target)) {
            return true;
        }
        if (room_scalable(room.at.type))
            go_out(p);
        else
            p.job = Peep::Job::kIdle;
        return true;
    }

    if (p.walked < kRoundsPerCell) {
        ++p.walked;
        if (p.walked < kRoundsPerCell) return true;
    }
    if (appearing(p)) return true;
    if (p.halted >= round_) {  // under arrest
        if (p.partner) p.partner = 0;
        return true;
    }
    if (p.needs[kToilet] <= data_.mood("CUTOFF_MUSTGO", p.race)[0]) {
        change(p, data_.mood("MOOD_GONE_FOR_A_PISS", p.race));
        drop_litter(p.deck, p.x, p.y);
    }
    if (p.detour < 0 && round_ % kLookRounds == 0) {
        if (p.wrapper) p.detour = bin_in_sight(p);
        // Only a civilian with nothing urgent, and not out of a queue.
        const bool strolls = p.job == Peep::Job::kIdle || p.job == Peep::Job::kGo || p.job == Peep::Job::kLeave;
        if (p.detour < 0 && strolls && p.since < 0) {
            p.detour = admired_in_sight(p);
            if (p.detour >= 0) p.stride = 0;
        }
    }
    // The exe, 0x428410: what is left of the meal goes onto the first cell with nothing on it, but not in the first
    // hundred seconds of a mission.
    if (p.wrapper && p.detour < 0 && round_ >= p.drops_after && round_ > 100 * kRoundsPerSecond &&
        !rubbish(p.deck, grid_cell(p.x, p.y)) && free_cell(p.deck, p.x, p.y) &&
        static_cast<int>(litter_.size()) < tuned("LITTER_PER_SEGMENT_DECK", 50) * segment_decks()) {
        p.wrapper = false;
        drop_litter(p.deck, p.x, p.y);
    }
    if (p.job == Peep::Job::kPanic || (p.job == Peep::Job::kSmash && smash(p))) {
        p.detour = -1;
        if (p.job == Peep::Job::kPanic) panic(p);
        return true;
    }
    if (p.job == Peep::Job::kSmash) p.job = Peep::Job::kIdle;
    // The exe, 0x4AAA70: whoever comes into another segment as an enemy is a target at once.
    if (p.side && !p.marked[0] && p.noticed != segment_of(p.x)) p.marked[0] = 1, p.noticed = segment_of(p.x);
    flee(p);
    if (p.job == Peep::Job::kFlee) {
        p.detour = -1;
        const Deck to = static_cast<Deck>(p.place);
        if (p.deck != to) {
            if (locked(to) || ride(p, to) < 0) p.job = Peep::Job::kIdle;
        } else if (approach(p, {p.target}) != 0) {
            p.job = Peep::Job::kIdle;
        }
        return true;
    }
    if (p.job == Peep::Job::kMuster) {
        p.detour = -1;
        if (!march(p)) p.job = Peep::Job::kIdle;
        return true;
    }
    // To a broken bulkhead, where the war takes it through (MissionRun::wage).
    if (p.job == Peep::Job::kThrough) {
        p.detour = -1;
        if (approach(p, {p.target}) < 0) p.job = Peep::Job::kIdle;
        return true;
    }
    // An intruder has no errands here: it stands until it is shot at or given a target.
    if (p.side && p.job == Peep::Job::kIdle) return true;
    if (p.partner && chats(p)) return true;
    if (p.detour >= 0) {
        if (rooms_[static_cast<size_t>(p.detour)].at.type == "litter_bin")
            bin(p);
        else
            admire(p);
        return true;
    }
    if (p.job == Peep::Job::kIdle) choose(p);
    if ((p.job == Peep::Job::kAttack && !attack(p)) || (p.job == Peep::Job::kPlant && !plant(p)))
        p.job = Peep::Job::kIdle;
    if (p.job == Peep::Job::kIdle) {
        if (p.crime >= 0 && !p.spy && chats(p)) return true;
        // The work of a resident is in the engineering deck; only the Sirens have theirs elsewhere.
        // assumption: not while it is dangerous down there, or it would ride up and down all the time.
        if (p.resident && !siren(p) && p.race != "zedem_monk" && p.deck != Deck::kSub &&
            !scared(Deck::kSub, segment_of(p.x))) {
            ride(p, Deck::kSub);
            return true;
        }
        // ponytail: nothing to do: it strolls to a spot of its own, another one every minute.
        const int wide = span(p.deck).count * kSegmentCellsAlong, cells = wide * kSegmentCellsAcross;
        if (!cells) return true;
        const int spot = (p.number * 131 + round_ / (60 * kRoundsPerSecond) * 37) % cells;
        const int x = span(p.deck).first_cell() + spot % wide, y = spot / wide;
        if (!blocked(p.deck, x, y)) approach(p, {grid_cell(x, y)});
        return true;
    }

    if (p.job == Peep::Job::kGarden) {
        garden(p);
        return true;
    }

    if (p.job == Peep::Job::kRomp) {
        romp(p);
        return true;
    }

    if (p.job == Peep::Job::kLeave) {
        const std::vector<int> out = ports(p.deck);
        if (out.empty() && p.deck != Deck::kSub) {
            ride(p, Deck::kSub);
            return true;
        }
        const int there = out.empty() ? -1 : approach(p, out);
        if (there > 0) {
            count_use(p.deck, grid_cell(p.x, p.y));
            tally(departed_, p);
            if (p.crime < 0) tally(escapes_, p);
            return false;
        }
        if (there < 0 && round_ % kRoundsPerSecond == 0) change(p, data_.mood("MOOD_UNABLE_TO_LEAVE", p.race));
        return true;
    }
    if (p.job != Peep::Job::kGo) return true;

    Room& room = rooms_[static_cast<size_t>(p.target)];
    const bool sick_bay = room.at.type == "sick_bay";
    if (room.at.deck != p.deck) {
        if (locked(room.at.deck) || ride(p, room.at.deck) < 0) p.job = Peep::Job::kIdle;
        return true;
    }
    if (room.at.type == "temple") {
        const bool visits = p.race != kPenitent && !temple_works(p);
        const int there = room.working() && (!visits || offers(p.target)) ? approach(p, entrances(room)) : -1;
        if (there > 0) enter_temple(p);
        if (there < 0) p.job = Peep::Job::kIdle;
        return true;
    }
    if (room.at.type == "love_nest" && p.resident && siren(p)) {
        const int there = room.working() ? approach(p, entrances(room)) : -1;
        if (there > 0) {
            p.job = Peep::Job::kUse, p.busy = 0, ++room.uses;
            for (size_t i = 0; i < room.at.fittings.size(); ++i)
                if (room.at.fittings[i].type == "love_chair") p.place = static_cast<int>(i);
        }
        if (there < 0) p.job = Peep::Job::kIdle;
        return true;
    }
    if (room.at.type == "brig") {
        const int there = approach(p, entrances(room));
        if (there > 0) p.job = Peep::Job::kUse, p.busy = 0, ++room.uses;
        if (there < 0) p.job = Peep::Job::kIdle, p.place = -1;
        return true;
    }
    if (room.at.type == "satcom" || room.at.type == "securitycontrol") {
        const int there = p.resident && room.working() ? approach(p, entrances(room)) : -1;
        if (there > 0) p.job = Peep::Job::kUse, p.busy = 0, face(p, room), ++room.uses;
        if (there < 0) p.job = Peep::Job::kIdle;
        return true;
    }
    if (room.at.type == "laboratory") {
        const int there = p.resident && room.working() ? approach(p, entrances(room)) : -1;
        if (there > 0) p.job = Peep::Job::kUse, p.busy = 0, ++room.uses;
        if (there < 0) p.job = Peep::Job::kIdle, p.place = -1;
        return true;
    }
    if (workplace(room.at.type)) {
        const int there = (p.resident || p.thieving) && has_work(room) ? approach(p, work_cells(room, p.place)) : -1;
        if (there > 0) p.job = Peep::Job::kUse, p.busy = 0;
        if (there < 0) p.job = Peep::Job::kIdle, p.place = -1;
        return true;
    }
    // Who uses the room, and who waits for it and came before.
    int users = 0, ahead = 0;
    std::vector<bool> taken(room.at.fittings.size());
    const bool love = room.at.type == "love_nest";
    for (const Peep& other : peeps_) {
        if (other.number == p.number || other.target != p.target) continue;
        if (love && other.resident && siren(other)) continue;  // the chair is hers
        if (other.job == Peep::Job::kUse) {
            ++users;
            if (other.place >= 0 && other.place < static_cast<int>(taken.size())) taken[other.place] = true;
        } else if (other.job == Peep::Job::kGo && other.since >= 0 &&
                   (p.since < 0 || other.since < p.since || (other.since == p.since && other.number < p.number))) {
            ++ahead;
        }
    }
    // Its place in the line. Whoever uses the dine-o-mat stands at the head of it.
    const bool orophux = room.at.type == "orophux", casino = room.at.type == "casino",
               fountain = room.at.type == "fountain";
    // Open to the floor, and several stand in it.
    const bool gallery = room.at.type == "viewing_gallery" || orophux || casino || fountain;
    const bool bar = bar_room(room.at.type), disco = room.at.type == "disco";
    const size_t spot = static_cast<size_t>(ahead + (users && !enters(room) && !gallery && !bar && !disco ? 1 : 0));
    std::vector<int> goals = sick_bay ? entrances(room) : queue(room, spot + 1);
    if (!sick_bay && !goals.empty()) goals = {goals[std::min(spot, goals.size() - 1)]};
    const int there = (sick_bay ? room.working() : offers(p.target)) ? approach(p, goals) : -1;
    if (there <= 0) {
        if (there < 0) p.job = Peep::Job::kIdle;
        return true;
    }
    if (sick_bay) {
        if (p.since < 0) p.since = round_;
        p.place = bay_place(p);
        if (p.place >= 0)
            p.job = Peep::Job::kUse, p.busy = 0, p.came = -1, p.stride = 0;
        else if (!p.patient || !has_doctor(p.target, p) || round_ - p.since >= kPatience) {
            if (p.patient) change(p, data_.mood("MOOD_FULL_ROOM", p.race));  // the exe, 0x426D40
            p.job = Peep::Job::kIdle;
        }
        return true;
    }
    if (p.since < 0) p.since = round_;
    if (!room_scalable(room.at.type)) face(p, room);
    if (spot > 0 || users >= places_of(room)) return true;
    // A customer of a shop or the dine-o-mat pays when it has what it came for, that of a gallery, a bar, a disco, a
    // HoloSuite or an Orophux when it goes, a gambler for each game, at a fountain nobody.
    const bool later = gallery || bar || disco || room.at.type == "holosuite";
    if (!p.resident && !shop(room.at.type) && room.at.type != "vendor" && !later) pay(p, room, visit_price(room));
    if (shop(room.at.type)) {
        if (!room.units) {  // the shelves are filled again (the exe, 0x476080)
            const bool music = room.at.type == "shop_music";
            const int cost = tuned(music ? "SHOP_STOCK_RECHARGE_COST_MUSIC" : "SHOP_STOCK_RECHARGE_COST_GENERAL", 0);
            energy.take(cost);
            tag_price(-cost, room);
            room.units = tuned(music ? "SHOP_MAX_STOCK_LEVEL_MUSIC" : "SHOP_MAX_STOCK_LEVEL_GENERAL", 20);
        }
        --room.units;
    }
    p.job = Peep::Job::kUse;
    p.busy = 0;
    p.place = -1;
    for (size_t i = 0; i < room.at.fittings.size() && p.place < 0; ++i)
        if (room.at.fittings[i].type == (love ? "love_bench" : "bunk") && !taken[i]) p.place = static_cast<int>(i);
    for (size_t i = 0; love && i < room.at.fittings.size() && p.place < 0; ++i)
        if (room.at.fittings[i].type == "love_chair") p.place = static_cast<int>(i);
    if (orophux)
        enter_orophux(p);
    else if (casino)
        enter_casino(p);
    else if (fountain)
        enter_fountain(p);
    else if (gallery)
        take_place(p);
    if (bar) enter_bar(p);
    if (disco) enter_disco(p);
    ++room.uses;
    use(static_cast<size_t>(p.target));
    return true;
}

// The exe, 0x4600C0: the guest opens the door, walks in, the door shuts behind it and it is in one of the compartments.
// To leave it waits for the door again. busy: 1 to the way in and one more, below 0 on the way out. place: -1 not in
// yet, the compartment, -2 leaving.
void World::lodge(Peep& p) {
    Room& room = rooms_[static_cast<size_t>(p.target)];
    const int way = std::max(1, walk_in(p));
    const auto ask = [&] {
        if (room.door_wait || (room.door_held && room.door_held != p.number)) return false;
        room.door_held = p.number, room.closing = false;
        return true;
    };
    if (p.busy < 0) {
        if (++p.busy == 0) p.job = Peep::Job::kIdle, p.place = -1;
        return;
    }
    if (p.place >= 0) {
        if (p.needs[kSleep] < kNeedMost && offers(p.target)) return;
        if (ask()) p.place = -2, p.busy = way + 1;
        return;
    }
    if (p.place == -2) {
        if (ask() && room.door == kDoorSteps) p.busy = -way;
        return;
    }
    if (p.busy == 0) {
        if (!offers(p.target)) {
            p.job = Peep::Job::kIdle;
            return;  // and it does not touch the door
        }
        if (!ask() || room.door < kDoorSteps) return;
    }
    if (p.busy <= way) {
        ++p.busy;
        return;
    }
    if (room.door_held == p.number) {
        room.closing = true;
        return;
    }
    // Any free one of them.
    const int count = compartments(room.at.type);
    const int first = static_cast<int>(dice_.next() % static_cast<uint32_t>(count));
    for (int i = 0; i < count && p.place < 0; ++i) {
        const int number = (first + i) % count;
        if (std::none_of(peeps_.begin(), peeps_.end(), [&](const Peep& o) {
                return o.job == Peep::Job::kUse && o.target == p.target && o.place == number;
            }))
            p.place = number;
    }
}

void World::swing(size_t index) {
    Room& room = rooms_[index];
    room.door_moved = 0;
    if (room.door_wait) {
        --room.door_wait;
        return;
    }
    if (!room.door_held) return;
    // Whoever has it may have been beamed away, arrested or frightened off.
    if (std::none_of(peeps_.begin(), peeps_.end(), [&](const Peep& p) {
            return p.number == room.door_held && p.job == Peep::Job::kUse && p.target == static_cast<int>(index);
        }))
        room.closing = true;
    if (!room.closing) {
        if (room.door < kDoorSteps) ++room.door, room.door_moved = 1;
    } else if (room.door > 0) {
        --room.door, room.door_moved = -1;
    } else {
        room.door_held = 0, room.closing = false, room.door_wait = kDoorPause;
    }
}

}  // namespace startopia
