// The land brush of the bio deck as the panel's drawer has it set: what it changes and how wide it is (the exe,
// 0x532EA0 and 0x521C10, docs/engine/biodeck.md, "Bio deck land").
#pragma once
#include <cstdint>
#include <optional>

namespace startopia {

struct BioBrush {
    // In the order of the drawer's buttons and of Land::command's lowest two bits.
    enum class Tool { kLand, kWater, kHumidity, kTemperature };
    static constexpr int kSizes = 4;

    std::optional<Tool> tool;  // none: the pointer is the normal one, as when a mission begins and after the lock
    int size = 1;              // the button, 0 to kSizes - 1

    // The command byte of Land::command for a click on the land with a tool: raise or lower, or smooth.
    uint8_t command(bool raise) const { return byte(raise ? 0x80 : 0); }
    // Both buttons: the original keeps the raise bit beside smoothing, and water knows no smoothing, so it rises.
    uint8_t smooth_command() const { return byte(0xC0); }

private:
    uint8_t byte(int what) const {
        return static_cast<uint8_t>(static_cast<int>(tool.value_or(Tool::kLand)) | size << 2 | what);
    }
};

}  // namespace startopia
