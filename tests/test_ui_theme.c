#include "ui_theme.h"

#include <math.h>
#include <stdio.h>

int main(void)
{
    BendUiTheme theme = bend_ui_theme_default();

    if (!bend_ui_theme_validate(&theme))
        return 1;
    if (theme.font_size_body != 13.0f || theme.font_size_title != 20.0f ||
        theme.font_size_code != 12.0f)
        return 2;
    if (theme.window_bg == theme.panel_bg || theme.text == theme.text_muted)
        return 3;

    theme.font_size_body = NAN;
    if (bend_ui_theme_validate(&theme))
        return 4;

    theme = bend_ui_theme_default();
    theme.spacing_md = theme.spacing_sm - 1.0f;
    if (bend_ui_theme_validate(&theme))
        return 5;
    theme = bend_ui_theme_default();
    theme.font_size_code = theme.font_size_body + 1.0f;
    if (bend_ui_theme_validate(&theme))
        return 6;

    puts("ui theme tests passed");
    return 0;
}
