// The station while it is played: keys and mouse move the camera, 24 ticks a second, and the station runs
// its rounds, 6 a second. Pictures come as fast as the screen takes them; between two ticks the camera is blended.
#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/archive.h"
#include "core/clock.h"
#include "gfx/frame.h"
#include "gfx/layout.h"
#include "platform/window.h"
#include "world/exterior.h"
#include "world/hand.h"
#include "world/mission_run.h"
#include "world/panel.h"
#include "world/roster.h"
#include "world/station.h"
#include "world/tech_tree.h"
#include "world/world.h"

namespace startopia {

struct StationPlay {
    // outside: the station from outside instead of the first segment, as the original shows it from the bio deck.
    // language: the folder of text/ the interface reads. number: of the mission. seed: of the floor, else the clock's.
    // rules: of a sandbox game (number kSandboxMission), else not read.
    StationPlay(const std::string& game_dir, int number, bool outside = false, const std::string& language = "English",
                std::optional<uint32_t> seed = std::nullopt, const SandboxSettings& rules = {});

    // The running mission as a file, and the mission of such a file as it was. What the hand holds (a blueprint, an
    // open floor plan) is not kept: nothing of it has been paid. load() throws if the file is damaged or of another
    // version.
    Bytes save();
    static std::unique_ptr<StationPlay> load(const std::string& game_dir, const Bytes& file,
                                             const std::string& language = "English");

    // What the camera sees, with the panel and the pointer over it; seconds since the mission began.
    Frame view(double seconds, bool opening);
    // What view() settles before it draws: the panel and the camera the next click is measured against.
    void settle(double seconds);
    const Camera& seen() const { return shown_; }
    const Layout& layout() const { return layout_; }

    // How the window is laid out: set before the mouse and the picture.
    void set_layout(const Layout& layout) {
        layout_ = layout;
        hand.set_layout(layout);
        panel.set_layout(layout);
        roster.set_layout(layout);
        chart.set_layout(layout);
    }
    // The mouse in window pixels, and what is done with it. The station from outside takes nothing.
    void point(int x, int y) {
        mouse_x_ = x, mouse_y_ = y, pointed_ = true;
        panel.point(layout_.ui_x(x), layout_.ui_y(y));
        roster.point(layout_.ui_x(x), layout_.ui_y(y));
        chart.point(layout_.ui_x(x), layout_.ui_y(y));
        hand.point(layout_.scene_x(x), layout_.scene_y(y), layout_.ui_x(x), layout_.ui_y(y));
    }
    void press();
    void release() { left_down_ = false, brushing_ &= right_down_, panel.release(), chart.release(); }
    void cancel();  // the right button goes down
    // On the bio deck the segment behind the own bulkhead at a window pixel, if nothing stands before it there: the
    // original takes what is drawn nearest of doors, land and plants (exe 0x6A7DF0).
    std::optional<int> bio_door_at(int x, int y) const;
    void release_cancel() { right_down_ = false, brushing_ &= left_down_; }
    // What the held buttons brush now, if a press began a stroke on the land: run() paints it every tick, as the
    // original does every interface tick (exe 0x521C10 and 0x51F060).
    std::optional<uint8_t> stroke() const;
    void key(char c);
    // Sound files below the game folder that are due: speech, chimes.
    std::vector<std::string> take_sounds();
    // What a round that has just passed makes felt and heard; run() calls it after each.
    void feel_round() {
        feel_quake(), hear_meteors(), hear_holosuites(), hear_orophuxes(), hear_casinos(), hear_doors();
    }
    // How loud the loop of a quake and that of falling meteors are now, 0: not at all.
    float quake_volume() const { return exterior ? 0 : shake_.strength() / 255; }
    float meteor_volume() const { return on_bio_deck() && !world.rocks(deck, 0).empty() ? 1.0f : 0; }
    // While a new temple's altar comes down, its stones move, or the shutters of a gallery on the deck in view slide.
    float temple_volume() const { return on_bio_deck() && world.temple().descent > 0 ? 1.0f : 0; }
    float stone_volume() const { return on_bio_deck() && world.stones_moving() ? 1.0f : 0; }
    float shutter_volume() const { return !exterior && world.shutters_moving(deck) ? 1.0f : 0; }
    // The loop of the working rooms of that type on the deck in view: as loud as the nearest is, and as fast as the
    // record of that one if it is a disco.
    struct RoomLoop {
        float volume = 0;
        float pitch = 1;
    };
    RoomLoop room_loop(const std::string& type) const;

    // The film that runs in the nearest HoloSuite of the deck in view, its file below the game folder's sfx, and how
    // loud it is. Empty: none.
    struct Film {
        std::string file;
        float volume = 0;
        float pitch = 1;
    };
    Film film() const;
    // The same for the nearest Orophux that tosses about with its guests: a loop.
    Film tossing() const;
    // And for the loudest casino whose wheel turns.
    Film whirring() const;

    // Pauses, and goes on again. The mission's clock stands still meanwhile and the station takes no input: the pause
    // menu (menu/front_end) lies over it.
    void escape();
    bool paused() const { return paused_ != 0; }
    // What the player chose on the screen that ends a mission; take() reads it once.
    enum class Choice { kNone, kRestart, kQuitMission, kNextMission };
    Choice take() {
        const Choice c = choice_;
        choice_ = Choice::kNone;
        return c;
    }

    // Runs the rounds and ticks that are due. Keys and mouse count only while the window is in front.
    void run(Window& window);
    // The teleporter's "everything" (World::give_everything), after the first round, in which the script sets what the
    // mission starts with.
    void give_everything() { world.step(), script.step(world), world.give_everything(); }
    // Time since the mission began, what the animations run on.
    double seconds() const;

    const int mission;
    const uint32_t level_seed;  // the floor is laid with it
    const SandboxSettings sandbox;
    MissionStart start;  // without its crates: the script sets them down
    World world;
    MissionRun script;
    StationScene scene;
    Hand hand;
    MissionPanel panel;
    Roster roster;
    TechTree chart;
    std::unique_ptr<Exterior> exterior;
    Camera camera;
    Deck deck = Deck::kSub;  // the one in view
    int wheel = 0;           // notches turned since the last tick
    // The autopilot's: keys held in place of the keyboard's, and its own clock in place of the computer's.
    std::optional<CameraInput> keys;
    std::optional<double> clock;
    // Back to the computer's clock, going on from where the own one stands.
    void release_clock();

private:
    // What of a neighbour's station shows behind a broken bulkhead of the deck in view.
    struct Beyond {
        int player;    // whose
        World* world;  // theirs
        int shift;     // cells from its x to the player's
        Span seen;     // those segments of it, numbered as the player's
        bool shows(int x) const { return seen.has(segment_of(x + shift)); }  // x: of theirs
    };
    std::vector<Beyond> beyond();
    int revision();  // of all that is in the picture
    void add_figures(std::vector<Figure>& out, const Beyond& b, float share) const;
    CameraInput read(Window& window);
    // Whether the pointer is on a picture of the interface.
    bool over_interface(const std::vector<Layer>& layers) const;
    void redraw();           // after a change of what the scene shows
    void build();            // the scene from that, once a picture is asked for
    void show(Deck wanted);  // goes to that deck, if it is open
    void visit(const Walker& p);
    bool merchant_docked() const;  // a ship lies at the star dock
    void draw_pointer(std::vector<Layer>& out);
    void view_bio(double seconds, bool opening, Frame& out);   // the parts of view() on the bio deck
    void view_deck(double seconds, bool opening, Frame& out);  // and on the others
    // The name of what the pointer rests on, shown after a while.
    void draw_hover(const std::vector<std::string>& name, double seconds, std::vector<Layer>& out);
    // Combat: the peep or muster point under the pointer is called to by one fighter more or less; false: there is
    // none.
    bool call_fighters(int by);
    bool call_beyond(int by);                    // likewise on what is behind a broken bulkhead
    void draw_targets(std::vector<Layer>& out);  // the reticles over what fighters are set on
    // The brush over the land under the pointer, with a command byte of it.
    void paint(uint8_t command);
    // The nearest to the pointer of so many things of the bio deck; place(i): where one is, z above the land, nothing
    // if it is not there. -1: none is near.
    int bio_pointed(size_t count, const std::function<std::optional<Vec3>(size_t)>& place) const {
        return bio_near(mouse_x_, mouse_y_, count, place);
    }
    int bio_near(int x, int y, size_t count, const std::function<std::optional<Vec3>(size_t)>& place) const;
    int plant_near(int x, int y) const;                  // likewise of the plants, at a window pixel
    std::optional<Vec3> land_under(int x, int y) const;  // where the bio deck's land is at a design pixel
    const Exterior& bio_view() const;                    // made when it is first needed
    // The bio deck: the station from the inside of its hull with the land in it.
    bool on_bio_deck() const { return deck == Deck::kBio && !exterior; }
    // What the player did with the Hand, and the state of its cursor: tutorials wait for both.
    void tell_script();
    void feel_quake();  // the picture trembles, if there was one in this round
    void archive(Archive& a);

    std::string game_dir_;
    mutable std::unique_ptr<Exterior> bio_view_;  // see bio_view()
    int drawn_ = 0;                               // the world's revision the scene shows
    bool docked_ = false;                         // and whether with a merchant's ship in the dock
    Deck built_ = Deck::kSub;                     // the deck the scene was built for
    bool stale_ = false;                          // redraw() was called since the scene was built

    long long since_ = clock_now();
    long long paused_ = 0;  // the clock when the pause began, 0: not paused
    long long ticks_ = 0;
    Camera before_;  // the camera one tick ago
    Camera shown_;   // the camera of the last picture
    CameraShake shake_;
    void hear_meteors();
    void hear_holosuites();
    void hear_orophuxes();
    void hear_casinos();
    void hear_doors();
    std::vector<std::string> sounds_;
    bool looking_ = false;
    bool left_down_ = false, right_down_ = false;  // the mouse buttons, for the brush: both smooth the land
    bool brushing_ = false;                        // a press with a tool on the land, while a button stays down
    Pointer anchor_ = {};

    Layout layout_;
    int mouse_x_ = 0, mouse_y_ = 0;  // the pointer in window pixels, once there was one
    bool pointed_ = false;
    Choice choice_ = Choice::kNone;
    std::vector<std::string> hovered_;  // the name of what the pointer is on
    double hovered_since_ = 0;
    Image cursor_, white_, green_;
    std::array<Image, 3> reticles_;  // by the calls: 1, 2, 3 and more
    std::array<Image, 10> digits_;   // of the number of calls in a reticle
    // The right button held on a spot of the floor sets down a muster point there.
    std::optional<std::array<int, 2>> mustering_;
    double mustering_since_ = 0;
};

}  // namespace startopia
