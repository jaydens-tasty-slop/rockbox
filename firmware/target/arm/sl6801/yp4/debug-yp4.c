/* SPDX-License-Identifier: GPL-2.0-or-later */
/* System > Debug > View HW info: the installer's model flag.
 * TODO(yp4): the SL6806's clocks, PMU, battery and card, as debug-yp3.c
 * shows the SL6801's. */
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "button.h"
#include "font.h"
#include "lcd.h"
#include "model-yp4.h"
#include <string.h>

/* Clear of round corners: from half a radius down they hide 0.14 of it */
#ifdef HAVE_LCD_ROUNDED_CORNERS
#define FIRST_LINE  ((LCD_CORNER_RADIUS / 2 + SYSFONT_HEIGHT - 1) / \
                     SYSFONT_HEIGHT)
#define COLUMN      ((LCD_CORNER_RADIUS / 7 + SYSFONT_WIDTH - 1) / \
                     SYSFONT_WIDTH)
#else
#define FIRST_LINE  0
#define COLUMN      0
#endif

bool dbg_hw_info(void)
{
    static const char *const hows[] = { "?", "known stock", "key test",
                                        "picked", "command line" };
    const struct board_flag *f = sl6806_model_flag();
    int line = FIRST_LINE;

    lcd_setfont(FONT_SYSFIXED);
    lcd_clear_display();
    lcd_puts(COLUMN, line++, MODEL_NAME);
    if (f->ignored && !strcmp(f->ignored, "none")) {
        lcd_puts(COLUMN, line++, "Flag  none");
    } else {
        lcd_putsf(COLUMN, line++, "Flag  %s, %s", f->id,
                  f->ignored ? "ignored" : "used");
        if (f->ignored)
            lcd_putsf(COLUMN, line++, " why  %s", f->ignored);
        lcd_putsf(COLUMN, line++, " how  %u %s", f->how,
                  f->how < ARRAYLEN(hows) ? hows[f->how] : "?");
        lcd_putsf(COLUMN, line++, " v%u  FIRM %06lx", f->version,
                  (unsigned long)f->firm_len);
    }
    lcd_putsf(COLUMN, line++, "Table FIRM %06lx",
              (unsigned long)sl6806_table_len());
    lcd_update();
    int button;             /* a new press leaves */
    do
        button = button_get(true);
    while (!button || (button & (BUTTON_REL | BUTTON_REPEAT | SYS_EVENT)));
    lcd_setfont(FONT_UI);
    return false;
}
