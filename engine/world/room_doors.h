// The doors of the rooms of free size: they open for whoever stands at them, stay open for a moment and shut again
// (room_doors.cpp; the exe: Room::UpdateDoors 0x4590B0, 0x458F70). They are part of the room and saved with it.
#pragma once
#include <string>

namespace startopia {

// The next cell on a side of one, in quarter turns from north: also the one before a door that is turned so.
constexpr int kOut[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};

struct RoomDoor {
    enum State { kShut, kOpen, kShuts, kOpens, kStates };

    // The numbers of the tuning files.
    struct Rules {
        int most = 108, speed = 16;  // how far it opens, and by how much a round
        int stays = 5;               // the rounds it stays open
    };

    int state = kShut;
    int open = 0, before = 0;           // now and a round ago
    int waits = 0;                      // rounds until it shuts
    bool outwards = false;              // for somebody who goes out; matters for the leaves on hinges
    int asked = -1000, let_go = -1000;  // the rounds in which it last began to open and to shut

    // A round. Without power it stands open.
    void step(bool powered, const Rules& rules, int round);
    // Somebody wants to go through. false: not yet.
    bool ask(bool from_inside, const Rules& rules, int round);
};

// The sound of a room's door below the game's sfx folder, "": it makes none.
std::string door_sound(const std::string& room, bool opens);

}  // namespace startopia
