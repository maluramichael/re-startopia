// The menus on the ship: from the start to the choice of a mission (profile, main menu, mission selection), the
// pause menu of a mission and the screens of the saved games. No window: input goes in, a 640x480 picture and sound
// names come out, so tests can click through it.
#pragma once
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "gfx/canvas.h"
#include "gfx/frame.h"
#include "gfx/layout.h"
#include "menu/backdrop.h"
#include "world/sandbox.h"

namespace startopia {

enum class Screen {
    kProfile,
    kNewProfile,
    kDeleteProfile,
    kMain,
    kQuit,
    kMissions,
    kLoad,           // the saved games, from the main menu and the pause menu
    kSave,           // the same with a box for the name, from the pause menu
    kDeleteSave,     // "Are you sure", after Delete
    kOverwriteSave,  // and before a saved game is written over
    kSandbox,        // the rules of a sandbox game
    kDisplay,
    kPause,
    kPauseQuitMission,  // "Are you sure", after Quit Mission
    kPauseQuitGame      // and after Quit StarTopia
};

// What the player chose in the pause menu.
enum class PauseChoice { kNone, kResume, kSave, kLoad, kQuitMission, kQuitGame };

// What the Options button offers to change about the window and the interface.
struct DisplayChoice {
    int window = 0;                          // 0 windowed, 1 borderless, 2 full screen
    int width = 0, height = 0;               // of the window or the display mode, 0: chosen by itself
    int ui_scale = 0;                        // 0: as large as fits
    std::vector<std::pair<int, int>> sizes;  // the display's modes
    std::vector<std::string> languages;      // folders of text/ to choose from
    bool manual = false;                     // the installation brings one
};

enum class Sound { kNone, kStandard, kForward, kBack };

struct Mission {
    std::string title;
    int folder = 0;  // missions/<folder>, two digits
};

// A saved game of the chosen profile.
struct SaveSlot {
    std::string name, file;
};

// The number of the campaign mission in this folder (folder 11 holds mission 4), 0: none of the campaign.
int mission_number(int folder);
// The folder of the mission after this one in the order of the campaign, 0: this was the last one.
int next_mission(int folder);
// Whether the campaign is over once the mission in this folder is won.
bool ends_campaign(int folder);

class FrontEnd {
public:
    // game_dir: the installation. profile_file: one name per line, behind a tab how many missions of the campaign are
    // open, created when needed; empty keeps them in memory. The saved games of the profiles lie beside it.
    FrontEnd(const std::string& game_dir, const std::string& language, std::string profile_file);

    void move(int x, int y);
    void press(int x, int y);
    // Acts if the mouse is still on the control that was pressed. Returns the sound of that control.
    Sound release(int x, int y);
    Sound click(int x, int y) {
        press(x, y);
        return release(x, y);
    }
    // A typed character (Windows-1252), '\b' or '\r'.
    void type(char c);
    // Turns the list on screen, away from the player is positive.
    void wheel(int notches) { scroll_to(scroll_ - notches); }
    // The menu in a window laid out by a menu layout: the avatar and the nebula fill it, the widgets lie on the screen
    // the avatar holds. Mouse positions go in as design pixels (Layout::scene_x, scene_y). The pictures of the layers
    // stay until the next call.
    Frame frame(const Layout& layout) const;
    // The same at 640x480, in software.
    void draw(Image& target) const;
    // The choice of window and interface under Options; take_display_change() says once that the player changed it.
    void set_display(DisplayChoice choice) { display_ = std::move(choice); }
    const DisplayChoice& display() const { return display_; }
    bool take_display_change() {
        const bool changed = display_changed_;
        display_changed_ = false;
        return changed;
    }
    // Options asks once each: for another language (which this menu shows already), the manual, the credits.
    bool take_language_change() { return taken(language_changed_); }
    bool take_manual() { return taken(manual_asked_); }
    bool take_credits() { return taken(credits_asked_); }
    // The folder of text/ whose texts show.
    const std::string& language() const { return language_; }
    // After a mission was left: the list of missions again.
    void return_to_missions() {
        selected_mission_ = -1;
        leave_mission(Screen::kMissions);
    }
    // Quit Mission of the pause menu leads to the main menu, as in the original.
    void return_to_main() { leave_mission(Screen::kMain); }
    // For a mission without a profile, which only the teleporter of the F10 menu starts.
    void return_to_profiles() { leave_mission(Screen::kProfile); }
    // Another folder of text/.
    void set_language(const std::string& language) { load_texts(language); }

    // Opens the pause menu of a mission, with Save and Load offered or greyed out. Animated, it comes up from black.
    void pause(bool can_save, bool can_load);
    void offer_saves(bool save, bool load) { can_save_ = save, can_load_ = load; }
    // Esc in the pause menu: from its first screen back to the mission, from the others back to the first.
    void escape();
    // take_pause() reads the choice once.
    PauseChoice take_pause() {
        const PauseChoice c = choice_;
        choice_ = PauseChoice::kNone;
        return c;
    }
    // The chosen profile has won that mission: the next one is open.
    void won(int folder);
    // Saved games go into this folder (with the separator) instead of beside the list of profiles: without menus.
    void keep_saves_in(std::string folder) { save_folder_ = std::move(folder); }
    bool keeps_saves() const { return !save_base().empty(); }
    // Where a saved game of that name is written.
    std::string slot_file(const std::string& name) const;
    // Where the one saved game of a mission lay before there were names. Such files stay in the list.
    std::string save_file(int folder) const;
    // The chosen profile's saved games, by name.
    std::vector<SaveSlot> saves() const;
    // The file Save or Load of the pause menu, or "Play Saved Game", is about.
    const std::string& chosen_save() const { return chosen_; }
    // It could not be loaded: nothing is picked any more.
    void load_failed() { selected_save_ = -1; }
    // What the box of the Save screen holds.
    const std::string& save_name() const { return typed_; }
    // Whether the player started a saved game (chosen_save) instead of a mission.
    bool from_save() const { return from_save_; }
    // What the sandbox screen is set to.
    const SandboxSettings& rules() const { return rules_; }
    // Plays the original's animations: the picture comes up from black, and when a screen is held by the other arm
    // of the avatar the ship opens and closes around it. Off, a screen change shows at once (tests). Turning it on
    // starts the opening.
    void set_animated(bool on);
    // Moves the animation on. While it plays (animating) controls do not react: the original's are not on screen.
    void advance(double seconds);
    bool animating() const { return anim_.active; }

    Screen screen() const { return screen_; }
    bool quit() const { return quit_; }
    // Folder of the mission the player started, -1 before that. 0 for a saved game: its file names the mission.
    int started_mission() const { return started_; }
    const std::vector<std::string>& profiles() const { return profiles_; }
    const std::string& profile() const { return current_; }
    std::vector<Mission> missions() const;
    // Every folder of missions/ that has a script, the campaign's first and in its order: what the teleporter offers.
    std::vector<Mission> levels() const;
    // Text of FrontEnd.txt, "Section.Key"; the name itself when the file has none.
    std::string text(const std::string& name) const;

    enum class Id {
        kNone,
        kNew,
        kDelete,
        kBack,
        kForward,
        kOk,
        kCancel,
        kYes,
        kNo,
        kPlayMissions,
        kSandbox,
        kLoad,
        kMulti,
        kOptions,
        kQuitGame,
        kRow,
        kTutorials,
        kUserMissions,
        kWindowMode,
        kSize,
        kScale,
        kLanguage,
        kManual,
        kCredits,
        kSave,
        kQuitMission,
        kRule,    // the box of a sandbox rule: switches it or opens its list
        kSlider,  // and the bar beside it
        kEntry,   // of the open list
        kDeleteSave,
        kScroll  // the bar of a list that does not show all
    };
    enum class Look { kWide, kSmall, kBack, kForward, kCheck, kRow, kBox, kBar, kEntry, kNone };
    struct Control {
        Id id;
        Look look;
        Rect hit;  // on screen; the sprite starts 3 pixels up and left of it
        std::string label;
        bool enabled;
        int row;  // kRow: index in the list; kRule, kSlider: SandboxRowName; kEntry: of the open list
    };

    // What can be clicked on the screen that shows now.
    std::vector<Control> controls() const { return controls(screen_); }

private:
    // An animation in progress, in seconds. Phases: the widgets of `shown` fade out, the ship opens from the arm
    // `from` and closes on `to`, the widgets of the new screen fade in. `intro` fades in from black instead.
    struct Anim {
        bool active = false, intro = false;
        Screen shown = Screen::kProfile;
        std::string from, to;
        double t = 0;
    };

    std::vector<Control> controls(Screen screen) const;
    static bool taken(bool& flag) {
        const bool was = flag;
        flag = false;
        return was;
    }
    void load_texts(const std::string& language);
    void leave_mission(Screen to) {
        started_ = -1;
        scroll_ = 0;
        screen_ = to;
        paused_ = false;
        anim_ = {};
    }
    void changed(Screen before);
    void draw_title(Image& target) const;
    void draw_widgets(Image& target, Screen screen) const;
    void draw_rules(Image& target) const;
    void draw_box(Image& target, const Rect& r, const std::string& value, uint32_t colour, bool list) const;
    std::string rule_text(const std::string& key) const;
    const Control* find(const std::vector<Control>& list, int x, int y) const;
    Sound act(Id id, int row);
    Sound confirm();  // Yes
    void go_forward();
    void go_back();
    void add_profile();
    void save_profiles() const;
    // What the names of the saved games' files begin with. Empty: nothing is kept.
    std::string save_base() const { return save_base(current_); }
    std::string save_base(const std::string& profile) const;
    // Writes to that name, after the question if there is such a saved game already.
    void save_as();
    // The saved game of that name, whatever the case of its letters. nullptr: none.
    const SaveSlot* slot(const std::string& name) const;
    size_t rows(Screen screen) const;  // of its list
    void scroll_to(int row);
    int& selected();  // the row of the list on screen

    std::string game_dir_, language_;
    std::map<std::string, std::string> texts_;
    std::string profile_file_, current_, typed_;
    std::string save_folder_, chosen_;
    std::vector<SaveSlot> slots_;  // as the Load and Save screens show them, read when one opens
    int scroll_ = 0;               // the first row of the list on screen
    std::vector<std::string> profiles_;
    std::map<std::string, int> open_;  // by profile: how many missions of the campaign, 1 if it is not in here
    Image wide_, list_, cursor_;
    Avatar avatar_;
    mutable Image widgets_;  // the widgets of the last frame, over nothing
    DisplayChoice display_;
    bool display_changed_ = false, language_changed_ = false, manual_asked_ = false, credits_asked_ = false;
    Anim anim_;
    bool animated_ = false;
    Font font_, title_;
    bool paused_ = false, can_save_ = false, can_load_ = false;  // paused_: the menu of a mission
    double paused_for_ = 0;                                      // seconds, for the blinking title
    PauseChoice choice_ = PauseChoice::kNone;
    Screen screen_ = Screen::kProfile;
    int selected_profile_ = -1, selected_mission_ = -1, selected_save_ = -1;
    int mouse_x_ = 0, mouse_y_ = 0;
    Id pressed_ = Id::kNone;
    int pressed_row_ = -1;
    SandboxSettings rules_;
    int open_list_ = -1;  // the sandbox rule whose list is open
    bool tutorials_ = true, user_missions_ = false, quit_ = false;
    int started_ = -1;
    bool from_save_ = false;
};

}  // namespace startopia
