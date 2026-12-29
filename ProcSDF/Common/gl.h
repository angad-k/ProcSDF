#pragma once
// OpenGL 3.3 on the desktop, WebGL 2 (OpenGL ES 3.0) in the browser.
#ifdef __EMSCRIPTEN__
#include <GLES3/gl3.h>
#else
#include <glad/glad.h>
#endif
