// Runs the original game invisibly on its own desktop and drives it from a scenario file.
//   runner.exe <game folder> <scenario> <output folder> [seconds]
// Safeguards: job object (1 GB, one process, no display change), a watchdog on the visible desktop (windows,
// foreground, screen mode, audio session, sound modules) and a time limit.
// Scenario, one step per line, "#" starts a comment; x y are client coordinates:
//   wait <s>                  pause
//   frames <n>                wait until the game has presented n more frames
//   shot <name>               image from the game's surface, <name>.bmp
//   move <x> <y>              mouse pointer
//   click <x> <y> | rclick <x> <y>
//   wheel <notches>           mouse wheel, away from the player is positive
//   key <key>                 tap; keys: a-z, 0-9, esc, enter, space, tab, back, left, up, right, down, insert, delete, f1-f12
//   keydown <key> | keyup <key>
//   delay <ms>                extra sleep per frame (lowers the frame rate)
//   dump <name>               writable sections of the exe, <name>.bin
//   peek <name> <address>,<bytes>  the block that the pointer at this address names (hex), <name>.bin
//   trace <name>              Direct3D 7 calls of one frame (lights, states, draws), <name>.txt
//   random <seed>,<mask> <v1>,<v2>,...  call the original random generator (seed and mask hex, at most 8 decimal
//                             values) and fail the step if it returns anything else
//   demolish <deck>:<x>,<y> <0|1>  tear down the room on that cell as the original does, 1: as a worn out one
//   chart                     open the research chart as the button of a laboratory's window does
// The first image of a run is checked (see first_image_ok); if it fails the game is ended at once.
// Exit code: 0 good, 1 violation, 2 setup, 3 first image wrong, 4 scenario step failed.
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <audiopolicy.h>
#include <mmdeviceapi.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "shared.h"

namespace {

const char kDesktop[] = "re-startopia-oracle";

HANDLE g_job;
DWORD g_pid;
DWORD g_start;
Shared* g_shared;
volatile LONG g_violation, g_done, g_step_failed, g_gate_failed;
std::set<std::string> g_modules;
std::string g_out;
int g_width, g_height;  // expected size of every image

void say(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    printf("[%7.2f] ", g_start ? (GetTickCount() - g_start) / 1000.0 : 0.0);
    vprintf(fmt, ap);
    printf("\n");
    fflush(stdout);
    va_end(ap);
}

void violation(const std::string& why) {
    InterlockedExchange(&g_violation, 1);
    TerminateJobObject(g_job, 99);
    say("VIOLATION, game ended: %s", why.c_str());
}

// ---- watchdog on the visible desktop ----
BOOL CALLBACK find_visible(HWND h, LPARAM found) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == g_pid && IsWindowVisible(h)) *reinterpret_cast<HWND*>(found) = h;
    return TRUE;
}

bool has_audio_session(IMMDeviceEnumerator* en) {
    IMMDeviceCollection* devices = nullptr;
    if (FAILED(en->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &devices))) return false;
    bool found = false;
    UINT count = 0;
    devices->GetCount(&count);
    for (UINT i = 0; i < count && !found; ++i) {
        IMMDevice* dev = nullptr;
        if (FAILED(devices->Item(i, &dev))) continue;
        IAudioSessionManager2* mgr = nullptr;
        IAudioSessionEnumerator* sessions = nullptr;
        if (SUCCEEDED(dev->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr,
                                    reinterpret_cast<void**>(&mgr))) &&
            SUCCEEDED(mgr->GetSessionEnumerator(&sessions))) {
            int n = 0;
            sessions->GetCount(&n);
            for (int k = 0; k < n; ++k) {
                IAudioSessionControl* c = nullptr;
                IAudioSessionControl2* c2 = nullptr;
                if (FAILED(sessions->GetSession(k, &c))) continue;
                DWORD pid = 0;
                if (SUCCEEDED(c->QueryInterface(__uuidof(IAudioSessionControl2), reinterpret_cast<void**>(&c2)))) {
                    if (SUCCEEDED(c2->GetProcessId(&pid)) && pid == g_pid) found = true;
                    c2->Release();
                }
                c->Release();
            }
        }
        if (sessions) sessions->Release();
        if (mgr) mgr->Release();
        dev->Release();
    }
    devices->Release();
    return found;
}

void check_modules() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, g_pid);
    if (snap == INVALID_HANDLE_VALUE) return;
    MODULEENTRY32 m = {sizeof(m)};
    for (BOOL ok = Module32First(snap, &m); ok; ok = Module32Next(snap, &m)) {
        std::string low = m.szExePath;
        std::transform(low.begin(), low.end(), low.begin(),
                       [](unsigned char c) { return static_cast<char>(tolower(c)); });
        if (!g_modules.insert(low).second) continue;
        // A sound driver in the process means some path to the speakers was not blocked.
        for (const char* banned : {"\\audioses.dll", "\\wdmaud.drv", "\\midimap.dll"})
            if (low.find(banned) != std::string::npos) violation("sound module loaded: " + low);
    }
    CloseHandle(snap);
}

DEVMODEA screen_mode() {
    DEVMODEA m = {};
    m.dmSize = sizeof(m);
    EnumDisplaySettingsA(nullptr, ENUM_CURRENT_SETTINGS, &m);
    return m;
}

long g_rounds;

DWORD WINAPI watchdog(LPVOID) {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* en = nullptr;
    CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
                     reinterpret_cast<void**>(&en));
    if (!en) violation("cannot check for sound");
    const DEVMODEA before = screen_mode();
    while (!g_done) {
        HWND found = nullptr;
        EnumWindows(find_visible, reinterpret_cast<LPARAM>(&found));
        if (found) violation("window of the game on the visible desktop");
        DWORD fg = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &fg);
        if (fg == g_pid) violation("game in the foreground");
        const DEVMODEA now = screen_mode();
        if (now.dmPelsWidth != before.dmPelsWidth || now.dmPelsHeight != before.dmPelsHeight)
            violation("screen mode changed");
        check_modules();
        if (en && g_rounds % 5 == 0 && has_audio_session(en)) violation("audio session of the game");
        ++g_rounds;
        Sleep(50);
    }
    if (en) en->Release();
    CoUninitialize();
    return 0;
}

// ---- driver on the hidden desktop ----
BOOL CALLBACK collect(HWND h, LPARAM list) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == g_pid) reinterpret_cast<std::vector<HWND>*>(list)->push_back(h);
    return TRUE;
}

// Largest visible window of the game.
HWND main_window(HDESK desk) {
    std::vector<HWND> all;
    EnumDesktopWindows(desk, collect, reinterpret_cast<LPARAM>(&all));
    HWND best = nullptr;
    long area = 0;
    for (HWND h : all) {
        RECT c = {};
        if (!IsWindowVisible(h) || !GetClientRect(h, &c) || c.right * c.bottom <= area) continue;
        area = c.right * c.bottom;
        best = h;
    }
    return best;
}

std::vector<unsigned char> read_bmp(const std::string& path, int& w, int& h) {
    std::vector<unsigned char> px;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return px;
    BITMAPFILEHEADER fh = {};
    BITMAPINFOHEADER ih = {};
    if (fread(&fh, sizeof(fh), 1, f) == 1 && fread(&ih, sizeof(ih), 1, f) == 1 && ih.biBitCount == 32 &&
        ih.biHeight < 0 && ih.biWidth > 0 && ih.biWidth <= 4096 && ih.biHeight >= -4096) {
        w = ih.biWidth;
        h = -ih.biHeight;
        px.resize(static_cast<size_t>(w) * h * 4);
        if (fseek(f, fh.bfOffBits, SEEK_SET) || fread(px.data(), 1, px.size(), f) != px.size()) px.clear();
    }
    fclose(f);
    return px;
}

// Uncompressed 24 bit TGA, bottom row first, as the game's own screens are stored. Returned top-down as BGRX.
std::vector<unsigned char> read_tga(const std::string& path, int& w, int& h) {
    std::vector<unsigned char> px;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return px;
    unsigned char head[18] = {};
    if (fread(head, sizeof(head), 1, f) == 1 && head[2] == 2 && head[16] == 24 && !(head[17] & 0x20) &&
        !fseek(f, head[0], SEEK_CUR)) {
        w = head[12] | head[13] << 8;
        h = head[14] | head[15] << 8;
        if (w > 0 && h > 0 && w <= 4096 && h <= 4096) {
            px.resize(static_cast<size_t>(w) * h * 4);
            for (int y = h - 1; y >= 0 && !px.empty(); --y)
                for (int x = 0; x < w; ++x)
                    if (fread(&px[(static_cast<size_t>(y) * w + x) * 4], 3, 1, f) != 1) {
                        px.clear();
                        break;
                    }
        }
    }
    fclose(f);
    return px;
}

// The gate against capturing something else than the game: the first image must have the game's size and show the
// loading screen from the game data (ORACLE_FIRST). The game adds a progress bar and its version, hence 95 %.
bool first_image_ok(const std::string& path) {
    int w = 0, h = 0, rw = 0, rh = 0;
    const std::vector<unsigned char> px = read_bmp(path, w, h);
    if (px.empty() || w != g_width || h != g_height) {
        say("first image: size %dx%d, expected %dx%d", w, h, g_width, g_height);
        return false;
    }
    char ref[MAX_PATH] = {};
    GetEnvironmentVariableA("ORACLE_FIRST", ref, MAX_PATH);
    const std::vector<unsigned char> want = read_tga(ref, rw, rh);
    if (want.empty() || rw != w || rh != h) {
        say("first image: no reference of %dx%d in ORACLE_FIRST", w, h);
        return false;
    }
    size_t same = 0;
    for (size_t i = 0; i < px.size(); i += 4)
        same += abs(px[i] - want[i]) <= 8 && abs(px[i + 1] - want[i + 1]) <= 8 && abs(px[i + 2] - want[i + 2]) <= 8;
    const double share = same / (static_cast<double>(w) * h);
    say("first image: %.4f of the loading screen", share);
    return share >= 0.95;
}

int key_code(const std::string& name) {
    if (name.size() == 1) return toupper(static_cast<unsigned char>(name[0]));
    const struct {
        const char* name;
        int vk;
    } keys[] = {{"esc", VK_ESCAPE}, {"enter", VK_RETURN}, {"space", VK_SPACE}, {"tab", VK_TAB}, {"back", VK_BACK},
                {"left", VK_LEFT},  {"up", VK_UP},        {"right", VK_RIGHT}, {"down", VK_DOWN},
                {"insert", VK_INSERT}, {"delete", VK_DELETE}};
    for (const auto& k : keys)
        if (name == k.name) return k.vk;
    if (name[0] == 'f') return VK_F1 + atoi(name.c_str() + 1) - 1;
    return 0;
}

struct Step {
    int line;
    std::string cmd, a, b;
};

struct Ctx {
    HDESK desk;
    std::vector<Step> steps;
};

bool wait_for(const volatile long& value, long target, int seconds) {
    for (int i = 0; i < seconds * 100 && value < target && !g_done; ++i) Sleep(10);
    return value >= target;
}

// Asks the hook for an image or a dump: at the next presentation, else on the game's thread.
bool request(HWND h, volatile long& request_count, volatile long& done, char* target, const std::string& path) {
    lstrcpynA(target, path.c_str(), MAX_PATH);
    const long want = InterlockedIncrement(&request_count);
    for (int i = 0; i < 30 && done < want && !g_done; ++i) Sleep(10);
    if (done < want) PostMessageA(h, kShotMessage, 0, 0);
    return wait_for(done, want, 10);
}

bool random_step(const Step& s, HWND h) {
    unsigned long seed = 0, mask = 0;
    if (sscanf(s.a.c_str(), "%lx,%lx", &seed, &mask) != 2) return false;
    std::vector<unsigned long> want;
    for (const char* p = s.b.c_str(); *p;) {
        char* end = nullptr;
        want.push_back(strtoul(p, &end, 10));
        if (end == p) return false;
        p = *end == ',' ? end + 1 : end;
    }
    if (want.empty() || want.size() > kRandomMax) return false;
    g_shared->random_seed = seed;
    g_shared->random_mask = mask;
    g_shared->random_count = static_cast<long>(want.size());
    const long request_number = InterlockedIncrement(&g_shared->random_request);
    PostMessageA(h, kShotMessage, 0, 0);
    if (!wait_for(g_shared->random_done, request_number, 10)) {
        say("  NO call of the original");
        return false;
    }
    std::string got;
    bool same = true;
    for (size_t i = 0; i < want.size(); ++i) {
        got += (i ? "," : "") + std::to_string(g_shared->random_out[i]);
        same &= g_shared->random_out[i] == want[i];
    }
    say("  original 0x6C0320 returned %s%s", got.c_str(), same ? "" : ", NOT the expected values");
    return same;
}

// space <type>,<along>,<across>,<wall> <deck>:<x>,<y>=<0|1>;...  (docs/oracle.md)
bool space_step(const Step& s, HWND h) {
    int type = 0, along = 0, across = 0, wall = 0;
    if (sscanf(s.a.c_str(), "%d,%d,%d,%d", &type, &along, &across, &wall) != 4) return false;
    std::vector<int> want;
    for (const char* p = s.b.c_str(); *p;) {
        int deck = 0, x = 0, y = 0, value = 0, used = 0;
        if (want.size() >= kSpaceMax || sscanf(p, "%d:%d,%d=%d%n", &deck, &x, &y, &value, &used) != 4) return false;
        const size_t i = want.size();
        g_shared->space_deck[i] = deck, g_shared->space_x[i] = x, g_shared->space_y[i] = y;
        want.push_back(value);
        p += used;
        if (*p == ';') ++p;
    }
    if (want.empty()) return false;
    g_shared->space_type = type, g_shared->space_along = along;
    g_shared->space_across = across, g_shared->space_wall = wall;
    g_shared->space_count = static_cast<long>(want.size());
    const long request_number = InterlockedIncrement(&g_shared->space_request);
    PostMessageA(h, kShotMessage, 0, 0);
    if (!wait_for(g_shared->space_done, request_number, 10)) {
        say("  NO call of the original");
        return false;
    }
    bool same = true;
    for (size_t i = 0; i < want.size(); ++i) {
        const bool differs = g_shared->space_out[i] != want[i];
        same &= !differs;
        say("  original 0x46D520 type %d at %d:%d,%d = %d%s", type, g_shared->space_deck[i], g_shared->space_x[i],
            g_shared->space_y[i], g_shared->space_out[i], differs ? ", NOT the expected value" : "");
    }
    return same;
}

// demolish <deck>:<x>,<y> <damaged>  (docs/oracle.md)
bool demolish_step(const Step& s, HWND h) {
    if (sscanf(s.a.c_str(), "%d:%d,%d", &g_shared->demolish_deck, &g_shared->demolish_x, &g_shared->demolish_y) != 3)
        return false;
    g_shared->demolish_damaged = atoi(s.b.c_str()) != 0;
    const long request_number = InterlockedIncrement(&g_shared->demolish_request);
    PostMessageA(h, kShotMessage, 0, 0);
    if (!wait_for(g_shared->demolish_done, request_number, 10)) {
        say("  NO call of the original");
        return false;
    }
    if (!g_shared->demolish_found) say("  no room on that cell");
    return g_shared->demolish_found != 0;
}

void press(HWND h, int vk, bool down) {
    g_shared->keys[vk & 255] = down;
    // Arrows, Insert and Delete carry the extended bit, else they read as keys of the number pad.
    const bool extended = (vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_INSERT || vk == VK_DELETE;
    const LPARAM scan = static_cast<LPARAM>(MapVirtualKeyA(vk, MAPVK_VK_TO_VSC) | (extended ? 0x100 : 0)) << 16;
    PostMessageA(h, down ? WM_KEYDOWN : WM_KEYUP, vk, scan | (down ? 1 : 0xC0000001));
}

LPARAM point_to(HWND h, int x, int y) {
    POINT p = {x, y};
    ClientToScreen(h, &p);
    g_shared->x = p.x;
    g_shared->y = p.y;
    const LPARAM at = MAKELPARAM(x, y);
    PostMessageA(h, WM_MOUSEMOVE, 0, at);
    return at;
}

bool run_step(const Step& s, HWND h) {
    if (s.cmd == "wait") {
        Sleep(static_cast<DWORD>(atof(s.a.c_str()) * 1000));
    } else if (s.cmd == "frames") {
        return wait_for(g_shared->flips, g_shared->flips + atol(s.a.c_str()), 60);
    } else if (s.cmd == "shot") {
        const std::string path = g_out + "\\" + s.a + ".bmp";
        static bool checked = false;
        bool got = request(h, g_shared->shot_request, g_shared->shot_done, g_shared->shot_path, path);
        if (!checked) {
            // The loading screen fades in and out: take images until one shows it, for at most 20 s.
            checked = true;
            bool ok = got && first_image_ok(path);
            for (const DWORD until = GetTickCount() + 20000; !ok && !g_done && GetTickCount() < until;) {
                Sleep(250);
                got = request(h, g_shared->shot_request, g_shared->shot_done, g_shared->shot_path, path);
                ok = got && first_image_ok(path);
            }
            if (!ok) {
                DeleteFileA(path.c_str());
                InterlockedExchange(&g_gate_failed, 1);
                TerminateJobObject(g_job, 98);
                say("GATE CLOSED: the first image is wrong, game ended. Do not use the images of this run.");
                return false;
            }
        }
        say("  %s %ldx%ld flips=%ld blits=%ld", got ? "image" : "NO image", g_shared->width, g_shared->height,
            g_shared->flips, g_shared->blits);
        return got;
    } else if (s.cmd == "move") {
        point_to(h, atoi(s.a.c_str()), atoi(s.b.c_str()));
    } else if (s.cmd == "click" || s.cmd == "rclick") {
        const bool left = s.cmd == "click";
        const LPARAM at = point_to(h, atoi(s.a.c_str()), atoi(s.b.c_str()));
        Sleep(100);
        g_shared->keys[left ? VK_LBUTTON : VK_RBUTTON] = 1;
        PostMessageA(h, left ? WM_LBUTTONDOWN : WM_RBUTTONDOWN, left ? MK_LBUTTON : MK_RBUTTON, at);
        Sleep(150);  // held long enough for a game that polls once per frame
        g_shared->keys[left ? VK_LBUTTON : VK_RBUTTON] = 0;
        PostMessageA(h, left ? WM_LBUTTONUP : WM_RBUTTONUP, 0, at);
    } else if (s.cmd == "key" || s.cmd == "keydown" || s.cmd == "keyup") {
        const int vk = key_code(s.a);
        if (!vk) return false;
        if (s.cmd != "keyup") press(h, vk, true);
        if (s.cmd == "key") Sleep(150);
        if (s.cmd != "keydown") press(h, vk, false);
    } else if (s.cmd == "wheel") {
        const int delta = atoi(s.a.c_str()) * WHEEL_DELTA;
        PostMessageA(h, WM_MOUSEWHEEL, MAKEWPARAM(0, delta), MAKELPARAM(g_shared->x, g_shared->y));
    } else if (s.cmd == "delay") {
        g_shared->flip_delay = atol(s.a.c_str());
    } else if (s.cmd == "dump" || s.cmd == "peek") {
        unsigned long address = 0, bytes = 0;
        if (s.cmd == "peek" && sscanf(s.b.c_str(), "%lx,%lx", &address, &bytes) != 2) return false;
        g_shared->peek_address = address;
        g_shared->peek_bytes = bytes;
        const std::string path = g_out + "\\" + s.a + ".bin";
        const bool got = request(h, g_shared->dump_request, g_shared->dump_done, g_shared->dump_path, path);
        say("  %s flips=%ld", got ? "dump" : "NO dump", g_shared->flips);
        return got;
    } else if (s.cmd == "random") {
        return random_step(s, h);
    } else if (s.cmd == "space") {
        return space_step(s, h);
    } else if (s.cmd == "demolish") {
        return demolish_step(s, h);
    } else if (s.cmd == "chart") {
        const long request_number = InterlockedIncrement(&g_shared->chart_request);
        PostMessageA(h, kShotMessage, 0, 0);
        return wait_for(g_shared->chart_done, request_number, 10);
    } else if (s.cmd == "trace") {
        // Starts at one Flip and ends at the next; a game that does not flip writes none.
        const std::string path = g_out + "\\" + s.a + ".txt";
        lstrcpynA(g_shared->trace_path, path.c_str(), MAX_PATH);
        const long want = InterlockedIncrement(&g_shared->trace_request);
        const bool got = wait_for(g_shared->trace_done, want, 20);
        say("  %s flips=%ld", got ? "trace" : "NO trace", g_shared->flips);
        return got;
    } else {
        return false;
    }
    return true;
}

DWORD WINAPI driver(LPVOID p) {
    Ctx& c = *static_cast<Ctx*>(p);
    if (!SetThreadDesktop(c.desk)) return 1;
    HWND h = nullptr;
    for (int i = 0; i < 3000 && !h && !g_done; ++i) {
        Sleep(10);
        h = main_window(c.desk);
    }
    if (!h) {
        say("no window after 30 s");
        InterlockedExchange(&g_step_failed, 1);
        return 1;
    }
    // A window on another desktop is never activated by Windows itself.
    PostMessageA(h, WM_ACTIVATEAPP, TRUE, 0);
    PostMessageA(h, WM_ACTIVATE, WA_ACTIVE, 0);
    PostMessageA(h, WM_SETFOCUS, 0, 0);
    for (const Step& s : c.steps) {
        if (g_done) break;
        if (HWND now = main_window(c.desk)) h = now;
        say("line %d: %s %s %s", s.line, s.cmd.c_str(), s.a.c_str(), s.b.c_str());
        if (!run_step(s, h)) {
            say("step failed");
            InterlockedExchange(&g_step_failed, 1);
            break;
        }
    }
    return 0;
}

std::vector<Step> read_steps(const char* path) {
    std::vector<Step> steps;
    FILE* f = fopen(path, "r");
    if (!f) return steps;
    char line[1024];
    for (int number = 1; fgets(line, sizeof(line), f); ++number) {
        char cmd[32] = {}, a[64] = {}, b[512] = {};
        if (sscanf(line, "%31s %63s %511s", cmd, a, b) < 1 || cmd[0] == '#') continue;
        steps.push_back({number, cmd, a, b});
    }
    fclose(f);
    return steps;
}

int fail(const char* what) {
    say("error: %s (%lu)", what, GetLastError());
    return 2;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        printf("runner.exe <game folder> <scenario> <output folder> [seconds <= 900]\n");
        return 2;
    }
    CreateMutexA(nullptr, TRUE, "Local\\re-startopia-oracle-runner");
    if (GetLastError() == ERROR_ALREADY_EXISTS) return fail("another oracle run is active");

    const std::string dir = argv[1];
    g_out = argv[3];
    Ctx ctx;
    ctx.steps = read_steps(argv[2]);
    if (ctx.steps.empty()) return fail("empty scenario");
    double limit = argc > 4 ? atof(argv[4]) : 120.0;
    if (limit <= 0 || limit > 900) limit = 900;
    char size[32] = "640x480";
    GetEnvironmentVariableA("ORACLE_SIZE", size, sizeof(size));
    if (sscanf(size, "%dx%d", &g_width, &g_height) != 2) return fail("ORACLE_SIZE");

    char self[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, self, MAX_PATH);
    const std::string hook = std::string(self).substr(0, std::string(self).find_last_of('\\') + 1) + "hook.dll";
    SetEnvironmentVariableA("ORACLE_LOG", (g_out + "\\hook.log").c_str());

    HANDLE map = CreateFileMappingA(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Shared), kSharedName);
    g_shared = static_cast<Shared*>(MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared)));
    if (!g_shared) return fail("shared memory");
    ZeroMemory(g_shared, sizeof(Shared));

    ctx.desk = CreateDesktopA(kDesktop, nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!ctx.desk) return fail("CreateDesktop");

    g_job = CreateJobObjectA(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION lim = {};
    lim.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_PROCESS_MEMORY | JOB_OBJECT_LIMIT_JOB_MEMORY |
                                           JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_ACTIVE_PROCESS |
                                           JOB_OBJECT_LIMIT_DIE_ON_UNHANDLED_EXCEPTION;
    lim.BasicLimitInformation.ActiveProcessLimit = 1;
    lim.ProcessMemoryLimit = lim.JobMemoryLimit = 1024u * 1024u * 1024u;
    if (!SetInformationJobObject(g_job, JobObjectExtendedLimitInformation, &lim, sizeof(lim))) return fail("job limit");
    JOBOBJECT_BASIC_UI_RESTRICTIONS ui = {
        JOB_OBJECT_UILIMIT_DISPLAYSETTINGS | JOB_OBJECT_UILIMIT_DESKTOP | JOB_OBJECT_UILIMIT_EXITWINDOWS |
        JOB_OBJECT_UILIMIT_SYSTEMPARAMETERS | JOB_OBJECT_UILIMIT_READCLIPBOARD | JOB_OBJECT_UILIMIT_WRITECLIPBOARD};
    if (!SetInformationJobObject(g_job, JobObjectBasicUIRestrictions, &ui, sizeof(ui))) return fail("job UI limits");

    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    const std::string exe = dir + "\\st-oracle.exe";  // see run.py
    std::string cmd = "\"" + exe + "\"";
    std::string desktop = std::string("WinSta0\\") + kDesktop;
    STARTUPINFOA si = {sizeof(si)};
    si.lpDesktop = &desktop[0];
    si.dwFlags = STARTF_USESHOWWINDOW | STARTF_FORCEOFFFEEDBACK;
    si.wShowWindow = SW_SHOWNOACTIVATE;
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessA(exe.c_str(), &cmd[0], nullptr, nullptr, FALSE, CREATE_SUSPENDED | BELOW_NORMAL_PRIORITY_CLASS,
                        nullptr, dir.c_str(), &si, &pi))
        return fail("CreateProcess");
    if (!AssignProcessToJobObject(g_job, pi.hProcess)) {
        TerminateProcess(pi.hProcess, 98);
        return fail("AssignProcessToJobObject");
    }
    g_pid = pi.dwProcessId;
    g_start = GetTickCount();
    say("pid %lu, limit %.0f s", g_pid, limit);
    HANDLE dog = CreateThread(nullptr, 0, watchdog, nullptr, 0, nullptr);

    // Load the hook before the entry point: the loader thread of a suspended process runs it after the imports.
    void* remote = VirtualAllocEx(pi.hProcess, nullptr, hook.size() + 1, MEM_COMMIT, PAGE_READWRITE);
    WriteProcessMemory(pi.hProcess, remote, hook.c_str(), hook.size() + 1, nullptr);
    HANDLE load = CreateRemoteThread(
        pi.hProcess, nullptr, 0,
        reinterpret_cast<LPTHREAD_START_ROUTINE>(GetProcAddress(GetModuleHandleA("kernel32.dll"), "LoadLibraryA")),
        remote, 0, nullptr);
    DWORD module = 0;
    if (load && WaitForSingleObject(load, 20000) == WAIT_OBJECT_0) GetExitCodeThread(load, &module);
    if (!module || !g_shared->hooked) {
        TerminateJobObject(g_job, 97);
        InterlockedExchange(&g_done, 1);
        WaitForSingleObject(dog, 5000);
        return fail("hook.dll did not load, game not started (see hook.log)");
    }
    ResumeThread(pi.hThread);
    HANDLE drv = CreateThread(nullptr, 0, driver, &ctx, 0, nullptr);

    HANDLE both[2] = {pi.hProcess, drv};
    const DWORD wait = WaitForMultipleObjects(2, both, FALSE, static_cast<DWORD>(limit * 1000));
    DWORD code = 0;
    if (wait == WAIT_OBJECT_0) {
        GetExitCodeProcess(pi.hProcess, &code);
        say("the game ended by itself, code 0x%lx", code);
        InterlockedExchange(&g_step_failed, 1);
    } else if (wait == WAIT_TIMEOUT) {
        say("time limit");
        InterlockedExchange(&g_step_failed, 1);
    }
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION used = {};
    QueryInformationJobObject(g_job, JobObjectExtendedLimitInformation, &used, sizeof(used), nullptr);
    TerminateJobObject(g_job, 0);
    const bool gone = WaitForSingleObject(pi.hProcess, 5000) == WAIT_OBJECT_0;
    InterlockedExchange(&g_done, 1);
    WaitForSingleObject(drv, 5000);
    WaitForSingleObject(dog, 5000);
    say("process gone=%d, peak memory %u MB, watchdog rounds %ld, violation=%ld", gone,
        static_cast<unsigned>(used.PeakProcessMemoryUsed >> 20), g_rounds, g_violation);
    CloseHandle(g_job);
    CloseDesktop(ctx.desk);
    if (g_violation) return 1;
    if (g_gate_failed) return 3;
    return g_step_failed ? 4 : 0;
}
