// Placement, light and blending are read from the Direct3D 7 calls of the running original on the bio deck (`trace` in
// docs/oracle.md). Coordinates are those of the station grid: x along the ring, y across the tube, z pointing down.
#include "world/exterior.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <stdexcept>

#include "formats/ssm.h"
#include "world/projection.h"

namespace startopia {
namespace {

constexpr int kSegments = 16;
constexpr float kSegmentLength = 4096;
// The hull is scaled across by 1.02 and moved back by 95.
constexpr float kAcross = 1.02f, kHullShift = 95;
// The bio doors stand this far behind a segment boundary, on the middle of the tube.
constexpr float kDoorAlong = 125, kMiddle = 4096;
constexpr float kHubAcross = 4001;
// The sky is drawn this much further out than the model says, so that it is behind everything. Seen from the camera in
// its middle that changes nothing.
constexpr float kSkyScale = 10;

// Where the light comes from before space has turned, and the light that is everywhere: reddish outside, grey inside
// the player's segment.
constexpr Vec3 kSun{0.58258f, -0.58258f, 0.58258f};
constexpr std::array<float, 3> kOutside{76 / 255.0f, 25 / 255.0f, 35 / 255.0f};
constexpr std::array<float, 3> kInside{76 / 255.0f, 76 / 255.0f, 76 / 255.0f};

struct Corner {
    Vec3 p, n;
    float u, v;
};

struct Face3 {
    Corner c[3];
    const Image* texture;
    bool blend;
    const std::array<float, 3>* ambient;  // nullptr: not lit
};

// A blinking light of the hull (flat grid) or of the hub (from the ring's centre).
struct OutsideLight {
    Blink rule;
    std::vector<Face3> faces;
};

// Part of a segment's hull on the flat grid, bent for every picture.
struct HullPart {
    std::vector<Face3> solid, glass;
};

// Whole where the segment is held, else derelict.
struct HullState {
    HullPart upper, lower;  // lower: the mesh "outer lower", the skin of the two decks below
    // The floor plates lie just below the lowest land, but each is so long that its middle stays flat above the bent
    // deck. The original draws them only in segments without an owner, where it draws no land (0x6A7FA2).
    std::vector<Face3> floor;
    std::vector<OutsideLight> lights;
};

// The lock panel at one end of a segment, facing into it.
struct LockPanel {
    HullPart panel, red, green;
};

struct Segment {
    HullState whole, derelict;
    std::array<LockPanel, 2> locks;  // at its lower end and at its upper
};

struct Planet {
    Vec3 centre;
    std::vector<Face3> faces;  // counted from the centre
};

std::array<float, 3> sun_light(const Vec3& n, const Vec3& sun, const std::array<float, 3>& ambient) {
    const float length = std::sqrt(dot(n, n));
    const float facing = length > 0 ? std::max(0.0f, dot(n, sun) / length) : 0;
    std::array<float, 3> light;
    for (int i = 0; i < 3; ++i) light[i] = std::min(ambient[i] + facing, 1.0f);
    return light;
}

// A normal of the flat grid at x, turned onto the ring.
Vec3 bent_normal(const Vec3& n, float x) {
    const float a = x / kRingRadius, c = std::cos(a), s = std::sin(a);
    return {n.x * c + n.z * s, n.y, n.z * c - n.x * s};
}

// Turns a point around the ring's axis; x and z count from the ring's centre.
Vec3 turn(const Vec3& p, float angle) {
    const float c = std::cos(angle), s = std::sin(angle);
    return {p.x * c - p.z * s, p.y, p.x * s + p.z * c};
}

// Every face of a mesh, its corners placed by place(point) and its normals by turned(normal, placed point).
template <class Place, class Normal>
void emit(const Mesh& mesh, const std::vector<const Image*>& pictures, const std::vector<bool>& blend,
          const std::array<float, 3>* ambient, Place place, Normal turned, std::vector<Face3>& solid,
          std::vector<Face3>& glass) {
    for (size_t k = 0; k < mesh.submeshes.size(); ++k) {
        if (!pictures[k]) continue;
        const Submesh& s = mesh.submeshes[k];
        for (const Face& f : s.faces) {
            Face3 t{{}, pictures[k], blend[k], ambient};
            for (int i = 0; i < 3; ++i) {
                const Vertex& in = s.vertices[f.vertex[i]];
                const Vec3 p = place(mesh.points[in.point]);
                t.c[i] = {p, turned(in.normal, p), in.u, in.v};
            }
            (blend[k] ? glass : solid).push_back(t);
        }
    }
}

}  // namespace

struct Exterior::Parts {
    std::map<std::string, Image> textures;
    std::array<Segment, kSegments> segments;
    HullPart doors;  // all but their lock panels
    // What a click hits of a bulkhead at x = 0: the one at the lower end of a station and the one at the upper.
    std::array<std::vector<Face3>, 2> door;
    HullPart hub;                 // counted from the ring's centre
    std::vector<Face3> stars;     // counted from the camera, the far ones first
    std::vector<Planet> planets;  // in front of the stars
    std::vector<OutsideLight> hub_lights;
    std::array<const Image*, 9> soils{};  // the nine climates of Land, by climate_scores
    const Image *cold_bed = nullptr, *warm_bed = nullptr, *water = nullptr;
};

Exterior::~Exterior() = default;

Exterior::Exterior(const std::string& game_dir, const MissionStart& start) {
    auto parts = std::make_unique<Parts>();
    const std::string data = game_dir + "/data/";
    const std::string torus = game_dir + "/" + start.torus + "/", hub = game_dir + "/" + start.hub + "/",
                      space = game_dir + "/" + start.space + "/";

    const auto pictures = [&](const std::string& folder, const Mesh& mesh, std::vector<bool>& blend) {
        std::vector<const Image*> out;
        for (const Submesh& s : mesh.submeshes) {
            out.push_back(s.texture.empty() ? nullptr : &load_texture(parts->textures, data, folder, s.texture));
            // Window glass, the holed plating of the other segments, atmosphere and the near stars let through what
            // is behind them.
            bool through = false;
            for (const char* part : {"glass", "greeble messed", "atmos", "32stars"})
                through = through || s.texture.find(part) != std::string::npos;
            blend.push_back(through);
        }
        return out;
    };
    // "name*50/100+33" are window lights that blink: unlit, added to the picture while their clock says so. The
    // original draws hull and hub at x = 0, so the place adds nothing to their clock.
    const auto blinking = [](const Mesh& mesh) { return mesh.name.find('*') != std::string::npos; };
    const auto light = [&](const std::string& folder, const Mesh& mesh, auto place, auto turned) {
        std::vector<const Image*> glows;
        glows.reserve(mesh.submeshes.size());
        for (const Submesh& s : mesh.submeshes)
            glows.push_back(s.texture.empty() ? nullptr : &load_glow(parts->textures, data, folder, s.texture));
        OutsideLight out{blink(mesh.name, 0), {}};
        const std::vector<bool> blend(glows.size(), true);
        emit(mesh, glows, blend, nullptr, place, turned, out.faces, out.faces);
        return out;
    };

    // The hull is moved and stretched so that "outer lower" is one segment long.
    const Model shell = load_ssm(read_file(torus + "singlehull inout.SSM"));
    float low = 0, high = 0;
    for (const Mesh& mesh : shell.meshes)
        if (mesh.name == "outer lower" && !mesh.points.empty()) {
            low = high = mesh.points[0].x;
            for (const Vec3& p : mesh.points) low = std::min(low, p.x), high = std::max(high, p.x);
        }
    if (high <= low) throw std::runtime_error("no hull part \"outer lower\" in " + torus);
    const float stretch = kSegmentLength / (high - low);

    const Model wreck = load_ssm(read_file(torus + "singlehull inout messed.SSM"));
    const auto hull = [&](const Model& model, float along, const std::array<float, 3>* inside) {
        HullState out;
        const auto place = [&](const Vec3& p) {
            return Vec3{(p.x - low) * stretch + along, p.y * kAcross - kHullShift, p.z};
        };
        const auto turned = [](const Vec3& n, const Vec3& p) { return bent_normal(n, p.x); };
        for (const Mesh& mesh : model.meshes) {
            if (blinking(mesh)) {
                out.lights.push_back(light(torus, mesh, place, turned));
                continue;
            }
            std::vector<bool> blend;
            const auto seen = pictures(torus, mesh, blend);
            const bool floor = mesh.name == "floor";
            HullPart& part = mesh.name == "outer lower" ? out.lower : out.upper;
            emit(mesh, seen, blend, floor || mesh.name == "inner" ? inside : &kOutside, place, turned,
                 floor ? out.floor : part.solid, part.glass);
        }
        return out;
    };
    for (int i = 0; i < kSegments; ++i) {
        const float along = static_cast<float>(i) * kSegmentLength;
        parts->segments[i].whole = hull(shell, along, &kInside);
        parts->segments[i].derelict = hull(wreck, along, &kOutside);
    }

    for (const Mesh& mesh : load_ssm(read_file(torus + "biodoorsJOHNS NEW.SSM")).meshes) {
        std::vector<bool> blend;
        const auto seen = pictures(torus, mesh, blend);
        const bool red = mesh.name == "red", green = mesh.name == "green", lamp = red || green;
        // side 1 is the same door turned half around.
        const auto door = [&](float boundary, float side, std::vector<Face3>& solid, std::vector<Face3>& glass) {
            emit(
                mesh, seen, blend, lamp ? nullptr : &kOutside,
                [&](const Vec3& p) {
                    return Vec3{boundary + side * ((p.x - low) * stretch + kDoorAlong), side * p.y * kAcross + kMiddle,
                                p.z};
                },
                [&](const Vec3& n, const Vec3& p) { return bent_normal({side * n.x, side * n.y, n.z}, p.x); }, solid,
                glass);
        };
        std::vector<Face3> unused;  // the click takes solid faces only
        if (lamp || mesh.name == "lock") {
            for (int i = 0; i < kSegments; ++i)
                for (const bool upper : {false, true}) {
                    LockPanel& lock = parts->segments[i].locks[upper];
                    HullPart& part = red ? lock.red : green ? lock.green : lock.panel;
                    door(static_cast<float>(i + upper) * kSegmentLength, upper ? 1.0f : -1.0f, part.solid, part.glass);
                }
            if (green) continue;  // it lies in the red one's place
            door(0, -1, parts->door[0], unused);
            door(0, 1, parts->door[1], unused);
        } else {
            for (int i = 0; i < kSegments; ++i)
                door(static_cast<float>(i) * kSegmentLength, 1, parts->doors.solid, parts->doors.glass);
            if (mesh.name.rfind("fan", 0) == 0)
                for (std::vector<Face3>& faces : parts->door) door(0, 1, faces, unused);
        }
    }

    for (const Mesh& mesh : load_ssm(read_file(hub + "hub.SSM")).meshes) {
        const auto place = [](const Vec3& p) { return Vec3{p.x, p.y + kHubAcross, p.z}; };
        const auto turned = [](const Vec3& n, const Vec3&) { return n; };
        if (blinking(mesh)) {
            parts->hub_lights.push_back(light(hub, mesh, place, turned));
            continue;
        }
        std::vector<bool> blend;
        const auto seen = pictures(hub, mesh, blend);
        emit(mesh, seen, blend, &kOutside, place, turned, parts->hub.solid, parts->hub.glass);
    }

    // The sky around the camera: the far stars, the near ones, and the planets in front of both.
    const Model sky = load_ssm(read_file(space + "space.SSM"));
    const auto plain = [](const Vec3& n, const Vec3&) { return n; };
    for (const char* name : {"space", "space01"})
        for (const Mesh& mesh : sky.meshes) {
            if (mesh.name != name) continue;
            std::vector<bool> blend;
            const auto seen = pictures(space, mesh, blend);
            // A little nearer for the near stars, so that they lie on the far ones.
            const float scale = mesh.name == "space" ? kSkyScale : kSkyScale * 0.9f;
            emit(
                mesh, seen, blend, nullptr, [&](const Vec3& p) { return Vec3{p.x * scale, p.y * scale, p.z * scale}; },
                plain, parts->stars, parts->stars);
        }
    for (const Mesh& mesh : sky.meshes) {
        if (mesh.name.rfind("planet", 0) != 0 || mesh.points.empty()) continue;
        Vec3 lo = mesh.points[0], hi = lo;
        for (const Vec3& p : mesh.points) {
            lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
            hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
        }
        Planet planet{{(lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2}, {}};
        const Vec3 c = planet.centre;
        std::vector<bool> blend;
        const auto seen = pictures(space, mesh, blend);
        std::vector<Face3> atmosphere;
        emit(
            mesh, seen, blend, &kOutside, [&](const Vec3& p) { return Vec3{p.x - c.x, p.y - c.y, p.z - c.z}; }, plain,
            planet.faces, atmosphere);
        planet.faces.insert(planet.faces.end(), atmosphere.begin(), atmosphere.end());
        parts->planets.push_back(std::move(planet));
    }
    static const char* const kSoils[9] = {"colddry", "moddry",  "hotdry", "coldmed", "modmed",
                                          "hotmed",  "coldwet", "modwet", "hotwet"};
    for (size_t i = 0; i < 9; ++i)
        parts->soils[i] = &load_texture(parts->textures, data, data + "soils/", std::string(kSoils[i]) + ".tga");
    parts->cold_bed = &load_texture(parts->textures, data, data + "soils/underwater/", "cold.tga");
    parts->warm_bed = &load_texture(parts->textures, data, data + "soils/underwater/", "notcold.tga");
    parts->water = &load_texture(parts->textures, data, data, "water.tga");
    parts_ = std::move(parts);
}

std::optional<float> Exterior::door_distance(const Camera& camera, int x, int y, float along, bool upper) const {
    const Vec3 right = camera.right(), down = camera.down(), forward = camera.forward(), eye = camera.position;
    std::vector<Triangle> seen;
    for (const Face3& face : parts_->door[upper]) {
        ViewCorner c[3];
        for (int i = 0; i < 3; ++i) {
            const Vec3& p = face.c[i].p;
            const Vec3 b = bend({p.x + along, p.y, p.z}, eye.x), d{b.x, b.y - eye.y, b.z - eye.z};
            c[i] = {{dot(d, right), dot(d, down), dot(d, forward)}, 0, 0, {}};
        }
        clip_and_project(c, face.texture, seen);
    }
    float nearest = 0;
    for (const Triangle& t : seen)
        nearest = std::max(nearest, depth_at(t, static_cast<float>(x), static_cast<float>(y)).value_or(0));
    return nearest > 0 ? std::optional<float>(1 / nearest) : std::nullopt;
}

std::vector<Triangle> Exterior::view(const Camera& camera, double seconds, const Land* land,
                                     const RingHolders& holders) const {
    const Vec3 right = camera.right(), down = camera.down(), forward = camera.forward(), eye = camera.position;
    const auto radians = [](double degrees) { return static_cast<float>(std::fmod(degrees, 360.0)) * kPi / 180; };
    const float space = radians(seconds * kSpaceDegreesPerSecond);
    const float spin = radians(seconds * kSpaceDegreesPerSecond * kPlanetSpin);
    const Vec3 sun = turn(kSun, space);
    std::vector<Triangle> out;
    // place puts a corner relative to the eye, normal turns its normal to where the sun is counted.
    const auto add = [&](const std::vector<Face3>& faces, auto place, auto normal) {
        for (const Face3& t : faces) {
            ViewCorner c[3];
            for (int i = 0; i < 3; ++i) {
                const Vec3 d = place(t.c[i].p);
                c[i] = {{dot(d, right), dot(d, down), dot(d, forward)}, t.c[i].u, t.c[i].v, {1, 1, 1}};
                if (t.ambient) c[i].light = sun_light(normal(t.c[i].n), sun, *t.ambient);
            }
            clip_and_project(c, t.texture, out, t.blend);
        }
    };
    // The camera's frame is turned by its place on the ring; hub and sky do not take part in that.
    const float place = eye.x / kRingRadius;
    const auto as_is = [](const Vec3& n) { return n; };
    const auto from_eye = [&](const Vec3& b) { return Vec3{b.x, b.y - eye.y, b.z - eye.z}; };

    add(parts_->stars, [&](const Vec3& p) { return turn(p, space + place); }, as_is);
    for (const Planet& planet : parts_->planets) {
        const Vec3 c = turn(planet.centre, space);
        add(
            planet.faces,
            [&](const Vec3& p) {
                const Vec3 s = turn(p, spin);
                const Vec3 at = turn({c.x + s.x, c.y + s.y, c.z + s.z}, place);
                return Vec3{at.x * kSkyScale * 0.8f, at.y * kSkyScale * 0.8f, at.z * kSkyScale * 0.8f};
            },
            [&](const Vec3& n) { return turn(n, spin); });
    }
    const auto axle = [&](const Vec3& p) {
        const Vec3 t = turn(p, place);
        return from_eye({t.x, t.y, t.z - kRingRadius});
    };
    add(parts_->hub.solid, axle, as_is);
    const auto ring = [&](const Vec3& p) { return from_eye(bend(p, eye.x)); };
    // The original asks the bio deck's owner for all of a segment's hull but its lower skin, which is whole when
    // anybody holds one of the decks below (0x5EAF90). It does not matter whether that is the player.
    std::vector<const HullPart*> hull;
    std::vector<const OutsideLight*> lights;
    for (size_t i = 0; i < kSegments; ++i) {
        const Segment& segment = parts_->segments[i];
        const int holder = holders.bio[i];
        const HullState& state = holder ? segment.whole : segment.derelict;
        hull.push_back(&state.upper);
        hull.push_back(&(holders.below[i] ? segment.whole : segment.derelict).lower);
        if (!land || !holder) add(state.floor, ring, as_is);
        for (const OutsideLight& light : state.lights) lights.push_back(&light);
        if (!holder) continue;
        for (const bool upper : {false, true}) {
            const LockPanel& lock = segment.locks[upper];
            // A bulkhead between two segments of one holder is open (0x4F9110), any other counts as locked.
            const bool open = holders.bio[(i + (upper ? 1 : kSegments - 1)) % kSegments] == holder;
            hull.push_back(&lock.panel);
            hull.push_back(open ? &lock.green : &lock.red);
        }
    }
    hull.push_back(&parts_->doors);
    for (const HullPart* part : hull) add(part->solid, ring, as_is);
    for (const HullPart* part : hull) add(part->glass, ring, as_is);
    add(parts_->hub.glass, axle, as_is);
    if (land) {
        // The ground: one quad of two triangles per spot, lit from above and from one side.
        constexpr Vec3 kUp{-0.35f, 0.25f, -0.9f};  // towards the light; z points down
        const auto top = [&](int x, int y) {
            const LandCell& c = land->at(x, y);
            return Vec3{static_cast<float>(x) * 256, static_cast<float>(y) * 256, -kLandRise * c.height};
        };
        const auto normal = [&](int x, int y) {
            const float dx = (land->at(x + 1, y).height - land->at(x - 1, y).height) * kLandRise / 512;
            const float dy =
                (land->at(x, std::min(y + 1, kLandRows - 1)).height - land->at(x, std::max(y - 1, 0)).height) *
                kLandRise / 512;
            const float length = std::sqrt(dx * dx + dy * dy + 1);
            return Vec3{dx / length, dy / length, -1 / length};  // up is minus z
        };
        const auto lit = [&](const Vec3& n) {
            const float k = std::min(1.0f, 0.45f + 0.7f * std::max(0.0f, dot(n, kUp)));
            return std::array<float, 3>{k, k, k};
        };
        const auto put = [&](const Vec3(&p)[4], const std::array<float, 3>(&light)[4], const Image* picture) {
            // The quad's corners 0 1 2 3 go round; u v run over it.
            static constexpr float kU[4] = {0, 1, 1, 0}, kV[4] = {0, 0, 1, 1};
            static constexpr int kOrder[2][3] = {{0, 2, 1}, {0, 3, 2}};
            for (const auto& tri : kOrder) {
                ViewCorner c[3];
                for (int i = 0; i < 3; ++i) {
                    const Vec3 d = ring(p[tri[i]]);
                    c[i] = {{dot(d, right), dot(d, down), dot(d, forward)}, kU[tri[i]], kV[tri[i]], light[tri[i]]};
                }
                clip_and_project(c, picture, out, false);
            }
        };
        for (int y = 0; y < kLandRows - 1; ++y)
            for (int x = 0; x < kLandColumns; ++x) {
                if (!holders.bio[static_cast<size_t>(x / kSegmentCellsAlong)]) continue;
                const LandCell& c = land->at(x, y);
                const Vec3 corner[4] = {top(x, y), top(x + 1, y), top(x + 1, y + 1), top(x, y + 1)};
                Vec3 p[4];
                for (int i = 0; i < 4; ++i) p[i] = corner[i];
                // x + 1 past the last column is the first: its place on the ring goes on counting.
                p[1].x = p[2].x = static_cast<float>(x + 1) * 256;
                const std::array<float, 3> light[4] = {lit(normal(x, y)), lit(normal(x + 1, y)),
                                                       lit(normal(x + 1, y + 1)), lit(normal(x, y + 1))};
                const bool under = c.water > 0;
                const Image* ground =
                    under ? (c.temperature < 0x60 ? parts_->cold_bed : parts_->warm_bed)
                          : parts_->soils[static_cast<size_t>(dominant_climate(c.temperature, c.humidity))];
                put(p, light, ground);
                if (!under) continue;
                const float surface = -kLandRise * (c.height + c.water);
                Vec3 flat[4] = {p[0], p[1], p[2], p[3]};
                for (Vec3& v : flat) v.z = surface;
                const std::array<float, 3> sheet[4] = {
                    {0.85f, 0.9f, 1}, {0.85f, 0.9f, 1}, {0.85f, 0.9f, 1}, {0.85f, 0.9f, 1}};
                put(flat, sheet, parts_->water);
            }
    }
    // Lights last: added colour goes over what is already there.
    for (const OutsideLight* light : lights)
        if (light->rule.lit(seconds)) add(light->faces, ring, as_is);
    for (const OutsideLight& light : parts_->hub_lights)
        if (light.rule.lit(seconds)) add(light.faces, axle, as_is);
    return out;
}

}  // namespace startopia
