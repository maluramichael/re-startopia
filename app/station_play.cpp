#include "station_play.h"

#include <algorithm>

#include "core/bytes.h"
#include "formats/text.h"
#include "formats/tga.h"
#include "world/projection.h"

namespace startopia {
namespace {

// The pause menu of the original: four wide buttons under each other (FrontEnd.txt, section Pause).
constexpr int kPauseButtons = 4;
constexpr Rect kPauseButton[kPauseButtons] = {
    {217, 130, 219, 29}, {217, 165, 219, 29}, {217, 200, 219, 29}, {217, 235, 219, 29}};
constexpr const char* kPauseKeys[kPauseButtons] = {"ReplayMission", "ExitMission", "ExitGame", "Back"};
constexpr int kFontCell = 12;

bool held(int key) {
    return GetKeyState(key) < 0;
}

MissionStart without_crates(MissionStart start) {
    start.portables.clear();
    return start;
}

}  // namespace

StationPlay::StationPlay(const std::string& game_dir, int mission, bool outside, const std::string& language)
    : start(without_crates(load_mission(game_dir, mission))),
      world(game_dir, mission, start),
      script(game_dir, mission),
      scene(game_dir, start, GetTickCount()),
      hand(game_dir, language),
      panel(game_dir, language) {
    if (outside) {
        exterior = std::make_unique<Exterior>(game_dir, start);
        camera.go_outside();
    }
    before_ = shown_ = camera;
    font_ = Font(decode_tga(read_file(game_dir + "/data/JohnTestFont1.tga")), kFontCell);
    for (const TextLine& line : parse_text(read_file(game_dir + "/text/" + language + "/FrontEnd.txt")))
        for (int i = 0; i < kPauseButtons; ++i)
            if (line.section == "Pause" && line.key == kPauseKeys[i]) pause_text_[i] = line.value;
    // Half dark over the whole picture (colours premultiplied by alpha).
    dim_ = Image(1, 1);
    dim_.at(0, 0) = 0x80000000u;
    cursor_ = decode_tga(read_file(game_dir + "/data/cursors/mouse.tga"));
}

long long StationPlay::counter() {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return now.QuadPart;
}

double StationPlay::seconds() const {
    if (clock) return *clock;
    LARGE_INTEGER rate;
    QueryPerformanceFrequency(&rate);
    return static_cast<double>((paused_ ? paused_ : counter()) - since_) / static_cast<double>(rate.QuadPart);
}

void StationPlay::release_clock() {
    keys.reset();
    if (!clock) return;
    LARGE_INTEGER rate;
    QueryPerformanceFrequency(&rate);
    since_ = counter() - static_cast<long long>(*clock * static_cast<double>(rate.QuadPart));
    clock.reset();
}

void StationPlay::escape() {
    if (paused_) {
        since_ += counter() - paused_;
        paused_ = 0;
    } else {
        paused_ = counter();
        wheel = 0;
    }
}

const Image& StationPlay::pause_button(int index, bool pointed) {
    Image& image = pause_pictures_[index * 2 + pointed];
    if (!image.px.empty()) return image;
    const Rect& r = kPauseButton[index];
    image = Image(r.w, r.h);
    for (int y = 0; y < r.h; ++y)
        for (int x = 0; x < r.w; ++x) {
            const bool edge = x == 0 || y == 0 || x == r.w - 1 || y == r.h - 1;
            image.at(x, y) = !edge ? 0xFF182028u : pointed ? 0xFFF0C040u : 0xFF607080u;
        }
    const std::string& label = pause_text_[index];
    font_.draw(image, label, (r.w - font_.width(label)) / 2, (r.h - kFontCell) / 2, 0xFFFFFF);
    return image;
}

Rect StationPlay::pause_rect(int index) const {
    Rect r = kPauseButton[index];
    r.x += (layout_.ui_width - kScreenWidth) / 2, r.y += (layout_.ui_height - kScreenHeight) / 2;
    return r;
}

void StationPlay::draw_pause(std::vector<Layer>& out) {
    out.push_back({&dim_, {0, 0, layout_.width, layout_.height}});
    for (int i = 0; i < kPauseButtons; ++i) {
        const Rect r = pause_rect(i);
        const bool over = r.contains(layout_.ui_x(mouse_x_), layout_.ui_y(mouse_y_));
        out.push_back({&pause_button(i, over), layout_.place(r)});
    }
}

void StationPlay::settle(double seconds) {
    // One tick behind the clock: the camera of the tick before and the one now, the share of the way by the time.
    shown_ = Camera::between(before_, camera,
                             static_cast<float>(std::max(
                                 0.0, std::min(1.0, seconds * Camera::kTicksPerSecond - static_cast<double>(ticks_)))));
    panel.update(script, seconds);
}

Frame StationPlay::view(double seconds, bool opening) {
    settle(seconds);
    Frame out;
    out.scale = layout_.scale, out.x = layout_.x, out.y = layout_.y;
    if (exterior) {
        out.triangles = exterior->view(shown_, seconds);
    } else {
        const double into = seconds * World::kRoundsPerSecond - world.round();
        out.triangles = scene.view(shown_, seconds, opening, hand.ghost(shown_, world),
                                   figures(world, static_cast<float>(std::max(0.0, std::min(1.0, into)))));
        if (!panel.end_shown()) hand.draw(world, out.layers);
    }
    panel.draw(world, script, out.layers);
    if (paused_) draw_pause(out.layers);
    if (pointed_) {
        const re::ViewRect at = layout_.place({0, 0, cursor_.w, cursor_.h});
        out.layers.push_back({&cursor_, {mouse_x_, mouse_y_, at.w, at.h}});
    }
    return out;
}

void StationPlay::press() {
    if (paused_) {
        for (int i = 0; i < kPauseButtons; ++i)
            if (pause_rect(i).contains(layout_.ui_x(mouse_x_), layout_.ui_y(mouse_y_))) {
                if (i == 0) choice_ = Choice::kRestart;
                if (i == 1) choice_ = Choice::kQuitMission;
                if (i == 2) choice_ = Choice::kQuitGame;
                if (i == 3) escape();
            }
        return;
    }
    const int x = layout_.ui_x(mouse_x_), y = layout_.ui_y(mouse_y_);
    if (panel.press(world, script, x, y)) {
        const MissionPanel::End end = panel.take_end();
        if (end == MissionPanel::End::kNextLevel) choice_ = Choice::kNextMission;
        if (end == MissionPanel::End::kReplay) choice_ = Choice::kRestart;
        if (end == MissionPanel::End::kQuit) choice_ = Choice::kQuitMission;
        redraw();
        return;
    }
    if (!exterior && hand.press(shown_, world)) redraw();
}

void StationPlay::cancel() {
    if (paused_ || panel.cancel(script)) return;
    const bool planned = hand.draft().has_value();
    hand.cancel(world);
    if (planned) redraw();
}

void StationPlay::redraw() {
    drawn_ = world.revision();
    scene.place(hand.rooms(world), world.portables, world.litter(), world.segments());
    camera.max_x = world.wide() * kCellSize - 356;
}

void StationPlay::key(char c) {
    if (paused_) return;
    if (c == 'r') hand.rotate();
    if (c == 'u') hand.unpack(world);
}

CameraInput StationPlay::read(HWND hwnd) {
    if (keys) return *keys;
    CameraInput in;
    in.wheel = wheel;
    wheel = 0;
    if (GetForegroundWindow() != hwnd) {
        looking_ = false;
        return in;
    }
    in.forward = held(VK_UP);
    in.back = held(VK_DOWN);
    in.left = held(VK_LEFT);
    in.right = held(VK_RIGHT);
    in.up = held(VK_INSERT);
    in.down = held(VK_DELETE);

    POINT p = {};
    GetCursorPos(&p);
    if (held(VK_RCONTROL) || held(VK_MBUTTON)) {
        // The pointer stays where it was; its travel turns the view.
        if (looking_) {
            in.look_x = static_cast<float>(p.x - anchor_.x) / layout_.scale;
            in.look_y = static_cast<float>(p.y - anchor_.y) / layout_.scale;
            SetCursorPos(anchor_.x, anchor_.y);
        } else {
            anchor_ = p;
        }
        looking_ = true;
        return in;
    }
    looking_ = false;
    RECT client = {};
    GetClientRect(hwnd, &client);
    ScreenToClient(hwnd, &p);
    if (PtInRect(&client, p)) {
        // Only the outermost pixels of the original's 640x480 scroll; here those of the window, one design pixel wide.
        const float edge = layout_.scale;
        in.left = in.left || p.x < 2 * edge;
        in.right = in.right || p.x >= client.right - edge;
        in.forward = in.forward || p.y < 2 * edge;
        in.back = in.back || p.y >= client.bottom - edge;
    }
    return in;
}

void StationPlay::run(HWND hwnd) {
    if (paused_) return;
    const double now = seconds();
    // As the original: it catches up with the clock, at most ten rounds per picture.
    const long long rounds = static_cast<long long>(now * World::kRoundsPerSecond);
    for (int n = 0; n < 10 && world.round() < rounds; ++n) world.step(), script.step(world);
    const std::optional<std::array<int, 5>> look = script.take_camera();
    if (look && !exterior) camera.glide_to(*look);  // a point of the sub deck
    // What the scuzzers did.
    if (world.revision() != drawn_) redraw();
    const long long due = static_cast<long long>(now * Camera::kTicksPerSecond);
    // After a stall the camera does not race.
    ticks_ = std::max(ticks_, due - 10);
    for (; ticks_ < due; ++ticks_) {
        before_ = camera;
        camera.tick(read(hwnd));
    }
}

}  // namespace startopia
