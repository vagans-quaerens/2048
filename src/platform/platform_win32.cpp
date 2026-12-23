#include "platform/platform.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <GL/gl.h>

#include <chrono>
#include <cstring>
#include <deque>
#include <expected>
#include <string>

#ifndef WGL_CONTEXT_MAJOR_VERSION_ARB
#define WGL_CONTEXT_MAJOR_VERSION_ARB 0x2091
#define WGL_CONTEXT_MINOR_VERSION_ARB 0x2092
#define WGL_CONTEXT_PROFILE_MASK_ARB 0x9126
#define WGL_CONTEXT_CORE_PROFILE_BIT_ARB 0x00000001
#endif

namespace vq::platform {

namespace {

Key map_vk(WPARAM vk) {
    switch (vk) {
    case VK_LEFT:
        return Key::Left;
    case VK_RIGHT:
        return Key::Right;
    case VK_UP:
        return Key::Up;
    case VK_DOWN:
        return Key::Down;
    case 'W':
        return Key::W;
    case 'A':
        return Key::A;
    case 'S':
        return Key::S;
    case 'D':
        return Key::D;
    case 'R':
        return Key::R;
    case VK_RETURN:
        return Key::Enter;
    case VK_ESCAPE:
        return Key::Escape;
    default:
        return Key::Unknown;
    }
}

constexpr wchar_t kWindowClass[] = L"Game2048WindowClass";

using PFNWGLCREATECONTEXTATTRIBSARBPROC = HGLRC(WINAPI*)(HDC, HGLRC, const int*);

struct Win32Window : Window {
    HWND hwnd = nullptr;
    HDC hdc = nullptr;
    HGLRC legacy_glrc = nullptr;
    HGLRC glrc = nullptr;
    int width_ = 600;
    int height_ = 700;
    std::deque<Event> events;
    std::chrono::steady_clock::time_point start_time = std::chrono::steady_clock::now();

    ~Win32Window() override { teardown(); }

    void teardown() {
        if (glrc != nullptr) {
            wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(glrc);
            glrc = nullptr;
        }
        if (legacy_glrc != nullptr) {
            wglMakeCurrent(nullptr, nullptr);
            wglDeleteContext(legacy_glrc);
            legacy_glrc = nullptr;
        }
        if (hdc != nullptr && hwnd != nullptr) {
            ReleaseDC(hwnd, hdc);
            hdc = nullptr;
        }
        if (hwnd != nullptr) {
            DestroyWindow(hwnd);
            hwnd = nullptr;
        }
    }

    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
        auto* self = reinterpret_cast<Win32Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            const auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
            self = static_cast<Win32Window*>(create->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            if (self != nullptr) {
                self->hwnd = hwnd;
            }
            return TRUE;
        }
        if (self == nullptr) {
            return DefWindowProcW(hwnd, msg, wparam, lparam);
        }
        switch (msg) {
        case WM_CLOSE: {
            Event ev;
            ev.type = Event::Type::Quit;
            self->events.push_back(ev);
            return 0;
        }
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        case WM_SIZE: {
            const int w = LOWORD(lparam);
            const int h = HIWORD(lparam);
            if (w > 0 && h > 0) {
                self->width_ = w;
                self->height_ = h;
                Event ev;
                ev.type = Event::Type::Resize;
                ev.width = w;
                ev.height = h;
                self->events.push_back(ev);
            }
            return 0;
        }
        case WM_KEYDOWN: {
            if ((lparam & (1LL << 30)) != 0) {
                return 0; // ignore keyboard auto-repeat
            }
            const Key key = map_vk(wparam);
            if (key != Key::Unknown) {
                Event ev;
                ev.type = Event::Type::KeyDown;
                ev.key = key;
                self->events.push_back(ev);
            }
            return 0;
        }
        case WM_KEYUP: {
            const Key key = map_vk(wparam);
            if (key != Key::Unknown) {
                Event ev;
                ev.type = Event::Type::KeyUp;
                ev.key = key;
                self->events.push_back(ev);
            }
            return 0;
        }
        default:
            return DefWindowProcW(hwnd, msg, wparam, lparam);
        }
    }

    [[nodiscard]] std::expected<void, std::string> initialize(const Config& config) {
        SetProcessDPIAware();
        HINSTANCE instance = GetModuleHandleW(nullptr);
        WNDCLASSW wc{};
        wc.style = CS_OWNDC;
        wc.lpfnWndProc = &Win32Window::wnd_proc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); // IDC_ARROW
        wc.lpszClassName = kWindowClass;
        RegisterClassW(&wc);

        width_ = config.width > 0 ? config.width : 600;
        height_ = config.height > 0 ? config.height : 700;

        RECT rect{0, 0, width_, height_};
        const DWORD style = WS_OVERLAPPEDWINDOW;
        AdjustWindowRect(&rect, style, FALSE);
        const int wide_len = MultiByteToWideChar(CP_UTF8, 0, config.title.c_str(), -1,
                                                 nullptr, 0);
        std::wstring wide_title(static_cast<size_t>(wide_len > 0 ? wide_len : 1), L'\0');
        if (wide_len > 0) {
            MultiByteToWideChar(CP_UTF8, 0, config.title.c_str(), -1, wide_title.data(),
                                wide_len);
        }
        hwnd = CreateWindowExW(0, kWindowClass, wide_title.c_str(), style,
                               CW_USEDEFAULT, CW_USEDEFAULT, rect.right - rect.left,
                               rect.bottom - rect.top, nullptr, nullptr, instance, this);
        if (hwnd == nullptr) {
            return std::unexpected("CreateWindowExW failed");
        }
        ShowWindow(hwnd, SW_SHOW);
        UpdateWindow(hwnd);

        hdc = GetDC(hwnd);
        if (hdc == nullptr) {
            return std::unexpected("GetDC failed");
        }
        PIXELFORMATDESCRIPTOR pfd{};
        pfd.nSize = sizeof(pfd);
        pfd.nVersion = 1;
        pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        pfd.iPixelType = PFD_TYPE_RGBA;
        pfd.cColorBits = 32;
        pfd.iLayerType = PFD_MAIN_PLANE;
        const int pixel_format = ChoosePixelFormat(hdc, &pfd);
        if (pixel_format == 0 || !SetPixelFormat(hdc, pixel_format, &pfd)) {
            return std::unexpected("SetPixelFormat failed");
        }
        legacy_glrc = wglCreateContext(hdc);
        if (legacy_glrc == nullptr || !wglMakeCurrent(hdc, legacy_glrc)) {
            return std::unexpected("Could not create a temporary WGL context");
        }
        const auto create_attribs = reinterpret_cast<PFNWGLCREATECONTEXTATTRIBSARBPROC>(
            wglGetProcAddress("wglCreateContextAttribsARB"));
        if (create_attribs == nullptr) {
            return std::unexpected("WGL_ARB_create_context is not available");
        }
        const int attribs[] = {
            WGL_CONTEXT_MAJOR_VERSION_ARB, 3,
            WGL_CONTEXT_MINOR_VERSION_ARB, 3,
            WGL_CONTEXT_PROFILE_MASK_ARB, WGL_CONTEXT_CORE_PROFILE_BIT_ARB,
            0,
        };
        glrc = create_attribs(hdc, nullptr, attribs);
        if (glrc == nullptr) {
            return std::unexpected("wglCreateContextAttribsARB(OpenGL 3.3 core) failed");
        }
        wglMakeCurrent(hdc, glrc);
        wglDeleteContext(legacy_glrc);
        legacy_glrc = nullptr;

        // Enable vsync when available; failure is harmless.
        using PFNWGLSWAPINTERVALEXTPROC = BOOL(WINAPI*)(int);
        const auto swap_interval = reinterpret_cast<PFNWGLSWAPINTERVALEXTPROC>(
            wglGetProcAddress("wglSwapIntervalEXT"));
        if (swap_interval != nullptr) {
            swap_interval(1);
        }
        return {};
    }

    bool poll_event(Event& out) override {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (events.empty()) {
            return false;
        }
        out = events.front();
        events.pop_front();
        return true;
    }

    void wait_events(int timeout_ms) override {
        if (!events.empty()) {
            return;
        }
        const DWORD timeout = timeout_ms < 0 ? INFINITE : static_cast<DWORD>(timeout_ms);
        MsgWaitForMultipleObjects(0, nullptr, FALSE, timeout, QS_ALLINPUT);
    }

    void swap_buffers() override { SwapBuffers(hdc); }
    int width() const override { return width_; }
    int height() const override { return height_; }
    double now_seconds() const override {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - start_time)
            .count();
    }
};

} // namespace

GLProc get_gl_proc(const char* name) {
    PROC proc = wglGetProcAddress(name);
    if (proc != nullptr && proc != reinterpret_cast<PROC>(1) &&
        proc != reinterpret_cast<PROC>(2) && proc != reinterpret_cast<PROC>(3) &&
        proc != reinterpret_cast<PROC>(-1)) {
        return reinterpret_cast<GLProc>(proc);
    }
    static HMODULE opengl32 = GetModuleHandleW(L"opengl32.dll");
    if (opengl32 == nullptr) {
        opengl32 = LoadLibraryW(L"opengl32.dll");
    }
    if (opengl32 == nullptr) {
        return nullptr;
    }
    return reinterpret_cast<GLProc>(GetProcAddress(opengl32, name));
}

std::string executable_dir() {
    char buffer[MAX_PATH];
    const DWORD len = GetModuleFileNameA(nullptr, buffer, MAX_PATH);
    if (len == 0) {
        return ".";
    }
    std::string path(buffer, buffer + len);
    const auto slash = path.find_last_of("\\/");
    if (slash == std::string::npos) {
        return ".";
    }
    return path.substr(0, slash);
}

std::expected<std::unique_ptr<Window>, std::string> create_window(
    const Config& config, const PlatformContext&) {
    auto window = std::make_unique<Win32Window>();
    if (auto initialized = window->initialize(config); !initialized) {
        return std::unexpected(initialized.error());
    }
    return std::unique_ptr<Window>(std::move(window));
}

} // namespace vq::platform
