// The panel a room has of its own over its window (the exe, RoomPanel::Show, 0x54C220): the price everywhere, who
// sleeps in a berth (0x55A630) or motel (0x55BE20), what feeds the dine-o-mat (0x558560), the stock of a shop or sick
// bay, the button of the laboratory (0x560EC0).
#include <algorithm>
#include <cstdio>

#include "world/hand.h"

namespace startopia {
namespace {

// Which part of its sheet a panel is, how far right of the window it starts and how far it reaches down over it, where
// the price field and the left edges of its arrows are and how high these stand.
struct Upper {
    const char* sheet;
    int sheet_x, sheet_y, wide, high, x, overlap, field_x, field_y, left, right, arrow_y;
};
constexpr Upper kPricePanel{"32berth", 0, 164, 147, 49, 6, 11, 0x33, 0x13, 0x25, 0x64, 0x18};
constexpr Upper kBerthPanel{"32berth", 1, 7, 146, 144, 7, 12, 0x32, 0x73, 0x24, 0x63, 0x77};
constexpr Upper kVendorPanel{"32dino", 1, 1, 146, 128, 7, 12, 0x32, 0x62, 0x24, 0x63, 0x66};
constexpr Upper kShopPanel{"32manage-7", 63, 126, 146, 70, 7, 12, 0x32, 0x29, 0x24, 0x63, 0x2d};
constexpr Upper kLabPanel{"32room", 0, 0, 146, 253, 7, 10, 0, 0, 0, 0, 0};  // it has no price
constexpr int kFieldWide = 0x2e, kArrowWide = 11, kArrowHigh = 10, kStockWide = 61;
constexpr uint32_t kPriceColour = 0xADF6A9, kNameColour = 0xF0F0F0;

// Berth and motel: the sleeper's picture, the arrows to the pods beside it, the bar of the text field, the text's box.
constexpr Rect kPortrait{0x3a, 0xc, 32, 32}, kPrevious{0x19, 0x19, 19, 20}, kNext{0x66, 0x19, 19, 20};
constexpr Rect kName{15, 62, 103, 33};
// Dine-o-mat: the switches of its foods, top to bottom, the colour each lights up in, and the two gauges.
constexpr Rect kSwitches[World::kFoods] = {{58, 9, 29, 21}, {58, 38, 29, 21}, {58, 67, 29, 21}};
constexpr uint32_t kLit[World::kFoods] = {0x800000, 0x008000, 0x0000C0};
constexpr const char* kFoodNames[World::kFoods] = {"EnergyFood", "CargoFood", "OreFood"};
// Laboratory: its only button, and the frame around that.
constexpr Rect kChartButton{0x15, 0x43, 0x6b, 0x15}, kChartFrame{147, 107, 107, 21};
constexpr uint32_t kChartColour = 0x8CFFB4;
struct Gauge {
    World::Food food;
    Rect at;
    int sheet_x;  // its full bar on 32dino, 6 x 38 from y 2
};
constexpr Gauge kGauges[] = {{World::kCargoFood, {0x1a, 0x1e, 6, 37}, 246},
                             {World::kOreFood, {0x72, 0x1e, 6, 37}, 238}};

// Only the rooms of the engine; the collector and so on have none or one that is not built.
const Upper* upper_of(const std::string& type) {
    if (type == "port" || type == "lavotron" || type == "love_nest" || type == "disco" || type == "holosuite" ||
        type == "orophux" || type == "casino" || bar_room(type))
        return &kPricePanel;
    if (type == "berth" || hotel_stars(type)) return &kBerthPanel;
    if (type == "vendor") return &kVendorPanel;
    if (type == "sick_bay" || type == "shop_general" || type == "shop_music") return &kShopPanel;
    if (type == "laboratory") return &kLabPanel;
    return nullptr;
}

// A finished room's (SHOW_ROOM_PANELS_ON_BLUEPRINTS is 0).
const Upper* upper(const World& world, int room) {
    if (room < 0 || !world.rooms()[static_cast<size_t>(room)].built()) return nullptr;
    return upper_of(world.rooms()[static_cast<size_t>(room)].at.type);
}

Rect upper_at(const Upper& u, int ui_width, int ui_height) {
    const Rect foot = panel_at(ui_width, ui_height);
    return {foot.x + u.x, foot.y - u.high + u.overlap, u.wide, u.high};
}

Rect moved(const Rect& r, const Rect& by) {
    return {by.x + r.x, by.y + r.y, r.w, r.h};
}

// The number of a race's portrait in Pattern Buffer Icons, "2" for the salt hog, as the exe counts them.
std::string portrait_number(const std::string& race) {
    const std::string& name = race == kPenitent ? "zedem_monk" : race;
    if (name == "male_siren") return "9m";
    const auto found = std::find(std::begin(kRaces), std::end(kRaces), name);
    const int index = static_cast<int>(found - std::begin(kRaces));
    return std::to_string(name == "gem_slug" ? 10 : index + 2);
}

}  // namespace

Rect panel_at(int ui_width, int ui_height) {
    return {ui_width * 68 / 100, ui_height * 57 / 100 + 66, 162, 95};
}

std::optional<std::array<Rect, 2>> Hand::price_buttons(const World& world) const {
    const Upper* u = upper(world, room_);
    if (!u || u == &kLabPanel) return std::nullopt;
    const Rect at = upper_at(*u, ui_.ui_width, ui_.ui_height);
    return std::array<Rect, 2>{Rect{at.x + u->left, at.y + u->arrow_y, kArrowWide, kArrowHigh},
                               Rect{at.x + u->right, at.y + u->arrow_y, kArrowWide, kArrowHigh}};
}

std::optional<Rect> Hand::chart_button(const World& world) const {
    if (upper(world, room_) != &kLabPanel) return std::nullopt;
    return moved(kChartButton, upper_at(kLabPanel, ui_.ui_width, ui_.ui_height));
}

int Hand::pod(const World& world) const {
    const Room& room = world.rooms()[static_cast<size_t>(room_)];
    const int shown = pod_room_ == room_ ? pod_ : 0;
    if (hotel_stars(room.at.type)) return shown;
    // The bunks are fittings of the room; the panel counts them alone.
    int left = shown;
    for (size_t i = 0; i < room.at.fittings.size(); ++i)
        if (room.at.fittings[i].type == "bunk" && left-- == 0) return static_cast<int>(i);
    return -1;
}

void Hand::step_pod(const World& world, int direction) {
    const Room& room = world.rooms()[static_cast<size_t>(room_)];
    if (pod_room_ != room_) pod_ = 0, pod_room_ = room_;
    if (hotel_stars(room.at.type)) {  // on to the next compartment with a guest (the exe, 0x55C430)
        const int count = World::compartments(room.at.type);
        for (int i = 1; i < count; ++i) {
            const int next = (pod_ + direction * i + count) % count;
            if (!world.sleeper(static_cast<size_t>(room_), next)) continue;
            pod_ = next;
            return;
        }
        return;
    }
    const int bunks = static_cast<int>(std::count_if(room.at.fittings.begin(), room.at.fittings.end(),
                                                     [](const Fitting& f) { return f.type == "bunk"; }));
    if (bunks) pod_ = (pod_ + direction + bunks) % bunks;
}

std::string Hand::room_panel_hint(const World& world) const {
    if (const auto chart = chart_button(world)) return chart->contains(ui_x_, ui_y_) ? "ShowTechTree" : "";
    const auto arrows = price_buttons(world);
    if (!arrows) return "";
    if ((*arrows)[0].contains(ui_x_, ui_y_)) return "DecreasePrice";
    if ((*arrows)[1].contains(ui_x_, ui_y_)) return "IncreasePrice";
    const Upper& u = *upper(world, room_);
    const Rect at = upper_at(u, ui_.ui_width, ui_.ui_height);
    for (int i = 0; &u == &kVendorPanel && i < World::kFoods; ++i)
        if (moved(kSwitches[i], at).contains(ui_x_, ui_y_)) return kFoodNames[i];
    if (&u == &kBerthPanel && moved(kPortrait, at).contains(ui_x_, ui_y_) && pod(world) >= 0 &&
        world.sleeper(static_cast<size_t>(room_), pod(world)))
        return "EjectOccupant";
    return "";
}

std::optional<bool> Hand::press_room_panel(World& world) {
    if (const auto chart = chart_button(world)) {
        if (chart->contains(ui_x_, ui_y_)) {  // the window makes room for the chart (the exe, 0x561510)
            chart_ = true;
            cancel(world);
            return false;
        }
        const Rect at = upper_at(kLabPanel, ui_.ui_width, ui_.ui_height);
        const bool below = panel_at(ui_.ui_width, ui_.ui_height).contains(ui_x_, ui_y_);
        return at.contains(ui_x_, ui_y_) && !below ? std::optional<bool>(false) : std::nullopt;
    }
    const auto arrows = price_buttons(world);
    if (!arrows) return std::nullopt;
    const auto sound = [&](const char* name) {
        sounds_.push_back(std::string("data/sfx/hi/sfx/panel/general/") + name + ".TFA");
    };
    for (int i = 0; i < 2; ++i) {
        if (!(*arrows)[static_cast<size_t>(i)].contains(ui_x_, ui_y_)) continue;
        const bool changed = world.step_price(static_cast<size_t>(room_), i ? 1 : -1);
        sound(!changed ? "error" : i ? "increaseprice" : "decreaseprice");
        return changed;
    }
    const Upper& u = *upper(world, room_);
    const Rect at = upper_at(u, ui_.ui_width, ui_.ui_height);
    if (!at.contains(ui_x_, ui_y_) || panel_at(ui_.ui_width, ui_.ui_height).contains(ui_x_, ui_y_)) return std::nullopt;
    // ponytail: no sound at the food switches, the original's samples for them have no files in the data.
    for (int i = 0; &u == &kVendorPanel && i < World::kFoods; ++i) {
        if (!moved(kSwitches[i], at).contains(ui_x_, ui_y_)) continue;
        world.switch_food(static_cast<size_t>(room_), static_cast<World::Food>(i));
        return true;
    }
    if (&u == &kBerthPanel) {
        for (const auto& [rect, direction] : {std::pair(kPrevious, -1), std::pair(kNext, 1)}) {
            if (!moved(rect, at).contains(ui_x_, ui_y_)) continue;
            step_pod(world, direction);
            return true;
        }
        if (moved(kPortrait, at).contains(ui_x_, ui_y_) && pod(world) >= 0)
            return world.wake(world.sleeper(static_cast<size_t>(room_), pod(world)));
    }
    return false;  // the rest of the panel takes the click
}

void Hand::draw_dine(const World& world, Image& image) {
    const Room& room = world.rooms()[static_cast<size_t>(room_)];
    for (const Gauge& g : kGauges) {
        const int most = std::max(1, world.food_max(g.food));
        const int high = g.at.h * std::clamp(room.food[static_cast<size_t>(g.food)], 0, most) / most;
        draw_sprite(image, art("32dino"), {g.sheet_x, 2 + g.at.h - high, g.at.w, high}, g.at.x, g.at.y + g.at.h - high);
    }
    // A food switched on glows in its colour.
    for (int i = 0; i < World::kFoods; ++i) {
        if (!(room.feeds & 1 << i)) continue;
        const Rect& r = kSwitches[i];
        for (int y = r.y; y < r.y + r.h; ++y)
            for (int x = r.x; x < r.x + r.w; ++x) image.at(x, y) = over(image.at(x, y), kLit[i]);  // no alpha: it adds
    }
}

// Its sheet, the price with its arrows and what the room has of its own.
void Hand::draw_room_panel(const World& world, std::vector<Layer>& out) {
    const Upper* u = upper(world, room_);
    if (!u) return;
    if (u == &kLabPanel) {
        Image& image = pictures_["upper lab"];
        if (image.px.empty()) {
            image = Image(u->wide, u->high);
            draw_sprite(image, art(u->sheet), {u->sheet_x, u->sheet_y, u->wide, u->high}, 0, 0);
            draw_sprite(image, art(u->sheet), kChartFrame, kChartButton.x, kChartButton.y);
            const std::string label = texts_.interface_text("LabTechTree");
            font_.draw(image, label, kChartButton.x + (kChartButton.w - font_.width(label)) / 2,
                       kChartButton.y + (kChartButton.h - font_.height()) / 2, kChartColour);
        }
        out.push_back({&image, ui_.place(upper_at(*u, ui_.ui_width, ui_.ui_height))});
        return;
    }
    const Room& room = world.rooms()[static_cast<size_t>(room_)];
    const bool stocked = u == &kShopPanel;
    const int stock =
        stocked ? kStockWide * std::clamp(room.units, 0, world.stock_max(room)) / std::max(1, world.stock_max(room))
                : 0;
    char price[16];
    std::snprintf(price, sizeof(price), "%05d", world.visit_price(room));

    // Who lies in the pod shown; an empty one shows the noise of a screen.
    const Peep* guest = nullptr;
    std::string face, name;
    if (u == &kBerthPanel) {
        const int place = pod(world);
        const int number = place < 0 ? 0 : world.sleeper(static_cast<size_t>(room_), place);
        for (const Peep& p : world.peeps())
            if (number && p.number == number) guest = &p;
        face =
            guest ? "portrait" + portrait_number(guest->race) : "portraitfuzz0" + std::to_string(1 + world.round() % 3);
        if (guest) name = applications_.of(guest->race, guest->number).name;
    }
    const int rank = guest && guest->resident ? guest->rank : 0;

    std::string key = std::string("upper ") + u->sheet + " " + room.at.type + " " + price + " " +
                      std::to_string(stock) + " " + face + " " + std::to_string(rank) + " " + name;
    if (u == &kVendorPanel) {
        key += " " + std::to_string(room.feeds);
        for (const int left : room.food) key += " " + std::to_string(left);
    }
    Image& image = pictures_[key];
    if (image.px.empty()) {
        image = Image(u->wide, u->high);
        draw_sprite(image, art(u->sheet), {u->sheet_x, u->sheet_y, u->wide, u->high}, 0, 0);
        draw_sprite(image, art("32dino"), {142, 129, kArrowWide, kArrowHigh}, u->left, u->arrow_y);
        draw_sprite(image, art("32dino"), {152, 129, kArrowWide, kArrowHigh}, u->right, u->arrow_y);
        font_.draw(image, price, u->field_x + (kFieldWide - font_.width(price)) / 2, u->field_y, kPriceColour);
        if (u == &kPricePanel || u == &kBerthPanel)
            for (const int x : {u == &kPricePanel ? 0xf : 0xe, 0x64})
                draw_sprite(image, art("32berth"), {89, 215, 34, 11}, x, u == &kPricePanel ? 0xb : 0x6a);
        if (stocked) {
            const Image& icon = art(std::string("Pattern Buffer Icons/32cargo_") +
                                    (room.at.type == "sick_bay" ? "medical_supply" : "industrial"));
            draw_sprite(image, icon, {0, 0, icon.w, icon.h}, 0xe, 10);
            draw_sprite(image, art(u->sheet), {63, 198, stock, 5}, 0x3a, 0x16);
        }
        if (u == &kVendorPanel) draw_dine(world, image);
        if (u == &kBerthPanel) {
            const Image& portrait = art("Pattern Buffer Icons/32" + face);
            draw_sprite(image, portrait, {0, 0, portrait.w, portrait.h}, kPortrait.x, kPortrait.y);
            draw_sprite(image, art("32berth"), {150, 129, kPrevious.w, kPrevious.h}, kPrevious.x, kPrevious.y);
            draw_sprite(image, art("32berth"), {171, 129, kNext.w, kNext.h}, kNext.x, kNext.y);
            // ponytail: the bar of the text field never moves, a name always fits.
            draw_sprite(image, art("32berth"), {121, 67, 10, 35}, 0x78, 0x3b);
            // A long name goes on in the next line.
            const size_t cut = font_.width(name) > kName.w ? name.rfind(' ') : std::string::npos;
            font_.draw(image, name.substr(0, cut), kName.x, kName.y, kNameColour);
            if (cut != std::string::npos)
                font_.draw(image, name.substr(cut + 1), kName.x, kName.y + font_.height(), kNameColour);
            for (int i = 0; i < rank; ++i) draw_sprite(image, art("32berth"), {29, 230, 5, 7}, 59 + 5 * i, 48);
        }
    }
    out.push_back({&image, ui_.place(upper_at(*u, ui_.ui_width, ui_.ui_height))});
}

}  // namespace startopia
