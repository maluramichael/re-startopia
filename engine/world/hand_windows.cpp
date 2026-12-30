// The drawing of the windows over a room, crate or alien, and of the whole HUD of the hand.
#include <algorithm>
#include <string>
#include <tuple>

#include "world/hand.h"
#include "world/hand_parts.h"

namespace startopia {
namespace {

// The buttons in the bottom left.
constexpr std::pair<Hand::Button, const char*> kCorner[] = {
    {Hand::kUnpack, "Unpack"}, {Hand::kRotate, "Rotate"}, {Hand::kCancel, "Cancel"}};
// Colours premultiplied by alpha, for the see-through slots and lists.
constexpr uint32_t kSlotBack = 0xA0104050u, kListBack = 0xD0081418u, kMarkBack = 0xFF205060u;
constexpr uint32_t kCyan = 0x30E0C0, kWhite = 0xF0F0F0, kRed = 0xFF0000;
constexpr int kPriceTop = 107;  // the text in the dark bar of "32unlock price"

// Kinds of cargo on a page of the hold's window.
constexpr size_t kHoldRows = 14;

int category_of(const std::string& type) {
    if (type == "hard_plan_crate") return 0;
    if (type == "furniture_crate" || type == "furniture_plan_crate") return 1;
    if (type == "technology_crate") return 2;
    return type == "scutter_crate" ? 3 : 4;
}

// A picture of the pattern buffer at half its size.
const Image& half(const Image& image) {
    return image.smaller.empty() ? image : image.smaller.front();
}

// The alien panel: its upper parts, and where the box with the application hangs.
constexpr int kAlienHigh = 250, kCvAt = 214;
// As fast as the messages: 40 characters a second would be 7.
constexpr size_t kCharsPerRound = 7;

}  // namespace

void Hand::draw_row(const Rect& r, const std::string& name, int price, bool marked, std::vector<Layer>& out) {
    Image& image = pictures_["row " + name + " " + std::to_string(price) + (marked ? "*" : " ")];
    if (image.px.empty()) {
        image = Image(r.w, r.h);
        for (uint32_t& pixel : image.px) pixel = marked ? kMarkBack : kListBack;
        const std::string cost = std::to_string(price);
        font_.draw(image, name, 6, 0, marked ? kWhite : kCyan);
        font_.draw(image, cost, r.w - font_.width(cost) - 6, 0, marked ? kWhite : kCyan);
    }
    out.push_back({&image, ui_.place(r)});
}

int Hand::factory_rows(const World& world) const {
    if (factory_ < 0) return 0;
    const bool queued = !world.rooms()[static_cast<size_t>(factory_)].queue.empty();
    return static_cast<int>(world.products().size()) + (queued ? 1 : 0);
}

void Hand::draw_factory(const World& world, std::vector<Layer>& out) {
    if (factory_ < 0) return;
    const Room& room = world.rooms()[static_cast<size_t>(factory_)];
    const std::vector<Product> products = world.products();
    const int rows = factory_rows(world);
    const auto name = [&](const std::string& type, const std::string& content) { return crate_name({type, content}); };
    for (size_t i = 0; i < products.size(); ++i)
        draw_row(row(static_cast<int>(i), rows, ui_.ui_width, ui_.ui_height),
                 name(products[i].type, products[i].content), products[i].price,
                 !room.queue.empty() && room.queue.front().type == products[i].type &&
                     room.queue.front().content == products[i].content,
                 out);
    if (!room.queue.empty())
        draw_row(row(rows - 1, rows, ui_.ui_width, ui_.ui_height),
                 texts_.interface_text("Decline") + ": " + name(room.queue.back().type, room.queue.back().content),
                 room.queue.back().price, false, out);
}

std::optional<bool> Hand::press_hold(World& world) {
    const auto on = [&](const Rect& r) { return r.contains(ui_x_, ui_y_); };
    if (selected_ >= 0 && !unpacking_ && on(button(kEdit, ui_.ui_width, ui_.ui_height))) {
        if (!world.auction(static_cast<size_t>(selected_))) return false;
        selected_ = -1, turns_ = 0;
        return true;
    }
    if (category_ < 0) {
        for (int i = 0; i < kCategoryCount; ++i) {
            if (!on(category_row(i, ui_.ui_width, ui_.ui_height))) continue;
            category_ = i, page_ = 0;
            return false;
        }
    } else {
        const std::vector<Shelf> kinds = shelves(world);
        const size_t from = static_cast<size_t>(page_) * kHoldRows;
        const int shown = static_cast<int>(std::min(kHoldRows, kinds.size() - std::min(from, kinds.size()))),
                  rows = 1 + shown + (kinds.size() > kHoldRows);
        for (int i = 0; i < rows; ++i) {
            if (!on(row(i, rows, ui_.ui_width, ui_.ui_height))) continue;
            if (!i) {
                category_ = -1, page_ = 0;
            } else if (i == shown + 1) {
                page_ = from + kHoldRows < kinds.size() ? page_ + 1 : 0;
            } else {
                const bool taken =
                    world.take_out(static_cast<size_t>(hold_), kinds[from + static_cast<size_t>(i - 1)].slot);
                if (taken && shown == 1 && page_ > 0) --page_;
                return taken;
            }
            return false;
        }
    }
    if (on(panel_at(ui_.ui_width, ui_.ui_height))) return false;
    return std::nullopt;
}

std::vector<Hand::Shelf> Hand::shelves(const World& world) const {
    std::vector<Shelf> out;
    if (hold_ < 0) return out;
    for (const StoredCrate& stored : world.rooms()[static_cast<size_t>(hold_)].at.cargo) {
        if (category_of(stored.crate.type) != category_) continue;
        const auto same = std::find_if(out.begin(), out.end(), [&](const Shelf& s) {
            return s.crate.type == stored.crate.type && s.crate.content == stored.crate.content;
        });
        if (same == out.end()) {
            out.push_back({stored.crate, stored.slot, 1});
            continue;
        }
        ++same->count;
        if (stored.crate.rot < same->crate.rot) same->crate = stored.crate, same->slot = stored.slot;
    }
    std::sort(out.begin(), out.end(), [](const Shelf& a, const Shelf& b) {
        return std::tie(a.crate.type, a.crate.content) < std::tie(b.crate.type, b.crate.content);
    });
    return out;
}

void Hand::draw_hold(const World& world, std::vector<Layer>& out) {
    if (hold_ < 0) return;
    const std::vector<StoredCrate>& cargo = world.rooms()[static_cast<size_t>(hold_)].at.cargo;
    if (category_ < 0) {
        for (int i = 0; i < kCategoryCount; ++i) {
            const Category& kind = kCategories[i];
            const Rect r = category_row(i, ui_.ui_width, ui_.ui_height);
            const int count = static_cast<int>(std::count_if(
                cargo.begin(), cargo.end(), [&](const StoredCrate& s) { return category_of(s.crate.type) == i; }));
            Image& image = pictures_["kind " + std::to_string(i) + " " + std::to_string(count)];
            if (image.px.empty()) {
                image = Image(r.w, r.h);
                for (uint32_t& pixel : image.px) pixel = kListBack;
                const Image& icon = half(art(std::string("Pattern Buffer Icons/") + kind.icon));
                draw_sprite(image, icon, {0, 0, icon.w, icon.h}, 2, 0);
                const std::string number = std::to_string(count), label = texts_.interface_text(kind.label);
                font_.draw(image, number, 2 + (kCategoryHigh - font_.width(number)) / 2, (r.h - kFontCell) / 2, kWhite);
                font_.draw(image, label, 40 + (r.w - 40 - font_.width(label)) / 2, (r.h - kFontCell) / 2, kCyan);
            }
            out.push_back({&image, ui_.place(r)});
        }
    } else {
        const std::vector<Shelf> kinds = shelves(world);
        const size_t from = std::min(static_cast<size_t>(page_) * kHoldRows, kinds.size());
        const int shown = static_cast<int>(std::min(kHoldRows, kinds.size() - from)),
                  rows = 1 + shown + (kinds.size() > kHoldRows);
        const auto line = [&](int i, const std::string& text) {
            const Rect r = row(i, rows, ui_.ui_width, ui_.ui_height);
            Image& image = pictures_["cargo " + text];
            if (image.px.empty()) {
                image = Image(r.w, r.h);
                for (uint32_t& pixel : image.px) pixel = kListBack;
                font_.draw(image, text, 6, 0, kCyan);
            }
            out.push_back({&image, ui_.place(r)});
        };
        // The way back is ours: how the original goes back to the five is not read.
        line(0, "<<  " + texts_.interface_text(kCategories[category_].label));
        for (int i = 0; i < shown; ++i) {
            const Shelf& kind = kinds[from + static_cast<size_t>(i)];
            line(1 + i, std::to_string(kind.count) + "  " + crate_name(kind.crate));
        }
        if (rows > shown + 1) line(rows - 1, ">>  " + std::to_string(page_ + 1));
    }
    // What is being auctioned shows in the field.
    if (!world.auctions().empty()) {
        const PortablePlacement& crate = world.auctions().front().crate;
        const Image& icon = half(art(std::string("Pattern Buffer Icons/") + cargo_icon(crate.type, crate.content)));
        Rect r = button(kEdit, ui_.ui_width, ui_.ui_height);
        r = {r.x + (r.w - icon.w) / 2, r.y + (r.h - icon.h) / 2, icon.w, icon.h};
        out.push_back({&icon, ui_.place(r)});
    }
}

// The window of a room: what it is or what the lit bars are about to do, and in its slots power, furnishing and
// demolishing. The sheet 32newmain has the lit bars and the faces of the buttons.
void Hand::draw_room(const World& world, std::vector<Layer>& out) {
    const int at = panel_room();
    if (at < 0) return;
    const Room& room = world.rooms()[static_cast<size_t>(at)];
    std::string title;
    if (demolishing_)
        title = texts_.interface_text(!room.built() ? "CancelBlueprint" : room.packed ? "RePackRoom" : "Demolish");
    else if (factory_ >= 0)
        title = texts_.interface_text("Workshop") + " " + std::to_string(room.queue.size()) + " / " +
                std::to_string(kFactoryQueue);
    else if (hold_ >= 0)
        title = texts_.interface_text("CargoBay") + " " + std::to_string(room.at.cargo.size()) + " / " +
                std::to_string(kCargoSlots);
    else
        title = texts_.interface_text(text_key(room.at.type));
    const Rect panel = panel_at(ui_.ui_width, ui_.ui_height);
    Image& image = pictures_[(demolishing_ ? "lit room " : "room ") + title];
    if (image.px.empty()) {
        image = Image(panel.w, panel.h);
        draw_sprite(image, art("32newmain"), {3, 9, kWindowWide, 95}, 0, 0);
        if (demolishing_) {
            draw_sprite(image, art("32newmain"), {5, 107, 52, 17}, 25, 7);
            draw_sprite(image, art("32newmain"), {115, 107, 52, 17}, 85, 7);
        }
        font_.draw(image, title, (kWindowWide - font_.width(title)) / 2, 33, kCyan);
    }
    out.push_back({&image, ui_.place(panel)});
    const auto face = [&](Button which, int x, int y) {
        if (!shown(world, which)) return;
        const Rect r = button(which, ui_.ui_width, ui_.ui_height);
        Image& picture = pictures_["face " + std::to_string(x) + " " + std::to_string(y)];
        if (picture.px.empty()) {
            picture = Image(r.w, r.h);
            draw_sprite(picture, art("32newmain"), {x, y, r.w, r.h}, 0, 0);
        }
        out.push_back({&picture, ui_.place(r)});
    };
    face(kPower, room.switched_on ? 2 : 41, 131);
    face(kEdit, 153, 131);
    face(kDemolish, demolishing_ ? 116 : 78, 131);
}

void Hand::draw_window(const World& world, std::vector<Layer>& out) {
    if ((!draft_ || grab_ || single_piece(world)) && !menu_) return;
    const auto add = [&](const Rect& r, const Image& image) { out.push_back({&image, ui_.place(r)}); };
    const std::vector<std::string> offered = menu_ ? orders(world) : pieces(world);
    const int rows = static_cast<int>(offered.size());
    for (int i = 0; i < rows; ++i) {
        const std::string& what = offered[static_cast<size_t>(i)];
        draw_row(row(i, rows, ui_.ui_width, ui_.ui_height), texts_.interface_text(text_key(what)),
                 menu_ ? world.list_price("hard_plan_crate", what) : piece_price(world, what), what == tool_, out);
    }
    const std::string title = menu_ ? "" : texts_.interface_text(text_key(draft_->type));
    const Rect panel = panel_at(ui_.ui_width, ui_.ui_height);
    const std::string key = "window " + title;
    Image& image = pictures_[key];
    if (image.px.empty()) {
        image = Image(panel.w, panel.h);
        draw_sprite(image, art("32newmain"), {3, 9, kWindowWide, 95}, 0, 0);
        const std::string accept = texts_.interface_text("Accept"), decline = texts_.interface_text("Decline");
        font_.draw(image, accept, 51 - font_.width(accept) / 2, 9, kWhite);
        font_.draw(image, decline, 111 - font_.width(decline) / 2, 9, kWhite);
        font_.draw(image, title, (kWindowWide - font_.width(title)) / 2, 33, kCyan);
    }
    add(panel, image);
}

void Hand::draw_alien(const World& world, std::vector<Layer>& out) {
    const Peep* p = numbered(world, peep_);
    if (!p) {
        cv_peep_ = -1;
        return;
    }
    const Rect at = alien_window(ui_.ui_width);
    const std::string race = race_picture(p->race);
    // The needs under the mood icons, in eighths so that the picture is not drawn anew every second.
    constexpr Need kShown[] = {kBody, kNourishment, kToilet, kLove, kFun, kSleep, kSoul};
    constexpr int kIconMiddle[] = {22, 58, 92, 128, 162, 197, 232};
    const int cash = std::max(0, p->money), hire = std::max(0, world.hire_price(*p)), promote = world.promote_price(*p);
    std::string needs = std::to_string(cash) + " " + std::to_string(hire) + " ";
    for (const Need need : kShown) needs += std::to_string(p->needs[need] * 8 / kNeedMost) + " ";
    for (const int talent : p->talent) needs += std::to_string(talent);
    // Its rank in lit squares; those up to the rank it thinks it should have blink.
    const int squares = p->resident && world.round() & 1 ? expected_rank(*p) : p->rank;
    needs += " " + std::to_string(promote) + " " + std::to_string(squares);
    const std::string key = "alien " + race + (p->resident ? " resident " : " visitor ") + needs;
    Image& image = pictures_[key];
    if (image.px.empty()) {
        image = Image(at.w, kAlienHigh);
        draw_sprite(image, art("32panel01"), {0, 0, 256, 176}, 0, 0);
        draw_sprite(image, art("32panel02"), {0, 0, 256, 72}, 0, 178);
        const Image& face = art("portraits/32" + race + "_128");
        draw_sprite(image, face, {0, 0, face.w, face.h}, 9 + (128 - face.w) / 2, 9 + (126 - face.h) / 2);
        const auto middle = [&](const std::string& text, int x, int y) {
            font_.draw(image, text, x - font_.width(text) / 2, y, kWhite);
        };
        middle(texts_.interface_text(race_text(p->race)), 197, 10);
        middle(std::to_string(cash), 226, 30);
        middle(std::to_string(hire), 226, 54);
        middle(std::to_string(promote), 226, 117);
        // The ring hires, the crossed one fires; the other of the two is dark.
        const Rect upper = button(kHire, ui_.ui_width, ui_.ui_height),
                   lower = button(kFire, ui_.ui_width, ui_.ui_height);
        constexpr int kRing = 1, kCrossed = 95, kDark = 189;
        draw_sprite(image, art("32panelbuttons"), {p->resident ? kDark : kRing, 179, upper.w, upper.h}, upper.x - at.x,
                    upper.y - at.y);
        draw_sprite(image, art("32panelbuttons"), {p->resident ? kCrossed : kDark, 179, lower.w, lower.h},
                    lower.x - at.x, lower.y - at.y);
        for (int n = 0; n < squares; ++n) draw_sprite(image, art("32pip"), {0, 0, 4, 4}, 202, 105 - 8 * n);
        // The star is in the art; it is dark for who cannot be promoted.
        if (!p->resident) {
            const Rect star = button(kPromote, ui_.ui_width, ui_.ui_height);
            for (int y = 0; y < star.h; ++y)
                for (int x = 0; x < star.w; ++x) {
                    uint32_t& pixel = image.at(star.x - at.x + x, star.y - at.y + y);
                    pixel = over(pixel, 0xFF000000u, 150);
                }
        }
        for (int i = 0; i < 7; ++i) {
            const int eighths = p->needs[kShown[i]] * 8 / kNeedMost;
            for (int x = 0; x < eighths * 3; ++x)
                for (int y = 0; y < 3; ++y)
                    image.at(kIconMiddle[i] - 12 + x, 168 + y) = eighths > 2 ? 0xFF30F030u : 0xFFF06040u;
        }
        // A lit star in as many of the five squares as the talent has.
        const char* const talents[] = {"Skill", "Dedication", "Loyalty"};
        for (int i = 0; i < 3; ++i) {
            middle(texts_.interface_text(talents[i]), 45 + 82 * i, 191);
            for (int n = 0; n < std::min(p->talent[static_cast<size_t>(i)], 5); ++n)
                draw_sprite(image, art("32pip"), {0, 0, 4, 4}, 26 + 82 * i + 9 * n, 184);
        }
    }
    out.push_back({&image, ui_.place({at.x, at.y, at.w, kAlienHigh})});

    // The box with the application hangs below and is typed.
    if (cv_peep_ != p->number) {
        cv_peep_ = p->number, cv_since_ = world.round();
        cv_text_ = applications_.text(p->race, p->number);
    }
    const size_t typed =
        std::min(cv_text_.size(), static_cast<size_t>(std::max(0, world.round() - cv_since_)) * kCharsPerRound);
    const std::string shown = std::to_string(p->number) + " " + cv_text_.substr(0, typed);
    if (cv_image_.px.empty() || cv_shown_ != shown) {
        cv_shown_ = shown;
        cv_image_ = Image(256, 240);
        draw_sprite(cv_image_, art("32panel03"), {0, 0, 256, 240}, 0, 0);
        // Broken into lines by the whole text, so that no word jumps while it is typed.
        constexpr int kLeft = 27, kWidth = 202, kTop = 48;
        int x = 0, y = kTop;
        for (size_t i = 0; i < typed;) {
            if (cv_text_[i] == '\n') {
                x = 0, y += kFontCell, ++i;
                continue;
            }
            const size_t end = std::max(i + 1, std::min(cv_text_.find_first_of(" \n", i), cv_text_.size()));
            const std::string word = cv_text_.substr(i, end - i);
            if (x && word != " " && x + font_.width(word) > kWidth) x = 0, y += kFontCell;
            const std::string part = word.substr(0, typed - i);
            if (y + kFontCell <= 230) font_.draw(cv_image_, part, kLeft + x, y, kCyan);
            x += font_.width(part), i = end;
        }
        if (typed < cv_text_.size() && y + kFontCell <= 230)
            for (int down = 1; down < 10; ++down)
                for (int across = 2; across < 5; ++across)
                    cv_image_.at(kLeft + x + across, y + down) = 0xFF000000u | kCyan;
    }
    out.push_back({&cv_image_, ui_.place({at.x, at.y + kCvAt, 256, 240})});
}

void Hand::draw_crate(const World& world, std::vector<Layer>& out) {
    const std::optional<Rect> at = crate_window(world);
    if (!at) return;
    const PortablePlacement& crate = world.portables[static_cast<size_t>(opened(world))];
    const std::string name = crate_name(crate);
    Image& image = pictures_["crate " + crate.type + " " + name];
    if (image.px.empty()) {
        image = Image(at->w, at->h);
        draw_sprite(image, art("crates/32cargopanel01"), {0, 0, 128, 128}, 0, 0);
        // The icons lie four by four; the third of the third row stands for all that is not known.
        const Rect cell = crate.type == "scutter_crate"          ? Rect{1, 3}
                          : crate.type == "hard_plan_crate"      ? Rect{2, 3}
                          : crate.type == "furniture_crate"      ? Rect{3, 3}
                          : crate.type == "furniture_plan_crate" ? Rect{3, 3}
                          : crate.type == "technology_crate"     ? Rect{0, 1}
                                                                 : Rect{0, 2};
        draw_sprite(image, art("crates/32allcrates"), {cell.x * 64, cell.y * 64, 64, 64}, 32, 32);
        font_.draw(image, name, (128 - font_.width(name)) / 2, 103, kCyan);
    }
    out.push_back({&image, ui_.place(*at)});
}

void Hand::draw_door(const World& world, std::vector<Layer>& out) {
    const auto add = [&](const Rect& r, const Image& image) { out.push_back({&image, ui_.place(r)}); };
    for (const auto& [at, lock] : door_buttons(world)) {
        if (lock != Lock::kBuy) {
            // Greyed while there is no security scuzzer to do it.
            const bool none = world.police_count() == world.cargo(kBeamedScuzzer, kPoliceScutter) &&
                              lock != Lock::kUnlock && lock != Lock::kLock;
            const bool taking = world.lock_order() && world.lock_order()->what == Lock::kCapture;
            const std::string name = lock == Lock::kBreach                          ? "force unlock"
                                     : lock == Lock::kCapture                       ? "attack01"
                                     : lock == Lock::kUnlock                        ? "unlock"
                                     : lock == Lock::kRelock || lock == Lock::kLock ? "lock"
                                     : taking                                       ? "dontattack"
                                                                                    : "cancel force lock";
            const bool grey = none && lock != Lock::kCancel && name != "dontattack";
            const std::string key = "door icons/32" + name + (grey ? " g" : "");
            Image& image = pictures_["bulkhead " + key];
            if (image.px.empty()) {
                image = Image(at.w, at.h);
                draw_sprite(image, art(key), {0, 0, at.w, at.h}, 0, 0);
            }
            add(at, image);
            continue;
        }
        // The price stands in the bar at the foot of the picture, red while the energy is short (exe 0x569E10).
        const std::string price = std::to_string(world.segment_price());
        const bool short_of = world.energy.stored < world.segment_price();
        Image& image = pictures_["bulkhead button " + price + (short_of ? "*" : "")];
        if (image.px.empty()) {
            image = Image(at.w, at.h);
            draw_sprite(image, art("door icons/32unlock price"), {0, 0, at.w, at.h}, 0, 0);
            font_.draw(image, price, (at.w - font_.width(price)) / 2, kPriceTop, short_of ? kRed : kWhite);
        }
        add(at, image);
    }
}

void Hand::draw(const World& world, std::vector<Layer>& out) {
    const auto add = [&](const Rect& r, const Image& image) { out.push_back({&image, ui_.place(r)}); };
    for (int i = 0; i < kBufferSlots && !world.buffer.empty(); ++i) {
        const bool filled = i < static_cast<int>(world.buffer.size()), marked = i == selected_;
        const Image* icon = nullptr;
        std::string what;
        if (filled) {
            what = cargo_icon(world.buffer[static_cast<size_t>(i)].type, world.buffer[static_cast<size_t>(i)].content);
            icon = &art("Pattern Buffer Icons/" + what);
        }
        add(slot(i, ui_.ui_width, ui_.ui_height),
            picture((marked ? "*slot " : " slot ") + what, slot(i), "", icon, kWhite, marked ? kMarkBack : kSlotBack));
    }
    // What the chosen crate holds, or the room of the menu's blueprint.
    if (const PortablePlacement* const chosen = crate(world)) {
        const std::string name = crate_name(*chosen);
        const Rect at{40, ui_.ui_height - 44, 146, 18};
        add(at, picture("what " + name, at, name, nullptr, kCyan, kListBack));
    }
    for (const auto& [which, label] : kCorner) {
        if (!shown(world, which)) continue;
        const Rect r = button(which, ui_.ui_width, ui_.ui_height);
        add(r, picture(std::string("button ") + label, r, label, nullptr, kWhite, kMarkBack));
    }
    draw_window(world, out);
    draw_room(world, out);
    draw_room_panel(world, out);
    draw_factory(world, out);
    draw_hold(world, out);
    draw_alien(world, out);
    draw_crate(world, out);
}

}  // namespace startopia
