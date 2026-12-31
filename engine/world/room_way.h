// The way of a guest inside a room: points seen from the room's middle, and the line through them.
#pragma once
#include <array>
#include <vector>

namespace startopia {

struct Room;

// In cells; seen from the middle of a room its front is towards +y.
using Spot = std::array<float, 2>;

// From the room's middle as the model has it to the deck and back.
Spot on_deck(const Room& room, Spot at);
Spot in_room(const Room& room, const Spot& at);

float way_length(const std::vector<Spot>& way);
// Where one is on the way through those points. done: 0 to 1.
Spot way_point(const std::vector<Spot>& way, float done);

}  // namespace startopia
