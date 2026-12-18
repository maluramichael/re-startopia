#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <string>

#include <re/test.h>

#include "gfx/bmp.h"
#include "gfx/renderer.h"
#include "menu/front_end.h"
#include "platform/window.h"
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
    // Two seconds later the wall flag has moved, and nothing else.
    const StationScene scene(dir, start);
    Image moved(kSceneWidth, kSceneHeight);
    draw_scene(scene.view(Camera(), 2), moved);
    size_t changed = 0, elsewhere = 0;
    for (int y = 0; y < moved.h; ++y)
        for (int x = 0; x < moved.w; ++x)
            if (moved.at(x, y) != first.px[static_cast<size_t>(y) * moved.w + x])
                ++(x >= 290 && x < 350 && y < 160 ? changed : elsewhere);
    check(changed > 100 && elsewhere == 0, "only the flag moves");
    // Floor, collector pit, the far wall and both bulkheads are all there: little of the picture stays black.
    const size_t black = static_cast<size_t>(std::count(first.px.begin(), first.px.end(), 0xFF000000u));
    check(black < first.px.size() / 20, "the segment fills the picture");
    if (const char* folder = std::getenv("STARTOPIA_SHOTS"))
        check(write_bmp(std::string(folder) + "/station.bmp", first), "write station");
}

RE_TEST_DATA(station_from_the_menu) {
    const std::string dir = game_dir + "/app";
    FrontEnd front(dir, "English", "");
    front.click(262, 144);  // New Profile
    front.type('a');
    front.click(357, 265);
    front.click(367, 382);  // on to the main menu
    front.click(325, 143);  // Play Missions
    front.click(316, 214);  // mission 1
    front.click(367, 389);
    check(front.started_mission() == 1, "mission 1 chosen in the menu");

    const StationScene scene(dir, load_mission(dir, front.started_mission()));
    Camera camera;
    Image start(kSceneWidth, kSceneHeight), later(kSceneWidth, kSceneHeight);
    draw_scene(scene.view(camera), start);
    camera.glide_to({70, 90, 210, 1536, 256});
    for (int i = 0; i < 200; ++i) camera.tick(CameraInput());
    draw_scene(scene.view(camera), later);
    check(start.px != later.px, "another camera, another picture");
    const size_t black = static_cast<size_t>(std::count(later.px.begin(), later.px.end(), 0xFF000000u));
    check(black < later.px.size() / 10, "cam_pos looks into the segment");
    if (const char* folder = std::getenv("STARTOPIA_SHOTS"))
        check(write_bmp(std::string(folder) + "/station-campos.bmp", later), "write station-campos");

    // Direct3D 9 against software, the same scene and camera.
    Window window("test", kSceneWidth, kSceneHeight, true);
    std::string why;
    const auto d3d9 = make_d3d9_renderer(window.hwnd(), &why);
    if (!d3d9) {
        check(std::getenv("CI") != nullptr, "Direct3D 9 device (" + why + ")");
        return;
    }
    window.pump();
    RECT rc = {};
    GetClientRect(window.hwnd(), &rc);
    check(rc.right == kSceneWidth && rc.bottom == kSceneHeight, "a window of the scene's size");
    for (const Image* soft : {&later, &start}) {
        const Camera from = soft == &start ? Camera() : camera;
        Image drawn;
        check(d3d9->draw_3d(scene.view(from), {0, 0, kSceneWidth, kSceneHeight}, &drawn), "drawn");
        // Edges and texel borders fall differently on a graphics card; the picture as a whole must not.
        size_t off = 0;
        for (size_t i = 0; i < drawn.px.size() && i < soft->px.size(); ++i)
            for (int shift = 0; shift < 24; shift += 8)
                if (std::abs(static_cast<int>(drawn.px[i] >> shift & 255) -
                             static_cast<int>(soft->px[i] >> shift & 255)) > 24) {
                    ++off;
                    break;
                }
        const double percent = 100.0 * off / soft->px.size();
        check(drawn.px.size() == soft->px.size() && percent < 3,
              std::to_string(percent) + " percent of the Direct3D 9 pixels differ from the software picture");
        if (const char* folder = std::getenv("STARTOPIA_SHOTS"))
            check(write_bmp(std::string(folder) + (soft == &start ? "/d3d9-start.bmp" : "/d3d9-campos.bmp"), drawn),
                  "write d3d9");
    }
}
