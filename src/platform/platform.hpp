#pragma once

#include <memory>
#include <string>
#include <vector>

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
    enum class Type {
        Quit,
        KeyDown,
        KeyUp,
        Resize,
        TouchDown,
        TouchMove,
        TouchUp,
        TouchCancel,
        SurfaceCreated,
        SurfaceDestroyed,
    };

    Type type = Type::Quit;
    Key key = Key::Unknown;
    int width = 0;
    int height = 0;
    // Touch position in surface pixels (same coordinate space as width/height).
    float x = 0.0f;
    float y = 0.0f;
    int pointer_id = 0;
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

    // Surface/context state. Desktop windows always have a surface until quit.
    // On Android a surface can be destroyed and recreated (for example when the
    // app goes to the background); rendering is only valid while has_surface()
    // is true. width()/height() return 0 while no surface is available.
    virtual bool has_surface() const = 0;
    virtual void swap_buffers() = 0;
    virtual int width() const = 0;
    virtual int height() const = 0;
    virtual double now_seconds() const = 0;

    // Requests the application to stop and causes a Quit event to be delivered.
    virtual void request_quit() = 0;
};

using GLProc = void (*)();

// Creates the native window and graphics context, current on this thread.
// PlatformContext carries platform-native launch data (for example the
// Android NativeActivity state). On Android this waits until the first native
// window/surface is available. Returns nullptr on failure and sets error.
std::unique_ptr<Window> create_window(const Config& config,
                                       const PlatformContext& context, std::string& error);

// Desktop OpenGL only. Android links OpenGL ES 3 directly and does not call this.
GLProc get_gl_proc(const char* name);

// Loads a bundled asset (for example "LiberationSans-Bold.ttf") into memory.
// Returns an empty vector and sets error on failure.
std::vector<unsigned char> load_asset(const PlatformContext& context,
                                      const std::string& name, std::string& error);

} // namespace vq::platform
