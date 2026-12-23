// The recycler (docs/architecture.md, "Recycler"): what it takes, and the arm that shoots the energy at a collector.
#include <algorithm>
#include <cmath>

#include "world/projection.h"
#include "world/world.h"

namespace startopia {
namespace {

constexpr int kStepsPerRound = 16;              // of the arm
constexpr int kDoorOpen = 63;                   // how far a door goes
constexpr int kAimSteps = 12, kCoolSteps = 40;  // before a shot, and after it
constexpr int kFastest = 8 * 256;               // of a joint, a step
constexpr int kSettled = Arm::kTurn - 128;      // the bits of an angle that have to be right
constexpr int kNearRest = 128;                  // so close to rest is at rest
constexpr int kCells = 256;                     // model units a cell

int degrees(double y, double x) {
    return static_cast<int>(std::lround(std::atan2(y, x) * 1024 / static_cast<double>(kPi))) & 2047;
}

// One step of a joint. true if it is there.
bool turn(int& angle, int towards) {
    if (((angle ^ towards) & kSettled) == 0) return true;
    int left = (angle - towards) & (Arm::kTurn - 1);
    if (left > Arm::kTurn / 2) left -= Arm::kTurn;
    // Rounded down, so that it does not stop short on either side.
    const int step = static_cast<int>(std::floor(left / 16.0));
    angle = (angle - std::clamp(step, -kFastest, kFastest)) & (Arm::kTurn - 1);
    return false;
}

}  // namespace

int World::tuned(const char* name, int otherwise) const {
    return data_.tuning.count(name) ? data_.number(name) : otherwise;
}

int World::recycle_value(const std::string& type, const std::string& content) const {
    const auto of = [&](const std::string& name) {
        const auto found = data_.classes.find(name);
        return found == data_.classes.end() ? 0 : found->second.recycle_value;
    };
    if (type == "junk") return kJunkValue;
    if (type == "hard_plan_crate") return of("room " + content);
    if (type == "furniture_crate" || type == "furniture_plan_crate") return of("furn " + content);
    if (type == "technology_crate") {
        // The technology of a room is worth what the room is.
        std::string room = content.substr(content.rfind('@') + 1);
        if (room == "berths") room = "berth";
        return of("room " + room);
    }
    if (type == "scutter_crate")
        return of(content == "3" ? "peep hover_scutter" : content == "2" ? "peep wheel_scutter" : "peep scutter");
    if (type == kBeamedScuzzer) return of(content == kPoliceScutter ? "peep police_scutter" : "peep scutter");
    if (type == kDeadBody) return of("peep " + content);
    if (type == kBeamedPiece) return of("furn " + content);
    if (type == "damaged_goods_crate") return 0;  // the crate knows what it is still worth
    const int price = list_price(type, content);
    return price ? price * data_.number("CARGO_BUILD_GENERIC_PERCENT") / 100 : 0;
}

// The exe, 0x46B480.
void World::feed(Room& room, const PortablePlacement& crate) {
    // What a scuzzer carries with it is Scuzzer::junk_value, not its own worth.
    const int value = crate.type == kBeamedScuzzer ? recycle_value(crate.type, crate.content) : recycle_value(crate);
    const bool whole = crate.type == kBeamedScuzzer || crate.type == kDeadBody || crate.type == kBeamedPiece;
    const bool by_value = crate.type == "scutter_crate" || crate.type == "technology_crate" ||
                          crate.type == "hard_plan_crate" || crate.type == "furniture_crate" ||
                          crate.type == "furniture_plan_crate";
    room.units += whole                                 ? 20
                  : crate.type == "junk"                ? 1
                  : crate.type == "damaged_goods_crate" ? 5
                  : by_value                            ? value / 200
                                                        : 10;
    room.value += value;
}

std::array<int, 3> arm_aim(const Room& recycler, const Room& collector) {
    const auto middle = [](int first, int cells) { return first * kCells + cells * kCells / 2; };
    // The shorter way round the ring.
    int along = middle(collector.at.x, collector.size.along) - middle(recycler.at.x, recycler.size.along);
    constexpr int kRing = kRingCells * kCells;
    along = ((along + kRing / 2) % kRing + kRing) % kRing - kRing / 2;
    const int across = middle(collector.at.y, collector.size.across) - middle(recycler.at.y, recycler.size.across);
    const int far =
        static_cast<int>(std::sqrt(static_cast<double>(along) * along + static_cast<double>(across) * across));
    const auto part = [](int angle) { return (angle * 256) & (Arm::kTurn - 1); };
    return {part(degrees(along, across)), part(600 - far / 16), part(degrees(400, far))};
}

// The exe, 0x46A8E0.
void World::swing(Room& room) {
    Arm& arm = room.arm;
    arm.before = arm.angles;
    if (!room.working()) {
        arm.glow = std::max(0, arm.glow - 1);
        return;
    }
    const auto usable = [&](const Room& r) {
        return r.at.type == "collector" && r.at.deck == room.at.deck && r.working();
    };
    if (arm.collector < 0 || !usable(rooms_[static_cast<size_t>(arm.collector)])) {
        // It looks for another one, and moves on in the next round. ponytail: the first one.
        const auto found = std::find_if(rooms_.begin(), rooms_.end(), usable);
        arm.collector = found == rooms_.end() ? -1 : static_cast<int>(found - rooms_.begin());
        return;
    }

    for (Arm::Door& door : arm.doors) {
        if (!door.moving) continue;
        door.position += door.speed;
        if (door.position > kDoorOpen) {
            door.position = kDoorOpen, door.speed = -1;
        } else if (door.position < 0) {
            door = {false, 0, 1};
            ++arm.shots;
        }
    }

    using State = Arm::State;
    int there = 0;  // counts on through all steps of the round, as in the original
    for (int step = 0; step < kStepsPerRound && arm.state != State::kRest; ++step) {
        arm.glow = arm.state == State::kAim ? std::min(255, arm.glow + 1) : std::max(0, arm.glow - 1);
        if (arm.state == State::kCool) {
            if (arm.count == 0)
                arm.state = State::kRest;
            else
                --arm.count;
            continue;
        }
        for (size_t i = 0; i < arm.angles.size(); ++i) there += turn(arm.angles[i], arm.towards[i]);
        if (there != static_cast<int>(arm.angles.size())) continue;
        if (arm.state == State::kReturn) {
            arm.state = State::kRest;
            continue;
        }
        if (arm.count == 0) arm.count = kAimSteps;
        if (--arm.count > 0) continue;
        --arm.shots;
        energy.stored += arm.pending;
        arm.pending = 0;
        arm.fired = round_;
        arm.state = State::kCool, arm.count = kCoolSteps;
    }

    if (arm.state != State::kRest) return;
    if (arm.shots > 0) {
        arm.towards = arm_aim(room, rooms_[static_cast<size_t>(arm.collector)]);
        arm.state = State::kAim;
    } else if (std::any_of(arm.angles.begin(), arm.angles.end(), [](int a) { return a > kNearRest; }) ||
               arm.towards != std::array<int, 3>{}) {
        arm.towards = {};
        arm.state = State::kReturn;
    }
}

}  // namespace startopia
