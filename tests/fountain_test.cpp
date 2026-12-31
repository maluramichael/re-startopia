// The Plaza Fountain: bought, set down, its water, and the guests who sit on its benches for nothing
// (docs/mechanik.md, "Plaza Fountain").
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <re/test.h>

#include "formats/pose.h"
#include "formats/ssm.h"
#include "mid_deck_room.h"
#include "platform/files.h"

using namespace startopia;
using re::test::check;

namespace {

// A station with a fountain and nobody near it.
struct Plaza : MidDeckRoom {
    explicit Plaza(const std::string& game_dir, int quarter_turns = 0)
        : MidDeckRoom(game_dir, "fountain", quarter_turns) {
        look(200, 3000);
    }
    void look(int yaw, float away) { MidDeckRoom::look(yaw, 200, 250, away); }
    const Fountain& water() const { return room().fountain; }
    bool is_at(int number, Peep::AtFountain act) const {
        return visits(number) && world.peep(number)->act == act &&
               world.peep(number)->busy >= world.walk_in(*world.peep(number));
    }
};

size_t changed(const Image& a, const Image& b) {
    size_t out = 0;
    for (size_t i = 0; i < a.px.size(); ++i) out += a.px[i] != b.px[i];
    return out;
}

// How high the model stands over the floor at a point seen from its middle.
float height_at(const Model& model, float x, float y) {
    float highest = 0;
    for (const Mesh& mesh : model.meshes)
        for (const Submesh& s : mesh.submeshes)
            for (const auto& t : s.faces) {
                const Vec3 a = mesh.points[s.vertices[t.vertex[0]].point],
                           b = mesh.points[s.vertices[t.vertex[1]].point],
                           c = mesh.points[s.vertices[t.vertex[2]].point];
                const float area = (b.y - c.y) * (a.x - c.x) + (c.x - b.x) * (a.y - c.y);
                if (std::abs(area) < 0.001f) continue;
                const float p = ((b.y - c.y) * (x - c.x) + (c.x - b.x) * (y - c.y)) / area;
                const float q = ((c.y - a.y) * (x - c.x) + (a.x - c.x) * (y - c.y)) / area;
                if (p >= 0 && q >= 0 && p + q <= 1)
                    highest = std::max(highest, -(p * a.z + q * b.z + (1 - p - q) * c.z));
            }
    return highest;
}

}  // namespace

RE_TEST_DATA(a_fountain_is_bought_built_and_enjoyed) {
    StationPlay play(game_dir + "/app", 7, false, "English", 3u);
    World& world = play.world;
    world.lock(Deck::kMid, false);
    world.energy.stored = 200000;
    check(world.list_price("hard_plan_crate", "fountain") > 0, "its plans have a price");
    check(play.script.read(world, "fountain_count") == 0, "none yet");
    world.discover("@fountain");
    const auto sold = world.products();
    check(std::any_of(sold.begin(), sold.end(), [](const Product& p) { return p.content == "fountain"; }),
          "the factory makes crates of it once it is known");
    const RoomPlacement plan = planned(world, "fountain");
    check(room_footprint(plan).along == 8 && room_footprint(plan).across == 8, "eight cells wide and deep");
    add_scuzzers(world);
    world.buffer.push_back({"hard_plan_crate", "fountain", 0, 0, Deck::kSub, 0});
    check(world.unpack(world.buffer.size() - 1, plan.x, plan.y, plan.deck, plan.quarter_turns), "it is set down");
    const size_t index = world.rooms().size() - 1;
    check(step_until(world, 9000, [&] { return world.rooms()[index].built(); }), "the scuzzers build it");
    check(play.script.read(world, "fountain_count") == 1, "the scripts count it");
    const int guest = add_guest(world, "salt_hog");
    const auto on_bench = [&] {
        const Peep* p = world.peep(guest);
        return p && p->job == Peep::Job::kUse && p->target == static_cast<int>(index) && p->act == Peep::kSits;
    };
    check(step_until(world, 3000, on_bench), "a bored salt hog sits down at it");
    const int fun = world.peep(guest)->needs[kFun];
    check(step_until(world, 300, [&] { return !on_bench(); }), "and gets up again");
    step_until(world, 10, [] { return false; });
    check(world.peep(guest)->needs[kFun] > fun + 2000, "with more fun than before");
}

// A visit step by step: free, and the mood comes once, at its end.
RE_TEST_DATA(a_visit_to_the_fountain_costs_nothing_and_pays_out_once) {
    for (const char* race : {"salt_hog", "gem_slug"}) {
        Plaza plaza(game_dir);
        World& world = plaza.world;
        const int number = add_guest(world, race);
        check(world.visit_price(plaza.room()) == 0, "it has no price");
        check(step_until(world, 3000, [&] { return plaza.is_at(number, Peep::kArrives); }), "a guest comes");
        const int money = world.peep(number)->money;
        std::map<int, int> rounds;
        int last = Peep::kArrives, gains = 0;
        while (plaza.visits(number)) {
            const Peep before = *world.peep(number);
            world.step();
            const Peep& p = *world.peep(number);
            if (p.busy >= 0) {
                check(p.act == last || p.act == last + 1, "one thing after the other");
                last = p.act;
                ++rounds[p.act];
            }
            const int gain = p.needs[kFun] - before.needs[kFun];
            check(gain < 1000 || (before.act == Peep::kLingers && p.busy < 0), "nothing before it goes");
            gains += gain >= 1000;
        }
        check(last == Peep::kLingers && gains == 1, "it has had its fun once");
        // 97 rounds after the first cycle, and to the end of the last one.
        check(rounds[Peep::kSits] >= 97 && rounds[Peep::kSits] <= 105,
              std::string(race) + " sits for " + std::to_string(rounds[Peep::kSits]) + " rounds");
        check(world.peep(number)->money == money, "for nothing");
    }
}

RE_TEST_DATA(eight_guests_sit_around_a_fountain) {
    Plaza plaza(game_dir, 1);
    World& world = plaza.world;
    for (const char* race :
         {"salt_hog", "grey", "targ", "gor", "karmarama", "zedem_monk", "siren", "male_siren", "turakken", "gem_slug"})
        add_guest(world, race);
    size_t most = 0;
    std::set<int> used;
    step_until(world, 2500, [&] {
        std::set<int> places;
        size_t guests = 0, sit = 0;
        for (const Peep& p : world.peeps()) {
            if (!plaza.visits(p.number)) continue;
            ++guests, places.insert(p.place), used.insert(p.place);
            sit += plaza.is_at(p.number, Peep::kSits);
        }
        check(places.size() == guests, "no two on one place");
        check(guests <= Fountain::kPlaces, "nor more than there are");
        if (sit > most) {
            most = sit;
            plaza.look(200, 2300);
            if (sit >= 4) shot(game_dir, plaza.play, "fountain_2_guests");
        }
        return used.size() == Fountain::kPlaces && most >= 4;
    });
    check(most >= 4, "many sit there at once: " + std::to_string(most));
    check(used.size() == Fountain::kPlaces, "every place is used");
}

RE_TEST_DATA(the_water_rises_with_the_power_and_falls_without) {
    Plaza plaza(game_dir);
    World& world = plaza.world;
    check(step_until(world, 30, [&] { return plaza.room().working(); }), "it has power");
    check(plaza.water().level <= Fountain::kRise, "it starts dry");
    int rounds = 0;
    check(step_until(world, 60, [&] { return ++rounds, plaza.water().level == Fountain::kFull; }), "the water rises");
    check(rounds >= 30 && rounds <= 33, "within 31 rounds");
    world.step();
    const auto high = [&](float fraction) { return fountains(world, fraction, Deck::kMid).at(0).level; };
    check(high(0) == Fountain::kFull && high(1) == Fountain::kFull, "and stays up");
    const Image wet = picture_of(game_dir, plaza.play, 0.5);
    check(world.switch_room(plaza.index), "switched off");
    check(step_until(world, 40, [&] { return plaza.water().level < Fountain::kFull; }), "it falls");
    check(high(0) == plaza.water().before && high(1) == plaza.water().level &&
              high(0.5f) == static_cast<float>(plaza.water().before + plaza.water().level) / 2,
          "evenly from round to round");
    check(step_until(world, 40, [&] { return plaza.water().level == 0 && plaza.water().before == 0; }), "to nothing");
    check(fountains(world, 0, Deck::kMid).empty(), "and then there is none to draw");
    const Image dry = picture_of(game_dir, plaza.play, 0.5);
    check(changed(wet, dry) > 1500, "which shows: " + std::to_string(changed(wet, dry)));
    keep_shot("fountain_1_dry", dry);
    keep_shot("fountain_1_water", wet);
    check(fountains(world, 0, Deck::kSub).empty(), "nor on another deck");
}

RE_TEST_DATA(a_saved_game_keeps_the_fountain_and_its_guest) {
    Plaza plaza(game_dir, 3);
    World& world = plaza.world;
    const int number = add_guest(world, "grey");
    check(step_until(world, 3000, [&] { return plaza.is_at(number, Peep::kSits); }), "a guest sits there");
    check(world.switch_room(plaza.index), "the water is turned off");
    check(step_until(world, 40, [&] { return plaza.water().level < 200; }), "and falls");
    const auto copy = StationPlay::load(game_dir + "/app", plaza.play.save());
    check(copy->script.read(copy->world, "fountain_count") == 1, "the fountain is there");
    const auto same = [&] {
        const Fountain& is = copy->world.rooms()[plaza.index].fountain;
        const Peep &then = *world.peep(number), &now = *copy->world.peep(number);
        return is.level == plaza.water().level && is.before == plaza.water().before && now.job == then.job &&
               now.act == then.act && now.place == then.place && now.stride == then.stride && now.busy == then.busy &&
               now.needs == then.needs;
    };
    check(plaza.water().level > 0 && same(), "with its water and its guest");
    for (int i = 0; i < 200; ++i) world.step(), copy->world.step();
    check(same(), "and both go on alike");
}

// A second of it in ten pictures.
RE_TEST_DATA(the_water_of_a_fountain_runs_in_ten_pictures_of_a_second) {
    Plaza plaza(game_dir);
    World& world = plaza.world;
    check(step_until(world, 90, [&] { return plaza.water().level == Fountain::kFull; }), "the water is up");
    plaza.look(256, 1700);
    Image last;
    int differ = 0;
    // In sixtieths of a second: six from picture to picture, ten a round.
    int at = 0;
    for (int i = 0; i < 10; ++i) {
        const Image picture = picture_of(game_dir, plaza.play, at / 10.0);
        differ += i && changed(picture, last) > 300;
        keep_shot("fountain_second_" + std::to_string(i), picture);
        last = picture;
        at += 6;
        if (at >= 10) at -= 10, world.step();
    }
    check(differ == 9, "every picture differs from the one before");
}

// Nobody walks through a basin or a bench, and behind every place there is a bench.
RE_TEST_DATA(the_way_to_the_benches_of_a_fountain_is_free) {
    const Model model = load_ssm(read_file(game_dir + "/app/data/plaza/fountain.SSM"));
    Room room;
    room.at = {"fountain", 10, 10, Deck::kMid, 0};
    room.size = room_footprint(room.at);
    // It is the same from all four sides.
    const auto height = [&](const std::array<float, 2>& at) {
        return height_at(model, (at[0] - 14) * 256, (at[1] - 14) * 256);
    };
    for (int turns = 0; turns < 4; ++turns) {
        room.at.quarter_turns = turns;
        for (int place = 0; place < Fountain::kPlaces; ++place) {
            const std::array<float, 2> at = fountain_place(room, place), looks = fountain_view(room, place);
            const float ahead = std::hypot(looks[0] - at[0], looks[1] - at[1]);
            const std::array<float, 2> back{(at[0] - looks[0]) / ahead, (at[1] - looks[1]) / ahead};
            float seat = 0;
            for (int i = 0; i < 12; ++i) {
                const float gap = 0.05f * static_cast<float>(i);
                seat = std::max(seat, height({at[0] + back[0] * gap, at[1] + back[1] * gap}));
            }
            check(seat > 60 && seat < 100, "a bench is behind it");
            // From every cell around the room.
            for (int i = 0; i < 32; ++i) {
                const float along = 10.5f + static_cast<float>(i % 8);
                const std::array<float, 2> from = i < 8    ? std::array<float, 2>{along, 9.5f}
                                                  : i < 16 ? std::array<float, 2>{along, 18.5f}
                                                  : i < 24 ? std::array<float, 2>{9.5f, along}
                                                           : std::array<float, 2>{18.5f, along};
                const std::array<float, 2> last = fountain_way(room, from, place, 1);
                check(std::hypot(last[0] - at[0], last[1] - at[1]) < 0.01f, "the way ends at the place");
                check(fountain_way_length(room, from, place) < 24, "and is no detour");
                for (int k = 0; k <= 60; ++k)
                    check(height(fountain_way(room, from, place, static_cast<float>(k) / 60)) < 5, "the way is free");
            }
        }
    }
}

// The rules count the frames of the models' takes.
RE_TEST_DATA(the_takes_on_the_bench_are_as_long_as_in_the_models) {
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
        const BenchTakes& takes = bench_takes(race);
        check(race == takes.race, race + " has its row");
        check(frames("tositting") == takes.sits_down && frames("sitting") == takes.sits &&
                  frames("sittostand") == takes.gets_up,
              race + ": tositting " + std::to_string(frames("tositting")) + ", sitting " +
                  std::to_string(frames("sitting")) + ", sittostand " + std::to_string(frames("sittostand")));
    }
}
