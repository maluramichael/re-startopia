// How the creature of an Orophux looks (the exe: 0x626990 while it grows, 0x626800 how it sways, 0x465BE0 where it is
// turned to).
#include <algorithm>
#include <cmath>

#include "world/station_parts.h"

namespace startopia {

std::vector<OrophuxPose> orophuxes(const World& world, float fraction, Deck deck) {
    std::vector<OrophuxPose> out;
    for (const Room& room : world.rooms()) {
        const Orophux& o = room.orophux;
        if (room.at.type != "orophux" || room.at.deck != deck || !room.built()) continue;
        OrophuxPose pose;
        pose.x = room.at.x, pose.y = room.at.y;
        if (o.grown()) {
            pose.done = o.before + (o.progress - o.before) * fraction;
            pose.take = orophux_take(pose.done < 0 ? o.last : o.take).name;
            if (pose.done < 0) pose.done += 1;
            pose.turn = static_cast<float>(o.turn());
        } else {
            pose.take = "grow", pose.done = o.growth;
        }
        pose.lean = o.lean_before + (o.lean - o.lean_before) * fraction;
        pose.direction = o.circled + (o.circling - o.circled) * fraction;
        out.push_back(pose);
    }
    return out;
}

void draw_orophux(const Model& model, const std::vector<std::vector<const Image*>>& pictures, Transform room,
                  const OrophuxPose& creature, const std::vector<Lamp>& lamps, std::vector<WorldTriangle>& out) {
    room.turn += creature.turn;
    for (size_t m = 0; m < model.meshes.size(); ++m) {
        const Mesh& mesh = model.meshes[m];
        if (mesh.animation.joints.empty()) continue;  // the boxes its bones were modelled with
        const double last = take_length(mesh.animation, creature.take) - 1.0;
        const double frame = std::min(last, static_cast<double>(creature.done) * (last + 1));
        std::vector<Affine> joints = pose(mesh.animation, take_moment(mesh.animation, creature.take, frame));
        if (creature.lean != 0) lean(mesh.animation, joints, "jansbone", creature.lean, creature.direction);
        emit(mesh, pictures[m], room, &joints, lamps, out);
    }
}

}  // namespace startopia
