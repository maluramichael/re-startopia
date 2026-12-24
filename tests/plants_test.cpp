// The plants of the bio deck and the Karmaramas who plant them (docs/architecture.md, "Pflanzen und Ernte").
#include <optional>
#include <string>
#include <vector>

#include <re/test.h>

#include "world/mission.h"
#include "world/mission_run.h"
#include "world/world.h"

using namespace startopia;
using re::test::check;

namespace {

constexpr int kMission = 5;  // the one that asks for food

// The first cell a plant may stand on whose spot gives that type a rate the caller likes.
template <class Wanted>
std::optional<std::array<int, 2>> spot(const World& world, int type, Wanted wanted) {
    for (int x = world.span().first_cell(); x < world.span().end_cell(); x += 2)
        for (int y = 2; y <= 30; y += 2)
            if (world.plantable(x, y) && wanted(world.plant_growth(type, x, y))) return std::array<int, 2>{x, y};
    return std::nullopt;
}

struct Station {
    std::string dir;
    MissionStart start;
    World world;
    explicit Station(const std::string& game_dir)
        : dir(game_dir + "/app"), start(load_mission(dir, kMission)), world(dir, kMission, start) {
        world.lock(Deck::kBio, false);
    }
    void run(int rounds) {
        for (int i = 0; i < rounds; ++i) world.step();
    }
};

}  // namespace

// A plant grows on a spot of its climate and dies on one that is not.
RE_TEST_DATA(plants_grow_only_in_their_climate) {
    Station s(game_dir);
    World& world = s.world;
    int good = -1, bad = -1;
    for (int type = 0; type < 18 && (good < 0 || bad < 0); ++type) {
        const auto fits = spot(world, type, [](float rate) { return rate > 0; });
        const auto hurts = spot(world, type, [](float rate) { return rate < 0; });
        if (!fits || !hurts) continue;
        check(world.sow(type, (*fits)[0], (*fits)[1]), "sown where it fits");
        check(world.sow(type, (*hurts)[0], (*hurts)[1]), "sown where it does not");
        good = bad = type;
    }
    check(good >= 0, "the land has both");
    s.run(400);
    check(world.plants().size() == 1, "the one out of its climate is gone: " + std::to_string(world.plants().size()));
    const Plant first = world.plants().at(0);
    check(first.size > 0, "the other grows");
    s.run(400);
    check(world.plants().at(0).size > first.size, "and goes on");
    check(!world.sow(good, first.x, first.y), "one to a cell");
    check(!world.sow(good, first.x + 1, first.y), "every second cell only");
}

// A hired Karmarama plants on the bio deck; marked, the full plant turns into crates of its goods, which the player
// takes aboard; the script's counters see the plant and the crate.
RE_TEST_DATA(plants_karmarama_to_crate) {
    Station s(game_dir);
    World& world = s.world;
    Guest gardener;
    gardener.race = "karmarama";
    gardener.resident = true;
    gardener.talent = {5, 5, 5};
    world.add_peep(gardener);
    for (int i = 0; i < 60000 && world.plants().empty(); ++i) world.step();
    check(!world.plants().empty(), "it has planted");
    const Plant planted = world.plants().at(0);
    // Any script reads them; that of mission 6 has commands the engine does not know yet (STP-6107).
    const MissionRun script(s.dir, 1);
    const std::string counter = std::string(plant_name(planted.type)) + "_count";
    check(script.read(world, counter) >= 1, counter);

    check(world.mark_harvest(0), "marked");
    const std::array<const char*, 2> yield = plant_yield(planted.type);
    const std::string goods = yield[0] ? yield[0] : yield[1];
    const int before = world.cargo(goods);
    for (int i = 0; i < 200000 && world.cargo(goods) == before; ++i) world.step();
    check(world.cargo(goods) > before, "a crate of " + goods);
    size_t crate = 0;
    while (crate < world.portables.size() &&
           !(world.portables[crate].type == goods && world.portables[crate].deck == Deck::kBio))
        ++crate;
    check(crate < world.portables.size(), "it lies on the bio deck");
    check(world.beam_in(crate), "beamed aboard");
    check(script.read(world, goods + "_count") > before, "the script counts it");
}
