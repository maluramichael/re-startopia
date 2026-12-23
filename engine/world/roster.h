// The management window behind the button with the alien: all residents or all visitors of the station with their
// talents, price or rank and mood, to be sorted and filtered (docs/architecture.md, "Interface"). A click on a row
// chooses that alien; its panel (world/hand.h) hires, fires and promotes it.
#pragma once
#include <map>
#include <optional>
#include <string>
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

    enum class Tab { kResidents, kVisitors };
    // kCost is the rank among the residents.
    enum class Column { kName, kSkill, kDedication, kLoyalty, kCost, kMood };
    static constexpr int kRows = 9, kFilters = 9;

    // The numbers of the peeps of the open tab that the filter lets through, in their order.
    std::vector<int> listed(const World& world);
    std::string name(const Peep& p);  // with its race in brackets

    // The left button at the pointer. false if that is not on the window.
    bool press(World& world);
    bool over() const { return open_ && window().contains(x_, y_); }
    void scroll(const World& world, int rows);
    // The key in interface.txt of what a click at the pointer does, empty if nothing.
    std::string hint(const World& world);

    // The alien the player chose, or wants the camera to go to, since the last call.
    std::optional<int> take_chosen();
    std::optional<int> take_visit();
    void choose(int number) { chosen_ = number; }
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

private:
    const Image& art(const std::string& file);
    int first(size_t rows);  // the row at the top, inside the list
    const Peep* shown(const World& world, int row);

    std::string dir_;
    Layout ui_;
    Texts texts_;
    Font font_;
    const Applications& applications_;
    int x_ = -1, y_ = -1;
    bool open_ = false;
    Tab tab_ = Tab::kVisitors;
    Column sorted_ = Column::kName;
    bool falling_ = false;             // the highest first
    unsigned filter_ = ~0u;            // bit n: the races of icon n are shown
    int filtered_ = -1, clicked_ = 0;  // the icon clicked last, and in which round
    int top_ = 0;
    int chosen_ = -1;
    std::optional<int> choice_, visit_;
    std::vector<std::string> sounds_;
    std::map<int, std::string> names_;
    std::map<std::string, Image> art_;
    std::string key_;
    Image image_;
};

}  // namespace startopia
