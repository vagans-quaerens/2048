#include "platform/platform.hpp"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <wayland-client.h>
#include <wayland-egl.h>
#include <xkbcommon/xkbcommon.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <deque>
#include <dlfcn.h>
#include <fstream>
#include <fcntl.h>
#include <poll.h>
#include <sys/mman.h>
#include <unistd.h>

#include "xdg-shell-client-protocol.h"

namespace vq::platform {

namespace {

Key map_keysym(xkb_keysym_t sym) {
    switch (sym) {
    case XKB_KEY_Left:
    case XKB_KEY_KP_Left:
        return Key::Left;
    case XKB_KEY_Right:
    case XKB_KEY_KP_Right:
        return Key::Right;
    case XKB_KEY_Up:
    case XKB_KEY_KP_Up:
        return Key::Up;
    case XKB_KEY_Down:
    case XKB_KEY_KP_Down:
        return Key::Down;
    case XKB_KEY_w:
    case XKB_KEY_W:
        return Key::W;
    case XKB_KEY_a:
    case XKB_KEY_A:
        return Key::A;
    case XKB_KEY_s:
    case XKB_KEY_S:
        return Key::S;
    case XKB_KEY_d:
    case XKB_KEY_D:
        return Key::D;
    case XKB_KEY_r:
    case XKB_KEY_R:
        return Key::R;
    case XKB_KEY_Return:
    case XKB_KEY_KP_Enter:
        return Key::Enter;
    case XKB_KEY_Escape:
        return Key::Escape;
    default:
        return Key::Unknown;
    }
}

struct WaylandWindow : Window {
    wl_display* display = nullptr;
    wl_registry* registry = nullptr;
    wl_compositor* compositor = nullptr;
    wl_surface* surface = nullptr;
    xdg_wm_base* wm_base = nullptr;
    xdg_surface* xdg_surface_obj = nullptr;
    xdg_toplevel* toplevel = nullptr;
    wl_seat* seat = nullptr;
    wl_keyboard* keyboard = nullptr;

    xkb_context* xkb_ctx = nullptr;
    xkb_keymap* keymap_ = nullptr;
    xkb_state* state_ = nullptr;

    wl_egl_window* egl_window = nullptr;
    EGLDisplay egl_display = EGL_NO_DISPLAY;
    EGLSurface egl_surface = EGL_NO_SURFACE;
    EGLContext egl_context = EGL_NO_CONTEXT;
    EGLConfig egl_config = nullptr;

    int width_ = 600;
    int height_ = 700;
    int pending_width = 0;
    int pending_height = 0;
    bool configured = false;
    bool failed = false;
    std::atomic<bool> quit_requested{false};
    int wake_pipe[2] = {-1, -1};
    std::deque<Event> events;
    std::chrono::steady_clock::time_point start_time = std::chrono::steady_clock::now();

    ~WaylandWindow() override { teardown(); }

    void teardown() {
        if (wake_pipe[0] >= 0) {
            close(wake_pipe[0]);
            wake_pipe[0] = -1;
        }
        if (wake_pipe[1] >= 0) {
            close(wake_pipe[1]);
            wake_pipe[1] = -1;
        }
        if (egl_display != EGL_NO_DISPLAY) {
            eglMakeCurrent(egl_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            if (egl_surface != EGL_NO_SURFACE) {
                eglDestroySurface(egl_display, egl_surface);
                egl_surface = EGL_NO_SURFACE;
            }
            if (egl_context != EGL_NO_CONTEXT) {
                eglDestroyContext(egl_display, egl_context);
                egl_context = EGL_NO_CONTEXT;
            }
            eglTerminate(egl_display);
            egl_display = EGL_NO_DISPLAY;
        }
        if (egl_window != nullptr) {
            wl_egl_window_destroy(egl_window);
            egl_window = nullptr;
        }
        if (keyboard != nullptr) {
            wl_keyboard_destroy(keyboard);
            keyboard = nullptr;
        }
        if (state_ != nullptr) {
            xkb_state_unref(state_);
            state_ = nullptr;
        }
        if (keymap_ != nullptr) {
            xkb_keymap_unref(keymap_);
            keymap_ = nullptr;
        }
        if (xkb_ctx != nullptr) {
            xkb_context_unref(xkb_ctx);
            xkb_ctx = nullptr;
        }
        if (seat != nullptr) {
            wl_seat_destroy(seat);
            seat = nullptr;
        }
        if (toplevel != nullptr) {
            xdg_toplevel_destroy(toplevel);
            toplevel = nullptr;
        }
        if (xdg_surface_obj != nullptr) {
            xdg_surface_destroy(xdg_surface_obj);
            xdg_surface_obj = nullptr;
        }
        if (surface != nullptr) {
            wl_surface_destroy(surface);
            surface = nullptr;
        }
        if (wm_base != nullptr) {
            xdg_wm_base_destroy(wm_base);
            wm_base = nullptr;
        }
        if (compositor != nullptr) {
            wl_compositor_destroy(compositor);
            compositor = nullptr;
        }
        if (registry != nullptr) {
            wl_registry_destroy(registry);
            registry = nullptr;
        }
        if (display != nullptr) {
            wl_display_disconnect(display);
            display = nullptr;
        }
    }

    // --- registry ---
    static void on_registry_global(void* data, wl_registry* reg, uint32_t name,
                                   const char* interface, uint32_t version) {
        (void)version;
        auto* self = static_cast<WaylandWindow*>(data);
        if (std::strcmp(interface, wl_compositor_interface.name) == 0) {
            self->compositor = static_cast<wl_compositor*>(
                wl_registry_bind(reg, name, &wl_compositor_interface, 1));
        } else if (std::strcmp(interface, wl_seat_interface.name) == 0) {
            self->seat = static_cast<wl_seat*>(
                wl_registry_bind(reg, name, &wl_seat_interface, 1));
            static const wl_seat_listener seat_listener = {
                &WaylandWindow::on_seat_capabilities,
                &WaylandWindow::on_seat_name,
            };
            wl_seat_add_listener(self->seat, &seat_listener, self);
        } else if (std::strcmp(interface, xdg_wm_base_interface.name) == 0) {
            self->wm_base = static_cast<xdg_wm_base*>(
                wl_registry_bind(reg, name, &xdg_wm_base_interface, 1));
            static const xdg_wm_base_listener wm_listener = {
                &WaylandWindow::on_wm_base_ping,
            };
            xdg_wm_base_add_listener(self->wm_base, &wm_listener, self);
        }
    }

    static void on_registry_global_remove(void*, wl_registry*, uint32_t) {}

    // --- seat / keyboard ---
    static void on_seat_capabilities(void* data, wl_seat* seat, uint32_t caps) {
        auto* self = static_cast<WaylandWindow*>(data);
        const bool has_keyboard = (caps & WL_SEAT_CAPABILITY_KEYBOARD) != 0;
        if (has_keyboard && self->keyboard == nullptr) {
            self->keyboard = wl_seat_get_keyboard(seat);
            static const wl_keyboard_listener keyboard_listener = {
                &WaylandWindow::on_keyboard_keymap,
                &WaylandWindow::on_keyboard_enter,
                &WaylandWindow::on_keyboard_leave,
                &WaylandWindow::on_keyboard_key,
                &WaylandWindow::on_keyboard_modifiers,
                &WaylandWindow::on_keyboard_repeat_info,
            };
            wl_keyboard_add_listener(self->keyboard, &keyboard_listener, self);
        } else if (!has_keyboard && self->keyboard != nullptr) {
            wl_keyboard_destroy(self->keyboard);
            self->keyboard = nullptr;
        }
    }

    static void on_seat_name(void*, wl_seat*, const char*) {}

    static void on_keyboard_keymap(void* data, wl_keyboard*, uint32_t format, int32_t fd,
                                   uint32_t size) {
        auto* self = static_cast<WaylandWindow*>(data);
        if (format != WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1) {
            close(fd);
            return;
        }
        void* map = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
        if (map == MAP_FAILED) {
            close(fd);
            return;
        }
        xkb_keymap* new_keymap = xkb_keymap_new_from_string(
            self->xkb_ctx, static_cast<const char*>(map), XKB_KEYMAP_FORMAT_TEXT_V1,
            XKB_KEYMAP_COMPILE_NO_FLAGS);
        munmap(map, size);
        close(fd);
        if (new_keymap == nullptr) {
            return;
        }
        xkb_state* new_state = xkb_state_new(new_keymap);
        if (new_state == nullptr) {
            xkb_keymap_unref(new_keymap);
            return;
        }
        if (self->state_ != nullptr) {
            xkb_state_unref(self->state_);
        }
        if (self->keymap_ != nullptr) {
            xkb_keymap_unref(self->keymap_);
        }
        self->keymap_ = new_keymap;
        self->state_ = new_state;
    }

    static void on_keyboard_enter(void*, wl_keyboard*, uint32_t, wl_surface*,
                                  wl_array*) {}
    static void on_keyboard_leave(void*, wl_keyboard*, uint32_t, wl_surface*) {}

    static void on_keyboard_key(void* data, wl_keyboard*, uint32_t, uint32_t, uint32_t key,
                                uint32_t state) {
        auto* self = static_cast<WaylandWindow*>(data);
        if (self->state_ == nullptr || self->keymap_ == nullptr) {
            return;
        }
        if (state != WL_KEYBOARD_KEY_STATE_PRESSED &&
            state != WL_KEYBOARD_KEY_STATE_RELEASED) {
            return;
        }
        const xkb_keycode_t keycode = static_cast<xkb_keycode_t>(key + 8);
        const xkb_keysym_t sym = xkb_state_key_get_one_sym(self->state_, keycode);
        const Key mapped = map_keysym(sym);
        if (mapped == Key::Unknown) {
            return;
        }
        Event ev;
        ev.type = state == WL_KEYBOARD_KEY_STATE_PRESSED ? Event::Type::KeyDown
                                                         : Event::Type::KeyUp;
        ev.key = mapped;
        self->events.push_back(ev);
    }

    static void on_keyboard_modifiers(void* data, wl_keyboard*, uint32_t, uint32_t depressed,
                                      uint32_t latched, uint32_t locked, uint32_t group) {
        auto* self = static_cast<WaylandWindow*>(data);
        if (self->state_ != nullptr) {
            xkb_state_update_mask(self->state_, depressed, latched, locked, 0, 0, group);
        }
    }

    static void on_keyboard_repeat_info(void*, wl_keyboard*, int32_t, int32_t) {}

    // --- xdg shell ---
    static void on_wm_base_ping(void*, xdg_wm_base* wm_base, uint32_t serial) {
        xdg_wm_base_pong(wm_base, serial);
    }

    static void on_xdg_surface_configure(void* data, xdg_surface* xdg_surface,
                                         uint32_t serial) {
        auto* self = static_cast<WaylandWindow*>(data);
        xdg_surface_ack_configure(xdg_surface, serial);
        self->configured = true;
        if (self->egl_window != nullptr && self->pending_width > 0 &&
            self->pending_height > 0 &&
            (self->pending_width != self->width_ || self->pending_height != self->height_)) {
            self->width_ = self->pending_width;
            self->height_ = self->pending_height;
            wl_egl_window_resize(self->egl_window, self->width_, self->height_, 0, 0);
            Event ev;
            ev.type = Event::Type::Resize;
            ev.width = self->width_;
            ev.height = self->height_;
            self->events.push_back(ev);
        }
    }

    static void on_toplevel_configure(void* data, xdg_toplevel*, int32_t width,
                                      int32_t height, wl_array*) {
        auto* self = static_cast<WaylandWindow*>(data);
        self->pending_width = width > 0 ? width : 0;
        self->pending_height = height > 0 ? height : 0;
    }

    static void on_toplevel_close(void* data, xdg_toplevel*) {
        auto* self = static_cast<WaylandWindow*>(data);
        Event ev;
        ev.type = Event::Type::Quit;
        self->events.push_back(ev);
    }

    bool init_egl(std::string& error) {
        auto get_platform_display = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(
            eglGetProcAddress("eglGetPlatformDisplayEXT"));
        if (get_platform_display != nullptr) {
            egl_display = get_platform_display(EGL_PLATFORM_WAYLAND_KHR, display, nullptr);
        }
        if (egl_display == EGL_NO_DISPLAY) {
            egl_display = eglGetDisplay(reinterpret_cast<EGLNativeDisplayType>(display));
        }
        if (egl_display == EGL_NO_DISPLAY) {
            error = "eglGetDisplay failed";
            return false;
        }
        EGLint major = 0;
        EGLint minor = 0;
        if (!eglInitialize(egl_display, &major, &minor)) {
            error = "eglInitialize failed";
            return false;
        }
        if (!eglBindAPI(EGL_OPENGL_API)) {
            error = "eglBindAPI(EGL_OPENGL_API) failed";
            return false;
        }
        const EGLint config_attribs[] = {
            EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
            EGL_RED_SIZE, 8,
            EGL_GREEN_SIZE, 8,
            EGL_BLUE_SIZE, 8,
            EGL_NONE,
        };
        EGLConfig config = nullptr;
        EGLint num_configs = 0;
        if (!eglChooseConfig(egl_display, config_attribs, &config, 1, &num_configs) ||
            num_configs < 1) {
            error = "eglChooseConfig failed";
            return false;
        }
        egl_config = config;
        egl_window = wl_egl_window_create(surface, width_, height_);
        if (egl_window == nullptr) {
            error = "wl_egl_window_create failed";
            return false;
        }
        egl_surface = eglCreateWindowSurface(
            egl_display, egl_config,
            reinterpret_cast<EGLNativeWindowType>(egl_window), nullptr);
        if (egl_surface == EGL_NO_SURFACE) {
            error = "eglCreateWindowSurface failed";
            return false;
        }
        const EGLint context_attribs[] = {
            EGL_CONTEXT_MAJOR_VERSION, 3,
            EGL_CONTEXT_MINOR_VERSION, 3,
            EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
            EGL_NONE,
        };
        egl_context = eglCreateContext(egl_display, egl_config, EGL_NO_CONTEXT,
                                       context_attribs);
        if (egl_context == EGL_NO_CONTEXT) {
            error = "eglCreateContext(OpenGL 3.3 core) failed";
            return false;
        }
        if (!eglMakeCurrent(egl_display, egl_surface, egl_surface, egl_context)) {
            error = "eglMakeCurrent failed";
            return false;
        }
        eglSwapInterval(egl_display, 1);
        return true;
    }

    bool initialize(const Config& config, std::string& error) {
        width_ = config.width > 0 ? config.width : 600;
        height_ = config.height > 0 ? config.height : 700;
        if (pipe(wake_pipe) != 0) {
            error = "pipe failed for quit wakeup";
            return false;
        }
        for (int fd : wake_pipe) {
            const int flags = fcntl(fd, F_GETFL, 0);
            if (flags >= 0) {
                fcntl(fd, F_SETFL, flags | O_NONBLOCK);
            }
            fcntl(fd, F_SETFD, FD_CLOEXEC);
        }
        display = wl_display_connect(nullptr);
        if (display == nullptr) {
            error = "wl_display_connect failed (is WAYLAND_DISPLAY set?)";
            return false;
        }
        xkb_ctx = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
        if (xkb_ctx == nullptr) {
            error = "xkb_context_new failed";
            return false;
        }
        registry = wl_display_get_registry(display);
        static const wl_registry_listener registry_listener = {
            &WaylandWindow::on_registry_global,
            &WaylandWindow::on_registry_global_remove,
        };
        wl_registry_add_listener(registry, &registry_listener, this);
        if (wl_display_roundtrip(display) < 0) {
            error = "wl_display_roundtrip failed while binding globals";
            return false;
        }
        if (wl_display_roundtrip(display) < 0) {
            error = "wl_display_roundtrip failed while reading seat capabilities";
            return false;
        }
        if (compositor == nullptr || wm_base == nullptr) {
            error = "compositor does not provide wl_compositor/xdg_wm_base";
            return false;
        }
        surface = wl_compositor_create_surface(compositor);
        if (surface == nullptr) {
            error = "wl_compositor_create_surface failed";
            return false;
        }
        xdg_surface_obj = xdg_wm_base_get_xdg_surface(wm_base, surface);
        static const xdg_surface_listener surface_listener = {
            &WaylandWindow::on_xdg_surface_configure,
        };
        xdg_surface_add_listener(xdg_surface_obj, &surface_listener, this);
        toplevel = xdg_surface_get_toplevel(xdg_surface_obj);
        static const xdg_toplevel_listener toplevel_listener = {
            &WaylandWindow::on_toplevel_configure,
            &WaylandWindow::on_toplevel_close,
            nullptr,
            nullptr,
        };
        xdg_toplevel_add_listener(toplevel, &toplevel_listener, this);
        xdg_toplevel_set_title(toplevel, config.title.c_str());
        xdg_toplevel_set_app_id(toplevel, "game2048");
        wl_surface_commit(surface);
        if (wl_display_roundtrip(display) < 0) {
            error = "wl_display_roundtrip failed while waiting for configure";
            return false;
        }
        if (pending_width > 0 && pending_height > 0) {
            width_ = pending_width;
            height_ = pending_height;
        }
        if (!init_egl(error)) {
            return false;
        }
        return true;
    }

    bool dispatch_nonblocking() {
        while (wl_display_prepare_read(display) != 0) {
            if (wl_display_dispatch_pending(display) < 0) {
                failed = true;
                return false;
            }
        }
        if (wl_display_flush(display) < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
            wl_display_cancel_read(display);
            failed = true;
            return false;
        }
        pollfd pfd{};
        pfd.fd = wl_display_get_fd(display);
        pfd.events = POLLIN;
        const int rc = poll(&pfd, 1, 0);
        if (rc > 0 && (pfd.revents & POLLIN) != 0) {
            if (wl_display_read_events(display) < 0) {
                failed = true;
                return false;
            }
        } else {
            wl_display_cancel_read(display);
        }
        if (wl_display_dispatch_pending(display) < 0) {
            failed = true;
            return false;
        }
        return true;
    }

    void wake_wait() {
        const int fd = wake_pipe[1];
        if (fd < 0) {
            return;
        }
        const char byte = 1;
        ssize_t written = 0;
        do {
            written = write(fd, &byte, 1);
        } while (written < 0 && errno == EINTR);
    }

    void drain_wake() {
        const int fd = wake_pipe[0];
        if (fd < 0) {
            return;
        }
        char buffer[64];
        ssize_t count = 0;
        do {
            count = read(fd, buffer, sizeof(buffer));
        } while (count > 0 || (count < 0 && errno == EINTR));
    }

    void request_quit() override {
        if (!quit_requested.exchange(true)) {
            wake_wait();
        }
    }

    bool has_surface() const override { return true; }

    bool poll_event(Event& out) override {
        if (events.empty() && quit_requested.exchange(false)) {
            drain_wake();
            out = Event{};
            out.type = Event::Type::Quit;
            return true;
        }
        if (events.empty()) {
            dispatch_nonblocking();
            if (events.empty() && failed) {
                Event quit;
                quit.type = Event::Type::Quit;
                events.push_back(quit);
            }
        }
        if (events.empty()) {
            return false;
        }
        out = events.front();
        events.pop_front();
        return true;
    }

    void wait_events(int timeout_ms) override {
        if (!events.empty() || display == nullptr) {
            return;
        }
        if (quit_requested.load()) {
            return;
        }
        while (wl_display_prepare_read(display) != 0) {
            if (wl_display_dispatch_pending(display) < 0) {
                failed = true;
                return;
            }
        }
        if (wl_display_flush(display) < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
            wl_display_cancel_read(display);
            failed = true;
            return;
        }
        pollfd pfds[2]{};
        pfds[0].fd = wl_display_get_fd(display);
        pfds[0].events = POLLIN;
        nfds_t nfds = 1;
        if (wake_pipe[0] >= 0) {
            pfds[1].fd = wake_pipe[0];
            pfds[1].events = POLLIN;
            nfds = 2;
        }
        const int rc = poll(pfds, nfds, timeout_ms);
        if (rc > 0 && (pfds[0].revents & POLLIN) != 0) {
            if (wl_display_read_events(display) < 0) {
                failed = true;
                return;
            }
        } else {
            wl_display_cancel_read(display);
        }
        if (rc > 0 && nfds > 1 && (pfds[1].revents & POLLIN) != 0) {
            drain_wake();
        }
        if (wl_display_dispatch_pending(display) < 0) {
            failed = true;
        }
    }

    void swap_buffers() override {
        if (egl_display != EGL_NO_DISPLAY && egl_surface != EGL_NO_SURFACE) {
            eglSwapBuffers(egl_display, egl_surface);
        }
    }

    int width() const override { return width_; }
    int height() const override { return height_; }

    double now_seconds() const override {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - start_time)
            .count();
    }
};

std::string executable_dir() {
    char buffer[4096];
    const ssize_t len = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
    if (len <= 0) {
        return ".";
    }
    buffer[len] = '\0';
    std::string path(buffer);
    const auto slash = path.find_last_of('/');
    if (slash == std::string::npos) {
        return ".";
    }
    if (slash == 0) {
        return "/";
    }
    return path.substr(0, slash);
}

bool try_read_file(const std::string& path, std::vector<unsigned char>& out,
                   std::string& error) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) {
        error = "cannot open " + path;
        return false;
    }
    const std::streampos end = in.tellg();
    if (end < 0) {
        error = "cannot determine size of " + path;
        return false;
    }
    in.seekg(0, std::ios::beg);
    if (!in) {
        error = "cannot seek in " + path;
        return false;
    }
    const auto size = static_cast<size_t>(end);
    out.resize(size);
    if (size > 0) {
        in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(size));
        if (!in || in.gcount() != static_cast<std::streamsize>(size)) {
            out.clear();
            error = "cannot read " + path;
            return false;
        }
    }
    return true;
}

} // namespace

GLProc get_gl_proc(const char* name) {
    void* proc = reinterpret_cast<void*>(eglGetProcAddress(name));
    if (proc == nullptr) {
        proc = dlsym(RTLD_DEFAULT, name);
    }
    return reinterpret_cast<GLProc>(proc);
}

std::vector<unsigned char> load_asset(const PlatformContext&, const std::string& name,
                                      std::string& error) {
    error.clear();
    std::vector<std::string> candidates;
    candidates.push_back(executable_dir() + "/assets/" + name);
#ifdef GAME2048_SOURCE_ASSET_DIR
    candidates.push_back(std::string(GAME2048_SOURCE_ASSET_DIR) + "/" + name);
#endif
    candidates.push_back("assets/" + name);

    std::string searched;
    std::string last_error;
    for (const std::string& path : candidates) {
        if (!searched.empty()) {
            searched += ", ";
        }
        searched += path;
        std::vector<unsigned char> data;
        std::string read_error;
        if (try_read_file(path, data, read_error)) {
            return data;
        }
        last_error = read_error;
    }
    error = "failed to load asset \"" + name + "\" (searched: " + searched + ")";
    if (!last_error.empty()) {
        error += "; last error: " + last_error;
    }
    return {};
}

std::unique_ptr<Window> create_window(const Config& config, const PlatformContext&,
                                       std::string& error) {
    auto window = std::make_unique<WaylandWindow>();
    if (!window->initialize(config, error)) {
        return nullptr;
    }
    return window;
}

} // namespace vq::platform
