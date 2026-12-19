#include <glad/gl.h>

#include "game/game.hpp"
#include "platform/platform.hpp"
#include "render/renderer.hpp"

#if defined(__ANDROID__)
#include <android_native_app_glue.h>
#endif

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace {

std::string find_font() {
    const std::filesystem::path from_exe =
        std::filesystem::path(platform::executable_dir()) / "assets" /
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

int run_application(const platform::PlatformContext& context, int max_frames,
                    const std::string& dump_frame_path) {
    std::string error;
    auto window = platform::create_window({"2048", 600, 700}, context, error);
    if (window == nullptr) {
        std::cerr << "Failed to create window: " << error << "\n";
        return 1;
    }
    const int gl_version = gladLoadGL(platform::get_gl_proc);
    if (gl_version == 0) {
        std::cerr << "Failed to load OpenGL functions (need OpenGL 3.3 core).\n";
        return 1;
    }
    std::cout << "OpenGL " << GLAD_VERSION_MAJOR(gl_version) << "."
              << GLAD_VERSION_MINOR(gl_version) << " core, renderer: "
              << reinterpret_cast<const char*>(glGetString(GL_RENDERER)) << "\n";

    const std::string font_path = find_font();
    Renderer renderer;
    if (!renderer.init(font_path, error)) {
        std::cerr << "Failed to initialize renderer: " << error << "\n";
        return 1;
    }

    const auto seed = static_cast<std::uint64_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count());
    game2048::Game game(seed);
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

    const auto apply_key = [&](platform::Key key) {
        using game2048::Direction;
        bool changed = false;
        switch (key) {
        case platform::Key::Left:
        case platform::Key::A:
            game.move(Direction::Left);
            changed = true;
            break;
        case platform::Key::Right:
        case platform::Key::D:
            game.move(Direction::Right);
            changed = true;
            break;
        case platform::Key::Up:
        case platform::Key::W:
            game.move(Direction::Up);
            changed = true;
            break;
        case platform::Key::Down:
        case platform::Key::S:
            game.move(Direction::Down);
            changed = true;
            break;
        case platform::Key::R:
            game.reset();
            changed = true;
            break;
        case platform::Key::Enter:
            game.continue_after_win();
            changed = true;
            break;
        case platform::Key::Escape:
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
            if (!dump_frame_path.empty() && !frame_dumped) {
                glFinish();
                frame_dumped = true;
                if (!dump_frame(dump_frame_path)) {
                    std::cerr << "Failed to write frame dump: " << dump_frame_path << "\n";
                    running = false;
                }
                if (max_frames == 0) {
                    max_frames = 1;
                }
            }
            window->swap_buffers();
            dirty = false;
            ++frames_rendered;
            if (max_frames > 0 && frames_rendered >= max_frames) {
                break;
            }
        }
        platform::Event event;
        bool had_event = false;
        while (running && window->poll_event(event)) {
            had_event = true;
            switch (event.type) {
            case platform::Event::Type::Quit:
                running = false;
                break;
            case platform::Event::Type::KeyDown:
                apply_key(event.key);
                break;
            case platform::Event::Type::KeyUp:
                break;
            case platform::Event::Type::Resize:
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

} // namespace

#if defined(__ANDROID__)
extern "C" void android_main(struct android_app* state) {
    platform::PlatformContext context{};
    context.android_app = state;
    run_application(context, 0, {});
}
#else
int main(int argc, char** argv) {
    int max_frames = 0; // 0 = run until the user closes the window.
    std::string dump_frame_path;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            max_frames = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--dump-frame") == 0 && i + 1 < argc) {
            dump_frame_path = argv[++i];
        }
    }

    platform::PlatformContext context{};
    return run_application(context, max_frames, dump_frame_path);
}
#endif
