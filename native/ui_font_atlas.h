#ifndef BEND_UI_FONT_ATLAS_H
#define BEND_UI_FONT_ATLAS_H

#include "gfx_font8x8.h"

#include <stdint.h>

#define BEND_UI_FONT_ATLAS_CELL 8u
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

#endif
