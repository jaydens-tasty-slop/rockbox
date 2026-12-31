/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The beat's number and its flash as large as the screen: to put the player
 * down and read it from where one plays. */
#include "beat.h"
#include "plugintexts/beat.h"

static void big_enter(void)
{
    metronome_keep_light();
    ui_toast(ui_tr(BEAT_BIG_BACK));
}

static void big_draw(void)
{
    const struct rect screen = { 0, 0, LCD_WIDTH, LCD_HEIGHT };
    struct rect area = ui_screen_area();
    char digits[8];

    ui_fill(screen, stage_background(ui_colors.background));
    rect_cut_top(&area, ui_metrics.margin * 2);
    rect_cut_bottom(&area, ui_metrics.margin);
    stage_draw(rect_cut_bottom(&area, area.h * 40 / 100));

    rb->snprintf(digits, sizeof(digits), "%d",
                 metronome_position().beat + 1);
    int height = ui_digits_fit(area.w, area.h - ui_metrics.gap, "00");
    ui_digits(rect_centered(area, area.w, height), digits, ui_colors.text,
              UI_CENTER);
    if (engine_running())
        ui_animate(screen);
}

static bool big_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_TOUCH_TAP:
        ui_pop();
        return true;
    case UI_KEY_SELECT:
        metronome_toggle();
        return true;
    case UI_KEY_UP:
        metronome_set_tempo(metronome_tempo() + 1);
        return true;
    case UI_KEY_DOWN:
        metronome_set_tempo(metronome_tempo() - 1);
        return true;
    default:
        return false;
    }
}

const struct ui_screen big_screen = {
    .name = "big", .enter = big_enter, .draw = big_draw, .event = big_event,
};
