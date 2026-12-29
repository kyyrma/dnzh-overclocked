#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#include <map>
#include <unordered_map>
#include <string>
#include <vector>

#include <SDL.h>

#ifndef _LANGUAGE_C
#define _LANGUAGE_C
#endif

#include <PR/gbi.h>

#include "gl_api.h"

#include "gfx_cc.h"
#include "gfx_opengl.h"
#include "gfx_pc.h"
#include "../lights.h"

using namespace std;

// Position, world position and normal, two UVs with S/T clamps, fog, grayscale and combiner inputs.
static constexpr size_t MAX_VERTEX_ATTRIBUTES = 3 + 2 * 3 + 2 + 7;

struct ShaderProgram {
    GLuint opengl_program_id;
    uint8_t num_inputs;
    bool used_textures[SHADER_MAX_TEXTURES];
    uint8_t num_floats;
    GLint attrib_locations[MAX_VERTEX_ATTRIBUTES];
    uint8_t attrib_sizes[MAX_VERTEX_ATTRIBUTES];
    uint8_t num_attribs;
    GLint frame_count_location;
    GLint noise_scale_location;
    GLint light_count_location;
    GLint light_place_location;
    GLint light_colour_location;
    GLint glow_darkness_location;
};

struct Framebuffer {
    uint32_t width, height;
    bool has_depth_buffer;
    uint32_t requested_samples, msaa_level;
    bool invert_y;

    GLuint fbo, clrbuf, clrbuf_msaa, rbo;
};

static std::map<pair<uint64_t, uint32_t>, struct ShaderProgram> shader_program_pool;
static GLuint opengl_vbo;
static GLuint opengl_vao;
static bool current_depth_mask;

static uint32_t frame_count;

#define LIGHT_WRAP 0.25f
/* the eyes are the faces' one pure bright red, which the darker reds of cloth and bandanas stay under */
#define GLOW_RED_LEAST   0.79f
#define GLOW_RED_FULL    0.82f
#define GLOW_OTHER_FULL  0.10f
#define GLOW_OTHER_LEAST 0.22f
#define GLOW_BOOST       1.15f
#define GLOW_CORE_GREEN  0.10f
#define GLOW_CORE_BLUE   0.04f
#define GLOW_FOGGED      0.35f
static int frame_light_count;
static float frame_light_place[LIGHTS_MAX][4];
static float frame_light_colour[LIGHTS_MAX][3];

static std::vector<Framebuffer> framebuffers;
static size_t current_framebuffer;
static float current_noise_scale;
static bool current_edge_fill;
static float current_glow_darkness;
static struct ShaderProgram* current_program;

// the width of the lines that fill level seams, in pixels on a screen this high
#define EDGE_FILL_WIDTH        1.5f
#define EDGE_FILL_WIDTH_HEIGHT 720.0f

// The second wave runs at four fifths of the first wave's speed, so both repeat after five turns.
#define WARP_RADIANS_PER_SECOND 2.2
#define WARP_TURNS 5.0
static float warp_phase;
static bool current_depth_test;
static bool current_blend;

static FilteringMode current_filter_mode = FILTER_LINEAR;

#ifdef __ANDROID__
// All of these core ES 3 functions are linked directly on Android.
#define GL_PROC_AVAILABLE(proc) true
static GLenum gl_mirror_clamp = GL_MIRRORED_REPEAT;
#else
#define GL_PROC_AVAILABLE(proc) ((proc) != nullptr)
static GLenum gl_mirror_clamp = GL_MIRROR_CLAMP_TO_EDGE;
#endif

static bool gl_core_profile = false;

static int gfx_opengl_get_max_texture_size() {
    GLint max_texture_size;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &max_texture_size);
    return max_texture_size;
}

static const char* gfx_opengl_get_name() {
    return "OpenGL";
}

static struct GfxClipParameters gfx_opengl_get_clip_parameters(void) {
    return { false, framebuffers[current_framebuffer].invert_y };
}

static void gfx_opengl_vertex_array_set_attribs(struct ShaderProgram* prg) {
    size_t num_floats = prg->num_floats;
    size_t pos = 0;

    for (int i = 0; i < prg->num_attribs; i++) {
        if (prg->attrib_locations[i] >= 0) {
            glEnableVertexAttribArray(prg->attrib_locations[i]);
            glVertexAttribPointer(prg->attrib_locations[i], prg->attrib_sizes[i], GL_FLOAT, GL_FALSE,
                                num_floats * sizeof(float), (void*)(pos * sizeof(float)));
        }
        pos += prg->attrib_sizes[i];
    }
}

static void gfx_opengl_set_uniforms(struct ShaderProgram* prg) {
    if (prg->frame_count_location >= 0) {
        glUniform1i(prg->frame_count_location, frame_count);
    }
    if (prg->noise_scale_location >= 0) {
        glUniform1f(prg->noise_scale_location, current_noise_scale);
    }
    if (prg->light_count_location >= 0) {
        glUniform1i(prg->light_count_location, frame_light_count);
        if (frame_light_count > 0) {
            glUniform4fv(prg->light_place_location, frame_light_count, &frame_light_place[0][0]);
            glUniform3fv(prg->light_colour_location, frame_light_count, &frame_light_colour[0][0]);
        }
    }
    if (prg->glow_darkness_location >= 0) {
        glUniform1f(prg->glow_darkness_location, current_glow_darkness);
    }
}

static void gfx_opengl_unload_shader(struct ShaderProgram* old_prg) {
    if (old_prg != NULL) {
        for (int i = 0; i < old_prg->num_attribs; i++) {
            if (old_prg->attrib_locations[i] >= 0) {
                glDisableVertexAttribArray(old_prg->attrib_locations[i]);
            }
        }
    }
}

static void gfx_opengl_load_shader(struct ShaderProgram* new_prg) {
    // if (!new_prg) return;
    glUseProgram(new_prg->opengl_program_id);
    current_program = new_prg;
    gfx_opengl_vertex_array_set_attribs(new_prg);
    gfx_opengl_set_uniforms(new_prg);
}

static void append_str(char* buf, size_t* len, const char* str) {
    while (*str != '\0') {
        buf[(*len)++] = *str++;
    }
}

static void append_line(char* buf, size_t* len, const char* str) {
    while (*str != '\0') {
        buf[(*len)++] = *str++;
    }
    buf[(*len)++] = '\n';
}

// signed, so the night-vision warm-up shows as static and not as a violet flash
#define RAND_NOISE "((random(vec3(floor(gl_FragCoord.xy * noise_scale), float(frame_count))) * 2.0) - 1.0)"

static const char* shader_item_to_str(uint32_t item, bool with_alpha, bool only_alpha, bool inputs_have_alpha,
                                      bool hint_single_element) {
    if (!only_alpha) {
        switch (item) {
            case SHADER_0:
                return with_alpha ? "vec4(0.0, 0.0, 0.0, 0.0)" : "vec3(0.0, 0.0, 0.0)";
            case SHADER_1:
                return with_alpha ? "vec4(1.0, 1.0, 1.0, 1.0)" : "vec3(1.0, 1.0, 1.0)";
            case SHADER_INPUT_1:
                return with_alpha || !inputs_have_alpha ? "vInput1" : "vInput1.rgb";
            case SHADER_INPUT_2:
                return with_alpha || !inputs_have_alpha ? "vInput2" : "vInput2.rgb";
            case SHADER_INPUT_3:
                return with_alpha || !inputs_have_alpha ? "vInput3" : "vInput3.rgb";
            case SHADER_INPUT_4:
                return with_alpha || !inputs_have_alpha ? "vInput4" : "vInput4.rgb";
            case SHADER_TEXEL0:
                return with_alpha ? "texVal0" : "texVal0.rgb";
            case SHADER_TEXEL0A:
                return hint_single_element ? "texVal0.a"
                                           : (with_alpha ? "vec4(texVal0.a, texVal0.a, texVal0.a, texVal0.a)"
                                                         : "vec3(texVal0.a, texVal0.a, texVal0.a)");
            case SHADER_TEXEL1A:
                return hint_single_element ? "texVal1.a"
                                           : (with_alpha ? "vec4(texVal1.a, texVal1.a, texVal1.a, texVal1.a)"
                                                         : "vec3(texVal1.a, texVal1.a, texVal1.a)");
            case SHADER_TEXEL1:
                return with_alpha ? "texVal1" : "texVal1.rgb";
            case SHADER_COMBINED:
                return with_alpha ? "texel" : "texel.rgb";
            case SHADER_NOISE:
                return with_alpha ? "vec4(" RAND_NOISE ", " RAND_NOISE ", " RAND_NOISE ", " RAND_NOISE ")"
                                  : "vec3(" RAND_NOISE ", " RAND_NOISE ", " RAND_NOISE ")";
        }
    } else {
        switch (item) {
            case SHADER_0:
                return "0.0";
            case SHADER_1:
                return "1.0";
            case SHADER_INPUT_1:
                return "vInput1.a";
            case SHADER_INPUT_2:
                return "vInput2.a";
            case SHADER_INPUT_3:
                return "vInput3.a";
            case SHADER_INPUT_4:
                return "vInput4.a";
            case SHADER_TEXEL0:
                return "texVal0.a";
            case SHADER_TEXEL0A:
                return "texVal0.a";
            case SHADER_TEXEL1A:
                return "texVal1.a";
            case SHADER_TEXEL1:
                return "texVal1.a";
            case SHADER_COMBINED:
                return "texel.a";
            case SHADER_NOISE:
                return RAND_NOISE;
        }
    }
    return "";
}

#undef RAND_NOISE

static void append_formula(char* buf, size_t* len, uint8_t c[2][4], bool do_single, bool do_multiply, bool do_mix,
                           bool with_alpha, bool only_alpha, bool opt_alpha) {
    if (do_single) {
        append_str(buf, len, shader_item_to_str(c[only_alpha][3], with_alpha, only_alpha, opt_alpha, false));
    } else if (do_multiply) {
        append_str(buf, len, shader_item_to_str(c[only_alpha][0], with_alpha, only_alpha, opt_alpha, false));
        append_str(buf, len, " * ");
        append_str(buf, len, shader_item_to_str(c[only_alpha][2], with_alpha, only_alpha, opt_alpha, true));
    } else if (do_mix) {
        append_str(buf, len, "mix(");
        append_str(buf, len, shader_item_to_str(c[only_alpha][1], with_alpha, only_alpha, opt_alpha, false));
        append_str(buf, len, ", ");
        append_str(buf, len, shader_item_to_str(c[only_alpha][0], with_alpha, only_alpha, opt_alpha, false));
        append_str(buf, len, ", ");
        append_str(buf, len, shader_item_to_str(c[only_alpha][2], with_alpha, only_alpha, opt_alpha, true));
        append_str(buf, len, ")");
    } else {
        append_str(buf, len, "(");
        append_str(buf, len, shader_item_to_str(c[only_alpha][0], with_alpha, only_alpha, opt_alpha, false));
        append_str(buf, len, " - ");
        append_str(buf, len, shader_item_to_str(c[only_alpha][1], with_alpha, only_alpha, opt_alpha, false));
        append_str(buf, len, ") * ");
        append_str(buf, len, shader_item_to_str(c[only_alpha][2], with_alpha, only_alpha, opt_alpha, true));
        append_str(buf, len, " + ");
        append_str(buf, len, shader_item_to_str(c[only_alpha][3], with_alpha, only_alpha, opt_alpha, false));
    }
}

static GLuint compile_game_shader(GLenum kind, const char* source) {
    GLuint shader = glCreateShader(kind);
    GLint ok = 0;
    if (!shader) {
        fprintf(stderr, "Could not create a game shader.\n");
        exit(EXIT_FAILURE);
    }
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = {};
        glGetShaderInfoLog(shader, sizeof(log), NULL, log);
        fprintf(stderr, "Game %s shader compilation failed: %s\n", kind == GL_VERTEX_SHADER ? "vertex" : "fragment", log);
        exit(EXIT_FAILURE);
    }
    return shader;
}

static struct ShaderProgram* gfx_opengl_create_and_load_new_shader(uint64_t shader_id0, uint32_t shader_id1) {
    struct CCFeatures cc_features = { 0 };
    gfx_cc_get_features(shader_id0, shader_id1, &cc_features);

    char vs_buf[2048];
    char fs_buf[8192];
    size_t vs_len = 0;
    size_t fs_len = 0;
    size_t num_floats = 4;

#ifdef __ANDROID__
    const char* version = GLSL_CORE_HEADER;
#else
    const char* version = GLSL_VERSION;
#endif

    // Vertex shader
    append_line(vs_buf, &vs_len, version);
    append_line(vs_buf, &vs_len, "in vec4 aVtxPos;");
    if (cc_features.opt_lit) {
        append_line(vs_buf, &vs_len, "in vec3 aWorld;");
        append_line(vs_buf, &vs_len, "in vec3 aNormal;");
        append_line(vs_buf, &vs_len, "out vec3 vWorld;");
        append_line(vs_buf, &vs_len, "flat out vec3 vNormal;");
        num_floats += 6;
    }
    for (int i = 0; i < 2; i++) {
        if (cc_features.used_textures[i]) {
            vs_len += sprintf(vs_buf + vs_len, "in vec2 aTexCoord%d;\n", i);
            vs_len += sprintf(vs_buf + vs_len, "out vec2 vTexCoord%d;\n", i);
            num_floats += 2;
            for (int j = 0; j < 2; j++) {
                if (cc_features.clamp[i][j]) {
                    vs_len += sprintf(vs_buf + vs_len, "in float aTexClamp%s%d;\n", j == 0 ? "S" : "T", i);
                    vs_len += sprintf(vs_buf + vs_len, "out float vTexClamp%s%d;\n", j == 0 ? "S" : "T", i);
                    num_floats += 1;
                }
            }
        }
    }
    if (cc_features.opt_fog) {
        append_line(vs_buf, &vs_len, "in vec4 aFog;");
        append_line(vs_buf, &vs_len, "out vec4 vFog;");
        num_floats += 4;
    }

    if (cc_features.opt_grayscale) {
        append_line(vs_buf, &vs_len, "in vec4 aGrayscaleColor;");
        append_line(vs_buf, &vs_len, "out vec4 vGrayscaleColor;");
        num_floats += 4;
    }

    for (int i = 0; i < cc_features.num_inputs; i++) {
        vs_len += sprintf(vs_buf + vs_len, "in vec%d aInput%d;\n", cc_features.opt_alpha ? 4 : 3, i + 1);
        vs_len += sprintf(vs_buf + vs_len, "out vec%d vInput%d;\n", cc_features.opt_alpha ? 4 : 3, i + 1);
        num_floats += cc_features.opt_alpha ? 4 : 3;
    }
    append_line(vs_buf, &vs_len, "void main() {");
    for (int i = 0; i < 2; i++) {
        if (cc_features.used_textures[i]) {
            vs_len += sprintf(vs_buf + vs_len, "vTexCoord%d = aTexCoord%d;\n", i, i);
            for (int j = 0; j < 2; j++) {
                if (cc_features.clamp[i][j]) {
                    vs_len += sprintf(vs_buf + vs_len, "vTexClamp%s%d = aTexClamp%s%d;\n", j == 0 ? "S" : "T", i,
                                      j == 0 ? "S" : "T", i);
                }
            }
        }
    }
    if (cc_features.opt_fog) {
        append_line(vs_buf, &vs_len, "vFog = aFog;");
    }
    if (cc_features.opt_grayscale) {
        append_line(vs_buf, &vs_len, "vGrayscaleColor = aGrayscaleColor;");
    }
    for (int i = 0; i < cc_features.num_inputs; i++) {
        vs_len += sprintf(vs_buf + vs_len, "vInput%d = aInput%d;\n", i + 1, i + 1);
    }
    if (cc_features.opt_lit) {
        append_line(vs_buf, &vs_len, "vWorld = aWorld;");
        append_line(vs_buf, &vs_len, "vNormal = aNormal;");
    }
    append_line(vs_buf, &vs_len, "gl_Position = aVtxPos;");
    append_line(vs_buf, &vs_len, "}");

    // Fragment shader
    append_line(fs_buf, &fs_len, version);
    // append_line(fs_buf, &fs_len, "precision mediump float;");
    for (int i = 0; i < 2; i++) {
        if (cc_features.used_textures[i]) {
            fs_len += sprintf(fs_buf + fs_len, "in vec2 vTexCoord%d;\n", i);
            for (int j = 0; j < 2; j++) {
                if (cc_features.clamp[i][j]) {
                    fs_len += sprintf(fs_buf + fs_len, "in float vTexClamp%s%d;\n", j == 0 ? "S" : "T", i);
                }
            }
        }
    }
    if (cc_features.opt_fog) {
        append_line(fs_buf, &fs_len, "in vec4 vFog;");
    }
    if (cc_features.opt_grayscale) {
        append_line(fs_buf, &fs_len, "in vec4 vGrayscaleColor;");
    }
    for (int i = 0; i < cc_features.num_inputs; i++) {
        fs_len += sprintf(fs_buf + fs_len, "in vec%d vInput%d;\n", cc_features.opt_alpha ? 4 : 3, i + 1);
    }
    if (cc_features.used_textures[0]) {
        append_line(fs_buf, &fs_len, "uniform sampler2D uTex0;");
    }
    if (cc_features.used_textures[1]) {
        append_line(fs_buf, &fs_len, "uniform sampler2D uTex1;");
    }
    if (cc_features.used_masks[0]) {
        append_line(fs_buf, &fs_len, "uniform sampler2D uTexMask0;");
    }
    if (cc_features.used_masks[1]) {
        append_line(fs_buf, &fs_len, "uniform sampler2D uTexMask1;");
    }
    if (cc_features.used_blend[0]) {
        append_line(fs_buf, &fs_len, "uniform sampler2D uTexBlend0;");
    }
    if (cc_features.used_blend[1]) {
        append_line(fs_buf, &fs_len, "uniform sampler2D uTexBlend1;");
    }

    if (cc_features.opt_lit) {
        append_line(fs_buf, &fs_len, "in vec3 vWorld;");
        append_line(fs_buf, &fs_len, "flat in vec3 vNormal;");
        append_line(fs_buf, &fs_len, "uniform int uLightCount;");
        fs_len += sprintf(fs_buf + fs_len, "uniform vec4 uLightPlace[%d];\n", LIGHTS_MAX);
        fs_len += sprintf(fs_buf + fs_len, "uniform vec3 uLightColour[%d];\n", LIGHTS_MAX);
    }
    if (cc_features.opt_glow) {
        append_line(fs_buf, &fs_len, "uniform float uGlowDarkness;");
    }
    append_line(fs_buf, &fs_len, "uniform int frame_count;");
    append_line(fs_buf, &fs_len, "uniform float noise_scale;");

    append_line(fs_buf, &fs_len, "float random(in vec3 value) {");
    append_line(fs_buf, &fs_len, "    float random = dot(sin(value), vec3(12.9898, 78.233, 37.719));");
    append_line(fs_buf, &fs_len, "    return fract(sin(random) * 143758.5453);");
    append_line(fs_buf, &fs_len, "}");

    if (current_filter_mode == FILTER_THREE_POINT) {
        append_line(fs_buf, &fs_len, "#define TEX_OFFSET(off) texture(tex, texCoord - (off)/texSize)");
        append_line(fs_buf, &fs_len, "vec4 filter3point(in sampler2D tex, in vec2 texCoord, in vec2 texSize) {");
        append_line(fs_buf, &fs_len, "    vec2 offset = fract(texCoord*texSize - vec2(0.5));");
        append_line(fs_buf, &fs_len, "    offset -= step(1.0, offset.x + offset.y);");
        append_line(fs_buf, &fs_len, "    vec4 c0 = TEX_OFFSET(offset);");
        append_line(fs_buf, &fs_len, "    vec4 c1 = TEX_OFFSET(vec2(offset.x - sign(offset.x), offset.y));");
        append_line(fs_buf, &fs_len, "    vec4 c2 = TEX_OFFSET(vec2(offset.x, offset.y - sign(offset.y)));");
        append_line(fs_buf, &fs_len, "    return c0 + abs(offset.x)*(c1-c0) + abs(offset.y)*(c2-c0);");
        append_line(fs_buf, &fs_len, "}");
        append_line(fs_buf, &fs_len, "vec4 hookTexture2D(in sampler2D tex, in vec2 uv, in vec2 texSize) {");
        append_line(fs_buf, &fs_len, "    return filter3point(tex, uv, texSize);");
        append_line(fs_buf, &fs_len, "}");
    } else {
        append_line(fs_buf, &fs_len, "vec4 hookTexture2D(in sampler2D tex, in vec2 uv, in vec2 texSize) {");
        append_line(fs_buf, &fs_len, "    return texture(tex, uv);");
        append_line(fs_buf, &fs_len, "}");
    }

    append_line(fs_buf, &fs_len, "out vec4 outColor;");

    append_line(fs_buf, &fs_len, "void main() {");

    // Reference approach to color wrapping as per GLideN64
    // Return wrapped value of x in interval [low, high)
    append_line(fs_buf, &fs_len, "#define WRAP(x, low, high) mod((x)-(low), (high)-(low)) + (low)");

    for (int i = 0; i < 2; i++) {
        if (cc_features.used_textures[i]) {
            bool s = cc_features.clamp[i][0], t = cc_features.clamp[i][1];

            fs_len += sprintf(fs_buf + fs_len, "vec2 texSize%d = vec2(textureSize(uTex%d, 0));\n", i, i);

            if (!s && !t) {
                fs_len += sprintf(fs_buf + fs_len, "vec2 vTexCoordAdj%d = vTexCoord%d;\n", i, i);
            } else {
                if (s && t) {
                    fs_len += sprintf(fs_buf + fs_len,
                                      "vec2 vTexCoordAdj%d = clamp(vTexCoord%d, 0.5 / texSize%d, "
                                      "vec2(vTexClampS%d, vTexClampT%d));\n",
                                      i, i, i, i, i);
                } else if (s) {
                    fs_len += sprintf(fs_buf + fs_len,
                                      "vec2 vTexCoordAdj%d = vec2(clamp(vTexCoord%d.s, 0.5 / "
                                      "texSize%d.s, vTexClampS%d), vTexCoord%d.t);\n",
                                      i, i, i, i, i);
                } else {
                    fs_len += sprintf(fs_buf + fs_len,
                                      "vec2 vTexCoordAdj%d = vec2(vTexCoord%d.s, clamp(vTexCoord%d.t, "
                                      "0.5 / texSize%d.t, vTexClampT%d));\n",
                                      i, i, i, i, i);
                }
            }

            fs_len += sprintf(fs_buf + fs_len, "vec4 texVal%d = hookTexture2D(uTex%d, vTexCoordAdj%d, texSize%d);\n", i,
                              i, i, i);
            if (cc_features.used_masks[i]) {
                fs_len += sprintf(fs_buf + fs_len, "vec2 maskSize%d = vec2(textureSize(uTexMask%d, 0));\n", i, i);

                fs_len +=
                    sprintf(fs_buf + fs_len,
                            "vec4 maskVal%d = hookTexture2D(uTexMask%d, vTexCoordAdj%d, maskSize%d);\n", i, i, i, i);
                if (cc_features.used_blend[i]) {
                    fs_len += sprintf(fs_buf + fs_len,
                                      "vec4 blendVal%d = hookTexture2D(uTexBlend%d, vTexCoordAdj%d, texSize%d);\n", i,
                                      i, i, i);
                } else {
                    fs_len += sprintf(fs_buf + fs_len, "vec4 blendVal%d = vec4(0, 0, 0, 0);\n", i);
                }

                fs_len += sprintf(fs_buf + fs_len, "texVal%d = mix(texVal%d, blendVal%d, maskVal%d.a);\n", i, i, i, i);
            }
        }
    }

    append_line(fs_buf, &fs_len, cc_features.opt_alpha ? "vec4 texel;" : "vec3 texel;");
    for (int c = 0; c < (cc_features.opt_2cyc ? 2 : 1); c++) {
        append_str(fs_buf, &fs_len, "texel = ");
        if (!cc_features.color_alpha_same[c] && cc_features.opt_alpha) {
            append_str(fs_buf, &fs_len, "vec4(");
            append_formula(fs_buf, &fs_len, cc_features.c[c], cc_features.do_single[c][0],
                           cc_features.do_multiply[c][0], cc_features.do_mix[c][0], false, false, true);
            append_str(fs_buf, &fs_len, ", ");
            append_formula(fs_buf, &fs_len, cc_features.c[c], cc_features.do_single[c][1],
                           cc_features.do_multiply[c][1], cc_features.do_mix[c][1], true, true, true);
            append_str(fs_buf, &fs_len, ")");
        } else {
            append_formula(fs_buf, &fs_len, cc_features.c[c], cc_features.do_single[c][0],
                           cc_features.do_multiply[c][0], cc_features.do_mix[c][0], cc_features.opt_alpha, false,
                           cc_features.opt_alpha);
        }
        append_line(fs_buf, &fs_len, ";");

        if (c == 0) {
            append_str(fs_buf, &fs_len, "texel = WRAP(texel, -1.01, 1.01);");
        }
    }

    append_str(fs_buf, &fs_len, "texel = WRAP(texel, -0.51, 1.51);");
    append_str(fs_buf, &fs_len, "texel = clamp(texel, 0.0, 1.0);");
    if (cc_features.opt_lit) {
        append_line(fs_buf, &fs_len, "if (uLightCount > 0) {");
        append_line(fs_buf, &fs_len, "vec3 glow = vec3(0.0);");
        fs_len += sprintf(fs_buf + fs_len, "for (int i = 0; i < %d; i++) {\n", LIGHTS_MAX);
        append_line(fs_buf, &fs_len, "if (i >= uLightCount) break;");
        append_line(fs_buf, &fs_len, "vec3 away = uLightPlace[i].xyz - vWorld;");
        append_line(fs_buf, &fs_len, "float close = max(1.0 - length(away) / uLightPlace[i].w, 0.0);");
        fs_len += sprintf(fs_buf + fs_len, "float turned = clamp(dot(vNormal, normalize(away)) * %f + %f, 0.0, 1.0);\n",
                          1.0f - LIGHT_WRAP, LIGHT_WRAP);
        append_line(fs_buf, &fs_len, "glow += uLightColour[i] * (close * close * turned);");
        append_line(fs_buf, &fs_len, "}");
        append_line(fs_buf, &fs_len, "texel.rgb += texVal0.rgb * glow;");
        append_line(fs_buf, &fs_len, "}");
    }
    // TODO discard if alpha is 0?
    if (cc_features.opt_fog) {
        if (cc_features.opt_alpha) {
            append_line(fs_buf, &fs_len, "texel = vec4(mix(texel.rgb, vFog.rgb, vFog.a), texel.a);");
        } else {
            append_line(fs_buf, &fs_len, "texel = mix(texel, vFog.rgb, vFog.a);");
        }
    }
    if (cc_features.opt_glow) {
        if (shader_id1 & SHADER_OPT_EYE_MASK) {
            append_line(fs_buf, &fs_len, "vec3 eye = vec3(min(texVal0.r, texVal1.r), max(texVal0.gb, texVal1.gb));");
        } else {
            append_line(fs_buf, &fs_len, "vec3 eye = texVal0.rgb;");
        }
        fs_len += sprintf(fs_buf + fs_len,
                          "float glowing = smoothstep(%f, %f, eye.r) * (1.0 - smoothstep(%f, %f, max(eye.g, eye.b)));\n",
                          GLOW_RED_LEAST, GLOW_RED_FULL, GLOW_OTHER_FULL, GLOW_OTHER_LEAST);
        fs_len += sprintf(fs_buf + fs_len, "vec3 glowColour = min(texVal0.rgb * %f + vec3(0.0, %f, %f), 1.0);\n",
                          GLOW_BOOST, GLOW_CORE_GREEN, GLOW_CORE_BLUE);
        if (cc_features.opt_fog) {
            fs_len += sprintf(fs_buf + fs_len, "glowColour = mix(glowColour, vFog.rgb, vFog.a * %f);\n", GLOW_FOGGED);
        }
        append_line(fs_buf, &fs_len, "texel.rgb = mix(texel.rgb, glowColour, glowing * uGlowDarkness);");
    }

    if (cc_features.opt_texture_edge && cc_features.opt_alpha) {
        append_line(fs_buf, &fs_len, "if (texel.a > 0.19) texel.a = 1.0; else discard;");
    }

    if (cc_features.opt_alpha && cc_features.opt_noise) {
        append_line(fs_buf, &fs_len,
                    "texel.a *= floor(clamp(random(vec3(floor(gl_FragCoord.xy * noise_scale), float(frame_count))) + "
                    "texel.a, 0.0, 1.0));");
    }

    if (cc_features.opt_grayscale) {
        append_line(fs_buf, &fs_len, "float intensity = (texel.r + texel.g + texel.b) / 3.0;");
        append_line(fs_buf, &fs_len, "texel.rgb = vGrayscaleColor.rgb * mix(0.5, 1.0, sqrt(intensity));");
        if (cc_features.opt_alpha) {
            append_line(fs_buf, &fs_len, "texel.a *= vGrayscaleColor.a;");
        }
    }

    if (cc_features.opt_alpha) {
        if (cc_features.opt_alpha_threshold) {
            append_line(fs_buf, &fs_len, "if (texel.a < 8.0 / 256.0) discard;");
        }
        if (cc_features.opt_invisible) {
            append_line(fs_buf, &fs_len, "texel.a = 0.0;");
        }
        append_line(fs_buf, &fs_len, "outColor = texel;");
    } else {
        append_line(fs_buf, &fs_len, "outColor = vec4(texel, 1.0);");
    }
    append_line(fs_buf, &fs_len, "}");

    vs_buf[vs_len] = '\0';
    fs_buf[fs_len] = '\0';

    GLuint vertex_shader = compile_game_shader(GL_VERTEX_SHADER, vs_buf);
    GLuint fragment_shader = compile_game_shader(GL_FRAGMENT_SHADER, fs_buf);
    GLuint shader_program = glCreateProgram();
    if (!shader_program) {
        fprintf(stderr, "Could not create a game shader program.\n");
        exit(EXIT_FAILURE);
    }
    glAttachShader(shader_program, vertex_shader);
    glAttachShader(shader_program, fragment_shader);
    glLinkProgram(shader_program);
    glDetachShader(shader_program, vertex_shader);
    glDetachShader(shader_program, fragment_shader);
    glDeleteShader(vertex_shader);
    glDeleteShader(fragment_shader);

    GLint linked = 0;
    glGetProgramiv(shader_program, GL_LINK_STATUS, &linked);
    if (!linked) {
        char log[1024] = {};
        glGetProgramInfoLog(shader_program, sizeof(log), NULL, log);
        fprintf(stderr, "Game shader link failed: %s\n", log);
        glDeleteProgram(shader_program);
        exit(EXIT_FAILURE);
    }

    size_t cnt = 0;

    struct ShaderProgram* prg = &shader_program_pool[make_pair(shader_id0, shader_id1)];
    prg->attrib_locations[cnt] = glGetAttribLocation(shader_program, "aVtxPos");
    prg->attrib_sizes[cnt] = 4;
    ++cnt;
    if (cc_features.opt_lit) {
        prg->attrib_locations[cnt] = glGetAttribLocation(shader_program, "aWorld");
        prg->attrib_sizes[cnt] = 3;
        ++cnt;
        prg->attrib_locations[cnt] = glGetAttribLocation(shader_program, "aNormal");
        prg->attrib_sizes[cnt] = 3;
        ++cnt;
    }

    for (int i = 0; i < 2; i++) {
        if (cc_features.used_textures[i]) {
            char name[32];
            sprintf(name, "aTexCoord%d", i);
            prg->attrib_locations[cnt] = glGetAttribLocation(shader_program, name);
            prg->attrib_sizes[cnt] = 2;
            ++cnt;

            for (int j = 0; j < 2; j++) {
                if (cc_features.clamp[i][j]) {
                    sprintf(name, "aTexClamp%s%d", j == 0 ? "S" : "T", i);
                    prg->attrib_locations[cnt] = glGetAttribLocation(shader_program, name);
                    prg->attrib_sizes[cnt] = 1;
                    ++cnt;
                }
            }
        }
    }

    if (cc_features.opt_fog) {
        prg->attrib_locations[cnt] = glGetAttribLocation(shader_program, "aFog");
        prg->attrib_sizes[cnt] = 4;
        ++cnt;
    }

    if (cc_features.opt_grayscale) {
        prg->attrib_locations[cnt] = glGetAttribLocation(shader_program, "aGrayscaleColor");
        prg->attrib_sizes[cnt] = 4;
        ++cnt;
    }

    for (int i = 0; i < cc_features.num_inputs; i++) {
        char name[16];
        sprintf(name, "aInput%d", i + 1);
        prg->attrib_locations[cnt] = glGetAttribLocation(shader_program, name);
        prg->attrib_sizes[cnt] = cc_features.opt_alpha ? 4 : 3;
        ++cnt;
    }

    prg->opengl_program_id = shader_program;
    prg->num_inputs = cc_features.num_inputs;
    prg->used_textures[0] = cc_features.used_textures[0];
    prg->used_textures[1] = cc_features.used_textures[1];
    prg->used_textures[2] = cc_features.used_masks[0];
    prg->used_textures[3] = cc_features.used_masks[1];
    prg->used_textures[4] = cc_features.used_blend[0];
    prg->used_textures[5] = cc_features.used_blend[1];
    prg->num_floats = num_floats;
    prg->num_attribs = cnt;

    glUseProgram(shader_program);

    if (cc_features.used_textures[0]) {
        GLint sampler_location = glGetUniformLocation(shader_program, "uTex0");
        glUniform1i(sampler_location, 0);
    }
    if (cc_features.used_textures[1]) {
        GLint sampler_location = glGetUniformLocation(shader_program, "uTex1");
        glUniform1i(sampler_location, 1);
    }
    if (cc_features.used_masks[0]) {
        GLint sampler_location = glGetUniformLocation(shader_program, "uTexMask0");
        glUniform1i(sampler_location, 2);
    }
    if (cc_features.used_masks[1]) {
        GLint sampler_location = glGetUniformLocation(shader_program, "uTexMask1");
        glUniform1i(sampler_location, 3);
    }
    if (cc_features.used_blend[0]) {
        GLint sampler_location = glGetUniformLocation(shader_program, "uTexBlend0");
        glUniform1i(sampler_location, 4);
    }
    if (cc_features.used_blend[1]) {
        GLint sampler_location = glGetUniformLocation(shader_program, "uTexBlend1");
        glUniform1i(sampler_location, 5);
    }

    prg->frame_count_location = glGetUniformLocation(shader_program, "frame_count");
    prg->noise_scale_location = glGetUniformLocation(shader_program, "noise_scale");
    prg->light_count_location = glGetUniformLocation(shader_program, "uLightCount");
    prg->light_place_location = glGetUniformLocation(shader_program, "uLightPlace");
    prg->light_colour_location = glGetUniformLocation(shader_program, "uLightColour");
    prg->glow_darkness_location = glGetUniformLocation(shader_program, "uGlowDarkness");

    gfx_opengl_load_shader(prg);

    return prg;
}

static struct ShaderProgram* gfx_opengl_lookup_shader(uint64_t shader_id0, uint32_t shader_id1) {
    auto it = shader_program_pool.find(make_pair(shader_id0, shader_id1));
    return it == shader_program_pool.end() ? nullptr : &it->second;
}

static void gfx_opengl_shader_get_info(struct ShaderProgram* prg, uint8_t* num_inputs, bool used_textures[2]) {
    *num_inputs = prg->num_inputs;
    used_textures[0] = prg->used_textures[0];
    used_textures[1] = prg->used_textures[1];
}

static GLuint gfx_opengl_new_texture(void) {
    GLuint ret;
    glGenTextures(1, &ret);
    return ret;
}

static void gfx_opengl_delete_texture(uint32_t texID) {
    glDeleteTextures(1, &texID);
}

static void gfx_opengl_select_texture(int tile, GLuint texture_id) {
    glActiveTexture(GL_TEXTURE0 + tile);
    glBindTexture(GL_TEXTURE_2D, texture_id);
}

static bool gfx_opengl_upload_texture(const uint8_t* rgba32_buf, uint32_t width, uint32_t height) {
    // A previous optional pass can fail without invalidating the incoming texture.
    while (GLenum previous = glGetError()) {
        fprintf(stderr, "OpenGL: error 0x%x before texture upload\n", previous);
    }
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba32_buf);
    GLenum error = glGetError();
    if (error != GL_NO_ERROR) {
        fprintf(stderr, "OpenGL: texture upload (%u x %u) failed, error 0x%x\n", width, height, error);
        return false;
    }
    return true;
}

static uint32_t gfx_cm_to_opengl(uint32_t val) {
    switch (val) {
        case G_TX_NOMIRROR | G_TX_CLAMP:
            return GL_CLAMP_TO_EDGE;
        case G_TX_MIRROR | G_TX_WRAP:
            return GL_MIRRORED_REPEAT;
        case G_TX_MIRROR | G_TX_CLAMP:
            return gl_mirror_clamp;
        case G_TX_NOMIRROR | G_TX_WRAP:
            return GL_REPEAT;
    }
    return 0;
}

static void gfx_opengl_set_sampler_parameters(int tile, bool linear_filter, uint32_t cms, uint32_t cmt) {
    // gfx_pc chooses linear per texture, under FILTER_NONE only for G_FILTERED_EXT and texgen
    // reflections, and three-point filters in the shader
    const GLint filter = linear_filter && (current_filter_mode != FILTER_THREE_POINT) ? GL_LINEAR : GL_NEAREST;
    glActiveTexture(GL_TEXTURE0 + tile);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, gfx_cm_to_opengl(cms));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, gfx_cm_to_opengl(cmt));
}

static void gfx_opengl_set_depth_test_and_mask(DepthCompare compare, bool z_upd) {
    current_depth_test = compare != DEPTH_OFF || z_upd;
    if (current_depth_test) {
        glEnable(GL_DEPTH_TEST);
        glDepthMask(z_upd ? GL_TRUE : GL_FALSE);

        static const GLenum tests[] = { GL_ALWAYS, GL_LEQUAL, GL_LESS };
        glDepthFunc(tests[compare]);

        current_depth_mask = z_upd;
    } else {
        glDisable(GL_DEPTH_TEST);
    }
}

static void gfx_opengl_set_depth_range(float znear, float zfar) {
#ifdef __ANDROID__
    glDepthRangef(znear, zfar);
#else
    glDepthRange(znear, zfar);
#endif
}

static void gfx_opengl_set_zmode_decal(bool zmode_decal) {
    if (zmode_decal) {
        glPolygonOffset(-2, -2);
        glEnable(GL_POLYGON_OFFSET_FILL);
    } else {
        glPolygonOffset(0, 0);
        glDisable(GL_POLYGON_OFFSET_FILL);
    }
}

static void gfx_opengl_set_viewport(int x, int y, int width, int height) {
    glViewport(x, y, width, height);
}

static void gfx_opengl_set_scissor(int x, int y, int width, int height) {
    glScissor(x, y, width, height);
}

static void gfx_opengl_set_use_alpha(bool use_alpha, bool modulate) {
    current_blend = use_alpha;
    if (use_alpha) {
        glEnable(GL_BLEND);
    } else {
        glDisable(GL_BLEND);
    }
    if (modulate) {
        glBlendFunc(GL_DST_COLOR, GL_ZERO);
    } else {
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
}

static void gfx_opengl_set_glow_darkness(float darkness) {
    current_glow_darkness = darkness;
    glUniform1f(current_program->glow_darkness_location, darkness);
}

static void gfx_opengl_set_edge_fill(bool edge_fill) {
    current_edge_fill = edge_fill;
}

static void gfx_opengl_draw_triangles(float buf_vbo[], size_t buf_vbo_len, size_t buf_vbo_num_tris) {
    // printf("flushing %d tris\n", buf_vbo_num_tris);
    glBufferData(GL_ARRAY_BUFFER, sizeof(float) * buf_vbo_len, buf_vbo, GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, 3 * buf_vbo_num_tris);

    if (current_edge_fill) {
#ifndef __APPLE__
        // Core contexts on macOS reject any width but the default of 1.
        glLineWidth(EDGE_FILL_WIDTH * gfx_current_dimensions.height / EDGE_FILL_WIDTH_HEIGHT);
#endif
#ifdef __ANDROID__
        // ES lacks polygon line mode. Keep each triangle's outline separate.
        for (size_t tri = 0; tri < buf_vbo_num_tris; ++tri)
            glDrawArrays(GL_LINE_LOOP, tri * 3, 3);
#else
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        glDrawArrays(GL_TRIANGLES, 0, 3 * buf_vbo_num_tris);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
#endif
    }
}

#ifndef __ANDROID__
typedef void (APIENTRY *DEBUGPROC)(GLenum source,
    GLenum type,
    GLuint id,
    GLenum severity,
    GLsizei length,
    const GLchar *message,
    const void *userParam);

static void APIENTRY gl_debug(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, const GLchar *msg, const void *p) {
    fprintf(stderr, "GL [%u] %s\n", id, msg);
}

static void gfx_opengl_enable_debug(void) {
    if (GLAD_GL_KHR_debug) {
        glEnable(GL_DEBUG_OUTPUT);
    }
    if (glDebugMessageControl != NULL) {
        // enable everything except some specific spam messages
        const GLuint disable[] = {
            0x20061, /* "Framebuffer detailed info" */
            0x20071  /* "Buffer detailed info" */
        };
        glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DONT_CARE, 0, NULL, GL_TRUE);
        glDebugMessageControl(GL_DEBUG_SOURCE_API, GL_DEBUG_TYPE_OTHER, GL_DONT_CARE, 2, disable, GL_FALSE);
    }
    if (glDebugMessageCallback != NULL) {
        glDebugMessageCallback(gl_debug, NULL);
    }
}

static bool gfx_opengl_supports_framebuffers(void) {
    return glGenFramebuffers && glBindFramebuffer && glCheckFramebufferStatus && glFramebufferTexture2D &&
           glGenRenderbuffers && glBindRenderbuffer && glRenderbufferStorage && glFramebufferRenderbuffer &&
           glBlitFramebuffer && glRenderbufferStorageMultisample;
}
#endif

static void gfx_opengl_log_info(void) {
    const char *version = (const char *)glGetString(GL_VERSION);
    const char *vendor = (const char *)glGetString(GL_VENDOR);
    const char *renderer = (const char *)glGetString(GL_RENDERER);
    const char *glsl_version = (const char *)glGetString(GL_SHADING_LANGUAGE_VERSION);
    printf("GL: %s (%s), %s, GLSL %s\n", renderer ? renderer : "?", vendor ? vendor : "?",
           version ? version : "?", glsl_version ? glsl_version : "?");
#ifndef __ANDROID__
    printf("GL: framebuffer support: %s\n", gfx_opengl_supports_framebuffers() ? "yes" : "no");
#endif
}

#ifndef __ANDROID__
static void *gl_load_proc(const char *name) {
    void *ret = SDL_GL_GetProcAddress(name);
    if (ret) {
        return ret;
    }

    // try with postfixes
    static const char *post[] = { "ARB", "EXT" };
    char tmp[256] = { 0 };
    for (size_t i = 0; i < sizeof(post) / sizeof(*post); ++i) {
        snprintf(tmp, sizeof(tmp), "%s%s", name, post[i]);
        ret = SDL_GL_GetProcAddress(tmp);
        if (ret) {
            return ret;
        }
    }


    return NULL;
}
#endif

static void gfx_opengl_init(void) {
#ifdef __ANDROID__
    gfx_opengl_log_info();
    GLint major = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &major);
    if (major < 3) {
        fprintf(stderr, "Need OpenGL ES 3.0.\n");
        exit(EXIT_FAILURE);
    }
    gl_core_profile = true;
#else
    // GLAD uses both functions internally while enumerating GL 3 extensions.
    if (!gl_load_proc("glGetIntegerv") || !gl_load_proc("glGetStringi") || !gladLoadGLLoader(gl_load_proc) ||
        !glGetString || !glEnable) {
        fprintf(stderr, "Could not load OpenGL 3.0: %s\n", SDL_GetError());
        exit(EXIT_FAILURE);
    }

    // The game uses textureSize. Core contexts on macOS need GLSL 1.50.
    const char* glsl = (const char*)glGetString(GL_SHADING_LANGUAGE_VERSION);
    int major = 0, minor = 0;
    if (!GLAD_GL_VERSION_3_0 || !glsl || sscanf(glsl, "%d.%d", &major, &minor) != 2 ||
        major < 1 || (major == 1 && minor < (GLAD_GL_VERSION_3_2 ? 50 : 30))) {
        fprintf(stderr, "Need desktop OpenGL 3.0 with GLSL 1.30 (1.50 for GL 3.2+). Got GL %d.%d, GLSL %s.\n",
                GLVersion.major, GLVersion.minor, glsl ? glsl : "unknown");
        exit(EXIT_FAILURE);
    }

    if (GLAD_GL_VERSION_3_2) {
        GLint profile = 0;
        glGetIntegerv(GL_CONTEXT_PROFILE_MASK, &profile);
        if (!(profile & (GL_CONTEXT_CORE_PROFILE_BIT | GL_CONTEXT_COMPATIBILITY_PROFILE_BIT))) {
            fprintf(stderr, "Could not determine the OpenGL context profile.\n");
            exit(EXIT_FAILURE);
        }
        gl_core_profile = (profile & GL_CONTEXT_CORE_PROFILE_BIT) != 0;
    }

    if (!glGenBuffers || !glBindBuffer || (gl_core_profile && (!glGenVertexArrays || !glBindVertexArray))) {
        fprintf(stderr, "Could not load OpenGL vertex buffer functions.\n");
        exit(EXIT_FAILURE);
    }

#if defined(_DEBUG)
    gfx_opengl_enable_debug();
#endif
    gfx_opengl_log_info();

    if (!gfx_opengl_supports_framebuffers()) {
        printf("GL: framebuffer functions unavailable, framebuffer effects disabled");
        gfx_framebuffers_enabled = false;
    }

    if ((GLVersion.major < 4 || GLVersion.minor < 4) && !GLAD_GL_ARB_texture_mirror_clamp_to_edge) {
        // GL_MIRROR_CLAMP_TO_EDGE unsupported
        gl_mirror_clamp = GL_MIRRORED_REPEAT;
    }
#endif

    glGenBuffers(1, &opengl_vbo);
    if (!opengl_vbo) {
        fprintf(stderr, "Could not create the OpenGL vertex buffer.\n");
        exit(EXIT_FAILURE);
    }
    glBindBuffer(GL_ARRAY_BUFFER, opengl_vbo);

    if (gl_core_profile) {
        glGenVertexArrays(1, &opengl_vao);
        if (!opengl_vao) {
            fprintf(stderr, "Could not create the OpenGL vertex array.\n");
            exit(EXIT_FAILURE);
        }
        glBindVertexArray(opengl_vao);
    }

#ifndef __ANDROID__
    // depth clamp is core from 3.2, where macOS does not list the extension
    if (GLAD_GL_ARB_depth_clamp || GLAD_GL_VERSION_3_2) {
        glEnable(GL_DEPTH_CLAMP);
    }
#endif
    glDepthFunc(GL_LEQUAL);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    framebuffers.resize(1); // for the default screen buffer
}

static void gfx_opengl_start_frame(void) {
    frame_count++;
    double seconds = SDL_GetTicks() / 1000.0;

    warp_phase = (float)fmod(seconds * WARP_RADIANS_PER_SECOND, WARP_TURNS * TAU);
    frame_light_count = lights_get_shown(frame_light_place, frame_light_colour);
}

static void gfx_opengl_end_frame(void) {
    glFlush();
}

static int gfx_opengl_create_framebuffer() {
    size_t i = framebuffers.size();
    framebuffers.resize(i + 1);

    GLuint clrbuf = 0;
    glGenTextures(1, &clrbuf);
    glBindTexture(GL_TEXTURE_2D, clrbuf);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, 1, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
    framebuffers[i].clrbuf = clrbuf;

    if (!gfx_framebuffers_enabled) {
        return i;
    }

    GLuint clrbuf_msaa = 0;
    glGenRenderbuffers(1, &clrbuf_msaa);
    framebuffers[i].clrbuf_msaa = clrbuf_msaa;

    GLuint rbo = 0;
    glGenRenderbuffers(1, &rbo);
    glBindRenderbuffer(GL_RENDERBUFFER, rbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, 1, 1);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    framebuffers[i].rbo = rbo;

    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    framebuffers[i].fbo = fbo;

    return i;
}

static GLint allocate_msaa_buffer(GLuint buffer, GLenum format, GLint samples, GLsizei width, GLsizei height) {
    glBindRenderbuffer(GL_RENDERBUFFER, buffer);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, format, width, height);

    // Failed storage can leave a complete framebuffer with the old extent.
    GLint w = 0, h = 0, actual = 0;
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_WIDTH, &w);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_HEIGHT, &h);
    glGetRenderbufferParameteriv(GL_RENDERBUFFER, GL_RENDERBUFFER_SAMPLES, &actual);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    return w == width && h == height && actual >= samples ? actual : 0;
}

static uint32_t allocate_framebuffer_storage(const Framebuffer& fb) {
    GLint actual = 1;
    if (fb.requested_samples > 1) {
        GLint limit = 0;
        glGetIntegerv(GL_MAX_SAMPLES, &limit);
        if (limit <= 1 || !fb.clrbuf_msaa || !GL_PROC_AVAILABLE(glGetRenderbufferParameteriv)) {
            return 0;
        }
        GLint samples = min(fb.requested_samples, (uint32_t)limit);
        actual = allocate_msaa_buffer(fb.clrbuf_msaa, GL_RGB8, samples, fb.width, fb.height);
        if (!actual || actual > limit) {
            return 0;
        }
        if (fb.has_depth_buffer &&
            allocate_msaa_buffer(fb.rbo, GL_DEPTH24_STENCIL8, samples, fb.width, fb.height) != actual) {
            return 0;
        }
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, fb.clrbuf_msaa);
    } else {
        if (!fb.clrbuf) {
            return 0;
        }
        GLint bound;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
        glBindTexture(GL_TEXTURE_2D, fb.clrbuf);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, fb.width, fb.height, 0, GL_RGB, GL_UNSIGNED_BYTE, NULL);
        glBindTexture(GL_TEXTURE_2D, bound);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fb.clrbuf, 0);
        if (fb.has_depth_buffer) {
            glBindRenderbuffer(GL_RENDERBUFFER, fb.rbo);
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, fb.width, fb.height);
            glBindRenderbuffer(GL_RENDERBUFFER, 0);
        }
    }
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER,
                              fb.has_depth_buffer ? fb.rbo : 0);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE ? actual : 0;
}

static uint32_t gfx_opengl_update_framebuffer_parameters(int fb_id, uint32_t width, uint32_t height,
                                                        uint32_t requested_samples, bool opengl_invert_y,
                                                        bool render_target, bool has_depth_buffer,
                                                        bool can_extract_depth) {
    Framebuffer& fb = framebuffers[fb_id];

    width = max(width, 1U);
    height = max(height, 1U);
    fb.invert_y = opengl_invert_y;

    // Cache the decision for this request, including failure and driver sample rounding.
    if (fb.width == width && fb.height == height && fb.requested_samples == requested_samples &&
        fb.has_depth_buffer == has_depth_buffer) {
        return fb.msaa_level;
    }
    fb.width = width;
    fb.height = height;
    fb.has_depth_buffer = has_depth_buffer;
    fb.requested_samples = requested_samples;
    fb.msaa_level = 0;

    if (fb_id == 0) {
        fb.msaa_level = 1;
    } else if (gfx_framebuffers_enabled && fb.fbo && (!has_depth_buffer || fb.rbo) &&
               GL_PROC_AVAILABLE(glCheckFramebufferStatus) && GL_PROC_AVAILABLE(glGetError)) {
        // A failed resize can leave both attachments complete at the previous sample count.
        while (glGetError() != GL_NO_ERROR) {
        }
        glBindFramebuffer(GL_FRAMEBUFFER, fb.fbo);
        uint32_t actual = allocate_framebuffer_storage(fb);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffers[current_framebuffer].fbo);
        if (glGetError() == GL_NO_ERROR) {
            fb.msaa_level = actual;
        }
    }
    return fb.msaa_level;
}

bool gfx_opengl_start_draw_to_framebuffer(int fb_id, float noise_scale) {
    if (noise_scale != 0.0f) {
        current_noise_scale = 1.0f / noise_scale;
    }
    if (gfx_framebuffers_enabled && fb_id < (int)framebuffers.size() && framebuffers[fb_id].msaa_level) {
        Framebuffer& fb = framebuffers[fb_id];
        glBindFramebuffer(GL_FRAMEBUFFER, fb.fbo);
        current_framebuffer = fb_id;
        return true;
    } else {
        return false;
    }
}

void gfx_opengl_clear_framebuffer() {
    glDisable(GL_SCISSOR_TEST);
    glDepthMask(GL_TRUE);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDepthMask(current_depth_mask ? GL_TRUE : GL_FALSE);
    glEnable(GL_SCISSOR_TEST);
}

static void gfx_opengl_clear_depth(void) {
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDepthMask(current_depth_mask ? GL_TRUE : GL_FALSE);
}

void gfx_opengl_resolve_msaa_color_buffer(int fb_id_target, int fb_id_source) {
    if (!gfx_framebuffers_enabled) {
        return;
    }

    Framebuffer& fb_dst = framebuffers[fb_id_target];
    Framebuffer& fb_src = framebuffers[fb_id_source];
    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb_dst.fbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fb_src.fbo);
    glBlitFramebuffer(0, 0, fb_src.width, fb_src.height, 0, 0, fb_dst.width, fb_dst.height, GL_COLOR_BUFFER_BIT,
                      GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffers[current_framebuffer].fbo);
    glEnable(GL_SCISSOR_TEST);
}

void gfx_opengl_select_texture_fb(int fb_id) {
    // glDisable(GL_DEPTH_TEST);
    glActiveTexture(GL_TEXTURE0 + 0);
    glBindTexture(GL_TEXTURE_2D, framebuffers[fb_id].clrbuf);
}

void gfx_opengl_copy_framebuffer(int fb_dst, int fb_src, int left, int top, bool flip_y, bool use_back) {
    if (!gfx_framebuffers_enabled || fb_dst >= (int)framebuffers.size() || fb_src >= (int)framebuffers.size()) {
        return;
    }

    const Framebuffer& src = framebuffers[fb_src];
    const Framebuffer& dst = framebuffers[fb_dst];

    int srcX0, srcY0, srcX1, srcY1;
    int dstX0, dstY0, dstX1, dstY1;

    dstX0 = dstY0 = 0;
    dstX1 = dst.width;
    dstY1 = dst.height;

    if (left >= 0 && top >= 0) {
        // unscaled rect copy
        srcX0 = left;
        srcY0 = top;
        srcX1 = left + dst.width;
        srcY1 = top + dst.height;
    } else {
        // scaled full copy
        srcX0 = 0;
        srcY0 = 0;
        srcX1 = src.width;
        srcY1 = src.height;
    }

    glDisable(GL_SCISSOR_TEST);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, src.fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dst.fbo);

    if (flip_y) {
        // flip the dst rect to mirror the image vertically
        std::swap(dstY0, dstY1);
    }

    if (fb_src == 0) {
#ifdef __ANDROID__
        glReadBuffer(GL_BACK);
#else
        glReadBuffer(use_back ? GL_BACK : GL_FRONT);
#endif
    } else {
        glReadBuffer(GL_COLOR_ATTACHMENT0);
    }

    glBlitFramebuffer(srcX0, srcY0, srcX1, srcY1, dstX0, dstY0, dstX1, dstY1, GL_COLOR_BUFFER_BIT, GL_NEAREST);

    glBindFramebuffer(GL_FRAMEBUFFER, framebuffers[current_framebuffer].fbo);

#ifdef __ANDROID__
    glReadBuffer(current_framebuffer ? GL_COLOR_ATTACHMENT0 : GL_BACK);
#else
    glReadBuffer(GL_BACK);
#endif

    glEnable(GL_SCISSOR_TEST);
}

#define SCREEN_VERTEX_BODY "void main() { vPlace = aPlace; gl_Position = vec4((aPlace * 2.0) - 1.0, 0.0, 1.0); }\n"

static const char* screen_vertex_source(void) {
    return gl_core_profile ? GLSL_CORE_HEADER "in vec2 aPlace;\nout vec2 vPlace;\n" SCREEN_VERTEX_BODY
                           : "#version 110\nattribute vec2 aPlace;\nvarying vec2 vPlace;\n" SCREEN_VERTEX_BODY;
}

static GLuint compile_screen_shader(const char* name, GLenum kind, const char* source) {
    GLuint shader = glCreateShader(kind);
    if (!shader) {
        printf("GL: could not create the %s shader\n", name);
        return 0;
    }

    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512] = {};
        glGetShaderInfoLog(shader, sizeof(log), NULL, log);
        printf("GL: the %s shader did not compile: %s\n", name, log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

static GLuint link_screen_program(const char* name, const char* source, GLint& position) {
    GLuint program = glCreateProgram();
    if (!program) {
        printf("GL: could not create the %s program\n", name);
        return 0;
    }

    // Warp and gamma retry program allocation, but a broken shader disables the pass.
    position = -1;
    GLuint vertex = compile_screen_shader(name, GL_VERTEX_SHADER, screen_vertex_source());
    GLuint fragment = vertex ? compile_screen_shader(name, GL_FRAGMENT_SHADER, source) : 0;
    if (fragment) {
        glAttachShader(program, vertex);
        glAttachShader(program, fragment);
        glLinkProgram(program);
        glDetachShader(program, vertex);
        glDetachShader(program, fragment);
        glDeleteShader(fragment);
        GLint linked = 0;
        glGetProgramiv(program, GL_LINK_STATUS, &linked);
        if (linked) {
            position = glGetAttribLocation(program, "aPlace");
        } else {
            char log[512] = {};
            glGetProgramInfoLog(program, sizeof(log), NULL, log);
            printf("GL: the %s shader did not link: %s\n", name, log);
        }
    }
    if (vertex) {
        glDeleteShader(vertex);
    }
    if (position < 0) {
        glDeleteProgram(program);
        return 0;
    }
    return program;
}

static GLuint screen_vbo, screen_vao;

static bool screen_quad_ready(void) {
    static const float corners[] = { 0, 0, 1, 0, 1, 1, 0, 0, 1, 1, 0, 1 };

    if (!screen_vao) {
        glGenVertexArrays(1, &screen_vao);
        if (!screen_vao) {
            return false;
        }
    }
    if (!screen_vbo) {
        glGenBuffers(1, &screen_vbo);
        if (!screen_vbo) {
            return false;
        }
        glBindBuffer(GL_ARRAY_BUFFER, screen_vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
        GLint size = 0;
        glGetBufferParameteriv(GL_ARRAY_BUFFER, GL_BUFFER_SIZE, &size);
        if (size != sizeof(corners)) {
            glDeleteBuffers(1, &screen_vbo);
            screen_vbo = 0;
            return false;
        }
    }
    return true;
}

static void draw_screen_quad(GLint position) {
    glBindVertexArray(screen_vao);
    glBindBuffer(GL_ARRAY_BUFFER, screen_vbo);
    glEnableVertexAttribArray(position);
    glVertexAttribPointer(position, 2, GL_FLOAT, GL_FALSE, 0, NULL);
    glDrawArrays(GL_TRIANGLES, 0, 6);
}

struct ScreenTarget {
    GLuint texture, fbo;
    uint32_t width, height;
};

// Check the allocation as well as completeness: a failed resize can leave the old image attached.
static bool screen_storage(GLint format, uint32_t width, uint32_t height) {
    GLenum channels = format == GL_RGB8 ? GL_RGB : GL_RGBA;
    GLenum type = format == GL_RGBA16F ? GL_FLOAT : GL_UNSIGNED_BYTE;
    glTexImage2D(GL_TEXTURE_2D, 0, format, width, height, 0, channels, type, NULL);
    GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    return glGetError() == GL_NO_ERROR && status == GL_FRAMEBUFFER_COMPLETE;
}

static bool screen_target_ready(ScreenTarget& target, uint32_t width, uint32_t height, GLint filter, GLint format) {
    if (target.width == width && target.height == height) {
        return true;
    }

    if (!target.texture) {
        glGenTextures(1, &target.texture);
    }
    if (!target.fbo) {
        glGenFramebuffers(1, &target.fbo);
    }
    if (!target.texture || !target.fbo) {
        return false;
    }

    target.width = target.height = 0;
    while (glGetError() != GL_NO_ERROR) {
    }
    glBindTexture(GL_TEXTURE_2D, target.texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target.texture, 0);
    if (!screen_storage(format, width, height) &&
        !(format == GL_RGBA16F && screen_storage(GL_RGBA8, width, height))) {
        return false;
    }

    target.width = width;
    target.height = height;
    return true;
}

// Lazy target and quad creation can change bindings even when the pass fails.
struct ScreenPass {
    GLint program, texture, active, buffer, vao, viewport[4];

    ScreenPass() {
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buffer);
        glGetIntegerv(GL_VIEWPORT, viewport);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    }

    ~ScreenPass() {
        glEnable(GL_SCISSOR_TEST);
        if (current_depth_test) {
            glEnable(GL_DEPTH_TEST);
        }
        if (current_blend) {
            glEnable(GL_BLEND);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffers[current_framebuffer].fbo);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glBindTexture(GL_TEXTURE_2D, texture);
        glActiveTexture(active);
        glUseProgram(program);
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
    }

    void copy(GLuint dest, int x, int y, int width, int height) {
        GLuint src = framebuffers[current_framebuffer].fbo;
        glDisable(GL_SCISSOR_TEST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, src);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dest);
        glBlitFramebuffer(x, y, x + width, y + height, x, y, x + width, y + height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, src);
        glViewport(x, y, width, height);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
    }
};

// the underwater look, after Quake's: the part of the picture drawn so far is taken as a
// texture and drawn back over itself, each row pushed sideways and each column up or down
// by a slow wave, and the picture is drawn a little large so the wave never reaches past its edge
#define WARP_WAVES 2.0f
#define WARP_REACH 0.012f

static GLuint warp_program;
static ScreenTarget warp_target;
static GLint warp_rect_location, warp_wave_location, warp_inset_location, warp_position_location;

#define WARP_FRAGMENT_BODY                                                             \
    "uniform sampler2D uScene;\nuniform vec4 uRect;\nuniform vec4 uWave;\n"            \
    "uniform vec2 uInset;\n"                                                           \
    "void main() {\n"                                                                  \
    "    vec2 at = 0.5 + ((vPlace - 0.5) * (1.0 - (2.0 * uWave.y)));\n"                \
    "    at.x += sin((vPlace.y * uWave.z) + uWave.x) * uWave.y / uWave.w;\n"           \
    "    at.y += sin((vPlace.x * uWave.z * uWave.w) + (uWave.x * 0.8)) * uWave.y;\n"   \
    "    at = clamp(at, uInset, vec2(1.0) - uInset);\n"                                \
    "    outColor = vec4(texture(uScene, uRect.xy + (at * uRect.zw)).rgb, 1.0);\n"     \
    "}\n"

static const char* warp_fragment_source(void) {
    return gl_core_profile ? GLSL_CORE_HEADER "in vec2 vPlace;\nout vec4 outColor;\n" WARP_FRAGMENT_BODY
                           : "#version 110\nvarying vec2 vPlace;\n"
                             "#define outColor gl_FragColor\n#define texture texture2D\n" WARP_FRAGMENT_BODY;
}

static bool warp_ready(uint32_t width, uint32_t height) {
    if (warp_position_location < 0) {
        return false;
    }
    if (warp_program == 0) {
        warp_program = link_screen_program("underwater", warp_fragment_source(), warp_position_location);
        if (!warp_program) {
            return false;
        }
        warp_rect_location = glGetUniformLocation(warp_program, "uRect");
        warp_wave_location = glGetUniformLocation(warp_program, "uWave");
        warp_inset_location = glGetUniformLocation(warp_program, "uInset");
    }
    return screen_quad_ready() && screen_target_ready(warp_target, width, height, GL_LINEAR, GL_RGB8);
}

static void gfx_opengl_warp(int x, int y, int width, int height, float strength) {
    const Framebuffer& fb = framebuffers[current_framebuffer];

    if (!gfx_framebuffers_enabled || !GL_PROC_AVAILABLE(glGenVertexArrays) || !GL_PROC_AVAILABLE(glBindVertexArray) ||
        (width <= 0) || (height <= 0) || (strength <= 0.0f)) {
        return;
    }

    ScreenPass pass;
    if (!warp_ready(fb.width, fb.height)) {
        return;
    }

    pass.copy(warp_target.fbo, x, y, width, height);
    glUseProgram(warp_program);
    glUniform4f(warp_rect_location, (float)x / fb.width, (float)y / fb.height, (float)width / fb.width,
                (float)height / fb.height);
    glUniform2f(warp_inset_location, 0.5f / width, 0.5f / height);
    glUniform4f(warp_wave_location, warp_phase, WARP_REACH * strength, WARP_WAVES * TAU, (float)width / height);
    glBindTexture(GL_TEXTURE_2D, warp_target.texture);
    draw_screen_quad(warp_position_location);
}

#define GRADE_FRAGMENT_BODY                                                                  \
    "uniform sampler2D uScene;\nuniform float uPower;\n"                                     \
    "void main() { outColor = vec4(pow(texture(uScene, vPlace).rgb, vec3(uPower)), 1.0); }\n"

static GLuint grade_program;
static ScreenTarget grade_target;
static GLint grade_power_location, grade_position_location;

static const char* grade_fragment_source(void) {
    return gl_core_profile ? GLSL_CORE_HEADER "in vec2 vPlace;\nout vec4 outColor;\n" GRADE_FRAGMENT_BODY
                           : "#version 110\nvarying vec2 vPlace;\n"
                             "#define outColor gl_FragColor\n#define texture texture2D\n" GRADE_FRAGMENT_BODY;
}

static bool grade_ready(uint32_t width, uint32_t height) {
    if (grade_position_location < 0) {
        return false;
    }
    if (grade_program == 0) {
        grade_program = link_screen_program("gamma", grade_fragment_source(), grade_position_location);
        if (!grade_program) {
            return false;
        }
        grade_power_location = glGetUniformLocation(grade_program, "uPower");
    }
    return screen_quad_ready() && screen_target_ready(grade_target, width, height, GL_NEAREST, GL_RGB8);
}

// crt: Timothy Lottes' public domain crt-lottes over lines of whole window pixels, near 240 of them.
// The finished picture is first averaged into the grid in linear light, then drawn back through the scanlines.
// Consumer samples the grid. Professional filters the window pixels directly and uses the grid for a faint glow.
#define CRT_LINES    240.0f
#define CRT_SPAN_MAX 32

static const char* const crt_shrink_body = R"(
uniform sampler2D uFrame;
uniform vec2 uWindow;
uniform vec2 uOrigin;
uniform vec4 uPicture;
uniform vec2 uSpan;
const float BRIGHT_BOOST = 1.10;
float toLinear1(float c) { c = max(c, 0.0); return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }
vec3 toLinear(vec3 c) { return vec3(toLinear1(c.r), toLinear1(c.g), toLinear1(c.b)); }
void main() {
  vec2 corner = uOrigin + floor(gl_FragCoord.xy) * uSpan;
  vec3 sum = vec3(0.0);
  float count = 0.0;
  for (int y = 0; y < 32; y++) {
    if (float(y) >= uSpan.y) break;
    for (int x = 0; x < 32; x++) {
      if (float(x) >= uSpan.x) break;
      vec2 at = clamp(corner + vec2(float(x), float(y)), uPicture.xy, uPicture.zw) + 0.5;
      sum += toLinear(BRIGHT_BOOST * texture(uFrame, at / uWindow).rgb);
      count += 1.0;
    }
  }
  outColor = vec4(sum / count, 1.0);
}
)";

static const char* const crt_grid_body = R"(
uniform sampler2D uSource;
uniform vec2 uSize;
const float HARD_PIX = -6.0;
const float HARD_BLOOM_SCAN = -2.0;
const float HARD_BLOOM_PIX = -1.5;

float toSrgb1(float c) { c = max(c, 0.0); return c < 0.0031308 ? c * 12.92 : 1.055 * pow(c, 0.41666) - 0.055; }
vec3 toSrgb(vec3 c) { return vec3(toSrgb1(c.r), toSrgb1(c.g), toSrgb1(c.b)); }

vec3 fetch(vec2 pos, vec2 off) {
  vec2 cell = clamp(floor(pos + off), vec2(0.0), uSize - 1.0);
  return texture(uSource, (cell + 0.5) / uSize).rgb;
}
vec2 dist(vec2 pos) { return -((pos - floor(pos)) - 0.5); }
float gaus(float pos, float scale) { return exp2(scale * pos * pos); }

vec3 horz3(vec2 pos, float off) {
  vec3 b = fetch(pos, vec2(-1.0, off));
  vec3 c = fetch(pos, vec2(0.0, off));
  vec3 d = fetch(pos, vec2(1.0, off));
  float dst = dist(pos).x;
  float wb = gaus(dst - 1.0, HARD_PIX);
  float wc = gaus(dst, HARD_PIX);
  float wd = gaus(dst + 1.0, HARD_PIX);
  return (b * wb + c * wc + d * wd) / (wb + wc + wd);
}
vec3 horz5(vec2 pos, float off, float s) {
  vec3 a = fetch(pos, vec2(-2.0, off));
  vec3 b = fetch(pos, vec2(-1.0, off));
  vec3 c = fetch(pos, vec2(0.0, off));
  vec3 d = fetch(pos, vec2(1.0, off));
  vec3 e = fetch(pos, vec2(2.0, off));
  float dst = dist(pos).x;
  float wa = gaus(dst - 2.0, s);
  float wb = gaus(dst - 1.0, s);
  float wc = gaus(dst, s);
  float wd = gaus(dst + 1.0, s);
  float we = gaus(dst + 2.0, s);
  return (a * wa + b * wb + c * wc + d * wd + e * we) / (wa + wb + wc + wd + we);
}
vec3 horz7(vec2 pos, float off) {
  vec3 a = fetch(pos, vec2(-3.0, off));
  vec3 b = fetch(pos, vec2(-2.0, off));
  vec3 c = fetch(pos, vec2(-1.0, off));
  vec3 d = fetch(pos, vec2(0.0, off));
  vec3 e = fetch(pos, vec2(1.0, off));
  vec3 f = fetch(pos, vec2(2.0, off));
  vec3 g = fetch(pos, vec2(3.0, off));
  float dst = dist(pos).x;
  float s = HARD_BLOOM_PIX;
  float wa = gaus(dst - 3.0, s);
  float wb = gaus(dst - 2.0, s);
  float wc = gaus(dst - 1.0, s);
  float wd = gaus(dst, s);
  float we = gaus(dst + 1.0, s);
  float wf = gaus(dst + 2.0, s);
  float wg = gaus(dst + 3.0, s);
  return (a * wa + b * wb + c * wc + d * wd + e * we + f * wf + g * wg) / (wa + wb + wc + wd + we + wf + wg);
}
float scan(vec2 pos, float off, float s) { return gaus(dist(pos).y + off, s); }
vec3 bloom(vec2 pos) {
  return horz5(pos, -2.0, HARD_BLOOM_PIX) * scan(pos, -2.0, HARD_BLOOM_SCAN)
       + horz7(pos, -1.0) * scan(pos, -1.0, HARD_BLOOM_SCAN)
       + horz7(pos, 0.0) * scan(pos, 0.0, HARD_BLOOM_SCAN)
       + horz7(pos, 1.0) * scan(pos, 1.0, HARD_BLOOM_SCAN)
       + horz5(pos, 2.0, HARD_BLOOM_PIX) * scan(pos, 2.0, HARD_BLOOM_SCAN);
}
)";

static const char* const crt_body = R"(
uniform vec2 uOrigin;
uniform vec2 uSpan;
uniform float uPower;
const float HARD_SCAN = -14.0;
const float BLOOM_AMOUNT = 0.15;
const float MASK_DARK = 0.7;
const float MASK_LIGHT = 1.3;
const float SATURATION = 1.25;

vec3 tri(vec2 pos) {
  return horz3(pos, -1.0) * scan(pos, -1.0, HARD_SCAN) + horz5(pos, 0.0, HARD_PIX) * scan(pos, 0.0, HARD_SCAN)
       + horz3(pos, 1.0) * scan(pos, 1.0, HARD_SCAN);
}
vec3 mask(float x) {
  x = fract(floor(x) / 3.0);
  vec3 m = vec3(MASK_DARK, MASK_DARK, MASK_DARK);
  if (x < 0.333) m.r = MASK_LIGHT; else if (x < 0.666) m.g = MASK_LIGHT; else m.b = MASK_LIGHT;
  return m;
}

void main() {
  vec2 pos = (gl_FragCoord.xy - uOrigin) / uSpan;
  vec3 c = tri(pos) + bloom(pos) * BLOOM_AMOUNT;
  float luma = dot(c, vec3(0.2126, 0.7152, 0.0722));
  c = max(mix(vec3(luma, luma, luma), c, SATURATION), 0.0);
  outColor = vec4(pow(toSrgb(c * mask(gl_FragCoord.x)), vec3(uPower)), 1.0);
}
)";

static const char* const crt_pro_body = R"(
uniform sampler2D uFrame;
uniform vec2 uWindow;
uniform vec2 uOrigin;
uniform vec4 uPicture;
uniform float uSpan;
uniform float uPower;
const float BRIGHT_BOOST = 1.10;
const float HARD_SCAN = -14.0;
const float SCAN_FLOOR = 0.05;
const float GLOW_AMOUNT = 0.10;
const float MASK_DARK = 0.8;
const float MASK_LIGHT = 1.2;
const float SATURATION = 1.25;
float toLinear1(float c) { c = max(c, 0.0); return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }
vec3 toLinear(vec3 c) { return vec3(toLinear1(c.r), toLinear1(c.g), toLinear1(c.b)); }
vec3 mask(float x) {
  x = fract(floor(x) / 3.0);
  vec3 m = vec3(MASK_DARK, MASK_DARK, MASK_DARK);
  if (x < 0.333) m.r = MASK_LIGHT; else if (x < 0.666) m.g = MASK_LIGHT; else m.b = MASK_LIGHT;
  return m;
}
const vec2 BEAM_SPOT = vec2(0.2, 0.1);
const float HIGHLIGHT_LIFT = 0.3;
const float BRIGHT_SCAN_FLOOR = 0.25;
vec3 tap(float x, float y) {
  vec2 at = clamp(floor(gl_FragCoord.xy) + vec2(x, y), uPicture.xy, uPicture.zw) + 0.5;
  return toLinear(BRIGHT_BOOST * texture(uFrame, at / uWindow).rgb);
}
vec3 beam(vec2 sigma, ivec2 reach) {
  vec3 c = vec3(0.0);
  float total = 0.0;
  for (int y = -reach.y; y <= reach.y; y++) {
    for (int x = -reach.x; x <= reach.x; x++) {
      vec2 at = vec2(float(x), float(y)) / sigma;
      float w = exp(-0.5 * dot(at, at));
      c += w * tap(float(x), float(y));
      total += w;
    }
  }
  return c / total;
}
void main() {
  vec2 sigma = max(BEAM_SPOT * uSpan, vec2(0.35));
  ivec2 reach = ivec2(min(ceil(2.0 * sigma), vec2(6.0)));
  // At spans of three to five pixels the same 5x3 taps can be unrolled.
  vec3 c;
  if (reach.x == 2 && reach.y == 1)
    c = beam(sigma, ivec2(2, 1));
  else
    c = beam(sigma, reach);
  vec2 pos = (gl_FragCoord.xy - uOrigin) / uSpan;
  float d = fract(pos.y) - 0.5;
  float luma = dot(c, vec3(0.2126, 0.7152, 0.0722));
  float bright = smoothstep(0.1, 0.8, luma);
  c = max(mix(vec3(luma, luma, luma), c, SATURATION), 0.0);
  c *= 1.0 + HIGHLIGHT_LIFT * bright;
  c *= mix(mix(SCAN_FLOOR, BRIGHT_SCAN_FLOOR, bright), 1.0, exp2(HARD_SCAN * d * d));
  c += bloom(pos) * GLOW_AMOUNT;
  outColor = vec4(pow(toSrgb(c * mask(gl_FragCoord.x)), vec3(uPower)), 1.0);
}
)";

static GLuint crt_shrink_program, crt_program, crt_pro_program;
static GLint crt_pro_frame, crt_pro_source, crt_pro_size, crt_pro_window, crt_pro_origin, crt_pro_picture,
    crt_pro_span, crt_pro_power, crt_pro_position = -1;
static ScreenTarget crt_target;
static GLint crt_shrink_frame, crt_shrink_window, crt_shrink_origin, crt_shrink_picture, crt_shrink_span;
static GLint crt_source, crt_origin, crt_size, crt_span, crt_power, crt_shrink_position = -1, crt_position = -1;
static bool crt_tried;

static GLuint crt_link(const char* name, const char* body, GLint& position) {
    std::string source = gl_core_profile ? GLSL_CORE_HEADER "out vec4 outColor;\n"
                                         : "#version 110\n#define outColor gl_FragColor\n#define texture texture2D\n";
    source += body;
    return link_screen_program(name, source.c_str(), position);
}

static bool crt_ready(uint32_t columns, uint32_t rows) {
    if (!crt_tried) {
        crt_tried = true;
        std::string grid = crt_grid_body;
        crt_shrink_program = crt_link("CRT shrink", crt_shrink_body, crt_shrink_position);
        crt_program = crt_link("consumer CRT", (grid + crt_body).c_str(), crt_position);
        crt_pro_program = crt_link("professional CRT", (grid + crt_pro_body).c_str(), crt_pro_position);
        if ((crt_shrink_program == 0) || (crt_program == 0) || (crt_pro_program == 0)) {
            return false;
        }
        crt_pro_frame = glGetUniformLocation(crt_pro_program, "uFrame");
        crt_pro_source = glGetUniformLocation(crt_pro_program, "uSource");
        crt_pro_size = glGetUniformLocation(crt_pro_program, "uSize");
        crt_pro_window = glGetUniformLocation(crt_pro_program, "uWindow");
        crt_pro_origin = glGetUniformLocation(crt_pro_program, "uOrigin");
        crt_pro_picture = glGetUniformLocation(crt_pro_program, "uPicture");
        crt_pro_span = glGetUniformLocation(crt_pro_program, "uSpan");
        crt_pro_power = glGetUniformLocation(crt_pro_program, "uPower");
        crt_shrink_frame = glGetUniformLocation(crt_shrink_program, "uFrame");
        crt_shrink_window = glGetUniformLocation(crt_shrink_program, "uWindow");
        crt_shrink_origin = glGetUniformLocation(crt_shrink_program, "uOrigin");
        crt_shrink_picture = glGetUniformLocation(crt_shrink_program, "uPicture");
        crt_shrink_span = glGetUniformLocation(crt_shrink_program, "uSpan");
        crt_source = glGetUniformLocation(crt_program, "uSource");
        crt_origin = glGetUniformLocation(crt_program, "uOrigin");
        crt_size = glGetUniformLocation(crt_program, "uSize");
        crt_span = glGetUniformLocation(crt_program, "uSpan");
        crt_power = glGetUniformLocation(crt_program, "uPower");
    }
    return crt_shrink_program && crt_program && crt_pro_program &&
           screen_target_ready(crt_target, columns, rows, GL_NEAREST, GL_RGBA16F);
}

static bool crt_draw(float gamma, int crt) {
    int left = gfx_current_game_window_viewport.x;
    int width = (int)gfx_current_dimensions.width;
    int height = (int)gfx_current_dimensions.height;
    int bottom = (int)gfx_current_window_dimensions.height - gfx_current_game_window_viewport.y - height;
    int span = (int)lroundf(height / CRT_LINES);
    int columns, rows;
    float x, y, power = (gamma > 0.0f) ? 1.0f / gamma : 1.0f;

    span = (span < 1) ? 1 : ((span > CRT_SPAN_MAX) ? CRT_SPAN_MAX : span);
    columns = (width + span - 1) / span;
    rows = (height + span - 1) / span;
    if ((width <= 0) || (height <= 0) || !crt_ready(columns, rows)) {
        return false;
    }
    x = (float)(left + ((width - (columns * span)) / 2));
    y = (float)(bottom + ((height - (rows * span)) / 2));

    glBindFramebuffer(GL_FRAMEBUFFER, crt_target.fbo);
    glViewport(0, 0, columns, rows);
    glUseProgram(crt_shrink_program);
    glUniform1i(crt_shrink_frame, 0);
    glUniform2f(crt_shrink_window, (float)grade_target.width, (float)grade_target.height);
    glUniform2f(crt_shrink_origin, x, y);
    glUniform4f(crt_shrink_picture, (float)left, (float)bottom, (float)(left + width - 1), (float)(bottom + height - 1));
    glUniform2f(crt_shrink_span, (float)span, (float)span);
    glBindTexture(GL_TEXTURE_2D, grade_target.texture);
    draw_screen_quad(crt_shrink_position);

    glBindFramebuffer(GL_FRAMEBUFFER, framebuffers[0].fbo);
    glViewport(left, bottom, width, height);
    if (crt == GFX_CRT_PROFESSIONAL) {
        GLint unit1;

        glActiveTexture(GL_TEXTURE1);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &unit1);
        glBindTexture(GL_TEXTURE_2D, crt_target.texture);
        glActiveTexture(GL_TEXTURE0);
        glUseProgram(crt_pro_program);
        glUniform1i(crt_pro_frame, 0);
        glUniform1i(crt_pro_source, 1);
        glUniform2f(crt_pro_size, (float)columns, (float)rows);
        glUniform2f(crt_pro_window, (float)grade_target.width, (float)grade_target.height);
        glUniform2f(crt_pro_origin, x, y);
        glUniform4f(crt_pro_picture, (float)left, (float)bottom, (float)(left + width - 1),
                    (float)(bottom + height - 1));
        glUniform1f(crt_pro_span, (float)span);
        glUniform1f(crt_pro_power, power);
        draw_screen_quad(crt_pro_position);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, unit1);
        glActiveTexture(GL_TEXTURE0);
        return true;
    }
    glUseProgram(crt_program);
    glUniform1i(crt_source, 0);
    glUniform2f(crt_origin, x, y);
    glUniform2f(crt_size, (float)columns, (float)rows);
    glUniform2f(crt_span, (float)span, (float)span);
    glUniform1f(crt_power, power);
    glBindTexture(GL_TEXTURE_2D, crt_target.texture);
    draw_screen_quad(crt_position);
    return true;
}

static void gfx_opengl_grade(float gamma, int crt) {
    uint32_t width = gfx_current_window_dimensions.width;
    uint32_t height = gfx_current_window_dimensions.height;
    bool plain = (gamma <= 0.0f) || (gamma == 1.0f);

    if (!gfx_framebuffers_enabled || !GL_PROC_AVAILABLE(glGenVertexArrays) || !GL_PROC_AVAILABLE(glBindVertexArray) ||
        (plain && !crt) || (width == 0) || (height == 0)) {
        return;
    }

    ScreenPass pass;
    if (!grade_ready(width, height)) {
        return;
    }

    pass.copy(grade_target.fbo, 0, 0, width, height);
    if (!(crt && crt_draw(gamma, crt)) && !plain) {
        // An unsuccessful grid allocation may have left its framebuffer bound.
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffers[0].fbo);
        glUseProgram(grade_program);
        glUniform1f(grade_power_location, 1.0f / gamma);
        glBindTexture(GL_TEXTURE_2D, grade_target.texture);
        draw_screen_quad(grade_position_location);
    }
}

void gfx_opengl_set_texture_filter(FilteringMode mode) {
    // Nearest and linear share texels. TriangleRun updates the sampler before the next draw.
    if (mode == FILTER_THREE_POINT || current_filter_mode == FILTER_THREE_POINT) {
        gfx_texture_cache_clear();
    }
    current_filter_mode = mode;
}

FilteringMode gfx_opengl_get_texture_filter(void) {
    return current_filter_mode;
}

struct GfxRenderingAPI gfx_opengl_api = {
    gfx_opengl_get_name,
    gfx_opengl_get_max_texture_size,
    gfx_opengl_get_clip_parameters,
    gfx_opengl_unload_shader,
    gfx_opengl_load_shader,
    gfx_opengl_create_and_load_new_shader,
    gfx_opengl_lookup_shader,
    gfx_opengl_shader_get_info,
    gfx_opengl_new_texture,
    gfx_opengl_select_texture,
    gfx_opengl_upload_texture,
    gfx_opengl_set_sampler_parameters,
    gfx_opengl_set_depth_test_and_mask,
    gfx_opengl_set_depth_range,
    gfx_opengl_set_zmode_decal,
    gfx_opengl_set_viewport,
    gfx_opengl_set_scissor,
    gfx_opengl_set_use_alpha,
    gfx_opengl_set_edge_fill,
    gfx_opengl_set_glow_darkness,
    gfx_opengl_draw_triangles,
    gfx_opengl_init,
    gfx_opengl_start_frame,
    gfx_opengl_end_frame,
    gfx_opengl_create_framebuffer,
    gfx_opengl_update_framebuffer_parameters,
    gfx_opengl_start_draw_to_framebuffer,
    gfx_opengl_copy_framebuffer,
    gfx_opengl_clear_framebuffer,
    gfx_opengl_clear_depth,
    gfx_opengl_resolve_msaa_color_buffer,
    gfx_opengl_select_texture_fb,
    gfx_opengl_delete_texture,
    gfx_opengl_set_texture_filter,
    gfx_opengl_get_texture_filter,
    gfx_opengl_warp,
    gfx_opengl_grade
};
