#include "world/station.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <map>
#include <stdexcept>

#include "formats/dds.h"
#include "formats/pose.h"
#include "world/effects.h"
#include "world/projection.h"

namespace startopia {
namespace {

// Set by eye against the original: the flag hangs just in front of the long wall.
constexpr float kFlagFromWall = 120;
// Measured in the original: its wall flag plays the take "flagflap" slower than the 30 frames a second of the file.
constexpr double kFlagFrameRate = 7.65;

struct Transform {
    Vec3 offset{};
    int turn = 0;  // around the vertical axis, 2048 per turn; applied first

    Vec3 rotate(const Vec3& p) const {
        const float a = turn * kPi / 1024, c = std::cos(a), s = std::sin(a);
        return {p.x * c - p.y * s, p.x * s + p.y * c, p.z};
    }
    Vec3 apply(const Vec3& p) const {
        const Vec3 q = rotate(p);
        return {q.x + offset.x, q.y + offset.y, q.z + offset.z};
    }
};

// The lamps of the first segment with their colour and range, read from the running original (docs/architecture.md).
struct Lamp {
    float x, y, height;
    float colour[3];  // 0 to 255
    float range;
};
constexpr Lamp kLamps[] = {
    {2048, 4084, 1434, {248, 181, 75}, 4180},  // the hull's own, high in the middle
    {1536, 4096, 512, {204, 204, 204}, 3000},  // energy collector
    {3328, 4096, 300, {153, 204, 255}, 3000},  // collector node
    {3642, 501, 320, {255, 255, 255}, 500},    // the two locks
    {456, 7691, 320, {255, 255, 255}, 500},   {153, 219, 187, {255, 132, 0}, 379},  // four lift lamps
    {871, 219, 187, {255, 132, 0}, 379},      {3228, 7973, 187, {255, 132, 0}, 379},
    {3944, 7973, 187, {255, 132, 0}, 379},
};

// The floor: the original bakes it on the CPU. A grey base plus every lamp, falling off evenly to its range, whatever
// the angle it comes from.
std::array<float, 3> floor_light(const Vec3& p) {
    std::array<float, 3> light{60 / 255.0f, 60 / 255.0f, 60 / 255.0f};
    const Vec3 at = bend(p, 0);
    for (const Lamp& lamp : kLamps) {
        const Vec3 l = bend({lamp.x, lamp.y, -lamp.height}, 0), d{l.x - at.x, l.y - at.y, l.z - at.z};
        const float fade = 1 - std::sqrt(dot(d, d)) / lamp.range;
        if (fade <= 0) continue;
        for (int i = 0; i < 3; ++i) light[i] += 0.8f * fade * lamp.colour[i] / 255;
    }
    // Clipped at the corner, not after the interpolation.
    for (float& v : light) v = std::min(v, 1.0f);
    return light;
}

// Models: the original leaves them to Direct3D 7. Ambient 0x33, point lamps with 1 / (5 distance / range), cut off at
// the range, times the angle between face and lamp.
std::array<float, 3> mesh_light(const Vec3& p, const Vec3& normal) {
    std::array<float, 3> light{0.2f, 0.2f, 0.2f};
    const Vec3 at = bend(p, 0);
    const float a = p.x / kRingRadius, c = std::cos(a), s = std::sin(a);
    const Vec3 n{normal.x * c + normal.z * s, normal.y, normal.z * c - normal.x * s};
    const float length = std::sqrt(dot(n, n));
    for (const Lamp& lamp : kLamps) {
        const Vec3 l = bend({lamp.x, lamp.y, -lamp.height}, 0), d{l.x - at.x, l.y - at.y, l.z - at.z};
        const float distance = std::sqrt(dot(d, d));
        if (distance >= lamp.range || distance <= 0 || length <= 0) continue;
        const float facing = std::max(0.0f, dot(n, d) / (distance * length));
        for (int i = 0; i < 3; ++i) light[i] += facing * lamp.range / (5 * distance) * lamp.colour[i] / 255;
    }
    for (float& v : light) v = std::min(v, 1.0f);
    return light;
}

struct WorldCorner {
    Vec3 p;
    float u, v;
    std::array<float, 3> light;
};

struct WorldTriangle {
    WorldCorner c[3];
    const Image* texture;
    bool blend = false;
};

// A mesh with joints, posed anew for every picture. pictures: per submesh, nullptr where it has none.
struct Moving {
    Mesh mesh;
    Transform at;
    std::vector<const Image*> pictures;
    std::string take;
    double rate;  // frames a second
};

// A light that blinks, a mesh named "name*50/100+33": lit while (place + 4 * rounds of the game + 33) % 100 is at
// most 50, the game doing 6 rounds a second. place shifts it by where its model stands along the ring.
struct Blink {
    int on, period, shift;
    std::vector<WorldTriangle> triangles;

    bool lit(double seconds) const { return (std::llround(std::max(seconds, 0.0) * 24) + shift) % period <= on; }
};

Blink blink(const std::string& name, const Vec3& place) {
    int on = 0, period = 0, offset = 0;
    const size_t star = name.find('*');
    if (std::sscanf(name.c_str() + star, "*%d/%d+%d", &on, &period, &offset) != 3 || period <= 0 || offset < 0)
        throw std::runtime_error("unreadable blinking mesh name " + name);
    const int x = static_cast<int>(std::lround(bend(place, 0).x));
    return {on, period, (((x / 2 + x) & 0xFFF) * period >> 12) + offset, {}};
}

// The mesh's triangles in world coordinates; joints is null for a mesh that stands still. unlit: in the picture's own
// colours, without the lamps.
void emit(const Mesh& mesh, const std::vector<const Image*>& pictures, const Transform& at,
          const std::vector<Affine>* joints, std::vector<WorldTriangle>& out, bool unlit = false) {
    for (size_t k = 0; k < mesh.submeshes.size(); ++k) {
        if (!pictures[k]) continue;
        const Submesh& s = mesh.submeshes[k];
        for (const Face& f : s.faces) {
            WorldTriangle t{{}, pictures[k]};
            for (int i = 0; i < 3; ++i) {
                const Vertex& in = s.vertices[f.vertex[i]];
                const Vec3 p = joints ? skin_point(mesh, *joints, in.point) : mesh.points[in.point];
                const Vec3 n = at.rotate(joints ? skin_normal(mesh, *joints, in.point, in.normal) : in.normal);
                const Vec3 world = at.apply(p);
                t.c[i] = {world, in.u, in.v, unlit ? std::array<float, 3>{1, 1, 1} : mesh_light(world, n)};
            }
            t.blend = pictures[k]->translucent;
            out.push_back(t);
        }
    }
}

// Collects the triangles of the segment in world coordinates.
class Builder {
public:
    Builder(const std::string& data, std::map<std::string, Image>& textures, std::vector<WorldTriangle>& out,
            std::vector<Moving>& moving, std::vector<Blink>& blinking)
        : data_(data), textures_(textures), out_(out), moving_(moving), blinking_(blinking) {}

    // take and rate: what the meshes with joints play. blinkers: also the blinking lights that hang on the meshes.
    void model(const std::string& folder, const std::string& file, const Transform& at,
               const std::vector<std::string>& only = {}, const std::string& take = {}, double rate = 0,
               bool blinkers = true) {
        for (const Mesh& mesh : load(folder + file).meshes) {
            const bool blinks = mesh.name.find('*') != std::string::npos;
            if (blinks && !blinkers) continue;
            // A blinking light goes by the mesh it hangs on.
            const std::string& part = blinks ? mesh.parent : mesh.name;
            if (!only.empty() && std::find(only.begin(), only.end(), part) == only.end()) continue;
            if (blinks) {
                Blink light = blink(mesh.name, at.offset);
                for (size_t k = 0; k < mesh.submeshes.size(); ++k) {
                    const Submesh& s = mesh.submeshes[k];
                    if (s.texture.empty()) continue;
                    // "si" pictures (self illumination) are added to what is behind them, the lamps' cover it.
                    const bool glows = s.texture.find("si0") != std::string::npos;
                    // emit() leaves out the submeshes that have no picture here.
                    std::vector<const Image*> picture(mesh.submeshes.size());
                    picture[k] = &(glows ? load_glow : load_texture)(textures_, data_, folder, s.texture);
                    const size_t first = light.triangles.size();
                    emit(mesh, picture, at, nullptr, light.triangles, true);
                    for (size_t i = first; i < light.triangles.size(); ++i) light.triangles[i].blend = glows;
                }
                blinking_.push_back(std::move(light));
                continue;
            }
            std::vector<const Image*> pictures;
            pictures.reserve(mesh.submeshes.size());
            for (const Submesh& s : mesh.submeshes)
                pictures.push_back(s.texture.empty() ? nullptr : &load_texture(textures_, data_, folder, s.texture));
            if (!take.empty() && !mesh.animation.joints.empty())
                moving_.push_back({mesh, at, pictures, take, rate});
            else
                emit(mesh, pictures, at, nullptr, out_);
        }
    }

    // One floor tile over a cell. turn: bit 0 mirrors the picture's u, bit 1 its v, bit 2 swaps the two.
    void floor_cell(int x, int y, const std::string& folder, const std::string& name, int turn = 0) {
        const Image& picture = load_texture(textures_, data_, folder, name);
        WorldCorner c[4];
        for (int i = 0; i < 4; ++i) {
            const int cx = i == 1 || i == 2, cy = i >= 2;
            const int u = (turn & 4 ? cy : cx) ^ (turn & 1), v = (turn & 4 ? cx : cy) ^ (turn >> 1 & 1);
            const Vec3 p{static_cast<float>(x + cx) * kCellSize, static_cast<float>(y + cy) * kCellSize, 0};
            c[i] = {p, static_cast<float>(u), static_cast<float>(v), floor_light(p)};
        }
        // Clockwise seen from above, the front side.
        out_.push_back({{c[0], c[2], c[1]}, &picture, picture.translucent});
        out_.push_back({{c[0], c[3], c[2]}, &picture, picture.translucent});
    }

private:
    const Model& load(const std::string& path) {
        auto it = models_.find(path);
        if (it == models_.end()) it = models_.emplace(path, load_ssm(read_file(path))).first;
        return it->second;
    }

    std::string data_;
    std::map<std::string, Image>& textures_;
    std::vector<WorldTriangle>& out_;
    std::vector<Moving>& moving_;
    std::vector<Blink>& blinking_;
    std::map<std::string, Model> models_;
};

struct FloorPiece {
    const char* name = nullptr;
    int turn = 0;
};

// The red line the original paints on the floor around a room: straight pieces on the four sides, corners between
// them. dx, dy: the cell, counted from the room's first one.
FloorPiece outline(int dx, int dy, int along, int across) {
    const bool left = dx == -1, right = dx == along, top = dy == -1, bottom = dy == across;
    const bool inside_x = dx >= 0 && dx < along, inside_y = dy >= 0 && dy < across;
    if (top && inside_x) return {"deck13.tga", 0};
    if (bottom && inside_x) return {"deck13.tga", 3};
    if (left && inside_y) return {"deck13.tga", 5};
    if (right && inside_y) return {"deck13.tga", 6};
    if (top && left) return {"deck09.tga", 3};
    if (top && right) return {"deck09.tga", 5};
    if (bottom && left) return {"deck09.tga", 6};
    if (bottom && right) return {"deck09.tga", 0};
    return {};
}

}  // namespace

Footprint room_footprint(const RoomPlacement& room) {
    Footprint f;
    if (room.type == "collector")
        f = {6, 8};
    else if (room.type == "collector_node")
        f = {2, 2};
    else
        throw std::runtime_error("unknown room type " + room.type);
    if (room.quarter_turns % 2) std::swap(f.along, f.across);
    return f;
}

Vec3 room_position(const RoomPlacement& room) {
    const Footprint f = room_footprint(room);
    return {(room.x + f.along / 2.0f) * kCellSize, (room.y + f.across / 2.0f) * kCellSize, 0};
}

Vec3 portable_position(const PortablePlacement& portable) {
    return {(portable.x + 0.5f) * kCellSize, (portable.y + 0.5f) * kCellSize, 0};
}

struct StationScene::Parts {
    std::map<std::string, Image> textures;
    std::vector<WorldTriangle> triangles, opening;
    std::vector<Moving> moving;
    std::vector<Blink> blinking;
    std::unique_ptr<Effects> effects;
};

StationScene::~StationScene() = default;

StationScene::StationScene(const std::string& game_dir, const MissionStart& start, uint32_t level_seed) {
    auto parts = std::make_unique<Parts>();
    const std::string data = game_dir + "/data/";
    Builder scene(data, parts->textures, parts->triangles, parts->moving, parts->blinking);
    std::vector<Vec3> collectors, nodes;

    // The inside of a segment is one model, centred on the middle of the floor, with the long wall on the -y side and
    // the end wall with its two doors on the +x side. The other two walls are the same ones turned around.
    for (const int turn : {0, 1024}) {
        Transform at;
        at.turn = turn;
        at.offset = {kSegmentCellsAlong * kCellSize / 2, kSegmentCellsAcross * kCellSize / 2, 0};
        // The doors are shut and locked: the neighbouring segments are not the player's yet. The blinking windows are
        // one model half each, so they come once.
        scene.model(data + "hull double height/", "hull with lock.SSM", at,
                    {"hull", "ceiling", "segment", "door left", "door right", "lock", "red"}, {}, 0, turn == 0);
    }
    // The platforms of the two lifts, one against each long wall.
    for (const auto& [x, y, turn] : {std::array{512, 256, 0}, std::array{3584, 7936, 1024}}) {
        Transform at;
        at.turn = turn;
        at.offset = {static_cast<float>(x), static_cast<float>(y), 0};
        // Without "lifthood", which the original draws only while the lift runs (assumed).
        scene.model(data + "Lift/", "lift.ssm", at, {"lift"});
    }
    Transform flag;
    flag.offset = {kSegmentCellsAlong * kCellSize / 2, kFlagFromWall, 0};
    scene.model(data + "wallflag/", "wallflag.SSM", flag, {"pod", "flag"}, "flagflap", kFlagFrameRate);

    std::vector<bool> covered(kSegmentCellsAlong * kSegmentCellsAcross);
    // What gets a red line around it: every room and the two lifts, which every segment has in these places.
    struct Area {
        int x, y, along, across;
    };
    std::vector<Area> outlined{{0, 0, 3, 2}, {13, 30, 3, 2}};
    for (const RoomPlacement& room : start.rooms) {
        if (room.deck != Deck::kSub) continue;
        const Footprint f = room_footprint(room);
        outlined.push_back({room.x, room.y, f.along, f.across});
        for (int y = room.y; y < room.y + f.across && y < kSegmentCellsAcross; ++y)
            for (int x = room.x; x < room.x + f.along && x < kSegmentCellsAlong; ++x)
                covered.at(y * kSegmentCellsAlong + x) = true;
        Transform at;
        at.turn = room.quarter_turns * 512;
        at.offset = room_position(room);
        if (room.type == "collector") {
            scene.model(data + "Collector/", "collector.SSM", at);
            collectors.push_back(at.offset);
        } else {
            scene.model(data + "flag/", "flag.SSM", at);
            nodes.push_back(at.offset);
        }
    }
    parts->effects = std::make_unique<Effects>(data, parts->textures, std::move(collectors), std::move(nodes));
    const std::vector<FloorCell> floor = lay_floor(level_seed);
    const std::string flooring = data + "flooring/", red = flooring + "multiplayer/player1/lower deck/";
    for (int y = 0; y < kSegmentCellsAcross; ++y)
        for (int x = 0; x < kSegmentCellsAlong; ++x) {
            if (covered[y * kSegmentCellsAlong + x]) continue;
            FloorPiece piece;
            for (const Area& a : outlined)
                if (!piece.name) piece = outline(x - a.x, y - a.y, a.along, a.across);
            const FloorCell& cell = floor[y * kDeckCellsAlong + x];
            const std::string number = std::to_string(cell.tile);
            const std::string tile = "deck" + std::string(2 - number.size(), '0') + number + ".tga";
            if (piece.name)
                scene.floor_cell(x, y, red, piece.name, piece.turn);
            else
                scene.floor_cell(x, y, flooring, tile, cell.turn);
            // The rail along the two long walls lies on top; where the picture is see-through the tile shows.
            if (x == 0) scene.floor_cell(x, y, flooring, "door track alpha.tga", 5);
            if (x == kSegmentCellsAlong - 1) scene.floor_cell(x, y, flooring, "door track alpha.tga", 6);
        }

    Builder crates(data, parts->textures, parts->opening, parts->moving, parts->blinking);
    for (const PortablePlacement& portable : start.portables) {
        if (portable.deck != Deck::kSub) continue;
        Transform at;
        at.turn = portable.angle;
        at.offset = portable_position(portable);
        crates.model(data + "Cargo/", "crate.SSM", at);
    }
    parts_ = std::move(parts);
}

std::vector<Triangle> StationScene::view(const Camera& camera, double seconds, bool opening) const {
    const Vec3 right = camera.right(), down = camera.down(), forward = camera.forward(), eye = camera.position;
    std::vector<Triangle> out;
    out.reserve(parts_->triangles.size());
    const auto add = [&](const WorldTriangle& t) {
        ViewCorner c[3];
        for (int i = 0; i < 3; ++i) {
            const WorldCorner& in = t.c[i];
            // Bent around the ring, seen from the camera's place on it.
            const Vec3 b = bend(in.p, eye.x), d{b.x, b.y - eye.y, b.z - eye.z};
            c[i] = {{dot(d, right), dot(d, down), dot(d, forward)}, in.u, in.v, in.light};
        }
        clip_and_project(c, t.texture, out, t.blend);
    };
    for (const WorldTriangle& t : parts_->triangles) add(t);
    if (opening)
        for (const WorldTriangle& t : parts_->opening) add(t);
    std::vector<WorldTriangle> posed;
    for (const Moving& m : parts_->moving) {
        const std::vector<Affine> joints =
            pose(m.mesh.animation, take_moment(m.mesh.animation, m.take, seconds * m.rate));
        emit(m.mesh, m.pictures, m.at, &joints, posed);
    }
    for (const WorldTriangle& t : posed) add(t);
    // See-through surfaces write no depth: they go over everything solid.
    std::stable_partition(out.begin(), out.end(), [](const Triangle& t) { return !t.blend; });
    // Lights last: added colour goes over what is already there.
    for (const Blink& light : parts_->blinking)
        if (light.lit(seconds))
            for (const WorldTriangle& t : light.triangles) add(t);
    parts_->effects->add(camera, seconds, out);
    return out;
}

Image render_station(const std::string& game_dir, const MissionStart& start) {
    Image out(kSceneWidth, kSceneHeight);
    const StationScene scene(game_dir, start);
    draw_scene(scene.view(Camera()), out);
    return out;
}

}  // namespace startopia
