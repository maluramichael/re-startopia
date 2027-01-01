#include "platform/settings.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <utility>
#include <vector>

namespace startopia {
namespace {

constexpr const char* kModes[] = {"windowed", "borderless", "fullscreen"};

// The whole text as a number from 0 to 16384, else -1.
int number(const std::string& text) {
    if (text.empty() || text.size() > 5 || text.find_first_not_of("0123456789") != std::string::npos) return -1;
    const int n = std::atoi(text.c_str());
    return n <= 16384 ? n : -1;
}

std::string trimmed(const std::string& text) {
    const size_t first = text.find_first_not_of(" \t\r"), last = text.find_last_not_of(" \t\r");
    return first == std::string::npos ? "" : text.substr(first, last - first + 1);
}

// The place of value among the names, else -1.
template <size_t N>
int index_of(const char* const (&names)[N], const std::string& value) {
    for (size_t i = 0; i < N; ++i)
        if (value == names[i]) return static_cast<int>(i);
    return -1;
}

}  // namespace

bool set(Settings& s, const std::string& key, const std::string& value) {
    const auto flag = [&](bool& out) {
        if (value != "0" && value != "1") return false;
        out = value == "1";
        return true;
    };
    const auto count = [&](int& out) {
        const int n = number(value);
        if (n < 0) return false;
        out = n;
        return true;
    };
    if (key == "window") {
        for (int i = 0; i < 3; ++i)
            if (value == kModes[i] || (i == 0 && value == "window")) {
                s.window = static_cast<WindowMode>(i);
                return true;
            }
        return false;
    }
    const auto percent = [&](int& out) {
        const int n = number(value);
        if (n < 0 || n > 100) return false;
        out = n;
        return true;
    };
    if (key == "master_volume") return percent(s.master_volume);
    if (key == "music_volume") return percent(s.music_volume);
    if (key == "sfx_volume") return percent(s.sfx_volume);
    if (key == "voice_volume") return percent(s.voice_volume);
    if (key == "width") return count(s.width);
    if (key == "height") return count(s.height);
    if (key == "ui_scale") return count(s.ui_scale);
    if (key == "integer_scale") return flag(s.integer_scale);
    if (key == "mouse_capture") return flag(s.mouse_capture);
    if (key == re::perf::kLevelKey) {
        const int i = index_of(re::perf::kLevelNames, value);
        if (i < 0) return false;
        s.performance_display = static_cast<re::perf::Level>(i);
        return true;
    }
    if (key == re::perf::kCornerKey) {
        const int i = index_of(re::perf::kCornerNames, value);
        if (i < 0) return false;
        s.performance_corner = static_cast<re::perf::Corner>(i);
        return true;
    }
    if (key == "borders") {
        if (value != "blur" && value != "black") return false;
        s.blur_borders = value == "blur";
        return true;
    }
    return false;
}

Levels levels(const Settings& s) {
    const auto level = [&](int percent) { return static_cast<float>(s.master_volume * percent) / 10000.0f; };
    return {level(s.music_volume), level(s.sfx_volume), level(s.voice_volume)};
}

bool parse_size(const std::string& text, int& width, int& height) {
    const size_t x = text.find('x');
    if (x == std::string::npos) return false;
    const int w = number(text.substr(0, x)), h = number(text.substr(x + 1));
    if (w <= 0 || h <= 0) return false;
    width = w, height = h;
    return true;
}

std::vector<std::pair<std::string, std::string>> entries(const Settings& s) {
    return {{"window", kModes[static_cast<int>(s.window)]},
            {"width", std::to_string(s.width)},
            {"height", std::to_string(s.height)},
            {"ui_scale", std::to_string(s.ui_scale)},
            {"integer_scale", s.integer_scale ? "1" : "0"},
            {"borders", s.blur_borders ? "blur" : "black"},
            {"mouse_capture", s.mouse_capture ? "1" : "0"},
            {re::perf::kLevelKey, re::perf::kLevelNames[static_cast<int>(s.performance_display)]},
            {re::perf::kCornerKey, re::perf::kCornerNames[static_cast<int>(s.performance_corner)]},
            {"master_volume", std::to_string(s.master_volume)},
            {"music_volume", std::to_string(s.music_volume)},
            {"sfx_volume", std::to_string(s.sfx_volume)},
            {"voice_volume", std::to_string(s.voice_volume)}};
}

std::vector<std::pair<std::string, std::string>> load_lines(const std::string& path) {
    std::vector<std::pair<std::string, std::string>> lines;
    std::ifstream in(path);
    for (std::string line; std::getline(in, line);) {
        const size_t equals = line.find('=');
        if (equals != std::string::npos)
            lines.emplace_back(trimmed(line.substr(0, equals)), trimmed(line.substr(equals + 1)));
    }
    return lines;
}

std::string ini_line(const std::string& path, const std::string& key) {
    for (const auto& line : load_lines(path))
        if (line.first == key) return line.second;
    return "";
}

Settings load_settings(const std::string& path) {
    Settings s;
    for (const auto& line : load_lines(path)) set(s, line.first, line.second);
    return s;
}

bool save_lines(const std::string& path, std::vector<std::pair<std::string, std::string>> missing) {
    std::string text;
    {
        std::ifstream in(path);
        for (std::string line; std::getline(in, line);) {
            const std::string key = trimmed(line.substr(0, line.find('=')));
            for (auto it = missing.begin(); it != missing.end(); ++it)
                if (line.find('=') != std::string::npos && key == it->first) {
                    line = it->first + "=" + it->second;
                    missing.erase(it);
                    break;
                }
            text += line + "\n";
        }
    }
    for (const auto& entry : missing) text += entry.first + "=" + entry.second + "\n";
    // Written beside and moved over, so a crash leaves either the old or the new file.
    const std::string next = path + ".new";
    {
        std::ofstream out(next, std::ios::trunc);
        out << text;
        if (!out) return false;
    }
    std::remove(path.c_str());
    return std::rename(next.c_str(), path.c_str()) == 0;
}

bool save_settings(const std::string& path, const Settings& settings) {
    return save_lines(path, entries(settings));
}

}  // namespace startopia
