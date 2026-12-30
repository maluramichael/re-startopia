// The management window behind the button with the alien: all residents or all visitors of the station with their
// talents, price or rank and mood, to be sorted and filtered, its droids, and an overview of moods and income
// (docs/engine/interface.md, "Interface"). A click on a row chooses that alien; its panel (world/hand.h) hires, fires
// and promotes it.
#pragma once
#include <array>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "gfx/canvas.h"
#include "gfx/frame.h"
#include "gfx/layout.h"
#include "world/cv.h"
#include "world/panel.h"
#include "world/world.h"

namespace startopia {

class Roster {
public:
    // applications: for the names; must outlive this.
    Roster(const std::string& game_dir, const std::string& language, const Applications& applications);

    void set_layout(const Layout& layout) { ui_ = layout; }
    void point(int x, int y) { x_ = x, y_ = y; }  // interface pixels

    bool is_open() const { return open_; }
    void toggle() { open_ = !open_; }
    void close() { open_ = false; }

    enum class Tab { kResidents, kVisitors, kDroids, kOverview };
    // kCost is the rank among the residents.
    enum class Column { kName, kSkill, kDedication, kLoyalty, kCost, kMood };
    static constexpr int kRows = 9, kFilters = 9;

    // Who of the open tab the filter lets through, in their order: the numbers of the peeps or droids. Nobody
    // in the overview.
    std::vector<int> listed(const World& world);
    std::string name(const Peep& p);  // with its race in brackets
    std::string name(const Scuzzer& s);

    // The left button at the pointer. false if that is not on the window.
    bool press(World& world);
    // The player whose friend-or-foe switch in the overview was pressed, once.
    std::optional<int> take_foe_switch() { return std::exchange(foe_switch_, std::nullopt); }
    bool over() const { return open_ && window().contains(x_, y_); }
    void scroll(const World& world, int rows);
    // The key in interface.txt of what a click at the pointer does, empty if nothing.
    std::string hint(const World& world);

    // The alien the player chose, and who the camera is to go to, since the last call.
    std::optional<int> take_chosen();
    std::optional<Walker> take_visit();
    std::vector<std::string> take_sounds();

    void draw(const World& world, std::vector<Layer>& out);

    // Where things are, for clicks and tests; interface pixels.
    Rect window() const;
    Rect tab(Tab which) const;
    Rect heading(Column which) const;
    Rect row(int index) const;
    Rect cost(int index) const;  // the price or rank in a row
    Rect filter(int index) const;
    Rect portrait() const;
    Rect slider() const;
    Rect popularity() const;   // the pie chart
    Rect mood(int bar) const;  // of the overview, as World::moods
    Rect graph() const;
    Rect foe(int row) const;  // the friend-or-foe switch of the opponent in that row of the overview
    Tab open_tab() const { return tab_; }

private:
    const Image& art(const std::string& file);
    int first(size_t rows);                  // the row at the top, inside the list
    int shown(const World& world, int row);  // a number of listed(), -1: that row is empty
    unsigned& filter_of_tab() { return filters_[static_cast<size_t>(tab_)]; }
    unsigned kinds(const World& world) const;  // the icons of those that are there
    void draw_overview(const World& world, Image& image);

    std::string dir_;
    Layout ui_;
    Texts texts_;
    Font font_;
    const Applications& applications_;
    int x_ = -1, y_ = -1;
    bool open_ = false;
    Tab tab_ = Tab::kVisitors;
    Column sorted_ = Column::kName;
    bool falling_ = false;                                 // the highest first
    std::array<unsigned, 4> filters_{~0u, ~0u, ~0u, ~0u};  // by tab, bit n: the races of icon n are shown
    int filtered_ = -1, clicked_ = 0;                      // the icon clicked last, and in which round
    int top_ = 0;
    int chosen_ = -1;
    std::optional<int> choice_;
    std::optional<int> foe_switch_;
    std::optional<Walker> visit_;
    std::vector<std::string> sounds_;
    std::map<int, std::string> names_;
    std::map<std::string, Image> art_;
    std::string key_;
    Image image_;
};

}  // namespace startopia
