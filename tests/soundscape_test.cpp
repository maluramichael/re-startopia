#include <algorithm>
#include <cmath>
#include <set>
#include <string>

#include <re/test.h>

#include "platform/audio.h"
#include "platform/files.h"
#include "platform/mixer.h"
#include "world/soundscape.h"

using namespace startopia;
using re::test::check;

namespace {

const char* const kList = "#\r\n# a comment\r\ndeck0 :One.wav\r\ndeck0 :Two22k\r\n\r\ndeck1 :Mid.wav\r\n";

SoundView on(int deck, float y = 4096, float height = 1250) {
    return {deck, false, y, -height};
}

const Soundscape::Layer* find(const std::vector<Soundscape::Layer>& layers, const std::string& part) {
    const auto at = std::find_if(layers.begin(), layers.end(), [&](const Soundscape::Layer& layer) {
        return layer.file.find(part) != std::string::npos;
    });
    return at == layers.end() ? nullptr : &*at;
}

}  // namespace

RE_TEST(music_of_a_deck_goes_on_where_it_was_left) {
    Soundscape plan(kList, 1);
    const auto first = plan.music(0, on(0), false, 0);
    check(first && first->from == 0 && !first->loop, "a track of the sub deck starts");
    check(first->file == "music/One.TFA" || first->file == "music/Two22k.TFA", "its file");
    check(!plan.music(1, on(0), true, 1), "it plays on");

    const auto middle = plan.music(20, on(1), true, 27);
    check(middle && middle->file == "music/Mid.TFA" && middle->from == 0, "the middle deck has its own");
    const auto back = plan.music(30, on(0), true, 5);
    check(back && back->file == first->file && back->from == 20, "27 s in, taken up at the step of 10 s before");

    // A track that has run out: the next look, 5 s after the last start, takes another one.
    check(!plan.music(34, on(0), false, 0), "not yet");
    const auto other = plan.music(35, on(0), false, 0);
    check(other && other->file != first->file && other->from == 0, "another track");

    plan.leave(true, 41);
    const auto again = plan.music(50, on(0), false, 0);
    check(again && again->file == other->file && again->from == 40, "after the menus it goes on as well");
}

RE_TEST(music_outside_is_the_one_of_space) {
    Soundscape plan(kList, 1);
    check(plan.music(0, on(2, 30000), false, 0)->file == "music/outside.TFA", "a camera outside the tube");
    // The bio deck has no track in this list, and the other decks have no outside.
    check(!plan.music(1, on(2), true, 25), "inside the tube");
    check(plan.music(2, on(2, 30000), false, 0)->from == 20, "space goes on where it was");
    const auto sub = plan.music(3, on(0, 30000), true, 25);
    check(sub && sub->file != "music/outside.TFA", "the sub deck is never outside");
    SoundView exterior = on(0);
    exterior.exterior = true;
    check(plan.music(4, exterior, true, 3)->loop, "the exterior view is");
}

RE_TEST(ambient_sounds_follow_deck_and_height) {
    Soundscape plan(kList, 1);
    double time = 0;
    const auto run = [&](const SoundView& view, double seconds) {
        std::vector<Soundscape::Layer> layers;
        for (int pass = static_cast<int>(seconds / 0.05); pass >= 0; --pass, time += 0.05)
            layers = plan.ambience(time, view);
        return layers;
    };
    auto layers = run(on(0, 4096, 100), 1);
    check(find(layers, "techdeck/BACKGROUNDHUM")->volume == 1, "the hum");
    check(find(layers, "techdeck/BUSTLE")->volume == 1, "people low down");
    check(find(layers, "techdeck/SHIPAMB2LOOP")->volume == 0, "no air low down");
    layers = run(on(0, 4096, 2350), 1);
    check(find(layers, "techdeck/BUSTLE")->volume == 0, "no people high up");
    check(find(layers, "techdeck/SHIPAMB2LOOP")->volume == 1, "the air high up");

    // One effect at a time, none before the first 5 s.
    check(layers.size() == 3, "no effect yet");
    layers = run(on(0, 4096, 2350), 5);
    check(layers.size() == 4 && !layers.back().loop && layers.back().volume == 1, "an effect");
    const std::string shot = layers.back().file;
    check(run(on(0, 4096, 2350), 6).size() == 4, "no second one beside it");
    plan.ended(shot);
    check(run(on(0, 4096, 2350), 0.1).size() == 3, "over");

    layers = run(on(1), 0.2);
    check(find(layers, "fundeck/BACKGROUNDHUM")->volume < 1 && find(layers, "techdeck/BACKGROUNDHUM")->volume < 1,
          "one comes while the other goes");
    layers = run(on(1), 1);
    check(!find(layers, "techdeck/"), "the sub deck is gone");
    layers = run(on(2, 30000), 1);
    check(layers.empty(), "silence in space");

    std::set<std::string> shots;
    for (int i = 0; i < 40; ++i) {
        layers = run(on(2), 5.1);
        if (const Soundscape::Layer* bird = find(layers, "BIOBACK")) shots.insert(bird->file), plan.ended(bird->file);
        if (const Soundscape::Layer* bird = find(layers, "bioback")) shots.insert(bird->file), plan.ended(bird->file);
    }
    check(shots.size() == 4, "the four of the bio deck");
}

RE_TEST(bio_deck_layers_follow_the_ground_and_the_water) {
    Soundscape plan(kList, 1);
    double time = 0;
    std::vector<Soundscape::Layer> layers;
    const auto run = [&](const SoundGround& ground) {
        SoundView view = on(2);
        view.ground = ground;
        for (int pass = 0; pass < 20; ++pass, time += 0.05) layers = plan.ambience(time, view);
    };
    const auto volume = [&](const char* name) {
        const Soundscape::Layer* layer = find(layers, std::string("biodeck/") + name + ".TFA");
        return layer ? layer->volume : -1.0f;
    };
    run({0, 0, 0, 0});  // cold and dry, near
    check(volume("COLDDRY") == 1 && volume("HOTDRY") < 0 && volume("WATER") < 0, "cold dry land");
    run({1000, 255, 255, 0});
    check(volume("hotwet") == 0.2f && volume("COLDDRY") < 0, "another ground, far off");
    run({0, 128, 128, 225});  // half way in
    check(std::abs(volume("WATER") - 0.5f) < 1e-6 && std::abs(volume("MEDMED") - 0.5f) < 1e-6, "shallow water");
    run({0, 128, 128, 400});
    check(volume("WATER") == 1 && volume("MEDMED") < 0, "deep water alone");
    run({225, 128, 128, 0});
    check(std::abs(volume("MEDMED") - 0.7f) < 1e-6, "the original's climb between 150 and 300");
    for (int pass = 0; pass < 20; ++pass, time += 0.05) layers = plan.ambience(time, on(2));
    check(volume("MEDMED") < 0 && volume("BACKGROUNDHUM") == 1, "no ground in view, the hum stays");
}

RE_TEST(bio_deck_ground_is_where_the_camera_looks) {
    Land land;
    Camera camera;
    camera.position = {2056, 4096, -2000};
    camera.pitch = 512;  // straight down
    auto ground = sound_ground(camera, land);
    check(ground && ground->water == 0, "flat dry land");
    // 2000 down to the floor, the ears 3000 ahead but not below it.
    check(ground && std::abs(ground->ears) <= 32, "ears on the ground");
    land.add_water(2056 / 256, 4096 / 256, 3000);
    ground = sound_ground(camera, land);
    check(ground && ground->water > 3, "water under the view");
    camera.pitch = 0;  // level along the axis, off the side of the deck
    check(!sound_ground(camera, land), "nothing in view");
}

// Every file the plan can ask for is in the game.
RE_TEST_DATA(soundscape_files_are_there) {
    const std::string sfx = game_dir + "/app/data/sfx/";
    const Bytes list = read_file(sfx + "music/music.txt");
    Soundscape plan(std::string(list.begin(), list.end()), 1);
    std::set<std::string> files;
    double time = 0;
    for (const SoundView view : {on(0), on(1), on(2), on(2, 30000)})
        for (int i = 0; i < 200; ++i, time += 5.1) {
            if (const auto track = plan.music(time, view, false, 0)) files.insert(track->file);
            SoundView looking = view;
            // Every climate and water.
            looking.ground =
                SoundGround{0, static_cast<uint8_t>(i % 3 * 127), static_cast<uint8_t>(i / 3 % 3 * 127), i % 2 * 100};
            for (const Soundscape::Layer& layer : plan.ambience(time, looking)) {
                files.insert(layer.file);
                if (!layer.loop) plan.ended(layer.file);
            }
        }
    // 7, 5 and 5 tracks of music.txt, outside.TFA, 3, 3 and 1 loops, 4, 3 and 4 effects, 9 climates and the water.
    check(files.size() == 17 + 1 + 7 + 11 + 10, "every file: " + std::to_string(files.size()));
    for (const std::string& file : files) check(path_exists(sfx + file), file);
}

// A voice starts where it is told, and its volume counts in the sum.
RE_TEST(voice_starts_in_the_middle_and_takes_a_volume) {
    recording_mixer() = std::make_unique<Mixer>();
    Audio audio;
    audio.channels = 1, audio.rate = 100;
    audio.samples = {1000, 1000, 1000, 1000, 2000, 2000, 2000, 2000};
    Voice voice;
    voice.play(audio, false, 0.04);
    voice.set_volume(0.5f);
    int16_t out[4] = {};
    recording_mixer()->render(out, 2, 100);
    check(out[0] == 1000 && out[1] == 1000, "half of the second half");
    check(voice.playing() && std::abs(voice.played() - 0.06) < 1e-9, "6 of 8 frames");
    recording_mixer()->render(out, 2, 100);
    check(!voice.playing(), "at its end");
    voice.stop();
    recording_mixer() = nullptr;
}

// Twice the pitch takes two frames where one was taken, half the pitch half of one.
RE_TEST(voice_plays_faster_and_slower_with_its_pitch) {
    for (const float pitch : {1.0f, 2.0f, 0.5f}) {
        recording_mixer() = std::make_unique<Mixer>();
        Audio audio;
        audio.channels = 1, audio.rate = 100;
        for (int i = 0; i < 16; ++i) audio.samples.push_back(static_cast<int16_t>(i * 100));
        Voice voice;
        voice.play(audio, true);
        voice.set_pitch(pitch);
        int16_t out[8] = {};
        recording_mixer()->render(out, 4, 100);
        for (int i = 0; i < 4; ++i)
            check(out[i * 2] == static_cast<int16_t>(static_cast<float>(i) * 100 * pitch),
                  "frame " + std::to_string(i) + " at pitch " + std::to_string(pitch));
        check(std::abs(voice.played() - 0.04 * pitch) < 1e-9, "as far into the sound");
        voice.stop();
        recording_mixer() = nullptr;
    }
}

// The player's volume counts for what already sounds and for what comes after.
RE_TEST(voice_keeps_the_players_level) {
    recording_mixer() = std::make_unique<Mixer>();
    Audio audio;
    audio.channels = 1, audio.rate = 100;
    audio.samples = {1000, 1000, 1000, 1000};
    Voice voice;
    voice.set_level(0.5f);
    int16_t out[2] = {};
    voice.play(audio, true);
    recording_mixer()->render(out, 1, 100);
    check(out[0] == 500, "a new sound starts with it");
    voice.set_volume(0.5f);
    recording_mixer()->render(out, 1, 100);
    check(out[0] == 250, "on top of the volume");
    voice.set_level(0);
    recording_mixer()->render(out, 1, 100);
    check(out[0] == 0, "heard at once");
    voice.set_level(1);
    recording_mixer()->render(out, 1, 100);
    check(out[0] == 500, "and the volume is still there");
    voice.stop();
    recording_mixer() = nullptr;
}

// -showcase-nomusic: a muted voice adds nothing, and runs as before.
RE_TEST(muted_voice_plays_without_a_sound) {
    recording_mixer() = std::make_unique<Mixer>();
    Audio audio;
    audio.channels = 1, audio.rate = 100;
    audio.samples = {1000, 1000, 1000, 1000};
    Voice voice;
    voice.mute();
    voice.play(audio, false);
    voice.set_volume(0.5f);
    int16_t out[4] = {1, 1, 1, 1};
    recording_mixer()->render(out, 2, 100);
    check(out[0] == 0 && out[3] == 0, "silent, whatever volume is asked for");
    check(voice.playing() && std::abs(voice.played() - 0.02) < 1e-9, "it plays on");
    voice.stop();
    recording_mixer() = nullptr;
}
