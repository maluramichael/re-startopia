#include "station_play.h"

#include <algorithm>

#include "core/bytes.h"
#include "formats/text.h"
#include "formats/tga.h"
#include "world/projection.h"

namespace startopia {
namespace {

// ponytail: the original glides to cam_pos when the script has spoken three times; until the script runs it does so
// after this many ticks, unless the player has moved the camera.
constexpr int kOpeningTicks = 30 * Camera::kTicksPerSecond;

// The pause menu of the original: four wide buttons under each other (FrontEnd.txt, section Pause).
constexpr int kPauseButtons = 4;
constexpr Rect kPauseButton[kPauseButtons] = {
    {217, 130, 219, 29}, {217, 165, 219, 29}, {217, 200, 219, 29}, {217, 235, 219, 29}};
constexpr const char* kPauseKeys[kPauseButtons] = {"ReplayMission", "ExitMission", "ExitGame", "Back"};
constexpr int kFontCell = 12;

bool held(int key) {
    return GetKeyState(key) < 0;
}

}  // namespace

StationPlay::StationPlay(const std::string& game_dir, int mission, bool outside, const std::string& language)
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
    font_ = Font(decode_tga(read_file(game_dir + "/data/JohnTestFont1.tga")), kFontCell);
    for (const TextLine& line : parse_text(read_file(game_dir + "/text/" + language + "/FrontEnd.txt")))
        for (int i = 0; i < kPauseButtons; ++i)
            if (line.section == "Pause" && line.key == kPauseKeys[i]) pause_text_[i] = line.value;
    // Half dark over the whole picture (colours premultiplied by alpha).
    dim_ = Image(1, 1);
    dim_.at(0, 0) = 0x80000000u;
}

long long StationPlay::counter() {
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return now.QuadPart;
}

double StationPlay::seconds() const {
    LARGE_INTEGER rate;
    QueryPerformanceFrequency(&rate);
    return static_cast<double>((paused_ ? paused_ : counter()) - since_) / static_cast<double>(rate.QuadPart);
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

void StationPlay::draw_pause(std::vector<Triangle>& out) {
    // Flat and in front of everything.
    const auto add = [&](const Rect& r, const Image& image) {
        RasterVertex c[4];
        for (int i = 0; i < 4; ++i) {
            const int cx = i == 1 || i == 2, cy = i >= 2;
            c[i] = {static_cast<float>(r.x + cx * r.w),
                    static_cast<float>(r.y + cy * r.h),
                    1 / kNear,
                    1 / kNear,
                    static_cast<float>(cx),
                    static_cast<float>(cy),
                    {1, 1, 1}};
        }
        out.push_back({{c[0], c[1], c[2]}, &image, true});
        out.push_back({{c[0], c[2], c[3]}, &image, true});
    };
    add({0, 0, kSceneWidth, kSceneHeight}, dim_);
    for (int i = 0; i < kPauseButtons; ++i) add(kPauseButton[i], pause_button(i, kPauseButton[i].contains(x_, y_)));
}

std::vector<Triangle> StationPlay::view(double seconds, bool opening) {
    // One tick behind the clock: the camera of the tick before and the one now, the share of the way by the time.
    shown_ = Camera::between(before_, camera,
                             static_cast<float>(std::max(
                                 0.0, std::min(1.0, seconds * Camera::kTicksPerSecond - static_cast<double>(ticks_)))));
    if (exterior) {
        std::vector<Triangle> outside = exterior->view(shown_, seconds);
        if (paused_) draw_pause(outside);
        return outside;
    }
    const double into = seconds * World::kRoundsPerSecond - world.round();
    std::vector<Triangle> out = scene.view(shown_, seconds, opening, hand.ghost(shown_, world),
                                           figures(world, static_cast<float>(std::max(0.0, std::min(1.0, into)))));
    hand.draw(world, out);
    if (paused_) draw_pause(out);
    return out;
}

void StationPlay::press() {
    if (paused_) {
        for (int i = 0; i < kPauseButtons; ++i)
            if (kPauseButton[i].contains(x_, y_)) {
                if (i == 0) choice_ = Choice::kRestart;
                if (i == 1) choice_ = Choice::kQuitMission;
                if (i == 2) choice_ = Choice::kQuitGame;
                if (i == 3) escape();
            }
        return;
    }
    if (!exterior && hand.press(shown_, world, opened())) redraw();
}

void StationPlay::cancel() {
    if (paused_) return;
    const bool planned = hand.draft().has_value();
    hand.cancel();
    if (planned) redraw();
}

void StationPlay::redraw() {
    drawn_ = world.revision();
    scene.place(hand.rooms(world), world.portables, world.litter());
}

void StationPlay::key(char c) {
    if (paused_) return;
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
    if (paused_) return;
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
