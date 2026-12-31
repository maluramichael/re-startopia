// Bounds-checked little-endian reading for the game file formats.
#pragma once
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace startopia {

using Bytes = std::vector<uint8_t>;

// A file that is not there or may not be read. main() adds what the player can do about a file of the game.
struct CannotOpen : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Whole file into memory. Throws when it cannot be opened (CannotOpen) or read.
Bytes read_file(const std::string& path);

// Written beside and moved over, so that a failure leaves the old file. false if it could not be written.
bool write_file(const std::string& path, const Bytes& data);

class Reader {
public:
    explicit Reader(const Bytes& data) : data_(data) {}

    bool done() const { return pos_ >= data_.size(); }
    size_t pos() const { return pos_; }
    int peek() const { return done() ? -1 : data_[pos_]; }

    const uint8_t* take(size_t n) {
        if (n > data_.size() - pos_) fail("unexpected end of file");
        const uint8_t* p = data_.data() + pos_;
        pos_ += n;
        return p;
    }

    template <class T>
    T get() {
        T v;
        std::memcpy(&v, take(sizeof(T)), sizeof(T));
        return v;
    }

    // Element count that must still fit into the file, so a broken count cannot force a huge allocation.
    uint32_t count(size_t min_bytes_each) {
        const uint32_t n = get<uint32_t>();
        if (n > (data_.size() - pos_) / min_bytes_each) fail("count larger than the file");
        return n;
    }

    std::string cstr() {
        const size_t start = pos_;
        while (get<uint8_t>() != 0) {
        }
        return std::string(data_.begin() + start, data_.begin() + pos_ - 1);
    }

    [[noreturn]] void fail(const std::string& what) const {
        throw std::runtime_error(what + " at byte " + std::to_string(pos_));
    }

private:
    const Bytes& data_;
    size_t pos_ = 0;
};

}  // namespace startopia
