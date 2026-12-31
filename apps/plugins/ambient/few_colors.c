/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "few_colors.h"
#include "state.h"

bool has_few_colors(void)
{
    return state.is_dithered;
}

/* Also for the smooth look: the menu may change it while a scene runs */
void few_colors_choose(const ui_color *colors, int count)
{
    ui_dither_colors(colors, count);
}

void few_colors_show(void)
{
    if (has_few_colors())
        ui_dither((struct rect){ 0, 0, LCD_WIDTH, LCD_HEIGHT });
}
