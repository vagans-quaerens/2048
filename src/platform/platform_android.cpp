#include "platform/platform.hpp"

#include <android_native_app_glue.h>

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <android/asset_manager.h>
#include <android/input.h>
#include <android/keycodes.h>
#include <android/log.h>
#include <android/native_window.h>

#include <chrono>
#include <cstdio>
#include <deque>
#include <string>
#include <vector>

namespace vq::platform {

namespace {

constexpr const char* kLogTag = "game2048";

void log_error(const std::string& message) {
    __android_log_print(ANDROID_LOG_ERROR, kLogTag, "%s", message.c_str());
}

std::string egl_error(const char* what, EGLint code) {
    char buffer[160];
    std::snprintf(buffer, sizeof(buffer), "%s (EGL error 0x%04x)", what,
                  static_cast<unsigned int>(code));
    return std::string(buffer);
}

Key map_android_key(int32_t keycode) {
    switch (keycode) {
    case AKEYCODE_DPAD_LEFT:
        return Key::Left;
    case AKEYCODE_DPAD_RIGHT:
        return Key::Right;
    case AKEYCODE_DPAD_UP:
        return Key::Up;
    case AKEYCODE_DPAD_DOWN:
        return Key::Down;
    case AKEYCODE_W:
        return Key::W;
    case AKEYCODE_A:
        return Key::A;
    case AKEYCODE_S:
        return Key::S;
    case AKEYCODE_D:
        return Key::D;
    case AKEYCODE_R:
        return Key::R;
    case AKEYCODE_ENTER:
    case AKEYCODE_DPAD_CENTER:
        return Key::Enter;
    case AKEYCODE_ESCAPE:
        return Key::Escape;
    default:
        return Key::Unknown;
    }
}

#ifndef EGL_OPENGL_ES3_BIT
#ifdef EGL_OPENGL_ES3_BIT_KHR
constexpr EGLint kEs3RenderableBit = EGL_OPENGL_ES3_BIT_KHR;
#else
constexpr EGLint kEs3RenderableBit = 0x00000040;
#endif
#else
constexpr EGLint kEs3RenderableBit = EGL_OPENGL_ES3_BIT;
#endif

struct AndroidWindow : Window {
    explicit AndroidWindow(::android_app* app) : app_(app) {
        start_time_ = std::chrono::steady_clock::now();
    }

    ~AndroidWindow() override { teardown_egl(); }

    // --- Window interface ---

    bool poll_event(Event& out) override {
        maybe_cleanup_deferred();
        if (events_.empty() && pumping_) {
            pump_once(0);
        }
        if (events_.empty()) {
            return false;
        }
        out = events_.front();
        events_.pop_front();
        if (out.type == Event::Type::SurfaceDestroyed) {
            destroy_event_pending_ = false;
        }
        return true;
    }

    void wait_events(int timeout_ms) override {
        maybe_cleanup_deferred();
        if (!events_.empty() || !pumping_) {
            return;
        }
        pump_once(timeout_ms);
    }

    bool has_surface() const override { return surface_available_; }

    void swap_buffers() override {
        if (surface_available_ && egl_display_ != EGL_NO_DISPLAY &&
            egl_surface_ != EGL_NO_SURFACE) {
            eglSwapBuffers(egl_display_, egl_surface_);
        }
    }

    int width() const override { return surface_available_ ? width_ : 0; }
    int height() const override { return surface_available_ ? height_ : 0; }

    double now_seconds() const override {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - start_time_)
            .count();
    }

    void request_quit() override {
        queue_quit_event();
        if (app_ != nullptr && app_->activity != nullptr) {
            ANativeActivity_finish(app_->activity);
        }
    }

    // --- setup ---

    bool initialize_egl(std::string& error) {
        egl_display_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if (egl_display_ == EGL_NO_DISPLAY) {
            error = egl_error("eglGetDisplay(EGL_DEFAULT_DISPLAY) failed", eglGetError());
            return false;
        }

        EGLint major = 0;
        EGLint minor = 0;
        if (!eglInitialize(egl_display_, &major, &minor)) {
            error = egl_error("eglInitialize failed", eglGetError());
            egl_display_ = EGL_NO_DISPLAY;
            return false;
        }

        if (!eglBindAPI(EGL_OPENGL_ES_API)) {
            error = egl_error("eglBindAPI(EGL_OPENGL_ES_API) failed", eglGetError());
            return false;
        }

        const EGLint config_attribs[] = {
            EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_RENDERABLE_TYPE, kEs3RenderableBit,
            EGL_RED_SIZE, 8,
            EGL_GREEN_SIZE, 8,
            EGL_BLUE_SIZE, 8,
            EGL_ALPHA_SIZE, 8,
            EGL_NONE,
        };
        EGLConfig config = nullptr;
        EGLint num_configs = 0;
        if (!eglChooseConfig(egl_display_, config_attribs, &config, 1, &num_configs) ||
            num_configs < 1) {
            error = egl_error("eglChooseConfig(OpenGL ES 3, RGBA8888) failed", eglGetError());
            return false;
        }
        egl_config_ = config;
        return true;
    }

    bool wait_for_initial_surface(std::string& error) {
        if (app_->destroyRequested != 0) {
            error = "Android activity was destroyed before a window was available";
            return false;
        }

        if (app_->window != nullptr) {
            handle_init_window();
            if (surface_available_) {
                return true;
            }
            error = last_error_.empty() ? "Failed to create Android EGL surface" : last_error_;
            return false;
        }

        while (!surface_available_ && pumping_ && !init_failed_ && !poll_failed_) {
            // A previous TERM_WINDOW may still have deferred EGL objects.
            cleanup_deferred_now();
            pump_once(-1);
        }

        if (surface_available_) {
            return true;
        }
        if (poll_failed_ || init_failed_) {
            error = last_error_.empty() ? "Failed to create initial Android surface"
                                        : last_error_;
        } else {
            error = "Android activity was destroyed before a window was available";
        }
        return false;
    }

    // --- EGL lifecycle ---

    bool create_surface_and_context(std::string& error) {
        if (app_ == nullptr || app_->window == nullptr) {
            error = "APP_CMD_INIT_WINDOW arrived without a native window";
            return false;
        }
        if (egl_display_ == EGL_NO_DISPLAY || egl_config_ == nullptr) {
            error = "EGL display/config is not initialized";
            return false;
        }

        // Ensure any stale/deferred objects are gone before creating new ones.
        if (egl_surface_ != EGL_NO_SURFACE || egl_context_ != EGL_NO_CONTEXT) {
            destroy_surface_and_context();
        }
        destroy_pending_ = false;
        destroy_event_pending_ = false;

        egl_surface_ = eglCreateWindowSurface(
            egl_display_, egl_config_,
            reinterpret_cast<EGLNativeWindowType>(app_->window), nullptr);
        if (egl_surface_ == EGL_NO_SURFACE) {
            error = egl_error("eglCreateWindowSurface failed", eglGetError());
            return false;
        }

        const EGLint context_attribs[] = {
            EGL_CONTEXT_CLIENT_VERSION, 3,
            EGL_NONE,
        };
        egl_context_ = eglCreateContext(egl_display_, egl_config_, EGL_NO_CONTEXT,
                                        context_attribs);
        if (egl_context_ == EGL_NO_CONTEXT) {
            error = egl_error("eglCreateContext(OpenGL ES 3) failed", eglGetError());
            destroy_surface_and_context();
            return false;
        }

        if (!eglMakeCurrent(egl_display_, egl_surface_, egl_surface_, egl_context_)) {
            error = egl_error("eglMakeCurrent failed", eglGetError());
            destroy_surface_and_context();
            return false;
        }

        eglSwapInterval(egl_display_, 1);

        const int w = ANativeWindow_getWidth(app_->window);
        const int h = ANativeWindow_getHeight(app_->window);
        width_ = w > 0 ? w : 0;
        height_ = h > 0 ? h : 0;
        surface_available_ = true;

        Event created;
        created.type = Event::Type::SurfaceCreated;
        events_.push_back(created);

        Event resize;
        resize.type = Event::Type::Resize;
        resize.width = width_;
        resize.height = height_;
        events_.push_back(resize);
        return true;
    }

    // Destroys the current EGLSurface/EGLContext unconditionally (idempotent).
    void destroy_surface_and_context() {
        if (egl_display_ != EGL_NO_DISPLAY) {
            eglMakeCurrent(egl_display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            if (egl_surface_ != EGL_NO_SURFACE) {
                eglDestroySurface(egl_display_, egl_surface_);
            }
            if (egl_context_ != EGL_NO_CONTEXT) {
                eglDestroyContext(egl_display_, egl_context_);
            }
        }
        egl_surface_ = EGL_NO_SURFACE;
        egl_context_ = EGL_NO_CONTEXT;
        surface_available_ = false;
        width_ = 0;
        height_ = 0;
    }

    void cleanup_deferred_now() {
        if (!destroy_pending_) {
            return;
        }
        destroy_pending_ = false;
        destroy_event_pending_ = false;
        destroy_surface_and_context();
    }

    // Runtime deferred cleanup: only destroy after SurfaceDestroyed has been
    // delivered so the app can call Renderer::shutdown() while the old context
    // is still current.
    void maybe_cleanup_deferred() {
        if (!destroy_pending_ || destroy_event_pending_) {
            return;
        }
        cleanup_deferred_now();
    }

    void handle_init_window() {
        if (surface_available_) {
            // Duplicate INIT_WINDOW for an already live surface; keep it.
            return;
        }
        init_failed_ = false;
        last_error_.clear();
        std::string error;
        if (!create_surface_and_context(error)) {
            init_failed_ = true;
            last_error_ = error;
            log_error(error);
        }
    }

    void handle_term_window() {
        if (!surface_available_) {
            return;
        }
        surface_available_ = false;
        width_ = 0;
        height_ = 0;

        if (egl_surface_ != EGL_NO_SURFACE || egl_context_ != EGL_NO_CONTEXT) {
            destroy_pending_ = true;
            destroy_event_pending_ = true;
        }

        Event ev;
        ev.type = Event::Type::SurfaceDestroyed;
        events_.push_back(ev);
    }

    void handle_size_change() {
        if (!surface_available_ || app_ == nullptr || app_->window == nullptr) {
            return;
        }
        const int w = ANativeWindow_getWidth(app_->window);
        const int h = ANativeWindow_getHeight(app_->window);
        const int new_width = w > 0 ? w : 0;
        const int new_height = h > 0 ? h : 0;
        if (new_width != width_ || new_height != height_) {
            width_ = new_width;
            height_ = new_height;
            Event ev;
            ev.type = Event::Type::Resize;
            ev.width = width_;
            ev.height = height_;
            events_.push_back(ev);
        }
    }

    void teardown_egl() {
        destroy_surface_and_context();
        destroy_pending_ = false;
        destroy_event_pending_ = false;
        if (egl_display_ != EGL_NO_DISPLAY) {
            eglMakeCurrent(egl_display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
            eglTerminate(egl_display_);
            egl_display_ = EGL_NO_DISPLAY;
        }
        egl_config_ = nullptr;
    }

    // --- event loop ---

    void queue_quit_event() {
        if (quit_queued_) {
            return;
        }
        quit_queued_ = true;
        Event ev;
        ev.type = Event::Type::Quit;
        events_.push_back(ev);
    }

    void pump_once(int timeout_ms) {
        if (!pumping_ || app_ == nullptr || app_->looper == nullptr) {
            return;
        }

        void* data = nullptr;
        const int ident = ALooper_pollOnce(timeout_ms, nullptr, nullptr, &data);
        if (ident == LOOPER_ID_MAIN || ident == LOOPER_ID_INPUT) {
            if (data != nullptr) {
                auto* source = static_cast<android_poll_source*>(data);
                if (source->process != nullptr) {
                    source->process(app_, source);
                }
            }
        } else if (ident == ALOOPER_POLL_ERROR) {
            last_error_ = "ALooper_pollOnce failed";
            poll_failed_ = true;
            pumping_ = false;
            queue_quit_event();
            return;
        }

        if (app_->destroyRequested != 0) {
            pumping_ = false;
            queue_quit_event();
        }
    }

    // --- callbacks ---

    static void on_app_cmd(::android_app* app, int32_t cmd) {
        auto* self = static_cast<AndroidWindow*>(app->userData);
        if (self == nullptr) {
            return;
        }
        switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            self->handle_init_window();
            break;
        case APP_CMD_TERM_WINDOW:
            self->handle_term_window();
            break;
        case APP_CMD_WINDOW_RESIZED:
        case APP_CMD_CONTENT_RECT_CHANGED:
        case APP_CMD_CONFIG_CHANGED:
            self->handle_size_change();
            break;
        case APP_CMD_DESTROY:
            self->pumping_ = false;
            self->queue_quit_event();
            break;
        default:
            break;
        }
    }

    static int32_t on_input_event(::android_app* app, AInputEvent* event) {
        auto* self = static_cast<AndroidWindow*>(app->userData);
        const int32_t type = AInputEvent_getType(event);

        if (type == AINPUT_EVENT_TYPE_KEY) {
            const int32_t keycode = AKeyEvent_getKeyCode(event);
            const int32_t action = AKeyEvent_getAction(event);
            if (keycode == AKEYCODE_BACK) {
                if (action == AKEY_EVENT_ACTION_DOWN) {
                    if (self != nullptr) {
                        self->request_quit();
                    } else if (app->activity != nullptr) {
                        ANativeActivity_finish(app->activity);
                    }
                }
                return 1;
            }
            if (action != AKEY_EVENT_ACTION_DOWN && action != AKEY_EVENT_ACTION_UP) {
                return 0;
            }
            const Key key = map_android_key(keycode);
            if (key == Key::Unknown) {
                return 0;
            }
            if (self != nullptr) {
                Event ev;
                ev.type = action == AKEY_EVENT_ACTION_DOWN ? Event::Type::KeyDown
                                                           : Event::Type::KeyUp;
                ev.key = key;
                self->events_.push_back(ev);
            }
            return 1;
        }

        if (type == AINPUT_EVENT_TYPE_MOTION) {
            if (self == nullptr) {
                return 0;
            }
            const int32_t action = AMotionEvent_getAction(event);
            const int32_t action_masked = action & AMOTION_EVENT_ACTION_MASK;
            const size_t count = AMotionEvent_getPointerCount(event);

            switch (action_masked) {
            case AMOTION_EVENT_ACTION_DOWN: {
                if (count == 0) {
                    return 1;
                }
                const int32_t pointer_id = AMotionEvent_getPointerId(event, 0);
                self->active_pointer_id_ = pointer_id;
                Event ev;
                ev.type = Event::Type::TouchDown;
                ev.pointer_id = pointer_id;
                ev.x = AMotionEvent_getX(event, 0);
                ev.y = AMotionEvent_getY(event, 0);
                self->events_.push_back(ev);
                return 1;
            }
            case AMOTION_EVENT_ACTION_MOVE: {
                if (self->active_pointer_id_ < 0) {
                    return 1;
                }
                size_t index = count;
                for (size_t i = 0; i < count; ++i) {
                    if (AMotionEvent_getPointerId(event, i) == self->active_pointer_id_) {
                        index = i;
                        break;
                    }
                }
                if (index >= count) {
                    return 1;
                }
                Event ev;
                ev.type = Event::Type::TouchMove;
                ev.pointer_id = AMotionEvent_getPointerId(event, index);
                ev.x = AMotionEvent_getX(event, index);
                ev.y = AMotionEvent_getY(event, index);
                self->events_.push_back(ev);
                return 1;
            }
            case AMOTION_EVENT_ACTION_UP: {
                if (self->active_pointer_id_ < 0) {
                    return 1;
                }
                size_t index = count;
                for (size_t i = 0; i < count; ++i) {
                    if (AMotionEvent_getPointerId(event, i) == self->active_pointer_id_) {
                        index = i;
                        break;
                    }
                }
                if (index < count) {
                    Event ev;
                    ev.type = Event::Type::TouchUp;
                    ev.pointer_id = AMotionEvent_getPointerId(event, index);
                    ev.x = AMotionEvent_getX(event, index);
                    ev.y = AMotionEvent_getY(event, index);
                    self->events_.push_back(ev);
                }
                self->active_pointer_id_ = -1;
                return 1;
            }
            case AMOTION_EVENT_ACTION_CANCEL: {
                Event ev;
                ev.type = Event::Type::TouchCancel;
                ev.pointer_id = self->active_pointer_id_;
                if (count > 0) {
                    size_t index = 0;
                    for (size_t i = 0; i < count; ++i) {
                        if (AMotionEvent_getPointerId(event, i) ==
                            self->active_pointer_id_) {
                            index = i;
                            break;
                        }
                    }
                    ev.pointer_id = AMotionEvent_getPointerId(event, index);
                    ev.x = AMotionEvent_getX(event, index);
                    ev.y = AMotionEvent_getY(event, index);
                }
                self->events_.push_back(ev);
                self->active_pointer_id_ = -1;
                return 1;
            }
            case AMOTION_EVENT_ACTION_POINTER_DOWN:
                // Ignore additional fingers; only single-finger touch is used.
                return 1;
            case AMOTION_EVENT_ACTION_POINTER_UP: {
                if (self->active_pointer_id_ >= 0 && count > 0) {
                    const int32_t pointer_index =
                        (action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >>
                        AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;
                    if (pointer_index >= 0 &&
                        static_cast<size_t>(pointer_index) < count) {
                        const int32_t lifted_id = AMotionEvent_getPointerId(
                            event, static_cast<size_t>(pointer_index));
                        if (lifted_id == self->active_pointer_id_) {
                            Event ev;
                            ev.type = Event::Type::TouchCancel;
                            ev.pointer_id = lifted_id;
                            ev.x = AMotionEvent_getX(
                                event, static_cast<size_t>(pointer_index));
                            ev.y = AMotionEvent_getY(
                                event, static_cast<size_t>(pointer_index));
                            self->events_.push_back(ev);
                            self->active_pointer_id_ = -1;
                        }
                    }
                }
                return 1;
            }
            default:
                return 1;
            }
        }

        return 0;
    }

    // --- state ---

    ::android_app* app_ = nullptr;
    EGLDisplay egl_display_ = EGL_NO_DISPLAY;
    EGLConfig egl_config_ = nullptr;
    EGLContext egl_context_ = EGL_NO_CONTEXT;
    EGLSurface egl_surface_ = EGL_NO_SURFACE;

    int width_ = 0;
    int height_ = 0;
    bool surface_available_ = false;

    // TERM_WINDOW deferred destruction. destroy_event_pending_ is true until
    // the app has received the SurfaceDestroyed event, so Renderer::shutdown()
    // can still issue GL calls against the old current context.
    bool destroy_pending_ = false;
    bool destroy_event_pending_ = false;

    bool pumping_ = true;
    bool quit_queued_ = false;
    bool init_failed_ = false;
    bool poll_failed_ = false;
    std::string last_error_;

    int32_t active_pointer_id_ = -1;

    std::deque<Event> events_;
    std::chrono::steady_clock::time_point start_time_ = std::chrono::steady_clock::now();
};

} // namespace

GLProc get_gl_proc(const char* name) {
    (void)name;
    return nullptr;
}

std::vector<unsigned char> load_asset(const PlatformContext& context,
                                      const std::string& name, std::string& error) {
    ::android_app* app = context.android_app;
    if (app == nullptr || app->activity == nullptr ||
        app->activity->assetManager == nullptr) {
        error = "Android asset manager is not available";
        return {};
    }

    AAsset* asset = AAssetManager_open(app->activity->assetManager, name.c_str(),
                                       AASSET_MODE_BUFFER);
    if (asset == nullptr) {
        error = "Failed to open asset: " + name;
        return {};
    }

    const off_t length = AAsset_getLength(asset);
    if (length < 0) {
        error = "Failed to get asset length: " + name;
        AAsset_close(asset);
        return {};
    }

    std::vector<unsigned char> data;
    const size_t total = static_cast<size_t>(length);
    if (total > 0) {
        data.resize(total);
        size_t offset = 0;
        while (offset < total) {
            const size_t remaining = total - offset;
            const size_t chunk = remaining > (1u << 20) ? (1u << 20) : remaining;
            const int read = AAsset_read(asset, data.data() + offset, chunk);
            if (read < 0) {
                error = "Failed to read asset: " + name;
                AAsset_close(asset);
                return {};
            }
            if (read == 0) {
                break;
            }
            offset += static_cast<size_t>(read);
        }
        if (offset < total) {
            data.resize(offset);
        }
    }

    AAsset_close(asset);
    return data;
}

std::unique_ptr<Window> create_window(const Config& config,
                                       const PlatformContext& context, std::string& error) {
    (void)config;
    ::android_app* app = context.android_app;
    if (app == nullptr) {
        error = "vq::platform::PlatformContext.android_app is null; invoke from android_main()";
        return nullptr;
    }
    if (app->activity == nullptr) {
        error = "android_app has no activity";
        return nullptr;
    }

    auto window = std::make_unique<AndroidWindow>(app);
    if (!window->initialize_egl(error)) {
        return nullptr;
    }

    app->userData = window.get();
    app->onAppCmd = &AndroidWindow::on_app_cmd;
    app->onInputEvent = &AndroidWindow::on_input_event;

    if (!window->wait_for_initial_surface(error)) {
        if (app->userData == window.get()) {
            app->userData = nullptr;
            app->onAppCmd = nullptr;
            app->onInputEvent = nullptr;
        }
        return nullptr;
    }

    return window;
}

} // namespace vq::platform
