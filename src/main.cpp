#include "app/app.hpp"
#include "platform/platform.hpp"

#if defined(__ANDROID__)
#include <android_native_app_glue.h>

extern "C" void android_main(struct android_app* state) {
    platform::Startup startup{};
    startup.android_app = state;
    app::run_application(startup, 0, nullptr);
}
#else
int main(int argc, char** argv) {
    platform::Startup startup{};
    return app::run_application(startup, argc, argv);
}
#endif
