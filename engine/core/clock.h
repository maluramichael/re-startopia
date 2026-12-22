// A clock that only runs forward, in nanoseconds since some moment.
#pragma once
#include <chrono>

namespace startopia {

constexpr double kClockRate = 1e9;  // of clock_now(), per second

inline long long clock_now() {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

inline double clock_seconds() {
    return static_cast<double>(clock_now()) / kClockRate;
}

}  // namespace startopia
