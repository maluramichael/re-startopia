#include "menu/internal_menu.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include <re/perf.h>

#include "formats/tga.h"
#include "platform/files.h"

namespace startopia {
namespace {

// The menu is laid out on the 640x480 of the game's screens and scaled like them.
constexpr int kWidth = 640, kHeight = 480;
constexpr int kFontCell = 12;

constexpr const char* kSwitch[] = {"0", "1"};
constexpr const char* kWindows[] = {"windowed", "borderless", "fullscreen"};
constexpr const char* kScales[] = {"0", "1", "2", "3", "4", "5", "6"};
constexpr const char* kBorders[] = {"blur", "black"};
constexpr const char* kKeys[] = {"F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12"};
constexpr const char* kStarts[] = {"new", "all"};

std::vector<const char*> pointers(const std::vector<std::string>& words) {
    std::vector<const char*> out;
    out.reserve(words.size());
    for (const std::string& word : words) out.push_back(word.c_str());
    return out;
}

std::string size_word(const std::pair<int, int>& size) {
    return std::to_string(size.first) + "x" + std::to_string(size.second);
}

std::string level_word(int folder) {
    char word[8];
    std::snprintf(word, sizeof(word), "m%02d", folder);
    return word;
}

}  // namespace

std::vector<const char*> renderer_choices() {
#ifdef _WIN32
    return {"auto", "d3d9", "gdi"};
#else
    return {"auto", "gl", "gdi"};
#endif
}

InternalMenu::InternalMenu(const std::string& game_dir, Choices choices,
                           std::function<std::map<std::string, std::string>()> values)
    : values_(std::move(values)), languages_(std::move(choices.languages)), menu_({}, {}) {
    for (const Mission& level : choices.levels) levels_.push_back(level_word(level.folder));
    if (levels_.empty()) levels_.push_back(level_word(1));
    language_count_ = languages_.size();
    if (languages_.empty()) languages_.push_back("English");
    sizes_.push_back("0x0");
    for (const auto& size : choices.sizes) sizes_.push_back(size_word(size));
    level_words_ = pointers(levels_), language_words_ = pointers(languages_), size_words_ = pointers(sizes_);

    labels_ = {{"Picture", "Picture"},
               {"window", "Window"},
               {"windowed", "Window"},
               {"borderless", "Borderless full screen"},
               {"fullscreen", "Full screen"},
               {"resolution", "Resolution"},
               {"0x0", "Automatic"},
               {"ui_scale", "Interface scale"},
               {"integer_scale", "Whole-number scaling"},
               {"borders", "Beside 4:3 pictures"},
               {"blur", "Blurred picture"},
               {"black", "Black"},
               {"renderer", "Renderer"},
               {"master_volume", "Master"},
               {"music_volume", "Music"},
               {"sfx_volume", "Effects"},
               {"voice_volume", "Voices"},
               {"auto", "Automatic"},
               {"d3d9", "Direct3D 9"},
               {"gl", "OpenGL"},
               {"gdi", "Software (GDI)"},
               {"mouse_capture", "Keep the mouse in the window"},
               {"menu_key", "Key of this menu"},
               {"language", "Language"},
               {"skip_intro", "Skip intro films"},
               {"level", "Level"},
               {"start", "At the start"},
               {"new", "As in a new game"},
               {"all", "Everything known, energy full"},
               {"go", "Go there"},
               {"on", "On"},
               {"off", "Off"},
               {re::perf::kLevelKey, "Performance display"},
               {"small", "Small"},
               {"detailed", "Detailed"},
               {re::perf::kCornerKey, "Corner of the display"},
               {"top_left", "Top left"},
               {"top_right", "Top right"},
               {"bottom_left", "Bottom left"},
               {"bottom_right", "Bottom right"}};
    for (int i = 1; i <= 6; ++i) labels_[kScales[i]] = std::string(kScales[i]) + "x";
    labels_[kScales[0]] = "Automatic";
    set_levels(choices.levels);

    using re::menu::Kind;
    const auto row = [&](const char* id, const char* tab, Kind kind, const char* const* names, size_t count, int def) {
        re::menu::Entry e{id, tab, kind};
        // The teleporter's rows say where to, not a setting: they are not loaded.
        if (std::string_view(tab) != "Teleporter") e.section = "", e.key = id;
        e.names = names;
        e.def = def;
        e.max = static_cast<int>(count) - 1;
        e.developer = std::string_view(tab) == "Teleporter";
        entries_.push_back(e);
    };
    const auto choice = [&](const char* id, const char* tab, const auto& words, int def = 0) {
        row(id, tab, Kind::Choice, std::data(words), std::size(words), def);
    };
    const auto toggle = [&](const char* id, const char* tab, int def) { row(id, tab, Kind::Toggle, kSwitch, 2, def); };
    choice("window", "Picture", kWindows);
    choice("resolution", "Picture", size_words_);
    choice("ui_scale", "Picture", kScales);
    toggle("integer_scale", "Picture", 1);
    choice("borders", "Picture", kBorders);
    static const auto renderers = renderer_choices();
    choice("renderer", "Picture", renderers);
    for (const re::menu::Entry& e : re::perf::menu_entries("Picture", "")) entries_.push_back(e);
    // Numbers, not words: "0" and "1" are already labels of the interface scale.
    for (const char* id : {"master_volume", "music_volume", "sfx_volume", "voice_volume"}) {
        row(id, "Sound", Kind::Number, nullptr, 101, 100);  // 0 to 100
        entries_.back().step = 5;
    }
    toggle("mouse_capture", "Controls", 1);
    choice("menu_key", "Controls", kKeys, 9);
    choice("language", "Game", language_words_);
    toggle("skip_intro", "Game", 1);
    choice("level", "Teleporter", level_words_);
    choice("start", "Teleporter", kStarts);
    row("go", "Teleporter", Kind::Action, nullptr, 2, 0);

    re::menu::Hooks hooks;
    hooks.label = [this](std::string_view id) { return label(id); };
    hooks.changed = [this](const char* id, int value) { changed(id, value); };
    hooks.act = [this](const char*) {
        const int folder = std::atoi(level_words_[static_cast<size_t>(menu_.value("level"))] + 1);
        jump_ = Jump{folder, menu_.value("start") == 1};
        menu_.close();
    };
    hooks.hint = [](std::string_view id) -> std::string {
        if (id == re::perf::kLevelKey) return "Ctrl+F11 switches it too.";
        if (id == "renderer" || id == "skip_intro") return "From the next start on.";
        if (id == "language") return "Only from the main menu.";
        if (id == "go") return "Saved games and campaign progress stay as they are.";
        return "";
    };
    menu_ = re::menu::Menu(entries_, std::move(hooks));

    font_ = Font(decode_tga(read_file(game_dir + "/data/JohnTestFont1.tga")), kFontCell);
    cursor_ = decode_tga(read_file(game_dir + "/data/cursors/mouse.tga"));
}

void InternalMenu::set_levels(const std::vector<Mission>& levels) {
    for (const Mission& level : levels) labels_[level_word(level.folder)] = level.title;
}

std::string InternalMenu::label(std::string_view id) const {
    const auto found = labels_.find(id);
    return found == labels_.end() ? std::string(id) : found->second;
}

void InternalMenu::open() {
    const std::map<std::string, std::string> now = values_();
    re::menu::Store store;
    store.read = [&](const char*, const char* key) -> std::optional<std::string> {
        const std::string name = key;
        if (name == "resolution") {
            const auto width = now.find("width"), height = now.find("height");
            if (width == now.end() || height == now.end()) return std::nullopt;
            return width->second + "x" + height->second;
        }
        const auto found = now.find(name);
        if (found == now.end()) return std::nullopt;
        return found->second;
    };
    menu_.load(store);
    pressed_ = -1;
    menu_.open();
}

void InternalMenu::changed(const char* id, int value) {
    for (const re::menu::Entry& e : entries_) {
        if (std::string_view(e.id) != id || !e.key) continue;
        const std::string word = e.names ? e.names[value] : std::to_string(value);
        if (std::string_view(id) != "resolution") {
            changes_.emplace_back(id, word);
            return;
        }
        const size_t x = word.find('x');
        changes_.emplace_back("width", word.substr(0, x));
        changes_.emplace_back("height", word.substr(x + 1));
    }
}

void InternalMenu::set_view(int width, int height, float ui) {
    width_ = width, height_ = height;
    ui_ = ui > 0 ? ui : 1;
}

re::menu::Canvas InternalMenu::canvas(Image* out) const {
    re::menu::Canvas c;
    c.char_h = font_.height();
    c.text_width = [this](const std::string& text) { return font_.width(text); };
    if (!out) return c;
    c.fill = [out](int x, int y, int w, int h, uint32_t argb) {
        // Weighted with its alpha, as the renderers take it.
        const uint32_t alpha = argb >> 24;
        uint32_t colour = alpha << 24;
        for (int shift = 0; shift < 24; shift += 8) colour |= ((argb >> shift & 0xFF) * alpha / 255) << shift;
        for (int py = std::max(0, y); py < std::min(out->h, y + h); ++py)
            for (int px = std::max(0, x); px < std::min(out->w, x + w); ++px)
                out->at(px, py) = over(out->at(px, py), colour);
    };
    c.text = [this, out](int x, int y, const std::string& text, uint32_t argb) {
        font_.draw(*out, text, x, y, argb & 0xFFFFFF);
    };
    return c;
}

re::menu::Style InternalMenu::style() const {
    return {{0, 0, kWidth, kHeight}, 460, font_.height() + 4, 10, 190};
}

re::menu::Hit InternalMenu::hit(int window_x, int window_y) const {
    const float left = (static_cast<float>(width_) - kWidth * ui_) / 2,
                top = (static_cast<float>(height_) - kHeight * ui_) / 2;
    return re::menu::hit(menu_.layout(canvas(nullptr), style()),
                         static_cast<int>(std::floor((static_cast<float>(window_x) - left) / ui_)),
                         static_cast<int>(std::floor((static_cast<float>(window_y) - top) / ui_)));
}

bool InternalMenu::input(const Input& in) {
    using Kind = Input::Kind;
    using Nav = re::menu::Nav;
    if (in.kind == Kind::kMove) mouse_x_ = in.x, mouse_y_ = in.y;
    if (in.kind == Kind::kKeyUp) {
        const bool own = in.key == held_;
        if (own) held_ = 0;
        return own || is_open();
    }
    if (held_ && in.repeat && in.key == held_) return true;
    const bool menu_key = in.kind == Kind::kKey && in.key == key();
    if (!is_open()) {
        if (!menu_key || in.repeat) return false;
        open();
        if (is_open()) held_ = in.key;
        return is_open();
    }
    const int was_key = key();
    switch (in.kind) {
        case Kind::kKey:
            if (menu_key) {
                if (!in.repeat) menu_.close();
            } else if (in.key == keys::kUp) {
                menu_.nav(Nav::Up);
            } else if (in.key == keys::kDown) {
                menu_.nav(Nav::Down);
            } else if (in.key == keys::kLeft) {
                menu_.nav(Nav::Left);
            } else if (in.key == keys::kRight) {
                menu_.nav(Nav::Right);
            } else if (in.key == keys::kPageUp) {
                menu_.nav(Nav::PrevTab);
            } else if (in.key == keys::kPageDown) {
                menu_.nav(Nav::NextTab);
            }
            break;
        case Kind::kEscape:
            if (!in.repeat) menu_.nav(Nav::Back);
            break;
        case Kind::kCancel:
            menu_.close();
            break;
        case Kind::kChar:
            if (in.c == '\r' && !in.repeat) menu_.nav(Nav::Activate);
            break;
        case Kind::kPress:
        case Kind::kRelease: {
            mouse_x_ = in.x, mouse_y_ = in.y;
            const re::menu::Hit at = hit(in.x, in.y);
            const int row = at.area == re::menu::Hit::Area::Row ? at.index : -1;
            if (in.kind == Kind::kPress) {
                if (at.area == re::menu::Hit::Area::Tab) menu_.select(at.index, 0);
                pressed_ = row >= 0 && menu_.select(menu_.tab(), row) ? row : -1;
            } else {
                if (row >= 0 && row == pressed_) menu_.nav(Nav::Activate);
                pressed_ = -1;
            }
            break;
        }
        case Kind::kWheel: {
            const re::menu::Hit at = hit(mouse_x_, mouse_y_);
            if (at.area == re::menu::Hit::Area::Row && menu_.select(menu_.tab(), at.index))
                menu_.nav(in.wheel > 0 ? Nav::Right : Nav::Left);
            break;
        }
        default:
            break;
    }
    // What closed it, and a new key for it, must not act again while held.
    if ((!is_open() && in.key) || key() != was_key) held_ = in.key;
    return true;
}

void InternalMenu::draw(Frame& frame) const {
    if (!is_open()) return;
    picture_ = Image(kWidth, kHeight);
    menu_.draw(canvas(&picture_), style());
    const int w = static_cast<int>(std::lround(kWidth * ui_)), h = static_cast<int>(std::lround(kHeight * ui_));
    frame.layers.push_back({&picture_, {(width_ - w) / 2, (height_ - h) / 2, w, h}});
    frame.layers.push_back({&cursor_,
                            {mouse_x_, mouse_y_, static_cast<int>(std::lround(cursor_.w * ui_)),
                             static_cast<int>(std::lround(cursor_.h * ui_))}});
}

std::string InternalMenu::selected() const {
    const std::vector<std::string> tabs = menu_.tabs();
    const std::vector<const re::menu::Entry*> rows = menu_.rows();
    if (!is_open() || rows.empty()) return "";
    const re::menu::Entry& e = *rows[static_cast<size_t>(menu_.row())];
    return tabs[static_cast<size_t>(menu_.tab())] + "/" + label(e.id) + "=" + menu_.shown(e);
}

}  // namespace startopia
