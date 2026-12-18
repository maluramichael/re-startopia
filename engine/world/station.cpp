#include "world/station.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <stdexcept>

#include "formats/dds.h"
#include "gfx/raster.h"

namespace startopia {
namespace {

constexpr float kPi = 3.14159265f;
// Set by eye against the original: the flag hangs just in front of the long wall; light on the floor.
constexpr float kFlagFromWall = 120, kFloorLight = 0.7f;

// Fitted to the floor corners of the original's picture (docs/architecture.md). z is the height above the floor,
// negative because the models have z pointing down. The camera looks towards smaller y.
struct Viewpoint {
    Vec3 position{2160, 8240, -1955};
    float yaw = -0.028f, pitch = 0.313f, focal = 590;
} const kStartView;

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

float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

class Scene {
public:
    Scene(Image& target, const std::string& data) : data_(data), raster_(target) {
        raster_.cutout = true;
        const float cy = std::cos(kStartView.yaw), sy = std::sin(kStartView.yaw);
        const float cp = std::cos(kStartView.pitch), sp = std::sin(kStartView.pitch);
        forward_ = {sy * cp, -cy * cp, sp};
        right_ = {cy, sy, 0};
        down_ = {-sy * sp, cy * sp, cp};
    }

    void model(const std::string& folder, const std::string& file, const Transform& at,
               const std::vector<std::string>& only = {}) {
        for (const Mesh& mesh : load(folder + file).meshes) {
            // "name*50/100+33" are the blinking window lights; they need the animation clock.
            if (mesh.name.find('*') != std::string::npos) continue;
            if (!only.empty() && std::find(only.begin(), only.end(), mesh.name) == only.end()) continue;
            for (const Submesh& s : mesh.submeshes) {
                if (s.texture.empty()) continue;
                const Image& picture = texture(folder, s.texture);
                for (const Face& f : s.faces) {
                    Corner c[3];
                    for (int i = 0; i < 3; ++i) {
                        const Vertex& in = s.vertices[f.vertex[i]];
                        const Vec3 n = at.rotate(in.normal);
                        // Set by eye: the lights of the original are not reconstructed.
                        const float light = 0.45f + 0.35f * std::max(0.0f, -n.z) + 0.15f * std::abs(n.x);
                        c[i] = {view(at.apply(mesh.points[in.point])), in.u, in.v, light};
                    }
                    triangle(c, picture);
                }
            }
        }
    }

    // One floor tile over a cell.
    void floor_cell(int x, int y, const std::string& folder, const std::string& name) {
        const Image& picture = texture(folder, name);
        Corner c[4];
        for (int i = 0; i < 4; ++i) {
            const float u = i == 1 || i == 2 ? 1.0f : 0.0f, v = i >= 2 ? 1.0f : 0.0f;
            c[i] = {view({(x + u) * kCellSize, (y + v) * kCellSize, 0}), u * 0.999f, v * 0.999f, kFloorLight};
        }
        // Clockwise seen from above, the front side.
        const Corner first[3] = {c[0], c[2], c[1]}, second[3] = {c[0], c[3], c[2]};
        triangle(first, picture);
        triangle(second, picture);
    }

private:
    static constexpr float kNear = 64;

    struct Corner {
        Vec3 p;  // view space: right, down, forward
        float u, v, light;
    };

    Vec3 view(const Vec3& world) const {
        const Vec3 d{world.x - kStartView.position.x, world.y - kStartView.position.y, world.z - kStartView.position.z};
        return {dot(d, right_), dot(d, down_), dot(d, forward_)};
    }

    static RasterVertex project(const Corner& c) {
        RasterVertex out;
        out.q = 1 / c.p.z;
        out.x = 320 + kStartView.focal * c.p.x * out.q;
        out.y = 240 + kStartView.focal * c.p.y * out.q;
        out.depth = out.q;
        out.u = c.u;
        out.v = c.v;
        for (float& l : out.light) l = c.light;
        return out;
    }

    void triangle(const Corner (&c)[3], const Image& picture) {
        // Cut off what lies behind the camera.
        Corner kept[4];
        int count = 0;
        for (int i = 0; i < 3; ++i) {
            const Corner &a = c[i], &b = c[(i + 1) % 3];
            if (a.p.z >= kNear) kept[count++] = a;
            if ((a.p.z >= kNear) != (b.p.z >= kNear)) {
                const float t = (kNear - a.p.z) / (b.p.z - a.p.z);
                const auto mix = [t](float x, float y) { return x + (y - x) * t; };
                kept[count++] = {
                    {mix(a.p.x, b.p.x), mix(a.p.y, b.p.y), kNear}, mix(a.u, b.u), mix(a.v, b.v), mix(a.light, b.light)};
            }
        }
        for (int i = 2; i < count; ++i) {
            const RasterVertex v[3] = {project(kept[0]), project(kept[i - 1]), project(kept[i])};
            // Only the front side of a face is seen: the near walls open the view into the segment.
            const float area = (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[2].x - v[0].x) * (v[1].y - v[0].y);
            if (area < 0) raster_.triangle(v, picture, nullptr, 0);
        }
    }

    const Model& load(const std::string& path) {
        auto it = models_.find(path);
        if (it == models_.end()) it = models_.emplace(path, load_ssm(read_file(path))).first;
        return it->second;
    }
    // Beside the model, else one of the textures all models share in data/.
    const Image& texture(const std::string& folder, const std::string& name) {
        std::string path = folder + name + ".ddt";
        if (!std::ifstream(path)) path = data_ + name + ".ddt";
        auto it = textures_.find(path);
        if (it == textures_.end()) it = textures_.emplace(path, decode_dds(read_file(path))).first;
        return it->second;
    }

    std::string data_;
    Raster raster_;
    Vec3 forward_, right_, down_;
    std::map<std::string, Model> models_;
    std::map<std::string, Image> textures_;
};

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

Image render_station(const std::string& game_dir, const MissionStart& start) {
    Image out(640, 480);
    std::fill(out.px.begin(), out.px.end(), 0xFF000000u);
    const std::string data = game_dir + "/data/";
    Scene scene(out, data);

    // The inside of a segment is one model, centred on the middle of the floor, with the long wall on the -y side and
    // the end wall with its two doors on the +x side. The other two walls are the same ones turned around.
    for (const int turn : {0, 1024}) {
        Transform at;
        at.turn = turn;
        at.offset = {kSegmentCellsAlong * kCellSize / 2, kSegmentCellsAcross * kCellSize / 2, 0};
        // The doors are shut and locked: the neighbouring segments are not the player's yet.
        scene.model(data + "hull2/", "hull with lock.SSM", at,
                    {"hull", "ceiling", "segment", "door left", "door right", "lock", "red"});
    }
    Transform flag;
    flag.offset = {kSegmentCellsAlong * kCellSize / 2, kFlagFromWall, 0};
    scene.model(data + "wallflag/", "wallflag.SSM", flag, {"pod", "flag"});

    std::vector<bool> covered(kSegmentCellsAlong * kSegmentCellsAcross);
    for (const RoomPlacement& room : start.rooms) {
        if (room.deck != Deck::kSub) continue;
        const Footprint f = room_footprint(room);
        for (int y = room.y; y < room.y + f.across && y < kSegmentCellsAcross; ++y)
            for (int x = room.x; x < room.x + f.along && x < kSegmentCellsAlong; ++x)
                covered.at(y * kSegmentCellsAlong + x) = true;
        Transform at;
        at.turn = room.quarter_turns * 512;
        at.offset = room_position(room);
        if (room.type == "collector")
            scene.model(data + "Collector/", "collector.SSM", at);
        else
            scene.model(data + "flag/", "flag.SSM", at);
    }
    // ponytail: every free cell gets the plain tile; the original sprinkles the other deckNN tiles differently on
    // every run.
    for (int y = 0; y < kSegmentCellsAcross; ++y)
        for (int x = 0; x < kSegmentCellsAlong; ++x)
            if (!covered[y * kSegmentCellsAlong + x]) scene.floor_cell(x, y, data + "flooring/", "deck00.tga");

    for (const PortablePlacement& portable : start.portables) {
        if (portable.deck != Deck::kSub) continue;
        Transform at;
        at.turn = portable.angle;
        at.offset = portable_position(portable);
        scene.model(data + "Cargo/", "crate.SSM", at);
    }
    return out;
}

}  // namespace startopia
