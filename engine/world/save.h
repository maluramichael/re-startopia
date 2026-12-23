// Saved games: the file around the state of a running mission. What belongs to the state is listed in save.cpp, one
// function per type for both directions (docs/architecture.md, "Saved games").
#pragma once
#include <cstdint>

#include "core/archive.h"
#include "world/sandbox.h"

namespace startopia {

// Goes up whenever a field is added, dropped or changes its meaning: an older file is then refused, not misread.
constexpr int kSaveVersion = 13;

struct SaveHeader {
    int mission = 0;
    uint32_t level_seed = 0;  // what the floor was laid with
    SandboxSettings sandbox;  // the rules of a sandbox game; the defaults in a mission
};

// The finished file: magic, version, header, state and a checksum over all of it.
Bytes seal_save(SaveHeader header, const Bytes& state);
// Checks the file and splits it. Throws if it is no saved game, damaged or of another version.
SaveHeader open_save(const Bytes& file, Bytes& state);

}  // namespace startopia
