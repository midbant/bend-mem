#ifndef BEND_UI_FONT_ATLAS_H
#define BEND_UI_FONT_ATLAS_H

#include "gfx_font8x8.h"

#include <errno.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>

#define BEND_UI_FONT_ATLAS_CELL 8u
#define BEND_UI_FONT_ATLAS_GLYPH_ADVANCE 8u
#define BEND_UI_FONT_ATLAS_LINE_HEIGHT 8u
#define BEND_UI_FONT_ATLAS_COLUMNS 16u
#define BEND_UI_FONT_ATLAS_FIRST 32u
#define BEND_UI_FONT_ATLAS_GLYPHS 95u
#define BEND_UI_FONT_ATLAS_ROWS 6u
#define BEND_UI_FONT_ATLAS_WIDTH (BEND_UI_FONT_ATLAS_COLUMNS * BEND_UI_FONT_ATLAS_CELL)
#define BEND_UI_FONT_ATLAS_HEIGHT (BEND_UI_FONT_ATLAS_ROWS * BEND_UI_FONT_ATLAS_CELL)
#define BEND_UI_FONT_ATLAS_BYTES (BEND_UI_FONT_ATLAS_WIDTH * BEND_UI_FONT_ATLAS_HEIGHT)

typedef struct BendUiFontAtlas {
    uint8_t pixels[BEND_UI_FONT_ATLAS_BYTES];
    uint32_t glyph_count;
} BendUiFontAtlas;

static inline void bend_ui_font_atlas_init(BendUiFontAtlas *atlas)
{
    if (!atlas)
        return;
    for (uint32_t i = 0u; i < BEND_UI_FONT_ATLAS_BYTES; ++i)
        atlas->pixels[i] = 0u;
    atlas->glyph_count = BEND_UI_FONT_ATLAS_GLYPHS;
    for (uint32_t glyph = 0u; glyph < BEND_UI_FONT_ATLAS_GLYPHS; ++glyph) {
        uint32_t cell_x = (glyph % BEND_UI_FONT_ATLAS_COLUMNS) * BEND_UI_FONT_ATLAS_CELL;
        uint32_t cell_y = (glyph / BEND_UI_FONT_ATLAS_COLUMNS) * BEND_UI_FONT_ATLAS_CELL;
        unsigned char ch = (unsigned char)(BEND_UI_FONT_ATLAS_FIRST + glyph);
        for (uint32_t row = 0u; row < BEND_UI_FONT_ATLAS_CELL; ++row) {
            uint8_t bits = gfx_font8x8_glyph_row(ch, row);
            for (uint32_t col = 0u; col < BEND_UI_FONT_ATLAS_CELL; ++col) {
                uint32_t x = cell_x + col;
                uint32_t y = cell_y + row;
                atlas->pixels[y * BEND_UI_FONT_ATLAS_WIDTH + x] =
                    (bits & (uint8_t)(1u << (7u - col))) != 0u ? 255u : 0u;
            }
        }
    }
}

static inline uint8_t bend_ui_font_atlas_pixel(
    const BendUiFontAtlas *atlas, uint32_t x, uint32_t y)
{
    if (!atlas || x >= BEND_UI_FONT_ATLAS_WIDTH || y >= BEND_UI_FONT_ATLAS_HEIGHT)
        return 0u;
    return atlas->pixels[y * BEND_UI_FONT_ATLAS_WIDTH + x];
}

static inline uint8_t bend_ui_font_atlas_glyph_row(
    const BendUiFontAtlas *atlas, unsigned char ch, uint32_t row)
{
    if (!atlas || row >= BEND_UI_FONT_ATLAS_CELL)
        return 0u;
    if (ch < BEND_UI_FONT_ATLAS_FIRST ||
        ch >= BEND_UI_FONT_ATLAS_FIRST + BEND_UI_FONT_ATLAS_GLYPHS)
        ch = '?';
    uint32_t glyph = (uint32_t)ch - BEND_UI_FONT_ATLAS_FIRST;
    uint32_t x = (glyph % BEND_UI_FONT_ATLAS_COLUMNS) * BEND_UI_FONT_ATLAS_CELL;
    uint32_t y = (glyph / BEND_UI_FONT_ATLAS_COLUMNS) * BEND_UI_FONT_ATLAS_CELL + row;
    uint8_t bits = 0u;
    for (uint32_t col = 0u; col < BEND_UI_FONT_ATLAS_CELL; ++col) {
        if (bend_ui_font_atlas_pixel(atlas, x + col, y) != 0u)
            bits |= (uint8_t)(1u << (7u - col));
    }
    return bits;
}

static inline uint32_t bend_ui_font_atlas_glyph_advance(unsigned char ch)
{
    (void)ch;
    return BEND_UI_FONT_ATLAS_GLYPH_ADVANCE;
}

static inline int bend_ui_font_atlas_measure_text(
    const char *text, uint32_t *out_width, uint32_t *out_height)
{
    if (!text || !out_width || !out_height)
        return EINVAL;
    uint32_t line_width = 0u;
    uint32_t max_width = 0u;
    uint32_t line_count = 1u;
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p) {
        if (*p == '\n') {
            if (line_width > max_width)
                max_width = line_width;
            line_width = 0u;
            if (line_count == UINT32_MAX)
                return EOVERFLOW;
            ++line_count;
            continue;
        }
        uint32_t advance = bend_ui_font_atlas_glyph_advance(*p);
        if (line_width > UINT32_MAX - advance)
            return EOVERFLOW;
        line_width += advance;
    }
    if (line_width > max_width)
        max_width = line_width;
    if (line_count > UINT32_MAX / BEND_UI_FONT_ATLAS_LINE_HEIGHT)
        return EOVERFLOW;
    *out_width = max_width;
    *out_height = line_count * BEND_UI_FONT_ATLAS_LINE_HEIGHT;
    return 0;
}

#endif
