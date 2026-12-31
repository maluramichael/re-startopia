// The parts of the game's interface that belong to the mission: the energy display with the bio deck's drawer, the V
// button with the message window of VAL and the others, the trader's window and the win and lose screens, drawn from
// the original's art (data/Interface). Crates, the build window and the alien panel are the Hand's (world/hand.h).
#pragma once
#include <array>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "gfx/canvas.h"
#include "gfx/frame.h"
#include "gfx/layout.h"
#include "world/bio_brush.h"
#include "world/mission_run.h"

namespace startopia {

// The picture of a crate type in data/Interface/Pattern Buffer Icons, and of what else can be in the pattern buffer.
const char* cargo_icon(const std::string& type, const std::string& content = "");

// Of a race: the name of its portraits in data/Interface/portraits, and the key of its name in interface.txt.
std::string race_picture(const std::string& race);
std::string race_text(const std::string& race);
// Where the alien panel stands (world/hand.h): its upper parts and the box with the application below them.
Rect alien_window(int ui_width);

// The texts of text/<language>/, one file per key prefix: "lev01_task01" is "task01" of lev01.txt, "general_lose01"
// "lose01" of GeneralMessages.txt.
class Texts {
public:
    Texts(std::string game_dir, const std::string& language);
    // Windows-1252, empty if there is none.
    std::string get(const std::string& key);
    // A key of interface.txt: "Winner", "SickBay".
    std::string interface_text(const std::string& key);
    // The original's name of a technology of the tree ("vendor": Dine-o-Mat).
    std::string tech_title(const std::string& tech);

private:
    const std::map<std::string, std::string>& file(const std::string& name);

    std::string dir_, language_;
    std::map<std::string, std::map<std::string, std::string>> files_;  // by name, keys in lower case
};

class Archive;

class MissionPanel {
public:
    MissionPanel(const std::string& game_dir, const std::string& language);

    void set_layout(const Layout& layout) { ui_ = layout; }
    // The pointer, in interface pixels: the button under it lights up.
    void point(int x, int y) { x_ = x, y_ = y; }
    // What of the camera's controls the left button holds: the ball turns the view, the slider moves it up and down.
    enum class Hold { kNone, kBall, kSlider };
    Hold held() const { return held_; }
    void release() { held_ = Hold::kNone; }
    // 1 above the middle of the slider, -1 below it, 0 on it.
    int slide() const;
    // The left button at a point in interface pixels. true if the panel took it.
    bool press(World& world, MissionRun& script, int x, int y);
    // The right button closes the trader's window, on the tutorial panel it dismisses that. true if it did.
    bool cancel(MissionRun& script, int x, int y);
    // Before each picture: the typewriter, and the sounds that are due. seconds: the mission's clock.
    void update(const MissionRun& script, double seconds);
    void draw(const World& world, const MissionRun& script, std::vector<Layer>& out);
    // The name of what the pointer rests on, below it: keys of interface.txt, shown with ": " between them. x, y: the
    // pointer in interface pixels.
    void draw_label(const std::vector<std::string>& keys, int x, int y, std::vector<Layer>& out);
    // Sound files below the game folder, to be played once: the new message's chime and the spoken words.
    std::vector<std::string> take_sounds();
    // Shows a text of the game ("general_Saved") in the line at the bottom for ten seconds.
    void note(const std::string& key) { note_ = texts_.get(key), note_until_ = -1; }
    // A text with these numbers in place of its %d, in the order they come.
    void note(const std::string& key, const std::array<int, 2>& numbers);
    // The same, and the voice that says it (data/Speech/<language>/general/..., else the English one): what the
    // original does for a click that is refused (exe 0x508FB0, 0x539EA0).
    void say(const std::string& key);
    // The text in the line at the bottom, empty once it is gone.
    const std::string& noted() const { return note_; }

    // The buttons of the win and lose screens.
    enum class End { kNone, kNextLevel, kReplay, kQuit };
    End take_end();
    bool end_shown() const { return end_shown_; }
    void archive(Archive& a);  // how far the messages are read, as World::archive

    // Where things are, for clicks and tests; interface pixels.
    Rect deck_button(int deck) const;  // 1 to 3
    Rect camera_button() const;        // shows and hides the ball and the slider
    Rect alien_button() const;
    Rect map_button() const;  // shows and hides the map of the station
    // The buttons of the drawer under the display, out on the bio deck only: the four tools of the land brush, the lock
    // that puts it away, the four sizes. brush_button(i) goes with kBrushWidgets[i].
    static constexpr const char* kBrushWidgets[9] = {"osdbiodeckland",        "osdbiodeckwater",  "osdbiodeckmoisture",
                                                     "osdbiodecktemperature", "osdbiodecktoggle", "osdbiodecksize1",
                                                     "osdbiodecksize2",       "osdbiodecksize3",  "osdbiodecksize4"};
    Rect brush_button(int widget) const;
    // The button of that name, nothing if the drawer has none or is in.
    std::optional<Rect> widget(const std::string& name) const;
    const BioBrush& brush() const { return brush_; }
    // Whether the point is on the display, its buttons or the drawer.
    bool over_hud(int x, int y) const;
    // The left button on the map: a segment of the player's, counted from the first one, since the last call.
    std::optional<int> take_segment();
    // Where the middle of a segment of the sub deck is on the open map, counted as in the scripts.
    std::array<int, 2> on_map(int segment) const;
    // Whether the button with the alien was pressed since the last call.
    bool take_alien_button();
    // The deck asked for with one of its buttons or with a click on its ring of the map, since the last call.
    std::optional<Deck> take_deck();
    // Where the camera is along the ring, in grid units, and on which deck: the white dot on the map.
    void set_camera(float x, Deck deck) { camera_x_ = x, camera_deck_ = deck; }
    // The key in interface.txt of the button at the pointer, empty if there is none.
    std::string hint() const;
    Rect camera_ball() const;
    Rect camera_slider() const;
    Rect tutorial_window() const;
    Rect message_window() const;
    Rect tick_button() const;
    Rect cross_button() const;
    Rect v_button() const;
    Rect trade_window() const;
    // The trader's, a click buys one, and the player's, a click sells one: each on its page of the window.
    Rect trade_item(size_t item) const;
    Rect sell_item(size_t item) const;
    // The two arrows of the window: on their left half to the page before, on the right one to the next.
    Rect trade_pages() const;
    size_t trade_page() const { return page_; }
    static constexpr size_t kTradeRows = 5;
    Rect end_button(int index) const;  // 0 upper, 1 lower

private:
    // Parts of press(), each for a window that took the click.
    void press_end(const MissionRun& script, int x, int y);
    void press_trade(World& world, MissionRun& script, const Trade& trade, int x, int y);
    void press_message(World& world, MissionRun& script, int x, int y);
    bool press_brush(MissionRun& script, int x, int y);  // false: not on a brush button
    struct Cached {
        std::string key;
        Image image;
    };
    // The picture of one element: drawn again only when the key changes.
    template <class Draw>
    const Image& element(const std::string& name, const std::string& key, int w, int h, Draw draw);
    Image& art(const std::string& file);
    std::vector<std::string> wrap(const std::string& text, int width) const;
    void draw_hud(const World& world, std::vector<Layer>& out);
    void draw_map(const World& world, std::vector<Layer>& out);
    void draw_counters(const World& world, const MissionRun& script, std::vector<Layer>& out);
    void draw_goals(const World& world, const MissionRun& script, std::vector<Layer>& out);
    void draw_column(const MissionRun& script, std::vector<Layer>& out);
    void draw_tutorial(const MissionRun& script, std::vector<Layer>& out);
    void draw_message(const MissionRun& script, std::vector<Layer>& out);
    void draw_trade(const World& world, const MissionRun& script, std::vector<Layer>& out);
    void draw_note(std::vector<Layer>& out);
    std::string note_;
    double note_until_ = 0, now_ = 0;  // the mission's clock; -1: from the next picture on
    void draw_end(const MissionRun& script, std::vector<Layer>& out);
    void add(std::vector<Layer>& out, const Rect& r, const Image& image) const;

    std::string dir_, language_;
    Layout ui_;
    Texts texts_;
    Font font_;
    std::map<std::string, Image> art_;
    std::map<std::string, Cached> elements_;
    std::vector<std::string> sounds_;

    int x_ = -1, y_ = -1;
    bool controls_ = false;  // the camera's are out
    Hold held_ = Hold::kNone;
    int hud_shift() const { return controls_ ? 40 : 0; }
    // The map comes out at the left edge and pushes the energy display and its buttons aside.
    bool map_ = false;
    int hud_x() const { return map_ ? 95 : 0; }
    float camera_x_ = 0;
    Deck camera_deck_ = Deck::kSub;
    std::optional<int> segment_;
    std::optional<Deck> deck_;
    bool aliens_ = false;
    BioBrush brush_;

    int listed_ = 0;    // the highest message number heard of
    int spoken_ = 0;    // the message whose words are on screen
    double since_ = 0;  // when it came up
    int typed_ = 0;     // characters shown
    size_t page_ = 0;   // of the trader's window
    int scrolled_ = 0;  // lines the player went back
    bool end_shown_ = false, end_dismissed_ = false, won_ = false;
    End end_ = End::kNone;
};

}  // namespace startopia
