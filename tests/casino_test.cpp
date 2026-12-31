// The casino: bought, set down, its Roulesse wheel and the guests who win and lose at it (docs/mechanik.md, "Casino").
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
#include <set>
#include <string>

#include <re/test.h>

#include "formats/pose.h"
#include "formats/ssm.h"
#include "gfx/layout.h"
#include "platform/files.h"
#include "shots.h"
#include "station_play.h"
#include "world/projection.h"
#include "world/station.h"
#include "world/world.h"

using namespace startopia;
using re::test::check;

namespace {

RoomPlacement planned(const World& world, int quarter_turns = 0) {
    const Span span = world.span(Deck::kMid);
    for (int y = 4; y < 20; ++y)
        for (int x = span.first_cell() + 1; x < span.end_cell() - 1; ++x) {
            const RoomPlacement room{"casino", x, y, Deck::kMid, quarter_turns};
            if (world.can_place(room)) return room;
        }
    check(false, "somewhere the casino fits");
    return {};
}

int add_guest(World& world, const char* race) {
    Guest who;
    who.race = race;
    who.needs.fill(kNeedMost);
    who.needs[kFun] = 100;
    who.needs[kDrunkness] = 0;
    who.at = {{world.span(Deck::kSub).first_cell() + 14, 20}};
    world.add_peep(who);
    return world.peeps().back().number;
}

template <class Done>
bool step_until(World& world, int rounds, Done done) {
    for (int i = 0; i < rounds && !done(); ++i)
        world.energy.stored = std::max(world.energy.stored, 100000), world.step();
    return done();
}

// A station with a casino and nobody in it.
struct Hall {
    StationPlay play;
    World& world;
    size_t index = 0;

    explicit Hall(const std::string& game_dir, int quarter_turns = 0)
        : play(game_dir + "/app", 7, false, "English", 3u), world(play.world) {
        world.lock(Deck::kMid, false);
        world.energy.stored = 200000;
        const RoomPlacement plan = planned(world, quarter_turns);
        world.add_room(plan, room_footprint(plan));
        index = world.rooms().size() - 1;
        play.deck = Deck::kMid;
        look(200, 2700);
    }
    void look(int yaw, float away) {
        play.camera.yaw = yaw, play.camera.pitch = 330;
        const Vec3 ahead = play.camera.forward();
        play.camera.position = {(room().at.x + room().size.along / 2.0f) * 256.0f - ahead.x * away,
                                (room().at.y + room().size.across / 2.0f) * 256.0f - ahead.y * away,
                                -250 - ahead.z * away};
    }
    const Room& room() const { return world.rooms()[index]; }
    const Casino& wheel() const { return room().casino; }
    bool visits(int number) const {
        const Peep* p = world.peep(number);
        return p && p->job == Peep::Job::kUse && p->target == static_cast<int>(index);
    }
    bool is_at(int number, Peep::AtRoulesse act) const {
        return visits(number) && world.peep(number)->act == act &&
               world.peep(number)->busy >= world.walk_in(*world.peep(number));
    }
};

Image picture_of(const std::string& game_dir, StationPlay& play, double fraction) {
    const auto copy = StationPlay::load(game_dir + "/app", play.save());
    copy->set_layout(make_layout(640, 480, 0, true, false));
    copy->deck = Deck::kMid;
    copy->camera = play.camera;
    Image picture(kSceneWidth, kSceneHeight);
    draw_scene(copy->view((copy->world.round() + fraction) / World::kRoundsPerSecond, false).triangles, picture);
    return picture;
}

void shot(const std::string& game_dir, StationPlay& play, const std::string& name) {
    if (shots_folder()) keep_shot(name, picture_of(game_dir, play, 0.5));
}

}  // namespace

RE_TEST_DATA(a_casino_is_bought_built_and_played) {
    StationPlay play(game_dir + "/app", 7, false, "English", 3u);
    World& world = play.world;
    world.lock(Deck::kMid, false);
    world.energy.stored = 200000;
    check(world.list_price("hard_plan_crate", "casino") > 0, "its plans have a price");
    check(play.script.read(world, "casino_count") == 0, "none yet");
    world.discover("@casino");
    const auto sold = world.products();
    check(std::any_of(sold.begin(), sold.end(), [](const Product& p) { return p.content == "casino"; }),
          "the factory makes crates of it once it is known");
    const RoomPlacement plan = planned(world);
    check(room_footprint(plan).along == 8 && room_footprint(plan).across == 9, "eight cells wide and nine deep");
    for (int i = 0; i < 4; ++i) {
        world.buffer.push_back({"scutter_crate", "1", 0, 0, Deck::kSub, 0});
        check(world.unpack(world.buffer.size() - 1, world.span(Deck::kSub).first_cell() + 6 + i, 16, Deck::kSub, 0),
              "a scuzzer");
    }
    world.buffer.push_back({"hard_plan_crate", "casino", 0, 0, Deck::kSub, 0});
    check(world.unpack(world.buffer.size() - 1, plan.x, plan.y, plan.deck, plan.quarter_turns), "it is set down");
    const size_t index = world.rooms().size() - 1;
    check(step_until(world, 9000, [&] { return world.rooms()[index].built(); }), "the scuzzers build it");
    check(play.script.read(world, "casino_count") == 1, "the scripts count it");
    const int guest = add_guest(world, "salt_hog");
    check(step_until(world, 3000,
                     [&] {
                         const Peep* p = world.peep(guest);
                         return p && p->job == Peep::Job::kUse && p->target == static_cast<int>(index) && p->charge;
                     }),
          "a bored salt hog stakes on a colour");
}

RE_TEST_DATA(a_guest_of_the_casino_wins_and_another_loses) {
    Hall hall(game_dir);
    World& world = hall.world;
    step_until(world, 2, [] { return false; });
    std::set<std::string> heard;
    int wins = 0, losses = 0;
    bool resident_paid = false;
    std::map<int, Peep> before;
    std::vector<int> guests;
    for (const char* race : {"salt_hog", "gor", "targ", "karmarama", "zedem_monk"})
        guests.push_back(add_guest(world, race));
    world.peep(guests[1])->resident = true;
    hall.look(0, 2300);
    const int price = world.visit_price(hall.room());
    check(price > 0, "a game costs something");
    for (int i = 0; i < 4000 && !(wins && losses && resident_paid); ++i) {
        before.clear();
        for (const int g : guests)
            if (const Peep* p = world.peep(g)) before[g] = *p;
        const int wear = hall.room().wear;
        world.energy.stored = 100000;
        world.step();
        hall.play.feel_round();
        for (const std::string& file : hall.play.take_sounds()) {
            check(std::filesystem::exists(game_dir + "/app/" + file), "the game has " + file);
            heard.insert(std::filesystem::path(file).stem().string());
        }
        int lost_now = 0;
        for (const int g : guests) {
            const Peep* p = world.peep(g);
            if (!p || !before.count(g) || !hall.visits(g) || p->job != before[g].job) continue;
            const Peep& was = before[g];
            if (p->act == Peep::kBets && was.act == Peep::kPresses) {
                check(p->charge == Casino::kRed || p->charge == Casino::kGreen, "it stakes on red or green");
                check(p->money == std::max(-1, was.money - price), "and pays for it");
                resident_paid |= p->resident;
            }
            if (was.act != Peep::kBets || p->act == Peep::kBets) continue;
            // Whoever leaves at once has no stake any more, so the money tells who has won.
            const bool won = p->money == was.money + 2 * price;
            check(won == (was.charge == hall.wheel().shown), "who has staked on the colour that came wins");
            if (won) {
                if (!wins++) shot(game_dir, hall.play, "casino_2_wins");
                check(p->needs[kFun] > was.needs[kFun], "which is fun");
            } else {
                ++lost_now;
                if (!losses++) shot(game_dir, hall.play, "casino_3_loses");
                check(p->money == was.money, "a loser gets nothing");
                check(p->needs[kMind] < was.needs[kMind], "and is cross");
            }
        }
        if (lost_now) check(hall.room().wear >= wear + 100 * lost_now, "which the room has to suffer for");
    }
    check(wins > 0, "somebody has won");
    check(losses > 0, "and somebody has lost");
    check(resident_paid, "a resident pays like everybody else");
    check(heard.count("click") && heard.count("win"), "stake and stop are heard");
    check(heard.count("redwins") || heard.count("greenwins") || heard.count("housewins"), "and who has won");
}

// One game of the wheel, from its start to the next one.
RE_TEST_DATA(the_roulesse_wheel_runs_stops_and_names_a_colour) {
    Hall hall(game_dir);
    World& world = hall.world;
    std::set<int> colours;
    for (int game = 0; game < 12; ++game) {
        check(step_until(world, 60, [&] { return hall.wheel().countdown == Casino::kCountFrom; }), "it starts");
        check(hall.wheel().shown == Casino::kNone, "with nothing decided");
        int fastest = 0;
        check(step_until(world, 126,
                         [&] {
                             fastest = std::max(fastest, hall.wheel().speed);
                             return hall.wheel().countdown == 0;
                         }),
              "it stops within 125 rounds");
        check(fastest == 100 && hall.wheel().speed == 0, "after it has been fast");
        const int angle = hall.wheel().angle;
        Casino stopping = hall.wheel();  // it turns a last bit after the colour is settled
        stopping.angle = stopping.before;
        check(step_until(world, 11, [&] { return hall.wheel().shown != Casino::kNone; }), "a colour has won");
        check(hall.wheel().angle == angle, "while it stands still");
        check(hall.wheel().shown == stopping.colour(), "the one under the ball");
        colours.insert(hall.wheel().shown);
        check(step_until(world, 5, [&] { return hall.wheel().shown == Casino::kNone; }), "but not for long");
    }
    check(colours.count(Casino::kRed) && colours.count(Casino::kGreen), "it is not always the same");
    // Without power it runs down and starts from the beginning when that comes back.
    check(step_until(world, 200, [&] { return hall.wheel().speed == 100; }), "it runs again");
    check(hall.play.whirring().volume > 0 && hall.play.whirring().pitch > 2, "which is heard");
    check(std::filesystem::exists(game_dir + "/app/data/sfx/" + hall.play.whirring().file), "with a sound of the game");
    check(world.switch_room(hall.index), "switched off");
    check(step_until(world, 200, [&] { return hall.wheel().speed == 0; }), "it runs down");
    check(hall.play.whirring().file.empty(), "in silence");
    step_until(world, 3, [] { return false; });
    check(hall.wheel().countdown == Casino::kCountFrom, "and waits");
}

RE_TEST_DATA(a_saved_game_keeps_the_casino_and_its_gambler) {
    Hall hall(game_dir, 1);
    World& world = hall.world;
    const int number = add_guest(world, "salt_hog");
    check(step_until(world, 3000, [&] { return hall.is_at(number, Peep::kBets) && hall.wheel().speed == 100; }),
          "a guest has staked and the wheel turns");
    hall.look(700, 2300);
    shot(game_dir, hall.play, "casino_1_stakes");
    const auto copy = StationPlay::load(game_dir + "/app", hall.play.save());
    check(copy->script.read(copy->world, "casino_count") == 1, "the casino is there");
    const Casino &was = hall.wheel(), &is = copy->world.rooms()[hall.index].casino;
    check(is.angle == was.angle && is.before == was.before && is.drift == was.drift && is.speed == was.speed &&
              is.countdown == was.countdown && is.house == was.house && is.dice.state == was.dice.state,
          "with its wheel");
    const Peep *then = world.peep(number), *now = copy->world.peep(number);
    check(now && now->job == then->job && now->act == then->act && now->place == then->place &&
              now->charge == then->charge && now->stride == then->stride,
          "and its guest");
    // Both go on alike.
    for (int i = 0; i < 200; ++i) world.step(), copy->world.step();
    const Casino& later = copy->world.rooms()[hall.index].casino;
    check(later.angle == hall.wheel().angle && later.countdown == hall.wheel().countdown, "and plays on the same");
    check(copy->world.peep(number)->money == world.peep(number)->money, "for the same money");
}

// A second of it in ten pictures.
RE_TEST_DATA(a_roulesse_wheel_turns_in_ten_pictures_of_a_second) {
    Hall hall(game_dir);
    World& world = hall.world;
    check(step_until(world, 200, [&] { return hall.wheel().speed == 100; }), "it is at its fastest");
    Image last;
    int differ = 0;
    // In sixtieths of a second: six from picture to picture, ten a round.
    int at = 0;
    for (int i = 0; i < 10; ++i) {
        const Image picture = picture_of(game_dir, hall.play, at / 10.0);
        size_t changed = 0;
        for (size_t k = 0; i && k < picture.px.size(); ++k) changed += picture.px[k] != last.px[k];
        differ += changed > 500;
        keep_shot("casino_second_" + std::to_string(i), picture);
        last = picture;
        at += 6;
        if (at >= 10) at -= 10, world.step();
    }
    check(differ == 9, "every picture differs from the one before");
    // The ball goes round one way, the pockets the other, and none of them jumps between two rounds.
    float ball = casinos(world, 0, Deck::kMid)[0].angle;
    for (int i = 1; i <= 40; ++i) {
        if (i % 4 == 0) world.step();
        const float now = casinos(world, static_cast<float>(i % 4) / 4, Deck::kMid)[0].angle;
        const float moved = std::remainder(now - ball, 2048.0f);
        check(moved > 10 && moved < 40, "the ball runs on evenly");
        ball = now;
    }
}

RE_TEST_DATA(a_worn_casino_flickers_and_a_faulty_one_lets_everybody_win) {
    Hall hall(game_dir);
    World& world = hall.world;
    const auto dark = [&] {
        uint32_t out = 0;
        step_until(world, 60, [&] { return out |= casinos(world, 0, Deck::kMid)[0].dark, false; });
        return out;
    };
    check(dark() == 0, "a new wheel does not flicker");
    while (hall.room().wear < 60000) world.use(hall.index);
    check(dark() != 0, "a worn one does");
    std::set<int> houses;
    for (int game = 0; game < 20; ++game) {
        check(step_until(world, 200, [&] { return hall.wheel().countdown == Casino::kCountFrom; }), "a new game");
        houses.insert(hall.wheel().house);
        world.step();
    }
    check(houses.size() > 3 && *houses.rbegin() <= 9, "and its house has now more pockets, now fewer");
    int number = add_guest(world, "gor");
    int games = 0;
    for (int i = 0; i < 6000 && games < 4; ++i) {
        world.energy.stored = 100000;
        if (!world.peep(number)) number = add_guest(world, "gor");
        const bool bets = hall.is_at(number, Peep::kBets), faulty = hall.room().faulty;
        world.step();
        if (!bets || !faulty || !hall.room().faulty || hall.is_at(number, Peep::kBets)) continue;
        ++games;
        check(world.peep(number)->act != Peep::kLoses, "nobody loses at a faulty wheel");
    }
    check(games == 4, "it was faulty often enough");
}

RE_TEST_DATA(a_casino_without_power_sends_its_guests_away) {
    Hall hall(game_dir);
    World& world = hall.world;
    const int number = add_guest(world, "salt_hog");
    check(step_until(world, 3000, [&] { return hall.is_at(number, Peep::kBets); }), "a guest has staked");
    check(world.switch_room(hall.index), "switched off");
    check(step_until(world, 30, [&] { return !hall.room().working(); }), "without power");
    const int money = world.peep(number)->money;
    check(step_until(world, 100, [&] { return !hall.visits(number); }), "it goes");
    check(world.peep(number)->money == money, "and its stake is gone");
    check(!step_until(world, 600, [&] { return hall.visits(number); }), "and does not come back");
}

// Every place has its desk and its lamp, whichever way the room is turned, and nobody walks through a desk.
RE_TEST_DATA(the_guests_of_the_casino_stand_at_their_desks) {
    const Model model = load_ssm(read_file(game_dir + "/app/data/casino/casino.SSM"));
    const auto hall =
        std::find_if(model.meshes.begin(), model.meshes.end(), [](const Mesh& m) { return m.name == "casino"; });
    check(hall != model.meshes.end(), "the model has its hall");
    std::vector<Vec3> desks;
    for (const Submesh& s : hall->submeshes)
        if (s.texture == "casino03.tga")
            for (const Vertex& v : s.vertices) desks.push_back(hall->points[v.point]);
    Room room;
    room.at = {"casino", 10, 10, Deck::kMid, 0};
    for (int turns = 0; turns < 4; ++turns) {
        room.at.quarter_turns = turns, room.size = room_footprint(room.at);
        const float x = room.at.x + room.size.along / 2.0f, y = room.at.y + room.size.across / 2.0f;
        // Before its front.
        std::array<float, 2> door{0, 5};
        for (int q = 0; q < turns; ++q) door = {-door[1], door[0]};
        door = {x + door[0], y + door[1]};
        for (int place = 0; place < Casino::kPlaces; ++place) {
            const std::array<float, 2> at = casino_place(room, place), looks = casino_view(room, place);
            const std::array<float, 2> last = casino_way(room, door, place, 1);
            check(std::hypot(last[0] - at[0], last[1] - at[1]) < 0.01f, "the way ends at the place");
            const auto nearest = [&](std::array<float, 2> p) {
                p = {p[0] - x, p[1] - y};
                for (int q = 0; q < turns; ++q) p = {p[1], -p[0]};
                float least = 1e9f;
                for (const Vec3& d : desks) least = std::min(least, std::hypot(d.x / 256 - p[0], d.y / 256 - p[1]));
                return least;
            };
            const float ahead = std::hypot(looks[0] - at[0], looks[1] - at[1]);
            const std::array<float, 2> hand{at[0] + (looks[0] - at[0]) / ahead * 0.4f,
                                            at[1] + (looks[1] - at[1]) / ahead * 0.4f};
            check(nearest(hand) < 0.3f, "its desk is before it");
            for (int i = 0; i <= 50; ++i)
                check(nearest(casino_way(room, door, place, static_cast<float>(i) / 50)) > 0.2f, "the way is free");
        }
    }
}

// The rules count the frames of the models' takes.
RE_TEST_DATA(the_takes_at_the_roulesse_wheel_are_as_long_as_in_the_models) {
    const std::map<std::string, std::string> kFiles{
        {"salt_hog", "salt hog.ssm"}, {"grey", "grey.ssm"},           {"targ", "grekkatag.SSM"},
        {"zedem_monk", "zedem.ssm"},  {"siren", "siren.ssm"},         {"male_siren", "malesiren.ssm"},
        {"gor", "gor.ssm"},           {"karmarama", "karmarama.ssm"}, {"turakken", "turk.ssm"},
        {"gem_slug", "gem slug.ssm"}, {kPenitent, "penance suit.ssm"}};
    for (const auto& [race, file] : kFiles) {
        const Model model = load_ssm(read_file(game_dir + "/app/data/" + file));
        const auto mesh = std::find_if(model.meshes.begin(), model.meshes.end(),
                                       [](const Mesh& m) { return !m.animation.joints.empty(); });
        check(mesh != model.meshes.end(), race + " is animated");
        const auto frames = [&](const char* take) {
            return has_take(mesh->animation, take) ? static_cast<int>(take_length(mesh->animation, take)) : 0;
        };
        const GambleTakes& takes = gamble_takes(race);
        check(race == takes.race, race + " has its row");
        check(frames("stand") == takes.stands && frames("pressbutton") == takes.presses &&
                  frames("happy") == takes.cheers && frames("unhappy") == takes.grumbles,
              race + ": stand " + std::to_string(frames("stand")) + ", pressbutton " +
                  std::to_string(frames("pressbutton")) + ", happy " + std::to_string(frames("happy")) + ", unhappy " +
                  std::to_string(frames("unhappy")));
    }
}
