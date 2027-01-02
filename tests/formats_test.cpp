#ifdef _WIN32
#include <windows.h>
#else
#include <strings.h>

#include <filesystem>
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <numeric>

#include <re/test.h>

#include "formats/dds.h"
#include "formats/pose.h"
#include "formats/ssm.h"
#include "formats/text.h"
#include "formats/tfa.h"

using namespace startopia;
using re::test::check;

namespace {

// Builds file contents for the synthetic cases.
struct Writer {
    Bytes data;
    template <class T>
    Writer& put(T v) {
        const auto* p = reinterpret_cast<const uint8_t*>(&v);
        data.insert(data.end(), p, p + sizeof(T));
        return *this;
    }
    Writer& str(const char* s) {
        do {
            data.push_back(static_cast<uint8_t>(*s));
        } while (*s++);
        return *this;
    }
};

bool throws(const std::function<void()>& fn) {
    try {
        fn();
    } catch (const std::exception&) {
        return true;
    }
    return false;
}

Bytes dds(uint32_t w, uint32_t h, const char* fourcc, const Bytes& pixels) {
    uint32_t header[31] = {};
    header[0] = 124;
    header[2] = h;
    header[3] = w;
    header[18] = 32;
    if (fourcc) {
        header[19] = 4;
        std::memcpy(&header[20], fourcc, 4);
    } else {
        header[19] = 0x41;
        header[21] = 32;
        header[22] = 0xFF0000;
        header[23] = 0xFF00;
        header[24] = 0xFF;
        header[25] = 0xFF000000;
    }
    Writer out;
    out.data = {'D', 'D', 'S', ' '};
    for (const uint32_t v : header) out.put(v);
    out.data.insert(out.data.end(), pixels.begin(), pixels.end());
    return out.data;
}

// All files with this extension (lower case, with dot) below dir.
#ifdef _WIN32
void find_files(const std::string& dir, const std::string& extension, std::vector<std::string>& out) {
    WIN32_FIND_DATAA found;
    const HANDLE h = FindFirstFileA((dir + "/*").c_str(), &found);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const std::string name = found.cFileName;
        if (name == "." || name == "..") continue;
        if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            find_files(dir + "/" + name, extension, out);
        } else if (name.size() > extension.size() &&
                   _stricmp(name.c_str() + name.size() - extension.size(), extension.c_str()) == 0) {
            out.push_back(dir + "/" + name);
        }
    } while (FindNextFileA(h, &found));
    FindClose(h);
}
#else
void find_files(const std::string& dir, const std::string& extension, std::vector<std::string>& out) {
    for (const auto& entry : std::filesystem::recursive_directory_iterator(dir)) {
        const std::string path = entry.path().string();
        if (entry.is_regular_file() && path.size() > extension.size() &&
            strcasecmp(path.c_str() + path.size() - extension.size(), extension.c_str()) == 0)
            out.push_back(path);
    }
}
#endif

// Runs load on every file, reports each failure and the totals.
void read_all(const std::string& game, const std::string& extension, const std::function<void(const Bytes&)>& load) {
    std::vector<std::string> files;
    find_files(game + "/app", extension, files);
    size_t read = 0;
    for (const std::string& file : files) {
        try {
            load(read_file(file));
            ++read;
        } catch (const std::exception& e) {
            check(false, file + ": " + e.what());
        }
    }
    re::test::progress(extension.substr(1), static_cast<long long>(read), static_cast<long long>(files.size()));
    check(!files.empty() && read == files.size(),
          "every " + extension + " reads (" + std::to_string(read) + " of " + std::to_string(files.size()) + ")");
}

}  // namespace

RE_TEST(formats_dds_dxt1) {
    // Red and blue end points, indices 0 1 2 3 in the first row.
    Writer block;
    block.put<uint16_t>(0xF800).put<uint16_t>(0x001F).put<uint32_t>(0xE4);
    const Image image = decode_dds(dds(4, 4, "DXT1", block.data));
    check(image.w == 4 && image.h == 4, "4x4");
    check(image.at(0, 0) == 0xFFFF0000 && image.at(1, 0) == 0xFF0000FF, "end points");
    check(image.at(2, 0) == 0xFFAA0055 && image.at(3, 0) == 0xFF5500AA, "thirds");
    check(!image.translucent, "DXT1 pictures are not");
}

RE_TEST(formats_dds_dxt3) {
    Writer block;
    block.put<uint64_t>(0x0F).put<uint16_t>(0x07E0).put<uint16_t>(0).put<uint32_t>(0);
    const Image image = decode_dds(dds(4, 4, "DXT3", block.data));
    check(image.at(0, 0) == 0xFF00FF00 && image.at(1, 0) == 0x0000FF00, "explicit alpha");
    check(image.translucent, "DXT3 pictures are blended");
}

RE_TEST(formats_dds_argb_and_errors) {
    Writer pixels;
    pixels.put<uint32_t>(0x11223344).put<uint32_t>(0x55667788);
    const Image image = decode_dds(dds(2, 1, nullptr, pixels.data));
    check(image.at(0, 0) == 0x11223344 && image.at(1, 0) == 0x55667788, "pixels as stored");
    check(throws([&] { decode_dds(dds(2, 2, nullptr, pixels.data)); }), "too short");
    check(throws([&] { decode_dds(dds(1, 1, nullptr, pixels.data)); }), "too long");
    check(throws([&] { decode_dds(dds(4, 4, "DXT5", Bytes(16))); }), "other format");
    check(throws([] { decode_dds(Bytes(8)); }), "not a DDS");
}

RE_TEST(formats_text_lines) {
    const std::string file = "// note\r\n[Menu]\r\nStart: New game\r\n\r\n; more\r\nContagion = 0.5\r\nif\r\n\x1a";
    const auto lines = parse_text(Bytes(file.begin(), file.end()));
    check(lines.size() == 3, "comments, blanks and headers are no lines");
    check(lines.size() == 3 && lines[0].section == "Menu" && lines[0].key == "Start" && lines[0].value == "New game",
          "key: value");
    check(lines.size() == 3 && lines[1].key == "Contagion" && lines[1].value == "0.5", "key = value");
    check(lines.size() == 3 && lines[2].key.empty() && lines[2].value == "if", "bare line");
    check(throws([] { parse_text(Bytes{'a', 0}); }), "binary");
}

RE_TEST(formats_ssm_mesh) {
    Writer w;
    w.put<uint8_t>(8).put<uint8_t>(0).put<uint32_t>(3);
    for (int i = 0; i < 9; ++i) w.put<float>(static_cast<float>(i));
    w.put<uint8_t>(0).put<uint16_t>(1).put<uint16_t>(0);
    w.str("skin.tga").str("mat").put<uint8_t>(0).put<uint8_t>(0).put<uint32_t>(0);
    w.put<uint32_t>(3);
    for (uint32_t i = 0; i < 3; ++i) w.put(i).put(0.0f).put(1.0f).put(0.0f).put(0.0f).put(1.0f);
    w.put<uint32_t>(1).put<uint32_t>(0).put<uint32_t>(1).put<uint32_t>(0x02000002).put(0.0f).put(0.0f).put(1.0f);
    w.str("box").str("root");
    const Model model = load_ssm(w.data);
    check(model.meshes.size() == 1 && model.meshes[0].name == "box" && model.meshes[0].parent == "root", "names");
    const Submesh& s = model.meshes.at(0).submeshes.at(0);
    check(s.texture == "skin.tga" && s.material == "mat" && s.vertices.size() == 3, "submesh");
    check(s.faces.at(0).vertex[2] == 2 && s.faces.at(0).flag[2] == 2, "face index and flag");
    Bytes cut = w.data;
    cut.pop_back();
    check(throws([&] { load_ssm(cut); }), "truncated file");
}

RE_TEST(formats_ssm_cleans_up_bone_weights) {
    Writer w;
    w.put<uint8_t>(4).put<uint32_t>(4);
    for (int i = 0; i < 12; ++i) w.put(0.0f);
    w.put<uint8_t>(1).put<uint32_t>(3);
    for (int joint = 0; joint < 3; ++joint) {
        w.str("joint");
        for (int i = 0; i < 15; ++i) w.put(0.0f);
        w.put<int32_t>(-1).put<int32_t>(-1).put<int32_t>(-1);
    }
    w.put<uint32_t>(0).put(30.0f);
    w.put<int32_t>(0).put(1.0f).put<int32_t>(1).put(0.09f).put<int32_t>(2).put(0.1f).put<int32_t>(-1);
    w.put<int32_t>(0).put(0.05f).put<int32_t>(1).put(0.2f).put<int32_t>(2).put(0.6f);
    w.put<int32_t>(0).put(0.01f).put<int32_t>(-1);
    w.put<int32_t>(1).put(0.05f).put<int32_t>(2).put(0.01f).put<int32_t>(-1);
    w.put<int32_t>(2).put(0.0f).put<int32_t>(-1).put<int32_t>(-1);

    const Model model = load_ssm(w.data);
    const auto& weights = model.meshes.at(0).animation.weights;
    const auto& first = weights.at(0);
    check(first.size() == 2 && first[0].joint == 0 && first[1].joint == 2, "keep the extra at the threshold");
    check(std::abs(first.at(1).weight - 1.0f / 11.0f) < 0.00001f, "apply the threshold before normalization");
    const auto& replaced = weights.at(1);
    check(replaced.size() == 2 && replaced[0].joint == 2 && replaced[1].joint == 1, "promote the last surviving extra");
    check(std::abs(replaced.at(0).weight - 0.75f) < 0.00001f && std::abs(replaced.at(1).weight - 0.25f) < 0.00001f,
          "divide by the sum of the survivors");
    const auto& single = weights.at(2);
    check(single.size() == 1 && single[0].joint == 1 && single[0].weight == 1.0f, "keep a lone small main weight");
    check(weights.at(3).at(0).weight == 0.0f, "keep a zero sum");
}

RE_TEST_DATA(data_textures_all) {
    read_all(game_dir, ".ddt", [](const Bytes& b) { decode_dds(b); });
}

RE_TEST_DATA(data_models_all) {
    read_all(game_dir, ".ssm", [](const Bytes& b) {
        const Model model = load_ssm(b);
        const Model raw = parse_ssm(b);
        for (size_t m = 0; m < model.meshes.size(); ++m) {
            const Mesh& mesh = model.meshes[m];
            const auto& points = raw.meshes.at(m).animation.weights;
            for (size_t p = 0; p < points.size(); ++p) {
                const auto& weights = mesh.animation.weights.at(p);
                const double sum = std::accumulate(weights.begin(), weights.end(), 0.0,
                                                   [](double total, const Weight& w) { return total + w.weight; });
                if (!(std::abs(sum - 1.0) < 0.00001))
                    throw std::runtime_error("bone weights do not sum to one in mesh " + mesh.name);
                if (weights.size() < 2) continue;
                const auto& source = points[p];
                double kept = 0;
                for (const Weight& w : source)
                    if (w.weight >= 0.1f) kept += w.weight;
                for (const Weight& w : weights) {
                    if (std::none_of(source.begin(), source.end(), [&](const Weight& original) {
                            return original.joint == w.joint && original.weight >= 0.1f &&
                                   std::abs(original.weight / kept - w.weight) < 0.00001;
                        }))
                        throw std::runtime_error("unexpected bone weight in mesh " + mesh.name);
                }
            }
        }
    });
}

// Every sound, music and speech file decodes to its announced length.
RE_TEST_DATA(data_sounds_all) {
    read_all(game_dir, ".tfa", [](const Bytes& b) { decode_tfa(b); });
}

RE_TEST_DATA(data_texts_all) {
    read_all(game_dir, ".txt", [](const Bytes& b) { parse_text(b); });
    // Content, not only "no exception": the interface strings are a section of several hundred "key: value" lines.
    const auto lines = parse_text(read_file(game_dir + "/app/text/English/interface.txt"));
    const auto keyed = std::count_if(lines.begin(), lines.end(), [](const TextLine& l) { return !l.key.empty(); });
    check(keyed > 300 && keyed == static_cast<std::ptrdiff_t>(lines.size()) && lines.front().section == "Interface",
          "interface.txt: " + std::to_string(keyed) + " strings");
}

RE_TEST(formats_pose_follows_the_joints) {
    // One joint with an identity bind matrix; in frame 1 it stands 10 further in y and 20 in z, in joint space.
    Mesh mesh;
    mesh.points = {{1, 2, 3}};
    Animation& a = mesh.animation;
    a.joints.resize(1);
    a.joints[0].matrix = {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0};
    a.frames = 3;
    a.keys.assign(3 * 15, 0);
    for (size_t f = 0; f < 3; ++f) a.keys[f * 15] = a.keys[f * 15 + 4] = a.keys[f * 15 + 8] = 1;
    a.keys[15 + 10] = 10;
    a.keys[15 + 11] = 20;
    a.weights = {{{0, 1.0f}}};
    a.takes = {{"wave", 0}, {"rest", 2}};

    const Vec3 bind = skin_point(mesh, pose(a, {0, 0, 0}), 0);
    check(bind.x == 1 && bind.y == 2 && bind.z == 3, "bind pose");
    // Joint space has y and z the other way round, so the point moves down in both; a frame and a half in, the take of
    // two frames is halfway back to its first.
    const Vec3 whole = skin_point(mesh, pose(a, take_moment(a, "wave", 1)), 0);
    check(whole.x == 1 && whole.y == -8 && whole.z == -17, "frame 1");
    const Vec3 half = skin_point(mesh, pose(a, take_moment(a, "wave", 1.5)), 0);
    check(half.y == -3 && half.z == -7, "between frame 1 and frame 0");
    check(take_moment(a, "wave", 4).from == 0, "the take loops");
    bool threw = false;
    try {
        take_moment(a, "walk", 0);
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "unknown take");
}

RE_TEST(formats_pose_stands_for_a_take_the_model_lacks) {
    Animation a;
    a.takes = {{"towalk", 0}, {"Stand", 2}, {"getItem", 6}, {"drunkgetup", 8}};
    a.frames = 10, a.frame_rate = 30;
    const auto frame = [&](const char* take, const Playback& how) { return played_moment(a, take, how).from; };
    check(played_take(a, "getitem").name == "getItem", "a take it has");
    check(frame("getitem", {0, 0.04f}) == 7 && frame("getitem", {0, 9}) == 7, "once, it rests on the last frame");
    check(frame("getitem", {0, -1, 0.5f}) == 7, "half a beat is half the take");
    check(played_take(a, "climbout").name.empty(), "a take it lacks");
    check(frame("climbout", {5}) == 0 && frame("climbout", {5, -1, 0.9f}) == 0,
          "over and over: the file's first frame");
    check(frame("climbout", {0, 0.1f}) == 0, "once: the first frame for a round");
    check(frame("climbout", {0.1, 0.2f}) == 5, "and then it stands, by the clock");
    check(frame("drunksleep", {5}) == 8, "drunk, it lies as it will get up");
    a.takes = {{"drinking", 0}, {"drink", 4}};
    check(played_take(a, "drink").name == "drinking", "the first of two names for it");
    check(frame("sitting", {0, 5}) == 0, "nothing to stand with either");
}

// The races whose model lacks a take the game asks for, or has it under another name; frames as the exe resolves them.
RE_TEST_DATA(formats_pose_takes_of_the_races) {
    struct Case {
        const char *file, *wanted, *played;
        uint32_t frame;
    };
    for (const Case& c :
         {Case{"gor.ssm", "getitem", "", 0},  // the file has "getitiem", which the original does not know
          Case{"gor.ssm", "drunksleep", "drunkgetup", 926}, Case{"gor.ssm", "breathatbar", "baridle01", 0},
          Case{"gem slug.ssm", "sitting", "", 0}, Case{"gem slug.ssm", "table", "", 0},
          Case{"gem slug.ssm", "drunksleep", "", 0}, Case{"salt hog.ssm", "fix", "fix", 0},
          Case{"salt hog.ssm", "dance", "dancing", 185}, Case{"karmarama.ssm", "breathatbar", "baridle01", 0},
          Case{"turk.ssm", "breathatbar", "baridle01", 0}, Case{"malesiren.ssm", "breathatbar", "barbreathing", 0},
          Case{"malesiren.ssm", "drink", "drinking", 0}, Case{"grey.ssm", "drink", "drinking", 369},
          Case{"memau/memau.SSM", "eat", "eat", 0}, Case{"memau/memau.SSM", "climbout", "", 0},
          Case{"memau/memau.SSM", "talk", "", 0}, Case{"vermin/wreevilat.SSM", "climbout", "climbout", 0},
          Case{"vermin/wreevilat.SSM", "eat", "", 0}}) {
        const std::string path = game_dir + "/app/data/" + c.file, name = std::string(c.file) + " " + c.wanted;
        const Model model = load_ssm(read_file(path));
        for (const Mesh& mesh : model.meshes) {
            if (mesh.animation.joints.size() < 5) continue;  // what it carries
            const std::string played = played_take(mesh.animation, c.wanted).name;
            check(played == c.played, name + " plays \"" + played + "\"");
            const uint32_t frame = played_moment(mesh.animation, c.wanted, {}).from;
            if (c.frame || played.empty()) check(frame == c.frame, name + " at frame " + std::to_string(frame));
        }
    }
}

// The wall flag of the station: where its lowest point is at three frames, computed apart from the engine.
RE_TEST_DATA(formats_pose_wall_flag) {
    const Model model = load_ssm(read_file(game_dir + "/app/data/wallflag/wallflag.SSM"));
    const auto flag =
        std::find_if(model.meshes.begin(), model.meshes.end(), [](const Mesh& m) { return m.name == "flag"; });
    check(flag != model.meshes.end() && flag->points.size() > 149, "the flag mesh");
    if (flag == model.meshes.end() || flag->points.size() <= 149) return;
    struct At {
        double frame;
        float y, z;
    };
    for (const At& at : {At{0, 6.54f, -872.77f}, At{16, 16.11f, -812.35f}, At{30, 17.45f, -887.08f}}) {
        const Vec3 p =
            skin_point(*flag, pose(flag->animation, take_moment(flag->animation, "flagflap", at.frame)), 149);
        check(std::abs(p.x - 251.08f) < 0.1f && std::abs(p.y - at.y) < 0.1f && std::abs(p.z - at.z) < 0.1f,
              "frame " + std::to_string(at.frame) + ": " + std::to_string(p.y) + " " + std::to_string(p.z));
    }
}
