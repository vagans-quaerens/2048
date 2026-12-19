#pragma once

#include <string>

#if defined(GAME2048_GLES)
#include <GLES3/gl3.h>
// Shader source prefix for OpenGL ES 3.00. Version and precision qualifiers
// must come before the shader body.
#define GAME2048_GLSL_HEADER "#version 300 es\nprecision highp float;\n"
#else
#include <glad/gl.h>
// Shader source prefix for desktop OpenGL 3.3 core.
#define GAME2048_GLSL_HEADER "#version 330 core\n"
#endif

namespace vq::render {

// Loads OpenGL entry points on desktop (GLAD) or validates the OpenGL ES 3
// context on Android. Must be called with the platform context current.
bool init_gl(std::string& error);

// Human-readable description of the current GL context and renderer.
std::string gl_info_string();

} // namespace vq::render
