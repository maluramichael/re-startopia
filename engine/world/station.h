// The station's grid and its first segment as a 3D scene.
// One cell is 256 model units. x runs along the ring (16 cells per segment), y across the tube (32 cells), the floor
// is at z = 0 and the models have z pointing down.
#pragma once
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "formats/ssm.h"
#include "gfx/image.h"
#include "gfx/raster.h"
#include "world/camera.h"
#include "world/casino.h"
#include "world/disco.h"
#include "world/effects.h"
#include "world/floor.h"
#include "world/holosuite.h"
#include "world/mission.h"

namespace startopia {

class Land;
class World;
struct Litter;
struct Temple;
struct WorldTriangle;

constexpr float kCellSize = 256;

// Where a placed thing's model origin goes, on the floor.
Vec3 room_position(const RoomPlacement& room);
Vec3 portable_position(const PortablePlacement& portable);

// A lamp of the sub deck: every surface in its range is lit by it.
struct Lamp {
    Vec3 position;                // grid coordinates, z down
    std::array<float, 3> colour;  // 0 to 1
    float range;
};

// The height of a blueprint's sheet above the floor (the exe's BLUEPRINT_HEIGHT).
constexpr float kBlueprintHeight = 10;
// What is about to be built or set down: blue where it fits, red where not. Without a room only its cells are coloured.
struct Ghost {
    enum Look {
        kCells,
        kPlan,       // the sheet, the see-through model of the room on it and a rim one cell wide around it
        kConfirmed,  // the same without the rim: the plan is being furnished, its pieces are drawn with the rooms
        kPiece,      // the only fitting of the room, in colour, over its coloured cells
        kSheet       // the sheet alone: under a room nobody has started to build
    };
    int x, y, along, across;  // cells
    bool fits;
    Look look = kCells;
    std::optional<RoomPlacement> room = std::nullopt;
    std::vector<std::array<int, 2>> blocked = {};  // the cells of a red plan that are in the way: they pulse
    int arrows = 0;  // the sides of a plan of free size that move with the pointer: 1 north, 2 east, 4 south, 8 west
};

// Something the pointer can rest on: the parts of its name (keys of interface.txt, shown with ": " between them) and
// the cells it covers. No cells: it gets no marks.
struct Thing {
    std::vector<std::string> keys;
    int x = 0, y = 0, along = 0, across = 0;
};
// The pointer over the scene, in its design pixels. view() sets thing to what is drawn there, else to what stands on
// the floor cell behind it. marks: the green corners go around that, or around the free cell.
struct Aim {
    float x = 0, y = 0;
    bool marks = false;
    std::optional<Thing> thing;
};

// A droid or a peep as it is drawn at one moment.
struct Figure {
    enum Model {
        kScuzzer,
        kSaltHog,
        kGrey,
        kTarg,
        kZedem,
        kSiren,
        kMaleSiren,
        kGor,
        kKarmarama,
        kTurakken,
        kGemSlug,
        kVermin,
        kPoliceScuzzer,
        kColumn,  // the Security Column
        kSuit,    // a penitent
        kMemau,
        kPianist,  // the droid of the cocktail bar
        kModels
    };
    Vec3 position;               // grid coordinates
    int heading = 0;             // 2048 per turn
    const char* take = "stand";  // of the model's animation
    std::string crate;           // the type of the one carried in its arms, empty: none
    Model model = kScuzzer;
    float since = -1;             // seconds into a take played once; below zero: the take loops on the clock
    float beat = -1;              // of a dancer: 0 to 1 through its take, below zero: it does not dance
    const char* key = "Scutter";  // of its name in interface.txt
    float scale = 1;
    int disease = 0;     // the one its skin shows, 0: none
    float strength = 0;  // how much, 0 to 1
    float burst = -1;    // rounds since it burst, below zero: it is whole
    float marked = 0;    // how high over the floor a convict's ball hangs, 0: none
    float badge = 0;     // how high over the floor the logo of its side hangs, 0: none
    int side = 0;        // whose logo
    float restless = 0;  // the ball's colour, 0 green to 1 red
    // In the lift (the exe, 0x5CC200): how far, 0 to 1023, below zero: it is not. ride: which way it is pulled.
    enum Ride { kLeavesUp, kLeavesDown, kArrivesUp, kArrivesDown };
    float suck = -1;
    Ride ride = kLeavesUp;
    float hologram = -1;  // the round of the game for the guest of a running HoloSuite, below zero: it is solid
};
// The scuzzers, peeps and vermin of a deck, so far into the world's next round (0
// to 1). Who is in the lavotron or a bunk is left out.
std::vector<Figure> figures(const World& world, float fraction, Deck deck = Deck::kSub);

// A motel or lavotron as it is drawn at one moment.
struct Occupancy {
    int x = 0, y = 0;  // of its room, by which it is found
    int lit = 0;       // bit n: somebody is in compartment n of the motel, bit 0: somebody is in the lavotron
    float door = 0;    // of the motel, 0 shut to 1 open; of a viewing gallery how far its shutters have slid
};
// Those of a deck, so far into the world's next round (0 to 1).
std::vector<Occupancy> occupancies(const World& world, float fraction, Deck deck = Deck::kSub);

// The DJ of a disco and its three lights as they are drawn at one moment.
struct DiscoPose {
    std::array<Vec3, DiscoShow::kBots> at{};    // grid coordinates, the DJ first
    std::array<Vec3, DiscoShow::kBots> spot{};  // where each light falls on the floor
    std::array<float, DiscoShow::kBots> heading{};
    const char* take = "stand";  // of the DJ's model
    bool playing = false;        // the lights are on
    Area floor{};                // the room's cells
    int twinkle = 0;             // what turns the glitter on the floor
};
// Those of a deck, so far into the world's next round (0 to 1).
std::vector<DiscoPose> discos(const World& world, float fraction, Deck deck = Deck::kSub);

// A HoloSuite as it is drawn at one moment (station_holo.cpp).
struct HoloPose {
    struct Screen {
        float angle, left;  // 2048 per turn, and the rounds it still lives
        bool high;
    };
    int x = 0, y = 0;                         // of its room, by which it is found
    float door = 0;                           // 0 shut to 1 open
    HoloShow::State state = HoloShow::kFree;  // kFree: no light burns in it
    float left = 0;                           // rounds of that state
    std::vector<Screen> screens;
};
// Those of a deck, so far into the world's next round (0 to 1).
std::vector<HoloPose> holosuites(const World& world, float fraction, Deck deck = Deck::kSub);

// The creature of an Orophux as it is drawn at one moment (station_orophux.cpp).
struct OrophuxPose {
    int x = 0, y = 0;  // of its room, by which it is found
    const char* take = "stand";
    float done = 0;                 // 0 to 1 through it
    float turn = 0;                 // from how the room is turned, 2048 per turn
    float lean = 0, direction = 0;  // of a worn one, in radians
};
// Those of a deck, so far into the world's next round (0 to 1).
std::vector<OrophuxPose> orophuxes(const World& world, float fraction, Deck deck = Deck::kSub);

// The Roulesse wheel of a casino as it is drawn at one moment (station_casino.cpp).
struct CasinoPose {
    int x = 0, y = 0;    // of its room, by which it is found
    bool works = false;  // without power there is only the ball
    float angle = 0;     // of the ball, 2048 per turn; the pockets turn half as fast the other way
    float drift = 0;     // how far the ball is carried out
    uint32_t dark = 0;   // the pockets that flicker, a bit each
    std::array<int, Casino::kPockets> pockets{};  // their Casino::Colour
    std::array<int, Casino::kPlaces> stakes{};    // what the guests have staked on
};
// Those of a deck, so far into the world's next round (0 to 1).
std::vector<CasinoPose> casinos(const World& world, float fraction, Deck deck = Deck::kSub);

// A tree, bush or water plant of the bio deck as it is drawn at one moment.
struct PlantPose {
    Vec3 at;               // grid coordinates, on the land
    int type = 0;          // as Plant::type
    float size = 0;        // the scale of its model
    float state = 0;       // to 2: above 1 it withers
    int heading = 0;       // 2048 per turn
    float grown = 0;       // of what it grows to, 0 to 1
    bool harvest = false;  // the player wants it: a ring over it shows how far it is
};
std::vector<PlantPose> plant_poses(const World& world, float fraction);

// A recycler as it is drawn at one moment.
struct RecyclerPose {
    int x = 0, y = 0;               // of its room, by which it is found
    int units = 0;                  // what waits in it: the pile grows
    std::array<int, 4> doors{};     // Arm::Door::position
    std::array<float, 3> angles{};  // of the arm, 2048 per turn
    float glow = 0;                 // of the muzzle, 0 to 1
    std::array<float, 3> aimed{};   // the angles of the last shot
    std::optional<Vec3> collector;  // what that went to, on the floor
    float since = -1;               // rounds after it
};
// Those of the sub deck, so far into the world's next round (0 to 1).
std::vector<RecyclerPose> recyclers(const World& world, float fraction);

// How far the scuzzers have come with a room that is being built.
struct Rise {
    int x = 0, y = 0;    // of its room, by which it is found
    float progress = 0;  // 0 to 1
};
// Those of a deck.
std::vector<Rise> rises(const World& world, Deck deck = Deck::kSub);

// The beaming of a crate: how long its ghost takes to turn solid (the exe's BEAM_GHOST_TIME, 1916 ms).
constexpr float kBeamGhostSeconds = 1.916f;

// A crate that is opening, open, closing or folding up, as it is drawn at one moment.
struct CratePose {
    PortablePlacement crate;
    const char* take;    // of data/Cargo/pod2 ani.SSM
    float progress = 0;  // through that take, 0 to 1
    float sheet = 0;     // the sheet over a room's plans, 0 to 1
    float fade = 0;      // of it, 1: gone
    float rounds = 0;    // since the crate started to open, for the sheet's tumbling
    // On the analyser of a laboratory: whole, over the projector's cell, turned by turn (2048 a full turn).
    bool analysed = false;
    float turn = 0;
};
// Those of a deck, so far into the world's next round (0 to 1).
std::vector<CratePose> crate_poses(const World& world, float fraction, Deck deck = Deck::kSub);

// The droid of a sick bay's health charts as it is drawn at one moment.
struct MedidroidPose {
    int x = 0, y = 0;            // of the charts, by which it is found
    Vec3 at;                     // grid coordinates
    float left = 0;              // of the treatment, 200 to 0
    Vec3 patient;                // on the floor
    int height = 0, radius = 0;  // of the patient, see PeepSize
};
// Likewise those of a deck.
std::vector<MedidroidPose> medidroids(const World& world, float fraction, Deck deck = Deck::kSub);
// A door of a room of free size as it is drawn at one moment. Its leaves slide apart or turn on hinges.
struct DoorPose {
    int x = 0, y = 0, quarter_turns = 0;  // its fitting, by which it is found
    float slid = 0;                       // how far each leaf has gone, grid units
    float turn = 0;                       // or turned inwards, 2048 per turn
};
// Those of a deck that are not shut (station_doors.cpp).
std::vector<DoorPose> door_poses(const World& world, float fraction, Deck deck);
// What rises over the counters of that deck, grid coordinates: steam, or sparks while the bar is faulty.
struct CounterSteam {
    Vec3 at;
    bool faulty = false;
};
std::vector<CounterSteam> counter_steams(const World& world, Deck deck);
// The water of a fountain at one moment (station_fountain.cpp).
struct FountainPose {
    Vec3 foot;        // the middle of its room, grid coordinates
    float level = 0;  // up to Fountain::kFull
    float round = 0;  // counts on between two
};
// Those of a deck that have any, so far into the world's next round (0 to 1).
std::vector<FountainPose> fountains(const World& world, float fraction, Deck deck);

// The droid and barrier of a cargo hold as they are drawn at one moment, in the frame of the hold's model.
struct HoldPose {
    int x = 0, y = 0;     // of its room, by which it is found
    Vec3 droid;           //
    float turn = 0;       // 2048 per turn
    float barrier = 0;    // how far up, 2048 per turn
    std::string carried;  // the type of the crate on the droid, "": none
    float reach = 0;      // how far out that is
    std::string handed;   // of the one a scuzzer has put down inside the barrier, "": none
};
// Likewise those of a deck.
std::vector<HoldPose> cargo_holds(const World& world, float fraction, Deck deck = Deck::kSub);

// The brigs, their cells, laser shots and explosions of a deck as they are drawn at one moment.
struct SecurityPose {
    struct Cell {
        Fitting piece;
        float open = 1;         // its door, 0 to 1
        const char* race = "";  // of the prisoner on the picture on its roof, empty: none
    };
    struct Field {
        int x, y, along, across;  // the room whose fence is live
    };
    struct Shot {
        Vec3 from, to;
        float age;         // rounds
        float length = 1;  // of its streak: a weak beam is a short one
        int side = 0;      // whose colour it has; a Security Column is the station's
    };
    struct Blast {
        Vec3 at;
        float age;  // rounds
    };
    struct Razed {
        Vec3 at;
        float size;
        float age;  // rounds
    };
    // A bulkhead that was broken open throws sparks (the exe, CBreachEffect 0x411AE0).
    struct Forced {
        float x;      // of the bulkhead, in grid units
        int opened;   // Span::forced
        float round;  // of the game
    };
    std::vector<Forced> forced;
    std::vector<Razed> razed;
    std::vector<Cell> cells;
    std::vector<Field> fields;
    std::vector<Shot> shots;
    std::vector<Blast> blasts;
};
SecurityPose security(const World& world, float fraction, Deck deck = Deck::kSub);

// What falls on the bio deck, what that throws up, and the light where a tree has stood.
struct SkyPose {
    struct Thing {
        Vec3 at;
        float age = 0;  // in rounds; of a rock: the game's
        uint32_t seed = 0;
    };
    std::vector<Thing> rocks, impacts, burnt;
};
SkyPose sky(const World& world, float fraction);

// One deck of the player's segments with the rooms and crates on it. Models and textures are read once.
// The light over the analyser of every laboratory of that deck that burns or still has letters in the air; name is the
// technology's, for the caller to put into words.
std::vector<AnalyserPose> analysers(const World& world, float fraction, Deck deck = Deck::kSub);

// The rings of the Security Columns of that deck, the one in the pointer's hand (ghosts) among them.
std::vector<RangeRing> range_rings(const World& world, const std::vector<Ghost>& ghosts, Deck deck = Deck::kSub);

class StationScene {
public:
    // level_seed: what turns the floor tiles and sprinkles decals in.
    StationScene(const std::string& game_dir, const MissionStart& start, uint32_t level_seed = kOracleLevelSeed);
    ~StationScene();
    StationScene(const StationScene&) = delete;
    StationScene& operator=(const StationScene&) = delete;

    // How far the bulkhead to the newest segment has opened, and the forced ones (Span::forced), after place().
    void slide(int bulkhead, const std::array<int, 2>& forced = {});
    // The plants of the bio deck.
    void plant(std::vector<PlantPose> plants);
    // The land of the bio deck, on which place() puts the crates down.
    void ground(const Land* land);
    // How far the building sites are; one that is not named here is as far as the stage of its room says.
    void raise(std::vector<Rise> rises);
    // What the recyclers do; one that is not named here is at rest.
    void work(std::vector<RecyclerPose> recyclers);
    // The stones of the Star Temple as they stand now.
    void shrine(const Temple& temple);
    // Who is in the motels and lavotrons; one that is not named here is empty and shut.
    void occupy(std::vector<Occupancy> rooms);
    // The DJs and lights of the discos; none without it.
    void dance(std::vector<DiscoPose> discos);
    void project(std::vector<HoloPose> holosuites);
    // The doors of the rooms of free size; one that is not named here is shut.
    void swing(std::vector<DoorPose> doors);
    void rouse(std::vector<OrophuxPose> orophuxes);
    void spin(std::vector<CasinoPose> casinos);
    // The crates that move; place() is not given these.
    void unpack(std::vector<CratePose> crates);
    // Likewise the droids of the sick bays.
    void treat(std::vector<MedidroidPose> medidroids);
    // The steam or sparks over the counters of the bars, and the round, which counts on between two.
    void steam(std::vector<CounterSteam> counters, float round);
    void pour(std::vector<FountainPose> fountains);
    // And of the cargo holds; one that is not named here has its droid and barrier where they were built.
    void sort(std::vector<HoldPose> holds);
    // And of the brigs; without it their cells stand open and the fences are off.
    void guard(SecurityPose security);
    void sky(SkyPose sky);
    void analyse(std::vector<AnalyserPose> analysers);
    void range(std::vector<RangeRing> rings);
    // The rooms, crates or litter changed: the picture is built again from them. segments: the player's. deck: the one
    // to draw, the sub or the entertainment deck. own: the player's part where segments reaches beyond it, for the
    // bulkheads at its ends that are broken open.
    void place(const std::vector<RoomPlacement>& rooms, const std::vector<PortablePlacement>& portables,
               const std::vector<Litter>& litter, const Span& segments = {}, bool ship = false, Deck deck = Deck::kSub,
               const Span& own = {});

    // What the camera sees so many seconds into the mission, projected for a kSceneWidth x kSceneHeight picture.
    // opening: the script has run its opening block, which puts the crates down. The textures live as long as the
    // scene.
    std::vector<Triangle> view(const Camera& camera, double seconds = 0, bool opening = false,
                               const std::vector<Ghost>& ghosts = {}, const std::vector<Figure>& figures = {},
                               const std::vector<PriceTag>& prices = {}, Aim* aim = nullptr) const;

    const std::vector<Lamp>& lamps() const;

private:
    struct Parts;
    struct Placing;
    struct Posing;
    // sheet: gets the solid sheet; over: rim and model, to be drawn last in this order.
    static void draw_room_doors(Parts& parts, std::vector<WorldTriangle>& posed);
    static void draw_ghost(Parts& parts, const Camera& camera, double seconds, const Ghost& ghost,
                           std::vector<Triangle>& sheet, std::vector<Triangle>& over);
    std::unique_ptr<Parts> parts_;
};

// The picture of the start camera, drawn in software.
Image render_station(const std::string& game_dir, const MissionStart& start);

}  // namespace startopia
