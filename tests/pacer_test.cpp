#include <chrono>
#include <thread>

#include <re/test.h>

#include "core/clock.h"
#include "platform/pacer.h"

using re::test::check;
using startopia::clock_seconds;
using startopia::Pacer;

// Only what a busy machine cannot turn over. That a wait is not longer than asked (the 1 ms steps of Windows) shows in
// the performance display: a test with such narrow limits fails under load.
RE_TEST(pacer_holds_sixty_pictures_a_second) {
    Pacer pacer;
    const double start = clock_seconds();
    for (int i = 0; i < 31; ++i) pacer.wait();  // the first one is due at once
    check(clock_seconds() - start > 30 * Pacer::kPicture - 0.002, "never faster than 60");

    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    const double stalled = clock_seconds();
    for (int i = 0; i < 3; ++i) pacer.wait();
    check(clock_seconds() - stalled > 2 * Pacer::kPicture - 0.002, "after a stall no burst to catch up");
}
