#include "world/tech_tree.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "core/bytes.h"
#include "formats/dds.h"
#include "formats/tga.h"

namespace startopia {
namespace {

// Places and parts are the original's (the exe, 0x526B40, 0x527050, 0x527500, 0x5284C0 and 0x525BF0).
constexpr int kWide = 512, kHigh = 359;
constexpr Rect kView{16, 14, 454, 332};  // what shows of the chart
constexpr Rect kSlider{479, 50, 19, 258};
constexpr float kNotch = 0.15f;  // of the slider's way: LAB_PANEL_SLIDER_SPEED
constexpr int kBox = 32, kFontCell = 12;
constexpr uint32_t kText = 0xFFFFFF;
// From one box to the one that comes along with it, to a successor, and to the second and third one beside that.
constexpr int kAlong = 50, kNext = 49, kAside = 51;

// The nine trees from top to bottom.
constexpr const char* kRoots[] = {"food_supply", "medical_supply", "litter",         "hardware",          "industrial",
                                  "ore",         "luxury_item",    "alien_artifact", "black_market_goods"};

// Boxes and lines on 32TechTree256_3.
enum Part { kAlone, kAhead, kUp, kDownwards, kFarDown, kFirst, kBeside = 11, kBelow };
constexpr Rect kParts[] = {
    {1, 158, 32, 32},                                            // a box of its own
    {36, 169, 11, 10},                                           // the lines to the first successor,
    {12, 118, 35, 35},                                           // the second one above it
    {12, 195, 35, 35},                                           // and the third one below,
    {85, 121, 35, 86},                                           // and one two rows down
    {85, 209, 32, 32},  {141, 209, 32, 32}, {176, 209, 32, 32},  // first, middle and last box of a row to the right
    {50, 107, 32, 32},  {50, 164, 32, 32},  {50, 199, 32, 32},   // and of one downwards,
    {120, 220, 18, 10}, {61, 142, 10, 18},                       // and the lines in them
};
// On 32TechTree256_4: the lamp out and lit, and the field behind the level; on 32TechTree256_3 the slider's knob.
constexpr Rect kLampOut{5, 107, 30, 30}, kLampLit{36, 107, 30, 30}, kLevel{67, 126, 20, 21}, kKnob{1, 234, 19, 20};

struct Icon {
    const char* tech;
    int x, y;
};
constexpr int kIcon = 30;
constexpr Icon kGoods[] = {{"industrial", 124, 137},
                           {"medical_supply", 188, 137},
                           {"food_supply", 188, 169},
                           {"hardware", 220, 137},
                           {"technology", 124, 105},
                           {"luxury_item", 156, 105},
                           {"ore", 156, 169},
                           {"black_market_goods", 188, 105},
                           {"alien_artifact", 156, 137},
                           {"junk", 220, 201},
                           {"litter", 220, 201}};
constexpr Rect kScuzzerIcon{220, 105, kIcon, kIcon}, kRoomIcon{124, 169, kIcon, kIcon},
    kFurnitureIcon{220, 169, kIcon, kIcon};
constexpr const char* kFurniture[] = {
    "projector",     "workstation",     "lab_bench",        "microscope",         "replicator",
    "bunk",          "health_charts",   "waiting_chair",    "dispenser",          "medi_bed",
    "x_ray_machine", "rough_bar_table", "beer_bar_table",   "cocktail_bar_table", "slug_bar_table",
    "rough_bar_bar", "beer_bar_bar",    "cocktail_bar_bar", "slug_bar_bar",       "litter_bin",
    "cell",          "plaza_bench",     "plaza_lamp",       "love_chair",         "love_bench"};

template <size_t N>
bool among(const char* const (&names)[N], const std::string& tech) {
    return std::find(std::begin(names), std::end(names), tech) != std::end(names);
}

// The kind of crate it comes in (the exe, 0x4B0810).
Rect icon_of(const std::string& tech) {
    for (const Icon& i : kGoods)
        if (tech == i.tech) return {i.x, i.y, kIcon, kIcon};
    if (tech.find("scutter") != std::string::npos) return kScuzzerIcon;
    return among(kFurniture, tech) ? kFurnitureIcon : kRoomIcon;
}

// What comes along with these stands below them instead of beside them.
constexpr const char* kUpright[] = {"slugpartments", "rough_bar", "cocktail_bar", "beer_bar"};

}  // namespace

TechTree::TechTree(const std::string& game_dir, const std::string& language)
    : dir_(game_dir + "/data/"), texts_(game_dir, language) {
    font_ = Font(decode_tga(read_file(dir_ + "JohnTestFont1.tga")), kFontCell);
}

const Image& TechTree::art(const std::string& file) {
    const auto found = art_.find(file);
    if (found != art_.end()) return found->second;
    return art_[file] = decode_dds(read_file(dir_ + "Interface/" + file + ".tga.ddt"));
}

void TechTree::open(const World& world) {
    open_ = true, held_ = false;
    position_ = 1;
    marks_.clear();
    int bottom = 0;
    for (const char* root : kRoots) {
        Extent extent;
        const size_t from = marks_.size();
        lay(world, root, "", 0, 0, Row::kNone, extent);
        const int down = (from ? bottom + 48 : 22) - extent.top;
        for (size_t i = from; i < marks_.size(); ++i) marks_[i].x += 24, marks_[i].y += down;
        bottom = down + extent.bottom + kBox;
    }
    height_ = bottom;
}

void TechTree::lay(const World& world, const std::string& tech, const std::string& parent, int x, int y, Row row,
                   Extent& extent) {
    if (tech.empty() || !world.charted(tech)) return;
    extent.left = std::min(extent.left, x), extent.right = std::max(extent.right, x);
    extent.top = std::min(extent.top, y), extent.bottom = std::max(extent.bottom, y);
    const TechLinks links = tech_links(tech);
    const bool more = !links.along.empty(), started = row != Row::kNone;
    if (!started && more) row = among(kUpright, tech) ? Row::kDown : Row::kRight;
    const int in_row = row == Row::kDown ? kFirst + 3 : static_cast<int>(kFirst);
    marks_.push_back({row == Row::kNone ? static_cast<int>(kAlone)
                                        : in_row + (!started ? 0
                                                    : more   ? 1
                                                             : 2),
                      x, y, tech, parent});
    if (more) {
        const bool down = row == Row::kDown;
        marks_.push_back({down ? kBelow : kBeside, x + (down ? 11 : kBox), y + (down ? kBox : 11), "", ""});
        lay(world, links.along, tech, x + (down ? 0 : kAlong), y + (down ? kAlong : 0), row, extent);
    }
    int count = 0;
    for (const std::string& next : links.next) {
        if (next.empty() || !world.charted(next)) continue;
        int aside = 0;
        if (next == "workshop") {  // two rows down, out of the way of the scuzzers'
            marks_.push_back({kFarDown, x + 11, y + 37, "", ""});
            aside = 2 * kAside;
        } else {
            if (count == 0) marks_.push_back({kAhead, x + 35, y + 11, "", ""});
            if (count == 1) marks_.push_back({kUp, x + 11, y - 40, "", ""}), aside = -kAside;
            if (count == 2) marks_.push_back({kDownwards, x + 11, y + 37, "", ""}), aside = kAside;
            ++count;
        }
        lay(world, next, tech, x + kNext, y + aside, Row::kNone, extent);
    }
}

int TechTree::scrolled() const {
    return static_cast<int>((1 - position_) * static_cast<float>(std::max(0, height_ - kView.h)));
}

// It stands in the middle of the picture, drawn a pixel further in (the exe, 0x526E70 and 0x528330).
Rect TechTree::window() const {
    return {(ui_.ui_width - kWide) / 2 + 1, (ui_.ui_height - kHigh) / 2 + 1, kWide, kHigh};
}

Rect TechTree::slider() const {
    const Rect w = window();
    return {w.x + kSlider.x, w.y + kSlider.y, kSlider.w, kSlider.h};
}

std::optional<Rect> TechTree::box(const std::string& tech) const {
    for (const Mark& m : marks_) {
        if (m.tech != tech) continue;
        const int y = m.y - scrolled();
        if (y < 0 || y + kBox > kView.h) return std::nullopt;
        const Rect w = window();
        return Rect{w.x + m.x, w.y + y, kBox, kBox};
    }
    return std::nullopt;
}

void TechTree::point(int x, int y) {
    x_ = x, y_ = y;
    if (!held_) return;
    const Rect s = slider();
    const int way = s.h - kKnob.h;
    const int down = std::max(0, std::min(way, y - s.y - kKnob.h / 2));  // the knob's middle follows the pointer
    position_ = 1 - static_cast<float>(down) / static_cast<float>(way);
}

bool TechTree::press() {
    if (!over()) return false;
    held_ = slider().contains(x_, y_);
    point(x_, y_);
    return true;
}

void TechTree::scroll(int notches) {
    position_ = std::max(0.0f, std::min(1.0f, position_ + kNotch * static_cast<float>(notches)));
}

TechTree::State TechTree::state(const World& world, const Mark& mark) const {
    if (world.knows("@" + mark.tech)) return State::kKnown;
    if (mark.parent.empty()) return State::kNext;
    if (!world.knows("@" + mark.parent)) return State::kEmpty;
    for (const std::string& next : tech_links(mark.parent).next)
        if (next.empty() || !world.knows("@" + next)) return next == mark.tech ? State::kStudied : State::kEmpty;
    return State::kEmpty;
}

TechTree::State TechTree::state(const World& world, const std::string& tech) const {
    const auto found = std::find_if(marks_.begin(), marks_.end(), [&](const Mark& m) { return m.tech == tech; });
    return found == marks_.end() ? State::kEmpty : state(world, *found);
}

std::string TechTree::title(const World& world) {
    const Rect w = window();
    if (!over() || !Rect{w.x + kView.x, w.y + kView.y, kView.w, kView.h}.contains(x_, y_)) return "";
    for (const Mark& m : marks_)
        if (!m.tech.empty() && Rect{w.x + m.x, w.y + m.y - scrolled(), kBox, kBox}.contains(x_, y_))
            return state(world, m) == State::kEmpty ? "" : texts_.tech_title(m.tech);
    return "";
}

void TechTree::draw(const World& world, std::vector<Layer>& out) {
    if (!open_) return;
    const int up = scrolled();
    std::string key = std::to_string(up) + " " + std::to_string(position_);
    for (const Mark& m : marks_) {
        if (m.tech.empty()) continue;
        const State s = state(world, m);
        key += " " + std::to_string(static_cast<int>(s)) + ":" +
               std::to_string(s == State::kKnown     ? world.level("@" + m.tech)
                              : s == State::kStudied ? static_cast<int>(255 * world.decoded(m.tech))
                                                     : 0);
    }
    if (key != key_) {
        key_ = key;
        Image chart(kView.w, kView.h);
        const Image &boxes = art("32TechTree256_3"), &lamps = art("32TechTree256_4");
        for (const Mark& m : marks_) {
            const int x = m.x - kView.x, y = m.y - kView.y - up;
            draw_sprite(chart, boxes, kParts[m.part], x, y);
            if (m.tech.empty()) continue;
            const State s = state(world, m);
            if (s == State::kKnown) {
                const std::string level = std::to_string(world.level("@" + m.tech) - 1);  // its improvements
                draw_sprite(chart, boxes, icon_of(m.tech), x + 1, y + 1);
                draw_sprite(chart, lamps, kLevel, x + 20, y + 21);
                font_.draw(chart, level, x + 20 + (13 - font_.width(level)) / 2, y + 21, kText);
            }
            if (s == State::kNext || s == State::kStudied) draw_sprite(chart, lamps, kLampOut, x + 1, y + 1);
            // It lights up as the work goes on.
            if (s == State::kStudied)
                draw_sprite(chart, lamps, kLampLit, x + 1, y + 1, static_cast<int>(255 * world.decoded(m.tech)));
        }
        image_ = Image(kWide, kHigh);
        for (int i = 0; i < 4; ++i) {
            const int x = i % 2 * 256, y = i / 2 * 256;
            draw_sprite(image_, art("32TechTree256_" + std::to_string(i + 1)), {0, 0, 256, std::min(256, kHigh - y)}, x,
                        y);
        }
        draw_sprite(image_, chart, {0, 0, chart.w, chart.h}, kView.x, kView.y);
        draw_sprite(image_, boxes, kKnob, kSlider.x,
                    kSlider.y + static_cast<int>(std::lround((1 - position_) * (kSlider.h - kKnob.h))));
    }
    out.push_back({&image_, ui_.place(window())});
}

}  // namespace startopia
