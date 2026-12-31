#ifndef BEND_UI_FONT_FREETYPE_H
#define BEND_UI_FONT_FREETYPE_H

#include <stdint.h>

#define BEND_UI_FONT_FIRST 32u
#define BEND_UI_FONT_GLYPHS 95u
#define BEND_UI_FONT_COLUMNS 16u

typedef struct BendUiFontGlyph {
    uint32_t x;
    uint32_t y;
    uint32_t width;
    uint32_t height;
    int32_t bearing_x;
    int32_t bearing_y;
    uint32_t advance;
} BendUiFontGlyph;

typedef struct BendUiFont {
    void *library;
    void *face;
    uint8_t *pixels;
    uint32_t atlas_width;
    uint32_t atlas_height;
    uint32_t cell_width;
    uint32_t cell_height;
    uint32_t pixel_size;
    uint32_t line_height;
    uint32_t ascender;
    BendUiFontGlyph glyphs[BEND_UI_FONT_GLYPHS];
    int loaded;
} BendUiFont;

int bend_ui_font_load(BendUiFont *font, const char *path, uint32_t pixel_size);
int bend_ui_font_load_default(BendUiFont *font, uint32_t pixel_size);
void bend_ui_font_unload(BendUiFont *font);
const BendUiFontGlyph *bend_ui_font_get_glyph(const BendUiFont *font, unsigned char ch);
uint8_t bend_ui_font_get_pixel(const BendUiFont *font, uint32_t x, uint32_t y);

#endif
