#include "formats/text.h"

#include <algorithm>
#include <cctype>

#include "platform/files.h"

namespace startopia {
namespace {

std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t"), b = s.find_last_not_of(" \t");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

bool is_key(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '_' || c == ' ' || c == '-' || c == '.';
    });
}

}  // namespace

std::vector<TextLine> parse_text(const Bytes& data) {
    if (std::find(data.begin(), data.end(), uint8_t{0}) != data.end())
        throw std::runtime_error("binary content in a text file");
    std::vector<TextLine> lines;
    std::string section;
    for (size_t start = 0; start < data.size();) {
        size_t end = start;
        while (end < data.size() && data[end] != '\n' && data[end] != '\r' && data[end] != 0x1A) ++end;
        const std::string line = trim(std::string(data.begin() + start, data.begin() + end));
        start = end + 1;
        if (line.empty() || line[0] == ';' || line.compare(0, 2, "//") == 0) continue;
        if (line.front() == '[' && line.back() == ']') {
            section = line.substr(1, line.size() - 2);
            continue;
        }
        const size_t cut = line.find_first_of(":=");
        const std::string key = cut == std::string::npos ? std::string() : trim(line.substr(0, cut));
        if (is_key(key))
            lines.push_back({section, key, trim(line.substr(cut + 1))});
        else
            lines.push_back({section, std::string(), line});
    }
    return lines;
}

std::string text_file(const std::string& game_dir, const std::string& language, const std::string& name) {
    const std::string own = game_dir + "/text/" + language + "/" + name;
    return path_exists(own) ? own : game_dir + "/text/English/" + name;
}

}  // namespace startopia
