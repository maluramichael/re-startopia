#pragma once
#include <cstdint>

namespace startopia {

// The original's generator (0x6C0320), the formula of rand() in Visual C++.
struct Random {
    uint32_t state = 0;
    int next(int mask) {
        state = state * 214013 + 2531011;
        return static_cast<int>(state >> 16) & mask;
    }
    int next() { return next(0x7FFF); }
};

}  // namespace startopia
