#include "menu/front_end.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>

#include "formats/dds.h"
#include "formats/text.h"
#include "formats/tga.h"
#include "menu/backdrop.h"
#include "menu/own_text.h"
#include "platform/files.h"

namespace startopia {
namespace {

// Screen positions of the original at 640x480, taken from its code and checked against its pictures.
constexpr Rect kProfileList{217, 165, 218, 183}, kMissionList{221, 137, 218, 183}, kNameBox{208, 203, 218, 29};
constexpr int kRowHeight = 14, kListRows = 12, kFontCell = 12, kMaxName = 20;
// The sandbox screen, measured in the original's pictures: a line every 21 pixels from y 41, the value's box and the
// bar of a slider beside it.
constexpr int kRuleTop = 41, kRuleStep = 21, kRuleLabel = 135;
constexpr Rect kRuleBox{335, 0, 106, 15}, kRuleBar{449, 0, 106, 15};
// "Paused" over the pause menu (exe 0x6AC3F0): in titlefont1, centred in the top 50 lines, black around white, 2048 ms
// on and 2048 ms off.
constexpr int kTitleCell = 42, kTitleTop = 4;
constexpr double kBlink = 2.048;

// The folders of the campaign's missions in the order of the menu.
constexpr int kCampaign[] = {1, 2, 3, 11, 12, 5, 6, 7, 8, 9};
// ponytail: the engine plays the first three; what is won beyond them is kept, but not listed yet.
constexpr int kPlayable = 3;
constexpr int kTutorialFolder = 30, kTutorialCount = 5;

int number_of(int folder) {
    const auto found = std::find(std::begin(kCampaign), std::end(kCampaign), folder);
    return found == std::end(kCampaign) ? 0 : static_cast<int>(found - std::begin(kCampaign)) + 1;
}

// Parts of the atlas data/Interface/FrontEnd/32buttons*.tga: idle, pointed at, pressed.
constexpr Rect kWideSprite[3] = {{11, 1, 225, 35}, {11, 37, 225, 35}, {11, 73, 225, 35}};
constexpr Rect kSmallSprite[3] = {{129, 163, 114, 37}, {129, 201, 114, 37}, {10, 217, 114, 37}};
constexpr Rect kBackSprite[3] = {{3, 111, 58, 51}, {129, 111, 58, 51}, {3, 164, 58, 51}};
constexpr Rect kForwardSprite[3] = {{66, 111, 58, 51}, {192, 111, 58, 51}, {66, 164, 58, 51}};
constexpr Rect kBoxSprite{187, 239, 17, 17}, kCrossSprite{205, 239, 17, 17};
constexpr Rect kListSprite{11, 1, 225, 189}, kScrollSprite{238, 4, 15, 182};  // atlas 32buttons-1

// The arm of the avatar that holds up a screen: a take of data/Avatar/avatar.SSM.
const char* arm_of(Screen s) {
    return s == Screen::kSandbox                          ? "fullscreenpanel"
           : s == Screen::kMissions || s == Screen::kLoad ? "leftarm1out"
           : s == Screen::kNewProfile || s == Screen::kPauseQuitMission || s == Screen::kPauseQuitGame ? "rightarm2out"
                                                                                                       : "rightarm1out";
}

// Timing of the original's animations, measured from its pictures (docs/architecture.md, Front end).
// The buttons fade 0.07 s each way, the ship plays at half the file's 30 frames a second, the opening takes 0.85 s with
// the buttons in its last quarter second.
constexpr double kFade = 0.07, kIntro = 0.85, kIntroButtons = 0.25, kArmSpeed = 0.5;

// The picture's colours, and with alpha its coverage too, times k (0 to 1): colours premultiplied by alpha fade so.
void dim(Image& image, double k, bool alpha) {
    const uint32_t factor = static_cast<uint32_t>(std::lround(k * 256));
    for (uint32_t& p : image.px) {
        uint32_t out = alpha ? 0 : p & 0xFF000000u;
        for (int shift = 0; shift < (alpha ? 32 : 24); shift += 8) out |= ((p >> shift & 0xFF) * factor / 256) << shift;
        p = out;
    }
}

constexpr uint32_t kTeal = 0x30C69E, kDimTeal = 0x113C32, kWhite = 0xFFFFFF;
constexpr uint32_t kEdge = 0x08897C, kInside = 0x071B18, kList = 0x023D35;  // of the sandbox screen's boxes

void fill(Image& target, const Rect& r, uint32_t rgb) {
    for (int y = std::max(0, r.y); y < std::min(target.h, r.y + r.h); ++y)
        for (int x = std::max(0, r.x); x < std::min(target.w, r.x + r.w); ++x) target.at(x, y) = 0xFF000000u | rgb;
}

void framed(Image& target, const Rect& r, uint32_t border, uint32_t inside) {
    fill(target, r, border);
    fill(target, {r.x + 1, r.y + 1, r.w - 2, r.h - 2}, inside);
}

}  // namespace

int next_mission(int folder) {
    const int number = number_of(folder);
    return number > 0 && number < kPlayable ? kCampaign[number] : 0;
}

bool ends_campaign(int folder) {
    return number_of(folder) == static_cast<int>(std::size(kCampaign));
}

FrontEnd::FrontEnd(const std::string& game_dir, const std::string& language, std::string profile_file)
    : game_dir_(game_dir), profile_file_(std::move(profile_file)), avatar_(game_dir) {
    load_texts(language);
    const std::string data = game_dir + "/data/";
    wide_ = decode_dds(read_file(data + "Interface/FrontEnd/32buttons.tga.ddt"));
    list_ = decode_dds(read_file(data + "Interface/FrontEnd/32buttons-1.tga.ddt"));
    cursor_ = decode_tga(read_file(data + "cursors/mouse.tga"));
    font_ = Font(decode_tga(read_file(data + "JohnTestFont1.tga")), kFontCell);
    title_ = Font(decode_tga(read_file(data + "titlefont1.tga")), kTitleCell);
    std::ifstream in(profile_file_);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t tab = line.find('\t');
        const std::string name = line.substr(0, tab);
        if (name.empty()) continue;
        profiles_.push_back(name);
        const int open = tab == std::string::npos ? 1 : std::atoi(line.c_str() + tab + 1);
        open_[name] = std::max(1, std::min(static_cast<int>(std::size(kCampaign)), open));
    }
}

// Patch1.txt carries the strings the 1.1 patch added; interface.txt has "Paused" and comes only in English. What a
// language lacks stays English.
void FrontEnd::load_texts(const std::string& language) {
    language_ = language;
    texts_.clear();
    for (const std::string& from : {std::string("English"), language})
        for (const char* name : {"FrontEnd.txt", "Patch1.txt", "option.txt", "interface.txt"}) {
            const std::string file = game_dir_ + "/text/" + from + "/" + name;
            if (!path_exists(file)) continue;
            for (const TextLine& line : parse_text(read_file(file)))
                if (!line.key.empty()) texts_[line.section + "." + line.key] = line.value;
        }
}

std::string FrontEnd::text(const std::string& name) const {
    const auto found = texts_.find(name);
    return found == texts_.end() ? name : found->second;
}

std::vector<Mission> FrontEnd::missions() const {
    std::vector<Mission> out;
    for (int i = 0; tutorials_ && i < kTutorialCount; ++i)
        out.push_back({text("Missions.TMish" + std::to_string(i)), kTutorialFolder + i});
    const auto open = open_.find(current_);
    for (int i = 0; i < std::min(kPlayable, open == open_.end() ? 1 : open->second); ++i)
        out.push_back({text("Missions.Mish" + std::to_string(i + 1)), kCampaign[i]});
    return out;
}

void FrontEnd::won(int folder) {
    const int number = number_of(folder);
    if (!number || current_.empty()) return;
    int& open = open_[current_];
    const int next = std::min(static_cast<int>(std::size(kCampaign)), number + 1);
    if (next <= open) return;
    open = next;
    save_profiles();
}

std::string FrontEnd::save_file(int folder) const {
    return save_file(current_, folder);
}

// Beside the list of profiles. Whatever a file system could take amiss in a name is written as its number, capitals
// too: not every one tells them from small letters.
std::string FrontEnd::save_file(const std::string& profile, int folder) const {
    if (profile_file_.empty() || profile.empty()) return "";
    const size_t slash = profile_file_.find_last_of("/\\");
    std::string file = slash == std::string::npos ? "" : profile_file_.substr(0, slash + 1);
    file += "save-";
    char part[24];
    for (const char c : profile) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            file += c;
            continue;
        }
        std::snprintf(part, sizeof(part), "%%%02x", static_cast<unsigned>(static_cast<unsigned char>(c)));
        file += part;
    }
    std::snprintf(part, sizeof(part), "-mission%02d.sav", folder);
    return file + part;
}

std::vector<Mission> FrontEnd::saves() const {
    std::vector<Mission> out;
    for (int i = 0; i < static_cast<int>(std::size(kCampaign)); ++i) {
        const std::string file = save_file(kCampaign[i]);
        if (!file.empty() && path_exists(file))
            out.push_back({text("Missions.Mish" + std::to_string(i + 1)), kCampaign[i]});
    }
    const std::string sandbox = save_file(kSandboxMission);
    if (!sandbox.empty() && path_exists(sandbox)) out.push_back({text("Play.Sandbox"), kSandboxMission});
    return out;
}

int& FrontEnd::selected() {
    return screen_ == Screen::kProfile ? selected_profile_
           : screen_ == Screen::kLoad  ? selected_save_
                                       : selected_mission_;
}

std::vector<FrontEnd::Control> FrontEnd::controls(Screen screen) const {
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
    switch (screen) {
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
        case Screen::kPause:
            add(Id::kSave, Look::kWide, {217, 130, 219, 29}, text("Pause.SaveGame"), can_save_, -1);
            add(Id::kLoad, Look::kWide, {217, 165, 219, 29}, text("Pause.LoadGame"), can_load_, -1);
            wide(Id::kOptions, 200, "Pause.Options");
            wide(Id::kQuitMission, 235, "Pause.ExitMission");
            wide(Id::kQuitGame, 270, "Pause.ExitGame");
            back(Id::kBack, 258, 360);
            break;
        case Screen::kPauseQuitMission:
        case Screen::kPauseQuitGame:
            add(Id::kYes, Look::kSmall, {200, 251, 106, 29}, text("General.Yes"), true, -1);
            add(Id::kNo, Look::kSmall, {333, 251, 106, 29}, text("General.No"), true, -1);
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
        case Screen::kDisplay: {
            const auto own = [&](OwnText id) { return own_text(id, language_); };
            const auto value = [&](Id id, int y, OwnText name, const std::string& now, bool enabled = true) {
                add(id, Look::kWide, {217, y, 219, 29}, own(name) + (now.empty() ? "" : ": " + now), enabled, -1);
            };
            constexpr OwnText kModes[] = {OwnText::kWindowed, OwnText::kBorderless, OwnText::kFullScreen};
            value(Id::kWindowMode, 130, OwnText::kWindow, own(kModes[display_.window]));
            value(Id::kSize, 165, OwnText::kSize,
                  display_.width ? std::to_string(display_.width) + " x " + std::to_string(display_.height)
                                 : own(OwnText::kAuto));
            value(Id::kScale, 200, OwnText::kInterface,
                  display_.ui_scale ? std::to_string(display_.ui_scale) + "x" : own(OwnText::kAuto));
            // A mission keeps the language it was started in, and the credits would take its place.
            value(Id::kLanguage, 235, OwnText::kLanguage, language_name(language_),
                  !paused_ && display_.languages.size() > 1);
            value(Id::kManual, 270, OwnText::kManual, "", display_.manual);
            value(Id::kCredits, 305, OwnText::kCredits, "", !paused_);
            back(Id::kBack, 258, 360);
            break;
        }
        case Screen::kSandbox: {
            for (int i = 0; i < kSandboxRows; ++i) {
                const SandboxRow& rule = sandbox_row(i);
                const size_t at = static_cast<size_t>(i);
                const int y = kRuleTop + kRuleStep * i;
                // ponytail: there are no computer players yet, so none to choose and none to fight.
                const bool there = i != kRowWar && i != kRowAis;
                const std::string value = rule.kind == SandboxRow::Kind::kList
                                              ? rule_text(rule.entries[rules_.choice[at]])
                                              : rule_text(rules_.on[at] ? "On" : "Off");
                add(Id::kRule, Look::kBox, {kRuleBox.x, y, kRuleBox.w, kRuleBox.h}, value, there, i);
                if (rule.kind == SandboxRow::Kind::kSlider)
                    add(Id::kSlider, Look::kBar, {kRuleBar.x, y, kRuleBar.w, kRuleBar.h},
                        std::to_string(rules_.value(i)), true, i);
            }
            back(Id::kBack, 262, 404);
            forward(Id::kForward, 345, 404, true);
            // The open list lies over the rules below it, so it comes last.
            for (int i = 0; open_list_ >= 0 && i < sandbox_row(open_list_).count; ++i)
                add(Id::kEntry, Look::kEntry,
                    {kRuleBox.x + 1, kRuleTop + kRuleStep * open_list_ + 16 + kRowHeight * i, kRuleBox.w - 2,
                     kRowHeight},
                    rule_text(sandbox_row(open_list_).entries[static_cast<size_t>(i)]), true, i);
            break;
        }
        case Screen::kLoad: {
            std::vector<std::string> titles;
            for (const Mission& m : saves()) titles.push_back(m.title);
            rows(kMissionList, titles);
            back(Id::kBack, 262, 367);
            forward(Id::kForward, 346, 367, selected_save_ >= 0 && selected_save_ < static_cast<int>(titles.size()));
            break;
        }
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
    // From the top: what was added last lies over the rest.
    for (auto c = list.rbegin(); c != list.rend(); ++c)
        if (c->enabled && c->hit.contains(x, y)) return &*c;
    return nullptr;
}

void FrontEnd::move(int x, int y) {
    mouse_x_ = x;
    mouse_y_ = y;
}

void FrontEnd::press(int x, int y) {
    move(x, y);
    if (anim_.active) return;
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
    if (!anim_.active && !c && screen_ == Screen::kSandbox) open_list_ = -1;  // a click beside the list closes it
    if (!hit || anim_.active) return Sound::kNone;
    const Screen before = screen_;
    const Sound sound = act(c->id, c->row);
    changed(before);
    return sound;
}

Sound FrontEnd::act(Id id, int row) {
    if (open_list_ >= 0 && id != Id::kEntry) {  // a click beside the list only closes it
        open_list_ = -1;
        return Sound::kNone;
    }
    switch (id) {
        case Id::kNew:
            typed_.clear();
            screen_ = Screen::kNewProfile;
            return Sound::kStandard;
        case Id::kDelete:
            screen_ = Screen::kDeleteProfile;
            return Sound::kStandard;
        case Id::kRow:
            selected() = row;
            return Sound::kStandard;
        case Id::kOk:
            add_profile();
            return Sound::kForward;
        case Id::kCancel:
            screen_ = Screen::kProfile;
            return Sound::kBack;
        case Id::kYes:
            if (screen_ == Screen::kPauseQuitMission || screen_ == Screen::kPauseQuitGame) {
                choice_ = screen_ == Screen::kPauseQuitGame ? PauseChoice::kQuitGame : PauseChoice::kQuitMission;
                return Sound::kForward;
            }
            if (screen_ == Screen::kQuit) {
                quit_ = true;
                return Sound::kForward;
            }
            // Its saved games go with it: a new profile of that name starts anew.
            for (const int folder : kCampaign) {
                const std::string file = save_file(profiles_[selected_profile_], folder);
                if (!file.empty()) std::remove(file.c_str());
            }
            if (const std::string file = save_file(profiles_[selected_profile_], kSandboxMission); !file.empty())
                std::remove(file.c_str());
            open_.erase(profiles_[selected_profile_]);
            profiles_.erase(profiles_.begin() + selected_profile_);
            selected_profile_ = -1;
            save_profiles();
            screen_ = Screen::kProfile;
            return Sound::kForward;
        case Id::kNo:
            screen_ = paused_ ? Screen::kPause : screen_ == Screen::kQuit ? Screen::kMain : Screen::kProfile;
            return Sound::kBack;
        case Id::kForward:
            if (screen_ == Screen::kSandbox) {
                from_save_ = false;
                started_ = kSandboxMission;
            } else if (screen_ == Screen::kProfile) {
                current_ = profiles_[selected_profile_];
                screen_ = Screen::kMain;
            } else {
                from_save_ = screen_ == Screen::kLoad;
                started_ = from_save_ ? saves().at(selected_save_).folder : missions()[selected_mission_].folder;
            }
            return Sound::kForward;
        case Id::kBack:
            if (screen_ == Screen::kPause)
                choice_ = PauseChoice::kResume;
            else if (paused_)
                screen_ = Screen::kPause;
            else if (screen_ == Screen::kProfile)
                quit_ = true;
            else
                screen_ = screen_ == Screen::kMissions || screen_ == Screen::kLoad || screen_ == Screen::kDisplay ||
                                  screen_ == Screen::kSandbox
                              ? Screen::kMain
                              : Screen::kProfile;
            return Sound::kBack;
        case Id::kPlayMissions:
            selected_mission_ = -1;
            screen_ = Screen::kMissions;
            return Sound::kForward;
        case Id::kQuitGame:
            screen_ = paused_ ? Screen::kPauseQuitGame : Screen::kQuit;
            return Sound::kStandard;
        case Id::kQuitMission:
            screen_ = Screen::kPauseQuitMission;
            return Sound::kStandard;
        case Id::kSave:
            choice_ = PauseChoice::kSave;
            return Sound::kStandard;
        case Id::kTutorials:
            tutorials_ = !tutorials_;
            selected_mission_ = -1;
            return Sound::kStandard;
        case Id::kUserMissions:
            user_missions_ = !user_missions_;
            return Sound::kStandard;  // none exist yet
        case Id::kLoad:
            if (paused_) {
                choice_ = PauseChoice::kLoad;
                return Sound::kStandard;
            }
            selected_save_ = -1;
            screen_ = Screen::kLoad;
            return Sound::kForward;
        case Id::kSandbox:
            open_list_ = -1;
            screen_ = Screen::kSandbox;
            return Sound::kForward;
        case Id::kRule:
            if (sandbox_row(row).kind == SandboxRow::Kind::kList)
                open_list_ = row;
            else
                rules_.on[static_cast<size_t>(row)] = !rules_.on[static_cast<size_t>(row)];
            return Sound::kStandard;
        case Id::kSlider: {
            // The bar stands for the whole range: the position under the pointer.
            const int last = sandbox_row(row).count - 1;
            const int at = ((mouse_x_ - kRuleBar.x) * last * 2 + kRuleBar.w - 1) / ((kRuleBar.w - 1) * 2);
            rules_.choice[static_cast<size_t>(row)] = static_cast<uint8_t>(std::max(0, std::min(last, at)));
            return Sound::kStandard;
        }
        case Id::kEntry:
            rules_.choice[static_cast<size_t>(open_list_)] = static_cast<uint8_t>(row);
            open_list_ = -1;
            return Sound::kStandard;
        // ponytail: this leads nowhere yet; multiplayer is a card of its own.
        case Id::kMulti:
            return Sound::kStandard;
        // ponytail: only the display of the original's options, on buttons of our own.
        case Id::kOptions:
            screen_ = Screen::kDisplay;
            return Sound::kForward;
        case Id::kWindowMode:
            display_.window = (display_.window + 1) % 3;
            display_changed_ = true;
            return Sound::kStandard;
        case Id::kSize: {
            // Automatic, then the modes from small to large.
            const std::pair<int, int> now{display_.width, display_.height};
            const auto next = std::upper_bound(display_.sizes.begin(), display_.sizes.end(), now);
            const std::pair<int, int> size = next == display_.sizes.end() ? std::pair<int, int>{0, 0} : *next;
            display_.width = size.first, display_.height = size.second;
            display_changed_ = true;
            return Sound::kStandard;
        }
        case Id::kScale:
            display_.ui_scale = (display_.ui_scale + 1) % 5;
            display_changed_ = true;
            return Sound::kStandard;
        case Id::kLanguage: {
            const std::vector<std::string>& all = display_.languages;
            const auto now = std::find(all.begin(), all.end(), language_);
            load_texts(now == all.end() || now + 1 == all.end() ? all.front() : *(now + 1));
            language_changed_ = true;
            return Sound::kStandard;
        }
        case Id::kManual:
            manual_asked_ = true;
            return Sound::kStandard;
        case Id::kCredits:
            credits_asked_ = true;
            return Sound::kForward;
        case Id::kNone:
            break;
    }
    return Sound::kNone;
}

void FrontEnd::pause(bool can_save, bool can_load) {
    paused_ = true;
    paused_for_ = 0;
    offer_saves(can_save, can_load);
    screen_ = Screen::kPause;
    pressed_ = Id::kNone;
    choice_ = PauseChoice::kNone;
    anim_ = {};
    if (animated_) anim_ = {true, true, screen_, arm_of(screen_), arm_of(screen_), 0};
}

void FrontEnd::escape() {
    if (screen_ == Screen::kPause) {
        choice_ = PauseChoice::kResume;
        return;
    }
    const Screen before = screen_;
    screen_ = Screen::kPause;
    changed(before);
}

void FrontEnd::type(char c) {
    if (screen_ != Screen::kNewProfile || anim_.active) return;
    const Screen before = screen_;
    if (c == '\b') {
        if (!typed_.empty()) typed_.pop_back();
    } else if (c == '\r') {
        if (!typed_.empty()) add_profile();
    } else if (static_cast<unsigned char>(c) >= ' ' && c != 127 && typed_.size() < kMaxName) {
        typed_ += c;
    }
    changed(before);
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
        for (const std::string& name : profiles_) {
            const auto open = open_.find(name);
            out << name << '\t' << (open == open_.end() ? 1 : open->second) << '\n';
        }
        if (!out) return;
    }
    std::remove(profile_file_.c_str());
    std::rename(next.c_str(), profile_file_.c_str());
}

void FrontEnd::set_animated(bool on) {
    animated_ = on;
    anim_ = {};
    if (on) anim_ = {true, true, screen_, arm_of(screen_), arm_of(screen_), 0};
}

// A screen change that the player made: with animation the old screen stays on show while the avatar moves.
void FrontEnd::changed(Screen before) {
    if (!animated_ || before == screen_) return;
    anim_ = {true, false, before, arm_of(before), arm_of(screen_), 0};
}

void FrontEnd::advance(double seconds) {
    paused_for_ += seconds;
    if (!anim_.active) return;
    anim_.t += seconds;
    const double end =
        anim_.intro ? kIntro
                    : kFade * 2 + (anim_.from == anim_.to
                                       ? 0
                                       : (avatar_.frames(anim_.from + "toopen") + avatar_.frames("opento" + anim_.to)) /
                                             (avatar_.rate() * kArmSpeed));
    if (anim_.t >= end) anim_ = {};
}

Frame FrontEnd::frame(const Layout& layout) const {
    // What the picture is made of right now: the avatar, which screen's widgets over it, how strongly, and a fade
    // from black.
    double widgets = 1, black = 1, take_frame = 0;
    Screen screen = screen_;
    std::string take = arm_of(screen_);
    if (anim_.active && anim_.intro) {
        take = anim_.to;
        black = std::pow(std::min(1.0, anim_.t / kIntro), 1.5);
        widgets = std::min(1.0, std::max(0.0, (anim_.t - (kIntro - kIntroButtons)) / kIntroButtons));
    } else if (anim_.active) {
        const double rate = avatar_.rate() * kArmSpeed;
        const int open = anim_.from == anim_.to ? 0 : avatar_.frames(anim_.from + "toopen");
        const int close = anim_.from == anim_.to ? 0 : avatar_.frames("opento" + anim_.to);
        const double t = anim_.t - kFade;  // since the widgets were gone
        if (t < 0) {
            take = anim_.from;
            screen = anim_.shown;
            widgets = 1 + t / kFade;
        } else if (t * rate < open) {
            take = anim_.from + "toopen", take_frame = t * rate;
            widgets = 0;
        } else if (t * rate < open + close) {
            take = "opento" + anim_.to, take_frame = t * rate - open;
            widgets = 0;
        } else {
            take = anim_.to;
            widgets = std::min(1.0, (t * rate - open - close) / (rate * kFade));
        }
    }

    Frame out;
    out.scale = layout.scale, out.x = layout.x, out.y = layout.y;
    const float left = -layout.x / layout.scale, top = -layout.y / layout.scale;
    out.triangles = avatar_.scene(take, take_frame, left, top, left + layout.width / layout.scale,
                                  top + layout.height / layout.scale);
    if (black < 1)
        for (Triangle& t : out.triangles)
            for (RasterVertex& v : t.v)
                for (float& c : v.light) c *= static_cast<float>(black);
    widgets_ = Image(kScreenWidth, kScreenHeight);
    const bool title = paused_ && std::fmod(paused_for_, 2 * kBlink) < kBlink;
    if (widgets > 0) {
        draw_widgets(widgets_, screen);
        if (widgets < 1) dim(widgets_, widgets, true);
    }
    // The title stays while the ship moves from one screen to the next.
    if (title) draw_title(widgets_);
    if (widgets > 0 || title) {
        if (black < 1) dim(widgets_, black, false);
        out.layers.push_back({&widgets_, layout.design()});
    }
    // The pointer lies where the mouse is, also beside the 640x480 of the widgets.
    const re::ViewRect cursor{static_cast<int>(std::lround(layout.x + mouse_x_ * layout.scale)),
                              static_cast<int>(std::lround(layout.y + mouse_y_ * layout.scale)),
                              static_cast<int>(std::lround(cursor_.w * layout.ui)),
                              static_cast<int>(std::lround(cursor_.h * layout.ui))};
    out.layers.push_back({&cursor_, cursor});
    return out;
}

void FrontEnd::draw(Image& target) const {
    target = Image(kScreenWidth, kScreenHeight);
    compose(frame(Layout()), target);
}

void FrontEnd::draw_title(Image& target) const {
    const std::string title = text("Interface.Paused");
    const int x = (kScreenWidth - title_.width(title)) / 2 + 1;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) title_.draw(target, title, x + dx, kTitleTop + dy, 0);
    title_.draw(target, title, x, kTitleTop, kWhite);
}

std::string FrontEnd::rule_text(const std::string& key) const {
    // The 1.1 patch's rules are in Patch1.txt.
    const std::string name = "OPTION." + key;
    return texts_.count(name) ? text(name) : text("Patch1." + key);
}

void FrontEnd::draw_box(Image& target, const Rect& r, const std::string& value, uint32_t colour, bool list) const {
    framed(target, r, kEdge, kInside);
    const int room = r.w - (list ? 18 : 0);
    font_.draw(target, value, r.x + (room + 1 - font_.width(value)) / 2, r.y + 2, colour);
    for (int i = 0; list && i < 7; ++i) fill(target, {r.x + r.w - 18 + i, r.y + 4 + i, 14 - 2 * i, 1}, kEdge);
}

void FrontEnd::draw_rules(Image& target) const {
    for (int i = 0; i < kSandboxRows; ++i)
        font_.draw(target, rule_text(sandbox_row(i).text), kRuleLabel, kRuleTop + kRuleStep * i + 2, kTeal);
}

void FrontEnd::draw_widgets(Image& target, Screen screen) const {
    if (screen == Screen::kProfile || screen == Screen::kMissions || screen == Screen::kLoad) {
        const Rect& list = screen == Screen::kProfile ? kProfileList : kMissionList;
        draw_sprite(target, list_, kListSprite, list.x - 3, list.y - 3);
        draw_sprite(target, list_, kScrollSprite, list.x + list.w - 15, list.y);
    }
    if (screen == Screen::kNewProfile) {
        framed(target, kNameBox, 0x08897C, 0x091D1C);
        font_.draw(target, typed_ + "|", kNameBox.x + 4, kNameBox.y + 8, kWhite);
    }
    if (screen == Screen::kDeleteProfile || screen == Screen::kQuit) {
        const std::string question = screen == Screen::kQuit ? text("General.Sure") : text("Profile.DeleteConfirm");
        font_.draw(target, question, 327 - font_.width(question) / 2, 190, kWhite);
    }
    if (screen == Screen::kPauseQuitMission || screen == Screen::kPauseQuitGame) {
        const std::string question =
            screen == Screen::kPauseQuitGame ? text("General.Sure") : text("General.SureYouWantToLeave");
        font_.draw(target, question, 322 - font_.width(question) / 2, 206, kWhite);
    }

    if (screen == Screen::kSandbox) draw_rules(target);
    for (const Control& c : controls(screen)) {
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
            case Look::kBox:
            case Look::kBar:
                draw_box(target, c.hit, c.label, colour,
                         c.look == Look::kBox && sandbox_row(c.row).kind == SandboxRow::Kind::kList);
                if (c.look == Look::kBar) {  // the marks above and below the bar
                    const int at = c.hit.x + rules_.choice[static_cast<size_t>(c.row)] * (c.hit.w - 1) /
                                                 (sandbox_row(c.row).count - 1);
                    const int centre = std::max(c.hit.x + 3, std::min(c.hit.x + c.hit.w - 4, at));
                    const int bottom = c.hit.y + c.hit.h - 1;
                    for (const auto& [dy, half] : {std::pair<int, int>{-2, 3}, {-1, 3}, {1, 1}, {2, 0}}) {
                        fill(target, {centre - half, c.hit.y + dy, 2 * half + 1, 1}, kEdge);
                        fill(target, {centre - half, bottom - dy, 2 * half + 1, 1}, kEdge);
                    }
                }
                break;
            case Look::kEntry:
                if (c.row == 0)
                    framed(target,
                           {c.hit.x - 1, c.hit.y - 1, kRuleBox.w, sandbox_row(open_list_).count * kRowHeight + 2},
                           kEdge, kList);
                if (over) fill(target, c.hit, kEdge);
                font_.draw(target, c.label, c.hit.x + 3, c.hit.y + 1, colour);
                break;
            case Look::kRow:
                if (c.row == (screen == Screen::kProfile ? selected_profile_
                              : screen == Screen::kLoad  ? selected_save_
                                                         : selected_mission_))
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
}

}  // namespace startopia
