#include "world/room_doors.h"

#include <algorithm>

#include "world/world.h"

namespace startopia {

void RoomDoor::step(bool powered, const Rules& rules, int round) {
    before = open;
    if (!powered) state = kOpens;  // without a sound
    if (state == kOpens) {
        if (open < rules.most)
            open = std::min(rules.most, open + rules.speed);
        else
            state = kOpen, waits = rules.stays;
    } else if (state == kOpen) {
        if (waits < 0)
            state = kShuts, let_go = round;
        else
            --waits;
    } else if (state == kShuts) {
        open = std::max(0, open - rules.speed);
        if (!open) state = kShut;
    }
}

bool RoomDoor::ask(bool from_inside, const Rules& rules, int round) {
    if (state == kOpen) {
        waits = rules.stays;
        return true;
    }
    if (state != kOpens) state = kOpens, asked = round;
    outwards = from_inside;
    return false;
}

std::string door_sound(const std::string& room, bool opens) {
    if (room == "rough_bar" || room == "cocktail_bar" || room == "love_nest") return {};
    const std::string folder = "hi/sfx/facilities/";
    if (room == "brig") return folder + (opens ? "brig/maindooropen.TFA" : "brig/maindoorclose.TFA");
    const std::string own = room == "beer_bar" ? "beer bar/" : room == "slugpartment" ? "slugpartment/" : "generic/";
    return folder + own + (opens ? "opendoor.TFA" : "closedoor.TFA");
}

int door_behind(const Room& room, int x, int y) {
    for (size_t i = 0; i < room.at.fittings.size(); ++i) {
        const Fitting& piece = room.at.fittings[i];
        const auto& out = kOut[piece.quarter_turns & 3];
        if (piece.type == "door" && piece.x + out[0] == x && piece.y + out[1] == y) return static_cast<int>(i);
    }
    return -1;
}

RoomDoor::Rules World::door_rules(const Room& room) const {
    // The swing door of the beer bar stays open longer. The exe counts in quarters of a round.
    const bool swings = room.at.type == "beer_bar";
    return {tuned("DOOR_OPEN_MAX", 108), tuned("DOOR_OPEN_SPEED", 4) * 4,
            (swings ? tuned("DOOR_OPEN_TIME_SWING", 48) : tuned("DOOR_OPEN_TIME", 20)) / 4};
}

void World::run_doors(Room& room) {
    if (!room_scalable(room.at.type) || !room.built()) return;
    room.doors.resize(room.at.fittings.size());
    const RoomDoor::Rules rules = door_rules(room);
    for (size_t i = 0; i < room.doors.size(); ++i)
        if (room.at.fittings[i].type == "door") room.doors[i].step(room.working(), rules, round_);
}

World::Passage World::passage(const Peep& p) const {
    if (p.job != Peep::Job::kUse) return {};
    const Room& room = rooms_[static_cast<size_t>(p.target)];
    if (!room_scalable(room.at.type) || !room.built()) return {};
    const bool bar = bar_room(room.at.type), disco = room.at.type == "disco";
    int left = -1;  // rounds of the way out
    bool enters = p.busy == 0;
    if (room.at.type == "sick_bay") {
        enters = p.came < 0 && p.place >= 0 && p.stride == 0;
        if (p.place < 0) left = bay_way(p) - p.stride;
    } else if ((bar && p.act == Peep::kBarLeaves) || (disco && p.act == Peep::kGoesOff)) {
        enters = false, left = walk_in(p) - p.busy;
    } else if (bar || disco) {
        enters &= p.spot[0] >> 8 == p.x && p.spot[1] >> 8 == p.y;  // and not from seat to seat
    } else if (p.busy < 0) {
        left = -p.busy;
    }
    // The way out ends in the middle of the cell before the door, one cell behind the last one inside.
    const bool goes = left == kRoundsPerCell;
    if (!enters && !goes) return {};
    const int door = door_behind(room, p.x, p.y);
    return {door < static_cast<int>(room.doors.size()) ? door : -1, goes};
}

bool World::stopped_by_door(const Peep& p) {
    const Passage at = passage(p);
    if (at.door < 0) return false;
    Room& room = rooms_[static_cast<size_t>(p.target)];
    return !room.doors[static_cast<size_t>(at.door)].ask(at.outwards, door_rules(room), round_);
}

bool World::waits_at_door(const Peep& p) const {
    const Passage at = passage(p);
    if (at.door < 0) return false;
    const Room& room = rooms_[static_cast<size_t>(p.target)];
    RoomDoor next = room.doors[static_cast<size_t>(at.door)];
    next.step(room.working(), door_rules(room), round_ + 1);
    return next.state != RoomDoor::kOpen;
}

void World::go_out(Peep& p) {
    p.busy = -std::min(p.busy, walk_in(p));
    if (!p.busy) p.job = Peep::Job::kIdle, p.place = -1;
}

bool World::goes_out(Peep& p) {
    const std::string& type = rooms_[static_cast<size_t>(p.target)].at.type;
    if (p.busy >= 0 || (type != "berth" && type != "love_nest" && type != "laboratory")) return false;
    if (++p.busy == 0) p.job = Peep::Job::kIdle, p.place = -1;
    return true;
}

}  // namespace startopia
