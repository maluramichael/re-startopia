// What the player does with crates, rooms and aliens in the station view: the pointer over the floor, the pattern
// buffer at the right edge, the blueprint of a plan crate or of the build menu, the build window and the alien panel
// (docs/engine/simulation.md, "Building", and docs/engine/interface.md). The pointer is given twice: in design pixels
// of the scene, for what lies on the floor, and in interface pixels for the panels.
#pragma once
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
#include "world/station.h"
#include "world/world.h"

namespace startopia {

// Where the window of a room stands, bottom right.
Rect panel_at(int ui_width, int ui_height);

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
    // A blueprint of fixed size is set down with a click, the next one takes it up again by its middle, and Accept
    // builds the room. A plan of free size takes two clicks on two corners. The drawn plan can still be changed: a
    // click on an edge or a corner takes those sides along with the pointer, a click inside it the whole plan, and the
    // next click sets it down if it still fits; Accept goes on to the furniture. There the chosen piece is set down
    // with a click, a click on a piece takes it out, and Accept builds the room. A click on a standing room of free
    // size beams up the piece of furniture there, as one on a scuzzer or a body does. A click on the edit button of a
    // room's window opens the room again, one on the large button of a bulkhead opens the segment behind it.
    bool press(const Camera& camera, World& world);
    // Drops the blueprint, closes what is open and lets go of the slot; nothing is paid. With nothing of that: the
    // build menu opens (the original's right click on the floor).
    void cancel(const World& world);
    // The right button at the pointer: on a crate on the floor its window comes up, with the icon that unpacks it, on a
    // peep the alien panel, on a standing room of free size its window, on a closed bulkhead the button that opens it,
    // once the script offers that. A second one closes that. Anywhere else: cancel().
    void menu_press(const Camera& camera, const World& world);
    // The right button on the bio deck. behind: the segment behind the bulkhead under the pointer, if it is on one.
    // true if that one's buttons came up, or if it closed those that were up.
    bool bio_door_press(const World& world, std::optional<int> behind);
    void draw_door(const World& world, std::vector<Layer>& out);  // the buttons of that bulkhead
    void show_peep(const World& world, int number);               // the alien panel for that peep
    // The deck in view: that is where things are put and picked. Closes what belongs to the deck left behind.
    void show(Deck deck);
    // The key in interface.txt of the alien panel's button at the pointer, empty if there is none.
    std::string hint(const World& world) const;
    // The original's name of a technology ("vendor": Dine-o-Mat), for what shines over an analyser.
    std::string tech_title(const std::string& tech) { return texts_.tech_title(tech); }
    std::vector<std::string> take_sounds() {
        std::vector<std::string> out;
        out.swap(sounds_);
        return out;
    }
    // The keys of the texts ("general_Cannotbeamup") of what a click was refused, each read once: the panel shows the
    // text and speaks it (MissionPanel::say).
    std::vector<std::string> take_notices() {
        std::vector<std::string> out;
        out.swap(notices_);
        return out;
    }
    const Applications& applications() const { return applications_; }
    void rotate() {
        if (!rigid_laid()) turns_ = (turns_ + 1) % 4;
    }
    void unpack(World& world);  // the selected crate: a plan shows its blueprint, a technology is learnt
    // The rooms there are to draw: those of the world, the one being furnished as planned. A blueprint of fixed size
    // is none before Accept.
    std::vector<RoomPlacement> rooms(const World& world) const;
    // The state of the original's cursor that tutorials wait for (its g_009bf8a0): 0x55 a plan is held, 0x56 the
    // plan lies and waits for Accept, 0x57 its first corner is set, 0x58 a side or corner is taken up, 0 else.
    int cursor(const World& world) const;
    // What was done since the last call that the script may wait for (MissionRun::did); each is read once.
    std::vector<std::string> take_actions() {
        std::vector<std::string> out;
        out.swap(actions_);
        return out;
    }
    // The blueprint under the pointer, or where it was set down, while one is shown.
    std::optional<Ghost> ghost(const Camera& camera, const World& world) const;
    // All blueprint sheets to draw: ghost(), and below it the one a new room of free size keeps while it is furnished.
    std::vector<Ghost> ghosts(const Camera& camera, const World& world) const;
    // Slots, buttons and windows, over the picture; nothing while there is nothing to choose.
    void draw(const World& world, std::vector<Layer>& out);

    int selected() const { return selected_; }  // slot, -1: none
    bool unpacking() const { return unpacking_; }
    bool menu() const { return menu_; }
    // The room whose window is up, also that of the open factory or cargo hold; an index into rooms(), -1: none.
    int panel_room() const { return room_ >= 0 ? room_ : factory_ >= 0 ? factory_ : hold_; }
    // The factory whose window is up, an index into the world's rooms, -1: none. Its rows are the world's products()
    // and below them, while something is ordered, "take the last order back".
    int factory() const { return factory_; }
    // Likewise the cargo hold, -1: none. It offers the five kinds of cargo (category()); the rows of one are what lies
    // in the hold of it, a kind each with its number, and a click beams one into the pattern buffer. The first row goes
    // back, the last one turns the page if there are more than fit. A click on the middle slot of its panel
    // (button(kEdit)) with something from the buffer in hand auctions that.
    int hold() const { return hold_; }
    int category() const { return category_; }  // of the open hold's window, -1: the five themselves
    // Where one of the five stands.
    static Rect category_row(int index, int ui_width = kScreenWidth, int ui_height = kScreenHeight);
    // The crate on the floor whose plan is in hand or lies to be accepted, nullptr: none.
    const PortablePlacement* open_crate(const World& world) const {
        return standing_ && opened(world) >= 0 ? &world.portables[static_cast<size_t>(opened(world))] : nullptr;
    }
    // The window over a crate on the floor, and in it the icon to click; nothing while there is none.
    std::optional<Rect> crate_window(const World& world) const;
    std::optional<Rect> crate_icon(const World& world) const;
    const std::optional<RoomPlacement>& draft() const { return draft_; }  // the plan set down, or being furnished
    int peep() const { return peep_; }                                    // number of the peep clicked on, -1: none
    const std::string& tool() const { return tool_; }                     // what a click sets down in the floor plan
    int turns() const { return turns_; }                                  // quarter turns of the blueprint or piece
    bool corner() const { return corner_.has_value(); }                   // the first corner of a plan is set
    std::vector<std::string> orders(const World& world) const;            // the rows of the build menu

    // What the open build window offers, row by row: "door" and the furniture of the room. Empty while the plan itself
    // is still open.
    std::vector<std::string> pieces(const World& world) const;

    // kHire hires the chosen visitor, kFire fires the chosen resident, kPromote gives it the next rank. kAccept and
    // kDecline are those of the build window and, after kDemolish, the two bars of a room's window: tear it down, or
    // leave it. kPower, kEdit and kDemolish are the three slots of that window, which the factory and the cargo hold
    // share (their middle slot is their own).
    enum Button { kUnpack, kRotate, kCancel, kAccept, kHire, kFire, kDecline, kPromote, kEdit, kPower, kDemolish };
    // Where the Accept button of the build window is, while it is shown.
    std::optional<Rect> accept_button(const World& world) const {
        if (!shown(world, kAccept)) return std::nullopt;
        return button(kAccept, ui_.ui_width, ui_.ui_height);
    }
    // The two arrows at the price in a room's window, cheaper and dearer, while its panel has one.
    std::optional<std::array<Rect, 2>> price_buttons(const World& world) const;
    // The button on the panel of a laboratory's window that opens the research chart (world/tech_tree.h), while it is
    // shown, and whether it was pressed, read once.
    std::optional<Rect> chart_button(const World& world) const;
    bool take_chart() { return std::exchange(chart_, false); }
    // Price and stored energy of a bulkhead click the energy was short for, read once.
    std::optional<std::array<int, 2>> take_shortfall() { return std::exchange(shortfall_, std::nullopt); }
    // Where the edit button of a room's window and the button over a bulkhead are, while they are shown.
    std::optional<Rect> edit_button(const World& world) const {
        if (!shown(world, kEdit)) return std::nullopt;
        return button(kEdit, ui_.ui_width, ui_.ui_height);
    }
    // A merchant's ship lies in the star dock: it cannot be torn down then (the exe, 0x54C5A0).
    void docked(bool ship) { docked_ = ship; }
    std::optional<Rect> door_button() const;
    // The buttons of the bulkhead, side by side in the middle of the picture wherever the bulkhead is (the original
    // centres its button each frame, 0x569E10); door_button() is where a single one stands.
    std::vector<std::pair<Rect, Lock>> door_buttons(const World& world) const;
    // Where they are in a window this many interface pixels large.
    static Rect slot(int index, int ui_width = kScreenWidth, int ui_height = kScreenHeight);
    static Rect button(Button which, int ui_width = kScreenWidth, int ui_height = kScreenHeight);
    // A row of so many in the build menu or window; the list stands on the panel with the buttons.
    static Rect row(int index, int rows, int ui_width = kScreenWidth, int ui_height = kScreenHeight);

    // Its number, -1: none. shift: what its x lacks to the cells the camera sees.
    int peep_under(const Camera& camera, const World& world, int shift = 0) const;
    // The cell of the floor at the pointer, none above the horizon.
    std::optional<std::array<int, 2>> floor_under(const Camera& camera) const;
    // Nothing is in hand and none of its windows is up: a click means what lies under the pointer.
    bool idle() const;

private:
    bool shown(const World& world, Button which) const;
    bool unpack_selected(World& world);  // true: the world changed
    // Parts of press(); those that return nothing leave the click to the next.
    bool press_button(World& world, Button which);
    bool accept_plan(World& world);
    std::optional<bool> press_window(World& world);
    std::optional<bool> press_factory(World& world);
    std::optional<bool> press_list(World& world);  // of the build menu or the furniture of the plan
    std::optional<bool> press_door(World& world);
    std::optional<bool> press_crate_window(World& world);
    std::optional<bool> press_buffer(World& world);
    std::optional<bool> press_floor(const Camera& camera, World& world);  // with something in hand
    bool press_station(const Camera& camera, World& world);               // with nothing in hand
    bool plan_selected(const World& world) const;
    bool knowledge_selected(const World& world) const;
    bool single_piece(const World& world) const;  // the crate in hand holds a bench or a lamp
    int plan_arrows(const Camera& camera, const World& world) const;
    bool build_rigid(World& world);  // the laid blueprint of fixed size
    bool crate_selected(const World& world, const char* type) const;
    std::string plan_type(const World& world) const;  // of the blueprint: the crate's or the menu's
    bool drawing_plan(const World& world) const;
    bool rigid_laid() const { return draft_ && !room_scalable(draft_->type); }  // it waits for Accept
    std::optional<RoomPlacement> target(const Camera& camera, const World& world) const;
    std::optional<Fitting> piece(const Camera& camera) const;
    int piece_price(const World& world, const std::string& type) const;  // in the room that is planned
    bool furnish(const Camera& camera, World& world);
    int crate_under(const Camera& camera, const World& world) const;    // index into the world's portables, -1: none
    int scuzzer_under(const Camera& camera, const World& world) const;  // index into the world's scuzzers, -1: none
    // The bench, lamp or litter bin from the pattern buffer as it would stand free at the pointer, centred on its cell.
    std::optional<RoomPlacement> free_piece(const Camera& camera, const World& world) const;
    void refuse(const World& world);  // the click could not beam something up: why, for the player to read and hear
    // The piece of furniture from the pattern buffer as it would stand at the pointer, in a room.
    std::optional<Fitting> beamed_piece(const Camera& camera, const World& world) const;
    int opened(const World& world) const;                      // the same, of the crate whose window is up
    const PortablePlacement* crate(const World& world) const;  // the one in hand: from the buffer or on the floor
    bool unpack_opened(World& world);
    bool adjust(const Camera& camera, const World& world);
    std::optional<RoomPlacement> reshaped(const Camera& camera) const;  // the drawn plan while it is taken up
    const Image& picture(const std::string& key, const Rect& size, const std::string& label, const Image* icon,
                         uint32_t colour, uint32_t back);
    const Image& art(const std::string& file);
    std::string crate_name(const PortablePlacement& crate);  // what it holds
    // The buttons of the bulkhead before that segment, if it offers any.
    bool open_door(const World& world, std::optional<int> behind);
    void draw_window(const World& world, std::vector<Layer>& out);
    void draw_factory(const World& world, std::vector<Layer>& out);
    // A row of a list: the name to the left, the price or count to the right.
    void draw_row(const Rect& r, const std::string& name, int price, bool marked, std::vector<Layer>& out);
    int factory_rows(const World& world) const;
    struct Shelf {
        PortablePlacement crate;  // the least spoiled of its kind
        int slot, count;
    };
    std::vector<Shelf> shelves(const World& world) const;  // all kinds of the chosen category in the open hold
    std::optional<bool> press_hold(World& world);          // as press(); nothing: the click was not on its window
    void draw_hold(const World& world, std::vector<Layer>& out);
    void draw_room(const World& world, std::vector<Layer>& out);
    void draw_room_panel(const World& world, std::vector<Layer>& out);  // the one over that window
    // Those of the panel over the window (hand_panels.cpp): the text key of what the pointer is over, "" if nothing,
    // and, as press(), a click; nothing: it was not on the panel.
    std::string room_panel_hint(const World& world) const;
    std::optional<bool> press_room_panel(World& world);
    // The bunk of a berth (an index into its fittings) or compartment of a motel that the panel shows, -1: the berth
    // has no bunk.
    int pod(const World& world) const;
    void step_pod(const World& world, int direction);
    void draw_dine(const World& world, Image& image);
    void draw_alien(const World& world, std::vector<Layer>& out);
    void draw_crate(const World& world, std::vector<Layer>& out);

    int x_ = 0, y_ = 0, ui_x_ = 0, ui_y_ = 0, selected_ = -1, turns_ = 0, peep_ = -1;
    Layout ui_;
    Deck deck_ = Deck::kSub;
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
    struct Opened {
        int x, y;        // cell of the crate
        int ui_x, ui_y;  // of the pointer when its window came up
    };
    std::optional<Opened> opened_;
    bool standing_ = false;  // that crate is being unpacked, instead of one from the buffer
    int editing_ = -1;       // index of that room, -1: draft_ is a new one
    int factory_ = -1, hold_ = -1, category_ = -1, page_ = 0;
    int room_ = -1;                              // the room whose window is up
    bool demolishing_ = false, docked_ = false;  // its demolish button was pressed: the two bars are lit
    int pod_ = 0, pod_room_ = -1;                // what the panel of a berth or motel shows, and for which room
    std::optional<int> door_;                    // segment behind the bulkhead whose buttons are up
    std::string tool_;                           // the piece to set down; none while the plan itself is still open
    std::vector<std::string> actions_, sounds_, notices_;
    std::optional<std::array<int, 2>> shortfall_;
    bool chart_ = false;  // see take_chart()
    std::string dir_;
    Texts texts_;
    Font font_;
    Applications applications_;
    // The application as far as it is typed.
    int cv_peep_ = -1, cv_since_ = 0;  // whose, and the round it came up
    std::string cv_text_, cv_shown_;
    Image cv_image_;
    std::map<std::string, Image> art_;
    // Every picture is drawn once and never changes: a renderer may keep it by its address.
    std::map<std::string, Image> pictures_;
};

}  // namespace startopia
