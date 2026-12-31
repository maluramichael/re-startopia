// Skinned animation of SSM meshes: a joint moves a point by key * inverse(joint matrix), taken from the space of the
// joints (y and z reversed) into that of the points.
#pragma once
#include <string>
#include <vector>

#include "formats/ssm.h"

namespace startopia {

// A 3x4 transform in rows; the last column is the translation.
struct Affine {
    float m[3][4];
};

// A moment of an animation: between two stored frames, blend 0 is from, 1 is to.
struct Moment {
    uint32_t from = 0, to = 0;
    float blend = 0;
};

bool has_take(const Animation& a, const std::string& take);

// The take, or "Stand" if a jointed mesh of the model lacks it: not every model has every take, a Gor has none for
// taking from a vendor, a Gem Slug none for sitting.
// assumption: what the original shows then is not known.
const char* playable_take(const Model& model, const char* take);

// How many frames a take has. Throws for an unknown take.
uint32_t take_length(const Animation& a, const std::string& take);

// The take played over and over, so many frames after its start. The speed is the caller's: the game does not always
// play at the frame rate of the file. Throws for an unknown take.
Moment take_moment(const Animation& a, const std::string& take, double frame);

// One transform per joint: bind pose to the pose of that moment. Throws if the model has no such frame.
std::vector<Affine> pose(const Animation& a, const Moment& at);

// Leans a joint and all that hangs on it over by an angle, in radians around where the joint is, towards a direction:
// 0 is +y of the points, a quarter turn +x. Throws if there is no such joint.
void lean(const Animation& a, std::vector<Affine>& pose, const std::string& joint, float angle, float direction);

// A point of the mesh, or a normal at it, moved by the joints that carry that point.
Vec3 skin_point(const Mesh& mesh, const std::vector<Affine>& joints, uint32_t point);
Vec3 skin_normal(const Mesh& mesh, const std::vector<Affine>& joints, uint32_t point, const Vec3& normal);

}  // namespace startopia
