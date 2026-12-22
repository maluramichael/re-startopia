#include "core/bytes.h"

#include <cstdio>
#include <fstream>
#include <iterator>

namespace startopia {

Bytes read_file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path);
    Bytes data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad()) throw std::runtime_error("cannot read " + path);
    return data;
}

bool write_file(const std::string& path, const Bytes& data) {
    const std::string next = path + ".new";
    {
        std::ofstream out(next, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        out.close();
        if (!out) return false;
    }
    std::remove(path.c_str());  // Windows does not rename onto a file
    return std::rename(next.c_str(), path.c_str()) == 0;
}

}  // namespace startopia
