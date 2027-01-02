// Models: the game's .ssm files are a list of meshes (static or skinned) and lights.
#pragma once
#include <array>

#include "core/bytes.h"

namespace startopia {

struct Vec3 {
    float x = 0, y = 0, z = 0;
};

struct Vertex {
    uint32_t point = 0;  // index into Mesh::points
    float u = 0, v = 0;
    Vec3 normal;
};

struct Face {
    std::array<uint32_t, 3> vertex{};  // indices into Submesh::vertices
    std::array<uint8_t, 3> flag{};
    Vec3 normal;
};

struct Submesh {
    std::string texture, material, reflection;  // empty when the file has none
    std::vector<Vertex> vertices;
    std::vector<Face> faces;
};

struct Joint {
    std::string name;
    std::array<float, 12> matrix{};  // 3x4, stored column by column
    Vec3 position;
    int32_t next = -1, parent = -1, child = -1;
};

struct Weight {
    int32_t joint = 0;
    float weight = 0;
};

struct Take {
    std::string name;
    uint32_t first_frame = 0;
};

struct Animation {
    std::vector<Joint> joints;
    uint32_t frames = 0;
    float frame_rate = 0;
    std::vector<float> keys;                   // 15 floats (matrix, position) per joint per frame
    std::vector<std::vector<Weight>> weights;  // per point
    std::vector<Take> takes;
};

struct Mesh {
    std::string name, parent;
    std::vector<Vec3> points;
    std::vector<Submesh> submeshes;
    Animation animation;  // no joints: static mesh
};

struct Light {
    std::string name, parent;
    std::array<float, 9> values{};  // 0-2 position, 4 range, 5-7 colour (0 to 1), the rest not yet known
    uint32_t extra = 0;
};

struct Model {
    std::vector<Mesh> meshes;
    std::vector<Light> lights;
};

// Throws unless the whole file parses to its last byte and all vertex, point and joint indices are in range.
Model parse_ssm(const Bytes& data);  // Original joint weights as stored in the file.
Model load_ssm(const Bytes& data);   // Filtered and normalized for playback.

}  // namespace startopia
