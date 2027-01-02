#include "world/effects.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

#include "core/bytes.h"
#include "formats/tga.h"
#include "world/mission.h"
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
            std::vector<Triangle>& out, float u = 0, float v = 0, float part = 1, float part_v = 1) {
    ViewCorner c[4];
    for (int i = 0; i < 4; ++i) {
        const int x = i == 2 || i == 3, y = i == 1 || i == 2;
        c[i] = {{middle.x + (x ? half : -half), middle.y + (y ? half : -half), middle.z},
                u + static_cast<float>(x) * part,
                v + static_cast<float>(y) * part_v,
                colour};
    }
    clip_and_project({c[0], c[1], c[2]}, picture, out, true);
    clip_and_project({c[0], c[2], c[3]}, picture, out, true);
}

// From a place to the camera, the short way round the ring.
Vec3 towards_eye(const Camera& camera, const Vec3& at) {
    return Vec3{beside(camera.position.x, at.x), camera.position.y, camera.position.z} - at;
}

// A point of the grid in view coordinates.
Vec3 seen_from(const Camera& camera, const Vec3& p) {
    const Vec3 eye = camera.position, b = bend(p, eye.x), d{b.x, b.y - eye.y, b.z - eye.z};
    return {dot(d, camera.right()), dot(d, camera.down()), dot(d, camera.forward())};
}

// The colours of the sparks under a crate, as 0xRRGGBB (the exe, 0x609460). With an angle of 2048ths: a blue that
// swells and fades, from three quarters of the turn on yellow.
uint32_t swelling(int angle) {
    const auto x = static_cast<uint32_t>(std::lround(std::sin(static_cast<float>(angle) * kPi / 1024) * 65536));
    return ((x * 0xEF & 0xFFFF00FF) | x) >> 8 | (x * 0xAF & 0xFFFF0000);
}

std::array<int, 3> channels(uint32_t colour) {
    return {static_cast<int>(colour >> 16 & 255), static_cast<int>(colour >> 8 & 255), static_cast<int>(colour & 255)};
}

// The big sparks of the ring from birth to end, a colour for each of their rounds: yellow, then darker towards orange,
// at last out within six rounds.
constexpr int kSparkRounds = 20;
std::array<std::array<int, 3>, kSparkRounds + 1> spark_colours() {
    std::array<std::array<int, 3>, kSparkRounds + 1> out{};
    uint32_t colour = 0;
    int fade = 0;
    for (int left = kSparkRounds; left > 0; --left) {
        if (left >= 15) {
            colour = swelling((80 - left) * 25);
        } else if (left >= 6 && colour & 1) {
            colour -= 0x0C1014;  // the borrow goes over into the next channel, as in the original
        } else {
            std::array<int, 3> c = channels(colour);
            if (left < 6 && !fade) fade = std::max(1, std::max({c[0], c[1], c[2]}) / 6);
            const std::array<int, 3> less =
                left < 6 ? std::array<int, 3>{fade, fade, fade} : std::array<int, 3>{3, 4, 5};
            for (size_t i = 0; i < c.size(); ++i) c[i] = std::max(0, c[i] - less[i]);
            colour = static_cast<uint32_t>(c[0] << 16 | c[1] << 8 | c[2]);
        }
        out[static_cast<size_t>(kSparkRounds - left)] = channels(colour);
    }
    return out;
}

// What leaves a bar's counter, three a round (the exe, 0x608E30 and 0x609190 alike): up, a little to one side, and
// faster and faster along the ring. Each lives so many rounds and grows by `growth` a round; look(random, age) gives
// its colour. assumption: the original's particle size is the width, and a round is its step.
template <class Look>
void rise_from_counter(const Camera& camera, const Vec3& mouth, float round, int rounds, float growth, const Look& look,
                       const Image* picture, std::vector<Triangle>& out) {
    constexpr int kBorn = 3;
    constexpr float kRadian = kPi / 1024;  // of the angle's 2048 units a turn
    const int now = static_cast<int>(round);
    for (int born = std::max(0, now - rounds + 1); born <= now; ++born) {
        const float age = round - static_cast<float>(born);
        Random random{static_cast<uint32_t>(born) * 2654435761u + static_cast<uint32_t>(mouth.x + mouth.y)};
        for (int i = 0; i < kBorn; ++i) {
            const std::array<float, 3> colour = look(random, age);
            // As the original has them: x along the ring, then up (negative) and across.
            float vx = static_cast<float>(-4 - random.next(7)), up = static_cast<float>(-16 - random.next(7));
            const float tip = static_cast<float>(random.next(127) - 63) * kRadian,
                        lean = static_cast<float>(random.next(127) - 63) * kRadian;
            const float turned = up * std::sin(tip) + vx * std::cos(tip);
            up = up * std::cos(tip) - vx * std::sin(tip), vx = turned;
            const float across = -up * std::sin(lean);
            up *= std::cos(lean);
            if (colour == std::array<float, 3>{}) continue;
            const float steps = age + 0.5f, drift = age * std::max(0.0f, age - 1);
            sprite(seen_from(camera, {mouth.x + vx * steps - drift, mouth.y + across * steps, mouth.z + up * steps}),
                   12.5f * std::pow(growth, age), colour, picture, out);
        }
    }
}

// The exe, 0x609190: born in a pale blue, then every ninth colour of the game's palette of flames, 256 colours of three
// bytes from white over yellow and red to black.
template <size_t Rounds>
std::array<std::array<float, 3>, Rounds> counter_spark_colours(const std::string& path) {
    constexpr size_t kColours = 256, kStep = 9;
    static_assert(Rounds * kStep < kColours);
    const Bytes palette = read_file(path);
    if (palette.size() < kColours * 3) throw std::runtime_error(path + ": too short for a palette");
    std::array<std::array<float, 3>, Rounds> out{{{127 / 255.0f, 1, 1}}};
    for (size_t lived = 1; lived < Rounds; ++lived)
        for (size_t i = 0; i < 3; ++i)
            out[lived][i] = static_cast<float>(palette[(kColours - 1 - kStep * (Rounds - lived)) * 3 + i]) / 255;
    return out;
}

}  // namespace

void draw_cone(const Camera& camera, const Cone& cone, const std::array<float, 3>& colour, const Image* picture,
               std::vector<Triangle>& out, const std::array<float, 3>* wide_colour) {
    const Vec3 &from = cone.from, &axis = cone.axis;
    const Vec3 first = unit(cross(axis, std::abs(axis.z) < std::abs(axis.x) ? Vec3{0, 0, 1} : Vec3{1, 0, 0}));
    const Vec3 second = unit(cross(axis, first));
    ViewCorner last[2], now[2];
    for (int i = 0; i <= cone.sides; ++i) {
        const float a = static_cast<float>(i) * 2 * kPi / static_cast<float>(cone.sides);
        const Vec3 aside = first * std::cos(a) + second * std::sin(a);
        now[0] = {seen_from(camera, from + aside * cone.narrow), 0.5f, 0.5f, colour};
        now[1] = {seen_from(camera, from + axis + aside * cone.wide), 0.5f + cone.part * std::cos(a + cone.turned),
                  0.5f + cone.part * std::sin(a + cone.turned), wide_colour ? *wide_colour : colour};
        if (i) {
            for (const bool back : {false, true}) {
                clip_and_project({last[0], back ? last[1] : now[1], back ? now[1] : last[1]}, picture, out, true);
                clip_and_project({last[0], back ? now[1] : now[0], back ? now[0] : now[1]}, picture, out, true);
            }
        }
        last[0] = now[0], last[1] = now[1];
    }
}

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
    beams_ = &load_glow(textures, data, data + "specialfx/weapons/", "bolts.tga");
    spark_ = &load_glow(textures, data, data + "specialfx/", "glowbright.tga");
    dot_ = &load_glow(textures, data, data, "border.tga");
    digits_ = &load_glow(textures, data, data + "papalmagnet/", "numbers.tga");
    flame_ = &load_glow(textures, data, data + "specialfx/", "cloudcircular.tga");
    scan_ = &load_glow(textures, data, data + "specialfx/", "circular.tga");
    glow_ = &load_glow(textures, data, data, "glow.tga");
    clouds_ = &load_glow(textures, data, data, "clouds.tga");
    screen_ = &load_glow(textures, data, data + "specialfx/", "holoscreen.tga");
    field_ = &load_glow(textures, data, data + "prison/", "field01.tga");
    haze_ = &load_glow(textures, data, data + "prison/", "field02.tga");
    hum_ = &load_glow(textures, data, data + "prison/", "field03.tga");
    blast_ = &load_glow(textures, data, data + "explosion/", "explosion.tga");
    letters_ = &load_glow(textures, data, data + "specialfx/", "sillyfont.tga");
    Image letters = decode_tga(read_file(data + "JohnTestFont1.tga"));
    font_ = Font(letters, 12);
    // Added to the picture, the letters' shapes have to be in their colour.
    for (uint32_t& p : letters.px) {
        const uint32_t a = p >> 24;
        p = ((p >> 16 & 255) * a / 255 << 16) | ((p >> 8 & 255) * a / 255 << 8) | ((p & 255) * a / 255);
    }
    words_ = &(textures["font:add"] = std::move(letters));
    // The player wears the wings, the others the next corporations' logos (assumed for the second and third).
    constexpr std::array<const char*, 4> kLogos = {"32yegdalogo", "32midaslogo", "32vaalorlogo", "32Rlogo"};
    for (size_t i = 0; i < kLogos.size(); ++i) {
        const std::string name = std::string(kLogos[i]) + ".tga";
        Image logo = load_texture(textures, data, data + "papalmagnet/corplogos/", name);
        logo.smaller.clear();
        // Laid over the picture by its alpha, the colour has to be weighted with it.
        for (uint32_t& p : logo.px) {
            const uint32_t a = p >> 24;
            p = a << 24 | ((p >> 16 & 255) * a / 255 << 16) | ((p >> 8 & 255) * a / 255 << 8) | ((p & 255) * a / 255);
        }
        logos_[i] = &(textures["logo:" + name] = std::move(logo));
    }
    Image& white = textures["white:add"] = Image(1, 1);
    white.at(0, 0) = 0x00FFFFFFu;
    white_ = &white;
    Image& solid = textures["white:solid"] = Image(1, 1);
    solid.at(0, 0) = 0xFFFFFFFFu;
    solid_ = &solid;
    smoke_ = &load_glow(textures, data, data + "specialfx/", "steamy.tga");
    fire_ = &load_glow(textures, data, data + "specialfx/", "flameball.tga");
    glare_ = &load_glow(textures, data, data + "specialfx/", "fatglare2.tga");
    halo_ = &load_glow(textures, data, data + "specialfx/", "softhalo.tga");

    spark_colours_ = counter_spark_colours<kSparkLife>(data + "flame.pal");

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

// The exe, 0x609460: for 20 rounds four pairs of sparks a round on a ring around the crate, a big one that lasts for 20
// rounds and a bright one that flares up for five.
void Effects::landing(const Camera& camera, const Vec3& place, float age, std::vector<Triangle>& out) const {
    if (age < 0 || age >= kLandingSeconds) return;
    static constexpr int kPairs = 4, kFlareRounds = 5;
    // Three quarters of the crate's longer side, and how high the ring lies.
    constexpr float kRadius = 86, kHeight = 40;
    static const std::array<std::array<int, 3>, kSparkRounds + 1> kColours = spark_colours();
    static const std::array<std::array<int, 3>, kFlareRounds + 1> kFlare = [] {
        std::array<std::array<int, 3>, kFlareRounds + 1> flare{};
        for (int i = 0; i < kFlareRounds; ++i)
            flare[static_cast<size_t>(i)] = channels(swelling((kFlareRounds - i) * 204));
        return flare;
    }();
    // From one round to the next the colours blend.
    const auto shine = [](const auto& colours, float old) {
        const auto i = static_cast<size_t>(old);
        std::array<float, 3> mixed{};
        for (size_t c = 0; c < mixed.size(); ++c) {
            const auto now = static_cast<float>(colours[i][c]), next = static_cast<float>(colours[i + 1][c]);
            mixed[c] = (now + (next - now) * (old - static_cast<float>(i))) / 255;
        }
        return mixed;
    };
    const float rounds = age * 6;
    Random random{static_cast<uint32_t>(std::lround(place.x * 31 + place.y))};
    for (int born = 0; born < kSparkRounds && static_cast<float>(born) <= rounds; ++born) {
        const float old = rounds - static_cast<float>(born);
        int turn = random.next(2047);
        for (int i = 0; i < kPairs; ++i, turn += random.next(2047)) {
            const float a = static_cast<float>(turn) * kPi / 1024, half = 35 + static_cast<float>(random.next(15));
            const Vec3 at = seen_from(
                camera, {place.x + kRadius * std::cos(a), place.y + kRadius * std::sin(a), place.z - kHeight});
            if (old < static_cast<float>(kSparkRounds)) sprite(at, half, shine(kColours, old), glow_, out);
            if (old < static_cast<float>(kFlareRounds)) sprite(at, 2.5f * half, shine(kFlare, old), spark_, out);
        }
    }
}

// The exe, 0x636A70: eight times eight squares on a plane that turns in two ways, lifted over the crate as it opens.
void Effects::sheet(const Camera& camera, const Vec3& place, float rounds, float open, float fade,
                    std::vector<Triangle>& out) const {
    if (open <= 0 || fade >= 1) return;
    constexpr float kApart = 15, kUp = 150, kTurn = kPi / 1024;
    const float a = 40 * rounds * kTurn, b = 64 * rounds * kTurn;
    const float ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b);
    // The plane's two sides, in the original's axes.
    const Vec3 u = station_axes({ca * cb, -sb, sa * cb}), v = station_axes({ca * sb, cb, sa * sb});
    const Vec3 middle{place.x, place.y, place.z - kUp * std::sin(open * kPi / 2)};
    const float shine = 1 - fade;
    for (int i = -4; i < 4; ++i)
        for (int j = -4; j < 4; ++j) {
            const Vec3 at = middle + u * (kApart * static_cast<float>(i)) + v * (kApart * static_cast<float>(j));
            sprite(seen_from(camera, at), kApart / 2 * open, {0, shine, shine * 168 / 255}, white_, out);
        }
}

// The exe, 0x5E3530.
void Effects::treatment(const Camera& camera, const Vec3& droid, const Vec3& foot, float height, float radius,
                        float left, std::vector<Triangle>& out) const {
    if (left <= 0 || left >= 200) return;
    constexpr int kSides = 10;
    constexpr float kThin = 10, kTurn = kPi / 1024;
    const bool blue = left > 100;
    const float rest = blue ? left - 100 : left, done = 100 - rest;
    // Both halves come within nine of a hundred steps, and go again.
    const float bright = std::min({done * 31, 250.0f, rest * 31}) / 255;
    if (blue) {
        // One cone opens and closes while the other one stays wide, then that closes too.
        const float part = done / 100, late = std::max(0.0f, 2 * part - 1);
        const float first = part < 0.5f ? kThin + 100 * (1 + std::cos(2 * kPi * part)) : kThin,
                    second = kThin + 100 * (1 + std::cos(kPi * late));
        const Vec3 middle{foot.x, foot.y, foot.z - height / 2};
        const std::array<float, 3> colour{0, bright * 0.6f, 1};
        draw_cone(camera, {middle, droid - middle, first, kThin, kSides, 0.485f, rest * 90 * kTurn}, colour, flame_,
                  out);
        draw_cone(camera, {droid, middle - droid, kThin, second, kSides, 0.485f, rest * 60 * kTurn}, colour, flame_,
                  out);
        return;
    }
    const float up = height * 0.5f * (1 + std::cos(kPi * done / 100));
    const Vec3 at{foot.x, foot.y, foot.z - up};
    draw_cone(camera, {droid, at - droid, radius, 1.2f * radius, kSides, 0.45f, rest * 60 * kTurn},
              {bright, 0, bright / 8}, scan_, out);
}

// The exe, 0x61EF70 with 0x648EA0: a flat ring of circular.tga, 30 inside its radius and 20 outside, 20 above the
// floor. The original draws it with 12 to 32 sides by distance.
void Effects::ring(const Camera& camera, const RangeRing& ring, std::vector<Triangle>& out) const {
    const Vec3 from{ring.middle.x, ring.middle.y, -20};
    draw_cone(camera, {from, {0, 0, 5}, std::max(0.0f, ring.radius - 30), ring.radius + 20, 32, 0.48f, 0}, ring.colour,
              scan_, out);
}

// The exe, 0x5D1400. The cone's picture swings to and fro once in 64 rounds. ponytail: 24 sides, the original takes
// fewer from afar.
void Effects::lamp(const Camera& camera, const Vec3& at, const Vec3& towards, const std::array<float, 3>& colour,
                   int round, std::vector<Triangle>& out) const {
    constexpr float kLong = 100, kNarrow = 10, kWide = 160, kHalo = 40, kSwing = kPi / 16;
    const float turned = kSwing * std::sin(static_cast<float>(round & 63) * kPi / 32);
    draw_cone(camera, {at, towards * kLong, kNarrow, kWide, 24, 0.49f, turned}, colour, glare_, out);
    // The original halves red and green of the halo, but not blue.
    sprite(seen_from(camera, at), kHalo, {colour[0] / 2, colour[1] / 2, colour[2]}, halo_, out);
}

// The exe, 0x5DAD20 and 0x60BB80: a green cone out of the light above the analyser, letters that fall through it, and
// in its middle the name of what is looked at, on two planes that cross, decoding as the work goes on.
void Effects::analyser(const Camera& camera, const AnalyserPose& pose, std::vector<Triangle>& out) const {
    constexpr float kTop = 512, kNarrow = 73, kWide = 281;
    constexpr float kFall = 25, kSpread = 225, kLetterHalf = 8, kStepU = 7 / 64.0f, kStepV = 9 / 64.0f;
    // A font pixel is a hundredth of the name's plane, which is 390 along and 256 high (size 0.01 in the exe; that it
    // is meant this way fits what a video shows).
    constexpr float kTextHalf = 138, kTextUp = 256, kPixel = 3.9f, kPixelUp = 2.56f;
    constexpr int kTrail = 20;
    const float x = (static_cast<float>(pose.x) + 0.5f) * 256, y = (static_cast<float>(pose.y) + 0.5f) * 256;
    // Twice: in a video the cone adds twice its picture's green, and Direct3D takes no colour above 1.
    for (int twice = 0; pose.bright > 0 && twice < 2; ++twice)
        draw_cone(camera,
                  {{x, y, -kTop}, {0, 0, kTop}, kNarrow, kWide, 16, 0.49f, std::fmod(pose.round, 2048.0f) * kPi / 1024},
                  {0, pose.bright, 0}, flame_, out);

    const int now = static_cast<int>(pose.round);
    for (int born = std::max(pose.since, now - kLetterRounds + 1); born <= std::min(pose.until, now); ++born) {
        const uint32_t seed = static_cast<uint32_t>(born) * 2654435761u ^ static_cast<uint32_t>(pose.x * 131 + pose.y);
        Random random{seed}, glyphs{seed + static_cast<uint32_t>(now) * 40503u};
        random.next(1);
        glyphs.next(1);
        if (random.next(0x7FFF) % 3) continue;
        const float age = pose.round - static_cast<float>(born), green = (255 - 2 * age) / 255;
        for (int i = 0; i < 2; ++i) {
            const float r = static_cast<float>(random.next(0x7FFF)) / 32767 * kSpread,
                        a = static_cast<float>(random.next(0x7FF)) * kPi / 1024,
                        head = kTop + static_cast<float>(random.next(0x7FFF)) / 32767 * 128 - kFall * age;
            for (int k = 0; k <= std::min(static_cast<int>(age), kTrail); ++k) {
                const int shade = k ? 0x7F - 10 * (k - 1) : 255;
                if (shade <= 10) break;
                const int glyph = glyphs.next(0x7FFF) % 26, column = glyph % 9, row = glyph / 9;
                const float up = head + kFall * static_cast<float>(k);
                if (up < 0) continue;
                sprite(seen_from(camera, {x + r * std::sin(a), y + r * std::cos(a), -up}), kLetterHalf,
                       {0, green * static_cast<float>(shade) / 255, 0}, letters_, out,
                       static_cast<float>(column) * kStepU, static_cast<float>(row) * kStepV, kStepU - 1 / 128.0f,
                       kStepV - 1 / 128.0f);
            }
        }
    }

    if (pose.bright <= 0 || pose.name.empty()) return;
    // The same letters for four rounds; the further the work, the fewer are blank or wrong.
    Random random{static_cast<uint32_t>(now >> 2)};
    std::string shown = pose.name;
    float width = 0;
    for (char& c : shown) {
        const int drawn = random.next(0x1F) + static_cast<int>(pose.found * 256);
        if (drawn < 0x80)
            c = ' ';
        else if (drawn < 0xDC)
            c = static_cast<char>('A' + random.next(0x7FFF) % 26);
        const Rect* g = font_.glyph(static_cast<unsigned char>(c));
        width += static_cast<float>(g ? g->w : font_.height() / 2);
    }
    const float half = static_cast<float>(font_.height()) * kPixelUp / 2;
    for (const float side : {kTextHalf, -kTextHalf}) {
        Vec3 from{x - kTextHalf, y - side, -kTextUp}, to{x + kTextHalf, y + side, -kTextUp};
        if (seen_from(camera, from).x > seen_from(camera, to).x) std::swap(from, to);  // read from left to right
        const Vec3 along = unit(to - from);
        Vec3 at = (from + to) * 0.5f - along * (width * kPixel / 2);
        for (const char c : shown) {
            const Rect* g = font_.glyph(static_cast<unsigned char>(c));
            const Vec3 next = at + along * (static_cast<float>(g ? g->w : font_.height() / 2) * kPixel);
            if (g) {
                const float u = static_cast<float>(g->x) / words_->w, u2 = static_cast<float>(g->x + g->w) / words_->w,
                            v = static_cast<float>(g->y) / words_->h, v2 = static_cast<float>(g->y + g->h) / words_->h;
                const std::array<float, 3> colour{0, pose.bright, 0};
                const ViewCorner q[4] = {{seen_from(camera, {at.x, at.y, at.z - half}), u, v, colour},
                                         {seen_from(camera, {at.x, at.y, at.z + half}), u, v2, colour},
                                         {seen_from(camera, {next.x, next.y, next.z + half}), u2, v2, colour},
                                         {seen_from(camera, {next.x, next.y, next.z - half}), u2, v, colour}};
                clip_and_project({q[0], q[1], q[2]}, words_, out, true);
                clip_and_project({q[0], q[2], q[3]}, words_, out, true);
            }
            at = next;
        }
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
        sprite(at, half, colour, digits_, out, static_cast<float>(column) / 4, static_cast<float>(row) / 4, 0.25f,
               0.25f);
        at.x += step;
    }
}

// The exe, 0x61C15C and 0x648EA0: three cones on top of each other, each breathing and turning on its own, and from
// half the glow on a light at the end.
void Effects::flame(const Camera& camera, const Vec3& from, const Vec3& axis, float glow, double round,
                    std::vector<Triangle>& out) const {
    if (glow <= 0) return;
    const std::array<float, 3> colour{glow * 31 / 255, glow * 127 / 255, 0};
    for (int layer = 0; layer < 3; ++layer) {
        // Angles in 2048ths of a turn; the clock is cut to one round of the slowest of them.
        const auto angle = [&](double speed) {
            return static_cast<float>(std::fmod(round * speed + layer * 256, 2048) * kPi / 1024);
        };
        const float part = (0.75f + 0.25f * std::sin(angle(4))) * glow * 0.49f;
        draw_cone(camera, {from, axis, 20, 100 + 50 * std::sin(angle(8)), 16, part, angle(16)}, colour, flame_, out);
    }
    if (glow <= 0.5f) return;
    const float bright = 2 * glow - 1;
    sprite(seen_from(camera, from + axis), 36, {bright * 63 / 255, bright, 0}, glow_, out);
}

// The exe, 0x60A280: every round of the flight leaves a big spark and seven small ones, which fly apart and fade.
void Effects::shot(const Camera& camera, const Vec3& from, const Vec3& collector, float age,
                   std::vector<Triangle>& out) const {
    if (age < 0 || age >= kShotRounds + kShotTrail) return;
    const Vec3 eye = camera.position;
    const Vec3 way = Vec3{beside(collector.x, from.x), collector.y, collector.z - kBallHeight} - from;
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

// By eye after recordings of the original: white bars in a blue light that flickers. Which colours the exe gives the
// three pictures is not read, assumed.
void Effects::fence(const Camera& camera, const Vec3& from, const Vec3& to, double seconds,
                    std::vector<Triangle>& out) const {
    constexpr float kTop = 540, kBottom = 0, kBars = 0.6f;
    const auto side = [&](const Image* picture, const std::array<float, 3>& colour, float shift) {
        const ViewCorner c[4] = {{seen_from(camera, {from.x, from.y, -kTop}), shift, 0, colour},
                                 {seen_from(camera, {to.x, to.y, -kTop}), shift + 1, 0, colour},
                                 {seen_from(camera, {to.x, to.y, -kBottom}), shift + 1, kBars, colour},
                                 {seen_from(camera, {from.x, from.y, -kBottom}), shift, kBars, colour}};
        for (const auto& [i, j, k] : {std::array<int, 3>{0, 1, 2}, {0, 2, 3}, {0, 2, 1}, {0, 3, 2}})
            clip_and_project({c[i], c[j], c[k]}, picture, out, true);
    };
    const float swing = 0.8f + 0.2f * static_cast<float>(std::sin(std::fmod(seconds, 60.0) * 7 + from.x + from.y));
    const float run = static_cast<float>(std::fmod(seconds, 8.0) / 2);
    side(field_, {0.4f, 0.4f, 1}, 0);
    side(haze_, {0.2f, 0.2f, 1}, 0);
    side(hum_, {0.2f * swing, 0.2f * swing, swing}, run);
}

void Effects::ball(const Camera& camera, const Vec3& middle, float restless, std::vector<Triangle>& out) const {
    const Vec3 at = seen_from(camera, middle);
    const float red = std::min(1.0f, 2 * restless), green = std::min(1.0f, 2 - 2 * restless);
    sprite(at, 34, {red, std::max(0.05f, green), 0.05f}, spark_, out);
    sprite(at, 20, {0.8f * red, 0.8f * green, 0}, glow_, out);
    sprite({at.x, at.y - 6, at.z}, 7, {0.7f, 0.6f, 0.6f}, glow_, out);
}

// RESIDENT_LOGO_SIZE (50) is half its side.
void Effects::badge(const Camera& camera, const Vec3& middle, int side, std::vector<Triangle>& out) const {
    sprite(seen_from(camera, middle), 50, {1, 1, 1}, logos_[static_cast<size_t>(side)], out);
}

// The exe, 0x40FA00 and 0x5CFF10: a beam flies LASER_SPEED * 4 (680) units a round; the streak is its step of the
// round, 0.2 to 1 of it long and LASER_WIDTH (10) to each side, and fades in the last of its kLaserRounds. 0x5F4020:
// the picture has a strip per colour of a player, given out as the players are made: red, blue, yellow, green.
// assumption: the counter starts anew with each mission, the original's goes on through a sitting.
void Effects::laser(const Camera& camera, const Vec3& from, const Vec3& to, float age, float length, int side,
                    std::vector<Triangle>& out) const {
    constexpr float kStep = 680, kHalf = 10;
    const Vec3 way = Vec3{beside(to.x, from.x), to.y, to.z} - from;
    const float steps = std::floor(std::sqrt(dot(way, way)) / kStep) + 1;
    if (age < 0 || age >= std::min(steps, kLaserRounds)) return;
    const Vec3 tail = from + way * (age / steps);
    const Vec3 head = tail + way * (std::min(1.0f, steps - age) * length / steps);
    const float left = std::min(1.0f, kLaserRounds - age);

    const Vec3 a = seen_from(camera, tail), b = seen_from(camera, head);
    const Vec3 aside = unit({a.y - b.y, b.x - a.x, 0}) * kHalf;
    const std::array<float, 3> grey{left, left, left};
    const float v = static_cast<float>(side) * 0.25f;
    const ViewCorner c[4] = {{a - aside, 0, v, grey},
                             {a + aside, 0, v + 0.25f, grey},
                             {b + aside, 1, v + 0.25f, grey},
                             {b - aside, 1, v, grey}};
    for (const auto& [i, j, k] : {std::array<int, 3>{0, 1, 2}, {0, 2, 3}, {0, 2, 1}, {0, 3, 2}})
        clip_and_project({c[i], c[j], c[k]}, beams_, out, true);

    // The light it throws on the floor. By eye after recordings; LASER_BEAM_LIGHT_SIZE is 600.
    constexpr float kLight = 300;
    constexpr std::array<std::array<float, 3>, 4> kColours = {{{1, 0, 0}, {0, 0, 1}, {1, 1, 0}, {0, 1, 0}}};
    std::array<float, 3> colour = kColours[static_cast<size_t>(side)];
    for (float& value : colour) value *= 0.25f * left;
    const ViewCorner lit[4] = {{seen_from(camera, {head.x - kLight, head.y - kLight, -4}), 0, 0, colour},
                               {seen_from(camera, {head.x - kLight, head.y + kLight, -4}), 0, 1, colour},
                               {seen_from(camera, {head.x + kLight, head.y + kLight, -4}), 1, 1, colour},
                               {seen_from(camera, {head.x + kLight, head.y - kLight, -4}), 1, 0, colour}};
    for (const auto& [i, j, k] : {std::array<int, 3>{0, 1, 2}, {0, 2, 3}, {0, 2, 1}, {0, 3, 2}})
        clip_and_project({lit[i], lit[j], lit[k]}, glow_, out, true);
}

// The exe, 0x44F0A0 and 0x608E30: grey, darker every round.
void Effects::steam(const Camera& camera, const Vec3& mouth, float round, std::vector<Triangle>& out) const {
    static constexpr int kLongest = 19, kFade = 5;
    const auto grey = [](Random& random, float age) {
        const int first = 0x4C + random.next(15);
        const float shade = std::max(0.0f, static_cast<float>(first) - kFade * age) / 255;
        return std::array<float, 3>{shade, shade, shade};
    };
    rise_from_counter(camera, mouth, round, kLongest, 1.1f, grey, smoke_, out);
}

// The exe, 0x44F0A0 and 0x609190. assumption: the same picture as the steam, laid on in the same way.
void Effects::sparks(const Camera& camera, const Vec3& mouth, float round, std::vector<Triangle>& out) const {
    const auto glowing = [this](Random&, float age) {
        const auto lived = static_cast<size_t>(age);
        const std::array<float, 3>&now = spark_colours_[lived],
                                &next = spark_colours_[std::min(lived + 1, spark_colours_.size() - 1)];
        const float part = age - static_cast<float>(lived);
        std::array<float, 3> colour{};
        for (size_t i = 0; i < 3; ++i) colour[i] = now[i] + (next[i] - now[i]) * part;
        return colour;
    };
    rise_from_counter(camera, mouth, round, kSparkLife, 1.08f, glowing, smoke_, out);
}

// The exe, 0x411AE0 and 0x4F9110: while the leaves of a forced bulkhead start to part, four times a round one chance in
// eight of a burst at the edge of a leaf, later once a round. A spark lives 5 to 19 rounds, falls and bounces off the
// floor; its red stays full until the end nears while green and blue flicker (0x609C30). assumption: how many a burst
// has and how fast they fly.
void Effects::forced(const Camera& camera, float x, int opened, float round, std::vector<Triangle>& out) const {
    constexpr int kBurst = 12, kEarlyRounds = 18, kLongest = 20;
    constexpr float kMiddle = kSegmentCellsAcross * 256 / 2.0f, kGravity = 4;
    const int now = static_cast<int>(round);
    for (int born = now - kLongest; born <= now; ++born) {
        // Rounds since the breach; how long ago is only told while the leaves still move.
        const int since = opened < kBulkheadOpen ? opened / 16 - (now - born) : kEarlyRounds + 1;
        if (since < 0 || born < 0) continue;
        Random random{static_cast<uint32_t>(born) * 2654435761u + static_cast<uint32_t>(x)};
        for (int i = since <= kEarlyRounds ? 4 : 1; i > 0; --i) {
            if (random.next(7)) continue;
            const float leaf = static_cast<float>(std::min(opened, since * 16));
            const float y = kMiddle + (random.next(1) ? leaf : -leaf), z = -static_cast<float>(random.next(2047));
            for (int k = 0; k < kBurst; ++k) {
                const int life = 5 + random.next(15) % 15;
                const float vx = static_cast<float>(random.next(63) - 31),
                            vy = static_cast<float>(random.next(31) - 15), vz = -static_cast<float>(random.next(31));
                const float age = round - static_cast<float>(born);
                if (age >= static_cast<float>(life)) continue;
                float height = z + vz * age + kGravity / 2 * age * age;
                if (height > 0) height = -height / 2;
                const float left = static_cast<float>(life) - age;
                const float red = std::clamp(left * 64 - 255, 0.0f, 255.0f) / 255;
                const float other = static_cast<float>(static_cast<int>(left * 32) & 255) / 255 * std::min(1.0f, red);
                sprite(seen_from(camera, {x + vx * age, y + vy * age, height}), 14, {red, other, other}, glow_, out);
            }
        }
    }
}

// The exe, 0x60D520: sixteen sparks a step start within a small box, fly off level at 40 to 95 units a step while
// their way turns, are slowed and go dark within sixteen steps. The fire they make up and the light below it are as in
// recordings of the original. assumption: 24 steps a second and the pictures.
void Effects::wrath(const Camera& camera, const Vec3& ground, float height, float since, bool lit,
                    std::vector<Triangle>& out) const {
    constexpr int kBorn = 16, kLife = 16, kStepsPerRound = 4;  // a round is a sixth of a second
    const Vec3 top{ground.x, ground.y, ground.z - height};
    if (lit) {
        const std::array<float, 3> light{0.16f, 0.18f, 0.13f}, none{0, 0, 0};
        draw_cone(camera, {top, {0, 0, height}, 120, 650, 24, 0, 0}, light, white_, out, &none);
        draw_cone(camera, {ground, {0, 0, -4}, 0, 800, 24, 0, 0}, light, white_, out, &none);
    }

    const float step = since * kStepsPerRound;
    const int now = static_cast<int>(step);
    for (int born = std::max(0, now - kLife + 1); born <= now; ++born) {
        Random random{static_cast<uint32_t>(born + 1) * 2654435761u};
        const float age = step - static_cast<float>(born), left = std::max(0.0f, 1 - age / kLife);
        for (int i = 0; i < kBorn; ++i) {
            const auto about = [&](float half) { return static_cast<float>(random.next(255) - 127) / 127 * half; };
            Vec3 p{top.x + about(32), top.y + about(32), top.z + about(16)};
            const float speed = static_cast<float>(40 + 4 * random.next(15));
            const float way = static_cast<float>(random.next(2047)) * kPi / 1024;
            Vec3 v{std::cos(way) * speed, std::sin(way) * speed, about(24)};
            const float turn = static_cast<float>(45 + random.next(63)) * kPi / 1024;
            for (int k = 0; k < static_cast<int>(age); ++k) {
                p = p + v;
                v = {(v.x * std::cos(turn) - v.y * std::sin(turn)) * 0.96f,
                     (v.x * std::sin(turn) + v.y * std::cos(turn)) * 0.96f, v.z * 0.66f};
            }
            p = p + v * (age - std::floor(age));
            // White at the heart, then yellow and at last red.
            sprite(seen_from(camera, p), 90, {0.6f * left, 0.45f * left * left, 0.3f * left * left * left}, glow_, out);
        }
    }
}

// assumption: the original's picture of an explosion, growing to the reach of the bomb while it fades, over a flash.
void Effects::blast(const Camera& camera, const Vec3& place, float age, std::vector<Triangle>& out) const {
    if (age < 0 || age >= kBlastRounds) return;
    const float done = age / kBlastRounds, left = 1 - done;
    const Vec3 at = seen_from(camera, {place.x, place.y, place.z - 60});
    const float grown = std::sqrt(done);
    sprite(at, 200 + 700 * grown, {left, left, left}, blast_, out);
    sprite(at, 150 + 500 * grown, {left, 0.6f * left * left, 0.2f * left * left}, spark_, out);
    if (age < 3) sprite(at, 600, {1 - age / 3, 1 - age / 3, 0.8f - 0.8f * age / 3}, glow_, out);
}

// The exe, 0x5CA0E0: a dark rock, smoke and fire behind it and glows around it.
void Effects::meteor(const Camera& camera, const Vec3& at, float round, uint32_t seed,
                     std::vector<Triangle>& out) const {
    // METEOR_RADIUS, _SHELL_FACTOR, _TAIL_LENGTH, _TAIL_SPREAD, _TAIL_OFFSETTINESS, _BURN_LENGTH, _BURN_SPREAD.
    constexpr float kRock = 128, kShell = kRock * 1.185f, kGlare = kShell * 1.185f, kTail = 619, kTailSpread = 2.6f,
                    kBack = 0.458f, kBurn = 271, kBurnSpread = 4.4f;
    constexpr int kPuffs = 75, kSides = 16;
    // Where it comes from.
    const Vec3 back{1, -1, -1}, near = unit(towards_eye(camera, at));
    draw_cone(camera, {at, near * kRock, 0, kRock, kSides, 0, 0}, {0, 0, 0}, solid_, out);
    // The colour of a puff by its place in the tail, as 0xAARRGGBB: fire at the head, smoke behind.
    static constexpr uint32_t kColours[] = {0x00000000, 0x804b4b4b, 0xff323232, 0xff191919, 0xff000000, 0xff220e07,
                                            0xff69240c, 0xffc03100, 0xffff8b24, 0xffffd566, 0xa0ffffff};
    const auto shade = [](float index) {
        const int i = static_cast<int>(index);
        std::array<float, 3> mixed{};
        for (int c = 0; c < 3; ++c) {
            // ponytail: added to the picture by its alpha; the original lays the dark smoke over it.
            const auto part = [&](uint32_t argb) {
                return static_cast<float>(argb >> (16 - 8 * c) & 255) * static_cast<float>(argb >> 24) / (255.0f * 255);
            };
            mixed[static_cast<size_t>(c)] =
                part(kColours[i]) + (part(kColours[i + 1]) - part(kColours[i])) * (index - static_cast<float>(i));
        }
        return mixed;
    };
    Random random{seed};
    for (int i = 0; i < kPuffs; ++i) {
        Vec3 aside;
        aside.x = static_cast<float>(random.next(255) - 127), aside.y = static_cast<float>(random.next(255) - 127),
        aside.z = static_cast<float>(random.next(255) - 127);
        const int pace = random.next(3) + 3, start = random.next(0x7FFF);
        const float t = std::fmod(static_cast<float>(pace) * round + static_cast<float>(start), 1024.0f);
        const float half = static_cast<float>(20 + random.next(31));
        sprite(seen_from(camera, at + aside + back * t), half, shade(9.66f - t * 12 / 2048), smoke_, out);
    }
    const std::array<float, 3> white{1, 1, 1}, grey{0.5f, 0.5f, 0.5f}, none{0, 0, 0};
    const auto shell = [&](const Vec3& from, const Vec3& axis, float narrow, float wide, float turns,
                           const std::array<float, 3>& colour, const Image* picture) {
        const float turned = std::fmod(round * turns, 2048.0f) * kPi / 1024;
        draw_cone(camera, {from, axis, narrow, wide, kSides, 0.5f, turned}, colour, picture, out, &none);
    };
    shell(at + near * (kRock * 1.2f), near * kRock, 0, kShell, 4, white, fire_);
    const Vec3 tail = at - back * (kRock * kBack), ahead = at - back * kRock;
    shell(tail, back * kTail, kShell, kShell * kTailSpread, 16, white, fire_);
    shell(tail, back * kTail, 0, kShell, 32, white, fire_);
    shell(ahead, back * kBurn, 0, kShell * kBurnSpread, 32, white, fire_);
    shell(tail, back * kTail, kGlare * 0.5f, kGlare * kTailSpread, -16, grey, glare_);
    shell(ahead, back * kBurn, 0, kGlare * kBurnSpread * 1.5f, 0, grey, glare_);
}

// The exe, 0x5C8090 and 0x5C8670: three rings of sixteen balls of fire fly out, a spring pulls them back.
void Effects::impact(const Camera& camera, const Vec3& at, float age, uint32_t seed, std::vector<Triangle>& out) const {
    if (age < 0 || age >= kImpactRounds) return;
    constexpr int kRings = 3, kBalls = 16;
    constexpr float kStart = 512, kPull = 0.04f, kBall = 65, kDeep = 25;
    const float left = 1 - age / kImpactRounds;
    const std::array<float, 3> colour{left, left, left}, none{0, 0, 0};
    const Vec3 near = unit(towards_eye(camera, at));
    Random random{seed};
    for (int ring = 0; ring < kRings; ++ring) {
        const float up = static_cast<float>(ring) * kPi / 6;
        float turn = static_cast<float>(random.next(255)) * kPi / 1024;
        for (int i = 0; i < kBalls; ++i, turn += kPi / 8) {
            Vec3 p = Vec3{std::cos(up) * std::cos(turn), std::cos(up) * std::sin(turn), -std::sin(up)} * kStart;
            Vec3 speed = p * (static_cast<float>(127 + random.next(127)) / 256);
            for (int round = 0; round < static_cast<int>(age); ++round) p = p + speed, speed = speed - p * kPull;
            p = p + speed * (age - std::floor(age));
            // Round: the flames' picture up to its circle, dark at the rim.
            draw_cone(camera, {at + p, near * kDeep, 0, kBall, 8, 0.49f, age}, colour, fire_, out, &none);
        }
    }
}

// The exe, effect 0x11 (0x5C8090, 0x5C8260, 0x5C82F0): three rings of sixteen streaks of light that reach from balls
// flying out back to the middle. A ball's speed falls to a fifth every round. The original also lights floor and walls
// around it, ponytail: not rebuilt, the station's light is baked into the scene.
void Effects::razing(const Camera& camera, const Vec3& at, float size, float age, std::vector<Triangle>& out) const {
    if (age < 0 || age >= kRazingRounds) return;
    constexpr int kRings = 3, kBalls = 16;
    // Comes within a round and a half, goes over the second half.
    const float a = age <= 6 ? std::min(1.0f, age * 1024 / 6 / 255) : 1 - (age - 6) / 6, b = a * 2 / 3;
    const std::array<float, 3> colours[4] = {{a, a, a}, {b, a, a}, {a, a, b}, {b, b, a}};
    const float gone = (1 - std::pow(0.2f, age)) / 0.8f, turned = 16 * age * kPi / 1024;
    const auto seed = static_cast<uint32_t>(std::lround(at.x * 31 + at.y));
    Random random{seed}, hue{seed + 1};
    random.next(1);
    hue.next(1);
    for (int ring = 0; ring < kRings; ++ring) {
        const float up = static_cast<float>(ring) * kPi / 6;
        float turn = static_cast<float>(random.next(255)) * kPi / 1024;
        for (int i = 0; i < kBalls; ++i, turn += kPi / 8) {
            const Vec3 from = Vec3{std::cos(up) * std::cos(turn), std::cos(up) * std::sin(turn), -std::sin(up)} * size;
            const Vec3 ball = from * (1 + static_cast<float>(127 + random.next(127)) / 256 * gone);
            draw_cone(camera, {at + ball, ball * -1, size * 20 / 512, size * 25 / 512, 8, 0.49f, turned},
                      colours[hue.next(3)], flame_, out);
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
