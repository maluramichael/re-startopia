// Holds pictures to about 60 a second where the screen may not: the menus and the credits.
#pragma once

namespace startopia {

class Pacer {
public:
    static constexpr double kPicture = 1.0 / 60;  // seconds

    // Sleeps until the next picture is due, without a busy loop. After a stall it starts anew, without a burst.
    void wait();

private:
    double next_ = 0;  // when it is due, of clock_seconds()
};

}  // namespace startopia
