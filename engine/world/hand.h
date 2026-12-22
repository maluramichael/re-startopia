// What the player does with crates in the station view: the pointer over the floor, the pattern buffer and the
// blueprint of the room in a plan crate (docs/architecture.md, "Building"). The pointer is given twice: in design
// pixels of the scene, for what lies on the floor, and in interface pixels for the panel, which keeps to the lower left
// corner of the window.
// ponytail: just enough panel to click this; the game's interface is its own piece of work.
#pragma once
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "gfx/canvas.h"
#include "gfx/frame.h"
#include "gfx/layout.h"
#include "world/station.h"
#include "world/world.h"

namespace startopia {

// Where the ray through a pixel meets the floor, or a level so far above it: grid coordinates, nothing if it does not.
std::optional<Vec3> pick(const Camera& camera, int x, int y, float height = 0);

class Hand {
public:
    explicit Hand(const std::string& game_dir);

    void point(int x, int y) { point(x, y, x, y); }
    void point(int x, int y, int ui_x, int ui_y) { x_ = x, y_ = y, ui_x_ = ui_x, ui_y_ = ui_y; }
    // The window as it is laid out, for where the panel goes. Without it: 640x480.
    void set_layout(const Layout& layout) { ui_ = layout; }
    // The left button at the pointer: a button or slot of the panel, else the floor. crates: whether the crates on the
    // floor are there to be seen. true if what rooms() or the world's crates show changed.
    //
    // A plan of free size takes two clicks on two corners. In the plan the chosen piece is set down with a click, a
    // click on a piece takes it out, and Accept builds the room. A click on a standing room of free size opens it
    // again.
    bool press(const Camera& camera, World& world, bool crates = true);
    // Drops the blueprint and lets go of the slot; nothing is paid.
    void cancel();
    void rotate() { turns_ = (turns_ + 1) % 4; }
    void unpack(const World& world);  // shows the blueprint of the selected plan crate
    // The rooms there are to draw: those of the world, the one being furnished as planned.
    std::vector<RoomPlacement> rooms(const World& world) const;
    // The blueprint under the pointer while one is shown.
    std::optional<Ghost> ghost(const Camera& camera, const World& world) const;
    // Slots and buttons, over the picture; nothing while there is nothing to choose.
    void draw(const World& world, std::vector<Layer>& out);

    int selected() const { return selected_; }  // slot, -1: none
    bool unpacking() const { return unpacking_; }
    const std::optional<RoomPlacement>& draft() const { return draft_; }  // the room being furnished
    int peep() const { return peep_; }                                    // number of the peep clicked on, -1: none

    // kHire hires the chosen visitor or fires the chosen resident.
    enum Button { kUnpack, kRotate, kCancel, kBunk, kDoor, kAccept, kHire };
    // Where they are in a window this many interface pixels high.
    static Rect slot(int index, int ui_height = kScreenHeight);
    static Rect button(Button which, int ui_height = kScreenHeight);

private:
    bool shown(const World& world, Button which) const;
    bool plan_selected(const World& world) const;
    bool droid_selected(const World& world) const;
    bool drawing_plan(const World& world) const;
    std::optional<RoomPlacement> target(const Camera& camera, const World& world) const;
    std::optional<Fitting> piece(const Camera& camera) const;
    bool furnish(const Camera& camera);
    const Image& picture(const std::string& key, const Rect& size, const std::string& label, const Image* icon,
                         bool marked);

    int x_ = 0, y_ = 0, ui_x_ = 0, ui_y_ = 0, selected_ = -1, turns_ = 0, peep_ = -1;
    Layout ui_;
    bool unpacking_ = false;
    std::optional<std::array<int, 2>> corner_;  // the first one of a plan of free size
    std::optional<RoomPlacement> draft_;
    std::vector<Fitting> before_;  // what a standing room holds while draft_ changes it
    int editing_ = -1;             // index of that room, -1: draft_ is a new one
    const char* tool_ = "bunk";
    Font font_;
    Image plan_icon_, crate_icon_;
    // Every picture is drawn once and never changes: a renderer may keep it by its address.
    std::map<std::string, Image> pictures_;
};

}  // namespace startopia
