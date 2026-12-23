#include "world/sandbox.h"

namespace startopia {
namespace {

using Kind = SandboxRow::Kind;

constexpr std::array<const char*, 4> kNone{}, kDifficulty{"Easy", "AverageDifficulty", "Difficult"},
    kFrequency{"Never", "Rare", "AverageFrequency", "Frequent"};

constexpr SandboxRow kRows[kSandboxRows] = {
    {"war", "DeclaringWar", Kind::kSwitch, 2, 0, kNone},
    {"wintimer", "WinTimer", Kind::kSlider, 39, 19, kNone},
    {"winscore", "WinScore", Kind::kSlider, 49, 24, kNone},
    {"winresearch", "WinResearch", Kind::kSlider, 65, 32, kNone},
    {"winterritory", "WinTerritory", Kind::kSlider, 45, 22, kNone},
    {"winenergy", "WinEnergy", Kind::kSlider, 17, 8, kNone},
    {"wincriteria",
     "NumberOfWinConditions",
     Kind::kList,
     4,
     0,
     {"FourWinConditions", "OneWinCondition", "TwoWinConditions", "ThreeWinConditions"}},
    {"energy", "Energy", Kind::kList, 3, 1, {"Energy0", "Energy1", "Energy2"}},
    {"number_of_ais", "NumberOfAIs", Kind::kList, 4, 0, {"NoAIs", "OneAI", "TwoAIs", "ThreeAIs"}},
    {"research", "Research", Kind::kList, 4, 1, {"Slow", "ModerateSpeed", "Fast", "EverythingResearched"}},
    {"economy", "Economy", Kind::kList, 3, 1, kDifficulty},
    {"visitors", "Visitors", Kind::kList, 3, 1, kDifficulty},
    {"residents", "Residents", Kind::kList, 3, 1, kDifficulty},
    {"flares", "Flares", Kind::kList, 4, 2, kFrequency},
    {"meteors", "Meteors", Kind::kList, 4, 2, kFrequency},
    {"quakes", "Quakes", Kind::kList, 4, 2, kFrequency},
    {"spies", "Spies", Kind::kList, 4, 2, kFrequency},
};

}  // namespace

const SandboxRow& sandbox_row(int row) {
    return kRows[row];
}

SandboxSettings::SandboxSettings() {
    for (int i = 0; i < kSandboxRows; ++i) choice[static_cast<size_t>(i)] = static_cast<uint8_t>(kRows[i].initial);
    on[kRowWar] = true;
}

int SandboxSettings::value(int row) const {
    const int at = choice[static_cast<size_t>(row)];
    switch (row) {
        case kRowTimeLimit:
            return at * 15 + 30;
        case kRowWinScore:
            return (at * 5 + 10) * 20000;
        case kRowWinResearch:
            return at + 1;
        case kRowWinTerritory:
            return at + 4;
        case kRowWinEnergy:
            return (at * 5 + 20) * 10000;
        default:
            return at;
    }
}

ScriptOptions SandboxSettings::options() const {
    ScriptOptions out;
    for (int i = 0; i < kSandboxRows; ++i) {
        const Kind kind = kRows[i].kind;
        const int v = kind == Kind::kList           ? value(i)
                      : !on[static_cast<size_t>(i)] ? 0
                      : kind == Kind::kSwitch       ? 1
                                                    : value(i);
        out[std::string("opt_") + kRows[i].option] = v;
    }
    return out;
}

}  // namespace startopia
