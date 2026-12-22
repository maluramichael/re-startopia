#include "world/panel.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <fstream>

#include "core/bytes.h"
#include "formats/dds.h"
#include "formats/text.h"
#include "formats/tga.h"

namespace startopia {
namespace {

// Positions inside the art are pixels of the original's pictures; the places on screen are those of the original at
// 1280x720, kept to the same corner or middle in every window.
constexpr int kFontCell = 12;
constexpr uint32_t kCyan = 0x30E0C0, kYellow = 0xF8E030, kGreen = 0x30F030, kWhite = 0xF0F0F0;
constexpr int kTextLines = 15, kLineHeight = 11, kTextWidth = 196;
constexpr double kCharsPerSecond = 40;

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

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

}  // namespace

const char* cargo_icon(const std::string& type) {
    if (type == "hard_plan_crate") return "32cargo_hardplan";
    if (type == "scutter_crate") return "32cargo_scuzzer";
    if (type == "technology_crate") return "32cargo_technology";
    if (type == "medical_supply_crate") return "32cargo_medical_supply";
    if (type == "food_supply_crate") return "32cargo_food";
    if (type == "industrial_crate") return "32cargo_industrial";
    if (type == "hardware_crate") return "32cargo_hardware";
    if (type == "luxury_item_crate") return "32cargo_luxury_item";
    if (type == "ore_crate") return "32cargo_ore";
    if (type == "black_market_goods_crate") return "32cargo_black_market_goods";
    return "32cargo_litter";
}

Texts::Texts(std::string game_dir, const std::string& language)
    : dir_(std::move(game_dir) + "/text/" + language + "/") {}

const std::map<std::string, std::string>& Texts::file(const std::string& name) {
    const auto found = files_.find(name);
    if (found != files_.end()) return found->second;
    std::map<std::string, std::string>& out = files_[name];
    if (std::ifstream(dir_ + name))
        for (const TextLine& line : parse_text(read_file(dir_ + name)))
            if (!line.key.empty()) out.emplace(lower(line.key), line.value);
    return out;
}

std::string Texts::get(const std::string& key) {
    const auto [prefix, rest] = split(lower(key));
    const auto& texts = file(prefix == "general" ? "GeneralMessages.txt" : prefix + ".txt");
    const auto found = texts.find(rest);
    return found == texts.end() ? "" : found->second;
}

std::string Texts::interface_text(const std::string& key) {
    const auto& texts = file("interface.txt");
    const auto found = texts.find(lower(key));
    return found == texts.end() ? key : found->second;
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
    return {0, ui_.ui_height - 86, 32, 33};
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
        for (int i = 0; i < 2; ++i) {
            if (!end_button(i).contains(x, y)) continue;
            end_shown_ = false, end_dismissed_ = true;
            end_ = won_ ? (i == 0 ? End::kNone : End::kNextLevel) : (i == 0 ? End::kReplay : End::kQuit);
        }
        return true;
    }
    const std::optional<Trade>& trade = script.trade();
    if (trade && trade->open && trade_window().contains(x, y)) {
        for (size_t i = page_ * kTradeRows; i < std::min(trade->goods.size(), (page_ + 1) * kTradeRows); ++i) {
            const bool buys = trade_item(i).contains(x, y);
            if (!buys && !sell_item(i).contains(x, y)) continue;
            if (buys ? script.buy(world, i) : script.sell(world, i))
                sounds_.push_back("data/sfx/hi/sfx/panel/general/confirm.TFA");
            return true;
        }
        if (trade->goods.size() > kTradeRows && trade_pages().contains(x, y)) {
            const Rect arrows = trade_pages();
            if (x >= arrows.x + arrows.w / 2)
                page_ += (page_ + 1) * kTradeRows < trade->goods.size() ? 1 : 0;
            else if (page_ > 0)
                --page_;
        } else if (y >= trade_window().y + 215) {
            script.close_trade();
        }
        return true;
    }
    const Message* m = script.shown();
    if (m && message_window().contains(x, y)) {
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
    if (camera_button().contains(x, y)) controls_ = !controls_;
    // ponytail: the other two decks and the list of all aliens do not exist yet; their buttons do nothing.
    if (deck_button(1).contains(x, y)) sounds_.push_back("data/sfx/hi/sfx/panel/osd/changedeck1.TFA");
    if (controls_ && camera_ball().contains(x, y)) held_ = Hold::kBall;
    if (controls_ && camera_slider().contains(x, y)) held_ = Hold::kSlider;
    return Rect{0, 0, 87, 107 + hud_shift()}.contains(x, y);
}

int MissionPanel::slide() const {
    const Rect r = camera_slider();
    const int off = y_ - (r.y + r.h / 2);
    return std::abs(off) < 3 ? 0 : off < 0 ? 1 : -1;
}

Rect MissionPanel::deck_button(int deck) const {
    return {17 + 19 * (deck - 1), 35 + hud_shift(), 17, 18};
}

Rect MissionPanel::camera_button() const {
    return {17, 57 + hud_shift(), 25, 19};
}

Rect MissionPanel::alien_button() const {
    return {46, 57 + hud_shift(), 25, 19};
}

Rect MissionPanel::camera_ball() const {
    return {20, 34, 34, 34};
}

Rect MissionPanel::camera_slider() const {
    return {59, 36, 10, 31};
}

bool MissionPanel::cancel(MissionRun& script) {
    const std::optional<Trade>& trade = script.trade();
    if (!trade || !trade->open) return false;
    script.close_trade();
    return true;
}

void MissionPanel::update(const MissionRun& script, double seconds) {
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
            sounds_.push_back("data/Speech/" + language_ + "/" + prefix + "/" + rest + ".TFA");
        }
    }
    typed_ = static_cast<int>((seconds - since_) * kCharsPerSecond);
    if (script.result() != MissionRun::Result::kRunning && !end_shown_ && !end_dismissed_) {
        end_shown_ = true;
        won_ = script.result() == MissionRun::Result::kWon;
        sounds_.push_back(won_ ? "data/sfx/hi/sfx/system/winner1.TFA" : "data/sfx/hi/sfx/system/levellose.TFA");
    }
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
    draw_hud(world, out);
    draw_counters(world, script, out);
    draw_column(script, out);
    draw_message(script, out);
    draw_trade(world, script, out);
}

void MissionPanel::draw_hud(const World& world, std::vector<Layer>& out) {
    const Image& osd = art("Interface/32osdnew5.tga.ddt");
    char digits[16];
    std::snprintf(digits, sizeof(digits), "%07d", std::max(0, std::min(9999999, world.energy.stored)));
    // The bar: how much of this round's supply the rooms leave.
    const int supply = std::max(1, world.energy.available + world.energy.demand);
    const int bar = std::max(0, std::min(72, 72 * world.energy.available / supply));
    add(out, {0, 0, 87, 37}, element("energy", digits + std::to_string(bar), 87, 37, [&](Image& image) {
            draw_sprite(image, osd, {121, 1, 87, 37}, 0, 0);
            for (int i = 0; i < 7; ++i) {
                // The digits are grey in the art and shown green.
                const Rect glyph{1 + 6 * (digits[i] - '0'), 246, 6, 9};
                for (int y = 0; y < glyph.h; ++y)
                    for (int x = 0; x < glyph.w; ++x)
                        if (osd.at(glyph.x + x, glyph.y + y) >> 24 > 0x60)
                            image.at(20 + 7 * i + x, 7 + y) = 0xFF000000u | kGreen;
            }
            fill(image, {8, 25, bar, 5}, 0xFF000000u | kGreen);
        }));
    // The decks, the camera and the aliens. The camera's ball and slider come out above and push the rest down.
    // ponytail: which way they move is not seen in any recording; the art is one piece in this order.
    const int shift = hud_shift(), high = 76 + shift;
    const auto over = [&](const Rect& r) { return r.contains(x_, y_); };
    std::string lit;
    for (int deck = 1; deck <= 3; ++deck) lit += over(deck_button(deck)) ? '1' : '0';
    lit += controls_ || over(camera_button()) ? '1' : '0';
    lit += over(alien_button()) ? '1' : '0';
    const Rect slider = camera_slider();
    const int knob = held_ == Hold::kSlider ? std::clamp(y_ - slider.y - 3, 0, slider.h - 6) : slider.h / 2 - 3;
    add(out, {0, 31, 87, high},
        element("decks", lit + std::to_string(shift) + " " + std::to_string(knob), 87, high, [&](Image& image) {
            draw_sprite(image, osd, {10, 150 - shift, 87, high}, 0, 0);
            for (int deck = 1; deck <= 3; ++deck)
                if (lit[static_cast<size_t>(deck - 1)] == '1')
                    draw_sprite(image, osd, {100, 213 - 22 * deck, 17, 18}, 17 + 19 * (deck - 1), 4 + shift);
            if (lit[3] == '1') draw_sprite(image, osd, {131, 120, 21, 16}, 19, 27 + shift);
            if (lit[4] == '1') draw_sprite(image, osd, {100, 120, 21, 16}, 48, 27 + shift);
            draw_sprite(image, osd, {142, 189, 8, 10}, 40, 49 + shift);  // the bio deck is not locked
            if (controls_) draw_sprite(image, osd, {141, 146, 12, 6}, slider.x - 1, slider.y - 31 + knob);
        }));
}

// Assumption: the original's place for them is not known; here they stand below the decks.
void MissionPanel::draw_counters(const World& world, const MissionRun& script, std::vector<Layer>& out) {
    int y = 110 + hud_shift();
    for (const Counter& c : script.counters()) {
        const bool cured = c.name == "curedsofar";
        const std::string text = texts_.interface_text(cured ? "CuredCount" : "DeathCount") + " " +
                                 std::to_string(cured ? world.cured() : world.deaths());
        add(out, {4, y, 80, 12}, element("counter " + c.name, text, 80, 12, [&](Image& image) {
                font_.draw(image, text, 0, 0, cured ? kGreen : kYellow);
            }));
        y += 13;
    }
}

void MissionPanel::draw_column(const MissionRun& script, std::vector<Layer>& out) {
    const Image& icons = art("Interface/32messages.tga.ddt");
    add(out, v_button(),
        element("v", "", 32, 33, [&](Image& image) { draw_sprite(image, icons, {87, 155, 32, 33}, 0, 0); }));
    const bool hidden =
        std::any_of(script.messages().begin(), script.messages().end(), [](const Message& m) { return m.hidden; });
    if (hidden)
        add(out, {0, ui_.ui_height - 53, 32, 33},
            element("bulb", "", 32, 33, [&](Image& image) { draw_sprite(image, icons, {180, 221, 32, 33}, 0, 0); }));
    add(out, {0, ui_.ui_height - 20, 32, 22},
        element("inbox", "", 32, 22, [&](Image& image) { draw_sprite(image, icons, {15, 131, 32, 22}, 0, 0); }));
    const std::optional<Trade>& trade = script.trade();
    if (trade && !trade->open)
        add(out, {0, ui_.ui_height - 119, 32, 33},
            element("arona", "", 32, 33, [&](Image& image) { draw_sprite(image, icons, {51, 155, 32, 33}, 0, 0); }));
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
                const std::string name = texts_.interface_text(g.type == "scutter_crate" ? "Scutter" : [&] {
                    std::string content = g.content.empty() ? g.type : g.content;
                    content.erase(std::remove(content.begin(), content.end(), '_'), content.end());
                    return content;
                }());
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
            for (const std::string& line : wrap(texts_.get(script.result_key()), 250)) {
                centred(font_, image, line, 320, y, kYellow);
                y += kLineHeight + 1;
            }
            font_.draw(image, texts_.interface_text(won_ ? "Resume" : "Replay"), 512, 211, kYellow);
            font_.draw(image, texts_.interface_text(won_ ? "NextLevel" : "Quit"), 522, 245, kYellow);
        }));
}

}  // namespace startopia
