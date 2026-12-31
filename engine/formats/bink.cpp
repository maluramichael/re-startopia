#include "formats/bink.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <utility>

#include "core/bits.h"

namespace startopia {
namespace {

[[noreturn]] void fail(const std::string& what) {
    throw std::runtime_error("film: " + what);
}

// The tables of this file are the format's own data, see docs/engine/formats.md for where they come from.
// The places of a block, each as its row and column.
constexpr const char* kZigzag =
    "0001101102031213040514150607161724253435262736372021303140415051"
    "4243525360617071626372732223323344455455464756576465747566677677";

// The ways a block of runs is filled.
constexpr const char* kPaths[16] = {
    "0010203040506070716151413121110102122232425262727363534333231303"
    "0414243444546474756555453525150506162636465666767767574737271707",
    "7372717060616263535251504041424333323130202122231312111000010203"
    "0405060717161514242526273736353444454647575655546465666777767574",
    "3121223233231303021211010010203040506070716151526272736353434241"
    "3525263637271707061615050414243444546474756555566676776757474645",
    "0313021201110010203021312232233343534252415140506070617162726373"
    "7464756576667767574756465545544434243525362637271707160615051404",
    "3031202110110001020312132223323334352425141504050607161726273637"
    "4746575667667776757465645554454443425352636273727170616051504140",
    "0001020310111213202122233031323340414243505152536061626370717273"
    "0405060714151617242526273435363744454647545556576465666774757677",
    "0607171615051404031302121101001020302131223223332434253526362737"
    "4757465645554454435342524151405061607071726273637464756566677776",
    "0001020304050607171615141312111020212223242526273736353433323130"
    "4041424344454647575655545352515060616263646566677776757473727170",
    "0010110102031312222333323121203040505141424353526261607071727363"
    "6474757677676665555444454656574737272636353424251514040506161707",
    "3031202110110001020312132223323334352425141504050607161726273637"
    "4647565766677677747564655455444542435253626372737071606150514041",
    "0010011102120313233322322131203040504151425243536373627261716070"
    "7464756576667767574756465545544437273626352534241404150516061707",
    "0010203031323323130302011121221204142434353637271707060515252616"
    "4454647475767767574746455565665640506070717273635343424151616252",
    "0010110102031312233332222120303141405051524243536373726261717060"
    "6474756566767767574746565554444535342425263637271617070605151404",
    "3020100001020313233332312112112234241404050607172737363525161526"
    "7464544445464757677776756556556670605040414243536373727161525162",
    "0010110102122221203031323323130307061617272625150504142434353637"
    "7776666757565565757464544445464770606171726252515040414243536373",
    "0001101120213031404150516061707172736263525342433233222312130203"
    "0405141524253435444554556465747576776667565746473637262716170607"};

int place(const char* path, int i) {
    return (path[i * 2] - '0') * 8 + (path[i * 2 + 1] - '0');
}

// Values of 4 bits are stored with one of 16 codes: 0 is the plain value, 1 a bit for the first value, else four
// more, 2 to 15 the canonical codes of these lengths. The lengths are those of the values in the order of the tree.
constexpr const char* kLengths[14] = {"2244555555555555", "2334445555555555", "3333444455555555", "3344444444445555",
                                      "2444444444555555", "1335556666666666", "1255666666666666", "1344555566666666",
                                      "2234455555666666", "1444455555666666", "2225556666666666", "1333666677777777",
                                      "1333567777777777", "2233366666777777"};

struct CodeTable {
    static constexpr int kLongest = 7;
    struct Entry {
        uint8_t index, length;
    };
    std::array<std::array<Entry, 1 << kLongest>, 16> codes;

    CodeTable() {
        for (uint32_t next = 0; next < 1u << kLongest; ++next) {
            codes[0][next] = {static_cast<uint8_t>(next % 16), 4};
            const uint32_t rest = next / 2 % 16;
            codes[1][next] = next % 2 == 0   ? Entry{0, 1}
                             : rest % 8 == 0 ? Entry{1, 4}
                                             : Entry{static_cast<uint8_t>(rest < 8 ? rest + 1 : rest), 5};
        }
        for (size_t tree = 2; tree < 16; ++tree) {
            uint32_t from = 0;  // the codes in order fill the table when their first bit is the highest
            for (uint8_t i = 0; i < 16; ++i) {
                const int length = kLengths[tree - 2][i] - '0';
                for (const uint32_t to = from + (1u << (kLongest - length)); from < to; ++from) {
                    uint32_t next = 0;
                    for (int bit = 0; bit < kLongest; ++bit) next |= (from >> bit & 1) << (kLongest - 1 - bit);
                    codes[tree][next] = {i, static_cast<uint8_t>(length)};
                }
            }
        }
    }
};

const CodeTable& code_table() {
    static const CodeTable table;
    return table;
}

// One of the codes with the values it stands for.
struct Tree {
    size_t code = 0;
    std::array<uint8_t, 16> values{};

    void read(BitReader& in) {
        for (uint8_t i = 0; i < 16; ++i) values[i] = i;
        code = in.bits(4);
        if (code == 0) return;
        if (in.bit()) {
            // The first values by name, the others follow in order.
            const uint32_t named = in.bits(3) + 1;
            for (uint32_t i = 0; i < named; ++i) {
                const auto value = static_cast<uint8_t>(in.bits(4));
                const auto at = std::find(values.begin() + i, values.end(), value);
                if (at == values.end()) fail("a code names a value twice");
                std::rotate(values.begin() + i, at, at + 1);
            }
            return;
        }
        // Shuffled: neighbouring runs of 1, 2, 4 and 8 values are merged, a bit says from which the next one comes.
        const uint32_t rounds = in.bits(2) + 1;
        for (uint32_t round = 0; round < rounds; ++round) {
            const size_t run = size_t{1} << round;
            const auto old = values;
            for (size_t start = 0; start < 16; start += run * 2) {
                size_t a = start, b = start + run;
                const size_t a_end = b, b_end = b + run;
                for (size_t to = start; to < b_end; ++to) {
                    const bool second = a == a_end || (b != b_end && in.bit());
                    values[to] = old[second ? b++ : a++];
                }
            }
        }
    }
    int value(BitReader& in) const {
        const CodeTable::Entry entry = code_table().codes[code][in.peek(CodeTable::kLongest)];
        in.skip(entry.length);
        return values[entry.index];
    }
};

int bit_length(int v) {
    int n = 0;
    for (; v > 0; v >>= 1) ++n;
    return n;
}

// Values of one kind, stored apart from the blocks that use them. Before each row of blocks a new batch is read if
// the last one is used up; an empty batch says that no more come.
class Source {
public:
    Source(int most) : count_bits_(bit_length(most + 511)) {}

    Tree tree;

    int take() {
        if (next_ >= values_.size()) fail("a picture lacks values");
        return values_[next_++];
    }
    // How many to read now, 0 for none.
    size_t batch(BitReader& in) {
        if (ended_ || next_ < values_.size()) return 0;
        values_.clear();
        next_ = 0;
        const size_t count = in.bits(count_bits_);
        ended_ = count == 0;
        return count;
    }
    void add(int value, size_t times = 1) { values_.insert(values_.end(), times, static_cast<int16_t>(value)); }
    size_t size() const { return values_.size(); }

private:
    int count_bits_;
    size_t next_ = 0;
    bool ended_ = false;
    std::vector<int16_t> values_;
};

// Factors of the 16 qualities for blocks that stand alone (0) and for differences (1), 2048 is 1. The original's
// binkw32.dll holds the 2048 numbers as they are; here they come from a base matrix, the scales of the transform
// and the quality.
struct QuantTable {
    std::array<std::array<std::array<uint32_t, 64>, 16>, 2> factors;

    QuantTable() {
        // own data: the two base matrices of the Bink format, from which we compute the factors
        static constexpr uint8_t kBase[2][64] = {
            {16, 16, 16, 19, 16, 19, 22, 22, 22, 22, 26, 24, 26, 22, 22, 27, 27, 27, 26, 26, 26, 29,
             29, 29, 27, 27, 27, 26, 34, 34, 34, 29, 29, 29, 27, 27, 37, 34, 34, 32, 32, 29, 29, 38,
             37, 35, 35, 34, 35, 40, 40, 40, 38, 38, 48, 48, 46, 46, 58, 56, 56, 69, 69, 83},
            {16, 17, 17, 18, 18, 18, 19, 19, 19, 19, 20, 20, 20, 20, 20, 21, 21, 21, 21, 21, 21, 22,
             22, 22, 22, 22, 22, 22, 23, 23, 23, 23, 23, 23, 23, 23, 24, 24, 24, 25, 24, 24, 24, 25,
             26, 26, 26, 26, 25, 27, 27, 27, 27, 27, 28, 28, 28, 28, 30, 30, 30, 31, 31, 33}};
        static constexpr int kSixths[16] = {6, 8, 10, 12, 16, 21, 24, 30, 36, 48, 72, 102, 132, 168, 204, 264};
        // The format's factors were computed with less precision: a hair too large, and these off by one.
        static constexpr double kExcess = 1 + 4.63e-8;
        static constexpr struct {
            uint8_t kind, quality, place;
            int8_t by;
            // own data: where our computed factors miss the format's by one, found by comparing
        } kOff[] = {{0, 2, 21, -1},  {0, 2, 42, -1},  {0, 6, 53, 1},   {0, 7, 17, -1},  {0, 8, 16, -1},
                    {0, 8, 34, -1},  {0, 11, 24, 1},  {0, 11, 35, 1},  {0, 14, 5, -1},  {0, 15, 10, -1},
                    {0, 15, 17, -1}, {0, 15, 33, -1}, {0, 15, 27, -1}, {0, 15, 62, -1}, {1, 6, 27, -1},
                    {1, 10, 27, -1}, {1, 12, 47, -1}, {1, 13, 19, -1}, {1, 13, 27, -1}, {1, 14, 12, -1}};
        const auto wave = [](int i) { return i == 0 ? 1 : std::cos(i * std::acos(-1.0) / 16) * std::sqrt(2.0); };
        for (size_t kind = 0; kind < 2; ++kind)
            for (size_t quality = 0; quality < 16; ++quality)
                for (int i = 0; i < 64; ++i)
                    factors[kind][quality][static_cast<size_t>(i)] = static_cast<uint32_t>(std::llround(
                        kBase[kind][i] * wave(i / 8) * wave(i % 8) * 4096 * kSixths[quality] / 6 * kExcess));
        for (const auto& off : kOff) factors[off.kind][off.quality][off.place] += static_cast<uint32_t>(off.by);
    }
};

const QuantTable& quant_table() {
    static const QuantTable table;
    return table;
}

// 32-bit product that wraps, then the upper bits.
int scaled(int a, int b) {
    return static_cast<int>(static_cast<uint32_t>(a) * static_cast<uint32_t>(b)) >> 11;
}

// Inverse cosine transform of 8 values that lie step apart, the fast one of Arai, Agui and Nakajima. Factors as
// 2048ths; which integer steps are taken, and in which order, is part of the format.
void transform(const int* in, int* out, int step) {
    const auto at = [&](int i) { return in[i * step]; };
    const int even = at(0) + at(4), even_apart = at(0) - at(4);
    const int middle = at(2) + at(6), middle_apart = scaled(2896, at(2) - at(6)) - middle;
    const int inner = at(5) + at(3), inner_apart = at(5) - at(3);
    const int outer = at(1) + at(7), outer_apart = at(1) - at(7);
    const int odd0 = inner + outer;
    const int turn = scaled(3784, inner_apart + outer_apart);
    const int odd1 = scaled(-5352, inner_apart) - odd0 + turn;
    const int odd2 = scaled(2896, outer - inner) - odd1;
    const int odd3 = scaled(2217, outer_apart) + odd2 - turn;
    const int sums[4] = {even + middle, even_apart + middle_apart, even_apart - middle_apart, even - middle};
    const int odds[4] = {odd0, odd1, odd2, -odd3};
    for (int i = 0; i < 4; ++i) {
        out[i * step] = sums[i] + odds[i];
        out[(7 - i) * step] = sums[i] - odds[i];
    }
}

using Block = std::array<int, 64>;

void inverse_dct(Block& block) {
    const Block columns = block;
    for (size_t x = 0; x < 8; ++x) transform(&columns[x], &block[x], 8);
    for (size_t y = 0; y < 64; y += 8) {
        int row[8];
        std::copy_n(&block[y], 8, row);
        transform(row, &block[y], 1);
    }
    for (int& v : block) v = (v + 127) >> 8;
}

// Which places of a block have a value, told bit plane by bit plane. The places are numbered along the zigzag and
// sit in groups until something in them gets a value. A bit for each entry says whether that happens now:
//   a group of 20 opens its first four and goes on, asked again at once, as the group of the other 16
//   a group of 16 splits into four of 4: the first stays in its spot and is asked again, three go to the end
//   a group of 4 opens and is gone
// Opening takes four places in turn: a bit puts one off, else it gets its value now. A place put off is on its own;
// these are asked first in every plane after that, the latest first.
class PlaceTree {
public:
    // The groups every block has; what stands behind them differs.
    PlaceTree() {
        for (const int start : {4, 24, 44}) add_group(start, 20);
    }
    void add_group(int start, int size) { groups_[group_count_++] = {start, size}; }

    // One plane: calls found with each new place; false from it ends the plane, and the block.
    template <class Found>
    bool plane(BitReader& in, Found&& found) {
        // Backwards from the count at the start, so what is put off in this plane waits for the next.
        for (size_t i = put_off_count_; i-- > 0;) {
            const int at = put_off_[i];
            if (at == kGone || !in.bit()) continue;
            put_off_[i] = kGone;
            if (!found(place(kZigzag, at))) return false;
        }
        for (size_t i = 0; i < group_count_;) {
            Group& group = groups_[i];
            if (group.size == 0 || !in.bit()) {
                ++i;
                continue;
            }
            const int start = group.start;
            if (group.size == 20) {
                group = {start + 4, 16};
                if (!open(in, start, found)) return false;
            } else if (group.size == 16) {
                group.size = 4;
                for (int part = 1; part < 4; ++part) add_group(start + 4 * part, 4);
            } else if (group.size == 4) {
                group.size = 0;
                if (!open(in, start, found)) return false;
            } else {
                group.size = 0;
                if (!found(place(kZigzag, start))) return false;
            }
        }
        return true;
    }

private:
    static constexpr int kGone = -1;
    struct Group {
        int start, size;  // size 0: gone
    };

    template <class Found>
    bool open(BitReader& in, int start, Found& found) {
        for (int at = start; at < start + 4; ++at) {
            if (in.bit())
                put_off_[put_off_count_++] = at;
            else if (!found(place(kZigzag, at)))
                return false;
        }
        return true;
    }

    // Every place is opened once, so 64 are enough. Groups: the 3 of the start, 9 split off, up to 3 behind.
    std::array<int, 64> put_off_;
    std::array<Group, 15> groups_;
    size_t put_off_count_ = 0, group_count_ = 0;
};

// The frequencies of a block, without the first, which is given, already multiplied with their factors.
Block read_frequencies(BitReader& in, int first, size_t kind) {
    Block block{};
    block[0] = first;
    PlaceTree tree;
    for (const int i : {1, 2, 3}) tree.add_group(i, 1);
    for (int plane = static_cast<int>(in.bits(4)) - 1; plane >= 0; --plane)
        tree.plane(in, [&](int at) {
            const int value = 1 << plane | static_cast<int>(in.bits(plane));
            block[static_cast<size_t>(at)] = in.signed_by_bit(value);
            return true;
        });
    const auto& factors = quant_table().factors[kind][in.bits(4)];
    for (size_t i = 0; i < 64; ++i) block[i] = scaled(block[i], static_cast<int>(factors[i]));
    return block;
}

// Small differences to be added to a moved block. changes: how many values are set or refined before it ends.
Block read_differences(BitReader& in, int changes) {
    Block block{};
    std::array<size_t, 64> set;
    size_t count = 0;
    PlaceTree tree;
    tree.add_group(0, 4);
    for (int mask = 1 << in.bits(3); mask; mask >>= 1) {
        for (size_t i = 0; i < count; ++i) {
            if (!in.bit()) continue;
            block[set[i]] += block[set[i]] < 0 ? -mask : mask;
            if (--changes < 0) return block;
        }
        const bool on = tree.plane(in, [&](int at) {
            set[count++] = static_cast<size_t>(at);
            block[static_cast<size_t>(at)] = in.signed_by_bit(mask);
            return --changes >= 0;
        });
        if (!on) return block;
    }
    return block;
}

enum BlockKind {
    kSame = 0,         // as in the last picture
    kDouble = 1,       // 16x16, one of the kinds below at half the size
    kMoved = 2,        // from elsewhere in the last picture
    kRuns = 3,         // runs of colours along one of the paths
    kMovedDiffer = 4,  // moved, plus small differences
    kFrequencies = 5,
    kFilled = 6,
    kMovedFrequencies = 7,  // moved, plus frequencies
    kTwoColours = 8,
    kPlain = 9
};

class PlaneDecoder {
public:
    PlaneDecoder(BitReader& in, int width, int height, const BinkFilm::Plane& before, BinkFilm::Plane& now)
        : in_(in),
          columns_((width + 7) / 8),
          rows_((height + 7) / 8),
          before_(before),
          now_(now),
          kinds_(columns_),
          double_kinds_(columns_ / 2),
          colours_(columns_ * 64),
          bits_(columns_ * 8),
          move_x_(columns_),
          move_y_(columns_),
          first_(columns_),
          first_difference_(columns_),
          runs_(columns_ * 48) {}

    void decode() {
        kinds_.tree.read(in_);
        double_kinds_.tree.read(in_);
        for (Tree& tree : high_) tree.read(in_);
        for (Source* source : {&colours_, &bits_, &move_x_, &move_y_, &runs_}) source->tree.read(in_);
        for (int y = 0; y < rows_; ++y) {
            read_kinds(kinds_);
            read_kinds(double_kinds_);
            read_colours();
            read_bits();
            read_moves(move_x_);
            read_moves(move_y_);
            read_firsts(first_, false);
            read_firsts(first_difference_, true);
            read_runs();
            for (int x = 0; x < columns_; ++x) {
                const int kind = kinds_.take();
                if (kind == kDouble) {
                    // Its lower half and its right half say so again and hold nothing.
                    if (x % 2 == 0 && y % 2 == 0) double_block(x, y);
                    ++x;
                } else {
                    block(kind, x, y);
                }
            }
        }
        in_.align32();
    }

private:
    using Pixels = std::array<uint8_t, 64>;

    // Batches: all the same, or each with its code.
    template <class One>
    void read_batch(Source& source, One&& one) {
        const size_t count = source.batch(in_);
        if (count == 0) return;
        if (in_.bit())
            source.add(one(true), count);
        else
            while (source.size() < count) source.add(one(false));
    }
    void read_runs() {
        read_batch(runs_, [&](bool all) { return all ? static_cast<int>(in_.bits(4)) : runs_.tree.value(in_); });
    }
    void read_moves(Source& source) {
        read_batch(source, [&](bool all) {
            return in_.signed_by_bit(all ? static_cast<int>(in_.bits(4)) : source.tree.value(in_));
        });
    }
    void read_colours() {
        read_batch(colours_, [&](bool) {
            last_high_ = static_cast<size_t>(high_[last_high_].value(in_));
            return static_cast<int>(last_high_) * 16 + colours_.tree.value(in_);
        });
    }
    void read_kinds(Source& source) {
        const size_t count = source.batch(in_);
        if (count == 0) return;
        if (in_.bit()) return source.add(static_cast<int>(in_.bits(4)), count);
        static constexpr size_t kRepeats[4] = {4, 8, 12, 32};
        int last = 0;
        while (source.size() < count) {
            const int value = source.tree.value(in_);
            if (value < 12)
                source.add(last = value);
            else
                source.add(last, kRepeats[value - 12]);
        }
        if (source.size() > count) fail("too many blocks in a row");
    }
    void read_bits() {
        for (size_t left = bits_.batch(in_); left > 0; --left) {
            const int low = bits_.tree.value(in_);
            bits_.add(low | bits_.tree.value(in_) << 4);
        }
    }
    // The first frequencies: the first of them whole, then steps in groups of 8.
    void read_firsts(Source& source, bool has_sign) {
        size_t left = source.batch(in_);
        if (left == 0) return;
        int value = has_sign ? in_.signed_by_bit(static_cast<int>(in_.bits(10))) : static_cast<int>(in_.bits(11));
        source.add(value);
        for (--left; left > 0;) {
            const int size = static_cast<int>(in_.bits(4));
            const size_t group = std::min<size_t>(left, 8);
            left -= group;
            for (size_t i = 0; i < group; ++i) {
                if (size > 0) value += in_.signed_by_bit(static_cast<int>(in_.bits(size)));
                if (value < -32768 || value > 32767) fail("a brightness out of range");
                source.add(value);
            }
        }
    }

    uint8_t* at(int x, int y) { return &now_.px[(static_cast<size_t>(y) * now_.stride + x) * 8]; }

    // A block that needs nothing of the last picture.
    Pixels fresh(int kind) {
        Pixels out{};
        const auto colour = [&] { return static_cast<uint8_t>(colours_.take()); };
        switch (kind) {
            case kRuns: {
                const char* path = kPaths[in_.bits(4)];
                int i = 0;
                while (i < 63) {
                    const int end = i + runs_.take() + 1;
                    if (end > 64) fail("a run leaves its block");
                    const bool same = in_.bit();
                    uint8_t value = 0;
                    for (bool first = true; i < end; ++i, first = false) {
                        if (first || !same) value = colour();
                        out[static_cast<size_t>(place(path, i))] = value;
                    }
                }
                if (i == 63) out[static_cast<size_t>(place(path, 63))] = colour();
                break;
            }
            case kFrequencies: {
                Block block = read_frequencies(in_, first_.take(), 0);
                inverse_dct(block);
                for (size_t i = 0; i < 64; ++i) out[i] = static_cast<uint8_t>(block[i]);
                break;
            }
            case kFilled:
                out.fill(colour());
                break;
            case kTwoColours: {
                const uint8_t clear = colour(), set = colour();
                for (size_t y = 0; y < 8; ++y) {
                    const int bits = bits_.take();
                    for (size_t x = 0; x < 8; ++x) out[y * 8 + x] = bits >> x & 1 ? set : clear;
                }
                break;
            }
            case kPlain:
                for (uint8_t& px : out) px = colour();
                break;
            default:
                fail("unknown kind of block " + std::to_string(kind));
        }
        return out;
    }

    void double_block(int x, int y) {
        const Pixels small = fresh(double_kinds_.take());
        uint8_t* to = at(x, y);
        for (size_t row = 0; row < 16; ++row, to += now_.stride)
            for (size_t i = 0; i < 16; ++i) to[i] = small[row / 2 * 8 + i / 2];
    }

    void block(int kind, int x, int y) {
        uint8_t* to = at(x, y);
        if (kind != kSame && kind != kMoved && kind != kMovedDiffer && kind != kMovedFrequencies) {
            const Pixels px = fresh(kind);
            for (size_t row = 0; row < 8; ++row, to += now_.stride) std::copy_n(&px[row * 8], 8, to);
            return;
        }
        int left = x * 8, top = y * 8;
        if (kind != kSame) {
            left += move_x_.take();
            top += move_y_.take();
            if (left < 0 || top < 0 || left + 8 > before_.stride || top + 8 > before_.rows)
                fail("a block comes from outside the picture");
        }
        const uint8_t* from = &before_.px[static_cast<size_t>(top) * before_.stride + left];
        Block add{};
        if (kind == kMovedDiffer) add = read_differences(in_, static_cast<int>(in_.bits(7)));
        if (kind == kMovedFrequencies) {
            add = read_frequencies(in_, first_difference_.take(), 1);
            inverse_dct(add);
        }
        for (size_t row = 0; row < 8; ++row, from += before_.stride, to += now_.stride)
            for (size_t i = 0; i < 8; ++i) to[i] = static_cast<uint8_t>(from[i] + add[row * 8 + i]);
    }

    BitReader& in_;
    int columns_, rows_;
    const BinkFilm::Plane& before_;
    BinkFilm::Plane& now_;
    // In the order of the stream.
    Source kinds_, double_kinds_, colours_, bits_, move_x_, move_y_, first_, first_difference_, runs_;
    std::array<Tree, 16> high_;  // code of a colour's upper half, by the upper half before it
    size_t last_high_ = 0;
};

// One stream of floating point samples, stereo taken as a mono stream of twice the rate.
class SoundDecoder {
public:
    SoundDecoder(int rate, int channels)
        : length_((rate < 22050   ? size_t{512}
                   : rate < 44100 ? size_t{1024}
                                  : size_t{2048}) *
                  static_cast<size_t>(channels)),
          overlap_(length_ / 16),
          wave_(length_),
          turns_(length_ / 2) {
        // Bands of hearing (Bark), their upper ends in Hz.
        static constexpr int kBands[] = {100,  200,  300,  400,  510,  630,  770,  920,  1080, 1270,  1480,  1720, 2000,
                                         2320, 2700, 3150, 3700, 4400, 5300, 6400, 7700, 9500, 12000, 15500, 24500};
        const int half = (rate * channels + 1) / 2;
        ends_.push_back(2);
        for (const int band : kBands) {
            if (half <= band || ends_.size() == 25) break;
            ends_.push_back(static_cast<size_t>(band) * length_ / static_cast<size_t>(half) / 2 * 2);
        }
        ends_.push_back(length_);
        const double pi = std::acos(-1.0);
        for (size_t i = 0; i < turns_.size(); ++i)
            turns_[i] = std::polar(1.0, 2 * pi * static_cast<double>(i) / static_cast<double>(length_));
    }

    // Appends the samples of one piece.
    void decode(BitReader& in, std::vector<int16_t>& out) {
        const double scale = 2 / std::sqrt(static_cast<double>(length_));  // to 16-bit samples
        std::vector<double> values(length_);
        for (size_t i = 0; i < 2; ++i) {
            const int power = static_cast<int>(in.bits(5));
            const double value = std::ldexp(static_cast<double>(in.bits(23)), power - 23) * scale;
            values[i] = in.bit() ? -value : value;
        }
        const size_t bands = ends_.size() - 1;
        std::vector<double> factors(bands);
        for (double& factor : factors)
            factor = std::pow(10.0, 0.0664 * static_cast<double>(std::min(in.bits(8), 95u))) * scale;
        size_t band = 0;
        for (size_t i = 2; i < length_;) {
            static constexpr size_t kRuns[16] = {2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13, 14, 15, 16, 32, 64};
            const size_t end = std::min(length_, i + 8 * (in.bit() ? kRuns[in.bits(4)] : 1));
            const int size = static_cast<int>(in.bits(4));
            for (; i < end; ++i) {
                while (band + 1 < bands && ends_[band + 1] <= i) ++band;
                if (size > 0) values[i] = in.signed_by_bit(static_cast<int>(in.bits(size))) * factors[band];
            }
        }
        transform(values);
        // It fades in over the end of the piece before.
        for (size_t i = 0; i < tail_.size(); ++i) {
            const double part = static_cast<double>(i) / static_cast<double>(overlap_);
            wave_[i] = tail_[i] * (1 - part) + wave_[i] * part;
        }
        tail_.resize(overlap_);
        for (size_t i = 0; i < overlap_; ++i) tail_[i] = wave_[length_ - overlap_ + i].real();
        for (size_t i = 0; i < length_ - overlap_; ++i)
            out.push_back(static_cast<int16_t>(std::lrint(std::max(-32768.0, std::min(32767.0, wave_[i].real())))));
    }

private:
    // values: the constant part, the highest frequency, then cosine and sine of each in between.
    void transform(const std::vector<double>& values) {
        std::fill(wave_.begin(), wave_.end(), 0);
        size_t bits = 0;
        while (size_t{1} << bits < length_) ++bits;
        const auto put = [&](size_t frequency, std::complex<double> value) {
            size_t turned = 0;
            for (size_t bit = 0; bit < bits; ++bit) turned |= (frequency >> bit & 1) << (bits - 1 - bit);
            wave_[turned] = value;
        };
        // Only the real part of the result counts, so the mirrored half can stay empty.
        put(0, values[0] / 2);
        put(length_ / 2, values[1] / 2);
        for (size_t i = 1; i < length_ / 2; ++i) put(i, {values[i * 2], -values[i * 2 + 1]});
        for (size_t half = 1; half < length_; half *= 2) {
            const size_t step = length_ / (half * 2);
            for (size_t start = 0; start < length_; start += half * 2)
                for (size_t i = 0; i < half; ++i) {
                    const std::complex<double> w = turns_[i * step], a = wave_[start + i], b = wave_[start + half + i];
                    // By hand: the library's product also looks after infinities, which costs most of the time.
                    const std::complex<double> turned(b.real() * w.real() - b.imag() * w.imag(),
                                                      b.real() * w.imag() + b.imag() * w.real());
                    wave_[start + i] = a + turned;
                    wave_[start + half + i] = a - turned;
                }
        }
    }

    size_t length_, overlap_;                         // samples of a piece, and of these shared with the next
    std::vector<size_t> ends_;                        // where the bands end; band n lies between ends n and n + 1
    std::vector<std::complex<double>> wave_, turns_;  // the piece, and the turns of the transform
    std::vector<double> tail_;                        // end of the piece before
};

}  // namespace

BinkFilm::BinkFilm(Bytes file) : file_(std::move(file)) {
    Reader in(file_);
    if (std::string(reinterpret_cast<const char*>(in.take(4)), 4) != "BIKi") fail("not a Bink film of revision i");
    in.get<uint32_t>();  // file size
    const uint32_t pictures = in.get<uint32_t>();
    in.take(8);  // largest picture, number of pictures again
    const uint32_t width = in.get<uint32_t>(), height = in.get<uint32_t>();
    const uint32_t rate = in.get<uint32_t>(), rate_divider = in.get<uint32_t>();
    const uint32_t flags = in.get<uint32_t>(), tracks = in.get<uint32_t>();
    if (width < 1 || height < 1 || width > 4096 || height > 4096 || rate == 0 || rate_divider == 0) fail("bad head");
    constexpr uint32_t kAlphaOrGrey = 0x120000;
    if (flags & kAlphaOrGrey || tracks > 1) fail("a kind of film the game does not have");
    width_ = static_cast<int>(width), height_ = static_cast<int>(height);
    rate_ = static_cast<double>(rate) / rate_divider;
    if (tracks == 1) {
        in.take(4);  // about the size of the buffer
        sound_rate_ = in.get<uint16_t>();
        const uint16_t kind = in.get<uint16_t>();
        in.take(4);  // number of the track
        constexpr uint16_t kStereo = 0x2000, kCosine = 0x1000;
        if (kind & kCosine || sound_rate_ < 4000) fail("a kind of sound the game does not have");
        channels_ = kind & kStereo ? 2 : 1;
    }
    if (pictures == 0 || pictures > file_.size() / 4) fail("bad number of pictures");
    for (uint32_t i = 0; i <= pictures; ++i) offsets_.push_back(in.get<uint32_t>() & ~1u);  // the lowest bit: a key
    for (size_t i = 0; i < pictures; ++i)
        if (offsets_[i] > offsets_[i + 1] || offsets_[i + 1] > file_.size()) fail("bad list of pictures");
    for (size_t i = 0; i < 3; ++i) {
        // Whole blocks of 16x16, so that a double block at the edge fits.
        const int half = i == 0 ? 1 : 2;
        Plane& plane = now_[i];
        plane.stride = (width_ / half + 15 + half) / 16 * 16;
        plane.rows = (height_ / half + 15 + half) / 16 * 16;
        plane.px.assign(static_cast<size_t>(plane.stride) * plane.rows, i == 0 ? 16 : 128);
    }
    before_ = now_;
}

BinkFilm::Parts BinkFilm::parts(int picture) const {
    const size_t start = offsets_[static_cast<size_t>(picture)], end = offsets_[static_cast<size_t>(picture) + 1];
    const uint8_t* data = file_.data() + start;
    if (channels_ == 0) return {{data, 0}, {data, end - start}};
    if (end - start < 4) fail("a picture is too short");
    uint32_t sound = 0;
    std::memcpy(&sound, data, 4);
    if (sound > end - start - 4) fail("a sound is longer than its picture");
    return {{data + 4, sound}, {data + 4 + sound, end - start - 4 - sound}};
}

Audio BinkFilm::sound() const {
    Audio out;
    if (channels_ == 0) return out;
    out.channels = channels_, out.rate = sound_rate_;
    SoundDecoder decoder(sound_rate_, channels_);
    for (int i = 0; i < pictures(); ++i) {
        const Part part = parts(i).sound;
        if (part.size <= 4) continue;
        BitReader in(part.data + 4, part.size - 4);  // after its size when decoded
        while (in.left() > 0) {
            decoder.decode(in, out.samples);
            in.align32();
        }
    }
    return out;
}

bool BinkFilm::next() {
    if (decoded_ == pictures()) return false;
    const Part video = parts(decoded_).video;
    BitReader in(video.data, video.size);
    in.skip(32);  // size of the brightness
    std::swap(now_, before_);
    const int half_width = (width_ + 1) / 2, half_height = (height_ + 1) / 2;
    PlaneDecoder(in, width_, height_, before_[0], now_[0]).decode();
    PlaneDecoder(in, half_width, half_height, before_[2], now_[2]).decode();  // red goes first
    PlaneDecoder(in, half_width, half_height, before_[1], now_[1]).decode();
    ++decoded_;
    return true;
}

void BinkFilm::draw(Image& out) const {
    if (out.w != width_ || out.h != height_) out = Image(width_, height_);
    // Television levels (BT.601), as 65536ths.
    const auto byte = [](int v) { return static_cast<uint32_t>(std::max(0, std::min(255, (v + 32768) >> 16))); };
    for (int y = 0; y < height_; ++y) {
        const uint8_t* bright = &now_[0].px[static_cast<size_t>(y) * now_[0].stride];
        const uint8_t* blue = &now_[1].px[static_cast<size_t>(y / 2) * now_[1].stride];
        const uint8_t* red = &now_[2].px[static_cast<size_t>(y / 2) * now_[2].stride];
        uint32_t* to = &out.at(0, y);
        for (int x = 0; x < width_; ++x) {
            const int l = (bright[x] - 16) * 76309, b = blue[x / 2] - 128, r = red[x / 2] - 128;
            to[x] =
                0xFF000000u | byte(l + 104597 * r) << 16 | byte(l - 25675 * b - 53279 * r) << 8 | byte(l + 132201 * b);
        }
    }
}

}  // namespace startopia
