// Kinds of reports that players sent for one of the rebuilds: a case named report_... per thing that has to hold here.
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include <re/log.h>
#include <re/test.h>

#include "core/clock.h"
#include "films.h"
#include "gfx/layout.h"
#include "gfx/renderer.h"
#include "menu/own_text.h"
#include "options.h"
#include "platform.h"
#include "platform/files.h"
#include "platform/pacer.h"
#include "platform/window.h"
#include "re/launcher/system.h"
#include "stand_in_game.h"
#include "start_log.h"
#include "station_sound.h"

using namespace startopia;
using re::test::check;

namespace {

// A new folder for one case, with the separator. New at each call: the leak check runs a case twice.
std::string case_folder(const std::string& name) {
    static int count = 0;
    const std::string dir = temp_folder() + process_id() + "_" + name + std::to_string(++count) + "/";
    make_folder(dir);
    return dir;
}

std::string content_of(const std::string& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// The log of the test program goes into a file for as long as this lives.
struct LogTo {
    explicit LogTo(std::string file) : path(std::move(file)) { re::log_open(path); }
    ~LogTo() { re::log_open(""); }  // closes it: nothing opens a file without a name
    std::string path;
};

// The game itself, hidden, on that folder: its exit code and the lines of its log.
struct HiddenStart {
    re::launcher::RunResult result;
    std::vector<std::string> log;
    std::string last() const { return log.empty() ? "no log" : log.back(); }
};

HiddenStart start_hidden(const std::string& game) {
    const std::string log = case_folder("log") + "startopia.log";
    re::launcher::Run start;
    start.exe = STARTOPIA_APP;
    start.args = {"-data", game, "-background"};
    start.wait = true;
    start.timeout_ms = 6 * 60 * 1000;  // as generous as for the other runs of the engine
    re::launcher::set_env("STARTOPIA_LOG", log);
    HiddenStart out{re::launcher::run(start), {}};
    re::launcher::set_env("STARTOPIA_LOG", "");
    std::ifstream in(log);
    for (std::string line; std::getline(in, line);) out.log.push_back(line);
    return out;
}

// The films of a folder, as before the menu: they end as films that were watched, and the log names each.
void films_are_left_out(const std::string& dir) {
    Window window("test", 640, 480, true);
    const auto renderer = make_gdi_renderer(window);
    const LogTo log(case_folder("films") + "log.txt");
    check(play_films({dir + "eidos.bik", dir + "startopia.bik"}, 0, window, *renderer), "as ended: " + dir);
    const std::string said = content_of(log.path);
    check(said.find("eidos.bik left out") != std::string::npos &&
              said.find("startopia.bik left out") != std::string::npos,
          "the log names them: " + said);
}

}  // namespace

RE_TEST(report_portable_data_switch) {
    for (const char* name : {"-data", "-game"}) {
        const char* const argv[] = {"startopia", name, "somewhere"};
        check(parse(3, argv).game == "somewhere", name);
    }
}

RE_TEST(report_portable_ini_names_the_game) {
    const std::string dir = case_folder("ini");
    std::ofstream(dir + "startopia.ini") << "language=German\ngame=E:\\StarTopia\n";
    make_folder(dir + "data");
    check(game_folder("", dir) == "E:\\StarTopia", "the key game of the ini beside the program");
    check(game_folder("elsewhere", dir) == "elsewhere", "the switch goes before it");
}

RE_TEST(report_portable_found_inside_the_original) {
    const std::string dir = case_folder("inside");
    make_folder(dir + "data");
    check(game_folder("", dir) == dir, "data beside the program");
}

RE_TEST(report_portable_saves_beside_the_program) {
    const std::string dir = case_folder("saves");
    const std::string without = user_folder(dir);
    check(without == user_folder() && without.find("re-startopia") != std::string::npos,
          "the player's folder without a folder user: " + without);
    make_folder(dir + "user");
    const std::string with = user_folder(dir);
    check(with.rfind(dir + "user", 0) == 0 && with.size() == dir.size() + 5 && path_exists(with),
          "the folder user beside the program: " + with);
}

RE_TEST(report_start_failure_log) {
    const std::string dir = case_folder("copy");
    check(log_head(dir).find("\nedition: no GOG files (disc or Steam), languages: none") != std::string::npos,
          "an empty folder: " + log_head(dir));
    make_folder(dir + "text");
    make_folder(dir + "text/German");
    std::ofstream(dir + "text/German/FrontEnd.txt") << "x";
    std::ofstream(dir + "goggame.dll") << "x";
    const std::string head = log_head(dir);
    check(head.rfind("RE Startopia ", 0) == 0 && head.find("\nsystem: ") != std::string::npos &&
              head.find("\ngame folder: " + dir) != std::string::npos &&
              head.find("\nedition: GOG, languages: German") != std::string::npos,
          head);

    // A folder without the game.
    const std::string empty = case_folder("empty");
    const HiddenStart start = start_hidden(empty);
    check(start.result.started && !start.result.timed_out && start.result.exit_code == 1,
          "exit code " + std::to_string(start.result.exit_code));
    const std::vector<std::string>& lines = start.log;
    check(!lines.empty() && lines.front().rfind("RE Startopia ", 0) == 0, "the head comes first");
    check(std::find(lines.begin(), lines.end(), "game folder: " + empty) != lines.end(), "the folder is named");
    check(lines.size() >= 2 && lines[lines.size() - 2] == "start: pictures" &&
              lines.back().rfind("error: cannot open " + empty, 0) == 0 &&
              lines.back().find("backdrop") != std::string::npos,
          "the last lines name the step and the missing file: " + start.last());
}

RE_TEST(report_other_edition_missing_film) {
    films_are_left_out(case_folder("nofilms"));
}

RE_TEST(report_other_edition_missing_language) {
    const std::string dir = case_folder("languages");
    make_folder(dir + "text");
    for (const char* language : {"English", "German"}) {
        make_folder(dir + "text/" + language);
        std::ofstream(dir + "text/" + language + "/FrontEnd.txt") << "x";
    }
    {
        const LogTo log(case_folder("said") + "log.txt");
        check(pick_language(dir, "", "French") == "English", "English instead of what is not there");
        check(content_of(log.path).find("French") != std::string::npos, "the log names it");
    }
    check(pick_language(dir, "German", "French") == "German" && pick_language(dir, "", "German") == "German",
          "what is there");

    // A copy without English.
    const std::string german = case_folder("german");
    make_folder(german + "text");
    make_folder(german + "text/German");
    std::ofstream(german + "text/German/FrontEnd.txt") << "x";
    check(pick_language(german, "", "") == "German" && pick_language(german, "", "English") == "German",
          "the one it has");
    check(pick_language(case_folder("notext"), "", "") == "English", "none at all");
}

RE_TEST(report_other_edition_missing_sound) {
    const std::string dir = case_folder("sound");
    std::ofstream(dir + "noise.TFA") << "not a sound";
    const LogTo log(case_folder("said") + "log.txt");
    for (const char* name : {"menu.TFA", "noise.TFA"}) {
        check(load_sound(dir + name).samples.empty(), std::string("silent: ") + name);
        check(content_of(log.path).find(name) != std::string::npos, std::string("the log names ") + name);
    }
}

RE_TEST(report_other_edition_missing_data) {
    const std::string game = stand_in_game(case_folder("partial"));
    const std::string needed = "backdrop texture.tga.ddt";
    check(std::remove((game + "/data/Screens/" + needed).c_str()) == 0, "taken away");
    const HiddenStart start = start_hidden(game);
    check(start.result.exit_code == 1 && start.last().find(needed) != std::string::npos &&
              start.last().find("-data <folder>") != std::string::npos,
          "one message with the file and what to do: " + start.last());
}

RE_TEST(report_movies_broken_film_is_skipped) {
    const std::string dir = case_folder("noise");
    std::string noise;
    for (int i = 0; i < 100; ++i) noise += static_cast<char>(i * 37 + 11);
    for (const char* name : {"eidos.bik", "startopia.bik"}) std::ofstream(dir + name, std::ios::binary) << noise;
    films_are_left_out(dir);
}

// Window and full screen differ only in the size of the client area, which is all the layout knows.
RE_TEST(report_wide_screen) {
    for (const std::pair<int, int> size : {std::pair<int, int>{3440, 1440}, std::pair<int, int>{5120, 1440}}) {
        const int w = size.first, h = size.second;
        for (const bool integer : {true, false})
            for (const bool menu : {true, false}) {
                const std::string at = std::to_string(w) + "x" + std::to_string(h) + (menu ? " menu" : " station") +
                                       (integer ? ", whole factor" : "");
                const Layout l = make_layout(w, h, 0, integer, menu);
                check(l.ui >= 1, at + ": the interface factor");
                const re::ViewRect d = l.design();
                check(d.x >= 0 && d.y >= 0 && d.x + d.w <= w && d.y + d.h <= h, at + ": the picture in the window");
                check(std::abs(d.x - (w - d.x - d.w)) <= 1 && std::abs(d.y - (h - d.y - d.h)) <= 1, at + ": centred");
                check(std::abs(d.w * 3 - d.h * 4) <= 4, at + ": 4:3");
                for (const int x : {0, w / 2, w - 1})
                    for (const int y : {0, h / 2, h - 1}) {
                        // Left of the picture is the border, right of it too: nothing wraps into it or past it.
                        const int sx = l.scene_x(x), sy = l.scene_y(y);
                        check((x < d.x) == (sx < 0) && (x >= d.x + d.w) == (sx >= kScreenWidth), at + ": scene x");
                        check((y < d.y) == (sy < 0) && (y >= d.y + d.h) == (sy >= kScreenHeight), at + ": scene y");
                        check(l.ui_x(x) >= 0 && l.ui_x(x) <= l.ui_width && l.ui_y(y) >= 0 && l.ui_y(y) <= l.ui_height,
                              at + ": interface");
                    }
            }
    }
}

// Weeks of uptime: 28 days, and across 2^32 milliseconds (49.7 days), where a 32 bit count wraps.
RE_TEST(report_long_uptime) {
    struct Back {
        ~Back() { clock_ahead = 0; }
    } back;
    constexpr long long kDay = 24LL * 3600 * 1000000000LL, kWrap = (1LL << 32) * 1000000LL;
    for (const long long at : {28 * kDay, kWrap - 250000000LL}) {
        clock_ahead = 0;
        clock_ahead = at - clock_now();
        const auto real_start = std::chrono::steady_clock::now();
        const double start = clock_seconds();
        Pacer pacer;
        for (int i = 0; i < 31; ++i) pacer.wait();  // the first one is due at once: half a second
        const double took = clock_seconds() - start;
        const double real = std::chrono::duration<double>(std::chrono::steady_clock::now() - real_start).count();
        const std::string after = " after " + std::to_string(at / kDay) + " days";
        check(std::abs(took - real) < 0.001, "the frame time is the true difference" + after);
        check(took > 30 * Pacer::kPicture - 0.002 && took < 5, "60 pictures a second" + after);
    }
}

namespace {

// The code of a source file: comments and texts blanked, a character literal is a 0, the lines stay.
std::string code_of(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size();) {
        const char c = text[i], next = i + 1 < text.size() ? text[i + 1] : '\0';
        size_t end = i + 1;
        if (c == '/' && next == '/') {
            end = std::min(text.find('\n', i), text.size());
        } else if (c == '/' && next == '*') {
            const size_t close = text.find("*/", i + 2);
            end = close == std::string::npos ? text.size() : close + 2;
        } else if (c == '"' || (c == '\'' && !(i && std::isalnum(static_cast<unsigned char>(text[i - 1]))))) {
            while (end < text.size() && text[end] != c && text[end] != '\n') end += text[end] == '\\' ? 2 : 1;
            end = std::min(end + 1, text.size());
            if (c == '\'') out += '0';
        } else {
            out += c;
            ++i;
            continue;
        }
        for (; i < end; ++i)
            if (text[i] == '\n') out += '\n';
    }
    return out;
}

// What a source file must not hold: assembly of the original, and long lists of bytes that nobody says are ours.
std::vector<std::string> foreign_content(const std::string& text) {
    std::vector<std::string> found;
    const std::string code = code_of(text);
    for (const char* word : {"__asm", "_emit"})
        if (code.find(word) != std::string::npos) found.emplace_back(word);

    std::vector<std::string> lines{""};
    for (const char c : text)
        if (c == '\n')
            lines.emplace_back();
        else
            lines.back() += c;

    size_t line = 0, first = 0, bytes = 0;
    const auto end_run = [&] {
        bool ours = false;
        for (size_t i = first < 5 ? 0 : first - 5; bytes > 64 && i <= first; ++i)
            ours = ours || lines[i].find("// own data:") != std::string::npos;
        if (bytes > 64 && !ours)
            found.push_back(std::to_string(bytes) + " bytes from line " + std::to_string(first + 1));
        bytes = 0;
    };
    for (size_t i = 0; i < code.size();) {
        const unsigned char c = static_cast<unsigned char>(code[i]);
        if (std::isalnum(c) || c == '_' || c == '.') {
            size_t end = i;
            while (end < code.size() && (std::isalnum(static_cast<unsigned char>(code[end])) || code[end] == '_' ||
                                         code[end] == '.' || code[end] == '\''))
                ++end;
            const std::string word = code.substr(i, end - i);
            char* rest = nullptr;
            const unsigned long value = std::strtoul(word.c_str(), &rest, 0);
            if (std::isdigit(c) && value <= 255 && std::string(rest).find_first_not_of("uUlL") == std::string::npos) {
                if (!bytes) first = line;
                ++bytes;
            } else {
                end_run();
            }
            i = end;
            continue;
        }
        line += c == '\n';
        if (!std::isspace(c) && c != ',' && c != '{' && c != '}' && c != '-') end_run();
        ++i;
    }
    end_run();
    return found;
}

// Every file below a folder, as paths from the root of the sources.
void walk(const std::string& root, const std::string& folder, std::vector<std::string>& out) {
    for (const std::string& file : files_in(root + folder)) out.push_back(folder + "/" + file);
    for (const std::string& below : folders_in(root + folder))
        if (below != "." && below != "..") walk(root, folder + "/" + below, out);
}

}  // namespace

// No machine code, game files or tables of the original in the sources. The only pictures are our own compositions.
RE_TEST(report_no_original_content) {
    const std::vector<std::string> own_artwork = {"app/startopia.ico", "launcher/art/icon.png",
                                                  "launcher/art/lettering.png", "launcher/art/spine.png",
                                                  "launcher/art/title.png"};
    std::string list;
    for (int i = 0; i < 65; ++i) list += "0x1" + std::to_string(i % 10) + ", ";
    check(foreign_content("__asm nop\n").size() == 1 && foreign_content("x[] = {" + list + "};").size() == 1,
          "the search finds what it looks for");
    check(foreign_content("// own data: a test\nx[] = {" + list + "};").empty() &&
              foreign_content("// __asm \"_emit\"\nf(\"__asm\");").empty(),
          "and not what is ours, in comments or in texts");

    const std::string root = STARTOPIA_SOURCE "/";
    std::vector<std::string> files;
    for (const char* folder : {"engine", "app", "launcher", "setup"}) walk(root, folder, files);
    check(files.size() > 100, "the sources are there: " + std::to_string(files.size()));
    std::string wrong;
    for (const std::string& file : files) {
        const std::string text = content_of(root + file);
        if (std::find(own_artwork.begin(), own_artwork.end(), file) != own_artwork.end()) continue;
        if (text.find('\0') != std::string::npos) {
            wrong += "\n" + file + ": a binary file";
            continue;
        }
        for (const std::string& what : foreign_content(text)) wrong += "\n" + file + ": " + what;
    }
    check(wrong.empty(), wrong);
}
