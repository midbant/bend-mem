#include "ui_font_atlas.h"

#include <assert.h>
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
    return 0;
}
