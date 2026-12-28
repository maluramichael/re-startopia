#include "world/land.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "core/archive.h"
#include "world/class_data.h"

namespace startopia {
namespace {

constexpr double kPi = 3.14159265358979323846;

// The exe's table of 1025 floats (0x7B03BC) is sin(pi * k / 1024) to six places; the land takes every 32nd entry.
double ridge(int row) {
    return static_cast<double>(static_cast<float>(std::round(std::sin(kPi * row / 32) * 1e6) / 1e6));
}

// __ftol: towards zero.
int ftol(double v) {
    return static_cast<int>(v);
}

int clamp_byte(int v) {
    // The original's test: 255 and above give 255, 0 and below give 0.
    return v >= 255 ? 255 : v <= 0 ? 0 : v;
}

// The original's delay of a spot of the brush: its squared distance times 1/12 (0x7438E0).
constexpr float kDelayPerDistance = 0.0833333358168602f;
// Below this a brush amount counts as zero: smoothing (0x7438E4).
constexpr float kSmoothBelow = 0.001f;

}  // namespace

LandTuning LandTuning::from(const ClassData& data) {
    LandTuning t;
    const auto number = [&data](const char* name, int& into) {
        if (data.tuning.count(name)) into = data.number(name);
    };
    const auto real = [&data](const char* name, float& into) {
        if (data.tuning.count(name)) into = static_cast<float>(data.real(name));
    };
    number("LAND_MAX_HEIGHT_CENTER", t.max_height_center);
    number("LAND_MAX_HEIGHT_EDGES", t.max_height_edges);
    number("LAND_MAX_WATER_CENTER", t.max_water_center);
    number("LAND_MAX_WATER_EDGES", t.max_water_edges);
    number("LAND_MIN_HEIGHT", t.min_height);
    number("ALT_SCALER", t.alt_scaler);
    number("LAND_HEIGHT_TEMP_OFFSET", t.temperature_offset);
    number("LAND_HEIGHT_MOIST_OFFSET", t.humidity_offset);
    number("LAND_HEIGHT_TEMP_SCALER", t.temperature_scaler);
    number("LAND_HEIGHT_MOIST_SCALER", t.humidity_scaler);
    number("LAND_SWELL_TIME", t.swell_time);
    number("LAND_UNDELAY", t.undelay);
    number("LAND_WATER_PROCESSING", t.water_processing);
    real("LAND_VIOLENCE_HEIGHT", t.violence_height);
    real("LAND_VIOLENCE_WATER", t.violence_water);
    real("LAND_VIOLENCE_MOIST", t.violence_humidity);
    real("LAND_VIOLENCE_TEMP", t.violence_temperature);
    real("LAND_RAISE_RADIUS", t.raise_radius);
    real("LAND_RAISE_RADIUS_MIN", t.raise_radius_min);
    return t;
}

Land::Land(const LandTuning& tuning)
    : tuning_(tuning),
      cells_(static_cast<size_t>(kLandRows * kLandColumns)),
      queued_(static_cast<size_t>(kLandRows * kLandColumns), 0) {
    for (int row = 0; row < kLandRows; ++row) {
        const double share = ridge(row);
        edge_height_[static_cast<size_t>(row)] =
            ftol((tuning_.max_height_center - tuning_.max_height_edges) * share) + tuning_.max_height_edges;
        edge_water_[static_cast<size_t>(row)] =
            ftol((tuning_.max_water_center - tuning_.max_water_edges) * share) + tuning_.max_water_edges;
    }
}

Land Land::generate(uint32_t seed, const LandTuning& tuning) {
    Land land(tuning);
    LevelRandom random{seed};
    random.next();  // the mission loader's draw
    const auto at = [&land](int x, int y) -> LandCell& { return land.cell(index(x, y & 31)); };
    const auto draw = [&random] { return (random.next() & 0x1fff) - 0xfff; };

    for (int step = 32; step > 1; step >>= 1) {
        const int half = step >> 1;
        for (int y0 = 0; y0 < 32; y0 += step) {
            const int y1 = y0 + step, ym = y0 + half;
            for (int x0 = 0; x0 < kLandColumns; x0 += step) {
                const int x1 = x0 + step, xm = x0 + half;
                const int height_scale = tuning.alt_scaler * half;
                const int other_scale = half * 8;
                // The height of a spot is noise plus the mean of the corners; the temperature and the humidity are
                // bytes and wrap around like the original's.
                const auto height_noise = [&] { return (draw() * height_scale) >> 12; };
                const auto byte_noise = [&] { return static_cast<uint8_t>((draw() * other_scale) >> 12); };

                // The middle of the left edge of the square, then its middle.
                at(x0, ym).height =
                    static_cast<int16_t>(height_noise() + ((at(x0, y0).height + at(x0, y1).height) >> 1));
                at(xm, ym).height = static_cast<int16_t>(
                    height_noise() +
                    ((at(x0, y0).height + at(x0, y1).height + at(x1, y1).height + at(x1, y0).height) >> 2));
                at(x0, ym).temperature =
                    static_cast<uint8_t>(byte_noise() + ((at(x0, y0).temperature + at(x0, y1).temperature) >> 1));
                at(xm, ym).temperature =
                    static_cast<uint8_t>(byte_noise() + ((at(x0, y0).temperature + at(x0, y1).temperature +
                                                          at(x1, y1).temperature + at(x1, y0).temperature) >>
                                                         2));
                at(x0, ym).humidity =
                    static_cast<uint8_t>(byte_noise() + ((at(x0, y0).humidity + at(x0, y1).humidity) >> 1));
                at(xm, ym).humidity = static_cast<uint8_t>(
                    byte_noise() +
                    ((at(x0, y0).humidity + at(x0, y1).humidity + at(x1, y1).humidity + at(x1, y0).humidity) >> 2));
                // The middle of the top edge, except on the first row: that one stays what it began as.
                if (y0 != 0) {
                    at(xm, y0).height =
                        static_cast<int16_t>(height_noise() + ((at(x0, y0).height + at(x1, y0).height) >> 1));
                    at(xm, y0).temperature =
                        static_cast<uint8_t>(byte_noise() + ((at(x0, y0).temperature + at(x1, y0).temperature) >> 1));
                    at(xm, y0).humidity =
                        static_cast<uint8_t>(byte_noise() + ((at(x0, y0).humidity + at(x1, y0).humidity) >> 1));
                }
            }
        }
    }
    // The last row is the first.
    for (int x = 0; x < kLandColumns; ++x) land.cell(index(x, 32)) = land.cell(index(x, 0));

    for (int row = 0; row < kLandRows; ++row)
        for (int x = 0; x < kLandColumns; ++x) {
            LandCell& c = land.cell(index(x, row));
            c.height =
                static_cast<int16_t>(std::min<int>(std::max<int>(c.height, tuning.min_height), land.edge_height(row)));
        }
    for (LandCell& c : land.cells_) {
        land.set_water(c, std::max(0, kLandWaterLevel - c.height));
        // The higher the land the drier and the colder.
        const int dry = c.humidity - 0x80 + tuning.humidity_offset + c.height / tuning.humidity_scaler;
        const int cold = c.temperature - 0x80 + tuning.temperature_offset + c.height / tuning.temperature_scaler;
        c.humidity = static_cast<uint8_t>(clamp_byte(dry));
        c.temperature = static_cast<uint8_t>(clamp_byte(cold));
    }
    return land;
}

void Land::set_water(LandCell& c, int water) {
    c.water = static_cast<int16_t>(water);
    c.murk = static_cast<uint8_t>(std::min(255, water * 4));
}

void Land::set_target(Quantity what, int x, int y, float value, bool relative, int delay) {
    const int at = index(x, y);
    Target* target = nullptr;
    for (Target& t : targets_)
        if (t.x == (x & 255) && t.y == y) target = &t;
    if (!target) {
        if (targets_.size() >= kMaxTargets) return;
        const LandCell& c = cells_[static_cast<size_t>(at)];
        targets_.push_back({static_cast<uint8_t>(x & 255), static_cast<uint8_t>(y), c.height,
                            static_cast<int16_t>(round_ - 32000), c.height, c.temperature, c.humidity});
        target = &targets_.back();
    }
    int height = target->height, temperature = target->temperature, humidity = target->humidity;
    int ends = 0;
    switch (what) {
        case Quantity::kHeight: {
            target->from = cells_[static_cast<size_t>(at)].height;
            const int before = height;
            height = relative ? ftol(tuning_.violence_height * value + static_cast<float>(before)) : ftol(value);
            height = std::min(std::max(height, tuning_.min_height), edge_height(y));
            // Land that rises cools and dries, land that sinks warms and moistens.
            if (height != before) {
                temperature += (height - before) / tuning_.temperature_scaler;
                humidity += (height - before) / tuning_.humidity_scaler;
            }
            ends = tuning_.swell_time / 4 - tuning_.undelay / 4 + delay + round_;
            break;
        }
        case Quantity::kTemperature:
            temperature =
                relative ? ftol(tuning_.violence_temperature * value + static_cast<float>(temperature)) : ftol(value);
            ends = round_ + 10;
            break;
        case Quantity::kHumidity:
            humidity = relative ? ftol(tuning_.violence_humidity * value + static_cast<float>(humidity)) : ftol(value);
            ends = round_ + 10;
            break;
    }
    // The longer wait wins (the original compares rounds as 16-bit numbers).
    if (static_cast<int16_t>(target->ends - round_) < static_cast<int16_t>(ends - round_))
        target->ends = static_cast<int16_t>(ends);
    target->height = static_cast<int16_t>(height);
    target->temperature = static_cast<uint8_t>(clamp_byte(temperature));
    target->humidity = static_cast<uint8_t>(clamp_byte(humidity));
}

void Land::level(int x, int y, int radius, int height) {
    // It drains the circle, writes the middle and smooths the rest towards it (0x41F080).
    for (int row = std::max(0, y - radius + 1); row < std::min(kLandRows, y + radius); ++row)
        for (int column = x - radius + 1; column < x + radius; ++column)
            if ((column - x) * (column - x) + (row - y) * (row - y) < radius * radius)
                set_water(cell(index(column, row)), 0);
    cell(index(x, y)).height = static_cast<int16_t>(height);
    ++revision_;
    brush(Quantity::kHeight, x, y, static_cast<float>(radius), 0);
}

void Land::brush(Quantity what, int x, int y, float radius, float amount) {
    if (y < 0 || y >= kLandRows) return;
    const int reach = ftol(radius);
    const int row_first = std::max(0, y - reach), row_last = std::min(y + 1 + reach, kLandRows - 1);
    const int first = (x - reach) & 255, last = first + 2 * reach;
    const float square = radius * radius;
    const LandCell middle = cells_[static_cast<size_t>(index(x, y))];
    const auto value_of = [what](const LandCell& c) {
        return what == Quantity::kHeight ? c.height : what == Quantity::kTemperature ? c.temperature : c.humidity;
    };
    for (int column = first; column <= last; ++column) {
        // The distance along the ring is a signed byte: the brush reaches around the end of it.
        int along = (column - x) & 255;
        if (along >= 128) along -= 256;
        for (int row = row_first; row <= row_last; ++row) {
            const float distance = static_cast<float>(along * along + (row - y) * (row - y));
            if (!(distance < square)) continue;
            const int delay = ftol(distance * kDelayPerDistance);
            if (std::fabs(amount) < kSmoothBelow) {
                const float here = static_cast<float>(value_of(cells_[static_cast<size_t>(index(column, row))]));
                set_target(what, column, row,
                           (static_cast<float>(value_of(middle)) * (square - distance) + here * distance) / square,
                           false, delay);
            } else {
                set_target(what, column, row, (square - distance) * (1.0f / square) * amount, true, delay);
            }
        }
    }
}

void Land::command(int x, int y, uint8_t bits) {
    const int size = ((bits >> 2) & 7) + 1;
    const int signed_size = bits & 0x80 ? size : -size;
    if ((bits & 3) == 1) {
        add_water(x, y, ftol(signed_size * tuning_.violence_water));
        return;
    }
    const Quantity what = (bits & 3) == 0   ? Quantity::kHeight
                          : (bits & 3) == 2 ? Quantity::kHumidity
                                            : Quantity::kTemperature;
    const float radius = tuning_.raise_radius * static_cast<float>(size) + tuning_.raise_radius_min;
    brush(what, x, y, radius, bits & 0x40 ? 0.0f : static_cast<float>(signed_size));
}

void Land::crater(int x, int y, int radius) {
    constexpr int kPerCell = 64, kCellsPerRound = 20;
    const int square = radius * radius, middle = at(x, y).height;
    for (int row = std::max(0, y - radius + 1); row < std::min(kLandRows, y + radius); ++row)
        for (int column = x - radius + 1; column < x + radius; ++column) {
            const int far = (column - x) * (column - x) + (row - y) * (row - y);
            if (far >= square) continue;
            const int bowl = (far - square) * kPerCell + middle;
            set_target(Quantity::kHeight, column, row, static_cast<float>(std::min<int>(at(column, row).height, bowl)),
                       false, far / kCellsPerRound);
        }
}

void Land::add_water(int x, int y, int amount) {
    if (y < 0 || y >= kLandRows) return;
    const int at = index(x, y);
    LandCell& c = cell(at);
    // ponytail: the original takes what is missing from the water around when a spot has less than asked; here it only
    // takes what the spot itself has.
    set_water(c, std::max(0, c.water + amount));
    ++revision_;
    settle(at);
}

void Land::enqueue(int at) {
    if (queued_[static_cast<size_t>(at)]) return;
    queued_[static_cast<size_t>(at)] = 1;
    queue_.push_back(at);
}

// The water of `from` runs to `into` as far as its surface is higher: half of the difference, at most all it has.
void Land::pull(int into, int from) {
    LandCell& a = cell(into);
    LandCell& b = cell(from);
    int flow = (b.water - a.water) - a.height + b.height;
    flow = std::min<int>(flow, b.water);
    if (flow < 2) return;
    flow >>= 1;
    set_water(b, b.water - flow);
    set_water(a, a.water + flow);
    ++revision_;
    enqueue(from);
    enqueue(into);
}

void Land::settle(int at) {
    const int row = at >> 8, along = at & 255;
    // West, north, east, south: the first and last spot of a row meet around the ring, the first and last row do not.
    int near[4], count = 0;
    near[count++] = index(along - 1, row);
    if (row > 0) near[count++] = at - kLandColumns;
    near[count++] = index(along + 1, row);
    if (row < kLandRows - 2) near[count++] = at + kLandColumns;
    for (int i = 0; i < count; ++i) pull(at, near[i]);
    // Water on the highest ridge of its row runs off the deck.
    LandCell& c = cell(at);
    if (edge_water(row) < c.height + c.water) {
        set_water(c, std::max(0, edge_water(row) - c.height));
        ++revision_;
    }
    // assumption: the original also lets the spot give to its neighbours (0x4B41C0); both ways give the same level.
    for (int i = 0; i < count; ++i) pull(near[i], at);
}

void Land::step() {
    const int swell = tuning_.swell_time / 4;
    for (size_t i = 0; i < targets_.size();) {
        const Target t = targets_[i];
        const int at = index(t.x, t.y);
        LandCell& c = cell(at);
        const int16_t was = c.height;
        const int left = static_cast<int16_t>(swell - t.ends + round_);
        if (swell < left) {
            c.height = t.height;
            c.temperature = t.temperature;
            c.humidity = t.humidity;
        } else {
            c.height = static_cast<int16_t>((t.height + c.height * 3) >> 2);
            c.temperature = static_cast<uint8_t>((c.temperature * 3 + t.temperature) >> 2);
            c.humidity = static_cast<uint8_t>((c.humidity * 3 + t.humidity) >> 2);
        }
        ++revision_;
        if (c.height != was) settle(at);
        if (c.height == t.height && c.temperature == t.temperature && c.humidity == t.humidity) {
            targets_[i] = targets_.back();
            targets_.pop_back();
        } else {
            ++i;
        }
    }
    for (int budget = tuning_.water_processing * 4; budget > 0 && !queue_.empty(); --budget) {
        const int at = queue_.front();
        queue_.pop_front();
        queued_[static_cast<size_t>(at)] = 0;
        settle(at);
    }
    ++round_;
}

int64_t Land::total_water() const {
    int64_t sum = 0;
    for (const LandCell& c : cells_) sum += c.water;
    return sum;
}

void Land::archive(Archive& a) {
    a(round_);
    for (LandCell& c : cells_) a(c.height, c.temperature, c.humidity, c.water, c.murk);
    uint32_t count = static_cast<uint32_t>(targets_.size());
    a(count);
    if (a.loading()) {
        if (count > kMaxTargets) a.fail("with too many changes of the land");
        targets_.assign(count, {});
    }
    for (Target& t : targets_) a(t.x, t.y, t.from, t.ends, t.height, t.temperature, t.humidity);
    std::vector<int32_t> waiting(queue_.begin(), queue_.end());
    a(waiting);
    if (a.loading()) {
        queue_.clear();
        queued_.assign(queued_.size(), 0);
        for (const int32_t at : waiting) {
            if (at < 0 || at >= kLandRows * kLandColumns) a.fail("with a spot of the land out of reach");
            enqueue(at);
        }
        ++revision_;
    }
}

namespace {

// 255 down to 0 over the steps 12 to 24 of a quarter of the value: the edge between two climates.
constexpr uint8_t kFall[13] = {255, 250, 240, 220, 185, 155, 128, 100, 70, 35, 15, 5, 0};

int fall(int step) {
    return step <= 12 ? 255 : step >= 24 ? 0 : kFall[step - 12];
}

// A rising edge is the falling one mirrored, but for its middle (the exe's curves, 0x7A01D4).
int rise(int step) {
    const int v = fall(step);
    return v == 128 ? 127 : v;
}

// The weight of band 0, 1 or 2 (low, middle, high) at a value: the middle one rises where the low one falls, and
// falls where the high one rises.
int band_weight(int band, int value) {
    const int step = value >> 2;
    if (band == 0) return fall(step);
    if (band == 1) return std::min(rise(36 - step), fall(step - 27));
    return rise(63 - step);
}

}  // namespace

std::array<uint8_t, 9> climate_scores(uint8_t temperature, uint8_t humidity) {
    std::array<uint8_t, 9> out{};
    int sum = 0;
    for (int h = 0; h < 3; ++h)
        for (int t = 0; t < 3; ++t) {
            const int share = band_weight(h, humidity) * band_weight(t, temperature) / 255;
            out[static_cast<size_t>(h * 3 + t)] = static_cast<uint8_t>(share);
            sum += share;
        }
    for (uint8_t& share : out) share = static_cast<uint8_t>(share * 255 / sum);
    return out;
}

SegmentLand Land::segment(int segment) const {
    SegmentLand out;
    int top = std::numeric_limits<int>::min();
    for (int y = 0; y < kLandRows - 1; ++y)  // the last row is the first again
        for (int x = segment * 16; x < segment * 16 + 16; ++x) {
            const LandCell& c = at(x, y);
            if (c.height > top) top = c.height, out.top_x = x, out.top_y = y;
            if (c.water > kLandWetDepth) {
                out.wet += 255;
                continue;
            }
            const std::array<uint8_t, 9> scores = climate_scores(c.temperature, c.humidity);
            for (size_t i = 0; i < scores.size(); ++i) out.climate[i] += scores[i];
        }
    return out;
}

int dominant_climate(uint8_t temperature, uint8_t humidity) {
    const std::array<uint8_t, 9> scores = climate_scores(temperature, humidity);
    return static_cast<int>(std::max_element(scores.begin(), scores.end()) - scores.begin());
}

}  // namespace startopia
