#pragma once

// What the station*.cpp files share, nothing for other modules.

#include <array>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "formats/pose.h"
#include "world/effects.h"
#include "world/exterior.h"
#include "world/land.h"
#include "world/projection.h"
#include "world/station.h"
#include "world/station_mesh.h"
#include "world/world.h"

namespace startopia {

// The picture of each disease in data/disease, nullptr: it does not show.
extern const char* const kSkins[kDiseases];
bool shows(int disease);

// The pictures of a Roulesse wheel by Casino::Colour: its pockets and the lamps of the desks.
struct CasinoPictures {
    std::array<const Image*, 4> pocket{};
    std::array<const Image*, 3> lamp{};
};

struct StationScene::Parts {
    std::string data;
    std::vector<FloorCell> floor;
    std::map<std::string, Image> textures;
    std::map<std::string, Model> models;
    std::vector<Lamp> lamps;
    std::vector<WorldTriangle> triangles, opening;
    // The leaves of the bulkheads that are opening: the one bought last, the forced one below the first segment and the
    // forced one at the end, each a leaf sliding to -y and one to +y.
    std::array<std::vector<WorldTriangle>, 6> leaves;
    std::array<float, 3> slid{};
    std::vector<Moving> moving;
    std::vector<BlinkingLight> blinking;
    std::unique_ptr<Effects> effects;
    Span span;               // the player's segments
    Deck deck = Deck::kSub;  // the one that is drawn
    std::array<Model, Figure::kModels> actors;
    Model crate, pod;    // the crate, and the one that opens
    Model trees, weeds;  // of the bio deck: a trunk "_t" and leaves "_lc" or "_lb" per tree, "_b" per bush
    std::vector<std::vector<const Image*>> tree_pictures, weed_pictures;  // per mesh and submesh
    std::array<const Image*, 7> clocks{};  // the ring over a plant to be harvested: all green to all red
    const Image* sickle = nullptr;         // and what is in it
    Image shadow;                          // under a plant
    std::vector<PlantPose> plants;
    const Land* land = nullptr;
    std::vector<CratePose> open;  // those that move
    std::vector<Thing> things;    // what the pointer can find in the standing picture
    Image mark;                   // hilite/border1 in the colour it is drawn with
    std::array<std::vector<const Image*>, Figure::kModels> actor_pictures;  // per submesh, all meshes in a row
    struct Landing {
        Vec3 place;
        int round;
        size_t first = 0, count = 0;  // the crate's triangles in opening, none: it has no ghost
    };
    std::vector<Landing> landings;  // of the crates on the floor
    // A room the scuzzers are still building: put together once, cut at their level for every picture.
    struct Site {
        RoomPlacement room;
        // Walls and floor, or the model of a room of fixed size; the furniture of one of free size, which stays a
        // blueprint until the room stands; the station's floor, which gives way once work starts.
        std::vector<WorldTriangle> grows, pieces, floor;
        std::vector<Vec3> grown_origins, piece_origins;
        std::vector<std::array<float, 2>> heights;  // per triangle of grows: z of the bottom and the top of its model
    };
    std::vector<Site> sites;
    std::vector<Rise> rises;
    struct Recycler {
        int x, y, thing;
        Transform at;
    };
    std::vector<Recycler> recyclers;  // the finished ones
    std::vector<Recycler> holds;      // and cargo holds
    std::vector<Recycler> temples;
    Temple shrine;
    Model temple;
    std::vector<std::vector<const Image*>> temple_pictures;  // per mesh and submesh
    std::array<std::vector<Recycler>, 3> hotels;             // by their stars, and the rooms that show who is in
    std::vector<Recycler> lavotrons;
    std::vector<Recycler> galleries;
    std::vector<Recycler> holosuites;
    std::vector<HoloPose> shows;  // what goes on in them
    std::vector<Recycler> orophuxes;
    std::vector<OrophuxPose> creatures;
    Model orophux;
    std::vector<std::vector<const Image*>> orophux_pictures;  // per mesh and submesh
    std::vector<Recycler> casinos;
    std::vector<CasinoPose> wheels;
    Model casino;
    std::vector<std::vector<const Image*>> casino_pictures;  // per mesh and submesh
    CasinoPictures casino_lights;
    Model holo;
    std::vector<std::vector<const Image*>> holo_pictures;  // per mesh and submesh
    Model gallery;
    std::vector<std::vector<const Image*>> gallery_pictures;  // per mesh and submesh
    std::vector<Occupancy> occupied;
    std::vector<DiscoPose> discos;
    // What stands still of a finished disco, by itself because its light moves.
    struct DanceHall {
        int x, y, thing;
        std::vector<WorldTriangle> triangles;
    };
    std::vector<DanceHall> halls;
    Model dj, disco;  // the disco's own model holds the flying lights
    std::vector<const Image*> dj_pictures;
    std::vector<std::vector<const Image*>> disco_pictures;  // per mesh and submesh
    size_t light_body = 0, light_block = 0;                 // meshes of disco: a flying light and its lamps
    std::array<Model, 3> hotel;
    std::array<std::vector<std::vector<const Image*>>, 3> hotel_pictures;  // per mesh and submesh
    Model lavotron;
    std::vector<std::vector<const Image*>> lavotron_pictures;
    const Image* window_dark = nullptr;  // of a hotel's window with nobody behind it
    Occupancy occupancy_of(const Recycler& r) const {
        for (const Occupancy& o : occupied)
            if (o.x == r.x && o.y == r.y) return o;
        return {};
    }
    HoloPose show_of(const Recycler& r) const {
        for (const HoloPose& p : shows)
            if (p.x == r.x && p.y == r.y) return p;
        return {};
    }
    std::vector<HoldPose> sorting;
    Model cargo;                                            // the model of the hold, for its droid and barrier
    std::vector<std::vector<const Image*>> cargo_pictures;  // per mesh and submesh
    std::vector<RecyclerPose> poses;
    Model recycler;
    std::vector<std::vector<const Image*>> recycler_pictures;  // per mesh and submesh
    std::vector<Fitting> charts;                               // each has a droid
    std::vector<Fitting> doors;                                // the cells of the brigs, as many
    struct RoomDoor {
        std::string room;
        Fitting piece;
        int thing;
    };
    std::vector<RoomDoor> room_doors;  // of the finished rooms of free size
    std::vector<DoorPose> swinging;
    SecurityPose security;
    SkyPose sky;
    std::vector<AnalyserPose> analysers;
    std::vector<RangeRing> rings;
    Model prison;
    std::vector<std::vector<const Image*>> prison_pictures;  // per mesh and submesh
    std::vector<MedidroidPose> droids;
    std::vector<CounterSteam> steam;
    std::vector<FountainPose> water;
    const Image* watery = nullptr;
    float steam_round = 0;
    Mesh droid;
    std::vector<const Image*> droid_pictures;

    // Nothing: it is at home.
    const MedidroidPose* droid_of(const Fitting& piece) const {
        for (const MedidroidPose& p : droids)
            if (p.x == piece.x && p.y == piece.y) return &p;
        return nullptr;
    }
    RecyclerPose pose_of(const Recycler& r) const {
        for (const RecyclerPose& p : poses)
            if (p.x == r.x && p.y == r.y) return p;
        return {};
    }
};

// The creature in the room placed at that transform.
void draw_orophux(const Model& model, const std::vector<std::vector<const Image*>>& pictures, Transform room,
                  const OrophuxPose& creature, const std::vector<Lamp>& lamps, std::vector<WorldTriangle>& out);

// Ball, pockets and lamps in the room placed at that transform.
void draw_casino(const CasinoPose& pose, const Mesh& ball, const std::vector<const Image*>& ball_pictures,
                 const CasinoPictures& pictures, const Transform& room, const std::vector<Lamp>& lamps,
                 std::vector<WorldTriangle>& out);

// The water alone, laid over what is there.
void draw_fountain(const Camera& camera, const FountainPose& pose, const Image& picture, std::vector<Triangle>& out);

// Turns the figure whose triangles begin at first into a hologram.
void hologram(std::vector<WorldTriangle>& posed, size_t first, float round, const Image& grid);

// One colour, laid over the picture with so much of it.
const Image& solid(std::map<std::string, Image>& textures, uint32_t colour, int alpha);

// A point of the grid as the camera has it: right, down, ahead.
inline auto view_of(const Camera& camera) {
    return [right = camera.right(), down = camera.down(), forward = camera.forward(),
            eye = camera.position](const Vec3& p) {
        const Vec3 b = bend(p, eye.x), d{b.x, b.y - eye.y, b.z - eye.z};
        return Vec3{dot(d, right), dot(d, down), dot(d, forward)};
    };
}

// One pass over a model, see-through. corner: a corner of it for the camera, picture: what a triangle gets.
template <class Corner, class Picture>
void draw_model(const std::vector<WorldTriangle>& model, const std::vector<Vec3>& origins, const Corner& corner,
                const Picture& picture, bool deep, std::vector<Triangle>& over) {
    for (size_t i = 0; i < model.size(); ++i) {
        ViewCorner c[3];
        for (int k = 0; k < 3; ++k) c[k] = corner(model[i], model[i].c[k], origins[i]);
        const size_t first = over.size();
        clip_and_project(c, picture(model[i]), over, true);
        for (size_t k = first; k < over.size(); ++k) over[k].deep = deep;
    }
}

// The two passes of the exe's 0x5BD0B0: the model in a see-through grey, a little smaller and nearer to the eye, then
// the same in blue or red where the first one does not hide it: that leaves its outline.
void blueprint_model(std::vector<WorldTriangle> model, const std::vector<Vec3>& origins, bool fits,
                     std::map<std::string, Image>& textures, const Camera& camera, std::vector<Triangle>& over);

// The part of the triangle at or below the level (z points down), or the one above it.
template <class Emit>
void cut(const WorldTriangle& t, float level, bool below, const Emit& emit) {
    WorldCorner keep[4];
    int count = 0;
    for (int i = 0; i < 3; ++i) {
        const WorldCorner &a = t.c[i], &b = t.c[(i + 1) % 3];
        const float from = a.p.z - level, to = b.p.z - level;
        const bool in = below ? from >= 0 : from < 0, next = below ? to >= 0 : to < 0;
        if (in) keep[count++] = a;
        if (in == next) continue;
        const float s = from / (from - to);
        WorldCorner& c = keep[count++];
        c.p = a.p + (b.p - a.p) * s;
        c.u = a.u + (b.u - a.u) * s, c.v = a.v + (b.v - a.v) * s;
        for (size_t k = 0; k < 3; ++k) c.light[k] = a.light[k] + (b.light[k] - a.light[k]) * s;
    }
    for (int i = 2; i < count; ++i) {
        WorldTriangle piece = t;
        piece.c[0] = keep[0], piece.c[1] = keep[i - 1], piece.c[2] = keep[i];
        emit(piece);
    }
}

}  // namespace startopia
