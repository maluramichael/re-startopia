// What the player does with crates, rooms and aliens in the station view: the pointer over the floor, the pattern
// buffer at the right edge, the blueprint of a plan crate or of the build menu, the build window and the alien panel
// (docs/architecture.md, "Building" and "Interface"). The pointer is given twice: in design pixels of the scene, for
// what lies on the floor, and in interface pixels for the panels.
#pragma once
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "gfx/canvas.h"
#include "gfx/frame.h"
#include "gfx/layout.h"
#include "world/panel.h"
#include "world/station.h"
#include "world/world.h"

namespace startopia {

// Where the ray through a pixel meets the floor, or a level so far above it: grid coordinates, nothing if it does not.
std::optional<Vec3> pick(const Camera& camera, int x, int y, float height = 0);

class Hand {
public:
    explicit Hand(const std::string& game_dir, const std::string& language = "English");

    void point(int x, int y) { point(x, y, x, y); }
    void point(int x, int y, int ui_x, int ui_y) { x_ = x, y_ = y, ui_x_ = ui_x, ui_y_ = ui_y; }
    // The window as it is laid out, for where the panels go. Without it: 640x480.
    void set_layout(const Layout& layout) { ui_ = layout; }
    // The left button at the pointer: a button or slot of a panel, else the floor. true if what rooms() or the world's
    // crates show changed.
    //
    // A plan of free size takes two clicks on two corners. The drawn plan can still be changed: a click on an edge or
    // a corner takes those sides along with the pointer, a click inside it the whole plan, and the next click sets it
    // down if it still fits; Accept goes on to the furniture. There the chosen piece is set down with a click, a click
    // on a piece takes it out, and Accept builds the room. A click on a standing room of free size opens it again. A
    // click on the closed bulkhead at the end of the player's segments opens it once the script offers that.
    bool press(const Camera& camera, World& world);
    // Drops the blueprint, closes what is open and lets go of the slot; nothing is paid. With nothing of that: the
    // build menu opens (the original's right click on the floor).
    void cancel(const World& world);
    void rotate() { turns_ = (turns_ + 1) % 4; }
    void unpack(World& world);  // the selected crate: a plan shows its blueprint, a technology is learnt
    // The rooms there are to draw: those of the world, the one being furnished as planned.
    std::vector<RoomPlacement> rooms(const World& world) const;
    // The blueprint under the pointer while one is shown.
    std::optional<Ghost> ghost(const Camera& camera, const World& world) const;
    // Slots, buttons and windows, over the picture; nothing while there is nothing to choose.
    void draw(const World& world, std::vector<Layer>& out);

    int selected() const { return selected_; }  // slot, -1: none
    bool unpacking() const { return unpacking_; }
    bool menu() const { return menu_; }
    const std::optional<RoomPlacement>& draft() const { return draft_; }  // the room being furnished
    int peep() const { return peep_; }                                    // number of the peep clicked on, -1: none
    const std::string& tool() const { return tool_; }                     // what a click sets down in the floor plan
    int turns() const { return turns_; }                                  // quarter turns of the blueprint or piece
    bool corner() const { return corner_.has_value(); }                   // the first corner of a plan is set
    std::vector<std::string> orders(const World& world) const;            // the rows of the build menu

    // kHire hires the chosen visitor or fires the chosen resident. kDoor, kBunk (the first piece of the room) and
    // kCouch (the second) are rows of the build window, kAccept and kDecline its buttons.
    enum Button { kUnpack, kRotate, kCancel, kBunk, kDoor, kAccept, kHire, kCouch, kDecline };
    // Where they are in a window this many interface pixels large.
    static Rect slot(int index, int ui_width = kScreenWidth, int ui_height = kScreenHeight);
    static Rect button(Button which, int ui_width = kScreenWidth, int ui_height = kScreenHeight);
    // A row of the build menu.
    static Rect menu_row(int index, int ui_width = kScreenWidth, int ui_height = kScreenHeight);

private:
    bool shown(const World& world, Button which) const;
    bool plan_selected(const World& world) const;
    bool crate_selected(const World& world, const char* type) const;
    std::string plan_type(const World& world) const;  // of the blueprint: the crate's or the menu's
    bool drawing_plan(const World& world) const;
    std::optional<RoomPlacement> target(const Camera& camera, const World& world) const;
    std::optional<Fitting> piece(const Camera& camera) const;
    bool furnish(const Camera& camera);
    bool adjust(const Camera& camera, const World& world);
    std::optional<RoomPlacement> reshaped(const Camera& camera) const;  // the drawn plan while it is taken up
    const Image& picture(const std::string& key, const Rect& size, const std::string& label, const Image* icon,
                         uint32_t colour, uint32_t back);
    const Image& art(const std::string& file);
    void draw_window(const World& world, std::vector<Layer>& out);
    void draw_alien(const World& world, std::vector<Layer>& out);

    int x_ = 0, y_ = 0, ui_x_ = 0, ui_y_ = 0, selected_ = -1, turns_ = 0, peep_ = -1;
    Layout ui_;
    bool unpacking_ = false, menu_ = false;
    std::string order_;                         // the room chosen in the build menu
    std::optional<std::array<int, 2>> corner_;  // the first one of a plan of free size
    std::optional<RoomPlacement> draft_;
    // The drawn plan taken up again: the cell it was clicked in and the sides that follow the pointer (1 low x, 2 low
    // y, 4 high x, 8 high y); with none of them the whole plan moves. The original's, 0x5206C0.
    struct Grab {
        int x, y, sides;
    };
    std::optional<Grab> grab_;
    std::vector<Fitting> before_;  // what a standing room holds while draft_ changes it
    int editing_ = -1;             // index of that room, -1: draft_ is a new one
    std::string tool_;             // the piece to set down; none while the plan itself is still open
    std::string dir_;
    Texts texts_;
    Font font_;
    std::map<std::string, Image> art_;
    // Every picture is drawn once and never changes: a renderer may keep it by its address.
    std::map<std::string, Image> pictures_;
};

}  // namespace startopia
