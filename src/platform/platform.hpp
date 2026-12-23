#pragma once

#include <expected>
#include <memory>
#include <string>

#if defined(__ANDROID__)
struct android_app;
#endif

namespace vq::platform {

enum class Key {
    Left,
    Right,
    Up,
    Down,
    W,
    A,
    S,
    D,
    R,
    Enter,
    Escape,
    Unknown,
};

struct Event {
    enum class Type { Quit, KeyDown, KeyUp, Resize };
    Type type = Type::Quit;
    Key key = Key::Unknown;
    int width = 0;
    int height = 0;
};

struct Config {
    std::string title;
    int width = 600;
    int height = 700;
};

// Platform-native launch context passed explicitly from the entry point.
struct PlatformContext {
#if defined(__ANDROID__)
    // Android: non-owning pointer to the NativeActivity state, valid for the
    // lifetime of android_main().
    struct android_app* android_app = nullptr;
#endif
};

class Window {
public:
    virtual ~Window() = default;

    // Non-blocking: returns true when an event was written to out.
    virtual bool poll_event(Event& out) = 0;
    virtual void wait_events(int timeout_ms) = 0;
    virtual void swap_buffers() = 0;
    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual double now_seconds() const = 0;
};

using GLProc = void (*)();

// Creates a native window and an OpenGL 3.3 core context, current on this thread.
// PlatformContext carries platform-native launch data (for example the
// Android NativeActivity state). Returns the error message on failure.
[[nodiscard]] std::expected<std::unique_ptr<Window>, std::string> create_window(
    const Config& config, const PlatformContext& context);

// Loader passed to gladLoadGL.
GLProc get_gl_proc(const char* name);

// Directory containing the running executable, without a trailing separator.
std::string executable_dir();

} // namespace vq::platform
