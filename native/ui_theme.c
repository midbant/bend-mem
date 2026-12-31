#include "ui_theme.h"

#include <math.h>
#include <stddef.h>

BendUiTheme bend_ui_theme_default(void)
{
    return (BendUiTheme){
        .window_bg = 0x11151BFFu,
        .panel_bg = 0x191F28FFu,
        .panel_header = 0x202936FFu,
        .surface = 0x252E3AFFu,
        .surface_hover = 0x303D4CFFu,
        .surface_active = 0x354E68FFu,
        .border = 0x354252FFu,
        .divider = 0x2B3542FFu,
        .text = 0xE8EDF4FFu,
        .text_muted = 0xA5B0BEFFu,
        .text_disabled = 0x687585FFu,
        .accent = 0x63B3EDFFu,
        .accent_hover = 0x83C5F4FFu,
        .success = 0x55C59AFFu,
        .warning = 0xE9B96EFFu,
        .error = 0xE47777FFu,
        .radius_xs = 2.0f,
        .radius_sm = 4.0f,
        .radius_md = 6.0f,
        .radius_lg = 9.0f,
        .spacing_xs = 4.0f,
        .spacing_sm = 8.0f,
        .spacing_md = 12.0f,
        .spacing_lg = 16.0f,
        .control_height = 28.0f,
        .toolbar_height = 36.0f,
        .panel_header_height = 26.0f,
        .font_size_small = 11.0f,
        .font_size_code = 12.0f,
        .font_size_body = 13.0f,
        .font_size_heading = 16.0f,
        .font_size_title = 20.0f
    };
}

int bend_ui_theme_validate(const BendUiTheme *theme)
{
    if (!theme)
        return 0;

    const float values[] = {
        theme->radius_xs,
        theme->radius_sm,
        theme->radius_md,
        theme->radius_lg,
        theme->spacing_xs,
        theme->spacing_sm,
        theme->spacing_md,
        theme->spacing_lg,
        theme->control_height,
        theme->toolbar_height,
        theme->panel_header_height,
        theme->font_size_small,
        theme->font_size_code,
        theme->font_size_body,
        theme->font_size_heading,
        theme->font_size_title
    };

    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        if (!isfinite(values[i]) || values[i] < 0.0f)
            return 0;
    }

    return theme->radius_xs <= theme->radius_sm &&
           theme->radius_sm <= theme->radius_md &&
           theme->radius_md <= theme->radius_lg &&
           theme->spacing_xs <= theme->spacing_sm &&
           theme->spacing_sm <= theme->spacing_md &&
           theme->spacing_md <= theme->spacing_lg &&
           theme->font_size_small > 0.0f &&
           theme->font_size_small <= theme->font_size_code &&
           theme->font_size_code <= theme->font_size_body &&
           theme->font_size_body <= theme->font_size_heading &&
           theme->font_size_heading <= theme->font_size_title &&
           theme->control_height > 0.0f &&
           theme->toolbar_height > 0.0f &&
           theme->panel_header_height > 0.0f;
}
