#include "render/gl.hpp"

#include <string>

#if !defined(GAME2048_GLES)
#include "platform/platform.hpp"
#endif

namespace {

bool g_initialized = false;

#if !defined(GAME2048_GLES)
int g_gl_version = 0;

const char* gl_string_or_fallback(GLenum name, const char* fallback) {
    const GLubyte* value = glGetString(name);
    return value != nullptr ? reinterpret_cast<const char*>(value) : fallback;
}

#else

const char* gl_string_or_fallback(GLenum name, const char* fallback) {
    const GLubyte* value = glGetString(name);
    return value != nullptr ? reinterpret_cast<const char*>(value) : fallback;
}

#endif

} // namespace

namespace vq::render {

bool init_gl(std::string& error) {
#if defined(GAME2048_GLES)
    if (glGetString(GL_VERSION) == nullptr) {
        g_initialized = false;
        error = "Failed to find a current OpenGL ES 3 context.";
        return false;
    }
    GLint major = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &major);
    if (major < 3) {
        g_initialized = false;
        error = "OpenGL ES 3.0 or newer is required.";
        return false;
    }
    g_initialized = true;
    return true;
#else
    const int gl_version = gladLoadGL(vq::platform::get_gl_proc);
    if (gl_version == 0) {
        g_gl_version = 0;
        g_initialized = false;
        error = "Failed to load OpenGL functions (need OpenGL 3.3 core).";
        return false;
    }
    g_gl_version = gl_version;
    g_initialized = true;
    return true;
#endif
}

std::string gl_info_string() {
    if (!g_initialized) {
        return "OpenGL (not initialized)";
    }
#if defined(GAME2048_GLES)
    const char* version = gl_string_or_fallback(GL_VERSION, "unknown");
    std::string version_str(version);
    constexpr const char* kPrefix = "OpenGL ES ";
    if (version_str.compare(0, 10, kPrefix) == 0) {
        version_str.erase(0, 10);
    }
    return "OpenGL ES " + version_str + ", renderer: " +
           gl_string_or_fallback(GL_RENDERER, "unknown");
#else
    return "OpenGL " + std::to_string(GLAD_VERSION_MAJOR(g_gl_version)) + "." +
           std::to_string(GLAD_VERSION_MINOR(g_gl_version)) + " core, renderer: " +
           gl_string_or_fallback(GL_RENDERER, "unknown");
#endif
}

} // namespace vq::render
