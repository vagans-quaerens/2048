#pragma once

#include "platform/platform.hpp"

namespace app {

// Runs the shared 2048 application loop.
// Desktop passes main() arguments and default startup state; Android passes
// platform::Startup carrying the NativeActivity state and (0, nullptr).
int run_application(const platform::Startup& startup, int argc, char** argv);

} // namespace app
