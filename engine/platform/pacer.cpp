#include "platform/pacer.h"

#include <chrono>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#endif

#include "core/clock.h"

namespace startopia {

void Pacer::wait() {
    const double now = clock_seconds();
    if (now - next_ > kPicture) next_ = now;
    if (next_ > now) {
        // Without this Windows sleeps in steps of up to 15.6 ms: 32 pictures a second instead of 60.
#ifdef _WIN32
        timeBeginPeriod(1);
#endif
        std::this_thread::sleep_for(std::chrono::duration<double>(next_ - now));
#ifdef _WIN32
        timeEndPeriod(1);
#endif
    }
    next_ += kPicture;
}

}  // namespace startopia
