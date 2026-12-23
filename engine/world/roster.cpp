#include "world/roster.h"

#include <algorithm>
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
constexpr uint32_t kText = 0xF0F0F0, kFaint = 0x70808A, kHeading = 0x31C79F;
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

unsigned bit_of(const std::string& race) {
    for (size_t i = 0; i < std::size(kIcons); ++i)
        if (race == kIcons[i].race || race == kIcons[i].other) return 1u << i;
    return 1u << std::size(kIcons);  // never filtered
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

std::string Roster::name(const Peep& p) {
    std::string& name = names_[p.number];
    if (name.empty())
        name = applications_.of(p.race, p.number).name + " (" + texts_.interface_text(race_text(p.race)) + ")";
    return name;
}

std::vector<int> Roster::listed(const World& world) {
    std::vector<const Peep*> peeps;
    for (const Peep& p : world.peeps())
        if (p.resident == (tab_ == Tab::kResidents) && (filter_ & bit_of(p.race))) peeps.push_back(&p);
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

const Peep* Roster::shown(const World& world, int row) {
    const std::vector<int> all = listed(world);
    const size_t at = static_cast<size_t>(first(all.size())) + static_cast<size_t>(row);
    if (at >= all.size()) return nullptr;
    const auto found =
        std::find_if(world.peeps().begin(), world.peeps().end(), [&](const Peep& p) { return p.number == all[at]; });
    return found == world.peeps().end() ? nullptr : &*found;
}

void Roster::scroll(const World& world, int rows) {
    top_ += rows;
    first(listed(world).size());
}

bool Roster::press(World& world) {
    if (!over()) return false;
    const auto bleep = [&](const char* file) { sounds_.push_back(std::string("data/sfx/hi/sfx/panel/") + file); };
    if (portrait().contains(x_, y_)) {
        if (world.peep(chosen_)) visit_ = chosen_;
        return true;
    }
    // ponytail: the lists of droids and the overview do not exist yet, their tabs are dim.
    for (const Tab t : {Tab::kResidents, Tab::kVisitors})
        if (tab(t).contains(x_, y_)) {
            tab_ = t, top_ = 0;
            bleep("general/confirm.TFA");
            return true;
        }
    for (size_t i = 0; i < std::size(kHeadings); ++i) {
        const Column column = static_cast<Column>(i);
        if (!heading(column).contains(x_, y_)) continue;
        // Names and moods begin with the first, numbers with the highest; a second click turns the order round.
        falling_ = column == sorted_ ? !falling_ : column != Column::kName && column != Column::kMood;
        sorted_ = column;
        return true;
    }
    for (int i = 0; i < kFilters; ++i) {
        if (!filter(i).contains(x_, y_)) continue;
        const bool twice = filtered_ == i && world.round() - clicked_ <= kDoubleClick;
        filter_ = twice ? 1u << i | ~0u << kFilters : filter_ ^ 1u << i;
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
        const Peep* p = row(i).contains(x_, y_) ? shown(world, i) : nullptr;
        if (!p) continue;
        const bool waits = p->resident && p->rank < expected_rank(*p);
        chosen_ = p->number;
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
    for (int i = 0; i < kRows; ++i) {
        const Peep* p = row(i).contains(x_, y_) ? shown(world, i) : nullptr;
        if (p)
            return cost(i).contains(x_, y_) && p->resident && p->rank < expected_rank(*p) ? "PeepPromote"
                                                                                          : "ManagementPeepSelected";
    }
    return "";
}

std::optional<int> Roster::take_chosen() {
    const std::optional<int> out = choice_;
    choice_.reset();
    return out;
}

std::optional<int> Roster::take_visit() {
    const std::optional<int> out = visit_;
    visit_.reset();
    return out;
}

std::vector<std::string> Roster::take_sounds() {
    std::vector<std::string> out;
    out.swap(sounds_);
    return out;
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
    unsigned races = 0;  // those of this tab
    std::string face;
    for (const Peep& p : world.peeps()) {
        if (p.resident == (tab_ == Tab::kResidents)) races |= bit_of(p.race);
        if (p.number == chosen_) face = race_picture(p.race);
    }
    std::string key = std::to_string(static_cast<int>(tab_)) + face + " " + std::to_string(filter_ & races) + " " +
                      std::to_string(top) + "/" + std::to_string(all.size()) + " ";
    for (int i = 0; i < kRows; ++i) {
        const Peep* p = shown(world, i);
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
    if (key != key_) {
        key_ = key;
        Image& image = image_ = Image(kWide, kHigh);
        draw_sprite(image, art("32manage-1"), {0, 0, 256, 256}, 0, 0);
        draw_sprite(image, art("32manage-2"), {0, 0, kWide - 256, 256}, 256, 0);
        draw_sprite(image, art("32manage-3"), {0, 0, 256, kHigh - 256}, 0, 256);
        draw_sprite(image, art("32manage-4"), {0, 0, kWide - 256, kHigh - 256}, 256, 256);
        const auto middle = [&](const std::string& text, int x, int w, int y, uint32_t colour) {
            font_.draw(image, text, x + (w - font_.width(text)) / 2, y, colour);
        };
        const char* const tabs[] = {"TabResi", "TabVisi", "TabDroids", "TabOverview"};
        for (size_t i = 0; i < std::size(tabs); ++i) {
            if (i == static_cast<size_t>(tab_))
                draw_sprite(image, art("32manage-3"), {1, 0x7D, 0x39, 0x1B}, kTabX[i], 0x36);
            middle(texts_.interface_text(tabs[i]), kTabX[i], 0x39, 0x23, i < 2 ? kText : kFaint);
        }
        for (size_t i = 0; i < std::size(kHeadings); ++i) {
            const Heading& h = kHeadings[i];
            middle(texts_.interface_text(h.rank && tab_ == Tab::kResidents ? h.rank : h.text), h.x, h.w, 0x5D,
                   i == static_cast<size_t>(sorted_) ? kText : kHeading);
        }
        const Image& portrait = art("portraits/32" + face + "_64");
        draw_sprite(image, portrait, {0, 0, 0x40, 0x40}, 0x111, 0x11);
        for (size_t i = 0; i < std::size(kIcons); ++i) {
            const bool lit = filter_ & races & 1u << i;
            draw_sprite(image,
                        art(std::string("Pattern Buffer Icons/32") + (lit ? "portrait" : "filter") + kIcons[i].file),
                        {0, 0, 32, 32}, kFilterX[i], 0x149);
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
