#include "world/roster.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <tuple>

#include "core/bytes.h"
#include "formats/dds.h"
#include "formats/tga.h"

namespace startopia {
namespace {

// Places in the window are the original's (the exe, 0x541A90 and 0x543F90).
constexpr int kWide = 356, kHigh = 376;
constexpr int kFontCell = 12;
constexpr uint32_t kText = 0xF0F0F0, kHeading = 0x31C79F;
constexpr int kRowTop = 0x82, kRowHigh = 0x15;
constexpr int kTabX[] = {0x11, 0x50, 0x8F, 0xCE};
constexpr int kFilterX[] = {0x0F, 0x34, 0x58, 0x7D, 0xA1, 0xC7, 0xEC, 0x111, 0x136};
// Two clicks on an icon within half a second leave only its race.
constexpr int kDoubleClick = 3;

struct Heading {
    const char *text, *rank;
    int x, w, cell;  // of the heading, and where the column begins in the rows
};
constexpr Heading kHeadings[] = {
    {"HeadingName", nullptr, 0x13, 0x2E, 0x13},       {"HeadingSkill", nullptr, 0x46, 0x2E, 0x7B},
    {"HeadingDedication", nullptr, 0x79, 0x4B, 0xA2}, {"HeadingLoyalty", nullptr, 0xC9, 0x2E, 0xC9},
    {"HeadingCost", "HeadingRank", 0xFC, 0x29, 0xF0}, {"HeadingMood", nullptr, 0x12A, 0x29, 0x120},
};
constexpr int kNameWide = 0x61;

struct Icon {
    const char *race, *other, *file;
};
constexpr Icon kIcons[] = {
    {"salt_hog", "", "2"},  {"grey", "", "3"},       {"gor", "", "4"},      {"targ", "", "5"},
    {"karmarama", "", "6"}, {"zedem_monk", "", "7"}, {"turakken", "", "8"}, {"siren", "male_siren", "9"},
    {"gem_slug", "", "10"},
};
static_assert(std::size(kIcons) == Roster::kFilters && std::size(kFilterX) == Roster::kFilters, "an icon each");

// The droids have the first four places. ponytail: the second and third model are not in the game yet.
constexpr const char* kDroids[] = {"feet", "wheels", "fly", "security"};
unsigned bit_of(const Scuzzer& s) {
    return 1u << (s.police ? 3 : 0);
}

unsigned bit_of(const std::string& race) {
    for (size_t i = 0; i < std::size(kIcons); ++i)
        if (race == kIcons[i].race || race == kIcons[i].other) return 1u << i;
    return 1u << std::size(kIcons);  // never filtered
}

const Scuzzer* find_droid(const World& world, int number) {
    const auto found = std::find_if(world.scuzzers().begin(), world.scuzzers().end(),
                                    [&](const Scuzzer& s) { return s.number == number; });
    return found == world.scuzzers().end() ? nullptr : &*found;
}

const Peep* find(const World& world, int number) {
    const auto found =
        std::find_if(world.peeps().begin(), world.peeps().end(), [&](const Peep& p) { return p.number == number; });
    return found == world.peeps().end() ? nullptr : &*found;
}

// A bar from green, all is well, to red (the exe, 0x604D60, with its BAR_SHIFT_BIAS and BAR_COLOUR_BIAS).
uint32_t bar_colour(float share) {
    const int shift = std::max(0, std::min(16, static_cast<int>((16 + 5) * (1 - 0.8f * share))));
    return 0xFF000000u | (0xFFFFu << shift & 0xFFFF00u);
}

// The other administrators that are still in the game: those the war knows of.
std::vector<int> opponents(const World& world) {
    std::vector<int> out;
    for (int other = 0; other < kStationSides; ++other) {
        if (other == world.player() || world.war().is_out(other)) continue;
        for (int segment = 0; segment < 16; ++segment)
            if (world.holder(Deck::kSub, segment) == other + 1 || world.holder(Deck::kMid, segment) == other + 1 ||
                world.holder(Deck::kBio, segment) == other + 1) {
                out.push_back(other);
                break;
            }
    }
    return out;
}

void fill(Image& image, const Rect& r, uint32_t colour) {
    for (int y = r.y; y < r.y + r.h; ++y)
        for (int x = r.x; x < r.x + r.w; ++x) image.at(x, y) = colour;
}

// The ten minutes as a line, on a logarithmic scale up to 100000 (the exe, 0x604F30 and 0x605170).
void plot(Image& image, const Rect& r, const std::array<int, Balance::kMinutes>& values, uint32_t colour) {
    const auto height = [&](size_t i) {
        const double share = std::log(std::max(0, values[i]) + 1.0) / std::log(100000.0);
        return static_cast<int>(std::lround(std::min(1.0, share) * (r.h - 1)));
    };
    const int step = r.w / (Balance::kMinutes - 1);
    for (size_t i = 0; i + 1 < values.size(); ++i) {
        const int from = height(i), rise = height(i + 1) - from, points = std::max(step, std::abs(rise));
        for (int n = 0; n <= points; ++n)
            image.at(r.x + static_cast<int>(i) * step + step * n / points, r.y + r.h - 1 - from - rise * n / points) =
                colour;
    }
}

}  // namespace

Roster::Roster(const std::string& game_dir, const std::string& language, const Applications& applications)
    : dir_(game_dir + "/data/"), texts_(game_dir, language), applications_(applications) {
    font_ = Font(decode_tga(read_file(dir_ + "JohnTestFont1.tga")), kFontCell);
}

const Image& Roster::art(const std::string& file) {
    const auto found = art_.find(file);
    if (found != art_.end()) return found->second;
    return art_[file] = decode_dds(read_file(dir_ + "Interface/" + file + ".tga.ddt"));
}

// Assumption: the original's place is not known. It stands in the middle, but left of the alien panel, right of the
// V button and below the energy display as far as the picture has room for that.
Rect Roster::window() const {
    const int right = alien_window(ui_.ui_width).x - 4;
    return {std::max(34, std::min((ui_.ui_width - kWide) / 2, right - kWide)),
            std::max(0, std::min(ui_.ui_height - kHigh, std::max(112, (ui_.ui_height - kHigh) / 2))), kWide, kHigh};
}

Rect Roster::tab(Tab which) const {
    const Rect w = window();
    return {w.x + kTabX[static_cast<size_t>(which)], w.y + 0x1D, 0x3B, 0x36};
}

Rect Roster::heading(Column which) const {
    const Rect w = window();
    const Heading& h = kHeadings[static_cast<size_t>(which)];
    return {w.x + h.x, w.y + 0x5D, h.w, 0xD};
}

Rect Roster::row(int index) const {
    const Rect w = window();
    return {w.x + 0x13, w.y + kRowTop + kRowHigh * index - 3, 0x120 + 0x20 - 0x13, kRowHigh - 2};
}

Rect Roster::cost(int index) const {
    Rect r = row(index);
    r.x = window().x + 0xF0, r.w = 0x20;
    return r;
}

Rect Roster::filter(int index) const {
    const Rect w = window();
    return {w.x + kFilterX[index], w.y + 0x149, 32, 32};
}

Rect Roster::portrait() const {
    const Rect w = window();
    return {w.x + 0x111, w.y + 0x11, 0x40, 0x40};
}

Rect Roster::slider() const {
    const Rect w = window();
    return {w.x + 0x144, w.y + 0x8D, 0xC, 0x9F};
}

Rect Roster::popularity() const {
    const Rect w = window();
    return {w.x + 0x11, w.y + 0x5A, 0x86, 0x86};
}

Rect Roster::mood(int bar) const {
    const Rect w = window();
    if (bar == 7) return {w.x + 0x105, w.y + 0x65, 0x40, 0xD};
    return {w.x + 0xA7 + 0x18 * bar, w.y + 0xB4 - 0x33, 0xD, 0x33};
}

Rect Roster::foe(int row) const {
    const Rect w = window();
    return {w.x + 315, w.y + 223 + 33 * row, 15, 14};
}

Rect Roster::graph() const {
    const Rect w = window();
    return {w.x + 0x17, w.y + 0x131 - 0x36, 0xB0, 0x36};
}

std::string Roster::name(const Scuzzer& s) {
    return texts_.interface_text(s.police ? "PoliceScutter" : "Scutter");
}

unsigned Roster::kinds(const World& world) const {
    unsigned out = 0;
    if (tab_ == Tab::kDroids)
        for (const Scuzzer& s : world.scuzzers()) out |= bit_of(s);
    if (tab_ == Tab::kResidents || tab_ == Tab::kVisitors)
        for (const Peep& p : world.peeps())
            if (!p.side && p.resident == (tab_ == Tab::kResidents)) out |= bit_of(p.race);
    return out;
}

std::string Roster::name(const Peep& p) {
    std::string& name = names_[p.number];
    if (name.empty())
        name = applications_.of(p.race, p.number).name + " (" + texts_.interface_text(race_text(p.race)) + ")";
    return name;
}

std::vector<int> Roster::listed(const World& world) {
    if (tab_ == Tab::kOverview) return {};
    if (tab_ == Tab::kDroids) {
        std::vector<const Scuzzer*> droids;
        for (const Scuzzer& s : world.scuzzers())
            if (filter_of_tab() & bit_of(s)) droids.push_back(&s);
        std::stable_sort(droids.begin(), droids.end(), [&](const Scuzzer* a, const Scuzzer* b) {
            if (falling_) std::swap(a, b);
            return name(*a) < name(*b);
        });
        std::vector<int> out;
        out.reserve(droids.size());
        for (const Scuzzer* s : droids) out.push_back(s->number);
        return out;
    }
    std::vector<const Peep*> peeps;
    for (const Peep& p : world.peeps())
        if (!p.side && p.resident == (tab_ == Tab::kResidents) && (filter_of_tab() & bit_of(p.race)))
            peeps.push_back(&p);
    const auto value = [&](const Peep& p) {
        switch (sorted_) {
            case Column::kSkill:
                return p.talent[0];
            case Column::kDedication:
                return p.talent[1];
            case Column::kLoyalty:
                return p.talent[2];
            case Column::kCost:
                return tab_ == Tab::kResidents ? p.rank : world.hire_price(p);
            case Column::kMood:
                return world.mood(p);
            default:
                return 0;
        }
    };
    std::stable_sort(peeps.begin(), peeps.end(), [&](const Peep* a, const Peep* b) {
        if (falling_) std::swap(a, b);
        return sorted_ == Column::kName ? name(*a) < name(*b) : value(*a) < value(*b);
    });
    std::vector<int> out;
    out.reserve(peeps.size());
    for (const Peep* p : peeps) out.push_back(p->number);
    return out;
}

int Roster::first(size_t rows) {
    top_ = std::max(0, std::min(static_cast<int>(rows) - kRows, top_));
    return top_;
}

int Roster::shown(const World& world, int row) {
    const std::vector<int> all = listed(world);
    const size_t at = static_cast<size_t>(first(all.size())) + static_cast<size_t>(row);
    return at < all.size() ? all[at] : -1;
}

void Roster::scroll(const World& world, int rows) {
    top_ += rows;
    first(listed(world).size());
}

bool Roster::press(World& world) {
    if (!over()) return false;
    const auto bleep = [&](const char* file) { sounds_.push_back(std::string("data/sfx/hi/sfx/panel/") + file); };
    if (portrait().contains(x_, y_)) {
        if (tab_ == Tab::kDroids) {
            if (const Scuzzer* s = find_droid(world, chosen_)) visit_ = *s;
        } else if (const Peep* p = world.peep(chosen_)) {
            visit_ = *p;
        }
        return true;
    }
    for (const Tab t : {Tab::kResidents, Tab::kVisitors, Tab::kDroids, Tab::kOverview})
        if (tab(t).contains(x_, y_)) {
            tab_ = t, top_ = 0;
            chosen_ = -1, filtered_ = -1;
            bleep("general/confirm.TFA");
            return true;
        }
    if (tab_ == Tab::kOverview) {
        const std::vector<int> others = opponents(world);
        for (size_t i = 0; i < others.size(); ++i)
            if (foe(static_cast<int>(i)).contains(x_, y_)) {
                foe_switch_ = others[i];
                bleep("general/confirm.TFA");
            }
        return true;
    }
    for (size_t i = 0; i < (tab_ == Tab::kDroids ? 1 : std::size(kHeadings)); ++i) {
        const Column column = static_cast<Column>(i);
        if (!heading(column).contains(x_, y_)) continue;
        // Names and moods begin with the first, numbers with the highest; a second click turns the order round.
        falling_ = column == sorted_ ? !falling_ : column != Column::kName && column != Column::kMood;
        sorted_ = column;
        return true;
    }
    for (int i = 0; i < kFilters; ++i) {
        if (!filter(i).contains(x_, y_) || !(kinds(world) & 1u << i)) continue;
        unsigned& shows = filter_of_tab();
        const bool twice = filtered_ == i && world.round() - clicked_ <= kDoubleClick;
        shows = twice ? 1u << i | ~0u << kFilters : shows ^ 1u << i;
        filtered_ = twice ? -1 : i, clicked_ = world.round();
        chosen_ = -1, top_ = 0;
        return true;
    }
    if (slider().contains(x_, y_)) {
        const int most = static_cast<int>(listed(world).size()) - kRows;
        if (most > 0) top_ = most * (y_ - slider().y) / (slider().h - 1);
        return true;
    }
    for (int i = 0; i < kRows; ++i) {
        const int who = row(i).contains(x_, y_) ? shown(world, i) : -1;
        if (who < 0) continue;
        chosen_ = who;
        // ponytail: a droid has no panel of its own yet.
        const Peep* p = tab_ == Tab::kDroids ? nullptr : world.peep(who);
        if (!p) return true;
        const bool waits = p->resident && p->rank < expected_rank(*p);
        if (waits && cost(i).contains(x_, y_)) {
            if (world.promote(chosen_)) bleep("peeppanel/promote1.TFA");
        } else {
            choice_ = chosen_;
        }
        return true;
    }
    return true;
}

std::string Roster::hint(const World& world) {
    if (!over()) return "";
    if (portrait().contains(x_, y_)) return "ManagementPortrait";
    if (tab(Tab::kResidents).contains(x_, y_)) return "ManagementResidents";
    if (tab(Tab::kVisitors).contains(x_, y_)) return "ManagementVisitors";
    if (tab(Tab::kDroids).contains(x_, y_)) return "ManagementDroids";
    if (tab(Tab::kOverview).contains(x_, y_)) return "ManagementOverview";
    if (tab_ == Tab::kOverview) {
        for (size_t i = 0; i < opponents(world).size(); ++i)
            if (foe(static_cast<int>(i)).contains(x_, y_)) return "ManagementDiplomacy";
        if (popularity().contains(x_, y_)) return "ManagementPopularity";
        if (graph().contains(x_, y_)) return "ManagementGraph";
        for (int i = 0; i < 8; ++i)
            if (mood(i).contains(x_, y_)) return i < 7 ? "ManagementMoods" : "ManagementOverallMood";
        return "";
    }
    if (slider().contains(x_, y_)) return "ManagementSlider";
    for (int i = 0; i < kFilters; ++i)
        if (filter(i).contains(x_, y_) && kinds(world) & 1u << i) return "ManagementPeepToggle";
    for (int i = 0; i < kRows; ++i) {
        const int who = row(i).contains(x_, y_) ? shown(world, i) : -1;
        if (who < 0) continue;
        const Peep* p = tab_ == Tab::kDroids ? nullptr : find(world, who);
        return p && cost(i).contains(x_, y_) && p->resident && p->rank < expected_rank(*p) ? "PeepPromote"
                                                                                           : "ManagementPeepSelected";
    }
    return "";
}

std::optional<int> Roster::take_chosen() {
    const std::optional<int> out = choice_;
    choice_.reset();
    return out;
}

std::optional<Walker> Roster::take_visit() {
    const std::optional<Walker> out = visit_;
    visit_.reset();
    return out;
}

std::vector<std::string> Roster::take_sounds() {
    std::vector<std::string> out;
    out.swap(sounds_);
    return out;
}

// The exe, 0x541A90 and 0x5F99C0.
void Roster::draw_overview(const World& world, Image& image) {
    const Rect w = window();
    const auto inside = [&](Rect r) { return Rect{r.x - w.x, r.y - w.y, r.w, r.h}; };
    // How the visitors share themselves among the administrators, in their colours, under the glass of the art.
    // ponytail: the player is the only one as long as there are no opponents, its colour is that on the map.
    constexpr int kMiddleX = 0x53, kMiddleY = 0x9C, kRadius = 0x43 - 2;
    for (int y = -kRadius; y <= kRadius; ++y)
        for (int x = -kRadius; x <= kRadius; ++x)
            if (x * x + y * y <= kRadius * kRadius) image.at(kMiddleX + x, kMiddleY + y) = 0xFF00A000u;
    const Rect glass = inside(popularity());
    draw_sprite(image, art("32manage-8"), {0x71, 3, glass.w, glass.h}, glass.x, glass.y);

    const std::array<float, 8> moods = world.moods();
    for (int i = 0; i < 8; ++i) {
        const float share = moods[static_cast<size_t>(i)];
        Rect r = inside(mood(i));
        int& length = i < 7 ? r.h : r.w;
        const int whole = length;
        length = std::max(1, std::min(whole, static_cast<int>(std::lround(static_cast<float>(whole) * share))));
        if (i < 7) r.y += whole - length;
        fill(image, r, bar_colour(share));
    }
    plot(image, inside(graph()), world.balance().spent, 0xFFFF0000u);
    plot(image, inside(graph()), world.balance().earned, 0xFF00FF00u);
    const auto title = [&](const char* key, int x, int wide, int y) {
        const std::string text = texts_.interface_text(key);
        font_.draw(image, text, x + (wide - font_.width(text)) / 2, y, kText);
    };
    // The other administrators: the colour they have on the station map, how hostile they are, and the switch.
    constexpr uint32_t kColours[] = {0xFF00A000u, 0xFFA00000u, 0xFF0000A0u, 0xFFA0A000u};
    int row = 0;
    for (const int other : opponents(world)) {
        const int hostility = world.war().at(world.player(), other);
        fill(image, {213, 214 + 33 * row, 30, 29}, kColours[other]);
        std::string text = texts_.interface_text(hostility ? "Foe" : "Friend");
        if (const size_t at = text.find("%d%%"); at != std::string::npos)
            text.replace(at, 4, std::to_string(hostility) + "%");
        font_.draw(image, text, 280 - font_.width(text) / 2, 223 + 33 * row, kText);
        fill(image, inside(foe(row)), hostility ? 0xFFC00000u : 0xFF00A000u);
        ++row;
    }
    title("HeadingPieChart", 0x85, 0x43, 0x5D);
    title("HeadingGraph", 0x14, 0x5B, 0xE8);
}

void Roster::draw(const World& world, std::vector<Layer>& out) {
    if (!open_) return;
    struct Line {
        std::string name, cost;
        std::array<int, 3> talent;
        int rank, mood;
        bool chosen;
    };
    const std::vector<int> all = listed(world);
    const int top = first(all.size());
    std::vector<Line> lines;
    const bool droids = tab_ == Tab::kDroids, overview = tab_ == Tab::kOverview;
    const unsigned races = kinds(world), filter = filter_of_tab();
    std::string face;
    if (const Scuzzer* s = droids ? find_droid(world, chosen_) : nullptr) face = s->police ? "fuzzer" : "scuzzer";
    if (const Peep* p = droids ? nullptr : find(world, chosen_)) face = race_picture(p->race);
    std::string key = std::to_string(static_cast<int>(tab_)) + face + " " + std::to_string(filter & races) + " " +
                      std::to_string(top) + "/" + std::to_string(all.size()) + " ";
    for (int i = 0; i < kRows; ++i) {
        const int who = shown(world, i);
        if (who < 0) break;
        if (droids) {
            const Scuzzer* s = find_droid(world, who);
            if (!s) break;
            lines.push_back({name(*s), "", {}, 0, 0, who == chosen_});
            key += lines.back().name + (lines.back().chosen ? "*" : " ");
            continue;
        }
        const Peep* p = find(world, who);
        if (!p) break;
        // What it is, and in every other round what it thinks it should be.
        const int rank = world.round() & 1 ? p->rank : expected_rank(*p);
        lines.push_back({name(*p), p->resident ? "" : std::to_string(world.hire_price(*p)), p->talent,
                         p->resident ? rank : 0, world.mood(*p), p->number == chosen_});
        const Line& l = lines.back();
        key += l.name + l.cost + (l.chosen ? "*" : " ");
        for (const int n : {l.talent[0], l.talent[1], l.talent[2], l.rank, l.mood}) key += std::to_string(n) + ",";
    }
    // Snow while nobody is chosen.
    if (face.empty()) face = "static0" + std::to_string(1 + (world.round() >> 1 & 1)), key += face;
    if (overview) key += " " + std::to_string(world.round());
    if (key != key_) {
        key_ = key;
        Image& image = image_ = Image(kWide, kHigh);
        for (int i = 0; i < 4; ++i) {
            const int x = i % 2 * 256, y = i / 2 * 256;
            draw_sprite(image, art("32manage-" + std::to_string((overview ? 5 : 1) + i)),
                        {0, 0, std::min(256, kWide - x), std::min(256, kHigh - y)}, x, y);
        }
        const auto middle = [&](const std::string& text, int x, int w, int y, uint32_t colour) {
            font_.draw(image, text, x + (w - font_.width(text)) / 2, y, colour);
        };
        const char* const tabs[] = {"TabResi", "TabVisi", "TabDroids", "TabOverview"};
        for (size_t i = 0; i < std::size(tabs); ++i) {
            if (i == static_cast<size_t>(tab_))
                draw_sprite(image, art("32manage-3"), {1, 0x7D, 0x39, 0x1B}, kTabX[i], 0x36);
            middle(texts_.interface_text(tabs[i]), kTabX[i], 0x39, 0x23, kText);
        }
        if (overview) draw_overview(world, image);
        for (size_t i = 0; i < (overview ? 0 : droids ? 1 : std::size(kHeadings)); ++i) {
            const Heading& h = kHeadings[i];
            middle(texts_.interface_text(h.rank && tab_ == Tab::kResidents ? h.rank : h.text), h.x, h.w, 0x5D,
                   i == static_cast<size_t>(sorted_) ? kText : kHeading);
        }
        const Image& portrait = art("portraits/32" + face + "_64");
        draw_sprite(image, portrait, {0, 0, 0x40, 0x40}, 0x111, 0x11);
        for (size_t i = 0; i < std::size(kIcons); ++i) {
            if (!(races & 1u << i)) continue;
            const bool lit = filter & 1u << i;
            const std::string icon = droids ? std::string(lit ? "scuz_" : "downscuz_") + kDroids[i]
                                            : std::string(lit ? "portrait" : "filter") + kIcons[i].file;
            draw_sprite(image, art("Pattern Buffer Icons/32" + icon), {0, 0, 32, 32}, kFilterX[i], 0x149);
        }
        for (size_t i = 0; i < lines.size(); ++i) {
            const Line& l = lines[i];
            const int y = kRowTop + kRowHigh * static_cast<int>(i);
            // The stars are gold in the chosen row, dots in the others.
            const auto stars = [&](int count, const Heading& h) {
                if (count > 0)
                    draw_sprite(image, art("32awards" + std::to_string(std::min(count, 5))),
                                {0, l.chosen ? 16 : 0, 32, 16}, h.cell, y - 2);
            };
            Image name(kNameWide, kFontCell);
            font_.draw(name, l.name, 0, 0, l.chosen ? kHeading : kText);
            draw_sprite(image, name, {0, 0, name.w, name.h}, kHeadings[0].cell, y);
            if (droids) continue;
            for (size_t n = 0; n < 3; ++n) stars(l.talent[n], kHeadings[n + 1]);
            stars(l.rank, kHeadings[4]);
            middle(l.cost, kHeadings[4].cell, 0x20, y, l.chosen ? kHeading : kText);
            draw_sprite(image, art("32minimood" + std::to_string(l.mood)), {0, 0, 16, 16}, kHeadings[5].cell + 2,
                        y - 2);
        }
        const int most = static_cast<int>(all.size()) - kRows;
        if (most > 0) draw_sprite(image, art("32manage-4"), {5, 121, 12, 14}, 0x144, 0x8D + (0x9F - 14) * top / most);
    }
    out.push_back({&image_, ui_.place(window())});
}

}  // namespace startopia
