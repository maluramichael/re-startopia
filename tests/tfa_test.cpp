#include <cstdlib>
#include <stdexcept>
#include <string>

#include <re/test.h>

#include "formats/tfa.h"

using namespace startopia;
using re::test::check;

namespace {

Bytes sound(uint32_t count, Bytes stream) {
    Bytes b = {1, 0, 1, 0, 0x22, 0x56, 0, 0, 0x44, 0xAC, 0, 0, 2, 0, 16, 0, 0, 0};
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<uint8_t>(count >> (i * 8)));
    b.insert(b.end(), stream.begin(), stream.end());
    return b;
}

}  // namespace

RE_TEST(tfa_predicts_from_the_last_two_samples) {
    // Nibbles, low first: escape 2 + the sample 100, then code 0 ("on the line"), code 5, code 14 (-1).
    const Audio a = decode_tfa(sound(4, {0x2F, 0x64, 0x00, 0x50, 0x0E}));
    check(a.channels == 1 && a.rate == 22050, "format");
    check(a.samples.size() == 4, "count");
    // 100; the line through 0 and 100 gives 200; through 100 and 200 gives 300, plus 5; then 410, minus 1.
    check(a.samples == std::vector<int16_t>({100, 200, 305, 409}), "samples");
}

RE_TEST(tfa_rejects_a_short_stream) {
    bool threw = false;
    try {
        decode_tfa(sound(100, {0x00}));
    } catch (const std::runtime_error&) {
        threw = true;
    }
    check(threw, "short stream");
}

// Every menu sound of the game decodes to its announced length, only the end marker is left over, and the wave
// has no wild jumps (a wrong step or predictor wraps around the 16-bit range at once).
RE_TEST_DATA(tfa_menu_sounds) {
    const std::string sfx = game_dir + "/app/data/sfx/";
    for (const char* name : {"hi/sfx/panel/frontend/standardbutton.TFA", "hi/sfx/panel/frontend/forwardbutton.TFA",
                             "hi/sfx/panel/frontend/backbutton.TFA", "music/menu.TFA"}) {
        const Audio a = decode_tfa(read_file(sfx + name));
        check(!a.samples.empty() && a.unread <= 20, std::string(name) + " decodes to the end marker");
        size_t jumps = 0;
        for (size_t i = static_cast<size_t>(a.channels); i < a.samples.size(); ++i)
            jumps += std::abs(a.samples[i] - a.samples[i - a.channels]) > 20000;
        check(jumps <= a.samples.size() / 10000, std::string(name) + " is a continuous wave");
    }
}
