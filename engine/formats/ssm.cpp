#include "formats/ssm.h"

#include <algorithm>
#include <cctype>
#include <numeric>

namespace startopia {
namespace {

enum ObjectType : uint8_t { kMeshWithParent = 0, kLight = 1, kMeshAnimated = 4, kMeshRoot = 5, kEmpty = 8 };

Vec3 vec3(Reader& r) {
    Vec3 v;
    v.x = r.get<float>();
    v.y = r.get<float>();
    v.z = r.get<float>();
    return v;
}

Submesh submesh(Reader& r, size_t points) {
    Submesh s;
    // First byte: 0 = no material at all, 1 = material only, otherwise the texture file name starts here.
    const int kind = r.peek();
    if (kind == 0 || kind == 1) r.take(1);
    if (kind != 0) {
        if (kind != 1) s.texture = r.cstr();
        s.material = r.cstr();
        if (r.peek() >= 0 && std::isalnum(r.peek())) {
            s.reflection = r.cstr();
            r.take(3);
        }
        r.take(1);
        if (r.get<uint8_t>() == 1) r.take(1);
        r.take(4);
    }
    s.vertices.resize(r.count(24));
    for (Vertex& v : s.vertices) {
        v.point = r.get<uint32_t>();
        v.u = r.get<float>();
        v.v = r.get<float>();
        v.normal = vec3(r);
        if (v.point >= points) r.fail("point index out of range");
    }
    s.faces.resize(r.count(24));
    for (Face& f : s.faces) {
        for (int i = 0; i < 3; ++i) {
            const uint32_t packed = r.get<uint32_t>();
            f.vertex[i] = packed & 0xFFFFFF;
            f.flag[i] = static_cast<uint8_t>(packed >> 24);
            if (f.vertex[i] >= s.vertices.size()) r.fail("vertex index out of range");
        }
        f.normal = vec3(r);
    }
    return s;
}

constexpr float kMinimumWeight = 0.1f;

void clean_weights(std::vector<Weight>& weights) {
    weights.erase(
        std::remove_if(weights.begin() + 1, weights.end(), [](const Weight& w) { return w.weight < kMinimumWeight; }),
        weights.end());
    if (weights.front().weight < kMinimumWeight && weights.size() > 1) {
        // The original inserts each extra at the head of its list (1.01, 0x5B7490).
        weights.front() = weights.back();
        weights.pop_back();
    }
    const double sum = std::accumulate(weights.begin(), weights.end(), 0.0,
                                       [](double total, const Weight& w) { return total + w.weight; });
    if (sum == 0) return;
    for (Weight& w : weights) w.weight = static_cast<float>(w.weight / sum);
}

Animation animation(Reader& r, size_t points) {
    Animation a;
    a.joints.resize(r.count(73));
    for (Joint& j : a.joints) {
        j.name = r.cstr();
        for (float& value : j.matrix) value = r.get<float>();
        j.position = vec3(r);
        j.next = r.get<int32_t>();
        j.parent = r.get<int32_t>();
        j.child = r.get<int32_t>();
    }
    a.frames = r.count(a.joints.empty() ? 1 : a.joints.size() * 60);
    a.frame_rate = r.get<float>();
    a.keys.resize(a.frames * a.joints.size() * 15);
    if (!a.keys.empty()) std::memcpy(a.keys.data(), r.take(a.keys.size() * 4), a.keys.size() * 4);
    // Per point a list of (joint, weight) closed by a negative number; one more negative number closes all lists.
    for (int32_t joint = r.get<int32_t>(); joint >= 0; joint = r.get<int32_t>()) {
        std::vector<Weight> list;
        for (; joint >= 0; joint = r.get<int32_t>()) {
            if (static_cast<size_t>(joint) >= a.joints.size()) r.fail("joint index out of range");
            list.push_back({joint, r.get<float>()});
        }
        a.weights.push_back(std::move(list));
    }
    if (a.weights.size() != points) r.fail("weight lists do not match the points");
    while (r.peek() >= 0 && std::isalpha(r.peek())) {
        Take take;
        take.name = r.cstr();
        take.first_frame = r.get<uint32_t>();
        a.takes.push_back(std::move(take));
    }
    return a;
}

}  // namespace

Model parse_ssm(const Bytes& data) {
    Model model;
    Reader r(data);
    while (!r.done()) {
        const uint8_t type = r.get<uint8_t>();
        if (type == kEmpty) continue;
        if (type == kLight) {
            Light light;
            light.name = r.cstr();
            light.parent = r.cstr();
            for (float& value : light.values) value = r.get<float>();
            light.extra = r.get<uint32_t>();
            model.lights.push_back(std::move(light));
            continue;
        }
        if (type != kMeshWithParent && type != kMeshAnimated && type != kMeshRoot) r.fail("unknown object type");
        Mesh mesh;
        mesh.points.resize(r.count(12));
        for (Vec3& p : mesh.points) p = vec3(r);
        if (r.peek() == 1) {
            r.take(1);
            mesh.animation = animation(r, mesh.points.size());
        }
        if (r.peek() == 0) {
            r.take(1);
            const uint16_t submeshes = r.get<uint16_t>();
            r.take(2);
            for (uint16_t i = 0; i < submeshes; ++i) mesh.submeshes.push_back(submesh(r, mesh.points.size()));
            mesh.name = r.cstr();
            if (type == kMeshWithParent) mesh.parent = r.cstr();
        }
        model.meshes.push_back(std::move(mesh));
    }
    return model;
}

Model load_ssm(const Bytes& data) {
    Model model = parse_ssm(data);
    for (Mesh& mesh : model.meshes)
        for (auto& weights : mesh.animation.weights) clean_weights(weights);
    return model;
}

}  // namespace startopia
