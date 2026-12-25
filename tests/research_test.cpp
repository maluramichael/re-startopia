// The laboratory: what the analyser makes of a crate, the scientists' work and the technology tree, with the numbers of
// mission 5.
#include <algorithm>
#include <cstdlib>
#include <string>

#include <re/test.h>

#include "core/archive.h"
#include "gfx/bmp.h"
#include "gfx/frame.h"
#include "world/sandbox.h"
#include "world/station.h"
#include "world/world.h"

using namespace startopia;
using re::test::check;

namespace {

PortablePlacement crate(const char* type, const char* content = "") {
    PortablePlacement p;
    p.type = type, p.content = content;
    return p;
}

// The station of mission 5 with a port, energy and a laboratory. No script runs.
struct Station {
    explicit Station(const std::string& game_dir, int mission = 12)
        : dir(game_dir + "/app"), world(dir, mission, bare(dir, mission)) {
        add({"collector", 1, 22});
        add({"port", 9, 24});
        add({"laboratory",
             1,
             2,
             Deck::kSub,
             0,
             8,
             5,
             {{"door", 6, 2, 0},
              {"analysis_bin", 1, 6, 2},
              {"lab_bench", 3, 6, 2},
              {"workstation", 5, 6, 2},
              {"microscope", 6, 6, 2},
              {"matter_replicator", 8, 6, 2},
              {"projector", 3, 4, 0}}});
        world.energy.stored = 50000;
    }
    static MissionStart bare(const std::string& dir, int mission) {
        MissionStart start = load_mission(dir, mission);
        start.rooms.clear(), start.portables.clear();
        return start;
    }

    void add(const RoomPlacement& room) { world.add_room(room, room_footprint(room)); }
    const Room& lab() const { return world.rooms().back(); }
    void add_scientist() {
        Guest guest;
        guest.race = "turakken", guest.resident = true, guest.talent = {5, 5, 5};
        world.add_peep(guest);
    }
    // From the pattern buffer onto the laboratory's floor.
    bool drop(const PortablePlacement& p) {
        world.buffer.push_back(p);
        if (world.put_down(world.buffer.size() - 1, Deck::kSub, 2, 3)) return true;
        world.buffer.pop_back();
        return false;
    }
    template <class Condition>
    bool until(const Condition& holds, int most) {
        for (int i = 0; i < most && !holds(); ++i) world.step();
        return holds();
    }

    // With STARTOPIA_SHOTS: seen from above and in front of a cell of the floor.
    void picture(const std::string& name, float x, float y, float height = 1500, int pitch = 330) {
        const char* folder = std::getenv("STARTOPIA_SHOTS");
        if (!folder) return;
        const MissionStart start = bare(dir, 12);
        StationScene scene(dir, start);
        std::vector<RoomPlacement> rooms;
        for (const Room& r : world.rooms()) rooms.push_back(r.at);
        scene.place(rooms, world.portables, world.litter());
        scene.analyse(analysers(world, 0));
        scene.unpack(crate_poses(world, 0));
        Camera camera;
        camera.position = {x * kCellSize, y * kCellSize, -height};
        camera.pitch = pitch;
        Frame frame;
        frame.triangles = scene.view(camera, world.round() / 6.0, true, {}, figures(world, 0));
        Image out(kSceneWidth, kSceneHeight);
        compose(frame, out);
        check(write_bmp(std::string(folder) + "/" + name + ".bmp", out), "write " + name);
    }

    std::string dir;
    World world;
};

}  // namespace

RE_TEST_DATA(analysing_leads_along_the_technology_tree) {
    Station s(game_dir);
    World& w = s.world;
    // Food is known from the start and stands for the dine-o-mat, medical supplies have to be found out themselves.
    check(w.lesson(crate("food_supply_crate")) == "vendor", "food teaches the dine-o-mat");
    check(w.lesson(crate("medical_supply_crate")) == "medical_supply", "medical supplies first");
    check(w.lesson(crate("scutter_crate", "1")) == "scutter_level1", "the droid itself first");
    check(w.lesson(crate("junk")) == "", "junk is no crate");

    w.discover("@vendor");
    check(w.lesson(crate("food_supply_crate")) == "food_supply", "nothing new: the food gets better");
    check(w.lesson(crate("hard_plan_crate", "vendor")) == "rough_bar" ||
              w.lesson(crate("hard_plan_crate", "vendor")) == "vendor",
          "the dine-o-mat leads on or gets better");

    check(!w.knows("@projector"), "no projector yet");
    w.discover("@laboratory");
    check(w.knows("@projector") && w.knows("@lab_bench"), "a laboratory comes with its projector and bench");
    check(w.can_furnish("projector") && w.can_furnish("lab_bench") && !w.can_furnish("microscope"),
          "what a laboratory can be furnished with");
    // The exe has no model for the bin and nothing researches it: not offered, and no laboratory needs one.
    check(!w.can_furnish("analysis_bin"), "no analysis bin");
    RoomPlacement lab{"laboratory", 1, 1, Deck::kSub, 0, 8, 5};
    lab.fittings = {{"door", 7, 1, 0}, {"projector", 5, 2, 0}};
    check(furnished(lab), "a door and the analyser make a laboratory");
}

RE_TEST_DATA(scientists_research_what_is_on_the_analyser) {
    Station s(game_dir);
    World& w = s.world;
    check(!s.drop(crate("junk")), "the analyser takes no junk");
    check(s.drop(crate("food_supply_crate")), "it takes food");
    check(s.lab().studies == "vendor" && w.buffer.empty(), "and looks for the dine-o-mat in it");
    check(s.lab().shines == w.round() + 24, "what has just been put there is shown for a while");
    check(!s.drop(crate("ore_crate")), "one thing at a time");

    // The crate lies on the projector and turns, over a saved game as well.
    const std::vector<CratePose> lies = crate_poses(w, 0);
    check(lies.size() == 1 && lies[0].analysed && lies[0].crate.type == "food_supply_crate" && lies[0].crate.x == 3 &&
              lies[0].crate.y == 4,
          "the crate lies on the projector");
    check(crate_poses(w, 0.5f)[0].turn < lies[0].turn, "and turns");
    Bytes file;
    Archive written(file);
    w.archive(written);
    Station other(game_dir);
    Reader in(file);
    Archive read(in);
    other.world.archive(read);
    const std::vector<CratePose> again = crate_poses(other.world, 0);
    check(again.size() == 1 && again[0].crate.type == "food_supply_crate", "a loaded game has it too");
    s.picture("laboratory-crate", 4, 11);
    for (int i = 0; i < 40; ++i) w.step();
    s.picture("laboratory-crate-later", 4, 11);

    for (int i = 0; i < 160; ++i) w.step();
    check(!w.knows("@vendor"), "nobody there, nothing found");
    check(analysers(w, 0).empty(), "and nothing shines");

    s.add_scientist();
    s.until(
        [&] {
            return std::any_of(w.peeps().begin(), w.peeps().end(),
                               [](const Peep& p) { return p.job == Peep::Job::kUse && p.busy > 14; });
        },
        600);
    check(s.until(
              [&] {
                  const std::vector<AnalyserPose> lit = analysers(w, 0);
                  return lit.size() == 1 && lit[0].bright > 0.5f && lit[0].found > 0.6f;
              },
              1000),
          "a scientist at work lights the analyser");
    s.picture("laboratory", 4, 11);
    s.picture("laboratory-top", 4, 6, 2200, 480);
    check(s.until([&] { return w.knows("@vendor"); }, 3000), "a Turakken finds it");
    check(w.level("@vendor") == 1 && w.discoveries() == 1 && s.lab().studies.empty(), "discovered, the analyser free");
    check(crate_poses(w, 0).empty(), "and the crate is gone");

    const auto price = [&] {
        for (const Product& p : w.products())
            if (p.type == "hard_plan_crate" && p.content == "vendor") return p.price;
        return -1;
    };
    const int first = price();
    check(first > 0, "the factory can make it now");
    // With nothing on the analyser it is improved, which makes it cheaper.
    check(s.until([&] { return w.level("@vendor") >= 2; }, 6000), "it is improved without a crate");
    check(price() < first, "and costs less");
    // Improving without a crate burns no light.
    check(s.until([&] { return analysers(w, 0).empty(); }, 100), "the light has gone out again");
}

RE_TEST_DATA(technology_out_of_its_crate_takes_one_look) {
    Station s(game_dir);
    s.add_scientist();
    check(s.drop(crate("technology_crate", "@satcom")), "the analyser takes it");
    // One step at the bench, not the thousands of points of the comsensor.
    check(s.until([&] { return s.world.knows("@satcom"); }, 200), "found out at once");
}

// The exe, 0x44D150: every improvement of a plant's technology raises the fastest it grows. Only the sandbox lets
// plants be researched, and no crate of the original teaches one, so the test hands the laboratory a technology crate.
RE_TEST_DATA(research_on_a_plant_makes_it_grow_faster) {
    Station s(game_dir, kSandboxMission);
    s.add_scientist();
    World& w = s.world;
    check(w.level("@water_lily") == 1, "every plant is known from the start");
    // The fastest growth at any spot, whatever grows there.
    const auto most = [&w] {
        float out = 0;
        for (int type = 0; type < kPlantTypes; ++type)
            for (int x = 0; x < kLandColumns; ++x)
                for (int y = 2; y < 30; y += 2) out = std::max(out, w.plant_growth(type, x, y));
        return out;
    };
    const float before = most();
    check(before > 0, "something grows somewhere");
    for (int type = 0; type < kPlantTypes; ++type) {
        check(s.drop(crate("technology_crate", ("@" + std::string(plant_name(type))).c_str())),
              "the analyser takes it");
        check(s.until([&] { return w.level("@" + std::string(plant_name(type))) == 2; }, 30000), "it is improved");
        if (most() > before) return;
    }
    check(false, "an improved plant grows faster");
}
