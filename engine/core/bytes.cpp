#include <re/ci_path.h>

#include "core/bytes.h"

#include <cstdio>
#include <fstream>
#include <iterator>

namespace startopia {

Bytes read_file(const std::string& path) {
    std::ifstream in(re::ci_path(path), std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path);
    Bytes data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (in.bad()) throw std::runtime_error("cannot read " + path);
    return data;
}

bool write_file(const std::string& path, const Bytes& data) {
    const std::string target = re::ci_path(path);
    const std::string next = target + ".new";
    {
        std::ofstream out(next, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        out.close();
        if (!out) return false;
    }
    std::remove(target.c_str());  // Windows does not rename onto a file
    return std::rename(next.c_str(), target.c_str()) == 0;
}

}  // namespace startopia
