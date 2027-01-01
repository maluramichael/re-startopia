#include "world/panel.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>

#include "core/bytes.h"
#include "formats/dds.h"
#include "formats/text.h"
#include "formats/tga.h"
#include "platform/files.h"
#include "world/script.h"
#include "world/station.h"

namespace startopia {
namespace {

// Positions inside the art are pixels of the original's pictures; the places on screen are those of the original at
// 1280x720, kept to the same corner or middle in every window.
constexpr int kFontCell = 12;
constexpr uint32_t kCyan = 0x30E0C0, kYellow = 0xF8E030, kGreen = 0x30F030, kWhite = 0xF0F0F0;
constexpr uint32_t kBar = 0x00FF00, kLabel = 0x31C79F;
constexpr int kTextLines = 15, kLineHeight = 11, kTextWidth = 196;
constexpr double kCharsPerSecond = 40;

void fill(Image& target, const Rect& r, uint32_t pixel) {
    for (int y = std::max(0, r.y); y < std::min(target.h, r.y + r.h); ++y)
        for (int x = std::max(0, r.x); x < std::min(target.w, r.x + r.w); ++x) target.at(x, y) = pixel;
}

void centred(const Font& font, Image& target, const std::string& text, int middle, int y, uint32_t rgb) {
    font.draw(target, text, middle - font.width(text) / 2, y, rgb);
}

// The key of a message's words and their sound: "lev01_task01" is task01 of lev01.
std::pair<std::string, std::string> split(const std::string& key) {
    const size_t at = key.find('_');
    if (at == std::string::npos) return {"", key};
    return {key.substr(0, at), key.substr(at + 1)};
}

// The map of the station: a ring for each deck, the sub deck outermost, sixteen segments clockwise with the first at
// the top. Its middle, its half axes and how much of them the hole in the middle takes are the original's
// (OSD_MAP_CENTRE_X and the others, the exe, 0x5F3337 to 0x5F3477).
constexpr float kMapX = 59.3f, kMapY = 51.2f, kMapWide = 47.2f, kMapHigh = 46.7f, kMapInner = 0.33264f;
constexpr int kMapPanel = 107, kMapPanelHigh = 103, kMapSegments = 16;
constexpr float kSector = 0.39269908f;

struct MapPoint {
    float segment;  // 0 to 16
    float deck;     // 0 at the outer edge, 1 at the hole
};

MapPoint map_point(float x, float y) {
    const float across = (x - kMapX) / kMapWide, up = (kMapY - y) / kMapHigh;
    const float segment = std::atan2(across, up) / kSector + 0.5f;
    return {segment < 0 ? segment + kMapSegments : segment,
            (1 - std::sqrt(across * across + up * up)) / (1 - kMapInner)};
}

}  // namespace

const char* cargo_icon(const std::string& type, const std::string& content) {
    if (type == kBeamedScuzzer) return content == kPoliceScutter ? "32scuz_security" : "32scuz_feet";
    if (type == kDeadBody) return "32dead_body";
    if (type == kBeamedPiece) return "32furniture";
    if (type == "hard_plan_crate") return "32cargo_hardplan";
    if (type == "scutter_crate") return "32cargo_scuzzer";
    if (type == "technology_crate") return "32cargo_technology";
    if (type == "furniture_plan_crate") return "32cargo_furnitureplan";
    if (type == "medical_supply_crate") return "32cargo_medical_supply";
    if (type == "food_supply_crate") return "32cargo_food";
    if (type == "industrial_crate") return "32cargo_industrial";
    if (type == "hardware_crate") return "32cargo_hardware";
    if (type == "luxury_item_crate") return "32cargo_luxury_item";
    if (type == "ore_crate") return "32cargo_ore";
    if (type == "black_market_goods_crate") return "32cargo_black_market_goods";
    if (type == "alien_artifact_crate") return "32cargo_alien_artifact";
    if (type == "damaged_goods_crate") return "32cargo_damaged_goods";
    return "32cargo_litter";
}

std::string race_picture(const std::string& race) {
    return race == "salt_hog"                          ? "salthog"
           : race == "zedem_monk" || race == kPenitent ? "zedem"
           : race == "siren"                           ? "sirenf"
           : race == "male_siren"                      ? "sirenm"
           : race == "turakken"                        ? "turraken"
           : race == "gem_slug"                        ? "gemslug"
                                                       : race;
}

std::string race_text(const std::string& race) {
    return race == "salt_hog"     ? "Salthog"
           : race == "zedem_monk" ? "zedem"
           : race == kPenitent    ? "penancesuit"
           : race == "male_siren" ? "malesiren"
           : race == "turakken"   ? "scientist"
           : race == "gem_slug"   ? "gemslug"
                                  : race;
}

Rect alien_window(int ui_width) {
    return {std::min(ui_width * 55 / 100, ui_width - 300), 8, 256, 454};
}

Texts::Texts(std::string game_dir, const std::string& language) : dir_(std::move(game_dir)), language_(language) {}

const std::map<std::string, std::string>& Texts::file(const std::string& name) {
    const auto found = files_.find(name);
    if (found != files_.end()) return found->second;
    std::map<std::string, std::string>& out = files_[name];
    // Only English brings every file, and a file of another language may lack a text: the first one found counts.
    for (const std::string& language : {language_, std::string("English")}) {
        const std::string path = dir_ + "/text/" + language + "/" + name;
        if (!path_exists(path)) continue;
        for (const TextLine& line : parse_text(read_file(path)))
            if (!line.key.empty()) out.emplace(lower(line.key), line.value);
    }
    return out;
}

std::string Texts::get(const std::string& key) {
    const auto [prefix, rest] = split(lower(key));
    // The patch's file is "Patch1.txt" in English and "patch1.txt" in the other languages.
    const auto& texts = file(prefix == "general"                                 ? "GeneralMessages.txt"
                             : prefix == "patch1" && !file("Patch1.txt").empty() ? "Patch1.txt"
                                                                                 : prefix + ".txt");
    const auto found = texts.find(rest);
    return found == texts.end() ? "" : found->second;
}

std::string Texts::interface_text(const std::string& key) {
    const auto& texts = file("interface.txt");
    const auto found = texts.find(lower(key));
    return found == texts.end() ? key : found->second;
}

std::string Texts::tech_title(const std::string& tech) {
    if (tech.empty()) return tech;
    const char* droid = tech == "scutter_level1"   ? "Scutter"
                        : tech == "scutter_level2" ? "WheelScutter"
                        : tech == "scutter_level3" ? "HoverScutter"
                                                   : nullptr;
    const std::string key = droid ? droid : text_key(engine_tech(tech));
    for (const std::string& k : {key, key + "Crate", text_key(tech)}) {
        std::string text = interface_text(k);
        if (text != k) return text;
    }
    // Without one in interface.txt: its own name, spelled out.
    std::string out = tech;
    std::replace(out.begin(), out.end(), '_', ' ');
    return out;
}

MissionPanel::MissionPanel(const std::string& game_dir, const std::string& language)
    : dir_(game_dir), language_(language), texts_(game_dir, language) {
    font_ = Font(decode_tga(read_file(game_dir + "/data/JohnTestFont1.tga")), kFontCell);
}

Image& MissionPanel::art(const std::string& file) {
    const auto found = art_.find(file);
    if (found != art_.end()) return found->second;
    const std::string path = dir_ + "/data/" + file;
    const Bytes bytes = read_file(path);
    return art_[file] = path.back() == 't' ? decode_dds(bytes) : decode_tga(bytes);
}

template <class Draw>
const Image& MissionPanel::element(const std::string& name, const std::string& key, int w, int h, Draw draw) {
    Cached& cached = elements_[name];
    if (cached.image.px.empty() || cached.key != key) {
        cached.key = key;
        cached.image = Image(w, h);
        draw(cached.image);
    }
    return cached.image;
}

void MissionPanel::add(std::vector<Layer>& out, const Rect& r, const Image& image) const {
    out.push_back({&image, ui_.place(r)});
}

std::vector<std::string> MissionPanel::wrap(const std::string& text, int width) const {
    std::vector<std::string> lines{""};
    std::string word;
    const auto put = [&] {
        if (word.empty()) return;
        const std::string longer = lines.back().empty() ? word : lines.back() + " " + word;
        if (!lines.back().empty() && font_.width(longer) > width)
            lines.push_back(word);
        else
            lines.back() = longer;
        word.clear();
    };
    for (const char c : text) {
        if (c == ' ' || c == '\t' || c == '\n') {
            put();
            if (c == '\n') lines.push_back("");
        } else if (c != '\r') {
            word += c;
        }
    }
    put();
    return lines;
}

// The original's: centred, TUTORIAL_AWAY_FROM_TOP (0.175 of the screen) down to its middle, 766 x 215 at 1280x720.
Rect MissionPanel::tutorial_window() const {
    const int w = ui_.ui_width * 3 / 5, h = ui_.ui_height * 3 / 10;
    return {(ui_.ui_width - w) / 2, ui_.ui_height * 175 / 1000 - h / 2, w, h};
}

Rect MissionPanel::message_window() const {
    return {ui_.ui_width * 41 / 100 - 128, (ui_.ui_height - 256) / 2, 256, 256};
}

Rect MissionPanel::tick_button() const {
    const Rect w = message_window();
    return {w.x + 166, w.y + 209, 25, 25};
}

Rect MissionPanel::cross_button() const {
    const Rect w = message_window();
    return {w.x + 199, w.y + 209, 25, 25};
}

Rect MissionPanel::v_button() const {
    return {0, ui_.ui_height - 53, 32, 32};
}

Rect MissionPanel::trade_window() const {
    return {(ui_.ui_width - 256) / 2, (ui_.ui_height - 256) / 2, 256, 256};
}

Rect MissionPanel::trade_item(size_t item) const {
    const Rect w = trade_window();
    return {w.x + 22, w.y + 21 + 41 * static_cast<int>(item % kTradeRows), 34, 34};
}

Rect MissionPanel::trade_pages() const {
    const Rect w = trade_window();
    return {w.x + 102, w.y + 226, 48, 20};
}

Rect MissionPanel::sell_item(size_t item) const {
    Rect r = trade_item(item);
    r.x += 179;
    return r;
}

Rect MissionPanel::end_button(int index) const {
    const Rect screen{(ui_.ui_width - kScreenWidth) / 2, (ui_.ui_height - kScreenHeight) / 2, 0, 0};
    return index == 0 ? Rect{screen.x + 480, screen.y + 204, 150, 25} : Rect{screen.x + 494, screen.y + 238, 146, 25};
}

bool MissionPanel::press(World& world, MissionRun& script, int x, int y) {
    if (end_shown_) {
        press_end(script, x, y);
        return true;
    }
    const std::optional<Trade>& trade = script.trade();
    if (trade && trade->open && trade_window().contains(x, y)) {
        press_trade(world, script, *trade, x, y);
        return true;
    }
    const Message* m = script.shown();
    if (m && message_window().contains(x, y)) {
        press_message(world, script, x, y);
        return true;
    }
    // The column of the V button: what was closed comes back.
    const Rect column{0, ui_.ui_height - 86, 32, 86};
    if (column.contains(x, y)) {
        script.reopen();
        return true;
    }
    if (trade && !trade->open && Rect{0, ui_.ui_height - 119, 32, 33}.contains(x, y) && !m) {
        script.open_trade();
        return true;
    }
    if (camera_deck_ == Deck::kBio && press_brush(script, x, y)) return true;
    if (camera_button().contains(x, y)) controls_ = !controls_;
    if (alien_button().contains(x, y)) {
        aliens_ = true;
        sounds_.push_back("data/sfx/hi/sfx/panel/osd/peepmanagement.TFA");
    }
    if (map_button().contains(x, y)) {
        map_ = !map_;
        sounds_.push_back("data/sfx/hi/sfx/panel/osd/toggleradar.TFA");
        return true;
    }
    for (const Deck deck : {Deck::kSub, Deck::kMid, Deck::kBio})
        if (deck_button(static_cast<int>(deck) + 1).contains(x, y)) {
            deck_ = deck;
            sounds_.push_back("data/sfx/hi/sfx/panel/osd/changedeck1.TFA");
        }
    if (controls_ && camera_ball().contains(x, y)) held_ = Hold::kBall;
    if (controls_ && camera_slider().contains(x, y)) held_ = Hold::kSlider;
    if (over_hud(x, y)) return true;
    if (!map_ || !Rect{0, 0, kMapPanel, kMapPanelHigh}.contains(x, y)) return false;
    const MapPoint at = map_point(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
    const int own = world.segment_numbered(static_cast<int>(at.segment));
    const Deck clicked = at.deck < 1.0f / 3 ? Deck::kSub : Deck::kMid;
    if (at.deck >= 0 && at.deck < 2.0f / 3 && world.span(clicked).has(own)) {
        segment_ = own;
        deck_ = clicked;
    }
    return true;
}

void MissionPanel::press_end(const MissionRun& script, int x, int y) {
    for (int i = 0; i < 2; ++i) {
        if (!end_button(i).contains(x, y)) continue;
        end_shown_ = false, end_dismissed_ = true;
        // A sandbox has no next level.
        end_ = won_ ? (i == 0             ? End::kNone
                       : script.sandbox() ? End::kQuit
                                          : End::kNextLevel)
                    : (i == 0 ? End::kReplay : End::kQuit);
    }
}

void MissionPanel::press_trade(World& world, MissionRun& script, const Trade& trade, int x, int y) {
    for (size_t i = page_ * kTradeRows; i < std::min(trade.goods.size(), (page_ + 1) * kTradeRows); ++i) {
        const bool buys = trade_item(i).contains(x, y);
        if (!buys && !sell_item(i).contains(x, y)) continue;
        if (buys ? script.buy(world, i) : script.sell(world, i))
            sounds_.push_back("data/sfx/hi/sfx/panel/general/confirm.TFA");
        return;
    }
    if (trade.goods.size() > kTradeRows && trade_pages().contains(x, y)) {
        const Rect arrows = trade_pages();
        if (x >= arrows.x + arrows.w / 2)
            page_ += (page_ + 1) * kTradeRows < trade.goods.size() ? 1 : 0;
        else if (page_ > 0)
            --page_;
    } else if (y >= trade_window().y + 215) {
        script.close_trade();
    }
}

void MissionPanel::press_message(World& world, MissionRun& script, int x, int y) {
    if (tick_button().contains(x, y)) {
        script.tick(world);
    } else if (cross_button().contains(x, y)) {
        script.cross(world);
    } else {
        // The up and down arrows of a long text.
        const Rect w = message_window();
        if (Rect{w.x + 101, w.y + 209, 25, 25}.contains(x, y)) ++scrolled_;
        if (Rect{w.x + 133, w.y + 209, 25, 25}.contains(x, y)) scrolled_ = std::max(0, scrolled_ - 1);
    }
}

bool MissionPanel::press_brush(MissionRun& script, int x, int y) {
    for (int i = 0; i < static_cast<int>(std::size(kBrushWidgets)); ++i) {
        if (!brush_button(i).contains(x, y)) continue;
        // The tools, the lock, the sizes (the exe, commands 6 to 14 of 0x532EA0).
        if (i < 4)
            brush_.tool = static_cast<BioBrush::Tool>(i);
        else if (i == 4)
            brush_.tool.reset();
        else
            brush_.size = i - 5;
        if (i != 4) sounds_.push_back("data/sfx/hi/sfx/panel/osd/" + std::string(kBrushWidgets[i] + 3) + ".TFA");
        script.did(kBrushWidgets[i]);
        return true;
    }
    return false;
}

int MissionPanel::slide() const {
    const Rect r = camera_slider();
    const int off = y_ - (r.y + r.h / 2);
    return std::abs(off) < 3 ? 0 : off < 0 ? 1 : -1;
}

Rect MissionPanel::deck_button(int deck) const {
    return {hud_x() + 17 + 19 * (deck - 1), 36 + hud_shift(), 17, 18};
}

Rect MissionPanel::camera_button() const {
    return {hud_x() + 17, 58 + hud_shift(), 25, 19};
}

Rect MissionPanel::alien_button() const {
    return {hud_x() + 46, 58 + hud_shift(), 25, 19};
}

Rect MissionPanel::camera_ball() const {
    return {hud_x() + 20, 35, 34, 34};
}

Rect MissionPanel::camera_slider() const {
    return {hud_x() + 59, 37, 10, 31};
}

Rect MissionPanel::map_button() const {
    return {2, 83, 9, 9};
}

// The exe's widgets (0x52FAB0), eight pixels up while the drawer is in; the tools come out below them.
Rect MissionPanel::brush_button(int widget) const {
    const int x = hud_x(), y = hud_shift();
    if (widget < 4) return {x + 8 + 19 * widget, y + 101, 17, 13};
    if (widget == 4) return {x + 40, y + 81, 9, 11};
    return {x + 12 + 19 * (widget - 5), y + 94, 9, 5};
}

std::optional<Rect> MissionPanel::widget(const std::string& name) const {
    if (name == "osdpeepmanagement") return alien_button();
    for (int i = 0; camera_deck_ == Deck::kBio && i < static_cast<int>(std::size(kBrushWidgets)); ++i)
        if (name == kBrushWidgets[i]) return brush_button(i);
    return std::nullopt;
}

bool MissionPanel::over_hud(int x, int y) const {
    const int high = camera_deck_ == Deck::kBio ? 114 : 109;
    return Rect{hud_x(), 0, 86, high + hud_shift()}.contains(x, y);
}

std::array<int, 2> MissionPanel::on_map(int segment) const {
    const float angle = static_cast<float>(segment) * kSector, middle = 1 - (1 - kMapInner) / 6;
    return {static_cast<int>(std::lround(kMapX + kMapWide * middle * std::sin(angle))),
            static_cast<int>(std::lround(kMapY - kMapHigh * middle * std::cos(angle)))};
}

std::optional<int> MissionPanel::take_segment() {
    const std::optional<int> out = segment_;
    segment_.reset();
    return out;
}

std::optional<Deck> MissionPanel::take_deck() {
    const std::optional<Deck> out = deck_;
    deck_.reset();
    return out;
}

bool MissionPanel::take_alien_button() {
    const bool out = aliens_;
    aliens_ = false;
    return out;
}

std::string MissionPanel::hint() const {
    if (end_shown_) return "";
    if (map_button().contains(x_, y_)) return "OSDtoggleradar";
    if (alien_button().contains(x_, y_)) return "OSDpeepmanagement";
    for (int i = 0; camera_deck_ == Deck::kBio && i < static_cast<int>(std::size(kBrushWidgets)); ++i)
        if (brush_button(i).contains(x_, y_)) return kBrushWidgets[i];
    return "";
}

bool MissionPanel::cancel(MissionRun& script, int x, int y) {
    if (script.tutorial() && !end_shown_ && tutorial_window().contains(x, y)) {
        script.dismiss_tutorial();
        return true;
    }
    const std::optional<Trade>& trade = script.trade();
    if (!trade || !trade->open) return false;
    script.close_trade();
    return true;
}

void MissionPanel::update(const MissionRun& script, double seconds) {
    now_ = seconds;
    if (note_until_ < 0) note_until_ = seconds + 10;
    for (const Message& m : script.messages())
        if (m.number > listed_) {
            listed_ = m.number;
            sounds_.push_back("data/sfx/hi/sfx/panel/newmessage.TFA");
        }
    const Message* m = script.shown();
    if (m && m->number != spoken_) {
        spoken_ = m->number;
        since_ = seconds;
        scrolled_ = 0;
        for (const std::string& key : m->keys) {
            const auto [prefix, rest] = split(key);
            // Some releases bring the texts of a language but not its speech.
            const std::string file = "/" + prefix + "/" + rest + ".TFA", own = "data/Speech/" + language_ + file;
            sounds_.push_back(path_exists(dir_ + "/" + own) ? own : "data/Speech/English" + file);
        }
    }
    typed_ = static_cast<int>((seconds - since_) * kCharsPerSecond);
    if (script.result() != MissionRun::Result::kRunning && !end_shown_ && !end_dismissed_) {
        end_shown_ = true;
        won_ = script.result() == MissionRun::Result::kWon;
        sounds_.push_back(won_ ? "data/sfx/hi/sfx/system/winner1.TFA" : "data/sfx/hi/sfx/system/levellose.TFA");
    }
}

void MissionPanel::note(const std::string& key, const std::array<int, 2>& numbers) {
    note(key);
    for (const int number : numbers)
        if (const size_t at = note_.find("%d"); at != std::string::npos) note_.replace(at, 2, std::to_string(number));
}

void MissionPanel::say(const std::string& key) {
    note(key);
    const auto [prefix, rest] = split(lower(key));
    const std::string file = "/" + prefix + "/" + rest + ".TFA", own = "data/Speech/" + language_ + file;
    sounds_.push_back(path_exists(dir_ + "/" + own) ? own : "data/Speech/English" + file);
}

std::vector<std::string> MissionPanel::take_sounds() {
    std::vector<std::string> out;
    out.swap(sounds_);
    return out;
}

MissionPanel::End MissionPanel::take_end() {
    const End out = end_;
    end_ = End::kNone;
    return out;
}

void MissionPanel::draw(const World& world, const MissionRun& script, std::vector<Layer>& out) {
    if (end_shown_) {
        draw_end(script, out);
        return;
    }
    if (map_) draw_map(world, out);
    draw_hud(world, out);
    draw_counters(world, script, out);
    draw_goals(world, script, out);
    draw_column(script, out);
    draw_tutorial(script, out);
    draw_message(script, out);
    draw_trade(world, script, out);
    draw_note(out);
}

// The original's (exe 0x56AD40): 500 x 30 in the middle above the bottom edge, its colours read from its picture.
void MissionPanel::draw_note(std::vector<Layer>& out) {
    if (note_.empty() || now_ >= note_until_) return;
    constexpr int kW = 500, kH = 30;
    add(out, {(ui_.ui_width - kW) / 2, ui_.ui_height - 42, kW, kH}, element("note", note_, kW, kH, [&](Image& image) {
            for (int y = 0; y < kH; ++y)
                for (int x = 0; x < kW; ++x) {
                    const int edge = std::min({x, y, kW - 1 - x, kH - 1 - y});
                    image.at(x, y) = edge == 0   ? 0xFF5D827Au
                                     : edge == 1 ? 0xFF1B2224u
                                     : y < 5     ? 0xFF28704Fu
                                                 : 0xFF2F9878u;
                }
            centred(font_, image, note_, kW / 2, 10, kWhite);
        }));
}

void MissionPanel::draw_hud(const World& world, std::vector<Layer>& out) {
    // The original's quads, texel by texel (read from its draw calls at 640x480).
    struct Piece {
        Rect src;
        int x, y, opacity;
    };
    constexpr int kOff = 64;  // what cannot be used yet is drawn at a quarter
    // Below the deck and view buttons; they move down with them while the camera's controls are out.
    constexpr Piece kBelow[] = {
        {{119, 243, 17, 1}, 65, 101, 255},
        {{99, 243, 17, 1}, 46, 101, 255},
        {{119, 225, 17, 1}, 27, 101, 255},
        {{99, 225, 17, 1}, 8, 101, 255},
    };
    // On the bio deck the drawer with the land brush is out (seen in recordings of the original).
    const bool drawer = camera_deck_ == Deck::kBio;
    const int tool = brush_.tool ? static_cast<int>(*brush_.tool) : -1;
    const Image& osd = art("Interface/32osdnew5.tga.ddt");
    const Image& glow = art("border.tga.ddt");
    char digits[16];
    std::snprintf(digits, sizeof(digits), "%07d", std::max(0, std::min(9999999, world.energy.stored)));
    // The bar: how much of this round's supply the rooms leave.
    const int supply = std::max(1, world.energy.available + world.energy.demand);
    const int bar = std::max(0, std::min(65, 65 * world.energy.available / supply));
    // The camera's ball and slider come out above the buttons and push them down.
    // ponytail: which way they move is not seen in any recording; the art is one piece in this order.
    const int shift = hud_shift();
    const auto hovered = [&](const Rect& r) { return r.contains(x_, y_); };
    std::string lit;
    for (int deck = 1; deck <= 3; ++deck) lit += hovered(deck_button(deck)) ? '1' : '0';
    lit += controls_ || hovered(camera_button()) ? '1' : '0';
    lit += hovered(alien_button()) ? '1' : '0';
    const Rect slider = camera_slider();
    const int knob = held_ == Hold::kSlider ? std::clamp(y_ - slider.y - 3, 0, slider.h - 6) : slider.h / 2 - 3;
    const bool map_lit = !map_ && hovered(map_button());
    const std::string key = digits + std::to_string(bar) +
                            (map_      ? "m"
                             : map_lit ? "l"
                                       : "") +
                            " " + lit + std::to_string(shift) + " " + std::to_string(knob) + " " +
                            std::to_string(drawer) + std::to_string(tool) + std::to_string(brush_.size);
    add(out, {hud_x(), 0, 89, 114 + shift}, element("hud", key, 89, 114 + shift, [&](Image& image) {
            if (!map_) draw_sprite(image, osd, {6, 3, 12, 103}, 0, 0);  // the edge of the map behind
            draw_sprite(image, osd, {122, 2, 85, 77}, 0, 0);            // the energy display
            // The deck and view buttons. The controls above them bring two rows more, which lie over the display.
            const int top = shift ? 2 : 0;
            draw_sprite(image, osd, {10, 152 - shift - top, 86, 75 + shift + top}, 0, 34 - top);
            for (const Piece& p : kBelow)
                if (!drawer) draw_sprite(image, osd, p.src, p.x, p.y + shift, p.opacity);
            // The four dots of the sizes, the chosen one lit, and the lock, lit while no tool is out.
            for (int i = 0; i < BioBrush::kSizes; ++i)
                draw_sprite(image, osd, {21 + 19 * i, i == brush_.size ? 239 : 234, 9, 5}, 12 + 19 * i, 94 + shift,
                            drawer ? 255 : kOff);
            draw_sprite(image, osd, {141, drawer && tool >= 0 ? 188 : 200, 9, 11}, 40, 81 + shift, drawer ? 255 : kOff);
            for (int i = 0; drawer && i < 4; ++i)
                draw_sprite(image, osd, {99 + 20 * (i % 2) + (i == tool ? 40 : 0), i < 2 ? 213 : 231, 17, 13},
                            8 + 19 * i, 101 + shift);
            for (int deck = 1; deck <= 3; ++deck)
                if (lit[static_cast<size_t>(deck - 1)] == '1')
                    draw_sprite(image, osd, {100, 213 - 22 * deck, 17, 18}, 17 + 19 * (deck - 1), 36 + shift);
            if (map_lit) draw_sprite(image, osd, {144, 155, 7, 7}, 3, 84);
            if (lit[3] == '1') draw_sprite(image, osd, {131, 120, 21, 16}, 19, 59 + shift);
            if (lit[4] == '1') draw_sprite(image, osd, {100, 120, 21, 16}, 48, 59 + shift);
            if (controls_) draw_sprite(image, osd, {141, 146, 12, 6}, slider.x - hud_x() - 1, slider.y + knob);
            // The digits are grey in the art: only their green is taken.
            for (int i = 0; i < 7; ++i)
                for (int y = 0; y < 8; ++y)
                    for (int x = 0; x < 5; ++x) {
                        uint32_t& pixel = image.at(20 + 6 * i + x, 7 + y);
                        pixel = over(pixel, osd.at(1 + 6 * (digits[i] - '0') + x, 247 + y) & 0xFF00FF00u);
                    }
            fill(image, {9, 24, bar, 6}, 0xFF000000u | kBar);
            // The glow around the bar is added on top, as far as the bar reaches. Where nothing else is, it needs the
            // least alpha that is not left out.
            const auto add_glow = [&](int x, int y, uint32_t texel) {
                const uint32_t green = (texel >> 8 & 255) * 127 / 255;
                if (!green) return;
                uint32_t& pixel = image.at(x, y);
                const uint32_t sum = std::min(255u, (pixel >> 8 & 255) + green);
                pixel = (pixel & 0xFFFF00FFu) | sum << 8;
                if (!(pixel >> 24)) pixel |= 0x01000000u;
            };
            for (int y = 0; y < 32; ++y) {
                for (int x = 0; x < 9; ++x) add_glow(x, 11 + y, glow.at(6 + x, y));
                for (int x = 0; x < 65; ++x) add_glow(9 + x, 11 + y, glow.at(15 + 2 * x / 65, y));
                for (int x = 0; x < 15; ++x) add_glow(74 + x, 11 + y, glow.at(17 + x, y));
            }
        }));
}

// The exe, 0x5F4230: a square of light for each segment the player holds, and a white dot for the camera.
// ponytail: it comes out at once, the original slides it.
void MissionPanel::draw_map(const World& world, std::vector<Layer>& out) {
    const float camera = static_cast<float>(world.first_segment()) + camera_x_ / (kSegmentCellsAlong * kCellSize);
    const bool lit = map_button().contains(x_, y_);
    const std::string key = std::to_string(world.first_segment()) + " " + std::to_string(std::lround(camera * 16)) +
                            " " + std::to_string(static_cast<int>(camera_deck_)) + (lit ? " lit" : "");
    std::string holders;  // of the two decks on the map
    for (const Deck deck : {Deck::kSub, Deck::kMid})
        for (int segment = 0; segment < kMapSegments; ++segment)
            holders +=
                std::to_string(world.span(deck).has(world.segment_numbered(segment)) ? 1 : world.holder(deck, segment));
    add(out, {0, 0, kMapPanel, kMapPanelHigh},
        element("map", key + " " + holders, kMapPanel, kMapPanelHigh, [&](Image& image) {
            const Image& osd = art("Interface/32osdnew5.tga.ddt");
            draw_sprite(image, osd, {6, 3, kMapPanel, kMapPanelHigh}, 0, 0);
            if (lit) draw_sprite(image, osd, {144, 155, 7, 7}, 3, 84);
            // The exe's four player colours (0x5F4100), alpha, red, green, blue. Assumption: the human has the ring for
            // an emblem, the fourth colour, and the computer's take the first three in turn. A segment nobody holds is
            // grey.
            constexpr std::array<std::array<int, 4>, 4> kPlayers{
                {{160, 0, 160, 0}, {160, 160, 0, 0}, {160, 0, 0, 160}, {160, 160, 160, 0}}};
            constexpr std::array<int, 4> kNobody{200, 70, 70, 70}, kWhereAmI{255, 255, 255, 255};
            const Image &box = art("Interface/map/box.tga.ddt"), &dot = art("Interface/map/whereami.tga.ddt");
            // A texture stretched over a part of the ring, u and v 0 to 1 inside it.
            const auto lay = [](uint32_t under, const Image& picture, float u, float v,
                                const std::array<int, 4>& tint) {
                if (u < 0 || u >= 1 || v < 0 || v >= 1) return under;
                const uint32_t texel = picture.at(static_cast<int>(u * static_cast<float>(picture.w)),
                                                  static_cast<int>(v * static_cast<float>(picture.h)));
                uint32_t colour = texel & 0xFF000000u;
                for (int i = 1; i < 4; ++i)
                    colour |= (texel >> (24 - 8 * i) & 255) * static_cast<uint32_t>(tint[static_cast<size_t>(i)]) / 255
                              << (24 - 8 * i);
                return over(under, colour, static_cast<uint32_t>(tint[0]));
            };
            constexpr int kFine = 3;  // points a pixel is taken from, across and down
            for (int y = 0; y < image.h; ++y)
                for (int x = 0; x < image.w; ++x) {
                    const uint32_t bare = image.at(x, y);
                    std::array<uint32_t, 4> sum{};
                    for (int n = 0; n < kFine * kFine; ++n) {
                        const int across = n % kFine, down = n / kFine;
                        const MapPoint at =
                            map_point(static_cast<float>(x) + (static_cast<float>(across) + 0.5f) / kFine,
                                      static_cast<float>(y) + (static_cast<float>(down) + 0.5f) / kFine);
                        uint32_t point = bare;
                        if (at.deck >= 0 && at.deck < 1) {
                            const float segment = std::floor(at.segment);
                            const int ring_segment = static_cast<int>(segment);
                            // ponytail: the bio deck is not there, its ring stays empty.
                            for (const int ring : {0, 1}) {
                                const Deck deck = static_cast<Deck>(ring);
                                const int holder = world.span(deck).has(world.segment_numbered(ring_segment))
                                                       ? 1
                                                       : world.holder(deck, ring_segment);
                                point = lay(point, box, (at.segment - segment - 0.05f) / 0.9f,
                                            (at.deck - ring / 3.0f - 0.0315f) / 0.3f,
                                            holder ? kPlayers[static_cast<size_t>(holder - 1)] : kNobody);
                            }
                            const float past =
                                std::fmod(at.segment - camera + 0.5f + 2 * kMapSegments, float{kMapSegments});
                            point = lay(point, dot, past, at.deck * 3 - static_cast<float>(camera_deck_), kWhereAmI);
                        }
                        for (size_t i = 0; i < 4; ++i) sum[i] += point >> (8 * i) & 255;
                    }
                    uint32_t& pixel = image.at(x, y) = 0;
                    for (size_t i = 0; i < 4; ++i) pixel |= sum[i] / (kFine * kFine) << (8 * i);
                }
        }));
}

// What a sandbox game is played for, at the top as in the original; the line of the time left is an assumption.
void MissionPanel::draw_goals(const World& world, const MissionRun& script, std::vector<Layer>& out) {
    int y = 32;
    const auto line = [&](const std::string& name, const std::string& text) {
        const int w = font_.width(text) + 1;
        add(out, {(ui_.ui_width - w) / 2, y, w, 12},
            element("goal " + name, text, w, 12, [&](Image& image) { font_.draw(image, text, 0, 0, kWhite); }));
        y += 13;
    };
    const auto goal = [&](const char* option, const char* key, int now) {
        const int target = script.option(option);
        if (!target) return;
        std::string label = texts_.get(key);
        if (!label.empty() && label.back() != ':') label += ':';
        line(option, label + " " + std::to_string(now) + "/" + std::to_string(target));
    };
    goal("opt_winenergy", "option_energy", world.energy.stored);
    goal("opt_winterritory", "option_territory", world.segment_decks());
    goal("opt_winresearch", "option_research", world.discoveries());
    goal("opt_winscore", "option_score", script.score(world));
    if (const int minutes = script.option("opt_wintimer")) {
        const int left = std::max(0, minutes * 60 - world.round() / World::kRoundsPerSecond);
        char time[16];
        std::snprintf(time, sizeof(time), " %d:%02d", left / 60, left % 60);
        line("time", texts_.get("patch1_timelimit") + time);
    }
}

// Assumption: the original's place for them is not known; here they stand below the decks.
void MissionPanel::draw_counters(const World& world, const MissionRun& script, std::vector<Layer>& out) {
    int y = 112 + hud_shift();
    for (const Counter& c : script.counters()) {
        // What the player is after in green, what it must not let happen in yellow.
        const bool cured = c.name == "curedsofar", served = c.name == "rehabssofar", fled = c.name == "escapessofar";
        const bool penitents = c.name == "penance_suit_count";
        const char* const key = cured       ? "CuredCount"
                                : served    ? "RehabCount"
                                : fled      ? "EscapeeCount"
                                : penitents ? "PenitantCount"
                                            : "DeathCount";
        const int now = cured       ? world.cured(c.index)
                        : served    ? world.rehabilitated(c.index)
                        : fled      ? world.escaped(c.index)
                        : penitents ? world.peep_count(kPenitent)
                                    : world.deaths(c.index);
        const std::string text = texts_.interface_text(key) + " " + std::to_string(now);
        const int w = std::max(80, font_.width(text) + 1);
        add(out, {4, y, w, 12}, element("counter " + c.name, text, w, 12, [&](Image& image) {
                font_.draw(image, text, 0, 0, cured || served || penitents ? kGreen : kYellow);
            }));
        y += 13;
    }
}

void MissionPanel::draw_label(const std::vector<std::string>& keys, int x, int y, std::vector<Layer>& out) {
    std::string text;
    for (const std::string& key : keys) text += (text.empty() ? "" : ": ") + texts_.interface_text(key);
    const int w = font_.width(text) + 13, h = 16;
    const Rect at{std::max(0, std::min(ui_.ui_width - w, x - (w + 1) / 2)), std::min(ui_.ui_height - h, y + 32), w, h};
    add(out, at, element("label", text, w, h, [&](Image& image) {
            const Image& box = art("Interface/32border-1.tga.ddt");
            draw_sprite(image, box, {0, 36, 7, h}, 0, 0);
            draw_sprite(image, box, {57, 36, 7, h}, w - 7, 0);
            for (int row = 0; row < h; ++row)  // the middle of the box, stretched
                for (int col = 7; col < w - 7; ++col)
                    image.at(col, row) = box.at(13 + 38 * (col - 7) / (w - 14), 36 + row);
            font_.draw(image, text, 7, 2, kLabel);
        }));
}

void MissionPanel::draw_column(const MissionRun& script, std::vector<Layer>& out) {
    const Image& icons = art("Interface/32messages.tga.ddt");
    add(out, v_button(),
        element("v", "", 32, 32, [&](Image& image) { draw_sprite(image, icons, {87, 156, 32, 32}, 0, 0); }));
    const bool hidden =
        std::any_of(script.messages().begin(), script.messages().end(), [](const Message& m) { return m.hidden; });
    // Where the lamp of the hidden messages goes is not seen in the original yet: above the V button (assumed).
    if (hidden)
        add(out, {0, ui_.ui_height - 86, 32, 33},
            element("bulb", "", 32, 33, [&](Image& image) { draw_sprite(image, icons, {180, 221, 32, 33}, 0, 0); }));
    add(out, {0, ui_.ui_height - 21, 32, 21},
        element("inbox", "", 32, 21, [&](Image& image) { draw_sprite(image, icons, {15, 132, 32, 21}, 0, 0); }));
    const std::optional<Trade>& trade = script.trade();
    if (trade && !trade->open)
        add(out, {0, ui_.ui_height - 119, 32, 33},
            element("arona", "", 32, 33, [&](Image& image) { draw_sprite(image, icons, {51, 155, 32, 33}, 0, 0); }));
}

// A dark pane with a raised rim, the words in its middle; drawn by eye after recordings of the original.
void MissionPanel::draw_tutorial(const MissionRun& script, std::vector<Layer>& out) {
    const std::optional<Tutorial>& tutorial = script.tutorial();
    if (!tutorial) return;
    const std::string& key = tutorial->key;
    const Rect at = tutorial_window();
    add(out, at, element("tutorial", key + " " + std::to_string(at.w), at.w, at.h, [&](Image& image) {
            // Premultiplied by alpha, as all pictures.
            fill(image, {0, 0, at.w, at.h}, 0x90121214u);
            fill(image, {at.w / 24, 7, at.w - at.w / 12, 1}, 0xC0505058u);
            fill(image, {at.w / 24, at.h - 8, at.w - at.w / 12, 1}, 0xC0505058u);
            fill(image, {at.w / 24, 7, 1, at.h - 14}, 0xC0505058u);
            fill(image, {at.w - at.w / 24 - 1, 7, 1, at.h - 14}, 0xC0505058u);
            const std::vector<std::string> lines = wrap(texts_.get(key), std::min(at.w - at.w / 8, 520));
            int y = (at.h - static_cast<int>(lines.size()) * kLineHeight) / 2;
            for (const std::string& line : lines) {
                centred(font_, image, line, at.w / 2, y, kWhite);
                y += kLineHeight;
            }
        }));
}

void MissionPanel::draw_message(const MissionRun& script, std::vector<Layer>& out) {
    const Message* m = script.shown();
    const std::optional<Trade>& trade = script.trade();
    if (!m || (trade && trade->open)) return;
    std::string text;
    for (const std::string& key : m->keys) text += (text.empty() ? "" : " ") + texts_.get(key);
    const std::vector<std::string> lines = wrap(text, kTextWidth);

    // The lines typed so far; the last of them stay in the window.
    std::vector<std::string> typed;
    int left = typed_;
    for (const std::string& line : lines) {
        if (left <= 0) break;
        typed.push_back(line.substr(0, static_cast<size_t>(left)));
        left -= static_cast<int>(line.size()) + 1;
    }
    const bool done = left >= 0;
    const int most = std::max(0, static_cast<int>(typed.size()) - kTextLines);
    scrolled_ = std::min(scrolled_, most);
    const size_t first = static_cast<size_t>(most - scrolled_);
    const std::string key = std::to_string(m->number) + " " + std::to_string(std::min(typed_, 100000)) + " " +
                            std::to_string(scrolled_) + (done ? " done" : "");

    add(out, message_window(),
        element("message", done ? std::to_string(m->number) + " done " + std::to_string(scrolled_) : key, 256, 256,
                [&](Image& image) {
                    draw_sprite(image, art("Interface/32msgdisplay.tga.ddt"), {0, 0, 256, 256}, 0, 0);
                    const Image& icons = art("Interface/32messages.tga.ddt");
                    // Only the buttons that do something show their sign: the others are blank, as in the original.
                    const bool scrolls = lines.size() > kTextLines;
                    for (const int x : {35, 68, 101, 133, 166, 199})
                        if (!scrolls || (x != 101 && x != 133)) draw_sprite(image, icons, {121, 207, 25, 25}, x, 209);
                    draw_sprite(image, icons, {147, 181, 25, 25}, 166, 209);
                    if (m->choice) draw_sprite(image, icons, {121, 181, 25, 25}, 199, 209);
                    int y = 28;
                    for (size_t i = first; i < typed.size() && i < first + kTextLines; ++i, y += kLineHeight)
                        centred(font_, image, typed[i], 128, y, kCyan);
                    if (!done && !typed.empty()) {
                        const std::string& last = typed.back();
                        fill(image, {128 + font_.width(last) / 2 + 2, y - kLineHeight, 4, 10}, 0xFF000000u | kCyan);
                    }
                }));
}

void MissionPanel::draw_trade(const World& world, const MissionRun& script, std::vector<Layer>& out) {
    const std::optional<Trade>& trade = script.trade();
    if (!trade || !trade->open) return;
    if (page_ * kTradeRows >= trade->goods.size()) page_ = 0;
    std::string key = std::to_string(page_) + " ";
    // What the player has of it, in the pattern buffer and on the floor, and what the trader pays for one.
    std::vector<std::array<int, 2>> own;
    for (size_t i = 0; i < trade->goods.size(); ++i) {
        const Goods& g = trade->goods[i];
        own.push_back({world.cargo(g.type, g.content), script.offer(i)});
        key += g.content + std::to_string(g.stock) + "," + std::to_string(own[i][0]) + "," + std::to_string(own[i][1]) +
               " ";
    }
    add(out, trade_window(), element("trade", key, 256, 256, [&](Image& image) {
            draw_sprite(image, art("Interface/32trade.tga.ddt"), {0, 0, 256, 256}, 0, 0);
            if (!trade->merchant) draw_sprite(image, art("Interface/32AronaIcon.tga.ddt"), {0, 0, 34, 34}, 22, 218);
            if (trade->goods.size() > kTradeRows)
                centred(font_, image,
                        std::to_string(page_ + 1) + " / " +
                            std::to_string((trade->goods.size() + kTradeRows - 1) / kTradeRows),
                        172, 230, kYellow);
            for (size_t i = page_ * kTradeRows; i < std::min(trade->goods.size(), (page_ + 1) * kTradeRows); ++i) {
                const Goods& g = trade->goods[i];
                const int y = 21 + 41 * static_cast<int>(i % kTradeRows);
                const bool droid = g.type == "scutter_crate" && g.content != kMemauCrate;
                const std::string name =
                    g.type == "technology_crate"
                        ? texts_.tech_title(g.content.substr(1))
                        : texts_.interface_text(droid ? "Scutter"
                                                : g.content == kMemauCrate
                                                    ? "Memau"
                                                    : text_key(g.content.empty() ? g.type : g.content));
                centred(font_, image, name, 128, y + 5, kYellow);
                const Image& icon =
                    art(std::string("Interface/Pattern Buffer Icons/") + cargo_icon(g.type) + ".tga.ddt");
                for (const bool mine : {false, true}) {
                    const int count = mine ? own[i][0] : g.stock, x = mine ? 201 : 22;
                    if (!count) continue;
                    draw_sprite(image, icon, {0, 0, icon.w, icon.h}, x + (34 - icon.w) / 2, y + (34 - icon.h) / 2);
                    font_.draw(image, std::to_string(count), x + 4, y + 2, kWhite);
                }
                if (g.stock) font_.draw(image, std::to_string(g.price), 66, y + 24, kGreen);
                const std::string offer = own[i][1] ? std::to_string(own[i][1]) : "-";
                font_.draw(image, offer, 190 - font_.width(offer), y + 24, kGreen);
            }
        }));
}

void MissionPanel::draw_end(const MissionRun& script, std::vector<Layer>& out) {
    add(out, {0, 0, ui_.ui_width, ui_.ui_height},
        element("black", "", 1, 1, [](Image& image) { image.at(0, 0) = 0xFF000000u; }));
    const Rect screen{(ui_.ui_width - kScreenWidth) / 2, (ui_.ui_height - kScreenHeight) / 2, kScreenWidth,
                      kScreenHeight};
    add(out, screen, element("end", script.result_key(), kScreenWidth, kScreenHeight, [&](Image& image) {
            const Image& back = art("Screens/pda.tga");
            draw_sprite(image, back, {0, 0, back.w, back.h}, 0, 0);
            centred(font_, image, texts_.interface_text(won_ ? "Winner" : "Loser"), 320, 130, kYellow);
            int y = 154;
            std::string text = texts_.get(script.result_key());
            if (const size_t at = text.find("%d"); at != std::string::npos)
                text.replace(at, 2, std::to_string(script.final_score()));
            for (const std::string& line : wrap(text, 250)) {
                centred(font_, image, line, 320, y, kYellow);
                y += kLineHeight + 1;
            }
            font_.draw(image, texts_.interface_text(won_ ? "Resume" : "Replay"), 512, 211, kYellow);
            font_.draw(image, texts_.interface_text(won_ && !script.sandbox() ? "NextLevel" : "Quit"), 522, 245,
                       kYellow);
        }));
}

}  // namespace startopia
