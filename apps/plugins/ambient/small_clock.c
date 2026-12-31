/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "small_clock.h"
#include "state.h"

#define HEIGHT        (UI_SMALL ? 16 : 28)
#define MARGIN        (UI_SMALL ? 8 : 16)
#define FIRST_YEAR    2024              /* before it: the time isn't set */

static char shown[8];                   /* "": none */
static struct rect area;

#if CONFIG_RTC
/* Round and round in the upper part of the screen, a few pixels a minute */
static struct rect area_at(int minute_of_day)
{
    int width = ui_digits_width(HEIGHT, shown);
    int free_width = LCD_WIDTH - width - 2 * MARGIN;
    int free_height = LCD_HEIGHT / 2 - HEIGHT;

    return (struct rect){
        MARGIN + free_width * (SINE_ONE + sine(minute_of_day * 23)) / 2048,
        LCD_HEIGHT / 8 +
            free_height * (SINE_ONE + sine(minute_of_day * 14 + 600)) / 2048,
        width, HEIGHT
    };
}

static void read_clock(void)
{
    const struct tm *now = rb->get_time();

    shown[0] = '\0';
    if (!state.shows_clock || now->tm_year + 1900 < FIRST_YEAR)
        return;
    rb->snprintf(shown, sizeof(shown), "%d:%02d", ui_clock_hour(now->tm_hour),
                 now->tm_min);
    area = area_at(now->tm_hour * 60 + now->tm_min);
}
#else
static void read_clock(void)
{
}
#endif

static struct rect area_with_shadow(void)
{
    return rect_inset(area, -2, -2);
}

void small_clock_poll(void)
{
    char before[sizeof(shown)];

    rb->strcpy(before, shown);
    struct rect area_before = area_with_shadow();
    read_clock();
    if (!rb->strcmp(before, shown))
        return;
    scene_changed(area_before);
    scene_changed(area_with_shadow());
}

void small_clock_draw(ui_color color, ui_color shadow)
{
    if (!shown[0])
        return;
    ui_digits(rect_offset(area, 1, 1), shown, shadow, UI_LEFT);
    ui_digits(area, shown, color, UI_LEFT);
}
