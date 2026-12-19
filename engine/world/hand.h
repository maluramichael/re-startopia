// What the player does with crates in the station view: the pointer over the floor, the pattern buffer and the
// blueprint of the room in a plan crate (docs/architecture.md, "Building"). Pointer positions are pixels of the
// kSceneWidth x kSceneHeight picture.
// ponytail: just enough panel to click this; the game's interface is its own piece of work.
#pragma once
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "gfx/canvas.h"
#include "world/station.h"
#include "world/world.h"

namespace startopia {

// Where the ray through a pixel meets the floor, or a level so far above it: grid coordinates, nothing if it does not.
std::optional<Vec3> pick(const Camera& camera, int x, int y, float height = 0);

class Hand {
public:
    explicit Hand(const std::string& game_dir);

    void point(int x, int y) { x_ = x, y_ = y; }
    // The left button at the pointer: a button or slot of the panel, else the floor. crates: whether the crates on the
    // floor are there to be seen. true if the world changed.
    bool press(const Camera& camera, World& world, bool crates = true);
    // Drops the blueprint and lets go of the slot; nothing is paid.
    void cancel();
    void rotate() { turns_ = (turns_ + 1) % 4; }
    void unpack(const World& world);  // shows the blueprint of the selected plan crate
    // The blueprint under the pointer while one is shown.
    std::optional<Ghost> ghost(const Camera& camera, const World& world) const;
    // Slots and buttons, over the picture; nothing while the buffer is empty.
    void draw(const World& world, std::vector<Triangle>& out);

    int selected() const { return selected_; }  // slot, -1: none
    bool unpacking() const { return unpacking_; }

    enum Button { kUnpack, kRotate, kCancel };
    static Rect slot(int index);
    static Rect button(Button which);

private:
    bool shown(const World& world, Button which) const;
    bool plan_selected(const World& world) const;
    std::optional<RoomPlacement> target(const Camera& camera, const World& world) const;
    const Image& picture(const std::string& key, const Rect& size, const std::string& label, const Image* icon,
                         bool marked);

    int x_ = 0, y_ = 0, selected_ = -1, turns_ = 0;
    bool unpacking_ = false;
    Font font_;
    Image plan_icon_, crate_icon_;
    // Every picture is drawn once and never changes: a renderer may keep it by its address.
    std::map<std::string, Image> pictures_;
};

}  // namespace startopia
