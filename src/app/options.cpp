#include "app/options.hpp"

#include <cstdlib>
#include <cstring>

namespace vq::app {

StartOptions StartOptions::parse(int argc, char** argv) {
    StartOptions options;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            options.max_frames = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--dump-frame") == 0 && i + 1 < argc) {
            options.dump_frame_path = argv[++i];
        }
    }
    return options;
}

} // namespace vq::app
