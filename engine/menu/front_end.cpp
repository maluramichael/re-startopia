#include "menu/front_end.h"

#include <algorithm>
#include <cstdio>
#include <fstream>

#include "formats/dds.h"
#include "formats/text.h"
#include "formats/tga.h"
#include "menu/backdrop.h"

namespace startopia {
namespace {

// Screen positions of the original at 640x480, taken from its code and checked against its pictures.
constexpr Glass kPanel{148.5f, 67.5f, 357.5f, 350.0f};
constexpr Glass kLowPanel{98.5f, 153.5f, 439.0f, 145.0f};
constexpr Rect kProfileList{217, 165, 218, 183}, kMissionList{221, 137, 218, 183}, kNameBox{208, 203, 218, 29};
constexpr int kRowHeight = 14, kListRows = 12, kFontCell = 12, kMaxName = 20;

// Parts of the atlas data/Interface/FrontEnd/32buttons*.tga: idle, pointed at, pressed.
constexpr Rect kWideSprite[3] = {{11, 1, 225, 35}, {11, 37, 225, 35}, {11, 73, 225, 35}};
constexpr Rect kSmallSprite[3] = {{129, 163, 114, 37}, {129, 201, 114, 37}, {10, 217, 114, 37}};
constexpr Rect kBackSprite[3] = {{3, 111, 58, 51}, {129, 111, 58, 51}, {3, 164, 58, 51}};
constexpr Rect kForwardSprite[3] = {{66, 111, 58, 51}, {192, 111, 58, 51}, {66, 164, 58, 51}};
constexpr Rect kBoxSprite{187, 239, 17, 17}, kCrossSprite{205, 239, 17, 17};
constexpr Rect kListSprite{11, 1, 225, 189}, kScrollSprite{238, 4, 15, 182};  // atlas 32buttons-1

constexpr uint32_t kTeal = 0x30C69E, kDimTeal = 0x113C32, kWhite = 0xFFFFFF;

void fill(Image& target, const Rect& r, uint32_t rgb) {
    for (int y = std::max(0, r.y); y < std::min(target.h, r.y + r.h); ++y)
        for (int x = std::max(0, r.x); x < std::min(target.w, r.x + r.w); ++x) target.at(x, y) = 0xFF000000u | rgb;
}

void framed(Image& target, const Rect& r, uint32_t border, uint32_t inside) {
    fill(target, r, border);
    fill(target, {r.x + 1, r.y + 1, r.w - 2, r.h - 2}, inside);
}

}  // namespace

FrontEnd::FrontEnd(const std::string& game_dir, const std::string& language, std::string profile_file)
    : profile_file_(std::move(profile_file)) {
    // Patch1.txt carries the strings the 1.1 patch added.
    for (const char* file : {"/FrontEnd.txt", "/Patch1.txt"})
        for (const TextLine& line : parse_text(read_file(game_dir + "/text/" + language + file)))
            if (!line.key.empty()) texts_[line.section + "." + line.key] = line.value;
    const std::string data = game_dir + "/data/";
    wide_ = decode_dds(read_file(data + "Interface/FrontEnd/32buttons.tga.ddt"));
    list_ = decode_dds(read_file(data + "Interface/FrontEnd/32buttons-1.tga.ddt"));
    cursor_ = decode_tga(read_file(data + "cursors/mouse.tga"));
    font_ = Font(decode_tga(read_file(data + "JohnTestFont1.tga")), kFontCell);
    backdrop_ = render_backdrop(game_dir, kPanel);
    backdrop_low_ = render_backdrop(game_dir, kLowPanel);
    std::ifstream in(profile_file_);
    for (std::string name; std::getline(in, name);)
        if (!name.empty()) profiles_.push_back(name);
}

std::string FrontEnd::text(const std::string& name) const {
    const auto found = texts_.find(name);
    return found == texts_.end() ? name : found->second;
}

std::vector<Mission> FrontEnd::missions() const {
    std::vector<Mission> out;
    for (int i = 0; tutorials_ && i < 5; ++i) out.push_back({text("Missions.TMish" + std::to_string(i)), 30 + i});
    // ponytail: only the first mission is open; winning (M1 step 6) unlocks the next ones in the order of the menu.
    out.push_back({text("Missions.Mish1"), 1});
    return out;
}

std::vector<FrontEnd::Control> FrontEnd::controls() const {
    std::vector<Control> out;
    const auto add = [&](Id id, Look look, Rect hit, const std::string& label, bool enabled, int row) {
        out.push_back({id, look, hit, label, enabled, row});
    };
    const auto wide = [&](Id id, int y, const char* name) {
        add(id, Look::kWide, {217, y, 219, 29}, text(name), true, -1);
    };
    const auto back = [&](Id id, int x, int y) { add(id, Look::kBack, {x, y, 52, 45}, "", true, -1); };
    const auto forward = [&](Id id, int x, int y, bool enabled) {
        add(id, Look::kForward, {x, y, 52, 45}, "", enabled, -1);
    };
    const auto rows = [&](const Rect& list, const std::vector<std::string>& names) {
        for (int i = 0; i < std::min<int>(kListRows, static_cast<int>(names.size())); ++i)
            add(Id::kRow, Look::kRow, {list.x, list.y + 1 + kRowHeight * i, list.w - 21, kRowHeight}, names[i], true,
                i);
    };
    switch (screen_) {
        case Screen::kProfile:
            add(Id::kNew, Look::kSmall, {209, 129, 106, 29}, text("Profile.New"), true, -1);
            add(Id::kDelete, Look::kSmall, {335, 129, 106, 29}, text("Profile.Delete"), selected_profile_ >= 0, -1);
            rows(kProfileList, profiles_);
            back(Id::kBack, 258, 360);
            forward(Id::kForward, 342, 360, selected_profile_ >= 0);
            break;
        case Screen::kNewProfile:
            back(Id::kCancel, 249, 244);
            forward(Id::kOk, 332, 244, !typed_.empty());
            break;
        case Screen::kDeleteProfile:
        case Screen::kQuit:
            wide(Id::kYes, 235, "General.Yes");
            wide(Id::kNo, 270, "General.No");
            break;
        case Screen::kMain:
            wide(Id::kPlayMissions, 130, "Play.Missions");
            wide(Id::kSandbox, 165, "Play.Sandbox");
            wide(Id::kLoad, 200, "Play.Load");
            wide(Id::kMulti, 235, "Play.Multi");
            wide(Id::kOptions, 270, "Play.Options");
            wide(Id::kQuitGame, 305, "General.ExitGame");
            back(Id::kBack, 258, 360);
            break;
        case Screen::kMissions: {
            std::vector<std::string> titles;
            for (const Mission& m : missions()) titles.push_back(m.title);
            rows(kMissionList, titles);
            add(Id::kTutorials, Look::kCheck, {221, 326, 100, 15}, text("Missions.Tutorial"), true, -1);
            add(Id::kUserMissions, Look::kCheck, {221, 346, 130, 15}, text("Missions.UserMission"), true, -1);
            back(Id::kBack, 262, 367);
            forward(Id::kForward, 346, 367, selected_mission_ >= 0);
            break;
        }
    }
    return out;
}

const FrontEnd::Control* FrontEnd::find(const std::vector<Control>& list, int x, int y) const {
    for (const Control& c : list)
        if (c.enabled && c.hit.contains(x, y)) return &c;
    return nullptr;
}

void FrontEnd::move(int x, int y) {
    mouse_x_ = x;
    mouse_y_ = y;
}

void FrontEnd::press(int x, int y) {
    move(x, y);
    const std::vector<Control> list = controls();
    const Control* c = find(list, x, y);
    pressed_ = c ? c->id : Id::kNone;
    pressed_row_ = c ? c->row : -1;
}

Sound FrontEnd::release(int x, int y) {
    move(x, y);
    const std::vector<Control> list = controls();
    const Control* c = find(list, x, y);
    const bool hit = c && c->id == pressed_ && c->row == pressed_row_;
    pressed_ = Id::kNone;
    return hit ? act(c->id, c->row) : Sound::kNone;
}

Sound FrontEnd::act(Id id, int row) {
    switch (id) {
        case Id::kNew:
            typed_.clear();
            screen_ = Screen::kNewProfile;
            return Sound::kStandard;
        case Id::kDelete:
            screen_ = Screen::kDeleteProfile;
            return Sound::kStandard;
        case Id::kRow:
            (screen_ == Screen::kProfile ? selected_profile_ : selected_mission_) = row;
            return Sound::kStandard;
        case Id::kOk:
            add_profile();
            return Sound::kForward;
        case Id::kCancel:
            screen_ = Screen::kProfile;
            return Sound::kBack;
        case Id::kYes:
            if (screen_ == Screen::kQuit) {
                quit_ = true;
                return Sound::kForward;
            }
            profiles_.erase(profiles_.begin() + selected_profile_);
            selected_profile_ = -1;
            save_profiles();
            screen_ = Screen::kProfile;
            return Sound::kForward;
        case Id::kNo:
            screen_ = screen_ == Screen::kQuit ? Screen::kMain : Screen::kProfile;
            return Sound::kBack;
        case Id::kForward:
            if (screen_ == Screen::kProfile) {
                current_ = profiles_[selected_profile_];
                screen_ = Screen::kMain;
            } else {
                started_ = missions()[selected_mission_].folder;
            }
            return Sound::kForward;
        case Id::kBack:
            if (screen_ == Screen::kProfile)
                quit_ = true;
            else
                screen_ = screen_ == Screen::kMissions ? Screen::kMain : Screen::kProfile;
            return Sound::kBack;
        case Id::kPlayMissions:
            selected_mission_ = -1;
            screen_ = Screen::kMissions;
            return Sound::kForward;
        case Id::kQuitGame:
            screen_ = Screen::kQuit;
            return Sound::kStandard;
        case Id::kTutorials:
            tutorials_ = !tutorials_;
            selected_mission_ = -1;
            return Sound::kStandard;
        case Id::kUserMissions:
            user_missions_ = !user_missions_;
            return Sound::kStandard;  // none exist yet
        // ponytail: these lead nowhere yet; sandbox, saves, multiplayer and options are cards of their own.
        case Id::kSandbox:
        case Id::kLoad:
        case Id::kMulti:
        case Id::kOptions:
            return Sound::kStandard;
        case Id::kNone:
            break;
    }
    return Sound::kNone;
}

void FrontEnd::type(char c) {
    if (screen_ != Screen::kNewProfile) return;
    if (c == '\b') {
        if (!typed_.empty()) typed_.pop_back();
    } else if (c == '\r') {
        if (!typed_.empty()) add_profile();
    } else if (static_cast<unsigned char>(c) >= ' ' && c != 127 && typed_.size() < kMaxName) {
        typed_ += c;
    }
}

// An existing name is selected again instead of added twice.
void FrontEnd::add_profile() {
    const auto found = std::find(profiles_.begin(), profiles_.end(), typed_);
    selected_profile_ = static_cast<int>(found - profiles_.begin());
    if (found == profiles_.end()) {
        profiles_.push_back(typed_);
        save_profiles();
    }
    screen_ = Screen::kProfile;
}

void FrontEnd::save_profiles() const {
    if (profile_file_.empty()) return;
    // Written beside and moved over, so a crash leaves either the old or the new list.
    const std::string next = profile_file_ + ".new";
    {
        std::ofstream out(next, std::ios::trunc);
        for (const std::string& name : profiles_) out << name << '\n';
        if (!out) return;
    }
    std::remove(profile_file_.c_str());
    std::rename(next.c_str(), profile_file_.c_str());
}

void FrontEnd::draw(Image& target) const {
    const bool low = screen_ == Screen::kNewProfile;
    target = low ? backdrop_low_ : backdrop_;

    if (screen_ == Screen::kProfile || screen_ == Screen::kMissions) {
        const Rect& list = screen_ == Screen::kProfile ? kProfileList : kMissionList;
        draw_sprite(target, list_, kListSprite, list.x - 3, list.y - 3);
        draw_sprite(target, list_, kScrollSprite, list.x + list.w - 15, list.y);
    }
    if (screen_ == Screen::kNewProfile) {
        framed(target, kNameBox, 0x08897C, 0x091D1C);
        font_.draw(target, typed_ + "|", kNameBox.x + 4, kNameBox.y + 8, kWhite);
    }
    if (screen_ == Screen::kDeleteProfile || screen_ == Screen::kQuit) {
        const std::string question = screen_ == Screen::kQuit ? text("General.Sure") : text("Profile.DeleteConfirm");
        font_.draw(target, question, 327 - font_.width(question) / 2, 190, kWhite);
    }

    for (const Control& c : controls()) {
        const bool over = c.enabled && c.hit.contains(mouse_x_, mouse_y_);
        const int state = over && c.id == pressed_ && c.row == pressed_row_ ? 2 : over ? 1 : 0;
        const int x = c.hit.x - 3, y = c.hit.y - 3, opacity = c.enabled ? 255 : 128;
        const uint32_t colour = c.enabled ? kTeal : kDimTeal;
        switch (c.look) {
            case Look::kWide:
                draw_sprite(target, wide_, kWideSprite[state], x, y, opacity);
                break;
            case Look::kSmall:
                draw_sprite(target, wide_, kSmallSprite[state], x, y, opacity);
                break;
            case Look::kBack:
                draw_sprite(target, wide_, kBackSprite[state], x, y, opacity);
                break;
            case Look::kForward:
                draw_sprite(target, wide_, kForwardSprite[state], x, y, opacity);
                break;
            case Look::kCheck: {
                const bool on = c.id == Id::kTutorials ? tutorials_ : user_missions_;
                draw_sprite(target, wide_, kBoxSprite, c.hit.x - 1, c.hit.y - 1);
                if (on) draw_sprite(target, wide_, kCrossSprite, c.hit.x - 1, c.hit.y - 1);
                font_.draw(target, c.label, c.hit.x + 21, c.hit.y + 1, colour);
                break;
            }
            case Look::kRow:
                if (c.row == (screen_ == Screen::kProfile ? selected_profile_ : selected_mission_))
                    framed(target, c.hit, 0x298F81, 0x22766B);
                font_.draw(target, c.label, c.hit.x + 3, c.hit.y + 1, kWhite);
                break;
        }
        if (c.look == Look::kWide || c.look == Look::kSmall) {
            // The label sits in the middle of the box, which is 6 pixels smaller than the sprite; the small button
            // sits one pixel up and left of its label.
            const int shift = c.look == Look::kSmall ? 1 : 0;
            font_.draw(target, c.label, c.hit.x + shift + (c.hit.w + 1 - font_.width(c.label)) / 2, c.hit.y + shift + 8,
                       colour);
        }
    }
    draw_sprite(target, cursor_, {0, 0, cursor_.w, cursor_.h}, mouse_x_, mouse_y_);
}

}  // namespace startopia
