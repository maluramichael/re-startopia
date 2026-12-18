#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <string>

#include <re/test.h>

#include "gfx/bmp.h"
#include "world/station.h"

using namespace startopia;
using re::test::check;

namespace {

bool at(const Vec3& p, float x, float y) {
    return p.x == x && p.y == y && p.z == 0;
}

void script(const std::string& path, const char* text) {
    std::ofstream(path, std::ios::binary) << text;
}

}  // namespace

RE_TEST(station_reads_the_start_of_a_script) {
    char temp[MAX_PATH];
    check(GetTempPathA(MAX_PATH, temp) > 0, "temp folder");
    const std::string dir = std::string(temp) + "startopia_script";
    for (const char* sub : {"", "/missions", "/missions/09", "/missions/00"}) CreateDirectoryA((dir + sub).c_str(), 0);
    script(dir + "/missions/09/mish09.txt",
           ":autorun\r\nif\r\nthen\r\n\tdisallow decks bio_deck\r\n\tplace_room 2 13 1 1 sub_deck collector east\r\n"
           "\texterior_graphics \"data\\exteriors\\torus3\"\r\n\texterior_graphics \"data\\exteriors\\1\"\r\nend\r\n"
           "{missions\\00\\more.txt}\r\n"
           ":opening\r\nif\r\n\tspeechcount = 3\r\nthen\r\n\tcam_pos 70 90 210 1536 256\r\n"
           "\tplaceportable hard_plan_crate 12 19 sub_deck 600 port ; comment\r\nend\r\n"
           ":later\r\nif\r\nthen\r\n\tcam_pos 1 2 3 4 5\r\n\tplaceportable junk 1 1 sub_deck 0\r\nend\r\n");
    script(dir + "/missions/00/more.txt", ":autorun\r\nif\r\nthen\r\n\tdisallow decks mid_deck\r\nend\r\n");

    const MissionStart start = load_mission(dir, 9);
    check(start.locked_decks == std::vector<Deck>{Deck::kBio, Deck::kMid}, "locked decks, included file too");
    check(start.rooms.size() == 1 && start.rooms[0].type == "collector" && start.rooms[0].quarter_turns == 1, "room");
    check(start.portables.size() == 1 && start.portables[0].content == "port" && start.portables[0].angle == 600,
          "only the opening block places things");
    check(start.cam_pos && (*start.cam_pos)[0] == 70, "camera of the opening block");
    check(start.torus == "data/exteriors/torus3", "a known exterior folder is taken, an unknown one is not");
}

RE_TEST_DATA(station_mission_1) {
    const std::string dir = game_dir + "/app";
    const MissionStart start = load_mission(dir, 1);
    check(start.locked_decks == std::vector<Deck>{Deck::kBio, Deck::kMid}, "bio and entertainment deck are locked");
    check(start.torus == "data/exteriors/torus1" && start.hub == "data/exteriors/hub1" &&
              start.space == "data/exteriors/space/1",
          "default exteriors");
    check(start.cam_pos && *start.cam_pos == std::array<int, 5>{70, 90, 210, 1536, 256}, "cam_pos");

    check(start.rooms.size() == 2, "two rooms");
    if (start.rooms.size() == 2) {
        check(start.rooms[0].type == "collector" && at(room_position(start.rooms[0]), 1536, 4096), "collector");
        check(start.rooms[1].type == "collector_node" && at(room_position(start.rooms[1]), 3328, 4096), "node");
    }
    check(start.portables.size() == 3, "three crates");
    if (start.portables.size() == 3) {
        check(start.portables[0].type == "scutter_crate" && at(portable_position(start.portables[0]), 3200, 4736),
              "first droid crate");
        check(at(portable_position(start.portables[1]), 3456, 4992), "second droid crate");
        check(start.portables[2].content == "port" && at(portable_position(start.portables[2]), 3200, 4992),
              "port crate");
    }

    const Image first = render_station(dir, start);
    check(first.px == render_station(dir, start).px, "two runs draw the same picture");
    // Floor, collector pit, the far wall and both bulkheads are all there: little of the picture stays black.
    const size_t black = static_cast<size_t>(std::count(first.px.begin(), first.px.end(), 0xFF000000u));
    check(black < first.px.size() / 20, "the segment fills the picture");
    if (const char* folder = std::getenv("STARTOPIA_SHOTS"))
        check(write_bmp(std::string(folder) + "/station.bmp", first), "write station");
}
