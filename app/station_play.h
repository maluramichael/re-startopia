// The station while it is played: keys and mouse move the camera, 24 ticks a second, and the station runs
// its rounds, 6 a second. Pictures come as fast as the screen takes them; between two ticks the camera is blended.
#pragma once
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/archive.h"
#include "core/clock.h"
#include "gfx/frame.h"
#include "gfx/layout.h"
#include "platform/window.h"
#include "world/exterior.h"
#include "world/hand.h"
#include "world/mission_run.h"
#include "world/panel.h"
#include "world/station.h"
#include "world/world.h"

namespace startopia {

struct StationPlay {
    // outside: the station from outside instead of the first segment, as the original shows it from the bio deck.
    // language: the folder of text/ the pause menu reads. number: of the mission. seed: of the floor, else the clock's.
    StationPlay(const std::string& game_dir, int number, bool outside = false, const std::string& language = "English",
                std::optional<uint32_t> seed = std::nullopt);

    // The running mission as a file, and the mission of such a file as it was. What the hand holds (a blueprint, an
    // open floor plan) is not kept: nothing of it has been paid. load() throws if the file is damaged or of another
    // version.
    Bytes save();
    static std::unique_ptr<StationPlay> load(const std::string& game_dir, const Bytes& file,
                                             const std::string& language = "English");

    // The mission behind this one; nothing after the last, or if it cannot be played yet.
    static std::unique_ptr<StationPlay> next_level(const std::string& game_dir, int number,
                                                   const std::string& language = "English");

    // What the camera sees, with the panel and the pointer over it; seconds since the mission began.
    Frame view(double seconds, bool opening);
    // What view() settles before it draws: the panel and the camera the next click is measured against.
    void settle(double seconds);
    const Camera& seen() const { return shown_; }
    const Layout& layout() const { return layout_; }

    // How the window is laid out: set before the mouse and the picture.
    void set_layout(const Layout& layout) {
        layout_ = layout;
        hand.set_layout(layout);
        panel.set_layout(layout);
    }
    // The mouse in window pixels, and what is done with it. The station from outside takes nothing.
    void point(int x, int y) {
        mouse_x_ = x, mouse_y_ = y, pointed_ = true;
        panel.point(layout_.ui_x(x), layout_.ui_y(y));
        hand.point(layout_.scene_x(x), layout_.scene_y(y), layout_.ui_x(x), layout_.ui_y(y));
    }
    void press();
    void release() { panel.release(); }
    void cancel();
    void key(char c);
    // Sound files below the game folder that are due: speech, chimes.
    std::vector<std::string> take_sounds() { return panel.take_sounds(); }

    // Esc: the pause menu opens, and closes again. The mission's clock stands still meanwhile and the station takes
    // nothing but the menu.
    void escape();
    bool paused() const { return paused_ != 0; }
    // What the player chose in the pause menu; take() reads it once.
    enum class Choice { kNone, kSave, kLoad, kRestart, kQuitMission, kNextMission, kQuitGame };
    Choice take() {
        const Choice c = choice_;
        choice_ = Choice::kNone;
        return c;
    }

    // Which of Save and Load the pause menu offers; without this neither.
    void offer_saves(bool save, bool load) { can_save_ = save, can_load_ = load; }

    // Runs the rounds and ticks that are due. Keys and mouse count only while the window is in front.
    void run(Window& window);
    // Time since the mission began, what the animations run on.
    double seconds() const;

    const int mission;
    const uint32_t level_seed;  // the floor is laid with it
    MissionStart start;         // without its crates: the script sets them down
    World world;
    MissionRun script;
    StationScene scene;
    Hand hand;
    MissionPanel panel;
    std::unique_ptr<Exterior> exterior;
    Camera camera;
    int wheel = 0;  // notches turned since the last tick
    // The autopilot's: keys held in place of the keyboard's, and its own clock in place of the computer's.
    std::optional<CameraInput> keys;
    std::optional<double> clock;
    // Back to the computer's clock, going on from where the own one stands.
    void release_clock();

private:
    CameraInput read(Window& window);
    void draw_pause(std::vector<Layer>& out);
    // The pause menu is in the middle of the window.
    Rect pause_rect(int index) const;
    const Image& pause_button(int index, bool pointed);
    void redraw();
    bool offered(int index) const;
    void archive(Archive& a);

    bool can_save_ = false, can_load_ = false;

    int drawn_ = 0;  // the world's revision the scene shows

    long long since_ = clock_now();
    long long paused_ = 0;  // the clock when the pause began, 0: not paused
    long long ticks_ = 0;
    Camera before_;  // the camera one tick ago
    Camera shown_;   // the camera of the last picture
    bool looking_ = false;
    Pointer anchor_ = {};

    Layout layout_;
    int mouse_x_ = 0, mouse_y_ = 0;  // the pointer in window pixels, once there was one
    bool pointed_ = false;
    Choice choice_ = Choice::kNone;
    Font font_;
    std::string pause_text_[6];  // the buttons of the pause menu, top to bottom
    Image dim_, cursor_;
    std::map<int, Image> pause_pictures_;  // by index and look; a renderer may keep them by address
};

}  // namespace startopia
