#include "app/app.hpp"
#include "app/options.hpp"

#include "app/input.hpp"
#include "game/game.hpp"
#include "platform/platform.hpp"
#include "render/gl.hpp"
#include "render/renderer.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

constexpr int kWindowWidth = 600;
constexpr int kWindowHeight = 700;

struct AppState {
    vq::platform::Window* window = nullptr;
    vq::render::Renderer* renderer = nullptr;
    vq::game::Game* game = nullptr;
    const std::vector<unsigned char>* font_bytes = nullptr;
    vq::app::StartOptions options;
    vq::app::TouchGesture touch;
    int frames_rendered = 0;
    bool dirty = true;
    bool running = true;
    bool renderer_ready = false;
    bool frame_dumped = false;
};

void print_gl_info() {
    const std::string info = vq::render::gl_info_string();
    std::cout << info;
    if (info.empty() || info.back() != '\n') {
        std::cout << '\n';
    }
}

bool initialize_gl(std::string& error) {
    if (!vq::render::init_gl(error)) {
        return false;
    }
    print_gl_info();
    return true;
}

bool dump_frame(const vq::platform::Window& window, const std::string& path) {
    const int width = window.width();
    const int height = window.height();
    if (width <= 0 || height <= 0) {
        return false;
    }
    std::vector<unsigned char> pixels(static_cast<size_t>(width) * height * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        return false;
    }
    out << "P6\n" << width << " " << height << "\n255\n";
    for (int y = height - 1; y >= 0; --y) {
        const unsigned char* row = pixels.data() + static_cast<size_t>(y) * width * 3;
        out.write(reinterpret_cast<const char*>(row), static_cast<std::streamsize>(width) * 3);
    }
    return out.good();
}

void apply_key_action(AppState& state, vq::app::InputAction action) {
    using vq::game::Direction;
    switch (action) {
    case vq::app::InputAction::MoveLeft:
        state.game->move(Direction::Left);
        state.dirty = true;
        break;
    case vq::app::InputAction::MoveRight:
        state.game->move(Direction::Right);
        state.dirty = true;
        break;
    case vq::app::InputAction::MoveUp:
        state.game->move(Direction::Up);
        state.dirty = true;
        break;
    case vq::app::InputAction::MoveDown:
        state.game->move(Direction::Down);
        state.dirty = true;
        break;
    case vq::app::InputAction::Restart:
        state.game->reset();
        state.dirty = true;
        break;
    case vq::app::InputAction::ContinueAfterWin:
        state.game->continue_after_win();
        state.dirty = true;
        break;
    case vq::app::InputAction::Quit:
        state.running = false;
        state.window->request_quit();
        break;
    case vq::app::InputAction::None:
        break;
    }
}

void apply_touch_action(AppState& state, vq::app::TouchAction action) {
    using vq::game::Direction;
    switch (action) {
    case vq::app::TouchAction::SwipeLeft:
        state.game->move(Direction::Left);
        state.dirty = true;
        break;
    case vq::app::TouchAction::SwipeRight:
        state.game->move(Direction::Right);
        state.dirty = true;
        break;
    case vq::app::TouchAction::SwipeUp:
        state.game->move(Direction::Up);
        state.dirty = true;
        break;
    case vq::app::TouchAction::SwipeDown:
        state.game->move(Direction::Down);
        state.dirty = true;
        break;
    case vq::app::TouchAction::Tap:
        if (state.game->status() == vq::game::Status::Won) {
            state.game->continue_after_win();
            state.dirty = true;
        } else if (state.game->status() == vq::game::Status::Lost) {
            state.game->reset();
            state.dirty = true;
        }
        break;
    case vq::app::TouchAction::None:
        break;
    }
}

bool can_render(const AppState& state) {
    return state.window->has_surface() && state.renderer_ready &&
           state.window->width() > 0 && state.window->height() > 0;
}

void handle_surface_created(AppState& state) {
    if (state.renderer_ready) {
        state.dirty = true;
        return;
    }
    std::string error;
    if (!initialize_gl(error)) {
        std::cerr << "Failed to reinitialize OpenGL: " << error << "\n";
        state.running = false;
        return;
    }
    if (!state.renderer->init(*state.font_bytes, error)) {
        std::cerr << "Failed to reinitialize renderer: " << error << "\n";
        state.running = false;
        return;
    }
    state.renderer_ready = true;
    state.dirty = true;
}

void handle_event(AppState& state, const vq::platform::Event& event) {
    switch (event.type) {
    case vq::platform::Event::Type::Quit:
        state.running = false;
        break;
    case vq::platform::Event::Type::KeyDown:
        apply_key_action(state, vq::app::action_for_key(event.key));
        break;
    case vq::platform::Event::Type::KeyUp:
        break;
    case vq::platform::Event::Type::Resize:
        state.dirty = true;
        break;
    case vq::platform::Event::Type::TouchDown: {
        const int width = state.window->width();
        const int height = state.window->height();
        const float min_dimension = static_cast<float>(std::min(width, height));
        state.touch.on_down(event.pointer_id, event.x, event.y, min_dimension);
        break;
    }
    case vq::platform::Event::Type::TouchMove:
        state.touch.on_move(event.pointer_id, event.x, event.y);
        break;
    case vq::platform::Event::Type::TouchUp:
        apply_touch_action(state,
                           state.touch.on_up(event.pointer_id, event.x, event.y));
        break;
    case vq::platform::Event::Type::TouchCancel:
        state.touch.on_cancel(event.pointer_id);
        break;
    case vq::platform::Event::Type::SurfaceDestroyed:
        // The backend guarantees the old GL context is still current here.
        if (state.renderer_ready) {
            state.renderer->shutdown();
            state.renderer_ready = false;
        }
        state.dirty = false;
        break;
    case vq::platform::Event::Type::SurfaceCreated:
        handle_surface_created(state);
        break;
    }
}

bool poll_events(AppState& state) {
    bool had_event = false;
    vq::platform::Event event;
    while (state.running && state.window->poll_event(event)) {
        had_event = true;
        handle_event(state, event);
    }
    return had_event;
}

// Renders the current state if needed. Returns true when the frame limit has
// been reached and the application loop should stop.
bool render_if_dirty(AppState& state) {
    if (!state.dirty || !can_render(state)) {
        return false;
    }
    const int width = state.window->width();
    const int height = state.window->height();
    state.renderer->render(*state.game, width, height);
    if (!state.options.dump_frame_path.empty() && !state.frame_dumped) {
        glFinish();
        state.frame_dumped = true;
        if (!dump_frame(*state.window, state.options.dump_frame_path)) {
            std::cerr << "Failed to write frame dump: " << state.options.dump_frame_path
                      << "\n";
            state.running = false;
        }
    }
    state.window->swap_buffers();
    state.dirty = false;
    ++state.frames_rendered;
    return state.options.max_frames > 0 && state.frames_rendered >= state.options.max_frames;
}

void run_loop(AppState& state) {
    while (state.running) {
        if (render_if_dirty(state)) {
            break;
        }
        if (!state.running) {
            break;
        }
        const bool had_event = poll_events(state);
        if (!state.running) {
            break;
        }
        if (!had_event && !state.dirty) {
            if (state.options.max_frames > 0 &&
                state.frames_rendered < state.options.max_frames && can_render(state)) {
                state.dirty = true;
            } else {
                state.window->wait_events(-1);
            }
        } else if (!can_render(state)) {
            // Nothing can be drawn until a surface/lifecycle event arrives.
            // Block instead of spinning while no surface is available.
            state.window->wait_events(-1);
        }
    }
}

} // namespace

namespace vq::app {

int run_application(const vq::platform::PlatformContext& context, int argc, char** argv) {
    AppState state;
    state.options = vq::app::StartOptions::parse(argc, argv);
    // A dump request without an explicit frame count exits after one frame.
    if (state.options.max_frames == 0 && !state.options.dump_frame_path.empty()) {
        state.options.max_frames = 1;
    }

    std::string error;
    auto window =
        vq::platform::create_window({"2048", kWindowWidth, kWindowHeight}, context, error);
    if (window == nullptr) {
        std::cerr << "Failed to create window: " << error << "\n";
        return 1;
    }
    state.window = window.get();

    if (!initialize_gl(error)) {
        std::cerr << "Failed to initialize OpenGL: " << error << "\n";
        return 1;
    }

    std::vector<unsigned char> font_bytes =
        vq::platform::load_asset(context, "LiberationSans-Bold.ttf", error);
    if (font_bytes.empty()) {
        std::cerr << "Failed to load font asset: " << error << "\n";
        return 1;
    }
    state.font_bytes = &font_bytes;

    vq::render::Renderer renderer;
    if (!renderer.init(font_bytes, error)) {
        std::cerr << "Failed to initialize renderer: " << error << "\n";
        return 1;
    }
    state.renderer = &renderer;
    state.renderer_ready = true;
    state.dirty = true;

    const auto seed = static_cast<std::uint64_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count());
    vq::game::Game game(seed);
    state.game = &game;

    run_loop(state);

    renderer.shutdown();
    return 0;
}

} // namespace vq::app
