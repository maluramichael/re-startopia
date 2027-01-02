// The research chart behind the button of a laboratory's window (world/hand_panels.cpp): every technology of the
// tree, what is known with its level, and the lamps of what can be found out next (docs/engine/interface.md).
#pragma once
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "gfx/canvas.h"
#include "gfx/frame.h"
#include "gfx/layout.h"
#include "world/panel.h"
#include "world/world.h"

namespace startopia {

class TechTree {
public:
    TechTree(const std::string& game_dir, const std::string& language);

    void set_layout(const Layout& layout) { ui_ = layout; }
    void point(int x, int y);  // interface pixels; takes the held slider along

    bool is_open() const { return open_; }
    void open(const World& world);  // at the top
    void close() { open_ = held_ = false; }

    bool over() const { return open_ && window().contains(x_, y_); }
    // The left button at the pointer. false if that is not on the window.
    bool press();
    void release() { held_ = false; }
    void scroll(int notches);  // up: towards the top

    // What a box shows. kNext: nothing leads to it, so any crate of it can be analysed. kStudied: what its predecessor
    // leads to now. A box of anything else that is unknown stays empty and has no name.
    enum class State { kEmpty, kNext, kStudied, kKnown };
    State state(const World& world, const std::string& tech) const;
    // The name of the technology under the pointer, "" if there is none or it is not to be told yet.
    std::string title(const World& world);

    void draw(const World& world, std::vector<Layer>& out);

    // Where things are, for clicks and tests; interface pixels.
    Rect window() const;
    Rect slider() const;
    std::optional<Rect> box(const std::string& tech) const;  // nothing if it is not on the chart or scrolled away

private:
    // A box with a technology, or a line between two (tech is empty then).
    struct Mark {
        int part;  // of the sheet: kParts
        int x, y;  // from the top left corner of the chart
        std::string tech, parent;
    };
    struct Extent {
        int left = 0, top = 0, right = 0, bottom = 0;
    };
    // How the boxes of things that come along with each other follow: each alone, to the right, downwards.
    enum class Row { kNone, kRight, kDown };
    void lay(const World& world, const std::string& tech, const std::string& parent, int x, int y, Row row,
             Extent& extent);
    State state(const World& world, const Mark& mark) const;
    int scrolled() const;  // how far the chart is moved up
    const Image& art(const std::string& file);

    std::string dir_;
    Layout ui_;
    Texts texts_;
    Font font_;
    int x_ = -1, y_ = -1;
    bool open_ = false, held_ = false;
    std::vector<Mark> marks_;
    int height_ = 0;      // of the whole chart
    float position_ = 1;  // of the slider, 1: at the top
    std::map<std::string, Image> art_;
    std::string key_;
    Image image_;
};

}  // namespace startopia
