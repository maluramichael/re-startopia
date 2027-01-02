// The window on macOS and Linux: anvil's SDL window shows the picture or has the OpenGL context, and switches the full
// screen. The events it does not pass on (letters, wheel, middle button) are read here. SDL counts in points,
// everything else in here in pixels.
#include <SDL.h>

#include <algorithm>
#include <chrono>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

#include <re/sdl/window.h>

#include "gfx/layout.h"
#include "platform/window.h"

namespace startopia {
namespace {

constexpr int kPictures = 60;                                                 // a second, where the screen does not say
constexpr WindowSize kBackgroundScreen{kScreenWidth * 2, kScreenHeight * 2};  // the same on every machine

// Keeps SDL's video system up while it lives.
struct Video {
    Video() : ok(SDL_InitSubSystem(SDL_INIT_VIDEO) == 0) {}
    ~Video() {
        if (ok) SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
    Video(const Video&) = delete;
    Video& operator=(const Video&) = delete;
    bool ok;
};

// Pixels per point: 2 on a Retina display. Only a window knows.
int pixels_per_point() {
    const Video video;
    SDL_Window* probe = SDL_CreateWindow("", 0, 0, 64, 64, SDL_WINDOW_HIDDEN | SDL_WINDOW_ALLOW_HIGHDPI);
    int points = 0, pixels = 0;
    if (probe) {
        SDL_GetWindowSize(probe, &points, nullptr);
        SDL_GetWindowSizeInPixels(probe, &pixels, nullptr);
        SDL_DestroyWindow(probe);
    }
    return points > 0 ? std::max(1, pixels / points) : 1;
}

// The code of keys that stands for an SDL key, 0: the game does not ask for it.
int key_code(SDL_Keycode sym) {
    if (sym >= SDLK_F1 && sym <= SDLK_F12) return keys::kF1 + static_cast<int>(sym - SDLK_F1);
    switch (sym) {
        case SDLK_UP:
            return keys::kUp;
        case SDLK_DOWN:
            return keys::kDown;
        case SDLK_LEFT:
            return keys::kLeft;
        case SDLK_RIGHT:
            return keys::kRight;
        case SDLK_PAGEUP:
            return keys::kPageUp;
        case SDLK_PAGEDOWN:
            return keys::kPageDown;
        case SDLK_ESCAPE:
            return keys::kEscape;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
            return keys::kReturn;
        default:
            return 0;
    }
}

}  // namespace

std::vector<char> letters_of(const char* utf8) {
    std::vector<char> out;
    for (const auto* p = reinterpret_cast<const unsigned char*>(utf8); *p; ++p) {
        if (*p < 0x80) {
            out.push_back(static_cast<char>(*p));
        } else if ((*p == 0xC2 || *p == 0xC3) && p[1]) {
            out.push_back(static_cast<char>((*p & 3) << 6 | (p[1] & 0x3F)));
            ++p;
        }
    }
    return out;
}

// anvil's own background mode stays off: in ours there is no window. Its name must not be a variable that is set.
constexpr const char* kNoBackground = "STARTOPIA_NO_WINDOW";

struct Window::Sdl {
    // width and height in points.
    Sdl(const char* name, int width, int height, Shown shown) : title(name), points{width, height} {
        if (shown == Shown::kCard) {
            try {
                open(std::make_unique<re::sdl::Window>(title, width, height, re::sdl::GlConfig{}, nullptr,
                                                       kNoBackground));
            } catch (const std::runtime_error& e) {
                no_gl = e.what();
            }
        }
        if (!window) open_for_pictures();
        SDL_AddEventWatch(&Sdl::watch, this);
        SDL_StartTextInput();
    }
    ~Sdl() { SDL_DelEventWatch(&Sdl::watch, this); }
    Sdl(const Sdl&) = delete;
    Sdl& operator=(const Sdl&) = delete;

    void open(std::unique_ptr<re::sdl::Window> opened) {
        window = std::move(opened);
        handle = static_cast<SDL_Window*>(window->native_handle());
        window->set_escape_closes(false);
        window->set_presentation(false, false);  // pictures come in the size of the client area
        window->set_cursor_hidden(cursor_hidden);
    }
    // In place of the one with OpenGL, if there is one.
    void open_for_pictures() {
        const re::WindowMode mode = window ? window->mode() : re::WindowMode::Windowed;
        if (no_gl.empty()) no_gl = "the window was opened for pictures";
        window.reset();  // first: two windows would be seen
        open(std::make_unique<re::sdl::Window>(title, points.w, points.h, nullptr, kNoBackground));
        if (mode != re::WindowMode::Windowed) window->set_mode(mode);
    }
    void hide_cursor(bool hidden) {
        cursor_hidden = hidden;
        window->set_cursor_hidden(hidden);
    }

    static int SDLCALL watch(void* self, SDL_Event* event) {
        auto* sdl = static_cast<Sdl*>(self);
        const std::lock_guard<std::mutex> lock(sdl->mutex);
        sdl->events.push_back(*event);
        return 0;
    }
    std::vector<SDL_Event> take_events() {
        const std::lock_guard<std::mutex> lock(mutex);
        return std::exchange(events, {});
    }

    double scale() const {
        int wide = 0;
        SDL_GetWindowSize(handle, &wide, nullptr);
        return wide > 0 ? static_cast<double>(window->width()) / wide : 1;
    }

    Video video;
    std::string title;
    WindowSize points;  // as first opened
    std::string no_gl;  // why the window has no OpenGL, empty: it has
    bool cursor_hidden = false;
    std::unique_ptr<re::sdl::Window> window;
    SDL_Window* handle = nullptr;
    std::mutex mutex;               // SDL reports devices from threads of its own
    std::vector<SDL_Event> events;  // since the last pump, in order
    float wheel = 0;                // parts of a notch not yet reported
};

void set_dpi_aware() {}

WindowSize start_window_size(bool background) {
    if (background) return kBackgroundScreen;
    const Video video;
    const int pixels = pixels_per_point();
    SDL_Rect usable = {};
    if (!video.ok || SDL_GetDisplayUsableBounds(0, &usable) != 0) return {kScreenWidth, kScreenHeight};
    constexpr int kTitleBar = 40;  // points, roughly
    int scale = 1;
    for (int k = 2; k <= 16; ++k)
        if (kScreenWidth * k <= usable.w * pixels && kScreenHeight * k <= (usable.h - kTitleBar) * pixels) scale = k;
    return {kScreenWidth * scale, kScreenHeight * scale};
}

std::vector<std::pair<int, int>> display_sizes(bool background) {
    if (background) return {};
    const Video video;
    std::vector<std::pair<int, int>> out;
    SDL_DisplayMode mode = {};
    for (int i = 0; video.ok && i < SDL_GetNumDisplayModes(0); ++i)
        if (SDL_GetDisplayMode(0, i, &mode) == 0 && mode.w >= kScreenWidth && mode.h >= kScreenHeight)
            out.emplace_back(mode.w, mode.h);
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

// SDL gives a new window the focus; a tile's place and size are not applied here.
Window::Window(const char* title, int client_width, int client_height, bool background, const Tile*, Shown shown)
    : width_(client_width), height_(client_height) {
    if (background) return;
    SDL_SetHint(SDL_HINT_RENDER_VSYNC, "1");
    const int pixels = pixels_per_point();
    sdl_ = std::make_unique<Sdl>(title, client_width / pixels, client_height / pixels, shown);
}

Window::~Window() = default;

re::sdl::Window* Window::open_gl(std::string* why) {
    if (sdl_) {
        if (sdl_->no_gl.empty()) return sdl_->window.get();
        if (why) *why = sdl_->no_gl;
        return nullptr;
    }
    if (hidden_) return hidden_.get();
    try {
        re::sdl::GlConfig config;
        config.background = true;
        hidden_ = std::make_unique<re::sdl::Window>("startopia", 64, 64, config);  // the frame has a size of its own
    } catch (const std::runtime_error& e) {
        if (why) *why = e.what();
    }
    return hidden_.get();
}

void Window::close() {
    open_ = false;
}

WindowSize Window::client_size() const {
    if (!sdl_) return {width_, height_};
    if (SDL_GetWindowFlags(sdl_->handle) & SDL_WINDOW_MINIMIZED) return {};
    return {sdl_->window->width(), sdl_->window->height()};
}

void Window::show(const Image& picture) {
    if (!sdl_) return;
    if (sdl_->no_gl.empty()) sdl_->open_for_pictures();
    sdl_->window->present(picture.px.data(), picture.w, picture.h);
}

void Window::redraw() {
    dirty_ = true;
}

void Window::redraw_now() {
    dirty_ = false;
    if (paint_) paint_();
}

bool Window::in_front() const {
    return sdl_ && (SDL_GetWindowFlags(sdl_->handle) & SDL_WINDOW_INPUT_FOCUS) != 0;
}

bool Window::held(HeldKey key) const {
    if (!in_front()) return false;
    const Uint8* down = SDL_GetKeyboardState(nullptr);
    switch (key) {
        case HeldKey::kUp:
            return down[SDL_SCANCODE_UP];
        case HeldKey::kDown:
            return down[SDL_SCANCODE_DOWN];
        case HeldKey::kLeft:
            return down[SDL_SCANCODE_LEFT];
        case HeldKey::kRight:
            return down[SDL_SCANCODE_RIGHT];
        // Most Macs have no Insert key: Page Up and Page Down (fn and an arrow) do the same.
        case HeldKey::kInsert:
            return down[SDL_SCANCODE_INSERT] || down[SDL_SCANCODE_HELP] || down[SDL_SCANCODE_PAGEUP];
        case HeldKey::kDelete:
            return down[SDL_SCANCODE_DELETE] || down[SDL_SCANCODE_PAGEDOWN];
        // Nor a right Ctrl: right Option.
        case HeldKey::kLook:
            return down[SDL_SCANCODE_RCTRL] || down[SDL_SCANCODE_RALT] ||
                   (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_MMASK) != 0;
        case HeldKey::kCancel:
            return (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_RMASK) != 0;
    }
    return false;
}

Pointer Window::pointer() const {
    if (!sdl_) return {};
    int x = 0, y = 0, left = 0, top = 0;
    SDL_GetGlobalMouseState(&x, &y);
    SDL_GetWindowPosition(sdl_->handle, &left, &top);
    const double scale = sdl_->scale();
    return {static_cast<int>((x - left) * scale), static_cast<int>((y - top) * scale)};
}

void Window::set_pointer(Pointer to) {
    if (!sdl_) return;
    const double scale = sdl_->scale();
    SDL_WarpMouseInWindow(sdl_->handle, static_cast<int>(to.x / scale), static_cast<int>(to.y / scale));
}

void Window::set_mode(WindowMode mode, int width, int height) {
    if (!sdl_) {
        // Only recorded, so that sizes and Alt+Enter can be followed.
        if (mode_ == WindowMode::kWindowed) before_ = {width_, height_};
        const bool windowed = mode == WindowMode::kWindowed;
        if (!windowed) {
            width_ = kBackgroundScreen.w, height_ = kBackgroundScreen.h;
        } else if (width > 0 && height > 0) {
            width_ = width, height_ = height;
        } else {
            width_ = before_.w, height_ = before_.h;
        }
        mode_ = mode;
        return;
    }
    mode_ = mode;
    // There is no change of the display mode: full screen is borderless.
    sdl_->window->set_mode(mode == WindowMode::kWindowed ? re::WindowMode::Windowed : re::WindowMode::Borderless);
    if (mode == WindowMode::kWindowed && width > 0 && height > 0) {
        const double scale = sdl_->scale();
        SDL_SetWindowSize(sdl_->handle, static_cast<int>(width / scale), static_cast<int>(height / scale));
    }
    dirty_ = true;
}

void Window::confine(bool wanted) {
    if (sdl_) sdl_->window->set_mouse_confined(wanted);
}

void Window::handle_events() {
    if (!sdl_) return;
    if (!sdl_->window->pump_messages()) open_ = false;
    const std::vector<SDL_Event> events = sdl_->take_events();
    if (sdl_->window->take_mode_changed()) {
        mode_ = sdl_->window->mode() == re::WindowMode::Windowed ? WindowMode::kWindowed : full_;
        dirty_ = true;
        if (changed_) changed_();
    }
    const Uint32 own = SDL_GetWindowID(sdl_->handle);
    const auto send = [&](const Input& input) {
        if (open_ && input_) input_(input);
    };
    const auto at = [&](Input::Kind kind, int x, int y) {
        const double scale = sdl_->scale();
        send({kind, static_cast<int>(x * scale), static_cast<int>(y * scale)});
    };
    for (const SDL_Event& e : events) {
        switch (e.type) {
            case SDL_WINDOWEVENT:
                if (e.window.windowID == own) dirty_ = true;
                break;
            case SDL_MOUSEMOTION:
                at(Input::Kind::kMove, e.motion.x, e.motion.y);
                break;
            case SDL_MOUSEBUTTONDOWN:
                if (e.button.button == SDL_BUTTON_LEFT) at(Input::Kind::kPress, e.button.x, e.button.y);
                if (e.button.button == SDL_BUTTON_RIGHT) send({Input::Kind::kCancel});
                break;
            case SDL_MOUSEBUTTONUP:
                if (e.button.button == SDL_BUTTON_LEFT) at(Input::Kind::kRelease, e.button.x, e.button.y);
                break;
            case SDL_MOUSEWHEEL: {
                // Touchpads send fractions of a notch.
                sdl_->wheel += e.wheel.preciseY != 0 ? e.wheel.preciseY : static_cast<float>(e.wheel.y);
                const int notches = static_cast<int>(sdl_->wheel);
                sdl_->wheel -= static_cast<float>(notches);
                if (notches) send({Input::Kind::kWheel, 0, 0, 0, notches});
                break;
            }
            case SDL_TEXTINPUT:
                for (const char c : letters_of(e.text.text)) send({Input::Kind::kChar, 0, 0, c});
                break;
            case SDL_KEYUP:
                if (const int code = key_code(e.key.keysym.sym)) send({Input::Kind::kKeyUp, 0, 0, 0, 0, code});
                break;
            case SDL_KEYDOWN:
                if (const int code = key_code(e.key.keysym.sym); code && code != keys::kEscape && code != keys::kReturn)
                    send({Input::Kind::kKey, 0, 0, 0, 0, code, e.key.repeat != 0, (e.key.keysym.mod & KMOD_CTRL) != 0});
                if (e.key.keysym.sym == SDLK_ESCAPE && !e.key.repeat) {
                    if (input_)
                        send({Input::Kind::kEscape, 0, 0, 0, 0, keys::kEscape});
                    else
                        open_ = false;
                } else if (e.key.keysym.sym == SDLK_BACKSPACE) {
                    send({Input::Kind::kChar, 0, 0, '\b'});
                } else if ((e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_KP_ENTER) &&
                           !(e.key.keysym.mod & (KMOD_ALT | KMOD_GUI))) {
                    send({Input::Kind::kChar, 0, 0, '\r', 0, keys::kReturn, e.key.repeat != 0});
                }
                break;
            default:
                break;
        }
    }
}

bool Window::is_open() const {
    return open_;
}

void Window::pump(std::function<void(const Input&)> input) {
    input_ = std::move(input);
    if (sdl_ && input_) sdl_->hide_cursor(true);
    handle_events();
    input_ = nullptr;
}

void Window::run(std::function<void()> paint, std::function<void(const Input&)> input, std::function<bool()> idle) {
    paint_ = std::move(paint);
    input_ = std::move(input);
    idle_ = std::move(idle);
    if (sdl_) sdl_->hide_cursor(input_ != nullptr);  // the game draws its own
    dirty_ = true;
    while (open_) {
        handle_events();
        if (!open_) break;
        if (dirty_) {
            redraw_now();
        } else if (!idle_ || !idle_()) {
            if (sdl_)
                SDL_WaitEvent(nullptr);
            else
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
        } else if (sdl_ && !in_front()) {
            // Behind other windows the screen does not hold pictures back. Without a window it runs as fast as it can.
            std::this_thread::sleep_for(std::chrono::milliseconds(1000 / kPictures));
        }
    }
    paint_ = nullptr;
    input_ = nullptr;
    idle_ = nullptr;
}

}  // namespace startopia
