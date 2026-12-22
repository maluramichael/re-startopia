// Bounds-checked reading of single bits, the lowest bit of each byte first.
#pragma once
#include <cstddef>
#include <cstdint>
#include <stdexcept>

namespace startopia {

class BitReader {
public:
    BitReader(const uint8_t* data, size_t bytes) : data_(data), end_(bytes * 8) {}

    size_t left() const { return end_ - at_; }

    // The next n bits (0 to 32) without going on; past the end they are 0.
    uint32_t peek(int n) const {
        uint64_t v = 0;
        const size_t first = at_ / 8, bytes = end_ / 8;
        for (size_t i = 0; i < 5 && first + i < bytes; ++i) v |= static_cast<uint64_t>(data_[first + i]) << (8 * i);
        return static_cast<uint32_t>((v >> (at_ % 8)) & ((uint64_t{1} << n) - 1));
    }
    void skip(int n) {
        if (static_cast<size_t>(n) > left()) throw std::runtime_error("bit stream ends too early");
        at_ += static_cast<size_t>(n);
    }
    uint32_t bits(int n) {
        const uint32_t v = peek(n);
        skip(n);
        return v;
    }
    bool bit() { return bits(1) != 0; }
    // value, or its negative if the next bit is set. 0 has no sign bit.
    int signed_by_bit(int value) { return value != 0 && bit() ? -value : value; }

    // To the next multiple of 32 bits, or to the end.
    void align32() {
        const size_t to = (at_ + 31) / 32 * 32;
        at_ = to < end_ ? to : end_;
    }

private:
    const uint8_t* data_;
    size_t end_, at_ = 0;
};

}  // namespace startopia
