#include "films.h"

#include <algorithm>
#include <chrono>
#include <exception>
#include <memory>
#include <thread>

#include <re/log.h>
#include <re/viewport.h>

#include "core/clock.h"
#include "formats/bink.h"
#include "platform/audio.h"
#include "platform/files.h"

namespace startopia {
namespace {

struct Loaded {
    std::unique_ptr<BinkFilm> film;  // none if it cannot be shown
    Audio sound;
};

Loaded load(const std::string& file) {
    Loaded out;
    try {
        out.film = std::make_unique<BinkFilm>(read_file(file));
        out.sound = out.film->sound();
    } catch (const std::exception& e) {
        re::log_line("%s left out: %s", file.c_str(), e.what());
        out.film = nullptr;
    }
    return out;
}

// Reads a film on a thread of its own.
class Reading {
public:
    explicit Reading(const std::string& file) : thread_([this, file] { loaded_ = load(file); }) {}
    ~Reading() {
        if (thread_.joinable()) thread_.join();
    }
    Reading(const Reading&) = delete;
    Reading& operator=(const Reading&) = delete;

    Loaded take() {
        thread_.join();
        return std::move(loaded_);
    }

private:
    Loaded loaded_;
    std::thread thread_;  // after what it writes to
};

bool play(const std::string& name, Loaded loaded, double seconds, float level, Window& window, Renderer& renderer) {
    BinkFilm& film = *loaded.film;
    const bool has_sound = !loaded.sound.samples.empty();
    const double length = film.pictures() / film.rate();
    Image picture;
    WindowSize drawn;
    int shown = 0;
    bool left = false;
    Voice voice;
    voice.set_level(level);
    voice.play(std::move(loaded.sound), false);
    const double start = clock_seconds();
    while (window.is_open() && !left) {
        window.pump([&](const Input& input) { left = left || leaves_film(input); });
        const double now = clock_seconds() - start;
        if (now >= length || (seconds > 0 && now >= seconds)) break;
        // The sound runs by itself; a picture that comes too late is decoded, since the next needs it, but not shown.
        const int due = std::min(film.pictures(), static_cast<int>(now * film.rate()) + 1);
        const WindowSize size = window.client_size();
        if (film.decoded() == due && size.w == drawn.w && size.h == drawn.h) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }
        try {
            while (film.decoded() < due) film.next();
        } catch (const std::exception& e) {
            re::log_line("film %s broken off: %s", name.c_str(), e.what());
            break;
        }
        drawn = size;
        if (size.w <= 0 || size.h <= 0) continue;  // minimised
        film.draw(picture);
        renderer.draw(picture, re::fit_view(picture.w, picture.h, size.w, size.h, false), nullptr);
        ++shown;
    }
    const double heard = voice.played();
    re::log_line("film %s: %d of %d pictures, %d shown, %.1f s of its sound mixed%s", name.c_str(), film.decoded(),
                 film.pictures(), shown, heard, left ? ", left by the player" : "");
    return !has_sound || heard > 0;
}

}  // namespace

const std::vector<std::string>& intro_films() {
    static const std::vector<std::string> films = {"eidos.bik", "startopia.bik"};
    return films;
}

bool leaves_film(const Input& input) {
    return input.kind == Input::Kind::kPress || input.kind == Input::Kind::kCancel ||
           input.kind == Input::Kind::kEscape ||
           (input.kind == Input::Kind::kChar && (input.c == '\r' || input.c == ' '));
}

bool play_films(const std::vector<std::string>& files, double seconds, Window& window, Renderer& renderer,
                float level) {
    bool all_heard = true;
    std::unique_ptr<Reading> next;
    for (size_t i = 0; i < files.size() && window.is_open(); ++i) {
        Loaded now = next ? next->take() : load(files[i]);
        // Reading a long film takes about a second, so it is done while the one before runs.
        next = i + 1 < files.size() ? std::make_unique<Reading>(files[i + 1]) : nullptr;
        if (!now.film) continue;
        const std::string name = files[i].substr(files[i].find_last_of('/') + 1);
        all_heard = play(name, std::move(now), seconds, level, window, renderer) && all_heard;
    }
    return all_heard;
}

}  // namespace startopia
