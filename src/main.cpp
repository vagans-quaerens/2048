#include "app/app.hpp"
#include "platform/platform.hpp"

#if defined(__ANDROID__)
#include <android_native_app_glue.h>
#endif

#if defined(__ANDROID__)
extern "C" void android_main(struct android_app* state) {
    platform::PlatformContext context{};
    context.android_app = state;
    app::run_application(context, 0, nullptr);
}
#else
int main(int argc, char** argv) {
    platform::PlatformContext context{};
    return app::run_application(context, argc, argv);
}
#endif
