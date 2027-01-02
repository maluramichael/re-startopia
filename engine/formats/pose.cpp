#include "formats/pose.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <stdexcept>

namespace startopia {
namespace {

// The files store 3x4 matrices column by column, the translation last.
Affine affine(const float* f) {
    Affine a;
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 4; ++col) a.m[row][col] = f[col * 3 + row];
    return a;
}

Affine inverse(const Affine& a) {
    Affine r{};
    const auto& m = a.m;
    const auto cofactor = [&](int row, int col) {
        const int r0 = (row + 1) % 3, r1 = (row + 2) % 3, c0 = (col + 1) % 3, c1 = (col + 2) % 3;
        return m[r0][c0] * m[r1][c1] - m[r0][c1] * m[r1][c0];
    };
    const float det = m[0][0] * cofactor(0, 0) + m[0][1] * cofactor(0, 1) + m[0][2] * cofactor(0, 2);
    if (det == 0) throw std::runtime_error("joint matrix cannot be inverted");
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 3; ++col) r.m[row][col] = cofactor(col, row) / det;
    for (int row = 0; row < 3; ++row)
        r.m[row][3] = -(r.m[row][0] * m[0][3] + r.m[row][1] * m[1][3] + r.m[row][2] * m[2][3]);
    return r;
}

Affine multiply(const Affine& a, const Affine& b) {
    Affine r{};
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 4; ++col) {
            r.m[row][col] = col == 3 ? a.m[row][3] : 0;
            for (int k = 0; k < 3; ++k) r.m[row][col] += a.m[row][k] * b.m[k][col];
        }
    }
    return r;
}

Vec3 apply(const Affine& a, const Vec3& p, float w) {
    return {a.m[0][0] * p.x + a.m[0][1] * p.y + a.m[0][2] * p.z + a.m[0][3] * w,
            a.m[1][0] * p.x + a.m[1][1] * p.y + a.m[1][2] * p.z + a.m[1][3] * w,
            a.m[2][0] * p.x + a.m[2][1] * p.y + a.m[2][2] * p.z + a.m[2][3] * w};
}

// The joints are stored with y and z pointing the other way than in the points: half a turn around x.
Affine in_point_space(Affine a) {
    const float sign[3] = {1, -1, -1};
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 3; ++col) a.m[row][col] *= sign[row] * sign[col];
        a.m[row][3] *= sign[row];
    }
    return a;
}

}  // namespace

namespace {

// Some models write "walk", others "Walk".
bool same_take(const std::string& a, const std::string& b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [](unsigned char x, unsigned char y) { return std::tolower(x) == std::tolower(y); });
}

// What else the files call a take, as far as the engine plays it: {take, name}. The exe (0x5B9790) knows a take by the
// start of its name, and the first in the file with a name for it is the one; "breathingatbar" it takes for breathing.
constexpr const char* kOtherNames[][2] = {{"breathatbar", "baridle01"},
                                          {"breathatbar", "barbreathing"},
                                          {"drink", "drinking"},
                                          {"dance", "dancexx"},
                                          {"dance", "dancing"}};

// First frame and frame after the last of a take.
void take_range(const Animation& a, const std::string& take, uint32_t& first, uint32_t& end) {
    for (size_t i = 0; i < a.takes.size(); ++i) {
        if (!same_take(a.takes[i].name, take)) continue;
        first = a.takes[i].first_frame;
        end = i + 1 < a.takes.size() ? a.takes[i + 1].first_frame : a.frames;
        if (first < end && end <= a.frames) return;
        break;
    }
    throw std::runtime_error("the model has no take " + take);
}

}  // namespace

bool has_take(const Animation& a, const std::string& take) {
    return std::any_of(a.takes.begin(), a.takes.end(), [&](const auto& t) { return same_take(t.name, take); });
}

PlayedTake played_take(const Animation& a, const std::string& wanted) {
    const auto meant = [&](const auto& take) {
        if (same_take(take.name, wanted)) return true;
        return std::any_of(std::begin(kOtherNames), std::end(kOtherNames),
                           [&](const auto& other) { return wanted == other[0] && same_take(take.name, other[1]); });
    };
    const auto found = std::find_if(a.takes.begin(), a.takes.end(), meant);
    if (found != a.takes.end()) return {found->name};
    // Who passes out at a table without a take for sleeping, the Gor, lies as it will get up (the exe, 0x450E00).
    if (wanted == "drunksleep" && has_take(a, "drunkgetup")) return {"drunkgetup", true};
    return {"", true};
}

uint32_t take_length(const Animation& a, const std::string& take) {
    uint32_t first, end;
    take_range(a, take, first, end);
    return end - first;
}

Moment take_moment(const Animation& a, const std::string& take, double frame) {
    uint32_t first, end;
    take_range(a, take, first, end);
    const double at = std::fmod(frame, static_cast<double>(end - first));
    const uint32_t step = static_cast<uint32_t>(at);
    // The last frame of the take blends back into its first.
    return {first + step, first + (step + 1) % (end - first), static_cast<float>(at - step)};
}

Moment played_moment(const Animation& a, const std::string& wanted, const Playback& how) {
    constexpr float kRound = 1 / 6.0f;  // seconds
    PlayedTake take = played_take(a, wanted);
    const bool over = take.name.empty() && how.since >= kRound;
    if (over) take = played_take(a, "Stand");
    if (take.name.empty()) return {};
    if (take.still) return take_moment(a, take.name, 0);
    const uint32_t length = take_length(a, take.name);
    double frame = how.clock * a.frame_rate;
    if (how.beat >= 0)
        frame = how.beat * length;
    else if (how.since >= 0 && !over)
        frame = std::min<double>(how.since * a.frame_rate, length - 1.0);  // rests on its last frame
    return take_moment(a, take.name, frame);
}

std::vector<Affine> pose(const Animation& a, const Moment& at) {
    if (at.from >= a.frames || at.to >= a.frames) throw std::runtime_error("the model has no such frame");
    std::vector<Affine> out;
    out.reserve(a.joints.size());
    for (size_t j = 0; j < a.joints.size(); ++j) {
        const float* from = &a.keys[(at.from * a.joints.size() + j) * 15];
        const float* to = &a.keys[(at.to * a.joints.size() + j) * 15];
        float key[12];
        for (int i = 0; i < 12; ++i) key[i] = from[i] + (to[i] - from[i]) * at.blend;
        out.push_back(in_point_space(multiply(affine(key), inverse(affine(a.joints[j].matrix.data())))));
    }
    return out;
}

void lean(const Animation& a, std::vector<Affine>& pose, const std::string& joint, float angle, float direction) {
    const auto bent = std::find_if(a.joints.begin(), a.joints.end(), [&](const Joint& j) { return j.name == joint; });
    if (bent == a.joints.end()) throw std::runtime_error("the model has no joint " + joint);
    const int root = static_cast<int>(bent - a.joints.begin());
    const std::array<float, 12>& bind = bent->matrix;
    const Vec3 foot = apply(pose[static_cast<size_t>(root)], {bind[9], -bind[10], -bind[11]}, 1);
    // Around the level axis across the direction; up is -z.
    const float x = std::cos(direction), y = -std::sin(direction), c = std::cos(angle), s = std::sin(angle);
    Affine turn{{{c + x * x * (1 - c), x * y * (1 - c), y * s, 0},
                 {x * y * (1 - c), c + y * y * (1 - c), -x * s, 0},
                 {-y * s, x * s, c, 0}}};
    const Vec3 moved = apply(turn, foot, 1);
    turn.m[0][3] = foot.x - moved.x, turn.m[1][3] = foot.y - moved.y, turn.m[2][3] = foot.z - moved.z;
    for (size_t j = 0; j < a.joints.size(); ++j) {
        int above = static_cast<int>(j);
        for (size_t steps = 0; above >= 0 && above != root && steps < a.joints.size(); ++steps)
            above = static_cast<size_t>(above) < a.joints.size() ? a.joints[static_cast<size_t>(above)].parent : -1;
        if (above == root) pose[j] = multiply(turn, pose[j]);
    }
}

Vec3 skin_point(const Mesh& mesh, const std::vector<Affine>& joints, uint32_t point) {
    Vec3 p{};
    for (const Weight& w : mesh.animation.weights[point]) {
        const Vec3 q = apply(joints[w.joint], mesh.points[point], 1);
        p = {p.x + q.x * w.weight, p.y + q.y * w.weight, p.z + q.z * w.weight};
    }
    return p;
}

Vec3 skin_normal(const Mesh& mesh, const std::vector<Affine>& joints, uint32_t point, const Vec3& normal) {
    Vec3 n{};
    for (const Weight& w : mesh.animation.weights[point]) {
        Vec3 d = apply(joints[w.joint], normal, 0);
        const float length = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        if (length > 0) d = {d.x / length, d.y / length, d.z / length};
        n = {n.x + d.x * w.weight, n.y + d.y * w.weight, n.z + d.z * w.weight};
    }
    return n;
}

}  // namespace startopia
