#pragma once

#include "platform/platform.hpp"

namespace vq::app {

// Runs the shared 2048 application loop.
int run_application(const vq::platform::PlatformContext& context, int argc, char** argv);

} // namespace vq::app
