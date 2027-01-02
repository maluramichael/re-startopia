#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <optional>
#include <string>

#include <re/test.h>

#include "core/bytes.h"
#include "formats/tga.h"
#include "gfx/bmp.h"
#include "gfx/renderer.h"
#include "menu/front_end.h"
#include "platform.h"
#include "platform/window.h"
#include "shots.h"
#include "station_play.h"
#include "world/exterior.h"
#include "world/floor.h"
#include "world/hand.h"
#include "world/projection.h"
#include "world/station.h"

using namespace startopia;
using re::test::check;

namespace {

bool at(const Vec3& p, float x, float y) {
    return p.x == x && p.y == y && p.z == 0;
}

// The mean colour of a rectangle is within 5 levels per channel of what the original shows there at the start.
bool lit(const Image& picture, int x0, int y0, int x1, int y1, int red, int green, int blue) {
    long long sum[3] = {};
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
            for (int k = 0; k < 3; ++k)
                sum[k] += (picture.px[static_cast<size_t>(y) * picture.w + x] >> (16 - 8 * k)) & 255;
    const long long n = static_cast<long long>(x1 - x0) * (y1 - y0);
    return std::abs(sum[0] / n - red) <= 5 && std::abs(sum[1] / n - green) <= 5 && std::abs(sum[2] / n - blue) <= 5;
}

void script(const std::string& path, const char* text) {
    std::ofstream(path, std::ios::binary) << text;
}

// Direct3D 9 draws what the software drew. Edges and texel borders fall differently on a graphics card; the picture as
// a whole must not.
void same_on_the_card(const std::vector<Triangle>& triangles, const Image& soft, const char* name) {
    if (!kHasDirect3d) return;
    Window window("test", kSceneWidth, kSceneHeight, true);
    std::string why;
    const auto d3d9 = make_d3d9_renderer(window, &why);
    if (!d3d9) {
        check(std::getenv("CI") != nullptr, "Direct3D 9 device (" + why + ")");
        return;
    }
    window.pump();
    const WindowSize size = window.client_size();
    check(size.w == kSceneWidth && size.h == kSceneHeight, "a window of the scene's size");
    Image drawn;
    Frame frame;
    frame.triangles = triangles;
    check(d3d9->draw_frame(frame, &drawn), "drawn");
    size_t off = 0;
    for (size_t i = 0; i < drawn.px.size() && i < soft.px.size(); ++i)
        for (int shift = 0; shift < 24; shift += 8)
            if (std::abs(static_cast<int>(drawn.px[i] >> shift & 255) - static_cast<int>(soft.px[i] >> shift & 255)) >
                24) {
                ++off;
                break;
            }
    const double percent = 100.0 * off / soft.px.size();
    check(drawn.px.size() == soft.px.size() && percent < 3,
          std::to_string(percent) + " percent of the Direct3D 9 pixels differ from the software picture");
    keep_shot(name, drawn, std::string("write ") + name);
}

}  // namespace

RE_TEST(station_reads_the_start_of_a_script) {
    const std::string dir = temp_folder() + "startopia_script";
    for (const char* sub : {"", "/missions", "/missions/09", "/missions/00"}) make_folder(dir + sub);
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
    // Later on the wall flag and the lights have moved, and nothing else: the plasma ball with its bolts, the ring over
    // the node and the window strip in the ceiling above the flag.
    const StationScene scene(dir, start);
    // The lamps the original hands to Direct3D (place as x, y, height; colour of 255; range), taken from a trace.
    constexpr float traced[][7] = {{2048, 4084, 1434, 248, 181, 75, 4180}, {1536, 4096, 512, 204, 204, 204, 3000},
                                   {3328, 4096, 300, 153, 204, 255, 3000}, {3642, 501, 320, 255, 255, 255, 500},
                                   {456, 7691, 320, 255, 255, 255, 500},   {153, 219, 187, 255, 132, 0, 379},
                                   {871, 219, 187, 255, 132, 0, 379},      {3228, 7973, 187, 255, 132, 0, 379},
                                   {3944, 7973, 187, 255, 132, 0, 379}};
    check(scene.lamps().size() == std::size(traced), "nine lamps");
    for (const auto& want : traced)
        check(std::any_of(scene.lamps().begin(), scene.lamps().end(),
                          [&](const Lamp& lamp) {
                              bool same =
                                  std::abs(lamp.position.x - want[0]) < 3 && std::abs(lamp.position.y - want[1]) < 3 &&
                                  std::abs(-lamp.position.z - want[2]) < 3 && std::abs(lamp.range - want[6]) < 1;
                              for (int i = 0; i < 3; ++i)
                                  same = same && std::abs(lamp.colour[i] * 255 - want[3 + i]) < 1;
                              return same;
                          }),
              "a traced lamp is there");
    const auto picture = [&](double seconds) {
        Image out(kSceneWidth, kSceneHeight);
        draw_scene(scene.view(Camera(), seconds), out);
        return out;
    };
    struct Spot {
        const char* what;
        int x0, y0, x1, y1;
        size_t least;
    };
    constexpr Spot spots[] = {{"the ceiling window", 265, 0, 350, 14, 100},
                              {"the flag", 290, 14, 350, 160, 100},
                              {"the collector's ball and bolts", 170, 190, 345, 330, 500},
                              {"the node's ring", 460, 260, 510, 315, 80}};
    for (const double seconds : {2.0, 137.92}) {
        const Image later = picture(seconds);
        size_t changed[std::size(spots)] = {}, elsewhere = 0;
        for (int y = 0; y < later.h; ++y)
            for (int x = 0; x < later.w; ++x) {
                if (later.px[static_cast<size_t>(y) * later.w + x] == first.px[static_cast<size_t>(y) * later.w + x])
                    continue;
                const auto spot = std::find_if(std::begin(spots), std::end(spots), [&](const Spot& s) {
                    return x >= s.x0 && x < s.x1 && y >= s.y0 && y < s.y1;
                });
                ++(spot == std::end(spots) ? elsewhere : changed[spot - spots]);
            }
        // At 137.92 s the ceiling window is in the same state as at the start.
        for (size_t i = seconds == 2.0 ? 0 : 1; i < std::size(spots); ++i)
            check(changed[i] > spots[i].least, std::string(spots[i].what) + " moves");
        check(elsewhere == 0, "nothing else moves");
    }
    // Looking back in time gives the same picture again, the ring included.
    check(picture(0).px == first.px, "back to the start");
    same_on_the_card(scene.view(Camera(), 137.92), picture(137.92), "mission 1 with lightning");
    // Floor, collector pit, the far wall and both bulkheads are all there: little of the picture stays black.
    const size_t black = static_cast<size_t>(std::count(first.px.begin(), first.px.end(), 0xFF000000u));
    check(black < first.px.size() / 20, "the segment fills the picture");
    check(lit(first, 90, 400, 560, 478, 100, 100, 93), "the floor is lit like the original's");
    check(lit(first, 2, 115, 140, 300, 50, 45, 37), "the side wall is lit like the original's");
    check(lit(first, 190, 20, 290, 150, 11, 11, 12), "the end wall is lit like the original's");
    keep_shot("station", first, "write station");
}

// Printed from Random::next(mask) before it moved to core/random.h, so no game data is needed here.
RE_TEST(random_masked_draws_like_before) {
    Random wide{1};
    for (const int value : {41, 51235, 6334, 59268}) check(wide.next(0xFFFF) == value, "16 bits");
    Random narrow{1};
    for (const int value : {41, 35, 190, 132}) check(narrow.next(0xFF) == value, "8 bits");
}

// Read from the running original (memory of mission 1) with two level seeds, so no game data is needed here.
RE_TEST(station_floor_like_the_original) {
    // The start of rand() in Visual C++, as the original's generator gives it (tools/oracle/scenarios/call.txt).
    LevelRandom random{1};
    for (const int value : {41, 18467, 6334, 26500}) check(random.next() == value, "the generator");

    const auto cell = [](const std::vector<FloorCell>& floor, int x, int y) {
        return floor[static_cast<size_t>(y) * kDeckCellsAlong + x];
    };
    const std::vector<FloorCell> plain = lay_floor(kOracleLevelSeed);
    constexpr int kFirstRow[] = {6, 3, 2, 1, 4, 7, 2, 2, 1, 1, 3, 3};
    for (int i = 0; i < 12; ++i) check(cell(plain, 4 + i, 0).turn == kFirstRow[i], "turns in the first row");
    check(std::none_of(plain.begin(), plain.end(), [](const FloorCell& c) { return c.tile != 0; }),
          "no decals with the oracle's seed");

    const std::vector<FloorCell> sprinkled = lay_floor(0x1234567);
    check(cell(sprinkled, 5, 1).tile == 12 && cell(sprinkled, 5, 1).turn == 0, "deck12");
    check(cell(sprinkled, 12, 1).tile == 2 && cell(sprinkled, 12, 1).turn == 1, "deck02");
    check(cell(sprinkled, 12, 5).tile == 20 && cell(sprinkled, 12, 5).turn == 3, "deck20");
}

// The interface of the station view: what the pointer finds, its name below it after a moment, nothing over a panel.
RE_TEST_DATA(station_interface) {
    const std::string dir = game_dir + "/app";
    const MissionStart start = load_mission(dir, 1);
    const StationScene scene(dir, start);
    const auto aimed = [&](float x, float y) {
        Aim aim{x, y, true, std::nullopt};
        const std::vector<Triangle> picture = scene.view(Camera(), 0, true, {}, {}, {}, &aim);
        const size_t corners = picture.size() - scene.view(Camera()).size();
        return std::make_pair(aim.thing ? aim.thing->keys.front() : std::string(), corners);
    };
    const auto middle = aimed(320, 240), floor = aimed(320, 440), wall = aimed(100, 200);
    check(middle.first == "collector" && middle.second > 0, "the collector in the middle");
    check(floor.first.empty() && floor.second > 0, "free floor is marked, without a name");
    check(wall.first == "HullWall", "the bulkhead in the wall");

    StationPlay play(dir, 1);
    const auto layers = [&](int x, int y, double seconds) {
        play.point(x, y);
        return play.view(seconds, true).layers.size();
    };
    const size_t bare = layers(100, 200, 10);
    check(layers(100, 200, 10.4) == bare, "no name yet");
    check(layers(100, 200, 10.6) == bare + 1, "the name after half a second");
    check(layers(40, 40, 12) == bare && layers(40, 40, 13) == bare, "no name over the panel");
}

// The pictures the original takes in tools/oracle/scenarios/camera.txt, under the same names, in <shots>/camera. Keys
// are held until a limit stops the camera, so both stand at the same places; "edge" stops in between and depends on
// the clock.
RE_TEST_DATA(station_camera_points) {
    const char* folder = shots_folder();
    if (!folder) return;
    const std::string dir = game_dir + "/app", shots = std::string(folder) + "/camera";
    make_folder(shots);
    const MissionStart start = load_mission(dir, 1);
    const StationScene scene(dir, start);
    // The whole picture, as the game puts it together: the pointer rests in the middle.
    World world(dir, 1, start);
    for (int round = 0; round < World::kRoundsPerSecond; ++round) world.step();  // the energy display needs a round
    const MissionRun script(dir, 1);
    MissionPanel panel(dir, "English");
    const Image pointer = decode_tga(read_file(dir + "/data/cursors/mouse.tga"));
    Camera camera;
    Image picture(kSceneWidth, kSceneHeight);
    const auto shot = [&](const char* name, bool CameraInput::* key, int seconds) {
        CameraInput in;
        if (key) in.*key = true;
        for (int i = 0; i < seconds * Camera::kTicksPerSecond; ++i) camera.tick(in);
        for (int i = 0; i < 3 * Camera::kTicksPerSecond; ++i) camera.tick(CameraInput());
        Aim aim{320, 240, true, std::nullopt};
        Frame frame;
        frame.triangles = scene.view(camera, 0, false, {}, {}, {}, &aim);
        panel.draw(world, script, frame.layers);
        if (aim.thing) panel.draw_label(aim.thing->keys, 320, 240, frame.layers);
        frame.layers.push_back({&pointer, {320, 240, pointer.w, pointer.h}});
        compose(frame, picture);
        keep_shot("camera/" + std::string(name), picture, std::string("write ") + name);
    };
    shot("start", nullptr, 0);
    CameraInput notch;
    notch.wheel = -1;
    camera.tick(notch);
    shot("wheel", nullptr, 0);
    shot("right", &CameraInput::right, 5);
    shot("left", &CameraInput::left, 5);
    shot("highest", &CameraInput::up, 4);
    shot("far", &CameraInput::forward, 6);
    shot("near", &CameraInput::back, 7);
    shot("lowest", &CameraInput::down, 4);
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
    keep_shot("station-campos", later, "write station-campos");

    // Direct3D 9 against software, the same scene and camera.
    same_on_the_card(scene.view(camera), later, "d3d9-campos");
    same_on_the_card(scene.view(Camera()), start, "d3d9-start");
}

// The station from outside, about where the original stands after holding "back" and "up" on the bio deck.
RE_TEST_DATA(station_exterior) {
    const std::string dir = game_dir + "/app";
    const Exterior outside(dir, load_mission(dir, 1));
    Camera camera;
    camera.go_outside();
    // Space, the planet and the sun as in the original's picture (docs/engine/station.md, Exterior).
    constexpr double kAsPictured = 100.67 / kSpaceDegreesPerSecond;
    Image first(kSceneWidth, kSceneHeight), second(kSceneWidth, kSceneHeight), turned(kSceneWidth, kSceneHeight);
    draw_scene(outside.view(camera, kAsPictured), first);
    draw_scene(Exterior(dir, load_mission(dir, 1)).view(camera, kAsPictured), second);
    check(first.px == second.px, "two runs draw the same picture");
    draw_scene(outside.view(camera, kAsPictured + 20), turned);
    check(first.px != turned.px, "space and sun turn");
    // The window lights below the player's segment blink: "*50/100+0" goes out between the clock's 50 and 51. Space
    // and sun hardly move in the 1/24 s between them.
    Image on(kSceneWidth, kSceneHeight), off(kSceneWidth, kSceneHeight), on_again(kSceneWidth, kSceneHeight);
    draw_scene(outside.view(camera, 1049 / 24.0), on_again);
    draw_scene(outside.view(camera, 1050 / 24.0), on);
    draw_scene(outside.view(camera, 1051 / 24.0), off);
    const auto changed = [](const Image& a, const Image& b) {
        int count = 0;
        for (int y = 150; y < 250; ++y)
            for (int x = 230; x < 410; ++x) {
                const uint32_t p = a.at(x, y), q = b.at(x, y);
                for (int shift = 0; shift < 24; shift += 8)
                    if (std::abs(static_cast<int>(p >> shift & 255) - static_cast<int>(q >> shift & 255)) > 24) {
                        ++count;
                        break;
                    }
            }
        return count;
    };
    check(changed(on_again, on) == 0, "the lights stand while their clock says so");
    check(changed(on, off) > 10, "the window lights blink");
    check(lit(first, 280, 195, 370, 245, 31, 12, 18), "the hull is lit like the original's");
    check(lit(first, 560, 60, 620, 140, 26, 11, 16), "the other segments are derelict like the original's");
    check(lit(first, 265, 168, 378, 195, 35, 18, 21), "the window lights of the player's segment");
    check(lit(first, 420, 25, 480, 100, 32, 30, 35), "the window glass lets through like the original's");
    check(lit(first, 560, 190, 635, 245, 15, 2, 4), "the planet stands where the original's does");
    same_on_the_card(outside.view(camera, kAsPictured), first, "d3d9-exterior");
    // The far end of the way back (docs/camera.md): the whole station small at the top, in the original's colours.
    camera.position.y = camera.max_y;
    Image far_end(kSceneWidth, kSceneHeight);
    draw_scene(outside.view(camera, 149.75 / kSpaceDegreesPerSecond), far_end);
    check(lit(far_end, 290, 68, 350, 92, 27, 10, 15), "the ring from the far end");
    check(lit(far_end, 310, 0, 334, 22, 21, 13, 16), "the hub from the far end");
    keep_shot("exterior", first, "write exterior");
    keep_shot("exterior-on", on, "write exterior");
    keep_shot("exterior-off", off, "write exterior");
    keep_shot("exterior-far", far_end, "write exterior");
}

// Along the ring from the first segment into the second: the bulkhead shut, half open and open.
RE_TEST_DATA(station_both_segments) {
    const std::string dir = game_dir + "/app";
    const MissionStart start = load_mission(dir, 1);
    StationScene scene(dir, start);
    std::vector<RoomPlacement> rooms = start.rooms;
    rooms.push_back({"recycler", 21, 12, Deck::kSub, 1});
    Camera camera;
    camera.position = {2500, 4096, -1500};
    camera.yaw = 1536, camera.pitch = 120;
    const auto view = [&](int segments, int bulkhead) {
        scene.place(rooms, {}, {}, Span{0, segments, segments - 1, bulkhead});
        return scene.view(camera);
    };
    const auto draw = [](const std::vector<Triangle>& triangles) {
        Image out(kSceneWidth, kSceneHeight);
        draw_scene(triangles, out);
        return out;
    };
    const Image shut = draw(view(1, kBulkheadOpen)), closed = draw(view(2, 0)), ajar = draw(view(2, 900));
    const std::vector<Triangle> both = view(2, kBulkheadOpen);
    const Image open = draw(both);
    if (shots_folder())
        for (const auto& [name, image] : {std::pair<const char*, const Image*>{"shut", &shut},
                                          {"closed", &closed},
                                          {"ajar", &ajar},
                                          {"open", &open}})
            keep_shot(std::string("both_segments_") + name, *image, name);

    // Values of these pictures, seen to be right; the original has not been compared from here.
    for (const Image* image : {&shut, &closed})
        check(lit(*image, 180, 270, 460, 430, 51, 52, 47), "the leaves stand together");
    check(lit(open, 100, 300, 540, 400, 102, 103, 89), "the floor behind the bulkhead");
    check(lit(open, 150, 90, 400, 230, 34, 28, 17), "the recycler behind it");
    // Ajar, the leaves stand at both edges of the picture and nothing is in the way between them.
    size_t left = 0, middle = 0, right = 0;
    for (int y = 0; y < open.h; ++y)
        for (int x = 0; x < open.w; ++x) {
            const size_t i = static_cast<size_t>(y) * open.w + x;
            if (ajar.px[i] != open.px[i]) ++(x < 80 ? left : x < 560 ? middle : right);
        }
    check(middle == 0 && left > 5000 && right > 5000, "a leaf on each side");
    scene.place(rooms, {}, {}, Span{0, 2, 1, 0});
    scene.slide(900);
    check(draw(scene.view(camera)).px == ajar.px, "sliding is as good as placing");
    same_on_the_card(both, open, "both segments");
}

// The recycler's arm at rest, turned to the collector with the flame at its muzzle, and the shot on its way.
RE_TEST_DATA(station_the_recyclers_arm) {
    const std::string dir = game_dir + "/app";
    MissionStart start = load_mission(dir, 1);
    start.portables.clear();
    start.rooms = {{"collector", 2, 13, Deck::kSub, 1}, {"recycler", 6, 2, Deck::kSub, 0}};
    StationScene scene(dir, start);
    World world(dir, 1, start);
    Camera camera;
    camera.position = {3800, 4300, -1700};
    camera.yaw = 200, camera.pitch = 170;
    int number = 0;
    const auto look = [&](std::vector<RecyclerPose> poses, const char* name) {
        scene.work(std::move(poses));
        Image out(kSceneWidth, kSceneHeight);
        const std::vector<Triangle> view = scene.view(camera, 100);
        draw_scene(view, out);
        keep_shot("recycler_" + std::to_string(number++) + "_" + name, out, name);
        if (std::string(name) == "aimed") same_on_the_card(view, out, "the recycler's arm");
        return out;
    };
    const auto green = [](const Image& image) {
        int n = 0;
        for (const uint32_t p : image.px) {
            const int r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255;
            n += g > 90 && g > 2 * b && g > r + 40;
        }
        return n;
    };
    const auto differ = [](const Image& a, const Image& b) {
        int n = 0;
        for (size_t i = 0; i < a.px.size(); ++i) n += a.px[i] != b.px[i];
        return n;
    };
    RecyclerPose pose = recyclers(world, 0).at(0);
    check(pose.x == 6 && pose.y == 2 && pose.units == 0 && pose.glow == 0, "at rest");
    const Image rest = look({pose}, "rest"), unnamed = look({}, "unnamed");
    check(rest.px == unnamed.px, "without news it rests");
    const std::array<int, 3> aim = arm_aim(world.rooms()[1], world.rooms()[0]);
    for (size_t i = 0; i < aim.size(); ++i) pose.angles[i] = pose.aimed[i] = static_cast<float>(aim[i]) / 256;
    const Image turned = look({pose}, "turned");
    pose.glow = 0.9f;
    const Image aimed = look({pose}, "aimed");
    check(differ(rest, turned) > 1000, "the arm has turned: " + std::to_string(differ(rest, turned)));
    check(green(aimed) > green(turned) + 300, "the flame: " + std::to_string(green(aimed) - green(turned)));
    pose.collector = room_position(start.rooms[0]);
    pose.since = 5;
    const Image shot = look({pose}, "shot");
    check(green(shot) > green(aimed) + 100, "the shot: " + std::to_string(green(shot) - green(aimed)));
    pose.since = 22, pose.glow = 0;
    check(look({pose}, "over").px == turned.px, "gone again");
    pose.units = 340, pose.doors = {63, 30, 0, 0};
    // A name of its own: as a temporary inside check(), MSVC 19.44 (x86 with AddressSanitizer) hands differ() the
    // message string instead of `turned`, and the case dies on a null pointer.
    const Image full = look({pose}, "full");
    check(differ(full, turned) > 5000, "the pile and the doors");
}

// The droid of the health charts at a treatment: it flies to the doctor and to the patient, throws blue light on it and
// then goes over it with a red one.
RE_TEST_DATA(station_the_medidroid_treats) {
    const std::string dir = game_dir + "/app";
    MissionStart start = load_mission(dir, 1);
    start.portables.clear();
    World world(dir, 1, start);
    const RoomPlacement bay{"sick_bay", 4, 3, Deck::kSub, 0, 5, 5, {{"door", 6, 7, 2}, {"health_charts", 6, 4, 0}}};
    world.add_room(bay, room_footprint(bay));
    world.add_peep({"grey", true, {3, 0, 0}});
    Guest guest{"zedem_monk", false};
    guest.needs[kBody] = 6000, guest.disease = 3;
    world.add_peep(guest);
    StationScene scene(dir, start);
    std::vector<RoomPlacement> rooms;
    for (const Room& room : world.rooms()) rooms.push_back(room.at);
    scene.place(rooms, {}, {});
    Camera camera;
    camera.position = {6.5f * kCellSize, 10.5f * kCellSize, -1000};
    camera.pitch = 230;
    const auto look = [&](std::vector<MedidroidPose> poses, const char* name) {
        scene.treat(std::move(poses));
        const std::vector<Triangle> view = scene.view(camera, 100, false, {}, figures(world, 0));
        Image out(kSceneWidth, kSceneHeight);
        draw_scene(view, out);
        keep_shot(std::string("medidroid_") + name, out, name);
        if (std::string(name) == "3_blue") same_on_the_card(view, out, "the droid's light");
        return out;
    };
    const auto differ = [](const Image& a, const Image& b, int shift) {
        int n = 0;
        for (size_t i = 0; i < a.px.size(); ++i)
            n += static_cast<int>(a.px[i] >> shift & 255) > static_cast<int>(b.px[i] >> shift & 255) + 40;
        return n;
    };
    const auto until = [&](Medidroid::State state, int count) {
        for (int round = 0; round < 3000; ++round) {
            world.step();
            const Medidroid& m = world.rooms().back().medidroids.at(1);
            if (m.state == state && m.count >= count) return medidroids(world, 0);
        }
        check(false, "never got there");
        return medidroids(world, 0);
    };
    using State = Medidroid::State;
    until(State::kHome, 1);
    check(look(medidroids(world, 0), "0_home").px == look({}, "0_unnamed").px, "without news it is at home");
    const std::vector<MedidroidPose> beside = until(State::kDiagnosis, 1);
    check(beside.at(0).at.z > -200 && beside[0].left <= 0, "down beside the doctor");
    look(beside, "1_beside");
    // The same moment without the light.
    const auto dark = [](std::vector<MedidroidPose> poses) {
        for (MedidroidPose& p : poses) p.left = 0;
        return poses;
    };
    look(until(State::kTreats, 4), "2_flies");
    const std::vector<MedidroidPose> first = until(State::kTreats, 13), second = until(State::kTreats, 32);
    check(first[0].left > 100 && second[0].left < 100 && second[0].left > 0, "two halves");
    const Image scan = look(second, "4_red"), unlit = look(dark(second), "4_dark");
    const Image shine = look(first, "3_blue"), off = look(dark(first), "3_dark");
    check(differ(shine, off, 0) > 500 && differ(shine, off, 16) == 0, "blue: " + std::to_string(differ(shine, off, 0)));
    check(differ(scan, unlit, 16) > 200 && differ(scan, unlit, 8) == 0,
          "red: " + std::to_string(differ(scan, unlit, 16)));
}

// Crates in the picture of what they hold, rubbish between them, the light of the beam and the prices over a place.
RE_TEST_DATA(station_crates_look_like_what_they_hold) {
    const std::string dir = game_dir + "/app";
    MissionStart start = load_mission(dir, 1);
    start.portables.clear();
    StationScene scene(dir, start);
    Camera camera;
    camera.position = {8 * kCellSize, 13 * kCellSize, -900};
    camera.pitch = 250;
    const auto look = [&](const std::vector<PortablePlacement>& crates, double seconds = 100,
                          const std::vector<PriceTag>& prices = {}) {
        scene.place(start.rooms, crates, {{1, Deck::kSub, 11, 9}, {2, Deck::kSub, 11, 10}});
        Image out(kSceneWidth, kSceneHeight);
        draw_scene(scene.view(camera, seconds, true, {}, {}, prices), out);
        return out;
    };
    const auto differ = [](const Image& a, const Image& b) {
        int n = 0;
        for (size_t i = 0; i < a.px.size(); ++i) n += a.px[i] != b.px[i];
        return n;
    };
    const Image plan = look({{"hard_plan_crate", "port", 8, 10}}), droid = look({{"scutter_crate", "1", 8, 10}}),
                unknown = look({{"bomb_crate", "", 8, 10}}), junk = look({{"junk", "", 8, 10}});
    check(differ(plan, droid) > 1000 && differ(plan, unknown) > 1000, "each kind has its picture");
    check(differ(plan, junk) > 1000, "junk is no crate");
    std::vector<PortablePlacement> all;
    int x = 3;
    for (const char* type : {"hard_plan_crate", "scutter_crate", "technology_crate", "junk", "furniture_crate",
                             "medical_supply_crate", "black_market_goods_crate", "damaged_goods_crate", "junk"})
        all.push_back({type, "", ++x, 10});
    look(all);

    // Beamed down in round 60: the light is there from second 10 on, for 40 rounds.
    const std::vector<PortablePlacement> landed{{"scutter_crate", "1", 8, 10, Deck::kSub, 0, 60}};
    check(differ(look(landed, 9.9), droid) < 200, "not before");
    const Image lit = look(landed, 10.5), prices = look(landed, 20, {{-500, 6.5f, 8.5f, 114}, {500, 9.5f, 8.5f, 114}});
    check(differ(lit, droid) > 5000, "the light under it");
    check(differ(look(landed, 16), droid) > 1000, "still glowing");
    check(differ(look(landed, 16.8), droid) < 200, "gone again");
    int red = 0, yellow = 0;
    for (const uint32_t p : prices.px) {
        const int r = p >> 16 & 255, g = p >> 8 & 255;
        red += r > 200 && g < 120, yellow += r > 200 && g > 200;
    }
    check(red > 100 && yellow > 100, "paid in red, earned in yellow");
    if (shots_folder()) {
        keep_shot("crate_landing", lit, "write");
        for (const int tenths : {15, 30, 45, 60})
            keep_shot("crate_landing_" + std::to_string(tenths), look(landed, 10 + tenths / 10.0), "write");
        keep_shot("crate_prices", prices, "write");
        keep_shot("crates", look(all), "write");
    }
}

// A crate beamed down fades in as a cyan ghost; a room's plans open under their tumbling sheet, close again, or fold up
// once the room stands.
RE_TEST_DATA(station_crate_is_beamed_in_and_opens) {
    const std::string dir = game_dir + "/app";
    MissionStart start = load_mission(dir, 1);
    start.portables.clear();
    World world(dir, 1, start);
    StationScene scene(dir, start);
    Camera camera;
    camera.position = {8 * kCellSize, 13 * kCellSize, -900};
    camera.pitch = 250;
    world.add_portable({"hard_plan_crate", "port", 8, 10, Deck::kSub, 0});
    const auto look = [&](double seconds, const char* name = nullptr) {
        scene.place(start.rooms, world.portables, {});
        const double into = seconds * World::kRoundsPerSecond - world.round();
        scene.unpack(crate_poses(world, static_cast<float>(std::max(0.0, into))));
        Image out(kSceneWidth, kSceneHeight);
        draw_scene(scene.view(camera, seconds, true), out);
        if (name) keep_shot(name, out, std::string("write ") + name);
        return out;
    };
    const auto cyan = [](const Image& picture) {
        int n = 0;
        for (const uint32_t p : picture.px) n += static_cast<int>(p & 255) - static_cast<int>(p >> 16 & 255) > 90;
        return n;
    };

    const int ghost = cyan(look(0.9, "crate_ghost"));
    look(0.3, "crate_ghost_early"), look(1.6, "crate_ghost_late");
    const Image landed = look(2.5, "crate_solid");
    const int solid = cyan(landed);
    check(ghost > solid + 150, "cyan while it is beamed: " + std::to_string(ghost) + " and " + std::to_string(solid));

    const auto white = [](const Image& picture) {
        return static_cast<int>(std::count_if(picture.px.begin(), picture.px.end(),
                                              [](uint32_t p) { return (p >> 8 & 255) > 240 && (p & 255) > 200; }));
    };
    world.hold_open(&world.portables[0]);
    check(white(look(2.5)) > white(landed) / 2 && white(landed) > 500, "open, the light under it stays");
    world.hold_open(nullptr);

    while (world.round() < 60) world.step();
    const Image closed = look(10, "crate_closed");
    world.hold_open(&world.portables[0]);
    check(world.crate_shows().size() == 1, "it opens");
    check(cyan(look(10.1, "crate_opening_1")) < cyan(look(10.35, "crate_opening_2")) + 1, "the sheet grows");
    while (world.round() < 66) world.step();
    world.hold_open(&world.portables[0]);
    check(world.crate_shows().size() == 1, "once is enough");
    const int open = cyan(look(11, "crate_open"));
    check(open > cyan(closed) + 300, "the sheet over it: " + std::to_string(open));
    look(11.7, "crate_open_turned");
    world.hold_open(nullptr);
    look(11.2, "crate_closing");
    for (int i = 0; i < kCrateClosing; ++i) world.step();
    check(world.crate_shows().empty() && world.portables.size() == 1, "closed, it stands as before");

    world.hold_open(&world.portables[0]);
    while (world.round() < 80) world.step();
    bool built = false;
    for (int x = 0; x < kSegmentCellsAlong && !built; ++x)
        for (int y = 0; y < kSegmentCellsAcross && !built; ++y) built = world.unpack_standing(0, x, y, Deck::kSub, 0);
    check(built, "the room");
    check(world.portables.empty() && world.crate_shows().size() == 1 && world.crate_shows()[0].used, "it folds up");
    world.hold_open(nullptr);
    check(world.crate_shows().size() == 1, "letting go does not stop that");
    look(13.4, "crate_folding_1"), look(13.7, "crate_folding_2"), look(14.0, "crate_folding_3");
    look(14.25, "crate_folding_4");
    for (int i = 0; i < kCrateFolding; ++i) world.step();
    check(world.crate_shows().empty(), "gone");

    // A scuzzer's crate opens and folds up by itself.
    world.add_portable({"scutter_crate", "1", 10, 10, Deck::kSub, 0});
    check(world.unpack_standing(0, 0, 0, Deck::kSub, 0) && world.crate_shows().size() == 1, "a scuzzer out of it");
    for (int i = 0; i < kScutterUnpack + kCrateFolding; ++i) world.step();
    check(world.crate_shows().empty(), "and the crate is gone");
}

// The right button on a crate opens its window, on the icon in it the crate is unpacked; a second right click closes
// it.
RE_TEST_DATA(station_crate_window) {
    const std::string dir = game_dir + "/app";
    MissionStart start = load_mission(dir, 1);
    start.portables = {{"hard_plan_crate", "port", 7, 10}, {"scutter_crate", "1", 9, 10}};
    World world(dir, 1, start);
    Hand hand(dir);
    Camera camera;
    camera.position = {8 * kCellSize, 13 * kCellSize, -900};
    camera.pitch = 250;
    const auto point_at = [&](int x, int y) {
        for (int py = 0; py < kSceneHeight; py += 4)
            for (int px = 0; px < kSceneWidth; px += 4) {
                const std::optional<Vec3> at = pick(camera, px, py, 58);
                if (!at || static_cast<int>(at->x / kCellSize) != x || static_cast<int>(at->y / kCellSize) != y)
                    continue;
                hand.point(px + 8, py + 8);
                return;
            }
    };
    const auto click_icon = [&] {
        const Rect icon = *hand.crate_icon(world);
        hand.point(icon.x + icon.w / 2, icon.y + icon.h / 2);
        return hand.press(camera, world);
    };
    point_at(7, 10);
    hand.menu_press(camera, world);
    check(hand.crate_window(world).has_value(), "a window over the crate");
    std::vector<Layer> layers;
    hand.draw(world, layers);
    check(!layers.empty(), "it is drawn");
    hand.menu_press(camera, world);
    check(!hand.crate_window(world), "the second right click closes it");
    hand.menu_press(camera, world);
    click_icon();
    check(hand.unpacking() && world.buffer.empty() && world.portables.size() == 2, "the plan's blueprint is out");
    check(!hand.crate_window(world), "the window is gone");
    hand.cancel(world);
    check(!hand.unpacking() && world.portables.size() == 2, "taken back, the crate stands there still");

    // With a full pattern buffer too, and the crate only goes once the room stands.
    world.buffer.assign(kBufferSlots, {"food_crate", "", 0, 0});
    point_at(7, 10);
    hand.menu_press(camera, world);
    click_icon();
    const size_t rooms = world.rooms().size();
    for (int y = 0; y < kSceneHeight && !hand.accept_button(world); y += 20)
        for (int x = 0; x < kSceneWidth && !hand.accept_button(world); x += 20)
            hand.point(x, y), hand.press(camera, world);
    check(hand.accept_button(world).has_value() && world.portables.size() == 2, "laid, the crate waits");
    const Rect accept = *hand.accept_button(world);
    hand.point(accept.x + accept.w / 2, accept.y + accept.h / 2);
    check(hand.press(camera, world) && world.rooms().size() == rooms + 1 && world.portables.size() == 1 &&
              static_cast<int>(world.buffer.size()) == kBufferSlots,
          "the room is laid out, the crate gone, the buffer as it was");
    const size_t droids = world.scuzzers().size();
    point_at(9, 10);
    hand.menu_press(camera, world);
    check(hand.crate_window(world).has_value(), "over the droid's too");
    click_icon();
    check(world.scuzzers().size() == droids + 1 && world.portables.empty(), "the droid steps out where the crate was");

    check(!world.can_furnish("dispenser"), "a dispenser is not known yet");
    world.portables.push_back({"furniture_plan_crate", "dispenser", 9, 10, Deck::kSub, 0, 0});
    point_at(9, 10);
    hand.menu_press(camera, world);
    click_icon();
    check(world.can_furnish("dispenser") && world.portables.empty(), "its plan does that, and the crate is gone");
}

// The blueprint of a room: the see-through model with its outline, the rim around it and the sheet under it, whose
// cells in the way differ from the others.
RE_TEST_DATA(station_blueprint_shows_the_room) {
    const std::string dir = game_dir + "/app";
    const MissionStart start = load_mission(dir, 1);
    const World world(dir, 1, start);
    const StationScene scene(dir, start);
    const Camera camera;
    const std::vector<Triangle> empty = scene.view(camera, 0, false);
    const auto near_picture = [&](const Ghost& ghost, const char* name) {
        if (!shots_folder()) return;
        Camera close;
        close.position = {(ghost.x + ghost.along / 2.0f) * kCellSize, (ghost.y + ghost.across) * kCellSize + 1100,
                          -1300};
        close.pitch = 230;
        Frame frame;
        frame.triangles = scene.view(close, 0, false, {ghost});
        Image out(kSceneWidth, kSceneHeight);
        compose(frame, out);
        keep_shot(name, out);
    };
    const auto drawn = [&](const Ghost& ghost, double seconds = 0) {
        Frame frame;
        frame.triangles = scene.view(camera, seconds, false, {ghost});
        return frame;
    };
    const auto picture = [&](const Frame& frame, const char* name) {
        Image out(kSceneWidth, kSceneHeight);
        compose(frame, out);
        if (name) keep_shot(name, out);
        return out;
    };
    // What the pixel over a point of the floor has of red and blue.
    const auto colour = [&](const Image& image, float x, float y) {
        const std::optional<std::array<int, 2>> at = screen_of(camera, {x * kCellSize, y * kCellSize, 0});
        check(at && (*at)[0] >= 0 && (*at)[0] < kSceneWidth && (*at)[1] >= 0 && (*at)[1] < kSceneHeight, "in sight");
        const uint32_t p = image.at((*at)[0], (*at)[1]);
        return std::array<int, 2>{static_cast<int>(p >> 16 & 255), static_cast<int>(p & 255)};
    };
    const auto count = [](const Frame& frame, bool deep) {
        return std::count_if(frame.triangles.begin(), frame.triangles.end(),
                             [&](const Triangle& t) { return t.blend && t.deep == deep; });
    };

    // A port beside the collector fits: model and outline are the same triangles, one of them hides what is behind.
    const RoomPlacement port{"port", 8, 7, Deck::kSub, 0};
    check(world.can_place(port) && world.blocked_cells(port).empty(), "a free place");
    const Ghost good{8, 7, 4, 4, true, Ghost::kPlan, port, {}};
    const Frame blue = drawn(good);
    check(count(blue, true) > 50 && blue.triangles.size() > empty.size() + 100, "the model of the port");
    Frame nothing;
    nothing.triangles = empty;
    const Image before = picture(nothing, nullptr), blue_picture = picture(blue, "plan_port_blue");
    for (const auto& [x, y] : {std::array<float, 2>{7.5f, 9}, {12.5f, 9}, {10, 11.5f}}) {
        const std::array<int, 2> was = colour(before, x, y), is = colour(blue_picture, x, y);
        check(is[1] > was[1] + 20 && is[1] > is[0] + 20, "a blue rim one cell wide");
        check(colour(blue_picture, x, 13.2f) == colour(before, x, 13.2f), "and no wider");
    }

    // Over the collector, partly: those cells swell, the others stay.
    const RoomPlacement across{"port", 8, 11, Deck::kSub, 0};
    const std::vector<std::array<int, 2>> blocked = world.blocked_cells(across);
    check(!world.can_place(across) && !blocked.empty() && blocked.size() < 16, "some cells are in the way");
    Ghost bad = good;
    bad.fits = false;
    bad.blocked = {{8, 10}, {9, 10}};
    const Image red = picture(drawn(bad), "plan_port_red");
    check(colour(red, 7.5f, 9)[0] > colour(red, 7.5f, 9)[1] + 40, "a red rim");
    near_picture(good, "plan_port_near");
    near_picture(bad, "plan_port_near_red");
    // The sheet alone, at the height of the swell and at its lowest.
    const auto sheet_light = [&](double rounds, bool in_the_way) {
        Ghost one{8, 7, 1, 1, false, Ghost::kPlan, port, {}};
        if (in_the_way) one.blocked = {{8, 7}};
        // The only picture whose every corner is lit in the same pure red.
        float light = 0;
        for (const Triangle& t : drawn(one, rounds / World::kRoundsPerSecond).triangles) {
            const bool red = std::all_of(std::begin(t.v), std::end(t.v), [&](const RasterVertex& v) {
                return v.light[0] > 0 && v.light[0] == t.v[0].light[0] && v.light[1] == 0 && v.light[2] == 0;
            });
            if (!t.blend && red) light = t.v[0].light[0];
        }
        return light;
    };
    check(sheet_light(8, true) > sheet_light(8, false) + 0.3f, "a cell in the way is brighter");
    check(sheet_light(24, true) == sheet_light(24, false), "and swells");

    // Where a room fits no cell is in the way, also at a wall and in the segments before the first.
    int fitting = 0;
    World longer(dir, 1, start);
    longer.energy.stored = 100000;
    longer.offer_segment(-1);
    longer.open_segment(Deck::kSub, -1);
    check(longer.span(Deck::kSub).first == -1, "a segment before the first");
    for (const char* type : {"port", "cargo_bay"})
        for (int x = longer.span(Deck::kSub).first_cell(); x < longer.span(Deck::kSub).end_cell(); ++x)
            for (int y = 0; y < kSegmentCellsAcross; ++y) {
                const RoomPlacement at{type, x, y, Deck::kSub, y && room_at_wall(type) ? 2 : 0};
                if (!longer.can_place(at)) continue;
                ++fitting;
                check(longer.blocked_cells(at).empty(), "no cell in the way of a room that fits");
            }
    check(fitting > 100, "places to try");

    // A berth shows its walls, and once confirmed no rim; its chosen piece comes in blue or red.
    RoomPlacement berth{"berth", 8, 5, Deck::kSub, 0};
    berth.along = 5, berth.across = 5;
    const Frame plan = drawn({8, 5, 5, 5, true, Ghost::kPlan, berth, {}});
    const Frame confirmed = drawn({8, 5, 5, 5, true, Ghost::kConfirmed, berth, {}});
    check(count(plan, true) > 40, "see-through walls");
    const Image plan_picture = picture(plan, "plan_berth"),
                confirmed_picture = picture(confirmed, "plan_berth_confirmed");
    check(colour(plan_picture, 7.5f, 8) != colour(before, 7.5f, 8), "a rim while it is planned");
    check(colour(confirmed_picture, 7.5f, 8) == colour(before, 7.5f, 8), "none once it is confirmed");
    near_picture({8, 5, 5, 5, true, Ghost::kPlan, berth, {}}, "plan_berth_near");
    near_picture({8, 5, 5, 5, true, Ghost::kConfirmed, berth, {}}, "plan_berth_near_confirmed");
    berth.fittings = {{"bunk", 10, 5, 0}};
    near_picture({10, 5, 1, 2, true, Ghost::kPiece, berth, {}}, "plan_bunk_near");
    near_picture({10, 5, 1, 2, false, Ghost::kPiece, berth, {}}, "plan_bunk_near_red");
    const Frame fits = drawn({10, 5, 1, 2, true, Ghost::kPiece, berth, {}});
    const Frame not_there = drawn({10, 5, 1, 2, false, Ghost::kPiece, berth, {}});
    check(count(fits, true) > 20 && count(fits, true) == count(not_there, true), "the model of the bunk");
    check(colour(picture(fits, nullptr), 10.5f, 5.5f)[1] > colour(picture(not_there, nullptr), 10.5f, 5.5f)[1],
          "in blue, not in red");

    // The same for the brig, also with a cell at the pointer that reaches out of it.
    RoomPlacement brig{"brig", 8, 5, Deck::kSub, 0};
    brig.along = 6, brig.across = 6;
    check(count(drawn({8, 5, 6, 6, true, Ghost::kPlan, brig, {}}), true) > 40, "a see-through fence");
    near_picture({8, 5, 6, 6, true, Ghost::kPlan, brig, {}}, "plan_brig_near");
    brig.fittings = {{"cell", 13, 10, 0}};
    check(count(drawn({13, 10, 2, 3, false, Ghost::kPiece, brig, {}}), true) > 20, "the model of the cell");
}

// A room that is being built: its blueprint model gives way to what has been built, from the bottom up.
RE_TEST_DATA(station_built_part_grows_with_the_work) {
    const std::string dir = game_dir + "/app";
    const MissionStart start = load_mission(dir, 1);
    const World world(dir, 1, start);
    StationScene scene(dir, start);
    const Camera camera;
    std::vector<RoomPlacement> rooms;
    for (const Room& room : world.rooms()) rooms.push_back(room.at);
    const auto picture = [&](float progress) {
        scene.raise({{8, 7, progress}});
        Frame frame;
        frame.triangles = scene.view(camera, 0, false);
        Image out(kSceneWidth, kSceneHeight);
        compose(frame, out);
        return std::pair{frame.triangles, out};
    };
    const auto differing = [](const Image& a, const Image& b) {
        size_t n = 0;
        for (size_t i = 0; i < a.px.size(); ++i) n += a.px[i] != b.px[i];
        return n;
    };
    // How much of the picture the see-through model takes: what has not been built.
    const auto blueprint = [](const std::vector<Triangle>& triangles) {
        float sum = 0;
        for (const Triangle& t : triangles) {
            if (!t.blend || !t.deep) continue;
            const RasterVertex* v = t.v;
            sum += std::abs((v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[2].x - v[0].x) * (v[1].y - v[0].y));
        }
        return sum;
    };
    rooms.push_back({"port", 8, 7, Deck::kSub, 0});
    rooms.back().stage = 0;
    scene.place(rooms, {}, {});
    const float all = blueprint(picture(0).first), half = blueprint(picture(0.16f).first),
                little = blueprint(picture(0.3f).first);
    check(all > half && half > little && little > 0, "the blueprint gives way to the scaffold");
    check(blueprint(picture(0.34f).first) == 0, "and is gone after the first third");
    const Image scaffold = picture(0.34f).second;
    check(differing(picture(0.45f).second, scaffold) < differing(picture(0.65f).second, scaffold),
          "the machinery grows in the second");
    const Image early = picture(0.7f).second, late = picture(0.85f).second, done = picture(0.999f).second;
    rooms.back().stage = kStageBuilt;
    scene.place(rooms, {}, {});
    const Image built = picture(1).second;
    check(differing(early, built) > differing(late, built) && differing(late, built) > differing(done, built),
          "the finished model grows in the last");
}

// The arrows of the plan: at the sides that move with the pointer, and where the piece at the pointer is used from,
// over a glow. Both turn: with the side, and with the piece.
RE_TEST_DATA(station_blueprint_arrows) {
    const auto one = [](const char* type, int turns) {
        const std::vector<UseSpot> uses = fitting_uses({type, 10, 5, turns});
        check(uses.size() == 1, "one spot");
        return uses.front();
    };
    check(one("bunk", 0).y == 1 && one("bunk", 0).x == 0 && one("bunk", 0).quarter_turns == 0, "south of the bunk");
    check(one("bunk", 1).x == -1 && one("bunk", 1).y == 0 && one("bunk", 1).quarter_turns == 1, "turned: west of it");
    check(fitting_uses({"x_ray_machine", 0, 0, 0}).size() == 2, "the x-ray has two");
    check(fitting_uses({"clock", 0, 0, 0}).empty(), "nobody uses a clock");

    const std::string dir = game_dir + "/app";
    const MissionStart start = load_mission(dir, 1);
    const StationScene scene(dir, start);
    const Camera camera;
    // The middle of the arrows (one white pixel) or of the glow under them (all in the same half blue), on the screen.
    struct Spot {
        int count = 0;
        float x = 0, y = 0;
    };
    const auto find = [&](const Ghost& ghost, bool cone, const char* name) {
        Frame frame;
        frame.triangles = scene.view(camera, 0, false, {ghost});
        if (shots_folder() && name) {
            Image out(kSceneWidth, kSceneHeight);
            compose(frame, out);
            keep_shot(name, out);
        }
        Spot spot;
        for (const Triangle& t : frame.triangles) {
            const bool blue = std::all_of(std::begin(t.v), std::end(t.v), [](const RasterVertex& v) {
                return v.light[0] == 0 && v.light[1] == 0 && v.light[2] == 0.5f;
            });
            if (cone ? !blue : t.texture->px != std::vector<uint32_t>{0xFFFFFFFF}) continue;
            ++spot.count;
            for (const RasterVertex& v : t.v) spot.x += v.x / 3, spot.y += v.y / 3;
        }
        if (spot.count) spot.x /= static_cast<float>(spot.count), spot.y /= static_cast<float>(spot.count);
        return spot;
    };

    RoomPlacement berth{"berth", 8, 5, Deck::kSub, 0};
    berth.along = 5, berth.across = 5;
    Ghost plan{8, 5, 5, 5, true, Ghost::kPlan, berth, {}};
    check(find(plan, false, nullptr).count == 0, "no arrow while the plan lies");
    plan.arrows = 2;
    const Spot east = find(plan, false, "arrows_plan_east");
    plan.arrows = 8;
    const Spot west = find(plan, false, nullptr);
    plan.arrows = 15;
    const Spot all = find(plan, false, "arrows_plan");
    check(east.count > 0 && west.count > 0 && all.count > 3 * east.count, "an arrow for each side");
    check(east.x > west.x + 100, "east of the plan and west of it");

    berth.fittings = {{"bunk", 10, 7, 0}};
    const auto bunk = [&](int turns) {
        berth.fittings.front().quarter_turns = turns;
        return Ghost{10, 7, 1, 2, true, Ghost::kPiece, berth, {}};
    };
    const Spot south = find(bunk(0), false, "arrows_bunk"), south_glow = find(bunk(0), true, nullptr);
    const Spot north = find(bunk(2), false, "arrows_bunk_turned"), north_glow = find(bunk(2), true, nullptr);
    check(south.count > 0 && south_glow.count > 0 && north.count > 0 && north_glow.count > 0, "arrow and glow");
    check(south.y > north.y + 10 && south_glow.y > north_glow.y + 10, "both turn with the piece");  // two cells apart
    berth.fittings.front().type = "clock";
    check(find(Ghost{10, 7, 1, 1, true, Ghost::kPiece, berth, {}}, false, nullptr).count == 0, "none for a clock");
}

// The player's first actions in mission 1, clicked through the station camera: beam a crate into the pattern buffer,
// unpack it, place the room, and so on to the charger.
RE_TEST_DATA(station_mission_1_crates_become_rooms) {
    const std::string dir = game_dir + "/app";
    const MissionStart start = load_mission(dir, 1);
    World world(dir, 1, start);
    StationScene scene(dir, start);
    Hand hand(dir);
    const Camera camera;

    // The pixel a point of the grid is drawn at.
    const auto point_at = [&](float x, float y, float height) {
        const Vec3 b = bend({x * kCellSize, y * kCellSize, -height}, camera.position.x);
        const Vec3 d{b.x, b.y - camera.position.y, b.z - camera.position.z};
        const int sx = static_cast<int>(
            std::lround(kSceneWidth / 2.0f + Camera::kFocal * dot(d, camera.right()) / dot(d, camera.forward())));
        const int sy = static_cast<int>(
            std::lround(kSceneHeight / 2.0f + Camera::kFocal * dot(d, camera.down()) / dot(d, camera.forward())));
        check(sx >= 0 && sx < kSceneWidth && sy >= 0 && sy < Hand::button(Hand::kCancel).y,
              "in the picture: " + std::to_string(sx) + "," + std::to_string(sy));
        hand.point(sx, sy);
    };
    const auto click = [&](const Rect& r) {
        hand.point(r.x + r.w / 2, r.y + r.h / 2);
        return hand.press(camera, world);
    };
    const auto redraw = [&] { scene.place(hand.rooms(world), world.portables, world.litter()); };
    const auto shot = [&](const char* name) {
        Frame frame;
        frame.triangles = scene.view(camera, 0, true, hand.ghosts(camera, world), figures(world, 0));
        hand.draw(world, frame.layers);
        Image picture(kSceneWidth, kSceneHeight);
        compose(frame, picture);
        keep_shot(name, picture, std::string("write ") + name);
        return frame.triangles;
    };

    // Close to a cell, without the panels.
    const auto closeup = [&](const std::string& name, int x, int y) {
        if (!shots_folder()) return;
        Camera close;
        close.position = {(x + 0.5f) * kCellSize, (y + 0.5f) * kCellSize + 900, -800};
        close.pitch = 230;
        Frame frame;
        frame.triangles = scene.view(close, 0, true, {}, figures(world, 0));
        Image picture(kSceneWidth, kSceneHeight);
        compose(frame, picture);
        keep_shot(name, picture, "write " + name);
    };

    // The scuzzers build what was placed; pictures of the port and the berth before they start and in each third.
    const auto build = [&](const char* type) {
        const float wanted[] = {0, 1 / 6.0f, 1 / 2.0f, 5 / 6.0f};
        size_t taken = 0;
        float before = 0;
        for (int round = 0; round < 2000 && !world.count(type); ++round) {
            world.step();
            const std::vector<Rise> risen = rises(world);
            if ((type != std::string("port") && type != std::string("berth")) || risen.empty()) continue;
            check(risen.back().progress >= before, "the work only grows");
            before = risen.back().progress;
            if (taken < std::size(wanted) && before >= wanted[taken]) {
                redraw();
                scene.raise(risen);
                const std::string name = std::string(type) + "_built_" + std::to_string(taken++);
                shot(name.c_str());
                closeup(name + "_near", world.rooms().back().at.x + 2, world.rooms().back().at.y + 3);
            }
        }
        if (type == std::string("port")) check(taken == std::size(wanted), "a picture of every third");
        check(world.count(type) == 1, std::string(type) + "_count once the scuzzers are done");
        redraw();
    };

    // Five by five cells, five bunks along the near side and the door in the far wall.
    const auto berth = [&] {
        const auto cell = [&](int x, int y) {
            point_at(x + 0.5f, y + 0.5f, kBlueprintHeight);
            const bool changed = hand.press(camera, world);
            if (changed) redraw();
            return changed;
        };
        // As the script does once the port stands.
        const PortablePlacement crate{"hard_plan_crate", "berth", 12, 19, Deck::kSub, 600};
        world.add_portable(crate);
        point_at(crate.x + 0.5f, crate.y + 0.5f, 0);
        check(hand.press(camera, world), "crate beamed in");
        const int slot =
            static_cast<int>(std::find_if(world.buffer.begin(), world.buffer.end(),
                                          [](const PortablePlacement& p) { return p.content == "berth"; }) -
                             world.buffer.begin());
        click(Hand::slot(slot));
        click(Hand::button(Hand::kUnpack));
        check(!cell(1, 6) && !cell(2, 7) && hand.unpacking() && !hand.draft(), "a plan of 2 x 2 is too small");
        click(Hand::button(Hand::kCancel));
        click(Hand::slot(slot));
        click(Hand::button(Hand::kUnpack));
        check(!cell(1, 9) && !cell(5, 13) && !hand.draft(), "nor over the collector");
        click(Hand::button(Hand::kCancel));
        click(Hand::slot(slot));
        click(Hand::button(Hand::kUnpack));
        check(!cell(1, 6), "the first corner");
        point_at(5.5f, 10.5f, kBlueprintHeight);
        const std::optional<Ghost> plan = hand.ghost(camera, world);
        check(plan && plan->fits && plan->x == 1 && plan->y == 6 && plan->along == 5 && plan->across == 5,
              "blue, five by five");
        check(plan->arrows == (2 | 4), "arrows east and south, where the pointer pulls it");
        shot("berth_plan");
        check(cell(5, 10) && hand.draft(), "the plan is drawn");
        point_at(8.5f, 12.5f, kBlueprintHeight);
        const std::optional<Ghost> drawn = hand.ghost(camera, world);
        check(drawn && drawn->fits && drawn->x == 1 && drawn->along == 5 && drawn->across == 5,
              "it stays where it is, a blueprint");
        check(drawn->arrows == 0, "a plan that lies has no arrow");
        const auto arrows = [&] { return hand.ghost(camera, world).value_or(Ghost{}).arrows; };

        const auto plan_is = [&](int x, int y, int along, int across) {
            const auto& d = hand.draft();
            return d && d->x == x && d->y == y && d->along == along && d->across == across &&
                   hand.rooms(world).size() == world.rooms().size();  // all of it is blueprint
        };
        // By a corner: the corner opposite stays.
        check(cell(5, 10) && hand.rooms(world).size() == world.rooms().size(), "the corner is taken up");
        check(arrows() == (2 | 4), "arrows on the two sides of the corner");
        check(cell(4, 9) && plan_is(1, 6, 4, 4), "dragged by a corner");
        // Picked up inside, it moves as far as the pointer does.
        check(cell(2, 7), "picked up");
        check(arrows() == 15, "carried whole: an arrow on every side");
        point_at(3.5f, 8.5f, kBlueprintHeight);
        std::optional<Ghost> held = hand.ghost(camera, world);
        check(held && held->fits && held->x == 2 && held->y == 7 && held->along == 4, "it follows the pointer");
        shot("berth_moved");
        check(cell(3, 8) && plan_is(2, 7, 4, 4), "set down");
        // By each edge: only that side follows.
        check(cell(2, 8) && arrows() == 8, "the left edge is taken up, with its arrow");
        check(cell(1, 8) && plan_is(1, 7, 5, 4), "the left edge");
        check(cell(5, 8) && cell(4, 8) && plan_is(1, 7, 4, 4), "the right edge");
        check(cell(2, 7) && cell(2, 6) && plan_is(1, 6, 4, 5), "the near edge");
        check(cell(2, 10) && cell(2, 9) && plan_is(1, 6, 4, 4), "the far edge");
        // Over the collector it does not fit: it stays with the pointer until it does.
        check(cell(2, 7), "picked up again");
        check(!cell(2, 13) && hand.rooms(world).size() == world.rooms().size(), "refused");
        held = hand.ghost(camera, world);
        check(held && !held->fits, "red");
        check(cell(2, 7) && plan_is(1, 6, 4, 4), "moved back");
        // Too narrow (the mission asks for 4) is refused the same way.
        check(cell(4, 7) && !cell(3, 7) && cell(5, 7) && plan_is(1, 6, 5, 4), "three cells are too narrow");
        check(cell(3, 9) && cell(3, 10) && plan_is(1, 6, 5, 5), "five by five again");
        check(hand.pieces(world).empty() && hand.draft()->fittings.empty(), "no furniture yet");
        shot("berth_adjusting");
        const std::optional<Ghost> laid = hand.ghost(camera, world);
        check(laid && laid->look == Ghost::kPlan && laid->room && laid->blocked.empty(), "with walls and a rim");
        check(click(Hand::button(Hand::kAccept)) && hand.draft(), "the plan is confirmed");
        check(hand.rooms(world).back().stage == kStagePlan, "its furniture is drawn with the rooms");
        redraw();
        // Nothing stands in it yet: the sheet stays, below the one of the chosen piece.
        point_at(1.5f, 6.5f, kBlueprintHeight);
        const auto sheets = [&](size_t count) {
            const std::vector<Ghost> all = hand.ghosts(camera, world);
            return all.size() == count && all[0].fits && all[0].x == 1 && all[0].y == 6 && all[0].along == 5 &&
                   all[0].across == 5 && all[0].look == Ghost::kConfirmed;
        };
        check(sheets(2) && hand.ghosts(camera, world)[1].look == Ghost::kPiece, "the sheet and the bunk to set down");
        check(scene.view(camera, 0, true, hand.ghosts(camera, world)).size() >
                  scene.view(camera, 0, true, {*hand.ghost(camera, world)}).size(),
              "both are drawn");
        shot("berth_confirmed");

        for (int x = 1; x <= 5; ++x) check(cell(x, 6), "bunk " + std::to_string(x));
        check(cell(3, 6) && hand.draft()->fittings.size() == 4 && cell(3, 6), "taken out and put back");
        check(hand.pieces(world).size() == 5, "door, bunk, clock, image projector and lamp");
        click(Hand::row(0, 5));
        check(!cell(3, 8), "a door needs a wall");
        check(cell(3, 10), "the door");
        // What only looks nice: on a wall, or anywhere.
        const auto choose = [&](const char* piece) {
            const std::vector<std::string> pieces = hand.pieces(world);
            const auto at = std::find(pieces.begin(), pieces.end(), piece) - pieces.begin();
            click(Hand::row(static_cast<int>(at), static_cast<int>(pieces.size())));
            check(hand.tool() == piece, std::string("chosen: ") + piece);
        };
        choose("clock");
        check(!cell(3, 8) && cell(5, 8) && hand.draft()->fittings.back().quarter_turns == 1, "the clock on the wall");
        choose("teevee");
        check(!cell(2, 8) && cell(1, 8) && hand.draft()->fittings.back().quarter_turns == 3, "the image projector");
        choose("lavalamp");
        check(cell(4, 9), "the lamp stands anywhere");
        const int stored = world.energy.stored;
        check(sheets(2), "the sheet stays under the pieces");
        shot("berth_furnishing");
        // One a piece, and the bunk that was taken out and put back.
        int tagged = 0;
        for (const PriceTag& tag : world.price_tags()) tagged += tag.amount;
        check(world.price_tags().size() == 11 && tagged < -3900 && world.price_tags()[4].amount == -500 &&
                  world.price_tags()[5].amount > 0,
              "a price over each piece");
        check(click(Hand::button(Hand::kAccept)), "accepted");
        check(world.energy.stored == stored - 3900, "five bunks, a door, clock, projector and lamp");
        check(world.count("berth") == 0 && !hand.draft(), "placed, not yet built");
        redraw();
        shot("berth_site");
        build("berth");
        check(world.fitted("bunk") == 5, "bunk_count");
        shot("berth_built");

        // Opened again: a bunk less, then left as it was.
        point_at(3.5f, 8.5f, 0);
        hand.menu_press(camera, world);
        check(hand.edit_button(world) && !hand.draft(), "the right button brings up the room's window");
        click(*hand.edit_button(world));
        check(hand.draft().has_value(), "the berth opens, at its furniture");
        check(hand.ghosts(camera, world).size() == 1, "on its own floor, without a sheet");
        check(cell(1, 6) && hand.draft()->fittings.size() == 8, "a bunk out");
        click(Hand::button(Hand::kDecline));
        redraw();
        check(world.fitted("bunk") == 5 && !hand.draft(), "cancelled");
    };

    std::vector<Triangle> view;
    std::vector<Layer> bar;
    hand.draw(world, bar);
    check(bar.empty(), "no bar while the buffer is empty");

    // Every crate of the opening goes into the buffer.
    while (!world.portables.empty()) {
        const PortablePlacement crate = world.portables.front();
        const size_t before = world.buffer.size();
        point_at(crate.x + 0.5f, crate.y + 0.5f, 0);
        check(hand.press(camera, world) && world.buffer.size() == before + 1, "crate beamed in");
    }
    check(world.buffer.size() == 3, "two scuzzer crates and the plan of the port");
    redraw();
    shot("empty_station");

    // The two scuzzer crates are unpacked onto the floor.
    for (const float x : {6.5f, 7.5f}) {
        const auto crate = std::find_if(world.buffer.begin(), world.buffer.end(),
                                        [](const PortablePlacement& p) { return p.type == "scutter_crate"; });
        check(crate != world.buffer.end(), "a scuzzer crate");
        click(Hand::slot(static_cast<int>(crate - world.buffer.begin())));
        click(Hand::button(Hand::kUnpack));
        check(hand.unpacking(), "ready to unpack");
        point_at(x, 11.5f, 0);
        const std::optional<Ghost> place = hand.ghost(camera, world);
        check(place && place->fits && place->along == 1, "a free cell");
        check(hand.press(camera, world) && !hand.unpacking(), "unpacked");
    }
    check(world.scutter_count() == 2 && world.buffer.size() == 1, "scutter_count");

    // Where each room goes: corner and size, in the order the mission hands out the plans.
    struct Spot {
        const char* type;
        int x, y, along, across;
    };
    const Spot spots[] = {
        {"port", 8, 7, 4, 4}, {"lavotron", 5, 2, 3, 2}, {"vendor", 10, 2, 3, 3}, {"charger", 14, 12, 1, 1}};
    for (const Spot& spot : spots) {
        if (spot.type != std::string("port")) {
            // As the script does once the room before stands.
            const PortablePlacement crate{"hard_plan_crate", spot.type, 12, 19, Deck::kSub, 600};
            world.add_portable(crate);
            point_at(crate.x + 0.5f, crate.y + 0.5f, 0);
            check(hand.press(camera, world), "crate beamed in");
        }
        const int plan = static_cast<int>(world.buffer.size()) - 1;
        const auto slot = std::find_if(world.buffer.begin(), world.buffer.end(),
                                       [](const PortablePlacement& p) { return p.type == "hard_plan_crate"; });
        check(slot != world.buffer.end() && plan >= 0, "a plan in the buffer");
        check(!click(Hand::slot(static_cast<int>(slot - world.buffer.begin()))), "selecting changes nothing");
        click(Hand::button(Hand::kUnpack));
        check(hand.unpacking(), "the blueprint is out");
        // The lavotron goes in a quarter turned: 3 cells along the ring instead of 2.
        if (spot.type == std::string("lavotron")) click(Hand::button(Hand::kRotate));

        // Over the collector: red, and the click places nothing.
        point_at(5.5f, 15.5f, kBlueprintHeight);
        const std::optional<Ghost> bad = hand.ghost(camera, world);
        check(bad && !bad->fits && !hand.press(camera, world) && hand.unpacking(), "an occupied spot is refused");
        if (spot.type == std::string("port")) view = shot("blueprint_invalid");

        point_at(spot.x + spot.along / 2.0f, spot.y + spot.across / 2.0f, kBlueprintHeight);
        const std::optional<Ghost> good = hand.ghost(camera, world);
        check(good && good->fits && good->x == spot.x && good->y == spot.y, "blue at " + std::string(spot.type));
        if (spot.type == std::string("port")) {
            check(shot("blueprint_valid").size() > view.size() / 2, "drawn");
            // Cancelled, nothing is built and the crate stays.
            const size_t crates = world.buffer.size();
            click(Hand::button(Hand::kCancel));
            check(!hand.unpacking() && world.buffer.size() == crates && world.count("port") == 0, "cancelled");
            click(Hand::slot(static_cast<int>(slot - world.buffer.begin())));
            click(Hand::slot(static_cast<int>(slot - world.buffer.begin())));
            check(hand.unpacking(), "a second click unpacks as well");
            point_at(spot.x + spot.along / 2.0f, spot.y + spot.across / 2.0f, kBlueprintHeight);
        }
        // The first click only sets it down, wherever the pointer goes then.
        const size_t standing = world.rooms().size(), buffered = world.buffer.size();
        const auto lies = [&] {
            const std::optional<Ghost> sheet = hand.ghost(camera, world);
            return hand.draft() && !hand.unpacking() && hand.cursor(world) == 0x56 && sheet && sheet->fits &&
                   sheet->x == spot.x && sheet->y == spot.y && sheet->along == spot.along &&
                   sheet->across == spot.across && world.rooms().size() == standing &&
                   hand.rooms(world).size() == standing && world.buffer.size() == buffered;
        };
        check(!hand.press(camera, world) && lies(), "set down: " + std::string(spot.type));
        check(hand.accept_button(world).has_value(), "it waits for Accept");
        point_at(5.5f, 15.5f, kBlueprintHeight);
        check(lies(), "it stays where it is");
        if (spot.type == std::string("port")) shot("port_laid");
        // A click takes it up again: its middle is under the pointer, nothing can be accepted, and over the collector
        // it does not go down.
        point_at(spot.x + spot.along / 2.0f, spot.y + spot.across / 2.0f, kBlueprintHeight);
        hand.press(camera, world);
        check(hand.unpacking() && !hand.draft() && hand.cursor(world) == 0x55 && !hand.accept_button(world),
              "taken up");
        point_at(5.5f, 15.5f, kBlueprintHeight);
        const std::optional<Ghost> carried = hand.ghost(camera, world);
        check(carried && !carried->fits && !hand.press(camera, world) && hand.unpacking(), "carried along, red");
        point_at(spot.x + spot.along / 2.0f, spot.y + spot.across / 2.0f, kBlueprintHeight);
        hand.press(camera, world);
        check(lies(), "set down again");
        // Declined, nothing is built and the crate stays.
        if (spot.type == std::string("port")) {
            click(Hand::button(Hand::kDecline));
            check(!hand.draft() && !hand.unpacking() && world.rooms().size() == standing &&
                      world.buffer.size() == buffered,
                  "declined");
            click(Hand::slot(static_cast<int>(slot - world.buffer.begin())));
            click(Hand::button(Hand::kUnpack));
            point_at(spot.x + spot.along / 2.0f, spot.y + spot.across / 2.0f, kBlueprintHeight);
            hand.press(camera, world);
            check(lies(), "set down a third time");
        }
        check(click(Hand::button(Hand::kAccept)), "accepted " + std::string(spot.type));
        check(world.rooms().size() == standing + 1 && world.buffer.size() == buffered - 1 && !hand.draft(), "a site");
        check(world.count(spot.type) == 0 && !hand.unpacking(), std::string(spot.type) + " still to be built");
        redraw();
        build(spot.type);
        // The mission's second task follows the port.
        if (spot.type == std::string("port")) berth();
    }
    view = shot("rooms_built");
    same_on_the_card(
        view,
        [&] {
            Image soft(kSceneWidth, kSceneHeight);
            draw_scene(view, soft);
            return soft;
        }(),
        "rooms_built_d3d9");

    // The script turns the arrivals on with the lavotron's plan: a salt hog comes through the port, is hired with two
    // clicks and lives in the rooms that were just built.
    world.set_arrivals("salt_hog", 10, 15);
    for (int round = 0; round < 20000 && world.peeps().empty(); ++round) world.step();
    check(!world.peeps().empty(), "a salt hog arrives");
    Peep before = world.peeps().front();
    point_at(before.x + 0.5f, before.y + 0.5f, 40);
    hand.press(camera, world);
    check(hand.peep() == before.number, "a click on it chooses it");
    shot("alien_panel_opens");
    for (int round = 0; round < 40; ++round) world.step();
    shot("alien_panel");
    click(Hand::button(Hand::kHire));
    check(world.resident_count() == 1, "hired");

    bool toilet = false, meal = false, sleep = false, charge = false;
    for (int round = 0; round < 200000 && !(toilet && meal && sleep && charge); ++round) {
        world.step();
        const Peep& p = *world.peep(before.number);
        if (p.target >= 0) {
            const std::string& room = world.rooms()[static_cast<size_t>(p.target)].at.type;
            toilet |= room == "lavotron" && p.needs[kToilet] > before.needs[kToilet];
            meal |= room == "vendor" && p.needs[kNourishment] > before.needs[kNourishment];
            sleep |= room == "berth" && p.needs[kSleep] > before.needs[kSleep];
        }
        // A picture of each room while the resident is at it.
        if (p.job == Peep::Job::kUse && (p.busy == 2 || p.busy == World::kVendorRounds - 2)) {
            const std::string& room = world.rooms()[static_cast<size_t>(p.target)].at.type;
            closeup("peep_" + room + "_" + std::to_string(p.busy), p.x, p.y);
        }
        before = p;
        for (const Room& room : world.rooms()) charge |= room.at.type == "charger" && room.uses > 0;
    }
    check(toilet, "the resident uses the lavotron");
    check(meal, "and the dine-o-mat");
    check(sleep, "and sleeps in the berth");
    check(charge, "a scuzzer charges at the recharger");
    for (const Room& room : world.rooms())
        if (room.at.type != "collector" && room.at.type != "collector_node")
            check(room.uses > 0, "used: " + room.at.type);

    shot("alien_panel_resident");
    click(Hand::button(Hand::kHire));
    check(world.resident_count() == 1, "the dark half of the panel does nothing");
    click(Hand::button(Hand::kFire));
    check(world.resident_count() == 0, "fired");

    // Three more that need the lavotron at once stand in a line before it.
    world.set_arrivals("salt_hog", 1000000, 1);
    for (int i = 0; i < 3; ++i) world.add_peep({"salt_hog", true});
    for (const Peep& p : world.peeps()) world.peep(p.number)->needs[kToilet] = 100;
    const auto waiting = [&] {
        return std::count_if(world.peeps().begin(), world.peeps().end(),
                             [](const Peep& p) { return p.job == Peep::Job::kGo && p.since >= 0; });
    };
    for (int round = 0; round < 2000 && waiting() < 3; ++round) world.step();
    check(waiting() >= 2, "a queue");
    const Peep& last = world.peeps().back();
    closeup("peep_queue", last.x, last.y);
    // The right button: first it closes the alien panel, then it opens the build menu on what the station knows.
    hand.cancel(world);
    check(!hand.menu() && hand.peep() == -1, "the panel closes first");
    world.discover("@vendor");
    hand.cancel(world);
    check(hand.menu(), "the build menu");
    shot("build_menu");
    click(Hand::row(0, 1));
    check(hand.unpacking() && !hand.menu(), "a room chosen in the menu");
    shot("order_blueprint");
    // The same for a room of the menu: only Accept orders and pays it.
    const size_t standing = world.rooms().size();
    world.energy.stored = 50000;
    Camera back;  // the free places are close to the first camera, below its picture
    back.position.y += 4 * kCellSize;
    for (int y = 3; y < 30 && !hand.draft(); ++y)
        for (int x = 2; x < 14 && !hand.draft(); ++x) {
            const auto at = screen_of(back, {(x + 0.5f) * kCellSize, (y + 0.5f) * kCellSize, -kBlueprintHeight});
            if (!at || (*at)[0] < 0 || (*at)[0] >= 500 || (*at)[1] < 0 || (*at)[1] >= 440) continue;
            hand.point((*at)[0], (*at)[1]);
            hand.press(back, world);
        }
    check(hand.draft() && world.rooms().size() == standing && world.energy.stored == 50000, "set down, not paid");
    check(click(Hand::button(Hand::kAccept)) && world.rooms().size() == standing + 1 && world.energy.stored < 50000,
          "ordered");
    check(!hand.unpacking() && !hand.draft(), "done");
}

// A sick bay with everything in it: the droid of the diagnosis unit flies to the patient, who then goes with the doctor
// from piece to piece, and a rat, a rash and a burst are drawn.
RE_TEST_DATA(station_sick_bay_with_all_its_furniture) {
    const std::string dir = game_dir + "/app";
    const MissionStart start = load_mission(dir, 1);
    World world(dir, 1, start);
    StationScene scene(dir, start);
    const RoomPlacement bay{"sick_bay",
                            4,
                            3,
                            Deck::kSub,
                            0,
                            8,
                            5,
                            {{"door", 11, 5, 1},
                             {"health_charts", 5, 3, 0},
                             {"dispenser", 7, 3, 0},
                             {"medi_bed", 5, 5, 0},
                             {"x_ray_machine", 8, 5, 0},
                             {"waiting_couch", 10, 3, 0}}};
    world.add_room(bay, room_footprint(bay));
    world.add_peep({"grey", true, {2, 0, 0}});
    Guest guest{"salt_hog", false};
    guest.needs[kBody] = 3000, guest.disease = 3;
    world.add_peep(guest);
    const int number = world.peeps().back().number;
    world.energy.stored = 1000;

    Camera camera;
    camera.position = {7.5f * kCellSize, 8.5f * kCellSize, -1300};
    camera.pitch = 380;
    const auto draw = [&](const std::string& name) {
        std::vector<RoomPlacement> rooms;
        for (const Room& r : world.rooms()) rooms.push_back(r.at);
        scene.place(rooms, world.portables, world.litter());
        scene.treat(medidroids(world, 0));
        Frame frame;
        frame.triangles = scene.view(camera, world.round() / 6.0, true, {}, figures(world, 0));
        if (shots_folder()) {
            Image picture(kSceneWidth, kSceneHeight);
            compose(frame, picture);
            keep_shot(name, picture, "write " + name);
        }
        return frame.triangles.size();
    };
    const auto all = [&](Figure::Model model) {
        std::vector<Figure> out;
        for (const Figure& f : figures(world, 0))
            if (f.model == model) out.push_back(f);
        return out;
    };
    const auto droid = [&] { return medidroids(world, 0).at(0).at; };

    world.step();
    const Vec3 home = droid();
    check(home.x == 5.5f * kCellSize && home.y == 3.5f * kCellSize && home.z == -384, "the droid waits at its monitor");
    float lowest = home.z, farthest = 0;
    std::vector<int> visited;
    std::vector<std::string> takes;
    for (int round = 0; round < 4000 && !world.cured() && !world.deaths(); ++round) {
        world.step();
        const Peep* const p = world.peep(number);
        if (p->job != Peep::Job::kUse || p->place < 0) continue;
        world.peep(number)->needs[kBody] = visited.size() < 4 ? 1500 : 5500;  // it has to see every piece
        if (visited.empty() || visited.back() != p->place) visited.push_back(p->place);
        lowest = std::max(lowest, droid().z), farthest = std::max(farthest, std::abs(droid().y - home.y));
        const std::string piece = bay.fittings[static_cast<size_t>(p->place)].type;
        camera.position.y = (visited.size() < 3 ? 6.5f : 8.5f) * kCellSize;
        for (const Figure& f : figures(world, 0)) takes.push_back(f.take);
        if (const int moment = piece == "health_charts" ? round : p->busy; moment % 12 == 5)
            draw("sick_bay_" + std::to_string(visited.size()) + "_" + piece + "_" + std::to_string(moment));
    }
    check(world.cured() == 1 && visited == std::vector<int>({1, 2, 3, 4}), "it is healed at the last of the pieces");
    check(lowest > -200 && farthest > 0.9f * kCellSize,
          "the droid comes to the doctor's hand and goes to the patient: " + std::to_string(farthest));
    for (const char* take : {"callpod", "typingpod", "ponder", "heal", "table", "pressbutton", "walksick"})
        check(std::find(takes.begin(), takes.end(), take) != takes.end(), take);
    check(droid().x == home.x && droid().y == home.y && droid().z == home.z, "and is back");

    // Sick peeps show it. Then one bursts.
    int disease = 0;
    for (const char* race : {"salt_hog", "zedem_monk", "targ"}) {
        world.add_peep({race, false});
        Peep& p = *world.peep(world.peeps().back().number);
        const int cell = 3 + 2 * disease;
        p.x = p.from_x = cell, p.y = p.from_y = 10, p.walked = World::kRoundsPerCell;
        p.disease = p.skin = ++disease, p.strength = 255;
    }
    world.energy.stored = 0;
    camera.position = {5.5f * kCellSize, 14.5f * kCellSize, -700};
    camera.pitch = 200;
    check(all(Figure::kSaltHog).back().disease == kExplodyHead && all(Figure::kSaltHog).back().strength == 1, "rash");
    const size_t ill = draw("diseases");
    for (const Peep& p : world.peeps()) world.peep(p.number)->strength = 0;
    check(ill > draw("diseases_none"), "the rash is drawn over the skin");
    const int doomed = all(Figure::kSaltHog).empty() ? 0 : world.peeps()[world.peeps().size() - 3].number;
    world.peep(doomed)->needs[kBody] = 0, world.peep(doomed)->strength = 255;
    world.drop_litter(Deck::kSub, 6, 11);
    for (int round = 0; round < 40; ++round) {
        world.step();
        const std::vector<Figure> hogs = all(Figure::kSaltHog);
        check(std::count_if(hogs.begin(), hogs.end(), [](const Figure& f) { return f.burst >= 0; }) == 1, "it bursts");
        if (round < 3 || round % 10 == 5) draw("burst_" + std::to_string(round));
    }
    for (int round = 0; round < 190 * World::kRoundsPerSecond && world.vermin().empty(); ++round) world.step();
    check(all(Figure::kVermin).size() == 1 && all(Figure::kVermin)[0].take == std::string("climbout"), "a rat");
    for (int round = 0; round < 12 && !world.vermin().empty(); ++round) {
        const Vermin& v = world.vermin()[0];
        camera.position = {(v.x + 0.5f) * kCellSize, (v.y + 3) * kCellSize, -400};
        if (round % 4 == 2) draw("vermin_" + std::to_string(round));
        world.step();
    }
}

// With the pointer: a body, a scuzzer and a bunk up into the pattern buffer, down again and onto the recycler.
RE_TEST_DATA(station_beams_bodies_scuzzers_and_furniture) {
    const std::string dir = game_dir + "/app";
    MissionStart start = load_mission(dir, 1);
    start.portables.clear();
    World world(dir, 1, start);
    StationScene scene(dir, start);
    Hand hand(dir);
    const RoomPlacement berth{"berth", 1, 5, Deck::kSub,
                              0,       5, 5, {{"door", 3, 9, 2}, {"bunk", 1, 5, 0}, {"bunk", 2, 5, 0}}};
    world.add_room(berth, room_footprint(berth));
    const size_t number = world.rooms().size() - 1;
    const RoomPlacement recycler{"recycler", 8, 2, Deck::kSub, 0};
    world.add_room(recycler, room_footprint(recycler));

    Camera camera;
    camera.position = {6.5f * kCellSize, 13.5f * kCellSize, -1500};
    camera.pitch = 380;
    const auto point = [&](float x, float y, float height = 0) {
        const auto at = screen_of(camera, {x * kCellSize, y * kCellSize, -height});
        check(at.has_value(), "in the picture");
        hand.point((*at)[0], (*at)[1]);
    };
    const auto click = [&](float x, float y, float height = 0) {
        point(x, y, height);
        return hand.press(camera, world);
    };
    const auto slot = [&](int index) {
        const Rect r = Hand::slot(index);
        hand.point(r.x + r.w / 2, r.y + r.h / 2);
        hand.press(camera, world);
        check(hand.selected() == index, "chosen");
    };
    const auto shot = [&](const char* name) {
        scene.place(hand.rooms(world), world.portables, world.litter());
        Frame frame;
        frame.triangles = scene.view(camera, 1, true, hand.ghosts(camera, world), figures(world, 0));
        hand.draw(world, frame.layers);
        if (shots_folder()) {
            Image picture(kSceneWidth, kSceneHeight);
            compose(frame, picture);
            keep_shot(name, picture, std::string("write ") + name);
        }
        return frame.triangles.size();
    };

    // One of each race dies; every model has the take for it.
    int cell = 1;
    for (const char* race : kRaces) {
        world.add_peep({race, true});
        Peep& p = *world.peep(world.peeps().back().number);
        p.x = p.from_x = cell, p.y = p.from_y = 11, p.walked = World::kRoundsPerCell;
        p.job = Peep::Job::kIdle, p.needs[kBody] = 0;
        ++cell;
    }
    point(1.5f, 11.5f, 40);
    shot("beam_alive");
    check(!hand.press(camera, world) && hand.peep() == world.peeps()[0].number && world.buffer.empty(),
          "a click on the living opens their panel");
    hand.cancel(world);
    while (!world.peeps().empty()) world.step();
    for (int round = 0; round < kDyingRounds; ++round) world.step();
    check(world.portables.size() == 10 && figures(world, 0).size() == 10, "ten bodies");
    shot("beam_bodies");
    check(click(1.5f, 11.5f) && world.buffer.size() == 1 && world.buffer[0].content == "salt_hog", "a body");
    slot(0);
    check(click(4.5f, 20.5f) && world.buffer.empty() && world.portables.back().x == 4, "put down");
    check(click(4.5f, 20.5f) && world.buffer.size() == 1, "up again");
    slot(0);
    check(click(10, 5) && world.buffer.empty() && world.rooms().back().units == 20, "onto the recycler");

    // A scuzzer, from its crate.
    world.buffer.push_back({"scutter_crate", "1", 0, 0, Deck::kSub, 0});
    check(world.unpack(0, 13, 14, Deck::kSub, 0), "a scuzzer");
    check(click(13.5f, 14.5f) && world.scuzzers().empty() && world.buffer[0].type == kBeamedScuzzer, "beamed up");
    slot(0);
    shot("beam_scuzzer");
    check(click(12.5f, 17.5f) && world.scuzzers().size() == 1 && world.scuzzers()[0].y == 17, "put down");

    // A bunk out of the berth; beside it the room opens as before.
    camera.position.y = 11 * kCellSize;
    shot("beam_berth");
    check(click(1.5f, 5.5f) && world.rooms()[number].at.fittings.size() == 2 && world.buffer.size() == 1, "a bunk");
    check(!hand.draft(), "without opening the room");
    slot(0);
    point(4.5f, 5.5f);
    std::optional<Ghost> held = hand.ghost(camera, world);
    check(held && held->fits && held->x == 4 && held->across == 2, "blue where it fits");
    shot("beam_bunk");
    hand.rotate();
    held = hand.ghost(camera, world);
    check(held && held->along == 2, "turned");
    point(2.5f, 5.5f);
    check(!hand.ghost(camera, world)->fits && !hand.press(camera, world) && world.buffer.size() == 1, "taken: red");
    for (int i = 0; i < 3; ++i) hand.rotate();
    check(click(4.5f, 5.5f) && world.buffer.empty() && world.rooms()[number].at.fittings.back().x == 4, "put down");
    check(!click(3.5f, 8.5f) && !hand.draft(), "a click on the floor leaves the room shut");
    hand.menu_press(camera, world);
    check(hand.edit_button(world).has_value(), "the right button brings up its window");
    const Rect edit = *hand.edit_button(world);
    hand.point(edit.x + 1, edit.y + 1);
    check(!hand.press(camera, world) && hand.draft(), "its button opens the room");
}

// A room's window, with the pointer and its buttons alone: off and on again, then torn down, and what that brings back
// (the exe, 0x523750).
RE_TEST_DATA(station_room_window_switches_off_and_demolishes) {
    const std::string dir = game_dir + "/app";
    MissionStart start = load_mission(dir, 1);
    start.portables.clear();
    World world(dir, 1, start);
    StationScene scene(dir, start);
    Hand hand(dir);
    const RoomPlacement berth{"berth", 1, 5, Deck::kSub,
                              0,       5, 5, {{"door", 3, 9, 2}, {"bunk", 1, 5, 0}, {"bunk", 2, 5, 0}}};
    world.add_room(berth, room_footprint(berth));
    const RoomPlacement hold{"cargo_bay", 8, 2, Deck::kSub, 0};
    world.add_room(hold, room_footprint(hold));

    Camera camera;
    camera.position = {4.5f * kCellSize, 10 * kCellSize, -1900};
    camera.pitch = 380;
    const auto open = [&](float x, float y) {
        const auto at = screen_of(camera, {x * kCellSize, y * kCellSize, 0});
        check(at.has_value(), "in the picture");
        hand.show(Deck::kSub);  // shuts whatever is up
        hand.point((*at)[0], (*at)[1]);
        hand.menu_press(camera, world);
    };
    const auto click = [&](Hand::Button which) {
        const Rect r = Hand::button(which);
        hand.point(r.x + r.w / 2, r.y + r.h / 2);
        return hand.press(camera, world);
    };
    const auto shot = [&](const char* name, float seconds = 1) {
        scene.place(hand.rooms(world), world.portables, world.litter());
        Frame frame;
        frame.triangles = scene.view(camera, seconds, true, hand.ghosts(camera, world), figures(world, 0));
        hand.draw(world, frame.layers);
        if (shots_folder()) {
            Image picture(kSceneWidth, kSceneHeight);
            compose(frame, picture);
            keep_shot(name, picture, std::string("write ") + name);
        }
    };
    const auto room = [&](const char* type) -> const Room* {
        for (const Room& r : world.rooms())
            if (r.at.type == type) return &r;
        return nullptr;
    };
    const auto lying = [&](const char* type, const char* content) {
        return std::count_if(world.portables.begin(), world.portables.end(),
                             [&](const PortablePlacement& p) { return p.type == type && p.content == content; });
    };
    const auto rubbish = [&] {
        int sum = 0;
        for (const PortablePlacement& p : world.portables)
            if (p.type == "junk") sum += p.value;
        return sum;
    };
    const int shell = world.recycle_value("hard_plan_crate", "berth"),
              bunk = world.recycle_value("furniture_crate", "bunk");
    check(shell > 0 && bunk > 0, "the class data names what they are worth");

    open(3.5f, 8.5f);
    shot("room_window");
    check(!hand.accept_button(world), "the bars are dark");
    check(click(Hand::kPower) && !room("berth")->switched_on, "off");
    shot("room_window_off");
    check(click(Hand::kPower) && room("berth")->switched_on, "and on again");

    check(!click(Hand::kDemolish) && hand.accept_button(world), "the bars light up");
    shot("room_window_demolish");
    check(!click(Hand::kDecline) && room("berth") && !hand.accept_button(world), "left standing");
    click(Hand::kDemolish);
    const int stored = world.energy.stored;
    check(click(Hand::kAccept) && !room("berth"), "torn down");
    check(!hand.edit_button(world) && !hand.accept_button(world), "the window goes with it");
    check(lying("hard_plan_crate", "berth") == 1 && lying("furniture_crate", "bunk") == 2, "as crates");
    const int pieces = static_cast<int>(lying("junk", ""));
    check(pieces == 5 && rubbish() == shell / 5 * 5, "the door's worth as rubbish on the floor");
    check(world.energy.stored == stored, "nothing for the store");
    check(world.razings().empty(), "a sound room is packed away without a show");
    shot("room_demolished_beaming");
    shot("room_demolished", 10);  // the crates have arrived

    // The plans out of the crate again, and a bunk into the room that stands; a site from a crate goes back into one.
    world.portables.clear();
    world.buffer.push_back({"hard_plan_crate", "berth"});
    check(world.build(0, berth), "the site");
    open(3.5f, 8.5f);
    click(Hand::kDemolish);
    check(click(Hand::kAccept) && !room("berth"), "blueprint cancelled");
    check(lying("hard_plan_crate", "berth") == 1 && lying("junk", "") == 0, "the crate comes back");

    // A damaged room leaves no crates.
    world.portables.clear();
    world.add_room(berth, room_footprint(berth));
    for (int i = 0; i < 10; ++i) world.quake(16, std::nullopt, std::nullopt);
    open(3.5f, 8.5f);
    click(Hand::kDemolish);
    check(click(Hand::kAccept) && !room("berth"), "torn down");
    check(lying("hard_plan_crate", "berth") == 0 && lying("furniture_crate", "bunk") == 0, "no crates");
    check(rubbish() == (2 * shell + 2 * bunk) / 5 * 5, "shell, door and bunks as rubbish");
    // The worn out room goes off, over its middle and over both bunks, for two seconds.
    check(world.razings().size() == 3 && world.razings()[0].size == 896, "it goes off");
    for (int i = 0; i < 2; ++i) world.step();
    scene.guard(security(world, 0));
    shot("room_razed");
    for (int i = 2; i < kRazingRounds; ++i) world.step();
    check(world.razings().empty(), "and is over");
    scene.guard(security(world, 0));

    // The cargo hold's window has the same buttons, and what it stored stays on the floor.
    world.portables.clear();
    const size_t bay = static_cast<size_t>(room("cargo_bay") - world.rooms().data());
    check(world.store(bay, {"technology_crate", "vendor"}), "a crate on a shelf");
    open(9.5f, 4.5f);
    check(hand.hold() == static_cast<int>(bay), "the right button shows the hold");
    shot("room_window_hold");
    check(click(Hand::kPower) && !room("cargo_bay")->switched_on, "off");
    click(Hand::kDemolish);
    check(click(Hand::kAccept) && !room("cargo_bay") && hand.hold() < 0, "torn down");
    check(lying("technology_crate", "vendor") == 1, "the crate from the shelf");

    // A furniture crate goes into a room as a piece does, and stays a crate on the open floor.
    world.add_room(berth, room_footprint(berth));
    world.buffer.assign({{"furniture_crate", "bunk"}, {"furniture_crate", "bunk"}});
    const size_t fitted = room("berth")->at.fittings.size();
    check(world.put_down(0, Deck::kSub, 4, 5) && room("berth")->at.fittings.size() == fitted + 1, "into the room");
    check(world.put_down(0, Deck::kSub, 12, 12) && lying("furniture_crate", "bunk") == 1, "onto the floor");
}

// The price in a room's window, with the pointer and its buttons alone, and a visitor who pays what was set.
RE_TEST_DATA(station_room_window_sets_the_price) {
    const std::string dir = game_dir + "/app";
    MissionStart start = load_mission(dir, 1);
    start.portables.clear();
    World world(dir, 1, start);
    StationScene scene(dir, start);
    Hand hand(dir);
    const auto add = [&](const RoomPlacement& at) {
        world.add_room(at, room_footprint(at));
        return world.rooms().size() - 1;
    };
    const size_t lavotron = add({"lavotron", 3, 6, Deck::kSub, 0}),
                 berth = add({"berth", 8, 5, Deck::kSub, 0, 5, 5, {{"door", 9, 9, 2}, {"bunk", 8, 5, 0}}}),
                 bay = add({"sick_bay", 2, 22, Deck::kSub, 0, 5, 5, {{"door", 4, 26, 2}, {"health_charts", 4, 23, 0}}}),
                 vendor = add({"vendor", 9, 22, Deck::kSub, 0});

    Camera camera;
    camera.position = {6.5f * kCellSize, 17 * kCellSize, -2600};
    camera.pitch = 380;
    const auto open = [&](size_t room) {
        const Room& r = world.rooms()[room];
        const auto at = screen_of(
            camera, {(r.at.x + r.size.along / 2.0f) * kCellSize, (r.at.y + r.size.across / 2.0f) * kCellSize, 0});
        check(at.has_value(), "in the picture");
        hand.show(Deck::kSub);  // shuts whatever is up
        hand.point((*at)[0], (*at)[1]);
        hand.menu_press(camera, world);
        check(hand.price_buttons(world).has_value(), "a window with a price: " + r.at.type);
    };
    const auto arrow = [&](int which) {
        const Rect r = (*hand.price_buttons(world))[static_cast<size_t>(which)];
        hand.point(r.x + r.w / 2, r.y + r.h / 2);
        return hand.press(camera, world);
    };
    const auto price = [&](size_t room) { return world.visit_price(world.rooms()[room]); };
    const auto shot = [&](const char* name) {
        scene.place(hand.rooms(world), world.portables, world.litter());
        Frame frame;
        frame.triangles = scene.view(camera, 1, true, hand.ghosts(camera, world), figures(world, 0));
        hand.draw(world, frame.layers);
        if (shots_folder()) {
            Image picture(kSceneWidth, kSceneHeight);
            compose(frame, picture);
            keep_shot(name, picture, std::string("write ") + name);
        }
    };

    for (const auto& [room, name] :
         {std::pair(berth, "price_berth"), {bay, "price_sick_bay"}, {vendor, "price_vendor"}}) {
        open(room);
        shot(name);
        const int usual = price(room);
        check(usual > 0 && arrow(1) && price(room) > usual, std::string("dearer: ") + name);
        check(arrow(0) && arrow(0) && price(room) < usual, std::string("cheaper: ") + name);
    }

    open(lavotron);
    const int usual = price(lavotron);
    check(usual > 0, "the class data name a price");
    while (price(lavotron) < 2 * usual) check(arrow(1), "up to twice the usual price");
    check(!arrow(1) && price(lavotron) == 2 * usual, "and no further");
    check(hand.hint(world) == "IncreasePrice", "told in the line at the bottom");
    shot("price_lavotron");

    Guest who;
    who.race = "salt_hog", who.resident = false;
    who.needs.fill(kNeedMost);
    who.needs[kMind] = 3000;  // no tip
    who.needs[kToilet] = 1000;
    who.at = {{4, 11}};
    world.add_peep(who);
    const int number = world.peeps().back().number, money = world.peep(number)->money;
    check(money >= 2 * usual, "can pay it");
    for (int i = 0; i < 1080 && world.peep(number)->money == money; ++i) world.step();
    check(world.peep(number)->money == money - 2 * usual, "the visitor pays what was set");

    while (arrow(0)) continue;
    check(price(lavotron) == 0, "down to nothing");
}

// The panels over the window of the dine-o-mat, the berth and the motel, with the pointer and their buttons alone.
RE_TEST_DATA(station_room_panels_feed_and_eject) {
    const std::string dir = game_dir + "/app";
    MissionStart start = load_mission(dir, 1);
    start.portables.clear();
    World world(dir, 1, start);
    StationScene scene(dir, start);
    Hand hand(dir);
    const auto add = [&](const RoomPlacement& at) {
        world.add_room(at, room_footprint(at));
        return world.rooms().size() - 1;
    };
    const size_t berth = add(
                     {"berth", 8, 5, Deck::kSub, 0, 5, 5, {{"door", 9, 9, 2}, {"bunk", 8, 5, 0}, {"bunk", 9, 5, 0}}}),
                 vendor = add({"vendor", 9, 22, Deck::kSub, 0});

    Camera camera;
    camera.position = {6.5f * kCellSize, 17 * kCellSize, -2600};
    camera.pitch = 380;
    const auto open = [&](size_t room) {
        const Room& r = world.rooms()[room];
        const auto at = screen_of(
            camera, {(r.at.x + r.size.along / 2.0f) * kCellSize, (r.at.y + r.size.across / 2.0f) * kCellSize, 0});
        check(at.has_value(), "in the picture");
        hand.show(Deck::kSub);
        hand.point((*at)[0], (*at)[1]);
        hand.menu_press(camera, world);
        check(hand.price_buttons(world).has_value(), "a window with a panel: " + r.at.type);
    };
    // The panel's place follows from its price arrows, which stand at (0x24, y) of it.
    const auto at = [&](int x, int y, int arrow_y) {
        const Rect cheaper = (*hand.price_buttons(world))[0];
        hand.point(cheaper.x - 0x24 + x, cheaper.y - arrow_y + y);
    };
    const auto shot = [&](const char* name) {
        scene.place(hand.rooms(world), world.portables, world.litter());
        Frame frame;
        frame.triangles = scene.view(camera, 1, true, hand.ghosts(camera, world), figures(world, 0));
        hand.draw(world, frame.layers);
        if (shots_folder()) {
            Image picture(kSceneWidth, kSceneHeight);
            compose(frame, picture);
            keep_shot(name, picture, std::string("write ") + name);
        }
    };

    // The dine-o-mat starts with food made of energy and pays for it.
    const Room& machine = world.rooms()[vendor];
    const int stored = world.energy.stored;
    world.step();
    check(machine.food[World::kEnergyFood] == world.food_max(World::kEnergyFood), "filled from the store");
    check(world.energy.stored < stored, "for energy");
    check(!machine.food[World::kCargoFood] && !machine.food[World::kOreFood], "the others are off");

    open(vendor);
    const auto toggle = [&](int food, const char* hint) {
        at(72, 19 + 29 * food, 0x66);
        check(hand.hint(world) == hint, std::string("told at the bottom: ") + hint);
        check(hand.press(camera, world), std::string("switched: ") + hint);
    };
    world.buffer = {{"food_supply_crate"}, {"ore_crate"}};
    toggle(World::kCargoFood, "CargoFood");
    toggle(World::kOreFood, "OreFood");
    world.step();
    check(world.buffer.empty(), "a crate for each");
    check(machine.food[World::kCargoFood] == world.food_max(World::kCargoFood) &&
              machine.food[World::kOreFood] == world.food_max(World::kOreFood),
          "both filled");
    shot("panel_vendor");
    toggle(World::kEnergyFood, "EnergyFood");
    check(machine.feeds == ((1 << World::kCargoFood) | (1 << World::kOreFood)), "energy food off");

    // A guest takes one serving of the two that are on, and pays.
    Guest who;
    who.race = "grey", who.resident = false;
    who.needs.fill(kNeedMost);
    who.needs[kNourishment] = 100;
    who.needs[kMind] = 3000;  // no tip
    who.at = {{9, 20}};
    world.add_peep(who);
    const int hungry = world.peeps().back().number, money = world.peep(hungry)->money;
    const auto served = [&] {
        return 2 * world.food_max(World::kCargoFood) - machine.food[World::kCargoFood] - machine.food[World::kOreFood];
    };
    for (int i = 0; i < 1080 && world.peep(hungry)->money == money; ++i) world.step();
    check(served() == 1 && world.peep(hungry)->money < money, "one serving, paid for");

    // Somebody tired lies down, its picture in the berth's window wakes it.
    who.race = "salt_hog";
    who.needs[kNourishment] = kNeedMost;
    who.needs[kSleep] = 100;
    who.at = {{9, 11}};
    world.add_peep(who);
    const int tired = world.peeps().back().number;
    const int first = 1, second = 2;  // the fittings that are bunks
    const auto asleep = [&] { return world.sleeper(berth, first) == tired || world.sleeper(berth, second) == tired; };
    for (int i = 0; i < 1080 && !asleep(); ++i) world.step();
    check(asleep(), "it has a bunk");
    open(berth);
    at(74, 28, 0x77);
    if (hand.hint(world) != "EjectOccupant") {  // it lies in the other one
        at(111, 35, 0x77);
        check(hand.press(camera, world), "on to the next bunk");
        at(74, 28, 0x77);
    }
    check(hand.hint(world) == "EjectOccupant", "told at the bottom");
    shot("panel_berth");
    at(34, 35, 0x77);
    check(hand.press(camera, world), "back");
    at(74, 28, 0x77);
    check(hand.hint(world).empty(), "the other bunk is empty");
    shot("panel_berth_empty");
    at(111, 35, 0x77);
    check(hand.press(camera, world), "and again on");
    at(74, 28, 0x77);
    check(hand.press(camera, world), "slapped");
    world.step();
    check(!asleep(), "out of bed");

    // The motel's arrows skip the empty compartments, and the guest leaves through the door.
    const size_t motel = add({"hotel_one", 3, 22, Deck::kSub, 0});
    who.needs[kSleep] = 100;
    who.at = {{3, 20}};
    world.add_peep(who);
    const int traveller = world.peeps().back().number;
    const auto compartment = [&] {
        for (int i = 0; i < World::compartments("hotel_one"); ++i)
            if (world.sleeper(motel, i) == traveller) return i;
        return -1;
    };
    for (int i = 0; i < 1080 && compartment() < 0; ++i) world.step();
    check(compartment() >= 0, "it has a compartment");
    open(motel);
    at(111, 35, 0x77);
    if (compartment() > 0) check(hand.press(camera, world), "on to the guest");
    at(74, 28, 0x77);
    check(hand.hint(world) == "EjectOccupant", "the guest of the motel");
    shot("panel_motel");
    check(hand.press(camera, world), "out of the motel");
    for (int i = 0; i < 200 && world.peep(traveller)->job == Peep::Job::kUse; ++i) world.step();
    check(world.peep(traveller)->job != Peep::Job::kUse, "gone through the door");
}

// A slap only wakes: no mood goes with it, but no bed keeps its guest until the counter has run out. Neither mission 1
// nor the data of all missions name the tuning values, so they are the exe's: 60 a slap, 720 at the most.
RE_TEST_DATA(eject_slaps_the_sleeper) {
    const std::string dir = game_dir + "/app";
    MissionStart start = load_mission(dir, 1);
    start.portables.clear();
    for (const std::string type : {"berth", "hotel_one"}) {
        World world(dir, 1, start), undisturbed(dir, 1, start);
        int guest = 0;
        for (World* w : {&world, &undisturbed}) {
            const RoomPlacement bed =
                type == "berth"
                    ? RoomPlacement{"berth", 8, 5, Deck::kSub, 0, 5, 5, {{"door", 9, 9, 2}, {"bunk", 8, 5, 0}}}
                    : RoomPlacement{"hotel_one", 3, 22, Deck::kSub, 0};
            w->add_room(bed, room_footprint(bed));
            Guest who;
            who.race = "salt_hog", who.resident = false;
            who.needs.fill(kNeedMost), who.needs[kSleep] = 100;
            who.at = {{type == "berth" ? 9 : 3, type == "berth" ? 11 : 20}};
            w->add_peep(who);
            guest = w->peeps().back().number;
        }
        const size_t room = world.rooms().size() - 1;
        const auto asleep = [&](World& w) {
            const Peep& p = *w.peep(guest);
            return p.job == Peep::Job::kUse && p.target == static_cast<int>(room) && p.place >= 0 &&
                   p.busy > w.walk_in(p);
        };
        const auto both = [&] { world.step(), undisturbed.step(); };
        for (int i = 0; i < 1080 && !asleep(world); ++i) both();
        check(asleep(world) && asleep(undisturbed), "asleep in the " + type);
        for (int i = 0; i < 10; ++i) both();
        check(asleep(world) && !world.peep(guest)->slapped, "nobody has slapped it");

        const auto needs = world.peep(guest)->needs;
        check(world.wake(guest), "slapped");
        check(world.peep(guest)->slapped == 60, "the counter");
        check(world.peep(guest)->needs == needs, "and nothing of its mood");

        Bytes file;
        Archive out(file);
        world.archive(out);
        World loaded(dir, 1, start);
        Reader reader(file);
        Archive in(reader);
        loaded.archive(in);
        check(loaded.peep(guest)->slapped == 60, "a saved game keeps the counter");

        both();
        check(!asleep(world) && asleep(undisturbed), "it gets up, unlike one left alone");
        check(world.peep(guest)->slapped == 59, "one less a round");
        for (int i = 0; i < 59; ++i) both();
        check(!world.peep(guest)->slapped, "gone after 60 rounds");
        both();
        check(!world.peep(guest)->slapped, "and not below 0");

        // Back in bed while it still smarts, it is up again at once; afterwards it may stay.
        const auto tire = [&] {
            Peep& p = *world.peep(guest);
            p.needs.fill(kNeedMost), p.needs[kSleep] = 100, p.money = 10000;
            world.step();
        };
        for (int i = 0; i < 2000 && !asleep(world); ++i) tire();
        check(asleep(world), "back in bed");
        for (int i = 0; i < 20; ++i) check(world.wake(guest), "slapped again and again");
        world.step();
        check(world.peep(guest)->slapped == 720, "at most 720");
        int lay = 0;
        while (world.peep(guest)->slapped) {
            tire();
            lay = asleep(world) ? lay + 1 : 0;
            check(lay < 3, "no bed keeps it");
        }
        const auto rested = [&] { return asleep(world) && ++lay > 20; };
        lay = 0;
        for (int i = 0; i < 2000 && !rested(); ++i) tire();
        check(lay > 20, "then it sleeps");
    }
}

// The button on the panel of a laboratory opens the research chart; the pointer finds names, turns the wheel, drags the
// slider and closes it. What it shows is what the world knows.
RE_TEST_DATA(station_room_panels_lab_opens_the_tech_tree) {
    Window window("test", 640, 480, true);
    StationPlay play(game_dir + "/app", 1);
    World& world = play.world;
    play.set_layout(make_layout(640, 480, 0, true, false));
    play.clock = 0;
    play.keys = CameraInput();
    int tick = 0;
    const auto run = [&](int ticks) {
        for (const int end = tick + ticks; tick < end; ++tick) play.clock = (tick + 0.5) / 24, play.run(window);
        while (play.script.shown()) play.script.tick(world);  // VAL's words are not to stand in the way
        play.settle(*play.clock);
    };
    const auto shot = [&](const char* name) {
        if (!shots_folder()) return;
        Image picture(kSceneWidth, kSceneHeight);
        compose(play.view(*play.clock, true), picture);
        keep_shot(name, picture);
    };
    const auto at = [&](const Rect& r) { play.point(r.x + r.w / 2, r.y + r.h / 2); };
    run(48);

    const int x = world.span(Deck::kSub).first_cell() + 4;
    const RoomPlacement lab{
        "laboratory", x, 20, Deck::kSub, 0, 8, 5, {{"door", x + 5, 20, 0}, {"projector", x + 2, 22, 0}}};
    world.add_room(lab, room_footprint(lab));
    check(world.rooms().back().built(), "a built laboratory");
    const Camera start = play.camera;
    play.camera.position = {(x + 4.0f) * kCellSize, 16.0f * kCellSize, -1500};
    play.camera.pitch = 380;
    run(48);

    const auto seen = screen_of(play.seen(), {(x + 4.5f) * kCellSize, 22.5f * kCellSize, 0});
    check(seen.has_value(), "the laboratory is in the picture");
    play.point((*seen)[0], (*seen)[1]);
    play.cancel(), play.release_cancel();
    const auto button = play.hand.chart_button(world);
    check(button.has_value(), "its window has the button");
    check(!play.hand.price_buttons(world), "and no price");
    at(*button);
    check(play.hand.hint(world) == "ShowTechTree", "told under the pointer");
    shot("panel_laboratory");
    play.press(), play.release();
    TechTree& chart = play.chart;
    check(chart.is_open() && !play.hand.chart_button(world), "the chart in place of the window");

    // Mission 1 begins with the goods every mission knows.
    using State = TechTree::State;
    check(chart.state(world, "food_supply") == State::kKnown, "food is known");
    check(chart.state(world, "medical_supply") == State::kNext, "no way leads to medicine");
    check(chart.state(world, "workshop") == State::kStudied, "industrial goods lead to the factory first");
    check(chart.state(world, "scutter_level1") == State::kEmpty, "and only then to the scuzzer");
    if (shots_folder()) play.camera = start, run(48);  // as in tools/oracle/scenarios/chart.txt
    play.point(320, 240);
    shot("chart");
    const auto title = [&](const char* tech) {
        const auto box = chart.box(tech);
        check(box.has_value(), std::string("in view: ") + tech);
        at(*box);
        return chart.title(world);
    };
    check(title("food_supply") == play.hand.tech_title("food_supply"), "its name under the pointer");
    check(title("sick_bay").empty(), "no name for what nothing known leads to");
    world.discover("@medical_supply");
    check(title("sick_bay") == play.hand.tech_title("sick_bay"), "until it does");

    // The wheel and the slider go to the other end.
    check(!chart.box("casino"), "the last tree is further down");
    const int before = chart.box("litter")->y;
    play.wheel = -1;
    run(2);
    check(!chart.box("litter") || chart.box("litter")->y < before, "a notch down");
    play.point(320, 240);
    shot("chart_notch");
    at(chart.slider());
    play.press();
    play.point(chart.slider().x + 5, chart.slider().y + chart.slider().h + 40);
    play.release();
    check(chart.box("casino").has_value() && !chart.box("food_supply"), "dragged to the bottom");
    play.point(320, 240);
    shot("chart_bottom");
    check(chart.box("casino").has_value(), "it stays when the button is released");

    play.cancel(), play.release_cancel();
    check(!chart.is_open() && play.hand.idle(), "the right button closes it and nothing else happens");
}

// A bench stands in the corridor, is beamed up from there with a click and put down again; what cannot be beamed up is
// told so in the line at the bottom, and said (the exe, 0x4D65E0).
RE_TEST_DATA(station_furniture_stands_free_and_refuses) {
    const std::string dir = game_dir + "/app";
    MissionStart start = load_mission(dir, 1);
    start.portables.clear();
    World world(dir, 1, start);
    Hand hand(dir);
    MissionPanel panel(dir, "English");
    const RoomPlacement berth{"berth", 1, 5, Deck::kSub,
                              0,       5, 5, {{"door", 3, 9, 2}, {"bunk", 1, 5, 0}, {"bunk", 2, 5, 0}}};
    world.add_room(berth, room_footprint(berth));

    Camera camera;
    camera.position = {6.5f * kCellSize, 13.5f * kCellSize, -1500};
    camera.pitch = 380;
    const auto point = [&](float x, float y) {
        const auto at = screen_of(camera, {x * kCellSize, y * kCellSize, 0});
        check(at.has_value(), "in the picture");
        hand.point((*at)[0], (*at)[1]);
    };
    const auto click = [&](float x, float y) {
        point(x, y);
        return hand.press(camera, world);
    };
    const auto told = [&] {
        const std::vector<std::string> keys = hand.take_notices();
        for (const std::string& key : keys) panel.say(key);
        return keys;
    };
    using Keys = std::vector<std::string>;

    const size_t rooms = world.rooms().size();
    world.buffer.push_back({kBeamedPiece, "plaza_bench", 0, 0, Deck::kSub, 0});
    const Rect slot = Hand::slot(0);
    hand.point(slot.x + slot.w / 2, slot.y + slot.h / 2);
    hand.press(camera, world);
    check(hand.selected() == 0, "chosen");

    // Blue over the free floor, red over the berth.
    point(6.75f, 21.5f);
    std::optional<Ghost> held = hand.ghost(camera, world);
    check(held && held->fits && held->along == 3 && held->across == 1, "blue in the corridor");
    point(3.5f, 7.5f);
    held = hand.ghost(camera, world);
    check(held && !held->fits, "red on a room");
    check(!hand.press(camera, world) && world.buffer.size() == 1, "not there");
    point(6.75f, 21.5f);
    check(hand.press(camera, world) && world.buffer.empty() && world.rooms().size() == rooms + 1 &&
              world.rooms().back().at.type == "plaza_bench" && world.room_at(Deck::kSub, 5, 21) &&
              world.room_at(Deck::kSub, 7, 21) && !world.room_at(Deck::kSub, 8, 21),
          "put down in the corridor, its middle on the pointer's cell");
    check(told().empty(), "nothing is refused");

    // A click on it beams it up again.
    check(click(6.5f, 21.5f) && world.rooms().size() == rooms && world.buffer.size() == 1 &&
              world.buffer[0].content == "plaza_bench" && !world.room_at(Deck::kSub, 6, 21),
          "beamed up again");

    // A door stays: the message and its voice.
    check(!click(3.5f, 9.5f) && world.buffer.size() == 1 && world.rooms()[rooms - 1].at.fittings.size() == 3,
          "the door stays");
    check(told() == Keys{"general_Cannotbeamup"} && panel.noted() == "You cannot beam that up.", "and says so");
    const std::vector<std::string> sounds = panel.take_sounds();
    check(std::find(sounds.begin(), sounds.end(), "data/Speech/English/general/cannotbeamup.TFA") != sounds.end(),
          "with its voice");

    // With ten in the buffer it is another message.
    world.buffer.assign(kBufferSlots - 1, {"junk", "", 0, 0, Deck::kSub, 0});
    world.buffer.push_back({kBeamedPiece, "plaza_bench", 0, 0, Deck::kSub, 0});
    world.put_down(kBufferSlots - 1, Deck::kSub, 6, 21, 0);
    check(world.rooms().size() == rooms + 1 && world.buffer.size() == kBufferSlots - 1, "stands again");
    world.buffer.push_back({"junk", "", 0, 0, Deck::kSub, 0});
    check(!click(6.5f, 21.5f) && world.rooms().size() == rooms + 1, "no place in the buffer");
    check(told() == Keys{"general_Patternbufferfull"} && panel.noted() == "Your pattern buffer is full.", "full");
}

namespace {

// What StationScene::view makes of a scene, every triangle in its order: a picture can hide that two have changed
// places, this cannot.
struct Digest {
    size_t triangles = 0;
    uint64_t hash = 0xCBF29CE484222325u;  // FNV-1a

    void add(uint32_t bits) {
        for (int shift = 0; shift < 32; shift += 8) hash = (hash ^ (bits >> shift & 255)) * 0x100000001B3u;
    }
    void add(float value) {
        uint32_t bits;
        static_assert(sizeof bits == sizeof value);
        std::memcpy(&bits, &value, sizeof bits);
        add(bits);
    }
};

Digest digest(const std::vector<Triangle>& triangles) {
    Digest out;
    out.triangles = triangles.size();
    std::map<const Image*, uint32_t> textures;  // numbered as they come, an address is another one in every run
    for (const Triangle& t : triangles) {
        for (const RasterVertex& v : t.v) {
            for (const float value : {v.x, v.y, v.depth, v.q, v.u, v.v}) out.add(value);
            for (const float light : v.light) out.add(light);
        }
        out.add(textures.emplace(t.texture, static_cast<uint32_t>(textures.size())).first->second);
        out.add(static_cast<uint32_t>(t.blend) | static_cast<uint32_t>(t.deep) << 1);
    }
    return out;
}

// A world, its scene and a camera. Nothing in it reads the clock: the time is that of the world's round.
struct Staged {
    static constexpr float kShare = 0.6f;  // of the next round that has passed

    World world;
    StationScene scene;
    Deck deck;
    Camera camera;

    Staged(const std::string& dir, int mission, const MissionStart& start, Deck shown = Deck::kSub)
        : world(dir, mission, start), scene(dir, start), deck(shown) {
        world.lock(deck, false);
        world.energy.stored = 100000;
    }
    void add(const RoomPlacement& room) { world.add_room(room, room_footprint(room)); }
    void step(int rounds) {
        for (int i = 0; i < rounds; ++i) world.step();
    }
    double seconds() const { return (world.round() + kShare) / double{World::kRoundsPerSecond}; }
    // Looks down on a cell from so far off, with everything that happens in the world handed to the scene.
    void look_at(float x, float y, float far_off) {
        camera.position = {x * kCellSize, y * kCellSize + 0.7f * far_off, -far_off};
        camera.pitch = 300;
        std::vector<RoomPlacement> rooms;
        for (const Room& room : world.rooms()) rooms.push_back(room.at);
        scene.place(rooms, world.portables, world.litter(), world.span(deck), false, deck, world.span(deck));
        scene.work(recyclers(world, kShare));
        scene.treat(medidroids(world, kShare, deck));
        scene.sort(cargo_holds(world, kShare, deck));
        scene.unpack(crate_poses(world, kShare, deck));
        scene.occupy(occupancies(world, kShare, deck));
        scene.dance(discos(world, kShare, deck));
        scene.raise(rises(world, deck));
        scene.guard(security(world, kShare, deck));
        scene.steam(counter_steams(world, deck), static_cast<float>(world.round()) + kShare);
    }
    Digest seen(const std::vector<Ghost>& ghosts = {}, Aim* aim = nullptr) const {
        return digest(
            scene.view(camera, seconds(), true, ghosts, figures(world, kShare, deck), world.price_tags(), aim));
    }
};

Digest rooms_and_scuzzers(const std::string& dir) {
    Staged s(dir, 1, load_mission(dir, 1));
    s.add({"port", 8, 7, Deck::kSub, 0});
    s.add({"berth", 1, 6, Deck::kSub, 0, 5, 5, {{"door", 3, 6, 0}, {"bunk", 1, 9, 2}, {"bunk", 2, 9, 2}}});
    s.world.buffer.push_back({"scutter_crate", "1", 0, 0, Deck::kSub, 0});
    check(s.world.unpack(s.world.buffer.size() - 1, 8, 12, Deck::kSub, 0), "a scuzzer");
    s.world.drop_litter(Deck::kSub, 8, 14);
    s.step(300);
    s.look_at(8, 12, 2300);
    // The pointer rests on the port, with the green corners around it.
    Aim aim{410, 140, true, std::nullopt};
    const Digest out = s.seen({}, &aim);
    check(aim.thing.has_value(), "the pointer finds the port");
    return out;
}

Digest blueprints(const std::string& dir) {
    Staged s(dir, 1, load_mission(dir, 1));
    s.look_at(8, 8, 2300);
    const RoomPlacement port{"port", 8, 7, Deck::kSub, 0};
    RoomPlacement berth{"berth", 1, 5, Deck::kSub, 0, 5, 5};
    Ghost red{8, 7, 4, 4, false, Ghost::kPlan, port, {{8, 10}, {9, 10}}};
    red.arrows = 2 | 4;
    const Ghost confirmed{1, 5, 5, 5, true, Ghost::kConfirmed, berth};
    berth.fittings = {{"bunk", 3, 5, 0}};
    return s.seen({red, confirmed, {3, 5, 1, 2, true, Ghost::kPiece, berth}});
}

// One site before the work and one in each third of it, and a berth, whose furniture stays a blueprint.
Digest building_sites(const std::string& dir) {
    Staged s(dir, 1, load_mission(dir, 1));
    std::vector<RoomPlacement> rooms{
        {"port", 1, 2, Deck::kSub, 0},
        {"port", 6, 2, Deck::kSub, 0},
        {"port", 11, 2, Deck::kSub, 0},
        {"port", 1, 7, Deck::kSub, 0},
        {"berth", 6, 7, Deck::kSub, 0, 5, 5, {{"door", 8, 7, 0}, {"bunk", 6, 10, 2}, {"bunk", 7, 10, 2}}}};
    for (RoomPlacement& room : rooms) room.stage = 0;
    s.look_at(8, 7, 2500);
    s.scene.place(rooms, {}, {});
    s.scene.raise({{1, 2, 0}, {6, 2, 0.16f}, {11, 2, 0.5f}, {1, 7, 0.85f}, {6, 7, 0.5f}});
    return s.seen();
}

Digest open_crate(const std::string& dir) {
    Staged s(dir, 1, load_mission(dir, 1));
    s.world.add_portable({"hard_plan_crate", "port", 8, 10, Deck::kSub, 0});
    s.step(60);
    s.world.hold_open(&s.world.portables.back());
    s.step(6);
    check(s.world.crate_shows().size() == 1, "the crate is open");
    s.look_at(8, 10, 900);
    return s.seen();
}

Digest beamed_in(const std::string& dir) {
    Staged s(dir, 1, load_mission(dir, 1));
    s.step(60);
    s.world.add_portable({"hard_plan_crate", "port", 8, 10, Deck::kSub, 0});
    s.step(4);
    s.look_at(8, 10, 900);
    return s.seen();
}

// Every plant on the land, one withering and one to be harvested, a temple with half its stones that comes down in the
// wrath of Zedem, and meteors.
Digest bio_deck(const std::string& dir) {
    Staged s(dir, 1, load_mission(dir, 1), Deck::kBio);
    s.scene.ground(&s.world.land());
    s.add({"temple", 2, 14, Deck::kBio, 0});
    const auto on_land = [&](float x, float y) {
        return Vec3{x * kCellSize, y * kCellSize, -ground_height(s.world.land(), x * kCellSize, y * kCellSize)};
    };
    s.look_at(8, 16, 4000);
    std::vector<PlantPose> plants;
    for (int type = 0; type < kPlantTypes; ++type) {
        const int column = type % 7, row = type / 7;
        PlantPose p;
        p.at = on_land(1.5f + 2 * column, 4.5f + 3 * row);
        p.type = type, p.size = 0.7f, p.heading = 300 * type, p.grown = 0.4f;
        p.state = type == 4 ? 1.5f : 0.0f, p.harvest = type == 8;
        plants.push_back(p);
    }
    s.scene.plant(plants);
    Temple temple;
    temple.stones = 0x3F, temple.height[5] = 200, temple.descent = 300;
    temple.wrath = 100, temple.wrath_height = 900, temple.wrath_at = {8, 20};
    s.scene.shrine(temple);
    Vec3 falling = on_land(12, 10);
    falling.z -= 1500;
    s.scene.sky({{{falling, 20, 5}}, {{on_land(4, 12), 2.5f, 6}}, {{on_land(10, 13), 6, 7}}});
    return s.seen();
}

void add_guests(World& world) {
    for (const char* race : {"salt_hog", "grey", "gor", "siren", "targ", "karmarama"}) {
        Guest who;
        who.race = race;
        who.needs.fill(kNeedMost);
        who.needs[kFun] = 100, who.needs[kDrunkness] = 0;
        who.at = {{world.span(Deck::kSub).first_cell() + 14, 20}};
        world.add_peep(who);
    }
}

// The cocktail bar with its pianist, the rough bar with the steam over its counter, and their guests.
Digest bars(const std::string& dir) {
    Staged s(dir, 7, load_mission(dir, 7), Deck::kMid);
    const int x = s.world.span(Deck::kMid).first_cell() + 3;
    int y = 4;
    for (const std::string type : {"cocktail_bar", "rough_bar"}) {
        s.add({type,
               x,
               y,
               Deck::kMid,
               0,
               10,
               8,
               {{"door", x + 4, y + 7, 2}, {type + "_bar", x + 3, y + 4, 0}, {type + "_table", x + 8, y + 3, 0}}});
        y += 10;
    }
    add_guests(s.world);
    const auto seated = [&] {
        const auto& peeps = s.world.peeps();
        return std::any_of(peeps.begin(), peeps.end(),
                           [&](const Peep& p) { return p.job == Peep::Job::kUse && s.world.seated(p); });
    };
    for (int i = 0; i < 3000 && !seated(); ++i) s.step(1);
    check(seated() && counter_steams(s.world, Deck::kMid).size() == 1, "a guest drinks, a counter steams");
    s.look_at(static_cast<float>(x) + 5, 12, 3000);
    return s.seen();
}

Digest disco(const std::string& dir) {
    Staged s(dir, 7, load_mission(dir, 7), Deck::kMid);
    const int x = s.world.span(Deck::kMid).first_cell() + 4;
    s.add({"disco", x, 8, Deck::kMid, 0, 8, 8, {{"door", x + 3, 15, 2}}});
    add_guests(s.world);
    const auto dancing = [&] {
        const auto& peeps = s.world.peeps();
        return std::any_of(peeps.begin(), peeps.end(),
                           [&](const Peep& p) { return p.job == Peep::Job::kUse && s.world.dancing(p); });
    };
    for (int i = 0; i < 3000 && !dancing(); ++i) s.step(1);
    check(dancing() && discos(s.world, 0, Deck::kMid).at(0).playing, "somebody dances under the lights");
    s.look_at(static_cast<float>(x) + 4, 12, 2300);
    return s.seen();
}

// The rooms with parts that move and the light effects, each in a pose of its own: no game has them all at one moment.
Digest every_pose(const std::string& dir) {
    Staged s(dir, 1, load_mission(dir, 1));
    s.look_at(14, 14, 4500);
    const std::vector<RoomPlacement> rooms{
        {"cargo_bay", 4, 0, Deck::kSub, 0},
        {"hotel_one", 9, 3, Deck::kSub, 0},
        {"hotel_two", 13, 3, Deck::kSub, 0},
        {"hotel_three", 18, 3, Deck::kSub, 0},
        {"viewing_gallery", 24, 0, Deck::kSub, 0},
        {"lavotron", 1, 8, Deck::kSub, 0},
        {"sick_bay", 4, 8, Deck::kSub, 0, 5, 5, {{"door", 6, 12, 2}, {"health_charts", 6, 9, 0}}},
        {"brig", 10, 11, Deck::kSub, 0, 6, 6, {{"cell", 11, 12, 0}, {"cell", 13, 12, 0}}},
        {"recycler", 1, 15, Deck::kSub, 0},
        {"collector", 19, 14, Deck::kSub, 1}};
    // Two segments, the bulkhead between them half open.
    s.scene.place(rooms, {}, {}, Span{0, 2, 1, 900});
    s.scene.occupy({{9, 3, 1, 0.3f}, {13, 3, 2, 0.5f}, {18, 3, 5, 0.7f}, {1, 8, 1, 0}, {24, 0, 0, 440}});
    HoldPose hold;
    hold.x = 4, hold.y = 0, hold.droid = {46, -200, -100}, hold.turn = 300, hold.barrier = 200, hold.reach = 40;
    hold.carried = "junk_crate", hold.handed = "scutter_crate";
    s.scene.sort({hold});
    MedidroidPose droid;
    droid.x = 6, droid.y = 9, droid.at = {1650, 2500, -300}, droid.left = 150;
    droid.patient = {1650, 2800, 0}, droid.height = 300, droid.radius = 60;
    s.scene.treat({droid});
    RecyclerPose arm;
    arm.x = 1, arm.y = 15, arm.units = 200, arm.doors = {63, 30, 0, 0}, arm.angles = arm.aimed = {300, 100, 50};
    arm.glow = 0.9f, arm.collector = room_position(rooms.back()), arm.since = 5;
    s.scene.work({arm});
    SecurityPose police;
    police.cells = {{rooms[7].fittings[0], 0.4f, ""}, {rooms[7].fittings[1], 0, "mugshot03"}};
    police.fields = {{10, 11, 6, 6}};
    police.shots = {{{2000, 4800, -200}, {3000, 4900, -200}, 1.5f, 0.8f, 1}};
    police.blasts = {{{3000, 4900, 0}, 4}};
    police.razed = {{{4600, 5000, 0}, 500, 5}};
    police.forced = {{0, 400, 20.6f}};
    s.scene.guard(police);
    AnalyserPose analyser;
    analyser.x = 17, analyser.y = 12, analyser.bright = 1, analyser.round = 40, analyser.since = 5;
    analyser.until = 40, analyser.name = "PORT", analyser.found = 0.5f;
    s.scene.analyse({analyser});
    s.scene.range({{{2300, 4700, 0}, 900, {0.2f, 0.9f, 0.2f}}});

    std::vector<Figure> all;
    for (int model = 0; model < Figure::kModels; ++model) {
        const int column = model % 9, row = model / 9;
        Figure f;
        f.model = static_cast<Figure::Model>(model);
        f.position = {(9.5f + 1.2f * column) * kCellSize, (19.5f + 2 * row) * kCellSize, 0};
        f.heading = 200 * model;
        all.push_back(f);
    }
    all[Figure::kScuzzer].crate = "scutter_crate";
    all[Figure::kSaltHog].disease = 3, all[Figure::kSaltHog].strength = 0.8f;
    all[Figure::kGrey].burst = 4;
    all[Figure::kTarg].suck = 400, all[Figure::kTarg].ride = Figure::kArrivesDown;
    all[Figure::kZedem].marked = 400, all[Figure::kZedem].restless = 0.5f;
    all[Figure::kGor].badge = 400, all[Figure::kGor].side = 1;
    all[Figure::kSiren].since = 0.4f;
    all[Figure::kTurakken].beat = 0.3f;
    all[Figure::kPianist].take = "play";
    all[Figure::kColumn].take = "fire", all[Figure::kColumn].since = 0.2f;
    return digest(s.scene.view(s.camera, 137.92, true, {}, all, {{-500, 6.5f, 14, 820}, {500, 9.5f, 14, 815}}));
}

}  // namespace

// For a change that must not move a triangle: tools/same_shots.py compares the file of before and after. No digest is
// kept here, another compiler rounds in another way.
RE_TEST_DATA(station_scene_digest) {
    constexpr struct {
        const char* name;
        Digest (*make)(const std::string& dir);
    } kScenes[] = {{"rooms_and_scuzzers", rooms_and_scuzzers},
                   {"blueprints", blueprints},
                   {"building_sites", building_sites},
                   {"open_crate", open_crate},
                   {"beamed_in", beamed_in},
                   {"bio_deck", bio_deck},
                   {"bars", bars},
                   {"disco", disco},
                   {"every_pose", every_pose}};
    std::string lines;
    for (const auto& scene : kScenes) {
        const Digest first = scene.make(game_dir + "/app"), again = scene.make(game_dir + "/app");
        check(first.triangles > 1000, std::string(scene.name) + " has triangles");
        check(first.triangles == again.triangles && first.hash == again.hash,
              std::string(scene.name) + " is the same twice");
        char line[100];
        std::snprintf(line, sizeof line, "%-20s %7u %016llx\n", scene.name, static_cast<unsigned>(first.triangles),
                      static_cast<unsigned long long>(first.hash));
        lines += line;
    }
    if (const char* folder = shots_folder()) {
        std::ofstream file(std::string(folder) + "/scene_digest.txt", std::ios::binary);
        file << lines;
        check(file.good(), "write scene_digest.txt");
    }
}
