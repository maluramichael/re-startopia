// The menu behind F10, the same in every rebuild (anvil re/menu.h): the settings of the launcher while the game runs,
// and for testers a teleporter into every level. The original has none of this. The teleporter only shows when "cheats"
// is on, which only the launcher or startopia.ini switch. No window here: inputs go in, layers come out.
#pragma once
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <re/menu.h>

#include "gfx/canvas.h"
#include "gfx/frame.h"
#include "menu/front_end.h"
#include "platform/window.h"

namespace startopia {

std::vector<const char*> renderer_choices();

class InternalMenu {
public:
    // Where the teleporter goes. everything: StationPlay::give_everything, else the mission as a new game starts it.
    // There is nothing to take along: no mission gives anything on to the next.
    struct Jump {
        int folder = 0;
        bool everything = false;
    };
    struct Choices {
        std::vector<Mission> levels;             // FrontEnd::levels
        std::vector<std::string> languages;      // installed_languages
        std::vector<std::pair<int, int>> sizes;  // display_sizes
    };
    // values: the words of startopia.ini for what counts now, asked for when the menu opens.
    InternalMenu(const std::string& game_dir, Choices choices,
                 std::function<std::map<std::string, std::string>()> values);
    InternalMenu(const InternalMenu&) = delete;
    InternalMenu& operator=(const InternalMenu&) = delete;

    void set_developer(bool on) { menu_.set_developer(on); }  // shows the teleporter
    void set_in_mission(bool on) { menu_.set_enabled("language", !on && language_count_ > 1); }
    // The titles in another language.
    void set_levels(const std::vector<Mission>& levels);
    // The window's client area and the factor of the interface (Layout::ui).
    void set_view(int width, int height, float ui);

    // True: the input was for this menu, nobody else gets it. That includes the key that opened or closed it until it
    // comes up.
    bool input(const Input& input);
    bool is_open() const { return menu_.is_open(); }
    // Over a frame; nothing while closed. The pictures of the layers stay until the next call.
    void draw(Frame& frame) const;

    // What the player changed, as ini keys and words, once.
    std::vector<std::pair<std::string, std::string>> take_changes() { return std::exchange(changes_, {}); }
    std::optional<Jump> take_jump() { return std::exchange(jump_, std::nullopt); }
    // "Tab/Row=value" of the selected row, for the log and the tests.
    std::string selected() const;

private:
    void open();
    void changed(const char* id, int value);
    int key() const { return keys::kF1 + menu_.value("menu_key"); }
    std::string label(std::string_view id) const;
    re::menu::Canvas canvas(Image* out) const;
    re::menu::Style style() const;
    re::menu::Hit hit(int window_x, int window_y) const;

    std::function<std::map<std::string, std::string>()> values_;
    std::vector<std::string> levels_, languages_, sizes_;  // the words of those rows
    std::vector<const char*> level_words_, language_words_, size_words_;
    std::map<std::string, std::string, std::less<>> labels_;  // by id or word, where it is not shown as it is
    std::vector<re::menu::Entry> entries_;
    std::vector<std::pair<std::string, std::string>> changes_;
    std::optional<Jump> jump_;
    size_t language_count_ = 0;
    Font font_;
    Image cursor_;
    mutable Image picture_;
    int width_ = 640, height_ = 480;
    float ui_ = 1;
    int mouse_x_ = 0, mouse_y_ = 0;  // window pixels
    int held_ = 0;                   // the key that opened or closed the menu, until it comes up: held down it repeats
    int pressed_ = -1;               // the row the left button went down on
    re::menu::Menu menu_;
};

}  // namespace startopia
