#include "world/station_mesh.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "world/exterior.h"
#include "world/land.h"

namespace startopia {
namespace {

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

// The part of a triangle's outline from the plane through that point on, in the direction of the normal.
std::vector<WorldCorner> clipped(const std::vector<WorldCorner>& shape, const Vec3& normal, const Vec3& on) {
    std::vector<WorldCorner> out;
    const auto over = [&](const WorldCorner& c) { return dot(normal, c.p - on); };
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

// What is left of the triangle, in triangles again.
void fan(const WorldTriangle& t, const std::vector<WorldCorner>& shape, std::vector<WorldTriangle>& out) {
    for (size_t i = 2; i < shape.size(); ++i) {
        WorldTriangle piece = t;
        piece.c[0] = shape[0], piece.c[1] = shape[i - 1], piece.c[2] = shape[i];
        out.push_back(piece);
    }
}

}  // namespace

Vec3 Transform::rotate(Vec3 p) const {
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

Lamp room_lamp(const RoomPlacement& room) {
    const Vec3 at = room_position(room);
    if (room.type == "collector") return {{at.x, at.y, -512}, {0.8f, 0.8f, 0.8f}, 3000};
    return {{at.x, at.y, -300}, {0.6f, 0.8f, 1.0f}, 3000};
}

void emit(const Mesh& mesh, const std::vector<const Image*>& pictures, const Transform& at,
          const std::vector<Affine>* joints, const std::vector<Lamp>& lamps, std::vector<WorldTriangle>& out,
          bool unlit) {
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
                t.c[i] = {world, in.u, in.v, unlit ? std::array<float, 3>{1, 1, 1} : mesh_light(world, n, lamps),
                          unlit ? Vec3{} : n};
            }
            t.blend = pictures[k]->translucent;
            out.push_back(t);
        }
    }
}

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
        const auto keep = [&](const std::vector<WorldCorner>& shape) { fan(t, shape, out); };
        const std::vector<WorldCorner> whole(std::begin(t.c), std::end(t.c));
        const Vec3 from{left, 0, top}, to{right, 0, bottom}, along{1, 0, 0}, down{0, 0, 1};
        keep(clipped(whole, along * -1, from));
        keep(clipped(whole, along, to));
        const std::vector<WorldCorner> middle = clipped(clipped(whole, along, from), along * -1, to);
        keep(clipped(middle, down * -1, from));
        keep(clipped(middle, down, to));
    }
    list = std::move(out);
}

void cut_off(std::vector<WorldTriangle>& list, size_t first, const Vec3& normal, const Vec3& on) {
    const std::vector<WorldTriangle> whole(list.begin() + static_cast<std::ptrdiff_t>(first), list.end());
    list.resize(first);
    for (const WorldTriangle& t : whole) fan(t, clipped({std::begin(t.c), std::end(t.c)}, normal, on), list);
}

void make_shadow(Image& image) {
    for (uint32_t& p : image.px) p = ((p >> 24) * 203 / 255) << 24;
    for (Image& level : image.smaller) make_shadow(level);
}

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

bool Builder::pit(const std::string& folder, const std::string& file, Vec3& centre) {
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

void Builder::lamps(const std::string& folder, const std::string& file, const Transform& at, bool ceiling) {
    for (const Light& light : load(folder + file).lights) {
        if (!ceiling && light.parent == "ceiling") continue;
        const auto& v = light.values;
        // Like the joints, the lamps have y and z the other way round than the points.
        lamps_.push_back({at.apply({v[0], -v[1], -v[2]}), {v[5], v[6], v[7]}, v[4]});
    }
}

void Builder::model(const std::string& folder, const std::string& file, const Transform& at,
                    const std::vector<std::string>& only, const std::string& take, double rate, bool blinkers) {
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

void Builder::floor_cell(int x, int y, const std::string& folder, const std::string& name, int turn) {
    const Image& picture = load_texture(textures_, data_, folder, name);
    auto quad = tile(x, y, 0, turn, picture);
    for (WorldTriangle& t : quad)
        for (WorldCorner& c : t.c) c.light = floor_light(c.p, lamps_);
    out_.insert(out_.end(), quad.begin(), quad.end());
}

}  // namespace startopia
