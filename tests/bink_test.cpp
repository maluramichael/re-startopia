// The films against checksums of what ffmpeg makes of them (tools/bink_reference.py writes bink_reference.txt).
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <re/test.h>

#include "core/bits.h"
#include "formats/bink.h"

using namespace startopia;
using re::test::check;

namespace {

uint32_t adler32(uint32_t sum, const uint8_t* data, size_t size) {
    uint32_t a = sum & 0xFFFF, b = sum >> 16;
    while (size > 0) {
        const size_t part = size < 5552 ? size : 5552;  // no overflow until then
        for (size_t i = 0; i < part; ++i) b += a += data[i];
        a %= 65521, b %= 65521;
        data += part, size -= part;
    }
    return b << 16 | a;
}

struct Reference {
    std::string name;
    int width = 0, height = 0, pictures = 0, channels = 0, rate = 0;
    size_t samples = 0;
    std::vector<uint32_t> video;
    std::vector<long long> sound;
};

std::vector<Reference> references() {
    std::vector<Reference> out;
    std::ifstream file(std::string(STARTOPIA_SOURCE) + "/tests/bink_reference.txt");
    for (std::string line; std::getline(file, line);) {
        std::istringstream in(line);
        std::string what;
        in >> what;
        if (what == "film") {
            out.emplace_back();
            in >> out.back().name >> out.back().width >> out.back().height >> out.back().pictures;
        } else if (what == "sound") {
            in >> out.back().channels >> out.back().rate >> out.back().samples;
        } else if (what == "v") {
            for (std::string sum; in >> sum;)
                out.back().video.push_back(static_cast<uint32_t>(std::strtoul(sum.c_str(), nullptr, 16)));
        } else if (what == "a") {
            for (long long sum = 0; in >> sum;) out.back().sound.push_back(sum);
        }
    }
    return out;
}

// What is wrong with the pictures, empty if nothing is.
std::string compare_pictures(BinkFilm& film, const Reference& expected) {
    if (film.width() != expected.width || film.height() != expected.height || film.pictures() != expected.pictures)
        return "size or number of pictures";
    const int per_second = static_cast<int>(film.rate());
    for (size_t second = 0; second < expected.video.size(); ++second) {
        uint32_t sum = 1;
        for (int i = 0; i < per_second && film.next(); ++i)
            for (size_t p = 0; p < 3; ++p) {
                const BinkFilm::Plane& plane = film.planes()[p];
                const int half = p == 0 ? 1 : 2;
                for (int y = 0; y < film.height() / half; ++y)
                    sum = adler32(sum, &plane.px[static_cast<size_t>(y) * plane.stride],
                                  static_cast<size_t>(film.width() / half));
            }
        if (sum != expected.video[second]) return "pictures of second " + std::to_string(second);
    }
    return film.next() ? "more pictures than expected" : "";
}

std::string compare_sound(const BinkFilm& film, const Reference& expected) {
    const Audio sound = film.sound();
    if (sound.channels != expected.channels || sound.rate != expected.rate || sound.samples.size() != expected.samples)
        return "kind or length of the sound";
    const size_t per_second = static_cast<size_t>(sound.rate) * sound.channels;
    for (size_t second = 0; second < expected.sound.size(); ++second) {
        long long sum = 0;
        for (size_t n = 0; n < per_second && second * per_second + n < sound.samples.size(); ++n) {
            const int sample = sound.samples[second * per_second + n];
            sum += static_cast<uint32_t>(n) * 2654435761u >> 31 ? -sample : sample;
        }
        // Rounding moves about one sample in a thousand by one.
        if (std::llabs(sum - expected.sound[second]) > 200) return "sound of second " + std::to_string(second);
    }
    return "";
}

}  // namespace

RE_TEST(bits_lowest_first) {
    const uint8_t data[] = {0xA5, 0x0F, 0xFF, 0, 0x80};
    BitReader in(data, sizeof data);
    check(in.bits(4) == 5 && in.bits(8) == 0xFA, "across a byte");
    check(in.signed_by_bit(3) == 3 && in.signed_by_bit(0) == 0, "sign");
    in.align32();
    check(in.left() == 8 && in.peek(16) == 0x80, "zeros past the end");
    in.skip(8);
    bool threw = false;
    try {
        in.bits(1);
    } catch (const std::runtime_error&) {
        threw = true;
    }
    check(threw, "end of the stream");
}

RE_TEST(bink_rejects_other_files) {
    for (const Bytes& data : {Bytes{}, Bytes{'B', 'I', 'K', 'i', 1}, Bytes(200, 0)}) {
        bool threw = false;
        try {
            const BinkFilm film(data);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        check(threw, "no film");
    }
}

// All seven films, each on a thread of its own: every picture bit for bit, the sound but for rounding.
RE_TEST_DATA(bink_films_match_the_reference) {
    const std::vector<Reference> films = references();
    check(films.size() == 7, "seven films");
    std::vector<std::string> wrong(films.size() * 2);
    std::vector<std::thread> threads;
    const auto guarded = [&](size_t film, bool sound) {
        std::string& out = wrong[film * 2 + sound];
        try {
            BinkFilm decoder(read_file(game_dir + "/app/Intro/" + films[film].name));
            out = sound ? compare_sound(decoder, films[film]) : compare_pictures(decoder, films[film]);
        } catch (const std::exception& e) {
            out = e.what();
        }
    };
    for (size_t i = 0; i < films.size(); ++i) {
        threads.emplace_back(guarded, i, false);
        threads.emplace_back(guarded, i, true);
    }
    for (std::thread& thread : threads) thread.join();
    for (size_t i = 0; i < wrong.size(); ++i) check(wrong[i].empty(), films[i / 2].name + ": " + wrong[i]);
}

// Damage may spoil a picture or end the film, but never leaves its memory (the sanitizer build looks after that).
RE_TEST_DATA(bink_survives_damage) {
    const Bytes good = read_file(game_dir + "/app/Intro/credits3b.bik");
    uint32_t random = 1;
    const auto next = [&] { return random = random * 1664525 + 1013904223; };
    int broken = 0;
    for (int round = 0; round < 60; ++round) {
        Bytes bad = good;
        for (int i = 0; i < 20; ++i) {
            const size_t place = (round % 4 ? 1000 : 0) + (next() >> 8) % 60000;
            bad[place] = static_cast<uint8_t>(next() >> 24);
        }
        try {
            BinkFilm film(bad);
            film.sound();
            for (int i = 0; i < 6 && film.next(); ++i) {
            }
        } catch (const std::runtime_error&) {
            ++broken;
        }
    }
    check(broken > 0, "damage is noticed");
}
