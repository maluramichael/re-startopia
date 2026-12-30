// The rules of a sandbox game: the rows of the original's settings page, and what the mission script reads of them
// (docs/mechanik-modi.md, "Sandbox").
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <string>

namespace startopia {

// What a mission script reads as OPT_<name>, by "opt_<name>" in lower case; {file|OPT_X=n} takes the file on a match.
using ScriptOptions = std::map<std::string, int>;

constexpr int kSandboxMission = 98;

struct SandboxRow {
    enum class Kind { kSwitch, kSlider, kList };
    const char* option;  // the script's name
    const char* text;    // its key in option.txt or Patch1.txt
    Kind kind;
    int count;                           // positions of the slider, entries of the list
    int initial;                         // position or entry
    std::array<const char*, 4> entries;  // text keys of the list
};

// In the order of the screen. The counts, values and defaults are the exe's (0x4BA4F0 to 0x4BAF91).
enum SandboxRowName {
    kRowWar,
    kRowTimeLimit,
    kRowWinScore,
    kRowWinResearch,
    kRowWinTerritory,
    kRowWinEnergy,
    kRowWinCriteria,
    kRowEnergy,
    kRowAis,
    kRowResearch,
    kRowEconomy,
    kRowVisitors,
    kRowResidents,
    kRowFlares,
    kRowMeteors,
    kRowQuakes,
    kRowSpies,
    kSandboxRows
};
const SandboxRow& sandbox_row(int row);

struct SandboxSettings {
    SandboxSettings();  // the original's defaults

    std::array<uint8_t, kSandboxRows> choice{};  // slider position or list entry
    std::array<bool, kSandboxRows> on{};         // a switch, or whether a slider counts

    // The number a slider stands at, "600000".
    int value(int row) const;
    // What the script sees; a slider that is off reads as 0.
    ScriptOptions options() const;
};

}  // namespace startopia
