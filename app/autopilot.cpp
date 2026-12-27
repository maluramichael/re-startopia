#include "autopilot.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include <re/log.h>

#include "gfx/raster.h"
#include "world/computer.h"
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
constexpr int kPrison = 11;    // the folder of mission 4
constexpr int kLab = 12;       // the folder of mission 5
constexpr int kFarm = 5;       // the folder of mission 6
constexpr int kKingdom = 6;    // the folder of mission 7
constexpr int kConclave = 7;   // the folder of mission 8
constexpr int kRent = 8;       // the folder of mission 9
constexpr int kSiren = 9;      // the folder of mission 10
constexpr int kHoldDepth = 5;  // cells a cargo hold takes from its wall
// A store this full loses what still comes in (it holds 100000).
constexpr int kFullStore = 95000;
constexpr const char* kFood = "food_supply_crate";
// The climate its food grows in, hot and wet, and how often and how long it looks after the bio deck.
constexpr int kHot = 200, kWet = 200, kBioClicks = 36, kBioEvery = 20 * World::kRoundsPerSecond;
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

// Opponents that are not out yet.
int opponents_left(const World& world) {
    int left = 0;
    for (int other = 1; other < kStationSides; ++other) left += !world.war().is_out(other);
    return left;
}

// How many of a kind of room it wants, and how many of a race in its pay.
int wanted(const StationPlay& play, const std::string& type) {
    if (play.mission == 3) return 0;  // every energy goes into the goods
    if (play.mission == kFarm) {
        if (type == "cargo_bay") return 2;
        return type == "collector" || type == "port" || type == "collector_node" || type == "charger" ||
               type == "berth" || type == "vendor" || type == "lavotron";
    }
    if (play.mission == kKingdom || play.mission == kSiren)
        return type == "collector" || type == "port" || type == "charger" || type == "berth" || type == "vendor" ||
                     type == "lavotron";
    if (play.mission == kPrison) return type == "securitycontrol" || type == "sick_bay" ? 1 : 2;
    if (play.mission == kLab) {
        if (type == "vendor" || type == "lavotron" || type == "berth") return 2;
        return type == "laboratory" || type == "workshop" || type == "charger" || type == "collector_node";
    }
    if (play.mission == kConclave) {
        // The script lets in as many monks as half of the rooms, the temple counted nine times, less the machines, and
        // twelve must be hired: some twenty rooms, of what fits on the deck it builds on.
        if (type == "vendor" || type == "lavotron") return 2;
        // Machines and love nests lower the number, a dry dock holds Arona up, a hold wants a wall, the rest the
        // engine does not have.
        for (const char* never : {"collector_node", "recycler", "workshop", "gunner", "love_nest", "dry_dock",
                                  "cargo_bay", "hotel_two", "hotel_three"})
            if (type == never) return 0;
        return type == "berth" ? 14 : type == "collector" ? 1 : 3;
    }
    if (play.mission == kRent) {
        // Stay small and outlast the others: what the visitors pay at, and the rent goes by the deck.
        if (type == "vendor") return 2;
        return type == "collector" || type == "port" || type == "charger" || type == "lavotron" || type == "hotel_one";
    }
    if (type == "brig" || type == "securitycontrol") return 0;
    if (play.mission != 2) return type == "sick_bay" ? 1 : 2;
    return type == "sick_bay" || type == "lavotron" ? 5 : 3;
}

int hands(const StationPlay& play, const std::string& race) {
    if (play.mission == 2) return race == "grey" ? 8 : 0;
    if (play.mission == kRent) return 0;
    if (play.mission == kFarm) return race == "karmarama" ? 8 : 0;
    if (play.mission == 3) return race == "targ" ? 1 : race == "salt_hog" && play.world.count("workshop") ? 4 : 0;
    if (play.mission == kSiren) {
        // Fighters for the war, then doctors for the sick bays it brought: without them the station falls ill.
        if (!opponents_left(play.world)) return race == "grey" ? 6 : 0;
        return race == "gor" || race == "kasvagorian" || race == "targ" ? 6 : 0;
    }
    // Who fights off the intruders that come through a broken bulkhead.
    if (play.mission == kKingdom) return race == "gor" || race == "kasvagorian" || race == "targ" ? 3 : 0;
    if (play.mission == kPrison) return race == "gor" ? 6 : race == "grey" ? 2 : 0;
    // Twelve for the ritual, two to spare for those the bombs get.
    if (play.mission == kConclave) return race == "zedem_monk" ? 14 : 0;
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

// No plan with a piece that is not researched yet: the hand does not offer it, and the room never gets finished.
std::optional<RoomPlacement> finishable(const World& world, std::optional<RoomPlacement> plan) {
    if (plan && std::any_of(plan->fittings.begin(), plan->fittings.end(),
                            [&](const Fitting& f) { return !world.can_furnish(f.type); }))
        plan.reset();
    return plan;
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
    return play.world.standing(type) < (needed && play.mission != kConclave ? 1 : wanted(play, type));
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
        if (play.deck == Deck::kBio && play.panel.over_hud(l.ui_x(s.pixel[0]), l.ui_y(s.pixel[1]))) continue;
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
    if (world.span(Deck::kSub).count > 1) {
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
        else if (play.mission == 1 && (world.span(Deck::kSub).count < 2 || !recycler_works(world) || !cleared_ ||
                                       world.resident_count() < 4))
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
        if (play.mission == kFarm && supply(play, *trade)) return;
        if ((play.mission == kKingdom || (play.mission == kSiren && opponents_left(world))) && arm(play, *trade))
            return;
        if (play.mission == kConclave && furnish(play, *trade)) return;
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
    } else if (play.roster.is_open()) {
        // Open for the friend-or-foe switch only: nothing is clicked under it.
        if (!conquer(play)) click(play, play.panel.alien_button());
    } else if (hand.selected() >= 0) {
        if (hand.selected() >= static_cast<int>(world.buffer.size()) ||
            !handle_slot(play, static_cast<size_t>(hand.selected())))
            right_click();
    } else if (play.mission == kFarm && expand_farm(play)) {
    } else if (bio_clicks_ > 0) {
        --bio_clicks_;
        if (!tend(play)) bio_clicks_ = 0;
    } else if (play.deck == Deck::kBio) {
        // Mission 10 buys the bio deck last and stays there until it has it all.
        if (play.mission != kSiren || !(world.lock_order() || conquer(play))) {
            send_({Input::Kind::kChar, 0, 0, '1'});
            wait_ = kAfterClick;
        }
    } else if (!start_something(play)) {
        // Until the delivery is made, then until the bulkheads are paid for.
        if (play.mission == kFarm && !world.locked(Deck::kBio) &&
            (script.variable("stage") < 2 || world.segment_decks() < 3 * 4) && world.round() >= next_bio_) {
            next_bio_ = world.round() + kBioEvery;
            bio_clicks_ = kBioClicks;
        }
        step_ = "Waiting for the station";
        last_click_round_ = world.round();  // nothing to do but wait
    }
}

bool Autopilot::supply(const StationPlay& play, const Trade& trade) {
    // The bulkheads come out of the same store: three for droids to leave, two for a hold, without which it is lost.
    constexpr int kDroids = 6, kReserve = 70000, kHoldReserve = 40000;
    const World& world = play.world;
    // Nine bulkheads are more than the store holds: what lies in the holds goes to whoever wants it, the food only once
    // the delivery that asks for it is made.
    for (size_t i = 0; i < trade.goods.size(); ++i) {
        const Goods& g = trade.goods[i];
        const int offer = play.script.offer(i);
        if ((g.type == kFood && play.script.variable("stage") < 2) || !World::goods(g.type) ||
            world.cargo(g.type) <= 0 || g.wanted <= 0 || offer <= 0 || trade.cash < offer ||
            world.energy.stored + offer > 100000)
            continue;
        trade_row(play, i, true);
        return true;
    }
    for (size_t i = 0; i < trade.goods.size(); ++i) {
        const Goods& g = trade.goods[i];
        const bool wants =
            g.type == "scutter_crate"
                ? g.content != kPoliceScutter && world.scutter_count() + world.cargo(g.type) < kDroids
                : g.type == "hard_plan_crate" && g.content == "cargo_bay" &&
                      world.standing(g.content) + world.cargo(g.type, g.content) < wanted(play, g.content);
        const int keep = g.type == "scutter_crate" ? kReserve : kHoldReserve;
        if (!g.stock || !wants || world.energy.stored - g.price < keep) continue;
        trade_row(play, i, false);
        return true;
    }
    return false;
}

// Mission 8 has no build menu: the plans come from whoever sells them.
bool Autopilot::furnish(const StationPlay& play, const Trade& trade) {
    // One plan after the other, so that the buffer keeps room, and with energy to spare for hiring and furniture.
    constexpr int kReserve = 15000, kEnough = 30;
    const World& world = play.world;
    const auto plans = std::count_if(world.buffer.begin(), world.buffer.end(),
                                     [](const PortablePlacement& p) { return p.type == "hard_plan_crate"; });
    for (size_t i = 0; i < trade.goods.size(); ++i) {
        const Goods& g = trade.goods[i];
        const bool droid = g.type == "scutter_crate" && g.content == "1";
        // Against the saboteurs, whose bombs kill the monks.
        const bool guard = g.type == "scutter_crate" && g.content == kPoliceScutter;
        const bool wants =
            guard ? world.police_count() + world.cargo(g.type, g.content) < 6
            : droid
                ? world.scutter_count() + world.cargo(g.type, g.content) < 6
                : g.type == "hard_plan_crate" && room_known(g.content) && plans < 4 && world.room_count() < kEnough &&
                      world.standing(g.content) + world.cargo(g.type, g.content) < wanted(play, g.content);
        if (!wants || !g.stock || world.energy.stored - g.price < kReserve ||
            (!droid && !guard && !finishable(world, room_plan(world, g.content, Deck::kSub, 0))))
            continue;
        trade_row(play, i, false);
        return true;
    }
    return false;
}

bool Autopilot::arm(const StationPlay& play, const Trade& trade) {
    // The reserve pays for two segments on each side.
    constexpr int kPolice = 2, kDroids = 4;
    const World& world = play.world;
    const int reserve = play.mission == kSiren ? 20000 : 62000;
    for (size_t i = 0; i < trade.goods.size(); ++i) {
        const Goods& g = trade.goods[i];
        if (g.type != "scutter_crate") continue;
        const bool guard = g.content == kPoliceScutter;
        const bool wants = guard ? world.police_count() + world.cargo(g.type, g.content) < kPolice
                                 : world.scutter_count() + world.cargo(g.type, g.content) < kDroids;
        if (!g.stock || !wants || world.energy.stored - g.price < (guard ? 0 : reserve)) continue;
        trade_row(play, i, false);
        return true;
    }
    return false;
}

bool Autopilot::at_bulkhead(const StationPlay& play, int side, Lock what) {
    const World& world = play.world;
    for (const auto& [rect, lock] : play.hand.door_buttons(world))
        if (lock == what) {
            click(play, rect);
            last_click_round_ = world.round();
            say("round " + std::to_string(world.round()) +
                (what == Lock::kBreach    ? ": breaks a bulkhead open"
                 : what == Lock::kCapture ? ": takes a segment"
                                          : ": opens a segment"));
            return true;
        }
    if (const std::optional<Rect> button = play.hand.door_button(); button && what == Lock::kBuy) {
        click(play, *button);
        say("round " + std::to_string(world.round()) + ": opens a segment");
        return true;
    }
    const Span& own = world.span(play.deck);
    // On the bio deck the pointer has to be past the own land to be on the wall (Hand::bio_door_press).
    const int beyond = play.deck == Deck::kBio;
    const int end = side < 0 ? own.first_cell() - beyond : own.end_cell() - 1 + beyond;
    if (const std::optional<Point> door = find(play, 0, [=](const Vec3& at) {
            return cell_of(at.x) == end && cell_of(at.y) >= 2 && cell_of(at.y) < 14;
        })) {
        send_({Input::Kind::kMove, (*door)[0], (*door)[1]});
        right_click();
    } else {
        click_floor(play, 0, end + 0.5f, 8.5f, [](const Vec3&) { return false; });  // only the camera moves
    }
    return true;
}

// Mission 6 takes the three segments below its own, bulkhead by bulkhead on every deck: the first of the sub deck with
// the first cargo hold and then that of the bio deck, for more land, that of the mid deck once the store is as good as
// full, the rest once the delivery is made. Without the mid deck's the energy of a station whose plants run out before
// the last bulkhead does not reach it.
bool Autopilot::expand_farm(const StationPlay& play) {
    const World& world = play.world;
    const bool hold_waits = std::any_of(world.buffer.begin(), world.buffer.end(), [](const PortablePlacement& p) {
        return p.type == "hard_plan_crate" && p.content == "cargo_bay";
    });
    for (const Deck deck : {Deck::kSub, Deck::kBio, Deck::kMid}) {
        const Span& own = world.span(deck);
        const bool early = own.count < 2 && (deck == Deck::kSub   ? hold_waits
                                             : deck == Deck::kBio ? world.span(Deck::kSub).count > 1
                                                                  : world.span(Deck::kBio).count > 1 &&
                                                                        world.energy.stored >= kFullStore);
        if ((!early && play.script.variable("stage") < 2) || !world.can_open(deck, own.first - 1) ||
            world.energy.stored < world.segment_price())
            continue;
        step_ = "Opening a new segment";
        if (play.deck == deck) return at_bulkhead(play, -1, Lock::kBuy);
        if (deck == Deck::kBio)
            click(play, play.panel.deck_button(3));
        else
            send_({Input::Kind::kChar, 0, 0, deck == Deck::kSub ? '1' : '2'});
        wait_ = kAfterClick;
        return true;
    }
    return false;
}

bool Autopilot::conquer(const StationPlay& play) {
    const World& world = play.world;
    // In mission 10 one thing at a time, so that the view stays on the deck of the lock.
    if (play.mission == kSiren && world.lock_order()) return false;
    // The war is fought on the sub deck. Mission 10 ends with all 48 decks in its hands: once the last opponent is out
    // it goes on to the other two.
    Deck deck = Deck::kSub;
    if (play.mission == kSiren && opponents_left(world) == 0) {
        for (const Deck other : {Deck::kBio, Deck::kMid, Deck::kSub})
            if (world.span(other).count < 16) deck = other;
        // What the beaten still hold is had for the lock alone: that comes before anything that is bought.
        for (const Deck other : {Deck::kBio, Deck::kMid, Deck::kSub})
            for (int n = -kGridSegmentsBefore; n < kGridSegments - kGridSegmentsBefore; ++n) {
                const int holder = world.neighbour(other, n);
                if (holder >= 0 && holder != world.player()) deck = other;
            }
    }
    if (play.deck != deck) {
        if (deck == Deck::kBio)
            click(play, play.panel.deck_button(3));
        else
            send_({Input::Kind::kChar, 0, 0, deck == Deck::kSub ? '1' : '2'});
        wait_ = kAfterClick;
        return true;
    }
    const Span& own = world.span(deck);
    // The nearer of the two opponents, over the segments that nobody holds.
    int side = 0, gap = 16;
    for (const int way : {1, -1}) {
        const int next = way > 0 ? own.end() : own.first - 1;
        for (int k = 0; k < gap && World::on_grid(next + way * k); ++k) {
            const int other = world.neighbour(deck, next + way * k);
            if (other < 0) continue;
            if (other != world.player()) side = way, gap = k;
            break;
        }
    }
    // Nobody behind either end: the rest is empty land to buy.
    if (!side) side = world.can_open(deck, own.end()) ? 1 : world.can_open(deck, own.first - 1) ? -1 : 0;
    if (!side) return false;
    const int next = side > 0 ? own.end() : own.first - 1;
    const int other = world.neighbour(deck, next);
    if (play.roster.is_open() && (other < 0 || world.war().at(world.player(), other))) {
        click(play, play.panel.alien_button());  // shut the window again
        return true;
    }
    if (other < 0) {
        if (!world.can_open(deck, next) || world.energy.stored < world.segment_price()) return false;
        step_ = "Opening a new segment";
        return at_bulkhead(play, side, Lock::kBuy);
    }
    if (world.lock_order() || !world.police_count()) return false;
    const std::vector<Lock> locks = world.locks(deck, next);
    const auto offers = [&](Lock what) { return std::find(locks.begin(), locks.end(), what) != locks.end(); };
    if (offers(Lock::kCapture)) {
        step_ = "Taking the segment";
        return at_bulkhead(play, side, Lock::kCapture);
    }
    if (offers(Lock::kBreach)) {
        step_ = "Breaking the bulkhead open";
        return at_bulkhead(play, side, Lock::kBreach);
    }
    // Still friends: the switch in the overview of the management window.
    step_ = "Declaring war";
    if (!play.roster.is_open())
        click(play, play.panel.alien_button());
    else if (play.roster.open_tab() != Roster::Tab::kOverview)
        click(play, play.roster.tab(Roster::Tab::kOverview));
    else {
        int row = 0;
        for (int k = 1; k < other; ++k) row += !world.war().is_out(k);
        click(play, play.roster.foe(row));
        say("round " + std::to_string(world.round()) + ": declares war");
    }
    return true;
}

bool Autopilot::switch_on(const StationPlay& play) {
    const World& world = play.world;
    const auto off = [](const Room& r) {
        return r.built() && !r.switched_on && r.at.deck == Deck::kSub &&
               (r.at.type == "berth" || r.at.type == "vendor" || r.at.type == "lavotron" || r.at.type == "sick_bay");
    };
    const auto room = std::find_if(world.rooms().begin(), world.rooms().end(), off);
    if (room == world.rooms().end()) return false;
    step_ = "Switching a room on";
    const int open = play.hand.panel_room();
    if (play.deck != Deck::kSub) {
        send_({Input::Kind::kChar, 0, 0, '1'});
    } else if (open >= 0 && off(world.rooms()[static_cast<size_t>(open)])) {
        click(play, Hand::button(Hand::kPower, play.layout().ui_width, play.layout().ui_height));
        return true;
    } else {
        // A right click opens the window of the room, if nobody stands where it goes.
        const Footprint f = room_footprint(room->at);
        const std::optional<Point> at = find(play, 0, [&](const Vec3& spot) {
            const int x = cell_of(spot.x), y = cell_of(spot.y);
            return world.room_at(Deck::kSub, x, y) == &*room &&
                   std::none_of(world.peeps().begin(), world.peeps().end(),
                                [&](const Peep& p) { return std::abs(p.x - x) < 3 && std::abs(p.y - y) < 3; });
        });
        if (at) {
            send_({Input::Kind::kMove, (*at)[0], (*at)[1]});
            right_click();
        } else {  // the camera goes there
            click_floor(play, 0, room->at.x + f.along / 2.0f, room->at.y + f.across / 2.0f,
                        [](const Vec3&) { return false; });
        }
    }
    wait_ = kAfterClick;
    return true;
}

bool Autopilot::tend(const StationPlay& play) {
    const World& world = play.world;
    const int w = play.layout().ui_width, h = play.layout().ui_height;
    if (play.deck != Deck::kBio) {
        click(play, play.panel.deck_button(3));
        return true;
    }
    step_ = "Looking after the bio deck";
    // Where a click on the screen reaches the land, clear of the brush's drawer.
    const re::ViewRect area = play.layout().place({140, 40, w - 190, h - 130});
    const auto on_screen = [&](const Vec3& at) -> std::optional<Point> {
        const std::optional<std::array<int, 2>> seen = screen_of(play.seen(), at);
        if (!seen) return std::nullopt;
        const Layout& l = play.layout();
        const Point p{static_cast<int>(l.x + (*seen)[0] * l.scale), static_cast<int>(l.y + (*seen)[1] * l.scale)};
        if (p[0] < area.x || p[0] >= area.x + area.w || p[1] < area.y || p[1] >= area.y + area.h) return std::nullopt;
        return p;
    };
    // First the climate, spot by spot. The camera does not look to the hull walls: the wide brush reaches there from
    // the rows it sees.
    for (int y = 6; y < kLandRows - 6; y += 4)
        for (int x = world.span(Deck::kBio).first_cell() + 2; x < world.span(Deck::kBio).end_cell(); x += 4) {
            const LandCell& cell = world.land().at(x, y);
            if (cell.water > 22 || (cell.temperature >= kHot && cell.humidity >= kWet)) continue;
            const int tool = cell.humidity < kWet ? 2 : 3;
            // The widest brush, and the tool: buttons 5 to 8 and 0 to 3 of the drawer.
            const BioBrush& brush = play.panel.brush();
            if (brush.size != BioBrush::kSizes - 1) return click(play, play.panel.brush_button(8)), true;
            if (brush.tool != static_cast<BioBrush::Tool>(tool))
                return click(play, play.panel.brush_button(tool)), true;
            const float height = kLandRise * cell.height;
            // Not on a crate: that would beam it up.
            const auto spot = [&](const Vec3& at) {
                return std::abs(cell_of(at.x) - x) < 2 && std::abs(cell_of(at.y) - y) < 2 &&
                       std::none_of(
                           world.portables.begin(), world.portables.end(),
                           [&](const PortablePlacement& p) {
                               return p.deck == Deck::kBio && std::abs(p.x - cell_of(at.x)) < 3 &&
                                      std::abs(p.y - cell_of(at.y)) < 3;
                           });
            };
            click_floor(play, height, x + 0.5f, y + 0.5f, spot);
            return true;
        }
    // Then the harvest, with the lock shut so that the right button does not lower the land.
    if (play.panel.brush().tool) return click(play, play.panel.brush_button(4)), true;
    // The right button on a food plant marks it. It takes the plant nearest to the pointer, so the
    // click only goes where that is one without a mark.
    const auto points = [&](const Plant& p) {
        const float tall = (p.type & 1) ? 150.0f : 800.0f, x = (p.x + 0.5f) * kCellSize, y = (p.y + 0.5f) * kCellSize;
        const float ground = ground_height(world.land(), x, y);
        return std::array<Vec3, 2>{Vec3{x, y, -ground}, Vec3{x, y, -tall * p.size / 2 - ground}};
    };
    // Food for the delivery, the rest to sell.
    const auto food = [](const Plant& p) { return p.type < 18 && plant_yield(p.type)[0]; };
    const Plant* out_of_view = nullptr;
    for (const Plant& plant : world.plants()) {
        if (plant.harvest || !food(plant)) continue;
        const std::optional<Point> at = on_screen(points(plant)[0]);
        if (!at) {
            out_of_view = &plant;
            continue;
        }
        const Plant* nearest = nullptr;
        double least = 0;
        for (const Plant& other : world.plants())
            for (const Vec3& point : points(other))
                if (const std::optional<std::array<int, 2>> seen = screen_of(play.seen(), point)) {
                    const double off = std::hypot((*seen)[0] - play.layout().scene_x((*at)[0]),
                                                  (*seen)[1] - play.layout().scene_y((*at)[1]));
                    if (!nearest || off < least) nearest = &other, least = off;
                }
        if (!nearest || nearest->harvest) continue;
        send_({Input::Kind::kMove, (*at)[0], (*at)[1]});
        right_click();
        wait_ = kAfterClick;
        return true;
    }
    if (out_of_view) {  // the camera goes there
        click_floor(play, 0, out_of_view->x + 0.5f, out_of_view->y + 0.5f, [](const Vec3&) { return false; });
        return true;
    }
    return false;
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
    // A room that has to stand at a long wall turns its back to it by itself.
    if (!room_at_wall(plan_->type) && hand.turns() != plan_->quarter_turns) {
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

bool Autopilot::hire_somebody(const StationPlay& play) {
    const World& world = play.world;
    for (const Peep& p : world.peeps()) {
        if (p.resident || p.crime < 0 || (play.mission == kConclave && p.side) || p.deck != Deck::kSub ||
            hidden(world, p) || world.energy.stored < world.hire_price(p))
            continue;
        if (p.disease || residents(world, p.race.c_str()) >= hands(play, p.race)) continue;
        step_ = "Hiring";
        if (play.deck != Deck::kSub) {  // mission 10 hires while it buys the other decks
            send_({Input::Kind::kChar, 0, 0, '1'});
            wait_ = kAfterClick;
            return true;
        }
        hire_ = p.number;
        click_cell(play, 40, p.x, p.y);
        return true;
    }
    return false;
}

// Nothing is chosen: the next thing to click. false if there is nothing to do but wait.
bool Autopilot::start_something(const StationPlay& play) {
    const World& world = play.world;
    const int w = play.layout().ui_width, h = play.layout().ui_height;
    plan_.reset();
    const bool farm = play.mission == kFarm;
    const Span& own = world.span(Deck::kSub);
    const int next = own.end();
    if (play.mission != kKingdom && play.mission != kSiren && play.mission != kRent && !farm && world.can_open(Deck::kSub, next) &&
        world.energy.stored >= world.segment_price()) {
        step_ = "Opening a new segment";
        // The right button on the bulkhead brings up the button that opens it.
        if (const std::optional<Rect> button = play.hand.door_button()) {
            click(play, *button);
            say("round " + std::to_string(world.round()) + ": opens a segment");
            return true;
        }
        const int end = own.end_cell() - 1;
        if (const std::optional<Point> door = find(play, 0, [=](const Vec3& at) {
                return cell_of(at.x) == end && cell_of(at.y) >= 2 && cell_of(at.y) < 14;
            })) {
            send_({Input::Kind::kMove, (*door)[0], (*door)[1]});
            right_click();
        } else {
            click_floor(play, 0, end + 0.5f, 8.5f, [](const Vec3&) { return false; });  // only the camera moves
        }
        return true;
    }
    // In mission 10 the war comes before everything else.
    if (play.mission == kSiren) {
        // The last decks are paid by visitors who find the rooms of the beaten opponents open, and doctors in them:
        // both before the money goes into bulkheads.
        if (!opponents_left(world) && (switch_on(play) || hire_somebody(play))) return true;
        if (world.standing("port") && world.count("collector") && conquer(play)) return true;
        // Everything else is done on the sub deck.
        if (play.deck != Deck::kSub) {
            send_({Input::Kind::kChar, 0, 0, '1'});
            wait_ = kAfterClick;
            return true;
        }
    }
    // Mission 8 is a race for the twelfth monk: whoever steps off is hired before anything else.
    if (play.mission == kConclave && hire_somebody(play)) return true;
    const bool recycler = recycler_works(world);
    // Crates on the floor into the pattern buffer, junk only once it can be used up.
    for (const PortablePlacement& p : world.portables) {
        if (world.buffer.size() >= kBufferSlots || p.deck != Deck::kSub || (p.type == "junk" && !recycler) ||
            p.type == kDeadBody)
            continue;
        // The goods stay on the floor, and bombs are for the security.
        if (((play.mission == 3 || play.mission == kPrison || play.mission == kFarm) && World::goods(p.type)) ||
            p.type == "bomb")
            continue;
        // What the taken segments leave lying about stays there.
        if (play.mission == kSiren && p.type != "hard_plan_crate" && p.type != "scutter_crate") continue;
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
            if ((play.mission == kLab || play.mission == kFarm || play.mission == kConclave || play.mission == kRent ||
                 play.mission == kSiren) &&
                !to_build(play, crate.content))
                continue;
            // Missions 8 and 9 have no energy until the collector stands, which a room that is drawn waits for.
            if ((play.mission == kConclave || play.mission == kRent) && crate.content != "collector" &&
                !world.count("collector"))
                continue;
            // A crate bought while a hold stands goes into it, where the pilot would not get it out again: the first
            // hold of mission 6 goes up once the plans for both are in hand.
            if (farm && crate.content == "cargo_bay" && !world.standing(crate.content) &&
                world.cargo(crate.type, crate.content) < wanted(play, crate.content))
                continue;
            // In mission 6 the near wall stays free for the two cargo holds, which have to stand there.
            plan_ = finishable(world, room_plan(world, crate.content, Deck::kSub, farm ? kHoldDepth + 2 : 0));
            // The camera looks at the near wall: a hold waits until there is a spot there.
            if (!plan_ || (room_at_wall(plan_->type) && plan_->y)) {
                plan_.reset();
                continue;
            }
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
        plan_ = finishable(world, room_plan(world, type, Deck::kSub, farm ? kHoldDepth + 2 : 0));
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
    if (hire_somebody(play)) return true;
    // The war once the base stands.
    if (play.mission == kKingdom && world.standing("port") && world.count("collector")) return conquer(play);
    return false;
}

}  // namespace startopia
