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
    double before = start;
    int late = 0;
    for (int i = 0; i < 30; ++i) {
        pacer.wait();
        const double now = clock_seconds();
        late += now - before > 1.5 * Pacer::kPicture;
        before = now;
    }
    const double seconds = before - start;
    check(seconds > 0.48 && seconds < 0.6, "30 pictures in half a second, took " + std::to_string(seconds));
    // With the coarse sleep of Windows about every second one comes late.
    check(late <= 3, std::to_string(late) + " of 30 pictures late");
}
