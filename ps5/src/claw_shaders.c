/*
 * CPU implementations of Claw2's custom offscreen WebGL shaders:
 * - clawRenderPalette (ASM_CONST 928209)
 * - clawRenderText    (ASM_CONST 926257)
 */
#include "claw_host.h"
#include <math.h>
#include <string.h>

typedef struct {
    f32 fillColor[4];
    f32 outlineColor[4];
    f32 glowColor[4];
    f32 outlineThickness;
    f32 shadowStrength;
    f32 shadowOffset[2];
    f32 resolution[2];
} TextUniforms;

static TextUniforms g_text_uniforms;

void claw_shader_reset_text(void) {
    memset(&g_text_uniforms, 0, sizeof(g_text_uniforms));
    g_text_uniforms.fillColor[0] = 1.0f;
    g_text_uniforms.fillColor[1] = 1.0f;
    g_text_uniforms.fillColor[2] = 1.0f;
    g_text_uniforms.fillColor[3] = 1.0f;
}

void claw_shader_set_uniform4f(const char* name, f32 x, f32 y, f32 z, f32 w) {
    if (strcmp(name, "fillColor") == 0) {
        g_text_uniforms.fillColor[0] = x; g_text_uniforms.fillColor[1] = y;
        g_text_uniforms.fillColor[2] = z; g_text_uniforms.fillColor[3] = w;
    } else if (strcmp(name, "outlineColor") == 0) {
        g_text_uniforms.outlineColor[0] = x; g_text_uniforms.outlineColor[1] = y;
        g_text_uniforms.outlineColor[2] = z; g_text_uniforms.outlineColor[3] = w;
    } else if (strcmp(name, "glowColor") == 0) {
        g_text_uniforms.glowColor[0] = x; g_text_uniforms.glowColor[1] = y;
        g_text_uniforms.glowColor[2] = z; g_text_uniforms.glowColor[3] = w;
    }
}

void claw_shader_set_uniform1f(const char* name, f32 x) {
    if (strcmp(name, "outlineThickness") == 0) g_text_uniforms.outlineThickness = x;
    else if (strcmp(name, "shadowStrength") == 0) g_text_uniforms.shadowStrength = x;
}

void claw_shader_set_uniform2f(const char* name, f32 x, f32 y) {
    if (strcmp(name, "resolution") == 0) {
        g_text_uniforms.resolution[0] = x; g_text_uniforms.resolution[1] = y;
    } else if (strcmp(name, "shadowOffset") == 0) {
        g_text_uniforms.shadowOffset[0] = x; g_text_uniforms.shadowOffset[1] = y;
    }
}

static inline f32 clamp01(f32 v) {
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

static inline f32 smoothstepf(f32 e0, f32 e1, f32 x) {
    f32 t = clamp01((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}

int claw_shader_render_text(u32 input_ptr, u32 output_ptr, u32 width, u32 height) {
    const u8* src = (const u8*)mem_ptr(input_ptr);
    u8* dst = (u8*)mem_ptr(output_ptr);
    if (!src || !dst || width == 0 || height == 0) return 0;

    f32 ot = g_text_uniforms.outlineThickness;
    const f32* fc = g_text_uniforms.fillColor;
    const f32* oc = g_text_uniforms.outlineColor;

    for (u32 y = 0; y < height; y++) {
        for (u32 x = 0; x < width; x++) {
            size_t idx = ((size_t)y * width + x) * 4;
            f32 r = src[idx] / 255.0f;
            f32 d = (r * 2.0f - 1.0f) * 32.0f;
            f32 face = smoothstepf(-0.6f, 0.6f, d + (ot < 0.0f ? ot : 0.0f));
            f32 sil = smoothstepf(-0.6f, 0.6f, d + (ot > 0.0f ? ot : 0.0f));
            f32 outline = clamp01(sil - face);

            f32 out_a = clamp01(face * fc[3] + outline * oc[3]);
            f32 out_r = clamp01(fc[0] * face + oc[0] * outline);
            f32 out_g = clamp01(fc[1] * face + oc[1] * outline);
            f32 out_b = clamp01(fc[2] * face + oc[2] * outline);

            dst[idx + 0] = (u8)(out_r * 255.0f + 0.5f);
            dst[idx + 1] = (u8)(out_g * 255.0f + 0.5f);
            dst[idx + 2] = (u8)(out_b * 255.0f + 0.5f);
            dst[idx + 3] = (u8)(out_a * 255.0f + 0.5f);
        }
    }
    return 1;
}

int claw_shader_render_palette(u32 input_ptr, u32 palette_ptr, u32 output_ptr,
                               u32 width, u32 height, u32 palette_height,
                               u32 colors_ptr, u32 shader_src_ptr) {
    (void)palette_height;
    (void)colors_ptr;
    (void)shader_src_ptr;
    const u8* src = (const u8*)mem_ptr(input_ptr);
    const u8* pal = (const u8*)mem_ptr(palette_ptr);
    u8* dst = (u8*)mem_ptr(output_ptr);
    if (!src || !dst || width == 0 || height == 0) return 0;

    size_t count = (size_t)width * height;
    if (!pal) {
        memcpy(dst, src, count * 4);
        return 1;
    }

    for (size_t i = 0; i < count; i++) {
        u8 idx = src[i * 4 + 0];
        u8 a = src[i * 4 + 3];
        if (a == 0) {
            dst[i * 4 + 0] = 0;
            dst[i * 4 + 1] = 0;
            dst[i * 4 + 2] = 0;
            dst[i * 4 + 3] = 0;
        } else {
            const u8* p = pal + ((size_t)idx * 4);
            dst[i * 4 + 0] = p[0];
            dst[i * 4 + 1] = p[1];
            dst[i * 4 + 2] = p[2];
            dst[i * 4 + 3] = a;
        }
    }
    return 1;
}
