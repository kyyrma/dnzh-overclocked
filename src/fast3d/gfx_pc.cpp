#define NOMINMAX

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cassert>
#include <cstdio>

#include <limits>
#include <map>
#include <vector>

#ifndef _LANGUAGE_C
#define _LANGUAGE_C
#endif

#include "gfx_pc.h"
#include "gfx_cc.h"
#include "gfx_window_manager_api.h"
#include "gfx_rendering_api.h"
#include "../image.h"
#include "../textures.h"
#include "../gfx_ext.h"
#include "../profile.h"

using namespace std;

#define SUPPORT_CHECK(x) assert(x)

// SCALE_M_N: upscale/downscale M-bit integer to N-bit
#define SCALE_4_8(VAL_) ((VAL_)*0x11)
#define SCALE_3_8(VAL_) ((VAL_)*0x24)

// SCREEN_WIDTH and SCREEN_HEIGHT are defined in the headerfile
#define HALF_SCREEN_WIDTH (SCREEN_WIDTH / 2.f)
#define HALF_SCREEN_HEIGHT (SCREEN_HEIGHT / 2.f)

#define RATIO_X (gfx_current_dimensions.width / (float)SCREEN_WIDTH)
#define RATIO_Y (gfx_current_dimensions.height / (float)SCREEN_HEIGHT)

#define MAX_BUFFERED 256
#define MODELVIEW_STACK_DEPTH 32
// #define MAX_LIGHTS 2
#define MAX_LIGHTS 32
#define MAX_VERTICES 128

#define TEXTURE_CACHE_MAX_SIZE 1024

#define PRG_LIT                 16
#define PRG_GLOW                32
// Estimate head brightness from ambient light and a share of each directional light, regardless of facing.
#define GLOW_DIRECTIONAL_SHARE  0.5f
#define GLOW_DARK               0.12f
#define GLOW_LIT                0.36f
#define NEAR_DEPTH_SHARE        (1.0f / 16.0f)
#define PRIM_DEPTH_PER_SCREEN_Z 32.0f

#define C0(pos, width) ((cmd->words.w0 >> (pos)) & ((1U << width) - 1))
#define C1(pos, width) ((cmd->words.w1 >> (pos)) & ((1U << width) - 1))

struct RGBA {
    uint8_t r, g, b, a;
};

struct LoadedVertex {
    float x, y, z, w;
    float u, v;
    struct RGBA color, back_color;
    uint8_t fog;
    uint8_t clip_rej;
    float world[3];
    bool lit;
};

static struct {
    TextureCacheMap map;
    list<TextureCacheNode*> lru; // node addresses survive unordered_map rehashes
    vector<uint32_t> free_texture_ids;
} gfx_texture_cache;

struct ColorCombiner {
    uint64_t shader_id0;
    uint32_t shader_id1;
    bool used_textures[2];
    struct ShaderProgram* prg[PRG_GLOW * 2];
    uint8_t shader_input_mapping[2][7];
};

static map<ColorCombinerKey, struct ColorCombiner> color_combiner_pool;
static map<ColorCombinerKey, struct ColorCombiner>::iterator prev_combiner = color_combiner_pool.end();

static uint8_t* tex_upload_buffer = nullptr;
static size_t tex_upload_capacity;
static int max_texture_size;

static struct RSP {
    float modelview_matrix_stack[MODELVIEW_STACK_DEPTH][4][4];
    uint8_t modelview_matrix_stack_size;

    float MP_matrix[4][4];
    float P_matrix[4][4];

    Light_t lookat[2];
    bool lookat_enabled;
    float depth_zfar;

    Light_t current_lights[MAX_LIGHTS + 1];
    float current_lights_coeffs[MAX_LIGHTS][3];
    float current_lookat_coeffs[2][3]; // lookat_x, lookat_y
    uint8_t current_num_lights;        // includes ambient light
    bool lights_changed;

    uint32_t geometry_mode;
    int16_t fog_mul, fog_offset;

    uint32_t extra_geometry_mode;

    const float (*plane)[4];

    uint32_t aspect_mode;
    float aspect_ofs;
    float aspect_scale;
    float aspect_fit;
    float aspect_rise;


    struct {
        // U0.16
        uint16_t s, t;
    } texture_scaling_factor;

    struct LoadedVertex loaded_vertices[MAX_VERTICES + 4];
} rsp;

struct LoadedTexture {
    const uint8_t* addr;
    uint32_t size_bytes; // line_size_bytes * height
    uint32_t full_image_line_size_bytes;
    uint32_t line_size_bytes;
};

static struct RDP {
    uint16_t palette[256];
    const uint8_t* palette_addrs[2];
    uint32_t palette_fmt;
    struct {
        const uint8_t* addr;
        uint8_t siz;
        uint32_t width;
    } texture_to_load;
    struct {
        uint8_t fmt;
        uint8_t siz;
        uint8_t cms, cmt;
        uint8_t shifts, shiftt;
        uint16_t uls, ult, lrs, lrt; // U10.2
        uint16_t width, height;      // in texels
        uint16_t tmem;               // 0-511, in 64-bit word units
        uint32_t line_size_bytes;
        uint8_t palette;
    } texture_tile[8];
    LoadedTexture loaded_texture[512]; // for each tmem location
    bool textures_changed[2];

    uint8_t first_tile_index;

    uint32_t other_mode_l, other_mode_h;
    uint64_t combine_mode;
    bool grayscale;
    bool tex_lod;
    bool tex_detail;

    uint8_t prim_lod_fraction;
    struct RGBA env_color, prim_color, fog_color, fill_color, grayscale_color;
    struct XYWidthHeight viewport, scissor;
    Vp_t vp;
    bool viewport_or_scissor_changed;
    void* z_buf_address;
    void* color_image_address;

    float primitive_z;
} rdp;

static struct RenderingState {
    uint8_t depth_test_and_mask; // low bit: depth write, upper bits: depth comparison
    bool depth_written;
    float depth_zfar;
    bool decal_mode;
    bool edge_fill;
    float glow_darkness;
    bool alpha_blend;
    bool modulate;
    struct XYWidthHeight viewport, scissor;
    struct ShaderProgram* shader_program;
    TextureCacheNode* textures[SHADER_MAX_TEXTURES];
} rendering_state;

struct GfxDimensions gfx_current_window_dimensions;
struct GfxDimensions gfx_current_dimensions;
static struct GfxDimensions gfx_prev_dimensions;
struct XYWidthHeight gfx_current_game_window_viewport;
struct XYWidthHeight gfx_current_native_viewport;
float gfx_picture_aspect;
bool gfx_crisp_rectangles;
float gfx_gamma = 1.f;
int gfx_crt;
bool gfx_framebuffers_enabled = true;

static struct { float x, y, width, height; } game_frame = { 0.f, 0.f, 1.f, 1.f };

static float frame_aspect(void) {
    return gfx_current_dimensions.aspect_ratio * game_frame.width / game_frame.height;
}

static int game_framebuffer;

uint32_t gfx_msaa_level = 1;

// Position, world position and normal, two clamped UVs, fog, grayscale and up to seven RGBA inputs.
static constexpr size_t MAX_VERTEX_FLOATS = 4 + 6 + 8 + 8 + 7 * 4;
static float buf_vbo[MAX_BUFFERED * 3 * MAX_VERTEX_FLOATS];
static size_t buf_vbo_len;
static size_t buf_vbo_num_tris;

static struct GfxWindowManagerAPI* gfx_wapi;
static struct GfxRenderingAPI* gfx_rapi;

static uintptr_t segmentPointers[16];

struct FBInfo {
    uint32_t orig_width, orig_height;
    uint32_t applied_width, applied_height;
    bool upscale, autoresize;
};

static bool fbActive = 0;
static map<int, FBInfo>::iterator active_fb;
static map<int, FBInfo> framebuffers;

static constexpr float clampf(const float x, const float min, const float max) {
    return (x < min) ? min : (x > max) ? max : x;
}

static float glow_darkness(void) {
    const Light_t* ambient = &rsp.current_lights[rsp.current_num_lights - 1];
    float light = ambient->col[0] + ambient->col[1] + ambient->col[2];

    for (int i = 0; i + 1 < rsp.current_num_lights; ++i) {
        const uint8_t* col = rsp.current_lights[i].col;
        light += GLOW_DIRECTIONAL_SHARE * (col[0] + col[1] + col[2]);
    }
    light /= 3.0f * 255.0f;
    float t = clampf((light - GLOW_DARK) / (GLOW_LIT - GLOW_DARK), 0.0f, 1.0f);
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

static void gfx_flush(void) {
    if (buf_vbo_len > 0) {
        gfx_rapi->draw_triangles(buf_vbo, buf_vbo_len, buf_vbo_num_tris);
        rendering_state.depth_written |= (rendering_state.depth_test_and_mask & 1) != 0;
        profile_count(PROFILE_DRAW_CALLS, 1);
        profile_count(PROFILE_TRIANGLES, (int)buf_vbo_num_tris);
        buf_vbo_len = 0;
        buf_vbo_num_tris = 0;
    }
}

static struct ShaderProgram* gfx_lookup_or_create_shader_program(uint64_t shader_id0, uint32_t shader_id1) {
    struct ShaderProgram* prg = gfx_rapi->lookup_shader(shader_id0, shader_id1);
    if (prg == NULL) {
        gfx_flush();
        int phase = profile_phase(PROFILE_SHADERS);
        gfx_rapi->unload_shader(rendering_state.shader_program);
        prg = gfx_rapi->create_and_load_new_shader(shader_id0, shader_id1);
        profile_count(PROFILE_SHADER_COMPILES, 1);
        profile_phase(phase);
        rendering_state.shader_program = prg;
    }
    return prg;
}

static const char* ccmux_to_string(uint32_t ccmux) {
    static const char* const tbl[] = {
        "G_CCMUX_COMBINED",
        "G_CCMUX_TEXEL0",
        "G_CCMUX_TEXEL1",
        "G_CCMUX_PRIMITIVE",
        "G_CCMUX_SHADE",
        "G_CCMUX_ENVIRONMENT",
        "G_CCMUX_1",
        "G_CCMUX_COMBINED_ALPHA",
        "G_CCMUX_TEXEL0_ALPHA",
        "G_CCMUX_TEXEL1_ALPHA",
        "G_CCMUX_PRIMITIVE_ALPHA",
        "G_CCMUX_SHADE_ALPHA",
        "G_CCMUX_ENV_ALPHA",
        "G_CCMUX_LOD_FRACTION",
        "G_CCMUX_PRIM_LOD_FRAC",
        "G_CCMUX_K5",
    };
    if (ccmux > 15) {
        return "G_CCMUX_0";

    } else {
        return tbl[ccmux];
    }
}

static const char* acmux_to_string(uint32_t acmux) {
    static const char* const tbl[] = {
        "G_ACMUX_COMBINED or G_ACMUX_LOD_FRACTION",
        "G_ACMUX_TEXEL0",
        "G_ACMUX_TEXEL1",
        "G_ACMUX_PRIMITIVE",
        "G_ACMUX_SHADE",
        "G_ACMUX_ENVIRONMENT",
        "G_ACMUX_1 or G_ACMUX_PRIM_LOD_FRAC",
        "G_ACMUX_0",
    };
    return tbl[acmux];
}

static void gfx_generate_cc(struct ColorCombiner* comb, const ColorCombinerKey& key) {
    bool is_2cyc = (key.options & (uint64_t)SHADER_OPT_2CYC) != 0;

    uint8_t c[2][2][4] = { { { 0 } } };
    uint64_t shader_id0 = 0;
    uint32_t shader_id1 = key.options;
    uint8_t shader_input_mapping[2][7] = { { 0 } };
    bool used_textures[2] = { false, (key.options & SHADER_OPT_EYE_MASK) != 0 };
    for (int i = 0; i < 2 && (i == 0 || is_2cyc); i++) {
        uint32_t rgb_a = (key.combine_mode >> (i * 28)) & 0xf;
        uint32_t rgb_b = (key.combine_mode >> (i * 28 + 4)) & 0xf;
        uint32_t rgb_c = (key.combine_mode >> (i * 28 + 8)) & 0x1f;
        uint32_t rgb_d = (key.combine_mode >> (i * 28 + 13)) & 7;
        uint32_t alpha_a = (key.combine_mode >> (i * 28 + 16)) & 7;
        uint32_t alpha_b = (key.combine_mode >> (i * 28 + 16 + 3)) & 7;
        uint32_t alpha_c = (key.combine_mode >> (i * 28 + 16 + 6)) & 7;
        uint32_t alpha_d = (key.combine_mode >> (i * 28 + 16 + 9)) & 7;

        if (rgb_a >= 8) {
            rgb_a = G_CCMUX_0;
        }
        if (rgb_b >= 8) {
            rgb_b = G_CCMUX_0;
        }
        if (rgb_c >= 16) {
            rgb_c = G_CCMUX_0;
        }
        if (rgb_d == 7) {
            rgb_d = G_CCMUX_0;
        }

        if (rgb_a == rgb_b || rgb_c == G_CCMUX_0) {
            // Normalize
            rgb_a = G_CCMUX_0;
            rgb_b = G_CCMUX_0;
            rgb_c = G_CCMUX_0;
        }
        if (alpha_a == alpha_b || alpha_c == G_ACMUX_0) {
            // Normalize
            alpha_a = G_ACMUX_0;
            alpha_b = G_ACMUX_0;
            alpha_c = G_ACMUX_0;
        }
        if (i == 1) {
            if (rgb_a != G_CCMUX_COMBINED && rgb_b != G_CCMUX_COMBINED && rgb_c != G_CCMUX_COMBINED &&
                rgb_d != G_CCMUX_COMBINED) {
                // First cycle RGB not used, so clear it away
                c[0][0][0] = c[0][0][1] = c[0][0][2] = c[0][0][3] = G_CCMUX_0;
            }
            if (rgb_c != G_CCMUX_COMBINED_ALPHA && alpha_a != G_ACMUX_COMBINED && alpha_b != G_ACMUX_COMBINED &&
                alpha_d != G_ACMUX_COMBINED) {
                // First cycle ALPHA not used, so clear it away
                c[0][1][0] = c[0][1][1] = c[0][1][2] = c[0][1][3] = G_ACMUX_0;
            }
        }

        c[i][0][0] = rgb_a;
        c[i][0][1] = rgb_b;
        c[i][0][2] = rgb_c;
        c[i][0][3] = rgb_d;
        c[i][1][0] = alpha_a;
        c[i][1][1] = alpha_b;
        c[i][1][2] = alpha_c;
        c[i][1][3] = alpha_d;
    }
    if (!is_2cyc) {
        for (int i = 0; i < 2; i++) {
            for (int k = 0; k < 4; k++) {
                c[1][i][k] = i == 0 ? G_CCMUX_0 : G_ACMUX_0;
            }
        }
    }
    {
        uint8_t input_number[32] = { 0 };
        int next_input_number = SHADER_INPUT_1;
        for (int i = 0; i < 2 && (i == 0 || is_2cyc); i++) {
            for (int j = 0; j < 4; j++) {
                uint32_t val = 0;
                switch (c[i][0][j]) {
                    case G_CCMUX_0:
                        val = SHADER_0;
                        break;
                    case G_CCMUX_1:
                        val = SHADER_1;
                        break;
                    case G_CCMUX_TEXEL0:
                        val = SHADER_TEXEL0;
                        used_textures[0] = true;
                        break;
                    case G_CCMUX_TEXEL1:
                        val = SHADER_TEXEL1;
                        used_textures[1] = true;
                        break;
                    case G_CCMUX_TEXEL0_ALPHA:
                        val = SHADER_TEXEL0A;
                        used_textures[0] = true;
                        break;
                    case G_CCMUX_TEXEL1_ALPHA:
                        val = SHADER_TEXEL1A;
                        used_textures[1] = true;
                        break;
                    case G_CCMUX_NOISE:
                        val = SHADER_NOISE;
                        break;
                    case G_CCMUX_PRIMITIVE:
                    case G_CCMUX_PRIMITIVE_ALPHA:
                    case G_CCMUX_PRIM_LOD_FRAC:
                    case G_CCMUX_SHADE:
                    case G_CCMUX_SHADE_ALPHA:
                    case G_CCMUX_ENVIRONMENT:
                    case G_CCMUX_ENV_ALPHA:
                    case G_CCMUX_LOD_FRACTION:
                        if (input_number[c[i][0][j]] == 0) {
                            shader_input_mapping[0][next_input_number - 1] = c[i][0][j];
                            input_number[c[i][0][j]] = next_input_number++;
                        }
                        val = input_number[c[i][0][j]];
                        break;
                    case G_CCMUX_COMBINED:
                        val = SHADER_COMBINED;
                        break;
                    default:
                        fprintf(stderr, "Unhandled combiner input %u\n", c[i][0][j]);
                        break;
                }
                shader_id0 |= (uint64_t)val << (i * 32 + j * 4);
            }
        }
    }
    {
        uint8_t input_number[16] = { 0 };
        int next_input_number = SHADER_INPUT_1;
        for (int i = 0; i < 2; i++) {
            for (int j = 0; j < 4; j++) {
                uint32_t val = 0;
                switch (c[i][1][j]) {
                    case G_ACMUX_0:
                        val = SHADER_0;
                        break;
                    case G_ACMUX_TEXEL0:
                        val = SHADER_TEXEL0;
                        used_textures[0] = true;
                        break;
                    case G_ACMUX_TEXEL1:
                        val = SHADER_TEXEL1;
                        used_textures[1] = true;
                        break;
                    case G_ACMUX_LOD_FRACTION:
                        // case G_ACMUX_COMBINED: same numerical value
                        if (j != 2) {
                            val = SHADER_COMBINED;
                            break;
                        }
                        c[i][1][j] = G_CCMUX_LOD_FRACTION;
                        [[fallthrough]]; // for G_ACMUX_LOD_FRACTION
                    case G_ACMUX_1:
                        // case G_ACMUX_PRIM_LOD_FRAC: same numerical value
                        if (j != 2) {
                            val = SHADER_1;
                            break;
                        }
                        [[fallthrough]]; // for G_ACMUX_PRIM_LOD_FRAC
                    case G_ACMUX_PRIMITIVE:
                    case G_ACMUX_SHADE:
                    case G_ACMUX_ENVIRONMENT:
                        if (input_number[c[i][1][j]] == 0) {
                            shader_input_mapping[1][next_input_number - 1] = c[i][1][j];
                            input_number[c[i][1][j]] = next_input_number++;
                        }
                        val = input_number[c[i][1][j]];
                        break;
                }
                shader_id0 |= (uint64_t)val << (i * 32 + 16 + j * 4);
            }
        }
    }
    comb->shader_id0 = shader_id0;
    comb->shader_id1 = shader_id1;
    comb->used_textures[0] = used_textures[0];
    comb->used_textures[1] = used_textures[1];
    // comb->prg = gfx_lookup_or_create_shader_program(shader_id0, shader_id1);
    memcpy(comb->shader_input_mapping, shader_input_mapping, sizeof(shader_input_mapping));
}

static struct ColorCombiner* gfx_lookup_or_create_color_combiner(const ColorCombinerKey& key) {
    if (prev_combiner != color_combiner_pool.end() && prev_combiner->first == key) {
        return &prev_combiner->second;
    }

    prev_combiner = color_combiner_pool.find(key);
    if (prev_combiner != color_combiner_pool.end()) {
        return &prev_combiner->second;
    }
    gfx_flush();
    prev_combiner = color_combiner_pool.insert(make_pair(key, ColorCombiner())).first;
    gfx_generate_cc(&prev_combiner->second, key);
    return &prev_combiner->second;
}

void gfx_texture_cache_clear() {
    gfx_flush();
    for (const auto& entry : gfx_texture_cache.map) {
        gfx_texture_cache.free_texture_ids.push_back(entry.second.texture_id);
    }
    gfx_texture_cache.map.clear();
    gfx_texture_cache.lru.clear();
    rdp.textures_changed[0] = rdp.textures_changed[1] = true;
    memset(rendering_state.textures, 0, sizeof(rendering_state.textures));
}

static bool gfx_texture_cache_lookup(int i, const TextureCacheKey& key) {
    TextureCacheMap::iterator it = gfx_texture_cache.map.find(key);
    TextureCacheNode** n = &rendering_state.textures[i];

    if (it != gfx_texture_cache.map.end()) {
        gfx_rapi->select_texture(i, it->second.texture_id);
        *n = &*it;
        gfx_texture_cache.lru.splice(gfx_texture_cache.lru.end(), gfx_texture_cache.lru,
                                     it->second.lru_location); // move to back
        return true;
    }

    if (gfx_texture_cache.map.size() >= TEXTURE_CACHE_MAX_SIZE) {
        // The other sampler may still need its binding for this draw.
        auto oldest = gfx_texture_cache.lru.begin();
        if (*oldest == rendering_state.textures[1 - i]) {
            ++oldest;
        }
        TextureCacheNode* victim = *oldest;
        gfx_texture_cache.free_texture_ids.push_back(victim->second.texture_id);
        gfx_texture_cache.lru.erase(oldest);
        gfx_texture_cache.map.erase(victim->first);
    }

    uint32_t texture_id;
    if (!gfx_texture_cache.free_texture_ids.empty()) {
        texture_id = gfx_texture_cache.free_texture_ids.back();
        gfx_texture_cache.free_texture_ids.pop_back();
    } else {
        texture_id = gfx_rapi->new_texture();
    }

    it = gfx_texture_cache.map.insert(make_pair(key, TextureCacheValue())).first;
    TextureCacheNode* node = &*it;
    node->second.texture_id = texture_id;
    node->second.lru_location = gfx_texture_cache.lru.insert(gfx_texture_cache.lru.end(), node);

    gfx_rapi->select_texture(i, texture_id);
    gfx_rapi->set_sampler_parameters(i, false, 0, 0);
    *n = node;
    return false;
}

void gfx_texture_cache_delete(const uint8_t* orig_addr) {
    gfx_flush();

    for (int i = 0; i < 2; ++i) {
        if (rendering_state.textures[i] && rendering_state.textures[i]->first.texture_addr == orig_addr) {
            rdp.textures_changed[i] = true;
            rendering_state.textures[i] = nullptr;
        }
    }

    while (gfx_texture_cache.map.bucket_count() > 0) {
        TextureCacheKey key = { orig_addr, { 0 }, 0, 0 }; // bucket index only depends on the address
        size_t bucket = gfx_texture_cache.map.bucket(key);
        bool again = false;
        for (auto it = gfx_texture_cache.map.begin(bucket); it != gfx_texture_cache.map.end(bucket); ++it) {
            if (it->first.texture_addr == orig_addr) {
                gfx_texture_cache.lru.erase(it->second.lru_location);
                gfx_texture_cache.free_texture_ids.push_back(it->second.texture_id);
                gfx_texture_cache.map.erase(it->first);
                again = true;
                break;
            }
        }
        if (!again) {
            break;
        }
    }
}

static bool texture_fits(int32_t width, int32_t height, uint64_t pixels) {
    return width > 0 && height > 0 && width <= max_texture_size && height <= max_texture_size &&
           pixels <= INT32_MAX / IMAGE_RGBA32_BYTES;
}

static bool reserve_conversion_buffer(size_t pixels) {
    if (pixels > tex_upload_capacity) {
        uint8_t* grown = (uint8_t*)realloc(tex_upload_buffer, pixels * IMAGE_RGBA32_BYTES);
        if (!grown) {
            return false;
        }
        tex_upload_buffer = grown;
        tex_upload_capacity = pixels;
    }
    return true;
}

bool gfx_picture_fits(int32_t width, int32_t height) {
    // G_IMAGERECT_EXT encodes each side in a signed halfword.
    return width <= INT16_MAX && height <= INT16_MAX && texture_fits(width, height, (uint64_t)width * height);
}

bool gfx_prepare_texture(int32_t width, int32_t height) {
    return gfx_picture_fits(width, height) && reserve_conversion_buffer((size_t)width * height);
}

static void convert_rgba16(const uint8_t* addr, uint32_t size_bytes) {
    uint8_t *dest = tex_upload_buffer;
    for (uint32_t i = 0; i < size_bytes / 2; i++, dest += 4) {
        const uint16_t col16 = (addr[2 * i] << 8) | addr[2 * i + 1];
        image_colour_rgba32(col16, dest);
    }
}

static void convert_ia4(const uint8_t* addr, uint32_t size_bytes) {
    uint8_t *dest = tex_upload_buffer;
    for (uint32_t i = 0; i < size_bytes * 2; i++, dest += 4) {
        const uint8_t byte = addr[i / 2];
        const uint8_t part = (byte >> (4 - (i % 2) * 4)) & 0xf;
        const uint8_t intensity = part >> 1;
        const uint8_t alpha = part & 1;
        const uint8_t c = SCALE_3_8(intensity);
        dest[0] = c;
        dest[1] = c;
        dest[2] = c;
        dest[3] = alpha ? 255 : 0;
    }
}

static void convert_ia8(const uint8_t* addr, uint32_t size_bytes) {
    uint8_t *dest = tex_upload_buffer;
    for (uint32_t i = 0; i < size_bytes; i++, dest += 4) {
        const uint8_t intensity = SCALE_4_8(addr[i] >> 4);
        const uint8_t alpha = SCALE_4_8(addr[i] & 0xf);
        dest[0] = intensity;
        dest[1] = intensity;
        dest[2] = intensity;
        dest[3] = alpha;
    }
}

static void convert_ia16(const uint8_t* addr, uint32_t size_bytes) {
    uint8_t *dest = tex_upload_buffer;
    for (uint32_t i = 0; i < size_bytes / 2; i++, dest += 4) {
        const uint8_t intensity = addr[2 * i];
        const uint8_t alpha = addr[2 * i + 1];
        dest[0] = intensity;
        dest[1] = intensity;
        dest[2] = intensity;
        dest[3] = alpha;
    }
}

static void convert_i4(const uint8_t* addr, uint32_t size_bytes) {
    uint8_t *dest = tex_upload_buffer;
    for (uint32_t i = 0; i < size_bytes * 2; i++, dest += 4) {
        const uint8_t byte = addr[i / 2];
        const uint8_t part = (byte >> (4 - (i % 2) * 4)) & 0xf;
        const uint8_t intensity = SCALE_4_8(part);
        dest[0] = intensity;
        dest[1] = intensity;
        dest[2] = intensity;
        dest[3] = intensity;
    }
}

static void convert_i8(const uint8_t* addr, uint32_t size_bytes) {
    uint8_t *dest = tex_upload_buffer;
    for (uint32_t i = 0; i < size_bytes; i++, dest += 4) {
        const uint8_t intensity = addr[i];
        dest[0] = intensity;
        dest[1] = intensity;
        dest[2] = intensity;
        dest[3] = intensity;
    }
}

static inline void palette_to_rgba32(const uint16_t palentry, uint8_t *rgba32_buf) {
    if (rdp.palette_fmt == G_TT_IA16) {
        const uint8_t intensity = (palentry & 0xff);
        const uint8_t alpha = palentry >> 8;
        rgba32_buf[0] = intensity;
        rgba32_buf[1] = intensity;
        rgba32_buf[2] = intensity;
        rgba32_buf[3] = alpha;
    } else {
        image_colour_rgba32(palentry, rgba32_buf);
    }
}

static bool upload_texture(const TextureCacheKey& key, const LoadedTexture& loaded) {
    const uint8_t* addr = key.texture_addr;
    const uint32_t size = key.size_bytes;
    const uint32_t line = key.line_size_bytes;
    // RGBA32 uses half the row stride in the tile descriptor.
    if (!line || (key.siz == G_IM_SIZ_32b && size % IMAGE_RGBA32_BYTES != 0)) {
        return false;
    }
    const uint32_t width = (line * 2) >> min(key.siz, (uint8_t)G_IM_SIZ_16b);
    const uint32_t height = (size / line) / (key.siz == G_IM_SIZ_32b ? 2 : 1);
    const uint64_t pixels = ((uint64_t)size * 2) >> key.siz;
    if (!texture_fits(width, height, pixels)) {
        return false;
    }

    // Native pictures and models supply complete rows of RGBA bytes, including any model row padding.
    if (key.fmt == G_IM_FMT_RGBA && key.siz == G_IM_SIZ_32b) {
        return gfx_rapi->upload_texture(addr, width, height);
    }
    if (key.fmt == G_IM_FMT_CI && key.siz == G_IM_SIZ_4b &&
        textures_replace_ci4(addr, rdp.palette + key.palette_index * 16, width, height, max_texture_size,
                             gfx_rapi->upload_texture)) {
        return true;
    }

    // Some blocks include a partial last row. Reserve space even for texels beyond the rows passed to GL.
    if (!reserve_conversion_buffer(pixels)) {
        return false;
    }

    if (key.fmt == G_IM_FMT_RGBA && key.siz == G_IM_SIZ_16b) {
        convert_rgba16(addr, size);
    } else if (key.fmt == G_IM_FMT_IA && key.siz == G_IM_SIZ_4b) {
        convert_ia4(addr, size);
    } else if (key.fmt == G_IM_FMT_IA && key.siz == G_IM_SIZ_8b) {
        convert_ia8(addr, size);
    } else if (key.fmt == G_IM_FMT_IA && key.siz == G_IM_SIZ_16b) {
        convert_ia16(addr, size);
    } else if (key.fmt == G_IM_FMT_I && key.siz == G_IM_SIZ_4b) {
        convert_i4(addr, size);
    } else if (key.fmt == G_IM_FMT_I && key.siz == G_IM_SIZ_8b) {
        convert_i8(addr, size);
    } else if (key.fmt == G_IM_FMT_CI && key.siz == G_IM_SIZ_4b) {
        const uint16_t* palette = rdp.palette + key.palette_index * 16;
        for (uint32_t i = 0; i < size * 2; i++) {
            const uint8_t idx = (addr[i / 2] >> (4 - (i % 2) * 4)) & 0xf;
            palette_to_rgba32(palette[idx], tex_upload_buffer + 4 * i);
        }
    } else if (key.fmt == G_IM_FMT_CI && key.siz == G_IM_SIZ_8b) {
        if (!loaded.line_size_bytes || size % loaded.line_size_bytes != 0) {
            return false;
        }
        for (uint32_t i = 0, j = 0; i < size; i += loaded.line_size_bytes, j += loaded.full_image_line_size_bytes) {
            for (uint32_t x = 0; x < loaded.line_size_bytes; x++) {
                palette_to_rgba32(rdp.palette[addr[j + x]], tex_upload_buffer + 4 * (i + x));
            }
        }
    } else {
        fprintf(stderr, "Unsupported texture format %02x, size %02x\n", key.fmt, key.siz);
        return false;
    }
    // Original cutouts often have a grey transparent palette entry. Filter them like replacement tiles.
    if (key.fmt == G_IM_FMT_CI && rdp.palette_fmt != G_TT_IA16) {
        textures_bleed_transparent(tex_upload_buffer, width, height);
    }
    return gfx_rapi->upload_texture(tex_upload_buffer, width, height);
}

static bool import_texture(int i, int tile) {
    LoadedTexture& loaded_texture = rdp.loaded_texture[rdp.texture_tile[tile].tmem];
    const uint8_t fmt = rdp.texture_tile[tile].fmt;
    const uint8_t siz = rdp.texture_tile[tile].siz;
    const uint8_t palette_index = rdp.texture_tile[tile].palette;

    if (rdp.tex_lod || !loaded_texture.addr) {
        // set up miplevel 0; also acts as a catch-all for when .addr is NULL because my texture loader sucks
        loaded_texture.addr = rdp.texture_to_load.addr;
        loaded_texture.line_size_bytes = rdp.texture_tile[tile].line_size_bytes;
        loaded_texture.full_image_line_size_bytes = rdp.texture_tile[tile].line_size_bytes;
        loaded_texture.size_bytes = loaded_texture.line_size_bytes * rdp.texture_tile[tile].height;
        if (siz == G_IM_SIZ_32b) {
            // The RGBA32 tile stride counts only half the bytes in each row.
            loaded_texture.size_bytes <<= 1;
        }
    }

    TextureCacheKey key = { loaded_texture.addr, {}, fmt, siz, palette_index,
                            loaded_texture.size_bytes, rdp.texture_tile[tile].line_size_bytes };
    if (fmt == G_IM_FMT_CI) {
        key.palette_addrs[0] = rdp.palette_addrs[0];
        key.palette_addrs[1] = rdp.palette_addrs[1];
    }
    if (!key.texture_addr) {
        return false;
    }
    if (gfx_texture_cache_lookup(i, key)) {
        return true;
    }

    int phase = profile_phase(PROFILE_TEXTURES);
    profile_count(PROFILE_TEXTURE_IMPORTS, 1);
    bool uploaded = upload_texture(key, loaded_texture);
    profile_phase(phase);
    if (!uploaded) {
        // Never reuse a previous image under a failed import's key.
        TextureCacheNode* node = rendering_state.textures[i];
        rendering_state.textures[i] = nullptr;
        gfx_texture_cache.lru.erase(node->second.lru_location);
        gfx_rapi->delete_texture(node->second.texture_id);
        gfx_texture_cache.map.erase(key);
    }
    return uploaded;
}

static void gfx_normalize_vector(float v[3]) {
    float s = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (s == 0.0f)
        return;
    v[0] /= s;
    v[1] /= s;
    v[2] /= s;
}

static void gfx_triangle_normal(float normal[3], const float a[3], const float b[3], const float c[3]) {
    float ab[3], ac[3];
    for (int i = 0; i < 3; ++i) {
        ab[i] = b[i] - a[i];
        ac[i] = c[i] - a[i];
    }
    normal[0] = ab[1] * ac[2] - ab[2] * ac[1];
    normal[1] = ab[2] * ac[0] - ab[0] * ac[2];
    normal[2] = ab[0] * ac[1] - ab[1] * ac[0];
    gfx_normalize_vector(normal);
}

static void gfx_transposed_matrix_mul(float res[3], const float a[3], const float b[4][4]) {
    res[0] = a[0] * b[0][0] + a[1] * b[0][1] + a[2] * b[0][2];
    res[1] = a[0] * b[1][0] + a[1] * b[1][1] + a[2] * b[1][2];
    res[2] = a[0] * b[2][0] + a[1] * b[2][1] + a[2] * b[2][2];
}

static void calculate_normal_dir(const Light_t* light, float coeffs[3]) {
    const float light_dir[3] = { light->dir[0] / 127.f, light->dir[1] / 127.f, light->dir[2] / 127.f };

    gfx_transposed_matrix_mul(coeffs, light_dir, rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1]);
    gfx_normalize_vector(coeffs);
}

static void gfx_matrix_mul(float res[4][4], const float a[4][4], const float b[4][4]) {
    float tmp[4][4];
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            tmp[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] + a[i][3] * b[3][j];
        }
    }
    memcpy(res, tmp, sizeof(tmp));
}

static void gfx_sp_matrix(uint8_t parameters, const int32_t* addr) {
    float matrix[4][4];

#ifndef GBI_FLOATS
    // Original GBI where fixed point matrices are used
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j += 2) {
            int32_t int_part = addr[i * 2 + j / 2];
            uint32_t frac_part = addr[8 + i * 2 + j / 2];
            matrix[i][j] = (int32_t)((int_part & 0xffff0000) | (frac_part >> 16)) / 65536.0f;
            matrix[i][j + 1] = (int32_t)((int_part << 16) | (frac_part & 0xffff)) / 65536.0f;
        }
    }
#else
    // For a modified GBI where fixed point values are replaced with floats
    memcpy(matrix, addr, sizeof(matrix));
#endif

    if (parameters & G_MTX_PROJECTION) {
        if (parameters & G_MTX_LOAD) {
            // keeps dynamic lights from bleeding onto the 3D HUD elements, whose models sit near the origin
            rsp.extra_geometry_mode &= ~(G_LIT_EXT | G_GLOW_EXT | G_EYE_MASK_EXT);
            memcpy(rsp.P_matrix, matrix, sizeof(matrix));
        } else {
            gfx_matrix_mul(rsp.P_matrix, matrix, rsp.P_matrix);
        }
    } else { // G_MTX_MODELVIEW
        if ((parameters & G_MTX_PUSH) && rsp.modelview_matrix_stack_size < MODELVIEW_STACK_DEPTH) {
            ++rsp.modelview_matrix_stack_size;
            memcpy(rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1],
                   rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 2], sizeof(matrix));
        }
        if (parameters & G_MTX_LOAD) {
            memcpy(rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1], matrix, sizeof(matrix));
        } else {
            gfx_matrix_mul(rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1], matrix,
                           rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1]);
        }
        rsp.lights_changed = 1;
    }
    gfx_matrix_mul(rsp.MP_matrix, rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1], rsp.P_matrix);
}

static void gfx_sp_pop_matrix(uint32_t count) {
    while (count--) {
        if (rsp.modelview_matrix_stack_size > 1) {
            --rsp.modelview_matrix_stack_size;
            if (rsp.modelview_matrix_stack_size > 0) {
                gfx_matrix_mul(rsp.MP_matrix, rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1],
                               rsp.P_matrix);
            }
            rsp.lights_changed = true;
        }
    }
}

static float gfx_adjust_x_for_aspect_ratio(float x, float w, float aspect) {
    if (fbActive) {
        return x;
    } else {
        return (rsp.aspect_ofs * w + x) * rsp.aspect_scale / aspect;
    }
}

static float gfx_adjust_y_for_aspect_ratio(float y, float w = 1.f) {
    return fbActive ? y : (y * rsp.aspect_fit) + (rsp.aspect_rise * w);
}

static void gfx_adjust_width_height_for_scale(uint32_t& width, uint32_t& height) {
    width = std::round(width * RATIO_Y);
    height = std::round(height * RATIO_Y);
    if (width == 0) {
        width = 1;
    }
    if (height == 0) {
        height = 1;
    }
}

static uint8_t clip_xy(float x, float y, float w) {
    return (x < -w ? 1 : 0) | (x > w ? 2 : 0) | (y < -w ? 4 : 0) | (y > w ? 8 : 0);
}

static void gfx_sp_vertex(size_t n_vertices, size_t dest_index, const Vtx* vertices) {
    SUPPORT_CHECK(dest_index + n_vertices <= MAX_VERTICES);

    const int ambient = rsp.current_num_lights - 1;
    const bool two_sided = (rsp.extra_geometry_mode & G_DOUBLE_SIDED_EXT) != 0;
    int first_light = 0;
    if (n_vertices && (rsp.geometry_mode & G_LIGHTING)) {
        // The game often blacks out its first directional light. Recheck the
        // colours at each vertex load, since they can change without a new direction.
        while (first_light < ambient) {
            const auto& col = rsp.current_lights[first_light].col;
            if (col[0] || col[1] || col[2]) {
                break;
            }
            ++first_light;
        }
        if (rsp.lights_changed) {
            for (int i = 0; i < ambient; i++) {
                calculate_normal_dir(&rsp.current_lights[i], rsp.current_lights_coeffs[i]);
            }
            if (rsp.lookat_enabled) {
                calculate_normal_dir(&rsp.lookat[0], rsp.current_lookat_coeffs[0]);
                calculate_normal_dir(&rsp.lookat[1], rsp.current_lookat_coeffs[1]);
            }
            rsp.lights_changed = false;
        }
    }

    const float aspect = fbActive ? 1.f : frame_aspect();
    for (size_t i = 0; i < n_vertices; i++, dest_index++) {
        const Vtx_t* v = &vertices[i].v;
        const auto* normal = vertices[i].n.n;
        struct LoadedVertex* d = &rsp.loaded_vertices[dest_index];

        const float ox = v->ob[0], oy = v->ob[1], oz = v->ob[2];
        float clip[4];
        for (int j = 0; j < 4; ++j) {
            clip[j] = ox * rsp.MP_matrix[0][j] + oy * rsp.MP_matrix[1][j] +
                      oz * rsp.MP_matrix[2][j] + rsp.MP_matrix[3][j];
        }
        float x = clip[0], y = clip[1], z = clip[2], w = clip[3];

        x = gfx_adjust_x_for_aspect_ratio(x, w, aspect);
        y = gfx_adjust_y_for_aspect_ratio(y, w);

        d->lit = (rsp.extra_geometry_mode & G_LIT_EXT) != 0;
        if (d->lit) {
            const float (*model)[4] = rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1];
            for (int axis = 0; axis < 3; axis++) {
                d->world[axis] = ox * model[0][axis] + oy * model[1][axis] + oz * model[2][axis] + model[3][axis];
            }
        }

        int U = v->tc[0] * rsp.texture_scaling_factor.s >> 16;
        int V = v->tc[1] * rsp.texture_scaling_factor.t >> 16;

        if (rsp.geometry_mode & G_LIGHTING) {
            int r = rsp.current_lights[ambient].col[0];
            int g = rsp.current_lights[ambient].col[1];
            int b = rsp.current_lights[ambient].col[2];
            // Facing is known only at triangle submission. Shade the opposite
            // normal from the negative half of the same light dot products.
            int br = r, bg = g, bb = b;

            for (int i = first_light; i < ambient; i++) {
                float intensity = 0;
                for (int axis = 0; axis < 3; ++axis) {
                    intensity += normal[axis] * rsp.current_lights_coeffs[i][axis];
                }
                intensity /= 127.0f;
                if (intensity > 0.0f) {
                    r += intensity * rsp.current_lights[i].col[0];
                    g += intensity * rsp.current_lights[i].col[1];
                    b += intensity * rsp.current_lights[i].col[2];
                } else if (two_sided) {
                    br -= intensity * rsp.current_lights[i].col[0];
                    bg -= intensity * rsp.current_lights[i].col[1];
                    bb -= intensity * rsp.current_lights[i].col[2];
                }
            }

            if (two_sided) {
                d->back_color.r = br > 255 ? 255 : br;
                d->back_color.g = bg > 255 ? 255 : bg;
                d->back_color.b = bb > 255 ? 255 : bb;
                d->back_color.a = v->cn[3];
            }
            d->color.r = r > 255 ? 255 : r;
            d->color.g = g > 255 ? 255 : g;
            d->color.b = b > 255 ? 255 : b;

            if (rsp.geometry_mode & G_TEXTURE_GEN) {
                float dotx = 0, doty = 0;
                if (rsp.lookat_enabled) {
                    for (int axis = 0; axis < 3; ++axis) {
                        dotx += normal[axis] * rsp.current_lookat_coeffs[0][axis];
                        doty += normal[axis] * rsp.current_lookat_coeffs[1][axis];
                    }
                    dotx /= 127.0f;
                    doty /= 127.0f;
                } else {
                    dotx = normal[0] / 127.f;
                    doty = normal[1] / 127.f;
                }

                dotx = clampf(dotx, -1.0f, 1.0f);
                doty = clampf(doty, -1.0f, 1.0f);

                if (rsp.geometry_mode & G_TEXTURE_GEN_LINEAR) {
                    // Not sure exactly what formula we should use to get accurate values
                    /*dotx = (2.906921f * dotx * dotx + 1.36114f) * dotx;
                    doty = (2.906921f * doty * doty + 1.36114f) * doty;
                    dotx = (dotx + 1.0f) / 4.0f;
                    doty = (doty + 1.0f) / 4.0f;*/
                    dotx = acosf(-dotx) / TAU;
                    doty = acosf(-doty) / TAU;
                } else {
                    dotx = (dotx + 1.0f) / 4.0f;
                    doty = (doty + 1.0f) / 4.0f;
                }

                U = (int32_t)(dotx * rsp.texture_scaling_factor.s);
                V = (int32_t)(doty * rsp.texture_scaling_factor.t);
            }
        } else {
            memcpy(&d->color, v->cn, sizeof(d->color));
        }

        d->u = U;
        d->v = V;

        // trivial clip rejection
        d->clip_rej = clip_xy(x, y, w);
        // if (z < -w) d->clip_rej |= 16; // CLIP_NEAR
        if (z > w) {
            d->clip_rej |= 32; // CLIP_FAR
        }

        d->x = x;
        d->y = y;
        d->z = z;
        d->w = w;

        if (rsp.geometry_mode & G_FOG) {
            if (fabsf(w) < 0.001f) {
                // To avoid division by zero
                w = 0.001f;
            }

            float winv = 1.0f / w;
            if (winv < 0.0f) {
                winv = std::numeric_limits<int16_t>::max();
            }

            float fog_z = z * winv * rsp.fog_mul + rsp.fog_offset;
            d->fog = clampf(fog_z, 0.f, 255.f);
        } else {
            d->fog = rdp.fog_color.a;
        }

        d->color.a = v->cn[3];
    }
}

static void gfx_sp_modify_vertex(uint16_t vtx_idx, uint8_t where, uint32_t val) {
    LoadedVertex* v = &rsp.loaded_vertices[vtx_idx];
    int16_t hi = val >> 16;
    int16_t lo = val;
    if (where == G_MWO_POINT_ST) {
        v->u = hi;
        v->v = lo;
        return;
    }
    if (where != G_MWO_POINT_XYSCREEN || !rdp.vp.vscale[0] || !rdp.vp.vscale[1]) {
        return;
    }
    // Sparks supply screen positions in signed quarter pixels after projection.
    v->x = (hi - rdp.vp.vtrans[0]) * v->w / rdp.vp.vscale[0];
    v->y = (rdp.vp.vtrans[1] - lo) * v->w / rdp.vp.vscale[1];
    v->clip_rej = (v->clip_rej & ~0x0f) | clip_xy(v->x, v->y, v->w);
}

static void gfx_update_scissor(void) {
    if (memcmp(&rdp.scissor, &rendering_state.scissor, sizeof(rdp.scissor)) != 0) {
        gfx_flush();
        gfx_rapi->set_scissor(rdp.scissor.x, rdp.scissor.y, rdp.scissor.width, rdp.scissor.height);
        rendering_state.scissor = rdp.scissor;
    }
}

static bool gfx_cull_triangle(const LoadedVertex* v1, const LoadedVertex* v2, const LoadedVertex* v3,
                              bool& reverse_normal) {
    if ((rsp.extra_geometry_mode & G_NO_CLIPPING_EXT) == 0) {
        if (v1->clip_rej & v2->clip_rej & v3->clip_rej) {
            // The whole triangle lies outside the visible area
            return true;
        }
    }

    if (v1->lit || (rsp.geometry_mode & G_CULL_BOTH) || (rsp.extra_geometry_mode & G_DOUBLE_SIDED_EXT)) {
        float dx1 = v1->x / (v1->w) - v2->x / (v2->w);
        float dy1 = v1->y / (v1->w) - v2->y / (v2->w);
        float dx2 = v3->x / (v3->w) - v2->x / (v2->w);
        float dy2 = v3->y / (v3->w) - v2->y / (v2->w);
        float cross = dx1 * dy2 - dy1 * dx2;

        if ((v1->w < 0) ^ (v2->w < 0) ^ (v3->w < 0)) {
            // If one vertex lies behind the eye, negating cross will give the correct result.
            // If all vertices lie behind the eye, the triangle will be rejected anyway.
            cross = -cross;
        }
        reverse_normal = cross > 0;

        // If inverted culling is requested, negate the cross
        // if ((rsp.extra_geometry_mode & G_EX_INVERT_CULLING) == 1) {
        //     cross = -cross;
        // }

        switch (rsp.geometry_mode & G_CULL_BOTH) {
            case G_CULL_FRONT:
                if (cross <= 0) {
                    return true;
                }
                break;
            case G_CULL_BACK:
                if (cross >= 0 && !(rsp.extra_geometry_mode & G_DOUBLE_SIDED_EXT)) {
                    return true;
                }
                break;
            case G_CULL_BOTH:
                // Why is this even an option?
                return true;
        }
    }
    return false;
}

// Texture coordinates have five fraction bits. The tile shift scales
// them by another power of two, with values above ten shifting left.
static float texture_scale(uint8_t shift) {
    return shift <= 10 ? 1.f / (32 << shift) : (1 << (16 - shift)) / 32.f;
}

// Consecutive triangles in a mesh share the same pipeline setup. Keep it local
// to one display list or flat draw, never across a change of state or a sublist.
struct TriangleRun {
    bool ready = false;
    bool vertex_lit, lit;
    bool use_alpha, use_fog, use_grayscale;
    ColorCombiner* comb;
    uint32_t clamp_mask; // Two shader clamp bits per texture, S then T.
    struct {
        float scale_s, scale_t, offset_s, offset_t;
        float width, height, clamp_s, clamp_t;
    } uv[2];
    uint8_t num_inputs;
    bool used_textures[2];
    GfxClipParameters clip_parameters;

    bool prepare(bool first_vertex_lit);
    void draw(uint8_t vtx1_idx, uint8_t vtx2_idx, uint8_t vtx3_idx, bool is_rect);
};

bool TriangleRun::prepare(bool first_vertex_lit) {
    ready = false;
    vertex_lit = first_vertex_lit;

    // Primitive depth selects a strict test except for interpenetrating surfaces and decals. Native
    // triangles retain their transformed Z, rectangles take the primitive Z.
    bool primitive = rdp.other_mode_l & G_ZS_PRIM;
    bool depth_mask = rdp.other_mode_l & Z_UPD;
    DepthCompare depth_test = DEPTH_OFF;
    if ((rdp.other_mode_l & Z_CMP) && (primitive || (rsp.geometry_mode & G_ZBUFFER))) {
        depth_test = primitive && !(rdp.other_mode_l & ZMODE_INTER) ? DEPTH_LESS : DEPTH_LEQUAL;
    }

    uint8_t depth_test_and_mask = depth_test * 2 + depth_mask;
    if (depth_test_and_mask != rendering_state.depth_test_and_mask) {
        gfx_flush();
        gfx_rapi->set_depth_test_and_mask(depth_test, depth_mask);
        rendering_state.depth_test_and_mask = depth_test_and_mask;
    }

    if (rsp.depth_zfar != rendering_state.depth_zfar) {
        gfx_flush();
        gfx_rapi->set_depth_range(0.0f, rsp.depth_zfar);
        rendering_state.depth_zfar = rsp.depth_zfar;
    }

    bool zmode_decal = ((rdp.other_mode_l & 0xC00) == ZMODE_DEC) || ((rsp.extra_geometry_mode & G_DECAL_EXT) != 0);
    if (zmode_decal != rendering_state.decal_mode) {
        gfx_flush();
        gfx_rapi->set_zmode_decal(zmode_decal);
        rendering_state.decal_mode = zmode_decal;
    }

    bool edge_fill = (rsp.extra_geometry_mode & G_EDGE_FILL_EXT) != 0;
    if (edge_fill != rendering_state.edge_fill) {
        gfx_flush();
        gfx_rapi->set_edge_fill(edge_fill);
        rendering_state.edge_fill = edge_fill;
    }

    if (rdp.viewport_or_scissor_changed) {
        if (memcmp(&rdp.viewport, &rendering_state.viewport, sizeof(rdp.viewport)) != 0) {
            gfx_flush();
            gfx_rapi->set_viewport(rdp.viewport.x, rdp.viewport.y, rdp.viewport.width, rdp.viewport.height);
            rendering_state.viewport = rdp.viewport;
        }
        gfx_update_scissor();
        rdp.viewport_or_scissor_changed = false;
    }

    uint64_t cc_options = 0;
    use_alpha =
        (rdp.other_mode_l & (3 << 20)) == (G_BL_CLR_MEM << 20) && (rdp.other_mode_l & (3 << 16)) == (G_BL_1MA << 16);
    use_fog = ((rdp.other_mode_l >> 30) == G_BL_CLR_FOG) || ((rdp.other_mode_l >> 26) == G_BL_A_FOG);
    bool texture_edge = (rdp.other_mode_l & CVG_X_ALPHA) == CVG_X_ALPHA;
    bool use_noise = (rdp.other_mode_l & (3U << G_MDSFT_ALPHACOMPARE)) == G_AC_DITHER;
    bool use_2cyc = (rdp.other_mode_h & (3U << G_MDSFT_CYCLETYPE)) == G_CYC_2CYCLE;
    bool alpha_threshold = (rdp.other_mode_l & (3U << G_MDSFT_ALPHACOMPARE)) == G_AC_THRESHOLD;
    bool invisible =
        (rdp.other_mode_l & (3 << 24)) == (G_BL_0 << 24) && (rdp.other_mode_l & (3 << 20)) == (G_BL_CLR_MEM << 20);
    use_grayscale = rdp.grayscale;
    bool use_modulate = use_alpha && (rsp.extra_geometry_mode & G_MODULATE_EXT) != 0;
    bool glow = (rsp.extra_geometry_mode & G_GLOW_EXT) != 0;

    if (texture_edge) {
        use_alpha = true;
    }

    if (use_alpha) {
        cc_options |= (uint64_t)SHADER_OPT_ALPHA;
    }
    if (use_fog) {
        cc_options |= (uint64_t)SHADER_OPT_FOG;
    }
    if (texture_edge) {
        cc_options |= (uint64_t)SHADER_OPT_TEXTURE_EDGE;
    }
    if (use_noise) {
        cc_options |= (uint64_t)SHADER_OPT_NOISE;
    }
    if (use_2cyc) {
        cc_options |= (uint64_t)SHADER_OPT_2CYC;
    }
    if (alpha_threshold) {
        cc_options |= (uint64_t)SHADER_OPT_ALPHA_THRESHOLD;
    }
    if (invisible) {
        cc_options |= (uint64_t)SHADER_OPT_INVISIBLE;
    }
    if (use_grayscale) {
        cc_options |= (uint64_t)SHADER_OPT_GRAYSCALE;
    }
    if (glow && (rsp.extra_geometry_mode & G_EYE_MASK_EXT)) {
        cc_options |= SHADER_OPT_EYE_MASK;
    }

    ColorCombinerKey key;
    key.combine_mode = rdp.combine_mode;
    key.options = cc_options;

    comb = gfx_lookup_or_create_color_combiner(key);

    clamp_mask = 0;

    for (int i = 0; i < 2; i++) {
        // TODO: fix this; for now just ignore smaller mips
        const uint32_t tile = rdp.first_tile_index + (rdp.tex_lod ? rdp.tex_detail : i);
        if (comb->used_textures[i]) {
            if (rdp.textures_changed[i]) {
                gfx_flush();
                if (!import_texture(i, tile)) {
                    return false;
                }
                rdp.textures_changed[i] = false;
            }

            uint8_t cms = rdp.texture_tile[tile].cms;
            uint8_t cmt = rdp.texture_tile[tile].cmt;

            uint32_t tex_size_bytes = rdp.loaded_texture[rdp.texture_tile[tile].tmem].size_bytes;
            uint32_t line_size = rdp.texture_tile[tile].line_size_bytes;

            if (line_size == 0) {
                line_size = 1;
            }

            uint32_t height = tex_size_bytes / line_size;
            switch (rdp.texture_tile[tile].siz) {
                case G_IM_SIZ_4b:
                    line_size <<= 1;
                    break;
                case G_IM_SIZ_8b:
                    break;
                case G_IM_SIZ_16b:
                    line_size /= G_IM_SIZ_16b_LINE_BYTES;
                    break;
                case G_IM_SIZ_32b:
                    // The tile stride counts two bytes per RGBA32 texel.
                    line_size /= G_IM_SIZ_32b_LINE_BYTES;
                    height /= 2;
                    break;
            }
            const auto& tex = rdp.texture_tile[tile];
            uv[i].scale_s = texture_scale(tex.shifts);
            uv[i].scale_t = texture_scale(tex.shiftt);
            uv[i].offset_s = tex.uls / 4.0f;
            uv[i].offset_t = tex.ult / 4.0f;
            uv[i].width = line_size;
            uv[i].height = height;
            uint32_t tile_width = (tex.lrs - tex.uls + 4) / 4;
            uint32_t tile_height = (tex.lrt - tex.ult + 4) / 4;

            if ((cms & G_TX_CLAMP) && ((cms & G_TX_MIRROR) || line_size != tile_width)) {
                clamp_mask |= 1 << (2 * i);
                uv[i].clamp_s = (tile_width - 0.5f) / line_size;
                cms &= ~G_TX_CLAMP;
            }
            if ((cmt & G_TX_CLAMP) && ((cmt & G_TX_MIRROR) || height != tile_height)) {
                clamp_mask |= 1 << (2 * i + 1);
                uv[i].clamp_t = (tile_height - 0.5f) / height;
                cmt &= ~G_TX_CLAMP;
            }

            if (rendering_state.textures[i]) {
                bool linear_filter = ((rdp.other_mode_h & (3U << G_MDSFT_TEXTFILT)) != G_TF_POINT) &&
                                     (((rsp.extra_geometry_mode & G_FILTERED_EXT) != 0) ||
                                      ((rsp.geometry_mode & G_TEXTURE_GEN) != 0) ||
                                      (gfx_rapi->get_texture_filter() == FILTER_LINEAR));
                if (linear_filter != rendering_state.textures[i]->second.linear_filter ||
                    cms != rendering_state.textures[i]->second.cms || cmt != rendering_state.textures[i]->second.cmt) {
                    gfx_flush();
                    gfx_rapi->set_sampler_parameters(i, linear_filter, cms, cmt);
                    rendering_state.textures[i]->second.linear_filter = linear_filter;
                    rendering_state.textures[i]->second.cms = cms;
                    rendering_state.textures[i]->second.cmt = cmt;
                }
            }
        }
    }

    // Dynamic lighting uses the texture's RGB and would wash out the tint on intensity masks like blood and smoke.
    lit = vertex_lit && comb->used_textures[0] && (rdp.texture_tile[rdp.first_tile_index].fmt != G_IM_FMT_I);
    glow = glow && comb->used_textures[0];
    uint32_t kind = clamp_mask | (lit ? PRG_LIT : 0) | (glow ? PRG_GLOW : 0);
    struct ShaderProgram* prg = comb->prg[kind];
    if (prg == NULL) {
        comb->prg[kind] = prg = gfx_lookup_or_create_shader_program(
            comb->shader_id0, comb->shader_id1 | (clamp_mask * SHADER_OPT_TEXEL0_CLAMP_S) | (lit ? SHADER_OPT_LIT : 0) |
                                  (glow ? SHADER_OPT_GLOW : 0));
    }
    if (prg != rendering_state.shader_program) {
        gfx_flush();
        gfx_rapi->unload_shader(rendering_state.shader_program);
        gfx_rapi->load_shader(prg);
        rendering_state.shader_program = prg;
    }
    if (glow) {
        float darkness = glow_darkness();
        if (darkness != rendering_state.glow_darkness) {
            gfx_flush();
            gfx_rapi->set_glow_darkness(darkness);
            rendering_state.glow_darkness = darkness;
        }
    }
    if (use_alpha != rendering_state.alpha_blend || use_modulate != rendering_state.modulate) {
        gfx_flush();
        gfx_rapi->set_use_alpha(use_alpha, use_modulate);
        rendering_state.alpha_blend = use_alpha;
        rendering_state.modulate = use_modulate;
    }

    gfx_rapi->shader_get_info(prg, &num_inputs, used_textures);

    clip_parameters = gfx_rapi->get_clip_parameters();

    // Two tiles can alias a single texture with different sampler settings.
    ready = !comb->used_textures[1];
    return true;
}

void TriangleRun::draw(uint8_t vtx1_idx, uint8_t vtx2_idx, uint8_t vtx3_idx, bool is_rect) {
    struct LoadedVertex* v1 = &rsp.loaded_vertices[vtx1_idx];
    struct LoadedVertex* v2 = &rsp.loaded_vertices[vtx2_idx];
    struct LoadedVertex* v3 = &rsp.loaded_vertices[vtx3_idx];
    struct LoadedVertex* v_arr[3] = { v1, v2, v3 };

    bool reverse_normal = false;
    if (gfx_cull_triangle(v1, v2, v3, reverse_normal)) {
        return;
    }
    const bool back_lit = reverse_normal && (rsp.extra_geometry_mode & G_DOUBLE_SIDED_EXT) &&
                          (rsp.geometry_mode & G_LIGHTING);
    // A partial vertex load can leave a mix of lit and unlit vertices.
    if ((!ready || vertex_lit != v1->lit) && !prepare(v1->lit)) {
        return;
    }

    // The lines that fill map seams have no surface derivatives. Give them the same
    // viewer-facing normal as the triangle, before the framebuffer's optional Y flip.
    float normal[3];
    if (lit) {
        if (reverse_normal)
            gfx_triangle_normal(normal, v1->world, v3->world, v2->world);
        else
            gfx_triangle_normal(normal, v1->world, v2->world, v3->world);
    }

    for (int i = 0; i < 3; i++) {
        float z = v_arr[i]->z, w = v_arr[i]->w;
        if (rsp.extra_geometry_mode & G_NEAR_EXT) {
            z = ((z + w) * NEAR_DEPTH_SHARE) - w;
            // the second slice starts where the first ends. Both overlap the world depth range.
            if (rsp.extra_geometry_mode & G_NEAR_BEHIND_EXT) {
                z += 2.0f * NEAR_DEPTH_SHARE * w;
            }
        }
        if (clip_parameters.z_is_from_0_to_1) {
            z = (z + w) / 2.0f;
        }

        buf_vbo[buf_vbo_len++] = v_arr[i]->x;
        buf_vbo[buf_vbo_len++] = clip_parameters.invert_y ? -v_arr[i]->y : v_arr[i]->y;
        buf_vbo[buf_vbo_len++] = z;
        buf_vbo[buf_vbo_len++] = w;
        if (lit) {
            buf_vbo[buf_vbo_len++] = v_arr[i]->world[0];
            buf_vbo[buf_vbo_len++] = v_arr[i]->world[1];
            buf_vbo[buf_vbo_len++] = v_arr[i]->world[2];
            buf_vbo[buf_vbo_len++] = normal[0];
            buf_vbo[buf_vbo_len++] = normal[1];
            buf_vbo[buf_vbo_len++] = normal[2];
        }

        for (int t = 0; t < 2; t++) {
            if (!used_textures[t]) {
                continue;
            }

            float u = v_arr[i]->u * uv[t].scale_s - uv[t].offset_s;
            float v = v_arr[i]->v * uv[t].scale_t - uv[t].offset_t;

            if (!is_rect) {
                if (!(rdp.other_mode_h & G_TP_PERSP)) {
                    u *= 0.5f;
                    v *= 0.5f;
                }

                if ((rdp.other_mode_h & (3U << G_MDSFT_TEXTFILT)) != G_TF_POINT) {
                    // Linear filter adds 0.5f to the coordinates
                    u += 0.5f;
                    v += 0.5f;
                }
            }

            buf_vbo[buf_vbo_len++] = u / uv[t].width;
            buf_vbo[buf_vbo_len++] = v / uv[t].height;

            bool clampS = clamp_mask & (1 << (2 * t));
            bool clampT = clamp_mask & (1 << (2 * t + 1));

            if (clampS) {
                buf_vbo[buf_vbo_len++] = uv[t].clamp_s;
            }
#ifdef __WIIU__
            else {
                buf_vbo[buf_vbo_len++] = 0.0f;
            }
#endif
            if (clampT) {
                buf_vbo[buf_vbo_len++] = uv[t].clamp_t;
            }
#ifdef __WIIU__
            else {
                buf_vbo[buf_vbo_len++] = 0.0f;
            }
#endif
        }

        if (use_fog) {
            buf_vbo[buf_vbo_len++] = rdp.fog_color.r / 255.0f;
            buf_vbo[buf_vbo_len++] = rdp.fog_color.g / 255.0f;
            buf_vbo[buf_vbo_len++] = rdp.fog_color.b / 255.0f;
            buf_vbo[buf_vbo_len++] = v_arr[i]->fog / 255.0f; // fog factor
        }

        if (use_grayscale) {
            buf_vbo[buf_vbo_len++] = rdp.grayscale_color.r / 255.0f;
            buf_vbo[buf_vbo_len++] = rdp.grayscale_color.g / 255.0f;
            buf_vbo[buf_vbo_len++] = rdp.grayscale_color.b / 255.0f;
            buf_vbo[buf_vbo_len++] = rdp.grayscale_color.a / 255.0f; // scales output alpha when the shader uses it
        }

        for (int j = 0; j < num_inputs; j++) {
            struct RGBA* color = 0;
            struct RGBA tmp = { 0 };
            for (int k = 0; k < 1 + (use_alpha ? 1 : 0); k++) {
                switch (comb->shader_input_mapping[k][j]) {
                        // Note: CCMUX constants and ACMUX constants used here have same value, which is why this works
                        // (except LOD fraction).
                    case G_CCMUX_PRIMITIVE:
                        color = &rdp.prim_color;
                        break;
                    case G_CCMUX_SHADE:
                        color = back_lit ? &v_arr[i]->back_color : &v_arr[i]->color;
                        break;
                    case G_CCMUX_SHADE_ALPHA:
                        tmp.r = tmp.g = tmp.b = v_arr[i]->color.a;
                        color = &tmp;
                        break;
                    case G_CCMUX_ENVIRONMENT:
                        color = &rdp.env_color;
                        break;
                    case G_CCMUX_PRIMITIVE_ALPHA: {
                        tmp.r = tmp.g = tmp.b = rdp.prim_color.a;
                        color = &tmp;
                        break;
                    }
                    case G_CCMUX_ENV_ALPHA: {
                        tmp.r = tmp.g = tmp.b = rdp.env_color.a;
                        color = &tmp;
                        break;
                    }
                    case G_CCMUX_PRIM_LOD_FRAC: {
                        tmp.r = tmp.g = tmp.b = rdp.prim_lod_fraction;
                        color = &tmp;
                        break;
                    }
                    case G_CCMUX_LOD_FRACTION: {
                        if (rdp.other_mode_h & G_TL_LOD) {
                            // "Hack" that works for Bowser - Peach painting
                            float distance_frac = (v1->w - 3000.0f) / 3000.0f;
                            if (distance_frac < 0.0f) {
                                distance_frac = 0.0f;
                            }
                            if (distance_frac > 1.0f) {
                                distance_frac = 1.0f;
                            }
                            tmp.r = tmp.g = tmp.b = tmp.a = distance_frac * 255.0f;
                        } else {
                            tmp.r = tmp.g = tmp.b = tmp.a = 255;
                        }
                        color = &tmp;
                        break;
                    }
                    case G_ACMUX_PRIM_LOD_FRAC:
                        tmp.a = rdp.prim_lod_fraction;
                        color = &tmp;
                        break;
                    default:
                        memset(&tmp, 0, sizeof(tmp));
                        color = &tmp;
                        break;
                }
                if (k == 0) {
                    buf_vbo[buf_vbo_len++] = color->r / 255.0f;
                    buf_vbo[buf_vbo_len++] = color->g / 255.0f;
                    buf_vbo[buf_vbo_len++] = color->b / 255.0f;
#ifdef __WIIU__
                    // padding
                    if (!use_alpha) {
                        buf_vbo[buf_vbo_len++] = 1.0f;
                    }
#endif
                } else {
                    buf_vbo[buf_vbo_len++] = color->a / 255.0f;
                }
            }
        }

        // struct RGBA *color = &v_arr[i]->color;
        // buf_vbo[buf_vbo_len++] = color->r / 255.0f;
        // buf_vbo[buf_vbo_len++] = color->g / 255.0f;
        // buf_vbo[buf_vbo_len++] = color->b / 255.0f;
        // buf_vbo[buf_vbo_len++] = color->a / 255.0f;
    }

    if (++buf_vbo_num_tris == MAX_BUFFERED) {
        // if (++buf_vbo_num_tris == 1) {
        gfx_flush();
    }
}

static void gfx_sp_geometry_mode(uint32_t clear, uint32_t set) {
    rsp.geometry_mode &= ~clear;
    rsp.geometry_mode |= set;
}

static inline void gfx_update_aspect_mode(void) {
    const uint32_t side = rsp.aspect_mode & G_ASPECT_CENTER_EXT;
    constexpr float layout = 4.f / 3.f;
    const float aspect = frame_aspect();
    const float slack = (aspect > layout) ? (aspect / layout - 1.f) : 0.f;

    rsp.aspect_scale = rsp.aspect_mode ? ((aspect > layout) ? layout : aspect) : aspect;
    rsp.aspect_fit = (rsp.aspect_mode && (aspect < layout)) ? (aspect / layout) : 1.f;
    rsp.aspect_rise = 0.f;
    if (rsp.extra_geometry_mode & G_ASPECT_TOP_EXT) {
        rsp.aspect_rise = 1.f - rsp.aspect_fit;
    } else if (rsp.extra_geometry_mode & G_ASPECT_BOTTOM_EXT) {
        rsp.aspect_rise = rsp.aspect_fit - 1.f;
    }

    if (side == G_ASPECT_LEFT_EXT) {
        rsp.aspect_ofs = -slack;
    } else if (side == G_ASPECT_RIGHT_EXT) {
        rsp.aspect_ofs = slack;
    } else {
        rsp.aspect_ofs = 0.f;
    }

    if (side && (rsp.aspect_mode & G_ASPECT_WIDE_EXT)) {
        constexpr float c = 16.f / 9.f;
        if (aspect > c) {
            rsp.aspect_ofs *= c / aspect;
        }
    }
}

static void gfx_set_frame(float ulx, float uly, float lrx, float lry) {
    game_frame.x = ulx / SCREEN_WIDTH;
    game_frame.y = uly / SCREEN_HEIGHT;
    game_frame.width = (lrx - ulx) / SCREEN_WIDTH;
    game_frame.height = (lry - uly) / SCREEN_HEIGHT;
    gfx_update_aspect_mode();
}

static void gfx_sp_extra_geometry_mode(uint32_t clear, uint32_t set) {
    rsp.extra_geometry_mode &= ~clear;
    rsp.extra_geometry_mode |= set;
    rsp.aspect_mode = (rsp.extra_geometry_mode & G_ASPECT_MODE_EXT);
    gfx_update_aspect_mode();
}

static void gfx_adjust_viewport_or_scissor(XYWidthHeight* area, bool preserve_aspect = false) {
    if (!fbActive) {
        area->width *= RATIO_X;
        area->x *= RATIO_X;
        area->height *= RATIO_Y;
        area->y = SCREEN_HEIGHT - area->y;
        area->y *= RATIO_Y;
        if (preserve_aspect) {
            // preserve 4:3
            const float ratio = rsp.aspect_scale / frame_aspect();
            const float midx = gfx_current_dimensions.width * 0.5f;
            const float midy = gfx_current_dimensions.height * 0.5f;
            area->x = midx + (area->x - midx) * ratio;
            area->x += rsp.aspect_ofs * gfx_current_dimensions.width * 0.5f;
            area->width *= ratio;
            area->y = midy + (area->y - midy) * rsp.aspect_fit + rsp.aspect_rise * midy;
            area->height *= rsp.aspect_fit;
        }

        area->x = game_frame.x * gfx_current_dimensions.width + area->x * game_frame.width;
        area->width *= game_frame.width;
        area->y = (1.f - game_frame.y - game_frame.height) * gfx_current_dimensions.height + area->y * game_frame.height;
        area->height *= game_frame.height;

        area->x += gfx_current_game_window_viewport.x;
        area->y += gfx_current_window_dimensions.height -
                   (gfx_current_game_window_viewport.y + gfx_current_game_window_viewport.height);
    } else {
        area->width *= RATIO_Y;
        area->height *= RATIO_Y;
        area->x *= RATIO_Y;
        area->y = active_fb->second.orig_height - area->y;
        area->y *= RATIO_Y;
    }
}

static void gfx_calc_and_set_viewport(const Vp_t* viewport) {
    // The viewport center and half extents are in quarter pixels. gfx_adjust_viewport_or_scissor flips Y.
    float width = 2.0f * viewport->vscale[0] / 4.0f;
    float height = 2.0f * viewport->vscale[1] / 4.0f;
    float left = (viewport->vtrans[0] / 4.0f) - width / 2.0f;
    float bottom = (viewport->vtrans[1] / 4.0f) + height / 2.0f;

    rdp.viewport.x = left;
    rdp.viewport.y = bottom;
    rdp.viewport.width = width;
    rdp.viewport.height = height;

    rdp.vp = *viewport;
    gfx_adjust_viewport_or_scissor(&rdp.viewport);

    rdp.viewport_or_scissor_changed = true;
}

static void gfx_sp_movemem(uint8_t index, uint16_t offset, const void* data) {
    if (index == G_MV_VIEWPORT) {
        gfx_calc_and_set_viewport((const Vp_t*)data);
    } else if (index == G_MV_LIGHT) {
        const unsigned slot = offset / 24;
        if (slot < 2) {
            memcpy(&rsp.lookat[slot], data, sizeof(Light_t));
            rsp.lookat_enabled = true;
        } else if (slot - 2 < rsp.current_num_lights) {
            const unsigned light = slot - 2;
            // Last entry is ambient. It contains only the two colour words.
            size_t bytes = light + 1 == rsp.current_num_lights ? sizeof(Ambient_t) : sizeof(Light_t);
            memcpy(&rsp.current_lights[light], data, bytes);
        }
        rsp.lights_changed = true;
    }
}

static void gfx_sp_moveword(uint8_t index, uint16_t offset, uintptr_t data) {
    switch (index) {
        case G_MW_LIGHTCOL: {
            unsigned light = offset / 24;
            if (light < MAX_LIGHTS + 1) {
                auto& rgb = rsp.current_lights[light].col;
                rgb[0] = data >> 24;
                rgb[1] = data >> 16;
                rgb[2] = data >> 8;
            }
            break;
        }
        case G_MW_NUMLIGHT:
            rsp.current_num_lights = min<unsigned>(data / 24, MAX_LIGHTS) + 1;
            rsp.lights_changed = true;
            break;
        case G_MW_FOG:
            rsp.fog_mul = (int16_t)(data >> 16);
            rsp.fog_offset = (int16_t)data;
            break;
        case G_MW_SEGMENT:
            segmentPointers[(offset >> 2) & 0xf] = data;
            break;
        case G_MW_PERSPNORM:
            // the default z range is around [100, 10000]
            // data is 2 / (znear + zfar) represented as a 0.16 fixed point
            // => (znear + zfar) = (2 / (data / 65536)) = 131072 / data
            constexpr float full_range_mul = 1.f / 11000.f; // that's around the biggest value I got when testing
            if (data == 0) {
                rsp.depth_zfar = 1.f;
            } else {
                // sometimes this will overshoot 1 but GL can handle that
                rsp.depth_zfar =((131072.f * full_range_mul) / (float)data);
            }
            break;
    }
}

static void gfx_sp_texture(uint16_t sc, uint16_t tc, uint8_t level, uint8_t tile, uint8_t on) {
    rsp.texture_scaling_factor.s = sc;
    rsp.texture_scaling_factor.t = tc;
    if (rdp.first_tile_index != tile) {
        rdp.textures_changed[0] = true;
        rdp.textures_changed[1] = true;
    }

    rdp.first_tile_index = tile;
}

static void gfx_dp_set_scissor(uint32_t mode, uint32_t ulx, uint32_t uly, uint32_t lrx, uint32_t lry) {
    float left = ulx / 4.0f;
    float bottom = lry / 4.0f;
    float width = (lrx - ulx) / 4.0f;
    float height = (lry - uly) / 4.0f;

    rdp.scissor.x = left;
    rdp.scissor.y = bottom;
    rdp.scissor.width = width;
    rdp.scissor.height = height;

    gfx_adjust_viewport_or_scissor(&rdp.scissor, rsp.aspect_mode != 0);

    rdp.viewport_or_scissor_changed = true;
}

static void gfx_dp_set_texture_image(uint32_t size, uint32_t width, const void* addr) {
    rdp.texture_to_load.addr = (const uint8_t*)addr;
    rdp.texture_to_load.siz = size;
    rdp.texture_to_load.width = width;
}

static void gfx_dp_set_tile(uint8_t fmt, uint32_t siz, uint32_t line, uint32_t tmem, uint8_t tile, uint32_t palette,
                            uint32_t cmt, uint32_t maskt, uint32_t shiftt, uint32_t cms, uint32_t masks,
                            uint32_t shifts) {
    // OTRTODO:
    // SUPPORT_CHECK(tmem == 0 || tmem == 256);
    static uint32_t max_tmem = 0;
    if (cms == G_TX_WRAP && masks == G_TX_NOMASK) {
        cms = G_TX_CLAMP;
    }
    if (cmt == G_TX_WRAP && maskt == G_TX_NOMASK) {
        cmt = G_TX_CLAMP;
    }

    if (fmt == G_IM_FMT_RGBA && siz < G_IM_SIZ_16b) {
        // HACK: sometimes the game will submit G_IM_FMT_RGBA, G_IM_SIZ_8b/4b, intending it to read as CI8/CI4 with RGBA16 palette
        fmt = G_IM_FMT_CI;
    } else if (fmt == G_IM_FMT_IA && siz == G_IM_SIZ_32b) {
        // HACK: ... and sometimes it submits this, apparently intending it to be I8
        fmt = G_IM_FMT_I;
        siz = G_IM_SIZ_8b;
    }

    rdp.texture_tile[tile].palette = palette; // palette should set upper 4 bits of color index in 4b mode
    rdp.texture_tile[tile].fmt = fmt;
    rdp.texture_tile[tile].siz = siz;
    rdp.texture_tile[tile].cms = cms;
    rdp.texture_tile[tile].cmt = cmt;
    rdp.texture_tile[tile].shifts = shifts;
    rdp.texture_tile[tile].shiftt = shiftt;
    rdp.texture_tile[tile].line_size_bytes = line * 8;
    rdp.texture_tile[tile].tmem = tmem;

    rdp.textures_changed[0] = true;
    rdp.textures_changed[1] = true;
}

static void gfx_dp_set_tile_size(uint8_t tile, uint16_t uls, uint16_t ult, uint16_t lrs, uint16_t lrt) {
    rdp.texture_tile[tile].uls = uls;
    rdp.texture_tile[tile].ult = ult;
    rdp.texture_tile[tile].lrs = lrs;
    rdp.texture_tile[tile].lrt = lrt;
    rdp.texture_tile[tile].width = (lrs - uls + 4) / 4;
    rdp.texture_tile[tile].height = (lrt - ult + 4) / 4;
    rdp.textures_changed[0] = true;
    rdp.textures_changed[1] = true;
}

static void gfx_dp_load_tlut(uint8_t tile, uint32_t uls, uint32_t ult, uint32_t lrs, uint32_t lrt) {
    // SUPPORT_CHECK(tile == G_TX_LOADTILE);
    SUPPORT_CHECK(rdp.texture_to_load.siz == G_IM_SIZ_16b);
    SUPPORT_CHECK(rdp.texture_tile[tile].tmem >= 256);

    rdp.texture_tile[tile].uls = uls;
    rdp.texture_tile[tile].ult = ult;
    rdp.texture_tile[tile].lrs = lrs;
    rdp.texture_tile[tile].lrt = lrt;

    const uint32_t width = (lrs - uls + 1);
    const uint32_t height = (lrt - ult + 1);
    const uint32_t pitch = rdp.texture_to_load.width + 1;
    const uint32_t count =  width * height;
    const uint16_t *base = (const uint16_t *)rdp.texture_to_load.addr + pitch * ult + uls;

    if (rdp.texture_tile[tile].tmem == 256) {
        rdp.palette_addrs[0] = (const uint8_t *)base;
        if (count >= 256) {
            rdp.palette_addrs[1] = (const uint8_t *)(base + 128);
        }
    } else {
        rdp.palette_addrs[1] = (const uint8_t *)base;
    }

    const uint32_t palofs = rdp.texture_tile[tile].tmem - 256;
    SUPPORT_CHECK(palofs + count <= 256);

    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(base);
    for (uint32_t i = 0; i < count; ++i) {
        rdp.palette[palofs + i] = (bytes[2 * i] << 8) | bytes[2 * i + 1];
    }

    rdp.textures_changed[0] = rdp.textures_changed[1] = true;
}

static void gfx_dp_load_block(uint8_t tile, uint32_t uls, uint32_t ult, uint32_t lrs, uint32_t dxt) {
    // SUPPORT_CHECK(tile == G_TX_LOADTILE);
    SUPPORT_CHECK(uls == 0);
    SUPPORT_CHECK(ult == 0);

    // LoadBlock stores the count minus one in units of the load size, which can differ from the render size.
    uint32_t size_bytes = (lrs + 1) << rdp.texture_to_load.siz >> 1;
    LoadedTexture& loaded_texture = rdp.loaded_texture[rdp.texture_tile[tile].tmem];
    loaded_texture.size_bytes = size_bytes;
    loaded_texture.line_size_bytes = size_bytes;
    loaded_texture.full_image_line_size_bytes = size_bytes;
    loaded_texture.addr = rdp.texture_to_load.addr;

    rdp.textures_changed[0] = rdp.textures_changed[1] = true;
}

static void gfx_dp_load_tile(uint8_t tile, uint32_t uls, uint32_t ult, uint32_t lrs, uint32_t lrt) {
    SUPPORT_CHECK(tile == G_TX_LOADTILE);

    uint32_t offset_x = uls >> G_TEXTURE_IMAGE_FRAC;
    uint32_t offset_y = ult >> G_TEXTURE_IMAGE_FRAC;
    uint32_t tile_width = ((lrs - uls) >> G_TEXTURE_IMAGE_FRAC) + 1;
    uint32_t tile_height = ((lrt - ult) >> G_TEXTURE_IMAGE_FRAC) + 1;
    uint32_t full_image_width = rdp.texture_to_load.width + 1;

    uint32_t offset_x_in_bytes = offset_x << rdp.texture_to_load.siz >> 1;
    uint32_t tile_line_size_bytes = tile_width << rdp.texture_to_load.siz >> 1;
    uint32_t full_image_line_size_bytes = full_image_width << rdp.texture_to_load.siz >> 1;

    uint32_t start_offset_bytes = full_image_line_size_bytes * offset_y + offset_x_in_bytes;
    LoadedTexture& loaded_texture = rdp.loaded_texture[rdp.texture_tile[tile].tmem];
    loaded_texture.size_bytes = tile_line_size_bytes * tile_height;
    loaded_texture.full_image_line_size_bytes = full_image_line_size_bytes;
    loaded_texture.line_size_bytes = tile_line_size_bytes;
    loaded_texture.addr = rdp.texture_to_load.addr + start_offset_bytes;

    rdp.texture_tile[tile].uls = uls;
    rdp.texture_tile[tile].ult = ult;
    rdp.texture_tile[tile].lrs = lrs;
    rdp.texture_tile[tile].lrt = lrt;
    rdp.texture_tile[tile].width = ((lrs - uls) >> G_TEXTURE_IMAGE_FRAC) + 1;
    rdp.texture_tile[tile].height = ((lrt - ult) >> G_TEXTURE_IMAGE_FRAC) + 1;

    rdp.textures_changed[0] = rdp.textures_changed[1] = true;
}

/*static uint8_t color_comb_component(uint32_t v) {
    switch (v) {
        case G_CCMUX_TEXEL0:
            return CC_TEXEL0;
        case G_CCMUX_TEXEL1:
            return CC_TEXEL1;
        case G_CCMUX_PRIMITIVE:
            return CC_PRIM;
        case G_CCMUX_SHADE:
            return CC_SHADE;
        case G_CCMUX_ENVIRONMENT:
            return CC_ENV;
        case G_CCMUX_TEXEL0_ALPHA:
            return CC_TEXEL0A;
        case G_CCMUX_LOD_FRACTION:
            return CC_LOD;
        default:
            return CC_0;
    }
}

static inline uint32_t color_comb(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    return color_comb_component(a) |
           (color_comb_component(b) << 3) |
           (color_comb_component(c) << 6) |
           (color_comb_component(d) << 9);
}

static void gfx_dp_set_combine_mode(uint32_t rgb, uint32_t alpha) {
    rdp.combine_mode = rgb | (alpha << 12);
}*/

static void gfx_dp_set_combine_mode(uint32_t rgb, uint32_t alpha, uint32_t rgb_cyc2, uint32_t alpha_cyc2) {
    rdp.combine_mode = rgb | (alpha << 16) | ((uint64_t)rgb_cyc2 << 28) | ((uint64_t)alpha_cyc2 << 44);
}

static inline uint32_t color_comb(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    return (a & 0xf) | ((b & 0xf) << 4) | ((c & 0x1f) << 8) | ((d & 7) << 13);
}

static inline uint32_t alpha_comb(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    return (a & 7) | ((b & 7) << 3) | ((c & 7) << 6) | ((d & 7) << 9);
}

static void gfx_dp_set_grayscale_color(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    rdp.grayscale_color.r = r;
    rdp.grayscale_color.g = g;
    rdp.grayscale_color.b = b;
    rdp.grayscale_color.a = a;
}

static void gfx_dp_set_env_color(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    rdp.env_color.r = r;
    rdp.env_color.g = g;
    rdp.env_color.b = b;
    rdp.env_color.a = a;
}

static void gfx_dp_set_prim_color(uint8_t m, uint8_t l, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    rdp.prim_lod_fraction = l;
    rdp.prim_color.r = r;
    rdp.prim_color.g = g;
    rdp.prim_color.b = b;
    rdp.prim_color.a = a;
    rdp.fill_color.r = r;
    rdp.fill_color.g = g;
    rdp.fill_color.b = b;
    rdp.fill_color.a = a;
}

static void gfx_dp_set_fog_color(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    rdp.fog_color.r = r;
    rdp.fog_color.g = g;
    rdp.fog_color.b = b;
    rdp.fog_color.a = a;
}

static void gfx_dp_set_fill_color(uint32_t packed_color) {
    static_assert(sizeof(rdp.fill_color) == IMAGE_RGBA32_BYTES);
    image_colour_rgba32((uint16_t)packed_color, reinterpret_cast<uint8_t*>(&rdp.fill_color));
}

// X and Y range from -1 to 1 across the view. An optional plane matrix projects the shape before aspect correction.
static void gfx_place_flat(struct LoadedVertex* vertex, float x, float y, float z) {
    float w = 1.0f;

    if (rsp.plane != nullptr) {
        const float (*m)[4] = rsp.plane;
        const float px = x * m[0][0] + y * m[1][0] + m[3][0];
        const float py = x * m[0][1] + y * m[1][1] + m[3][1];

        w = x * m[0][3] + y * m[1][3] + m[3][3];
        x = px;
        y = py;
    }
    vertex->x = gfx_adjust_x_for_aspect_ratio(x, w, fbActive ? 1.f : frame_aspect());
    vertex->y = gfx_adjust_y_for_aspect_ratio(y, w);
    vertex->z = z * w;
    vertex->w = w;
}

// Flat shapes use the whole view, without lighting or culling.
static void gfx_flat_begin(struct XYWidthHeight* viewport_saved, uint32_t* geometry_mode_saved) {

    *viewport_saved = rdp.viewport;
    *geometry_mode_saved = rsp.geometry_mode;
    rdp.viewport = {0, (int16_t)SCREEN_HEIGHT, (uint32_t)SCREEN_WIDTH, (uint32_t)SCREEN_HEIGHT};
    gfx_adjust_viewport_or_scissor(&rdp.viewport);
    rdp.viewport_or_scissor_changed = true;
    rsp.geometry_mode = 0;
}

static void gfx_flat_end(struct XYWidthHeight viewport_saved, uint32_t geometry_mode_saved) {
    rsp.geometry_mode = geometry_mode_saved;
    rdp.viewport = viewport_saved;
    rdp.viewport_or_scissor_changed = true;
}

static void gfx_draw_rectangle(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry) {
    uint32_t saved_other_mode_h = rdp.other_mode_h;
    uint32_t cycle_type = (rdp.other_mode_h & (3U << G_MDSFT_CYCLETYPE));

    if (cycle_type == G_CYC_COPY || gfx_crisp_rectangles) {
        rdp.other_mode_h = (rdp.other_mode_h & ~(3U << G_MDSFT_TEXTFILT)) | G_TF_POINT;
    }

    // Rectangle edges are in quarter pixels. Wide commands also allow negative coordinates.
    float ulxf = ulx;
    float ulyf = uly;
    float lrxf = lrx;
    float lryf = lry;

    ulxf = ulxf / (4.0f * HALF_SCREEN_WIDTH) - 1.0f;
    ulyf = -(ulyf / (4.0f * HALF_SCREEN_HEIGHT)) + 1.0f;
    lrxf = lrxf / (4.0f * HALF_SCREEN_WIDTH) - 1.0f;
    lryf = -(lryf / (4.0f * HALF_SCREEN_HEIGHT)) + 1.0f;

    struct LoadedVertex* ul = &rsp.loaded_vertices[MAX_VERTICES + 0];
    struct LoadedVertex* ll = &rsp.loaded_vertices[MAX_VERTICES + 1];
    struct LoadedVertex* lr = &rsp.loaded_vertices[MAX_VERTICES + 2];
    struct LoadedVertex* ur = &rsp.loaded_vertices[MAX_VERTICES + 3];

    const bool prim_depth = (rdp.other_mode_l & G_ZS_PRIM) && rdp.vp.vscale[2];
    const float Z = prim_depth ? (rdp.primitive_z - rdp.vp.vtrans[2]) / rdp.vp.vscale[2] : -1.0f;

    gfx_place_flat(ul, ulxf, ulyf, Z);
    gfx_place_flat(ll, ulxf, lryf, Z);
    gfx_place_flat(lr, lrxf, lryf, Z);
    gfx_place_flat(ur, lrxf, ulyf, Z);

    struct XYWidthHeight viewport_saved;
    uint32_t geometry_mode_saved;

    TriangleRun run;
    gfx_flat_begin(&viewport_saved, &geometry_mode_saved);
    run.draw(MAX_VERTICES + 0, MAX_VERTICES + 1, MAX_VERTICES + 3, true);
    run.draw(MAX_VERTICES + 1, MAX_VERTICES + 2, MAX_VERTICES + 3, true);
    gfx_flat_end(viewport_saved, geometry_mode_saved);

    if (cycle_type == G_CYC_COPY || gfx_crisp_rectangles) {
        rdp.other_mode_h = saved_other_mode_h;
    }
}

// Four (x, y) pairs in native pixels, ordered around the perimeter.
static void gfx_draw_quads(const float (*corners)[8], uint32_t count) {
    struct XYWidthHeight viewport_saved;
    uint32_t geometry_mode_saved;

    TriangleRun run;
    gfx_flat_begin(&viewport_saved, &geometry_mode_saved);
    for (uint32_t quad = 0; quad < count; quad++) {
        for (int corner = 0; corner < 4; corner++) {
            struct LoadedVertex* vertex = &rsp.loaded_vertices[MAX_VERTICES + corner];

            gfx_place_flat(vertex, corners[quad][corner * 2] / HALF_SCREEN_WIDTH - 1.0f,
                           1.0f - corners[quad][corner * 2 + 1] / HALF_SCREEN_HEIGHT, -1.0f);
        }
        run.draw(MAX_VERTICES + 0, MAX_VERTICES + 1, MAX_VERTICES + 3, true);
        run.draw(MAX_VERTICES + 1, MAX_VERTICES + 2, MAX_VERTICES + 3, true);
    }

    gfx_flat_end(viewport_saved, geometry_mode_saved);
}

// Each corner stores (x, y) in native pixels and (s, t) in 1/32 texel units before tile shifts.
static void gfx_draw_flat_triangles(const float (*corners)[12], uint32_t count) {
    struct XYWidthHeight viewport_saved;
    uint32_t geometry_mode_saved;

    TriangleRun run;
    gfx_flat_begin(&viewport_saved, &geometry_mode_saved);
    for (uint32_t triangle = 0; triangle < count; triangle++) {
        for (int corner = 0; corner < 3; corner++) {
            struct LoadedVertex* vertex = &rsp.loaded_vertices[MAX_VERTICES + corner];
            const float* at = &corners[triangle][corner * 4];

            gfx_place_flat(vertex, at[0] / HALF_SCREEN_WIDTH - 1.0f, 1.0f - at[1] / HALF_SCREEN_HEIGHT, -1.0f);
            vertex->u = at[2];
            vertex->v = at[3];
        }
        run.draw(MAX_VERTICES + 0, MAX_VERTICES + 1, MAX_VERTICES + 2, true);
    }

    gfx_flat_end(viewport_saved, geometry_mode_saved);
}

static void gfx_dp_texture_rectangle(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry, uint8_t tile, int16_t uls,
                                     int16_t ult, int16_t dsdx, int16_t dtdy, bool flip) {
    uint64_t saved_combine_mode = rdp.combine_mode;
    if ((rdp.other_mode_h & (3U << G_MDSFT_CYCLETYPE)) == G_CYC_COPY) {
        // Per RDP Command Summary Set Tile's shift s and this dsdx should be set to 4 texels
        // Divide by 4 to get 1 instead
        dsdx >>= 2;

        // Color combiner is turned off in copy mode
        gfx_dp_set_combine_mode(color_comb(0, 0, 0, G_CCMUX_TEXEL0), alpha_comb(0, 0, 0, G_ACMUX_TEXEL0), 0, 0);

        // The right and bottom edges are inclusive in this mode.
        lrx += 1 << 2;
        lry += 1 << 2;
    }

    // uls and ult are S10.5
    // dsdx and dtdy are S5.10
    // lrx, lry, ulx, uly are in quarter pixels
    // lrs, lrt are S10.5

    const int16_t width = flip ? lry - uly : lrx - ulx;
    const int16_t height = flip ? lrx - ulx : lry - uly;
    const float lrs = ((uls << 7) + dsdx * width) >> 7;
    const float lrt = ((ult << 7) + dtdy * height) >> 7;

    struct LoadedVertex* ul = &rsp.loaded_vertices[MAX_VERTICES + 0];
    struct LoadedVertex* ll = &rsp.loaded_vertices[MAX_VERTICES + 1];
    struct LoadedVertex* lr = &rsp.loaded_vertices[MAX_VERTICES + 2];
    struct LoadedVertex* ur = &rsp.loaded_vertices[MAX_VERTICES + 3];
    ul->u = uls;
    ul->v = ult;
    lr->u = lrs;
    lr->v = lrt;
    if (!flip) {
        ll->u = uls;
        ll->v = lrt;
        ur->u = lrs;
        ur->v = ult;
    } else {
        ll->u = lrs;
        ll->v = ult;
        ur->u = uls;
        ur->v = lrt;
    }

    uint8_t saved_tile = rdp.first_tile_index;
    if (saved_tile != tile) {
        rdp.textures_changed[0] = true;
        rdp.textures_changed[1] = true;
    }
    rdp.first_tile_index = tile;

    gfx_draw_rectangle(ulx, uly, lrx, lry);
    if (saved_tile != tile) {
        rdp.textures_changed[0] = true;
        rdp.textures_changed[1] = true;
    }
    rdp.first_tile_index = saved_tile;
    rdp.combine_mode = saved_combine_mode;
}

static void gfx_dp_image_rectangle(int32_t tile, int32_t w, int32_t h,
                                   int32_t ulx, int32_t uly, int16_t uls, int16_t ult,
                                   int32_t lrx, int32_t lry, int16_t lrs, int16_t lrt) {
    uint64_t saved_combine_mode = rdp.combine_mode;

    struct LoadedVertex* ul = &rsp.loaded_vertices[MAX_VERTICES + 0];
    struct LoadedVertex* ll = &rsp.loaded_vertices[MAX_VERTICES + 1];
    struct LoadedVertex* lr = &rsp.loaded_vertices[MAX_VERTICES + 2];
    struct LoadedVertex* ur = &rsp.loaded_vertices[MAX_VERTICES + 3];
    ul->u = uls * 32;
    ul->v = ult * 32;
    lr->u = lrs * 32;
    lr->v = lrt * 32;
    ll->u = uls * 32;
    ll->v = lrt * 32;
    ur->u = lrs * 32;
    ur->v = ult * 32;

    if (w <= 0 || h <= 0) {
        return;
    }
    // ensure we have the correct texture size
    rdp.texture_tile[tile].line_size_bytes = w << min(rdp.texture_tile[tile].siz, (uint8_t)G_IM_SIZ_16b) >> 1;
    rdp.texture_tile[tile].width = w;
    rdp.texture_tile[tile].height = h;
    rdp.texture_tile[tile].cms = 0;
    rdp.texture_tile[tile].cmt = 0;
    rdp.texture_tile[tile].shifts = 0;
    rdp.texture_tile[tile].shiftt = 0;
    auto& loadtex = rdp.loaded_texture[rdp.texture_tile[tile].tmem];
    loadtex.full_image_line_size_bytes = loadtex.line_size_bytes = rdp.texture_tile[tile].line_size_bytes;
    loadtex.size_bytes =
        loadtex.line_size_bytes * h * ((rdp.texture_tile[tile].siz == G_IM_SIZ_32b) ? 2 : 1);

    uint8_t saved_tile = rdp.first_tile_index;
    if (saved_tile != tile) {
        rdp.textures_changed[0] = true;
        rdp.textures_changed[1] = true;
    }
    rdp.first_tile_index = tile;

    gfx_draw_rectangle(ulx, uly, lrx, lry);
    if (saved_tile != tile) {
        rdp.textures_changed[0] = true;
        rdp.textures_changed[1] = true;
    }
    rdp.first_tile_index = saved_tile;

    rdp.combine_mode = saved_combine_mode;
}

static void gfx_dp_fill_rectangle(int32_t ulx, int32_t uly, int32_t lrx, int32_t lry) {
    if (rdp.color_image_address == rdp.z_buf_address) {
        // Both depth fills cover the native screen. The frame clear handles the first one.
        // The character preview needs fresh depth in just its own view.
        gfx_flush();
        if (rendering_state.depth_written) {
            gfx_update_scissor();
            gfx_rapi->clear_depth();
        }
        return;
    }
    uint32_t mode = (rdp.other_mode_h & (3U << G_MDSFT_CYCLETYPE));

    // OTRTODO: This is a bit of a hack for widescreen screen fades, but it'll work for now...
    if (ulx == 0 && uly == 0 && lrx == 319 * 4 && lry == 239 * 4) {
        ulx = -1024;
        uly = -1024;
        lrx = 2048;
        lry = 2048;
    }

    if (mode == G_CYC_COPY || mode == G_CYC_FILL) {
        // The right and bottom edges are inclusive in this mode.
        lrx += 1 << 2;
        lry += 1 << 2;
    }

    for (int i = MAX_VERTICES; i < MAX_VERTICES + 4; i++) {
        struct LoadedVertex* v = &rsp.loaded_vertices[i];
        v->color = rdp.fill_color;
    }

    uint64_t saved_combine_mode = rdp.combine_mode;

    if (mode == G_CYC_FILL) {
        gfx_dp_set_combine_mode(color_comb(0, 0, 0, G_CCMUX_SHADE), alpha_comb(0, 0, 0, G_ACMUX_SHADE), 0, 0);
    }

    gfx_draw_rectangle(ulx, uly, lrx, lry);
    rdp.combine_mode = saved_combine_mode;
}

static void gfx_dp_set_z_image(void* z_buf_address) {
    rdp.z_buf_address = z_buf_address;
}

static void gfx_dp_set_color_image(uint32_t format, uint32_t size, uint32_t width, void* address) {
    rdp.color_image_address = address;
}

static void gfx_sp_set_other_mode(uint32_t shift, uint32_t num_bits, uint64_t mode) {
    uint64_t mask = (((uint64_t)1 << num_bits) - 1) << shift;
    uint64_t om = rdp.other_mode_l | ((uint64_t)rdp.other_mode_h << 32);
    om = (om & ~mask) | mode;
    rdp.other_mode_l = (uint32_t)om;
    rdp.other_mode_h = (uint32_t)(om >> 32);
    rdp.palette_fmt = rdp.other_mode_h & (3U << G_MDSFT_TEXTLUT);
    rdp.tex_lod = (rdp.other_mode_h & G_TL_LOD) != 0;
    rdp.tex_detail = (rdp.other_mode_h & (2U << G_MDSFT_TEXTDETAIL)) == G_TD_DETAIL;
}

static void gfx_dp_set_other_mode(uint32_t h, uint32_t l) {
    rdp.other_mode_l = l;
    gfx_sp_set_other_mode(32, 32, (uint64_t)h << 32);
}

static inline void *seg_addr(uintptr_t w1) {
    // all segmented addresses have the least significant bit set
    if (w1 & 1) {
        // seg 0 is reserved and doesn't count here
        const uintptr_t seg = (w1 & 0x0f000000) >> 24;
        if (seg && segmentPointers[seg]) {
            const uintptr_t addr = (w1 & 0x00fffffe);
            return (void *)(segmentPointers[seg] + addr);
        }
    }
    return (void *)w1;
}

static void gfx_run_dl(Gfx* cmd) {
    TriangleRun run;
    for (;;) {
        uint32_t opcode = cmd->words.w0 >> 24;
        // Only vertex and triangle commands can continue a run.
        switch (opcode) {
            case G_VTX:
            case G_MODIFYVTX:
            case (uint8_t)G_TRI1:
#ifdef G_TRI2
            case (uint8_t)G_TRI2:
#endif
#ifdef G_QUAD
            case G_QUAD:
#endif
                break;
            default:
                run.ready = false;
        }

        switch (opcode) {
                // RSP commands:
            case G_NOOP:
                break;
            case G_MTX: {
#ifdef F3DEX_GBI_2
                gfx_sp_matrix(C0(0, 8) ^ G_MTX_PUSH, (const int32_t*)seg_addr(cmd->words.w1));
#else
                gfx_sp_matrix(C0(16, 8), (const int32_t*)seg_addr(cmd->words.w1));
#endif
                break;
            }
            case (uint8_t)G_POPMTX:
#ifdef F3DEX_GBI_2
                gfx_sp_pop_matrix(cmd->words.w1 / 64);
#else
                gfx_sp_pop_matrix(1);
#endif
                break;
            case G_MOVEMEM:
#ifdef F3DEX_GBI_2
                gfx_sp_movemem(C0(0, 8), C0(8, 8) * 8, seg_addr(cmd->words.w1));
#else
                gfx_sp_movemem(C0(16, 8), 0, seg_addr(cmd->words.w1));
#endif
                break;
            case (uint8_t)G_MOVEWORD:
#ifdef F3DEX_GBI_2
                gfx_sp_moveword(C0(16, 8), C0(0, 16), cmd->words.w1);
#else
                gfx_sp_moveword(C0(0, 8), C0(8, 16), cmd->words.w1);
#endif
                break;
            case (uint8_t)G_TEXTURE:
#ifdef F3DEX_GBI_2
                gfx_sp_texture(C1(16, 16), C1(0, 16), C0(11, 3), C0(8, 3), C0(1, 7));
#else
                gfx_sp_texture(C1(16, 16), C1(0, 16), C0(11, 3), C0(8, 3), C0(0, 8));
#endif
                break;
            case G_VTX:
#ifdef F3DEX_GBI_2
                gfx_sp_vertex(C0(12, 8), C0(1, 7) - C0(12, 8), (const Vtx*)seg_addr(cmd->words.w1));
#elif defined(F3DEX_GBI) || defined(F3DLP_GBI)
                gfx_sp_vertex(C0(10, 6), C0(16, 8) / 2, (const Vtx*)seg_addr(cmd->words.w1));
#else
                gfx_sp_vertex(C0(0, 16) / sizeof(Vtx), C0(16, 4), (const Vtx*)seg_addr(cmd->words.w1));
#endif
                break;
            case G_MODIFYVTX:
                gfx_sp_modify_vertex(C0(1, 15), C0(16, 8), cmd->words.w1);
                break;
            case G_DL:
                if (C0(16, 1) == 0) {
                    // Push return address
                    Gfx* subGFX = (Gfx*)seg_addr(cmd->words.w1);

                    if (subGFX != nullptr) {
                        gfx_run_dl(subGFX);
                    }
                } else {
                    cmd = (Gfx*)seg_addr(cmd->words.w1);
                    continue;
                }
                break;
            case (uint8_t)G_ENDDL:
                return;
#ifdef F3DEX_GBI_2
            case G_GEOMETRYMODE:
                gfx_sp_geometry_mode(~C0(0, 24), cmd->words.w1);
                break;
#else
            case (uint8_t)G_SETGEOMETRYMODE:
                gfx_sp_geometry_mode(0, cmd->words.w1);
                break;
            case (uint8_t)G_CLEARGEOMETRYMODE:
                gfx_sp_geometry_mode(cmd->words.w1, 0);
                break;
#endif
            case G_EXTRAGEOMETRYMODE_EXT:
                gfx_sp_extra_geometry_mode(~C0(0, 24), cmd->words.w1);
                break;
            case (uint8_t)G_TRI1:
#ifdef F3DEX_GBI_2
                run.draw(C0(16, 8) / 2, C0(8, 8) / 2, C0(0, 8) / 2, false);
#elif defined(F3DEX_GBI) || defined(F3DLP_GBI)
                run.draw(C1(16, 8) / 2, C1(8, 8) / 2, C1(0, 8) / 2, false);
#else
                run.draw(C1(16, 8) / 10, C1(8, 8) / 10, C1(0, 8) / 10, false);
#endif
                break;
#ifdef F3DEX_GBI_2
            case G_QUAD: {
                [[fallthrough]];
            }
#endif
#if defined(F3DEX_GBI) || defined(F3DLP_GBI)
            case (uint8_t)G_TRI2:
                run.draw(C0(16, 8) / 2, C0(8, 8) / 2, C0(0, 8) / 2, false);
                run.draw(C1(16, 8) / 2, C1(8, 8) / 2, C1(0, 8) / 2, false);
                break;
#endif
            case (uint8_t)G_SETOTHERMODE_L:
#ifdef F3DEX_GBI_2
                gfx_sp_set_other_mode(31 - C0(8, 8) - C0(0, 8), C0(0, 8) + 1, cmd->words.w1);
#else
                gfx_sp_set_other_mode(C0(8, 8), C0(0, 8), cmd->words.w1);
#endif
                break;
            case (uint8_t)G_SETOTHERMODE_H:
#ifdef F3DEX_GBI_2
                gfx_sp_set_other_mode(63 - C0(8, 8) - C0(0, 8), C0(0, 8) + 1, (uint64_t)cmd->words.w1 << 32);
#else
                gfx_sp_set_other_mode(C0(8, 8) + 32, C0(0, 8), (uint64_t)cmd->words.w1 << 32);
#endif
                break;

            // RDP Commands:
            case G_SETTIMG: {
                gfx_dp_set_texture_image(C0(19, 2), C0(0, 10), seg_addr(cmd->words.w1));
                break;
            }
            case G_SETTIMG_FB_EXT:
                gfx_flush();
                gfx_rapi->select_texture_fb(cmd->words.w1);
                rdp.textures_changed[0] = false;
                rdp.textures_changed[1] = false;
                break;
            case G_SETGRAYSCALE_EXT:
                rdp.grayscale = cmd->words.w1;
                break;
            case G_WARP_EXT:
                gfx_flush();
                gfx_rapi->warp(rdp.scissor.x, rdp.scissor.y, rdp.scissor.width, rdp.scissor.height,
                               C0(0, 8) / 255.0f);
                break;
            case G_LOADBLOCK:
                gfx_dp_load_block(C1(24, 3), C0(12, 12), C0(0, 12), C1(12, 12), C1(0, 12));
                break;
            case G_LOADTILE:
                gfx_dp_load_tile(C1(24, 3), C0(12, 12), C0(0, 12), C1(12, 12), C1(0, 12));
                break;
            case G_SETTILE:
                gfx_dp_set_tile(C0(21, 3), C0(19, 2), C0(9, 9), C0(0, 9), C1(24, 3), C1(20, 4), C1(18, 2), C1(14, 4),
                                C1(10, 4), C1(8, 2), C1(4, 4), C1(0, 4));
                break;
            case G_SETTILESIZE:
                gfx_dp_set_tile_size(C1(24, 3), C0(12, 12), C0(0, 12), C1(12, 12), C1(0, 12));
                break;
            case G_LOADTLUT:
                gfx_dp_load_tlut(C1(24, 3), C0(14, 10), C0(2, 10), C1(14, 10), C1(2, 10));
                break;
            case G_SETENVCOLOR:
                gfx_dp_set_env_color(C1(24, 8), C1(16, 8), C1(8, 8), C1(0, 8));
                break;
            case G_SETPRIMCOLOR:
                gfx_dp_set_prim_color(C0(8, 8), C0(0, 8), C1(24, 8), C1(16, 8), C1(8, 8), C1(0, 8));
                break;
            case G_SETFOGCOLOR:
                gfx_dp_set_fog_color(C1(24, 8), C1(16, 8), C1(8, 8), C1(0, 8));
                break;
            case G_SETFILLCOLOR:
                gfx_dp_set_fill_color(cmd->words.w1);
                break;
            case G_SETINTENSITY_EXT:
                gfx_dp_set_grayscale_color(C1(24, 8), C1(16, 8), C1(8, 8), C1(0, 8));
                break;
            case G_SETCOMBINE:
                gfx_dp_set_combine_mode(color_comb(C0(20, 4), C1(28, 4), C0(15, 5), C1(15, 3)),
                                        alpha_comb(C0(12, 3), C1(12, 3), C0(9, 3), C1(9, 3)),
                                        color_comb(C0(5, 4), C1(24, 4), C0(0, 5), C1(6, 3)),
                                        alpha_comb(C1(21, 3), C1(3, 3), C1(18, 3), C1(0, 3)));
                break;
            // G_SETPRIMCOLOR, G_CCMUX_PRIMITIVE, G_ACMUX_PRIMITIVE, is used by Goddard
            // G_CCMUX_TEXEL1, LOD_FRACTION is used in Bowser room 1
            case G_TEXRECT:
            case G_TEXRECTFLIP: {
                int32_t lrx, lry, tile, ulx, uly;
                uint32_t uls, ult, dsdx, dtdy;
#ifdef F3DEX_GBI_2E
                lrx = (int32_t)(C0(0, 24) << 8) >> 8;
                lry = (int32_t)(C1(0, 24) << 8) >> 8;
                tile = C1(24, 3);
                ++cmd;
                ulx = (int32_t)(C0(0, 24) << 8) >> 8;
                uly = (int32_t)(C1(0, 24) << 8) >> 8;
                ++cmd;
                uls = C0(16, 16);
                ult = C0(0, 16);
                dsdx = C1(16, 16);
                dtdy = C1(0, 16);
#else
                lrx = C0(12, 12);
                lry = C0(0, 12);
                tile = C1(24, 3);
                ulx = C1(12, 12);
                uly = C1(0, 12);
                ++cmd;
                uls = C1(16, 16);
                ult = C1(0, 16);
                ++cmd;
                dsdx = C1(16, 16);
                dtdy = C1(0, 16);
#endif
                gfx_dp_texture_rectangle(ulx, uly, lrx, lry, tile, uls, ult, dsdx, dtdy, opcode == G_TEXRECTFLIP);
                break;
            }
            case G_FILLRECT:
#ifdef F3DEX_GBI_2E
            {
                int32_t lrx, lry, ulx, uly;
                lrx = (int32_t)(C0(0, 24) << 8) >> 8;
                lry = (int32_t)(C1(0, 24) << 8) >> 8;
                ++cmd;
                ulx = (int32_t)(C0(0, 24) << 8) >> 8;
                uly = (int32_t)(C1(0, 24) << 8) >> 8;
                gfx_dp_fill_rectangle(ulx, uly, lrx, lry);
                break;
            }
#else
                gfx_dp_fill_rectangle(C1(12, 12), C1(0, 12), C0(12, 12), C0(0, 12));
                break;
#endif
            case G_FILLRECT_WIDE_EXT: {
                int32_t lrx, lry, ulx, uly;
                lrx = (int32_t)(C0(0, 24) << 8) >> 8;
                lry = (int32_t)(C1(0, 24) << 8) >> 8;
                ++cmd;
                ulx = (int32_t)(C0(0, 24) << 8) >> 8;
                uly = (int32_t)(C1(0, 24) << 8) >> 8;
                gfx_dp_fill_rectangle(ulx, uly, lrx, lry);
                break;
            }
            case G_TEXRECT_WIDE_EXT: {
                int32_t lrx, lry, tile, ulx, uly;
                uint32_t uls, ult, dsdx, dtdy;
                bool flip;
                lrx = (int32_t)((C0(0, 24) << 8)) >> 8;
                lry = (int32_t)((C1(0, 24) << 8)) >> 8;
                tile = C1(24, 3);
                flip = C1(27, 1);
                ++cmd;
                ulx = (int32_t)((C0(0, 24) << 8)) >> 8;
                uly = (int32_t)((C1(0, 24) << 8)) >> 8;
                ++cmd;
                uls = C0(16, 16);
                ult = C0(0, 16);
                dsdx = C1(16, 16);
                dtdy = C1(0, 16);
                gfx_dp_texture_rectangle(ulx, uly, lrx, lry, tile, uls, ult, dsdx, dtdy, flip);
                break;
            }
            case G_IMAGERECT_EXT: {
                int16_t tile, iw, ih;
                int16_t x0, y0, s0, t0;
                int16_t x1, y1, s1, t1;
                tile = C0(0, 3);
                iw = C1(16, 16);
                ih = C1(0, 16);
                ++cmd;
                x0 = C0(16, 16);
                y0 = C0(0, 16);
                s0 = C1(16, 16);
                t0 = C1(0, 16);
                ++cmd;
                x1 = C0(16, 16);
                y1 = C0(0, 16);
                s1 = C1(16, 16);
                t1 = C1(0, 16);
                gfx_dp_image_rectangle(tile, iw, ih, x0, y0, s0, t0, x1, y1, s1, t1);
                break;
            }
            case G_SETSCISSOR:
                gfx_dp_set_scissor(C1(24, 2), C0(12, 12), C0(0, 12), C1(12, 12), C1(0, 12));
                break;
            case G_SETZIMG:
                gfx_dp_set_z_image(seg_addr(cmd->words.w1));
                break;
            case G_SETCIMG:
                gfx_dp_set_color_image(C0(21, 3), C0(19, 2), C0(0, 11), seg_addr(cmd->words.w1));
                break;
            case G_SETFB_EXT:
                gfx_flush();
                if (cmd->words.w1) {
                    // don't care about noise here
                    gfx_set_framebuffer(cmd->words.w1, 1.f);
                    fbActive = true;
                } else {
                    gfx_reset_framebuffer();
                    fbActive = false;
                }
                break;
            case G_COPYFB_EXT:
                gfx_copy_framebuffer(C0(11, 11), C0(0, 11), (int16_t)C1(16, 16), (int16_t)C1(0, 16), C0(22, 1));
                break;
            case G_RDPSETOTHERMODE:
                gfx_dp_set_other_mode(C0(0, 24), cmd->words.w1);
                break;
            case G_INVALTEXCACHE_EXT:
                if (cmd->words.w1) {
                    gfx_texture_cache_delete((const uint8_t *)seg_addr(cmd->words.w1));
                } else {
                    gfx_texture_cache_clear();
                }
                break;
            case (uint8_t)G_RDPHALF_1:
            case (uint8_t)G_RDPHALF_2:
                break;
            case G_RDPFLUSH_EXT:
                gfx_flush();
                break;
            case G_QUADS_EXT:
                gfx_draw_quads((const float (*)[8])cmd->words.w1, C0(0, 24));
                break;
            case G_TRIANGLES_EXT:
                gfx_draw_flat_triangles((const float (*)[12])cmd->words.w1, C0(0, 24));
                break;
            case G_PLANE_EXT:
                rsp.plane = (const float (*)[4])cmd->words.w1;
                break;
            case G_READMTX_EXT:
                memcpy((void*)cmd->words.w1, rsp.modelview_matrix_stack[rsp.modelview_matrix_stack_size - 1],
                       sizeof(rsp.modelview_matrix_stack[0]));
                break;
            case G_SETFRAME_EXT:
                gfx_set_frame(C0(12, 12) / 4.0f, C0(0, 12) / 4.0f, C1(12, 12) / 4.0f, C1(0, 12) / 4.0f);
                break;
            case G_SETPRIMDEPTH:
                rdp.primitive_z = C1(16, 15) / PRIM_DEPTH_PER_SCREEN_Z;
                break;
            case G_RDPPIPESYNC:
            case G_RDPFULLSYNC:
            case G_RDPLOADSYNC:
            case G_RDPTILESYNC:
                break;
            default:
                printf("Unknown GBI opcode 0x%02x at %p.\nw0 %p\nw1 %p\n", (unsigned)opcode, (void*)cmd,
                       (void*)cmd->words.w0, (void*)cmd->words.w1);
                break;
        }
        ++cmd;
    }
}

static void gfx_sp_reset() {
    rsp.modelview_matrix_stack_size = 1;
    rsp.current_num_lights = 2;
    rsp.lights_changed = true;
}

extern "C" void gfx_init(struct GfxWindowManagerAPI* wapi, struct GfxRenderingAPI* rapi, const char* game_name,
              bool start_in_fullscreen, uint32_t width, uint32_t height, uint32_t posX, uint32_t posY) {
    gfx_wapi = wapi;
    gfx_rapi = rapi;
    gfx_wapi->init(game_name, rapi->get_name(), start_in_fullscreen, width, height, posX, posY);
    gfx_rapi->init();
    gfx_rapi->update_framebuffer_parameters(0, width, height, 1, false, true, true, true);
    gfx_current_dimensions.internal_mul = 1;
    gfx_current_game_window_viewport.width = gfx_current_dimensions.width = width;
    gfx_current_game_window_viewport.height = gfx_current_dimensions.height = height;
    game_framebuffer = gfx_rapi->create_framebuffer();

    for (int i = 0; i < 16; i++) {
        segmentPointers[i] = 0;
    }

    max_texture_size = gfx_rapi->get_max_texture_size();


    rsp.depth_zfar = 1.0f;
    rsp.lookat[0].dir[0] = rsp.lookat[1].dir[1] = 0x7F;
    rsp.current_lookat_coeffs[0][0] = rsp.current_lookat_coeffs[1][1] = 1.f;
    rsp.lookat_enabled = true;
}

extern "C" void gfx_destroy(void) {
    gfx_texture_cache_clear();
    free(tex_upload_buffer);
    tex_upload_buffer = nullptr;
    tex_upload_capacity = 0;
    gfx_wapi->close();
}

extern "C" void gfx_start_frame(uint32_t requested_samples) {
    gfx_wapi->handle_events();
    gfx_wapi->get_dimensions(&gfx_current_window_dimensions.width, &gfx_current_window_dimensions.height);

    // Keep projection and scale factors defined while the drawable is minimized.
    gfx_current_window_dimensions.width = max(gfx_current_window_dimensions.width, 1U);
    gfx_current_window_dimensions.height = max(gfx_current_window_dimensions.height, 1U);

    gfx_current_window_dimensions.aspect_ratio = (float)gfx_current_window_dimensions.width / gfx_current_window_dimensions.height;

    gfx_current_dimensions = gfx_current_window_dimensions;
    gfx_current_game_window_viewport.x = 0;
    gfx_current_game_window_viewport.y = 0;
    if (gfx_picture_aspect > 0.f && gfx_current_dimensions.aspect_ratio > gfx_picture_aspect) {
        gfx_current_dimensions.width = max(1U, (uint32_t)(gfx_current_dimensions.height * gfx_picture_aspect + 0.5f));
        gfx_current_dimensions.aspect_ratio = gfx_picture_aspect;
        gfx_current_game_window_viewport.x = (gfx_current_window_dimensions.width - gfx_current_dimensions.width) / 2;
    } else if (gfx_picture_aspect > 0.f && gfx_current_dimensions.aspect_ratio < gfx_picture_aspect) {
        gfx_current_dimensions.height = max(1U, (uint32_t)(gfx_current_dimensions.width / gfx_picture_aspect + 0.5f));
        gfx_current_dimensions.aspect_ratio = gfx_picture_aspect;
        gfx_current_game_window_viewport.y = (gfx_current_window_dimensions.height - gfx_current_dimensions.height) / 2;
    }

    gfx_current_game_window_viewport.width = gfx_current_dimensions.width;
    gfx_current_game_window_viewport.height = gfx_current_dimensions.height;

    if (gfx_current_dimensions.width != gfx_prev_dimensions.width || gfx_current_dimensions.height != gfx_prev_dimensions.height) {
        for (auto& fb : framebuffers) {
            uint32_t width, height;
            if (fb.second.autoresize) {
                if (fb.second.upscale) {
                    width = fb.second.orig_width;
                    height = fb.second.orig_height;
                    gfx_adjust_width_height_for_scale(width, height);
                } else {
                    // assume this is a fullscreen fb
                    width = gfx_current_dimensions.width;
                    height = gfx_current_dimensions.height;
                }
                if (width != fb.second.applied_width || height != fb.second.applied_height) {
                    gfx_rapi->update_framebuffer_parameters(fb.first, width, height, 1, true, true, true, true);
                    fb.second.applied_width = width;
                    fb.second.applied_height = height;
                }
            }
        }
    }
    gfx_prev_dimensions = gfx_current_dimensions;

    gfx_msaa_level = 1;
    if (gfx_framebuffers_enabled && requested_samples > 1) {
        // The game viewport already fits the picture. Resolve the whole window, including any bars.
        uint32_t samples = gfx_rapi->update_framebuffer_parameters(
            game_framebuffer, gfx_current_window_dimensions.width, gfx_current_window_dimensions.height,
            requested_samples, false, true, true, true);
        if (samples > 1) {
            gfx_msaa_level = samples;
        }
    }

    fbActive = 0;

    // The native viewport dimensions arrive after the first frame starts.
    game_frame = { 0.f, 0.f, 1.f, 1.f };
    gfx_update_aspect_mode();
}

extern "C" void gfx_run(Gfx* commands) {
    gfx_sp_reset();

    gfx_rapi->update_framebuffer_parameters(0, gfx_current_window_dimensions.width,
                                            gfx_current_window_dimensions.height, 1, false, true, true,
                                            gfx_msaa_level == 1);
    gfx_rapi->start_frame();
    gfx_rapi->start_draw_to_framebuffer(gfx_msaa_level > 1 ? game_framebuffer : 0,
                                        (float)gfx_current_dimensions.height / SCREEN_HEIGHT);
    gfx_rapi->clear_framebuffer();
    rdp.viewport_or_scissor_changed = true;
    rendering_state.viewport = {};
    rendering_state.scissor = {};
    rendering_state.depth_written = false;
    gfx_run_dl(commands);
    gfx_flush();

    if (gfx_msaa_level > 1) {
        gfx_rapi->start_draw_to_framebuffer(0, 1);
        gfx_rapi->clear_framebuffer();
        gfx_rapi->resolve_msaa_color_buffer(0, game_framebuffer);
    }

    gfx_rapi->grade(gfx_gamma, gfx_crt);
    profile_drain();
    profile_phase(PROFILE_PRESENT);
    gfx_rapi->end_frame();
    gfx_wapi->swap_buffers_begin();
}

extern "C" void gfx_set_target_fps(int fps) {
    gfx_wapi->set_target_fps(fps);
}

extern "C" int gfx_create_framebuffer(uint32_t width, uint32_t height, int upscale, int autoresize) {
    int fb = gfx_rapi->create_framebuffer();
    gfx_resize_framebuffer(fb, width, height, upscale, autoresize);
    return fb;
}

extern "C" void gfx_resize_framebuffer(int fb, uint32_t width, uint32_t height, int upscale, int autoresize) {
    uint32_t orig_width, orig_height;

    if (width && height) {
        // user-specified size
        orig_width = width;
        orig_height = height;
        if (upscale) {
            gfx_adjust_width_height_for_scale(width, height);
        }
        gfx_rapi->update_framebuffer_parameters(fb, width, height, 1, true, true, true, true);
    } else {
        // same size as main fb
        orig_width = width = gfx_current_dimensions.width;
        orig_height = height = gfx_current_dimensions.height;
        upscale = false;
        autoresize = true;
        gfx_rapi->update_framebuffer_parameters(fb, width, height, 1, true, true, true, true);
    }

    framebuffers[fb] = { orig_width, orig_height, width, height, (bool)upscale, (bool)autoresize };
}

extern "C" void gfx_set_framebuffer(int fb, float noise_scale) {
    gfx_rapi->start_draw_to_framebuffer(fb, noise_scale);
    gfx_rapi->clear_framebuffer();
}

extern "C" void gfx_copy_framebuffer(int fb_dst, int fb_src, int left, int top, int use_back) {
    const bool is_main_fb = (fb_src == 0);

    if (is_main_fb) {
        if (left > 0 && top > 0) {
            // upscale the position
            left = left * gfx_current_dimensions.width / gfx_current_native_viewport.width;
            top = top * gfx_current_dimensions.height / gfx_current_native_viewport.height;
            // flip Y
            top = gfx_current_dimensions.height - top - 1;
        }
        if (use_back && gfx_msaa_level > 1) {
            // read from the framebuffer we've been rendering to
            fb_src = game_framebuffer;
        }
    }

    gfx_rapi->copy_framebuffer(fb_dst, fb_src, left, top, is_main_fb, (bool)use_back);
}

extern "C" void gfx_reset_framebuffer(void) {
    gfx_rapi->start_draw_to_framebuffer(0, (float)gfx_current_dimensions.height / SCREEN_HEIGHT);
}
