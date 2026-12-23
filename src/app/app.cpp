#include "app/app.hpp"
#include "app/options.hpp"

#include <glad/gl.h>

#include "game/game.hpp"
#include "platform/platform.hpp"
#include "render/renderer.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace {

std::string find_font() {
    const std::filesystem::path from_exe =
        std::filesystem::path(vq::platform::executable_dir()) / "assets" /
        "LiberationSans-Bold.ttf";
    if (std::filesystem::exists(from_exe)) {
        return from_exe.string();
    }
#ifdef GAME2048_SOURCE_ASSET_DIR
    const std::filesystem::path from_source =
        std::filesystem::path(GAME2048_SOURCE_ASSET_DIR) / "LiberationSans-Bold.ttf";
    if (std::filesystem::exists(from_source)) {
        return from_source.string();
    }
#endif
    const std::filesystem::path from_cwd = "assets/LiberationSans-Bold.ttf";
    if (std::filesystem::exists(from_cwd)) {
        return from_cwd.string();
    }
    return from_exe.string();
}

} // namespace

namespace vq::app {

int run_application(const vq::platform::PlatformContext& context, int argc, char** argv) {
    const vq::app::StartOptions options = vq::app::StartOptions::parse(argc, argv);
    // A dump request without an explicit frame count exits after one frame.
    const int max_frames = options.max_frames == 0 && !options.dump_frame_path.empty()
                               ? 1
                               : options.max_frames;

    auto window_result = vq::platform::create_window({"2048", 600, 700}, context);
    if (!window_result) {
        std::cerr << "Failed to create window: " << window_result.error() << "\n";
        return 1;
    }
    std::unique_ptr<vq::platform::Window> window = std::move(*window_result);
    const int gl_version = gladLoadGL(vq::platform::get_gl_proc);
    if (gl_version == 0) {
        std::cerr << "Failed to load OpenGL functions (need OpenGL 3.3 core).\n";
        return 1;
    }
    std::cout << "OpenGL " << GLAD_VERSION_MAJOR(gl_version) << "."
              << GLAD_VERSION_MINOR(gl_version) << " core, renderer: "
              << reinterpret_cast<const char*>(glGetString(GL_RENDERER)) << "\n";

    const std::string font_path = find_font();
    vq::render::Renderer renderer;
    if (auto initialized = renderer.init(font_path); !initialized) {
        std::cerr << "Failed to initialize renderer: " << initialized.error() << "\n";
        return 1;
    }

    const auto seed = static_cast<std::uint64_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count());
    vq::game::Game game(seed);
    bool running = true;
    bool dirty = true;
    int frames_rendered = 0;
    bool frame_dumped = false;

    const auto dump_frame = [&](const std::string& path) -> bool {
        const int width = window->width();
        const int height = window->height();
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
    };

    const auto apply_key = [&](vq::platform::Key key) {
        using vq::game::Direction;
        bool changed = false;
        switch (key) {
        case vq::platform::Key::Left:
        case vq::platform::Key::A:
            game.move(Direction::Left);
            changed = true;
            break;
        case vq::platform::Key::Right:
        case vq::platform::Key::D:
            game.move(Direction::Right);
            changed = true;
            break;
        case vq::platform::Key::Up:
        case vq::platform::Key::W:
            game.move(Direction::Up);
            changed = true;
            break;
        case vq::platform::Key::Down:
        case vq::platform::Key::S:
            game.move(Direction::Down);
            changed = true;
            break;
        case vq::platform::Key::R:
            game.reset();
            changed = true;
            break;
        case vq::platform::Key::Enter:
            game.continue_after_win();
            changed = true;
            break;
        case vq::platform::Key::Escape:
            running = false;
            break;
        default:
            break;
        }
        if (changed) {
            dirty = true;
        }
    };

    while (running) {
        if (dirty) {
            renderer.render(game, window->width(), window->height());
            if (!options.dump_frame_path.empty() && !frame_dumped) {
                glFinish();
                frame_dumped = true;
                if (!dump_frame(options.dump_frame_path)) {
                    std::cerr << "Failed to write frame dump: " << options.dump_frame_path
                              << "\n";
                    running = false;
                }
            }
            window->swap_buffers();
            dirty = false;
            ++frames_rendered;
            if (max_frames > 0 && frames_rendered >= max_frames) {
                break;
            }
        }
        vq::platform::Event event;
        bool had_event = false;
        while (running && window->poll_event(event)) {
            had_event = true;
            switch (event.type) {
            case vq::platform::Event::Type::Quit:
                running = false;
                break;
            case vq::platform::Event::Type::KeyDown:
                apply_key(event.key);
                break;
            case vq::platform::Event::Type::KeyUp:
                break;
            case vq::platform::Event::Type::Resize:
                dirty = true;
                break;
            }
        }
        if (!running) {
            break;
        }
        if (!had_event && !dirty) {
            if (max_frames > 0 && frames_rendered < max_frames) {
                dirty = true;
            } else {
                window->wait_events(-1);
            }
        }
    }

    renderer.shutdown();
    return 0;
}

} // namespace vq::app
