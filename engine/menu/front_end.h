// The menus from the start to the choice of a mission: profile, main menu, mission selection. No window: input goes in,
// a 640x480 picture and sound names come out, so tests can click through it.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "gfx/canvas.h"

namespace startopia {

constexpr int kScreenWidth = 640, kScreenHeight = 480;

enum class Screen { kProfile, kNewProfile, kDeleteProfile, kMain, kQuit, kMissions };

enum class Sound { kNone, kStandard, kForward, kBack };

struct Mission {
    std::string title;
    int folder = 0;  // missions/<folder>, two digits
};

class FrontEnd {
public:
    // game_dir: the installation. profile_file: one name per line, created when needed; empty keeps them in memory.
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
    void draw(Image& target) const;
    // After a mission was left: the list of missions again.
    void return_to_missions() {
        started_ = -1;
        screen_ = Screen::kMissions;
    }

    Screen screen() const { return screen_; }
    bool quit() const { return quit_; }
    // Folder of the mission the player started, -1 before that.
    int started_mission() const { return started_; }
    const std::vector<std::string>& profiles() const { return profiles_; }
    const std::string& profile() const { return current_; }
    std::vector<Mission> missions() const;
    // Text of FrontEnd.txt, "Section.Key"; the name itself when the file has none.
    std::string text(const std::string& name) const;

private:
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
        kUserMissions
    };
    enum class Look { kWide, kSmall, kBack, kForward, kCheck, kRow };
    struct Control {
        Id id;
        Look look;
        Rect hit;  // on screen; the sprite starts 3 pixels up and left of it
        std::string label;
        bool enabled;
        int row;  // kRow: index in the list
    };

    std::vector<Control> controls() const;
    const Control* find(const std::vector<Control>& list, int x, int y) const;
    Sound act(Id id, int row);
    void add_profile();
    void save_profiles() const;

    std::map<std::string, std::string> texts_;
    std::string profile_file_, current_, typed_;
    std::vector<std::string> profiles_;
    Image wide_, list_, cursor_;
    Image backdrop_, backdrop_list_, backdrop_low_;  // the avatar behind the controls; low: behind the name box
    Font font_;
    Screen screen_ = Screen::kProfile;
    int selected_profile_ = -1, selected_mission_ = -1;
    int mouse_x_ = 0, mouse_y_ = 0;
    Id pressed_ = Id::kNone;
    int pressed_row_ = -1;
    bool tutorials_ = true, user_missions_ = false, quit_ = false;
    int started_ = -1;
};

}  // namespace startopia
