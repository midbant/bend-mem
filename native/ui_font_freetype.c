#include "ui_font_freetype.h"

#include <ft2build.h>
#include FT_FREETYPE_H

#include <errno.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static uint32_t ft_metric_to_u32(FT_Pos value)
{
    if (value <= 0)
        return 0u;
    FT_Pos rounded = (value + 32) >> 6;
    return rounded > UINT32_MAX ? UINT32_MAX : (uint32_t)rounded;
}

void bend_ui_font_unload(BendUiFont *font)
{
    if (!font)
        return;
    if (font->face)
        FT_Done_Face((FT_Face)font->face);
    if (font->library)
        FT_Done_FreeType((FT_Library)font->library);
    free(font->pixels);
    memset(font, 0, sizeof(*font));
}

int bend_ui_font_load(BendUiFont *font, const char *path, uint32_t pixel_size)
{
    if (!font || !path || !path[0] || pixel_size < 8u || pixel_size > 96u)
        return EINVAL;
    BendUiFont next;
    memset(&next, 0, sizeof(next));
    FT_Library library = NULL;
    if (FT_Init_FreeType(&library) != 0)
        return EIO;
    next.library = library;
    FT_Face face = NULL;
    if (FT_New_Face(library, path, 0, &face) != 0) {
        bend_ui_font_unload(&next);
        return ENOENT;
    }
    next.face = face;
    if (FT_Set_Pixel_Sizes(face, 0u, pixel_size) != 0) {
        bend_ui_font_unload(&next);
        return EINVAL;
    }
    next.pixel_size = pixel_size;
    next.line_height = ft_metric_to_u32(face->size->metrics.height);
    next.ascender = ft_metric_to_u32(face->size->metrics.ascender);
    if (next.line_height == 0u)
        next.line_height = pixel_size;
    if (next.ascender == 0u)
        next.ascender = pixel_size;
    next.cell_width = pixel_size * 2u + 4u;
    next.cell_height = pixel_size + 4u;
    next.atlas_width = BEND_UI_FONT_COLUMNS * next.cell_width;
    next.atlas_height = 6u * next.cell_height;
    size_t atlas_bytes = (size_t)next.atlas_width * next.atlas_height;
    if (next.atlas_width == 0u || atlas_bytes / next.atlas_width != next.atlas_height) {
        bend_ui_font_unload(&next);
        return EOVERFLOW;
    }
    next.pixels = (uint8_t *)calloc(atlas_bytes, 1u);
    if (!next.pixels) {
        bend_ui_font_unload(&next);
        return ENOMEM;
    }
    for (uint32_t index = 0u; index < BEND_UI_FONT_GLYPHS; ++index) {
        unsigned char ch = (unsigned char)(BEND_UI_FONT_FIRST + index);
        if (FT_Load_Char(face, ch, FT_LOAD_RENDER | FT_LOAD_TARGET_NORMAL) != 0) {
            bend_ui_font_unload(&next);
            return EIO;
        }
        FT_GlyphSlot slot = face->glyph;
        FT_Bitmap *bitmap = &slot->bitmap;
        uint32_t col = index % BEND_UI_FONT_COLUMNS;
        uint32_t row = index / BEND_UI_FONT_COLUMNS;
        BendUiFontGlyph *glyph = &next.glyphs[index];
        glyph->x = col * next.cell_width;
        glyph->y = row * next.cell_height;
        glyph->width = bitmap->width;
        glyph->height = bitmap->rows;
        glyph->bearing_x = slot->bitmap_left;
        glyph->bearing_y = slot->bitmap_top;
        glyph->advance = ft_metric_to_u32(slot->advance.x);
        if (glyph->width > next.cell_width || glyph->height > next.cell_height) {
            bend_ui_font_unload(&next);
            return EOVERFLOW;
        }
        for (uint32_t y = 0u; y < glyph->height; ++y) {
            const unsigned char *src = bitmap->buffer;
            if (bitmap->pitch >= 0)
                src += (size_t)y * (size_t)bitmap->pitch;
            else
                src += (size_t)(glyph->height - 1u - y) * (size_t)(-bitmap->pitch);
            for (uint32_t x = 0u; x < glyph->width; ++x) {
                uint8_t coverage = 0u;
                if (bitmap->pixel_mode == FT_PIXEL_MODE_GRAY) {
                    coverage = src[x];
                    if (bitmap->num_grays > 1u && bitmap->num_grays != 256u)
                        coverage = (uint8_t)(((uint32_t)coverage * 255u) /
                                             (bitmap->num_grays - 1u));
                } else if (bitmap->pixel_mode == FT_PIXEL_MODE_MONO) {
                    coverage = (src[x >> 3] & (uint8_t)(0x80u >> (x & 7u))) ? 255u : 0u;
                } else {
                    bend_ui_font_unload(&next);
                    return ENOTSUP;
                }
                next.pixels[(glyph->y + y) * next.atlas_width + glyph->x + x] = coverage;
            }
        }
    }
    next.loaded = 1;
    bend_ui_font_unload(font);
    *font = next;
    return 0;
}

int bend_ui_font_load_default(BendUiFont *font, uint32_t pixel_size)
{
    static const char *paths[] = {
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation2/LiberationSans-Regular.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf"
    };
    if (!font)
        return EINVAL;
    for (size_t i = 0u; i < sizeof(paths) / sizeof(paths[0]); ++i) {
        int code = bend_ui_font_load(font, paths[i], pixel_size);
        if (code == 0)
            return 0;
    }
    return ENOENT;
}

const BendUiFontGlyph *bend_ui_font_get_glyph(const BendUiFont *font, unsigned char ch)
{
    if (!font || !font->loaded)
        return NULL;
    if (ch < BEND_UI_FONT_FIRST || ch >= BEND_UI_FONT_FIRST + BEND_UI_FONT_GLYPHS)
        ch = '?';
    return &font->glyphs[(uint32_t)ch - BEND_UI_FONT_FIRST];
}

uint8_t bend_ui_font_get_pixel(const BendUiFont *font, uint32_t x, uint32_t y)
{
    if (!font || !font->loaded || x >= font->atlas_width || y >= font->atlas_height)
        return 0u;
    return font->pixels[(size_t)y * font->atlas_width + x];
}
