#include "station_play.h"

#include <algorithm>

namespace startopia {
namespace {

// ponytail: the original glides to cam_pos when the script has spoken three times; until the script runs it does so
// after this many ticks, unless the player has moved the camera.
constexpr int kOpeningTicks = 30 * Camera::kTicksPerSecond;

bool held(int key) {
    return GetKeyState(key) < 0;
}

}  // namespace

StationPlay::StationPlay(const std::string& game_dir, int mission, bool outside)
    : start(load_mission(game_dir, mission)),
      world(game_dir, mission, start),
      scene(game_dir, start, GetTickCount()),
      hand(game_dir) {
    if (outside) {
        exterior = std::make_unique<Exterior>(game_dir, start);
        camera.go_outside();
        start.cam_pos.reset();  // a point of the sub deck
    }
    before_ = shown_ = camera;
}

long long StationPlay::counter() {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return now.QuadPart;
}

double StationPlay::seconds() const {
    LARGE_INTEGER rate;
    QueryPerformanceFrequency(&rate);
    return static_cast<double>(counter() - since_) / static_cast<double>(rate.QuadPart);
}

std::vector<Triangle> StationPlay::view(double seconds, bool opening) {
    // One tick behind the clock: the camera of the tick before and the one now, the share of the way by the time.
    shown_ = Camera::between(before_, camera,
                             static_cast<float>(std::max(
                                 0.0, std::min(1.0, seconds * Camera::kTicksPerSecond - static_cast<double>(ticks_)))));
    if (exterior) return exterior->view(shown_, seconds);
    const double into = seconds * World::kRoundsPerSecond - world.round();
    std::vector<Triangle> out = scene.view(shown_, seconds, opening, hand.ghost(shown_, world),
                                           figures(world, static_cast<float>(std::max(0.0, std::min(1.0, into)))));
    hand.draw(world, out);
    return out;
}

void StationPlay::press() {
    if (!exterior && hand.press(shown_, world, opened())) redraw();
}

void StationPlay::cancel() {
    const bool planned = hand.draft().has_value();
    hand.cancel();
    if (planned) redraw();
}

void StationPlay::redraw() {
    drawn_ = world.revision();
    scene.place(hand.rooms(world), world.portables, world.litter());
}

void StationPlay::key(char c) {
    if (c == 'r') hand.rotate();
    if (c == 'u') hand.unpack(world);
}

CameraInput StationPlay::read(HWND hwnd, const re::ViewRect& view) {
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
        if (looking_ && view.w > 0 && view.h > 0) {
            in.look_x = static_cast<float>(p.x - anchor_.x) * kSceneWidth / view.w;
            in.look_y = static_cast<float>(p.y - anchor_.y) * kSceneHeight / view.h;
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
    if (PtInRect(&client, p) && view.w > 0 && view.h > 0) {
        // In pixels of the 640x480 picture only the outermost ones scroll, as in the original.
        const int x = (p.x - view.x) * kSceneWidth / view.w, y = (p.y - view.y) * kSceneHeight / view.h;
        in.left = in.left || x <= 1;
        in.right = in.right || x >= kSceneWidth - 1;
        in.forward = in.forward || y <= 1;
        in.back = in.back || y >= kSceneHeight - 1;
    }
    return in;
}

bool StationPlay::opened() const {
    return ticks_ >= kOpeningTicks;
}

void StationPlay::run(HWND hwnd, const re::ViewRect& view) {
    const double now = seconds();
    // As the original: it catches up with the clock, at most ten rounds per picture.
    const long long rounds = static_cast<long long>(now * World::kRoundsPerSecond);
    for (int n = 0; n < 10 && world.round() < rounds; ++n) world.step();
    // What the scuzzers did.
    if (world.revision() != drawn_) redraw();
    const long long due = static_cast<long long>(now * Camera::kTicksPerSecond);
    // After a stall the camera does not race.
    ticks_ = std::max(ticks_, due - 10);
    for (; ticks_ < due; ++ticks_) {
        before_ = camera;
        const CameraInput in = read(hwnd, view);
        touched_ = touched_ || in.forward || in.back || in.left || in.right || in.up || in.down || in.wheel ||
                   in.look_x != 0 || in.look_y != 0;
        if (ticks_ == kOpeningTicks && !touched_ && start.cam_pos) camera.glide_to(*start.cam_pos);
        camera.tick(in);
    }
}

}  // namespace startopia
