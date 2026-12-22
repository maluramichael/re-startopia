// The credits: text that climbs away over a tilted plane, stars and the silent films credits*.bik behind it. The
// original's Credits::Draw (0x49BAE0). No window: seconds go in, a picture comes out.
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "formats/bink.h"
#include "gfx/canvas.h"

namespace startopia {

// A line of credits.txt, wrapped as the original does it.
struct CreditsLine {
    std::vector<std::string> rows;  // at least one, empty for a blank line
    float scale = 1;                // <big> 1.5, <small> 0.7
    bool scene = false;             // <scene>: the next film starts when this line comes in
    float top = 0;                  // on the plane, from the first line down
};

class Credits {
public:
    // The band the original keeps between two black bars, in its 640x480.
    static constexpr int kWidth = 640, kHeight = 290;

    // language: a folder of text/; without a credits.txt of its own it shows the English one.
    Credits(const std::string& game_dir, const std::string& language);

    // Seconds from the start until the last line is gone.
    double length() const;
    // The band at that moment, over the whole of target. seconds must not go back.
    void draw(double seconds, Image& target);
    const std::vector<CreditsLine>& lines() const { return lines_; }
    // Films opened so far that could be shown.
    int films() const { return films_; }

private:
    struct Star {
        float x, y, speed;
    };
    struct Scene {
        double start;      // seconds
        const char* film;  // in the folder Intro, none for a scene without one
    };

    void add(std::string line);
    void draw_film(double seconds, Image& target);
    void draw_stars(double seconds, Image& target);
    void draw_text(double seconds, Image& target);

    std::string dir_;
    Font font_;
    std::vector<CreditsLine> lines_;
    std::vector<std::vector<Image>> strips_;  // by line and row, made when the line comes in
    std::vector<Star> stars_;
    std::vector<Scene> scenes_;
    size_t next_scene_ = 0;
    std::unique_ptr<BinkFilm> film_;
    Image picture_;  // of the film
    double film_start_ = 0;
    int films_ = 0;
    int dark_from_ = 0, dark_to_ = kWidth;  // the columns no film covers
};

}  // namespace startopia
