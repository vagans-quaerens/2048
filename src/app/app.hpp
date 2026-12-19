#pragma once

#include "platform/platform.hpp"

namespace app {

// Runs the shared 2048 application loop.
int run_application(const platform::PlatformContext& context, int argc, char** argv);

} // namespace app
