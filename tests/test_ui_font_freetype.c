#include "ui_font_freetype.h"

#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <string.h>

int main(void)
{
    BendUiFont font;
    memset(&font, 0, sizeof(font));
    assert(bend_ui_font_load(&font, "", 16u) == EINVAL);
    assert(bend_ui_font_load(&font, "/missing/bend-ui-font.ttf", 16u) == ENOENT);
    assert(bend_ui_font_load_default(&font, 18u) == 0);
    assert(font.loaded == 1);
    assert(font.pixel_size == 18u);
    assert(font.line_height >= 18u);
    assert(font.atlas_width > 128u);
    assert(font.atlas_height > 48u);
    const BendUiFontGlyph *glyph = bend_ui_font_get_glyph(&font, 'A');
    assert(glyph != NULL);
    assert(glyph->advance > 0u);
    assert(glyph->width > 0u && glyph->height > 0u);
    uint32_t ink = 0u;
    for (uint32_t y = 0u; y < glyph->height; ++y) {
        for (uint32_t x = 0u; x < glyph->width; ++x)
            ink += bend_ui_font_get_pixel(&font, glyph->x + x, glyph->y + y) != 0u;
    }
    assert(ink > 0u);
    assert(bend_ui_font_get_glyph(&font, 0x80u) ==
           bend_ui_font_get_glyph(&font, '?'));
    assert(bend_ui_font_get_pixel(&font, font.atlas_width, 0u) == 0u);
    bend_ui_font_unload(&font);
    assert(font.loaded == 0);
    assert(font.pixels == NULL);
    return 0;
}
