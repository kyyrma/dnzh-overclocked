#pragma once

#ifdef __ANDROID__
#include <GLES3/gl3.h>
#define GLSL_VERSION "#version 300 es"
#define GLSL_CORE_HEADER GLSL_VERSION "\nprecision highp float;\nprecision highp int;\n"
#else
#include "glad/glad.h"
#define GLSL_VERSION (GLAD_GL_VERSION_3_2 ? "#version 150" : "#version 130")
#define GLSL_CORE_HEADER "#version 150\n"
#endif
