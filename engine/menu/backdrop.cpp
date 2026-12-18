#include "menu/backdrop.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "formats/dds.h"
#include "formats/ssm.h"
#include "formats/tga.h"
#include "gfx/raster.h"

namespace startopia {
namespace {

constexpr uint32_t kPoseFrame = 159;  // first frame of the take "fullscreenpanel"
// Extent of the flat screen in that pose: left, right, bottom, top in model units (x, z).
constexpr float kLeft = -63.14f, kRight = 66.43f, kBottom = -94.49f, kTop = 7.91f;

struct Affine {
    float m[3][4];  // rows; the last column is the translation
    Vec3 point(const Vec3& p) const {
        return {m[0][0] * p.x + m[0][1] * p.y + m[0][2] * p.z + m[0][3],
                m[1][0] * p.x + m[1][1] * p.y + m[1][2] * p.z + m[1][3],
                m[2][0] * p.x + m[2][1] * p.y + m[2][2] * p.z + m[2][3]};
    }
    Vec3 direction(const Vec3& d) const {
        const Vec3 a = point(d), o = point({});
        const Vec3 v{a.x - o.x, a.y - o.y, a.z - o.z};
        const float length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
        return length > 0 ? Vec3{v.x / length, v.y / length, v.z / length} : v;
    }
};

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

// Per joint: bind pose to the pose of the frame (key times inverse of the joint matrix).
std::vector<Affine> pose(const Animation& a, uint32_t frame) {
    if (frame >= a.frames) throw std::runtime_error("the model has no such frame");
    std::vector<Affine> out;
    out.reserve(a.joints.size());
    for (size_t j = 0; j < a.joints.size(); ++j)
        out.push_back(
            multiply(affine(&a.keys[(frame * a.joints.size() + j) * 15]), inverse(affine(a.joints[j].matrix.data()))));
    return out;
}

// The mesh with the screens and, of its several screens, the joint that holds the one in front.
struct Front {
    const Mesh& mesh;
    int joint;
};

Front front_screen(const Model& model, const std::vector<Affine>*& joints, std::vector<Affine>& storage) {
    for (const Mesh& mesh : model.meshes) {
        for (const Submesh& s : mesh.submeshes) {
            if (s.texture != "screen.tga" || mesh.animation.joints.empty()) continue;
            storage = pose(mesh.animation, kPoseFrame);
            joints = &storage;
            for (const Vertex& v : s.vertices) {
                const Weight& w = mesh.animation.weights[v.point].at(0);
                const Vec3 p = storage[w.joint].point(mesh.points[v.point]);
                if (std::abs(p.x - (kLeft + kRight) / 2) < 70 && p.z > -100 && p.z < 10 && p.y < -100)
                    return {mesh, w.joint};
            }
        }
    }
    throw std::runtime_error("the avatar model has no screen in front");
}

void draw_frame(const std::string& dir, const Glass& glass, Image& target) {
    const Model model = load_ssm(read_file(dir + "avatar.SSM"));
    std::vector<Affine> posed;
    const std::vector<Affine>* found = nullptr;
    const Front front = front_screen(model, found, posed);
    const Mesh& mesh = front.mesh;
    const std::vector<Affine>& joints = *found;
    Image white(1, 1);
    white.px[0] = 0xFFFFFFFFu;
    const Image reflection = decode_dds(read_file(dir + "reflection.tga.ddt"));
    Raster raster(target);
    for (const Submesh& s : mesh.submeshes) {
        const bool screen = s.texture == "screen.tga";
        if (!screen && s.texture != "screensurroundnarm.tga") continue;
        const Image texture = screen ? white : decode_dds(read_file(dir + s.texture + ".ddt"));
        std::vector<RasterVertex> vertices(s.vertices.size());
        std::vector<bool> used(s.vertices.size());
        for (size_t i = 0; i < s.vertices.size(); ++i) {
            const Vertex& in = s.vertices[i];
            Vec3 p{}, n{};
            for (const Weight& w : mesh.animation.weights[in.point]) {
                const Vec3 q = joints[w.joint].point(mesh.points[in.point]), d = joints[w.joint].direction(in.normal);
                p = {p.x + q.x * w.weight, p.y + q.y * w.weight, p.z + q.z * w.weight};
                n = {n.x + d.x * w.weight, n.y + d.y * w.weight, n.z + d.z * w.weight};
            }
            // The same model carries further screens and their arms; only the front frame counts.
            used[i] = mesh.animation.weights[in.point].at(0).joint == front.joint;
            RasterVertex& out = vertices[i];
            out.x = glass.x + (p.x - kLeft) * glass.w / (kRight - kLeft);
            out.y = glass.y + (kTop - p.z) * glass.h / (kTop - kBottom);
            out.depth = p.y;
            out.u = in.u;
            out.v = in.v;
            out.ru = 0.5f + n.x * 0.45f;
            out.rv = 0.5f - n.z * 0.45f;
            // Set by eye against the original: dim, a bluish light from above and a faint warm one from below.
            const float up = std::max(0.0f, n.z), down_facing = std::max(0.0f, -n.z);
            const float colour[3] = {0.2f + 0.5f * up + 0.3f * down_facing, 0.2f + 0.45f * up + 0.2f * down_facing,
                                     0.28f + 0.75f * up + 0.05f * down_facing};
            // The glass: dark, with a blue shine that grows towards the lower edge (colours of the original).
            const float down = std::min(1.0f, std::max(0.0f, (kTop - p.z) / (kTop - kBottom)));
            const float glass_colour[3] = {13 + 5 * down * down, 13 + 6 * down * down, 14 + 18 * down * down};
            for (int c = 0; c < 3; ++c) out.light[c] = screen ? glass_colour[c] / 255 : colour[c];
        }
        for (const Face& f : s.faces) {
            if (!used[f.vertex[0]] || !used[f.vertex[1]] || !used[f.vertex[2]]) continue;
            const RasterVertex v[3] = {vertices[f.vertex[0]], vertices[f.vertex[1]], vertices[f.vertex[2]]};
            raster.triangle(v, texture, screen ? nullptr : &reflection, 0.15f);
        }
    }
}

}  // namespace

Image render_backdrop(const std::string& game_dir, const Glass& glass) {
    // ponytail: the original has a sky and the station behind, drawn in 3D; here the still picture of the nebula.
    const Image sky = decode_tga(read_file(game_dir + "/data/Screens/backdrop.tga"));
    Image out(640, 480);
    for (int y = 0; y < out.h; ++y)
        for (int x = 0; x < out.w; ++x) out.at(x, y) = sky.at(x * sky.w / out.w, y * sky.h / out.h) | 0xFF000000u;
    draw_frame(game_dir + "/data/Avatar/", glass, out);
    return out;
}

}  // namespace startopia
