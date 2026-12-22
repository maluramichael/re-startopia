// re-startopia-launcher.exe: a window with every setting of startopia.ini and every switch of startopia.exe as a
// control (model.h). Play writes startopia.ini beside the exe and starts the game, which lies in the same folder.
//   re-startopia-launcher [-ini <file>] [-set <id>=<value>]... [-tab <n>] [-save] [-play] [-shot <file.bmp>]
//                         [-background] [-quit]
// The switches drive it without mouse and keyboard. In background mode (-background, -quit, -shot,
// STARTOPIA_BACKGROUND) the window lies outside every screen, startopia.ini is only touched when -ini names a file, and
// -play waits for the game, which runs hidden for one frame, and exits with its code.
#include <windows.h>

#include <commctrl.h>
#include <shlobj.h>

#include <cstdlib>
#include <string>
#include <vector>

#include <re/background.h>

#include "gfx/bmp.h"
#include "model.h"
#include "options.h"
#include "platform/files.h"
#include "platform/window.h"

// Themed controls; CMake's linker writes this into the manifest, with asInvoker.
#pragma comment(linker,                                                                                          \
                "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' " \
                "processorArchitecture='x86' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace startopia::launcher {
namespace {

// Control ids: the field's control is kField + its index in fields().
constexpr int kField = 100, kLabel = 200, kTabStrip = 2, kSave = 3, kBrowse = 4, kStatus = 5, kHelp = 6;
constexpr int kWidth = 480, kRow = 28, kMargin = 14, kLabelWidth = 180, kTop = 44;  // at 96 dpi

struct Command {
    std::string ini, shot;
    std::vector<std::string> sets;  // id=value
    int tab = 0;
    bool save = false, play = false, background = false, quit = false;
};

struct Window {
    HWND hwnd = nullptr;
    HFONT font = nullptr;
    Command command;
    int dpi = 96, rows = 0, exit_code = 0;
};

Window g;

int scaled(int pixels) {
    return MulDiv(pixels, g.dpi, 96);
}

HWND item(int id) {
    return GetDlgItem(g.hwnd, id);
}

HWND control(const char* class_name, const char* text, DWORD style, int x, int y, int w, int h, int id,
             DWORD extended = 0) {
    const HWND handle =
        CreateWindowExA(extended, class_name, text, WS_CHILD | style, scaled(x), scaled(y), scaled(w), scaled(h),
                        g.hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleA(nullptr), nullptr);
    SendMessageA(handle, WM_SETFONT, reinterpret_cast<WPARAM>(g.font), TRUE);
    return handle;
}

std::string text_of(HWND handle) {
    std::string text(static_cast<size_t>(GetWindowTextLengthA(handle)) + 1, '\0');
    text.resize(static_cast<size_t>(GetWindowTextA(handle, &text[0], static_cast<int>(text.size()))));
    return text;
}

// The values behind the entries of each drop-down list, in their order.
std::vector<std::vector<std::string>> g_choices;

void add_choice(size_t i, const std::string& value, const std::string& label) {
    SendMessageA(item(kField + static_cast<int>(i)), CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
    g_choices[i].push_back(value);
}

std::string value_of(size_t i) {
    const HWND handle = item(kField + static_cast<int>(i));
    switch (fields()[i].kind) {
        case Kind::kCheck:
        case Kind::kToggle:
            return SendMessageA(handle, BM_GETCHECK, 0, 0) == BST_CHECKED ? "1" : "0";
        case Kind::kChoice: {
            const LRESULT at = SendMessageA(handle, CB_GETCURSEL, 0, 0);
            return at < 0 ? fields()[i].fallback : g_choices[i][static_cast<size_t>(at)];
        }
        default:
            return text_of(handle);
    }
}

// A value a list does not offer leaves the list as it was.
void set_value(size_t i, const std::string& value) {
    const HWND handle = item(kField + static_cast<int>(i));
    switch (fields()[i].kind) {
        case Kind::kCheck:
        case Kind::kToggle:
            SendMessageA(handle, BM_SETCHECK, value == "1" ? BST_CHECKED : BST_UNCHECKED, 0);
            break;
        case Kind::kChoice:
            for (size_t at = 0; at < g_choices[i].size(); ++at)
                if (g_choices[i][at] == value) SendMessageA(handle, CB_SETCURSEL, at, 0);
            break;
        default:
            SetWindowTextA(handle, value.c_str());
    }
}

std::vector<std::string> values() {
    std::vector<std::string> out;
    out.reserve(fields().size());
    for (size_t i = 0; i < fields().size(); ++i) out.push_back(value_of(i));
    return out;
}

size_t index_of(const std::string& id) {
    for (size_t i = 0; i < fields().size(); ++i)
        if (id == fields()[i].id) return i;
    return fields().size();
}

// The folder the game would use for what stands in the field.
std::string chosen_game() {
    return game_folder(value_of(index_of("game")));
}

// The languages the installation brings, the chosen one kept.
void fill_languages() {
    const size_t i = index_of("language");
    const std::string chosen = g_choices[i].empty() ? fields()[i].fallback : value_of(i);
    SendMessageA(item(kField + static_cast<int>(i)), CB_RESETCONTENT, 0, 0);
    g_choices[i].clear();
    WIN32_FIND_DATAA found = {};
    const HANDLE search = FindFirstFileA((chosen_game() + "/text/*").c_str(), &found);
    if (search != INVALID_HANDLE_VALUE) {
        do {
            if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && found.cFileName[0] != '.')
                add_choice(i, found.cFileName, found.cFileName);
        } while (FindNextFileA(search, &found));
        FindClose(search);
    }
    if (g_choices[i].empty()) add_choice(i, fields()[i].fallback, fields()[i].fallback);
    set_value(i, fields()[i].fallback);
    set_value(i, chosen);
}

void show_status() {
    const bool found = game_found(chosen_game());
    SetWindowTextA(item(kStatus),
                   found ? "StarTopia found." : "No StarTopia here: choose the folder that holds data and text.");
    EnableWindow(item(IDOK), found);
}

void show_tab(int tab) {
    SendMessageA(item(kTabStrip), TCM_SETCURSEL, static_cast<WPARAM>(tab), 0);
    for (size_t i = 0; i < fields().size(); ++i) {
        const int show = fields()[i].tab == tab ? SW_SHOW : SW_HIDE, id = static_cast<int>(i);
        ShowWindow(item(kField + id), show);
        ShowWindow(item(kLabel + id), show);
    }
    ShowWindow(item(kBrowse), tab == fields()[index_of("game")].tab ? SW_SHOW : SW_HIDE);
    ShowWindow(item(kHelp), tab == 2 ? SW_SHOW : SW_HIDE);
}

void build() {
    control(WC_TABCONTROLA, "", WS_VISIBLE | WS_TABSTOP, kMargin, 10, kWidth - 2 * kMargin, 24, kTabStrip);
    int tab_count = 0;
    for (const char* name : kTabs) {
        TCITEMA tab = {};
        tab.mask = TCIF_TEXT;
        tab.pszText = const_cast<char*>(name);
        SendMessageA(item(kTabStrip), TCM_INSERTITEMA, static_cast<WPARAM>(tab_count++),
                     reinterpret_cast<LPARAM>(&tab));
    }

    std::vector<int> used(static_cast<size_t>(tab_count), 0);  // rows per tab
    g_choices.assign(fields().size(), {});
    for (size_t i = 0; i < fields().size(); ++i) {
        const Field& field = fields()[i];
        const int id = static_cast<int>(i), y = kTop + used[static_cast<size_t>(field.tab)]++ * kRow;
        const int x = kMargin + kLabelWidth, w = kWidth - x - kMargin;
        control("STATIC", field.label, 0, kMargin, y + 4, kLabelWidth - 6, 18, kLabel + id);
        if (field.kind == Kind::kCheck || field.kind == Kind::kToggle) {
            control("BUTTON", "", BS_AUTOCHECKBOX | WS_TABSTOP, x, y + 1, 22, 22, kField + id);
        } else if (field.kind == Kind::kChoice) {
            control("COMBOBOX", "", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, x, y, w, 260, kField + id);
            const std::string choices = field.choices ? field.choices : "";
            for (size_t at = 0; at < choices.size();) {
                size_t end = choices.find('|', at);
                if (end == std::string::npos) end = choices.size();
                const size_t equals = choices.find('=', at);
                add_choice(i, choices.substr(at, equals - at), choices.substr(equals + 1, end - equals - 1));
                at = end + 1;
            }
        } else {
            const int button = field.kind == Kind::kFolder ? 84 : 0;
            control("EDIT", "", ES_AUTOHSCROLL | WS_TABSTOP, x, y + 1, w - button, 22, kField + id, WS_EX_CLIENTEDGE);
            if (button) control("BUTTON", "Browse...", WS_TABSTOP, x + w - button + 6, y, button - 6, 24, kBrowse);
        }
    }
    for (const int rows : used) g.rows = rows > g.rows ? rows : g.rows;

    control("STATIC",
            "In the game: cursor keys or the mouse at an edge move the camera, Insert, Delete and the wheel change its "
            "height, the middle button or right Ctrl looks around, r turns a blueprint, the right button drops it, "
            "Alt+Enter switches full screen, Esc pauses.",
            0, kMargin, kTop + kRow + 8, kWidth - 2 * kMargin, 64, kHelp);

    const int bottom = kTop + g.rows * kRow + 6;
    control("STATIC", "", WS_VISIBLE, kMargin, bottom, kWidth - 2 * kMargin, 18, kStatus);
    control("BUTTON", "Play", WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, kWidth - kMargin - 300, bottom + 26, 96, 28,
            IDOK);
    control("BUTTON", "Save", WS_VISIBLE | WS_TABSTOP, kWidth - kMargin - 198, bottom + 26, 96, 28, kSave);
    control("BUTTON", "Quit", WS_VISIBLE | WS_TABSTOP, kWidth - kMargin - 96, bottom + 26, 96, 28, IDCANCEL);

    // The modes of the display, and the stored one if it is none of them.
    const size_t resolution = index_of("resolution");
    add_choice(resolution, "", "Automatic");
    for (const auto& size : display_sizes(false)) {
        const std::string text = std::to_string(size.first) + "x" + std::to_string(size.second);
        add_choice(resolution, text, text);
    }
}

void fill(const std::vector<std::string>& stored) {
    for (size_t i = 0; i < fields().size(); ++i) {
        const Field& field = fields()[i];
        if (field.kind == Kind::kChoice) {
            if (std::string(field.id) == "language") continue;  // once the game folder is in
            if (std::string(field.id) == "resolution" && !stored[i].empty()) {
                bool listed = false;
                for (const std::string& value : g_choices[i]) listed = listed || value == stored[i];
                if (!listed) add_choice(i, stored[i], stored[i]);
            }
            set_value(i, field.fallback);
        }
        set_value(i, stored[i]);
    }
    fill_languages();
    set_value(index_of("language"), stored[index_of("language")]);
}

void report(const char* message) {
    g.exit_code = 1;
    if (!g.command.background) MessageBoxA(g.hwnd, message, "RE Startopia", MB_ICONERROR);
}

// Background runs leave the player's file alone unless -ini names one.
void save_ini() {
    if (!g.command.ini.empty() && !save(g.command.ini, values())) report("cannot write startopia.ini");
}

void play() {
    save_ini();
    const std::string exe = exe_folder() + "startopia.exe";
    std::string line = quote(exe) + arguments(values());
    if (g.command.background) line += " -background -quit";
    STARTUPINFOA startup = {sizeof(startup)};
    PROCESS_INFORMATION process = {};
    if (!CreateProcessA(exe.c_str(), &line[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process))
        return report("startopia.exe is missing beside the launcher");
    if (g.command.background) {
        DWORD code = 1;
        if (WaitForSingleObject(process.hProcess, 5 * 60 * 1000) == WAIT_OBJECT_0)
            GetExitCodeProcess(process.hProcess, &code);
        else
            TerminateProcess(process.hProcess, 1);
        g.exit_code = static_cast<int>(code);
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    DestroyWindow(g.hwnd);
}

void browse() {
    BROWSEINFOA info = {};
    info.hwndOwner = g.hwnd;
    info.lpszTitle = "The folder of your StarTopia installation";
    info.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE chosen = SHBrowseForFolderA(&info);
    if (!chosen) return;
    char path[MAX_PATH] = {};
    if (SHGetPathFromIDListA(chosen, path)) SetWindowTextA(item(kField + static_cast<int>(index_of("game"))), path);
    CoTaskMemFree(chosen);
}

LRESULT CALLBACK procedure(HWND hwnd, UINT message, WPARAM wp, LPARAM lp) {
    switch (message) {
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK && IsWindowEnabled(item(IDOK))) play();
            if (LOWORD(wp) == kSave) save_ini();
            if (LOWORD(wp) == IDCANCEL) DestroyWindow(hwnd);
            if (LOWORD(wp) == kBrowse) browse();
            if (LOWORD(wp) == kField + static_cast<int>(index_of("game")) && HIWORD(wp) == EN_CHANGE && item(IDOK)) {
                fill_languages();
                show_status();
            }
            return 0;
        case WM_NOTIFY:
            if (reinterpret_cast<const NMHDR*>(lp)->code == TCN_SELCHANGE)
                show_tab(static_cast<int>(SendMessageA(item(kTabStrip), TCM_GETCURSEL, 0, 0)));
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcA(hwnd, message, wp, lp);
    }
}

// The window's content as it looks, also while it lies outside the screen.
bool write_picture(const std::string& path) {
    RECT area = {};
    GetWindowRect(g.hwnd, &area);
    Image picture(area.right - area.left, area.bottom - area.top);
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = picture.w;
    info.bmiHeader.biHeight = -picture.h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    const HDC screen = GetDC(nullptr);
    const HDC memory = CreateCompatibleDC(screen);
    const HBITMAP bitmap = CreateDIBSection(memory, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    const HGDIOBJ old = SelectObject(memory, bitmap);
    const bool printed = bitmap && PrintWindow(g.hwnd, memory, 0);
    GdiFlush();
    for (size_t i = 0; printed && i < picture.px.size(); ++i)
        picture.px[i] = static_cast<const uint32_t*>(bits)[i] | 0xFF000000u;
    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    return printed && write_bmp(path, picture);
}

Command read_command(int argc, char** argv) {
    Command c;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool has_value = i + 1 < argc;
        if (a == "-ini" && has_value)
            c.ini = argv[++i];
        else if (a == "-set" && has_value)
            c.sets.emplace_back(argv[++i]);
        else if (a == "-tab" && has_value)
            c.tab = std::atoi(argv[++i]);
        else if (a == "-shot" && has_value)
            c.shot = argv[++i];
        else if (a == "-save")
            c.save = true;
        else if (a == "-play")
            c.play = true;
        else if (a == "-background")
            c.background = true;
        else if (a == "-quit")
            c.quit = true;
    }
    c.background = c.background || c.quit || !c.shot.empty() || re::background_mode("STARTOPIA_BACKGROUND");
    if (c.ini.empty() && !c.background) c.ini = exe_folder() + "startopia.ini";
    return c;
}

int run(HINSTANCE instance) {
    g.command = read_command(__argc, __argv);
    set_dpi_aware();
    const HDC screen = GetDC(nullptr);
    g.dpi = GetDeviceCaps(screen, LOGPIXELSX);
    ReleaseDC(nullptr, screen);
    NONCLIENTMETRICSA metrics = {};
    metrics.cbSize = sizeof(metrics);
    SystemParametersInfoA(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
    g.font = CreateFontIndirectA(&metrics.lfMessageFont);
    const INITCOMMONCONTROLSEX common = {sizeof(common), ICC_STANDARD_CLASSES | ICC_TAB_CLASSES};
    InitCommonControlsEx(&common);
    CoInitialize(nullptr);  // for the folder dialog

    WNDCLASSA window_class = {};
    window_class.lpfnWndProc = procedure;
    window_class.hInstance = instance;
    window_class.hIcon = LoadIconA(instance, MAKEINTRESOURCEA(1));  // launcher.rc
    window_class.hCursor = LoadCursorA(nullptr, MAKEINTRESOURCEA(32512));
    window_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    window_class.lpszClassName = "re-startopia-launcher";
    RegisterClassA(&window_class);
    constexpr DWORD kStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    g.hwnd = CreateWindowExA(WS_EX_CONTROLPARENT, window_class.lpszClassName, "RE Startopia " STARTOPIA_VERSION, kStyle,
                             CW_USEDEFAULT, CW_USEDEFAULT, 100, 100, nullptr, nullptr, instance, nullptr);
    build();
    RECT area = {0, 0, scaled(kWidth), scaled(kTop + g.rows * kRow + 6 + 26 + 28 + kMargin)};
    AdjustWindowRect(&area, kStyle, FALSE);
    SetWindowPos(g.hwnd, nullptr, 0, 0, area.right - area.left, area.bottom - area.top,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

    fill(load(g.command.ini));
    for (const std::string& assignment : g.command.sets) {
        const size_t equals = assignment.find('=');
        const size_t i = index_of(assignment.substr(0, equals));
        if (equals != std::string::npos && i < fields().size()) set_value(i, assignment.substr(equals + 1));
    }
    show_status();
    show_tab(g.command.tab);
    if (g.command.background)  // visible for PrintWindow, but outside every screen and without the focus
        SetWindowPos(g.hwnd, HWND_BOTTOM, re::kBackgroundPos, re::kBackgroundPos, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    else
        ShowWindow(g.hwnd, SW_SHOW);

    if (g.command.save) save_ini();
    if (!g.command.shot.empty()) {
        UpdateWindow(g.hwnd);
        if (!write_picture(g.command.shot)) report("cannot write the picture");
    }
    if (g.command.play) play();
    if (g.command.quit) return g.exit_code;

    MSG message;
    while (IsWindow(g.hwnd) && GetMessageA(&message, nullptr, 0, 0) > 0) {
        if (IsDialogMessageA(g.hwnd, &message)) continue;
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }
    CoUninitialize();
    return g.exit_code;
}

}  // namespace
}  // namespace startopia::launcher

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int) {
    return startopia::launcher::run(instance);
}
