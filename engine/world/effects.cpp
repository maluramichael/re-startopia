#include "world/effects.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "world/projection.h"

namespace startopia {
namespace {

// The ball: how high its middle hangs, and its size. 200 with full energy; the mission starts with three quarters.
constexpr float kBallHeight = 512, kBallSize = 150 / 0.9f;
constexpr int kBlobs = 16;
// Every so many corners one may throw a bolt at the pit's four posts, this far from the middle and this close by.
constexpr int kBoltEvery = 11;
constexpr float kPost = 470, kReach = 530;
constexpr int kBoltPoints = 30;
constexpr float kBoltHalfWidth = 10;
// The original takes new chances with every picture it draws; here it is this many pictures a second.
constexpr int kFramesPerSecond = 30;
// The ring: its corners, how many steps its swings move on per picture, and its place over the node.
constexpr int kRingDots = 255, kRingAdvance = 88;
constexpr float kRingHalfDot = 12, kRingAlong = 70, kRingTall = 160, kRingHeight = 210;

Vec3 operator+(const Vec3& a, const Vec3& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
Vec3 operator-(const Vec3& a, const Vec3& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Vec3 operator*(const Vec3& a, float s) {
    return {a.x * s, a.y * s, a.z * s};
}
Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Vec3 unit(const Vec3& a) {
    const float length = std::sqrt(dot(a, a));
    return length > 0 ? a * (1 / length) : a;
}

// From the original's axes (y down, z across) to the station's (y across, z down).
Vec3 station_axes(const Vec3& p) {
    return {p.x, -p.z, p.y};
}

// The ball's corners around its middle, in the original's axes: the base sphere pushed out by sixteen wandering
// blobs, each wobbling sideways. ms: the original's clock for it.
std::vector<Vec3> swell(const std::vector<Vec3>& sphere, float ms) {
    struct Blob {
        Vec3 towards, aside;
        float strength;
    };
    std::array<Blob, kBlobs> blobs;
    for (int i = 0; i < kBlobs; ++i) {
        const float turn = (ms + 512.0f * i) * 0.0003f * (i & 1 ? -1 : 1) + i * 1.25f;
        const float rise = i * 1.11f + (i & 2 ? -1 : 1) * std::cos(ms * 0.0001f + i);
        const float roll = i * -0.97f + (i & 4 ? -1 : 1) * std::cos(ms * 0.00015f + i);
        const float st = std::sin(turn), ct = std::cos(turn), sr = std::sin(rise), cr = std::cos(rise),
                    so = std::sin(roll), co = std::cos(roll);
        blobs[i] = {{cr * st, sr, cr * ct},
                    {so * sr * st + co * ct, -(cr * so), ct * so * sr - co * st},
                    std::sin(i * 5.0f + (i * 0.0001f + 0.001f) * ms) * 0.2f + 0.3f};
    }
    std::vector<Vec3> out;
    out.reserve(sphere.size());
    for (const Vec3& base : sphere) {
        Vec3 p = base * 0.5f;
        for (const Blob& blob : blobs) {
            const float near = dot(blob.towards, base);
            if (near <= 0.6f) continue;
            const float push = (near - 0.6f) * 2.5f * (near - 0.6f) * 2.5f;
            p = p + blob.towards * (push * blob.strength) +
                blob.aside * (push * 0.075f * std::sin(push * 7.0f + ms * 0.004f));
        }
        out.push_back(p * kBallSize);
    }
    return out;
}

// Midpoint displacement: the middle of each stretch steps aside, up to an eighth of the stretch's length.
void jag(std::array<Vec3, kBoltPoints>& points, int from, int to, Random& random) {
    const int n = to - from, half = n >> 1;
    if (half == 0) return;
    const Vec3 along = points[to] - points[from];
    const Vec3 first = unit(cross(along, std::abs(along.z) < std::abs(along.x) ? Vec3{0, 0, 1} : Vec3{1, 0, 0}));
    const Vec3 second = unit(cross(along, first));
    float r[6];
    for (float& v : r) v = random.next(0x7FFF) / 32767.0f - 0.5f;
    const float size = std::sqrt(dot(along, along)) * 0.25f;
    const Vec3 aside{r[0] * first.x + r[3] * second.x, r[1] * first.y + r[4] * second.y,
                     r[2] * first.z + r[5] * second.z};
    points[from + half] = points[from] + along * (static_cast<float>(half) / n) + aside * size;
    jag(points, from, from + half, random);
    jag(points, from + half, to, random);
}

// A square that faces the camera. middle: in view coordinates (right, down, forward).
// u, v, part: the corner and the size of the picture's part on it.
void sprite(const Vec3& middle, float half, const std::array<float, 3>& colour, const Image* picture,
            std::vector<Triangle>& out, float u = 0, float v = 0, float part = 1) {
    ViewCorner c[4];
    for (int i = 0; i < 4; ++i) {
        const int x = i == 2 || i == 3, y = i == 1 || i == 2;
        c[i] = {{middle.x + (x ? half : -half), middle.y + (y ? half : -half), middle.z},
                u + static_cast<float>(x) * part,
                v + static_cast<float>(y) * part,
                colour};
    }
    clip_and_project({c[0], c[1], c[2]}, picture, out, true);
    clip_and_project({c[0], c[2], c[3]}, picture, out, true);
}

}  // namespace

void Effects::Swing::step(Random& random) {
    const float before = speed;
    speed += pull;
    const bool falling = speed <= 0;
    // Brakes in time: once the way left is too short to stop in, the pull turns around.
    const float left = std::max(falling ? value : 1 - value, 0.0f), size = std::abs(pull), fast = std::abs(speed);
    bool brake = left <= 0;
    if (size <= fast) {
        const float steps = std::round(fast / size);
        brake = (2 * fast - (steps + 1) * size) * steps >= 2 * left;
    }
    if (brake) {
        pull = falling ? size : -size;
        speed += pull;
    }
    value += speed;
    if ((before < 0 && speed > 0) || (before > 0 && speed < 0))
        pull = (pull > 0 ? 1.0f : -1.0f) * (random.next(7) + 1) * 8.9974e-5f;
}

Effects::Effects(const std::string& data, std::map<std::string, Image>& textures, std::vector<Vec3> collectors,
                 std::vector<Vec3> nodes)
    : collectors_(std::move(collectors)), nodes_(std::move(nodes)) {
    plasma_ = &load_texture(textures, data, data, "eplasma.tga");
    shine_ = &load_glow(textures, data, data, "eplasmaenvmap.tga");
    bolt_ = &load_glow(textures, data, data, "litebolt.tga");
    spark_ = &load_glow(textures, data, data + "specialfx/", "glowbright.tga");
    dot_ = &load_glow(textures, data, data, "border.tga");
    ring_light_ = &load_glow(textures, data, data, "whiteglow.tga");
    digits_ = &load_glow(textures, data, data + "papalmagnet/", "numbers.tga");
    flame_ = &load_glow(textures, data, data + "specialfx/", "cloudcircular.tga");
    glow_ = &load_glow(textures, data, data, "glow.tga");

    // An icosahedron with its poles on z, every face cut into four, twice.
    const float height = 1 / std::sqrt(5.0f), radius = 2 * height;
    sphere_.push_back({0, 0, 1});
    for (int i = 0; i < 5; ++i)
        sphere_.push_back({radius * std::cos(i * kPi * 0.4f), radius * std::sin(i * kPi * 0.4f), height});
    for (int i = 0; i < 6; ++i) sphere_.push_back(sphere_[i] * -1);
    // 0 and 6 are the poles, 1 to 5 the upper ring, 7 to 11 their opposites.
    for (int i = 0; i < 5; ++i) {
        const int a = 1 + i, b = 1 + (i + 1) % 5, under = 7 + (i + 3) % 5, before = 7 + (i + 2) % 5;
        faces_.push_back({0, a, b});
        faces_.push_back({6, under, before});
        faces_.push_back({a, under, b});
        faces_.push_back({under, a, before});
    }
    for (int level = 0; level < 2; ++level) {
        std::map<std::pair<int, int>, int> middles;
        const auto middle = [&](int a, int b) {
            const auto [it, added] = middles.emplace(std::minmax(a, b), static_cast<int>(sphere_.size()));
            if (added) sphere_.push_back(unit(sphere_[a] + sphere_[b]));
            return it->second;
        };
        std::vector<std::array<int, 3>> cut;
        for (const auto& [a, b, c] : faces_) {
            const int ab = middle(a, b), bc = middle(b, c), ca = middle(c, a);
            cut.insert(cut.end(), {{a, ab, ca}, {b, bc, ab}, {c, ca, bc}, {ab, bc, ca}});
        }
        faces_ = std::move(cut);
    }
    // All wound the same way: the corners' cross product points outwards.
    for (auto& f : faces_) {
        const Vec3 &a = sphere_[f[0]], &b = sphere_[f[1]], &c = sphere_[f[2]];
        if (dot(cross(b - a, c - a), a + b + c) < 0) std::swap(f[1], f[2]);
    }
}

// Seen in recordings of the original: a white pool of light under the crate with blue sparks, which turns orange and
// goes out. ponytail: size and times by eye, the code behind it is not read.
void Effects::landing(const Camera& camera, const Vec3& place, float age, std::vector<Triangle>& out) const {
    if (age < 0 || age >= kLandingSeconds) return;
    const Vec3 eye = camera.position;
    const auto seen = [&](const Vec3& p) {
        const Vec3 b = bend(p, eye.x), d{b.x, b.y - eye.y, b.z - eye.z};
        return Vec3{dot(d, camera.right()), dot(d, camera.down()), dot(d, camera.forward())};
    };
    constexpr float kHalf = 150;
    const float left = 1 - age / kLandingSeconds, late = std::clamp((age - 2.5f) / 1.5f, 0.0f, 1.0f);
    const float bright = std::min(1.0f, 2 * left);
    const std::array<float, 3> colour{bright, bright * (0.95f - 0.5f * late), bright * (0.75f - 0.7f * late)};
    ViewCorner c[4];
    for (int i = 0; i < 4; ++i) {
        const float x = i == 1 || i == 2 ? 1.0f : 0.0f, y = i >= 2 ? 1.0f : 0.0f;
        c[i] = {seen({place.x + (2 * x - 1) * kHalf, place.y + (2 * y - 1) * kHalf, place.z - 3}), x, y, colour};
    }
    clip_and_project({c[0], c[2], c[1]}, ring_light_, out, true);
    clip_and_project({c[0], c[3], c[2]}, ring_light_, out, true);
    // The sparks change ten times a second.
    if (age > 2) return;
    Random random{static_cast<uint32_t>(age * 10) * 7919u + static_cast<uint32_t>(place.x + place.y)};
    for (int i = 0; i < 24; ++i) {
        const float turn = static_cast<float>(random.next(1023)) * 2 * kPi / 1024,
                    far = 60 + static_cast<float>(random.next(63));
        const Vec3 p{place.x + far * std::cos(turn), place.y + far * std::sin(turn), place.z - random.next(127)};
        const float shine = (1 - age / 2) * random.next(255) / 255.0f;
        sprite(seen(p), 6 + static_cast<float>(random.next(15)), {0.3f * shine, 0.7f * shine, shine}, spark_, out);
    }
}

// The exe, 0x6AE570: the numbers of its table at 0x753B64.
void Effects::number(const Camera& camera, const Vec3& place, int amount, float age, std::vector<Triangle>& out) const {
    const Vec3 eye = camera.position, b = bend({place.x, place.y, place.z - 256 - 50 * age}, eye.x);
    const Vec3 d{b.x, b.y - eye.y, b.z - eye.z};
    const float shine = 1 - 0.2f * age - (d.x * d.x + d.y * d.y) * 2e-8f, half = 32 + 12 * age;
    if (age < 0 || shine <= 0) return;
    const std::array<float, 3> colour{shine, amount < 0 ? 0 : shine, 0};
    // The energy sign, then the digits; the picture has four times four cells.
    std::vector<int> cells{15};
    for (const char c : std::to_string(std::abs(amount))) cells.push_back(c - '0');
    Vec3 at{dot(d, camera.right()), dot(d, camera.down()), dot(d, camera.forward())};
    const float step = 1.2f * half;
    at.x -= step * static_cast<float>(cells.size() - 1) / 2;
    for (const int cell : cells) {
        const int column = cell % 4, row = cell / 4;
        sprite(at, half, colour, digits_, out, static_cast<float>(column) / 4, static_cast<float>(row) / 4, 0.25f);
        at.x += step;
    }
}

// The exe, 0x61C15C and 0x648EA0: three cones on top of each other, each breathing and turning on its own, and from
// half the glow on a light at the end.
void Effects::flame(const Camera& camera, const Vec3& from, const Vec3& axis, float glow, double round,
                    std::vector<Triangle>& out) const {
    if (glow <= 0) return;
    constexpr int kSides = 16;
    const Vec3 eye = camera.position;
    const auto seen = [&](const Vec3& p) {
        const Vec3 b = bend(p, eye.x), d{b.x, b.y - eye.y, b.z - eye.z};
        return Vec3{dot(d, camera.right()), dot(d, camera.down()), dot(d, camera.forward())};
    };
    const Vec3 first = unit(cross(axis, std::abs(axis.z) < std::abs(axis.x) ? Vec3{0, 0, 1} : Vec3{1, 0, 0}));
    const Vec3 second = unit(cross(axis, first));
    const std::array<float, 3> colour{glow * 31 / 255, glow * 127 / 255, 0};
    for (int layer = 0; layer < 3; ++layer) {
        // Angles in 2048ths of a turn; the clock is cut to one round of the slowest of them.
        const auto angle = [&](double speed) {
            return static_cast<float>(std::fmod(round * speed + layer * 256, 2048) * kPi / 1024);
        };
        const float wide = 100 + 50 * std::sin(angle(8)), turned = angle(16);
        const float part = (0.75f + 0.25f * std::sin(angle(4))) * glow * 0.49f;
        ViewCorner last[2], now[2];
        for (int i = 0; i <= kSides; ++i) {
            const float a = static_cast<float>(i) * 2 * kPi / kSides, c = std::cos(a), s = std::sin(a);
            const Vec3 aside = first * c + second * s;
            now[0] = {seen(from + aside * 20), 0.5f, 0.5f, colour};
            now[1] = {seen(from + axis + aside * wide), 0.5f + part * std::cos(a + turned),
                      0.5f + part * std::sin(a + turned), colour};
            if (i) {
                // Seen from inside and outside.
                for (const bool back : {false, true}) {
                    clip_and_project({last[0], back ? last[1] : now[1], back ? now[1] : last[1]}, flame_, out, true);
                    clip_and_project({last[0], back ? now[1] : now[0], back ? now[0] : now[1]}, flame_, out, true);
                }
            }
            last[0] = now[0], last[1] = now[1];
        }
    }
    if (glow <= 0.5f) return;
    const float bright = 2 * glow - 1;
    sprite(seen(from + axis), 36, {bright * 63 / 255, bright, 0}, glow_, out);
}

// The exe, 0x60A280: every round of the flight leaves a big spark and seven small ones, which fly apart and fade.
void Effects::shot(const Camera& camera, const Vec3& from, const Vec3& collector, float age,
                   std::vector<Triangle>& out) const {
    if (age < 0 || age >= kShotRounds + kShotTrail) return;
    const Vec3 eye = camera.position;
    const Vec3 way = Vec3{collector.x, collector.y, collector.z - kBallHeight} - from;
    for (int step = 0; step < static_cast<int>(kShotRounds) && static_cast<float>(step) <= age; ++step) {
        const float old = age - static_cast<float>(step);
        const Vec3 at = from + way * (static_cast<float>(step) / kShotRounds);
        Random random{static_cast<uint32_t>(step) * 7919u + static_cast<uint32_t>(std::abs(from.x + from.y))};
        for (int i = 0; i < 8; ++i) {
            const auto fly = [&] { return (static_cast<float>(random.next(0x7FFF)) / 16384.0f - 1) * 40 * old; };
            const Vec3 off = i ? Vec3{fly(), fly(), fly()} : Vec3{};
            const float left = 1 - old / (i ? 6 : kShotTrail);
            if (left <= 0) continue;
            const Vec3 b = bend(at + off, eye.x), d{b.x, b.y - eye.y, b.z - eye.z};
            const std::array<float, 3> colour =
                i ? std::array<float, 3>{0, left, 0} : std::array<float, 3>{0.5f * left, left, 0.5f * left};
            sprite({dot(d, camera.right()), dot(d, camera.down()), dot(d, camera.forward())}, i ? 25.0f : 45.0f, colour,
                   glow_, out);
        }
    }
}

void Effects::add(const Camera& camera, double seconds, std::vector<Triangle>& out) const {
    const Vec3 right = camera.right(), down = camera.down(), forward = camera.forward(), eye = camera.position;
    const auto in_view = [&](const Vec3& d) { return Vec3{dot(d, right), dot(d, down), dot(d, forward)}; };
    // A point of the station, bent around the ring, from the camera.
    const auto placed = [&](const Vec3& p) {
        const Vec3 b = bend(p, eye.x);
        return Vec3{b.x, b.y - eye.y, b.z - eye.z};
    };
    // The ball and its bolts keep the original's axes whatever their place on the ring.
    const float angle = -eye.x / kRingRadius, c = std::cos(angle), s = std::sin(angle);
    const auto turned = [&](const Vec3& p) { return Vec3{p.x * c + p.z * s, p.y, p.z * c - p.x * s}; };

    const double time = std::max(seconds, 0.0);
    const int64_t frame = static_cast<int64_t>(time * kFramesPerSecond);

    if (!collectors_.empty()) {
        const std::vector<Vec3> ball = swell(sphere_, static_cast<float>(time * 1000 - 90000));
        std::vector<Vec3> shape, normals(ball.size());
        shape.reserve(ball.size());
        for (const Vec3& p : ball) shape.push_back(station_axes(p));
        for (const auto& [a, b, d] : faces_) {
            const Vec3 n = unit(cross(station_axes(ball[b] - ball[a]), station_axes(ball[d] - ball[a])));
            for (const int i : {a, b, d}) normals[i] = normals[i] + n;
        }
        // The first pass colours the picture by the way the surface faces, the second lays a shine over it.
        std::vector<ViewCorner> solid(ball.size()), shine(ball.size());

        for (size_t k = 0; k < collectors_.size(); ++k) {
            const Vec3 middle = placed({collectors_[k].x, collectors_[k].y, collectors_[k].z - kBallHeight});
            for (size_t i = 0; i < shape.size(); ++i) {
                const Vec3 p = in_view(middle + turned(shape[i])), n = in_view(turned(unit(normals[i])));
                const auto limit = [](float v) { return std::clamp(v, 0.0f, 1.0f); };
                solid[i] = {p,
                            sphere_[i].x,
                            sphere_[i].y,
                            {limit(n.z + n.x), limit(0.25f * n.y + n.z - n.x), limit(n.y - 0.3f * n.z)}};
                shine[i] = {p, (n.x + 1) / 2, (n.y + 1) / 2, {1, 1, 1}};
            }
            for (const auto& [a, b, d] : faces_) clip_and_project({solid[a], solid[b], solid[d]}, plasma_, out, false);
            for (const auto& [a, b, d] : faces_) clip_and_project({shine[a], shine[b], shine[d]}, shine_, out, true);

            for (size_t i = 0; i < ball.size(); i += kBoltEvery) {
                const float x = i & 1 ? -kPost : kPost, z = i & 2 ? -kPost : kPost;
                const Vec3 v = ball[i], gap{v.x - x, v.y * 0.3f, v.z - z};
                if (dot(gap, gap) >= kReach * kReach) continue;
                Random random{static_cast<uint32_t>(frame * 162 + static_cast<int64_t>(i + k * ball.size()))};
                std::array<Vec3, kBoltPoints> points;
                points.front() = middle + turned(shape[i]);
                points.back() = middle + turned(station_axes({x, 0, z}));
                jag(points, 0, kBoltPoints - 1, random);
                for (Vec3& p : points) p = in_view(p);

                const float start = random.next(1023) / 4096.0f;
                ViewCorner edge[2][2];
                for (int j = 0; j < kBoltPoints; ++j) {
                    const Vec3 ahead = points[std::min(j + 1, kBoltPoints - 1)] - points[std::max(j - 1, 0)];
                    const Vec3 side = unit({-ahead.y, ahead.x, 0}) * kBoltHalfWidth;
                    ViewCorner* now = edge[j % 2];
                    const float u = start + 0.1f * j;
                    now[0] = {points[j] - side, u, 0.75f, {1, 1, 1}};
                    now[1] = {points[j] + side, u, 1.0f, {1, 1, 1}};
                    if (j == 0) continue;
                    const ViewCorner* last = edge[(j - 1) % 2];
                    clip_and_project({last[0], last[1], now[1]}, bolt_, out, true);
                    clip_and_project({last[0], now[1], now[0]}, bolt_, out, true);
                }
                for (const Vec3& p : points) {
                    const float half = random.next(1023) / 1024.0f * kBoltHalfWidth * 3;
                    sprite(p, half, {0, 0xAF / 255.0f, 1}, random.next(1) ? dot_ : spark_, out);
                }
            }
        }
    }

    if (nodes_.empty()) return;
    if (frame < ring_.frames) ring_ = {};
    for (; ring_.frames < frame; ++ring_.frames)
        for (int i = 0; i < kRingAdvance; ++i) {
            ring_.along.step(ring_.random);
            ring_.up.step(ring_.random);
        }
    for (const Vec3& node : nodes_) {
        Ring trail = ring_;
        for (int i = 0; i < kRingDots; ++i) {
            trail.along.step(trail.random);
            trail.up.step(trail.random);
            const Vec3 p{node.x + (trail.along.value - 0.5f) * kRingAlong, node.y,
                         node.z + (trail.up.value - 0.5f) * kRingTall - kRingHeight};
            sprite(in_view(placed(p)), kRingHalfDot,
                   {(0x40 - (i >> 2)) / 255.0f, (0x80 - (i >> 1)) / 255.0f, 0xC0 / 255.0f}, dot_, out);
        }
    }
}

}  // namespace startopia
