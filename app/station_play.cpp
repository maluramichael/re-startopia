#include "station_play.h"

#include <algorithm>

#include <re/log.h>

#include "core/bytes.h"
#include "formats/text.h"
#include "formats/tga.h"
#include "world/projection.h"
#include "world/save.h"

namespace startopia {
namespace {

// The pause menu of the original: wide buttons under each other (FrontEnd.txt, section Pause).
enum PauseButton { kSaveGame, kLoadGame, kReplayMission, kExitMission, kExitGame, kBack, kPauseButtons };
constexpr Rect kPauseButton[kPauseButtons] = {{217, 130, 219, 29}, {217, 165, 219, 29}, {217, 200, 219, 29},
                                              {217, 235, 219, 29}, {217, 270, 219, 29}, {217, 305, 219, 29}};
constexpr const char* kPauseKeys[kPauseButtons] = {"SaveGame",    "LoadGame", "ReplayMission",
                                                   "ExitMission", "ExitGame", "Back"};
constexpr int kFontCell = 12;
// The original's TOOLTIP_DELAY.
constexpr double kTooltipSeconds = 0.5;

MissionStart without_crates(MissionStart start) {
    start.portables.clear();
    return start;
}

}  // namespace

StationPlay::StationPlay(const std::string& game_dir, int number, bool outside, const std::string& language,
                         std::optional<uint32_t> seed)
    : mission(number),
      level_seed(seed.value_or(static_cast<uint32_t>(clock_now() / 1000000))),
      start(without_crates(load_mission(game_dir, number))),
      world(game_dir, number, start),
      script(game_dir, number),
      scene(game_dir, start, level_seed),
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

void StationPlay::archive(Archive& a) {
    world.archive(a);
    script.archive(a);
    panel.archive(a);
    camera.archive(a);
    double now = seconds();
    a(now, ticks_);
    if (!a.loading()) return;
    since_ = clock_now() - static_cast<long long>(now * kClockRate);
    before_ = shown_ = camera;
    redraw();
}

Bytes StationPlay::save() {
    Bytes state;
    Archive a(state);
    archive(a);
    return seal_save({mission, level_seed}, state);
}

std::unique_ptr<StationPlay> StationPlay::load(const std::string& game_dir, const Bytes& file,
                                               const std::string& language) {
    Bytes state;
    const SaveHeader header = open_save(file, state);
    auto play = std::make_unique<StationPlay>(game_dir, header.mission, false, language, header.level_seed);
    Reader in(state);
    Archive a(in);
    play->archive(a);
    if (!in.done()) a.fail("longer than its state");
    return play;
}

double StationPlay::seconds() const {
    if (clock) return *clock;
    return static_cast<double>((paused_ ? paused_ : clock_now()) - since_) / kClockRate;
}

void StationPlay::release_clock() {
    keys.reset();
    if (!clock) return;
    since_ = clock_now() - static_cast<long long>(*clock * kClockRate);
    clock.reset();
}

void StationPlay::escape() {
    if (paused_) {
        since_ += clock_now() - paused_;
        paused_ = 0;
    } else {
        paused_ = clock_now();
        wheel = 0;
    }
}

bool StationPlay::offered(int index) const {
    return index == kSaveGame ? can_save_ : index == kLoadGame ? can_load_ : true;
}

const Image& StationPlay::pause_button(int index, bool pointed) {
    const bool usable = offered(index);
    pointed = pointed && usable;
    Image& image = pause_pictures_[index * 3 + (pointed ? 1 : usable ? 0 : 2)];
    if (!image.px.empty()) return image;
    const Rect& r = kPauseButton[index];
    image = Image(r.w, r.h);
    for (int y = 0; y < r.h; ++y)
        for (int x = 0; x < r.w; ++x) {
            const bool edge = x == 0 || y == 0 || x == r.w - 1 || y == r.h - 1;
            image.at(x, y) = !edge ? 0xFF182028u : pointed ? 0xFFF0C040u : 0xFF607080u;
        }
    const std::string& label = pause_text_[index];
    font_.draw(image, label, (r.w - font_.width(label)) / 2, (r.h - kFontCell) / 2, usable ? 0xFFFFFF : 0x607080);
    return image;
}

Rect StationPlay::pause_rect(int index) const {
    Rect r = kPauseButton[index];
    r.x += (layout_.ui_width - kScreenWidth) / 2, r.y += (layout_.ui_height - kScreenHeight) / 2;
    return r;
}

bool StationPlay::over_interface(const std::vector<Layer>& layers) const {
    return std::any_of(layers.begin(), layers.end(), [&](const Layer& layer) {
        const re::ViewRect& r = layer.dst;
        const int x = mouse_x_ - r.x, y = mouse_y_ - r.y;
        return x >= 0 && y >= 0 && x < r.w && y < r.h &&
               layer.image->at(x * layer.image->w / r.w, y * layer.image->h / r.h) >> 24 > 1;
    });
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
    if (!exterior && !panel.end_shown()) hand.draw(world, out.layers);
    panel.draw(world, script, out.layers);
    if (exterior) {
        out.triangles = exterior->view(shown_, seconds);
    } else {
        const double into = seconds * World::kRoundsPerSecond - world.round();
        scene.slide(world.bulkhead());
        const std::optional<Ghost> ghost = hand.ghost(shown_, world);
        // Label and marks are for the pointer over the station, not over a panel or a blueprint.
        std::optional<Aim> aim;
        if (pointed_ && !paused_ && !ghost && !over_interface(out.layers))
            aim = Aim{static_cast<float>(layout_.scene_x(mouse_x_)), static_cast<float>(layout_.scene_y(mouse_y_)), true,
                      std::nullopt};
        out.triangles = scene.view(shown_, seconds, opening, ghost,
                                   figures(world, static_cast<float>(std::max(0.0, std::min(1.0, into)))),
                                   world.price_tags(), aim ? &*aim : nullptr);
        const std::vector<std::string> name = aim && aim->thing ? aim->thing->keys : std::vector<std::string>();
        if (name != hovered_) hovered_ = name, hovered_since_ = seconds;
        if (!name.empty() && seconds - hovered_since_ >= kTooltipSeconds)
            panel.draw_label(name, layout_.ui_x(mouse_x_), layout_.ui_y(mouse_y_), out.layers);
    }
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
            if (offered(i) && pause_rect(i).contains(layout_.ui_x(mouse_x_), layout_.ui_y(mouse_y_))) {
                if (i == kSaveGame) choice_ = Choice::kSave;
                if (i == kLoadGame) choice_ = Choice::kLoad;
                if (i == kReplayMission) choice_ = Choice::kRestart;
                if (i == kExitMission) choice_ = Choice::kQuitMission;
                if (i == kExitGame) choice_ = Choice::kQuitGame;
                if (i == kBack) escape();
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
    hand.menu_press(shown_, world);
    if (planned) redraw();
}

void StationPlay::redraw() {
    drawn_ = world.revision();
    scene.place(hand.rooms(world), world.portables, world.litter(), world.segments(), world.bulkhead());
    camera.max_x = world.wide() * kCellSize - 356;
}

void StationPlay::key(char c) {
    if (paused_) return;
    if (c == 'r') hand.rotate();
    if (c == 'u') hand.unpack(world);
}

CameraInput StationPlay::read(Window& window) {
    const int slide = panel.held() == MissionPanel::Hold::kSlider ? panel.slide() : 0;
    CameraInput in;
    if (keys) {
        in = *keys;
        in.up = in.up || slide > 0, in.down = in.down || slide < 0;
        return in;
    }
    in.wheel = wheel;
    wheel = 0;
    if (!window.in_front()) {
        looking_ = false;
        panel.release();
        return in;
    }
    in.forward = window.held(HeldKey::kUp);
    in.back = window.held(HeldKey::kDown);
    in.left = window.held(HeldKey::kLeft);
    in.right = window.held(HeldKey::kRight);
    in.up = window.held(HeldKey::kInsert) || slide > 0;
    in.down = window.held(HeldKey::kDelete) || slide < 0;

    const Pointer p = window.pointer();
    if (window.held(HeldKey::kLook) || panel.held() == MissionPanel::Hold::kBall) {
        // The pointer stays where it was; its travel turns the view.
        if (looking_) {
            in.look_x = static_cast<float>(p.x - anchor_.x) / layout_.scale;
            in.look_y = static_cast<float>(p.y - anchor_.y) / layout_.scale;
            window.set_pointer(anchor_);
        } else {
            anchor_ = p;
        }
        looking_ = true;
        return in;
    }
    looking_ = false;
    const WindowSize client = window.client_size();
    if (p.x >= 0 && p.y >= 0 && p.x < client.w && p.y < client.h) {
        // Only the outermost pixels of the original's 640x480 scroll; here those of the window, one design pixel wide.
        const float edge = layout_.scale;
        in.left = in.left || p.x < 2 * edge;
        in.right = in.right || p.x >= client.w - edge;
        in.forward = in.forward || p.y < 2 * edge;
        in.back = in.back || p.y >= client.h - edge;
    }
    return in;
}

void StationPlay::run(Window& window) {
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
        camera.tick(read(window));
    }
}

}  // namespace startopia
