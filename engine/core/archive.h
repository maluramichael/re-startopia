// Reads or writes a state: the same list of fields does both, so that the two cannot drift apart. Little-endian,
// without names; the owner of the format keeps a version number.
#pragma once
#include <array>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <type_traits>
#include <vector>

#include "core/bytes.h"

namespace startopia {

class Archive {
public:
    explicit Archive(Bytes& out) : out_(&out) {}
    explicit Archive(Reader& in) : in_(&in) {}

    bool loading() const { return in_ != nullptr; }
    [[noreturn]] void fail(const std::string& what) const { throw std::runtime_error("saved game: " + what); }

    // Numbers, enums, strings, containers of those, and whatever has a function archive(Archive&, T&).
    template <class... T>
    void operator()(T&... values) {
        (one(values), ...);
    }

    // A sequence, each element by the given function.
    template <class Sequence, class Each>
    void list(Sequence& values, Each each, size_t min_bytes_each = 1) {
        values.resize(count(values.size(), min_bytes_each));
        for (auto& v : values) each(v);
    }

private:
    size_t count(size_t size, size_t min_bytes_each = 1) {
        uint32_t n = static_cast<uint32_t>(size);
        if (loading()) return in_->count(min_bytes_each);
        one(n);
        return size;
    }

    template <class T>
    void one(T& v) {
        if constexpr (std::is_same_v<T, bool>) {
            uint8_t byte = v;
            one(byte);
            v = byte != 0;
        } else if constexpr (std::is_enum_v<T>) {
            static_assert(sizeof(T) == sizeof(int));
            raw(v);
        } else if constexpr (std::is_arithmetic_v<T>) {
            raw(v);
        } else {
            archive(*this, v);
        }
    }
    template <class T>
    void raw(T& v) {
        if (loading()) {
            v = in_->get<T>();
        } else {
            const uint8_t* p = reinterpret_cast<const uint8_t*>(&v);
            out_->insert(out_->end(), p, p + sizeof(T));
        }
    }
    void one(std::string& v) {
        v.resize(count(v.size()));
        for (char& c : v) raw(c);
    }
    template <class T>
    void one(std::vector<T>& v) {
        list(v, [this](T& e) { one(e); });
    }
    template <class T, size_t N>
    void one(std::array<T, N>& v) {
        for (T& e : v) one(e);
    }
    template <class T>
    void one(std::optional<T>& v) {
        bool there = v.has_value();
        one(there);
        if (loading()) v = there ? std::optional<T>(T{}) : std::nullopt;
        if (v) one(*v);
    }
    template <class T>
    void one(std::set<T>& v) {
        std::vector<T> all(v.begin(), v.end());
        one(all);
        if (loading()) v = std::set<T>(all.begin(), all.end());
    }
    template <class K, class T>
    void one(std::map<K, T>& v) {
        std::vector<K> keys;
        keys.reserve(v.size());
        for (const auto& entry : v) keys.push_back(entry.first);
        one(keys);
        if (loading()) v.clear();
        for (const K& key : keys) one(v[key]);
    }

    Bytes* out_ = nullptr;
    Reader* in_ = nullptr;
};

}  // namespace startopia
