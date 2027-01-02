#pragma once

// The mesh toolkit of the station scene, for the station*.cpp files only.

#include <array>
#include <map>
#include <string>
#include <vector>

#include "core/bytes.h"
#include "formats/pose.h"
#include "world/projection.h"
#include "world/station.h"
#include "world/world.h"

namespace startopia {

class Land;

// Set by eye against the original: the flag hangs just in front of the long wall.
constexpr float kFlagFromWall = 120;
// Measured in the original: its wall flag plays the take "flagflap" slower than the 30 frames a second of the file.
constexpr double kFlagFrameRate = 7.65;
// Where a scuzzer holds a crate, seen from itself: between the hands of its "boxstand" pose (x +-40, y 70, z -65).
// The crate is smaller there than on the floor. The exe's SCUTTER_CARRY_X, Y, Z (42, 225, 179) are not read yet.
constexpr Vec3 kCarryAt{0, 100, -35};
constexpr float kCarryScale = 0.65f;
// How far the door of a cell slides, and how far outside the room the bars of a brig's fence are.
constexpr float kCellDoorWay = 194, kFenceOut = 28;
// How high above the floor a crate lies on the analyser (the exe, 0x4D6B90).
constexpr float kAnalyserHeight = 90;

struct Transform {
    Vec3 offset{};
    float turn = 0;  // around the vertical axis, 2048 per turn
    float scale = 1;
    float pitch = 0, tilt = 0;  // around the model's y and x axis, applied before the turn

    Vec3 rotate(Vec3 p) const;
    Vec3 apply(const Vec3& p) const {
        const Vec3 q = rotate(p);
        return {q.x * scale + offset.x, q.y * scale + offset.y, q.z * scale + offset.z};
    }
};

// The hull and the lifts bring their lamps in their models. Those of the two rooms of mission 1 are not in any file:
// height, colour and range read from the running original (docs/engine/station.md).
Lamp room_lamp(const RoomPlacement& room);

struct WorldCorner {
    Vec3 p;
    float u, v;
    std::array<float, 3> light;
    Vec3 n{};  // the normal emit() lit it by, for who lights it anew; zero: unlit, or not from a model
};

struct WorldTriangle {
    WorldCorner c[3];
    const Image* texture;
    bool blend = false;
    int thing = -1;  // what the pointer finds here, in Parts::things
};

// A mesh with joints, posed anew for every picture. pictures: per submesh, nullptr where it has none.
struct Moving {
    Mesh mesh;
    Transform at;
    std::vector<const Image*> pictures;
    std::string take;
    double rate;  // frames a second
    int thing = -1;
};

// A blinking light and what it draws.
struct BlinkingLight {
    Blink rule;
    std::vector<WorldTriangle> triangles;
};

// The mesh's triangles in world coordinates; joints is null for a mesh that stands still. unlit: in the picture's own
// colours, without the lamps.
void emit(const Mesh& mesh, const std::vector<const Image*>& pictures, const Transform& at,
          const std::vector<Affine>* joints, const std::vector<Lamp>& lamps, std::vector<WorldTriangle>& out,
          bool unlit = false);

// The shadow of a plant lies on the land: a square of shadowtree.tga around its foot, 3 x size / kShadow[type] cells
// wide, cut out of the land's own triangles (the exe, 0x63B900; the widths from 0x63B750).
constexpr float kShadow[kPlantTypes] = {1.16f, 3.07f, 0.97f, 2.57f, 1.2f,  2.52f, 1.2f,  2.08f, 0.51f, 2.29f, 0.96f,
                                        2.22f, 0.94f, 2.33f, 0.56f, 3.36f, 0.78f, 1.58f, 3.6f,  3.0f,  3.0f};

void shadow(const Land& land, const Vec3& foot, float half, const Image& picture, std::vector<WorldTriangle>& out);

// Cuts a window into the wall of the hull at y: what of it is seen through there goes (the model's "plug" has its
// shape). ponytail: a rectangle, the original's is rounded at the top.
void cut_window(std::vector<WorldTriangle>& list, float y, float left, float right, float top, float bottom);

// Of the triangles from first on only what lies behind the plane through that point, where the normal points to.
void cut_off(std::vector<WorldTriangle>& list, size_t first, const Vec3& normal, const Vec3& on);

// Black, as strong as the picture's alpha times TREE_SHADOW_COLOUR (203 of 255).
void make_shadow(Image& image);

// A picture over one cell at height z, in its own colours. turn: see Builder::floor_cell.
std::array<WorldTriangle, 2> tile(int x, int y, float z, int turn, const Image& picture);

// A picture with only a part of its alpha left, and of its colour, which is weighted with it.
const Image& faded(std::map<std::string, Image>& textures, const Image& picture, int eighths);

// A patient that has burst (the exe, 0x5C7660): each of its triangles flies its own way, soon only up and down, falls,
// lies on the floor and fades.
void scatter(std::vector<WorldTriangle>& posed, size_t first, const Figure& figure,
             std::map<std::string, Image>& textures);

// A passenger of the lift (the exe, 0x5CC200): the figure itself, unlit. Leaving upwards it rises and whatever passes
// a line that comes down from its head is drawn out to a thread; leaving downwards its feet are pulled into the floor
// up to a line that rises. Arriving is the same run backwards: upwards it grows out of the floor, downwards it comes
// down from above. What is deformed darkens.
void suck(std::vector<WorldTriangle>& posed, size_t first, const Figure& figure);

// A crate being beamed down (the exe, 0x5D15D0 and 0x5D17B0): it turns solid as alpha goes from 0 to 1, and out of
// every face grows a spike, cyan at its foot and black at its tip, that lights up and goes out again.
void beam_ghost(const std::vector<WorldTriangle>& crate, const Vec3& place, float alpha, const Image& spark,
                std::map<std::string, Image>& textures, std::vector<WorldTriangle>& out);

// Collects the triangles of the segment in world coordinates.
class Builder {
public:
    Builder(const std::string& data, std::map<std::string, Image>& textures, std::map<std::string, Model>& models,
            std::vector<Lamp>& lamps, std::vector<WorldTriangle>& out, std::vector<Moving>& moving,
            std::vector<BlinkingLight>& blinking)
        : data_(data),
          textures_(textures),
          lamps_(lamps),
          out_(out),
          moving_(moving),
          blinking_(blinking),
          models_(models) {}

    // A model with a mesh "below" sits in a pit: centre gets the middle of it, seen from the model's origin.
    bool pit(const std::string& folder, const std::string& file, Vec3& centre);

    // The lamps of a model; all of them have to be known before the first surface is lit. ceiling: also the one that
    // hangs on the ceiling, of which a segment has only one though its model comes twice.
    void lamps(const std::string& folder, const std::string& file, const Transform& at, bool ceiling = true);

    // No moving parts: everything as the model has it.
    bool still = false;
    // If set: where the triangles of each model end.
    std::vector<size_t>* ends = nullptr;
    // A picture below the model's folder in place of all of its own.
    std::string skin;
    // If set: for every triangle where the origin of its model lies.
    std::vector<Vec3>* origins = nullptr;
    // If set: the picture of the faces that bring none (the arrows).
    const Image* plain = nullptr;

    // take and rate: what the meshes with joints play. blinkers: also the blinking lights that hang on the meshes.
    void model(const std::string& folder, const std::string& file, const Transform& at,
               const std::vector<std::string>& only = {}, const std::string& take = {}, double rate = 0,
               bool blinkers = true);

    // All that has been put together so far.
    std::vector<WorldTriangle>& built() { return out_; }

    // One floor tile over a cell. turn: bit 0 mirrors the picture's u, bit 1 its v, bit 2 swaps the two.
    void floor_cell(int x, int y, const std::string& folder, const std::string& name, int turn = 0);

private:
    const Image& picture_of(const std::string& folder, const std::string& name) {
        return load_texture(textures_, data_, folder, skin.empty() ? name : skin);
    }

    const Model& load(const std::string& path) {
        auto it = models_.find(path);
        if (it == models_.end()) it = models_.emplace(path, load_ssm(read_file(path))).first;
        return it->second;
    }

    std::string data_;
    std::map<std::string, Image>& textures_;
    std::vector<Lamp>& lamps_;
    std::vector<WorldTriangle>& out_;
    std::vector<Moving>& moving_;
    std::vector<BlinkingLight>& blinking_;
    std::map<std::string, Model>& models_;
};

}  // namespace startopia
