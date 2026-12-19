#pragma once

#include <string>

namespace vq::app {

struct StartOptions {
    int max_frames = 0; // 0 = run until the user closes the window.
    std::string dump_frame_path;

    static StartOptions parse(int argc, char** argv);
};

} // namespace vq::app
