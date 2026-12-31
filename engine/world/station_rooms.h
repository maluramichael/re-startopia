#pragma once

// Which models a room is made of, for the station*.cpp files only.

#include <array>
#include <string>
#include <vector>

#include "world/station.h"
#include "world/station_mesh.h"
#include "world/world.h"

namespace startopia {

// The parts of a recycler that move, each by the name of its mesh (the exe, 0x61BC10). room: where the model lies.
struct RecyclerPart {
    const char* mesh;
    Transform at;
};
// The arm alone: its foot, the two joints and the ray, which shoots along its own -z.
std::array<RecyclerPart, 4> recycler_arm(const Transform& room, const std::array<float, 3>& angles);
std::vector<RecyclerPart> recycler_parts(const Transform& room, const RecyclerPose& pose);
// Where the flame starts, inside the ray, and how it goes on from there.
std::array<Vec3, 2> muzzle(const Transform& ray);

constexpr const char *kPrisonFolder = "prison/", *kPrisonFile = "prison double lod.SSM";

// A cell of the brig covers two by two cells and the strip before them; its model lies in the middle of the four.
Transform cell_place(const Fitting& piece);
bool covers(const Area& area, int x, int y);

// Which parts of a room of free size are put together: its blueprint shows them apart from each other.
struct FreeParts {
    bool shell = true;     // walls without the doors, and their corners
    bool floor = true;     // where no piece brings its own
    bool fittings = true;  // the furniture
    bool doors = true;
    bool leaves = true;  // of the doors, shut; in a finished room they move: view()
};
// The brig is a fence around its cells: posts on each side, a ramp in place of them at a door, and one piece for both
// sides of a corner. The doors of the cells and the bars of the fence move: view().
void build_brig(Builder& scene, const std::string& data, const RoomPlacement& room, const FreeParts& parts);

// Whether the model of the piece has a floor of its own, which leaves out the room's below it.
bool brings_floor(const std::string& piece);

// A room of free size is put together cell by cell from the pieces of one model, each made for one cell and the side
// towards -y. Its floor lies lower than the station's.
// medidroids: gets the health charts whose droid flies.
void build_free(Builder& scene, const std::string& data, const RoomPlacement& room, std::vector<Fitting>& medidroids,
                const FreeParts& parts);

// The leaves of one of its doors, as they stand.
void build_leaves(Builder& scene, const std::string& data, const std::string& room, const Fitting& door,
                  const DoorPose& pose = {});

// A room of fixed size. at: where its model lies, a pit under it shifts that. pit: it brings its own floor.
struct RigidRoom {
    Transform at;
    bool pit;
};
RigidRoom build_rigid(Builder& scene, const std::string& data, const RoomPlacement& room);

}  // namespace startopia
