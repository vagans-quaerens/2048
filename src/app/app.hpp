#pragma once

#include "platform/platform.hpp"

namespace app {

// Runs the shared 2048 application loop.
// Desktop passes main() arguments and a default platform context; Android
// passes platform::PlatformContext carrying the NativeActivity state and
// (0, nullptr).
int run_application(const platform::PlatformContext& context, int argc, char** argv);

} // namespace app
