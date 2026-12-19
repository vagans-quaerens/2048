#pragma once

#include "platform/platform.hpp"

namespace vq::app {

// Runs the shared 2048 application loop.
// Desktop passes main() arguments and a default platform context; Android
// passes vq::platform::PlatformContext carrying the NativeActivity state and
// (0, nullptr).
int run_application(const vq::platform::PlatformContext& context, int argc, char** argv);

} // namespace vq::app
