#include "menu/credits.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <exception>
#include <iterator>

#include <re/log.h>

#include "core/bytes.h"
#include "formats/text.h"
#include "formats/tga.h"
#include "world/effects.h"

namespace startopia {
namespace {

// The original counts in rounds of 166 ms (0x49BB30).
constexpr double kRound = 0.166;
constexpr float kPerRound = 10;                    // CREDITS_SCROLL_RATE
constexpr float kLineHeight = 80;                  // CREDITS_LINE_SPACING, times the line's scale
constexpr float kEnter = 300, kLeave = 2000;       // a line is drawn while its top lies between them
constexpr int kLastRound = 200;                    // the credits never end before it
constexpr float kPixelWide = 0.005f * 846;         // a pixel of the font on the plane: scale x 2 x CREDITS_WIDTH
constexpr float kRowHigh = 0.005f * 17 * 950;      // the font's whole cell: 17 units of a quad 950 long
constexpr float kWrap = 1.4f / 0.005f;             // pixels of the font in a row at scale 1 (CREDITS_FONT 0.7)
constexpr float kShadow = 1.01f, kShadowDown = 2;  // CREDITS_SHADOW_SCALE
constexpr uint32_t kColour = 0xE6FF40;
// The camera over the plane. Focal length: CAMERA_LENS. Tilt and height are fitted to a recording of the original
// (docs/architecture.md, Credits).
constexpr float kFocal = 554, kTiltSin = 0.6438f, kTiltCos = 0.7652f, kAbove = 736;
constexpr int kCell = 42, kStars = 500;
constexpr int kReveal = 12;  // pictures in which a film is uncovered, and covered at its end

// By the number of the scene, 0: none (0x49BEF3).
constexpr const char* kFilms[] = {nullptr,         "credits3a.bik", nullptr, "credits3b.bik",
                                  "credits3c.bik", "credits2.bik",  nullptr, "credits1.bik"};

// The first film waits for the opening of the credits, every other one for a fade of 24 rounds.
constexpr int kFirstFilm = 85, kFade = 24;

uint32_t scaled(uint32_t texel, uint32_t rgb) {
    uint32_t out = texel & 0xFF000000u;
    for (int shift = 0; shift < 24; shift += 8) out |= ((texel >> shift & 255) * (rgb >> shift & 255) / 255) << shift;
    return out;
}

// The mean of the texels under a square, as the smaller levels of a texture show it; a side of one texel blends
// neighbours like a linear filter.
uint32_t mean(const Image& t, float u, float v, float side) {
    const float left = u - side / 2, right = u + side / 2, top = v - side / 2, bottom = v + side / 2;
    float sum[4] = {};
    for (int y = std::max(0, static_cast<int>(std::floor(top))); y < std::min<float>(bottom, static_cast<float>(t.h));
         ++y) {
        const float high = std::min(bottom, y + 1.0f) - std::max(top, static_cast<float>(y));
        for (int x = std::max(0, static_cast<int>(std::floor(left)));
             x < std::min<float>(right, static_cast<float>(t.w)); ++x) {
            const float part = high * (std::min(right, x + 1.0f) - std::max(left, static_cast<float>(x)));
            const uint32_t texel = t.at(x, y);
            for (int i = 0; i < 4; ++i) sum[i] += part * static_cast<float>(texel >> (8 * i) & 255);
        }
    }
    uint32_t out = 0;
    for (int i = 0; i < 4; ++i)
        out |= std::min(255u, static_cast<uint32_t>(std::lround(sum[i] / (side * side)))) << (8 * i);
    return out;
}

}  // namespace

Credits::Credits(const std::string& game_dir, const std::string& language)
    : dir_(game_dir), font_(decode_tga(read_file(game_dir + "/data/titlefont1.tga")), kCell) {
    const Bytes text = read_file(text_file(game_dir, language, "credits.txt"));
    // Like the original: a line ends with '\r', what follows the last one is not shown.
    std::string line;
    for (const uint8_t c : text) {
        if (c == '\r') {
            add(line);
            line.clear();
        } else if (c != '\n') {
            line += static_cast<char>(c);
        }
    }
    strips_.resize(lines_.size());

    int number = 0;
    for (const CreditsLine& l : lines_) {
        if (!l.scene) continue;
        ++number;
        const double enters = (kEnter + l.top) / kPerRound;
        const double start = number == 1 ? std::max<double>(enters, kFirstFilm) : enters + kFade;
        scenes_.push_back({start * kRound, number < static_cast<int>(std::size(kFilms)) ? kFilms[number] : nullptr});
    }

    Random random{1};
    for (int i = 0; i < kStars; ++i)
        stars_.push_back({static_cast<float>(random.next(0x7FFF) % kWidth),
                          static_cast<float>(random.next(0x7FFF) % kHeight),
                          static_cast<float>(random.next(255)) * 0.01f});
}

void Credits::add(std::string line) {
    CreditsLine out;
    if (!line.empty() && line[0] == '<') {
        const size_t end = line.find('>');
        if (end == std::string::npos) return;
        std::string tag = line.substr(1, end - 1);
        std::transform(tag.begin(), tag.end(), tag.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (tag == "big") out.scale = 1.5f;
        if (tag == "small") out.scale = 0.7f;
        out.scene = tag == "scene";
        line.erase(0, end + 1);
    }
    // The font has no curly apostrophe, only a stroke in its place.
    std::replace(line.begin(), line.end(), '\x92', '\'');
    std::string row;
    for (size_t at = 0; at < line.size();) {
        const size_t start = line.find_first_not_of(' ', at);
        if (start == std::string::npos) break;
        const size_t end = std::min(line.find(' ', start), line.size());
        const std::string word = line.substr(start, end - start), longer = row.empty() ? word : row + " " + word;
        if (!row.empty() && static_cast<float>(font_.width(longer)) >= kWrap / out.scale) {
            out.rows.push_back(row);
            row = word;
        } else {
            row = longer;
        }
        at = end;
    }
    if (!row.empty() || out.rows.empty()) out.rows.push_back(row);
    if (!lines_.empty()) {
        const CreditsLine& last = lines_.back();
        out.top = last.top + kLineHeight * last.scale * static_cast<float>(last.rows.size());
    }
    lines_.push_back(std::move(out));
}

double Credits::length() const {
    const double gone = lines_.empty() ? 0 : (kLeave + lines_.back().top) / kPerRound;
    return std::max<double>(gone, kLastRound) * kRound;
}

void Credits::draw(double seconds, Image& target) {
    std::fill(target.px.begin(), target.px.end(), 0xFF000000u);
    draw_film(seconds, target);
    draw_stars(seconds, target);
    draw_text(seconds, target);
}

void Credits::draw_film(double seconds, Image& target) {
    dark_from_ = 0, dark_to_ = kWidth;
    for (; next_scene_ < scenes_.size() && seconds >= scenes_[next_scene_].start; ++next_scene_) {
        const Scene& scene = scenes_[next_scene_];
        // A film still running keeps the next one from starting; one that is damaged or missing is left out.
        if (!scene.film || (film_ && scene.start < film_start_ + film_->pictures() / film_->rate())) continue;
        try {
            film_ = std::make_unique<BinkFilm>(read_file(dir_ + "/Intro/" + scene.film));
            film_start_ = scene.start;
            ++films_;
        } catch (const std::exception& e) {
            re::log_line("%s left out: %s", scene.film, e.what());
            film_ = nullptr;
        }
    }
    if (!film_) return;
    const int due = static_cast<int>((seconds - film_start_) * film_->rate()) + 1, all = film_->pictures();
    if (due > all) {
        film_ = nullptr;
        return;
    }
    try {
        if (film_->decoded() < due) {
            while (film_->decoded() < due) film_->next();
            film_->draw(picture_);
        }
    } catch (const std::exception& e) {
        re::log_line("film of the credits broken off: %s", e.what());
        film_ = nullptr;
        return;
    }
    // Uncovered from the left, in the end covered from the left.
    const int from = due > all - kReveal ? kWidth - kWidth * (all - due) / kReveal : 0;
    const int to = kWidth * std::min(due, kReveal) / kReveal;
    if (from > 0)
        dark_from_ = 0, dark_to_ = from;
    else
        dark_from_ = to, dark_to_ = kWidth;
    for (int y = 0; y < target.h; ++y) {
        const int sy = y * picture_.h / target.h;
        for (int x = from * target.w / kWidth; x < to * target.w / kWidth; ++x)
            target.at(x, y) = picture_.at(x * picture_.w / target.w, sy) | 0xFF000000u;
    }
}

void Credits::draw_stars(double seconds, Image& target) {
    const float zoom = static_cast<float>(target.w) / kWidth;
    for (const Star& star : stars_) {
        constexpr float kSpan = kWidth + 10;
        float x = std::fmod(star.x - static_cast<float>(seconds) * 25 * star.speed, kSpan);
        if (x < 0) x += kSpan;
        if (x < static_cast<float>(dark_from_) || x >= static_cast<float>(dark_to_)) continue;
        const uint32_t light = static_cast<uint32_t>(star.speed * 100);
        const int px = static_cast<int>(x * zoom), py = static_cast<int>(star.y * zoom);
        const int size = std::max(1, static_cast<int>(zoom * (star.speed + 1) / 2));
        for (int row = py; row < std::min(py + size, target.h); ++row)
            for (int col = px; col < std::min(px + size, target.w); ++col)
                target.at(col, row) = 0xFF000000u | light * 0x010101u;
    }
}

void Credits::draw_text(double seconds, Image& target) {
    const float zoom = static_cast<float>(target.w) / kWidth, middle = static_cast<float>(target.h) / 2;
    const auto scroll = static_cast<float>(seconds / kRound * kPerRound);
    // How far ahead on the plane a row of the picture looks; the plane is level from left to right, so all of the row.
    struct View {
        float ahead = 0, distance = 0;
    };
    const auto look = [&](float y) {
        const float slope = (y - middle) / zoom / kFocal;
        const float ahead = kAbove * (kTiltCos - slope * kTiltSin) / (slope * kTiltCos + kTiltSin);
        return View{ahead, ahead * kTiltCos + kAbove * kTiltSin};
    };
    std::vector<View> views;
    for (int y = 0; y <= target.h; ++y) views.push_back(look(static_cast<float>(y)));

    for (size_t i = 0; i < lines_.size(); ++i) {
        const CreditsLine& line = lines_[i];
        const float ahead = scroll - line.top;  // of its upper edge
        if (ahead > kLeave) {
            strips_[i].clear();
            continue;
        }
        if (ahead <= kEnter) break;
        if (strips_[i].empty())
            for (const std::string& row : line.rows) strips_[i].push_back(font_.strip(row));
        for (const bool shadow : {true, false}) {
            const float scale = line.scale * (shadow ? kShadow : 1);
            for (size_t r = 0; r < strips_[i].size(); ++r) {
                const Image& strip = strips_[i][r];
                if (!strip.w) continue;
                const float top = ahead - (shadow ? kShadowDown : 0) - kRowHigh * scale * static_cast<float>(r);
                const float texels = kCell / (kRowHigh * scale);  // of the font per unit of the plane, downwards
                for (int y = 0; y < target.h; ++y) {
                    const View& upper = views[static_cast<size_t>(y)];
                    const View& lower = views[static_cast<size_t>(y) + 1];
                    const float v0 = (top - upper.ahead) * texels, v1 = (top - lower.ahead) * texels;
                    if (v1 <= 0 || v0 >= kCell) continue;
                    // Pixels of the font per pixel of the picture.
                    const float across = (upper.distance + lower.distance) / 2 / (kFocal * zoom) / (kPixelWide * scale);
                    // The original's card blurs both ways by the denser one: far lines grow dim.
                    const float side = std::max({across, v1 - v0, 1.0f});
                    const float half = static_cast<float>(strip.w) / 2 / across, centre = target.w / 2.0f;
                    const int x0 = std::max(0, static_cast<int>(centre - half - 1));
                    const int x1 = std::min(target.w, static_cast<int>(centre + half + 2));
                    for (int x = x0; x < x1; ++x) {
                        const float u = (static_cast<float>(x) + 0.5f - centre + half) * across;
                        const uint32_t texel = mean(strip, u, (v0 + v1) / 2, side);
                        if (texel >> 24) target.at(x, y) = over(target.at(x, y), scaled(texel, shadow ? 0 : kColour));
                    }
                }
            }
        }
    }
}

}  // namespace startopia
