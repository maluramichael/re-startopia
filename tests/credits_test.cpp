// The credits without a window: their lines, their films and their end.
#include <algorithm>
#include <cstdlib>
#include <string>

#include <re/test.h>

#include "gfx/bmp.h"
#include "menu/credits.h"

using namespace startopia;
using re::test::check;

namespace {

bool black(const Image& picture) {
    return std::all_of(picture.px.begin(), picture.px.end(), [](uint32_t c) { return (c & 0xFFFFFF) == 0; });
}

// Pixels near the colour of the writing: much red and green, little blue.
size_t written(const Image& picture) {
    return static_cast<size_t>(std::count_if(picture.px.begin(), picture.px.end(), [](uint32_t c) {
        return (c >> 16 & 255) > 140 && (c >> 8 & 255) > 160 && (c & 255) < 110;
    }));
}

}  // namespace

RE_TEST_DATA(credits_run_to_the_end) {
    Credits credits(game_dir + "/app", "English");
    check(credits.lines().size() > 100, "the lines are read");
    const auto of_scale = [&](float scale) {
        return std::count_if(credits.lines().begin(), credits.lines().end(),
                             [&](const CreditsLine& l) { return l.scale == scale; });
    };
    check(of_scale(1.5f) > 0 && of_scale(0.7f) > 0, "in three sizes");
    bool tags = false;
    for (const CreditsLine& line : credits.lines())
        for (const std::string& row : line.rows) tags = tags || row.find('<') != std::string::npos;
    check(!tags, "no tag is left in the text");

    Image picture(Credits::kWidth, Credits::kHeight);
    size_t with_text = 0, pictures = 0;
    // Every second of them; each film runs for more than three.
    const double length = credits.length();
    for (int t = 0; t < length; ++t, ++pictures) {
        credits.draw(t, picture);
        with_text += written(picture) > 50;
        if (const char* folder = std::getenv("STARTOPIA_SHOTS"))
            if (t == 65) check(write_bmp(std::string(folder) + "/credits.bmp", picture), "write credits");
    }
    check(with_text * 10 > pictures * 8, "text for nearly all of the time");
    check(credits.films() == 5, "all five films were shown: " + std::to_string(credits.films()));
    credits.draw(length, picture);
    check(written(picture) == 0, "no text is left at the end");
}

RE_TEST_DATA(credits_start_dark_and_jump) {
    Credits credits(game_dir + "/app", "German");
    check(credits.lines().size() > 100, "a language without credits of its own shows the English ones");
    Image picture(Credits::kWidth, Credits::kHeight);
    credits.draw(0, picture);
    check(!black(picture) && written(picture) == 0, "stars, but no text yet");
    // Begun in the middle they show the same as when watched up to there.
    Credits watched(game_dir + "/app", "German"), jumped(game_dir + "/app", "German");
    Image other(Credits::kWidth, Credits::kHeight);
    for (int t = 0; t <= 200; ++t) watched.draw(t / 2.0, picture);
    jumped.draw(100, other);
    check(picture.px == other.px, "the same picture after a jump");
}
