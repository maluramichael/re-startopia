// Loaded by runner.exe into the original game before its entry point runs. Never part of the engine.
// 1. Blocks everything that would make a sound, show a box, change the display or touch the real mouse.
// 2. Serves mouse and keyboard from the shared memory the runner fills.
// 3. Captures images from the game's own DirectDraw 7 surfaces, never from a window or the screen.
// 4. On request writes down the Direct3D 7 calls of one frame.
// 5. Gives every level the same random seed, so the floor looks the same in every run.
// 6. On request calls a function of the original with given inputs.
#define _CRT_SECURE_NO_WARNINGS
#define DIRECTDRAW_VERSION 0x0700
#define DIRECT3D_VERSION 0x0700
#include <windows.h>
#include <mmsystem.h>
#include <d3d.h>
#include <ddraw.h>
#include <intrin.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "shared.h"

namespace {

Shared* g = nullptr;
char g_log[MAX_PATH];

void logf(const char* fmt, ...) {
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    int n = _vsnprintf(line, sizeof(line) - 2, fmt, ap);
    va_end(ap);
    if (n < 0) n = sizeof(line) - 2;
    line[n++] = '\n';
    HANDLE f = CreateFileA(g_log, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    char stamp[16];
    DWORD done = 0;
    WriteFile(f, stamp, wsprintfA(stamp, "%8lu ", GetTickCount()), &done, nullptr);
    WriteFile(f, line, n, &done, nullptr);
    CloseHandle(f);
}

// Relative jump over the start of a function; the original is never called again.
bool jump(BYTE* p, void* replacement) {
    DWORD old = 0;
    if (!p || !VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old)) return false;
    p[0] = 0xE9;
    *reinterpret_cast<INT32*>(p + 1) = static_cast<INT32>(static_cast<BYTE*>(replacement) - (p + 5));
    VirtualProtect(p, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    return true;
}

bool block(const char* module, const char* name, void* replacement) {
    HMODULE m = LoadLibraryA(module);
    if (m && jump(reinterpret_cast<BYTE*>(GetProcAddress(m, name)), replacement)) return true;
    logf("missing hook %s!%s", module, name);
    return false;
}

// The game's own generator keeps its state at 0x7B33C8; 0x6C0300 only writes it. A new game takes GetTickCount() as the
// level's seed (0x4AC900), and 0x4BB9A0 sets it twice before it turns and sprinkles the floor tiles. Those two calls get
// a fixed value, every other caller keeps its own.
// With this one the floor has no sprinkled decals (rand % 1000 and rand % 200 are both 0): only turned plain tiles.
constexpr DWORD kLevelSeed = 0x2A3D5;
void __fastcall my_set_seed(DWORD seed) {
    const uintptr_t caller = reinterpret_cast<uintptr_t>(_ReturnAddress());
    if (caller == 0x4BBB4A || caller == 0x4BBC8C) seed = kLevelSeed;
    *reinterpret_cast<DWORD*>(0x7B33C8) = seed;
}

bool fix_level_seed() {
    static const BYTE original[] = {0x89, 0x0D, 0xC8, 0x33, 0x7B, 0x00, 0xC3};  // mov [0x7B33C8], ecx; ret
    BYTE* set_seed = reinterpret_cast<BYTE*>(0x6C0300);
    if (std::memcmp(set_seed, original, sizeof(original)) == 0 && jump(set_seed, my_set_seed)) return true;
    logf("0x6C0300 is not the seed setter: another exe than 1.01?");
    return false;
}

// The first original function called with inputs of our own: 0x6C0320 steps the generator and returns
// (state >> 16) & mask, the mask in ecx. Runs on the game's thread, so the game cannot draw a number in between, and
// puts the state back.
void call_random() {
    if (g->random_request == g->random_done) return;
    static const BYTE start[] = {0xA1, 0xC8, 0x33, 0x7B, 0x00};  // mov eax, [0x7B33C8]
    if (std::memcmp(reinterpret_cast<void*>(0x6C0320), start, sizeof(start)) != 0) return;
    typedef DWORD(__fastcall * Fn)(DWORD mask);
    const Fn next = reinterpret_cast<Fn>(0x6C0320);
    DWORD* state = reinterpret_cast<DWORD*>(0x7B33C8);
    const DWORD before = *state;
    *state = g->random_seed;
    for (int i = 0; i < g->random_count && i < kRandomMax; ++i) g->random_out[i] = next(g->random_mask);
    *state = before;
    InterlockedExchange(&g->random_done, g->random_request);
}

// 0x46D520 answers whether a room of one type fits: along in ecx, across in edx, then the cell (x | y << 8 | deck << 13),
// whether the type must touch a long wall, the type and the player at 0x9B4CD4. 1 = it fits.
void call_space() {
    if (g->space_request == g->space_done) return;
    static const BYTE start[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x2C, 0x8B, 0x45, 0x10};
    if (std::memcmp(reinterpret_cast<void*>(0x46D520), start, sizeof(start)) != 0) return;
    typedef int(__fastcall * Fn)(int along, int across, unsigned cell, int wall, int type, void* player);
    const Fn fits = reinterpret_cast<Fn>(0x46D520);
    void* player = *reinterpret_cast<void**>(0x9B4CD4);
    for (int i = 0; i < g->space_count && i < kSpaceMax; ++i)
        g->space_out[i] = fits(g->space_along, g->space_across,
                               static_cast<unsigned>(g->space_x[i] | g->space_y[i] << 8 | g->space_deck[i] << 13),
                               g->space_wall, g->space_type, player) &
                          0xFF;
    InterlockedExchange(&g->space_done, g->space_request);
}

// 0x523750 tears a room down: the player at 0x9B4CD4 in ecx, the room in edx, then whether it is worn out. The room is
// found as the game does it: the cell (11 bytes each from 0x8AD0F0) holds its number, the table at 0x80C02C the object.
void call_demolish() {
    if (g->demolish_request == g->demolish_done) return;
    static const BYTE start[] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF, 0x68, 0xB8, 0x21, 0x73, 0x00};
    if (std::memcmp(reinterpret_cast<void*>(0x523750), start, sizeof(start)) != 0) return;
    typedef void(__fastcall * Fn)(void* player, void* room, int damaged);
    const int cell = ((g->demolish_deck * 32 + g->demolish_y) * 256 + g->demolish_x) * 11;
    const WORD number = *reinterpret_cast<const WORD*>(0x8AD0F0 + cell);
    void* room = *reinterpret_cast<void**>(0x80C02C + number * 8);
    g->demolish_found = number && room;
    if (g->demolish_found)
        reinterpret_cast<Fn>(0x523750)(*reinterpret_cast<void**>(0x9B4CD4), room, g->demolish_damaged);
    InterlockedExchange(&g->demolish_done, g->demolish_request);
}

// 0x526B20 opens the research chart; it takes nothing.
void call_chart() {
    if (g->chart_request == g->chart_done) return;
    static const BYTE start[] = {0x8B, 0x0D, 0x48, 0x01, 0x9C, 0x00, 0x6A, 0x01, 0x8B, 0x01};
    if (std::memcmp(reinterpret_cast<void*>(0x526B20), start, sizeof(start)) != 0) return;
    reinterpret_cast<void (*)()>(0x526B20)();
    InterlockedExchange(&g->chart_done, g->chart_request);
}

int answer(UINT type) {
    switch (type & 0xF) {
        case MB_OK:
        case MB_OKCANCEL: return IDOK;  // the game asks on start whether to go on
        case MB_YESNO: return IDYES;
        case MB_YESNOCANCEL: return IDNO;
        case MB_ABORTRETRYIGNORE: return IDABORT;
        default: return IDCANCEL;
    }
}

int WINAPI no_MessageBoxA(HWND, LPCSTR text, LPCSTR caption, UINT type) {
    logf("MessageBoxA suppressed: [%s] %s", caption ? caption : "", text ? text : "");
    return answer(type);
}
int WINAPI no_MessageBoxW(HWND, LPCWSTR text, LPCWSTR, UINT type) {
    logf("MessageBoxW suppressed: %S", text ? text : L"");
    return answer(type);
}
int WINAPI no_MessageBoxExA(HWND h, LPCSTR t, LPCSTR c, UINT type, WORD) { return no_MessageBoxA(h, t, c, type); }
int WINAPI no_MessageBoxExW(HWND h, LPCWSTR t, LPCWSTR c, UINT type, WORD) { return no_MessageBoxW(h, t, c, type); }
int WINAPI no_MessageBoxIndirectA(const MSGBOXPARAMSA* p) {
    return no_MessageBoxA(nullptr, p->lpszText, p->lpszCaption, p->dwStyle);
}
int WINAPI no_MessageBoxIndirectW(const MSGBOXPARAMSW* p) {
    return no_MessageBoxW(nullptr, p->lpszText, p->lpszCaption, p->dwStyle);
}
BOOL WINAPI no_MessageBeep(UINT) { return TRUE; }
BOOL WINAPI no_Beep(DWORD, DWORD) { return TRUE; }
LONG WINAPI no_ChangeDisplay(void*, DWORD) { return DISP_CHANGE_SUCCESSFUL; }
LONG WINAPI no_ChangeDisplayEx(void*, void*, HWND, DWORD, LPVOID) { return DISP_CHANGE_SUCCESSFUL; }
BOOL WINAPI no_ClipCursor(const RECT*) { return TRUE; }
BOOL WINAPI no_SetCursorPos(int x, int y) {
    g->x = x;
    g->y = y;
    return TRUE;
}
BOOL WINAPI no_SetForegroundWindow(HWND) { return TRUE; }
BOOL WINAPI no_PlaySound(const void*, HMODULE, DWORD) { return TRUE; }
BOOL WINAPI no_sndPlaySound(const void*, UINT) { return TRUE; }
MMRESULT WINAPI no_waveOutOpen(void*, UINT, const void*, DWORD_PTR, DWORD_PTR, DWORD) { return MMSYSERR_NODRIVER; }
MMRESULT WINAPI no_midiOutOpen(void*, UINT, DWORD_PTR, DWORD_PTR, DWORD) { return MMSYSERR_NODRIVER; }
MMRESULT WINAPI no_midiStreamOpen(void*, void*, DWORD, DWORD_PTR, DWORD_PTR, DWORD) { return MMSYSERR_NODRIVER; }
MCIERROR WINAPI no_mciSendCommand(MCIDEVICEID, UINT, DWORD_PTR, DWORD_PTR) { return MCIERR_DEVICE_NOT_INSTALLED; }
MCIERROR WINAPI no_mciSendString(const void*, void*, UINT, HANDLE) { return MCIERR_DEVICE_NOT_INSTALLED; }
// DSERR_NODRIVER, what the game sees on a machine without a sound card.
HRESULT WINAPI no_DirectSoundCreate(const GUID*, void** out, void*) {
    if (out) *out = nullptr;
    logf("DirectSoundCreate refused");
    return static_cast<HRESULT>(0x88780078);
}

// Input never comes from the real devices.
BOOL WINAPI my_GetCursorPos(POINT* p) {
    p->x = g->x;
    p->y = g->y;
    return TRUE;
}
SHORT WINAPI my_GetKeyState(int vk) { return g->keys[vk & 255] ? static_cast<SHORT>(0x8000) : 0; }

// ---- capture ----
struct Slot {
    void** vtbl;
    int index;
    void* orig;
};
Slot g_slots[128];
int g_slot_count = 0;
void* g_primaries[32];
int g_primary_count = 0;

void* original(void* obj, int index) {
    void** vtbl = *static_cast<void***>(obj);
    for (int i = 0; i < g_slot_count; ++i)
        if (g_slots[i].vtbl == vtbl && g_slots[i].index == index) return g_slots[i].orig;
    return nullptr;
}

void hook_slot(void* obj, int index, void* replacement) {
    void** vtbl = *static_cast<void***>(obj);
    if (vtbl[index] == replacement) return;
    // The wrapper fills a shared table anew when it makes the next object: patch again.
    Slot* slot = nullptr;
    for (int i = 0; i < g_slot_count; ++i)
        if (g_slots[i].vtbl == vtbl && g_slots[i].index == index) slot = &g_slots[i];
    if (!slot && g_slot_count >= 128) return;
    DWORD old = 0;
    if (!VirtualProtect(&vtbl[index], sizeof(void*), PAGE_EXECUTE_READWRITE, &old)) return;
    if (!slot) slot = &g_slots[g_slot_count++];
    *slot = {vtbl, index, vtbl[index]};
    vtbl[index] = replacement;
    VirtualProtect(&vtbl[index], sizeof(void*), old, &old);
}

bool is_primary(void* s) {
    for (int i = 0; i < g_primary_count; ++i)
        if (g_primaries[i] == s) return true;
    return false;
}

void capture(IDirectDrawSurface7* s) {
    if (g->shot_request == g->shot_done) return;
    DDSURFACEDESC2 desc = {};
    desc.dwSize = sizeof(desc);
    if (FAILED(s->GetSurfaceDesc(&desc))) return;
    const int w = static_cast<int>(desc.dwWidth), h = static_cast<int>(desc.dwHeight);
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) return;
    HDC dc = nullptr;
    const HRESULT hr = s->GetDC(&dc);
    if (FAILED(hr)) {
        logf("GetDC failed 0x%08lx", hr);
        return;
    }
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    bool written = false;
    if (bmp) {
        HGDIOBJ old = SelectObject(mem, bmp);
        BitBlt(mem, 0, 0, w, h, dc, 0, 0, SRCCOPY);
        GdiFlush();
        BITMAPFILEHEADER f = {};
        f.bfType = 0x4D42;
        f.bfOffBits = sizeof(f) + sizeof(bi.bmiHeader);
        f.bfSize = f.bfOffBits + w * h * 4;
        if (FILE* out = fopen(g->shot_path, "wb")) {
            fwrite(&f, sizeof(f), 1, out);
            fwrite(&bi.bmiHeader, sizeof(bi.bmiHeader), 1, out);
            fwrite(bits, 4, static_cast<size_t>(w) * h, out);
            written = fclose(out) == 0;
        }
        SelectObject(mem, old);
        DeleteObject(bmp);
    }
    DeleteDC(mem);
    s->ReleaseDC(dc);
    if (!written) return;
    g->width = w;
    g->height = h;
    InterlockedExchange(&g->shot_done, g->shot_request);
}

// The exe has no relocations, so the same address holds the same variable in every run.
void dump_sections() {
    if (g->dump_request == g->dump_done) return;
    const BYTE* base = reinterpret_cast<const BYTE*>(GetModuleHandleA(nullptr));
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
    FILE* out = fopen(g->dump_path, "wb");
    if (!out) return;
    if (g->peek_address) {
        const BYTE* block = *reinterpret_cast<const BYTE* const*>(static_cast<uintptr_t>(g->peek_address));
        if (block && !IsBadReadPtr(block, g->peek_bytes)) fwrite(block, 1, g->peek_bytes, out);
        fclose(out);
        InterlockedExchange(&g->dump_done, g->dump_request);
        return;
    }
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s) {
        if (!(s->Characteristics & IMAGE_SCN_MEM_WRITE)) continue;
        const DWORD head[2] = {static_cast<DWORD>(reinterpret_cast<uintptr_t>(base)) + s->VirtualAddress,
                               s->Misc.VirtualSize};
        fwrite(head, sizeof(head), 1, out);
        fwrite(base + s->VirtualAddress, 1, s->Misc.VirtualSize, out);
    }
    fclose(out);
    InterlockedExchange(&g->dump_done, g->dump_request);
}

void presented(IDirectDrawSurface7* s) {
    capture(s);
    dump_sections();
}

#include "trace.h"

void hook_surface(void* s, bool primary);

ULONG WINAPI surf_Release(IUnknown* self) {
    typedef ULONG(WINAPI * F)(IUnknown*);
    const ULONG left = reinterpret_cast<F>(original(self, 2))(self);
    if (left == 0) {
        for (int i = 0; i < g_primary_count; ++i) {
            if (g_primaries[i] != self) continue;
            for (int k = i + 1; k < g_primary_count; ++k) g_primaries[k - 1] = g_primaries[k];
            --g_primary_count;
            break;
        }
    }
    return left;
}
HRESULT WINAPI surf_Blt(IDirectDrawSurface7* self, LPRECT d, IDirectDrawSurface7* src, LPRECT sr, DWORD flags,
                        LPDDBLTFX fx) {
    typedef HRESULT(WINAPI * F)(IDirectDrawSurface7*, LPRECT, IDirectDrawSurface7*, LPRECT, DWORD, LPDDBLTFX);
    const HRESULT hr = reinterpret_cast<F>(original(self, 5))(self, d, src, sr, flags, fx);
    if (is_primary(self)) {
        InterlockedIncrement(&g->blits);
        presented(self);
    }
    return hr;
}
HRESULT WINAPI surf_BltFast(IDirectDrawSurface7* self, DWORD x, DWORD y, IDirectDrawSurface7* src, LPRECT sr,
                            DWORD trans) {
    typedef HRESULT(WINAPI * F)(IDirectDrawSurface7*, DWORD, DWORD, IDirectDrawSurface7*, LPRECT, DWORD);
    const HRESULT hr = reinterpret_cast<F>(original(self, 7))(self, x, y, src, sr, trans);
    if (is_primary(self)) {
        InterlockedIncrement(&g->blits);
        presented(self);
    }
    return hr;
}
HRESULT WINAPI surf_Flip(IDirectDrawSurface7* self, IDirectDrawSurface7* target, DWORD flags) {
    typedef HRESULT(WINAPI * F)(IDirectDrawSurface7*, IDirectDrawSurface7*, DWORD);
    const HRESULT hr = reinterpret_cast<F>(original(self, 11))(self, target, flags);
    InterlockedIncrement(&g->flips);
    trace_frame();
    if (SUCCEEDED(hr)) presented(self);
    if (g->flip_delay > 0) Sleep(g->flip_delay);
    return hr;
}
HRESULT WINAPI surf_Unlock(IDirectDrawSurface7* self, LPRECT r) {
    typedef HRESULT(WINAPI * F)(IDirectDrawSurface7*, LPRECT);
    const HRESULT hr = reinterpret_cast<F>(original(self, 32))(self, r);
    if (is_primary(self)) {
        InterlockedIncrement(&g->blits);
        presented(self);
    }
    return hr;
}

void hook_surface(void* s, bool primary) {
    if (primary && !is_primary(s) && g_primary_count < 32) g_primaries[g_primary_count++] = s;
    hook_slot(s, 2, surf_Release);
    hook_slot(s, 5, surf_Blt);
    hook_slot(s, 7, surf_BltFast);
    hook_slot(s, 11, surf_Flip);
    hook_slot(s, 32, surf_Unlock);
}

HRESULT WINAPI dd_CreateSurface(IDirectDraw7* self, DDSURFACEDESC2* desc, IDirectDrawSurface7** out, IUnknown* unk) {
    typedef HRESULT(WINAPI * F)(IDirectDraw7*, DDSURFACEDESC2*, IDirectDrawSurface7**, IUnknown*);
    const HRESULT hr = reinterpret_cast<F>(original(self, 6))(self, desc, out, unk);
    const bool primary = desc && (desc->dwFlags & DDSD_CAPS) && (desc->ddsCaps.dwCaps & DDSCAPS_PRIMARYSURFACE);
    if (primary) logf("primary surface, hr=0x%08lx", hr);
    if (SUCCEEDED(hr) && out && *out) hook_surface(*out, primary);
    return hr;
}
HRESULT WINAPI dd_SetDisplayMode(IDirectDraw7* self, DWORD w, DWORD h, DWORD bpp, DWORD rate, DWORD flags) {
    typedef HRESULT(WINAPI * F)(IDirectDraw7*, DWORD, DWORD, DWORD, DWORD, DWORD);
    logf("SetDisplayMode %lux%lu %lu bit", w, h, bpp);
    return reinterpret_cast<F>(original(self, 21))(self, w, h, bpp, rate, flags);  // the wrapper keeps it a window
}

// A window on a desktop without input focus may count as "lost" for the wrapper, and the game then draws nothing.
HRESULT WINAPI dd_TestCooperativeLevel(IDirectDraw7* self) {
    typedef HRESULT(WINAPI * F)(IDirectDraw7*);
    const HRESULT hr = reinterpret_cast<F>(original(self, 26))(self);
    static HRESULT last = DD_OK;
    if (hr != last) logf("TestCooperativeLevel 0x%08lx", last = hr);
    return DD_OK;
}

LRESULT CALLBACK on_message(int code, WPARAM wp, LPARAM lp);
HHOOK g_message_hook = nullptr;

typedef HRESULT(WINAPI* CreateExFn)(GUID*, void**, REFIID, IUnknown*);
CreateExFn g_create_ex = nullptr;

HRESULT WINAPI my_DirectDrawCreateEx(GUID* guid, void** out, REFIID iid, IUnknown* unk) {
    const HRESULT hr = g_create_ex(guid, out, iid, unk);
    logf("DirectDrawCreateEx hr=0x%08lx", hr);
    if (!g_message_hook) {
        g_message_hook = SetWindowsHookExA(WH_GETMESSAGE, on_message, nullptr, GetCurrentThreadId());
        if (!g_message_hook) logf("message hook failed, error %lu", GetLastError());
    }
    if (SUCCEEDED(hr) && out && *out) {
        hook_slot(*out, 0, dd_QueryInterface);
        hook_slot(*out, 6, dd_CreateSurface);
        hook_slot(*out, 21, dd_SetDisplayMode);
        hook_slot(*out, 26, dd_TestCooperativeLevel);
    }
    return hr;
}

bool patch_import(BYTE* base, void* target, void* replacement) {
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    auto* imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(
        base + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
    for (; imp->Name; ++imp) {
        for (auto* t = reinterpret_cast<void**>(base + imp->FirstThunk); *t; ++t) {
            if (*t != target) continue;
            DWORD old = 0;
            VirtualProtect(t, sizeof(void*), PAGE_READWRITE, &old);
            *t = replacement;
            VirtualProtect(t, sizeof(void*), old, &old);
            return true;
        }
    }
    return false;
}

// Captures on request even while the game presents nothing, and calls into the original: runs on the game's thread when
// it takes the message.
LRESULT CALLBACK on_message(int code, WPARAM wp, LPARAM lp) {
    if (code >= 0 && wp == PM_REMOVE && reinterpret_cast<const MSG*>(lp)->message == kShotMessage) {
        call_random();
        call_space();
        call_demolish();
        call_chart();
        if (g_primary_count)
            presented(static_cast<IDirectDrawSurface7*>(g_primaries[g_primary_count - 1]));
        else
            dump_sections();
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

bool setup() {
    if (!GetEnvironmentVariableA("ORACLE_LOG", g_log, MAX_PATH)) return false;
    HANDLE map = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, kSharedName);
    if (map) g = static_cast<Shared*>(MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared)));
    if (!g) return false;
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);

    // Without the wrapper from the game folder DirectDraw would switch the screen.
    char exe[MAX_PATH] = {}, ddraw[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    HMODULE dd = GetModuleHandleA("ddraw.dll");
    if (!dd || !GetModuleFileNameA(dd, ddraw, MAX_PATH)) return false;
    logf("exe = %s", exe);
    logf("ddraw = %s", ddraw);
    if (_strnicmp(exe, ddraw, std::strrchr(exe, '\\') - exe + 1) != 0) return false;

    bool ok = fix_level_seed();
    ok &= block("user32.dll", "MessageBoxA", no_MessageBoxA);
    ok &= block("user32.dll", "MessageBoxW", no_MessageBoxW);
    ok &= block("user32.dll", "MessageBoxExA", no_MessageBoxExA);
    ok &= block("user32.dll", "MessageBoxExW", no_MessageBoxExW);
    ok &= block("user32.dll", "MessageBoxIndirectA", no_MessageBoxIndirectA);
    ok &= block("user32.dll", "MessageBoxIndirectW", no_MessageBoxIndirectW);
    ok &= block("user32.dll", "MessageBeep", no_MessageBeep);
    ok &= block("user32.dll", "ChangeDisplaySettingsA", no_ChangeDisplay);
    ok &= block("user32.dll", "ChangeDisplaySettingsW", no_ChangeDisplay);
    ok &= block("user32.dll", "ChangeDisplaySettingsExA", no_ChangeDisplayEx);
    ok &= block("user32.dll", "ChangeDisplaySettingsExW", no_ChangeDisplayEx);
    ok &= block("user32.dll", "ClipCursor", no_ClipCursor);
    ok &= block("user32.dll", "SetCursorPos", no_SetCursorPos);
    ok &= block("user32.dll", "SetForegroundWindow", no_SetForegroundWindow);
    ok &= block("user32.dll", "GetCursorPos", my_GetCursorPos);
    ok &= block("user32.dll", "GetAsyncKeyState", my_GetKeyState);
    ok &= block("user32.dll", "GetKeyState", my_GetKeyState);
    ok &= block("kernel32.dll", "Beep", no_Beep);
    ok &= block("winmm.dll", "PlaySoundA", no_PlaySound);
    ok &= block("winmm.dll", "PlaySoundW", no_PlaySound);
    ok &= block("winmm.dll", "sndPlaySoundA", no_sndPlaySound);
    ok &= block("winmm.dll", "sndPlaySoundW", no_sndPlaySound);
    ok &= block("winmm.dll", "waveOutOpen", no_waveOutOpen);
    ok &= block("winmm.dll", "midiOutOpen", no_midiOutOpen);
    ok &= block("winmm.dll", "midiStreamOpen", no_midiStreamOpen);
    ok &= block("winmm.dll", "mciSendCommandA", no_mciSendCommand);
    ok &= block("winmm.dll", "mciSendCommandW", no_mciSendCommand);
    ok &= block("winmm.dll", "mciSendStringA", no_mciSendString);
    ok &= block("winmm.dll", "mciSendStringW", no_mciSendString);
    ok &= block("dsound.dll", "DirectSoundCreate", no_DirectSoundCreate);
    ok &= block("dsound.dll", "DirectSoundCreate8", no_DirectSoundCreate);

    g_create_ex = reinterpret_cast<CreateExFn>(GetProcAddress(dd, "DirectDrawCreateEx"));
    if (!patch_import(reinterpret_cast<BYTE*>(GetModuleHandleA(nullptr)), reinterpret_cast<void*>(g_create_ex),
                      reinterpret_cast<void*>(my_DirectDrawCreateEx))) {
        logf("DirectDrawCreateEx is not in the import table");
        return false;
    }
    if (ok) InterlockedExchange(&g->hooked, 1);
    return ok;
}

}  // namespace

// A failed setup makes LoadLibrary fail, and the runner then never starts the game.
BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID) { return reason != DLL_PROCESS_ATTACH || setup(); }
