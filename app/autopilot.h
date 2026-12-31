// The autopilot of -autopilot (handbook chapter 30): it plays from the first menu to the win screen of mission 1, or
// a mission that is running already to its own (1 to 10). It
// reads the screen (the state of menus, panels and world) and answers only with what a player has: pointer, buttons,
// typed characters and held camera keys, which the program handles as if they came from the window.
#pragma once
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "menu/front_end.h"
#include "platform/window.h"
#include "station_play.h"

namespace startopia {

// The placement the pilot is working at, for the watchdog: every message resets its other measure.
struct Attempt {
    std::string type;
    int x = 0, y = 0, since = 0;

    // The rounds it has been at this placement, with no other one in between.
    int rounds(const RoomPlacement& plan, int round) {
        if (plan.type != type || plan.x != x || plan.y != y) type = plan.type, x = plan.x, y = plan.y, since = round;
        return round - since;
    }
};

class Autopilot {
public:
    // The pictures a second the program runs while the autopilot plays: its clock, whatever the screen does.
    static constexpr int kFramesPerSecond = 24;

    // send: hands an input to the program as the window does.
    explicit Autopilot(std::function<void(const Input&)> send) : send_(std::move(send)) {}

    // One picture's worth of playing in the menus.
    void menu(const FrontEnd& front, const Layout& layout);
    // The same in a mission: at most one click, and the camera keys held until the next picture.
    CameraInput station(const StationPlay& play);

    // What it is doing, for the caption of -showcase and its video.
    const std::string& step() const { return step_; }
    // While a speech line plays it leaves the message standing (runs with sound).
    void listen(bool speaking) { speaking_ = speaking; }

    bool finished() const { return finished_; }
    // Why it gave up, empty while all is well.
    const std::string& failure() const { return failure_; }

private:
    using Point = std::array<int, 2>;  // window pixels
    struct Seen {
        Point pixel;
        Vec3 floor;  // where its ray meets the level
    };

    // A visible floor pixel whose ray, at this height, meets what is asked for; nothing if the camera has to move.
    std::optional<Point> find(const StationPlay& play, float height, const std::function<bool(const Vec3&)>& wanted);
    // Clicks that spot, or holds the keys that bring the grid point (x, y in cells) into view. true once clicked.
    bool click_floor(const StationPlay& play, float height, float x, float y,
                     const std::function<bool(const Vec3&)>& wanted);
    bool click_cell(const StationPlay& play, float height, int x, int y);
    void click(int x, int y);
    void click(const StationPlay& play, const Rect& interface_rect);
    void right_click() { send_({Input::Kind::kCancel}); }

    void act(const StationPlay& play);
    void watch_rubbish(const World& world);
    void end_run(const StationPlay& play);  // the end screen is up
    void trade_round(const StationPlay& play, const Trade& trade);
    void read_message(const StationPlay& play, const Message& m);
    bool aim_camera(const Camera& camera);  // true: it is still turning back
    void use_hand(const StationPlay& play);
    void order_luxury(const StationPlay& play);  // in the open factory window
    void hire_chosen(const StationPlay& play);
    bool deal(const StationPlay& play, const Trade& trade);  // a trader of mission 3
    // Mission 4: security scuzzers above all, one more droid and plans it does not have.
    bool equip(const StationPlay& play, const Trade& trade);
    // Mission 5: crates for the analyser, bought and made.
    bool stock_up(const StationPlay& play, const Trade& trade);
    // Mission 6: scuzzers and the cargo holds it cannot order.
    bool supply(const StationPlay& play, const Trade& trade);
    // Mission 8: the room plans and the scuzzers, none of which it can order.
    bool furnish(const StationPlay& play, const Trade& trade);
    // Mission 7: security scuzzers for the locks.
    bool arm(const StationPlay& play, const Trade& trade);
    // Mission 7: grows towards the nearer opponent and, once there, declares war and takes its segments.
    bool conquer(const StationPlay& play);
    // Mission 10: switches the berths, vendors, lavotrons and sick bays of the beaten opponents on, one click at a
    // time.
    bool switch_on(const StationPlay& play);
    // Right-clicks the bulkhead at that end of the station, or presses the button it brought up.
    bool expand_farm(const StationPlay& play);
    bool at_bulkhead(const StationPlay& play, int side, Lock what);
    // Where a click on the bio deck reaches the bulkhead before that segment.
    static std::optional<Point> find_bio_door(const StationPlay& play, int behind);
    // Mission 6, on the bio deck: brushes the land hot and wet and marks the food plants, a few clicks at a time.
    // false if nothing is to be done there now.
    bool tend(const StationPlay& play);
    bool to_make(const StationPlay& play, const Product& p) const;
    // Buys or sells one of a row, or turns to its page.
    void trade_row(const StationPlay& play, size_t row, bool sell);
    bool finish_room(const StationPlay& play);  // the open floor plan
    bool place_blueprint(const StationPlay& play);
    bool set_down_droid(const StationPlay& play);  // the one from the chosen slot
    bool handle_slot(const StationPlay& play, size_t slot);
    bool hire_somebody(const StationPlay& play);
    bool start_something(const StationPlay& play);
    // Steps of start_something(); true: it clicked.
    bool open_segment(const StationPlay& play);
    bool siren_war(const StationPlay& play);  // mission 10
    bool collect_crate(const StationPlay& play);
    bool use_buffer(const StationPlay& play);
    // Whether that crate of the buffer is to be used now; for a plan, plan_ becomes the room it is for.
    bool use_now(const StationPlay& play, const PortablePlacement& crate);
    bool plan_now(const StationPlay& play, const PortablePlacement& crate);
    bool order_from_factory(const StationPlay& play);
    bool order_room(const StationPlay& play);
    // The first room of a kind that works and takes the crate of that slot.
    bool bring(const StationPlay& play, const std::string& type, bool empty);

    std::function<void(const Input&)> send_;
    std::array<float, 13> view_{};  // what rays_ were worked out for
    std::vector<Seen> rays_;
    int wait_ = 0;     // pictures to let pass before the next click
    int message_ = 0;  // number of the message being read
    int reading_ = 0;  // pictures it has been on screen
    CameraInput keys_;
    std::optional<RoomPlacement> plan_;  // the room being placed or furnished
    Attempt attempt_;                    // at plan_, until its room is there
    int hire_ = -1;                      // number of the peep it wants to hire
    int last_click_round_ = 0;           // the last round with something to do, or nothing to do but wait
    // What was to be seen on the way: rubbish in the second segment, and none of it left.
    bool littered_ = false, cleared_ = false;
    bool finished_ = false;
    std::string failure_, step_;
    bool speaking_ = false;
    // The clicks left of the visit to the bio deck, and the round from which the next one is due.
    int bio_clicks_ = 0, next_bio_ = 0;
};

}  // namespace startopia
