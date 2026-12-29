#include <algorithm>
#include <string>

#include <re/test.h>

#include "core/clock.h"
#include "platform/pacer.h"

using re::test::check;
using startopia::clock_seconds;
using startopia::Pacer;

RE_TEST(pacer_holds_sixty_pictures_a_second) {
    Pacer pacer;
    pacer.wait();  // the first one is due at once
    const double start = clock_seconds();
    for (int i = 0; i < 30; ++i) pacer.wait();
    check(clock_seconds() - start > 29 * Pacer::kPicture, "never faster than 60");

    // Shortly before the next picture is due, the coarse sleep of Windows waits for its next step of 15.6 ms instead.
    // A busy machine makes some waits late too, so the best of a few rounds counts.
    int best = 0;
    for (int round = 0; round < 5 && best < 12; ++round) {
        int on_time = 0;
        for (int i = 0; i < 20; ++i) {
            const double until = clock_seconds() + Pacer::kPicture - 0.003;
            while (clock_seconds() < until) {
            }
            const double before = clock_seconds();
            pacer.wait();
            const double slept = clock_seconds() - before;
            on_time += slept > 0.001 && slept < 0.0045;
        }
        best = std::max(best, on_time);
    }
    check(best >= 12, std::to_string(best) + " of 20 short waits on time");
}
