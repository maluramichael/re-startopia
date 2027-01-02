// What lights a disco, for the station*.cpp files and their tests: eight coloured spots, the dots of a mirror ball and
// the lamps under its flying lights.
#pragma once

#include <array>
#include <vector>

#include "world/effects.h"
#include "world/station.h"
#include "world/station_mesh.h"

namespace startopia {

// A spotlight that turns with the droid it hangs on.
struct DiscoSpot {
    Vec3 at, towards;  // grid coordinates, z down; the direction has length 1
    std::array<float, 3> colour;
};
// Red, green, blue and yellow for each of the last two lights. The first one throws none, its dots take its place.
std::array<DiscoSpot, 8> disco_spots(const DiscoPose& disco);

// What falls on a corner with that normal, 0 to 1. Nothing else lights the room, its guests and what flies there.
std::array<float, 3> disco_light(const Vec3& p, const Vec3& normal, const std::array<DiscoSpot, 8>& spots);

// Lights the triangles from first on anew, those that emit() left unlit stay as they are.
void light_by_disco(std::vector<WorldTriangle>& list, size_t first, const DiscoPose& disco);
// Adds the coloured dots over the solid ones from first on.
void sparkle(std::vector<WorldTriangle>& list, size_t first, const DiscoPose& disco, const Image& dots);

// The lamps themselves.
void disco_lamps(const Effects& effects, const Camera& camera, const DiscoPose& disco, std::vector<Triangle>& out);

// The disco in whose cells that place lies, nullptr: none.
const DiscoPose* disco_around(const std::vector<DiscoPose>& discos, const Vec3& place);

}  // namespace startopia
