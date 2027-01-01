// What the rooms do for the needs of a guest.
#pragma once
#include <string>

#include "world/world.h"

namespace startopia {

struct Service {
    const char* room;
    Need need;         // the one a visit is for
    const char* mood;  // what it does to the peep
};
const Service* service(const std::string& room);  // nullptr: nobody is a guest there

}  // namespace startopia
