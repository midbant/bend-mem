#ifndef BEND_UI_THEME_H
#define BEND_UI_THEME_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct BendUiTheme {
    uint32_t window_bg;
    uint32_t panel_bg;
    uint32_t panel_header;
    uint32_t surface;
    uint32_t surface_hover;
    uint32_t surface_active;
    uint32_t border;
    uint32_t divider;
    uint32_t text;
    uint32_t text_muted;
    uint32_t text_disabled;
    uint32_t accent;
    uint32_t accent_hover;
    uint32_t success;
    uint32_t warning;
    uint32_t error;
    float radius_xs;
    float radius_sm;
    float radius_md;
    float radius_lg;
    float spacing_xs;
    float spacing_sm;
    float spacing_md;
    float spacing_lg;
    float control_height;
    float toolbar_height;
    float panel_header_height;
    float font_size_small;
    float font_size_code;
    float font_size_body;
    float font_size_heading;
    float font_size_title;
} BendUiTheme;

BendUiTheme bend_ui_theme_default(void);
int bend_ui_theme_validate(const BendUiTheme *theme);

#ifdef __cplusplus
}
#endif

#endif
