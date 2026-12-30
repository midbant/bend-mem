#include "ui_font_atlas.h"

#include <assert.h>
#include <errno.h>
#include <stdint.h>

int main(void)
{
    BendUiFontAtlas atlas;
    bend_ui_font_atlas_init(&atlas);
    assert(atlas.glyph_count == BEND_UI_FONT_ATLAS_GLYPHS);
    assert(BEND_UI_FONT_ATLAS_WIDTH == 128u);
    assert(BEND_UI_FONT_ATLAS_HEIGHT == 48u);
    for (uint32_t ch = BEND_UI_FONT_ATLAS_FIRST;
         ch < BEND_UI_FONT_ATLAS_FIRST + BEND_UI_FONT_ATLAS_GLYPHS; ++ch) {
        for (uint32_t row = 0u; row < 8u; ++row)
            assert(bend_ui_font_atlas_glyph_row(&atlas, (unsigned char)ch, row) ==
                   gfx_font8x8_glyph_row((unsigned char)ch, row));
    }
    for (uint32_t row = 0u; row < 8u; ++row)
        assert(bend_ui_font_atlas_glyph_row(&atlas, 0x80u, row) ==
               gfx_font8x8_glyph_row((unsigned char)'?', row));
    assert(bend_ui_font_atlas_pixel(&atlas, 128u, 0u) == 0u);
    assert(bend_ui_font_atlas_pixel(&atlas, 0u, 48u) == 0u);
    assert(bend_ui_font_atlas_glyph_row(NULL, 'A', 0u) == 0u);

    assert(bend_ui_font_atlas_glyph_advance('A') == 8u);
    assert(BEND_UI_FONT_ATLAS_LINE_HEIGHT == 8u);
    uint32_t text_width = 0u;
    uint32_t text_height = 0u;
    assert(bend_ui_font_atlas_measure_text("Bend", &text_width, &text_height) == 0);
    assert(text_width == 32u && text_height == 8u);
    assert(bend_ui_font_atlas_measure_text("Bend\\nUI", &text_width, &text_height) == 0);
    assert(text_width == 32u && text_height == 16u);
    assert(bend_ui_font_atlas_measure_text("", &text_width, &text_height) == 0);
    assert(text_width == 0u && text_height == 8u);
    assert(bend_ui_font_atlas_measure_text(NULL, &text_width, &text_height) == EINVAL);
    assert(bend_ui_font_atlas_measure_text("x", NULL, &text_height) == EINVAL);
    return 0;
}
