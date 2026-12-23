// The credits without a window: their lines, their films and their end.
#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include <re/test.h>

#include "formats/tfa.h"
#include "gfx/bmp.h"
#include "gfx/frame.h"
#include "menu/credits.h"
#include "menu/front_end.h"
#include "menu/opening.h"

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

RE_TEST_DATA(credits_opening_scene) {
    check(CreditsOpening::plays_in("English") && !CreditsOpening::plays_in("German"), "only where Arona's speech is");
    const std::string app = game_dir + "/app";
    const CreditsOpening opening(app);
    // Measured in a recording of the original: the speech after 31 to 32 seconds, black 53 later.
    check(opening.speech() > 30 && opening.speech() < 32, "speech at " + std::to_string(opening.speech()));
    const double after = opening.length() - opening.speech();
    check(after > 52.5 && after < 53.5, "then " + std::to_string(after));

    check(opening.light(0) == 0 && opening.light(opening.risen()) == 1, "out of the dark");
    check(opening.light(opening.length() - 2.1) == 1 && opening.light(opening.length()) == 0, "and back");
    const double t = opening.speech();
    check(opening.camera(0).position.y == 1300 && opening.camera(t + 19.6).position.y < 1005, "Arona comes closer");
    check(opening.camera(t + 19.6).yaw == 0 && opening.camera(t + 19.7).yaw == 14, "a cut");
    check(opening.camera(t + 30.1).pitch == 270 && opening.camera(opening.length()).position.y == 1300, "above, away");

    double before = 0;
    for (const CreditsOpening::Cue& cue : opening.cues()) {
        check(cue.at >= before && cue.at <= opening.speech(), "in order: " + cue.file);
        before = cue.at;
        check(!decode_tfa(read_file(app + "/" + cue.file)).samples.empty(), "can be heard: " + cue.file);
    }
}

RE_TEST_DATA(credits_opening_picture) {
    const CreditsOpening opening(game_dir + "/app");
    const auto picture = [&](double seconds) {
        Frame frame;
        frame.triangles = opening.scene(seconds);
        Image out(640, 480);
        compose(frame, out);
        return out;
    };
    const auto green = [](const Image& p) {
        return std::count_if(p.px.begin(), p.px.end(), [](uint32_t c) { return (c >> 8 & 255) > 90; });
    };
    check(black(picture(0)) && black(picture(opening.length())), "black at both ends");
    const Image speech = picture(opening.speech() + 24);
    check(green(picture(8)) < green(speech) / 4, "the dome is dim, Arona close by is not");
    if (const char* folder = std::getenv("STARTOPIA_SHOTS"))
        check(write_bmp(std::string(folder) + "/credits-opening.bmp", speech), "write the opening");
}

RE_TEST(the_last_mission_ends_the_campaign) {
    for (const int folder : {0, 1, 2, 3, 11, 12, 5, 6, 7, 8, 30, 98})
        check(!ends_campaign(folder), "goes on after " + std::to_string(folder));
    check(ends_campaign(9), "over after folder 9");
}

RE_TEST(music_fades_from_where_it_was) {
    Audio loop;
    loop.channels = 2, loop.rate = 4;
    loop.samples = {100, -100, 200, -200, 300, -300};
    const Audio out = faded(loop, 0.5, 1);
    check(out.rate == 4 && out.channels == 2 &&
              out.samples == std::vector<int16_t>{300, -300, 75, -75, 100, -100, 75, -75},
          "third frame first, then round again and quieter");
}
