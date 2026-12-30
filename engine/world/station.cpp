#include "world/station.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <map>
#include <stdexcept>

#include "formats/dds.h"
#include "formats/pose.h"
#include "world/effects.h"
#include "world/exterior.h"
#include "world/hand.h"
#include "world/land.h"
#include "world/projection.h"
#include "world/script.h"
#include "world/world.h"

namespace startopia {
namespace {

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

    Vec3 rotate(Vec3 p) const {
        if (pitch != 0) {
            const float a = pitch * kPi / 1024, c = std::cos(a), s = std::sin(a);
            p = {p.x * c + p.z * s, p.y, p.z * c - p.x * s};
        }
        if (tilt != 0) {
            const float a = tilt * kPi / 1024, c = std::cos(a), s = std::sin(a);
            p = {p.x, p.y * c + p.z * s, p.z * c - p.y * s};
        }
        const float a = turn * kPi / 1024, c = std::cos(a), s = std::sin(a);
        return {p.x * c - p.y * s, p.x * s + p.y * c, p.z};
    }
    Vec3 apply(const Vec3& p) const {
        const Vec3 q = rotate(p);
        return {q.x * scale + offset.x, q.y * scale + offset.y, q.z * scale + offset.z};
    }
};

// The hull and the lifts bring their lamps in their models. Those of the two rooms of mission 1 are not in any file:
// height, colour and range read from the running original (docs/engine/station.md).
Lamp room_lamp(const RoomPlacement& room) {
    const Vec3 at = room_position(room);
    if (room.type == "collector") return {{at.x, at.y, -512}, {0.8f, 0.8f, 0.8f}, 3000};
    return {{at.x, at.y, -300}, {0.6f, 0.8f, 1.0f}, 3000};
}

// The floor: the original bakes it on the CPU. A grey base plus every lamp, falling off evenly to its range, whatever
// the angle it comes from.
std::array<float, 3> floor_light(const Vec3& p, const std::vector<Lamp>& lamps) {
    std::array<float, 3> light{60 / 255.0f, 60 / 255.0f, 60 / 255.0f};
    const Vec3 at = bend(p, 0);
    for (const Lamp& lamp : lamps) {
        const Vec3 l = bend(lamp.position, 0), d{l.x - at.x, l.y - at.y, l.z - at.z};
        const float fade = 1 - std::sqrt(dot(d, d)) / lamp.range;
        if (fade <= 0) continue;
        for (int i = 0; i < 3; ++i) light[i] += 0.8f * fade * lamp.colour[i];
    }
    // Clipped at the corner, not after the interpolation.
    for (float& v : light) v = std::min(v, 1.0f);
    return light;
}

// Models: the original leaves them to Direct3D 7. Ambient 0x33, point lamps with 1 / (5 distance / range), cut off at
// the range, times the angle between face and lamp.
std::array<float, 3> mesh_light(const Vec3& p, const Vec3& normal, const std::vector<Lamp>& lamps) {
    std::array<float, 3> light{0.2f, 0.2f, 0.2f};
    const Vec3 at = bend(p, 0);
    const float a = p.x / kRingRadius, c = std::cos(a), s = std::sin(a);
    const Vec3 n{normal.x * c + normal.z * s, normal.y, normal.z * c - normal.x * s};
    const float length = std::sqrt(dot(n, n));
    for (const Lamp& lamp : lamps) {
        if (lamp.range <= 0) {  // the sun of the bio deck: a direction, not a place
            const float size = std::sqrt(dot(normal, normal));
            const float facing = size > 0 ? std::max(0.0f, dot(normal, lamp.position) / size) : 0;
            for (int i = 0; i < 3; ++i) light[i] += lamp.colour[i] * (0.3f + 0.6f * facing);
            continue;
        }
        const Vec3 l = bend(lamp.position, 0), d{l.x - at.x, l.y - at.y, l.z - at.z};
        const float distance = std::sqrt(dot(d, d));
        if (distance >= lamp.range || distance <= 0 || length <= 0) continue;
        const float facing = std::max(0.0f, dot(n, d) / (distance * length));
        for (int i = 0; i < 3; ++i) light[i] += facing * lamp.range / (5 * distance) * lamp.colour[i];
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
          bool unlit = false) {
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
                t.c[i] = {world, in.u, in.v, unlit ? std::array<float, 3>{1, 1, 1} : mesh_light(world, n, lamps)};
            }
            t.blend = pictures[k]->translucent;
            out.push_back(t);
        }
    }
}

// The shadow of a plant lies on the land: a square of shadowtree.tga around its foot, 3 x size / kShadow[type] cells
// wide, cut out of the land's own triangles (the exe, 0x63B900; the widths from 0x63B750).
constexpr float kShadow[kPlantTypes] = {1.16f, 3.07f, 0.97f, 2.57f, 1.2f,  2.52f, 1.2f,  2.08f, 0.51f, 2.29f, 0.96f,
                                        2.22f, 0.94f, 2.33f, 0.56f, 3.36f, 0.78f, 1.58f, 3.6f,  3.0f,  3.0f};

void shadow(const Land& land, const Vec3& foot, float half, const Image& picture, std::vector<WorldTriangle>& out) {
    const float low[2] = {foot.x - half, std::max(0.0f, foot.y - half)};
    const float high[2] = {foot.x + half, std::min((kLandRows - 1) * 256.0f, foot.y + half)};
    const auto corner = [&](int x, int y) {
        // A little above the ground it lies on.
        return Vec3{x * 256.0f, y * 256.0f, -kLandRise * land.at(x, y).height - 2};
    };
    for (int y = static_cast<int>(low[1]) / 256; y * 256 < high[1]; ++y)
        for (int x = static_cast<int>(std::floor(low[0] / 256)); x * 256 < high[0]; ++x) {
            const Vec3 q[4] = {corner(x, y), corner(x + 1, y), corner(x + 1, y + 1), corner(x, y + 1)};
            for (const auto& half_of_cell : {std::array<int, 3>{0, 2, 1}, std::array<int, 3>{0, 3, 2}}) {
                std::vector<Vec3> shape{q[half_of_cell[0]], q[half_of_cell[1]], q[half_of_cell[2]]}, cut;
                // Against the square's four sides.
                for (int side = 0; side < 4; ++side) {
                    const auto inside = [&](const Vec3& p) {
                        const float at = side & 1 ? p.y : p.x;
                        return side < 2 ? at - low[side & 1] : high[side & 1] - at;
                    };
                    cut.clear();
                    for (size_t i = 0; i < shape.size(); ++i) {
                        const Vec3 &a = shape[i], &b = shape[(i + 1) % shape.size()];
                        const float in = inside(a), next = inside(b);
                        if (in >= 0) cut.push_back(a);
                        if ((in < 0) != (next < 0)) {
                            const float t = in / (in - next);
                            cut.push_back({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t});
                        }
                    }
                    shape.swap(cut);
                }
                for (size_t i = 2; i < shape.size(); ++i) {
                    WorldTriangle t{{}, &picture, true};
                    const Vec3 p[3] = {shape[0], shape[i - 1], shape[i]};
                    for (int k = 0; k < 3; ++k)
                        t.c[k] = {p[k],
                                  (p[k].x - foot.x + half) / (2 * half),
                                  (p[k].y - foot.y + half) / (2 * half),
                                  {1, 1, 1}};
                    out.push_back(t);
                }
            }
        }
}

// The part of a triangle's outline where x or z, times sign, is at least edge times sign.
std::vector<WorldCorner> clipped(const std::vector<WorldCorner>& shape, bool along_x, float sign, float edge) {
    std::vector<WorldCorner> out;
    const auto over = [&](const WorldCorner& c) { return sign * ((along_x ? c.p.x : c.p.z) - edge); };
    const auto between = [](float a, float b, float t) { return a + (b - a) * t; };
    for (size_t i = 0; i < shape.size(); ++i) {
        const WorldCorner &a = shape[i], &b = shape[(i + 1) % shape.size()];
        const float in = over(a), next = over(b);
        if (in >= 0) out.push_back(a);
        if ((in < 0) != (next < 0)) {
            const float t = in / (in - next);
            WorldCorner c{{between(a.p.x, b.p.x, t), between(a.p.y, b.p.y, t), between(a.p.z, b.p.z, t)},
                          between(a.u, b.u, t),
                          between(a.v, b.v, t),
                          {}};
            for (size_t k = 0; k < c.light.size(); ++k) c.light[k] = between(a.light[k], b.light[k], t);
            out.push_back(c);
        }
    }
    return out;
}

// Cuts a window into the wall of the hull at y: what of it is seen through there goes (the model's "plug" has its
// shape). ponytail: a rectangle, the original's is rounded at the top.
void cut_window(std::vector<WorldTriangle>& list, float y, float left, float right, float top, float bottom) {
    constexpr float kWall = 128;  // how thick the wall is, to each side of y
    std::vector<WorldTriangle> out;
    out.reserve(list.size());
    for (const WorldTriangle& t : list) {
        const auto [x0, x1] = std::minmax({t.c[0].p.x, t.c[1].p.x, t.c[2].p.x});
        const auto [z0, z1] = std::minmax({t.c[0].p.z, t.c[1].p.z, t.c[2].p.z});
        const bool in_wall = std::all_of(std::begin(t.c), std::end(t.c),
                                         [&](const WorldCorner& c) { return std::abs(c.p.y - y) <= kWall; });
        if (!in_wall || x1 <= left || x0 >= right || z1 <= top || z0 >= bottom) {
            out.push_back(t);
            continue;
        }
        const auto keep = [&](const std::vector<WorldCorner>& shape) {
            for (size_t i = 2; i < shape.size(); ++i) {
                WorldTriangle piece = t;
                piece.c[0] = shape[0], piece.c[1] = shape[i - 1], piece.c[2] = shape[i];
                out.push_back(piece);
            }
        };
        const std::vector<WorldCorner> whole(std::begin(t.c), std::end(t.c));
        keep(clipped(whole, true, -1, left));
        keep(clipped(whole, true, 1, right));
        const std::vector<WorldCorner> middle = clipped(clipped(whole, true, 1, left), true, -1, right);
        keep(clipped(middle, false, -1, top));
        keep(clipped(middle, false, 1, bottom));
    }
    list = std::move(out);
}

// Black, as strong as the picture's alpha times TREE_SHADOW_COLOUR (203 of 255).
void make_shadow(Image& image) {
    for (uint32_t& p : image.px) p = ((p >> 24) * 203 / 255) << 24;
    for (Image& level : image.smaller) make_shadow(level);
}

// A picture over one cell at height z, in its own colours. turn: see Builder::floor_cell.
std::array<WorldTriangle, 2> tile(int x, int y, float z, int turn, const Image& picture) {
    WorldCorner c[4];
    for (int i = 0; i < 4; ++i) {
        const int cx = i == 1 || i == 2, cy = i >= 2;
        const int u = (turn & 4 ? cy : cx) ^ (turn & 1), v = (turn & 4 ? cx : cy) ^ (turn >> 1 & 1);
        const Vec3 p{static_cast<float>(x + cx) * kCellSize, static_cast<float>(y + cy) * kCellSize, z};
        c[i] = {p, static_cast<float>(u), static_cast<float>(v), {1, 1, 1}};
    }
    // Clockwise seen from above, the front side.
    return {{{{c[0], c[2], c[1]}, &picture, picture.translucent}, {{c[0], c[3], c[2]}, &picture, picture.translucent}}};
}

// A picture with only a part of its alpha left, and of its colour, which is weighted with it.
const Image& faded(std::map<std::string, Image>& textures, const Image& picture, int eighths) {
    char key[48];
    std::snprintf(key, sizeof(key), "faded:%p %d", static_cast<const void*>(&picture), eighths);
    const auto [it, added] = textures.emplace(key, Image());
    if (added) {
        it->second = picture;
        const auto thin = [&](Image& image) {
            for (uint32_t& p : image.px) {
                uint32_t out = 0;
                for (int shift = 0; shift < 32; shift += 8)
                    out |= (p >> shift & 255) * static_cast<uint32_t>(eighths) / 8 << shift;
                p = out;
            }
        };
        thin(it->second);
        for (Image& level : it->second.smaller) thin(level);
    }
    return it->second;
}

// A patient that has burst (the exe, 0x5C7660): each of its triangles flies its own way, soon only up and down, falls,
// lies on the floor and fades.
void scatter(std::vector<WorldTriangle>& posed, size_t first, const Figure& figure,
             std::map<std::string, Image>& textures) {
    constexpr float kSpeed = 72, kGravity = 7, kBrake = 0.225f, kStep = 4;  // the exe's own numbers
    Random random{static_cast<uint32_t>(std::abs(figure.position.x * 31 + figure.position.y))};
    const int whole = static_cast<int>(figure.burst);
    const float part = figure.burst - static_cast<float>(whole);
    const int left = std::max(1, 8 - whole * 8 / kBurstRounds);
    // The rash over a triangle comes after all of them and flies with it.
    const size_t skins = figure.disease ? (posed.size() - first) / 2 : posed.size() - first;
    for (size_t i = 0; i < skins; ++i) {
        const auto any = [&] { return static_cast<float>(random.next(0x7FFF)) / 16384.0f - 1; };
        Vec3 speed{any(), any(), any()};
        const float length = std::max(0.01f, std::sqrt(dot(speed, speed)));
        speed = speed * (kSpeed / length);
        Vec3 off{};
        for (int round = 0; round <= whole; ++round) {
            const Vec3 next = off + speed * kStep;
            if (round == whole) {
                off = off + (next - off) * part;
                break;
            }
            off = next;
            speed.x *= kBrake, speed.y *= kBrake, speed.z += kGravity * kStep;
        }
        for (size_t k = first + i; k < posed.size(); k += skins) {
            WorldTriangle& t = posed[k];
            float lowest = -1e9f;
            for (WorldCorner& c : t.c) c.p = c.p + off, lowest = std::max(lowest, c.p.z);
            for (WorldCorner& c : t.c) c.p.z -= std::max(0.0f, lowest + 1);
            if (left < 8) t.texture = &faded(textures, *t.texture, left), t.blend = true;
        }
    }
}

// A passenger of the lift (the exe, 0x5CC200): the figure itself, unlit. Leaving upwards it rises and whatever passes
// a line that comes down from its head is drawn out to a thread; leaving downwards its feet are pulled into the floor
// up to a line that rises. Arriving is the same run backwards: upwards it grows out of the floor, downwards it comes
// down from above. What is deformed darkens.
void suck(std::vector<WorldTriangle>& posed, size_t first, const Figure& figure) {
    float height = 1;
    for (size_t i = first; i < posed.size(); ++i)
        for (const WorldCorner& c : posed[i].c) height = std::max(height, -c.p.z);
    const bool into_floor = figure.ride == Figure::kLeavesDown || figure.ride == Figure::kArrivesUp;
    const float t = figure.ride >= Figure::kArrivesUp ? 1023 - figure.suck : figure.suck;
    const float line = height * (into_floor ? t / 512 : 1 - t / 512);
    for (size_t i = first; i < posed.size(); ++i)
        for (WorldCorner& c : posed[i].c) {
            c.light = {1, 1, 1};
            c.p.z -= t * (into_floor ? -0.1f : 1.0f);
            const float over = into_floor ? line + c.p.z : -c.p.z - line;
            if (over <= 0) continue;
            const float part = std::min(1.0f, over / height), turn = std::cos(kPi * part);
            float narrow = (turn + 1) / 2;
            if (into_floor) {
                c.p.z += (1 - turn) * 512;
            } else {
                narrow *= narrow;
                c.p.z *= 2 - turn;
            }
            c.p.x = figure.position.x + (c.p.x - figure.position.x) * narrow;
            c.p.y = figure.position.y + (c.p.y - figure.position.y) * narrow;
            const float shade = std::cos(kPi / 2 * part);
            c.light = {shade, shade, shade};
        }
}

// A crate being beamed down (the exe, 0x5D15D0 and 0x5D17B0): it turns solid as alpha goes from 0 to 1, and out of
// every face grows a spike, cyan at its foot and black at its tip, that lights up and goes out again.
void beam_ghost(const std::vector<WorldTriangle>& crate, const Vec3& place, float alpha, const Image& spark,
                std::map<std::string, Image>& textures, std::vector<WorldTriangle>& out) {
    const int eighths = static_cast<int>(std::ceil(alpha * 8));
    const float shine = std::sin(kPi * alpha), height = 255 * alpha;
    const Vec3 middle{place.x, place.y, place.z - 58};
    for (const WorldTriangle& t : crate) {
        if (eighths > 0) {
            WorldTriangle body = t;
            body.texture = &faded(textures, *t.texture, eighths), body.blend = true;
            out.push_back(body);
        }
        const Vec3 &a = t.c[0].p, &b = t.c[1].p, &c = t.c[2].p;
        const Vec3 one{b.x - a.x, b.y - a.y, b.z - a.z}, two{c.x - a.x, c.y - a.y, c.z - a.z};
        Vec3 normal{one.y * two.z - one.z * two.y, one.z * two.x - one.x * two.z, one.x * two.y - one.y * two.x};
        const Vec3 centre{(a.x + b.x + c.x) / 3, (a.y + b.y + c.y) / 3, (a.z + b.z + c.z) / 3};
        const float length = std::sqrt(dot(normal, normal));
        if (length <= 0) continue;
        const Vec3 away{centre.x - middle.x, centre.y - middle.y, centre.z - middle.z};
        normal = normal * ((dot(normal, away) < 0 ? -height : height) / length);
        const std::array<float, 3> foot{0.3f * shine, 0.9f * shine, shine};
        const WorldCorner tip{centre + normal, alpha + 1, 0, {0, 0, 0}};
        for (int i = 0; i < 3; ++i) {
            const int j = (i + 1) % 3;
            const WorldCorner first{t.c[i].p, alpha, 0.3f * static_cast<float>(i), foot},
                second{t.c[j].p, alpha, 0.3f * static_cast<float>(j), foot};
            out.push_back({{first, second, tip}, &spark, true});
            out.push_back({{second, first, tip}, &spark, true});
        }
    }
}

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
    bool pit(const std::string& folder, const std::string& file, Vec3& centre) {
        for (const Mesh& mesh : load(folder + file).meshes) {
            if (mesh.name != "below" || mesh.points.empty()) continue;
            Vec3 low = mesh.points[0], high = low;
            for (const Vec3& p : mesh.points) {
                low = {std::min(low.x, p.x), std::min(low.y, p.y), 0};
                high = {std::max(high.x, p.x), std::max(high.y, p.y), 0};
            }
            centre = {(low.x + high.x) / 2, (low.y + high.y) / 2, 0};
            return true;
        }
        return false;
    }

    // The lamps of a model; all of them have to be known before the first surface is lit. ceiling: also the one that
    // hangs on the ceiling, of which a segment has only one though its model comes twice.
    void lamps(const std::string& folder, const std::string& file, const Transform& at, bool ceiling = true) {
        for (const Light& light : load(folder + file).lights) {
            if (!ceiling && light.parent == "ceiling") continue;
            const auto& v = light.values;
            // Like the joints, the lamps have y and z the other way round than the points.
            lamps_.push_back({at.apply({v[0], -v[1], -v[2]}), {v[5], v[6], v[7]}, v[4]});
        }
    }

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
               bool blinkers = true) {
        for (const Mesh& mesh : load(folder + file).meshes) {
            const bool blinks = mesh.name.find('*') != std::string::npos;
            if (blinks && !blinkers) continue;
            // A blinking light goes by the mesh it hangs on.
            const std::string& part = blinks ? mesh.parent : mesh.name;
            // "parent/name" where a model has two meshes of one name.
            if (!only.empty() && std::none_of(only.begin(), only.end(), [&](const std::string& wanted) {
                    return wanted == part || wanted == mesh.parent + "/" + mesh.name;
                }))
                continue;
            if (blinks) {
                BlinkingLight light{blink(mesh.name, bend(at.offset, 0).x), {}};
                for (size_t k = 0; k < mesh.submeshes.size(); ++k) {
                    const Submesh& s = mesh.submeshes[k];
                    if (s.texture.empty()) continue;
                    // "si" pictures (self illumination) are added to what is behind them, the lamps' cover it.
                    const bool glows = s.texture.find("si0") != std::string::npos;
                    // emit() leaves out the submeshes that have no picture here.
                    std::vector<const Image*> picture(mesh.submeshes.size());
                    picture[k] = &(glows ? load_glow : load_texture)(textures_, data_, folder, s.texture);
                    const size_t first = light.triangles.size();
                    emit(mesh, picture, at, nullptr, lamps_, light.triangles, true);
                    for (size_t i = first; i < light.triangles.size(); ++i) light.triangles[i].blend = glows;
                }
                blinking_.push_back(std::move(light));
                continue;
            }
            std::vector<const Image*> pictures;
            pictures.reserve(mesh.submeshes.size());
            for (const Submesh& s : mesh.submeshes)
                pictures.push_back(s.texture.empty() ? plain : &picture_of(folder, s.texture));
            if (!still && !take.empty() && !mesh.animation.joints.empty()) {
                moving_.push_back({mesh, at, pictures, take, rate, -1});
                continue;
            }
            emit(mesh, pictures, at, nullptr, lamps_, out_);
            if (origins) origins->resize(out_.size(), at.offset);
        }
        if (ends) ends->push_back(out_.size());
    }

    // One floor tile over a cell. turn: bit 0 mirrors the picture's u, bit 1 its v, bit 2 swaps the two.
    void floor_cell(int x, int y, const std::string& folder, const std::string& name, int turn = 0) {
        const Image& picture = load_texture(textures_, data_, folder, name);
        auto quad = tile(x, y, 0, turn, picture);
        for (WorldTriangle& t : quad)
            for (WorldCorner& c : t.c) c.light = floor_light(c.p, lamps_);
        out_.insert(out_.end(), quad.begin(), quad.end());
    }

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

// The parts of a recycler that move, each by the name of its mesh (the exe, 0x61BC10). room: where the model lies.
struct RecyclerPart {
    const char* mesh;
    Transform at;
};
// The arm alone: its foot, the two joints and the ray, which shoots along its own -z.
std::array<RecyclerPart, 4> recycler_arm(const Transform& room, const std::array<float, 3>& angles) {
    const float turn = -(angles[0] + 512);
    const Transform foot{room.apply({0, kCellSize, 0}), turn};
    const auto on = [&](const Vec3& p) { return foot.apply(p); };
    const Transform lower{on({0, 26, -451}), turn, 1, angles[1]};
    const Transform upper{lower.apply({228, 0, 0}), turn, 1, angles[1] + angles[2]};
    const Transform ray{upper.apply({-1, 1, 0}), turn, 1, angles[1] + angles[2]};
    return {{{"arm base", {on({0, 0, -334}), turn}}, {"arm01", lower}, {"arm02", upper}, {"ray", ray}}};
}
std::vector<RecyclerPart> recycler_parts(const Transform& room, const RecyclerPose& pose) {
    std::vector<RecyclerPart> out;
    Transform pile = room;
    pile.offset.z -= static_cast<float>(std::min(pose.units + 5, 345));
    out.push_back({"junk pile", pile});
    const Vec3 middle = room.apply({0, kCellSize, 0});
    for (int i = 0; i < 4; ++i) {
        const float open = static_cast<float>(pose.doors[static_cast<size_t>(i)]);
        const Transform side{middle, i * 512.0f};
        out.push_back({"door", {side.apply({0, -172 + open / 2, -238 - open / 4}), side.turn, 1, 0, open}});
    }
    for (const RecyclerPart& part : recycler_arm(room, pose.angles)) out.push_back(part);
    return out;
}
// Where the flame starts, inside the ray, and how it goes on from there.
std::array<Vec3, 2> muzzle(const Transform& ray) {
    return {ray.apply({1, 50, 0}), ray.rotate({0, 0, -345})};
}

// Where each room's model lies. only: the meshes to draw, empty for all.
struct RoomModel {
    const char *type, *folder, *file;
    std::vector<std::string> only;
};
const RoomModel& room_model(const std::string& type) {
    static const RoomModel models[] = {
        {"collector", "Collector/", "collector.SSM", {}},
        {"collector_node", "flag/", "flag.SSM", {}},
        {"port", "Portal/", "portal.SSM", {}},
        // The others move: recycler_parts().
        {"recycler", "Recycler/", "recycler.SSM", {"junk yard", "junk yard inner", "below"}},
        {"satcom", "SatComs/", "satcoms.SSM", {}},
        {"dry_dock", "DryDock/", "drydock.SSM", {}},
        {"workshop", "Workshop/", "workshop.SSM", {}},
        {"cargo_bay", "Cargo/", "cargo.SSM", {}},
        // The column itself; the other meshes are boxes of its skeleton. Built, it is a figure: figures().
        {"gunner", "gunner/", "gunner.SSM", {"gunner body"}},
        {"charger", "Charger/", "charger.ssm", {}},
        {"vendor", "Vending/", "vending.SSM", {}},
        {"securitycontrol", "weaponcontrol/", "weapons room.SSM", {}},
        // Once built its lamp says whether somebody is in: StationScene::view().
        {"lavotron", "refresh/", "refresh.SSM", {"refresh door", "refresh", "refresh fan", "refresh vacant", "below"}},
        // Once built its door and windows move: StationScene::view().
        {"hotel_one", "Hotels/", "1star.SSM", {}},
        {"hotel_two", "Hotels/", "2star.SSM", {"hotel", "below"}},
        {"hotel_three", "Hotels/", "3star.SSM", {"hotel", "below"}},
        // One model holds all six shops, in the order of their numbers.
        {"shop_music", "shops/", "shops.SSM", {"shop01", "shop door01", "curb", "below"}},
        {"shop_general", "shops/", "shops.SSM", {"shop06", "shop door06", "curb", "below"}},
        {"plaza_bench", "plaza/", "bench.ssm", {}},
        {"plaza_lamp", "plaza/", "streetlamp.ssm", {}},
        {"litter_bin", "bin/", "bin.SSM", {}},
        {"temple", "temple/", "temple.SSM", {"alter", "crystal"}},
        {"viewing_gallery",
         "gallery/",
         "gallery.SSM",
         {"gallery", "riser01", "riser02", "riser03", "below", "door left", "door right"}},
        {"father_zeodorus", "plaza/", "statue monk.SSM", {}},
        {"tower", "plaza/", "tower.SSM", {}},
        {"monument", "plaza/", "monument.SSM", {}},
        // One model holds all the art pieces.
        {"gnmerich", "plaza/sculpture/", "sculpture.SSM", {"GNMERICH"}},
        {"kategukhat", "plaza/sculpture/", "sculpture.SSM", {"KATEGUKHAT"}},
        {"legacy", "plaza/sculpture/", "sculpture.SSM", {"laavins legacy"}},
        {"matter", "plaza/sculpture/", "sculpture.SSM", {"matterantimatter"}},
        {"mother", "plaza/sculpture/", "sculpture.SSM", {"mother and child"}},
        {"planetscape", "plaza/sculpture/", "sculpture.SSM", {"planetscape"}},
        {"endeavour", "plaza/sculpture/", "sculpture.SSM", {"spirit of endeavour"}},
        {"furies", "plaza/sculpture/", "sculpture.SSM", {"the furies"}},
        {"uplanter", "plaza/sculpture/", "sculpture.SSM", {"uplanter"}},
    };
    for (const RoomModel& model : models)
        if (type == model.type) return model;
    throw std::runtime_error("no model for the room " + type);
}

// The pieces every room of free size can have; all of them are in one model.
void furnish(Builder& scene, const std::string& data, const std::string& type, const Transform& where) {
    const std::string folder = data + "roomfurnish/", file = "furniturenew.SSM";
    if (type == "lavalamp") scene.model(folder, file, where, {"lavalamp", "lavaglass"});
    if (type == "teevee") scene.model(folder, file, where, {"fst"});
    if (type == "clock") {
        scene.model(folder, file, where, {"face"});
        // Pendulum and hands turn around the middle of the face.
        Transform middle = where;
        middle.offset = where.apply({0, -106, -179});
        scene.model(folder, file, middle, {"pendulum", "hourhand", "minutehand"});
    }
}

constexpr const char *kPrisonFolder = "prison/", *kPrisonFile = "prison double lod.SSM";

Transform cell_middle(int x, int y, int quarter_turns) {
    return {{(x + 0.5f) * kCellSize, (y + 0.5f) * kCellSize, 0}, quarter_turns * 512.0f};
}

// A cell of the brig covers two by two cells and the strip before them; its model lies in the middle of the four.
Transform cell_place(const Fitting& piece) {
    Transform at = cell_middle(piece.x, piece.y, piece.quarter_turns);
    at.offset = at.apply({kCellSize / 2, kCellSize / 2, 0});
    return at;
}

bool covers(const Area& area, int x, int y) {
    return x >= area.x && x < area.x + area.along && y >= area.y && y < area.y + area.across;
}

// Which parts of a room of free size are put together: its blueprint shows them apart from each other.
struct FreeParts {
    bool shell = true;     // walls without the doors, and their corners
    bool floor = true;     // where no piece brings its own
    bool fittings = true;  // the furniture
    bool doors = true;
};

// The brig is a fence around its cells: posts on each side, a ramp in place of them at a door, and one piece for both
// sides of a corner. The doors of the cells and the bars of the fence move: view().
void build_brig(Builder& scene, const std::string& data, const RoomPlacement& room, const FreeParts& parts) {
    const std::string folder = data + kPrisonFolder, file = kPrisonFile;
    const Footprint f = room_footprint(room);
    std::vector<bool> taken(static_cast<size_t>(f.along) * static_cast<size_t>(f.across));
    for (const Fitting& piece : room.fittings) {
        if (piece.type == "door") continue;
        if (piece.type != "cell") {
            if (parts.fittings) furnish(scene, data, piece.type, cell_middle(piece.x, piece.y, piece.quarter_turns));
            continue;
        }
        // One at the pointer may reach out of the room.
        for (const auto& cell : fitting_cells(piece))
            if (covers({room.x, room.y, f.along, f.across}, cell[0], cell[1]))
                taken.at(static_cast<size_t>((cell[1] - room.y) * f.along + cell[0] - room.x)) = true;
        if (!parts.fittings) continue;
        scene.model(folder, file, cell_place(piece), {"prison", "prison/floor", "lock"});
        if (room.stage < kStageBuilt) scene.model(folder, file, cell_place(piece), {"cell door"});
    }
    for (int j = 0; j < f.across; ++j)
        for (int i = 0; i < f.along; ++i) {
            const int x = room.x + i, y = room.y + j;
            if (parts.floor && !taken[static_cast<size_t>(j * f.along + i)])
                scene.model(folder, file, cell_middle(x, y, 0), {"Scene Root/floor"});
            const bool edge[4] = {j == 0, i == f.along - 1, j == f.across - 1, i == 0};
            const auto door = [&](int side) {
                return std::any_of(room.fittings.begin(), room.fittings.end(), [&](const Fitting& p) {
                    return p.type == "door" && p.x == x && p.y == y && p.quarter_turns % 4 == side;
                });
            };
            // The corner is made for north and west.
            const auto corner = [&](int side) {
                const int before = (side + 3) % 4;
                return edge[side] && edge[before] && !door(side) && !door(before);
            };
            for (int side = 0; side < 4; ++side) {
                if (!edge[side] || !(door(side) ? parts.doors : parts.shell)) continue;
                if (corner(side))
                    scene.model(folder, file, cell_middle(x, y, side), {"corner"});
                else if (!corner((side + 1) % 4))
                    scene.model(folder, file, cell_middle(x, y, side), {door(side) ? "ramp" : "wall"});
            }
        }
}

// Whether the model of the piece has a floor of its own, which leaves out the room's below it.
bool brings_floor(const std::string& piece) {
    for (const char* type : {"door", "clock", "teevee", "lavalamp", "analysis_bin", "projector"})
        if (piece == type) return false;
    return true;
}

// The laboratory's pieces each have a model of their own.
const char* lab_model(const std::string& piece) {
    constexpr std::pair<const char*, const char*> kModels[] = {{"analysis_bin", "bin.SSM"},
                                                               {"lab_bench", "bench.SSM"},
                                                               {"workstation", "workstation.SSM"},
                                                               {"microscope", "microscope.SSM"},
                                                               {"matter_replicator", "replicator.SSM"},
                                                               {"projector", "projector.SSM"}};
    for (const auto& [type, file] : kModels)
        if (piece == type) return file;
    return nullptr;
}

// The bars' models.
const char* bar_folder(const std::string& room) {
    return room == "rough_bar" ? "rough bar/" : room == "beer_bar" ? "bbar/" : "plazabar/";
}
const char* bar_file(const std::string& room) {
    return room == "rough_bar" ? "divebar new.SSM" : room == "beer_bar" ? "bbar new.SSM" : "plazabar new.SSM";
}

// A room of free size is put together cell by cell from the pieces of one model, each made for one cell and the side
// towards -y. Its floor lies lower than the station's.
// medidroids: gets the health charts whose droid flies.
void build_free(Builder& scene, const std::string& data, const RoomPlacement& room, std::vector<Fitting>& medidroids,
                const FreeParts& parts) {
    const bool sick = room.type == "sick_bay", love = room.type == "love_nest", lab = room.type == "laboratory";
    const bool bar = bar_room(room.type), disco = room.type == "disco";
    const std::string folder = data + (bar     ? bar_folder(room.type)
                                       : disco ? "disco/"
                                       : sick  ? "sickbay/"
                                       : love  ? "Love/"
                                       : lab   ? "lab/"
                                               : "bunk/"),
                      file = bar     ? bar_file(room.type)
                             : disco ? "disco double.SSM"
                             : sick  ? "sickbay double.SSM"
                             : love  ? "love.SSM"
                             : lab   ? "lab new.SSM"
                                     : "bunk double.SSM";
    using Meshes = std::vector<std::string>;
    const Meshes frame = bar           ? Meshes{"door", "door left", "door right"}
                         : sick || lab ? Meshes{"frame left", "frame right", "door left", "door right"}
                         : love        ? Meshes{"frame"}
                                       : Meshes{"doorframe", "door left", "door right"};
    const Meshes corner = love || lab ? Meshes{"corner in", "corner out"} : Meshes{"corner"};
    // The bars' walls have one side only.
    const Meshes wall = bar ? Meshes{"edge"} : Meshes{"wall in", "wall out"};
    const Footprint f = room_footprint(room);
    const auto at = [](int x, int y, int quarter_turns) {
        return Transform{{(x + 0.5f) * kCellSize, (y + 0.5f) * kCellSize, 0}, quarter_turns * 512.0f};
    };

    // Cells whose floor a piece of furniture brings itself.
    std::vector<bool> taken(static_cast<size_t>(f.along) * static_cast<size_t>(f.across));
    const Area area{room.x, room.y, f.along, f.across};
    for (const Fitting& piece : room.fittings) {
        if (piece.type == "door") continue;
        const bool extra = piece.type == "clock" || piece.type == "teevee" || piece.type == "lavalamp";
        for (const auto& cell : fitting_cells(piece, true))
            if (brings_floor(piece.type) && covers(area, cell[0], cell[1]))
                taken[static_cast<size_t>((cell[1] - room.y) * f.along + cell[0] - room.x)] = true;
        if (!parts.fittings) continue;
        const Transform where = at(piece.x, piece.y, piece.quarter_turns);
        if (piece.type == "bunk")
            scene.model(folder, file, where, {"bunk base", "bunk base/floor", "bunk pod", "bunk door", "bunk inner"});
        else if (piece.type == "health_charts")  // its droid flies: view()
            scene.model(folder, file, where, {"monitor", "monitor/floor"}), medidroids.push_back(piece);
        else if (piece.type == "dispenser")
            scene.model(folder, file, where, {"dispenser", "dispenser/floor"});
        else if (piece.type == "medi_bed")
            scene.model(folder, "medidroid.SSM", where);
        else if (piece.type == "x_ray_machine")
            scene.model(folder, file, where, {"XRAYMACHINE", "XRAYMACHINE/floor"});
        else if (piece.type == "waiting_couch")
            scene.model(folder, file, where, {"waitingroomchair", "waitingroomchair/floor"});
        else if (piece.type == "love_chair")
            scene.model(folder, file, where, {"chair", "chair/floor"});
        else if (piece.type == "love_bench")
            scene.model(folder, file, where, {"bench", "bench/floor"});
        else if (bar && !extra) {
            // Counter and table; the rough bar's counter turns about a corner of its cells.
            Transform turning = where;
            const std::array<float, 2> centre = bar_point(piece);
            turning.offset = {centre[0] * kCellSize, centre[1] * kCellSize, 0};
            if (bar_table(piece.type))
                scene.model(folder, file, turning, {"table", "table/floor"});
            else  // the beer and cocktail bar's counters carry signs and lights
                scene.model(folder, file, turning, {"bar", "signs", "signs/signs01", "pillers"});
        } else if (const char* own = lab_model(piece.type))
            scene.model(data + "lab/", own, where);
        else if (extra)
            furnish(scene, data, piece.type, where);
    }
    for (int j = 0; j < f.across; ++j)
        for (int i = 0; i < f.along; ++i) {
            const int x = room.x + i, y = room.y + j;
            if (parts.floor && !taken[static_cast<size_t>(j * f.along + i)])
                scene.model(folder, file, at(x, y, 0), {"Scene Root/floor"});
            // The sides of the cell that are sides of the room: north, east, south, west.
            const bool edge[4] = {j == 0, i == f.along - 1, j == f.across - 1, i == 0};
            for (int side = 0; side < 4; ++side) {
                if (!edge[side]) continue;
                const bool door = std::any_of(room.fittings.begin(), room.fittings.end(), [&](const Fitting& p) {
                    return p.type == "door" && p.x == x && p.y == y && p.quarter_turns % 4 == side;
                });
                if (door ? parts.doors : parts.shell) scene.model(folder, file, at(x, y, side), door ? frame : wall);
                // The corner piece is made for north west; it closes the gap where this side meets the one before it.
                if (parts.shell && edge[(side + 3) % 4]) scene.model(folder, file, at(x, y, side), corner);
            }
        }
}

// A room of fixed size. at: where its model lies, a pit under it shifts that. pit: it brings its own floor.
struct RigidRoom {
    Transform at;
    bool pit;
};
RigidRoom build_rigid(Builder& scene, const std::string& data, const RoomPlacement& room) {
    const RoomModel& model = room_model(room.type);
    const std::string folder = data + model.folder;
    Transform at;
    at.turn = static_cast<float>(room.quarter_turns * 512);
    at.offset = room_position(room);
    // The gallery's window is the model's +y, where every other room has its front.
    if (room.type == "viewing_gallery") at.turn += 1024;
    // The floor is left out under a room that has a pit, and the pit says where the model's origin belongs.
    Vec3 pit_centre{};
    const bool pit = scene.pit(folder, model.file, pit_centre);
    const Vec3 shift = at.rotate(pit_centre);
    at.offset = {at.offset.x - shift.x, at.offset.y - shift.y, 0};
    // The monks level the land under their temple to the sea's height.
    if (room.type == "temple") at.offset.z = -kLandWaterLevel;
    std::vector<std::string> only = model.only;
    // Once it is built its droid and barrier move: StationScene::view().
    if (room.type == "cargo_bay" && room.stage >= kStageBuilt) {
        only = {"cargo base1", "below"};
        for (int slot = 0; slot < kCargoSlots; ++slot)
            only.push_back(std::to_string(slot / 10) + std::to_string(slot % 10));
    }
    // Once built the hotels' doors and windows and the lavotron's lamp move: StationScene::view().
    if (hotel_stars(room.type) && room.stage >= kStageBuilt) only = {"hotel", "below"};
    if (room.type == "lavotron" && room.stage >= kStageBuilt)
        only = {"refresh door", "refresh", "refresh fan", "below"};
    // Once built the gallery's shutters slide: view().
    if (room.type == "viewing_gallery" && room.stage >= kStageBuilt)
        only = {"gallery", "riser01", "riser02", "riser03", "below"};
    // A built column or temple is put together anew for every picture: view().
    if ((room.type != "gunner" && room.type != "temple") || room.stage < kStageBuilt)
        scene.model(folder, model.file, at, only);
    if (room.type == "recycler") {
        Transform machine = at;
        machine.offset = at.apply({0, kCellSize, 0});
        scene.model(folder, model.file, machine, {"recycler"});
        // Once it is built its parts move: StationScene::view().
        if (room.stage < kStageBuilt)
            for (const RecyclerPart& part : recycler_parts(at, {}))
                scene.model(folder, model.file, part.at, {part.mesh});
    }
    return {at, pit};
}

// One colour, laid over the picture with so much of it.
const Image& solid(std::map<std::string, Image>& textures, uint32_t colour, int alpha) {
    const auto [it, added] = textures.emplace("solid:" + std::to_string(colour) + " " + std::to_string(alpha), Image());
    if (added) {
        it->second = Image(1, 1);
        uint32_t& p = it->second.px[0] = static_cast<uint32_t>(alpha) << 24;
        for (int shift = 0; shift < 24; shift += 8)
            p |= (colour >> shift & 255) * static_cast<uint32_t>(alpha) / 255 << shift;
        it->second.translucent = true;
    }
    return it->second;
}

// The corners around what the pointer is on (the exe, 0x6A6530): the legs of a corner and its height over the floor.
constexpr float kMarkLeg = 100, kMarkHeight = 10;
// Where the gun of a Security Column is: over the floor and in front of its middle, by the meshes of its model.
constexpr float kColumnGun = 215, kColumnMuzzle = 90;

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

Vec3 room_position(const RoomPlacement& room) {
    const Footprint f = room_footprint(room);
    return {(room.x + f.along / 2.0f) * kCellSize, (room.y + f.across / 2.0f) * kCellSize, 0};
}

Vec3 portable_position(const PortablePlacement& portable) {
    return {(portable.x + 0.5f) * kCellSize, (portable.y + 0.5f) * kCellSize, 0};
}

// Every crate is the same model in the picture of what it holds (the exe's list, 0x635A70).
std::string crate_skin(const std::string& type) {
    static const std::map<std::string, std::string> names{
        {"hard_plan_crate", "hardplan"},       {"scutter_crate", "scutter"},
        {"technology_crate", "technology"},    {"furniture_crate", "furniture"},
        {"furniture_plan_crate", "furniture"}, {"industrial_crate", "industrial"},
        {"medical_supply_crate", "medical"},   {"food_supply_crate", "food"},
        {"hardware_crate", "hardware"},        {"luxury_item_crate", "luxury"},
        {"damaged_goods_crate", "trashed"},    {"ore_crate", "ore"},
        {"alien_artifact_crate", "alien"},     {"black_market_goods_crate", "black market"}};
    const auto found = names.find(type);
    return "cargo types/" + (found == names.end() ? "dunno" : found->second) + ".tga";
}

// One piece out of the many of a rubbish model, by a number of its own (the exe, 0x402EA0). Junk is what the station
// was left with, litter what its guests drop.
void rubbish(Builder& scene, const std::string& data, bool junk, int number, const Transform& at) {
    static const std::vector<std::string> kJunk{"medi pak",  "plate01", "plate02", "pipe01",   "pipe02",      "knut",
                                                "drink can", "wheel",   "boot",    "glove",    "gloop",       "metal",
                                                "panel",     "packet",  "lid",     "big tank", "beaten panel"},
        kLitter{"carton",  "drinks can", "crisp bag", "cup",     "bag",     "paper08", "paper01",
                "paper02", "paper03",    "paper04",   "paper05", "paper06", "paper07"};
    const std::vector<std::string>& pieces = junk ? kJunk : kLitter;
    scene.model(data + "Garbage/", junk ? "garbage.SSM" : "vending garbage.SSM", at,
                {pieces[static_cast<size_t>(number) % pieces.size()]});
}

// A crate, and over it the mould of what has spoiled more than half (the exe, 0x5E2830 and its picture degen_trashed).
void crate_model(Builder& scene, const std::string& data, const PortablePlacement& crate, const Transform& at,
                 std::vector<WorldTriangle>& out, std::map<std::string, Image>& textures) {
    scene.skin = crate_skin(crate.type);
    scene.model(data + "Cargo/", "crate.SSM", at);
    if (const int mould = std::min(7, rot_look(crate))) {
        const size_t first = out.size();
        scene.skin = "cargo types/degen_trashed.tga";
        scene.model(data + "Cargo/", "crate.SSM", at);
        for (size_t i = first; i < out.size(); ++i)
            out[i].texture = &faded(textures, *out[i].texture, mould), out[i].blend = true;
    }
    scene.skin.clear();
}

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
    Model gallery;
    std::vector<std::vector<const Image*>> gallery_pictures;  // per mesh and submesh
    std::vector<Occupancy> occupied;
    std::vector<DiscoPose> discos;
    Model dj, disco;  // the disco's own model holds the flying lights
    std::vector<const Image*> dj_pictures;
    std::vector<std::vector<const Image*>> disco_pictures;  // per mesh and submesh
    std::vector<size_t> light_meshes;                       // of disco: the body of a light and its lamp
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
    std::vector<HoldPose> sorting;
    Model cargo;                                            // the model of the hold, for its droid and barrier
    std::vector<std::vector<const Image*>> cargo_pictures;  // per mesh and submesh
    std::vector<RecyclerPose> poses;
    Model recycler;
    std::vector<std::vector<const Image*>> recycler_pictures;  // per mesh and submesh
    std::vector<Fitting> charts;                               // each has a droid
    std::vector<Fitting> doors;                                // the cells of the brigs, as many
    SecurityPose security;
    SkyPose sky;
    std::vector<AnalyserPose> analysers;
    std::vector<RangeRing> rings;
    Model prison;
    std::vector<std::vector<const Image*>> prison_pictures;  // per mesh and submesh
    std::vector<MedidroidPose> droids;
    std::vector<Vec3> steam;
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

StationScene::~StationScene() = default;

StationScene::StationScene(const std::string& game_dir, const MissionStart& start, uint32_t level_seed)
    : parts_(std::make_unique<Parts>()) {
    parts_->data = game_dir + "/data/";
    parts_->floor = lay_floor(level_seed);
    parts_->crate = load_ssm(read_file(parts_->data + "Cargo/crate.SSM"));
    parts_->pod = load_ssm(read_file(parts_->data + "Cargo/pod2 ani.SSM"));
    const auto pictures = [&](const Model& model, const std::string& folder, std::vector<const Image*>& out) {
        for (const Mesh& mesh : model.meshes)
            for (const Submesh& s : mesh.submeshes)
                out.push_back(s.texture.empty() ? nullptr
                                                : &load_texture(parts_->textures, parts_->data, folder, s.texture));
    };
    // By Figure::Model: folder, file, and the one mesh of it, if it is not all of them.
    constexpr const char* kActors[][3] = {{"", "scutter.ssm", ""},
                                          {"", "salt hog.ssm", ""},
                                          {"", "grey.ssm", ""},
                                          {"", "grekkatag.SSM", ""},
                                          {"", "zedem.ssm", ""},
                                          {"", "siren.ssm", ""},
                                          {"", "malesiren.ssm", ""},
                                          {"", "gor.ssm", ""},
                                          {"", "karmarama.ssm", ""},
                                          {"", "turk.ssm", ""},
                                          {"", "gem slug.ssm", ""},
                                          {"vermin/", "wreevilat.SSM", "wreevilat"},
                                          {"", "policescutter.SSM", "scut"},
                                          {"gunner/", "gunner.SSM", "gunner body"},
                                          {"", "penance suit.ssm", "body"},  // the others are boxes of its skeleton
                                          {"memau/", "memau.SSM", ""},
                                          {"droids/", "piano.SSM", "piano"}};  // so are these
    for (int i = 0; i < Figure::kModels; ++i) {
        const auto& [folder, file, only] = kActors[i];
        Model& model = parts_->actors[i] = load_ssm(read_file(parts_->data + folder + file));
        const std::string name = only;
        if (!name.empty())
            model.meshes.erase(std::remove_if(model.meshes.begin(), model.meshes.end(),
                                              [&](const Mesh& mesh) { return mesh.name != name; }),
                               model.meshes.end());
        pictures(model, parts_->data + folder, parts_->actor_pictures[i]);
    }
    parts_->recycler = load_ssm(read_file(parts_->data + "Recycler/recycler.SSM"));
    for (const Mesh& mesh : parts_->recycler.meshes) {
        std::vector<const Image*>& own = parts_->recycler_pictures.emplace_back();
        for (const Submesh& s : mesh.submeshes)
            own.push_back(s.texture.empty()
                              ? nullptr
                              : &load_texture(parts_->textures, parts_->data, parts_->data + "Recycler/", s.texture));
    }
    const auto room_parts = [&](Model& model, const std::string& folder, const std::string& file,
                                std::vector<std::vector<const Image*>>& out) {
        model = load_ssm(read_file(parts_->data + folder + file));
        for (const Mesh& mesh : model.meshes) {
            std::vector<const Image*>& own = out.emplace_back();
            for (const Submesh& s : mesh.submeshes)
                own.push_back(s.texture.empty()
                                  ? nullptr
                                  : &load_texture(parts_->textures, parts_->data, parts_->data + folder, s.texture));
        }
    };
    for (size_t i = 0; i < parts_->hotel.size(); ++i)
        room_parts(parts_->hotel[i], "Hotels/", std::to_string(i + 1) + "star.SSM", parts_->hotel_pictures[i]);
    room_parts(parts_->lavotron, "refresh/", "refresh.SSM", parts_->lavotron_pictures);
    room_parts(parts_->temple, "temple/", "temple.SSM", parts_->temple_pictures);
    room_parts(parts_->gallery, "gallery/", "gallery.SSM", parts_->gallery_pictures);
    // The model's plane of stars has no picture: here a fixed sprinkle of them. ponytail: the original draws it so
    // that they seem endlessly far.
    Image& stars = parts_->textures["stars"] = Image(256, 256);
    std::fill(stars.px.begin(), stars.px.end(), 0xFF000000);
    for (uint32_t i = 0, seed = 1; i < 400; ++i) {
        seed = seed * 214013 + 2531011;
        const uint32_t light = 80 + (seed >> 3) % 176;
        stars.px[(seed >> 16) % stars.px.size()] = 0xFF000000 | light << 16 | light << 8 | light;
    }
    for (size_t m = 0; m < parts_->gallery.meshes.size(); ++m) {
        Mesh& mesh = parts_->gallery.meshes[m];
        if (mesh.name != "stars") continue;
        for (Submesh& s : mesh.submeshes)
            for (Vertex& v : s.vertices) {
                v.u = mesh.points[v.point].x / 2304;
                v.v = mesh.points[v.point].z / 1792;
            }
        std::fill(parts_->gallery_pictures[m].begin(), parts_->gallery_pictures[m].end(), &stars);
    }
    parts_->window_dark = &load_texture(parts_->textures, parts_->data, parts_->data + "Hotels/", "windowoff.tga");
    parts_->dj = load_ssm(read_file(parts_->data + "dj.SSM"));
    pictures(parts_->dj, parts_->data, parts_->dj_pictures);
    room_parts(parts_->disco, "disco/", "disco double.SSM", parts_->disco_pictures);
    for (size_t m = 0; m < parts_->disco.meshes.size(); ++m)
        if (parts_->disco.meshes[m].name == "droidhed" || parts_->disco.meshes[m].name == "droidlite")
            parts_->light_meshes.push_back(m);
    parts_->cargo = load_ssm(read_file(parts_->data + "Cargo/cargo.SSM"));
    for (const Mesh& mesh : parts_->cargo.meshes) {
        std::vector<const Image*>& own = parts_->cargo_pictures.emplace_back();
        for (const Submesh& s : mesh.submeshes)
            own.push_back(s.texture.empty()
                              ? nullptr
                              : &load_texture(parts_->textures, parts_->data, parts_->data + "Cargo/", s.texture));
    }
    room_parts(parts_->trees, "vegetation/", "trees.SSM", parts_->tree_pictures);
    room_parts(parts_->weeds, "vegetation/", "weeds.SSM", parts_->weed_pictures);
    for (int i = 0; i < 7; ++i)
        parts_->clocks[static_cast<size_t>(i)] = &load_texture(
            parts_->textures, parts_->data, parts_->data + "Interface/clock/", std::to_string(i) + ".tga");
    parts_->sickle = &load_texture(parts_->textures, parts_->data, parts_->data + "Interface/", "32harvest.tga");
    parts_->shadow = load_texture(parts_->textures, parts_->data, parts_->data, "shadowtree.tga");
    make_shadow(parts_->shadow);
    parts_->prison = load_ssm(read_file(parts_->data + kPrisonFolder + kPrisonFile));
    for (const Mesh& mesh : parts_->prison.meshes) {
        std::vector<const Image*>& own = parts_->prison_pictures.emplace_back();
        for (const Submesh& s : mesh.submeshes)
            own.push_back(s.texture.empty()
                              ? nullptr
                              : &load_texture(parts_->textures, parts_->data, parts_->data + kPrisonFolder, s.texture));
    }
    for (const Mesh& mesh : load_ssm(read_file(parts_->data + "sickbay/sickbay double.SSM")).meshes) {
        if (mesh.name != "medterminal") continue;
        parts_->droid = mesh;
        for (const Submesh& s : mesh.submeshes)
            parts_->droid_pictures.push_back(s.texture.empty() ? nullptr
                                                               : &load_texture(parts_->textures, parts_->data,
                                                                               parts_->data + "sickbay/", s.texture));
    }
    // The original draws it in 0x501E4F32: colour and alpha of the picture times these.
    Image& mark = parts_->mark = load_texture(parts_->textures, parts_->data, parts_->data + "hilite/", "border1.tga");
    const auto tint = [](Image& image) {
        constexpr uint32_t kColour = 0x501E4F32;
        for (uint32_t& p : image.px) {
            uint32_t out = 0;
            for (int shift = 0; shift < 32; shift += 8)
                out |= (p >> shift & 255) * (kColour >> shift & 255) / 255 << shift;
            p = out;
        }
    };
    tint(mark);
    for (Image& level : mark.smaller) tint(level);
    place(start.rooms, start.portables, {});
}

namespace {
Figure::Model model_of(const std::string& race) {
    constexpr std::pair<const char*, Figure::Model> kModels[] = {{"grey", Figure::kGrey},
                                                                 {"targ", Figure::kTarg},
                                                                 {"zedem_monk", Figure::kZedem},
                                                                 {"siren", Figure::kSiren},
                                                                 {"male_siren", Figure::kMaleSiren},
                                                                 {"gor", Figure::kGor},
                                                                 {"karmarama", Figure::kKarmarama},
                                                                 {"turakken", Figure::kTurakken},
                                                                 {"gem_slug", Figure::kGemSlug},
                                                                 {kPenitent, Figure::kSuit}};
    for (const auto& [name, model] : kModels)
        if (race == name) return model;
    return Figure::kSaltHog;
}

// The key of a race's name in interface.txt. assumption: the Turakken are the ones listed as scientists.
const char* name_key(const std::string& race) {
    constexpr std::pair<const char*, const char*> kKeys[] = {{"grey", "grey"},
                                                             {"targ", "targ"},
                                                             {"zedem_monk", "zedem"},
                                                             {"siren", "siren"},
                                                             {"male_siren", "malesiren"},
                                                             {"gor", "gor"},
                                                             {"karmarama", "karmarama"},
                                                             {"turakken", "scientist"},
                                                             {"gem_slug", "gemslug"},
                                                             {kPenitent, "penancesuit"}};
    for (const auto& [name, key] : kKeys)
        if (race == name) return key;
    return "Salthog";
}

// The mesh with the pictures of a prisoner of that race.
const char* mugshot(const std::string& race) {
    constexpr std::pair<const char*, const char*> kShots[] = {
        {"gem_slug", "mugshot01"}, {"gor", "mugshot02"},        {"grey", "mugshot03"},     {"karmarama", "mugshot04"},
        {"siren", "mugshot05"},    {"male_siren", "mugshot06"}, {"salt_hog", "mugshot07"}, {"targ", "mugshot08"},
        {"turakken", "mugshot09"}, {"zedem_monk", "mugshot10"}};
    for (const auto& [name, mesh] : kShots)
        if (race == name) return mesh;
    return "";
}
}  // namespace

namespace {

// ponytail: assumption, vermin keep the half size the original gives them at birth.
constexpr float kVerminScale = 0.5f;

// The diseases with a picture in data/disease: alien spawn, cold and radiation sickness do not show.
constexpr const char* kSkins[kDiseases] = {"ExplodyHead", "BlotchyGreen", "SpacePlague", nullptr,
                                           nullptr,       nullptr,        "SolarFever",  "LunaPsychosis",
                                           "Nymphitus",   "GutWorms",     "DroopEye",    "Hyperactivitus"};
// How often each picture repeats over the skin (the exe, 0x7493A8).
constexpr float kSkinScale[kDiseases] = {2, 10, 2, 0, 0, 0, 3, 2, 6, 4.5f, 4.5f, 3};
bool shows(int disease) {
    return disease > 0 && kSkins[disease - 1];
}

// The two of a chat take turns every two seconds.
const char* talks(int round, int until, int number, int partner) {
    const bool first = ((until - round) / (2 * World::kRoundsPerSecond)) % 2 == 0;
    return first == (number > partner) ? "talk" : "listen";
}

// The races whose model has a walk with bound hands, and those that hold a laser.
bool walks_as_convict(const std::string& race) {
    return race != "gor" && race != "targ" && race != "karmarama" && race != "turakken";
}
// The take of the race's shot, nullptr: its model has none.
const char* shot_take(const std::string& race) {
    if (race == "gor") return "lazerfire";
    if (race == "salt_hog" || race == "grey" || race == "targ" || race == "karmarama" || race == "zedem_monk")
        return "firelazer";
    return nullptr;
}

// From one place on the floor towards another, 2048 per turn, 0 towards +y.
int towards(float dx, float dy) {
    return static_cast<int>(std::lround(std::atan2(-dx, dy) * 1024 / kPi)) & 2047;
}

// The models of the races name some takes of a bar otherwise, and not every race has them all: {take, others}.
constexpr const char* kOtherTakes[][3] = {{"breathatbar", "breathingatbar", "barbreathing"},
                                          {"drinkatbar", "drink", "drinkingatbar"},
                                          {"orderdrink", "breathatbar", "Stand"},
                                          {"chairbreathing", "sitting", "Stand"},
                                          {"drinkbeer", "sitting", "Stand"},
                                          {"talkleft", "chairbreathing", "sitting"},
                                          {"drunksleep", "drunk", "sitting"},
                                          {"dance", "dancexx", "Stand"}};

// A guest of a bar: from the door to its seat, from one seat to the next, and out again.
void in_bar(const World& world, const Peep& p, float fraction, Figure& figure) {
    const std::array<float, 2> from = walk_start(p), to = world.inside(p);
    const float done = std::min(1.0f, (p.busy + fraction) / static_cast<float>(std::max(1, world.walk_in(p))));
    figure.position = {(from[0] + (to[0] - from[0]) * done) * kCellSize,
                       (from[1] + (to[1] - from[1]) * done) * kCellSize, 0};
    figure.heading = towards(to[0] - from[0], to[1] - from[1]);
    figure.take = "Walk";
    const Room& room = world.rooms()[static_cast<size_t>(p.target)];
    if (done < 1 || p.act == Peep::kBarLeaves || p.place < 0 || p.place >= static_cast<int>(room.at.fittings.size()))
        return;
    const Fitting& piece = room.at.fittings[static_cast<size_t>(p.place)];
    const std::array<float, 2> centre = bar_point(piece);
    figure.heading = towards(centre[0] - to[0], centre[1] - to[1]);
    if (bar_table(piece.type))
        figure.take = p.act == Peep::kBarAsleep   ? "drunksleep"
                      : p.act == Peep::kBarDrinks ? "drinkbeer"
                      : p.act == Peep::kBarTalks  ? "talkleft"
                                                  : "chairbreathing";
    else
        figure.take = p.act == Peep::kBarDrinks   ? "drinkatbar"
                      : p.act == Peep::kBarOrders ? "orderdrink"
                                                  : "breathatbar";
}

// A guest of a disco: over the floor to its spot, a dance take once a beat there, and back to the door.
void on_floor(const World& world, const Peep& p, float fraction, Figure& figure) {
    const std::array<float, 2> from = walk_start(p), to = world.inside(p);
    const float done = std::min(1.0f, (p.busy + fraction) / static_cast<float>(std::max(1, world.walk_in(p))));
    figure.position = {(from[0] + (to[0] - from[0]) * done) * kCellSize,
                       (from[1] + (to[1] - from[1]) * done) * kCellSize, 0};
    figure.heading = towards(to[0] - from[0], to[1] - from[1]);
    figure.take = "Walk";
    if (done < 1 || p.act == Peep::kGoesOff) return;
    const Room& room = world.rooms()[static_cast<size_t>(p.target)];
    figure.heading = p.charge;
    figure.take = "dance";
    // PEEP_DANCE_MIXUP: every second one is half a beat behind (the exe, 0x457DD0). A still record holds them.
    const float behind = (p.number & 1) && world.tuned("PEEP_DANCE_MIXUP", 1) ? 0.5f : 0.0f;
    const float ahead = room.working() ? room.disco.tempo * room.disco.pitch * fraction : 0;
    figure.beat = std::fmod(room.disco.beat + ahead + behind, 1.0f);
}

// Doctor or patient in a sick bay: on the way to a piece, or at it.
void in_bay(const World& world, const Peep& p, float fraction, Figure& figure) {
    const std::array<float, 2> at = world.inside(p), to = world.bay_spot(p, p.place), from = world.bay_spot(p, p.came);
    figure.position = {at[0] * kCellSize, at[1] * kCellSize, 0};
    const int way = world.bay_way(p);
    if (p.stride < way) {
        const float dx = to[0] - from[0], dy = to[1] - from[1], step = fraction / static_cast<float>(way);
        figure.position.x += dx * step * kCellSize, figure.position.y += dy * step * kCellSize;
        figure.heading = static_cast<int>(std::lround(std::atan2(-dx, dy) * 1024 / kPi)) & 2047;
        figure.take = world.ill(p) ? "walksick" : "Walk";
        return;
    }
    if (p.place < 0) return;
    const Fitting& piece = world.rooms()[static_cast<size_t>(p.target)].at.fittings[static_cast<size_t>(p.place)];
    const Peep* const other = world.at_piece(p.target, p.place, !p.patient);
    const bool both = other && other->stride >= world.bay_way(*other);
    const int busy = p.patient ? p.busy : both ? other->busy : 0;
    int heading = 1024;  // towards the wall the piece stands at, before it is turned
    figure.take = "Stand";
    if (piece.type == "waiting_couch") {
        heading = 0, figure.take = "sitting";  // looks into the room
    } else if (piece.type == "health_charts" && !p.patient) {
        heading = 1536;  // at the monitor
        const std::vector<Medidroid>& droids = world.rooms()[static_cast<size_t>(p.target)].medidroids;
        if (both && static_cast<size_t>(p.place) < droids.size()) {
            const Medidroid& m = droids[static_cast<size_t>(p.place)];
            if (m.state == Medidroid::State::kHome && m.count > 0) figure.take = "callpod";
            if (m.state == Medidroid::State::kDiagnosis) figure.take = "typingpod";
        }
    } else if (piece.type == "dispenser") {
        heading = p.patient ? 1024 : 512;
        if (both) figure.take = p.patient ? "pressbutton" : "ponder";
    } else if (piece.type == "medi_bed") {
        heading = 1536;  // the patient has the bed behind it and lies back on it, the doctor faces it
        if (both) figure.take = p.patient ? "table" : "heal";
    } else if (piece.type == "x_ray_machine") {
        // Between the plates, with half a turn after the first picture.
        heading = 512;
        const int skill = p.patient ? both ? other->talent[0] : 0 : p.talent[0];
        if (p.patient && busy > World::piece_rounds(piece.type, skill) / 2) heading = 1536;
        if (both && !p.patient) figure.take = "ponder";
    }
    figure.heading = (heading + piece.quarter_turns * 512) & 2047;
}

}  // namespace

std::vector<PlantPose> plant_poses(const World& world, float fraction) {
    std::vector<PlantPose> out;
    for (const Plant& p : world.plants()) {
        PlantPose pose;
        pose.at = {(p.x + 0.5f) * kCellSize, (p.y + 0.5f) * kCellSize, 0};
        const LandCell& c = world.land().at(p.x, p.y);
        pose.at.z = -ground_height(world.land(), pose.at.x, pose.at.y);
        if (p.type == 20) pose.at.z -= c.water;  // the lily floats
        pose.type = p.type, pose.heading = p.heading, pose.state = p.state, pose.harvest = p.harvest;
        pose.size = std::max(0.0f, p.size + (p.size - p.before) * fraction);
        pose.grown = std::max(0.0f, std::min(1.0f, p.size / p.full));
        out.push_back(pose);
    }
    return out;
}

std::vector<Figure> figures(const World& world, float fraction, Deck deck) {
    std::vector<Figure> out;
    // Where it is between the cell it comes from and the one it walks to; true while under way.
    const auto stand = [&](const Walker& w, Figure& figure) {
        const bool walking = (w.x != w.from_x || w.y != w.from_y) && w.walked < World::kRoundsPerCell;
        const float done = walking ? std::min(1.0f, (w.walked + fraction) / World::kRoundsPerCell) : 1;
        figure.position = {(w.from_x + (w.x - w.from_x) * done + 0.5f) * kCellSize,
                           (w.from_y + (w.y - w.from_y) * done + 0.5f) * kCellSize, 0};
        figure.heading = w.heading;
        if (deck == Deck::kBio) figure.position.z = -ground_height(world.land(), figure.position.x, figure.position.y);
        return walking;
    };
    // How long ago it took the lift, in rounds.
    const auto rode = [&](const Walker& w) { return static_cast<float>(world.round() - w.lift.round) + fraction; };
    // The exe's effect goes 32 of its 1024 a round, an arrival only through the second half of them.
    const auto arrive = [&](const Walker& w, Figure& figure) {
        if (!world.appearing(w)) return;
        figure.suck = std::min(1023.0f, 512 + 32 * rode(w));
        figure.ride = w.deck > w.lift.from ? Figure::kArrivesUp : Figure::kArrivesDown;
    };
    // What still vanishes on the deck it left.
    const auto leave = [&](const Walker& w, Figure figure) {
        if (w.lift.from != deck || rode(w) >= World::kVanishRounds) return;
        figure.position = {(w.lift.x + 0.5f) * kCellSize, (w.lift.y + 0.5f) * kCellSize, 0};
        figure.heading = w.lift.heading;
        figure.suck = std::min(1023.0f, 32 * rode(w));
        figure.ride = w.deck > w.lift.from ? Figure::kLeavesUp : Figure::kLeavesDown;
        out.push_back(figure);
    };
    for (const Scuzzer& s : world.scuzzers()) {
        Figure left;
        left.crate = s.load ? s.load->type : "";
        if (s.police) left.model = Figure::kPoliceScuzzer, left.key = "PoliceScutter";
        leave(s, left);
        if (s.deck != deck) continue;
        Figure figure;
        const bool walking = stand(s, figure);
        figure.crate = s.load ? s.load->type : "";
        using Job = Scuzzer::Job;
        // Stowing: from the gate 384 units into the hold, puts the crate down and comes out again (the exe, 0x441AA0).
        if (s.job == Job::kStow && s.busy > 1 && s.target >= 0 && s.target < static_cast<int>(world.rooms().size())) {
            // busy 2 to kStowDrop on the way in, after that on the way out.
            const float way = s.busy < World::kStowDrop ? static_cast<float>(s.busy - 2) + fraction
                              : s.busy == World::kStowDrop
                                  ? World::kStowDrive
                                  : World::kStowDrop + World::kStowDrive + 1 - s.busy - fraction;
            const float share = std::max(0.0f, std::min(1.0f, way / World::kStowDrive));
            const bool from_left = s.x < world.rooms()[static_cast<size_t>(s.target)].at.x;
            figure.position.x += (from_left ? 384 : -384) * share;
        }
        figure.take = walking                                        ? (!figure.crate.empty() ? "boxshuffle" : "Walk")
                      : s.job == Job::kBuild                         ? "work"
                      : s.job == Job::kRepair                        ? "work2"
                      : s.job == Job::kClean || s.job == Job::kEmpty ? "sweep"
                      : s.job == Job::kDump                          ? "throwobject"
                      : s.job == Job::kCharge                        ? "charge"
                      : s.job == Job::kDefuse                        ? "work"
                      : s.job == Job::kArrest                        ? "shrug"
                      : !figure.crate.empty()                        ? "boxstand"
                                                                     : "stand";
        if (s.police) figure.model = Figure::kPoliceScuzzer, figure.key = "PoliceScutter";
        arrive(s, figure);
        out.push_back(figure);
    }
    // The cocktail bar's pianist floats about its room and plays while the bar works.
    for (const Room& room : world.rooms()) {
        if (room.at.type != "cocktail_bar" || room.at.deck != deck || !room.built()) continue;
        const Pianist at = pianist(room, fraction);
        Figure figure;
        figure.model = Figure::kPianist, figure.key = "cocktailbar";
        figure.position = {at.at[0] * kCellSize, at.at[1] * kCellSize, 0};
        figure.heading = at.heading & 2047;
        // The takes: turnon 31 pictures, turnoff 46, 30 a second.
        const float since = (static_cast<float>(world.round() - room.switched) + fraction) / World::kRoundsPerSecond;
        const bool switching = since < (room.playing ? 31 : 46) / 30.0f;
        if (switching) figure.since = since;
        figure.take = room.playing ? (switching ? "turnon" : "play") : (switching ? "turnoff" : "off");
        out.push_back(figure);
    }
    // A Security Column sits closed until it has its eye on somebody, comes out, turns after it and shoots.
    for (const Room& room : world.rooms()) {
        if (room.at.type != "gunner" || room.at.deck != deck || !room.built()) continue;
        Figure figure;
        figure.model = Figure::kColumn, figure.key = "Gunner";
        figure.position = room_position(room.at);
        figure.heading = room.at.quarter_turns * 512;
        const float held = static_cast<float>(world.round() - room.roused) + fraction;
        const float shot = static_cast<float>(world.round() - room.fired) + fraction;
        const auto once = [&](const char* take, float rounds) {
            figure.take = take, figure.since = rounds / World::kRoundsPerSecond;
        };
        // The takes: offtostand 7 pictures, tofire 8, fire 3, standtooff 6, 30 a second.
        if (!room.watches) {
            if (held < 1.2f)
                once("standtooff", held);
            else
                figure.take = "off";
        } else {
            for (const Peep& p : world.peeps())
                if (p.number == room.watches)
                    figure.heading = towards((p.x + 0.5f) * kCellSize - figure.position.x,
                                             (p.y + 0.5f) * kCellSize - figure.position.y);
            if (held < 1.4f)
                once("offtostand", held);
            else if (shot < 0.6f)
                once("fire", shot);
            else
                figure.take = "stand";
        }
        out.push_back(figure);
    }
    for (const Peep& p : world.peeps()) {
        Figure left;
        left.model = model_of(p.race), left.key = name_key(p.race), left.take = "Stand";
        leave(p, left);
        if (p.deck != deck || hidden(world, p)) continue;
        Figure figure;
        const bool walking = stand(p, figure);
        figure.model = model_of(p.race);
        figure.take = walking ? (world.ill(p) ? "walksick" : "Walk") : "Stand";
        figure.key = name_key(p.race);
        const std::string room =
            p.job == Peep::Job::kUse ? world.rooms()[static_cast<size_t>(p.target)].at.type : std::string();
        const bool machine = room == "recycler" || room == "workshop";
        if (p.crime < 0) {
            figure.marked = static_cast<float>(peep_size(p.race).height) + 100;
            figure.restless = world.restless(p);
            if (walking && walks_as_convict(p.race)) figure.take = "convictwalk";
        } else if ((p.resident || p.side) && !p.spy) {
            // The exe, 0x5FF270: whoever is employed carries the logo of its corporation.
            figure.badge = static_cast<float>(peep_size(p.race).height) + 50;
            figure.side = p.side;
        }
        if (p.job == Peep::Job::kGarden && p.busy > 0 && !walking) figure.take = "dig";
        // The exe, 0x4298F0: before a work of art, slowly.
        if (p.detour >= 0 && p.stride > 0 && !walking &&
            admired_mood(world.rooms()[static_cast<size_t>(p.detour)].at.type))
            figure.take = "agree", figure.since = (p.stride - 1 + fraction) / (10 * World::kRoundsPerSecond);
        const bool shooting = p.job == Peep::Job::kAttack || p.job == Peep::Job::kSmash;
        if (shooting && p.busy > 0 && !walking && shot_take(p.race)) figure.take = shot_take(p.race);
        // Who is in a panic or runs away runs; turakken and gem slugs have no take for that.
        const bool hurries = p.job == Peep::Job::kPanic || p.job == Peep::Job::kFlee;
        if (hurries && walking && p.race != "turakken" && p.race != "gem_slug") figure.take = "run";
        // The exe, 0x42DDC0: who stands where it is dangerous cowers, if its model can.
        if (!walking && std::strcmp(figure.take, "Stand") == 0 && world.scared(p.deck, segment_of(p.x)))
            figure.take = "loopingcower";
        if (room == "temple") {
            const std::array<float, 2> at = temple_position(p, fraction);
            figure.position = {at[0] * kCellSize, at[1] * kCellSize, 0};
            figure.position.z = -ground_height(world.land(), figure.position.x, figure.position.y);
            const bool gesture = p.act == Peep::kBlesses || p.act == Peep::kPuts;
            figure.take = temple_walks(p)           ? "Walk"
                          : p.act == Peep::kPraises ? "ritual1"
                          : gesture                 ? "convert"
                                                    : "Stand";
            // The twelve rise and spin (0x47ADD0), 20 units for each of the original's ticks.
            if (p.act == Peep::kKneels && world.temple().state >= 2) {
                const float up = static_cast<float>(world.temple().progress) / 4 + fraction;
                figure.position.z -= 20 * up;
                figure.heading = (figure.heading + static_cast<int>(64 * up)) & 2047;
            }
        } else if (bar_room(room)) {
            in_bar(world, p, fraction, figure);
        } else if (room == "disco") {
            on_floor(world, p, fraction, figure);
        } else if (room == "securitycontrol" || room == "brig" || room == "love_nest" || room == "viewing_gallery") {
            // To its seat or into the cell, where it stays in sight until the door is shut, and out again.
            const std::array<float, 2> to = world.inside(p);
            const int way = std::max(1, world.walk_in(p));
            const float gone = p.busy < 0 ? -(p.busy + fraction) : p.busy + fraction;
            const float dx = to[0] - p.x - 0.5f, dy = to[1] - p.y - 0.5f;
            const float done = std::min(1.0f, gone / static_cast<float>(way));
            figure.position = {(p.x + 0.5f + dx * done) * kCellSize, (p.y + 0.5f + dy * done) * kCellSize, 0};
            figure.heading = static_cast<int>(std::lround(std::atan2(-dx, dy) * 1024 / kPi)) & 2047;
            if (p.busy < 0) figure.heading = (figure.heading + 1024) & 2047;
            figure.take = done < 1 ? "Walk" : "Stand";
            // Before the window it looks out.
            if (room == "viewing_gallery" && done >= 1 && p.busy >= 0)
                figure.heading = (1024 + world.rooms()[static_cast<size_t>(p.target)].at.quarter_turns * 512) & 2047;
        } else if (room == "lavotron" || room == "berth" || hotel_stars(room) || room.compare(0, 5, "shop_") == 0 ||
                   machine) {
            // Into the booth or the bunk; once there it is out of sight, as in the original. At the recycler or the
            // factory it stays in sight at the machine, and walks out again.
            const std::array<float, 2> to = world.inside(p);
            const int way = std::max(1, world.walk_in(p));
            const bool out_again = p.busy < 0, works = machine && p.busy >= way;
            const float done = std::min(1.0f, std::abs(p.busy + fraction) / static_cast<float>(way));
            const float dx = to[0] - p.x - 0.5f, dy = to[1] - p.y - 0.5f;
            figure.position = {(p.x + 0.5f + dx * done) * kCellSize, (p.y + 0.5f + dy * done) * kCellSize, 0};
            figure.heading = static_cast<int>(std::lround(std::atan2(-dx, dy) * 1024 / kPi)) & 2047;
            if (out_again) figure.heading = (figure.heading + 1024) & 2047;
            if (works) figure.heading = ((p.place & 3) * 512) & 2047;
            figure.take = works ? "fix" : "Walk";
            // A hotel's guest waits for the door, before it and behind it.
            if (hotel_stars(room) && !out_again && (p.busy == 0 || done >= 1)) figure.take = "Stand";
            if (hotel_stars(room) && p.place == -2 && !out_again) figure.heading = (figure.heading + 1024) & 2047;
        } else if (room == "sick_bay") {
            in_bay(world, p, fraction, figure);
        } else if (room == "laboratory") {
            // From the door to its piece, which it faces, with the take that belongs to it.
            const Room& lab = world.rooms()[static_cast<size_t>(p.target)];
            const std::array<float, 2> to = world.inside(p);
            const int way = std::max(1, world.walk_in(p));
            const float done = std::min(1.0f, (p.busy + fraction) / static_cast<float>(way));
            const float dx = to[0] - p.x - 0.5f, dy = to[1] - p.y - 0.5f;
            figure.position = {(p.x + 0.5f + dx * done) * kCellSize, (p.y + 0.5f + dy * done) * kCellSize, 0};
            figure.heading = static_cast<int>(std::lround(std::atan2(-dx, dy) * 1024 / kPi)) & 2047;
            figure.take = "Walk";
            if (done >= 1 && p.place >= 0 && p.place < static_cast<int>(lab.at.fittings.size())) {
                const Fitting& piece = lab.at.fittings[static_cast<size_t>(p.place)];
                figure.heading = (1024 + piece.quarter_turns * 512) & 2047;
                const bool once =
                    piece.type == "lab_bench" || piece.type == "microscope" || piece.type == "matter_replicator";
                figure.take = piece.type == "lab_bench"           ? "labbenchexperiment"
                              : piece.type == "microscope"        ? "usemicroscope"
                              : piece.type == "matter_replicator" ? "usereplicator"
                              : piece.type == "workstation"       ? "typing "
                                                                  : "ponder";
                if (once) figure.since = (p.busy - way + fraction) / World::kRoundsPerSecond;
                // Something has been found out: a cheer.
                const int since = world.round() - lab.found;
                if (since < World::kRoundsPerSecond)
                    figure.take = "eurika",
                    figure.since = (static_cast<float>(since) + fraction) / World::kRoundsPerSecond;
            }
        } else if (room == "vendor") {
            // The exe, 0x47DF30: it presses the button, stands, and takes what comes out.
            constexpr int kPress = World::kRoundsPerSecond, kTake = World::kVendorRounds - World::kRoundsPerSecond / 2;
            if (p.busy < kPress || p.busy >= kTake) {
                const bool press = p.busy < kPress;
                figure.take = press ? "pressbutton" : "getitem";
                figure.since = (p.busy - (press ? 0 : kTake) + fraction) / World::kRoundsPerSecond;
            }
        }
        if (p.partner && !walking && room.empty()) figure.take = talks(world.round(), p.chat, p.number, p.partner);
        figure.disease = shows(p.skin) ? p.skin : 0;
        figure.strength = static_cast<float>(p.strength) / 255;
        arrive(p, figure);
        out.push_back(figure);
    }
    for (const Vermin& v : world.vermin()) {
        if (v.deck != deck) continue;
        Figure figure;
        const bool walking = stand(v, figure);
        figure.model = v.memau ? Figure::kMemau : Figure::kVermin;
        figure.key = v.memau ? "Memau" : "vermin";
        figure.scale = v.memau ? 1 : kVerminScale;
        figure.take = walking     ? "walk"
                      : v.eating  ? "eat"
                      : v.partner ? talks(world.round(), v.chat, v.number, v.partner)
                                  : "stand";
        const bool born = v.age < kClimbRounds;
        if (born || v.diving) {
            figure.take = born ? "climbout" : "diveunder";
            figure.since = (static_cast<float>(born ? v.age : v.diving - 1) + fraction) / World::kRoundsPerSecond;
        }
        out.push_back(figure);
    }
    for (const PortablePlacement& p : world.portables) {
        if (p.type != kDeadBody || p.deck != deck) continue;
        Figure figure;
        figure.model = model_of(p.content);
        figure.key = name_key(p.content);
        // The exe's take 0x55, whatever it has died of.
        figure.take = figure.model == Figure::kGemSlug ? "die" : "diefromhunger";
        figure.since = (static_cast<float>(world.round() - p.died) + fraction) / World::kRoundsPerSecond;
        figure.position = {(p.x + 0.5f) * kCellSize, (p.y + 0.5f) * kCellSize, 0};
        figure.heading = p.angle;
        figure.disease = shows(p.skin) ? p.skin : 0;
        figure.strength = 1;
        out.push_back(figure);
    }
    for (const Burst& b : world.bursts()) {
        if (b.deck != deck) continue;
        Figure figure;
        figure.model = model_of(b.race);
        figure.key = name_key(b.race);
        figure.take = "Stand";
        figure.position = {b.place[0] * kCellSize, b.place[1] * kCellSize, 0};
        figure.heading = b.heading;
        figure.disease = shows(b.disease) ? b.disease : 0, figure.strength = 1;
        figure.burst = static_cast<float>(world.round() - b.round) + fraction;
        out.push_back(figure);
    }
    return out;
}

std::vector<DiscoPose> discos(const World& world, float fraction, Deck deck) {
    static constexpr const char* kDjTakes[] = {"idle0", "idle1", "idle2", "idle3"};
    std::vector<DiscoPose> out;
    for (const Room& room : world.rooms()) {
        const DiscoShow& show = room.disco;
        if (room.at.type != "disco" || room.at.deck != deck || !room.built() || !show.dice.state) continue;
        DiscoPose pose;
        for (size_t i = 0; i < pose.at.size(); ++i) {
            const DiscoBot& bot = show.bots[i];
            std::array<float, 3> at{};
            for (size_t k = 0; k < 3; ++k) at[k] = bot.before[k] + (bot.at[k] - bot.before[k]) * fraction;
            pose.at[i] = {at[0], at[1], -at[2]};
            const float heading = bot.heading - bot.turn * (1 - fraction);
            pose.heading[i] = heading;
            // assumption: a light leans towards where its droid looks, so that its turns sweep the spot over the floor
            // as recordings of the original show it; a wall holds the spot.
            const float angle = heading * kPi / 1024, reach = at[2] * 0.8f;
            pose.spot[i] = {std::clamp(at[0] - std::sin(angle) * reach, (room.at.x + 1) * 256.0f,
                                       (room.at.x + room.size.along - 1) * 256.0f),
                            std::clamp(at[1] + std::cos(angle) * reach, (room.at.y + 1) * 256.0f,
                                       (room.at.y + room.size.across - 1) * 256.0f),
                            0};
        }
        pose.take = show.take >= 0 && show.take < 4 ? kDjTakes[show.take] : "stand";
        pose.playing = room.working();
        pose.floor = {room.at.x, room.at.y, room.size.along, room.size.across};
        pose.twinkle = world.round() / 2;
        out.push_back(pose);
    }
    return out;
}

std::vector<RecyclerPose> recyclers(const World& world, float fraction) {
    std::vector<RecyclerPose> out;
    for (const Room& room : world.rooms()) {
        if (room.at.type != "recycler" || room.at.deck != Deck::kSub || !room.built()) continue;
        const Arm& arm = room.arm;
        RecyclerPose pose;
        pose.x = room.at.x, pose.y = room.at.y, pose.units = room.units;
        for (size_t i = 0; i < arm.doors.size(); ++i) pose.doors[i] = arm.doors[i].position;
        for (size_t i = 0; i < arm.angles.size(); ++i) {
            // The shorter way round.
            int way = (arm.angles[i] - arm.before[i]) & (Arm::kTurn - 1);
            if (way > Arm::kTurn / 2) way -= Arm::kTurn;
            pose.angles[i] = (static_cast<float>(arm.before[i]) + static_cast<float>(way) * fraction) / 256;
        }
        pose.glow = static_cast<float>(arm.glow) / 256;
        pose.since = static_cast<float>(world.round() - arm.fired) + fraction;
        if (arm.collector >= 0) {
            const Room& collector = world.rooms()[static_cast<size_t>(arm.collector)];
            const std::array<int, 3> aim = arm_aim(room, collector);
            for (size_t i = 0; i < aim.size(); ++i) pose.aimed[i] = static_cast<float>(aim[i]) / 256;
            pose.collector = room_position(collector.at);
        }
        out.push_back(pose);
    }
    return out;
}

std::vector<AnalyserPose> analysers(const World& world, float fraction, Deck deck) {
    std::vector<AnalyserPose> out;
    const float now = static_cast<float>(world.round()) + fraction;
    for (const Room& lab : world.rooms()) {
        const float gone = now - static_cast<float>(lab.shines);
        if (lab.at.type != "laboratory" || lab.at.deck != deck || gone >= Effects::kLetterRounds) continue;
        const float bright = std::clamp(
            std::min(now - static_cast<float>(lab.shone), Room::kShineFade + 1 - gone) / Room::kShineFade, 0.0f, 1.0f);
        const auto projector = std::find_if(lab.at.fittings.begin(), lab.at.fittings.end(),
                                            [](const Fitting& piece) { return piece.type == "projector"; });
        if (projector != lab.at.fittings.end())
            out.push_back({projector->x, projector->y, bright, now, lab.shone, lab.shines, lab.studies,
                           world.decoded(lab.studies)});
    }
    return out;
}

// The exe, 0x61EF70: a column that is not built yet, in the pointer's hand as well, has a blue ring as far as a column
// without guards looks. A built one with power sends a green ring out to its range every 256 rounds: a quarter sine in
// 128 of them, then it fades for 15.
std::vector<RangeRing> range_rings(const World& world, const std::vector<Ghost>& ghosts, Deck deck) {
    std::vector<RangeRing> out;
    const float fresh = static_cast<float>(world.column_least()) * kCellSize;
    const std::array<float, 3> blue{0, 0, 180 / 255.0f};
    for (const Ghost& ghost : ghosts)
        if (ghost.room && ghost.room->type == "gunner") out.push_back({room_position(*ghost.room), fresh, blue});
    const int beat = world.round() % 256;
    const int grown = static_cast<int>(128 * std::sin(static_cast<float>(std::min(beat, 127)) * kPi / 256));
    const int green = beat < 128 ? 127 : (119 - 8 * beat) & 0xff;
    for (const Room& room : world.rooms()) {
        if (room.at.type != "gunner" || room.at.deck != deck) continue;
        if (!room.built()) {
            out.push_back({room_position(room.at), fresh, blue});
        } else if (room.working() && beat < 143) {
            const float radius = static_cast<float>(world.column_range()) * kCellSize * static_cast<float>(grown) / 128;
            out.push_back({room_position(room.at), radius, {0, static_cast<float>(green) / 255, 0}});
        }
    }
    return out;
}

std::vector<Vec3> counter_steams(const World& world, Deck deck) {
    std::vector<Vec3> out;
    for (const Room& room : world.rooms())
        if (room.at.deck == deck)
            if (const std::optional<Vec3> at = counter_steam(room))
                out.push_back({at->x * kCellSize, at->y * kCellSize, -at->z});
    return out;
}

std::vector<MedidroidPose> medidroids(const World& world, float fraction, Deck deck) {
    std::vector<MedidroidPose> out;
    const auto units = [](const std::array<int, 3>& p) {
        return Vec3{static_cast<float>(p[0]) / 256, static_cast<float>(p[1]) / 256, -static_cast<float>(p[2]) / 256};
    };
    for (const Room& room : world.rooms()) {
        if (room.at.deck != deck) continue;
        for (size_t i = 0; i < room.medidroids.size() && i < room.at.fittings.size(); ++i) {
            const Fitting& piece = room.at.fittings[i];
            if (piece.type != "health_charts") continue;
            const Medidroid& m = room.medidroids[i];
            const Vec3 from = units(m.before), to = units(m.at);
            MedidroidPose pose;
            pose.x = piece.x, pose.y = piece.y;
            pose.at = {from.x + (to.x - from.x) * fraction, from.y + (to.y - from.y) * fraction,
                       from.z + (to.z - from.z) * fraction};
            const auto patient = std::find_if(world.peeps().begin(), world.peeps().end(),
                                              [&](const Peep& p) { return p.number == m.patient; });
            if (m.state == Medidroid::State::kTreats && m.count > 0 && patient != world.peeps().end()) {
                pose.left = 200 * (1 - (static_cast<float>(m.count - 1) + fraction) / float{Medidroid::kTreatRounds});
                const PeepSize size = peep_size(patient->race);
                pose.height = size.height, pose.radius = size.radius;
                pose.patient = units(m.towards);
                pose.patient.z = 0;
            }
            out.push_back(pose);
        }
    }
    return out;
}

SecurityPose security(const World& world, float fraction, Deck deck) {
    SecurityPose out;
    for (size_t i = 0; i < world.rooms().size(); ++i) {
        const Room& room = world.rooms()[i];
        if (room.at.type != "brig" || room.at.deck != deck || !room.built()) continue;
        if (room.working()) out.fields.push_back({room.at.x, room.at.y, room.size.along, room.size.across});
        for (size_t k = 0; k < room.at.fittings.size(); ++k) {
            if (room.at.fittings[k].type != "cell") continue;
            SecurityPose::Cell cell;
            cell.piece = room.at.fittings[k];
            for (const Peep& p : world.peeps()) {
                if (p.job != Peep::Job::kUse || p.target != static_cast<int>(i) || p.place != static_cast<int>(k))
                    continue;
                cell.open = world.cell_door(p, fraction);
                if (cell.open <= 0) cell.race = mugshot(p.race);
            }
            out.cells.push_back(cell);
        }
    }
    const auto chest = [](const Peep& p) {
        return Vec3{(p.x + 0.5f) * kCellSize, (p.y + 0.5f) * kCellSize,
                    -0.7f * static_cast<float>(peep_size(p.race).height)};
    };
    for (const Peep& p : world.peeps()) {
        if ((p.job != Peep::Job::kAttack && p.job != Peep::Job::kSmash) || p.deck != deck) continue;
        const int since = since_shot(p.race, p.busy);
        if (since < 0) continue;
        const float age = static_cast<float>(since) + fraction;
        // The exe, 0x5CFF10: the streak is 0.2 + 0.8 x the beam's strength long.
        const auto length = [&](int x, int y) { return 0.2f + 0.8f * static_cast<float>(world.laser_power(p, x, y)); };
        if (p.job == Peep::Job::kSmash) {
            const RoomPlacement& room = world.rooms()[static_cast<size_t>(p.target)].at;
            Vec3 at = room_position(room);
            at.z = -kColumnGun;
            out.shots.push_back({chest(p), at, age, length(room.x, room.y), p.side});
            continue;
        }
        const auto victim = std::find_if(world.peeps().begin(), world.peeps().end(),
                                         [&](const Peep& o) { return o.number == p.target; });
        if (victim != world.peeps().end())
            out.shots.push_back({chest(p), chest(*victim), age, length(victim->x, victim->y), p.side});
    }
    for (const Room& room : world.rooms()) {
        const int age = world.round() - room.fired;
        if (room.at.type != "gunner" || room.at.deck != deck || age >= kShotRounds) continue;
        for (const Peep& victim : world.peeps()) {
            if (victim.number != room.watches) continue;
            const Vec3 to = chest(victim);
            Vec3 from = room_position(room.at);
            const float length = std::max(1.0f, std::hypot(to.x - from.x, to.y - from.y));
            from.x += (to.x - from.x) / length * kColumnMuzzle, from.y += (to.y - from.y) / length * kColumnMuzzle;
            from.z = -kColumnGun;
            out.shots.push_back({from, to, static_cast<float>(age) + fraction});
        }
    }
    for (const Blast& b : world.blasts())
        if (b.deck == deck)
            out.blasts.push_back({{(b.x + 0.5f) * kCellSize, (b.y + 0.5f) * kCellSize, 0},
                                  static_cast<float>(world.round() - b.round) + fraction});
    for (const Razing& r : world.razings())
        if (r.deck == deck)
            out.razed.push_back({{r.x * kCellSize, r.y * kCellSize, 0},
                                 r.size,
                                 static_cast<float>(world.round() - r.round) + fraction});
    return out;
}

SkyPose sky(const World& world, float fraction) {
    SkyPose out;
    const float now = static_cast<float>(world.round()) + fraction;
    const auto ground = [&](float x, float y) { return Vec3{x, y, -ground_height(world.land(), x, y)}; };
    for (const Rock& r : world.rocks(Deck::kBio, fraction)) out.rocks.push_back({r.at, now, r.seed});
    for (const Impact& i : world.impacts())
        out.impacts.push_back({ground(static_cast<float>(i.x), static_cast<float>(i.y)),
                               static_cast<float>(world.round() - i.round) + fraction,
                               static_cast<uint32_t>(i.x + i.y)});
    for (const Burnt& b : world.burnt())
        out.burnt.push_back({ground((b.x + 0.5f) * kCellSize, (b.y + 0.5f) * kCellSize),
                             static_cast<float>(world.round() - b.round) + fraction, 0});
    return out;
}

void StationScene::sky(SkyPose sky) {
    parts_->sky = std::move(sky);
}

void StationScene::guard(SecurityPose security) {
    parts_->security = std::move(security);
}

void StationScene::analyse(std::vector<AnalyserPose> analysers) {
    parts_->analysers = std::move(analysers);
}

void StationScene::range(std::vector<RangeRing> rings) {
    parts_->rings = std::move(rings);
}

std::vector<CratePose> crate_poses(const World& world, float fraction, Deck deck) {
    std::vector<CratePose> out;
    for (const CrateShow& show : world.crate_shows()) {
        if (show.crate.deck != deck) continue;
        const float now = static_cast<float>(world.round()) + fraction;
        CratePose pose{show.crate, "crateopen"};
        pose.rounds = now - static_cast<float>(show.opened);
        if (show.ends < 0 || now < static_cast<float>(show.ends)) {
            pose.sheet = std::min(1.0f, pose.rounds / kCrateOpening);
            if (pose.sheet < 1) pose.take = "crateopening", pose.progress = pose.sheet;
        } else if (show.used) {
            pose.take = "folddown", pose.sheet = 1;
            pose.progress = pose.fade = std::min(1.0f, (now - static_cast<float>(show.ends)) / kCrateFolding);
        } else {
            pose.take = "crateclosing";
            pose.progress = std::min(1.0f, (now - static_cast<float>(show.ends)) / kCrateClosing);
            pose.sheet = 1 - pose.progress;
        }
        out.push_back(pose);
    }
    // What is researched lies on the projector until it is found out. The exe turns it by 3 of 1024 a round
    // (Projectah::Update 0x415160; that a full turn is 1024 is measured in a video of mission 5).
    const float turn = -std::fmod(6 * (static_cast<float>(world.round()) + fraction), 2048.0f);
    for (const Room& lab : world.rooms()) {
        if (lab.at.deck != deck || lab.studies.empty() || !lab.sample) continue;
        for (const Fitting& piece : lab.at.fittings) {
            if (piece.type != "projector") continue;
            CratePose pose{*lab.sample, ""};
            pose.crate.x = piece.x, pose.crate.y = piece.y, pose.crate.deck = deck;
            pose.analysed = true, pose.turn = turn;
            out.push_back(pose);
            break;
        }
    }
    return out;
}

void StationScene::unpack(std::vector<CratePose> crates) {
    parts_->open = std::move(crates);
}

std::vector<HoldPose> cargo_holds(const World& world, float fraction, Deck deck) {
    std::vector<HoldPose> out;
    constexpr float kUnit = CargoDroid::kUnit;
    const auto between = [&](int before, int now) {
        return (static_cast<float>(before) + static_cast<float>(now - before) * fraction) / kUnit;
    };
    for (const Room& room : world.rooms()) {
        if (room.at.type != "cargo_bay" || room.at.deck != deck || !room.built()) continue;
        const CargoDroid& d = room.droid;
        HoldPose pose;
        pose.x = room.at.x, pose.y = room.at.y;
        pose.droid = {between(d.before[0], d.at[0]), between(d.before[1], d.at[1]), between(d.before[2], d.at[2])};
        // The exe, 0x61C980: waiting it hovers. assumption: at 30 pictures a second, it counts pictures there.
        if (d.state == CargoDroid::State::kRest) {
            const float pictures = (static_cast<float>(world.round()) + fraction) * 30 / World::kRoundsPerSecond;
            pose.droid.z += 17 * std::sin(std::fmod(pictures, 1024.0f) * 2 * kPi / 1024);
        }
        int way = (d.turn - d.turn_before) & (2048 * CargoDroid::kUnit - 1);
        if (way > 1024 * CargoDroid::kUnit) way -= 2048 * CargoDroid::kUnit;
        pose.turn = between(d.turn_before, d.turn_before + way);
        pose.barrier =
            static_cast<float>(d.barrier_before) + static_cast<float>(d.barrier - d.barrier_before) * fraction;
        pose.reach = between(d.reach_before, d.reach);
        for (const StoredCrate& stored : room.at.cargo) {
            if (!stored.waiting) continue;
            // On the droid once it is beside the crate, until it is in its place.
            const bool taken = d.state == CargoDroid::State::kStows ||
                               (d.state == CargoDroid::State::kFetches && d.reach < d.reach_before);
            if (stored.slot == d.slot && taken)
                pose.carried = stored.crate.type;
            else if (stored.slot == d.handed)
                pose.handed = stored.crate.type;
        }
        out.push_back(std::move(pose));
    }
    return out;
}

void StationScene::sort(std::vector<HoldPose> holds) {
    parts_->sorting = std::move(holds);
}

void StationScene::steam(std::vector<Vec3> mouths, float round) {
    parts_->steam = std::move(mouths), parts_->steam_round = round;
}

void StationScene::treat(std::vector<MedidroidPose> medidroids) {
    parts_->droids = std::move(medidroids);
}

void StationScene::shrine(const Temple& temple) {
    parts_->shrine = temple;
}

void StationScene::work(std::vector<RecyclerPose> recyclers) {
    parts_->poses = std::move(recyclers);
}

void StationScene::dance(std::vector<DiscoPose> discos) {
    parts_->discos = std::move(discos);
}

void StationScene::occupy(std::vector<Occupancy> rooms) {
    parts_->occupied = std::move(rooms);
}

std::vector<Occupancy> occupancies(const World& world, float fraction, Deck deck) {
    std::vector<Occupancy> out;
    for (size_t i = 0; i < world.rooms().size(); ++i) {
        const Room& room = world.rooms()[i];
        const bool hotel = hotel_stars(room.at.type) > 0;
        if (room.at.deck != deck || !room.built()) continue;
        if (room.at.type == "viewing_gallery") {
            out.push_back({room.at.x, room.at.y, 0, static_cast<float>(room.shutter)});
            continue;
        }
        if (!hotel && room.at.type != "lavotron") continue;
        Occupancy o{room.at.x, room.at.y};
        o.door = (room.door - room.door_moved * (1 - fraction)) / World::kDoorSteps;
        for (const Peep& p : world.peeps()) {
            if (p.job != Peep::Job::kUse || p.target != static_cast<int>(i)) continue;
            if (hotel && p.place >= 0) o.lit |= 1 << p.place;
            if (!hotel && p.busy >= world.walk_in(p)) o.lit |= 1;
        }
        out.push_back(o);
    }
    return out;
}

std::vector<Rise> rises(const World& world, Deck deck) {
    std::vector<Rise> out;
    for (const Room& room : world.rooms())
        if (room.at.deck == deck && !room.built())
            out.push_back({room.at.x, room.at.y, static_cast<float>(room.work) / static_cast<float>(room.work_needed)});
    return out;
}

void StationScene::plant(std::vector<PlantPose> plants) {
    parts_->plants = std::move(plants);
}

void StationScene::ground(const Land* land) {
    parts_->land = land;
}

void StationScene::raise(std::vector<Rise> rises) {
    parts_->rises = std::move(rises);
}

void StationScene::slide(int bulkhead, const std::array<int, 2>& forced) {
    parts_->slid = {static_cast<float>(bulkhead), static_cast<float>(forced[0]), static_cast<float>(forced[1])};
}

void StationScene::place(const std::vector<RoomPlacement>& rooms, const std::vector<PortablePlacement>& portables,
                         const std::vector<Litter>& litter, const Span& whole_span, bool ship, Deck deck,
                         const Span& own) {
    // On the bio deck the hull and the land are the exterior's; only what stands on it is drawn here.
    const Span segments = deck == Deck::kBio ? Span{whole_span.first, 0} : whole_span;
    Parts* const parts = parts_.get();
    parts->deck = deck;
    const std::string& data = parts->data;
    parts->lamps.clear();
    parts->triangles.clear();
    parts->opening.clear();
    for (auto& leaf : parts->leaves) leaf.clear();
    slide(segments.opened, own.forced);
    parts->moving.clear();
    parts->blinking.clear();
    parts->things.clear();
    parts->recyclers.clear();
    parts->temples.clear();
    parts->holds.clear();
    for (auto& list : parts->hotels) list.clear();
    parts->lavotrons.clear();
    parts->galleries.clear();
    parts->charts.clear();
    parts->doors.clear();
    parts->sites.clear();
    // What has been built since these sizes belongs to the thing.
    const auto tag = [parts](Thing thing, std::vector<WorldTriangle>& list, size_t first, size_t moving) {
        const int number = static_cast<int>(parts->things.size());
        parts->things.push_back(std::move(thing));
        for (size_t i = first; i < list.size(); ++i) list[i].thing = number;
        for (size_t i = moving; i < parts->moving.size(); ++i) parts->moving[i].thing = number;
    };
    Builder scene(data, parts->textures, parts->models, parts->lamps, parts->triangles, parts->moving, parts->blinking);
    std::vector<Vec3> collectors, nodes;
    if (deck == Deck::kBio) parts->lamps.push_back({{-0.35f, 0.25f, -0.9f}, {0.85f, 0.85f, 0.8f}, 0});

    // The inside of a segment is one model, centred on the middle of the floor, with the long wall on the -y side and
    // the end wall with its two doors on the +x side. The other two walls are the same ones turned around.
    constexpr float kSegmentLength = kSegmentCellsAlong * kCellSize, kAcross = kSegmentCellsAcross * kCellSize;
    const std::string hull = data + (deck == Deck::kMid ? "hull2/" : "hull double height/"),
                      hull_file = "hull with lock.SSM";
    const auto halves = [&](int segment) {
        const Vec3 middle{(segment + 0.5f) * kSegmentLength, kAcross / 2, 0};
        return std::array<Transform, 2>{{{middle, 0}, {middle, 1024}}};
    };
    // The platforms of the two lifts, one against each long wall.
    const auto lifts = [&](int segment) {
        const float x = segment * kSegmentLength;
        return std::array<Transform, 2>{{{{x + 512, 256, 0}, 0}, {{x + 3584, 7936, 0}, 1024}}};
    };

    for (int segment = segments.first; segment < segments.end(); ++segment) {
        for (const Transform& at : halves(segment)) scene.lamps(hull, hull_file, at, at.turn == 0);
        for (const Transform& at : lifts(segment)) scene.lamps(data + "Lift/", "lift.ssm", at);
    }
    // ponytail: the lamps of the other rooms are not known; they are lit by the station's.
    for (const RoomPlacement& room : rooms) {
        if (room.deck != deck) continue;
        if (room.type == "collector" || room.type == "collector_node") parts->lamps.push_back(room_lamp(room));
        if (room.type == "plaza_lamp")
            scene.lamps(data + "plaza/", "streetlamp.ssm",
                        {room_position(room), static_cast<float>(room.quarter_turns * 512)});
    }

    for (int segment = segments.first; segment < segments.end(); ++segment) {
        for (const Transform& at : halves(segment)) {
            // Towards a neighbour of the player's the bulkhead stands open, else the doors are shut and locked. The
            // blinking windows are one model half each, so they come once.
            const bool open = segments.has(at.turn == 0 ? segment + 1 : segment - 1);
            // The bulkhead at an end of the player's part that was broken open slides like a new one, onto what is
            // drawn of the neighbour's (the exe: door state 9, 0x4F9110).
            const int forced = at.turn == 0 ? (own.broken & 2 && segment == own.end() - 1 ? 1 : -1)
                                            : (own.broken & 1 && segment == own.first ? 0 : -1);
            scene.model(hull, hull_file, at, {"hull", "ceiling", "segment"}, {}, 0, at.turn == 0);
            if (!open) {
                const size_t first = parts->triangles.size(), moving = parts->moving.size();
                scene.model(hull, hull_file, at, {"door left", "door right", "lock", "red"}, {}, 0, at.turn == 0);
                tag({{"HullWall"}}, parts->triangles, first, moving);
                continue;
            }
            // The leaves slide apart along the wall (the exe, 0x5E7FE0). The short ones of the model are for the end of
            // the way, where the long ones would stick out of the hull (assumed).
            const bool opening = forced >= 0
                                     ? own.forced[static_cast<size_t>(forced)] < kBulkheadOpen
                                     : segments.opened < kBulkheadOpen && segment + (at.turn == 0) == segments.moving;
            // The other side of a forced bulkhead is the same pair of leaves seen from behind.
            const int back = at.turn == 0 ? (own.broken & 1 && segment == own.first - 1 ? 0 : -1)
                                          : (own.broken & 2 && segment == own.end() ? 1 : -1);
            const bool forcing = back >= 0 && own.forced[static_cast<size_t>(back)] < kBulkheadOpen;
            const int pair = forced >= 0 ? 1 + forced : forcing ? 1 + back : 0;
            for (const bool left : {true, false}) {
                const std::string part = left ? "door left" : "door right";
                if (opening || forcing) {
                    Builder leaf(data, parts->textures, parts->models, parts->lamps,
                                 parts->leaves[static_cast<size_t>(2 * pair + (left == (at.turn == 0) ? 0 : 1))],
                                 parts->moving, parts->blinking);
                    leaf.model(hull, hull_file, at, {part});
                    continue;
                }
                Transform leaf = at;
                leaf.offset.y += static_cast<float>(left == (at.turn == 0) ? -kBulkheadOpen : kBulkheadOpen);
                scene.model(hull, hull_file, leaf, {part + " open"});
            }
        }
        for (const Transform& at : lifts(segment)) {
            // Without "lifthood", which the original draws only while the lift runs (assumed).
            scene.model(data + "Lift/", "lift.ssm", at, {"lift"});
        }
        // The wall flag hangs in the engineering deck.
        if (deck != Deck::kSub) continue;
        // Where a cargo hold stands before it, the original hangs no flag (seen in play, not read in the exe).
        const int middle = segment * kSegmentCellsAlong + kSegmentCellsAlong / 2;
        if (std::any_of(rooms.begin(), rooms.end(), [&](const RoomPlacement& room) {
                return room.deck == deck && room_at_wall(room.type) && room.y == 0 && room.x <= middle &&
                       room.x + room_footprint(room).along >= middle;
            }))
            continue;
        Transform flag;
        flag.offset = {(segment + 0.5f) * kSegmentLength, kFlagFromWall, 0};
        scene.model(data + "wallflag/", "wallflag.SSM", flag, {"pod", "flag"}, "flagflap", kFlagFrameRate);
    }

    parts->span = segments;
    const int low = segments.first_cell(), high = segments.end_cell(), wide = high - low;
    std::vector<bool> covered(static_cast<size_t>(wide) * kSegmentCellsAcross);
    // The hull opens behind a Viewing Gallery, for its shutters and the stars.
    for (const RoomPlacement& room : rooms) {
        if (room.deck != deck || room.type != "viewing_gallery" || room.stage < kStageBuilt) continue;
        const Footprint f = room_footprint(room);
        const float middle = (room.x + f.along / 2.0f) * kCellSize;
        cut_window(parts->triangles, room.y ? kSegmentCellsAcross * kCellSize : 0.0f, middle - 984, middle + 984, -1988,
                   -479);
    }
    // The building site whose work takes away the floor of a cell, -1: none.
    std::vector<int> under(covered.size(), -1);
    // What gets a red line around it: every room and the lifts.
    std::vector<Area> outlined;
    for (int base = low; base < high; base += kSegmentCellsAlong)
        for (const Area& lift : kLifts) outlined.push_back({base + lift.x, lift.y, lift.along, lift.across});
    for (const RoomPlacement& room : rooms) {
        if (room.deck != deck) continue;
        const Footprint f = room_footprint(room);
        if (!room_is_furniture(room.type)) outlined.push_back({room.x, room.y, f.along, f.across});
        const size_t first = parts->triangles.size(), moving = parts->moving.size();
        const bool built = room.stage >= kStageBuilt;
        if (!built && room.stage != kStagePlan) {
            Parts::Site site;
            site.room = room;
            RoomPlacement whole = room;
            whole.stage = 0;  // with the parts that move once it stands
            std::vector<Moving> still;
            std::vector<BlinkingLight> dark;
            std::vector<Fitting> droids;
            std::vector<size_t> ends;
            const auto builder = [&](std::vector<WorldTriangle>& out, std::vector<Vec3>& origins) {
                Builder b(data, parts->textures, parts->models, parts->lamps, out, still, dark);
                b.still = true, b.origins = &origins;
                return b;
            };
            const auto free_room = [&](Builder& b, const FreeParts& shown) {
                if (room.type == "brig")
                    build_brig(b, data, whole, shown);
                else
                    build_free(b, data, whole, droids, shown);
            };
            bool floorless = room_scalable(room.type);
            {
                Builder b = builder(site.grows, site.grown_origins);
                b.ends = &ends;
                if (floorless) {
                    // Without its furniture, so the floor grows under the pieces too.
                    const std::vector<Fitting> all = whole.fittings;
                    whole.fittings.erase(std::remove_if(whole.fittings.begin(), whole.fittings.end(),
                                                        [](const Fitting& p) { return p.type != "door"; }),
                                         whole.fittings.end());
                    free_room(b, {true, true, false, true});
                    whole.fittings = all;
                } else
                    floorless = build_rigid(b, data, whole).pit;
            }
            if (room_scalable(room.type)) {
                Builder b = builder(site.pieces, site.piece_origins);
                free_room(b, {false, false, true, false});
            }
            size_t from = 0;
            for (const size_t end : ends) {
                float bottom = -1e30f, top = 1e30f;
                for (size_t i = from; i < end; ++i)
                    for (const WorldCorner& c : site.grows[i].c)
                        bottom = std::max(bottom, c.p.z), top = std::min(top, c.p.z);
                // From the floor up, what lies in a pit comes with the start of each third (seen in a video: the
                // recycler's floor is scaffold within seconds).
                bottom = std::max(std::min(bottom, 0.0f), top);
                site.heights.resize(end, {bottom, top});
                from = end;
            }
            tag({{text_key(room.type)}, room.x, room.y, f.along, f.across}, site.grows, 0, parts->moving.size());
            for (WorldTriangle& t : site.pieces) t.thing = static_cast<int>(parts->things.size()) - 1;
            for (int cy = room.y; floorless && cy < room.y + f.across && cy < kSegmentCellsAcross; ++cy)
                for (int cx = room.x; cx < room.x + f.along && cx < high; ++cx)
                    under.at(cy * wide + cx - low) = static_cast<int>(parts->sites.size());
            parts->sites.push_back(std::move(site));
            continue;
        }
        if (room_scalable(room.type)) {
            for (int cy = room.y; built && cy < room.y + f.across; ++cy)
                for (int cx = room.x; cx < room.x + f.along; ++cx) covered.at(cy * wide + cx - low) = true;
            const bool plan = room.stage == kStagePlan;
            const FreeParts shown{!plan, !plan, true, true};
            if (room.type == "brig") {
                build_brig(scene, data, room, shown);
                for (const Fitting& piece : room.fittings)
                    if (built && piece.type == "cell") parts->doors.push_back(piece);
            } else {
                build_free(scene, data, room, parts->charts, shown);
            }
            tag({{text_key(room.type)}, room.x, room.y, f.along, f.across}, parts->triangles, first, moving);
            continue;
        }
        // A plan of fixed size is only its blueprint.
        if (room.stage == kStagePlan) {
            tag({{text_key(room.type)}, room.x, room.y, f.along, f.across}, parts->triangles, first, moving);
            continue;
        }
        const auto [at, pit] = build_rigid(scene, data, room);
        for (int cy = room.y; built && pit && cy < room.y + f.across && cy < kSegmentCellsAcross; ++cy)
            for (int cx = room.x; cx < room.x + f.along && cx < high; ++cx) covered.at(cy * wide + cx - low) = true;
        if (built && room.type == "recycler")
            parts->recyclers.push_back({room.x, room.y, static_cast<int>(parts->things.size()), at});
        if (built && room.type == "cargo_bay")
            parts->holds.push_back({room.x, room.y, static_cast<int>(parts->things.size()), at});
        if (built && room.type == "temple")
            parts->temples.push_back({room.x, room.y, static_cast<int>(parts->things.size()), at});
        if (built && room.type == "viewing_gallery")
            parts->galleries.push_back({room.x, room.y, static_cast<int>(parts->things.size()), at});
        if (built && (hotel_stars(room.type) || room.type == "lavotron"))
            (room.type == "lavotron" ? parts->lavotrons
                                     : parts->hotels[static_cast<size_t>(hotel_stars(room.type) - 1)])
                .push_back({room.x, room.y, static_cast<int>(parts->things.size()), at});
        for (const StoredCrate& stored : room.cargo) {
            if (stored.waiting) continue;  // the droid has it, or has yet to fetch it
            Transform shelf = at;
            shelf.offset = at.apply(cargo_place(stored.slot));
            crate_model(scene, data, stored.crate, shelf, parts->triangles, parts->textures);
        }
        tag({{text_key(room.type)}, room.x, room.y, f.along, f.across}, parts->triangles, first, moving);
        // The merchant's ship lies in the dock while its captain trades.
        if (ship && built && room.type == "dry_dock")
            scene.model(data + "DryDock/", "ships.SSM", at, {"carrier", "cargopod"});
        if (built && room.type == "collector") collectors.push_back(at.offset);
        if (built && room.type == "collector_node") nodes.push_back(at.offset);
    }
    for (const Litter& l : litter) {
        if (l.deck != deck) continue;
        const size_t first = parts->triangles.size(), moving = parts->moving.size();
        rubbish(scene, data, false, l.number,
                {{(l.x + 0.5f) * kCellSize, (l.y + 0.5f) * kCellSize, 0}, static_cast<float>(l.number * 700 % 2048)});
        tag({{"Litter"}, l.x, l.y, 1, 1}, parts->triangles, first, moving);
    }
    parts->effects = std::make_unique<Effects>(data, parts->textures, std::move(collectors), std::move(nodes));
    const std::vector<FloorCell>& floor = parts->floor;
    const bool fun = deck == Deck::kMid;
    const std::string flooring = data + "flooring/",
                      red = flooring + "multiplayer/player1/" + (fun ? "pleasure deck/" : "lower deck/");
    for (int y = 0; y < kSegmentCellsAcross; ++y)
        for (int x = low; x < high; ++x) {
            if (covered[y * wide + x - low]) continue;
            const size_t laid = parts->triangles.size();
            FloorPiece piece;
            for (const Area& a : outlined)
                if (!piece.name) piece = outline(x - a.x, y - a.y, a.along, a.across);
            const FloorCell& cell = floor[y * kDeckCellsAlong + (x + kDeckCellsAlong) % kDeckCellsAlong];
            // The entertainment deck has its own pictures, the plain one among them is the 13th.
            const std::string number = std::to_string(fun && !cell.tile ? 13 : cell.tile);
            const std::string tile = "deck" + std::string(2 - number.size(), '0') + number + ".tga";
            if (piece.name)
                scene.floor_cell(x, y, red, piece.name, piece.turn);
            else
                scene.floor_cell(x, y, fun ? flooring + "pleasure deck/" : flooring, tile, cell.turn);
            // The rail along the two long walls lies on top; where the picture is see-through the tile shows.
            if (within_segment(x) == 0) scene.floor_cell(x, y, flooring, "door track alpha.tga", 5);
            if (within_segment(x) == kSegmentCellsAlong - 1)
                scene.floor_cell(x, y, flooring, "door track alpha.tga", 6);
            if (const int site = under[y * wide + x - low]; site >= 0) {
                std::vector<WorldTriangle>& floor_of = parts->sites[static_cast<size_t>(site)].floor;
                floor_of.insert(floor_of.end(), parts->triangles.begin() + static_cast<std::ptrdiff_t>(laid),
                                parts->triangles.end());
                parts->triangles.resize(laid);
            }
        }

    Builder crates(data, parts->textures, parts->models, parts->lamps, parts->opening, parts->moving, parts->blinking);
    parts->landings.clear();
    for (const PortablePlacement& portable : portables) {
        if (portable.deck != deck) continue;
        Transform at;
        at.turn = static_cast<float>(portable.angle);
        at.offset = portable_position(portable);
        if (deck == Deck::kBio && parts->land) at.offset.z = -ground_height(*parts->land, at.offset.x, at.offset.y);
        const size_t first = parts->opening.size(), moving = parts->moving.size();
        if (portable.type != "bomb") parts->landings.push_back({at.offset, portable.landed});
        if (portable.type == kDeadBody) continue;  // one of the figures
        if (portable.type == "junk") {
            crates.skin.clear();
            rubbish(crates, data, true, portable.x + portable.y * 7, at);
            tag({{"Junk"}, portable.x, portable.y, 1, 1}, parts->opening, first, moving);
            continue;
        }
        if (portable.type == "bomb") {
            // Its light blinks as long as it ticks.
            crates.skin.clear();
            crates.model(data + "Bomb/", "bomb.SSM", at, {"bomb", "bomb off"});
            if (portable.fuse) {
                BlinkingLight light{{2, 5, 0}, {}};
                Builder(data, parts->textures, parts->models, parts->lamps, light.triangles, parts->moving,
                        parts->blinking)
                    .model(data + "Bomb/", "bomb.SSM", at, {"bomb on"});
                parts->blinking.push_back(std::move(light));
            }
            tag({{"BombCrate"}, portable.x, portable.y, 1, 1}, parts->opening, first, moving);
            continue;
        }
        crate_model(crates, data, portable, at, parts->opening, parts->textures);
        // assumption: a crate with something in it reads "crate: content" (CCargoHardPlan::GetName, 0x407BB0)
        Thing crate{{text_key(portable.type)}, portable.x, portable.y, 1, 1};
        if (!portable.content.empty()) crate.keys.push_back(text_key(portable.content));
        tag(std::move(crate), parts->opening, first, moving);
        parts->landings.back().first = first, parts->landings.back().count = parts->opening.size() - first;
    }
}

namespace {

// A point of the grid as the camera has it: right, down, ahead.
auto view_of(const Camera& camera) {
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

// Brighter where it stands upright, as the original's lamps make it. assumption: by eye.
float shade(const WorldTriangle& t) {
    const Vec3 a = t.c[1].p - t.c[0].p, b = t.c[2].p - t.c[0].p;
    const Vec3 n{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    const float length = std::sqrt(dot(n, n));
    return length > 0 ? 1 - 0.45f * std::abs(n.z) / length : 1;
}

// What reaches below the floor would stick out in front of the sheet once it is drawn nearer to the eye.
void stay_above_floor(std::vector<WorldTriangle>& model) {
    for (WorldTriangle& t : model)
        for (WorldCorner& c : t.c) c.p.z = std::min(c.p.z, 0.0f);
}

// The two passes of the exe's 0x5BD0B0: the model in a see-through grey, a little smaller and nearer to the eye, then
// the same in blue or red where the first one does not hide it: that leaves its outline.
void blueprint_model(std::vector<WorldTriangle> model, const std::vector<Vec3>& origins, bool fits,
                     std::map<std::string, Image>& textures, const Camera& camera, std::vector<Triangle>& over) {
    constexpr float kNearer = 0.1f, kSmaller = 0.88f;  // EBE_OUTLINE_OFFSET, EBE_OUTLINE_SCALE
    constexpr int kModelAlpha = 0x37;
    constexpr uint32_t kOutline[] = {0x800000, 0x000080};
    const auto seen = view_of(camera);
    const std::array<float, 3> white{1, 1, 1};
    stay_above_floor(model);
    const Image& grey = solid(textures, 0xFFFFFF, kModelAlpha);
    const Image& line = solid(textures, kOutline[fits], 255);
    draw_model(
        model, origins,
        [&](const WorldTriangle& t, const WorldCorner& c, const Vec3& origin) {
            const Vec3 o = seen(origin);
            const float s = shade(t);
            return ViewCorner{o * (1 - kNearer) + (seen(c.p) - o) * kSmaller, 0, 0, {s, s, s}};
        },
        [&](const WorldTriangle&) { return &grey; }, true, over);
    draw_model(
        model, origins,
        [&](const WorldTriangle&, const WorldCorner& c, const Vec3&) { return ViewCorner{seen(c.p), 0, 0, white}; },
        [&](const WorldTriangle&) { return &line; }, false, over);
}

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

}  // namespace

// The exe: the sheet 0x5BD470, the models 0x5BD0B0.
void StationScene::draw_ghost(Parts& parts, const Camera& camera, double seconds, const Ghost& ghost,
                              std::vector<Triangle>& sheet, std::vector<Triangle>& over) {
    constexpr int kRimAlpha = 128;
    // Measured in a video of the original: the code that draws the rim is not found.
    constexpr uint32_t kRim[] = {0x8C1400, 0x1E1E91};
    constexpr std::array<float, 3> kPieceLight[] = {{1, 0.2f, 0.15f}, {0.25f, 0.25f, 1}};
    constexpr float kPictureCells = 6;  // ROOM_DRAGABLE_REPEAT
    // The arrows (the exe, 0x6141A0 and 0x5D8640): this far out of a side and above the floor, and above the floor over
    // a glowing cone where a piece is used from.
    constexpr float kArrowOut = kCellSize / 2, kArrowHeight = 128, kUseHeight = 32;

    const auto seen = view_of(camera);
    const auto flat = [&](int x, int y, float z, const Image& picture, std::vector<Triangle>& out, const auto& light,
                          const auto& uv) {
        for (const WorldTriangle& t : tile(x, y, z, 0, picture)) {
            ViewCorner c[3];
            for (int i = 0; i < 3; ++i) {
                const std::array<float, 2> at = uv(t.c[i].p.x / kCellSize, t.c[i].p.y / kCellSize);
                c[i] = {seen(t.c[i].p), at[0], at[1], light};
            }
            clip_and_project(c, &picture, out, picture.translucent);
        }
    };
    const std::array<float, 3> white{1, 1, 1};
    const auto still = [](float, float) { return std::array<float, 2>{}; };
    const auto on_deck = [&](int x, int y) {
        return parts.span.has(segment_of(x)) && y >= 0 && y < kSegmentCellsAcross;
    };
    const Area area{ghost.x, ghost.y, ghost.along, ghost.across};
    const bool plan = ghost.look != Ghost::kCells && ghost.look != Ghost::kPiece;

    // The arrows come last, over what they belong to: first the glow and the arrow where a piece is used from, else
    // those at the sides of a plan.
    const auto arrows = [&] {
        std::vector<Transform> at;
        const float middle_x = (area.x + area.along / 2.0f) * kCellSize,
                    middle_y = (area.y + area.across / 2.0f) * kCellSize;
        const Vec3 sides[] = {{middle_x, area.y * kCellSize - kArrowOut, -kArrowHeight},
                              {(area.x + area.along) * kCellSize + kArrowOut, middle_y, -kArrowHeight},
                              {middle_x, (area.y + area.across) * kCellSize + kArrowOut, -kArrowHeight},
                              {area.x * kCellSize - kArrowOut, middle_y, -kArrowHeight}};
        for (int side = 0; side < 4; ++side)
            if (ghost.arrows & 1 << side) at.push_back({sides[side], side * 512.0f});
        if (ghost.look == Ghost::kPiece && ghost.room && !ghost.room->fittings.empty()) {
            const Fitting& piece = ghost.room->fittings.front();
            const Image& glow = load_glow(parts.textures, parts.data, parts.data, "glow.tga");
            const std::array<float, 3> tint =
                ghost.fits ? std::array<float, 3>{0, 0, 0.5f} : std::array<float, 3>{0.5f, 0, 0};
            for (const UseSpot& use : fitting_uses(piece)) {
                const Vec3 spot{(piece.x + 0.5f + use.x) * kCellSize, (piece.y + 0.5f + use.y) * kCellSize, 0};
                draw_cone(camera, {spot, {0, 0, -64}, 128, 64, 16, 0.49f, 0}, tint, &glow, over);
                at.push_back({{spot.x, spot.y, -kUseHeight}, use.quarter_turns * 512.0f});
            }
        }
        if (at.empty()) return;
        std::vector<WorldTriangle> solid_arrows;
        std::vector<Moving> none_moving;
        std::vector<BlinkingLight> none_blinking;
        Builder arrow(parts.data, parts.textures, parts.models, parts.lamps, solid_arrows, none_moving, none_blinking);
        arrow.plain = &solid(parts.textures, 0xFFFFFF, 255);  // the model has no pictures: its light is its colour
        // The other mesh of the file is a helper box.
        for (const Transform& where : at) arrow.model(parts.data + "arrows/", "arrows.SSM", where, {"Box01"});
        for (const WorldTriangle& t : solid_arrows) {
            // ponytail: how the exe lights them is not looked up; the tan of its pictures, the sides darker.
            const bool top = std::abs(t.c[0].p.z - t.c[1].p.z) < 1 && std::abs(t.c[0].p.z - t.c[2].p.z) < 1;
            const float shade = top ? 1.0f : 0.4f;
            ViewCorner c[3];
            for (int i = 0; i < 3; ++i) c[i] = {seen(t.c[i].p), 0, 0, {0.54f * shade, 0.48f * shade, 0.38f * shade}};
            clip_and_project(c, t.texture, over, false);
        }
    };

    // The rim, or the cells of what has no sheet.
    const int margin = ghost.look == Ghost::kPlan ? 1 : 0;
    const Image& colour = solid(parts.textures, kRim[ghost.fits], kRimAlpha);
    const bool rim = ghost.look != Ghost::kConfirmed && ghost.look != Ghost::kSheet;
    for (int y = area.y - margin; rim && y < area.y + area.across + margin; ++y)
        for (int x = area.x - margin; x < area.x + area.along + margin; ++x)
            if (on_deck(x, y) && !(plan && covers(area, x, y)))
                flat(x, y, plan ? -kBlueprintHeight / 2 : -kBlueprintHeight - 2, colour, over, white, still);
    if (!ghost.room) return arrows();
    const RoomPlacement& room = *ghost.room;
    const bool free = room_scalable(room.type);

    if (plan) {
        const Image& picture = load_texture(parts.textures, parts.data, parts.data + "blueprint/",
                                            "blueprint0" + std::to_string(room_number(room.type) % 4 + 1) + ".tga");
        // Once over a room of fixed size, turned with it; every six cells of the deck under one of free size.
        const auto uv = [&](float x, float y) -> std::array<float, 2> {
            if (free) return {x / kPictureCells, y / kPictureCells};
            const float u = (x - area.x) / area.along, v = (y - area.y) / area.across;
            switch (room.quarter_turns & 3) {
                case 1:
                    return {v, u};
                case 2:
                    return {-u, -v};
                case 3:
                    return {-v, -u};
                default:
                    return {u, v};
            }
        };
        // Red is what is left of the picture; the cells in the way swell up and down, once in 32 rounds.
        const double round = std::fmod(seconds * World::kRoundsPerSecond, 32.0);
        const int swell = static_cast<int>((std::sin(round * 2 * kPi / 32) + 1) * 0x7F / 2);
        for (int y = area.y; y < area.y + area.across; ++y)
            for (int x = area.x; x < area.x + area.along; ++x) {
                // A piece of furniture brings its own floor.
                const bool taken = std::any_of(room.fittings.begin(), room.fittings.end(), [&](const Fitting& p) {
                    const auto cells = fitting_cells(p, true);
                    return brings_floor(p.type) &&
                           std::find(cells.begin(), cells.end(), std::array<int, 2>{x, y}) != cells.end();
                });
                if (taken || !on_deck(x, y)) continue;
                const bool blocked = std::find(ghost.blocked.begin(), ghost.blocked.end(), std::array<int, 2>{x, y}) !=
                                     ghost.blocked.end();
                const float red = static_cast<float>(0x40 | (blocked ? swell : 0)) / 0x80;
                flat(x, y, -kBlueprintHeight, picture, sheet, ghost.fits ? white : std::array<float, 3>{red, 0, 0}, uv);
            }
    }

    if (ghost.look == Ghost::kSheet) return;

    std::vector<WorldTriangle> model;
    std::vector<Vec3> origins;
    std::vector<Lamp> lamps;
    std::vector<Moving> moving;
    std::vector<BlinkingLight> blinking;
    std::vector<Fitting> droids;
    Builder builder(parts.data, parts.textures, parts.models, lamps, model, moving, blinking);
    builder.origins = &origins;
    const auto free_room = [&](const FreeParts& shown) {
        if (room.type == "brig")
            build_brig(builder, parts.data, room, shown);
        else
            build_free(builder, parts.data, room, droids, shown);
    };
    if (ghost.look == Ghost::kPiece) {
        free_room({false, false, true, true});
    } else if (free) {
        free_room({true, ghost.look == Ghost::kConfirmed, false, false});
    } else {
        RoomPlacement whole = room;
        whole.stage = 0;  // with the parts that move once it stands
        build_rigid(builder, parts.data, whole);
    }
    if (ghost.look != Ghost::kPiece) {
        blueprint_model(std::move(model), origins, ghost.fits, parts.textures, camera, over);
        return arrows();
    }
    stay_above_floor(model);
    const std::array<float, 3> tint = kPieceLight[ghost.fits];
    draw_model(
        model, origins,
        [&](const WorldTriangle& t, const WorldCorner& c, const Vec3&) {
            const float s = shade(t);
            return ViewCorner{seen(c.p), c.u, c.v, {tint[0] * s, tint[1] * s, tint[2] * s}};
        },
        [&](const WorldTriangle& t) { return &faded(parts.textures, *t.texture, 6); }, true, over);
    arrows();
}

const std::vector<Lamp>& StationScene::lamps() const {
    return parts_->lamps;
}

std::vector<Triangle> StationScene::view(const Camera& camera, double seconds, bool opening,
                                         const std::vector<Ghost>& ghosts, const std::vector<Figure>& figures,
                                         const std::vector<PriceTag>& prices, Aim* aim) const {
    const Vec3 right = camera.right(), down = camera.down(), forward = camera.forward(), eye = camera.position;
    std::vector<Triangle> out;
    out.reserve(parts_->triangles.size());
    // What is drawn nearest under the pointer, as an index of things; the figures of this picture come after those of
    // the standing one.
    float nearest = -1e30f;
    int found = -1;
    std::vector<Thing> walking;
    // The point light of a beaming swells and fades: cyan. assumption: its reach, 384 units; the exe only says which
    // colour and how it goes over time (0x5CF5C0).
    std::vector<std::pair<Vec3, float>> flashes;
    if (opening)
        for (const Parts::Landing& l : parts_->landings) {
            const float alpha =
                static_cast<float>(seconds - l.round / double{World::kRoundsPerSecond}) / kBeamGhostSeconds;
            if (l.count && alpha > 0 && alpha < 1)
                flashes.push_back({{l.place.x, l.place.y, l.place.z - 50}, std::sin(kPi * alpha)});
        }
    const auto add = [&](const WorldTriangle& t) {
        ViewCorner c[3];
        for (int i = 0; i < 3; ++i) {
            const WorldCorner& in = t.c[i];
            // Bent around the ring, seen from the camera's place on it.
            const Vec3 b = bend(in.p, eye.x), d{b.x, b.y - eye.y, b.z - eye.z};
            std::array<float, 3> light = in.light;
            for (const auto& [at, strength] : flashes) {
                const Vec3 gap{at.x - in.p.x, at.y - in.p.y, at.z - in.p.z};
                const float fade = strength * (1 - std::sqrt(dot(gap, gap)) / 384);
                if (fade <= 0 || t.blend) continue;
                constexpr std::array<float, 3> kColour{0.5f, 0.9f, 1.0f};
                for (size_t k = 0; k < 3; ++k) light[k] = std::min(1.0f, light[k] + fade * kColour[k]);
            }
            c[i] = {{dot(d, right), dot(d, down), dot(d, forward)}, in.u, in.v, light};
        }
        const size_t first = out.size();
        clip_and_project(c, t.texture, out, t.blend);
        for (size_t i = first; aim && !t.blend && i < out.size(); ++i) {
            const RasterVertex* v = out[i].v;
            const float area = (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[2].x - v[0].x) * (v[1].y - v[0].y);
            const float b0 = ((v[1].x - aim->x) * (v[2].y - aim->y) - (v[2].x - aim->x) * (v[1].y - aim->y)) / area;
            const float b1 = ((v[2].x - aim->x) * (v[0].y - aim->y) - (v[0].x - aim->x) * (v[2].y - aim->y)) / area;
            const float b2 = 1 - b0 - b1;
            if (b0 < 0 || b1 < 0 || b2 < 0) continue;
            const float depth = v[0].depth * b0 + v[1].depth * b1 + v[2].depth * b2;
            if (depth <= nearest) continue;
            nearest = depth;
            found = t.thing;
        }
    };
    for (const WorldTriangle& t : parts_->triangles) add(t);
    for (size_t i = 0; i < parts_->leaves.size(); ++i)
        for (WorldTriangle t : parts_->leaves[i]) {
            for (WorldCorner& c : t.c) c.p.y += i % 2 ? parts_->slid[i / 2] : -parts_->slid[i / 2];
            add(t);
        }
    const auto age = [&](int round) { return static_cast<float>(seconds - round / double{World::kRoundsPerSecond}); };
    std::vector<WorldTriangle> posed;  // what is put together anew for this picture
    if (opening) {
        size_t next = 0;
        const Image& spark = load_glow(parts_->textures, parts_->data, parts_->data, "spark01.tga");
        for (const Parts::Landing& l : parts_->landings) {
            const float alpha = age(l.round) / kBeamGhostSeconds;
            // An open one is drawn from the model that opens, below.
            const bool shut = std::none_of(parts_->open.begin(), parts_->open.end(), [&](const CratePose& c) {
                const Vec3 at = portable_position(c.crate);
                return !c.analysed && std::string(c.take) != "folddown" && at.x == l.place.x && at.y == l.place.y;
            });
            if (!l.count || (shut && (alpha >= 1 || alpha < 0))) continue;
            for (; next < l.first; ++next) add(parts_->opening[next]);
            next += l.count;
            if (shut)
                beam_ghost({parts_->opening.begin() + static_cast<std::ptrdiff_t>(l.first),
                            parts_->opening.begin() + static_cast<std::ptrdiff_t>(next)},
                           l.place, alpha, spark, parts_->textures, posed);
        }
        for (; next < parts_->opening.size(); ++next) add(parts_->opening[next]);
    }
    for (const CratePose& pose_of_crate : parts_->open) {
        Transform at;
        at.turn = static_cast<float>(pose_of_crate.crate.angle);
        at.offset = portable_position(pose_of_crate.crate);
        const Image& skin =
            load_texture(parts_->textures, parts_->data, parts_->data + "Cargo/", crate_skin(pose_of_crate.crate.type));
        if (pose_of_crate.analysed) {
            at.turn = pose_of_crate.turn;
            at.offset.z = -kAnalyserHeight;
            for (const Mesh& mesh : parts_->crate.meshes)
                emit(mesh, std::vector<const Image*>(mesh.submeshes.size(), &skin), at, nullptr, parts_->lamps, posed);
            continue;
        }
        for (const Mesh& mesh : parts_->pod.meshes) {
            // The other mesh of the file is a crate that does not move.
            if (mesh.animation.joints.empty() || mesh.name != "pod1") continue;
            const uint32_t last = take_length(mesh.animation, pose_of_crate.take) - 1;
            const std::vector<Affine> joints =
                pose(mesh.animation, take_moment(mesh.animation, pose_of_crate.take, pose_of_crate.progress * last));
            emit(mesh, std::vector<const Image*>(mesh.submeshes.size(), &skin), at, &joints, parts_->lamps, posed);
        }
    }
    std::vector<std::pair<Vec3, float>> rings;  // over the plants marked for harvest: where, and how far they are
    // The shadows first, so that no leaf of another plant is darkened by them. Below SHADOW_TREE_TOO_SMALL_LIMIT none.
    for (const PlantPose& p : parts_->plants)
        if (parts_->land && p.size >= 0.01f)
            shadow(*parts_->land, p.at, 384 * p.size / kShadow[p.type], parts_->shadow, posed);
    // A plant is the meshes of the file that carry its name: "bush_hthm" is "hthm_b", "tree_hthm" the trunk and leaves.
    for (const PlantPose& p : parts_->plants) {
        const std::string name = plant_name(p.type);
        const bool water = p.type >= 18;
        // The file calls the mesh of water_rushes "rush".
        const std::string mesh_name = p.type == 18 ? "rush"
                                      : water      ? name.substr(6)
                                                   : name.substr(5) + (name[0] == 'b' ? "_b" : "_");
        const Model& model = water ? parts_->weeds : parts_->trees;
        Transform at;
        at.turn = static_cast<float>(p.heading);
        at.offset = p.at;
        at.scale = p.size;
        const size_t first = posed.size();
        for (size_t m = 0; m < model.meshes.size(); ++m) {
            const std::string& own = model.meshes[m].name;
            // "weeds" is one of two words for water_weeds; the lily has stalks under it.
            const bool fits = water ? (own == mesh_name || (own == "stalks" && mesh_name == "lily"))
                              : name[0] == 'b'
                                  ? own == mesh_name
                                  : own.compare(0, mesh_name.size(), mesh_name) == 0 && own != name.substr(5) + "_b";
            if (fits)
                emit(model.meshes[m], water ? parts_->weed_pictures[m] : parts_->tree_pictures[m], at, nullptr,
                     parts_->lamps, posed);
        }
        if (p.harvest) {
            float top = p.at.z;
            for (size_t i = first; i < posed.size(); ++i)
                for (const WorldCorner& corner : posed[i].c) top = std::min(top, corner.p.z);
            rings.push_back({{p.at.x, p.at.y, top - 70}, p.grown});
        }
        // A withering one turns brown.
        const float dead = std::max(0.0f, std::min(1.0f, p.state - 1));
        for (size_t i = first; dead > 0 && i < posed.size(); ++i)
            for (WorldCorner& corner : posed[i].c)
                corner.light = {corner.light[0], corner.light[1] * (1 - 0.35f * dead),
                                corner.light[2] * (1 - 0.7f * dead)};
    }
    for (const Moving& m : parts_->moving) {
        const std::vector<Affine> joints =
            pose(m.mesh.animation, take_moment(m.mesh.animation, m.take, seconds * m.rate));
        const size_t first = posed.size();
        emit(m.mesh, m.pictures, m.at, &joints, parts_->lamps, posed);
        for (size_t i = first; i < posed.size(); ++i) posed[i].thing = m.thing;
    }
    for (const Parts::Recycler& r : parts_->recyclers)
        for (const RecyclerPart& part : recycler_parts(r.at, parts_->pose_of(r)))
            for (size_t m = 0; m < parts_->recycler.meshes.size(); ++m) {
                const Mesh& mesh = parts_->recycler.meshes[m];
                if (mesh.name != part.mesh) continue;
                const size_t first = posed.size();
                emit(mesh, parts_->recycler_pictures[m], part.at, nullptr, parts_->lamps, posed);
                for (size_t i = first; i < posed.size(); ++i) posed[i].thing = r.thing;
            }
    const auto room_part = [&](const Mesh& mesh, const std::vector<const Image*>& pictures, const Transform& at,
                               int thing) {
        const size_t first = posed.size();
        emit(mesh, pictures, at, nullptr, parts_->lamps, posed);
        for (size_t i = first; i < posed.size(); ++i) posed[i].thing = thing;
    };
    // A stone hangs that high over its place while it comes down or goes again, and a new temple's altar and crystal
    // come down from the sky (the exe, 0x610F00).
    for (const Parts::Recycler& r : parts_->temples)
        for (size_t m = 0; m < parts_->temple.meshes.size(); ++m) {
            const std::string& name = parts_->temple.meshes[m].name;
            if (name == "alter" || name == "crystal") {
                Transform at = r.at;
                at.offset.z -= static_cast<float>(parts_->shrine.descent);
                room_part(parts_->temple.meshes[m], parts_->temple_pictures[m], at, r.thing);
            }
            if (name.compare(0, 6, "temple") != 0) continue;
            const int stone = std::stoi(name.substr(6)) - 1;
            if (!(parts_->shrine.stones >> stone & 1)) continue;
            Transform at = r.at;
            at.offset.z -= static_cast<float>(parts_->shrine.height.at(static_cast<size_t>(stone)));
            room_part(parts_->temple.meshes[m], parts_->temple_pictures[m], at, r.thing);
        }
    // The exe, 0x625670, 0x625D10 and 0x626230: a window "roomNN" is lit while somebody is in compartment NN. The
    // motel's door turns half around while its upper half rises and its lower half sinks, each by its own height. The
    // two star hotel's door is a round shell that turns half around its axis, the three star's two leaves slide apart.
    for (size_t stars = 0; stars < parts_->hotels.size(); ++stars) {
        const Model& hotel = parts_->hotel[stars];
        Vec3 low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f};  // of door1
        for (const Mesh& mesh : hotel.meshes) {
            if (mesh.name != "door1") continue;
            for (const Vec3& p : mesh.points) {
                low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
                high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
            }
        }
        // The axis of the shell lies 125.5 behind its front (0x625C9B).
        const Vec3 pivot{(low.x + high.x) / 2, stars == 0 ? (low.y + high.y) / 2 : high.y - 125.5f, 0};
        for (const Parts::Recycler& r : parts_->hotels[stars]) {
            const Occupancy now = parts_->occupancy_of(r);
            for (size_t m = 0; m < hotel.meshes.size(); ++m) {
                const Mesh& mesh = hotel.meshes[m];
                const std::vector<const Image*>& own = parts_->hotel_pictures[stars][m];
                // The two star hotel's "door2" is a flat plate that the original does not draw.
                if (mesh.name == "door1" || (mesh.name == "door2" && stars != 1)) {
                    const int side = mesh.name == "door1" ? 1 : -1;
                    Transform moved = r.at;
                    if (stars == 2) {
                        const Vec3 slid = r.at.rotate({side * now.door * (high.x - low.x), 0, 0});
                        moved.offset = {r.at.offset.x + slid.x, r.at.offset.y + slid.y, r.at.offset.z};
                    } else {
                        moved.turn += now.door * 1024;
                        const Vec3 held = r.at.apply(pivot), turned = moved.rotate(pivot);
                        const float rise = stars == 0 ? -side * now.door * (high.z - low.z) : 0;
                        moved.offset = {held.x - turned.x, held.y - turned.y, r.at.offset.z + rise};
                    }
                    const size_t first = posed.size();
                    room_part(mesh, own, moved, r.thing);
                    // Its picture counts as see-through like the hull's (DXT3), but the door is solid: drawn as such
                    // it writes its depth, and the platform hides what has sunk into it.
                    for (size_t i = first; i < posed.size(); ++i) posed[i].blend = false;
                } else if (mesh.name.compare(0, 4, "room") == 0) {
                    const int number = std::atoi(mesh.name.c_str() + 4) - 1;
                    std::vector<const Image*> pictures = own;
                    if (number < 0 || !(now.lit >> number & 1))
                        for (const Image*& picture : pictures) picture = parts_->window_dark;
                    room_part(mesh, pictures, r.at, r.thing);
                }
            }
        }
    }
    // The two shutters slide apart along the window, the stars stand behind them (the exe, 0x612450).
    for (const Parts::Recycler& r : parts_->galleries) {
        const float slid = parts_->occupancy_of(r).door;
        for (size_t m = 0; m < parts_->gallery.meshes.size(); ++m) {
            const std::string& name = parts_->gallery.meshes[m].name;
            const int side = name == "door left" ? 1 : name == "door right" ? -1 : 0;
            if (!side && name != "stars") continue;
            Transform at = r.at;
            const Vec3 aside = r.at.rotate({side * slid, 0, 0});
            at.offset = {at.offset.x + aside.x, at.offset.y + aside.y, at.offset.z};
            const size_t first = posed.size();
            room_part(parts_->gallery.meshes[m], parts_->gallery_pictures[m], at, r.thing);
            for (size_t i = first; !side && i < posed.size(); ++i)
                for (WorldCorner& c : posed[i].c) c.light = {1, 1, 1};  // no lamp dims a star
        }
    }
    // The exe, 0x627073.
    for (const Parts::Recycler& r : parts_->lavotrons) {
        const char* const lamp = parts_->occupancy_of(r).lit ? "refresh engaged" : "refresh vacant";
        for (size_t m = 0; m < parts_->lavotron.meshes.size(); ++m)
            if (parts_->lavotron.meshes[m].name == lamp)
                room_part(parts_->lavotron.meshes[m], parts_->lavotron_pictures[m], r.at, r.thing);
    }
    for (const Parts::Recycler& hold : parts_->holds) {
        const auto news = std::find_if(parts_->sorting.begin(), parts_->sorting.end(),
                                       [&](const HoldPose& p) { return p.x == hold.x && p.y == hold.y; });
        // Without news the droid sits where it was built, behind its shut barrier.
        HoldPose pose;
        pose.droid = {46, -300, -10};
        if (news != parts_->sorting.end()) pose = *news;
        const size_t first = posed.size();
        Transform droid = hold.at;
        droid.offset = hold.at.apply(pose.droid);
        droid.turn += pose.turn;
        // The barrier swings up about the beam of its post (BARRIER_PIVOT_Y/Z; the exe, 0x61C730).
        Transform barrier = hold.at;
        barrier.tilt = -pose.barrier;
        const Vec3 pivot{0, 447, -196};
        Transform swung;
        swung.tilt = barrier.tilt;
        const Vec3 moved = swung.rotate(pivot);
        barrier.offset = hold.at.apply({pivot.x - moved.x, pivot.y - moved.y, pivot.z - moved.z});
        for (size_t m = 0; m < parts_->cargo.meshes.size(); ++m) {
            const Mesh& mesh = parts_->cargo.meshes[m];
            if (mesh.name == "cargo droid")
                emit(mesh, parts_->cargo_pictures[m], droid, nullptr, parts_->lamps, posed);
            else if (mesh.name == "barrier")
                emit(mesh, parts_->cargo_pictures[m], barrier, nullptr, parts_->lamps, posed);
        }
        const auto crate = [&](const std::string& type, const Vec3& at, float turn) {
            const Image& skin = load_texture(parts_->textures, parts_->data, parts_->data + "Cargo/", crate_skin(type));
            for (const Mesh& mesh : parts_->crate.meshes)
                emit(mesh, std::vector<const Image*>(mesh.submeshes.size(), &skin), {at, turn}, nullptr, parts_->lamps,
                     posed);
        };
        // CARGO_POD_OFFSET_X/Y/Z = 0, 84, -182, and as far out as it has it.
        if (!pose.carried.empty()) crate(pose.carried, droid.apply({0, 182 + pose.reach, 84}), droid.turn);
        // Where the droid takes it, on the floor.
        if (!pose.handed.empty()) crate(pose.handed, hold.at.apply({-271, 132, 0}), hold.at.turn);
        for (size_t i = first; i < posed.size(); ++i) posed[i].thing = hold.thing;
    }
    for (const Fitting& piece : parts_->charts) {
        // The exe, 0x5E3530: it hovers, one swing up and down and two slight ones around.
        // assumption: at the 30 pictures a second the original's effects are meant for; it counts pictures there.
        const double pictures = seconds * 30;
        const auto swing = [&](int period) {
            return static_cast<float>(std::sin(std::fmod(pictures, period) * 2 * kPi / period));
        };
        const MedidroidPose* const pose = parts_->droid_of(piece);
        Transform at;
        if (pose) {
            at.offset = pose->at;
        } else {
            const std::array<int, 3> home = medidroid_home(piece);
            at.offset = {static_cast<float>(home[0]) / 256, static_cast<float>(home[1]) / 256,
                         -static_cast<float>(home[2]) / 256};
        }
        at.offset.z += 17 * swing(1024);
        at.turn = static_cast<float>(piece.quarter_turns * 512) + 51 * swing(512);
        at.tilt = 17 * swing(256);
        const size_t first = posed.size();
        emit(parts_->droid, parts_->droid_pictures, at, nullptr, parts_->lamps, posed);
        for (size_t i = 0; i < parts_->things.size(); ++i) {
            const Thing& room = parts_->things[i];
            if (piece.x >= room.x && piece.x < room.x + room.along && piece.y >= room.y &&
                piece.y < room.y + room.across)
                for (size_t t = first; t < posed.size(); ++t) posed[t].thing = static_cast<int>(i);
        }
    }
    for (const Fitting& piece : parts_->doors) {
        const std::vector<SecurityPose::Cell>& cells = parts_->security.cells;
        const auto cell = std::find_if(cells.begin(), cells.end(), [&](const SecurityPose::Cell& c) {
            return c.piece.x == piece.x && c.piece.y == piece.y;
        });
        const Transform at = cell_place(piece);
        // The model has the door open; it shuts to the left, seen from before the cell.
        Transform door = at;
        const std::string shown = cell == cells.end() ? "" : cell->race;
        door.offset = at.apply({cell == cells.end() ? 0 : -kCellDoorWay * (1 - cell->open), 0, 0});
        for (size_t m = 0; m < parts_->prison.meshes.size(); ++m) {
            const Mesh& mesh = parts_->prison.meshes[m];
            if (mesh.name == "cell door")
                emit(mesh, parts_->prison_pictures[m], door, nullptr, parts_->lamps, posed);
            else if (!shown.empty() && mesh.name == shown)
                emit(mesh, parts_->prison_pictures[m], at, nullptr, parts_->lamps, posed);
        }
    }
    // beat: 0 to 1 through a take that is played once a beat, below zero: none.
    const auto put = [&](const Model& model, const std::vector<const Image*>& all, const Transform& at,
                         const char* take, float since, float beat = -1) {
        // The names of the bar takes differ from race to race.
        for (const auto& others : kOtherTakes)
            if (std::strcmp(take, others[0]) == 0) {
                const auto* const found = std::find_if(std::begin(others), std::end(others), [&](const char* name) {
                    return playable_take(model, name) == name;
                });
                take = found == std::end(others) ? "Stand" : *found;
                break;
            }
        take = playable_take(model, take);
        size_t first = 0;
        for (const Mesh& mesh : model.meshes) {
            const std::vector<const Image*> pictures(
                all.begin() + static_cast<std::ptrdiff_t>(first),
                all.begin() + static_cast<std::ptrdiff_t>(first + mesh.submeshes.size()));
            first += mesh.submeshes.size();
            if (mesh.animation.joints.empty()) {
                emit(mesh, pictures, at, nullptr, parts_->lamps, posed);
            } else {
                // A take played once rests on its last frame.
                const double frame = beat >= 0   ? beat * take_length(mesh.animation, take)
                                     : since < 0 ? seconds * mesh.animation.frame_rate
                                                 : std::min<double>(since * mesh.animation.frame_rate,
                                                                    take_length(mesh.animation, take) - 1.0);
                const std::vector<Affine> joints = pose(mesh.animation, take_moment(mesh.animation, take, frame));
                emit(mesh, pictures, at, &joints, parts_->lamps, posed);
            }
        }
    };
    for (const DiscoPose& disco : parts_->discos) {
        // The glitter on the floor, turned another way every few rounds (the floor of a free room lies at 64).
        const Image& sparkles = load_glow(parts_->textures, parts_->data, parts_->data + "disco/", "discosparkles.tga");
        for (int y = disco.floor.y; disco.playing && y < disco.floor.y + disco.floor.across; ++y)
            for (int x = disco.floor.x; x < disco.floor.x + disco.floor.along; ++x)
                for (WorldTriangle t : tile(x, y, 62, (x * 3 + y * 5 + disco.twinkle) & 7, sparkles)) {
                    t.blend = true;  // added to the floor
                    posed.push_back(t);
                }
        put(parts_->dj, parts_->dj_pictures, {disco.at[0], disco.heading[0]}, disco.take, -1);
        for (size_t i = 1; i < disco.at.size(); ++i)
            for (const size_t m : parts_->light_meshes)
                emit(parts_->disco.meshes[m], parts_->disco_pictures[m], {disco.at[i], disco.heading[i]}, nullptr,
                     parts_->lamps, posed);
    }
    for (const Figure& figure : figures) {
        const Transform at{figure.position, static_cast<float>(figure.heading), figure.scale};
        const size_t first = posed.size();
        const int number = static_cast<int>(parts_->things.size() + walking.size());
        walking.push_back({{figure.key},
                           static_cast<int>(figure.position.x / kCellSize),
                           static_cast<int>(figure.position.y / kCellSize),
                           1,
                           1});
        put(parts_->actors[figure.model], parts_->actor_pictures[figure.model], at, figure.take, figure.since,
            figure.beat);
        if (!figure.crate.empty()) {
            const Image& skin =
                load_texture(parts_->textures, parts_->data, parts_->data + "Cargo/", crate_skin(figure.crate));
            put(parts_->crate, {&skin}, {at.apply(kCarryAt), at.turn, kCarryScale}, "Stand", -1);
        }
        if (figure.disease && figure.strength > 0) {
            // Added to the skin and then lit, black in the picture is healthy (the exe, 0x64D430).
            const Image& rash = load_glow(parts_->textures, parts_->data, parts_->data + "disease/",
                                          std::string(kSkins[figure.disease - 1]) + ".tga");
            for (size_t i = first, end = posed.size(); i < end; ++i) {
                WorldTriangle t = posed[i];
                t.texture = &rash, t.blend = true;
                for (WorldCorner& c : t.c) {
                    for (float& light : c.light) light *= figure.strength;
                    c.u *= kSkinScale[figure.disease - 1], c.v *= kSkinScale[figure.disease - 1];
                }
                posed.push_back(t);
            }
        }
        if (figure.burst >= 0) scatter(posed, first, figure, parts_->textures);
        if (figure.suck >= 0) suck(posed, first, figure);
        for (size_t i = first; i < posed.size(); ++i) posed[i].thing = number;
    }
    for (const WorldTriangle& t : posed) add(t);
    // Flat against the screen: a ring of how far the plant is, green, and what is missing, red, round a sickle.
    for (const auto& [place, grown] : rings) {
        const Vec3 b = bend(place, eye.x), d{b.x, b.y - eye.y, b.z - eye.z};
        const Vec3 at{dot(d, right), dot(d, down), dot(d, forward)};
        const auto board = [&](float half, const Image* picture) {
            static constexpr float kU[4] = {0, 1, 1, 0}, kV[4] = {0, 0, 1, 1};
            static constexpr int kOrder[2][3] = {{0, 2, 1}, {0, 3, 2}};
            for (const auto& tri : kOrder) {
                ViewCorner corner[3];
                for (int i = 0; i < 3; ++i) {
                    const float u = kU[tri[i]], v = kV[tri[i]];
                    corner[i] = {{at.x + (2 * u - 1) * half, at.y + (2 * v - 1) * half, at.z}, u, v, {1, 1, 1}};
                }
                clip_and_project(corner, picture, out, true);
            }
        };
        board(34, parts_->sickle);
        board(60, parts_->clocks[static_cast<size_t>(std::lround((1 - grown) * 6))]);
    }
    // The rims and models of the blueprints go over everything else that is see-through.
    std::vector<Triangle> plans;
    // What is being built (the exe, 0x5BCA40): in the first third of the work a scaffold grows out of the blueprint, in
    // the second the machinery grows inside it, in the last the finished model grows over both, each model from its
    // bottom to its top. Furniture of a room of free size stays a blueprint until the room stands (seen in a video of
    // the original).
    if (!parts_->sites.empty()) {
        const std::string building = parts_->data + "building/";
        const Image& scaffold = load_texture(parts_->textures, parts_->data, building, "3and1.tga");
        const Image& machinery = load_texture(parts_->textures, parts_->data, building, "internals.tga");
        const auto with = [&](WorldTriangle t, const Image& picture) {
            t.texture = &picture, t.blend = false;
            add(t);
        };
        for (const Parts::Site& site : parts_->sites) {
            const RoomPlacement& room = site.room;
            const auto raised = std::find_if(parts_->rises.begin(), parts_->rises.end(),
                                             [&](const Rise& r) { return r.x == room.x && r.y == room.y; });
            const float progress =
                raised != parts_->rises.end() ? raised->progress : static_cast<float>(room.stage) / kStageBuilt;
            const int phase = std::min(static_cast<int>(progress * 3), 2);
            const float risen = progress * 3 - static_cast<float>(phase);
            std::vector<WorldTriangle> unbuilt;
            std::vector<Vec3> origins;
            if (progress <= 0) {
                // Nothing built yet: the sheet of the plan stays.
                for (const WorldTriangle& t : site.floor) add(t);
                const Footprint f = room_footprint(room);
                draw_ghost(*parts_, camera, seconds, {room.x, room.y, f.along, f.across, true, Ghost::kSheet, room},
                           out, plans);
                unbuilt = site.grows, origins = site.grown_origins;
            }
            for (size_t i = 0; progress > 0 && i < site.grows.size(); ++i) {
                const auto [bottom, top] = site.heights[i];
                const float level = bottom + (top - bottom) * risen;
                cut(site.grows[i], level, true, [&](const WorldTriangle& t) {
                    if (phase == 2) return add(t);
                    if (phase == 1) with(t, machinery);
                    with(t, scaffold);
                });
                cut(site.grows[i], level, false, [&](const WorldTriangle& t) {
                    if (phase == 0) {
                        unbuilt.push_back(t), origins.push_back(site.grown_origins[i]);
                        return;
                    }
                    if (phase == 2) with(t, machinery);
                    with(t, scaffold);
                });
            }
            // The furniture in the blueprint's blue (0x80000080).
            const Image& blue = solid(parts_->textures, 0x000080, 128);
            const auto seen = view_of(camera);
            draw_model(
                site.pieces, site.piece_origins,
                [&](const WorldTriangle&, const WorldCorner& c, const Vec3&) {
                    return ViewCorner{seen(c.p), 0, 0, {1, 1, 1}};
                },
                [&](const WorldTriangle&) { return &blue; }, true, plans);
            blueprint_model(std::move(unbuilt), origins, true, parts_->textures, camera, plans);
        }
    }
    for (const Ghost& ghost : ghosts) draw_ghost(*parts_, camera, seconds, ghost, out, plans);
    if (aim) {
        // The crates are tagged whether drawn or not: without the opening they are not there.
        const auto at = [&](int i) -> const Thing& {
            const size_t n = static_cast<size_t>(i), fixed = parts_->things.size();
            return n < fixed ? parts_->things[n] : walking[n - fixed];
        };
        aim->thing.reset();
        std::optional<std::array<int, 2>> cell;
        if (const std::optional<Vec3> floor = pick(camera, static_cast<int>(aim->x), static_cast<int>(aim->y)))
            cell = {static_cast<int>(std::floor(floor->x / kCellSize)),
                    static_cast<int>(std::floor(floor->y / kCellSize))};
        if (found >= 0) aim->thing = at(found);
        for (size_t i = 0; cell && !aim->thing && i < parts_->things.size() + walking.size(); ++i) {
            const Thing& thing = at(static_cast<int>(i));
            const bool crate = thing.keys.front().find("crate") != std::string::npos;
            if ((*cell)[0] >= thing.x && (*cell)[0] < thing.x + thing.along && (*cell)[1] >= thing.y &&
                (*cell)[1] < thing.y + thing.across && (opening || !crate))
                aim->thing = thing;
        }
        // Free floor: one cell of the segments the player has.
        const bool free =
            cell && parts_->span.has(segment_of((*cell)[0])) && (*cell)[1] >= 0 && (*cell)[1] < kSegmentCellsAcross;
        const Thing marked = aim->thing ? *aim->thing : free ? Thing{{}, (*cell)[0], (*cell)[1], 1, 1} : Thing{};
        const float shift = 0.05f * std::cos(2 * kPi * static_cast<float>(seconds - std::floor(seconds)));
        for (int corner = 0; aim->marks && marked.along > 0 && corner < 4; ++corner) {
            const bool east = corner & 1, south = corner & 2;
            const Vec3 p{static_cast<float>(marked.x + (east ? marked.along : 0)) * kCellSize,
                         static_cast<float>(marked.y + (south ? marked.across : 0)) * kCellSize, -kMarkHeight};
            const WorldCorner point{p, shift, shift, {1, 1, 1}};
            const WorldCorner along{{p.x + (east ? -kMarkLeg : kMarkLeg), p.y, p.z}, shift + 1, shift, {1, 1, 1}};
            const WorldCorner across{{p.x, p.y + (south ? -kMarkLeg : kMarkLeg), p.z}, shift, shift + 1, {1, 1, 1}};
            // Clockwise seen from above, the front side.
            const bool turned = east == south;
            add({{point, turned ? across : along, turned ? along : across}, &parts_->mark, true});
        }
    }
    // See-through surfaces write no depth: they go over everything solid.
    std::stable_partition(out.begin(), out.end(), [](const Triangle& t) { return !t.blend; });
    out.insert(out.end(), plans.begin(), plans.end());
    // Lights last: added colour goes over what is already there.
    for (const BlinkingLight& light : parts_->blinking)
        if (light.rule.lit(seconds))
            for (const WorldTriangle& t : light.triangles) add(t);
    parts_->effects->add(camera, seconds, out);
    for (const Parts::Recycler& r : parts_->recyclers) {
        const RecyclerPose pose = parts_->pose_of(r);
        const std::array<Vec3, 2> now = muzzle(recycler_arm(r.at, pose.angles)[3].at);
        parts_->effects->flame(camera, now[0], now[1], pose.glow, seconds * World::kRoundsPerSecond, out);
        if (!pose.collector) continue;
        const std::array<Vec3, 2> then = muzzle(recycler_arm(r.at, pose.aimed)[3].at);
        parts_->effects->shot(camera, {then[0].x + then[1].x, then[0].y + then[1].y, then[0].z + then[1].z},
                              *pose.collector, pose.since, out);
    }
    for (const Vec3& mouth : parts_->steam) parts_->effects->steam(camera, mouth, parts_->steam_round, out);
    for (const Fitting& piece : parts_->charts)
        if (const MedidroidPose* const pose = parts_->droid_of(piece))
            parts_->effects->treatment(camera, pose->at, pose->patient, static_cast<float>(pose->height),
                                       static_cast<float>(pose->radius), pose->left, out);
    for (const SecurityPose::Field& f : parts_->security.fields) {
        // assumption: the bars run along the middle of the posts, over the doors as well while nobody goes through.
        const float x = f.x * kCellSize - kFenceOut, y = f.y * kCellSize - kFenceOut;
        for (int side = 0; side < 4; ++side) {
            const int cells = side % 2 ? f.across : f.along;
            for (int i = 0; i < cells; ++i) {
                const float a = i ? i * kCellSize + kFenceOut : 0,
                            b = (i + 1) * kCellSize + (i + 1 < cells ? kFenceOut : 2 * kFenceOut);
                const float far_x = x + f.along * kCellSize + 2 * kFenceOut,
                            far_y = y + f.across * kCellSize + 2 * kFenceOut;
                const Vec3 from = side % 2 ? Vec3{side == 1 ? far_x : x, y + a, 0} : Vec3{x + a, side ? far_y : y, 0};
                const Vec3 to = side % 2 ? Vec3{from.x, y + b, 0} : Vec3{x + b, from.y, 0};
                parts_->effects->fence(camera, from, to, seconds, out);
            }
        }
    }
    for (const Figure& figure : figures) {
        if (figure.marked > 0)
            parts_->effects->ball(camera, {figure.position.x, figure.position.y, -figure.marked}, figure.restless, out);
        if (figure.badge > 0)
            parts_->effects->badge(camera, {figure.position.x, figure.position.y, -figure.badge}, figure.side, out);
    }
    for (const AnalyserPose& a : parts_->analysers) parts_->effects->analyser(camera, a, out);
    // assumption: the colours of the three lights, as recordings of the original show their spots on the floor.
    constexpr std::array<float, 3> kSpots[] = {{0.55f, 0.05f, 0.05f}, {0.05f, 0.45f, 0.05f}, {0.1f, 0.08f, 0.6f}};
    for (const DiscoPose& disco : parts_->discos)
        for (size_t i = 1; disco.playing && i < disco.at.size(); ++i)
            parts_->effects->spotlight(camera, disco.at[i], disco.spot[i], kSpots[i - 1], out);
    for (const RangeRing& r : parts_->rings) parts_->effects->ring(camera, r, out);
    for (const SecurityPose::Shot& s : parts_->security.shots)
        parts_->effects->laser(camera, s.from, s.to, s.age, s.length, s.side, out);
    for (const SecurityPose::Blast& b : parts_->security.blasts) parts_->effects->blast(camera, b.at, b.age, out);
    for (const SecurityPose::Forced& f : parts_->security.forced)
        parts_->effects->forced(camera, f.x, f.opened, f.round, out);
    if (const Temple& t = parts_->shrine; t.wrath > 0 && parts_->deck == Deck::kBio && parts_->land) {
        const float x = t.wrath_at[0] * kCellSize, y = t.wrath_at[1] * kCellSize;
        const float part = static_cast<float>(std::fmod(seconds * World::kRoundsPerSecond, 1.0));
        parts_->effects->wrath(camera, {x, y, -ground_height(*parts_->land, x, y)}, static_cast<float>(t.wrath_height),
                               static_cast<float>(t.wrath - 1) + part, t.descent > 0, out);
    }
    for (const SecurityPose::Razed& r : parts_->security.razed)
        parts_->effects->razing(camera, r.at, r.size, r.age, out);
    for (const SkyPose::Thing& b : parts_->sky.burnt)
        parts_->effects->landing(camera, b.at, b.age / World::kRoundsPerSecond, out);
    for (const SkyPose::Thing& r : parts_->sky.rocks) parts_->effects->meteor(camera, r.at, r.age, r.seed, out);
    for (const SkyPose::Thing& i : parts_->sky.impacts) parts_->effects->impact(camera, i.at, i.age, i.seed, out);
    if (opening)
        for (const Parts::Landing& l : parts_->landings) parts_->effects->landing(camera, l.place, age(l.round), out);
    for (const CratePose& c : parts_->open)
        if (c.crate.type == "hard_plan_crate")
            parts_->effects->sheet(camera, portable_position(c.crate), c.rounds, c.sheet, c.fade, out);
    for (const PriceTag& p : prices)
        if (p.deck == parts_->deck)
            parts_->effects->number(camera, {p.x * kCellSize, p.y * kCellSize, -static_cast<float>(p.lift)}, p.amount,
                                    age(p.round), out);
    return out;
}

Image render_station(const std::string& game_dir, const MissionStart& start) {
    Image out(kSceneWidth, kSceneHeight);
    const StationScene scene(game_dir, start);
    draw_scene(scene.view(Camera()), out);
    return out;
}

}  // namespace startopia
