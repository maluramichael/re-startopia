// The Orophux: bought, set down, grown, and its guests picked up, tossed about and put down again (docs/mechanik.md,
// "Orophux").
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <set>
#include <string>

#include <re/test.h>

#include "formats/pose.h"
#include "formats/ssm.h"
#include "gfx/layout.h"
#include "platform/files.h"
#include "shots.h"
#include "station_play.h"
#include "world/mission_run.h"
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
            const RoomPlacement room{"orophux", x, y, Deck::kMid, quarter_turns};
            if (world.can_place(room)) return room;
        }
    check(false, "somewhere the Orophux fits");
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

// A station with an Orophux and nobody near it.
struct Den {
    StationPlay play;
    World& world;
    size_t index = 0;

    explicit Den(const std::string& game_dir, int quarter_turns = 0)
        : play(game_dir + "/app", 7, false, "English", 3u), world(play.world) {
        world.lock(Deck::kMid, false);
        world.energy.stored = 200000;
        const RoomPlacement plan = planned(world, quarter_turns);
        world.add_room(plan, room_footprint(plan));
        index = world.rooms().size() - 1;
        play.deck = Deck::kMid;
        look(200);
    }
    void look(int yaw) {
        play.camera.yaw = yaw, play.camera.pitch = 260;
        const Vec3 ahead = play.camera.forward();
        play.camera.position = {(room().at.x + 5) * 256.0f - ahead.x * 2700,
                                (room().at.y + 5) * 256.0f - ahead.y * 2700, -350 - ahead.z * 2700};
    }
    // So that the creature and whoever stands at that place are seen side by side.
    void look_across(const std::array<float, 2>& place) {
        const float x = place[0] - room().at.x - 5, y = place[1] - room().at.y - 5;
        int best = 0;
        float least = 1e9f;
        for (int yaw = 0; yaw < 2048; yaw += 128) {
            look(yaw);
            const Vec3 ahead = play.camera.forward();
            if (const float along = std::abs(ahead.x * x + ahead.y * y); along < least) least = along, best = yaw;
        }
        look(best);
    }
    const Room& room() const { return world.rooms()[index]; }
    const Orophux& creature() const { return room().orophux; }
    void grow() {
        check(step_until(world, 200, [&] { return creature().grown(); }), "it grows up");
    }
    bool visits(int number) const {
        const Peep* p = world.peep(number);
        return p && p->job == Peep::Job::kUse && p->target == static_cast<int>(index);
    }
    bool aboard(int number) const { return visits(number) && hidden(world, *world.peep(number)); }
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

RE_TEST_DATA(an_orophux_is_bought_built_and_visited) {
    StationPlay play(game_dir + "/app", 7, false, "English", 3u);
    World& world = play.world;
    world.lock(Deck::kMid, false);
    world.energy.stored = 200000;
    check(world.list_price("hard_plan_crate", "orophux") == 15000, "the plans of the Orophux");
    check(play.script.read(world, "orophux_count") == 0, "none yet");
    world.discover("@orophux");
    const auto sold = world.products();
    check(std::any_of(sold.begin(), sold.end(), [](const Product& p) { return p.content == "orophux"; }),
          "the factory makes crates of it once it is known");
    const RoomPlacement plan = planned(world);
    for (int i = 0; i < 4; ++i) {
        world.buffer.push_back({"scutter_crate", "1", 0, 0, Deck::kSub, 0});
        check(world.unpack(world.buffer.size() - 1, world.span(Deck::kSub).first_cell() + 6 + i, 16, Deck::kSub, 0),
              "a scuzzer");
    }
    world.buffer.push_back({"hard_plan_crate", "orophux", 0, 0, Deck::kSub, 0});
    check(world.unpack(world.buffer.size() - 1, plan.x, plan.y, plan.deck, plan.quarter_turns), "it is set down");
    const size_t index = world.rooms().size() - 1;
    check(step_until(world, 9000, [&] { return world.rooms()[index].built(); }), "the scuzzers build it");
    check(play.script.read(world, "orophux_count") == 1, "the scripts count it");

    const int guest = add_guest(world, "salt_hog");
    int waited = 0;
    check(step_until(world, 200, [&] { return ++waited, world.rooms()[index].orophux.grown(); }), "it grows up");
    check(waited > 90, "which takes its time");
    check(step_until(world, 3000,
                     [&] {
                         const Peep* p = world.peep(guest);
                         return p && p->target == static_cast<int>(index) && hidden(world, *p);
                     }),
          "a bored salt hog is picked up");
    check(play.script.read(world, "orophux_count") == 1, "still one");
}

RE_TEST_DATA(a_visit_to_the_orophux_up_around_and_down) {
    Den den(game_dir);
    World& world = den.world;
    step_until(world, 50, [] { return false; });
    shot(game_dir, den.play, "orophux_0_grows");
    den.grow();
    check(step_until(world, 40, [&] { return den.creature().take == Orophux::kRests; }), "it rests with nobody there");
    const int number = add_guest(world, "gor");
    check(step_until(world, 3000, [&] { return den.creature().take == Orophux::kPicksUp; }), "it wakes for a guest");
    check(den.visits(number) && !den.aboard(number), "who still stands before it");
    const Peep before = *world.peep(number);
    const std::array<float, 2> at = world.inside(before);
    const float dx = at[0] - den.room().at.x - 5, dy = at[1] - den.room().at.y - 5;
    check(std::abs(std::hypot(dx, dy) - 3) < 0.01f, "three cells from the middle");
    std::set<std::string> heard;
    const auto listen = [&] {
        den.play.feel_round();
        for (const std::string& file : den.play.take_sounds()) heard.insert(file);
    };
    const auto step_on = [&](int rounds, auto done) {
        for (int i = 0; i < rounds && !done(); ++i) world.step(), listen();
        return done();
    };
    den.look_across(at);
    check(step_on(5, [&] { return den.creature().progress > 0.4f; }), "it reaches for it");
    shot(game_dir, den.play, "orophux_1_reaches");
    check(step_on(10, [&] { return den.aboard(number); }), "it is picked up");
    check(heard.count("data/sfx/hi/sfx/facilities/orophux/suckup.TFA") == 1, "which is heard");
    check(step_on(20, [&] { return den.creature().undulates(); }), "it is tossed about");
    const std::string loop = den.play.tossing().file;
    check(!loop.empty() && std::filesystem::exists(game_dir + "/app/data/sfx/" + loop), "to a sound of its own");
    shot(game_dir, den.play, "orophux_2_undulates");
    {
        const auto copy = StationPlay::load(game_dir + "/app", den.play.save());
        const Orophux &was = den.creature(), &is = copy->world.rooms()[den.index].orophux;
        check(copy->script.read(copy->world, "orophux_count") == 1, "a saved game keeps the Orophux");
        check(is.growth == was.growth && is.take == was.take && is.then == was.then && is.progress == was.progress &&
                  is.before == was.before && is.wishes.size() == was.wishes.size() && is.dice.state == was.dice.state,
              "with what it does");
        const Peep *then = world.peep(number), *now = copy->world.peep(number);
        check(now && now->job == then->job && now->act == then->act && now->place == then->place, "and its guest");
    }
    check(step_on(60, [&] { return !den.aboard(number); }), "it is put down");
    check(heard.count("data/sfx/hi/sfx/facilities/orophux/spewout.TFA") == 1, "which is heard");
    shot(game_dir, den.play, "orophux_3_puts_down");
    const Peep& after = *world.peep(number);
    check(after.needs[kFun] > before.needs[kFun], "it was fun");
    check(after.money < before.money, "and it has paid");
    check(step_on(60, [&] { return !den.visits(number); }), "it goes");
    check(step_on(60, [&] { return den.creature().take == Orophux::kRests; }), "and the creature rests again");
    check(step_on(20, [&] { return den.play.tossing().file.empty(); }), "in silence");
}

RE_TEST_DATA(an_orophux_serves_its_guests_one_after_the_other) {
    Den den(game_dir, 1);
    World& world = den.world;
    den.grow();
    std::vector<int> guests;
    for (const char* race : {"grey", "salt_hog", "gor", "targ", "karmarama"}) guests.push_back(add_guest(world, race));
    std::set<int> carried;
    size_t most = 0;
    for (int i = 0; i < 3000 && carried.size() < guests.size(); ++i) {
        world.energy.stored = 200000;
        world.step();
        std::set<int> places;
        size_t visitors = 0, aboard = 0;
        for (const Peep& p : world.peeps()) {
            if (!den.visits(p.number) || p.place < 0) continue;
            ++visitors, places.insert(p.place);
            if (den.aboard(p.number)) ++aboard, carried.insert(p.number);
        }
        check(places.size() == visitors, "everybody has a place of its own");
        most = std::max(most, aboard);
    }
    check(carried.size() == guests.size(), "everybody has its turn");
    check(most > 1, "and it carries several at once");
}

// A second of it in ten pictures.
RE_TEST_DATA(an_orophux_moves_in_ten_pictures_of_a_second) {
    Den den(game_dir);
    World& world = den.world;
    den.grow();
    const int number = add_guest(world, "salt_hog");
    check(step_until(world, 3000, [&] { return den.creature().take == Orophux::kPicksUp; }), "it reaches for a guest");
    den.look_across(world.inside(*world.peep(number)));
    Image last;
    int differ = 0;
    // In sixtieths of a second: six from picture to picture, ten a round.
    int at = 0;
    for (int i = 0; i < 10; ++i) {
        const Image picture = picture_of(game_dir, den.play, at / 10.0);
        size_t changed = 0;
        for (size_t k = 0; i && k < picture.px.size(); ++k) changed += picture.px[k] != last.px[k];
        differ += changed > 500;
        keep_shot("orophux_second_" + std::to_string(i), picture);
        last = picture;
        at += 6;
        if (at >= 10) at -= 10, world.step();
    }
    check(differ == 9, "every picture differs from the one before");
}

RE_TEST_DATA(a_worn_orophux_sways_and_spoils_the_ride) {
    Den den(game_dir);
    World& world = den.world;
    den.grow();
    step_until(world, 10, [] { return false; });
    check(den.creature().lean == 0, "a new one stands upright");
    while (den.room().wear < 60000) world.use(den.index);
    world.step();
    check(den.creature().lean > 0.2f, "a worn one leans");
    const float before = den.creature().circling;
    world.step();
    check(den.creature().circling != before, "and circles");
    shot(game_dir, den.play, "orophux_4_worn");
    const int number = add_guest(world, "salt_hog");
    check(step_until(world, 3000, [&] { return den.aboard(number); }), "it still takes guests");
    const int body = world.peep(number)->needs[kBody];
    check(step_until(world, 60, [&] { return !den.aboard(number); }), "and lets them go");
    check(world.peep(number)->needs[kBody] < body - 1000, "the worse for it");
}

RE_TEST_DATA(an_orophux_without_power_puts_its_guest_down) {
    Den den(game_dir);
    World& world = den.world;
    den.grow();
    const int first = add_guest(world, "salt_hog");
    check(step_until(world, 3000, [&] { return den.aboard(first); }), "somebody is on board");
    check(world.switch_room(den.index), "switched off");
    check(step_until(world, 100, [&] { return !den.visits(first); }), "it comes down again and goes");
    const int second = add_guest(world, "gor");
    check(!step_until(world, 600, [&] { return den.visits(second); }), "nobody comes any more");
    check(step_until(world, 60, [&] { return den.creature().take == Orophux::kRests; }), "it rests");
    // Whoever leaves in another way is forgotten.
    check(world.switch_room(den.index), "switched on again");
    check(step_until(world, 3000, [&] { return !den.creature().wishes.empty(); }), "the next one waits");
    world.peep(second)->job = Peep::Job::kIdle, world.peep(second)->place = -1;
    world.peep(second)->needs.fill(kNeedMost), world.peep(first)->needs.fill(kNeedMost);
    check(step_until(world, 60, [&] { return den.creature().wishes.empty(); }), "it does not wait for it for ever");
}

// The rules count the frames of the model's takes.
RE_TEST_DATA(the_takes_of_the_orophux_are_as_long_as_in_its_model) {
    const Model model = load_ssm(read_file(game_dir + "/app/data/orophux/orophux.SSM"));
    const auto mesh = std::find_if(model.meshes.begin(), model.meshes.end(),
                                   [](const Mesh& m) { return !m.animation.joints.empty(); });
    check(mesh != model.meshes.end() && mesh->animation.frame_rate == 30, "the creature is animated");
    for (int take = 0; take < Orophux::kTakes; ++take)
        check(static_cast<int>(take_length(mesh->animation, orophux_take(take).name)) == orophux_take(take).frames,
              std::string("the frames of ") + orophux_take(take).name);
    check(has_take(mesh->animation, "grow"), "it can grow");
    // It bends over the guest it is turned to.
    Orophux creature;
    const std::vector<Affine> bent = pose(mesh->animation, take_moment(mesh->animation, "pickupperson", 14));
    Vec3 middle{};
    for (uint32_t i = 0; i < mesh->points.size(); ++i) {
        const Vec3 p = skin_point(*mesh, bent, i);
        middle.x += p.x, middle.y += p.y;
    }
    for (int place = 0; place < Orophux::kPlaces; ++place) {
        creature.wishes = {{place, true}};
        const float turned = static_cast<float>(creature.turn()) * kPi / 1024, angle = place * kPi / 4;
        const float x = middle.x * std::cos(turned) - middle.y * std::sin(turned),
                    y = middle.x * std::sin(turned) + middle.y * std::cos(turned);
        check((x * std::sin(angle) + y * std::cos(angle)) / std::hypot(x, y) > 0.95f,
              "bent over the guest at place " + std::to_string(place));
    }
    // Leaning turns the body around its foot and leaves the roots where they are.
    const std::vector<Affine> upright = pose(mesh->animation, take_moment(mesh->animation, "stand", 0));
    std::vector<Affine> leaning = upright;
    lean(mesh->animation, leaning, "jansbone", 0.5f, 0);
    float most = 0;
    size_t still = 0;
    for (uint32_t i = 0; i < mesh->points.size(); ++i) {
        const Vec3 a = skin_point(*mesh, upright, i), b = skin_point(*mesh, leaning, i);
        const float moved = b.y - a.y;
        if (std::abs(moved) < 0.01f) ++still;
        if (a.z < -700) most = std::max(most, moved);
    }
    check(still > 0 && most > 200, "it leans to +y");
}
