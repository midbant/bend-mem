#ifndef GFX_FONT8X8_H
#define GFX_FONT8X8_H

#include <stdint.h>
#include <stddef.h>

#define GFX_OVERLAY_MAX_RECTS 16384u

typedef struct GfxOverlayRect {
    float x;
    float y;
    float w;
    float h;
    uint32_t rgba;
} GfxOverlayRect;

static inline uint8_t gfx_font8x8_glyph_row(unsigned char ch, uint32_t row)
{
    if (row >= 8u) return 0u;
    switch (ch) {
        case '0': { static const uint8_t g[8] = {0x3C,0x66,0x6E,0x76,0x66,0x66,0x3C,0x00}; return g[row]; }
        case '1': { static const uint8_t g[8] = {0x18,0x38,0x18,0x18,0x18,0x18,0x7E,0x00}; return g[row]; }
        case '2': { static const uint8_t g[8] = {0x3C,0x66,0x06,0x1C,0x30,0x60,0x7E,0x00}; return g[row]; }
        case '3': { static const uint8_t g[8] = {0x3C,0x66,0x06,0x1C,0x06,0x66,0x3C,0x00}; return g[row]; }
        case '4': { static const uint8_t g[8] = {0x0C,0x1C,0x3C,0x6C,0x7E,0x0C,0x0C,0x00}; return g[row]; }
        case '5': { static const uint8_t g[8] = {0x7E,0x60,0x7C,0x06,0x06,0x66,0x3C,0x00}; return g[row]; }
        case '6': { static const uint8_t g[8] = {0x3C,0x60,0x7C,0x66,0x66,0x66,0x3C,0x00}; return g[row]; }
        case '7': { static const uint8_t g[8] = {0x7E,0x66,0x0C,0x18,0x18,0x18,0x18,0x00}; return g[row]; }
        case '8': { static const uint8_t g[8] = {0x3C,0x66,0x66,0x3C,0x66,0x66,0x3C,0x00}; return g[row]; }
        case '9': { static const uint8_t g[8] = {0x3C,0x66,0x66,0x3E,0x06,0x0C,0x38,0x00}; return g[row]; }
        case ':': { static const uint8_t g[8] = {0x00,0x18,0x18,0x00,0x18,0x18,0x00,0x00}; return g[row]; }
        case '.': { static const uint8_t g[8] = {0x00,0x00,0x00,0x00,0x00,0x18,0x18,0x00}; return g[row]; }
        case '-': { static const uint8_t g[8] = {0x00,0x00,0x00,0x7E,0x00,0x00,0x00,0x00}; return g[row]; }
        case '/': { static const uint8_t g[8] = {0x06,0x0C,0x18,0x30,0x60,0x40,0x00,0x00}; return g[row]; }
        case 'B': { static const uint8_t g[8] = {0x7C,0x66,0x66,0x7C,0x66,0x66,0x7C,0x00}; return g[row]; }
        case 'A': { static const uint8_t g[8] = {0x18,0x3C,0x66,0x66,0x7E,0x66,0x66,0x00}; return g[row]; }
        case 'C': { static const uint8_t g[8] = {0x3C,0x66,0x60,0x60,0x60,0x66,0x3C,0x00}; return g[row]; }
        case 'D': { static const uint8_t g[8] = {0x78,0x6C,0x66,0x66,0x66,0x6C,0x78,0x00}; return g[row]; }
        case 'E': { static const uint8_t g[8] = {0x7E,0x60,0x60,0x78,0x60,0x60,0x7E,0x00}; return g[row]; }
        case 'F': { static const uint8_t g[8] = {0x7E,0x60,0x60,0x78,0x60,0x60,0x60,0x00}; return g[row]; }
        case 'G': { static const uint8_t g[8] = {0x3C,0x66,0x60,0x6E,0x66,0x66,0x3E,0x00}; return g[row]; }
        case 'H': { static const uint8_t g[8] = {0x66,0x66,0x66,0x7E,0x66,0x66,0x66,0x00}; return g[row]; }
        case 'I': { static const uint8_t g[8] = {0x3C,0x18,0x18,0x18,0x18,0x18,0x3C,0x00}; return g[row]; }
        case 'J': { static const uint8_t g[8] = {0x1E,0x0C,0x0C,0x0C,0x0C,0x6C,0x38,0x00}; return g[row]; }
        case 'K': { static const uint8_t g[8] = {0x66,0x6C,0x78,0x70,0x78,0x6C,0x66,0x00}; return g[row]; }
        case 'L': { static const uint8_t g[8] = {0x60,0x60,0x60,0x60,0x60,0x60,0x7E,0x00}; return g[row]; }
        case 'M': { static const uint8_t g[8] = {0x63,0x77,0x7F,0x6B,0x63,0x63,0x63,0x00}; return g[row]; }
        case 'N': { static const uint8_t g[8] = {0x66,0x76,0x7E,0x7E,0x6E,0x66,0x66,0x00}; return g[row]; }
        case 'O': { static const uint8_t g[8] = {0x3C,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}; return g[row]; }
        case 'P': { static const uint8_t g[8] = {0x7C,0x66,0x66,0x7C,0x60,0x60,0x60,0x00}; return g[row]; }
        case 'Q': { static const uint8_t g[8] = {0x3C,0x66,0x66,0x66,0x6E,0x3C,0x0E,0x00}; return g[row]; }
        case 'R': { static const uint8_t g[8] = {0x7C,0x66,0x66,0x7C,0x78,0x6C,0x66,0x00}; return g[row]; }
        case 'T': { static const uint8_t g[8] = {0x7E,0x5A,0x18,0x18,0x18,0x18,0x3C,0x00}; return g[row]; }
        case 'U': { static const uint8_t g[8] = {0x66,0x66,0x66,0x66,0x66,0x66,0x3C,0x00}; return g[row]; }
        case 'V': { static const uint8_t g[8] = {0x66,0x66,0x66,0x66,0x66,0x3C,0x18,0x00}; return g[row]; }
        case 'W': { static const uint8_t g[8] = {0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00}; return g[row]; }
        case 'X': { static const uint8_t g[8] = {0x66,0x66,0x3C,0x18,0x3C,0x66,0x66,0x00}; return g[row]; }
        case 'Y': { static const uint8_t g[8] = {0x66,0x66,0x3C,0x18,0x18,0x18,0x3C,0x00}; return g[row]; }
        case 'Z': { static const uint8_t g[8] = {0x7E,0x06,0x0C,0x18,0x30,0x60,0x7E,0x00}; return g[row]; }
        case 'S': { static const uint8_t g[8] = {0x3C,0x66,0x60,0x3C,0x06,0x66,0x3C,0x00}; return g[row]; }
        default: {
            if (ch >= 'a' && ch <= 'z')
                return gfx_font8x8_glyph_row((unsigned char)(ch - 'a' + 'A'), row);
            if (ch == ' ')
                return 0u;
            { static const uint8_t g[8] = {0x7E,0x42,0x42,0x42,0x42,0x42,0x7E,0x00}; return g[row]; }
        }
    }
}

static inline uint32_t gfx_overlay_push_rect(
    GfxOverlayRect *out, uint32_t *count, uint32_t cap,
    float x, float y, float w, float h, uint32_t rgba)
{
    if (!out || !count || *count >= cap || w <= 0.0f || h <= 0.0f)
        return 0u;
    out[*count] = (GfxOverlayRect){ .x = x, .y = y, .w = w, .h = h, .rgba = rgba };
    *count += 1u;
    return 1u;
}

static inline void gfx_overlay_append_text(
    GfxOverlayRect *out, uint32_t *count, uint32_t cap,
    float x, float y, float scale, const char *text, uint32_t rgba)
{
    if (!out || !count || !text || scale <= 0.0f) return;
    float cursor_x = x;
    for (size_t i = 0; text[i] != '\0'; ++i) {
        unsigned char ch = (unsigned char)text[i];
        if (ch == '\n') {
            cursor_x = x;
            y += 8.0f * scale;
            continue;
        }
        for (uint32_t r = 0; r < 8u; ++r) {
            uint8_t bits = gfx_font8x8_glyph_row(ch, r);
            for (uint32_t c = 0; c < 8u; ++c) {
                if (bits & (1u << (7u - c))) {
                    if (!gfx_overlay_push_rect(
                            out, count, cap,
                            cursor_x + (float)c * scale,
                            y + (float)r * scale,
                            scale, scale, rgba))
                        return;
                }
            }
        }
        cursor_x += 8.0f * scale;
    }
}

static inline void gfx_overlay_append_graph(
    GfxOverlayRect *out, uint32_t *count, uint32_t cap,
    float x, float y, float w, float h,
    const float *samples, uint32_t sample_count, uint32_t rgba)
{
    if (!out || !count || !samples || sample_count == 0u || w <= 0.0f || h <= 0.0f)
        return;
    float min_v = samples[0], max_v = samples[0];
    for (uint32_t i = 1u; i < sample_count; ++i) {
        if (samples[i] < min_v) min_v = samples[i];
        if (samples[i] > max_v) max_v = samples[i];
    }
    float span = max_v - min_v;
    float bar_w = w / (float)sample_count;
    if (bar_w < 1.0f) bar_w = 1.0f;
    for (uint32_t i = 0u; i < sample_count; ++i) {
        float norm = (span > 1e-6f) ? ((samples[i] - min_v) / span) : 0.5f;
        if (norm < 0.05f) norm = 0.05f;
        if (norm > 1.0f) norm = 1.0f;
        float bh = h * norm;
        if (!gfx_overlay_push_rect(
                out, count, cap,
                x + (float)i * (w / (float)sample_count),
                y + (h - bh),
                bar_w, bh, rgba))
            return;
    }
}

#endif
