#include "autopilot.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include <re/log.h>

#include "gfx/raster.h"
#include "world/projection.h"

namespace startopia {
namespace {

constexpr int kRead = 2 * Autopilot::kFramesPerSecond;  // a message stays two seconds before it is ticked
constexpr int kAfterClick = Autopilot::kFramesPerSecond / 4;
constexpr size_t kOrdersAhead = 4;  // crates in the factory's queue
// Where it looks from: high up, a quarter turn down, towards the near wall.
constexpr int kPitch = 256;
// Rounds in which something was waiting for a click and no click achieved it: it gives up.
constexpr int kStuck = 600 * World::kRoundsPerSecond;
constexpr int kPrison = 11;  // the folder of mission 4
constexpr int kLab = 12;     // the folder of mission 5
constexpr int kTooLong = 2 * 3600 * World::kRoundsPerSecond;

int cell_of(float v) {
    return static_cast<int>(std::floor(v / kCellSize));
}

// Built or waiting for the scuzzers.
bool under_way(const World& world, const std::string& type) {
    return world.standing(type) > world.count(type);
}

int residents(const World& world, const char* race) {
    return static_cast<int>(std::count_if(world.peeps().begin(), world.peeps().end(),
                                          [&](const Peep& p) { return p.resident && p.race == race; }));
}

// The first spot a room fits, from the near wall on; a room of free size drawn five by five and furnished, the door in
// the near wall and the pieces along the far one.
std::optional<RoomPlacement> spot(const World& world, const std::string& type) {
    if (type == "brig") return brig_plan(world, 5);
    RoomPlacement room{type, 0, 0, Deck::kSub, 0};
    if (room_scalable(type)) room.along = room.across = 5;
    if (type == "laboratory") room.along = 8;
    for (room.y = 1; room.y < kSegmentCellsAcross - 1; ++room.y)
        for (room.x = world.span().first_cell() + 1; room.x < world.span().end_cell() - 1; ++room.x)
            for (room.quarter_turns = 0; room.quarter_turns < (room_scalable(type) ? 1 : 4); ++room.quarter_turns) {
                if (!world.can_place(room)) continue;
                if (!room_scalable(type)) return room;
                const std::string piece = room_furniture(type).at(0);
                room.fittings = {{"door", room.x + 2, room.y, 0}};
                // The analyser in a near corner, the benches, one for every scientist, along the far wall, and the
                // projector, without which the script sends no trader.
                if (type == "laboratory") {
                    room.fittings = {{"door", room.x + 6, room.y, 0}, {piece, room.x, room.y, 0}};
                    for (int i = 1; i < room.along; ++i)
                        room.fittings.push_back({"lab_bench", room.x + i, room.y + 4, 2});
                    room.fittings.push_back({"projector", room.x + 4, room.y + 1, 0});
                } else if (piece == "bunk")
                    for (int i = 0; i < 5; ++i) room.fittings.push_back({piece, room.x + i, room.y + 4, 2});
                else
                    room.fittings.insert(room.fittings.end(), {{piece, room.x + 1, room.y + 3, 0},
                                                               {"waiting_couch", room.x + 4, room.y + 1, 0},
                                                               {"waiting_couch", room.x + 4, room.y + 2, 0},
                                                               {"waiting_couch", room.x + 4, room.y + 3, 0}});
                if (piece == "health_charts" && world.can_furnish("dispenser"))
                    room.fittings.push_back({"dispenser", room.x + 3, room.y + 4, 2});
                return room;
            }
    return std::nullopt;
}

// How many of a kind of room it wants, and how many of a race in its pay.
int wanted(const StationPlay& play, const std::string& type) {
    if (play.mission == 3) return 0;  // every energy goes into the goods
    if (play.mission == kPrison) return type == "securitycontrol" || type == "sick_bay" ? 1 : 2;
    if (play.mission == kLab) {
        if (type == "vendor" || type == "lavotron" || type == "berth") return 2;
        return type == "laboratory" || type == "workshop" || type == "charger" || type == "collector_node";
    }
    if (type == "brig" || type == "securitycontrol") return 0;
    if (play.mission != 2) return type == "sick_bay" ? 1 : 2;
    return type == "sick_bay" || type == "lavotron" ? 5 : 3;
}

int hands(const StationPlay& play, const std::string& race) {
    if (play.mission == 2) return race == "grey" ? 8 : 0;
    if (play.mission == 3) return race == "targ" ? 1 : race == "salt_hog" && play.world.count("workshop") ? 4 : 0;
    if (play.mission == kPrison) return race == "gor" ? 6 : race == "grey" ? 2 : 0;
    if (play.mission == kLab) return race == "salt_hog" && play.world.count("workshop") ? 4 : 0;
    if (race == "grey") return play.world.count("sick_bay") ? 1 : 0;
    return race == "salt_hog" && play.script.variable("speechcount") >= 12 ? 6 : 0;
}

// What the goods on the floor and in the buffer would bring at the usual price.
int stock_value(const World& world) {
    int sum = 0;
    for (const auto* crates : {&world.portables, &world.buffer})
        for (const PortablePlacement& p : *crates)
            if (World::goods(p.type)) sum += world.list_price(p.type, p.content);
    return sum;
}

// Mission 3 makes luxury goods, which sell for nearly twice what they cost there, until the goal is in sight.
bool factory_pays(const World& world) {
    return world.energy.stored > 30000 && world.energy.stored + stock_value(world) < 100000;
}

// Whether the analyser would discover something new with that crate, which no laboratory is at already.
bool fresh(const World& world, const std::string& type, const std::string& content) {
    PortablePlacement crate;
    crate.type = type, crate.content = content;
    const std::string lesson = world.lesson(crate);
    return !lesson.empty() && !world.knows("@" + lesson) &&
           std::none_of(world.rooms().begin(), world.rooms().end(), [&](const Room& r) { return r.studies == lesson; });
}

// Mission 5: a crate for the analyser, and not one the station has another use for.
// Whether the station still wants the room of that plan: the script gives collector and port as crates.
bool to_build(const StationPlay& play, const std::string& type) {
    const bool needed = type == "collector" || type == "port";
    return play.world.standing(type) < (needed ? 1 : wanted(play, type));
}

bool material(const StationPlay& play, const PortablePlacement& crate) {
    const World& world = play.world;
    if (crate.type == "technology_crate") return false;
    if (crate.type == "hard_plan_crate" && to_build(play, crate.content)) return false;
    if (crate.type == "scutter_crate" && world.scutter_count() < 2) return false;
    return fresh(world, crate.type, crate.content);
}

const Room* free_analyser(const World& world) {
    for (const Room& room : world.rooms())
        if (room.at.type == "laboratory" && room.working() && room.studies.empty()) return &room;
    return nullptr;
}

bool recycler_works(const World& world) {
    return std::any_of(world.rooms().begin(), world.rooms().end(),
                       [](const Room& r) { return r.at.type == "recycler" && r.working(); });
}

// "sick_bay" as a caption names it.
std::string words(std::string type) {
    std::replace(type.begin(), type.end(), '_', ' ');
    return type;
}

void say(const std::string& line) {
    re::log_line("autopilot: %s", line.c_str());
    std::fprintf(stderr, "autopilot: %s\n", line.c_str());
    std::fflush(stderr);
}

}  // namespace

void Autopilot::click(int x, int y) {
    send_({Input::Kind::kMove, x, y});
    send_({Input::Kind::kPress, x, y});
    send_({Input::Kind::kRelease, x, y});
    wait_ = kAfterClick;
}

void Autopilot::click(const StationPlay& play, const Rect& r) {
    const re::ViewRect at = play.layout().place(r);
    click(at.x + at.w / 2, at.y + at.h / 2);
}

void Autopilot::menu(const FrontEnd& front, const Layout& layout) {
    if (wait_ > 0) --wait_;
    if (wait_ > 0 || front.animating() || front.started_mission() >= 0) return;
    using Id = FrontEnd::Id;
    const std::vector<FrontEnd::Control> controls = front.controls();
    const auto press = [&](Id id, int row = -1) {
        for (const FrontEnd::Control& c : controls) {
            if (c.id != id || c.row != row || !c.enabled) continue;
            click(static_cast<int>(layout.x + (c.hit.x + c.hit.w / 2.0f) * layout.scale),
                  static_cast<int>(layout.y + (c.hit.y + c.hit.h / 2.0f) * layout.scale));
            wait_ = kFramesPerSecond / 2;
            return true;
        }
        return false;
    };
    switch (front.screen()) {
        case Screen::kProfile:
            step_ = "Choosing a profile";
            // Forward works once a profile is chosen; without one, a new one is typed.
            if (!press(Id::kForward) && !press(Id::kRow, 0)) press(Id::kNew);
            break;
        case Screen::kNewProfile:
            step_ = "Creating a profile";
            for (const char* c = "Autopilot\r"; *c; ++c) send_({Input::Kind::kChar, 0, 0, *c});
            break;
        case Screen::kMain:
            step_ = "Main menu";
            press(Id::kPlayMissions);
            break;
        case Screen::kMissions: {
            step_ = "Choosing the mission";
            if (press(Id::kForward)) break;  // the only row it ever chooses is mission 1
            const std::vector<Mission> missions = front.missions();
            for (size_t i = 0; i < missions.size(); ++i)
                if (missions[i].folder == 1) press(Id::kRow, static_cast<int>(i));
            break;
        }
        default:
            failure_ = "a menu it does not know";
            say(failure_);
            finished_ = true;
    }
}

CameraInput Autopilot::station(const StationPlay& play) {
    if (finished_) return {};
    const World& world = play.world;
    if (world.round() > kTooLong || world.round() - last_click_round_ > kStuck) {
        const Hand& hand = play.hand;
        failure_ = "stuck in round " + std::to_string(world.round()) + ": speechcount " +
                   std::to_string(play.script.variable("speechcount")) + ", stage " +
                   std::to_string(play.script.variable("stage")) + ", " + std::to_string(world.portables.size()) +
                   " crates on the floor, " + std::to_string(world.buffer.size()) + " in the buffer, slot " +
                   std::to_string(hand.selected()) + (hand.unpacking() ? ", blueprint" : "") +
                   (hand.draft() ? ", floor plan" : "") + (plan_ ? ", placing " + plan_->type : std::string());
        say(failure_);
        finished_ = true;
        return {};
    }
    if (wait_ > 0) {
        --wait_;
        return keys_;
    }
    keys_ = CameraInput();
    act(play);
    return keys_;
}

std::optional<Autopilot::Point> Autopilot::find(const StationPlay& play, float height,
                                                const std::function<bool(const Vec3&)>& wanted) {
    const Layout& l = play.layout();
    // Away from the energy display, the pattern buffer and the buttons at the edges, and beside the build window.
    const re::ViewRect area = l.place({100, 40, l.ui_width - 150, l.ui_height - 70});
    const bool window = play.hand.draft() || play.hand.menu();
    const Rect corner = Hand::row(0, 6, l.ui_width, l.ui_height);
    // Every sixth pixel. Its ray only changes with the view, which mostly rests: worked out anew for every search, the
    // rays were most of a run's processor time.
    const Camera& c = play.seen();
    const std::array<float, 13> view{c.position.x,
                                     c.position.y,
                                     c.position.z,
                                     c.yaw + c.yaw_part,
                                     c.pitch + c.pitch_part,
                                     height,
                                     static_cast<float>(area.x),
                                     static_cast<float>(area.y),
                                     static_cast<float>(area.w),
                                     static_cast<float>(area.h),
                                     l.x,
                                     l.y,
                                     l.scale};
    if (view != view_) {
        view_ = view;
        rays_.clear();
        for (int y = area.y; y < area.y + area.h; y += 6)
            for (int x = area.x; x < area.x + area.w; x += 6)
                if (const std::optional<Vec3> at = pick(c, l.scene_x(x), l.scene_y(y), height))
                    rays_.push_back({{x, y}, *at});
    }
    std::vector<Point> hits;
    for (const Seen& s : rays_) {
        if (window && l.ui_x(s.pixel[0]) >= corner.x && l.ui_y(s.pixel[1]) >= corner.y - 4) continue;
        if (wanted(s.floor)) hits.push_back(s.pixel);
    }
    if (hits.empty()) return std::nullopt;
    // The hit nearest the middle of all, as far from the edges of what is asked for as can be.
    long long sx = 0, sy = 0;
    for (const Point& p : hits) sx += p[0], sy += p[1];
    const int mx = static_cast<int>(sx / static_cast<long long>(hits.size())),
              my = static_cast<int>(sy / static_cast<long long>(hits.size()));
    return *std::min_element(hits.begin(), hits.end(), [&](const Point& a, const Point& b) {
        return std::hypot(a[0] - mx, a[1] - my) < std::hypot(b[0] - mx, b[1] - my);
    });
}

bool Autopilot::click_floor(const StationPlay& play, float height, float x, float y,
                            const std::function<bool(const Vec3&)>& wanted) {
    if (const std::optional<Point> p = find(play, height, wanted)) {
        click((*p)[0], (*p)[1]);
        return true;
    }
    // Held keys bring the point towards where the upper middle of the picture looks.
    const Camera& camera = play.seen();
    const std::optional<Vec3> look = pick(camera, kSceneWidth / 2, kSceneHeight * 3 / 10);
    if (!look) return false;
    const float dx = x * kCellSize - look->x, dy = y * kCellSize - look->y;
    const float angle = camera.yaw * kPi / 1024;
    const float ahead = -std::sin(angle) * dx - std::cos(angle) * dy,
                aside = std::cos(angle) * dx - std::sin(angle) * dy;
    keys_.forward = ahead > kCellSize;
    keys_.back = ahead < -kCellSize;
    keys_.right = aside > kCellSize;
    keys_.left = aside < -kCellSize;
    return false;
}

bool Autopilot::click_cell(const StationPlay& play, float height, int x, int y) {
    return click_floor(play, height, x + 0.5f, y + 0.5f,
                       [=](const Vec3& at) { return cell_of(at.x) == x && cell_of(at.y) == y; });
}

void Autopilot::act(const StationPlay& play) {
    const World& world = play.world;
    const MissionRun& script = play.script;
    const Hand& hand = play.hand;
    if (world.segments() > 1) {
        const bool rubbish = world.cargo("junk") > 0 || !world.litter().empty();
        littered_ = littered_ || rubbish;
        if (littered_ && !rubbish && !cleared_) {
            cleared_ = true;
            say("round " + std::to_string(world.round()) + ": all rubbish is cleared");
        }
    }
    if (play.panel.end_shown()) {
        finished_ = true;
        if (script.result() != MissionRun::Result::kWon)
            failure_ = "the mission is lost: " + script.result_key();
        else if (play.mission == 1 &&
                 (world.segments() < 2 || !recycler_works(world) || !cleared_ || world.resident_count() < 4))
            failure_ = "won without the second segment, its recycler, the rubbish cleared or four residents";
        say(failure_.empty() ? "mission " + std::to_string(play.mission) + " won in round " +
                                   std::to_string(world.round()) + ", " + script.result_key()
                             : failure_);
        return;
    }
    const std::optional<Trade>& trade = script.trade();
    if (trade && trade->open) {
        last_click_round_ = world.round();
        step_ = "Trading";
        const std::vector<Goods>& goods = trade->goods;
        if (play.mission == 3 && deal(play, *trade)) return;
        if (play.mission == kPrison && equip(play, *trade)) return;
        if (play.mission == kLab && stock_up(play, *trade)) return;
        // In mission 2 the energy goes to the sick bays.
        for (size_t i = 0; play.mission == 1 && i < std::min(goods.size(), MissionPanel::kTradeRows); ++i)
            if (goods[i].stock && world.energy.stored >= goods[i].price) return click(play, play.panel.trade_item(i));
        return right_click();
    }
    if (const Message* m = script.shown()) {
        last_click_round_ = world.round();
        if (m->number != message_) {
            message_ = m->number, reading_ = 0;
            say("round " + std::to_string(world.round()) + ": message " +
                (m->keys.empty() ? std::string("of the trader") : m->keys.front()) + ", energy " +
                std::to_string(world.energy.stored));
        }
        step_ = "Reading a message";
        if (++reading_ >= kRead && !speaking_) click(play, play.panel.tick_button());
        return;
    }

    // Where the camera looks from, set up once and again after the script has moved it.
    const Camera& camera = play.camera;
    if (camera.gliding()) return;
    const int turn = ((0 - camera.yaw + 1024) & 2047) - 1024, tilt = kPitch - camera.pitch;
    if (std::abs(turn) > 24 || std::abs(tilt) > 24 || -camera.position.z < camera.max_height - 100) {
        const auto mouse = [](int off) { return std::max(-40.0f, std::min(40.0f, off * 0.25f)); };
        keys_.look_x = -mouse(turn);
        keys_.look_y = mouse(tilt);
        keys_.up = -camera.position.z < camera.max_height - 100;
        return;
    }

    if (hand.factory() >= 0) {
        const Room& room = world.rooms()[static_cast<size_t>(hand.factory())];
        const std::vector<Product> products = world.products();
        const auto luxury = std::find_if(products.begin(), products.end(), [&](const Product& p) {
            return play.mission == kLab ? to_make(play, p) : p.type == "luxury_item_crate";
        });
        if (luxury == products.end() || room.queue.size() >= kOrdersAhead ||
            !(play.mission == kLab || factory_pays(world)))
            return right_click();
        last_click_round_ = world.round();
        step_ = "Ordering from the factory";
        click(play, Hand::row(static_cast<int>(luxury - products.begin()),
                              static_cast<int>(products.size()) + (room.queue.empty() ? 0 : 1), play.layout().ui_width,
                              play.layout().ui_height));
    } else if (hand.draft()) {
        step_ = "Furnishing the room";
        if (!finish_room(play)) right_click();
    } else if (hand.unpacking()) {
        step_ = plan_ ? "Placing the " + words(plan_->type) : std::string("Unpacking a crate");
        if (!place_blueprint(play)) right_click();
    } else if (hand.menu()) {
        const std::vector<std::string> offered = hand.orders(world);
        for (size_t i = 0; plan_ && i < offered.size(); ++i)
            if (offered[i] == plan_->type)
                return click(play, Hand::row(static_cast<int>(i), static_cast<int>(offered.size()),
                                             play.layout().ui_width, play.layout().ui_height));
        right_click();
    } else if (hand.peep() >= 0) {
        const auto& peeps = world.peeps();
        const bool wanted = std::any_of(peeps.begin(), peeps.end(), [&](const Peep& p) {
            return p.number == hand.peep() && p.number == hire_ && !p.resident &&
                   world.energy.stored >= world.hire_price(p);
        });
        if (wanted) {
            step_ = "Hiring";
            click(play, Hand::button(Hand::kHire, play.layout().ui_width, play.layout().ui_height));
            last_click_round_ = world.round();
            say("round " + std::to_string(world.round()) + ": hires a peep");
        } else {
            right_click();
        }
        hire_ = -1;
    } else if (hand.selected() >= 0) {
        if (hand.selected() >= static_cast<int>(world.buffer.size()) ||
            !handle_slot(play, static_cast<size_t>(hand.selected())))
            right_click();
    } else if (!start_something(play)) {
        step_ = "Waiting for the station";
        last_click_round_ = world.round();  // nothing to do but wait
    }
}

void Autopilot::trade_row(const StationPlay& play, size_t row, bool sell) {
    const Rect pages = play.panel.trade_pages();
    const size_t page = row / MissionPanel::kTradeRows;
    if (play.panel.trade_page() == page)
        click(play, sell ? play.panel.sell_item(row) : play.panel.trade_item(row));
    else
        click(play, {play.panel.trade_page() < page ? pages.x + pages.w / 2 : pages.x, pages.y, pages.w / 2, pages.h});
}

bool Autopilot::equip(const StationPlay& play, const Trade& trade) {
    constexpr int kPolice = 10, kDroids = 4, kReserve = 5000;
    const World& world = play.world;
    const int waiting = world.cargo("scutter_crate", kPoliceScutter);
    for (size_t i = 0; i < trade.goods.size(); ++i) {
        const Goods& g = trade.goods[i];
        const bool droid = g.type == "scutter_crate", guard = droid && g.content == kPoliceScutter;
        const bool wants =
            guard   ? world.police_count() + waiting < kPolice
            : droid ? world.scutter_count() + world.cargo(g.type, g.content) < kDroids
                    : g.type == "hard_plan_crate" && !world.standing(g.content) && !world.cargo(g.type, g.content);
        if (!g.stock || !wants || world.energy.stored - g.price < kReserve) continue;
        trade_row(play, i, false);
        return true;
    }
    return false;
}

// What the factory is to make for the analyser: something that teaches and is not on the station or on order.
bool Autopilot::to_make(const StationPlay& play, const Product& p) const {
    const World& world = play.world;
    PortablePlacement crate;
    crate.type = p.type, crate.content = p.content;
    if (!material(play, crate) || world.cargo(p.type, p.content) > 0 || world.energy.stored < p.price + 10000)
        return false;
    return std::none_of(world.rooms().begin(), world.rooms().end(), [&](const Room& r) {
        return std::any_of(r.queue.begin(), r.queue.end(),
                           [&](const Product& q) { return q.type == p.type && q.content == p.content; });
    });
}

// Mission 5: from Arona one crate of everything the analyser can still learn from.
bool Autopilot::stock_up(const StationPlay& play, const Trade& trade) {
    constexpr int kReserve = 10000;
    const World& world = play.world;
    for (size_t i = 0; i < trade.goods.size(); ++i) {
        const Goods& g = trade.goods[i];
        if (!g.stock || world.energy.stored - g.price < kReserve || world.cargo(g.type, g.content) > 0 ||
            !fresh(world, g.type, g.content))
            continue;
        trade_row(play, i, false);
        return true;
    }
    return false;
}

// Sells what is paid well for and buys what is cheap, one click at a time; near the goal it only sells, at any price.
// false if it wants nothing of this trader.
bool Autopilot::deal(const StationPlay& play, const Trade& trade) {
    const World& world = play.world;
    const std::vector<Goods>& goods = trade.goods;
    const bool cashing_in = world.energy.stored + stock_value(world) >= 110000;
    const auto row = [&](size_t i, bool sell) {
        trade_row(play, i, sell);
        return true;
    };
    for (size_t i = 0; i < goods.size(); ++i) {
        const Goods& g = goods[i];
        if (World::goods(g.type) && world.cargo(g.type) > 0 && g.wanted > 0 && trade.cash >= play.script.offer(i) &&
            play.script.offer(i) >= (cashing_in ? 1 : world.list_price(g.type, g.content)))
            return row(i, true);
    }
    for (size_t i = 0; i < goods.size(); ++i) {
        const Goods& g = goods[i];
        // The plan of the factory at any price, goods well below their usual one.
        const bool factory = g.content == "workshop" && !world.standing("workshop") && !world.cargo(g.type, g.content);
        const bool cheap =
            !cashing_in && World::goods(g.type) && g.price <= world.list_price(g.type, g.content) * 8 / 10;
        if (g.stock > 0 && (factory || cheap) && world.energy.stored - g.price >= 20000) return row(i, false);
    }
    return false;
}

bool Autopilot::finish_room(const StationPlay& play) {
    const Hand& hand = play.hand;
    const std::optional<RoomPlacement>& open = hand.draft();
    if (!open) return false;
    const RoomPlacement draft = *open;  // a copy: Accept drops the hand's
    if (!plan_ || plan_->type != draft.type || plan_->x != draft.x || plan_->y != draft.y) return false;
    const int w = play.layout().ui_width, h = play.layout().ui_height;
    if (hand.tool().empty()) {  // the plan lies as wanted: Accept builds it, or goes on to the furniture
        if (!play.world.can_place(draft)) return false;
        click(play, Hand::button(Hand::kAccept, w, h));
        return true;
    }
    for (const Fitting& f : plan_->fittings) {
        const bool there = std::any_of(draft.fittings.begin(), draft.fittings.end(),
                                       [&](const Fitting& d) { return d.type == f.type && d.x == f.x && d.y == f.y; });
        if (there) continue;
        if (hand.tool() != f.type) {
            const std::vector<std::string> pieces = hand.pieces(play.world);
            const auto row = std::find(pieces.begin(), pieces.end(), f.type) - pieces.begin();
            click(play, Hand::row(static_cast<int>(row), static_cast<int>(pieces.size()), w, h));
        } else if (f.type != "door" && hand.turns() != f.quarter_turns) {
            send_({Input::Kind::kChar, 0, 0, 'r'});
        } else {
            const std::array<int, 2> at = fitting_pointer(f);
            click_cell(play, kBlueprintHeight, at[0], at[1]);
        }
        return true;
    }
    if (play.world.energy.stored < play.world.price(*plan_)) return true;  // waits for the energy
    click(play, Hand::button(Hand::kAccept, w, h));
    last_click_round_ = play.world.round();
    say("round " + std::to_string(play.world.round()) + ": accepts " + draft.type);
    return true;
}

// On a free cell, a row in the middle of the near half.
bool Autopilot::set_down_droid(const StationPlay& play) {
    for (int x = 1; x < kSegmentCellsAlong - 1; ++x)
        if (play.world.free_cell(Deck::kSub, x, 11)) {
            if (click_cell(play, 0, x, 11)) last_click_round_ = play.world.round();
            return true;
        }
    return false;
}

bool Autopilot::place_blueprint(const StationPlay& play) {
    const World& world = play.world;
    const Hand& hand = play.hand;
    const int slot = hand.selected();
    if (slot >= 0 && slot < static_cast<int>(world.buffer.size()) &&
        world.buffer[static_cast<size_t>(slot)].type == "scutter_crate")
        return set_down_droid(play);
    if (!plan_) return false;
    if (room_scalable(plan_->type)) {
        if (!hand.corner()) {
            click_cell(play, kBlueprintHeight, plan_->x, plan_->y);
        } else {
            click_cell(play, kBlueprintHeight, plan_->x + plan_->along - 1, plan_->y + plan_->across - 1);
        }
        return world.can_place(*plan_);
    }
    if (!world.can_place(*plan_)) return false;
    if (hand.turns() != plan_->quarter_turns) {
        send_({Input::Kind::kChar, 0, 0, 'r'});
        return true;
    }
    const Footprint f = room_footprint(*plan_);
    const int x = plan_->x, y = plan_->y;
    // As the hand lays the blueprint: its middle under the pointer.
    if (click_floor(play, kBlueprintHeight, x + f.along / 2.0f, y + f.across / 2.0f, [=](const Vec3& at) {
            return cell_of(at.x - (f.along - 1) * kCellSize / 2) == x &&
                   cell_of(at.y - (f.across - 1) * kCellSize / 2) == y;
        })) {
        last_click_round_ = world.round();
        say("round " + std::to_string(world.round()) + ": places " + plan_->type);
    }
    return true;
}

// The chosen crate of the pattern buffer. false if nothing can be done with it now.
bool Autopilot::handle_slot(const StationPlay& play, size_t slot) {
    const World& world = play.world;
    const PortablePlacement& crate = world.buffer[slot];
    const int w = play.layout().ui_width, h = play.layout().ui_height;
    if (play.mission == kLab && material(play, crate)) {
        const Room* const lab = free_analyser(world);
        if (!lab) return false;
        if (click_cell(play, 0, lab->at.x + 1, lab->at.y + 1)) last_click_round_ = world.round();
        return true;
    }
    if (crate.type == "junk") return bring(play, "recycler", false);
    if (crate.type == "medical_supply_crate") return bring(play, "sick_bay", true);
    if (crate.type == kBeamedScuzzer) return set_down_droid(play);  // clicked on by mistake
    // A second click on the slot unpacks.
    click(play, Hand::slot(static_cast<int>(slot), w, h));
    last_click_round_ = world.round();
    return true;
}

bool Autopilot::bring(const StationPlay& play, const std::string& type, bool empty) {
    for (const Room& room : play.world.rooms())
        if (room.at.type == type && room.working() && (!empty || !room.units)) {
            if (click_cell(play, 0, room.at.x, room.at.y)) last_click_round_ = play.world.round();
            return true;
        }
    return false;
}

// Nothing is chosen: the next thing to click. false if there is nothing to do but wait.
bool Autopilot::start_something(const StationPlay& play) {
    const World& world = play.world;
    const int w = play.layout().ui_width, h = play.layout().ui_height;
    plan_.reset();
    if (world.can_open(world.span().end()) && world.energy.stored >= world.segment_price()) {
        step_ = "Opening a new segment";
        // The right button on the bulkhead brings up the button that opens it.
        if (const std::optional<Rect> button = play.hand.door_button()) {
            click(play, *button);
            say("round " + std::to_string(world.round()) + ": opens a segment");
            return true;
        }
        const int end = world.span().end_cell() - 1;
        if (const std::optional<Point> door = find(play, 0, [=](const Vec3& at) {
                return cell_of(at.x) == end && cell_of(at.y) >= 2 && cell_of(at.y) < 14;
            })) {
            send_({Input::Kind::kMove, (*door)[0], (*door)[1]});
            right_click();
        } else {
            click_floor(play, 0, end + 0.5f, 8.5f, [](const Vec3&) { return false; });
        }
        return true;
    }
    const bool recycler = recycler_works(world);
    // Crates on the floor into the pattern buffer, junk only once it can be used up.
    for (const PortablePlacement& p : world.portables) {
        if (world.buffer.size() >= kBufferSlots || p.deck != Deck::kSub || (p.type == "junk" && !recycler) ||
            p.type == kDeadBody)
            continue;
        // The goods stay on the floor, and bombs are for the security.
        if (((play.mission == 3 || play.mission == kPrison) && World::goods(p.type)) || p.type == "bomb") continue;
        // What teaches nothing new would only fill the buffer.
        if (play.mission == kLab && World::goods(p.type) && !fresh(world, p.type, p.content)) continue;
        step_ = "Collecting crates";
        if (click_cell(play, 58, p.x, p.y)) last_click_round_ = world.round();
        return true;
    }
    for (size_t slot = 0; slot < world.buffer.size(); ++slot) {
        const PortablePlacement& crate = world.buffer[slot];
        if (crate.type == "junk" && !recycler) continue;
        if (play.mission == kLab && material(play, crate)) {
            if (!free_analyser(world)) continue;
        } else if (crate.type == "hard_plan_crate") {
            if (play.mission == kLab && !to_build(play, crate.content)) continue;
            plan_ = spot(world, crate.content);
            if (!plan_) continue;
        } else if (crate.type == "medical_supply_crate") {
            if (std::none_of(world.rooms().begin(), world.rooms().end(),
                             [](const Room& r) { return r.at.type == "sick_bay" && r.working() && !r.units; }))
                continue;
        } else if (crate.type != "junk" && crate.type != "technology_crate" && crate.type != "scutter_crate" &&
                   crate.type != "furniture_plan_crate" && crate.type != kBeamedScuzzer) {
            continue;
        }
        step_ = plan_ ? "Building a " + words(plan_->type) : std::string("Unpacking a crate");
        if (play.mission == kLab && material(play, crate)) step_ = "Analysing a crate";
        click(play, Hand::slot(static_cast<int>(slot), w, h));
        return true;
    }
    // An order for the factory, which opens with a click on its floor where nobody stands.
    for (const Room& room : world.rooms()) {
        if (room.at.type != "workshop" || !room.working() || room.queue.size() >= kOrdersAhead / 2 ||
            !residents(world, "salt_hog"))
            continue;
        const std::vector<Product> products = world.products();
        if (play.mission == kLab
                ? std::none_of(products.begin(), products.end(), [&](const Product& p) { return to_make(play, p); })
                : !factory_pays(world))
            continue;
        step_ = "Ordering from the factory";
        const Footprint f = room_footprint(room.at);
        click_floor(play, 0, room.at.x + f.along / 2.0f, room.at.y + f.across / 2.0f, [&](const Vec3& at) {
            const int x = cell_of(at.x), y = cell_of(at.y);
            return world.room_at(Deck::kSub, x, y) == &room &&
                   std::none_of(world.peeps().begin(), world.peeps().end(),
                                [&](const Peep& p) { return std::abs(p.x - x) < 3 && std::abs(p.y - y) < 3; });
        });
        return true;
    }
    // More of what the technology offers, one at a time.
    for (const std::string& type : play.hand.orders(world)) {
        if (world.standing(type) >= wanted(play, type) || under_way(world, type)) continue;
        plan_ = spot(world, type);
        if (!plan_ || world.energy.stored < world.list_price("hard_plan_crate", type)) continue;
        // With nothing chosen, and beside every crate, it opens the build menu.
        const std::optional<Point> beside = find(play, 0, [&](const Vec3& at) {
            return world.free_cell(Deck::kSub, cell_of(at.x), cell_of(at.y)) &&
                   std::none_of(world.portables.begin(), world.portables.end(), [&](const PortablePlacement& p) {
                       return std::abs(p.x - cell_of(at.x)) < 2 && std::abs(p.y - cell_of(at.y)) < 2;
                   });
        });
        step_ = "Choosing what to build";
        if (beside) send_({Input::Kind::kMove, (*beside)[0], (*beside)[1]});
        right_click();
        return true;
    }
    // Salt hogs to work, Greys for the sick bays.
    for (const Peep& p : world.peeps()) {
        if (p.resident || p.crime < 0 || p.deck != Deck::kSub || hidden(world, p) ||
            world.energy.stored < world.hire_price(p))
            continue;
        if (p.disease || residents(world, p.race.c_str()) >= hands(play, p.race)) continue;
        step_ = "Hiring";
        hire_ = p.number;
        click_cell(play, 40, p.x, p.y);
        return true;
    }
    return false;
}

}  // namespace startopia
