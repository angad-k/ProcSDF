#pragma once
// OpenGL 3.3 on the desktop, WebGL 2 (OpenGL ES 3.0) in the browser.
#include <string>
#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>
#else
#include <glad/glad.h>
#endif

// Goes in front of every shader: GLSL wants the version on the very first line.
#ifdef __EMSCRIPTEN__
const std::string GLSL_VERSION = "#version 300 es\nprecision highp float;\nprecision highp int;\n";
#else
const std::string GLSL_VERSION = "#version 330 core\n";
#endif
