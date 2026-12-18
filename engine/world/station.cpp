#include "world/station.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <stdexcept>

#include "formats/dds.h"
#include "formats/pose.h"

namespace startopia {
namespace {

constexpr float kPi = 3.14159265f;
// Set by eye against the original: the flag hangs just in front of the long wall; light on the floor.
constexpr float kFlagFromWall = 120, kFloorLight = 0.7f;
// Measured in the original: its wall flag plays the take "flagflap" slower than the 30 frames a second of the file.
constexpr double kFlagFrameRate = 7.65;
// The grid is a ring: sixteen segments of sixteen cells close the circle, and the floor rises along it.
constexpr float kRingRadius = 16 * 16 * kCellSize / (2 * kPi);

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

struct WorldCorner {
    Vec3 p;
    float u, v, light;
};

struct WorldTriangle {
    WorldCorner c[3];
    const Image* texture;
};

// A mesh with joints, posed anew for every picture. pictures: per submesh, nullptr where it has none.
struct Moving {
    Mesh mesh;
    Transform at;
    std::vector<const Image*> pictures;
    std::string take;
    double rate;  // frames a second
};

// The mesh's triangles in world coordinates; joints is null for a mesh that stands still.
void emit(const Mesh& mesh, const std::vector<const Image*>& pictures, const Transform& at,
          const std::vector<Affine>* joints, std::vector<WorldTriangle>& out) {
    for (size_t k = 0; k < mesh.submeshes.size(); ++k) {
        if (!pictures[k]) continue;
        const Submesh& s = mesh.submeshes[k];
        for (const Face& f : s.faces) {
            WorldTriangle t{{}, pictures[k]};
            for (int i = 0; i < 3; ++i) {
                const Vertex& in = s.vertices[f.vertex[i]];
                const Vec3 p = joints ? skin_point(mesh, *joints, in.point) : mesh.points[in.point];
                const Vec3 n = at.rotate(joints ? skin_normal(mesh, *joints, in.point, in.normal) : in.normal);
                // Set by eye: the lights of the original are not reconstructed.
                const float light = 0.45f + 0.35f * std::max(0.0f, -n.z) + 0.15f * std::abs(n.x);
                t.c[i] = {at.apply(p), in.u, in.v, light};
            }
            out.push_back(t);
        }
    }
}

// Collects the triangles of the segment in world coordinates.
class Builder {
public:
    Builder(const std::string& data, std::map<std::string, Image>& textures, std::vector<WorldTriangle>& out,
            std::vector<Moving>& moving)
        : data_(data), textures_(textures), out_(out), moving_(moving) {}

    // take and rate: what the meshes with joints play.
    void model(const std::string& folder, const std::string& file, const Transform& at,
               const std::vector<std::string>& only = {}, const std::string& take = {}, double rate = 0) {
        for (const Mesh& mesh : load(folder + file).meshes) {
            // "name*50/100+33" are the blinking window lights; they need the animation clock.
            if (mesh.name.find('*') != std::string::npos) continue;
            if (!only.empty() && std::find(only.begin(), only.end(), mesh.name) == only.end()) continue;
            std::vector<const Image*> pictures;
            pictures.reserve(mesh.submeshes.size());
            for (const Submesh& s : mesh.submeshes)
                pictures.push_back(s.texture.empty() ? nullptr : &texture(folder, s.texture));
            if (!take.empty() && !mesh.animation.joints.empty())
                moving_.push_back({mesh, at, pictures, take, rate});
            else
                emit(mesh, pictures, at, nullptr, out_);
        }
    }

    // One floor tile over a cell.
    void floor_cell(int x, int y, const std::string& folder, const std::string& name) {
        const Image& picture = texture(folder, name);
        WorldCorner c[4];
        for (int i = 0; i < 4; ++i) {
            const float u = i == 1 || i == 2 ? 1.0f : 0.0f, v = i >= 2 ? 1.0f : 0.0f;
            c[i] = {{(x + u) * kCellSize, (y + v) * kCellSize, 0}, u * 0.999f, v * 0.999f, kFloorLight};
        }
        // Clockwise seen from above, the front side.
        out_.push_back({{c[0], c[2], c[1]}, &picture});
        out_.push_back({{c[0], c[3], c[2]}, &picture});
    }

private:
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
    std::map<std::string, Image>& textures_;
    std::vector<WorldTriangle>& out_;
    std::vector<Moving>& moving_;
    std::map<std::string, Model> models_;
};

struct ViewCorner {
    Vec3 p;  // view space: right, down, forward
    float u, v, light;
};

RasterVertex project(const ViewCorner& c) {
    RasterVertex out;
    out.q = 1 / c.p.z;
    out.x = kSceneWidth / 2.0f + Camera::kFocal * c.p.x * out.q;
    out.y = kSceneHeight / 2.0f + Camera::kFocal * c.p.y * out.q;
    out.depth = out.q;
    out.u = c.u;
    out.v = c.v;
    for (float& l : out.light) l = c.light;
    return out;
}

void clip_and_project(const ViewCorner (&c)[3], const Image* picture, std::vector<Triangle>& out) {
    // Cut off what lies behind the camera.
    ViewCorner kept[4];
    int count = 0;
    for (int i = 0; i < 3; ++i) {
        const ViewCorner &a = c[i], &b = c[(i + 1) % 3];
        if (a.p.z >= kNear) kept[count++] = a;
        if ((a.p.z >= kNear) != (b.p.z >= kNear)) {
            const float t = (kNear - a.p.z) / (b.p.z - a.p.z);
            const auto mix = [t](float x, float y) { return x + (y - x) * t; };
            kept[count++] = {
                {mix(a.p.x, b.p.x), mix(a.p.y, b.p.y), kNear}, mix(a.u, b.u), mix(a.v, b.v), mix(a.light, b.light)};
        }
    }
    for (int i = 2; i < count; ++i) {
        const Triangle t{{project(kept[0]), project(kept[i - 1]), project(kept[i])}, picture};
        // Only the front side of a face is seen: the near walls open the view into the segment.
        const float area =
            (t.v[1].x - t.v[0].x) * (t.v[2].y - t.v[0].y) - (t.v[2].x - t.v[0].x) * (t.v[1].y - t.v[0].y);
        if (area < 0) out.push_back(t);
    }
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
    std::vector<WorldTriangle> triangles;
    std::vector<Moving> moving;
};

StationScene::~StationScene() = default;

StationScene::StationScene(const std::string& game_dir, const MissionStart& start) {
    auto parts = std::make_unique<Parts>();
    const std::string data = game_dir + "/data/";
    Builder scene(data, parts->textures, parts->triangles, parts->moving);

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
    scene.model(data + "wallflag/", "wallflag.SSM", flag, {"pod", "flag"}, "flagflap", kFlagFrameRate);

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
    parts_ = std::move(parts);
}

std::vector<Triangle> StationScene::view(const Camera& camera, double seconds) const {
    const Vec3 right = camera.right(), down = camera.down(), forward = camera.forward(), eye = camera.position;
    std::vector<Triangle> out;
    out.reserve(parts_->triangles.size());
    const auto add = [&](const WorldTriangle& t) {
        ViewCorner c[3];
        for (int i = 0; i < 3; ++i) {
            const WorldCorner& in = t.c[i];
            // Bent around the ring, seen from the camera's place on it.
            const float angle = (in.p.x - eye.x) / kRingRadius, radius = kRingRadius + in.p.z;
            const Vec3 d{radius * std::sin(angle), in.p.y - eye.y, radius * std::cos(angle) - kRingRadius - eye.z};
            c[i] = {{dot(d, right), dot(d, down), dot(d, forward)}, in.u, in.v, in.light};
        }
        clip_and_project(c, t.texture, out);
    };
    for (const WorldTriangle& t : parts_->triangles) add(t);
    std::vector<WorldTriangle> posed;
    for (const Moving& m : parts_->moving) {
        const std::vector<Affine> joints =
            pose(m.mesh.animation, take_moment(m.mesh.animation, m.take, seconds * m.rate));
        emit(m.mesh, m.pictures, m.at, &joints, posed);
    }
    for (const WorldTriangle& t : posed) add(t);
    return out;
}

Image render_station(const std::string& game_dir, const MissionStart& start) {
    Image out(kSceneWidth, kSceneHeight);
    const StationScene scene(game_dir, start);
    draw_scene(scene.view(Camera()), out);
    return out;
}

}  // namespace startopia
